"""What light, sky and display shaders add to a frame: the budgets of issues #247, #248 and #250.

Runs the orbit scenario of benchmark_hd.py with one group of settings after another, in turns. The
cost of a course is the CPU's time for composing it plus the GPU's own time from timer queries. A
round compares its cases with its own plain course, and the median of the rounds counts.
"""
import argparse
import json
from pathlib import Path
import statistics
import subprocess
import sys

PLAIN = ('orbit_camera=on', 'camera_perspective=25', 'trajectory_ribbon=on')
LIGHT = ('lighting=rich', 'contact_shadows=on')
SKY = ('sky_360=on', 'particles=on')
CASES = {'plain': (PLAIN, True, False), 'light': (PLAIN + LIGHT, True, False),
         'sky': (PLAIN + SKY, True, False), 'shader': (PLAIN, True, True),
         'cpu-shader': (PLAIN, False, True)}
PRESENT = 'upload-present'


def stage(name):
    return lambda run: run['mean_ms'][name]


def course(run):
    """CPU and GPU added up: at most this much, because the two work side by side."""
    return run['mean_ms']['compose'] + run['mean_ms']['orbit-gpu']


def renderer(run):
    """All of the renderer; the CPU's course has no GPU time."""
    return run['mean_ms']['renderer-total'] + run['mean_ms'].get('orbit-gpu', 0)


def added(runs, case, against, cost):
    return [cost(run) - cost(other) for run, other in zip(runs[case], runs[against])]


def budgets(runs):
    """(what, milliseconds in each round, limit) for each budget."""
    return [
        ('#248 light and contact shadows add', added(runs, 'light', 'plain', course), 1.0),
        ('#250 sky and particles add', added(runs, 'sky', 'plain', course), 0.5),
        ('#247 presenting with a shader takes', [stage(PRESENT)(run) for run in runs['shader']], 0.5),
        ("#247 with a shader, the GPU's renderer adds to the CPU's",
         added(runs, 'shader', 'cpu-shader', renderer), 0.0),
    ]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable', type=Path, required=True)
    parser.add_argument('--rom', type=Path)
    parser.add_argument('--repeat', type=int, default=5)
    parser.add_argument('--shader', default='toy-tilt-shift')
    parser.add_argument('--hole', default='normal:1:1')
    parser.add_argument('--frames', type=int, default=900, help='Length of each run; timing starts at 550')
    parser.add_argument('--window-size', default='1536x896')
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error('--repeat must be positive')
    if args.frames <= 560:
        parser.error('--frames must be above 560')
    runs = {case: [] for case in CASES}
    # The first round only warms up drivers and caches.
    for iteration in range(args.repeat + 1):
        for case in list(CASES)[::-1 if iteration % 2 else 1]:
            settings, gpu, shader = CASES[case]
            command = [sys.executable, str(Path(__file__).with_name('benchmark_hd.py')),
                       '--executable', str(args.executable), '--scenario', 'orbit', '--backend', 'opengl',
                       '--display', '--hd', '1', '--repeat', '1', '--no-captures', '--profile-start', '550',
                       '--frames', str(args.frames), '--hole', args.hole, '--window-size', args.window_size, '--gpu-hd']
            if gpu:
                command += ['--gpu-orbit', '--gpu-time']
            if shader:
                command += ['--shader', args.shader]
            if args.rom:
                command += ['--rom', str(args.rom)]
            for setting in settings:
                command += ['--set', setting]
            done = subprocess.run(command, capture_output=True, text=True)
            if done.returncode:
                sys.exit(done.stdout + done.stderr)
            result, = json.loads((Path(done.stdout.splitlines()[0]) / 'results.json').read_text())
            if iteration:
                runs[case].append(result)
        print(f'round {iteration} of {args.repeat}{"" if iteration else " (warmup)"}', flush=True)
    for case, results in runs.items():
        costs = ', '.join(f'{name} {statistics.median(map(stage(name), results)):.3f}'
                          for name in ('compose', 'orbit-gpu', PRESENT, 'renderer-total')
                          if name in results[0]['mean_ms'])
        print(f'{case:10} {costs} ms')
    failed = False
    for what, rounds, limit in budgets(runs):
        cost = statistics.median(rounds)
        failed |= cost >= limit
        print(f'{"PASS" if cost < limit else "OVER"} {what} {cost:.3f} ms '
              f'({min(rounds):.3f} to {max(rounds):.3f}), below {limit:.3f}')
    return int(failed)


if __name__ == '__main__':
    sys.exit(main())
