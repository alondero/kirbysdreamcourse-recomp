"""Write the lifted routines: one C file per part of a bank, each with a table of the
PCs at which its routines can be entered, and a header for what crosses files."""
import re
import textwrap
import tomllib

from .ownership import ROOT
from .structure import Structure, pc16

INSTRUCTIONS_PER_FILE = 2600
COPYRIGHT_NOTE = ('Generated from the ROM by tools/scene_lifter. '
                  'Do not edit, publish or commit this file.')
# {service: (PC in ROM, PC in RAM, operands)}; $80:E67F copies them.
SERVICES = {
    'Clone': (0x80e732, 0x1018, "Clone the running task. Operand: the clone's number."),
    'ShowFrame': (0x80e78d, 0x1030, 'Show a picture ($FF: none), then sleep. Operands: picture, frames.'),
    'Place': (0x80e7bb, 0x105e, 'Operands: X, Y. Clears the fractions.'),
    'Head': (0x80e7e1, 0x1084, 'Operands: heading, turn.'),
    'Run': (0x80e800, 0x10a3, 'Operands: speed, acceleration.'),
    'Pulled': (0x80e81f, 0x10c2, 'Operands: heading of the pull, pull. It starts from rest.'),
    'Drift': (0x80e844, 0x10e7, 'Operands: X and Y of a constant velocity.'),
    'MovePulled': (0x80e861, 0x1104, 'Operands: those of Head, Run and Pulled.'),
    'Halt': (0x80e8ae, 0x1151, 'Clear heading, speed and pull.'),
    'Move': (0x80e8c7, 0x116a, 'Operands: those of Head and Run.'),
    'HeadPulled': (0x80e8fa, 0x119d, 'Operands: those of Head and Pulled.'),
    'RunPulled': (0x80e933, 0x11d6, 'Operands: those of Run and Pulled.'),
}
SERVICE_ROM_PCS = {entry[0] for entry in SERVICES.values()}


class Names:
    """Names that recomp/scene_names.toml gives; everything else keeps its address."""

    def __init__(self, tasks, maintained):
        table = tomllib.loads((ROOT / 'recomp/scene_names.toml').read_text(encoding='utf-8'))
        self.tasks = tasks
        self.routines = {int(pc.replace(':', ''), 16): name for pc, name in table['routine'].items()}
        doubled = maintained.keys() & self.routines.keys()
        if doubled:
            raise ValueError(f'recomp/scene_names.toml names maintained routines: {sorted(map(hex, doubled))}')
        self.routines.update(maintained)
        self.notes = {int(pc.replace(':', ''), 16): note for pc, note in table['note'].items()}
        self.memory_names = {address: name for name, address in table['memory'].items()}
        self.page_names = {offset: name for name, offset in table['direct_page'].items()}
        for names in (table['routine'].values(), [*table['memory'], *table['direct_page']]):
            if len(set(names)) != len(names):
                raise ValueError('recomp/scene_names.toml uses a name twice')

    def known(self, pc):
        return self.routines.get(pc)

    def routine(self, pc):
        return self.routines.get(pc) or f'{"Task" if pc in self.tasks else "Routine"}_{pc:06x}'

    def memory(self, address, far=False):
        name = self.memory_names.get(address)
        return name or f'0x{address:0{6 if far else 4 if address > 0xff else 2}x}'

    def direct_page(self, offset):
        return self.page_names.get(offset) or f'0x{offset:02x}'


class Unit:
    """One output file."""

    def __init__(self, name, heads, routines, public, tails):
        self.name, self.heads = name, heads
        self.calls = {head: set() for head in heads}     # calls within the file
        self._public, self._tails = public, tails
        inside = set(heads)
        self._reaches = {head: {to for pc in routines.code[head] for to in routines.successors(pc)
                                if to in inside and to != head} for head in heads}

    def is_public(self, head):
        return head in self._public

    def note_call(self, caller, callee):
        (self.calls[caller] if callee in self.calls else self._public).add(callee)

    def note_tail(self, name):
        self._tails.add(name)

    def is_below(self, caller, callee):
        """In this file, and never continuing at the caller again: a direct C tail call
        cannot then recurse without bound."""
        if callee not in self.calls:
            return False
        seen, waiting = set(), [callee]
        while waiting:
            at = waiting.pop()
            if at == caller:
                return False
            if at not in seen:
                seen.add(at)
                waiting += self._reaches[at]
        return True


