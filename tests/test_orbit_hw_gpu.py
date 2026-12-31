import os
import unittest

from tests.native import NativeTest


class OrbitHwGpuTest(NativeTest):
    """The rasterizer of src/course_orbit_hw.c, with desktop OpenGL and with OpenGL ES 3."""

    def compare(self, *args):
        """Every scene of the CPU renderer's own tests. The fixture checks the likeness."""
        if 'es' in args and os.name == 'nt':
            self.skipTest('Windows drivers seldom offer OpenGL ES')
        out = self.run_gl_fixture('kdc_orbit_hw_fixture', *args)
        self.assertIn('Compared', out)
        self.assertIn('0 complaints', out)
        self.assertIn('OpenGL ES 3' if 'es' in args else 'Core Profile', out)

    def test_equals_the_cpu(self):
        self.compare()

    def test_equals_the_cpu_on_opengl_es(self):
        self.compare('es')

    def test_smooth_edges_change_edges_only(self):
        for samples in ('2', '4'):
            with self.subTest(samples):
                self.compare(samples)

    def test_smooth_edges_on_opengl_es(self):
        self.compare('es', '4')

    def test_light_shadow_water_sky_and_particles(self):
        for args in (('hw',), ('hw', '4'), ('es', '4')):
            with self.subTest(args):
                self.assertIn('diorama ok', self.run_gl_fixture('kdc_diorama_gpu_fixture', *args))


if __name__ == '__main__':
    unittest.main()
