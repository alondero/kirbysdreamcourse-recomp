import unittest

from tests.native import NativeTest


class CourseCameraTest(NativeTest):
    def test_orbit_projection_deadzone_zoom_and_reset(self):
        self.run_fixture('course_camera_test', 'src/course_camera.c', framework=False)


if __name__ == '__main__':
    unittest.main()
