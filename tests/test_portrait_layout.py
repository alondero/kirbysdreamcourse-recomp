import unittest

from tests.native import NativeTest


class PortraitLayoutTest(NativeTest):
    def test_portrait_viewport_and_controls_split(self):
        self.run_fixture('portrait_layout_test', 'src/portrait_layout.c', includes=['runner/desktop'])


if __name__ == '__main__':
    unittest.main()
