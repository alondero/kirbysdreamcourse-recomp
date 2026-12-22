import unittest

from tests.native import NativeTest


class CourseTerrainTest(NativeTest):
    def test_incremental_texture_and_animated_palettes(self):
        self.run_fixture('course_terrain_test', 'src/course_terrain.c', 'src/hd_image.c',
                         'src/hd_scaler.c', 'src/host_parallel.c', flags=['-O1'])


if __name__ == '__main__':
    unittest.main()
