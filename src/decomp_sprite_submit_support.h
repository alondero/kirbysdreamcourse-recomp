#ifndef KDC_DECOMP_SPRITE_SUBMIT_SUPPORT_H
#define KDC_DECOMP_SPRITE_SUBMIT_SUPPORT_H

#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>

#include "beam_frame_driver.h"
#include "snes/snes.h"
#include "snes/snes_cycles.h"

extern Snes *g_snes;

static unsigned SpriteSubmitChargeBusCycles(CpuState *cpu, uint8 op) {
    unsigned memory_width = cpu->m_flag ? 1u : 2u;
    unsigned index_width = cpu->x_flag ? 1u : 2u;
    switch (op) {
        case 0x0a: case 0x1a: case 0x18: case 0x2a: case 0x38:
        case 0x6a: case 0x88: case 0x8a: case 0x98: case 0xa8:
        case 0xaa: case 0xbb: case 0xc8: case 0xe8: case 0xeb:
            return 1;
        case 0x09: case 0x29: case 0x49: case 0x69: case 0xa9:
        case 0xc9: case 0xe9:
            return 1 + memory_width;
        case 0xa0: case 0xa2: case 0xc0: case 0xe0:
            return 1 + index_width;
        case 0xc2: case 0xe2:
        case 0x10: case 0x30: case 0x50: case 0x70: case 0x80:
        case 0x90: case 0xb0: case 0xd0: case 0xf0:
            return 2;
        case 0x05: case 0x25: case 0x45: case 0x65: case 0xa5:
        case 0xc5: case 0xe5:
            return 2 + memory_width;
        case 0xa4: case 0xa6: case 0xc4: case 0xe4:
            return 2 + index_width;
        case 0x64: case 0x85: case 0x95:
            return 2 + memory_width;
        case 0x84: case 0x86: case 0x94: case 0x96:
            return 2 + index_width;
        case 0x06: case 0x26: case 0x46: case 0x66: case 0xc6:
        case 0xe6:
            return 2 + memory_width * 2u;
        case 0x0d: case 0x2d: case 0x4d: case 0x6d: case 0xad:
        case 0xcd: case 0xed:
        case 0x19: case 0x1d: case 0x39: case 0x3d: case 0x59:
        case 0x5d: case 0x79: case 0x7d: case 0xb9: case 0xbd:
        case 0xd9: case 0xdd: case 0xf9: case 0xfd:
        case 0x8d: case 0x9c: case 0x99: case 0x9d:
            return 3 + memory_width;
        case 0xac: case 0xae: case 0xcc: case 0xec:
        case 0xbc: case 0xbe:
            return 3 + index_width;
        case 0x8c: case 0x8e:
            return 3 + index_width;
        case 0x0e: case 0x2e: case 0x4e: case 0x6e: case 0xce:
        case 0xee: case 0x0c: case 0x1c:
            return 3 + memory_width * 2u;
        case 0x0f: case 0x2f: case 0x4f: case 0x6f: case 0x8f:
        case 0xaf: case 0xbf: case 0xcf: case 0xef:
            return 4 + memory_width;
        case 0x22:
            return 7;       /* JSL fetch(4) + push(3) */
        case 0x5c:
            return 4;       /* JMP long fetch(4) */
        case 0xa7: case 0xb7:
            return 7;       /* LDA [dp]/[dp],Y fetch(2) + pointer(3) + data(2) */
        case 0x20:
            return 5;
        case 0x60:
            return 3;
        case 0x6b:
            return 4;
        case 0x08: case 0x28:
            return 2;
        default:
            return 1;
    }
}

