#ifndef KDC_DECOMP_65816_H
#define KDC_DECOMP_65816_H

/* Instruction vocabulary for recovered 65816 routines.
 *
 * A recovered routine calls one helper per original instruction, naming the
 * original PC. Between instructions a helper does what the interpreter does:
 * settle DRAM refresh, advance the beam, service crossed HDMA events, and yield
 * at a frame deadline or pending IRQ with that exact PC. It then performs its
 * bus accesses in order and charges the documented cycle cost. Guest registers,
 * flags, stack and WRAM are therefore exact at every instruction boundary, so
 * the interpreter can take over from any of them.
 *
 * Internal cycles are the documented total minus fetches and counted data
 * accesses; no per-opcode access table has to be kept in step.
 *
 * Every helper is static inline, so a unit includes only what it uses. */

#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>

#include "common_cpu_infra.h"
#include "cpu_state.h"
#include "decomp_routines.h"
#include "snes/snes_regs.h"             /* names of the hardware registers */
#ifdef KDC_OFFSCREEN
#include "offscreen_guest.h"         /* the same names, without clocks */
#else
#include "decomp_guest.h"
#include "snes/snes.h"
#include "snes/snes_cycles.h"

extern Snes *g_snes;
#define GUEST_COMPOSE_P(cpu) ((void)0)       /* SetFlag keeps it up to date */

/* ---- Instruction boundaries -------------------------------------------- */

static inline void GuestBoundary(CpuState *cpu, uint16_t pc) {
    if (GuestQuiet(cpu)) return;
    if (interp_bridge_interrupt_boundary(cpu, ((uint32_t)cpu->PB << 16) | pc)) return;
    bool due = GuestDeadlineDue(cpu);
    if (g_snes && g_snes->inIrq && !cpu->_flag_I) due = true;
    if (due && g_guest_yield_depth) {
        g_guest_yield_pc = ((uint32_t)cpu->PB << 16) | pc;
        longjmp(g_guest_yield_env[g_guest_yield_depth - 1], 1);
    }
}

/* Clocks for a byte of the program. The runtime's answer, without the call. */
static inline unsigned FetchClocks(const CpuState *cpu, uint16_t pc) {
    if (g_guest_memory.rom && pc >= 0x8000)
        return cpu->PB & 0x80 ? g_guest_memory.fast_rom_clocks : SNES_CYC_SLOW;
    return cpu_region_speed(((uint32_t)cpu->PB << 16) | pc);
}

/* Abandon the C body and continue in the interpreter at the original PC. Used
 * for deadlines and for paths that wait on an interrupt handler. */
static inline RecompReturn GuestResumeOriginal(CpuState *cpu, uint16_t pc) {
    return interp_bridge_lle_yield_unwind(cpu, ((uint32_t)cpu->PB << 16) | pc);
}

/* ---- Charging ----------------------------------------------------------- */

static inline unsigned OpLength(const CpuState *cpu, uint8_t op) {
    switch (SNES_OP_MODE[op]) {
    case SNES_MODE_IMP: case SNES_MODE_ACC:
        return 1;
    case SNES_MODE_IMM:
        if (op == 0xc2 || op == 0xe2) return 2;
        if (op == 0x44 || op == 0x54) return 3;
        if (op == 0xa0 || op == 0xa2 || op == 0xc0 || op == 0xe0)
            return cpu->x_flag ? 2 : 3;
        return cpu->m_flag ? 2 : 3;
    case SNES_MODE_ABS: case SNES_MODE_ABS_X: case SNES_MODE_ABS_Y:
    case SNES_MODE_REL16: case SNES_MODE_INDIR: case SNES_MODE_INDIR_X:
        return 3;
    case SNES_MODE_LONG: case SNES_MODE_LONG_X:
        return 4;
    default:
        return 2;
    }
}

static inline void OpBegin(CpuState *cpu, uint16_t pc, uint8_t op, bool taken) {
    GuestBoundary(cpu, pc);
    int cycles = snes_instr_cpu_cycles(op, cpu->m_flag, cpu->x_flag,
                                       cpu->emulation, (cpu->D & 0xff) != 0,
                                       0, taken, 0); /* see EaIndexedRead */
    unsigned length = OpLength(cpu, op);
    g_guest_op_start_master = cpu->master_cycles;
    cpu->cycles += (uint64_t)cycles;
    cpu->master_cycles += (uint64_t)length * FetchClocks(cpu, pc);
    g_guest_op_internal_cycles = cycles - (int)length;
}

static inline void OpEnd(CpuState *cpu) {
    if (g_guest_op_internal_cycles > 0)
        cpu->master_cycles += (uint64_t)g_guest_op_internal_cycles * SNES_CYC_INTERNAL;
}

/* ---- Bus ---------------------------------------------------------------- */

static inline bool IsRegister(uint32_t ea) {
    return (ea & 0x400000) == 0 && (uint16_t)ea >= 0x2000 && (uint16_t)ea < 0x6000;
}
/* Work RAM and ROM make up nearly all accesses and have no side effects. */
static inline bool DirectRead(CpuState *cpu, uint32_t ea, uint8_t *value) {
    if (!g_guest_memory.rom) return false;
    const int32_t ram = cpu_wram_offset((uint8_t)(ea >> 16), (uint16_t)ea);
    if (ram >= 0) {
        *value = cpu->ram[ram];
        cpu->master_cycles += SNES_CYC_SLOW;
    } else {
        /* LoROM: the upper half of each bank, and again from bank $80. */
        const uint32_t at = (ea >> 16 & 0x7f) << 15 | (ea & 0x7fff);
        if ((ea & 0x408000) != 0x8000 || at >= g_guest_memory.rom_size) return false;
        *value = g_guest_memory.rom[at];
        cpu->master_cycles += ea & 0x800000 ? g_guest_memory.fast_rom_clocks : SNES_CYC_SLOW;
    }
    *g_guest_memory.bus_address = ea;
    cpu->open_bus = *value;
    return true;
}
static inline bool DirectWrite(CpuState *cpu, uint32_t ea, uint8_t value) {
    if (!g_guest_memory.rom) return false;
    const int32_t ram = cpu_wram_offset((uint8_t)(ea >> 16), (uint16_t)ea);
    if (ram < 0) return false;
    cpu->ram[ram] = value;
    cpu->master_cycles += SNES_CYC_SLOW;
    *g_guest_memory.bus_address = ea;
    cpu->open_bus = value;
    return true;
}
static inline uint8_t BusRead(CpuState *cpu, uint32_t ea) {
    uint8_t value;
    --g_guest_op_internal_cycles;
    if (DirectRead(cpu, ea, &value)) return value;
    if (IsRegister(ea)) return (uint8_t)GuestRegisterRead(cpu, ea, true);
    return cpu_read8_paced(cpu, (uint8_t)(ea >> 16), (uint16_t)ea);
}

