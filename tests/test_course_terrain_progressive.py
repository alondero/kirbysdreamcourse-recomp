import os
import tempfile
import unittest

from tests.native import NativeTest


class CourseTerrainProgressiveTest(NativeTest):
    def test_large_initial_enlargement_is_progressive_and_exact(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'course_terrain_progressive_test',
                                    'src/course_terrain.c', 'src/hd_image.c', 'src/hd_scaler.c',
                                    'src/host_parallel.c', flags=['-O1'])
            for threads in (1, 4):
                with self.subTest(threads=threads):
                    self.execute(executable, env=dict(os.environ, KDC_THREADS=str(threads)))


if __name__ == '__main__':
    unittest.main()
