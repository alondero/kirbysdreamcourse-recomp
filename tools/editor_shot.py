"""Drive the hole editor by control name and save what it draws. Needs no ROM.

  python tools/editor_shot.py "press Tee" "place 2 5" "state" "shot tee"
  python tools/editor_shot.py --width 256 "press tab 2" "shot narrow"

Actions run in order in a fresh editor:
  press NAME     click a control: a part ("Waddle Dee"), "tab 0".."tab 4", "hole 0",
                 "variant 3", menu, undo, redo, place, erase, hand, turn, fit, 3d, play,
                 "new course", close, exit (all names: KdcEditorUiFind in src/editor_ui.c)
  point NAME     move the pointer there without clicking
  place COL ROW  click a cell of the hole; "erase COL ROW" uses the right button
  type TEXT      typed characters; "key NAME" is undo, redo, save, rotate, raise,
                 lower, back, submit or orbit
  wait FRAMES    let animations finish
  state          print the hole's size, objects and whether it can be played
  shot NAME      write NAME.png

An action that cannot be done stops the run with exit code 1 and failure.png.
Course art needs the game cartridge: pass --rom to include it.
"""
import argparse
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tests.native import NativeTest
from tests.test_editor_ui import FRAMEWORK_SOURCES, SOURCES


def save_png(ppm, path):
    _, size, _, pixels = ppm.read_bytes().split(b'\n', 3)
    width, height = map(int, size.split())
    rows = b''.join(b'\0' + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' +
                     chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0)) +
                     chunk(b'IDAT', zlib.compress(rows, 6)) + chunk(b'IEND', b''))


def drive(actions, output, width=341, hole=None, rom=None):
    """Run the actions; returns the exit code and transcript."""
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        home = Path(directory).resolve()
        # The editor keeps its files beside the program.
        executable = NativeTest().build(home, ROOT / 'tools/editor_shot.c', *SOURCES,
                                        *FRAMEWORK_SOURCES, flags=['-O1', '-g'])
        if hole:
            shutil.copyfile(hole, home / 'hole-01.kdchole')
        (home / 'courses').mkdir()
        shots = home / 'shots'
        shots.mkdir()
        lines = []
        for action in actions:
            if action.startswith('shot '):
                name = action[len('shot '):]
                if not re.fullmatch(r'[A-Za-z0-9_-]+', name):
                    raise ValueError(f'Use letters, digits, - and _ for a picture name: {name}')
                action = f'shot {shots / name}.ppm'
            lines.append(action + '\n')
        result = subprocess.run(
            [str(executable), str(home / 'courses'), str(width), str(shots / 'failure.ppm'),
             str(Path(rom).resolve(strict=True)) if rom else ''],
            input=''.join(lines), cwd=home, capture_output=True, text=True, timeout=120)
        transcript = result.stdout + result.stderr
        for ppm in sorted(shots.glob('*.ppm')):
            picture = output / f'{ppm.stem}.png'
            save_png(ppm, picture)
            transcript = transcript.replace(str(ppm), str(picture))
            if ppm.stem == 'failure':
                transcript += f'See {picture}\n'
        return result.returncode, transcript


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('actions', nargs='+')
    parser.add_argument('--width', type=int, default=341,
                        help='frame width: 256 is 4:3, 341 (default) is 16:9')
    parser.add_argument('--hole', type=Path, help='open this .kdchole file as hole 0')
    parser.add_argument('--rom', type=Path, help='verified USA ROM, for course art')
    parser.add_argument('--output', type=Path, default=ROOT / 'local/editor-shots')
    args = parser.parse_args()
    if not 256 <= args.width <= 1024:
        parser.error('--width must be between 256 and 1024')
    try:
        code, transcript = drive(args.actions, args.output.resolve(), args.width, args.hole, args.rom)
    except (AssertionError, OSError, ValueError, unittest.SkipTest) as error:
        parser.exit(1, f'error: {error}\n')
    print(transcript, end='')
    return code


if __name__ == '__main__':
    raise SystemExit(main())