static inline void BusWrite(CpuState *cpu, uint32_t ea, uint8_t value) {
    --g_guest_op_internal_cycles;
    if (DirectWrite(cpu, ea, value)) return;
    if (IsRegister(ea)) GuestRegisterWrite(cpu, ea, true, value);
    else cpu_write8_paced(cpu, (uint8_t)(ea >> 16), (uint16_t)ea, value);
}

/* Direct-page and stack words wrap inside bank zero; others carry onward. */
static inline uint32_t NextByte(uint32_t ea, bool bank0) {
    return bank0 ? (uint16_t)(ea + 1) : (ea + 1) & 0xffffffu;
}

/* The runtime makes a word access to registers in one go. */
static inline bool IsRegisterWord(uint32_t ea) {
    return IsRegister(ea) && (uint16_t)ea < 0x5fff;
}

static inline uint16_t BusLoad(CpuState *cpu, uint32_t ea, bool bank0, bool byte) {
    if (!byte && IsRegisterWord(ea)) {
        g_guest_op_internal_cycles -= 2;
        return GuestRegisterRead(cpu, ea, false);
    }
    uint16_t value = BusRead(cpu, ea);
    if (!byte) value |= (uint16_t)(BusRead(cpu, NextByte(ea, bank0)) << 8);
    return value;
}

static inline void BusStore(CpuState *cpu, uint32_t ea, bool bank0, bool byte,
                            uint16_t value) {
    if (!byte && IsRegisterWord(ea)) {
        g_guest_op_internal_cycles -= 2;
        GuestRegisterWrite(cpu, ea, false, value);
        return;
    }
    BusWrite(cpu, ea, (uint8_t)value);
    if (!byte) BusWrite(cpu, NextByte(ea, bank0), (uint8_t)(value >> 8));
}

#endif /* KDC_OFFSCREEN */

static inline bool GuestNative(const CpuState *cpu) {
    return !cpu->emulation && !cpu->_flag_D;
}
static inline bool GuestNative16(const CpuState *cpu) {
    return GuestNative(cpu) && !cpu->m_flag && !cpu->x_flag;
}

static inline uint32_t EaDp(CpuState *cpu, uint8_t d) {
    return (uint16_t)(cpu->D + d);
}
static inline uint32_t EaDpX(CpuState *cpu, uint8_t d) {
    return (uint16_t)(cpu->D + d + cpu->X);
}
static inline uint32_t EaStack(CpuState *cpu, uint8_t d) {
    return (uint16_t)(cpu->S + d);
}
static inline uint32_t EaAbs(CpuState *cpu, uint16_t a) {
    return ((uint32_t)cpu->DB << 16) | a;
}
static inline uint32_t EaAbsX(CpuState *cpu, uint16_t a) {
    return (EaAbs(cpu, a) + cpu->X) & 0xffffffu;
}
static inline uint32_t EaAbsY(CpuState *cpu, uint16_t a) {
    return (EaAbs(cpu, a) + cpu->Y) & 0xffffffu;
}
/* With an 8-bit index, a read pays one more cycle when indexing leaves the
 * operand's page. A 16-bit index always pays, which OpBegin has charged; so do
 * stores and read-modify-writes, which use EaAbsX/EaAbsY directly. */
static inline uint32_t EaIndexedRead(CpuState *cpu, uint16_t a, uint16_t index) {
    if (cpu->x_flag && (a & 0xff) + index > 0xff) {
#ifndef KDC_OFFSCREEN
        ++cpu->cycles;
        ++g_guest_op_internal_cycles;
#endif
    }
    return (EaAbs(cpu, a) + index) & 0xffffffu;
}
static inline uint32_t EaLongX(CpuState *cpu, uint32_t a) {
    return (a + cpu->X) & 0xffffffu;
}
static inline uint32_t EaDpLongPointer(CpuState *cpu, uint8_t d) {
    uint32_t low = BusLoad(cpu, EaDp(cpu, d), true, false);
    return low | ((uint32_t)BusRead(cpu, EaDp(cpu, (uint8_t)(d + 2))) << 16);
}
static inline uint32_t EaDpPointer(CpuState *cpu, uint8_t d) {
    return EaAbs(cpu, BusLoad(cpu, EaDp(cpu, d), true, false));
}
static inline uint32_t EaDpLongPointerY(CpuState *cpu, uint8_t d) {
    return (EaDpLongPointer(cpu, d) + cpu->Y) & 0xffffffu;
}

static inline uint32_t EaDpPointerY(CpuState *cpu, uint8_t d) {
    return (EaDpPointer(cpu, d) + cpu->Y) & 0xffffffu;
}

/* ---- Registers and flags ------------------------------------------------ */

