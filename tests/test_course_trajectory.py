import unittest

from tests.native import NativeTest


class CourseTrajectoryTest(NativeTest):
    def test_guide_polyline_landings_occlusion_and_colours(self):
        self.run_fixture('course_trajectory_test', 'src/course_trajectory.c', 'src/course_camera.c',
                         'src/course_geometry.c')


if __name__ == '__main__':
    unittest.main()