static unsigned SpriteSubmitFetchBytes(CpuState *cpu, uint8 op) {
    unsigned memory_width = cpu->m_flag ? 1u : 2u;
    unsigned index_width = cpu->x_flag ? 1u : 2u;
    switch (op) {
        case 0x09: case 0x29: case 0x49: case 0x69: case 0xa9:
        case 0xc9: case 0xe9:
            return 1 + memory_width;
        case 0xa0: case 0xa2: case 0xc0: case 0xe0:
            return 1 + index_width;
        case 0x05: case 0x06: case 0x10: case 0x25: case 0x26:
        case 0x30: case 0x45: case 0x46: case 0x50: case 0x64:
        case 0x65: case 0x66: case 0x70: case 0x80: case 0x84:
        case 0x85: case 0x86: case 0x90: case 0x94: case 0x95:
        case 0x96: case 0xa4: case 0xa5: case 0xa6: case 0xa7:
        case 0xb0: case 0xb7: case 0xc2: case 0xc4: case 0xc5:
        case 0xc6: case 0xd0: case 0xe2: case 0xe4: case 0xe5:
        case 0xe6: case 0xf0:
            return 2;
        case 0x0c: case 0x0d: case 0x0e: case 0x1c: case 0x19:
        case 0x1d: case 0x20: case 0x2d: case 0x2e: case 0x39:
        case 0x3d: case 0x4d: case 0x4e: case 0x59: case 0x5d:
        case 0x6d: case 0x6e: case 0x79: case 0x7d: case 0x8c:
        case 0x8d: case 0x8e: case 0x99: case 0x9c: case 0x9d:
        case 0xac: case 0xad: case 0xae: case 0xb9: case 0xbc:
        case 0xbd: case 0xbe: case 0xcc: case 0xcd: case 0xce:
        case 0xd9: case 0xdd: case 0xec: case 0xed: case 0xee:
        case 0xf9: case 0xfd:
            return 3;
        case 0x0f: case 0x1f: case 0x22: case 0x2f: case 0x3f:
        case 0x4f: case 0x5c: case 0x5f: case 0x6f: case 0x7f:
        case 0x8f: case 0x9f: case 0xaf: case 0xbf: case 0xcf:
        case 0xdf: case 0xef: case 0xff:
            return 4;
        default:
            return 1;
    }
}

#define SPRITE_SUBMIT_YIELD_DEPTH 16
static jmp_buf s_sprite_submit_yield_env[SPRITE_SUBMIT_YIELD_DEPTH];
static unsigned s_sprite_submit_yield_depth;
static uint32_t s_sprite_submit_yield_pc;

static void SpriteSubmitServiceCrossedHdma(CpuState *cpu) {
    snes_refresh_charge(); /* The interpreter settles after every opcode. */
    /* A due deadline yields first: its HDMA slot belongs to the frame driver,
     * which would otherwise rewind the guest clock. */
    if (!g_snes || interp_bridge_lle_master_deadline_reached(cpu))
        return;
    for (unsigned depth = 0; depth < 8; ++depth) {
        bool init = false;
        uint64_t event = snes_beam_frame_driver_next_hdma_event(&init);
        if (cpu->master_cycles < event)
            break;
        snes_sync_master_clock(g_snes, cpu->master_cycles);
        if (g_snes->beamMasterLast < event)
            break;
        snes_beam_frame_driver_service_hdma_event(init, event);
    }
}

static void SpriteSubmitInstructionBoundary(CpuState *cpu, uint16 pc) {
    SpriteSubmitServiceCrossedHdma(cpu);
    if (s_sprite_submit_yield_depth &&
        interp_bridge_lle_master_deadline_reached(cpu)) {
        s_sprite_submit_yield_pc = ((uint32_t)cpu->PB << 16) | pc;
        longjmp(s_sprite_submit_yield_env[s_sprite_submit_yield_depth - 1], 1);
    }
}

static void SpriteSubmitReturnBoundary(CpuState *cpu) {
    SpriteSubmitServiceCrossedHdma(cpu);
}

static RecompReturn SpriteSubmitRunProtected(CpuState *cpu,
                                             RecompReturn (*body)(CpuState *)) {
    if (s_sprite_submit_yield_depth >= SPRITE_SUBMIT_YIELD_DEPTH)
        return body(cpu);
    unsigned slot = s_sprite_submit_yield_depth++;
    if (setjmp(s_sprite_submit_yield_env[slot]) != 0) {
        uint32_t resume_pc = s_sprite_submit_yield_pc;
        s_sprite_submit_yield_depth = slot;
        return interp_bridge_lle_yield_unwind(cpu, resume_pc);
    }
    RecompReturn result = body(cpu);
    s_sprite_submit_yield_depth = slot;
    return result;
}