static inline void SetFlag(CpuState *cpu, uint8_t bit, uint8_t *mirror, bool on) {
#ifndef KDC_OFFSCREEN                /* there, P is composed when it is read */
    cpu->P = (uint8_t)(on ? cpu->P | bit : cpu->P & ~bit);
#endif
    (void)cpu; (void)bit;
    *mirror = on;
}
static inline void SetC(CpuState *cpu, bool on) {
    SetFlag(cpu, CPU_P_C, &cpu->_flag_C, on);
}
static inline void SetNZ(CpuState *cpu, uint16_t value, bool byte) {
    SetFlag(cpu, CPU_P_N, &cpu->_flag_N, value & (byte ? 0x80 : 0x8000));
    SetFlag(cpu, CPU_P_Z, &cpu->_flag_Z, (byte ? value & 0xff : value) == 0);
}
static inline void SetA(CpuState *cpu, uint16_t value) {
    if (cpu->m_flag) cpu->A = (uint16_t)((cpu->A & 0xff00) | (value & 0xff));
    else cpu->A = value;
    SetNZ(cpu, value, cpu->m_flag);
}
static inline void SetIndex(CpuState *cpu, uint16_t *reg, uint16_t value) {
    *reg = cpu->x_flag ? (uint16_t)(value & 0xff) : value;
    SetNZ(cpu, value, cpu->x_flag);
}
static inline void SetX(CpuState *cpu, uint16_t value) { SetIndex(cpu, &cpu->X, value); }
static inline void SetY(CpuState *cpu, uint16_t value) { SetIndex(cpu, &cpu->Y, value); }

static inline void AluAdd(CpuState *cpu, uint16_t value) {
    uint32_t mask = cpu->m_flag ? 0xff : 0xffff, sign = (mask + 1) >> 1;
    uint32_t a = cpu->A & mask, v = value & mask;
    uint32_t sum = a + v + (cpu->_flag_C ? 1 : 0);
    SetFlag(cpu, CPU_P_V, &cpu->_flag_V, ~(a ^ v) & (a ^ sum) & sign);
    SetC(cpu, sum > mask);
    SetA(cpu, (uint16_t)(sum & mask));
}
static inline void AluSub(CpuState *cpu, uint16_t value) {
    AluAdd(cpu, (uint16_t)~value);
}
static inline void AluCompare(CpuState *cpu, uint16_t reg, uint16_t value, bool byte) {
    if (byte) { reg &= 0xff; value &= 0xff; }
    SetC(cpu, reg >= value);
    SetNZ(cpu, (uint16_t)(reg - value), byte);
}
static inline void AluAnd(CpuState *cpu, uint16_t v) { SetA(cpu, cpu->A & v); }
static inline void AluOr(CpuState *cpu, uint16_t v) { SetA(cpu, cpu->A | v); }
static inline void AluXor(CpuState *cpu, uint16_t v) { SetA(cpu, cpu->A ^ v); }
/* BIT on memory: N and V are the operand's top bits, Z tests it against A. */
static inline void AluBit(CpuState *cpu, uint16_t v) {
    SetFlag(cpu, CPU_P_N, &cpu->_flag_N, v & (cpu->m_flag ? 0x80 : 0x8000));
    SetFlag(cpu, CPU_P_V, &cpu->_flag_V, v & (cpu->m_flag ? 0x40 : 0x4000));
    SetFlag(cpu, CPU_P_Z, &cpu->_flag_Z,
            (v & cpu->A & (cpu->m_flag ? 0xff : 0xffff)) == 0);
}
static inline void AluCmpA(CpuState *cpu, uint16_t v) { AluCompare(cpu, cpu->A, v, cpu->m_flag); }
static inline void AluCmpX(CpuState *cpu, uint16_t v) { AluCompare(cpu, cpu->X, v, cpu->x_flag); }
static inline void AluCmpY(CpuState *cpu, uint16_t v) { AluCompare(cpu, cpu->Y, v, cpu->x_flag); }

/* ---- Stack -------------------------------------------------------------- */

static inline void PushByte(CpuState *cpu, uint8_t value) {
    BusWrite(cpu, cpu->S, value);
    --cpu->S;
}
static inline void PushWord(CpuState *cpu, uint16_t value) {
    PushByte(cpu, (uint8_t)(value >> 8));
    PushByte(cpu, (uint8_t)value);
}
static inline uint8_t PopByte(CpuState *cpu) {
    ++cpu->S;
    return BusRead(cpu, cpu->S);
}
static inline uint16_t PopWord(CpuState *cpu) {
    uint8_t low = PopByte(cpu);
    return (uint16_t)(low | (PopByte(cpu) << 8));
}
static inline void PushSized(CpuState *cpu, uint16_t value, bool byte) {
    if (byte) PushByte(cpu, (uint8_t)value);
    else PushWord(cpu, value);
}
static inline uint16_t PopSized(CpuState *cpu, bool byte) {
    return byte ? PopByte(cpu) : PopWord(cpu);
}

/* ---- Instructions ------------------------------------------------------- */

#define GUEST_OP(op, ...) do { OpBegin(cpu, pc, (op), false); __VA_ARGS__; OpEnd(cpu); } while (0)

/* Accumulator reads in the addressing modes the recovered routines use. */
#define GUEST_READ_OPS(Name, apply, imm, dp, abs_, absx, absy, longx) \
    static inline void Name##Imm(CpuState *cpu, uint16_t pc, uint16_t v) { \
        GUEST_OP(imm, apply(cpu, v)); } \
    static inline void Name##Dp(CpuState *cpu, uint16_t pc, uint8_t d) { \
        GUEST_OP(dp, apply(cpu, BusLoad(cpu, EaDp(cpu, d), true, cpu->m_flag))); } \
    static inline void Name##Abs(CpuState *cpu, uint16_t pc, uint16_t a) { \
        GUEST_OP(abs_, apply(cpu, BusLoad(cpu, EaAbs(cpu, a), false, cpu->m_flag))); } \
    static inline void Name##AbsX(CpuState *cpu, uint16_t pc, uint16_t a) { \
        GUEST_OP(absx, apply(cpu, BusLoad(cpu, EaIndexedRead(cpu, a, cpu->X), false, cpu->m_flag))); } \
    static inline void Name##AbsY(CpuState *cpu, uint16_t pc, uint16_t a) { \
        GUEST_OP(absy, apply(cpu, BusLoad(cpu, EaIndexedRead(cpu, a, cpu->Y), false, cpu->m_flag))); } \
    static inline void Name##LongX(CpuState *cpu, uint16_t pc, uint32_t a) { \
        GUEST_OP(longx, apply(cpu, BusLoad(cpu, EaLongX(cpu, a), false, cpu->m_flag))); }

