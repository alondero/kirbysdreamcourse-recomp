"""Original bytes versus C, with DRAM refresh and NMI deadlines modeled."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import tempfile
import unittest

from tests.native import NativeTest
from tools.build_routine_addresses import routines

UNITS = ('guest', 'sprite_queue', 'sprite_submit', 'projection', 'player_state',
         'task_scheduler', 'upload_queue', 'sprite_finish', 'camera_scroll', 'enemy_effects',
         'course_flow', 'math', 'sound', 'frame_core', 'script_vm', 'ball_physics', 'obstacle',
         'special_floors', 'aim_controls', 'aim_preview', 'stage4_entries')
SHARDS = 4


def compiled_call_targets():
    """PCs that recomp/bank*.cfg replaces for compiled callers."""
    root = Path(__file__).resolve().parents[1]
    return [f'{int(config.stem[4:], 16):02x}{pc}' for config in sorted((root / 'recomp').glob('bank*.cfg'))
            for pc in re.findall(r'^hle_func\s+([0-9a-f]{4})\s', config.read_text(encoding='utf-8'), re.M)]


DEFINE = re.compile(r'#define (\w+) (0x[0-9a-f]+)u?\b')
CALLS = {'JslGuest': 2, 'JsrGuest': 2, 'cpu_dispatch_call_pc_pushed': 1}      # the target's place


def call_arguments(source, start):
    """The top-level arguments of a call whose opening parenthesis ends at start."""
    arguments, depth = [''], 1
    for character in source[start:]:
        depth += (character == '(') - (character == ')')
        if not depth:
            return [' '.join(argument.split()) for argument in arguments]
        if character == ',' and depth == 1:
            arguments.append('')
        else:
            arguments[-1] += character
    raise ValueError('unbalanced call')


def unrecovered_calls(source, names, replaced, seen):
    """Each call out of a unit whose target is not a full address of a replaced routine."""
    for match in re.finditer(r'\b(\w+)\(', source):
        if match[1] not in CALLS:
            continue
        seen[match[1]] += 1
        target = call_arguments(source, match.end())[CALLS[match[1]]]
        name = target.removeprefix('bank | (uint16_t)')
        address = re.fullmatch(r'0x([0-9a-f]{6})u?', names.get(name, name))
        if not address or int(address[1], 16) & 0x7fffff not in replaced:
            yield match[1], target


class UnitOracle(NativeTest):
    def run_oracle(self, *options):
        """The output of every shard of decomp_guest_units_test."""
        rom = self.usa_rom()
        called = compiled_call_targets()
        self.assertIn('03dd22', called)
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(
                directory, 'decomp_guest_units_test',
                *(f'src/decomp_{unit}.c' for unit in UNITS), 'runner/snes/interp816.c',
                includes=['runner/snes'], strict=False, flags=['-O2'], jobs=SHARDS)
            with ThreadPoolExecutor(SHARDS) as pool:
                return list(pool.map(lambda shard: self.execute(executable, *options, rom, shard, SHARDS,
                                                                *called).stdout, range(SHARDS)))


class DecompGuestUnitsTest(UnitOracle):
    def test_recovered_units_match_original_65816_oracle(self):
        self.run_oracle()

    def test_recovered_code_calls_only_recovered_routines(self):
        """The interpreter below a recovered body does not charge HDMA time, so a call from
        C to a routine without a replacement loses clocks on every scanline it crosses.
        A target this cannot read counts as missing."""
        root = Path(__file__).resolve().parents[1]
        replaced = {int(pc, 16) for pc in compiled_call_targets()}
        header = (root / 'src/decomp_65816.h').read_text(encoding='utf-8')
        shared = {f'AT({name})': f'0x{address:06x}'
                  for rows in routines().values() for name, address in rows.items()}
        for name in ('decomp_ball_state.h', 'decomp_shot_state.h'):
            shared |= dict(DEFINE.findall((root / 'src' / name).read_text(encoding='utf-8')))
        missing, seen = set(), Counter()
        for path in sorted((root / 'src').glob('decomp_*.c')):
            source = path.read_text(encoding='utf-8')
            for call, target in unrecovered_calls(source, shared | dict(DEFINE.findall(source)),
                                                  replaced, seen):
                missing.add((path.stem.removeprefix('decomp_'), call, target))
        # The dispatcher runs tasks for whole frames; it is entered and left by its own rules.
        self.assertEqual(missing, {('task_scheduler', 'JslGuest', 'AT(TaskDispatch)')})
        self.assertEqual(set(seen), set(CALLS))
        # The two wrappers are the only other way to the runtime's dispatch.
        self.assertEqual(header.count('cpu_dispatch_call_pc_pushed('), 2)

    def test_unrecovered_calls_are_found(self):
        def found(body):
            return [target for _, target in unrecovered_calls(
                body, {'KNOWN': '0x808000', 'NEAR': '0x8000', 'OTHER': '0x818000'}, {0x008000}, Counter())]
        self.assertEqual(found('JslGuest(cpu, (uint16_t)(pc + F(1, 2)), KNOWN); JsrGuest(cpu, 1, 0x808000u);'), [])
        self.assertEqual(found('cpu_dispatch_call_pc_pushed(cpu, bank | (uint16_t)KNOWN, 1, 2, NULL);'), [])
        for target in ('OTHER', '0x818000', 'NEAR', '0x8000', 'target', 'UNKNOWN',
                       'i < 3 ? KNOWN : OTHER', 'KNOWN + 1'):
            for call in CALLS:
                with self.subTest(call=call, target=target):
                    self.assertEqual(found(f'{call}(cpu,\n  Pc(i, 1), {target})'
                                           if call.endswith('Guest') else f'{call}(cpu, {target}, 1, 2, NULL)'),
                                     [target])


if __name__ == '__main__':
    unittest.main()