static void SpriteSubmitCharge(CpuState *cpu, uint16 pc, uint8 op,
                               int branch_taken) {
    SpriteSubmitInstructionBoundary(cpu, pc);
    int cycles = snes_instr_cpu_cycles(op, cpu->m_flag, cpu->x_flag,
                                       cpu->emulation, (cpu->D & 0xff) != 0,
                                       0, branch_taken, 0);
    unsigned bus_cycles = SpriteSubmitChargeBusCycles(cpu, op);
    unsigned fetch_bytes = SpriteSubmitFetchBytes(cpu, op);
    unsigned data_bus_cycles = bus_cycles > fetch_bytes
        ? bus_cycles - fetch_bytes : 0;
    unsigned fetch_internal_cycles = (unsigned)cycles > data_bus_cycles
        ? (unsigned)cycles - data_bus_cycles : 0;
    unsigned internal_cycles = fetch_internal_cycles > fetch_bytes
        ? fetch_internal_cycles - fetch_bytes : 0;
    uint32_t speed = cpu_region_speed(((uint32_t)cpu->PB << 16) | pc);
    cpu->cycles += (uint64_t)cycles;
    cpu->master_cycles += (uint64_t)fetch_bytes * speed +
                          (uint64_t)internal_cycles * SNES_CYC_INTERNAL;
}

static inline uint16_t SpriteSubmitReadAbs16(CpuState *cpu, uint16_t address) {
    return cpu_read16_paced(cpu, cpu->DB, address);
}

static inline void SpriteSubmitWriteAbs16(CpuState *cpu, uint16_t address,
                                          uint16_t value) {
    cpu_write16_paced(cpu, cpu->DB, address, value);
}

static inline uint16_t SpriteSubmitReadAbsX16(CpuState *cpu, uint16_t operand) {
    uint32_t effective = (((uint32_t)cpu->DB << 16) + operand + cpu->X) &
                         0xffffffu;
    return Read16At(cpu, effective);
}

static inline void SpriteSubmitWriteAbsX16(CpuState *cpu, uint16_t operand,
                                           uint16_t value) {
    uint32_t effective = (((uint32_t)cpu->DB << 16) + operand + cpu->X) &
                         0xffffffu;
    cpu_write8_paced(cpu, (uint8_t)(effective >> 16), (uint16_t)effective,
                     (uint8_t)value);
    uint32_t high = (effective + 1) & 0xffffffu;
    cpu_write8_paced(cpu, (uint8_t)(high >> 16), (uint16_t)high,
                     (uint8_t)(value >> 8));
}

static inline uint16_t SpriteSubmitReadLongIndirect(CpuState *cpu,
                                                    uint8_t operand) {
    uint32_t pointer = ReadDpLongPointer(cpu, operand);
    return Read16At(cpu, pointer);
}

static inline uint16_t SpriteSubmitReadLongIndirectY(CpuState *cpu,
                                                     uint8_t operand) {
    uint32_t pointer = ReadDpLongPointer(cpu, operand);
    uint32_t effective = (pointer + cpu->Y) & 0xffffffu;
    return Read16At(cpu, effective);
}

static inline void SpriteSubmitSbcValue(CpuState *cpu, uint16_t value) {
    if (cpu->m_flag) {
        uint16_t a = (uint16_t)(cpu->A & 0xff);
        uint16_t inverted = (uint16_t)((value & 0xff) ^ 0xff);
        uint16_t result = (uint16_t)(a + inverted + (cpu->_flag_C ? 1 : 0));
        uint8_t out = (uint8_t)result;
        uint8_t overflow = (uint8_t)(((a ^ result) & (inverted ^ result) & 0x80)
                                     ? CPU_P_V : 0);
        SetFlagBits(cpu, CPU_P_C | CPU_P_V,
                    (uint8_t)((result > 0xff ? CPU_P_C : 0) | overflow));
        cpu_write_a8(cpu, out);
        SetNZ8(cpu, out);
    } else {
        uint32_t a = cpu->A;
        uint32_t inverted = (uint16_t)(value ^ 0xffffu);
        uint32_t result = a + inverted + (cpu->_flag_C ? 1u : 0u);
        uint16_t out = (uint16_t)result;
        uint8_t overflow = (uint8_t)(((a ^ result) & (inverted ^ result) & 0x8000u)
                                     ? CPU_P_V : 0);
        SetFlagBits(cpu, CPU_P_C | CPU_P_V,
                    (uint8_t)((result > 0xffffu ? CPU_P_C : 0) | overflow));
        cpu_write_a16(cpu, out);
        SetNZ16(cpu, out);
    }
}

