"""Divide the instructions that no hand-written unit owns into routines.

A routine starts wherever something can enter: a call, a task type, a callback, a
jump table, or a way out of owned code. Code that two routines share becomes a
routine of its own, unless it is a short tail, which each of them repeats."""
from collections import defaultdict

from .code_map import after, is_service

SHOW_FRAME = 0x1030                   # the one service that ends the task's frame
# These wait for another frame or switch tasks, so they do not return to C.
WAITS = {0x809f18, 0x80845f, 0x808463, 0x8084ba, 0x8084be, 0x80e445, 0x80e434, 0x80e437,
         0x80843e, 0x82b1ca, 0x82b14b}
# Bound to processor modes that recovered code does not run in: reset up to REP #$30,
# and the vector jump, PHP, REP and RTI of the NMI. The interpreter runs these.
MODE_SHELL = {0x80ff00, 0x80ff01, 0x80ff02, 0x808000, 0x808003, 0x808005, 0x808007, 0x808009,
              0x80ff06, 0x80819e, 0x80819f, 0x808215}
BEHIND_SHELL = {0x80800b, 0x8081a1}
TASK_RETURN_FIELD = 0x641c            # where a frozen task continues
JML_POINTER = 0x1ebc


def jump_target(ins):
    """The target of a direct jump or branch, or None."""
    if ins.mode in ('rel', 'rel16') and ins.mn != 'PER' or ins.mn == 'JMP' and ins.mode in ('abs', 'long'):
        return ins.arg | 0x800000
    return None


def call_target(ins):
    if ins.mn in ('JSR', 'JSL') and ins.mode in ('abs', 'long'):
        return ins.arg & 0xffffff | 0x800000
    return None


def ends_path(ins):
    return ins.mn in ('RTS', 'RTL', 'RTI', 'STP', 'BRK', 'JMP', 'JML', 'BRA', 'BRL')


