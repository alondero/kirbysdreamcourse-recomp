"""What light, sky and display shaders add to a frame: the budgets of issues #247, #248 and #250.

Runs the orbit scenario of benchmark_hd.py with one group of settings after another, in turns. An
effect costs the GPU's own time from timer queries: its CPU time drowns in what a driver
moves between composing and presenting (docs/diorama.md has what was measured apart). The CPU
fallback is compared by whole frames. Cases are compared within a round; the median round counts.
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
GPU = ('--gpu-orbit', '--gpu-time')
CASES = {'plain': (PLAIN, GPU, False), 'light': (PLAIN + LIGHT, GPU, False),
         'sky': (PLAIN + SKY, GPU, False), 'celebrate': (PLAIN + SKY, (*GPU, '--celebrate'), False),
         'shader': (PLAIN, GPU, True), 'cpu-shader': (PLAIN, (), True)}
PRESENT = 'upload-present'


def stage(name):
    return lambda run: run['mean_ms'][name]


def handing_over(run):
    """The driver waits for the GPU in either of these, and moves from one to the other between runs."""
    return run['mean_ms']['compose'] + run['mean_ms'][PRESENT]


def frame(run):
    return run['distributions']['interval_ms']['mean']


def added(runs, case, against, cost):
    return [cost(run) - cost(other) for run, other in zip(runs[case], runs[against])]


def budgets(runs):
    """(what, milliseconds in each round, limit) for each budget."""
    return [
        ('#248 light and contact shadows add', added(runs, 'light', 'plain', stage('orbit-gpu')), 1.0),
        ('#250 the sky adds', added(runs, 'sky', 'plain', stage('orbit-gpu')), 0.5),
        ('#250 the sky and a hole in one\'s particles add',
         added(runs, 'celebrate', 'plain', stage('orbit-gpu')), 0.5),
        ('#247 presenting with a shader adds', added(runs, 'shader', 'plain', handing_over), 0.5),
        ('#247 a frame with a shader, compared with the CPU fallback, takes',
         added(runs, 'shader', 'cpu-shader', frame), 0.0),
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
            settings, options, shader = CASES[case]
            command = [sys.executable, str(Path(__file__).with_name('benchmark_hd.py')),
                       '--executable', str(args.executable), '--scenario', 'orbit', '--backend', 'opengl',
                       '--display', '--hd', '1', '--repeat', '1', '--no-captures', '--profile-start', '550',
                       '--frames', str(args.frames), '--hole', args.hole, '--window-size', args.window_size, '--gpu-hd', *options]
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
        print(f'{case:10} {costs}, frame {statistics.median(map(frame, results)):.3f} ms')
    failed = False
    for what, rounds, limit in budgets(runs):
        cost = statistics.median(rounds)
        failed |= cost >= limit
        print(f'{"PASS" if cost < limit else "OVER"} {what} {cost:.3f} ms '
              f'({min(rounds):.3f} to {max(rounds):.3f}), below {limit:.3f}')
    return int(failed)


if __name__ == '__main__':
    sys.exit(main())