def _divide(routines):
    """[(file name, heads)]: consecutive routines of one bank."""
    files = []
    for bank in sorted({head >> 16 for head in routines.code}):
        part, size, number = [], 0, 0
        for head in sorted(head for head in routines.code if head >> 16 == bank):
            if head in SERVICE_ROM_PCS or head in routines.maintained:
                continue
            if size > INSTRUCTIONS_PER_FILE:
                files.append((f'bank{bank:02x}_{number}', part))
                part, size, number = [], 0, number + 1
            part.append(head)
            size += len(routines.code[head])
        files.append((f'bank{bank:02x}_{number}', part))
    return files


def _comment(head, note):
    text = f'${head >> 16:X}:{head & 0xffff:04X}.' + (f' {note}' if note else '')
    lines = textwrap.wrap(text, 86)
    return ['/* ' + '\n * '.join(lines) + ' */']


def _table_entry(routines, head, structure, name, registered):
    # The return addresses that begin another entry are registered as that entry.
    resumes = [pc for pc in sorted(structure.resumes)
               if pc not in routines.code and pc not in registered]
    status = routines.status(head)
    line = f'    {{ 0x{head:06x}, {routines.frame_size(head)}, {hex(status) if status else 0}, {name}, '
    if not resumes:
        return [line + 'NULL },']
    lines, line = [], line + 'RESUMES('
    for pc in resumes:
        status = routines.status(pc)
        item = pc16(pc) if not status else f'WITH_STATUS({pc16(pc)}, {hex(status)})'
        item += (', ' if pc != resumes[-1] else ') },')
        if len(line + item) > 100:
            lines.append(line.rstrip())
            line = '        '
        line += item
    return [*lines, line]


def _unit_source(unit, routines, names, structures, registered):
    lines = [f'/* {COPYRIGHT_NOTE} */', '#include "decomp_scene_ops.h"', '#include "scenes.h"', '']
    order = {head: k for k, head in enumerate(unit.heads)}
    early = {callee for caller, callees in unit.calls.items() for callee in callees
             if order[callee] >= order[caller] and not unit.is_public(callee)}
    lines += [f'static RecompReturn {names.routine(head)}(CpuState *cpu);' for head in sorted(early)]
    for head in unit.heads:
        lines += ['', *_comment(head, names.notes.get(head)), *structures[head][1]]
    lines += ['', f'const KdcRoutine kdc_{unit.name}_routines[] = {{']
    for head in unit.heads:
        lines += _table_entry(routines, head, structures[head][0], names.routine(head), registered)
    return lines + ['};', f'const unsigned kdc_{unit.name}_routine_count =',
                    f'    sizeof(kdc_{unit.name}_routines) / sizeof(kdc_{unit.name}_routines[0]);']


def _services_source(routines, names):
    lines = textwrap.dedent(f'''\
        /* {COPYRIGHT_NOTE}
         *
         * Task services. The boot code copies them to RAM, where a JSR reaches them from
         * every bank with task code. Each takes its operands from the bytes behind the call
         * and returns behind those. The PCs are those in RAM, where the processor fetches
         * them. A speed is a fraction byte and a signed word. */
        #include "decomp_scene_ops.h"
        #include "scenes.h"''').split('\n')
    for name, (head, ram, note) in SERVICES.items():
        unit = Unit('task_services', [head], routines, set(), set())
        source = '\n'.join(Structure(routines, unit, names, head).render())
        move = ram - (head & 0xffff)
        source = re.sub(r'\(cpu, 0x(e[789][0-9a-f]{2})\b',
                        lambda at: f'(cpu, 0x{int(at[1], 16) + move:04x}', source)
        source = source.replace(names.routine(head), 'Service' + name)
        lines += ['', f'/* $80:{head & 0xffff:04X}, at ${ram:04X}. {note} */', source]
    lines += ['', 'GuestBody const kdc_task_service_bodies[] = {',
              *(f'    Service{name},' for name in SERVICES), '};', '', '#define SERVICES(bank) \\']
    lines += [f'    {{ (bank) << 16 | 0x{ram:04x}, {routines.frame_size(head)}, 0, Service{name}, NULL }}, \\'
              for name, (head, ram, _) in SERVICES.items()]
    return lines + ['', 'const KdcRoutine kdc_task_services_routines[] = {',
                    '    SERVICES(0x83u) SERVICES(0x84u) SERVICES(0x85u) SERVICES(0x86u)', '};',
                    'const unsigned kdc_task_services_routine_count =',
                    '    sizeof(kdc_task_services_routines) / sizeof(kdc_task_services_routines[0]);']


