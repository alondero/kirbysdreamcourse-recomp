#!/usr/bin/env python3
"""Finds recovered code that still makes its reader look up an address.

    python tools/check_readability.py            # counts, and every finding that is not excused
    python tools/check_readability.py --counts   # counts by file
    python tools/check_readability.py --all      # every finding, excused ones too

Three things count, in src/decomp_*.[ch]:

  function  a routine, label or symbol named after its address
  address   a raw code or data address used in a statement
  offset    a memory access whose operand is a bare number

A name's own definition (`#define`, `enum`) and the tables that tie a routine to its place
in the ROM (KdcRoutine rows, RESUMES, GuestEnter) have to state the address once, so they do
not count. Neither does the PC tag, the first number of every instruction helper: it says
which original instruction the line stands for, and docs/decompilation.md explains why it
stays. What cannot be named yet is listed with a reason in recomp/readability_exceptions.toml;
an entry there that no longer matches anything is an error too.
"""
import argparse
import collections
from pathlib import Path
import re
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[1]
EXCEPTIONS = ROOT / 'recomp/readability_exceptions.toml'

TOKEN = re.compile(
    r'(?P<space>\s+|\\\n)|(?P<comment>/\*.*?\*/|//[^\n]*)'
    r'|(?P<string>"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\')'
    r'|(?P<number>\d[\w.]*)|(?P<name>[A-Za-z_]\w*)|(?P<other>->|<<|>>|[=!<>]=|&&|\|\||##|.)', re.S)

# Which arguments of the helpers are operands, counted from 0. `cpu` is argument 0 and the PC
# tag argument 1, except in the macros that take no cpu.
MODES = r'(?:Dp|Abs|Long|Stack)(?:Long|Ind)?[XY]?'
OPERATIONS = ('Lda|Ldx|Ldy|Sta|Stx|Sty|Stz|Adc|Sbc|Add|Sub|And|Ora|Eor|Cmp|Cpx|Cpy|Bit|Inc|Dec|'
              'Asl|Lsr|Rol|Ror|Tsb|Trb|Set')
MEMORY = re.compile(rf'(?:OpSprite)?(?:{OPERATIONS})(?:{MODES}|LongIndirect)$')
MEMORY_ARGUMENT = {
    'IncTask': 2, 'DecTask': 2, 'JmpInd': 2, 'JmlInd': 2, 'JmpAway': 2, 'JmlAway': 2,
    'read_abs16': 1, 'write_abs16': 1, 'read_abs8': 1, 'write_abs8': 1, 'read_absx16': 1,
    'write_absx16': 1, 'read_dp16': 1, 'write_dp16': 1, 'read_long16': 1, 'inc_abs16': 1, 'dec_abs16': 1,
    'LDA_DP': 1, 'STA_DP': 1, 'ProjectionReadDp': 1, 'ProjectionWriteDp': 1, 'ProjectionReadLong': 1,
    'ProjectionWriteLong': 1, 'ProjectionReadAbs': 1, 'ProjectionWriteAbs': 1, 'ProjectionRolDp': 1,
    'ProjectionIncDp': 1, 'ProjectionDecDp': 1, 'ProjectionTsbAbs': 1,
}
# Code, tables and lists. Bare numbers here are addresses whatever their value.
ADDRESS_ARGUMENT = {
    'JslGuest': 2, 'JsrGuest': 2, 'JumpAway': 1, 'JSL_AWAY': 1, 'JSR_AWAY': 1, 'JSR_TABLE_AWAY': 1,
    'JmpTableX': 2, 'JmpTableAway': 2, 'JsrTableTarget': 2, 'LdaWordTable': 2, 'QueueUpload': 2,
    'CopyPalette': 3, 'JumpOut': 2, 'CallOriginal': 2, 'CallNearOriginal': 2, 'JslBodyAt': 2,
    'JmpLong': 2, 'JmlTo': 2,
    **{f'SetTask{word}{index}': 2 for word in ('Update', 'Draw', 'Return', 'Resume') for index in ('', 'X')},
}
# Values that may be the address of something: a list, a picture, a table, a routine.
VALUE_ARGUMENT = {'LdaImm': 2, 'LdxImm': 2, 'LdyImm': 2, 'SetAbs': 3, 'SetAbsX': 3, 'SetAbsY': 3, 'SetDp': 3}
# They state where C belongs in the ROM.
PLACING = {'RESUMES', 'WITH_STATUS', 'GuestEnter', 'GuestContinue', 'GuestRunOriginal', 'GuestDecline',
           'GuestResumeOriginal', 'KdcFlowReach'}
