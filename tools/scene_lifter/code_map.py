"""Find every instruction of the game and the register widths it runs with.

The walk starts at the task table, the hand-written units, the direct calls in the
symbol inventory and recomp/scene_entries.txt. It follows branches, jumps, calls and
jump tables, carries M and X along, and takes the widths behind a call from the
callee's returns, repeating until those are stable."""
from .ownership import ROOT

TASK_TABLE = 0x80ed3a                 # {word PC, bank, priority} per task type
# Bytes of operands behind a JSR to a task service in RAM.
SERVICE_OPERANDS = {0x1018: 1, 0x1030: 2, 0x105e: 4, 0x1084: 3, 0x10a3: 3, 0x10c2: 3, 0x10e7: 4,
                    0x1104: 9, 0x1151: 0, 0x116a: 6, 0x119d: 6, 0x11d6: 6}
# {low word of a callback in the task's fields: its bank}
CALLBACK_FIELDS = {0x509c: 0x511c, 0x519c: 0x521c, 0x641c: 0x649c}
# $83:92BC stores a callback in the bank that the field already holds.
CALLBACKS_IN_OWN_BANK = {0x8392bc}
# Entries with other widths than the usual 16-bit registers.
ENTRY_WIDTHS = {0x80ff00: (1, 1), 0x808250: (0, 1), 0x808216: (0, 1)}
# The entries of jump tables whose bound is not a CMP before the jump.
TABLE_SIZES = {0x80959f: 8, 0x809589: 0x3d}
# $80:8866 saves P and returns through an address it computes ($80:887F).
RETURN_WIDTHS = {(0x808860, 0, 0): {(0, 0)}, (0x808866, 0, 0): {(0, 0)},
                 (0x808860, 1, 0): {(1, 0)}}
# A crash guard and a table bound reach these data bytes.
NOT_CODE = {0x859900, 0x83ffff}
STOPS = {'BRK', 'COP', 'STP', 'WDM'}
RETURNS = {'RTS', 'RTL', 'RTI'}


def is_service(ins):
    return ins.mn == 'JSR' and ins.mode == 'abs' and ins.arg & 0xffff in SERVICE_OPERANDS


def after(ins):
    """The instruction that runs behind a call, past inline operands."""
    return ins.next + (SERVICE_OPERANDS[ins.arg & 0xffff] if is_service(ins) else 0)


