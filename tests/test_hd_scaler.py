import unittest

from tests.native import NativeTest


class HdScalerTest(NativeTest):
    def test_palette_locked_xbr(self):
        self.run_fixture('hd_scaler_test', 'src/hd_scaler.c', framework=False, flags=['-O1'])


if __name__ == '__main__':
    unittest.main()
