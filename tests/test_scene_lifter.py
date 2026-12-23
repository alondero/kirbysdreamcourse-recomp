"""The C that tools/scene_lifter writes runs exactly like the original code."""
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from tests.native import ROOT, NativeTest
from tools import scene_lifter
from tools.scene_lifter import emit, rom as rom_module
from tools.scene_lifter.ownership import maintained_scenes
from tools.scene_lifter.routines import MODE_SHELL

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

    def test_generated_source_is_not_committed(self):
        tracked = subprocess.run(['git', 'ls-files', '*.c', '*.h'], cwd=ROOT, text=True,
                                 capture_output=True)
        if tracked.returncode:
            self.skipTest('Not a Git checkout')
        for name in tracked.stdout.split():
            path = ROOT / name
            if path.is_file():
                self.assertNotIn(emit.COPYRIGHT_NOTE, path.read_text(encoding='utf-8', errors='replace'), name)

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
                'runner/snes/interp816.c', includes=['runner/snes', directory / 'scenes'], strict=False, jobs=SHARDS,
                flags=['-O1', '-include', str(ROOT / 'tests/decomp_scenes_probe.h')])
            runs = [(shard, SHARDS, CASES) for shard in range(SHARDS)] + \
                [(0, 1, cases, f'{pc:06x}') for pc, cases in RARE.items()]
            with ThreadPoolExecutor(SHARDS) as pool:
                results = list(pool.map(lambda run: self.execute(oracle, rom, *run), runs))
        executed = {int(pc, 16) | 0x800000 for result in results for pc in result.stdout.split()}
        # The oracle runs the task services where the game does, in RAM.
        for head, ram, _ in emit.SERVICES.values():
            executed |= {pc for pc in routines.code[head]
                         if any(bank | ram + pc - head in executed
                                for bank in (0x830000, 0x840000, 0x850000, 0x860000))}
        self.assertEqual([hex(pc) for pc in sorted(set(routines.of) - executed)], [],
                         'instructions that no run reached')
        # Nothing but the processor-mode shell is left to the interpreter.
        everything = set(routines.map.widths)
        self.assertEqual({pc for pc in everything if pc not in routines.of and
                          pc not in routines.owned}, set())
        self.assertLessEqual(MODE_SHELL, everything)
