import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location(
    'benchmark_diorama', Path(__file__).resolve().parents[1] / 'tools/benchmark_diorama.py')
benchmark = importlib.util.module_from_spec(spec)
spec.loader.exec_module(benchmark)


class DioramaBenchmarkTest(unittest.TestCase):
    def test_a_round_is_compared_with_its_own_plain_course(self):
        def run(slow, compose, gpu, present, total):
            costs = {'compose': compose + slow, 'upload-present': present, 'renderer-total': total + slow}
            return {'mean_ms': costs | ({'orbit-gpu': gpu} if gpu else {})}
        costs = {'plain': (2, 1, .1, 4), 'light': (2.2, 1.5, .1, 4), 'sky': (2.1, 1.5, .1, 4),
                 'shader': (2, 1, .2, 4), 'cpu-shader': (9, 0, 1, 11)}
        # The machine is slower in one round, which changes no difference.
        runs = {case: [run(slow, *cost) for slow in (0, 50, 0)] for case, cost in costs.items()}
        light, sky, present, against = benchmark.budgets(runs)
        for (_, rounds, _), cost in zip((light, sky, present, against), (.7, .6, .2, -6)):
            for value in rounds:
                self.assertAlmostEqual(value, cost)
        self.assertEqual([row[2] for row in (light, sky, present, against)], [1, .5, .5, 0])


if __name__ == '__main__':
    unittest.main()
