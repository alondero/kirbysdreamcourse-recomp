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

#include "beam_frame_driver.h"
#include "common_cpu_infra.h"
#include "cpu_state.h"
#include "snes/snes.h"
#include "snes/snes_cycles.h"

extern Snes *g_snes;

typedef RecompReturn (*GuestBody)(CpuState *);

enum { GUEST_YIELD_DEPTH = 16 };
static jmp_buf s_guest_yield_env[GUEST_YIELD_DEPTH];
static unsigned s_guest_yield_depth;
static uint32_t s_guest_yield_pc;
static int s_op_internal_cycles;

/* ---- Instruction boundaries -------------------------------------------- */

static inline void GuestServiceCrossedHdma(CpuState *cpu) {
    if (!g_snes) return;
    for (unsigned i = 0; i < 8; ++i) {
        bool init = false;
        uint64_t event = snes_beam_frame_driver_next_hdma_event(&init);
        if (cpu->master_cycles < event) break;
        snes_sync_master_clock(g_snes, cpu->master_cycles);
        if (g_snes->beamMasterLast < event) break;
        snes_beam_frame_driver_service_hdma_event(init, event);
    }
}

/* The refresh stall is 40 clocks per scanline. Settling it late would sample a
 * deadline early by that much for every line the body has crossed. */
static inline void GuestSettleClock(CpuState *cpu) {
    snes_refresh_charge();
    if (g_snes) snes_sync_master_clock(g_snes, cpu->master_cycles);
}

/* Settle, then service HDMA only while no deadline is due. A due slot belongs
 * to the frame driver: servicing it here and yielding afterwards makes the
 * driver rewind the guest clock to the slot it was waiting for. */
static inline bool GuestDeadlineDue(CpuState *cpu) {
    GuestSettleClock(cpu);
    if (interp_bridge_lle_master_deadline_reached(cpu)) return true;
    GuestServiceCrossedHdma(cpu);
    return g_snes && g_snes->inIrq && !cpu->_flag_I;
}

static inline void GuestBoundary(CpuState *cpu, uint16_t pc) {
    if (GuestDeadlineDue(cpu) && s_guest_yield_depth) {
        s_guest_yield_pc = ((uint32_t)cpu->PB << 16) | pc;
        longjmp(s_guest_yield_env[s_guest_yield_depth - 1], 1);
    }
}

/* Abandon the C body and continue in the interpreter at the original PC. Used
 * for deadlines and for paths that wait on an interrupt handler. */
static inline RecompReturn GuestResumeOriginal(CpuState *cpu, uint16_t pc) {
    return interp_bridge_lle_yield_unwind(cpu, ((uint32_t)cpu->PB << 16) | pc);
}

static inline bool GuestNative(const CpuState *cpu) {
    return !cpu->emulation && !cpu->_flag_D;
}
static inline bool GuestNative16(const CpuState *cpu) {
    return GuestNative(cpu) && !cpu->m_flag && !cpu->x_flag;
}

static inline RecompReturn GuestRunOriginal(CpuState *cpu, uint16_t pc,
                                            uint8_t frame_size) {
    uint32_t target = ((uint32_t)cpu->PB << 16) | pc;
    return interp_tier_run_call_frame(cpu, target, target, frame_size, NULL);
}

/* Entry point of a recovered routine. The caller's return frame is already on
 * the guest stack; frame_size is 2 for JSR and 3 for JSL. An entry state the
 * recovered body does not describe runs the original bytes instead. */
static inline RecompReturn GuestEnter(CpuState *cpu, uint16_t pc,
                                      uint8_t frame_size, bool supported,
                                      GuestBody body) {
    if (!supported || s_guest_yield_depth >= GUEST_YIELD_DEPTH)
        return GuestRunOriginal(cpu, pc, frame_size);
    cpu_mirrors_to_p(cpu);
    unsigned slot = s_guest_yield_depth++;
    if (setjmp(s_guest_yield_env[slot]) != 0) {
        s_guest_yield_depth = slot;
        return interp_bridge_lle_yield_unwind(cpu, s_guest_yield_pc);
    }
    RecompReturn result = body(cpu);
    s_guest_yield_depth = slot;
    return result;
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
                                       0, taken, 0);
    unsigned length = OpLength(cpu, op);
    cpu->cycles += (uint64_t)cycles;
    cpu->master_cycles += (uint64_t)length *
        cpu_region_speed(((uint32_t)cpu->PB << 16) | pc);
    s_op_internal_cycles = cycles - (int)length;
}