GUEST_READ_OPS(Lda, SetA, 0xa9, 0xa5, 0xad, 0xbd, 0xb9, 0xbf)
GUEST_READ_OPS(Adc, AluAdd, 0x69, 0x65, 0x6d, 0x7d, 0x79, 0x7f)
GUEST_READ_OPS(Sbc, AluSub, 0xe9, 0xe5, 0xed, 0xfd, 0xf9, 0xff)
GUEST_READ_OPS(Cmp, AluCmpA, 0xc9, 0xc5, 0xcd, 0xdd, 0xd9, 0xdf)
GUEST_READ_OPS(And, AluAnd, 0x29, 0x25, 0x2d, 0x3d, 0x39, 0x3f)
GUEST_READ_OPS(Ora, AluOr, 0x09, 0x05, 0x0d, 0x1d, 0x19, 0x1f)
GUEST_READ_OPS(Eor, AluXor, 0x49, 0x45, 0x4d, 0x5d, 0x59, 0x5f)

static inline void LdaStack(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xa3, SetA(cpu, BusLoad(cpu, EaStack(cpu, d), true, cpu->m_flag)));
}
static inline void LdaDpX(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xb5, SetA(cpu, BusLoad(cpu, EaDpX(cpu, d), true, cpu->m_flag)));
}
static inline void LdaDpLongY(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xb7, uint32_t ea = EaDpLongPointerY(cpu, d);
             SetA(cpu, BusLoad(cpu, ea, false, cpu->m_flag)));
}

/* The same reads through 24-bit addresses and direct-page pointers. */
#define GUEST_READ_LONG(Name, apply, op) \
    static inline void Name##Long(CpuState *cpu, uint16_t pc, uint32_t a) { \
        GUEST_OP(op, apply(cpu, BusLoad(cpu, a, false, cpu->m_flag))); }
#define GUEST_READ_POINTER(Name, apply, op) \
    static inline void Name##DpInd(CpuState *cpu, uint16_t pc, uint8_t d) { \
        GUEST_OP(op, uint32_t ea = EaDpPointer(cpu, d); \
                 apply(cpu, BusLoad(cpu, ea, false, cpu->m_flag))); }

GUEST_READ_LONG(Lda, SetA, 0xaf)
GUEST_READ_LONG(Adc, AluAdd, 0x6f)
GUEST_READ_LONG(Sbc, AluSub, 0xef)
GUEST_READ_LONG(Cmp, AluCmpA, 0xcf)
GUEST_READ_POINTER(Lda, SetA, 0xb2)
GUEST_READ_POINTER(Adc, AluAdd, 0x72)
GUEST_READ_POINTER(And, AluAnd, 0x32)
GUEST_READ_POINTER(Ora, AluOr, 0x12)
GUEST_READ_POINTER(Eor, AluXor, 0x52)

static inline void LdaDpLong(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xa7, uint32_t ea = EaDpLongPointer(cpu, d);
             SetA(cpu, BusLoad(cpu, ea, false, cpu->m_flag)));
}
static inline void CmpDpLong(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xc7, uint32_t ea = EaDpLongPointer(cpu, d);
             AluCmpA(cpu, BusLoad(cpu, ea, false, cpu->m_flag)));
}
static inline void CmpDpX(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xd5, AluCmpA(cpu, BusLoad(cpu, EaDpX(cpu, d), true, cpu->m_flag)));
}
static inline void LdaDpIndY(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xb1, uint16_t base = BusLoad(cpu, EaDp(cpu, d), true, false);
             SetA(cpu, BusLoad(cpu, EaIndexedRead(cpu, base, cpu->Y), false, cpu->m_flag)));
}
static inline void CmpDpLongY(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xd7, uint32_t ea = EaDpLongPointerY(cpu, d);
             AluCmpA(cpu, BusLoad(cpu, ea, false, cpu->m_flag)));
}
static inline void AdcDpLongY(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0x77, uint32_t ea = EaDpLongPointerY(cpu, d);
             AluAdd(cpu, BusLoad(cpu, ea, false, cpu->m_flag)));
}
static inline void AdcDpX(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0x75, AluAdd(cpu, BusLoad(cpu, EaDpX(cpu, d), true, cpu->m_flag)));
}
static inline void OraDpX(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0x15, AluOr(cpu, BusLoad(cpu, EaDpX(cpu, d), true, cpu->m_flag)));
}
static inline void BitAbsX(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x3c, AluBit(cpu, BusLoad(cpu, EaIndexedRead(cpu, a, cpu->X), false, cpu->m_flag)));
}
static inline void BitAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x2c, AluBit(cpu, BusLoad(cpu, EaAbs(cpu, a), false, cpu->m_flag)));
}

#define GUEST_INDEX_OPS(Name, apply, imm, dp, abs_) \
    static inline void Name##Imm(CpuState *cpu, uint16_t pc, uint16_t v) { \
        GUEST_OP(imm, apply(cpu, v)); } \
    static inline void Name##Dp(CpuState *cpu, uint16_t pc, uint8_t d) { \
        GUEST_OP(dp, apply(cpu, BusLoad(cpu, EaDp(cpu, d), true, cpu->x_flag))); } \
    static inline void Name##Abs(CpuState *cpu, uint16_t pc, uint16_t a) { \
        GUEST_OP(abs_, apply(cpu, BusLoad(cpu, EaAbs(cpu, a), false, cpu->x_flag))); }

