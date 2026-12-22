import unittest

from tests.native import NativeTest


class PresentationBudgetTest(NativeTest):
    def test_slow_presentation_preserves_simulation_rate(self):
        self.run_fixture('host_presentation_budget_test', 'runner/desktop/host_clock.c')


if __name__ == '__main__':
    unittest.main()
