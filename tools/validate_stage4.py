"""Compare real-ROM scenarios with Stage 4 on, with it off and under --fallback.

Each scenario runs once per mode. Every frame's registers, clocks and WRAM checksum,
the captured WRAM, the final SRAM and the composed screenshot must be identical.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_SCENARIOS = ('hole-shot', 'menu-to-hole', 'solo-finale', 'gordo-reload', 'handicap')
MODES = {'stage4': ['--stage4', '1'], 'recovered': ['--stage4', '0'], 'fallback': ['--fallback']}
TRACES = ('state.csv', 'frame.log')


def run(scenario, mode, executable, timeout):
    options = MODES.get(mode, [])
    done = subprocess.run(
        [sys.executable, str(ROOT / 'tools/run_game_scenario.py'), str(ROOT / f'scenarios/{scenario}.json'),
         '--exe', str(executable), '--trace', '--timeout', str(timeout), *options],
        capture_output=True, text=True)
    lines = done.stdout.splitlines()
    if done.returncode or not lines:
        raise RuntimeError(f'{scenario} ({mode}) failed:\n{done.stdout}{done.stderr}')
    return Path(lines[0])


def first_difference(reference, candidate):
    """Describe the first difference between two runs of a scenario, or return None."""
    for name in TRACES:
        rows = [(directory / name).read_text().splitlines() for directory in (reference, candidate)]
        if not rows[0]:
            return f'{name} is empty'
        for index, pair in enumerate(zip(*rows), 1):
            if pair[0] != pair[1]:
                return f'{name} row {index}: {pair[0]} / {pair[1]}'
        if len(rows[0]) != len(rows[1]):
            return f'{name} has {len(rows[0])} / {len(rows[1])} rows'
    dumps = sorted(path.name for path in (reference / 'frames').glob('*_wram.bin'))
    if not dumps:
        return 'no WRAM dumps'
    for name in [f'frames/{dump}' for dump in dumps] + ['saves/save.srm']:
        a, b = (reference / name).read_bytes(), (candidate / name).read_bytes()
        if a != b:
            offset = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
            return f'{name} byte 0x{offset:x}'
    shots = [json.loads((directory / 'result.json').read_text()).get('screenshot', {}).get('sha256')
             for directory in (reference, candidate)]
    return None if shots[0] == shots[1] else f'screenshot {shots[0]} / {shots[1]}'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('scenarios', nargs='*', default=DEFAULT_SCENARIOS)
    parser.add_argument('--exe', required=True, type=Path)
    parser.add_argument('--baseline', type=Path, help='also compare an older build, in its default mode')
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--timeout', type=float, default=300)
    args = parser.parse_args()
    cases = {mode: args.exe for mode in MODES}
    if args.baseline:
        cases['baseline'] = args.baseline
    failed = False
    with ThreadPoolExecutor(args.jobs) as pool:
        runs = {(scenario, mode): pool.submit(run, scenario, mode, executable, args.timeout)
                for scenario in args.scenarios for mode, executable in cases.items()}
        for scenario in args.scenarios:
            reference = runs[scenario, 'stage4'].result()
            frames = len((reference / 'state.csv').read_text().splitlines())
            shot = json.loads((reference / 'result.json').read_text()).get('screenshot', {}).get('sha256')
            for mode in cases:
                if mode == 'stage4':
                    continue
                difference = first_difference(runs[scenario, mode].result(), reference)
                failed |= difference is not None
                print(f'{scenario}: {mode} / stage4: '
                      f'{f"FIRST DIFFERENCE {difference}" if difference else f"{frames} frames equal"}', flush=True)
            print(f'  {reference}, screenshot {shot}', flush=True)
    return int(failed)


if __name__ == '__main__':
    raise SystemExit(main())
