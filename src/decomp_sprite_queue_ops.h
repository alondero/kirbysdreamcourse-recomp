#ifndef KDC_DECOMP_SPRITE_QUEUE_OPS_H
#define KDC_DECOMP_SPRITE_QUEUE_OPS_H

/* Width-aware 65816 operation helpers. The expander switches the accumulator
 * width inside each record, so high-byte preservation in 8-bit mode is part
 * of the behavior, not an implementation detail. */
static inline void SetNZ8(CpuState *cpu, uint8 value) {
    cpu->P = (uint8)((cpu->P & ~(CPU_P_N | CPU_P_Z)) |
                     (value == 0 ? CPU_P_Z : 0) |
                     (value & 0x80 ? CPU_P_N : 0));
    cpu_p_to_mirrors(cpu);
}

static inline void SetFlagBits(CpuState *cpu, uint8 mask, uint8 bits) {
    cpu->P = (uint8)((cpu->P & ~mask) | bits);
    cpu_p_to_mirrors(cpu);
}

static inline void SetCarry(CpuState *cpu, int carry) {
    SetFlagBits(cpu, CPU_P_C, carry ? CPU_P_C : 0);
}

static inline void LdaValue(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        cpu_write_a8(cpu, (uint8)value);
        SetNZ8(cpu, (uint8)value);
    } else {
        cpu_write_a16(cpu, value);
        SetNZ16(cpu, value);
    }
}

static inline void LdxValue(CpuState *cpu, uint16 value) {
    if (cpu->x_flag) {
        cpu_write_x8(cpu, (uint8)value);
        SetNZ8(cpu, (uint8)value);
    } else {
        cpu_write_x16(cpu, value);
        SetNZ16(cpu, value);
    }
}

static inline void LdyValue(CpuState *cpu, uint16 value) {
    if (cpu->x_flag) {
        cpu_write_y8(cpu, (uint8)value);
        SetNZ8(cpu, (uint8)value);
    } else {
        cpu_write_y16(cpu, value);
        SetNZ16(cpu, value);
    }
}

static inline void AndValue(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        uint8 result = (uint8)((cpu->A & 0xff) & (value & 0xff));
        cpu_write_a8(cpu, result);
        SetNZ8(cpu, result);
    } else {
        uint16 result = (uint16)(cpu->A & value);
        cpu_write_a16(cpu, result);
        SetNZ16(cpu, result);
    }
}

static inline void OraValue(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        uint8 result = (uint8)((cpu->A & 0xff) | (value & 0xff));
        cpu_write_a8(cpu, result);
        SetNZ8(cpu, result);
    } else {
        uint16 result = (uint16)(cpu->A | value);
        cpu_write_a16(cpu, result);
        SetNZ16(cpu, result);
    }
}

static inline void AdcValue(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        uint16 a = (uint16)(cpu->A & 0xff);
        uint16 v = (uint16)(value & 0xff);
        uint16 result = (uint16)(a + v + (cpu->_flag_C ? 1 : 0));
        uint8 out = (uint8)result;
        uint8 overflow = (uint8)((~(a ^ v) & (a ^ result) & 0x80) ? CPU_P_V : 0);
        SetFlagBits(cpu, CPU_P_C | CPU_P_V,
                    (uint8)((result > 0xff ? CPU_P_C : 0) | overflow));
        cpu_write_a8(cpu, out);
        SetNZ8(cpu, out);
    } else {
        uint32_t a = cpu->A;
        uint32_t v = value;
        uint32_t result = a + v + (cpu->_flag_C ? 1u : 0u);
        uint16 out = (uint16)result;
        uint8 overflow = (uint8)((~(a ^ v) & (a ^ result) & 0x8000u) ? CPU_P_V : 0);
        SetFlagBits(cpu, CPU_P_C | CPU_P_V,
                    (uint8)((result > 0xffffu ? CPU_P_C : 0) | overflow));
        cpu_write_a16(cpu, out);
        SetNZ16(cpu, out);
    }
}

