"""What the hand-written units already recover.

tests/decomp_guest_units_test.c lists the byte ranges it proves instruction by
instruction, decompilation.toml the symbols a source file replaces, and recomp/*.cfg
the routines that compiled code can call by address.

A maintained scene unit is a src/decomp_*.c with a KdcRoutine table. Its routines are not
opaque like those of the other units: the lifter still follows their code, which tells it
where they wait and what tests/test_scene_lifter.py must reach, but writes no C for them."""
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


def maintained_scenes():
    """[(unit, path, {PC: (frame size, C function)})] of the KdcRoutine tables in src/."""
    for path in sorted((ROOT / 'src').glob('decomp_*.c')):
        source = path.read_text(encoding='utf-8')
        tables = re.findall(r'^const KdcRoutine kdc_(\w+)_routines\[\] = \{\n(.*?)^\};', source, re.M | re.S)
        # CMakeLists.txt compiles every file with such a line, so none may be left out here.
        if len(tables) != len(re.findall(r'^const KdcRoutine ', source, re.M)):
            raise ValueError(f'{path.name}: a KdcRoutine table is not readable')
        for unit, table in tables:
            rows = re.findall(r'^    \{ 0x([0-9a-f]{6}), (\d), \w+, (\w+),', table, re.M)
            if len(rows) != len(re.findall(r'^ *\{', table, re.M)):
                raise ValueError(f'{path.name}: a row of kdc_{unit}_routines is not readable')
            # The task services run from RAM and are listed by the PC they are copied from too.
            rows += re.findall(r'^    SERVICE\(bank, 0x([0-9a-f]{6}), 0x[0-9a-f]{4}, (\d), (\w+)\)', source, re.M)
            yield unit, path, {_hex(pc): (int(size), name) for pc, size, name in rows}


class Ownership:
    def __init__(self):
        self.scene_units, self.scene_sources, self.maintained = [], [], {}
        self.maintained_frames = {}       # {PC: frame size that its table states}
        for unit, path, rows in maintained_scenes():
            self.scene_units.append(unit)
            self.scene_sources.append(path)
            if self.maintained.keys() & rows.keys():
                raise ValueError(f'{path.name} lists a routine that another unit has')
            self.maintained.update({pc: name for pc, (_, name) in rows.items()})
            self.maintained_frames.update({pc: size for pc, (size, _) in rows.items()})
        scene_paths = {path.relative_to(ROOT).as_posix() for path in self.scene_sources}
        self.code = set()                 # every owned byte
        for start, end in _proven_ranges():
            self.code.update(range(start, end))
        inventory = tomllib.loads((ROOT / 'recomp/symbols.toml').read_text(encoding='utf-8-sig'))
        replaced, traced = set(), set()
        for unit in tomllib.loads((ROOT / 'decompilation.toml').read_text(
                encoding='utf-8-sig'))['replacement']:
            symbols = {unit['symbol'], *unit.get('absorbs', [])}
            replaced |= symbols
            if unit['source'] in scene_paths:
                traced |= symbols
        # Inventory entries worth following: {PC: (M, X) at the entry}.
        self.inventory = {}
        for symbol in inventory['func']:
            bank = (symbol.get('bank', 0) | 0x80) << 16
            pc = bank | _hex(symbol['addr'])
            if symbol['name'] in traced and pc not in self.maintained:
                continue                  # part of a routine that the walk finds; no entry
            if symbol['name'] in replaced:
                self.inventory[pc] = symbol['entry_m'], symbol['entry_x']
                if symbol['name'] in traced:
                    continue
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
        self.frames = {}                  # {PC of a hand-written routine: bytes its return pops}
        self.registered = set()           # PCs at which the interpreter enters owned code
        for source in [*sorted((ROOT / 'src').glob('decomp_*.c')), ROOT / 'src/recovered_entries.c']:
            for pc, size in re.findall(r'(?:\{ ?|X\()0x(8[0-7][0-9a-f]{4}), ?([23]),',
                                       source.read_text(encoding='utf-8')):
                self.registered.add(_hex(pc))
                self._state_frame(_hex(pc), int(size))
        # The oracle runs these against the original, which has to pop that many bytes.
        oracle = (ROOT / 'tests/decomp_guest_units_test.c').read_text(encoding='utf-8')
        for pc, size in re.findall(r'^\s*\{ "[^"]+", 0x([0-9a-f]{6}), ([23]),', oracle, re.M):
            self._state_frame(_hex(pc), int(size))

    def _state_frame(self, pc, size):
        if self.frames.setdefault(pc, size) != size:
            raise ValueError(f'Two tables give ${pc:06X} different frame sizes')
