import unittest

from tests.native import NativeTest


class DecompSpriteQueueTest(NativeTest):
    def test_original_65816_oracle_matches_replacement_abi(self):
        self.run_fixture('decomp_sprite_queue_test', 'src/decomp_sprite_queue.c', 'src/decomp_guest.c',
                         'runner/snes/interp816.c', includes=['runner/snes'],
                         strict=False, flags=['-O2'], arguments=[self.usa_rom()])


if __name__ == '__main__':
    unittest.main()
