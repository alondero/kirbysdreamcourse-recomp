import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location(
    'benchmark_diorama', Path(__file__).resolve().parents[1] / 'tools/benchmark_diorama.py')
benchmark = importlib.util.module_from_spec(spec)
spec.loader.exec_module(benchmark)


class DioramaBenchmarkTest(unittest.TestCase):
    def test_budgets_compare_medians_with_the_plain_course(self):
        costs = {'plain': (2, .1), 'light': (2.7, .1), 'sky': (2.6, .1), 'shader': (2.1, .2), 'cpu-shader': (9, 1)}
        runs = {case: [{'mean_ms': {'renderer-total': total + noise, 'upload-present': present}}
                       for noise in (0, 0, 50)] for case, (total, present) in costs.items()}
        light, sky, present, against = benchmark.budgets(runs)
        self.assertAlmostEqual(light[1], .7)
        self.assertLess(light[1], light[2])
        self.assertAlmostEqual(sky[1], .6)
        self.assertGreater(sky[1], sky[2])                  # over its budget
        self.assertEqual(present[1:], (.2, .5))
        self.assertEqual(against[1:], (2.1, 9))


if __name__ == '__main__':
    unittest.main()
