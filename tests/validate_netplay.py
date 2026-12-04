"""Run two rollback-netplay peers over UDP loopback and compare their evidence.

This is a same-build smoke qualification, not cross-build qualification. The
framework intentionally rejects ordinary input scripts in a network session, so
this test validates the cold boot, identity/mod-set gate, boot digest and live
lockstep/rollback exchange rather than scripted menu entry.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import time


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('local/netplay-build-check'))
    parser.add_argument('--rom', type=Path, default=Path("Kirby's Dream Course (USA).sfc"))
    parser.add_argument('--out', type=Path, default=Path('local/netplay-validation'))
    parser.add_argument('--seconds', type=float, default=15.0)
    parser.add_argument('--port', type=int, default=19700)
    return parser.parse_args()


def main():
    args = parse_args()
    root = Path.cwd().resolve()
    build = args.build.resolve()
    rom = args.rom.resolve()
    out = (root / args.out).resolve() if not args.out.is_absolute() else args.out
    exe = build / ('KirbyDreamCourseRecomp.exe' if os.name == 'nt' else 'KirbyDreamCourseRecomp')
    if not exe.is_file():
        raise SystemExit(f'missing executable: {exe}')
    if not rom.is_file():
        raise SystemExit(f'missing ROM: {rom}')
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)

    processes = []
    logs = []
    try:
        for slot in (0, 1):
            folder = out / f'peer{slot}'
            folder.mkdir()
            log = (folder / 'game.log').open('w', encoding='utf-8', errors='replace')
            env = {key: value for key, value in os.environ.items()
                   if not key.startswith(('SNES_NET', 'SNES_RB', 'RNET_', 'SDL_'))}
            env.update({
                'SDL_VIDEODRIVER': 'dummy',
                'SDL_AUDIODRIVER': 'dummy',
                'SNES_NETPLAY': '1',
                'SNES_NET_SLOT': str(slot),
                'SNES_NET_SLOTS': '2',
                'SNES_NET_INPUT_PLAYER': str(slot),
                'SNES_NET_DELAY': '8',
                'SNES_NET_MODE': 'rollback',
                'SNES_RB_PREDICTION': '12',
                'SNES_NET_TRANSPORT': 'udp',
                'SNES_NET_SESSION_ID': '167',
                'SNES_NET_BIND': f'127.0.0.1:{args.port + slot}',
                'SNES_NET_PEER': f'127.0.0.1:{args.port + 1 - slot}',
                'RNET_SIM_LATENCY_MS': '20',
                'RNET_SIM_JITTER_MS': '5',
                'RNET_SIM_LOSS_PCT': '2',
                'RNET_SIM_SEED': str(100 + slot),
            })
            processes.append(subprocess.Popen([str(exe), str(rom)], cwd=folder, env=env,
                                              stdout=log, stderr=log))
            logs.append(log)
            time.sleep(0.4)
        time.sleep(args.seconds)
    finally:
        for process in processes:
            if process.poll() is None:
                process.kill()
        for process in processes:
            process.wait()
        for log in logs:
            log.close()

    texts = [(out / f'peer{slot}/game.log').read_text(errors='replace') for slot in (0, 1)]
    failures = []
    digests = []
    parts = []
    for slot, text in enumerate(texts):
        if 'peer identity matches' not in text:
            failures.append(f'peer{slot}: build/content identity was not accepted')
        if 'mod set' not in text or 'mismatch' in text:
            failures.append(f'peer{slot}: mod set was not accepted')
        match = re.search(r'RB boot digest agreed \(([0-9a-f]{8})\)', text)
        if not match:
            failures.append(f'peer{slot}: boot digest did not agree')
        else:
            digests.append(match.group(1))
        part = re.search(r'RB boot parts master=([0-9a-f]{8})', text)
        if part:
            parts.append(part.group(1))
        if 'INPUT desync' in text or 'boot_digest_mismatch' in text or 'mod_set_mismatch' in text:
            failures.append(f'peer{slot}: desynchronization or compatibility refusal logged')
        simulated = [int(value) for value in re.findall(r'\brunway sim=(\d+)', text)]
        if not simulated or max(simulated) < 300:
            failures.append(f'peer{slot}: rollback did not advance at least 300 synchronized ticks')
    if len(set(digests)) != 1 or len(set(parts)) != 1:
        failures.append(f'peers disagree: digests={digests} parts={parts}')

    for slot, text in enumerate(texts):
        simulated = [int(value) for value in re.findall(r'\brunway sim=(\d+)', text)]
        log_path = out / f'peer{slot}/game.log'
        print(f'peer{slot}: digest={digests[slot] if slot < len(digests) else "?"} '
              f'max_sim={max(simulated or [0])} log={log_path}')
    if failures:
        for failure in failures:
            print(f'FAIL: {failure}')
        raise SystemExit(1)
    print(f'PASS: two rollback peers agreed on boot digest {digests[0]} and ran without a logged desync')


if __name__ == '__main__':
    main()
