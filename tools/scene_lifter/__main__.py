import argparse
from pathlib import Path

from . import coverage, lift, write
from .ownership import ROOT


def main():
    parser = argparse.ArgumentParser(prog='python -m tools.scene_lifter',
                                     description='Write private C for the code no unit owns.')
    parser.add_argument('--rom', required=True, type=Path)
    parser.add_argument('--out', type=Path, help='directory for the generated C; keep it private')
    parser.add_argument('--coverage', action='store_true', help='update recomp/code_coverage.toml')
    args = parser.parse_args()
    if not args.out and not args.coverage:
        parser.error('nothing to do: give --out or --coverage')
    try:
        routines, files = lift(args.rom)
        if args.out:
            write(files, args.out)
        if args.coverage:
            (ROOT / 'recomp/code_coverage.toml').write_text(coverage(routines), encoding='utf-8', newline='\n')
    except (OSError, ValueError) as error:
        parser.exit(1, f'error: {error}\n')
    print(f'{len(routines.of)} instructions in {len(routines.code)} routines')


if __name__ == '__main__':
    main()
