"""Count the host instructions of a guest frame with Valgrind on Linux.

Unlike a timing, the count hardly changes between runs, so it can judge a change
that is smaller than the noise of profile_guest.py. It says nothing about caches
or stalls. Each build runs twice, to --first and to --last frames, and the
difference leaves out the start of the game. Build with -g to get names.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from benchmark_hd import SCENARIOS

ROOT = Path(__file__).resolve().parents[1]
FRAME = 'snes_beam_frame_driver_run_frame'


def parse_profile(lines):
    """Return the total cost, and calls and inclusive cost for each callee."""
    names, calls, costs = {}, {}, {}
    total, callee = 0, None
    lines = iter(lines)
    for line in lines:
        if match := re.match(r'(c?)fn=(\(\d+\))(?: (.+))?$', line):
            if match[3]:
                names[match[2]] = match[3].rstrip('\n').partition("'")[0]
            if match[1]:
                callee = names[match[2]]
        elif line.startswith('calls='):
            calls[callee] = calls.get(callee, 0) + int(line[6:].split()[0])
            costs[callee] = costs.get(callee, 0) + int(next(lines).split()[1])
        elif line.startswith('totals:'):
            total = int(line.split()[1])
    return total, calls, costs


def measure(executable, rom, scenario, bounce, frames, case):
    case.mkdir()
    host = shutil.copy2(executable, case)
    (case / 'config.ini').write_text('[General]\nAutosave=0\nDisableFrameDelay=1\n'
                                     '[Graphics]\nNewRenderer=1\nWidescreen=1\n[Sound]\nEnableAudio=0\n')
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(('SNESRECOMP_', 'KDC_', 'SDL_', 'LNG_'))}
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', KDC_HD='0', KDC_THREADS='1',
               SNESRECOMP_LLE_BOUNCE=str(bounce), SNESRECOMP_RUN_FRAMES=str(frames),
               SNESRECOMP_APU_BEAM_ELAPSED='1', SNESRECOMP_APU_HANDOFF='1',
               SNESRECOMP_APU_ABSOLUTE_PREANCHOR='1')
    command = ['valgrind', '--tool=callgrind', f'--toggle-collect={FRAME}',
               '--callgrind-out-file=callgrind.out', str(host),
               '--no-launcher', '--rom', str(rom), '--dev-hole', 'normal:1:1']
    if scenario['script']:
        (case / 'input.script').write_text(scenario['script'])
        command += ['--script', 'input.script']
    if scenario['camera']:
        (case / 'camera.script').write_text(scenario['camera'])
        env['KDC_CAMERA_SCRIPT'] = 'camera.script'
    with (case / 'run.log').open('w') as log:
        subprocess.run(command, cwd=case, env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    if f'RUN_FRAMES reached after {frames} frames' not in (case / 'run.log').read_text(errors='replace'):
        raise RuntimeError(f'{case}: the host did not finish {frames} frames')
    with (case / 'callgrind.out').open() as profile:
        return parse_profile(profile)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executables', nargs='+', type=Path)
    parser.add_argument('--rom', type=Path, default=ROOT / "Kirby's Dream Course (USA).sfc")
    parser.add_argument('--scenario', choices=SCENARIOS, default='shot')
    parser.add_argument('--bounce', type=int, choices=(0, 1), default=1)
    parser.add_argument('--first', type=int, default=380)
    parser.add_argument('--last', type=int, default=500)
    parser.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) // 2))
    args = parser.parse_args()
    if not 0 < args.first < args.last <= SCENARIOS[args.scenario]['frames']:
        parser.error('need 0 < --first < --last, within the scenario')
    if not shutil.which('valgrind'):
        parser.error('needs valgrind')
    (ROOT / 'local').mkdir(exist_ok=True)
    output = Path(tempfile.mkdtemp(prefix='guest-count-', dir=ROOT / 'local'))
    print(output, flush=True)

    with ThreadPoolExecutor(args.jobs) as pool:
        runs = [[pool.submit(measure, executable.resolve(strict=True), args.rom.resolve(strict=True),
                             SCENARIOS[args.scenario], args.bounce, frames, output / f'{number}-{frames}')
                 for frames in (args.first, args.last)]
                for number, executable in enumerate(args.executables)]
        for executable, (start, end) in zip(args.executables, runs):
            start, end = start.result(), end.result()

            def per_frame(read):
                return (read(end) - read(start)) / (args.last - args.first)

            total = per_frame(lambda run: run[0])
            audio = per_frame(lambda run: run[2].get('apu_runToGuestCycle', 0))
            opcodes = per_frame(lambda run: run[1].get('interp816_runOpcode', 0))
            print(f'{executable}: {total:,.0f} host instructions per guest frame, of which '
                  f'{audio:,.0f} audio and {total - audio:,.0f} other; '
                  f'{opcodes:,.0f} interpreted 65816 instructions')


if __name__ == '__main__':
    main()
