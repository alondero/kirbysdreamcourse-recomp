"""Write src/offscreen_names.h and src/offscreen_entries.h.

The units in KDC_OFFSCREEN_UNITS (CMakeLists.txt) are compiled a second time for off-screen
runs. The first file renames what they export, so that both copies link into one program;
the second lists the PC of each routine. Run this after changing that list, a unit's exports
or an `hle_func` row. tests/test_offscreen.py checks that the files are current.
"""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
NOTE = '/* Written by tools/build_offscreen_names.py. */\n'


# offscreen.c's own version of a routine from a unit that is not compiled again.
OWN = ('KdcFlowPredictionLength',)


def units():
    text = (ROOT / 'CMakeLists.txt').read_text(encoding='utf-8')
    return re.search(r'set\(KDC_OFFSCREEN_UNITS\s+([^)]*)\)', text)[1].split()


def exports(source):
    """(routines, tables of routines, other constants) that a unit defines for others."""
    routines = re.findall(r'^RecompReturn (\w+)\(CpuState \*cpu\) \{', source, re.M)
    routines += re.findall(r'^(?:BLOCK|ENTRY)\((Kdc\w+),', source, re.M)
    tables = re.findall(r'^const KdcRoutine (kdc_\w+)_routines\[\]', source, re.M)
    others = re.findall(r'^const (?!KdcRoutine )\w+ (kdc_\w+)(?:\[\])?\s*=', source, re.M)
    return routines, tables, others


def addresses():
    """{routine: its PCs} from the recompiler configuration and the recovered entries."""
    found = {}
    for config in sorted((ROOT / 'recomp').glob('bank*.cfg')):
        for pc, name in re.findall(r'^hle_func\s+([0-9a-f]{4})\s+(\w+)',
                                   config.read_text(encoding='utf-8'), re.M):
            found.setdefault(name, set()).add(0x800000 | int(config.stem[4:], 16) << 16 | int(pc, 16))
    entries = (ROOT / 'src/recovered_entries.c').read_text(encoding='utf-8')
    for pc, name in re.findall(r'^    \{ 0x(\w{6}), \d, \w+, (\w+) \},', entries, re.M):
        found.setdefault(name, set()).add(int(pc, 16))
    for unit in sorted((ROOT / 'src').glob('decomp_*.c')):
        for pc, name in re.findall(r'^    \{ 0x(\w{6}), \d, [^,]+, (\w+),', unit.read_text(encoding='utf-8'), re.M):
            found.setdefault(name, set()).add(int(pc, 16))
    return found


def strays():
    """What off-screen units call straight in units that are not: it would reach the game."""
    ours, theirs, texts, local = set(OWN), set(), {}, {}
    for path in sorted((ROOT / 'src').glob('decomp_*.c')):
        unit, text = path.stem.removeprefix('decomp_'), path.read_text(encoding='utf-8')
        names = set(sum(exports(text), []))
        if unit in units():
            ours |= names
            # AT(Name) is an address, not a call.
            texts[unit] = re.sub(r'/\*.*?\*/|\bAT\(\w+\)', '', text, flags=re.S)
            local[unit] = set(re.findall(r'^static RecompReturn (\w+)\(', text, re.M))
        else:
            theirs |= names
    return sorted({name for unit, text in texts.items()
                   for name in set(re.findall(r'\b[A-Z]\w+', text)) & (theirs - ours - local[unit])})


def build():
    pcs = addresses()
    names, called, rows, table_rows = [], list(OWN), [], []
    for unit in units():
        routines, tables, others = exports((ROOT / f'src/decomp_{unit}.c').read_text(encoding='utf-8'))
        names += others
        called += routines
        rows += [f'ENTRY(0x{pc:06x}, {name})' for name in routines if name.startswith('Kdc')
                 for pc in sorted(pcs.get(name, ()))]
        for table in tables:
            names += [f'{table}_routines', f'{table}_routine_count']
            table_rows.append(f'TABLE({table})')
    rows += [f'ENTRY(0x{pc:06x}, {name})' for name in OWN for pc in sorted(pcs[name])]
    renames = [f'#define {name} Offscreen{name}' for name in sorted(set(names))]
    # A header may have been read, and its names declared, before this one.
    renames += [f'#define {name} Offscreen{name}\nRecompReturn {name}(CpuState *cpu);' for name in sorted(called)]
    # Those are called by address: recovered here or not, the runner knows what to do.
    renames += [f'#define {name} Offscreen{name}\nstatic inline RecompReturn {name}(CpuState *cpu) '
                f'{{ return KdcOffscreenCallBody(cpu, 0x{min(pcs[name]):06x}); }}' for name in strays()]
    return {
        'src/offscreen_names.h': NOTE + '#ifndef KDC_OFFSCREEN_NAMES_H\n#define KDC_OFFSCREEN_NAMES_H\n'
                                 + '\n'.join(renames) + '\n#endif\n',
        'src/offscreen_entries.h': NOTE + '\n'.join(rows + table_rows) + '\n',
    }


if __name__ == '__main__':
    for path, text in build().items():
        (ROOT / path).write_text(text, encoding='utf-8', newline='\n')