GUEST_INDEX_OPS(Ldx, SetX, 0xa2, 0xa6, 0xae)
GUEST_INDEX_OPS(Ldy, SetY, 0xa0, 0xa4, 0xac)
GUEST_INDEX_OPS(Cpx, AluCmpX, 0xe0, 0xe4, 0xec)
GUEST_INDEX_OPS(Cpy, AluCmpY, 0xc0, 0xc4, 0xcc)

static inline void LdxAbsY(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xbe, SetX(cpu, BusLoad(cpu, EaIndexedRead(cpu, a, cpu->Y), false, cpu->x_flag)));
}
static inline void LdxDpY(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xb6, SetX(cpu, BusLoad(cpu, (uint16_t)(cpu->D + d + cpu->Y), true, cpu->x_flag)));
}
static inline void LdyDpX(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xb4, SetY(cpu, BusLoad(cpu, EaDpX(cpu, d), true, cpu->x_flag)));
}
static inline void LdyAbsX(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xbc, SetY(cpu, BusLoad(cpu, EaIndexedRead(cpu, a, cpu->X), false, cpu->x_flag)));
}

#define GUEST_STORE_OP(Name, op, type, ea, bank0, width, value) \
    static inline void Name(CpuState *cpu, uint16_t pc, type a) { \
        GUEST_OP(op, BusStore(cpu, ea(cpu, a), bank0, cpu->width, value)); }

GUEST_STORE_OP(StaDp, 0x85, uint8_t, EaDp, true, m_flag, cpu->A)
GUEST_STORE_OP(StaAbs, 0x8d, uint16_t, EaAbs, false, m_flag, cpu->A)
GUEST_STORE_OP(StaAbsX, 0x9d, uint16_t, EaAbsX, false, m_flag, cpu->A)
GUEST_STORE_OP(StaAbsY, 0x99, uint16_t, EaAbsY, false, m_flag, cpu->A)
GUEST_STORE_OP(StaLongX, 0x9f, uint32_t, EaLongX, false, m_flag, cpu->A)
GUEST_STORE_OP(StaDpLong, 0x87, uint8_t, EaDpLongPointer, false, m_flag, cpu->A)
GUEST_STORE_OP(StaDpLongY, 0x97, uint8_t, EaDpLongPointerY, false, m_flag, cpu->A)
GUEST_STORE_OP(StaDpIndY, 0x91, uint8_t, EaDpPointerY, false, m_flag, cpu->A)
GUEST_STORE_OP(StaDpX, 0x95, uint8_t, EaDpX, true, m_flag, cpu->A)
GUEST_STORE_OP(StaDpInd, 0x92, uint8_t, EaDpPointer, false, m_flag, cpu->A)
GUEST_STORE_OP(StaStack, 0x83, uint8_t, EaStack, true, m_flag, cpu->A)
GUEST_STORE_OP(StyDpX, 0x94, uint8_t, EaDpX, true, x_flag, cpu->Y)
GUEST_STORE_OP(StzDpX, 0x74, uint8_t, EaDpX, true, m_flag, 0)
GUEST_STORE_OP(StxDp, 0x86, uint8_t, EaDp, true, x_flag, cpu->X)
GUEST_STORE_OP(StxAbs, 0x8e, uint16_t, EaAbs, false, x_flag, cpu->X)
GUEST_STORE_OP(StyDp, 0x84, uint8_t, EaDp, true, x_flag, cpu->Y)
GUEST_STORE_OP(StyAbs, 0x8c, uint16_t, EaAbs, false, x_flag, cpu->Y)
GUEST_STORE_OP(StzDp, 0x64, uint8_t, EaDp, true, m_flag, 0)
GUEST_STORE_OP(StzAbs, 0x9c, uint16_t, EaAbs, false, m_flag, 0)
GUEST_STORE_OP(StzAbsX, 0x9e, uint16_t, EaAbsX, false, m_flag, 0)

static inline void StaLong(CpuState *cpu, uint16_t pc, uint32_t a) {
    GUEST_OP(0x8f, BusStore(cpu, a, false, cpu->m_flag, cpu->A));
}

