"""One routine as structured C.

Each instruction becomes one helper of src/decomp_65816.h with its PC, or a short
sequence becomes one helper of src/decomp_scene_ops.h that performs the same
instructions. Backward branches become loops and forward ones conditions; where the
original does not nest, a goto remains.

A block is a list of C lines, nested blocks, and two kinds of marker:
Label(pc) prints only if a goto needs it, Resume(pc) is a case label at which the
interpreter can enter."""
from collections import Counter
from dataclasses import dataclass

from .code_map import after, is_service
from .routines import SHOW_FRAME, WAITS, call_target, ends_path, jump_target

SUFFIX = {'immm': 'Imm', 'immx': 'Imm', 'dp': 'Dp', 'abs': 'Abs', 'absx': 'AbsX', 'absy': 'AbsY',
          'long': 'Long', 'longx': 'LongX', 'dpx': 'DpX', 'dpy': 'DpY', 'dpi': 'DpInd',
          'dpil': 'DpLong', 'dpily': 'DpLongY', 'dpiy': 'DpIndY', 'sr': 'Stack', 'acc': 'A'}
DIRECT_PAGE = {'dp', 'dpx', 'dpy', 'dpi', 'dpil', 'dpily', 'dpiy'}
# Operands: b a byte, w a word, s a signed word.
SERVICES = {0x1018: ('TASK_CLONE', 'b'), 0x105e: ('TASK_PLACE', 'ww'),
            0x1084: ('TASK_HEAD', 'bs'), 0x10a3: ('TASK_RUN', 'bs'),
            0x10c2: ('TASK_PULLED', 'bs'), 0x10e7: ('TASK_DRIFT', 'ss'),
            0x1104: ('TASK_MOVE_PULLED', 'bsbsbs'), 0x1151: ('TASK_HALT', ''),
            0x116a: ('TASK_MOVE', 'bsbs'), 0x119d: ('TASK_HEAD_PULLED', 'bsbs'),
            0x11d6: ('TASK_RUN_PULLED', 'bsbs')}
SLEEP = 0x80e445
# Pairs of fields written with the low word and the bank of a pointer to code.
POINTER_FIELDS = {(0x509c, 0x511c): 'SetTaskUpdate', (0x519c, 0x521c): 'SetTaskDraw',
                  (0x641c, 0x649c): 'SetTaskReturn', (0x4f9c, 0x501c): 'SetTaskResume'}
# Calls with constant A, or A, X and Y: {target: (helper, format of A)}.
CALLS_WITH_A = {0x808696: ('QueueUpload', '0x%04x'), 0x80b542: ('PlaySound', '0x%x'),
                0x80b4ac: ('PlayMusic', '0x%x'), 0x80dfba: ('CreateTask', '0x%x')}
CALLS_WITH_AXY = {0x80e4f2: 'CreateTaskAt', 0x80e526: 'CreateScreenTask',
                  0x80e4b6: 'CreateFlippedTask', 0x8090c8: 'CopyPalette'}
WITH_CARRY_SET = {'immm', 'dp', 'abs', 'absx', 'absy', 'long', 'longx'}
WIDTH = 84


@dataclass(frozen=True)
class Label:
    pc: int


@dataclass(frozen=True)
class Resume:
    pc: int


def number(value):
    return f'0x{value:x}' if value > 9 else str(value)


def pc16(pc):
    return f'0x{pc & 0xffff:04x}'


