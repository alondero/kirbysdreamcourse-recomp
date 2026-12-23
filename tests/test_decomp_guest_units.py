"""Original bytes versus C, with DRAM refresh and NMI deadlines modeled."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import tempfile
import unittest

from tests.native import NativeTest

UNITS = ('guest', 'sprite_queue', 'sprite_submit', 'projection', 'player_state',
         'task_scheduler', 'upload_queue', 'sprite_finish', 'camera_scroll', 'enemy_effects',
         'course_flow', 'math', 'sound', 'frame_core', 'script_vm', 'ball_physics', 'obstacle',
         'special_floors', 'aim_controls', 'aim_preview')
SHARDS = 4


def compiled_call_targets():
    """PCs that recomp/bank*.cfg replaces for compiled callers."""
    root = Path(__file__).resolve().parents[1]
    return [f'{int(config.stem[4:], 16):02x}{pc}' for config in sorted((root / 'recomp').glob('bank*.cfg'))
            for pc in re.findall(r'^hle_func\s+([0-9a-f]{4})\s', config.read_text(encoding='utf-8'), re.M)]


class DecompGuestUnitsTest(NativeTest):
    def test_recovered_units_match_original_65816_oracle(self):
        rom = self.usa_rom()
        called = compiled_call_targets()
        self.assertIn('03dd22', called)
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(
                directory, 'decomp_guest_units_test',
                *(f'src/decomp_{unit}.c' for unit in UNITS), 'runner/snes/interp816.c',
                includes=['runner/snes'], strict=False, flags=['-O2'])
            with ThreadPoolExecutor(SHARDS) as pool:
                list(pool.map(lambda shard: self.execute(executable, rom, shard, SHARDS, *called),
                              range(SHARDS)))

    def test_recovered_code_calls_only_recovered_routines(self):
        """The interpreter below a recovered body does not charge HDMA time, so a call from
        C to a routine without a replacement loses clocks on every scanline it crosses."""
        root = Path(__file__).resolve().parents[1]
        define = re.compile(r'#define (\w+) (0x[0-9a-f]{6})u')
        shared = dict(define.findall((root / 'src/decomp_ball_state.h').read_text(encoding='utf-8')))
        replaced = {int(pc, 16) for pc in compiled_call_targets()}
        missing = set()
        for unit in UNITS:
            source = (root / f'src/decomp_{unit}.c').read_text(encoding='utf-8')
            names = shared | dict(define.findall(source))
            for match in re.finditer(r'JslGuest\(cpu, (?:\([^()]*\([^()]*\)\)|\(uint16_t\)\([^()]*\)|[^,()]*), (\w+)\)', source):
                target = names.get(match[1], match[1]).rstrip('u')
                if target.startswith('0x') and int(target, 16) & 0x7fffff not in replaced:
                    missing.add((unit, target))
        # The dispatcher runs tasks for whole frames; it is entered and left by its own rules.
        self.assertEqual(missing, {('task_scheduler', '0x80e434')})


if __name__ == '__main__':
    unittest.main()