static inline void CmpA(CpuState *cpu, uint16 value) {
    if (cpu->m_flag) {
        uint8 a = (uint8)(cpu->A & 0xff);
        uint8 v = (uint8)(value & 0xff);
        uint8 result = (uint8)(a - v);
        SetCarry(cpu, a >= v);
        SetNZ8(cpu, result);
    } else {
        uint16 result = (uint16)(cpu->A - value);
        SetCarry(cpu, cpu->A >= value);
        SetNZ16(cpu, result);
    }
}

static inline void CpxValue(CpuState *cpu, uint16 value) {
    if (cpu->x_flag) {
        uint8 x = (uint8)(cpu->X & 0xff);
        uint8 v = (uint8)(value & 0xff);
        uint8 result = (uint8)(x - v);
        SetCarry(cpu, x >= v);
        SetNZ8(cpu, result);
    } else {
        uint16 result = (uint16)(cpu->X - value);
        SetCarry(cpu, cpu->X >= value);
        SetNZ16(cpu, result);
    }
}

static inline void AslA(CpuState *cpu) {
    if (cpu->m_flag) {
        uint8 value = (uint8)(cpu->A & 0xff);
        SetCarry(cpu, value & 0x80);
        value = (uint8)(value << 1);
        cpu_write_a8(cpu, value);
        SetNZ8(cpu, value);
    } else {
        uint16 value = cpu->A;
        SetCarry(cpu, value & 0x8000);
        value = (uint16)(value << 1);
        cpu_write_a16(cpu, value);
        SetNZ16(cpu, value);
    }
}

static inline void RolA8(CpuState *cpu) {
    uint8 value = (uint8)(cpu->A & 0xff);
    uint8 carry_in = cpu->_flag_C;
    SetCarry(cpu, value & 0x80);
    value = (uint8)((value << 1) | carry_in);
    cpu_write_a8(cpu, value);
    SetNZ8(cpu, value);
}

static inline void RorA8(CpuState *cpu) {
    uint8 value = (uint8)(cpu->A & 0xff);
    uint8 carry_in = cpu->_flag_C;
    SetCarry(cpu, value & 1);
    value = (uint8)((value >> 1) | (carry_in ? 0x80 : 0));
    cpu_write_a8(cpu, value);
    SetNZ8(cpu, value);
}

static inline void Xba(CpuState *cpu) {
    cpu->A = (uint16)((cpu->A >> 8) | ((cpu->A & 0xff) << 8));
    SetNZ8(cpu, (uint8)(cpu->A & 0xff));
}

static inline uint32_t EffectiveAbsIndex(CpuState *cpu, uint16 operand, uint16 index) {
    return (((uint32_t)cpu->DB << 16) + operand + index) & 0xffffffu;
}

static inline uint8 Read8At(CpuState *cpu, uint32_t effective) {
    return cpu_read8_paced(cpu, (uint8)(effective >> 16), (uint16)effective);
}

static inline uint16 Read16At(CpuState *cpu, uint32_t effective) {
    uint8 lo = Read8At(cpu, effective);
    uint8 hi = Read8At(cpu, (effective + 1) & 0xffffffu);
    return (uint16)(lo | ((uint16)hi << 8));
}

static inline uint16 ReadAbsY(CpuState *cpu, uint16 operand) {
    uint32_t effective = EffectiveAbsIndex(cpu, operand, cpu->Y);
    if (cpu->m_flag) return Read8At(cpu, effective);
    return Read16At(cpu, effective);
}

static inline uint16 ReadDp(CpuState *cpu, uint8 operand) {
    uint16 address = (uint16)(cpu->D + operand);
    if (cpu->m_flag) return cpu_read8_paced(cpu, 0, address);
    return cpu_read16_paced(cpu, 0, address);
}

static inline uint16 ReadDpXWidth(CpuState *cpu, uint8 operand) {
    uint16 address = (uint16)(cpu->D + operand);
    if (cpu->x_flag) return cpu_read8_paced(cpu, 0, address);
    return cpu_read16_paced(cpu, 0, address);
}