def _without_comments(source):
    """C source with its comments, and the contents of its strings, left out."""
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"',
                  lambda match: '""' if match[0][0] == '"' else ' ', source, flags=re.S)


def _define(head, rows):
    """The lines of a macro with one row per line."""
    lines = [head, *(f'    {row}' for row in rows)]
    return [f'{line} \\' for line in lines[:-1]] + lines[-1:]


def _called_from(paths, routines, names):
    """The lifted routines that maintained scene units mention, and the older units that
    they continue in."""
    source = '\n'.join(_without_comments(path.read_text(encoding='utf-8')) for path in paths)
    words = set(re.findall(r'\b\w+\b', source))
    ends = set(re.findall(r'\breturn (\w+)\(cpu\);', source))
    ends |= set(re.findall(r'\bJmlBody\(cpu, 0x\w+, (\w+)\)', source))
    public = {head for head in routines.code
              if head not in routines.maintained and names.routine(head) in words}
    return public, {name for name in routines.callable_units.values() if name in ends}


def sources(routines, ownership):
    """{file name: text} of all generated files."""
    registered = ownership.registered
    names = Names(routines.tasks, routines.maintained)
    public, tails = _called_from(ownership.scene_sources, routines, names)
    units = [Unit(name, heads, routines, public, tails) for name, heads in _divide(routines) if heads]
    structures = {}
    for _ in range(2):                # the first pass finds what other files call
        for unit in units:
            for head in unit.heads:
                structure = Structure(routines, unit, names, head)
                structures[head] = structure, structure.render()
    files = {f'scene_{unit.name}.c': _unit_source(unit, routines, names, structures, registered)
             for unit in units}
    tables = [*(unit.name for unit in units), *ownership.scene_units]
    if 'task_services' not in tables:
        files['scene_task_services.c'] = _services_source(routines, names)
        tables.insert(0, 'task_services')
    header = [f'/* {COPYRIGHT_NOTE} */', '#ifndef KDC_SCENES_H', '#define KDC_SCENES_H', '',
              '#include "decomp_scene_ops.h"', '']
    memory = sorted([*names.memory_names.items(), *names.page_names.items()])
    if memory:
        header += ['/* Named in recomp/scene_names.toml. */', 'enum {',
                   *(f'    {name} = 0x{address:x},' for address, name in memory), '};', '']
    header += ['/* Called from other files. */',
              *(f'RecompReturn {names.routine(head)}(CpuState *cpu);' for head in sorted(public)), '',
              '/* Hand-written routines that lifted code continues at. */',
              *_define('#define KDC_SCENE_TAILS(X)',
                       [f'X({name}, 0x{pc:06x})' for pc, name in sorted(routines.callable_units.items())
                        if name in tails]), '',
              '#define KDC_DECLARE_TAIL(name, pc) RecompReturn name(CpuState *cpu);',
              'KDC_SCENE_TAILS(KDC_DECLARE_TAIL)', '', '#endif']
    index = [f'/* {COPYRIGHT_NOTE} */', '#include "scene_entries.h"', '']
    index += [f'extern const KdcRoutine kdc_{name}_routines[];\nextern const unsigned '
              f'kdc_{name}_routine_count;' for name in tables]
    index += ['', 'const KdcSceneUnit kdc_scene_units[] = {',
              *(f'    {{ kdc_{name}_routines, &kdc_{name}_routine_count }},' for name in tables), '};',
              'const unsigned kdc_scene_unit_count = sizeof(kdc_scene_units) / sizeof(kdc_scene_units[0]);']
    files['scenes.h'], files['scene_units.c'] = header, index
    return {name: '\n'.join(lines) + '\n' for name, lines in files.items()}