ADDRESS_NAME = re.compile(r'(?:_|Fn_?|Sub_?|Func_?|Loc_?|at_?)(?:[0-9a-f]{4}|[0-9A-F]{4}|8[0-9a-f]{5}|8[0-9A-F]{5})$')


def tokens(source):
    return [(m.lastgroup, m.group(), m.start()) for m in TOKEN.finditer(source)
            if m.lastgroup not in ('space', 'comment')]


def value(text):
    text = text.rstrip('uUlL')
    try:
        return int(text, 0) if text[:2].lower() == '0x' else int(text)
    except ValueError:
        return None


def definition_spans(source):
    """Where names get their values: #define constants, enum bodies and the routine tables."""
    spans = []
    for m in re.finditer(r'^[ \t]*#(?:\\\n|[^\n])*', source, re.M):
        # The body of a macro with arguments is code, unless it is a table: rows that call the
        # macro it was given, as X(0x808000, Name) in #define ENTRIES(X).
        head = re.match(r'[ \t]*#[ \t]*define \w+\((\w*)[^)]*\)', m[0])
        code = head and not (head[1] and re.search(rf'\b{head[1]}\(', m[0][head.end():]))
        spans.append((m.start(), m.start() + head.end() if code else m.end()))
    for m in re.finditer(r'\benum\b[^;{]*\{|KdcRoutine\s+\w+\[\]\s*=\s*\{', source):
        depth, end = 1, m.end()
        while depth:
            depth += {'{': 1, '}': -1}.get(source[end], 0)
            end += 1
        spans.append((m.start(), end))
    return spans


def arguments(code, start):
    """The token lists of a call's arguments; start is the index after the parenthesis."""
    result, depth, index = [[]], 0, start
    while index < len(code):
        text = code[index][1]
        if depth == 0 and text == ')':
            break
        if depth == 0 and text == ',':
            result.append([])
        else:
            depth += {'(': 1, '[': 1, '{': 1, ')': -1, ']': -1, '}': -1}.get(text, 0)
            result[-1].append(code[index])
        index += 1
    return result


CASTS = {'uint8_t', 'uint16_t', 'uint32_t', 'uint8', 'uint16', 'uint32', 'int', 'unsigned'}


def is_bare(argument):
    return any(kind == 'number' for kind, _, _ in argument) and \
        not any(kind == 'name' and text not in CASTS for kind, text, _ in argument)


def scan(source):
    """Yields (kind, position, text, enclosing function) for each finding."""
    code = tokens(source)
    spans = definition_spans(source)
    placed = set()
    seen_names = set()

    def defined(position):
        return any(start <= position < end for start, end in spans)

    for index, (kind, text, position) in enumerate(code):
        if kind != 'name':
            continue
        named = ADDRESS_NAME.search(text)
        # Four letters can be a word, but not behind at_, the lifter's label.
        by_address = named and (text.startswith('at_') or re.search(r'\d', named.group()))
        if by_address and text not in seen_names:
            seen_names.add(text)
            yield 'function', position, text
        if index + 1 == len(code) or code[index + 1][1] != '(' or defined(position):
            continue
        if text in PLACING:
            depth, inner = 1, index + 2
            while depth:
                depth += {'(': 1, ')': -1}.get(code[inner][1], 0)
                placed.add(code[inner][2])
                inner += 1
            continue
        operand = MEMORY_ARGUMENT.get(text, 2 if MEMORY.match(text) else None)
        address = ADDRESS_ARGUMENT.get(text)
        if operand is None and address is None and text not in VALUE_ARGUMENT:
            continue
        found = arguments(code, index + 2)
        for rule, at in (('offset', operand), ('address', address)):
            if at is None or at >= len(found) or not is_bare(found[at]):
                continue
            # [X + 0] is what the pointer in the register points to.
            if rule == 'offset' and re.search(r'Abs[XY]$', text) and [value(t[1]) for t in found[at]] == [0]:
                continue
            placed.update(t[2] for t in found[at])
            yield rule, position, f'{text}(' + ''.join(t[1] for t in found[at]) + ')'
        # A value in the ROM half of a bank that is not a small negative number. A round one in A
        # is mostly a fraction or a mask; an index register holds one only as an address.
        value_at = VALUE_ARGUMENT.get(text)
        if value_at is not None and value_at < len(found) and len(found[value_at]) == 1:
            number = value(found[value_at][0][1]) if found[value_at][0][0] == 'number' else None
            if number is not None and 0x8000 <= number < 0xff00 and \
                    (number & 0xfff or text in ('LdxImm', 'LdyImm') and number > 0x8000):
                yield 'address', position, f'{text}({found[value_at][0][1]})'
    # Any other number that can only be a 24-bit address.
    for kind, text, position in code:
        if kind == 'number' and position not in placed and not defined(position):
            number = value(text)
            if number is not None and text[:2].lower() == '0x' and 0x7e0000 <= number < 0xffffff and \
                    number not in (0x7f7f7f, 0x7fffff, 0x800000, 0xff0000):   # masks and the FastROM bit
                yield 'address', position, text