static inline void SpriteSubmitCpyValue(CpuState *cpu, uint16_t value) {
    if (cpu->x_flag) {
        uint8_t y = (uint8_t)(cpu->Y & 0xff);
        uint8_t v = (uint8_t)(value & 0xff);
        uint8_t result = (uint8_t)(y - v);
        SetCarry(cpu, y >= v);
        SetNZ8(cpu, result);
    } else {
        uint16_t result = (uint16_t)(cpu->Y - value);
        SetCarry(cpu, cpu->Y >= value);
        SetNZ16(cpu, result);
    }
}

static inline void SpriteSubmitTxA(CpuState *cpu) {
    if (cpu->m_flag) {
        cpu_write_a8(cpu, (uint8_t)cpu->X);
        SetNZ8(cpu, (uint8_t)cpu->A);
    } else {
        cpu_write_a16(cpu, cpu->X);
        SetNZ16(cpu, cpu->A);
    }
}

static inline void SpriteSubmitTyA(CpuState *cpu) {
    if (cpu->m_flag) {
        cpu_write_a8(cpu, (uint8_t)cpu->Y);
        SetNZ8(cpu, (uint8_t)cpu->A);
    } else {
        cpu_write_a16(cpu, cpu->Y);
        SetNZ16(cpu, cpu->A);
    }
}

static inline void SpriteSubmitTaY(CpuState *cpu) {
    if (cpu->x_flag) {
        cpu_write_y8(cpu, (uint8_t)cpu->A);
        SetNZ8(cpu, (uint8_t)cpu->Y);
    } else {
        cpu_write_y16(cpu, cpu->A);
        SetNZ16(cpu, cpu->Y);
    }
}

static inline void SpriteSubmitTaX(CpuState *cpu) {
    if (cpu->x_flag) {
        cpu_write_x8(cpu, (uint8_t)cpu->A);
        SetNZ8(cpu, (uint8_t)cpu->X);
    } else {
        cpu_write_x16(cpu, cpu->A);
        SetNZ16(cpu, cpu->X);
    }
}

static inline void OpSpriteLdxDp(CpuState *cpu, uint16_t pc, uint8_t operand) {
    SpriteSubmitCharge(cpu, pc, 0xa6, 0);
    LdxValue(cpu, ReadDpXWidth(cpu, operand));
}

static inline void OpSpriteStxDp(CpuState *cpu, uint16_t pc, uint8_t operand) {
    SpriteSubmitCharge(cpu, pc, 0x86, 0);
    WriteDpIndexWidth(cpu, operand, cpu->X);
}

static inline void OpSpriteLdaDp(CpuState *cpu, uint16_t pc, uint8_t operand) {
    SpriteSubmitCharge(cpu, pc, 0xa5, 0);
    LdaValue(cpu, ReadDp(cpu, operand));
}

static inline void OpSpriteStaDp(CpuState *cpu, uint16_t pc, uint8_t operand) {
    SpriteSubmitCharge(cpu, pc, 0x85, 0);
    WriteDp(cpu, operand, cpu->A);
}

static inline void OpSpriteLdaAbs(CpuState *cpu, uint16_t pc, uint16_t address) {
    SpriteSubmitCharge(cpu, pc, 0xad, 0);
    LdaValue(cpu, SpriteSubmitReadAbs16(cpu, address));
}

static inline void OpSpriteStaAbs(CpuState *cpu, uint16_t pc,
                                  uint16_t address) {
    SpriteSubmitCharge(cpu, pc, 0x8d, 0);
    SpriteSubmitWriteAbs16(cpu, address, cpu->A);
}

static inline void OpSpriteLdaAbsX(CpuState *cpu, uint16_t pc,
                                   uint16_t operand) {
    SpriteSubmitCharge(cpu, pc, 0xbd, 0);
    LdaValue(cpu, SpriteSubmitReadAbsX16(cpu, operand));
}

