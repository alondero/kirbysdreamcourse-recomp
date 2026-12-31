import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location(
    'benchmark_diorama', Path(__file__).resolve().parents[1] / 'tools/benchmark_diorama.py')
benchmark = importlib.util.module_from_spec(spec)
spec.loader.exec_module(benchmark)


class DioramaBenchmarkTest(unittest.TestCase):
    def test_a_round_is_compared_with_its_own_plain_course(self):
        def run(slow, gpu, present, frame, waits=0):
            return {'mean_ms': {'compose': 2 + slow - waits, 'orbit-gpu': gpu, 'upload-present': present + waits},
                    'distributions': {'interval_ms': {'mean': frame + slow}}}
        costs = {'plain': (1, .1, 7), 'light': (1.7, .1, 7), 'sky': (1.3, .1, 7), 'celebrate': (1.6, .1, 7),
                 'shader': (1, .2, 7), 'cpu-shader': (0, 1, 10)}
        # The machine is slower in one round, which changes no difference.
        runs = {case: [run(slow, *cost) for slow in (0, 50, 0)] for case, cost in costs.items()}
        # Nor does it matter in which stage the driver waits.
        runs['shader'][0] = run(0, *costs['shader'], waits=1.2)
        budgets = benchmark.budgets(runs)
        for (_, rounds, _), cost in zip(budgets, (.7, .3, .6, .1, -3), strict=True):
            for value in rounds:
                self.assertAlmostEqual(value, cost)
        self.assertEqual([limit for _, _, limit in budgets], [1, .5, .5, .5, 0])


if __name__ == '__main__':
    unittest.main()
