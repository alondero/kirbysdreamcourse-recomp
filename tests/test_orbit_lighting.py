import unittest

from tests.native import NativeTest


class DioramaGpuTest(NativeTest):
    """Light, shadow, water, sky and particles on a small course of plain colours."""

    def test_light_shadow_water_sky_and_particles(self):
        self.assertIn('diorama ok', self.run_gl_fixture('kdc_diorama_gpu_fixture'))

    def test_renderer_without_effects_equals_the_cpu(self):
        self.assertIn('Compared', self.run_gl_fixture('kdc_orbit_gpu_fixture'))


if __name__ == '__main__':
    unittest.main()
