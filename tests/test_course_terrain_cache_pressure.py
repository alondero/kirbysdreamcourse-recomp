import os
import tempfile
import unittest

from tests.native import NativeTest


class CourseTerrainCachePressureTest(NativeTest):
    def test_parallel_block_cache_respects_byte_limit(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(
                directory, 'course_terrain_cache_pressure_test', 'src/course_terrain.c',
                'src/hd_image.c', 'src/hd_scaler.c', 'src/host_parallel.c',
                flags=['-O1', '-DKDC_TERRAIN_BLOCK_CACHE_LIMIT=262144',
                       '-DKDC_TERRAIN_PROGRESSIVE_PIXELS=0x7fffffff',
                       '-Wl,--wrap=malloc', '-Wl,--wrap=free', '-Wl,--wrap=KdcHdImageUpdate'])
            self.execute(executable, env=dict(os.environ, KDC_THREADS='16'), timeout=120)


if __name__ == '__main__':
    unittest.main()