static inline void OpSpriteStaAbsX(CpuState *cpu, uint16_t pc,
                                   uint16_t operand) {
    SpriteSubmitCharge(cpu, pc, 0x9d, 0);
    SpriteSubmitWriteAbsX16(cpu, operand, cpu->A);
}

static inline void OpSpriteAdcAbsX(CpuState *cpu, uint16_t pc,
                                   uint16_t operand) {
    SpriteSubmitCharge(cpu, pc, 0x7d, 0);
    AdcValue(cpu, SpriteSubmitReadAbsX16(cpu, operand));
}

static inline void OpSpriteAdcAbs(CpuState *cpu, uint16_t pc,
                                  uint16_t address) {
    SpriteSubmitCharge(cpu, pc, 0x6d, 0);
    AdcValue(cpu, SpriteSubmitReadAbs16(cpu, address));
}

static inline void OpSpriteSbcAbs(CpuState *cpu, uint16_t pc,
                                  uint16_t address) {
    SpriteSubmitCharge(cpu, pc, 0xed, 0);
    SpriteSubmitSbcValue(cpu, SpriteSubmitReadAbs16(cpu, address));
}

static inline void OpSpriteCmpImm(CpuState *cpu, uint16_t pc,
                                  uint16_t value) {
    SpriteSubmitCharge(cpu, pc, 0xc9, 0);
    CmpA(cpu, value);
}

static inline void OpSpriteCpxImm(CpuState *cpu, uint16_t pc,
                                  uint16_t value) {
    SpriteSubmitCharge(cpu, pc, 0xe0, 0);
    CpxValue(cpu, value);
}

static inline void OpSpriteCpyImm(CpuState *cpu, uint16_t pc,
                                  uint16_t value) {
    SpriteSubmitCharge(cpu, pc, 0xc0, 0);
    SpriteSubmitCpyValue(cpu, value);
}

static inline void OpSpriteSec(CpuState *cpu, uint16_t pc) {
    SpriteSubmitCharge(cpu, pc, 0x38, 0);
    SetCarry(cpu, 1);
}

static inline void OpSpriteClc(CpuState *cpu, uint16_t pc) {
    SpriteSubmitCharge(cpu, pc, 0x18, 0);
    SetCarry(cpu, 0);
}

static inline void OpSpriteTay(CpuState *cpu, uint16_t pc) {
    SpriteSubmitCharge(cpu, pc, 0xa8, 0);
    SpriteSubmitTaY(cpu);
}

static inline void OpSpriteTax(CpuState *cpu, uint16_t pc) {
    SpriteSubmitCharge(cpu, pc, 0xaa, 0);
    SpriteSubmitTaX(cpu);
}

static inline void OpSpriteTya(CpuState *cpu, uint16_t pc) {
    SpriteSubmitCharge(cpu, pc, 0x98, 0);
    SpriteSubmitTyA(cpu);
}

static inline void OpSpriteTxa(CpuState *cpu, uint16_t pc) {
    SpriteSubmitCharge(cpu, pc, 0x8a, 0);
    SpriteSubmitTxA(cpu);
}

static inline void OpSpriteAslA(CpuState *cpu, uint16_t pc) {
    SpriteSubmitCharge(cpu, pc, 0x0a, 0);
    AslA(cpu);
}

static inline void OpSpriteBranch(CpuState *cpu, uint16_t pc, uint8_t op,
                                  int taken) {
    SpriteSubmitCharge(cpu, pc, op, taken);
}

static inline void OpSpriteLdaLongIndirectY(CpuState *cpu, uint16_t pc,
                                            uint8_t operand) {
    SpriteSubmitCharge(cpu, pc, 0xb7, 0);
    LdaValue(cpu, SpriteSubmitReadLongIndirectY(cpu, operand));
}

static inline void OpSpriteLdaLongIndirect(CpuState *cpu, uint16_t pc,
                                           uint8_t operand) {
    SpriteSubmitCharge(cpu, pc, 0xa7, 0);
    LdaValue(cpu, SpriteSubmitReadLongIndirect(cpu, operand));
}

#endif