static inline void OpEnd(CpuState *cpu) {
    if (s_op_internal_cycles > 0)
        cpu->master_cycles += (uint64_t)s_op_internal_cycles * SNES_CYC_INTERNAL;
}

/* ---- Bus ---------------------------------------------------------------- */

static inline uint8_t BusRead(CpuState *cpu, uint32_t ea) {
    --s_op_internal_cycles;
    return cpu_read8_paced(cpu, (uint8_t)(ea >> 16), (uint16_t)ea);
}

static inline void BusWrite(CpuState *cpu, uint32_t ea, uint8_t value) {
    --s_op_internal_cycles;
    cpu_write8_paced(cpu, (uint8_t)(ea >> 16), (uint16_t)ea, value);
}

/* Direct-page and stack words wrap inside bank zero; others carry onward. */
static inline uint32_t NextByte(uint32_t ea, bool bank0) {
    return bank0 ? (uint16_t)(ea + 1) : (ea + 1) & 0xffffffu;
}

static inline uint16_t BusLoad(CpuState *cpu, uint32_t ea, bool bank0, bool byte) {
    uint16_t value = BusRead(cpu, ea);
    if (!byte) value |= (uint16_t)(BusRead(cpu, NextByte(ea, bank0)) << 8);
    return value;
}

static inline void BusStore(CpuState *cpu, uint32_t ea, bool bank0, bool byte,
                            uint16_t value) {
    BusWrite(cpu, ea, (uint8_t)value);
    if (!byte) BusWrite(cpu, NextByte(ea, bank0), (uint8_t)(value >> 8));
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
static inline uint32_t EaLongX(CpuState *cpu, uint32_t a) {
    return (a + cpu->X) & 0xffffffu;
}
static inline uint32_t EaDpLongPointer(CpuState *cpu, uint8_t d) {
    uint32_t low = BusLoad(cpu, EaDp(cpu, d), true, false);
    return low | ((uint32_t)BusRead(cpu, EaDp(cpu, (uint8_t)(d + 2))) << 16);
}
static inline uint32_t EaDpLongPointerY(CpuState *cpu, uint8_t d) {
    return (EaDpLongPointer(cpu, d) + cpu->Y) & 0xffffffu;
}

/* ---- Registers and flags ------------------------------------------------ */

static inline void SetFlag(CpuState *cpu, uint8_t bit, uint8_t *mirror, bool on) {
    cpu->P = (uint8_t)(on ? cpu->P | bit : cpu->P & ~bit);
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
        GUEST_OP(absx, apply(cpu, BusLoad(cpu, EaAbsX(cpu, a), false, cpu->m_flag))); } \
    static inline void Name##AbsY(CpuState *cpu, uint16_t pc, uint16_t a) { \
        GUEST_OP(absy, apply(cpu, BusLoad(cpu, EaAbsY(cpu, a), false, cpu->m_flag))); } \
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
    GUEST_OP(0xbe, SetX(cpu, BusLoad(cpu, EaAbsY(cpu, a), false, cpu->x_flag)));
}
static inline void LdyAbsX(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xbc, SetY(cpu, BusLoad(cpu, EaAbsX(cpu, a), false, cpu->x_flag)));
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
static inline void IncAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xee, ModifyAdd(cpu, EaAbs(cpu, a), false, 1));
}
static inline void DecAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xce, ModifyAdd(cpu, EaAbs(cpu, a), false, -1));
}
static inline void DecAbsX(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0xde, ModifyAdd(cpu, EaAbsX(cpu, a), false, -1));
}
static inline void LsrAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x4e, uint32_t ea = EaAbs(cpu, a);
             uint16_t v = BusLoad(cpu, ea, false, cpu->m_flag);
             ModifyStore(cpu, ea, false, (uint16_t)(v >> 1));
             SetC(cpu, v & 1); SetNZ(cpu, (uint16_t)(v >> 1), cpu->m_flag));
}
/* TSB/TRB: Z reports A AND memory; memory gains or loses the bits in A. */
static inline void TestAndModify(CpuState *cpu, uint32_t ea, bool set) {
    uint16_t v = BusLoad(cpu, ea, false, cpu->m_flag);
    uint16_t hit = (uint16_t)(v & cpu->A & (cpu->m_flag ? 0xff : 0xffff));
    ModifyStore(cpu, ea, false, (uint16_t)(set ? v | cpu->A : v & ~cpu->A));
    SetFlag(cpu, CPU_P_Z, &cpu->_flag_Z, hit == 0);
}
static inline void TsbAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x0c, TestAndModify(cpu, EaAbs(cpu, a), true));
}
static inline void TrbAbs(CpuState *cpu, uint16_t pc, uint16_t a) {
    GUEST_OP(0x1c, TestAndModify(cpu, EaAbs(cpu, a), false));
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
GUEST_IMPLIED(Tax, 0xaa, SetX(cpu, cpu->A))
GUEST_IMPLIED(Tay, 0xa8, SetY(cpu, cpu->A))
GUEST_IMPLIED(Txa, 0x8a, SetA(cpu, cpu->X))
GUEST_IMPLIED(Tya, 0x98, SetA(cpu, cpu->Y))
GUEST_IMPLIED(Txy, 0x9b, SetY(cpu, cpu->X))
GUEST_IMPLIED(Tyx, 0xbb, SetX(cpu, cpu->Y))
GUEST_IMPLIED(Tdc, 0x7b, cpu->A = cpu->D; SetNZ(cpu, cpu->A, false))
GUEST_IMPLIED(Tcd, 0x5b, cpu->D = cpu->A; SetNZ(cpu, cpu->D, false))
GUEST_IMPLIED(Xba, 0xeb, cpu->A = (uint16_t)(cpu->A >> 8 | cpu->A << 8);
              SetNZ(cpu, cpu->A, true))
GUEST_IMPLIED(AslA, 0x0a, SetC(cpu, cpu->A & (cpu->m_flag ? 0x80 : 0x8000));
              SetA(cpu, (uint16_t)(cpu->A << 1)))
GUEST_IMPLIED(LsrA, 0x4a, uint16_t v = cpu->m_flag ? cpu->A & 0xff : cpu->A;
              SetC(cpu, v & 1); SetA(cpu, (uint16_t)(v >> 1)))
GUEST_IMPLIED(Pha, 0x48, PushSized(cpu, cpu->A, cpu->m_flag))
GUEST_IMPLIED(Phx, 0xda, PushSized(cpu, cpu->X, cpu->x_flag))
GUEST_IMPLIED(Phy, 0x5a, PushSized(cpu, cpu->Y, cpu->x_flag))
GUEST_IMPLIED(Pla, 0x68, SetA(cpu, PopSized(cpu, cpu->m_flag)))
GUEST_IMPLIED(Plx, 0xfa, SetX(cpu, PopSized(cpu, cpu->x_flag)))
GUEST_IMPLIED(Ply, 0x7a, SetY(cpu, PopSized(cpu, cpu->x_flag)))
GUEST_IMPLIED(Phb, 0x8b, PushByte(cpu, cpu->DB))
GUEST_IMPLIED(Plb, 0xab, cpu->DB = PopByte(cpu); SetNZ(cpu, cpu->DB, true))
GUEST_IMPLIED(Phd, 0x0b, PushWord(cpu, cpu->D))
GUEST_IMPLIED(Pld, 0x2b, cpu->D = PopWord(cpu); SetNZ(cpu, cpu->D, false))
GUEST_IMPLIED(Php, 0x08, PushByte(cpu, cpu->P))

static inline void ApplyStatus(CpuState *cpu, uint8_t p) {
    cpu->P = p;
    cpu_p_to_mirrors(cpu);
    if (cpu->x_flag) { cpu->X &= 0xff; cpu->Y &= 0xff; }
}
GUEST_IMPLIED(Plp, 0x28, ApplyStatus(cpu, PopByte(cpu)))
static inline void Rep(CpuState *cpu, uint16_t pc, uint8_t bits) {
    GUEST_OP(0xc2, ApplyStatus(cpu, (uint8_t)(cpu->P & ~bits)));
}
static inline void Sep(CpuState *cpu, uint16_t pc, uint8_t bits) {
    GUEST_OP(0xe2, ApplyStatus(cpu, (uint8_t)(cpu->P | bits)));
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

#define GUEST_BRANCH(Name, op, condition) \
    static inline bool Name(CpuState *cpu, uint16_t pc) { \
        bool taken = (condition); \
        OpBegin(cpu, pc, op, taken); \
        OpEnd(cpu); \
        return taken; }

GUEST_BRANCH(Bpl, 0x10, !cpu->_flag_N)
GUEST_BRANCH(Bmi, 0x30, cpu->_flag_N)
GUEST_BRANCH(Bcc, 0x90, !cpu->_flag_C)
GUEST_BRANCH(Bcs, 0xb0, cpu->_flag_C)
GUEST_BRANCH(Bne, 0xd0, !cpu->_flag_Z)
GUEST_BRANCH(Beq, 0xf0, cpu->_flag_Z)

static inline void Bra(CpuState *cpu, uint16_t pc) { GUEST_OP(0x80, (void)0); }
static inline void JmpAbs(CpuState *cpu, uint16_t pc) { GUEST_OP(0x4c, (void)0); }

/* JMP (table,X): returns the 16-bit target read from the program bank. */
static inline uint16_t JmpTableX(CpuState *cpu, uint16_t pc, uint16_t table) {
    uint16_t target = 0;
    GUEST_OP(0x7c, uint32_t bank = (uint32_t)cpu->PB << 16;
             uint16_t slot = (uint16_t)(table + cpu->X);
             target = BusRead(cpu, bank | slot);
             target |= (uint16_t)(BusRead(cpu, bank | (uint16_t)(slot + 1)) << 8));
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
static inline RecompReturn JsrBody(CpuState *cpu, uint16_t pc, GuestBody body) {
    GUEST_OP(0x20, PushWord(cpu, (uint16_t)(pc + 2)));
    return body(cpu);
}
static inline void PushLongFrame(CpuState *cpu, uint16_t pc, uint8_t bank) {
    GUEST_OP(0x22, PushByte(cpu, cpu->PB); PushWord(cpu, (uint16_t)(pc + 3)));
    cpu->PB = bank;
}
/* JSL to a recovered routine in the same unit. */
static inline RecompReturn JslBody(CpuState *cpu, uint16_t pc, uint8_t bank,
                                   GuestBody body) {
    uint8_t caller_bank = cpu->PB;
    PushLongFrame(cpu, pc, bank);
    RecompReturn result = body(cpu);
    if (result == RECOMP_RETURN_NORMAL) cpu->PB = caller_bank;
    return result;
}
/* Calls to any other routine, recovered or not, through the runtime. */
static inline RecompReturn JslGuest(CpuState *cpu, uint16_t pc, uint32_t target) {
    uint32_t site = ((uint32_t)cpu->PB << 16) | pc;
    uint8_t caller_bank = cpu->PB;
    PushLongFrame(cpu, pc, (uint8_t)(target >> 16));
    GuestSettleClock(cpu);
    RecompReturn result = cpu_dispatch_call_pc_pushed(cpu, target, site, 3, NULL);
    if (result == RECOMP_RETURN_NORMAL) cpu->PB = caller_bank;
    return result;
}
static inline RecompReturn JsrGuest(CpuState *cpu, uint16_t pc, uint16_t target) {
    uint32_t bank = (uint32_t)cpu->PB << 16;
    GUEST_OP(0x20, PushWord(cpu, (uint16_t)(pc + 2)));
    GuestSettleClock(cpu);
    return cpu_dispatch_call_pc_pushed(cpu, bank | target, bank | pc, 2, NULL);
}

#endif
