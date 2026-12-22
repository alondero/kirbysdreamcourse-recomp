import unittest

from tests.native import NativeTest


class CourseCollisionReplacementTest(NativeTest):
    def test_hle_helpers_match_original_65816_oracle(self):
        self.run_fixture('course_collision_replacement_test', 'src/course_collision.c',
                         'runner/snes/interp816.c', strict=False, flags=['-O2'], arguments=[self.usa_rom()])


if __name__ == '__main__':
    unittest.main()
