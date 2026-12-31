import unittest

from tests.native import NativeTest


class ModernAimTest(NativeTest):
    def test_headings_turning_mouse_and_delay(self):
        result = self.run_fixture('aim_modern_input_test', 'src/aim_steer.c', 'src/aim_controller.c',
                                  'src/course_camera.c', 'src/editor_pointer.c', includes=['runner/desktop'])
        if result is not None:
            print(result.stdout.strip())


if __name__ == '__main__':
    unittest.main()
