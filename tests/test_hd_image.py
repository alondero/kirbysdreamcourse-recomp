import unittest

from tests.native import NativeTest


class HdImageTest(NativeTest):
    def test_exact_checker_squares_across_lines_and_partial_updates(self):
        self.run_fixture('hd_image_test', 'src/hd_image.c', 'src/hd_scaler.c',
                         framework=False, flags=['-O1'])


if __name__ == '__main__':
    unittest.main()