/* Read-modify-write instructions store the high byte first. */
static inline void ModifyStore(CpuState *cpu, uint32_t ea, bool bank0, uint16_t v) {
    if (!cpu->m_flag) BusWrite(cpu, NextByte(ea, bank0), (uint8_t)(v >> 8));
    BusWrite(cpu, ea, (uint8_t)v);
}
static inline void ModifyAdd(CpuState *cpu, uint32_t ea, bool bank0, int delta) {
    uint16_t v = (uint16_t)(BusLoad(cpu, ea, bank0, cpu->m_flag) + delta);
    ModifyStore(cpu, ea, bank0, v);
    SetNZ(cpu, v, cpu->m_flag);
}
static inline void IncDp(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xe6, ModifyAdd(cpu, EaDp(cpu, d), true, 1));
}
static inline void DecDp(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xc6, ModifyAdd(cpu, EaDp(cpu, d), true, -1));
}
static inline void DecDpX(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0xd6, ModifyAdd(cpu, EaDpX(cpu, d), true, -1));
}
static inline void IncAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xee, ModifyAdd(cpu, EaAbs(cpu, a), false, 1));
}
static inline void DecAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xce, ModifyAdd(cpu, EaAbs(cpu, a), false, -1));
}
static inline void IncAbsX(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xfe, ModifyAdd(cpu, EaAbsX(cpu, a), false, 1));
}
static inline void DecAbsX(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xde, ModifyAdd(cpu, EaAbsX(cpu, a), false, -1));
}
static inline void ModifyShiftRight(CpuState *cpu, uint32_t ea, bool bank0) {
    uint16_t v = BusLoad(cpu, ea, bank0, cpu->m_flag);
    ModifyStore(cpu, ea, bank0, (uint16_t)(v >> 1));
    SetC(cpu, v & 1);
    SetNZ(cpu, (uint16_t)(v >> 1), cpu->m_flag);
}
static inline void LsrAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x4e, ModifyShiftRight(cpu, EaAbs(cpu, a), false));
}
static inline void LsrDp(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0x46, ModifyShiftRight(cpu, EaDp(cpu, d), true));
}
static inline void ModifyShiftLeft(CpuState *cpu, uint32_t ea, bool bank0) {
    uint16_t v = BusLoad(cpu, ea, bank0, cpu->m_flag);
    ModifyStore(cpu, ea, bank0, (uint16_t)(v << 1));
    SetC(cpu, v & (cpu->m_flag ? 0x80 : 0x8000));
    SetNZ(cpu, (uint16_t)(v << 1), cpu->m_flag);
}
static inline void AslDp(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0x06, ModifyShiftLeft(cpu, EaDp(cpu, d), true));
}
static inline void AslDpX(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0x16, ModifyShiftLeft(cpu, EaDpX(cpu, d), true));
}
static inline void ModifyRotateLeft(CpuState *cpu, uint32_t ea, bool bank0) {
    uint16_t v = BusLoad(cpu, ea, bank0, cpu->m_flag);
    uint16_t shifted = (uint16_t)(v << 1 | cpu->_flag_C);
    ModifyStore(cpu, ea, bank0, shifted);
    SetC(cpu, v & (cpu->m_flag ? 0x80 : 0x8000));
    SetNZ(cpu, shifted, cpu->m_flag);
}
static inline void RolDp(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0x26, ModifyRotateLeft(cpu, EaDp(cpu, d), true));
}
static inline void RolAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x2e, ModifyRotateLeft(cpu, EaAbs(cpu, a), false));
}
static inline void AslAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x0e, ModifyShiftLeft(cpu, EaAbs(cpu, a), false));
}
/* TSB/TRB: Z reports A AND memory; memory gains or loses the bits in A. */
static inline void TestAndModify(CpuState *cpu, uint32_t ea, bool bank0, bool set) {
    uint16_t v = BusLoad(cpu, ea, bank0, cpu->m_flag);
    uint16_t hit = (uint16_t)(v & cpu->A & (cpu->m_flag ? 0xff : 0xffff));
    ModifyStore(cpu, ea, bank0, (uint16_t)(set ? v | cpu->A : v & ~cpu->A));
    SetFlag(cpu, CPU_P_Z, &cpu->_flag_Z, hit == 0);
}
static inline void TsbAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x0c, TestAndModify(cpu, EaAbs(cpu, a), false, true));
}
static inline void TrbAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x1c, TestAndModify(cpu, EaAbs(cpu, a), false, false));
}
static inline void TsbDp(CpuState *cpu, uint16_t pc, uint8_t d) {
    GUEST_OP(0x04, TestAndModify(cpu, EaDp(cpu, d), true, true));
}

#define GUEST_IMPLIED(Name, op, ...) \
    static inline void Name(CpuState *cpu, uint16_t pc) { GUEST_OP(op, __VA_ARGS__); }

GUEST_IMPLIED(Clc, 0x18, SetC(cpu, false))
GUEST_IMPLIED(Sec, 0x38, SetC(cpu, true))
GUEST_IMPLIED(IncA, 0x1a, SetA(cpu, (uint16_t)(cpu->A + 1)))
GUEST_IMPLIED(DecA, 0x3a, SetA(cpu, (uint16_t)(cpu->A - 1)))
GUEST_IMPLIED(Inx, 0xe8, SetX(cpu, (uint16_t)(cpu->X + 1)))
GUEST_IMPLIED(Dex, 0xca, SetX(cpu, (uint16_t)(cpu->X - 1)))
GUEST_IMPLIED(Iny, 0xc8, SetY(cpu, (uint16_t)(cpu->Y + 1)))
GUEST_IMPLIED(Dey, 0x88, SetY(cpu, (uint16_t)(cpu->Y - 1)))
GUEST_IMPLIED(Nop, 0xea, (void)0)
GUEST_IMPLIED(Tax, 0xaa, SetX(cpu, cpu->A))
GUEST_IMPLIED(Tay, 0xa8, SetY(cpu, cpu->A))
GUEST_IMPLIED(Txa, 0x8a, SetA(cpu, cpu->X))
GUEST_IMPLIED(Tya, 0x98, SetA(cpu, cpu->Y))
GUEST_IMPLIED(Txy, 0x9b, SetY(cpu, cpu->X))
GUEST_IMPLIED(Tyx, 0xbb, SetX(cpu, cpu->Y))
GUEST_IMPLIED(Tdc, 0x7b, cpu->A = cpu->D; SetNZ(cpu, cpu->A, false))
GUEST_IMPLIED(Tcd, 0x5b, cpu->D = cpu->A; SetNZ(cpu, cpu->D, false))
GUEST_IMPLIED(Tsc, 0x3b, cpu->A = cpu->S; SetNZ(cpu, cpu->A, false))
GUEST_IMPLIED(Tcs, 0x1b, cpu->S = cpu->A)
GUEST_IMPLIED(Txs, 0x9a, cpu->S = cpu->X)
GUEST_IMPLIED(Xba, 0xeb, cpu->A = (uint16_t)(cpu->A >> 8 | cpu->A << 8);
              SetNZ(cpu, cpu->A, true))
GUEST_IMPLIED(AslA, 0x0a, SetC(cpu, cpu->A & (cpu->m_flag ? 0x80 : 0x8000));
              SetA(cpu, (uint16_t)(cpu->A << 1)))
GUEST_IMPLIED(LsrA, 0x4a, uint16_t v = cpu->m_flag ? cpu->A & 0xff : cpu->A;
              SetC(cpu, v & 1); SetA(cpu, (uint16_t)(v >> 1)))
