#!/usr/bin/env python3
"""Names the functions in recomp/symbols.toml and decompilation.toml after their C.

    python tools/name_inventory.py            # after adding, moving or renaming a routine
    python tools/name_inventory.py --check

The static inventory knows addresses only and calls a function KdcFn_80E445. Where maintained C
owns that address, both files use the C function's name (from build_routine_addresses.py), and
where the C owns it as a further entry of another routine, that routine's name and a number:
TaskSleep_entry2. What has no C keeps its address; docs/decompilation.md lists those entries.
"""
import argparse
from pathlib import Path
import re
import sys
import tomllib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.build_routine_addresses import routines          # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
SYMBOLS = ROOT / 'recomp/symbols.toml'
REPLACEMENTS = ROOT / 'decompilation.toml'

# What the vectors reach first, before the C takes over: it sets the processor's mode.
STARTS = {0x808000: 'ResetStart', 0x80819e: 'NmiStart'}
# Entries that the C reaches only by going on in the same function.
CONTINUED = {0x80f0e2: 'ResetHandler', 0x82ae60: 'CupFlyDepth', 0x83ac1d: 'StatusBarEnergy'}


def renames(symbols, replacements, book):
    """{name in the two files: name after the C}; book is {address: C function}."""
    address = {row['name']: row['bank'] << 16 | int(row['addr'], 16) for row in symbols['func']}
    named, inside = {}, {}
    for name, pc in address.items():
        if not name.startswith('I_'):
            named[name] = book.get(pc | 0x800000)
    for row in replacements['replacement']:
        for name in row.get('absorbs', []):
            inside[name] = row['symbol']
    result = {name: new for name, new in named.items() if new}
    for name, new in named.items():
        if new is None and address[name] in CONTINUED:
            inside[name] = CONTINUED[address[name]]
        elif new is None and name not in inside:
            result[name] = f'KdcFn_{address[name]:06X}'
    count = {}
    for name in sorted((n for n, new in named.items() if new is None and n in inside), key=address.get):
        owner = result.get(inside[name], inside[name])
        count[owner] = count.get(owner, 1) + 1
        result[name] = f'{owner}_entry{count[owner]}'
    if len(set(result.values())) != len(result):
        raise ValueError('two functions of the inventory would have one name')
    return result


def apply(text, names):
    """Replaces whole names inside strings: rows, `absorbs` lists and callers (Name@site:kind)."""
    return re.sub(r'(?<=")(\w+)(?=["@])', lambda match: names.get(match[1], match[1]), text)


def commented(root=ROOT):
    """{address: C function} for helpers inside a unit: their comment starts with the address."""
    found = {}
    for path in sorted((root / 'src').glob('decomp_*.c')):
        for bank, address, name in re.findall(
                r'^/\* \$(8[0-9A-F]):([0-9A-F]{4})\b(?:[^*]|\*(?!/))*\*/\n(?:static )?\w+ (\w+)\(',
                path.read_text(encoding='utf-8'), re.M):
            found[int(bank + address, 16)] = name
    return found


def build(root=ROOT):
    """{path: text} of the two files with current names."""
    texts = {path: path.read_text(encoding='utf-8') for path in (SYMBOLS, REPLACEMENTS)}
    book = STARTS | commented(root) | {address: name for rows in routines(root).values() for name, address in rows.items()}
    names = renames(tomllib.loads(texts[SYMBOLS]), tomllib.loads(texts[REPLACEMENTS]), book)
    return {path: apply(text, names) for path, text in texts.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--check', action='store_true')
    check = parser.parse_args().check
    for path, text in build().items():
        if text == path.read_text(encoding='utf-8'):
            continue
        if check:
            sys.exit(f'{path.name} has old names: run python tools/name_inventory.py')
        path.write_text(text, encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
