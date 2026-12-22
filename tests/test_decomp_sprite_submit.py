import unittest

from tests.native import NativeTest


class DecompSpriteSubmitTest(NativeTest):
    def test_viewport_cull_and_producers_match_original_65816_oracle(self):
        self.run_fixture('decomp_sprite_submit_test', 'src/decomp_sprite_submit.c',
                         'src/decomp_sprite_queue.c', 'src/decomp_guest.c',
                         'runner/snes/interp816.c',
                         includes=['runner/snes'], strict=False, flags=['-O2'], arguments=[self.usa_rom()])


if __name__ == '__main__':
    unittest.main()
