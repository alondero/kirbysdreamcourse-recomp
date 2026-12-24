"""The C that tools/scene_lifter writes runs exactly like the original code."""
import os
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from unittest import mock

from tests.native import ROOT, NativeTest
from tools import scene_lifter
from tools.scene_lifter import emit, ownership as ownership_module, rom as rom_module
from tools.scene_lifter.ownership import maintained_scenes
from tools.scene_lifter.routines import MODE_SHELL

# The BRK that an unused routine of the original runs into; the interpreter takes it.
CRASH = 0x808f3e

SHARDS = 4
CASES = 200
# Paths that few random machines take: {entry: runs}.
RARE = {0x82c875: 5000, 0x82d05a: 5000, 0x82d208: 20000, 0x8499fa: 20000}


class SceneLifterTests(NativeTest):
    def test_opcode_table_is_complete(self):
        self.assertEqual(len(rom_module._OPS), 256)
        self.assertTrue(all(len(op) == 2 for op in rom_module._OPS))

    def test_decodes_widths_and_branches(self):
        rom = object.__new__(rom_module.Rom)
        rom.data = bytes([0xa9, 0x34, 0x12, 0xd0, 0xfb, 0x22, 0x56, 0x34, 0x82]).ljust(0x8000, b'\0')
        wide, narrow = rom.decode(0x808000, 0, 0), rom.decode(0x808000, 1, 0)
        self.assertEqual((wide.mn, wide.arg, wide.next), ('LDA', 0x1234, 0x808003))
        self.assertEqual((narrow.arg, narrow.next), (0x34, 0x808002))
        self.assertEqual(rom.decode(0x808003, 0, 0).arg, 0x808000)
        self.assertEqual(rom.decode(0x808005, 0, 0).arg, 0x823456)

    def test_a_unit_that_only_cmake_would_find_is_refused(self):
        row = '    { 0x808000, 3, 0, Start, 0 },\n'
        with tempfile.TemporaryDirectory() as directory:
            unit = Path(directory) / 'src/decomp_unit.c'
            unit.parent.mkdir()
            with mock.patch.object(ownership_module, 'ROOT', Path(directory)):
                unit.write_text(f'const KdcRoutine kdc_unit_routines[] = {{\n{row}}};\n', encoding='utf-8')
                self.assertEqual([(name, rows) for name, _, rows in maintained_scenes()],
                                 [('unit', {0x808000: (3, 'Start')})])
                unit.write_text(f'const KdcRoutine kdc_unit_table[] = {{\n{row}}};\n', encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'decomp_unit.c: a KdcRoutine table is not readable'):
                    list(maintained_scenes())

    def test_comments_are_not_read_as_calls(self):
        source = '/* return A(cpu);\n */ return B(cpu); // return C(cpu);\nf("/* \\" D"); return E(cpu);'
        self.assertEqual(emit._without_comments(source).split(),
                         ['return', 'B(cpu);', 'f("");', 'return', 'E(cpu);'])

    def test_the_last_line_of_a_macro_does_not_continue(self):
        self.assertEqual(emit._define('#define ROWS(X)', ['X(1)', 'X(2)']),
                         ['#define ROWS(X) \\', '    X(1) \\', '    X(2)'])
        self.assertEqual(emit._define('#define ROWS(X)', []), ['#define ROWS(X)'])

    def test_generated_source_is_not_committed(self):
        tracked = subprocess.run(['git', 'ls-files', '*.c', '*.h'], cwd=ROOT, text=True,
                                 capture_output=True)
        if tracked.returncode:
            self.skipTest('Not a Git checkout')
        for name in tracked.stdout.split():
            path = ROOT / name
            if path.is_file():
                self.assertNotIn(emit.COPYRIGHT_NOTE, path.read_text(encoding='utf-8', errors='replace'), name)

    def check_entries(self, routines, entries):
        """Each entry is registered for the register widths that its instruction runs with."""
        in_ram = {ram for _, ram, _ in emit.SERVICES.values()}
        statuses = {pc: status for pc, _, status, _ in entries if pc & 0xffff not in in_ram}
        self.assertEqual({hex(pc): status for pc, status in statuses.items()},
                         {hex(pc): routines.status(pc) for pc in statuses})
        frames = {pc: frame for pc, frame, _, resume in entries if not resume}
        # Ends in KdcHleGridPaint, whose return is an RTS.
        self.assertEqual((routines.frame_size(0x83def0), frames[0x83def0]), (2, 2))
        # Go on with an 8-bit accumulator. Each has a case in tests/scene_arrivals_test.c.
        self.assertEqual([hex(pc) for pc, _, status, resume in entries if resume and status],
                         ['0x808f17', '0x808f28', '0x809ad7', '0x81d985'])

    def test_a_frame_size_is_never_guessed(self):
        rom = self.usa_rom()
        ownership = scene_lifter.Ownership()
        code_map = scene_lifter.CodeMap(scene_lifter.Rom(rom), ownership)
        frames = ownership.frames
        ownership.frames = {pc: size for pc, size in frames.items() if pc != 0x83df35}
        with self.assertRaisesRegex(ValueError, r'\$83DEF0 continues at \$83DF35 \(KdcHleGridPaint\)'):
            scene_lifter.Routines(code_map, ownership).frame_size(0x83def0)
        ownership.frames = frames
        ownership.maintained_frames[0x82b0a4] = 2
        with self.assertRaisesRegex(ValueError, r'\$82B0A4 .* pops 2 bytes, not 3'):
            scene_lifter.Routines(code_map, ownership)

    def test_interpreter_enters_and_leaves_recovered_code_as_the_original_does(self):
        rom = self.usa_rom()
        _, files = scene_lifter.lift(rom)
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            scene_lifter.write(files, directory / 'scenes')
            test = self.build(
                directory, 'scene_arrivals_test',
                *(directory / 'scenes' / name for name in files if name.endswith('.c')),
                *sorted((ROOT / 'src').glob('decomp_*.c')), 'src/recovered_entries.c', 'src/scene_entries.c',
                'runner/snes/interp_bridge.c', 'runner/snes/interp816.c', 'runner/snes/tier2_capture.c',
                'runner/snes/cx4.c', 'runner/sha256.c', includes=['runner/snes', directory / 'scenes'],
                strict=False, jobs=SHARDS, flags=['-O0', '-DKDC_SCENES', '-Wl,--wrap=GuestContinue'])
            env = {key: value for key, value in os.environ.items() if not key.startswith('SNESRECOMP_')}
            self.execute(test, rom, env=env)

    def test_lifted_code_matches_the_original_instruction_by_instruction(self):
        rom = self.usa_rom()
        routines, files = scene_lifter.lift(rom)
        self.assertEqual((ROOT / 'recomp/code_coverage.toml').read_text(encoding='utf-8'),
                         scene_lifter.coverage(routines), 'run python -m tools.scene_lifter --coverage')
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            scene_lifter.write(files, directory / 'scenes')
            sources = [directory / 'scenes' / name for name in files if name.endswith('.c')]
            maintained = [path for _, path, _ in maintained_scenes()]
            oracle = self.build(
                directory, 'decomp_scenes_test', *sources, *maintained, 'src/decomp_guest.c',
                'src/scene_entries.c', 'runner/snes/interp816.c',
                includes=['runner/snes', directory / 'scenes'], strict=False, jobs=SHARDS,
                flags=['-O1', '-include', str(ROOT / 'tests/decomp_scenes_probe.h')])
            runs = [(shard, SHARDS, CASES) for shard in range(SHARDS)] + \
                [(0, 1, cases, f'{pc:06x}') for pc, cases in RARE.items()]
            with ThreadPoolExecutor(SHARDS) as pool:
                results = list(pool.map(lambda run: self.execute(oracle, rom, *run), runs))
            entries = self.execute(oracle, rom, 'entries').stdout
        said = {(word, int(pc, 16) | 0x800000) for result in results
                for word, pc in map(str.split, result.stdout.splitlines())}
        executed = {pc for word, pc in said if word == 'executed'}
        self.check_entries(routines, [(int(line.split()[0], 16), *map(int, line.split()[1:]))
                                      for line in entries.splitlines()])
        # A frame size counts when the C returns, and every such run checked it. That must
        # include each older unit that a routine ends in, whose size the lifter looks up.
        self.assertEqual([hex(pc) for word, pc in sorted(said)
                          if word == 'tail' and ('returned', pc) not in said], [],
                         'units whose return no run reached')
        own = {head for head, code in routines.code.items()
               if head not in emit.SERVICE_ROM_PCS and any(routines.decode(pc).mn in ('RTS', 'RTL') for pc in code)}
        self.assertEqual([hex(pc) for pc in sorted(own) if ('returned', pc) not in said], [],
                         'routines with a return of their own that no run left by it')
        # The oracle runs the task services where the game does, in RAM.
        for head, ram, _ in emit.SERVICES.values():
            executed |= {pc for pc in routines.code[head]
                         if any(bank | ram + pc - head in executed
                                for bank in (0x830000, 0x840000, 0x850000, 0x860000))}
        self.assertEqual([hex(pc) for pc in sorted(set(routines.of) - executed)], [hex(CRASH)],
                         'instructions that no run reached')
        self.assertEqual({pc for pc in routines.of if routines.decode(pc).mn == 'BRK'}, {CRASH})
        # Nothing but the processor-mode shell is left to the interpreter.
        everything = set(routines.map.widths)
        self.assertEqual({pc for pc in everything if pc not in routines.of and
                          pc not in routines.owned}, set())
        self.assertLessEqual(MODE_SHELL, everything)
