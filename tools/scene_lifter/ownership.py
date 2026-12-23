"""What the hand-written units already recover.

tests/decomp_guest_units_test.c lists the byte ranges it proves instruction by
instruction, decompilation.toml the symbols a source file replaces, and recomp/*.cfg
the routines that compiled code can call by address."""
import re
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def _hex(text):
    return int(text, 16)


def _proven_ranges():
    source = (ROOT / 'tests/decomp_guest_units_test.c').read_text(encoding='utf-8')

    def table(start):
        at = source.index(start)
        return source[at:source.index('\n};', at)]

    for line in table('const Unit kUnits[] = ').split('\n'):
        unit = re.match(r'\s*\{ "[^"]+", 0x([0-9a-f]{6}), \d, \w+, \w+,(.*)', line)
        if unit:
            bank = _hex(unit[1]) & 0xff0000
            for start, end in re.findall(r'0x([0-9a-f]{4,5}), 0x([0-9a-f]{4,5})', unit[2]):
                yield bank | _hex(start), bank | _hex(end)
    for start, end in re.findall(r'\{ 0x([0-9a-f]{4}), 0x([0-9a-f]{4}) \}', table('kFloorCode')):
        yield 0x820000 | _hex(start), 0x820000 | _hex(end)
    for start, end in re.findall(r'\{ 0x([0-9a-f]{6}), 0x([0-9a-f]{6}) \}', table('} kAimGroups')):
        yield _hex(start), _hex(end)


class Ownership:
    def __init__(self):
        self.code = set()                 # every owned byte
        for start, end in _proven_ranges():
            self.code.update(range(start, end))
        inventory = tomllib.loads((ROOT / 'recomp/symbols.toml').read_text(encoding='utf-8-sig'))
        replaced = set()
        for unit in tomllib.loads((ROOT / 'decompilation.toml').read_text(
                encoding='utf-8-sig'))['replacement']:
            replaced |= {unit['symbol'], *unit.get('absorbs', [])}
        # Inventory entries worth following: {PC: (M, X) at the entry}.
        self.inventory = {}
        for symbol in inventory['func']:
            bank = (symbol.get('bank', 0) | 0x80) << 16
            pc = bank | _hex(symbol['addr'])
            if symbol['name'] in replaced:
                self.inventory[pc] = symbol['entry_m'], symbol['entry_x']
                for ran in symbol['ranges']:
                    start, end = ran.split(':')[0].split('..')
                    self.code.update(range(bank | _hex(start), bank + _hex(end)))
            elif symbol['entry_class'] == 'direct-call' and symbol['name'] not in ('I_NMI', 'I_RESET'):
                self.inventory.setdefault(pc, (0, 0))
        self.callable = {}                # PC: C function, reached by JslGuest and JsrGuest
        for config in sorted((ROOT / 'recomp').glob('bank*.cfg')):
            bank = (_hex(config.stem[4:]) | 0x80) << 16
            for address, name in re.findall(r'^hle_func\s+([0-9a-f]{4})\s+(\w+)',
                                            config.read_text(encoding='utf-8'), re.M):
                self.callable[bank | _hex(address)] = name
        self.registered = set()           # PCs at which the interpreter enters owned code
        for source in [*sorted((ROOT / 'src').glob('decomp_*.c')), ROOT / 'src/recovered_entries.c']:
            self.registered.update(map(_hex, re.findall(
                r'(?:\{ ?|X\()0x(8[0-7][0-9a-f]{4}), ?[23],', source.read_text(encoding='utf-8'))))
