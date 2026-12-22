import unittest

from tests.native import NativeTest


class EditorPointerTest(NativeTest):
    def test_window_coordinate_transform(self):
        self.run_fixture('editor_pointer_test', 'src/editor_pointer.c', includes=['runner/desktop'])


if __name__ == '__main__':
    unittest.main()
