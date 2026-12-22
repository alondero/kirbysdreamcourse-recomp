#ifndef KDC_DECOMP_PROJECTION_SUPPORT_H
#define KDC_DECOMP_PROJECTION_SUPPORT_H

static unsigned ProjectionChargeBusCycles(CpuState *cpu, uint8 op) {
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
        case 0x2f: case 0x4f: case 0x6f: case 0x8f: case 0xaf:
        case 0xbf: case 0xcf: case 0xef:
            return 4 + memory_width;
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

static unsigned ProjectionFetchBytes(CpuState *cpu, uint8 op) {
    unsigned memory_width = cpu->m_flag ? 1u : 2u;
    unsigned index_width = cpu->x_flag ? 1u : 2u;
    switch (op) {
        case 0x09: case 0x29: case 0x49: case 0x69: case 0xa9:
        case 0xc9: case 0xe9:
            return 1 + memory_width;
        case 0xa0: case 0xa2: case 0xc0: case 0xe0:
            return 1 + index_width;
        case 0x05: case 0x06: case 0x10: case 0x25: case 0x26:
        case 0x30: case 0x45: case 0x46: case 0x50: case 0x64: case 0x65: case 0x66: case 0x70:
        case 0x80: case 0x84: case 0x85: case 0x86: case 0x90:
        case 0x94: case 0x95: case 0x96: case 0xa4: case 0xa5:
        case 0xa6: case 0xb0: case 0xc2: case 0xc4: case 0xc5:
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
        case 0x2f: case 0x4f: case 0x6f: case 0x8f: case 0xaf:
        case 0xbf: case 0xcf: case 0xef:
            return 4;
        default:
            return 1;
    }
}

#define PROJECTION_DEADLINE_YIELD_DEPTH 16
static jmp_buf s_projection_yield_env[PROJECTION_DEADLINE_YIELD_DEPTH];
static unsigned s_projection_yield_depth;
static uint32_t s_projection_yield_pc;

static void ProjectionServiceCrossedHdma(CpuState *cpu) {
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

static void ProjectionBeamBoundary(CpuState *cpu, uint16 pc) {
    ProjectionServiceCrossedHdma(cpu);
    if (s_projection_yield_depth && interp_bridge_lle_master_deadline_reached(cpu)) {
        s_projection_yield_pc = ((uint32_t)cpu->PB << 16) | pc;
        longjmp(s_projection_yield_env[s_projection_yield_depth - 1], 1);
    }
}

static RecompReturn ProjectionRunProtected(CpuState *cpu, RecompReturn (*body)(CpuState *)) {
    if (s_projection_yield_depth >= PROJECTION_DEADLINE_YIELD_DEPTH)
        return body(cpu);
    unsigned slot = s_projection_yield_depth++;
    if (setjmp(s_projection_yield_env[slot]) != 0) {
        uint32_t resume_pc = s_projection_yield_pc;
        s_projection_yield_depth = slot;
        return interp_bridge_lle_yield_unwind(cpu, resume_pc);
    }
    RecompReturn result = body(cpu);
    s_projection_yield_depth = slot;
    return result;
}

static void ProjectionChargeNoBoundary(CpuState *cpu, uint16 pc, uint8 op, int branch_taken) {
    int cycles = snes_instr_cpu_cycles(op, cpu->m_flag, cpu->x_flag,
                                       cpu->emulation, (cpu->D & 0xff) != 0,
                                       0, branch_taken, 0);
    unsigned bus_cycles = ProjectionChargeBusCycles(cpu, op);
    unsigned fetch_bytes = ProjectionFetchBytes(cpu, op);
    unsigned data_bus_cycles = bus_cycles > fetch_bytes ? bus_cycles - fetch_bytes : 0;
    unsigned fetch_internal_cycles = (unsigned)cycles > data_bus_cycles
        ? (unsigned)cycles - data_bus_cycles : 0;
    unsigned internal_cycles = fetch_internal_cycles > fetch_bytes
        ? fetch_internal_cycles - fetch_bytes : 0;
    uint32_t speed = cpu_region_speed(((uint32_t)cpu->PB << 16) | pc);
    cpu->cycles += (uint64_t)cycles;
    cpu->master_cycles += (uint64_t)fetch_bytes * speed +
                          (uint64_t)internal_cycles * SNES_CYC_INTERNAL;
}

static void ProjectionCharge(CpuState *cpu, uint16 pc, uint8 op, int branch_taken) {
    ProjectionBeamBoundary(cpu, pc);
    ProjectionChargeNoBoundary(cpu, pc, op, branch_taken);
}

static void ProjectionSetNZ8(CpuState *cpu, uint8 value) {
    cpu->P = (uint8)((cpu->P & ~(CPU_P_N | CPU_P_Z)) |
                     (value == 0 ? CPU_P_Z : 0) |
                     (value & 0x80 ? CPU_P_N : 0));
    cpu_p_to_mirrors(cpu);
}

static void ProjectionSetNZ16(CpuState *cpu, uint16 value) {
    cpu->P = (uint8)((cpu->P & ~(CPU_P_N | CPU_P_Z)) |
                     (value == 0 ? CPU_P_Z : 0) |
                     (value & 0x8000 ? CPU_P_N : 0));
    cpu_p_to_mirrors(cpu);
}

static void ProjectionSetFlagBits(CpuState *cpu, uint8 mask, uint8 bits) {
    cpu->P = (uint8)((cpu->P & ~mask) | bits);
    cpu_p_to_mirrors(cpu);
}

static void ProjectionSetCarry(CpuState *cpu, int carry) {
    ProjectionSetFlagBits(cpu, CPU_P_C, carry ? CPU_P_C : 0);
}

static void ProjectionSetZero(CpuState *cpu, int zero) {
    ProjectionSetFlagBits(cpu, CPU_P_Z, zero ? CPU_P_Z : 0);
}

static void ProjectionRep(CpuState *cpu, uint8 mask) {
    cpu->P = (uint8)(cpu->P & ~mask);
    cpu_p_to_mirrors(cpu);
}

static void ProjectionSep(CpuState *cpu, uint8 mask) {
    cpu->P = (uint8)(cpu->P | mask);
    cpu_p_to_mirrors(cpu);
}

static void ProjectionLda(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        cpu_write_a8(cpu, (uint8)value);
        ProjectionSetNZ8(cpu, (uint8)value);
    } else {
        cpu_write_a16(cpu, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionLdx(CpuState *cpu, uint16 value) {
    if (cpu->x_flag) {
        cpu_write_x8(cpu, (uint8)value);
        ProjectionSetNZ8(cpu, (uint8)value);
    } else {
        cpu_write_x16(cpu, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionLdy(CpuState *cpu, uint16 value) {
    if (cpu->x_flag) {
        cpu_write_y8(cpu, (uint8)value);
        ProjectionSetNZ8(cpu, (uint8)value);
    } else {
        cpu_write_y16(cpu, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionAnd(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        uint8 result = (uint8)((cpu->A & 0xff) & (value & 0xff));
        cpu_write_a8(cpu, result);
        ProjectionSetNZ8(cpu, result);
    } else {
        uint16 result = (uint16)(cpu->A & value);
        cpu_write_a16(cpu, result);
        ProjectionSetNZ16(cpu, result);
    }
}

static void ProjectionOra(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        uint8 result = (uint8)((cpu->A & 0xff) | (value & 0xff));
        cpu_write_a8(cpu, result);
        ProjectionSetNZ8(cpu, result);
    } else {
        uint16 result = (uint16)(cpu->A | value);
        cpu_write_a16(cpu, result);
        ProjectionSetNZ16(cpu, result);
    }
}

static void ProjectionAdc(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        uint16 a = (uint16)(cpu->A & 0xff);
        uint16 v = (uint16)(value & 0xff);
        uint16 result = (uint16)(a + v + (cpu->_flag_C ? 1 : 0));
        uint8 out = (uint8)result;
        uint8 overflow = (uint8)((~(a ^ v) & (a ^ result) & 0x80) ? CPU_P_V : 0);
        ProjectionSetFlagBits(cpu, CPU_P_C | CPU_P_V,
                              (uint8)((result > 0xff ? CPU_P_C : 0) | overflow));
        cpu_write_a8(cpu, out);
        ProjectionSetNZ8(cpu, out);
    } else {
        uint32_t a = cpu->A;
        uint32_t v = value;
        uint32_t result = a + v + (cpu->_flag_C ? 1u : 0u);
        uint16 out = (uint16)result;
        uint8 overflow = (uint8)((~(a ^ v) & (a ^ result) & 0x8000u) ? CPU_P_V : 0);
        ProjectionSetFlagBits(cpu, CPU_P_C | CPU_P_V,
                              (uint8)((result > 0xffffu ? CPU_P_C : 0) | overflow));
        cpu_write_a16(cpu, out);
        ProjectionSetNZ16(cpu, out);
    }
}

static void ProjectionSbc(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        uint16 a = (uint16)(cpu->A & 0xff);
        uint16 inverted = (uint16)((value & 0xff) ^ 0xff);
        uint16 result = (uint16)(a + inverted + (cpu->_flag_C ? 1 : 0));
        uint8 out = (uint8)result;
        uint8 overflow = (uint8)(((a ^ result) & (inverted ^ result) & 0x80) ? CPU_P_V : 0);
        ProjectionSetFlagBits(cpu, CPU_P_C | CPU_P_V,
                              (uint8)((result > 0xff ? CPU_P_C : 0) | overflow));
        cpu_write_a8(cpu, out);
        ProjectionSetNZ8(cpu, out);
    } else {
        uint32_t a = cpu->A;
        uint32_t inverted = (uint16)(value ^ 0xffffu);
        uint32_t result = a + inverted + (cpu->_flag_C ? 1u : 0u);
        uint16 out = (uint16)result;
        uint8 overflow = (uint8)(((a ^ result) & (inverted ^ result) & 0x8000u) ? CPU_P_V : 0);
        ProjectionSetFlagBits(cpu, CPU_P_C | CPU_P_V,
                              (uint8)((result > 0xffffu ? CPU_P_C : 0) | overflow));
        cpu_write_a16(cpu, out);
        ProjectionSetNZ16(cpu, out);
    }
}

static void ProjectionCmp(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        uint8 a = (uint8)(cpu->A & 0xff);
        uint8 v = (uint8)(value & 0xff);
        uint8 result = (uint8)(a - v);
        ProjectionSetCarry(cpu, a >= v);
        ProjectionSetNZ8(cpu, result);
    } else {
        uint16 result = (uint16)(cpu->A - value);
        ProjectionSetCarry(cpu, cpu->A >= value);
        ProjectionSetNZ16(cpu, result);
    }
}

static void ProjectionCpx(CpuState *cpu, uint16 value) {
    if (cpu->x_flag) {
        uint8 x = (uint8)(cpu->X & 0xff);
        uint8 v = (uint8)(value & 0xff);
        uint8 result = (uint8)(x - v);
        ProjectionSetCarry(cpu, x >= v);
        ProjectionSetNZ8(cpu, result);
    } else {
        uint16 result = (uint16)(cpu->X - value);
        ProjectionSetCarry(cpu, cpu->X >= value);
        ProjectionSetNZ16(cpu, result);
    }
}

static void ProjectionAslA(CpuState *cpu) {
    if (cpu->m_flag) {
        uint8 value = (uint8)(cpu->A & 0xff);
        ProjectionSetCarry(cpu, value & 0x80);
        value = (uint8)(value << 1);
        cpu_write_a8(cpu, value);
        ProjectionSetNZ8(cpu, value);
    } else {
        uint16 value = cpu->A;
        ProjectionSetCarry(cpu, value & 0x8000);
        value = (uint16)(value << 1);
        cpu_write_a16(cpu, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionRolA(CpuState *cpu) {
    if (cpu->m_flag) {
        uint8 value = (uint8)(cpu->A & 0xff);
        uint8 carry_in = cpu->_flag_C;
        ProjectionSetCarry(cpu, value & 0x80);
        value = (uint8)((value << 1) | carry_in);
        cpu_write_a8(cpu, value);
        ProjectionSetNZ8(cpu, value);
    } else {
        uint16 value = cpu->A;
        uint8 carry_in = cpu->_flag_C;
        ProjectionSetCarry(cpu, value & 0x8000);
        value = (uint16)((value << 1) | carry_in);
        cpu_write_a16(cpu, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionIncA(CpuState *cpu) {
    if (cpu->m_flag) {
        uint8 value = (uint8)((cpu->A & 0xff) + 1);
        cpu_write_a8(cpu, value);
        ProjectionSetNZ8(cpu, value);
    } else {
        uint16 value = (uint16)(cpu->A + 1);
        cpu_write_a16(cpu, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionXba(CpuState *cpu) {
    cpu->A = (uint16)((cpu->A >> 8) | ((cpu->A & 0xff) << 8));
    ProjectionSetNZ8(cpu, (uint8)(cpu->A & 0xff));
}

static void ProjectionTax(CpuState *cpu) {
    if (cpu->x_flag) {
        cpu_write_x8(cpu, (uint8)cpu->A);
        ProjectionSetNZ8(cpu, (uint8)cpu->X);
    } else {
        cpu_write_x16(cpu, cpu->A);
        ProjectionSetNZ16(cpu, cpu->X);
    }
}

static void ProjectionTay(CpuState *cpu) {
    if (cpu->x_flag) {
        cpu_write_y8(cpu, (uint8)cpu->A);
        ProjectionSetNZ8(cpu, (uint8)cpu->Y);
    } else {
        cpu_write_y16(cpu, cpu->A);
        ProjectionSetNZ16(cpu, cpu->Y);
    }
}

static void ProjectionTxa(CpuState *cpu) {
    if (cpu->m_flag) {
        cpu_write_a8(cpu, (uint8)cpu->X);
        ProjectionSetNZ8(cpu, (uint8)cpu->A);
    } else {
        cpu_write_a16(cpu, cpu->X);
        ProjectionSetNZ16(cpu, cpu->A);
    }
}

static void ProjectionTya(CpuState *cpu) {
    if (cpu->m_flag) {
        cpu_write_a8(cpu, (uint8)cpu->Y);
        ProjectionSetNZ8(cpu, (uint8)cpu->A);
    } else {
        cpu_write_a16(cpu, cpu->Y);
        ProjectionSetNZ16(cpu, cpu->A);
    }
}

static void ProjectionTyx(CpuState *cpu) {
    if (cpu->x_flag) {
        cpu_write_x8(cpu, (uint8)cpu->Y);
        ProjectionSetNZ8(cpu, (uint8)cpu->X);
    } else {
        cpu_write_x16(cpu, cpu->Y);
        ProjectionSetNZ16(cpu, cpu->X);
    }
}

static void ProjectionInx(CpuState *cpu) {
    if (cpu->x_flag) {
        cpu_write_x8(cpu, (uint8)(cpu->X + 1));
        ProjectionSetNZ8(cpu, (uint8)cpu->X);
    } else {
        cpu_write_x16(cpu, (uint16)(cpu->X + 1));
        ProjectionSetNZ16(cpu, cpu->X);
    }
}

static void ProjectionDey(CpuState *cpu) {
    if (cpu->x_flag) {
        cpu_write_y8(cpu, (uint8)(cpu->Y - 1));
        ProjectionSetNZ8(cpu, (uint8)cpu->Y);
    } else {
        cpu_write_y16(cpu, (uint16)(cpu->Y - 1));
        ProjectionSetNZ16(cpu, cpu->Y);
    }
}

static uint16 ProjectionReadDp(CpuState *cpu, uint8 operand) {
    uint16 address = (uint16)(cpu->D + operand);
    if (cpu->m_flag) return cpu_read8_paced(cpu, 0, address);
    return cpu_read16_paced(cpu, 0, address);
}

static void ProjectionWriteDp(CpuState *cpu, uint8 operand, uint16 value) {
    uint16 address = (uint16)(cpu->D + operand);
    if (cpu->m_flag) cpu_write8_paced(cpu, 0, address, (uint8)value);
    else cpu_write16_paced(cpu, 0, address, value);
}

static uint16 ProjectionReadAbs(CpuState *cpu, uint16 addr) {
    if (cpu->m_flag) return cpu_read8_paced(cpu, cpu->DB, addr);
    return cpu_read16_paced(cpu, cpu->DB, addr);
}

static void ProjectionWriteAbs(CpuState *cpu, uint16 addr, uint16 value) {
    if (cpu->m_flag) cpu_write8_paced(cpu, cpu->DB, addr, (uint8)value);
    else cpu_write16_paced(cpu, cpu->DB, addr, value);
}

static uint8 ProjectionRead8At(CpuState *cpu, uint32_t effective) {
    return cpu_read8_paced(cpu, (uint8)(effective >> 16), (uint16)effective);
}

static uint16 ProjectionRead16At(CpuState *cpu, uint32_t effective) {
    uint8 lo = ProjectionRead8At(cpu, effective);
    uint8 hi = ProjectionRead8At(cpu, (effective + 1) & 0xffffffu);
    return (uint16)(lo | ((uint16)hi << 8));
}

static uint16 ProjectionReadAbsIndex(CpuState *cpu, uint16 operand, uint16 index) {
    uint32_t effective = (((uint32_t)cpu->DB << 16) + operand + index) & 0xffffffu;
    if (cpu->m_flag) return ProjectionRead8At(cpu, effective);
    return ProjectionRead16At(cpu, effective);
}

static void ProjectionWriteAbsIndex(CpuState *cpu, uint16 operand, uint16 index, uint16 value) {
    uint32_t effective = (((uint32_t)cpu->DB << 16) + operand + index) & 0xffffffu;
    cpu_write8_paced(cpu, (uint8)(effective >> 16), (uint16)effective, (uint8)value);
    if (!cpu->m_flag) {
        uint32_t high = (effective + 1) & 0xffffffu;
        cpu_write8_paced(cpu, (uint8)(high >> 16), (uint16)high, (uint8)(value >> 8));
    }
}

static uint16 ProjectionReadLong(CpuState *cpu, uint32_t addr24) {
    if (cpu->m_flag) return ProjectionRead8At(cpu, addr24);
    return ProjectionRead16At(cpu, addr24);
}

static uint16 ProjectionReadLongIndex(CpuState *cpu, uint32_t base24, uint16 index) {
    uint32_t effective = (base24 + index) & 0xffffffu;
    if (cpu->m_flag) return ProjectionRead8At(cpu, effective);
    return ProjectionRead16At(cpu, effective);
}

static void ProjectionWriteLong(CpuState *cpu, uint32_t addr24, uint16 value) {
    cpu_write8_paced(cpu, (uint8)(addr24 >> 16), (uint16)addr24, (uint8)value);
    if (!cpu->m_flag) {
        uint32_t high = (addr24 + 1) & 0xffffffu;
        cpu_write8_paced(cpu, (uint8)(high >> 16), (uint16)high, (uint8)(value >> 8));
    }
}

static void ProjectionRolDp(CpuState *cpu, uint8 operand) {
    uint16 value = ProjectionReadDp(cpu, operand);
    uint8 carry_in = cpu->_flag_C;
    if (cpu->m_flag) {
        uint8 v = (uint8)value;
        ProjectionSetCarry(cpu, v & 0x80);
        v = (uint8)((v << 1) | carry_in);
        ProjectionWriteDp(cpu, operand, v);
        ProjectionSetNZ8(cpu, v);
    } else {
        ProjectionSetCarry(cpu, value & 0x8000);
        value = (uint16)((value << 1) | carry_in);
        ProjectionWriteDp(cpu, operand, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionIncDp(CpuState *cpu, uint8 operand) {
    uint16 value = ProjectionReadDp(cpu, operand);
    if (cpu->m_flag) {
        uint8 v = (uint8)(value + 1);
        ProjectionWriteDp(cpu, operand, v);
        ProjectionSetNZ8(cpu, v);
    } else {
        value = (uint16)(value + 1);
        ProjectionWriteDp(cpu, operand, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionDecDp(CpuState *cpu, uint8 operand) {
    uint16 value = ProjectionReadDp(cpu, operand);
    if (cpu->m_flag) {
        uint8 v = (uint8)(value - 1);
        ProjectionWriteDp(cpu, operand, v);
        ProjectionSetNZ8(cpu, v);
    } else {
        value = (uint16)(value - 1);
        ProjectionWriteDp(cpu, operand, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionIncAbs(CpuState *cpu, uint16 addr) {
    uint16 value = ProjectionReadAbs(cpu, addr);
    if (cpu->m_flag) {
        uint8 v = (uint8)(value + 1);
        ProjectionWriteAbs(cpu, addr, v);
        ProjectionSetNZ8(cpu, v);
    } else {
        value = (uint16)(value + 1);
        ProjectionWriteAbs(cpu, addr, value);
        ProjectionSetNZ16(cpu, value);
    }
}

static void ProjectionTsbAbs(CpuState *cpu, uint16 addr) {
    uint16 value = ProjectionReadAbs(cpu, addr);
    uint16 mask = cpu->m_flag ? (uint16)(cpu->A & 0xff) : cpu->A;
    ProjectionSetZero(cpu, (value & mask) == 0);
    ProjectionWriteAbs(cpu, addr, (uint16)(value | mask));
}

static void ProjectionPush8(CpuState *cpu, uint8 value) {
    cpu_write8_paced(cpu, 0, cpu->S, value);
    cpu->S = (uint16)(cpu->S - 1);
}

static void ProjectionPush16(CpuState *cpu, uint16 value) {
    ProjectionPush8(cpu, (uint8)(value >> 8));
    ProjectionPush8(cpu, (uint8)value);
}

static uint8 ProjectionPop8(CpuState *cpu) {
    cpu->S = (uint16)(cpu->S + 1);
    return cpu_read8_paced(cpu, 0, cpu->S);
}

static uint16 ProjectionPop16(CpuState *cpu) {
    uint8 lo = ProjectionPop8(cpu);
    uint8 hi = ProjectionPop8(cpu);
    return (uint16)(lo | ((uint16)hi << 8));
}

#endif