static inline void WriteDp(CpuState *cpu, uint8 operand, uint16 value) {
    uint16 address = (uint16)(cpu->D + operand);
    if (cpu->m_flag) cpu_write8_paced(cpu, 0, address, (uint8)value);
    else cpu_write16_paced(cpu, 0, address, value);
}

static inline void WriteDpX(CpuState *cpu, uint8 operand, uint16 value) {
    uint16 address = (uint16)(cpu->D + operand + cpu->X);
    if (cpu->m_flag) cpu_write8_paced(cpu, 0, address, (uint8)value);
    else cpu_write16_paced(cpu, 0, address, value);
}

static inline void WriteDpIndexWidth(CpuState *cpu, uint8 operand, uint16 value) {
    uint16 address = (uint16)(cpu->D + operand);
    if (cpu->x_flag) cpu_write8_paced(cpu, 0, address, (uint8)value);
    else cpu_write16_paced(cpu, 0, address, value);
}

static inline uint32_t ReadDpLongPointer(CpuState *cpu, uint8 operand) {
    uint16 base = (uint16)(cpu->D + operand);
    uint32_t lo = cpu_read8_paced(cpu, 0, base);
    uint32_t mid = cpu_read8_paced(cpu, 0, (uint16)(base + 1));
    uint32_t hi = cpu_read8_paced(cpu, 0, (uint16)(base + 2));
    return lo | (mid << 8) | (hi << 16);
}

static inline uint16 ReadDpLong(CpuState *cpu, uint8 operand, uint16 index) {
    uint32_t effective = (ReadDpLongPointer(cpu, operand) + index) & 0xffffffu;
    if (cpu->m_flag) return Read8At(cpu, effective);
    return Read16At(cpu, effective);
}

static inline void WriteDpLong8(CpuState *cpu, uint8 operand, uint8 value) {
    uint32_t effective = ReadDpLongPointer(cpu, operand);
    cpu_write8_paced(cpu, (uint8)(effective >> 16), (uint16)effective, value);
}

static inline void IncDp8(CpuState *cpu, uint8 operand) {
    uint16 address = (uint16)(cpu->D + operand);
    uint8 value = (uint8)(cpu_read8_paced(cpu, 0, address) + 1);
    cpu_write8_paced(cpu, 0, address, value);
    SetNZ8(cpu, value);
}

static inline void DecDp8(CpuState *cpu, uint8 operand) {
    uint16 address = (uint16)(cpu->D + operand);
    uint8 value = (uint8)(cpu_read8_paced(cpu, 0, address) - 1);
    cpu_write8_paced(cpu, 0, address, value);
    SetNZ8(cpu, value);
}

static inline void RorDp8(CpuState *cpu, uint8 operand) {
    uint16 address = (uint16)(cpu->D + operand);
    uint8 value = cpu_read8_paced(cpu, 0, address);
    uint8 carry_in = cpu->_flag_C;
    SetCarry(cpu, value & 1);
    value = (uint8)((value >> 1) | (carry_in ? 0x80 : 0));
    cpu_write8_paced(cpu, 0, address, value);
    SetNZ8(cpu, value);
}

static inline void Push8(CpuState *cpu, uint8 value) {
    cpu_write8_paced(cpu, 0, cpu->S, value);
    cpu->S = (uint16)(cpu->S - 1);
}

static inline void Push16(CpuState *cpu, uint16 value) {
    cpu_write8_paced(cpu, 0, cpu->S, (uint8)(value >> 8));
    cpu->S = (uint16)(cpu->S - 1);
    cpu_write8_paced(cpu, 0, cpu->S, (uint8)value);
    cpu->S = (uint16)(cpu->S - 1);
}

static inline uint8 Pop8(CpuState *cpu) {
    cpu->S = (uint16)(cpu->S + 1);
    return cpu_read8_paced(cpu, 0, cpu->S);
}

static inline uint16 Pop16(CpuState *cpu) {
    uint8 lo = Pop8(cpu);
    uint8 hi = Pop8(cpu);
    return (uint16)(lo | ((uint16)hi << 8));
}

static inline void PushReturn16(CpuState *cpu, uint16 return_minus_one) {
    Push16(cpu, return_minus_one);
}

#endif
