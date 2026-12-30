#!/usr/bin/env python3
"""Writes src/decomp_routines.h: where in the ROM each recovered routine belongs.

    python tools/build_routine_addresses.py           # after adding, moving or renaming a routine
    python tools/build_routine_addresses.py --check

The addresses come from the places that already state them: the KdcRoutine tables, the X()
lists of the older units, src/recovered_entries.c and the hle_func rows of recomp/bank*.cfg.
"""
import argparse
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / 'src/decomp_routines.h'

NOTE = '''/* Written by tools/build_routine_addresses.py; do not edit.
 *
 * The original address of every recovered routine, under the name of its C function. Code
 * that needs one, to call the routine or to hand it to a task, says AT(TaskSleep). A macro that
 * takes a routine writes AT_##routine itself: offscreen_names.h renames plain names. */
'''


# Two functions for one address on purpose, {address: (its name, the other)}: the other is what the
# interpreter enters through src/recovered_entries.c, around the first.
SECOND_NAMES = {
    0x81899f: ('KdcHleBallGravity', 'KdcHleBallGravityJump'),
    0x82b1ca: ('KdcHleCourseCollisionLoad', 'KdcFlowLoadMapCollision'),
}


def routines(root=ROOT):
    """{file name: {C function: address}}, one name for each address."""
    found, taken = {}, {}

    def add(path, name, address):
        first = taken.get(address)
        if first == name or first and SECOND_NAMES.get(address) == (first, name):
            return
        if first:
            raise ValueError(f'{path.name}: ${address:06X} is {name} here and {first} elsewhere')
        if any(name in names for names in found.values()):
            raise ValueError(f'{path.name}: {name} has two addresses')
        taken[address] = name
        found.setdefault(path.name, {})[name] = address

    units = sorted((root / 'src').glob('decomp_*.c'))
    sources = {path: path.read_text(encoding='utf-8') for path in units}
    for path, source in sources.items():
        for table in re.findall(r'^const KdcRoutine \w+\[\] = \{\n(.*?)^\};', source, re.M | re.S):
            for address, name in re.findall(r'^    \{ 0x([0-9a-f]{6}), \d, \w+, (\w+),', table, re.M):
                add(path, name, int(address, 16))
        for address, name in re.findall(r'^    SERVICE\(bank, 0x([0-9a-f]{6}), 0x[0-9a-f]{4}, \d, (\w+)\)',
                                        source, re.M):
            add(path, name, int(address, 16))
    defined = {name: path for path, source in sources.items()
               for name in re.findall(r'^RecompReturn (\w+)\(CpuState \*cpu\)', source, re.M)}
    outside = [(int(config.stem[4:], 16) << 16 | 0x800000 | int(address, 16), name)
               for config in sorted((root / 'recomp').glob('bank*.cfg'))
               for address, name in re.findall(r'^hle_func\s+([0-9a-f]{4})\s+(\w+)',
                                               config.read_text(encoding='utf-8'), re.M)]
    entries = (root / 'src/recovered_entries.c').read_text(encoding='utf-8')
    outside += [(int(address, 16), name) for address, name in re.findall(
        r'^    \{ 0x([0-9a-f]{6}), \d, \w+, (\w+) \}', entries, re.M)]
    for address, name in outside:
        add(defined.get(name, root / 'src/recovered_entries.c'), name, address)
    for path, source in sources.items():
        for address, name in re.findall(r'^    X\(0x([0-9a-f]{6}), \d, (\w+)\)', source, re.M):
            add(path, name, int(address, 16))
    return found


def header(root=ROOT):
    lines = [NOTE + '#ifndef KDC_DECOMP_ROUTINES_H', '#define KDC_DECOMP_ROUTINES_H', '',
             '#define AT(routine) AT_##routine', '', 'enum {']
    for name, rows in sorted(routines(root).items()):
        lines += [f'    /* {name} */',
                  *(f'    AT_{routine} = 0x{address:06x},'
                    for routine, address in sorted(rows.items(), key=lambda row: row[1])), '']
    lines[-1] = '};'
    return '\n'.join([*lines, '', '#endif', ''])


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--check', action='store_true')
    text = header()
    if parser.parse_args().check:
        if not HEADER.is_file() or HEADER.read_text(encoding='utf-8') != text:
            sys.exit('src/decomp_routines.h is stale: run python tools/build_routine_addresses.py')
    else:
        HEADER.write_text(text, encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
