import unittest

from tests.native import NativeTest


class CourseGeometryTest(NativeTest):
    def test_collision_geometry_and_bounds(self):
        self.run_fixture('course_geometry_test', 'src/course_geometry.c', framework=False)


if __name__ == '__main__':
    unittest.main()