def scan_file(path):
    source = path.read_text(encoding='utf-8')
    functions = [(m.start(), m[1]) for m in re.finditer(
        r'^(?:static |inline |const |extern )*[A-Za-z_]\w*[ *]+(\w+)\([^;{]*\)\s*\{', source, re.M)]
    for kind, position, text in scan(source):
        inside = [name for start, name in functions if start <= position]
        yield kind, source.count('\n', 0, position) + 1, text, inside[-1] if inside else ''


def load_exceptions(path=EXCEPTIONS):
    if not path.is_file():
        return []
    rows = tomllib.loads(path.read_text(encoding='utf-8')).get('exception', [])
    for row in rows:
        if not row.get('reason', '').strip():
            raise ValueError(f'{path.name}: an exception for {row.get("file")} gives no reason')
    return rows


def matches(row, name, kind, text, function):
    return row['file'] == name and row['kind'] == kind and row.get('text', text) == text and \
        row.get('function', function) == function


def check(exceptions=None, files=None):
    """(findings, excused, exceptions that match nothing)"""
    exceptions = load_exceptions() if exceptions is None else exceptions
    used, open_, excused = set(), [], []
    for path in files or sorted(path for path in (ROOT / 'src').glob('decomp_*.[ch]')
                                if path.name != 'decomp_routines.h'):     # it repeats the units' names
        for kind, line, text, function in scan_file(path):
            rows = [i for i, row in enumerate(exceptions) if matches(row, path.name, kind, text, function)]
            used.update(rows)
            (excused if rows else open_).append((path.name, line, kind, text, function))
    return open_, excused, [row for i, row in enumerate(exceptions) if i not in used]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--counts', action='store_true')
    parser.add_argument('--all', action='store_true')
    parser.add_argument('files', nargs='*', type=Path)
    options = parser.parse_args()
    found, excused, stale = check(files=options.files)
    if options.files:
        stale = []
    if options.counts:
        table = collections.defaultdict(collections.Counter)
        for name, _, kind, _, _ in found:
            table[name][kind] += 1
        for name, row in sorted(table.items(), key=lambda item: -sum(item[1].values())):
            print(f'{name:42}' + ''.join(f'{kind} {row[kind]:5}  ' for kind in ('function', 'address', 'offset')))
    else:
        for name, line, kind, text, function in found + (excused if options.all else []):
            print(f'src/{name}:{line}: {kind}: {text} in {function or "(file)"}')
        for row in stale:
            print(f'{EXCEPTIONS.name}: nothing matches {row}')
    total = collections.Counter(kind for _, _, kind, _, _ in found)
    print(f"{total['function']} functions named by address, {total['address']} raw addresses, "
          f"{total['offset']} literal offsets; {len(excused)} excused, {len(stale)} stale exceptions")
    return bool(found or stale)


if __name__ == '__main__':
    sys.exit(main())