class Routines:
    def __init__(self, code_map, ownership):
        self.map = code_map
        self.callable_units = ownership.callable
        self.callable_frames = ownership.frames
        self.maintained = ownership.maintained           # {PC: C function in src/}
        self.owned = ownership.code | MODE_SHELL
        self.unowned = {pc for pc in code_map.widths if pc not in self.owned}
        self.tasks = code_map.tasks
        self._sorted = sorted(code_map.widths)
        self._index = {pc: k for k, pc in enumerate(self._sorted)}
        self.task_returns = {}        # {continuation of a frozen task: the LDA that names it}
        self.long_tables = {}         # {PC of a JML: its targets}
        self._find_long_tables_and_task_returns()
        self._returns_at = defaultdict(list)
        for pc, site in self.task_returns.items():
            self._returns_at[site].append(pc)
        self.indirect = {**{pc: targets for pc, targets in code_map.tables.items()
                            if self.decode(pc).mode == 'indx'}, **self.long_tables}
        self.exits = {pc for owned in self._sorted if owned in self.owned
                      for pc in self.successors(owned) if pc in self.unowned}
        self.heads = self._find_heads()
        self.of = self._partition()                      # {PC: head of its routine}
        self.heads |= {pc for pc in self.exits if pc not in self.of}
        for pc in self.unowned:                          # a jump sets PB, a routine has one
            ins = self.decode(pc)
            target = jump_target(ins)
            if ins.mode == 'long' and target in self.unowned and target >> 16 != pc >> 16:
                self.heads.add(target)
        self.of = self._partition()
        self.code = defaultdict(list)                    # {head: its instructions, by PC}
        for pc in sorted(self.of):
            self.code[self.of[pc]].append(pc)
        missing = sorted(self.maintained.keys() - self.code.keys())
        if missing:
            raise ValueError('No routine starts at ' + ', '.join(f'${pc:06X}' for pc in missing))
        self.away = self._find_away()
        for pc, stated in ownership.maintained_frames.items():
            if stated != self.frame_size(pc):
                raise ValueError(f'The table row of ${pc:06X} ({self.maintained[pc]}) says that its return '
                                 f'pops {stated} bytes, not {self.frame_size(pc)}')

    def decode(self, pc):
        return self.map.decode(pc)

    def successors(self, pc):
        """Where control goes within a routine; a call counts as the code behind it."""
        ins = self.decode(pc)
        target = jump_target(ins)
        out = [] if target is None else [target]
        if not ends_path(ins):
            out.append(after(ins))
        return out + self._returns_at.get(pc, [])

    def _find_long_tables_and_task_returns(self):
        for k, pc in enumerate(self._sorted):
            if pc not in self.unowned:
                continue
            ins = self.decode(pc)
            if ins.mn == 'STA' and ins.arg == TASK_RETURN_FIELD and ins.mode in ('absx', 'absy'):
                load = self.decode(self._sorted[k - 1])
                if load.mn != 'LDA' or load.mode != 'immm':
                    raise ValueError(f'Unknown continuation stored at ${pc:06X}')
                self.task_returns[pc & 0xff0000 | load.arg] = load.pc
            elif ins.mn == 'JML' and ins.arg == JML_POINTER:
                # CMP #count ... LDA table,X; STA pointer
                count = table = None
                for at in range(max(0, k - 24), k):
                    load, store = self.decode(self._sorted[at]), self.decode(self._sorted[at + 1])
                    if load.mn == 'CMP' and load.mode == 'immm':
                        count = load.arg
                    if load.mn == 'LDA' and load.mode == 'longx' and (
                            table is None or store.mn == 'STA' and store.arg == JML_POINTER & 0xff):
                        table = load.arg
                self.long_tables[pc] = [self.map.rom.bytes(table + 3 * n, 3) for n in range(count)] \
                    if table and count else []

    def _find_heads(self):
        found = set(self.tasks) | self.map.callbacks | self.map.listed | set(self.map.entries)
        for pc in self.map.widths:
            if pc in self.unowned or pc in self.owned:
                target = call_target(self.decode(pc))
                if target:
                    found.add(target)
        for targets in self.indirect.values():
            found.update(targets)
        found |= BEHIND_SHELL | self.maintained.keys()
        return {pc for pc in found if pc in self.unowned and pc not in self.task_returns}

    def short_tail(self, pc, limit=4):
        """The straight line from `pc` to its return or jump away, if at most `limit` long."""
        line = []
        while len(line) < limit:
            if pc not in self.unowned or line and pc in self.heads:
                return None
            ins = self.decode(pc)
            line.append(pc)
            if ins.mn in ('RTS', 'RTL'):
                return line
            if ins.mn == 'JMP' and ins.mode in ('abs', 'long'):
                target = jump_target(ins)
                if target in self.owned or target in self.heads:
                    return line
            if ends_path(ins) or ins.mode == 'rel' or ins.mn in ('JSR', 'JSL') or pc in self._returns_at:
                return None
            pc = ins.next
        return None

    def _partition(self):
        while True:
            of, shared = {}, set()
            for head in sorted(self.heads):
                waiting = [head]
                while waiting:
                    pc = waiting.pop()
                    if pc not in self.unowned or pc != head and pc in self.heads:
                        continue
                    if pc in of:
                        if of[pc] != head:
                            shared.add(pc)
                        continue
                    of[pc] = head
                    ins = self.decode(pc)
                    for to in self.successors(pc):
                        if to in of and of[to] != head and to not in self.heads and \
                                to == jump_target(ins) and self.short_tail(to):
                            continue
                        if to not in self.heads or to == head:
                            waiting.append(to)
            shared -= self.heads
            if not shared:
                return of
            self.heads |= shared

    def frame_size(self, head):
        """Bytes that the return which ends the C at `head` pops: 2 (RTS) or 3 (RTL). 0 if
        the C never gets to a return, but leaves for the interpreter or loops.

        The C may end in another routine that it jumps to. If a hand-written unit owns that
        one, the unit states the size. A jump through a pointer, or to code that C cannot
        call, leaves C before any return."""
        sizes, seen, waiting = {}, set(), [head]
        while waiting:
            pc = waiting.pop()
            if pc in seen:
                continue
            seen.add(pc)
            if pc in self.owned:
                if pc in self.callable_units and pc not in WAITS:
                    if pc not in self.callable_frames:
                        raise ValueError(f'${head:06X} continues at ${pc:06X} '
                                         f'({self.callable_units[pc]}), whose frame size no table states')
                    sizes[self.callable_frames[pc]] = pc
                continue
            mnemonic = self.decode(pc).mn
            if mnemonic in ('RTS', 'RTL'):
                sizes[2 if mnemonic == 'RTS' else 3] = pc
            else:
                waiting += self.successors(pc)
        if len(sizes) > 1:
            raise ValueError(f'${head:06X} returns with RTS and with RTL: ' +
                             ', '.join(f'${pc:06X}' for pc in sizes.values()))
        return next(iter(sizes), 0)

    def status(self, pc):
        """CPU_P_M and CPU_P_X as they are before the instruction at `pc`."""
        m, x = self.map.widths[pc]
        return m << 5 | x << 4

    def _find_away(self):
        """Routines that may not return to a C caller within the call: they wait, end the
        task, or leave through a pointer. Callers hand them to the interpreter instead."""
        away = set(WAITS)

        def leaves(pc, head):
            ins, target = self.decode(pc), call_target(self.decode(pc))
            if is_service(ins):
                leaving = ins.arg & 0xffff == SHOW_FRAME
            elif target:
                leaving = target in away or target in self.owned and target not in self.callable_units \
                    or target not in self.map.widths and target not in self.owned
            else:
                leaving = pc in self.indirect or ins.mode in ('ind', 'indx') or \
                    ins.mn in ('JML', 'RTI', 'STP', 'BRK')
            if leaving or pc in self._returns_at:
                return True
            for to in self.successors(pc):
                if to in self.heads and to != head and to in away:
                    return True
                if to in self.owned:
                    if to not in self.callable_units or to in WAITS:
                        return True
                elif to not in self.map.widths:
                    return True
            return False

        changed = True
        while changed:
            changed = False
            for head, code in self.code.items():
                if head not in away and any(leaves(pc, head) for pc in code):
                    away.add(head)
                    changed = True
        return away
