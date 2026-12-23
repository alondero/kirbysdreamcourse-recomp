"""65816 instructions of the headerless USA image."""
import hashlib
from dataclasses import dataclass

SHA256 = '0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b'

# Mnemonic and addressing mode of opcodes $00-$FF. `immm`/`immx`: as wide as A/X.
_TABLE = '''
BRK imm8, ORA dpxi, COP imm8, ORA sr, TSB dp, ORA dp, ASL dp, ORA dpil
PHP imp, ORA immm, ASL acc, PHD imp, TSB abs, ORA abs, ASL abs, ORA long
BPL rel, ORA dpiy, ORA dpi, ORA sriy, TRB dp, ORA dpx, ASL dpx, ORA dpily
CLC imp, ORA absy, INC acc, TCS imp, TRB abs, ORA absx, ASL absx, ORA longx
JSR abs, AND dpxi, JSL long, AND sr, BIT dp, AND dp, ROL dp, AND dpil
PLP imp, AND immm, ROL acc, PLD imp, BIT abs, AND abs, ROL abs, AND long
BMI rel, AND dpiy, AND dpi, AND sriy, BIT dpx, AND dpx, ROL dpx, AND dpily
SEC imp, AND absy, DEC acc, TSC imp, BIT absx, AND absx, ROL absx, AND longx
RTI imp, EOR dpxi, WDM imm8, EOR sr, MVP mv, EOR dp, LSR dp, EOR dpil
PHA imp, EOR immm, LSR acc, PHK imp, JMP abs, EOR abs, LSR abs, EOR long
BVC rel, EOR dpiy, EOR dpi, EOR sriy, MVN mv, EOR dpx, LSR dpx, EOR dpily
CLI imp, EOR absy, PHY imp, TCD imp, JMP long, EOR absx, LSR absx, EOR longx
RTS imp, ADC dpxi, PER rel16, ADC sr, STZ dp, ADC dp, ROR dp, ADC dpil
PLA imp, ADC immm, ROR acc, RTL imp, JMP ind, ADC abs, ROR abs, ADC long
BVS rel, ADC dpiy, ADC dpi, ADC sriy, STZ dpx, ADC dpx, ROR dpx, ADC dpily
SEI imp, ADC absy, PLY imp, TDC imp, JMP indx, ADC absx, ROR absx, ADC longx
BRA rel, STA dpxi, BRL rel16, STA sr, STY dp, STA dp, STX dp, STA dpil
DEY imp, BIT immm, TXA imp, PHB imp, STY abs, STA abs, STX abs, STA long
BCC rel, STA dpiy, STA dpi, STA sriy, STY dpx, STA dpx, STX dpy, STA dpily
TYA imp, STA absy, TXS imp, TXY imp, STZ abs, STA absx, STZ absx, STA longx
LDY immx, LDA dpxi, LDX immx, LDA sr, LDY dp, LDA dp, LDX dp, LDA dpil
TAY imp, LDA immm, TAX imp, PLB imp, LDY abs, LDA abs, LDX abs, LDA long
BCS rel, LDA dpiy, LDA dpi, LDA sriy, LDY dpx, LDA dpx, LDX dpy, LDA dpily
CLV imp, LDA absy, TSX imp, TYX imp, LDY absx, LDA absx, LDX absy, LDA longx
CPY immx, CMP dpxi, REP imm8, CMP sr, CPY dp, CMP dp, DEC dp, CMP dpil
INY imp, CMP immm, DEX imp, WAI imp, CPY abs, CMP abs, DEC abs, CMP long
BNE rel, CMP dpiy, CMP dpi, CMP sriy, PEI dp, CMP dpx, DEC dpx, CMP dpily
CLD imp, CMP absy, PHX imp, STP imp, JML ind, CMP absx, DEC absx, CMP longx
CPX immx, SBC dpxi, SEP imm8, SBC sr, CPX dp, SBC dp, INC dp, SBC dpil
INX imp, SBC immm, NOP imp, XBA imp, CPX abs, SBC abs, INC abs, SBC long
BEQ rel, SBC dpiy, SBC dpi, SBC sriy, PEA abs, SBC dpx, INC dpx, SBC dpily
SED imp, SBC absy, PLX imp, XCE imp, JSR indx, SBC absx, INC absx, SBC longx
'''
_OPS = [tuple(op.split()) for row in _TABLE.strip().split('\n') for op in row.split(',')]
_LENGTH = {'imp': 1, 'acc': 1, 'abs': 3, 'absx': 3, 'absy': 3, 'ind': 3, 'indx': 3, 'mv': 3,
           'rel16': 3, 'long': 4, 'longx': 4}      # the others: 2


@dataclass(slots=True)
class Instruction:
    pc: int
    mn: str
    mode: str
    arg: int | None      # immediate, address, or the target of a branch
    next: int            # the instruction behind it
    size: int


class Rom:
    def __init__(self, path):
        with open(path, 'rb') as stream:
            self.data = stream.read()
        if hashlib.sha256(self.data).hexdigest() != SHA256:
            raise ValueError('ROM SHA-256 mismatch. Use the supported headerless USA ROM.')

    def byte(self, pc):
        return self.data[(pc >> 16 & 0x7f) << 15 | pc & 0x7fff]

    def bytes(self, pc, count):
        """Little-endian value; addresses wrap within the bank."""
        bank = pc & 0xff0000
        return sum(self.byte(bank | pc + k & 0xffff) << 8 * k for k in range(count))

    def word(self, pc):
        return self.bytes(pc, 2)

    def decode(self, pc, m, x):
        mn, mode = _OPS[self.byte(pc)]
        length = (3 - m if mode == 'immm' else 3 - x if mode == 'immx' else _LENGTH.get(mode, 2))
        bank = pc & 0xff0000
        after = bank | pc + length & 0xffff
        arg = self.bytes(pc + 1, length - 1) if length > 1 else None
        if mode == 'rel':
            arg = bank | after + ((arg ^ 0x80) - 0x80) & 0xffff
        elif mode == 'rel16':
            arg = bank | after + arg & 0xffff
        elif mode == 'abs' and mn in ('JMP', 'JSR'):
            arg |= bank
        return Instruction(pc, mn, mode, arg, after, length)