GUEST_IMPLIED(RolA, 0x2a, uint16_t v = (uint16_t)(cpu->A << 1 | cpu->_flag_C);
              SetC(cpu, cpu->A & (cpu->m_flag ? 0x80 : 0x8000)); SetA(cpu, v))
GUEST_IMPLIED(RorA, 0x6a, uint16_t v = cpu->m_flag ? cpu->A & 0xff : cpu->A;
              uint16_t in = cpu->_flag_C ? (cpu->m_flag ? 0x80 : 0x8000) : 0;
              SetC(cpu, v & 1); SetA(cpu, (uint16_t)(v >> 1 | in)))
GUEST_IMPLIED(Pha, 0x48, PushSized(cpu, cpu->A, cpu->m_flag))
GUEST_IMPLIED(Phx, 0xda, PushSized(cpu, cpu->X, cpu->x_flag))
GUEST_IMPLIED(Phy, 0x5a, PushSized(cpu, cpu->Y, cpu->x_flag))
GUEST_IMPLIED(Pla, 0x68, SetA(cpu, PopSized(cpu, cpu->m_flag)))
GUEST_IMPLIED(Plx, 0xfa, SetX(cpu, PopSized(cpu, cpu->x_flag)))
GUEST_IMPLIED(Ply, 0x7a, SetY(cpu, PopSized(cpu, cpu->x_flag)))
GUEST_IMPLIED(Phb, 0x8b, PushByte(cpu, cpu->DB))
GUEST_IMPLIED(Phk, 0x4b, PushByte(cpu, cpu->PB))
GUEST_IMPLIED(Plb, 0xab, cpu->DB = PopByte(cpu); SetNZ(cpu, cpu->DB, true))
GUEST_IMPLIED(Phd, 0x0b, PushWord(cpu, cpu->D))
GUEST_IMPLIED(Pld, 0x2b, cpu->D = PopWord(cpu); SetNZ(cpu, cpu->D, false))
GUEST_IMPLIED(Php, 0x08, GUEST_COMPOSE_P(cpu); PushByte(cpu, cpu->P))

static inline void ApplyStatus(CpuState *cpu, uint8_t p) {
    cpu->P = p;
    cpu_p_to_mirrors(cpu);
    if (cpu->x_flag) { cpu->X &= 0xff; cpu->Y &= 0xff; }
}
GUEST_IMPLIED(Plp, 0x28, ApplyStatus(cpu, PopByte(cpu)))
static inline void Rep(CpuState *cpu, uint16_t pc, uint8_t bits) {
    GUEST_OP(0xc2, GUEST_COMPOSE_P(cpu); ApplyStatus(cpu, (uint8_t)(cpu->P & ~bits)));
}
static inline void Sep(CpuState *cpu, uint16_t pc, uint8_t bits) {
    GUEST_OP(0xe2, GUEST_COMPOSE_P(cpu); ApplyStatus(cpu, (uint8_t)(cpu->P | bits)));
}
static inline void Pea(CpuState *cpu, uint16_t pc, uint16_t value) {
    GUEST_OP(0xf4, PushWord(cpu, value));
}

/* MVN moves one byte per execution and re-executes itself until A wraps, so
 * a long copy can yield between bytes like the original. */
static inline void Mvn(CpuState *cpu, uint16_t pc, uint8_t source, uint8_t dest) {
    do {
        GUEST_OP(0x54, cpu->DB = dest;
                 BusWrite(cpu, (uint32_t)dest << 16 | cpu->Y,
                          BusRead(cpu, (uint32_t)source << 16 | cpu->X));
                 --cpu->A; ++cpu->X; ++cpu->Y;
                 if (cpu->x_flag) { cpu->X &= 0xff; cpu->Y &= 0xff; });
    } while (cpu->A != 0xffff);
}

/* ---- Control flow -------------------------------------------------------- */

/* tests/decomp_scenes_test.c decides branches itself, to reach every path, and
 * passes over some calls. */
#ifndef GUEST_BRANCH_PROBE
#define GUEST_BRANCH_PROBE(cpu, pc, op) ((void)0)
#define GUEST_SKIP_CALL(cpu, pc, frame_size) false
#endif

#define GUEST_BRANCH(Name, op, condition) \
    static inline bool Name(CpuState *cpu, uint16_t pc) { \
        GUEST_BRANCH_PROBE(cpu, pc, op); \
        bool taken = (condition); \
        OpBegin(cpu, pc, op, taken); \
        OpEnd(cpu); \
        return taken; }

GUEST_BRANCH(Bpl, 0x10, !cpu->_flag_N)
GUEST_BRANCH(Bmi, 0x30, cpu->_flag_N)
GUEST_BRANCH(Bvs, 0x70, cpu->_flag_V)
GUEST_BRANCH(Bcc, 0x90, !cpu->_flag_C)
GUEST_BRANCH(Bcs, 0xb0, cpu->_flag_C)
GUEST_BRANCH(Bne, 0xd0, !cpu->_flag_Z)
GUEST_BRANCH(Beq, 0xf0, cpu->_flag_Z)

static inline void Bra(CpuState *cpu, uint16_t pc) { GUEST_OP(0x80, (void)0); }
static inline void JmpAbs(CpuState *cpu, uint16_t pc) { GUEST_OP(0x4c, (void)0); }

