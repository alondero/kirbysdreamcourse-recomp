"""Translate the game code that no hand-written unit owns into structured C.

    python -m tools.scene_lifter --rom ROM --out DIRECTORY

The output is generated game source: tools/setup.py writes it below local/ and
compiles it there, and it must never be committed. docs/scene-lifter.md explains
the stages:

    rom        opcodes, operands, reading the image
    ownership  what src/decomp_*.c already recovers
    code_map   follow control flow from every known entry; widths per instruction
    routines   divide the unowned instructions into routines
    structure  one routine as C: loops, conditions, waits, idioms
    emit       files, tables of entry points, task services
"""
from pathlib import Path

from .code_map import CodeMap
from .emit import sources
from .ownership import Ownership
from .rom import Rom
from .routines import Routines


def lift(rom):
    """(Routines, {file name: text})."""
    ownership = Ownership()
    routines = Routines(CodeMap(Rom(rom), ownership), ownership)
    return routines, sources(routines, ownership)


def write(files, directory):
    """Replace the generated files of `directory`, touching only those that changed."""
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    for old in [*directory.glob('scene_*.c'), *directory.glob('scenes.h')]:
        if old.name not in files:
            old.unlink()
    for name, text in files.items():
        path = directory / name
        if not path.is_file() or path.read_text(encoding='utf-8') != text:
            path.write_text(text, encoding='utf-8', newline='\n')


def coverage(routines):
    """recomp/code_coverage.toml: how much code each tier has, by bank. No ROM content."""
    from .routines import MODE_SHELL
    tiers = ('maintained', 'lifted', 'interpreted')
    banks = {}
    for pc in routines.map.widths:
        tier = 'interpreted' if pc in MODE_SHELL or routines.decode(pc).mn == 'BRK' else \
            'maintained' if pc in routines.owned or routines.of.get(pc) in routines.maintained else 'lifted'
        counts = banks.setdefault(pc >> 16, {name: [0, 0] for name in tiers})
        counts[tier][0] += 1
        counts[tier][1] += routines.decode(pc).size
    lines = ['# Written by `python -m tools.scene_lifter --coverage`. Do not edit.',
             '# {bank: [instructions, bytes]} of all code that the lifter finds: in maintained source',
             '# (src/decomp_*.c), lifted to private C at build time, or only interpreted.']
    for tier in tiers:
        lines += ['', f'[{tier}]']
        lines += [f'"{bank:02x}" = [{counts[tier][0]}, {counts[tier][1]}]'
                  for bank, counts in sorted(banks.items()) if counts[tier][0]]
    return '\n'.join(lines) + '\n'
