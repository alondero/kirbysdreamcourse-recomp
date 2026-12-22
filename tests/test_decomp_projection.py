import unittest

from tests.native import NativeTest


class DecompProjectionReplacementTest(NativeTest):
    def test_projection_and_occlusion_match_original_65816_oracle(self):
        self.run_fixture('decomp_projection_test', 'src/decomp_projection.c', 'src/decomp_guest.c',
                         'runner/snes/interp816.c', strict=False, flags=['-O2'], arguments=[self.usa_rom()])


if __name__ == '__main__':
    unittest.main()