class CodeMap:
    def __init__(self, rom, ownership):
        self.rom = rom
        self.owned = ownership.code
        self.tasks = self._task_types()
        self.listed = {int(line.replace(':', ''), 16)
                       for line in (ROOT / 'recomp/scene_entries.txt').read_text(encoding='utf-8').split()
                       if len(line) == 7 and line[2] == ':'}
        self.entries = {pc: widths for pc, widths in ownership.inventory.items()}
        for pc in sorted(self.listed | self.tasks):
            self.entries.setdefault(pc, (0, 0))
        self.entries.update(ENTRY_WIDTHS)
        self.widths = {}              # {PC of every instruction: (M, X)}
        self.tables = {}              # {PC of an indirect jump: its targets}
        self.callbacks = set()
        self._decoded = {}
        returns = {}
        while True:
            before = dict(returns)
            traces = self._explore(returns)
            if returns == before:
                break
        for trace in traces:
            for pc, m, x in trace:
                if self.widths.get(pc) != (0, 0) and (pc not in self.widths or (m, x) == (0, 0)):
                    self.widths[pc] = m, x
        for pc in NOT_CODE:
            self.widths.pop(pc, None)
        self.tables = {pc: [target for target in targets if target in self.widths]
                       for pc, targets in self.tables.items()}

    def decode(self, pc):
        ins = self._decoded.get(pc)
        if not ins:
            ins = self._decoded[pc] = self.rom.decode(pc, *self.widths[pc])
        return ins

    def _task_types(self):
        types, at = set(), TASK_TABLE
        while True:
            pc = self.rom.bytes(at, 3)
            if not (0x80 <= pc >> 16 <= 0x87 and pc & 0x8000 and
                    self.rom.byte(at + 3) in (0, 2, 4, 6, 8)):
                return types
            types.add(pc)
            at += 4

    def _table(self, site, base):
        """The words at `base`: as many as the CMP before the jump allows, or up to the
        first address they point at."""
        bank = site & 0xff0000
        count = TABLE_SIZES.get(site) or self._bound(site)
        if count and count < 0x200:
            return [bank | self.rom.word(bank | base + 2 * k) for k in range(count)]
        targets, at, end = [], base, 0x10000
        while at < end:
            target = self.rom.word(bank | at)
            if target < 0x8000 or base - target > 0x900:
                break
            if target >= base:
                end = min(end, target)
            targets.append(bank | target)
            at += 2
        return targets

    def _bound(self, site):
        for back in range(4, 15):
            pc = site - back
            if self.rom.byte(pc) == 0xc9 and self.rom.byte(pc + 3) in (0xb0, 0x90):
                at = pc
                while at < site:
                    at = self.rom.decode(at, 0, 0).next
                if at == site:
                    return self.rom.word(pc + 1)
        return None

    def _explore(self, returns):
        """Walk every routine once. Updates `returns`: {(PC, M, X): widths at its returns}."""
        returns.update(RETURN_WIDTHS)
        walked = {}
        waiting = [(pc, *widths) for pc, widths in self.entries.items()]
        while waiting:
            entry = waiting.pop()
            if entry in walked or entry[0] & 0xffff < 0x8000:
                continue
            trace, exits, calls = self._walk(entry, returns)
            walked[entry] = trace
            if exits and entry not in RETURN_WIDTHS:
                returns[entry] = exits
            waiting += calls
            for callback in self._find_callbacks(trace):
                self.callbacks.add(callback)
                waiting.append((callback, 0, 0))
        return list(walked.values())

    def _walk(self, entry, returns):
        trace, exits, calls = {}, set(), []
        waiting = [(*entry, ())]
        while waiting:
            pc, m, x, saved = waiting.pop()
            if (pc, m, x) in trace or pc & 0xffff < 0x8000:
                continue
            ins = trace[pc, m, x] = self.rom.decode(pc, m, x)
            mn, mode, arg = ins.mn, ins.mode, ins.arg
            if mn in ('REP', 'SEP'):
                m = int(mn == 'SEP') if arg & 0x20 else m
                x = int(mn == 'SEP') if arg & 0x10 else x
            elif mn == 'PHP':
                saved += ((m, x),)
            elif mn == 'PLP' and saved:
                (m, x), saved = saved[-1], saved[:-1]
            if mn in RETURNS:
                exits.add((m, x))
            elif mn in STOPS or mn == 'JML' or (mn == 'JMP' and mode == 'ind'):
                pass
            elif mn == 'JMP' and mode == 'indx':
                if arg >= 0x8000:
                    self.tables[pc] = self._table(pc, arg)
                    waiting += [(target, m, x, saved) for target in self.tables[pc]]
            elif mn in ('JMP', 'BRA', 'BRL'):
                waiting.append((arg | 0x800000, m, x, saved))
            elif is_service(ins):
                waiting.append((after(ins), m, x, saved))
            else:
                if mode == 'rel':
                    waiting.append((arg, m, x, saved))
                behind = {(m, x)}
                if mn in ('JSR', 'JSL') and mode == 'indx':
                    if arg >= 0x8000:
                        self.tables[pc] = self._table(pc, arg)
                        calls += [(target, m, x) for target in self.tables[pc]]
                elif mn in ('JSR', 'JSL'):
                    calls.append((arg | 0x800000, m, x))
                    behind = returns.get(calls[-1]) or behind
                waiting += [(ins.next, *widths, saved) for widths in behind]
        return trace, exits, calls

    def _find_callbacks(self, trace):
        """`LDA #word, STA field`, and the bank stored soon after."""
        for (pc, m, x), ins in trace.items():
            if m or ins.mn != 'LDA' or ins.mode != 'immm' or ins.arg < 0x8000:
                continue
            store = trace.get((ins.next, m, x))
            if not store or store.mn != 'STA' or store.arg not in CALLBACK_FIELDS:
                continue
            bank, value, at = pc >> 16, None, store.next
            for _ in range(5):
                step = trace.get((at, 0, 0))
                if not step or pc in CALLBACKS_IN_OWN_BANK:
                    break
                if step.mn == 'LDA' and step.mode == 'immm':
                    value = step.arg
                if step.mn == 'STA' and step.arg == CALLBACK_FIELDS[store.arg] and value is not None:
                    bank = value & 0xff | 0x80
                    break
                at = step.next
            yield bank << 16 | ins.arg
