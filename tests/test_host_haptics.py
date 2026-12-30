import unittest

from tests.native import ROOT, NativeTest


class HostHapticsTest(NativeTest):
    def test_events_strengths_seats_suppression_and_shake(self):
        self.run_fixture('host_haptics_test', 'src/host_haptics.c')

    def test_off_screen_shots_have_no_haptics(self):
        """The marks in recovered C are empty in the units that a rollout runs."""
        points = (ROOT / 'src/haptic_points.h').read_text()
        self.assertIn('#ifdef KDC_OFFSCREEN\n#define KDC_HAPTIC(cpu, event) ((void)0)', points)


if __name__ == '__main__':
    unittest.main()
