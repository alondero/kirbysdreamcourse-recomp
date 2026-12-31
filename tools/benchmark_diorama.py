"""What light, sky and display shaders add to a frame: the budgets of issues #247, #248 and #250.

Runs the orbit scenario of benchmark_hd.py with one group of settings after another, in turns, and
compares medians. KDC_ORBIT_GL_FINISH makes composition wait for the GPU, so its time counts. A
display shader runs after that; its GPU time shows only in the frame interval.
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


def median(runs, case, stage):
    return statistics.median(run['mean_ms'][stage] for run in runs[case])


def budgets(runs):
    """(what, milliseconds, limit) for each budget."""
    total = 'renderer-total'
    return [
        ('#248 light and contact shadows add', median(runs, 'light', total) - median(runs, 'plain', total), 1.0),
        ('#250 sky and particles add', median(runs, 'sky', total) - median(runs, 'plain', total), 0.5),
        ('#247 presenting with a shader takes', median(runs, 'shader', PRESENT), 0.5),
        ('#247 renderer with a shader, against the CPU\'s', median(runs, 'shader', total),
         median(runs, 'cpu-shader', total)),
    ]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable', type=Path, required=True)
    parser.add_argument('--rom', type=Path)
    parser.add_argument('--repeat', type=int, default=3)
    parser.add_argument('--shader', default='toy-tilt-shift')
    parser.add_argument('--hole', default='normal:1:1')
    parser.add_argument('--frames', type=int, default=900, help='Length of each run; timing starts at 550')
    parser.add_argument('--window-size', default='1536x896')
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error('--repeat must be positive')
    if args.frames <= 550:
        parser.error('--frames must be above 550')
    runs = {case: [] for case in CASES}
    # The first round only warms up drivers and caches.
    for iteration in range(args.repeat + 1):
        for case in list(CASES)[::-1 if iteration % 2 else 1]:
            settings, gpu, shader = CASES[case]
            command = [sys.executable, str(Path(__file__).with_name('benchmark_hd.py')),
                       '--executable', str(args.executable), '--scenario', 'orbit', '--backend', 'opengl',
                       '--display', '--hd', '1', '--repeat', '1', '--no-captures', '--profile-start', '550',
                       '--frames', str(args.frames), '--hole', args.hole, '--window-size', args.window_size, '--gpu-hd', '--gpu-finish']
            if gpu:
                command.append('--gpu-orbit')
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
        spread = [run['mean_ms']['renderer-total'] for run in results]
        print(f'{case:10} renderer {statistics.median(spread):.3f} ms ({min(spread):.3f} to {max(spread):.3f}), '
              f'present {median(runs, case, PRESENT):.3f} ms, {results[0]["renderer"]}')
    failed = False
    for what, cost, limit in budgets(runs):
        failed |= cost >= limit
        print(f'{"PASS" if cost < limit else "OVER"} {what} {cost:.3f} ms, below {limit:.3f}')
    return int(failed)


if __name__ == '__main__':
    sys.exit(main())
