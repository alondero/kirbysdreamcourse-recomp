import unittest

from tests.native import ROOT, NativeTest


class CourseParticlesTest(NativeTest):
    def test_life_repeatability_interpolation_and_trails(self):
        self.run_fixture('course_particles_test', 'src/course_particles.c', 'src/course_trails.c',
                         'src/course_trajectory.c', 'src/course_geometry.c', 'src/course_camera.c')

    def test_particles_come_from_live_events_only(self):
        source = (ROOT / 'src/game_effects.c').read_text()
        self.assertIn('KdcHapticsSetObserver(Happened)', source)
        haptics = (ROOT / 'src/host_haptics.c').read_text()
        self.assertIn('snesrecomp_host_frame_is_live()', haptics)


if __name__ == '__main__':
    unittest.main()