class Structure:
    """`unit` is the emit.Unit whose file the routine goes to."""

    def __init__(self, routines, unit, names, head):
        self.routines, self.unit, self.names, self.head = routines, unit, names, head
        self.code = routines.code[head]
        self.position = {pc: k for k, pc in enumerate(self.code)}
        self.entered = {pc for pc in self.code if pc != head and
                        (pc in routines.task_returns or pc in routines.exits)}
        self.resumes = set()          # PCs with a case label
        self._labelled_by_macro = set()
        self._gotos = set()
        self._incoming = Counter()
        self._back = []               # (position of a backward jump, position of its target)
        for k, pc in enumerate(self.code):
            to = jump_target(self.decode(pc))
            if to in self.position:
                self._incoming[to] += 1
                if self.position[to] <= k:
                    self._back.append((k, self.position[to]))

    def decode(self, pc):
        return self.routines.decode(pc)

    def render(self):
        """The function's lines."""
        block = self._emit(0, len(self.code), None, (None, None))
        if self.code[0] != self.head:
            self._gotos.add(self.head)
            block.insert(0, f'goto at_{self.head & 0xffff:04x};')
        body = [line for item in self._join(block) for line in self._lines(item, 1)]
        if self.resumes:
            body = ['    GUEST_RESUMABLE {', *body, '    }']
        static = '' if self.unit.is_public(self.head) else 'static '
        return [f'{static}RecompReturn {self.names.routine(self.head)}(CpuState *cpu) {{', *body, '}']

    # ---- Layout ----

    def _lines(self, item, depth):
        outer = '    ' * (depth - 1)
        if isinstance(item, Label):
            return [f'{outer}at_{item.pc & 0xffff:04x}:'] if item.pc in self._gotos else []
        if isinstance(item, Resume):
            return [] if item.pc in self._labelled_by_macro else [f'{outer}case {pc16(item.pc)}:']
        if isinstance(item, list):
            return [line for inner in item for line in self._lines(inner, depth + 1)]
        return ['    ' * depth + item]

    def _join(self, block):
        """Put a condition and the only statement it guards on one line."""
        out, k = [], 0
        while k < len(block):
            item = block[k]
            if isinstance(item, list):
                item = self._join(item)
            elif isinstance(item, str) and item.startswith('if (') and item.endswith('{') and \
                    block[k + 2:k + 3] == ['}']:
                inner = [line for line in block[k + 1]
                         if not (isinstance(line, Label) and line.pc not in self._gotos)]
                if len(inner) == 1 and self._is_plain(inner[0]) and len(item) + len(inner[0]) < WIDTH:
                    item = item[:-1] + inner[0]
                    k += 2
            out.append(item)
            k += 1
        return out

    @staticmethod
    def _is_plain(line):
        return isinstance(line, str) and line.endswith(';') and line.count(';') == 1 and \
            '_AWAY' not in line and 'GUEST_CALL' not in line and \
            not line.startswith(('SLEEP', 'SHOW', 'TASK_'))

    # ---- Control flow ----

    def _emit(self, start, end, behind, loop, inside=False):
        """Instructions [start, end). `behind`: the PC that runs next when control falls
        out of the block. `loop`: PCs that `break` and `continue` lead to."""
        out, k = [], start
        while k < end:
            pc = self.code[k]
            sources = [] if inside and k == start else \
                [source for source, target in self._back if target == k and source < end]
            if sources:
                k = self._emit_loop(out, k, max(sources), len(sources) == 1, end, behind, loop)
                continue
            self._mark(out, pc)
            ins = self.decode(pc)
            last = k == end - 1
            if ins.mode == 'rel' and ins.mn != 'BRA':
                k = self._emit_branch(out, k, end, behind, loop)
                continue
            if ins.mn == 'BRA' or ins.mn == 'JMP' and ins.mode in ('abs', 'long'):
                out.append(self._jump_op(ins))
                to = jump_target(ins)
                if last or self.code[k + 1] != to:
                    out += self._go(to, loop, behind, last)
            elif ends_path(ins):
                out.append(self._leave(ins))
            else:
                line, count = self._idiom(k, end) or (self._operation(ins), 1)
                out.append(line)
                k += count - 1
                to = after(self.decode(self.code[k]))
                if to != (self.code[k + 1] if k + 1 < end else behind):
                    out += self._go(to, loop, behind, k == end - 1)
            k += 1
        return out

    def _emit_loop(self, out, k, final, single, end, behind, loop):
        """The loop from position k to its last jump back. Returns the position behind it."""
        top, bottom = self.code[k], self.decode(self.code[final])
        conditional = bottom.mode == 'rel' and bottom.mn != 'BRA'
        condition = f'{bottom.mn.capitalize()}(cpu, {pc16(bottom.pc)})'
        following = self.code[final + 1] if final + 1 < end else behind
        leave = bottom.next if conditional else following
        if final == k and single:
            self._mark(out, top)
            if not conditional:
                out.append(f'return Halt(cpu, {pc16(top)});')
                return k + 1
            out.append(f'while ({condition}) {{}}')
            if leave != following:
                out += self._go(leave, loop, behind, final + 1 == end)
            return k + 1
        if single and conditional:
            body = self._emit(k, final, bottom.pc, (leave, bottom.pc), True)
            out += ['do {', body]
            self._mark(out, bottom.pc)
            out.append(f'}} while ({condition});')
            reached = True
        else:
            body = self._emit(k, final + 1, top, (leave, top), True)
            out += ['for (;;) {', body, '}']
            reached = 'break;' in str(body)
        if leave != following and reached:
            out += self._go(leave, loop, behind, False)
        return final + 1

    def _emit_branch(self, out, k, end, behind, loop):
        ins = self.decode(self.code[k])
        condition = f'{ins.mn.capitalize()}(cpu, {pc16(ins.pc)})'
        to = ins.arg
        target = self.position.get(to)
        if to == behind and not (target is not None and k < target < end):
            target = end
        last = k == end - 1
        adjacent = self.code[k + 1] == ins.next if not last else ins.next == behind
        if adjacent and target is not None and k + 1 < target <= end and \
                (target < end or to == behind) and not self._straddles(k, target, end):
            join, otherwise = self._find_join(k, target, end, behind, loop)
            if join is not None:
                out += [f'if (!{condition}) {{', self._emit(k + 1, target, otherwise, loop),
                        '} else {', self._emit(target, join, otherwise, loop), '}']
                return join
            out += [f'if (!{condition}) {{', self._emit(k + 1, target, to, loop), '}']
            return target
        taken = self._go(to, loop, behind, last)
        fall = [] if adjacent else self._go(ins.next, loop, behind, last)
        if taken:
            out += [f'if ({condition}) {{', taken, '}', *fall]
        elif fall:
            out += [f'if (!{condition}) {{', fall, '}']
        else:
            out.append(f'(void){condition};')
        return k + 1

    def _find_join(self, k, target, end, behind, loop):
        """If the skipped part ends in a jump over the target's part, where both meet."""
        if target >= end or target - 1 <= k:
            return None, None
        ins = self.decode(self.code[target - 1])
        if not (ins.mn == 'BRA' or ins.mn == 'JMP' and ins.mode == 'abs'):
            return None, None
        to = jump_target(ins)
        join = None
        if target < self.position.get(to, -1) < end:
            join = self.position[to]
        elif to == behind:
            join = end
        if join is None or to in loop or self._straddles(target - 1, join, end) or \
                self._straddles(k, join, end):
            return None, None
        return join, to

    def _straddles(self, k, position, end):
        """Whether a loop starts between k and position and ends behind it."""
        return any(k < top < position <= source < end for source, top in self._back)

    def _go(self, to, loop, behind, last):
        """Statements that continue at `to`."""
        if last and to == behind:
            return []
        if to == loop[0]:
            return ['break;']
        if to == loop[1]:
            return ['continue;']
        tail = self.routines.short_tail(to)
        if to not in self.position:
            if tail and self.routines.of.get(to) != to and to in self.routines.unowned:
                return self._repeat(tail)
            return self._tail_call(to)
        if tail and not self.entered & set(tail):
            return self._repeat(tail)
        self._gotos.add(to)
        return [f'goto at_{to & 0xffff:04x};']

    def _repeat(self, tail):
        out = []
        for pc in tail:
            ins = self.decode(pc)
            if ins.mn in ('RTS', 'RTL'):
                out.append(self._leave(ins))
            elif ins.mn == 'JMP':
                out += [self._jump_op(ins), *self._tail_call(jump_target(ins))]
            else:
                out.append(self._simple(ins))
        return out

    def _tail_call(self, to):
        routines = self.routines
        if to in routines.code:
            returns = to not in routines.away and self.head not in routines.away
            if returns or self.unit.is_below(self.head, to):
                self.unit.note_call(self.head, to)
                return [f'return {self.names.routine(to)}(cpu);']
        elif to in routines.callable_units and to not in WAITS:
            self.unit.note_tail(routines.callable_units[to])
            return [f'return {routines.callable_units[to]}(cpu);']
        return [f'return JumpAway(cpu, 0x{to:06x});']

    def _mark(self, out, pc):
        out.append(Label(pc))
        if pc in self.entered:
            out.append(Resume(pc))
            self.resumes.add(pc)

    def _resume_behind(self, pc):
        """The macro written for a call has a case label for its return address."""
        self.resumes.add(pc)
        self._labelled_by_macro.add(pc)

    # ---- Instructions ----

    def _operand(self, ins):
        mode, arg = ins.mode, ins.arg
        if arg is None:
            return ''
        if mode in ('immm', 'immx', 'imm8', 'sr'):
            return ', ' + number(arg)
        if mode in DIRECT_PAGE:
            return ', ' + self.names.direct_page(arg)
        if mode == 'mv':
            return f', 0x{arg >> 8:02x}, 0x{arg & 0xff:02x}'
        if ins.mn == 'PEA':
            return ', ' + pc16(arg)
        return ', ' + self.names.memory(arg, ins.mode in ('long', 'longx'))

    def _simple(self, ins):
        suffix = '' if ins.mn == 'PEA' else SUFFIX.get(ins.mode, '')
        return f'{ins.mn.capitalize()}{suffix}(cpu, {pc16(ins.pc)}{self._operand(ins)});'

    def _jump_op(self, ins):
        if ins.mn == 'BRA':
            return f'Bra(cpu, {pc16(ins.pc)});'
        if ins.mode == 'long':
            return f'JmpLong(cpu, {pc16(ins.pc)}, 0x{ins.arg >> 16 | 0x80:02x});'
        return f'JmpAbs(cpu, {pc16(ins.pc)});'

    def _leave(self, ins):
        at = pc16(ins.pc)
        if ins.mn in ('RTS', 'RTL'):
            return f'return {ins.mn.capitalize()}(cpu, {at});'
        if ins.mn == 'JMP' and ins.mode == 'indx':
            return f'return JmpTableAway(cpu, {at}, {pc16(ins.arg)});'
        if ins.mn in ('JML', 'JMP'):
            kind = 'JmlAway' if ins.mn == 'JML' else 'JmpAway'
            return f'return {kind}(cpu, {at}, {self.names.memory(ins.arg)});'
        return f'return GuestResumeOriginal(cpu, {at});   /* {ins.mn} */'

    def _operation(self, ins):
        at = pc16(ins.pc)
        if ins.mn not in ('JSR', 'JSL'):
            return self._simple(ins)
        if ins.mode == 'indx':
            self._resume_behind(ins.next)
            return f'JSR_TABLE_AWAY({at}, {pc16(ins.arg)});'
        if is_service(ins):
            return self._service(ins)
        routines, target, far = self.routines, call_target(ins), ins.mn == 'JSL'
        if target in routines.code and target not in routines.away:
            self.unit.note_call(self.head, target)
            name = self.names.routine(target)
            if far:
                return f'GUEST_CALL(JslBodyAt(cpu, {at}, 0x{target >> 16:02x}, {name}));'
            return f'GUEST_CALL(JsrBody(cpu, {at}, {name}));'
        if target in routines.callable_units and target not in WAITS:
            return f'GUEST_CALL({"Jsl" if far else "Jsr"}Guest(cpu, {at}, 0x{target:06x}));' + self._note(target)
        self._resume_behind(ins.next)
        return f'{"JSL" if far else "JSR"}_AWAY({at}, 0x{target:06x});' + self._note(target)

    def _note(self, target):
        """Who is meant by an address that the C passes as a number."""
        name = self.routines.callable_units.get(target) or self.names.known(target)
        return f'   /* {name} */' if name else ''

    def _service(self, ins):
        service, at, rom = ins.arg & 0xffff, ins.next, self.routines.map.rom
        if service == SHOW_FRAME:
            self._resume_behind(after(ins))
            return f'SHOW_FRAME({pc16(ins.pc)}, {number(rom.byte(at))}, {rom.byte(at + 1)});'
        name, operands = SERVICES[service]
        values = [pc16(ins.pc)]
        for kind in operands:
            size = 1 if kind == 'b' else 2
            value = rom.bytes(at, size)
            values.append(f'-{number(0x10000 - value)}' if kind == 's' and value > 0x7fff else number(value))
            at += size
        return f'{name}({", ".join(values)});'

    def _run(self, k, end, count):
        """`count` instructions from position k that only run in sequence, with 16-bit
        registers; else nothing."""
        if k + count > end:
            return []
        run = [self.decode(pc) for pc in self.code[k:k + count]]
        for one, two in zip(run, run[1:]):
            if after(one) != two.pc or two.pc == self.head or two.pc in self.entered or \
                    self._incoming[two.pc]:
                return []
        return run if all(self.routines.map.widths[ins.pc] == (0, 0) for ins in run) else []

    def _idiom(self, k, end):
        """(statement, instructions) for a sequence with a helper of its own."""
        run = {count: self._run(k, end, count) for count in (2, 3, 4)}
        first = self.decode(self.code[k])
        at = f'cpu, {pc16(first.pc)}'
        second = run[2][1] if run[2] else None
        if first.mn == 'LDA' and first.mode == 'immm':
            return self._constant_idiom(first, second, run[4], at)
        if not second:
            return None
        if first.mn in ('CLC', 'SEC') and second.mode in WITH_CARRY_SET and \
                second.mn == {'CLC': 'ADC', 'SEC': 'SBC'}[first.mn]:
            name = {'CLC': 'Add', 'SEC': 'Sub'}[first.mn] + SUFFIX[second.mode]
            return f'{name}({at}{self._operand(second)});', 2
        if first.mn == 'TYX' and second.mn in ('INC', 'DEC') and second.mode == 'absx':
            return f'{second.mn.capitalize()}Task({at}{self._operand(second)});', 2
        if [ins.mn for ins in run[3]] == ['ASL', 'TAX', 'LDA'] and first.mode == 'acc' and \
                run[3][2].mode == 'longx':
            return f'LdaWordTable({at}{self._operand(run[3][2])});', 3
        return None

    def _constant_idiom(self, first, second, four, at):
        kinds = [ins.mn for ins in four]
        if kinds == ['LDA', 'STA', 'LDA', 'STA'] and four[2].mode == 'immm' and \
                four[1].mode == four[3].mode and four[1].mode in ('absx', 'absy'):
            name = POINTER_FIELDS.get((four[1].arg, four[3].arg))
            if name:
                target = (four[2].arg & 0xff | 0x80) << 16 | first.arg
                return f'{name}{"X" if four[1].mode == "absx" else ""}({at}, 0x{target:06x});' + \
                    self._note(target), 4
        if kinds == ['LDA', 'LDX', 'LDY', 'JSL'] and four[1].mode == four[2].mode == 'immx' and \
                four[3].arg in CALLS_WITH_AXY:
            values = ', '.join(number(ins.arg) for ins in four[:3])
            return f'GUEST_CALL({CALLS_WITH_AXY[four[3].arg]}({at}, {values}));', 4
        if not second:
            return None
        if second.mn == 'JSL':
            if second.arg == SLEEP:
                self._resume_behind(second.next)
                return f'SLEEP({pc16(first.pc)}, {first.arg});', 2
            if second.arg in CALLS_WITH_A:
                name, form = CALLS_WITH_A[second.arg]
                return f'GUEST_CALL({name}({at}, {form % first.arg}));', 2
        if second.mn == 'STA' and second.mode in ('dp', 'abs', 'absx', 'absy'):
            return f'Set{SUFFIX[second.mode]}({at}{self._operand(second)}, {number(first.arg)});', 2
        return None
