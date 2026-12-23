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
         'special_floors')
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


if __name__ == '__main__':
    unittest.main()