static inline void JmpLong(CpuState *cpu, uint16_t pc, uint8_t bank) {
    GUEST_OP(0x5c, (void)0);
    cpu->PB = bank;
}
/* JMP long to the C of a recovered routine: `return JmlBody(cpu, pc, TaskSleep);` */
#define JmlBody(cpu, pc, body) \
    (JmpLong(cpu, pc, (uint8_t)((uint32_t)AT_##body >> 16)), body(cpu))

/* JMP (table,X): returns the 16-bit target read from the program bank. */
static inline uint16_t JmpTableX(CpuState *cpu, uint16_t pc, uint16_t table) {
    uint16_t target = 0;
    GUEST_OP(0x7c, uint32_t bank = (uint32_t)cpu->PB << 16;
             uint16_t slot = (uint16_t)(table + cpu->X);
             target = BusRead(cpu, bank | slot);
             target |= (uint16_t)(BusRead(cpu, bank | (uint16_t)(slot + 1)) << 8));
    return target;
}

/* JMP (pointer) and JML [pointer]: the pointer itself lies in bank zero. */
static inline uint16_t JmpInd(CpuState *cpu, uint16_t pc, uint16_t pointer) {
    uint16_t target = 0;
    GUEST_OP(0x6c, target = BusLoad(cpu, pointer, true, false));
    return target;
}
static inline uint32_t JmlInd(CpuState *cpu, uint16_t pc, uint16_t pointer) {
    uint32_t target = 0;
    GUEST_OP(0xdc, target = BusLoad(cpu, pointer, true, false);
             target |= (uint32_t)BusRead(cpu, (uint16_t)(pointer + 2)) << 16);
    return target;
}

static inline RecompReturn Rts(CpuState *cpu, uint16_t pc) {
    GUEST_OP(0x60, (void)PopWord(cpu));
    (void)GuestDeadlineDue(cpu);     /* the caller's next boundary yields */
    return RECOMP_RETURN_NORMAL;
}
static inline RecompReturn Rtl(CpuState *cpu, uint16_t pc) {
    GUEST_OP(0x6b, (void)PopWord(cpu); cpu->PB = PopByte(cpu));
    (void)GuestDeadlineDue(cpu);     /* the caller's next boundary yields */
    return RECOMP_RETURN_NORMAL;
}

/* A callee that did not return normally has moved control elsewhere: a
 * deadline unwind, or a guest routine that discarded its return frame. The
 * caller must stop immediately and propagate the reduced code. */
#define GUEST_CALL(call) do { \
        RecompReturn guest_result = (call); \
        if (guest_result != RECOMP_RETURN_NORMAL) \
            return (RecompReturn)((int)guest_result - 1); \
    } while (0)

/* Same, for a C helper that shares its caller's guest frame: the code passes
 * through unreduced, because no guest return address was consumed. */
#define GUEST_STEP(step) do { \
        RecompReturn guest_result = (step); \
        if (guest_result != RECOMP_RETURN_NORMAL) return guest_result; \
    } while (0)

/* JSR to a recovered routine in the same unit. */
static inline void PushNearFrame(CpuState *cpu, uint16_t pc) {
    GUEST_OP(0x20, PushWord(cpu, (uint16_t)(pc + 2)));
}
static inline RecompReturn JsrBody(CpuState *cpu, uint16_t pc, GuestBody body) {
    PushNearFrame(cpu, pc);
    if (GUEST_SKIP_CALL(cpu, pc, 2)) return RECOMP_RETURN_NORMAL;
    return body(cpu);
}
static inline void PushLongFrame(CpuState *cpu, uint16_t pc, uint8_t bank) {
    GUEST_OP(0x22, PushByte(cpu, cpu->PB); PushWord(cpu, (uint16_t)(pc + 3)));
    cpu->PB = bank;
}
/* For a JMP long to another place of the same routine; a `goto` follows it. */
#define BANK_OF(routine) ((uint8_t)((uint32_t)AT_##routine >> 16))
/* JSL straight to the C of a recovered routine. The routine has to be in
 * decomp_routines.h, which knows its bank. */
#define JslBody(cpu, pc, body) JslBodyAt(cpu, pc, (uint8_t)((uint32_t)AT_##body >> 16), body)
static inline RecompReturn JslBodyAt(CpuState *cpu, uint16_t pc, uint8_t bank,
                                     GuestBody body) {
    uint8_t caller_bank = cpu->PB;
    PushLongFrame(cpu, pc, bank);
    RecompReturn result = GUEST_SKIP_CALL(cpu, pc, 3) ? RECOMP_RETURN_NORMAL : body(cpu);
    if (result == RECOMP_RETURN_NORMAL) cpu->PB = caller_bank;
    return result;
}
/* Calls to a recovered routine of another unit, through the runtime. The interpreter
 * below C charges no HDMA time, so original code is never called from here: hand it
 * over with GuestResumeOriginal. tests/test_decomp_guest_units.py checks targets. */
static inline RecompReturn JslGuest(CpuState *cpu, uint16_t pc, uint32_t target) {
    uint32_t site = ((uint32_t)cpu->PB << 16) | pc;
    uint8_t caller_bank = cpu->PB;
    PushLongFrame(cpu, pc, (uint8_t)(target >> 16));
    cpu->PB = (uint8_t)(target >> 16);
    GuestBoundary(cpu, (uint16_t)target);   /* an older callee does not sample one */
#ifdef KDC_OFFSCREEN
    (void)site;
    RecompReturn result = KdcOffscreenCallBody(cpu, target);
#else
    RecompReturn result = cpu_dispatch_call_pc_pushed(cpu, target, site, 3, NULL);
#endif
    if (result == RECOMP_RETURN_NORMAL) cpu->PB = caller_bank;
    return result;
}
/* The target's bank is the running one, spelled out for the reader and for the
 * test that checks every target; a mirror of it may be running. */
static inline RecompReturn JsrGuest(CpuState *cpu, uint16_t pc, uint32_t target) {
    uint32_t bank = (uint32_t)cpu->PB << 16;
    PushNearFrame(cpu, pc);
    GuestBoundary(cpu, (uint16_t)target);
#ifdef KDC_OFFSCREEN
    return KdcOffscreenCallBody(cpu, bank | (uint16_t)target);
#else
    return cpu_dispatch_call_pc_pushed(cpu, bank | (uint16_t)target, bank | pc, 2, NULL);
#endif
}

#endif
