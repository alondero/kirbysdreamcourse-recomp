import os
import unittest

from tests.native import NativeTest


class CourseCheckerTest(NativeTest):
    def test_analytic_geometry(self):
        self.run_fixture('course_checker_test', 'src/course_checker.c', framework=False, flags=['-O2'])

    def test_fit_matches_exhaustive_search(self):
        # KDC_TEST_TIMING=1 also requires a 4x speed-up; wall time is not a CI check.
        timing = ['--timing'] if os.environ.get('KDC_TEST_TIMING') == '1' else []
        self.run_fixture('course_checker_equivalence_test', framework=False, flags=['-O2'],
                         arguments=timing)


if __name__ == '__main__':
    unittest.main()
