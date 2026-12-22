"""Original bytes versus C, with DRAM refresh and NMI deadlines modeled."""
from concurrent.futures import ThreadPoolExecutor
import tempfile
import unittest

from tests.native import NativeTest

UNITS = ('guest', 'sprite_queue', 'sprite_submit', 'projection', 'player_state',
         'task_scheduler', 'upload_queue', 'sprite_finish', 'camera_scroll', 'enemy_effects',
         'course_flow')
SHARDS = 4


class DecompGuestUnitsTest(NativeTest):
    def test_recovered_units_match_original_65816_oracle(self):
        rom = self.usa_rom()
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(
                directory, 'decomp_guest_units_test',
                *(f'src/decomp_{unit}.c' for unit in UNITS), 'runner/snes/interp816.c',
                includes=['runner/snes'], strict=False, flags=['-O2'])
            with ThreadPoolExecutor(SHARDS) as pool:
                list(pool.map(lambda shard: self.execute(executable, rom, shard, SHARDS),
                              range(SHARDS)))


if __name__ == '__main__':
    unittest.main()
