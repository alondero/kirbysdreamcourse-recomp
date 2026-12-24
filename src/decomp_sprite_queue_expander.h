#ifndef KDC_DECOMP_SPRITE_QUEUE_EXPANDER_H
#define KDC_DECOMP_SPRITE_QUEUE_EXPANDER_H

/* Specialized instruction helpers keep the reconstruction aligned with the
 * original byte-level contract while the control flow below remains explicit. */
static inline void OpBranch(CpuState *cpu, uint16 pc, uint8 op, int taken) {
    Charge(cpu, pc, op, taken);
}

static inline void OpLdaImm(CpuState *cpu, uint16 pc, uint16 value) {
    Charge(cpu, pc, 0xa9, 0);
    LdaValue(cpu, value);
}

static inline void OpLdyImm(CpuState *cpu, uint16 pc, uint16 value) {
    Charge(cpu, pc, 0xa0, 0);
    LdyValue(cpu, value);
}

static inline void OpLdaAbsY(CpuState *cpu, uint16 pc, uint16 operand) {
    uint32_t indexed = (uint32_t)operand + cpu->Y;
    int page_cross = (operand & 0xff00) != (indexed & 0xff00);
    Charge(cpu, pc, 0xb9, page_cross);
    LdaValue(cpu, ReadAbsY(cpu, operand));
}

static inline void OpAndImm(CpuState *cpu, uint16 pc, uint16 value) {
    Charge(cpu, pc, 0x29, 0);
    AndValue(cpu, value);
}

static inline void OpOraImm(CpuState *cpu, uint16 pc, uint16 value) {
    Charge(cpu, pc, 0x09, 0);
    OraValue(cpu, value);
}

static inline void OpOraDp(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0x05, 0);
    OraValue(cpu, ReadDp(cpu, operand));
}

static inline void OpCmpImm(CpuState *cpu, uint16 pc, uint16 value) {
    Charge(cpu, pc, 0xc9, 0);
    CmpA(cpu, value);
}

static inline void OpAdcDp(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0x65, 0);
    AdcValue(cpu, ReadDp(cpu, operand));
}

static inline void OpLdaDp(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0xa5, 0);
    LdaValue(cpu, ReadDp(cpu, operand));
}

static inline void OpStaDp(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0x85, 0);
    WriteDp(cpu, operand, cpu->A);
}

static inline void OpStzDp(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0x64, 0);
    WriteDp(cpu, operand, 0);
}

static inline void OpStaDpX(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0x95, 0);
    WriteDpX(cpu, operand, cpu->A);
}

static inline void OpRep(CpuState *cpu, uint16 pc, uint8 mask) {
    Charge(cpu, pc, 0xc2, 0);
    Rep(cpu, mask);
}

static inline void OpSep(CpuState *cpu, uint16 pc, uint8 mask) {
    Charge(cpu, pc, 0xe2, 0);
    cpu->P = (uint8)(cpu->P | mask);
    cpu_p_to_mirrors(cpu);
}

static inline void OpClc(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x18, 0);
    SetCarry(cpu, 0);
}

static inline void OpTay(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0xa8, 0);
    LdyValue(cpu, cpu->A);
}

static inline void OpTxa(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x8a, 0);
    LdaValue(cpu, cpu->X);
}

static inline void OpTya(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x98, 0);
    LdaValue(cpu, cpu->Y);
}

static inline void OpInx(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0xe8, 0);
    if (cpu->x_flag) {
        cpu_write_x8(cpu, (uint8)(cpu->X + 1));
        SetNZ8(cpu, (uint8)cpu->X);
    } else {
        cpu_write_x16(cpu, (uint16)(cpu->X + 1));
        SetNZ16(cpu, cpu->X);
    }
}

static inline void OpIny(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0xc8, 0);
    if (cpu->x_flag) {
        cpu_write_y8(cpu, (uint8)(cpu->Y + 1));
        SetNZ8(cpu, (uint8)cpu->Y);
    } else {
        cpu_write_y16(cpu, (uint16)(cpu->Y + 1));
        SetNZ16(cpu, cpu->Y);
    }
}

static inline void OpCpxDp(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0xe4, 0);
    CpxValue(cpu, ReadDpXWidth(cpu, operand));
}

static inline void OpAslA(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x0a, 0);
    AslA(cpu);
}

static inline void OpRolA8(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x2a, 0);
    RolA8(cpu);
}

static inline void OpRorA8(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x6a, 0);
    RorA8(cpu);
}

static inline void OpRorDp8(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0x66, 0);
    RorDp8(cpu, operand);
}

static inline void OpIncDp8(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0xe6, 0);
    IncDp8(cpu, operand);
}

static inline void OpDecDp8(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0xc6, 0);
    DecDp8(cpu, operand);
}

static inline void OpLdaDpLong(CpuState *cpu, uint16 pc, uint8 operand,
                               uint16 index, int indexed) {
    Charge(cpu, pc, indexed ? 0xb7 : 0xa7, 0);
    LdaValue(cpu, ReadDpLong(cpu, operand, index));
}

static inline void OpStaDpLong8(CpuState *cpu, uint16 pc, uint8 operand) {
    Charge(cpu, pc, 0x87, 0);
    WriteDpLong8(cpu, operand, (uint8)(cpu->A & 0xff));
}

static inline void OpPhy(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x5a, 0);
    if (cpu->x_flag) Push8(cpu, (uint8)cpu->Y);
    else Push16(cpu, cpu->Y);
}

static inline void OpPla(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x68, 0);
    if (cpu->m_flag) {
        uint8 value = Pop8(cpu);
        cpu_write_a8(cpu, value);
        SetNZ8(cpu, value);
    } else {
        uint16 value = Pop16(cpu);
        cpu_write_a16(cpu, value);
        SetNZ16(cpu, value);
    }
}

static inline void OpPlx(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0xfa, 0);
    if (cpu->x_flag) {
        uint8 value = Pop8(cpu);
        cpu_write_x8(cpu, value);
        SetNZ8(cpu, value);
    } else {
        uint16 value = Pop16(cpu);
        cpu_write_x16(cpu, value);
        SetNZ16(cpu, value);
    }
}

static inline void OpPhx(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0xda, 0);
    if (cpu->x_flag) Push8(cpu, (uint8)cpu->X);
    else Push16(cpu, cpu->X);
}

static inline void OpPhd(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x0b, 0);
    Push16(cpu, cpu->D);
}

static inline void OpPld(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x2b, 0);
    cpu->D = Pop16(cpu);
    SetNZ16(cpu, cpu->D);
}

static inline void OpPhb(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x8b, 0);
    Push8(cpu, cpu->DB);
}

static inline void OpPlb(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0xab, 0);
    cpu->DB = Pop8(cpu);
    SetNZ8(cpu, cpu->DB);
}

static inline void OpPea(CpuState *cpu, uint16 pc, uint16 value) {
    Charge(cpu, pc, 0xf4, 0);
    Push16(cpu, value);
}

static inline void OpPhp(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x08, 0);
    Push8(cpu, cpu->P);
}

static inline void OpPlp(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x28, 0);
    cpu->P = Pop8(cpu);
    cpu_p_to_mirrors(cpu);
}

static inline void OpRts(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x60, 0);
    (void)Pop16(cpu);
    BeamReturnBoundary(cpu);
}

static inline void OpRtl(CpuState *cpu, uint16 pc) {
    Charge(cpu, pc, 0x6b, 0);
    (void)Pop16(cpu);
    (void)Pop8(cpu);
    BeamReturnBoundary(cpu);
}

static inline void LayoutAdvance(CpuState *cpu, uint16 first_pc) {
    for (unsigned i = 0; i < 5; ++i)
        OpIny(cpu, (uint16)(first_pc + i));
    OpRep(cpu, (uint16)(first_pc + 5), CPU_P_M);
}

/* Returns nonzero when the record flags end the layout. The caller enters in
 * 8-bit accumulator mode at the shared rejection/continuation instruction. */
static inline int LayoutRejectedOrEnd(CpuState *cpu, uint16 flags_pc,
                                      uint16 advance_pc, uint16 end_branch_pc) {
    OpLdaAbsY(cpu, flags_pc, 4);
    int positive = !cpu->_flag_N;
    OpBranch(cpu, (uint16)(flags_pc + 3), 0x10, positive); /* BPL */
    if (positive) {
        LayoutAdvance(cpu, advance_pc);
        return 0;
    }
    OpBranch(cpu, end_branch_pc, 0x80, 1);                 /* BRA end */
    return 1;
}

static inline void DirectSelector(CpuState *cpu) {
    OpLdaImm(cpu, 0x8a45, 0x007e);
    OpStaDp(cpu, 0x8a48, 0x3d);
    OpLdaAbsY(cpu, 0x8a4a, 1);
    OpStaDp(cpu, 0x8a4d, 0x3b);
    OpIny(cpu, 0x8a4f);
    OpIny(cpu, 0x8a50);
    OpIny(cpu, 0x8a51);
    OpPhy(cpu, 0x8a52);
    OpLdyImm(cpu, 0x8a53, 0);
    OpLdaDpLong(cpu, 0x8a56, 0x3b, cpu->Y, 1);
    OpAslA(cpu, 0x8a58);
    OpStaDp(cpu, 0x8a59, 0x3a);
    OpPla(cpu, 0x8a5b);
    OpClc(cpu, 0x8a5c);
    OpAdcDp(cpu, 0x8a5d, 0x3a);
    OpTay(cpu, 0x8a5f);
    OpLdaAbsY(cpu, 0x8a60, 0);
    OpTay(cpu, 0x8a63);
    OpBranch(cpu, 0x8a64, 0x80, 1);
}

/* Returns nonzero when a priority command was consumed. The priority state in
 * DP $3F then applies to every following record until the expansion ends. */
static inline int QueuedPriority(CpuState *cpu) {
    OpLdaImm(cpu, 0x8d90, 0x007e);
    OpStaDp(cpu, 0x8d93, 0x3d);
    OpLdaAbsY(cpu, 0x8d95, 1);
    OpStaDp(cpu, 0x8d98, 0x3b);
    OpIny(cpu, 0x8d9a);
    OpIny(cpu, 0x8d9b);
    OpIny(cpu, 0x8d9c);
    OpLdaDpLong(cpu, 0x8d9d, 0x3b, 0, 0);
    OpAndImm(cpu, 0x8d9f, 3);
    Charge(cpu, 0x8da2, 0xeb, 0);       /* XBA */
    Xba(cpu);
    OpAslA(cpu, 0x8da3);
    OpAslA(cpu, 0x8da4);
    OpAslA(cpu, 0x8da5);
    OpAslA(cpu, 0x8da6);
    OpStaDp(cpu, 0x8da7, 0x3f);
    Charge(cpu, 0x8da9, 0x4c, 0);       /* JMP priority loop */
    return 1;
}

/* Expand one layout into the low OAM buffer. This is a structured translation
 * of the shared record loop. `direct` selects the $7F selector command used by
 * the direct expander; queued mode treats $7E as a priority-indirection command.
 * Each Native call runs the instructions up to its label, or none of them. */
static inline int ExpansionLoop(CpuState *cpu, int direct) {
    int priority = 0;
    LayoutSpans spans = LayoutSpansBegin(cpu);

    for (;;) {
        int priority_loop = !direct && priority;
        uint16 loop_pc = direct ? 0x8a6d : (priority_loop ? 0x8e39 : 0x8db9);
        uint16 link_pc = direct ? 0x8a3f : (priority_loop ? 0x8e2c : 0x8dac);
        uint16 advance_pc = direct ? 0x8a66 : (priority_loop ? 0x8e32 : 0x8db2);
        uint16 reject_pc = direct ? 0x8a91 : (priority_loop ? 0x8e58 : 0x8ddd);
        uint16 reject_branch_pc = direct ? 0x8a96 : (priority_loop ? 0x8e5d : 0x8de2);

        uint16 xbase = direct ? 0x8aa1 : (priority ? 0x8e6d : 0x8ded);
        if (NativePlaceY(&spans, cpu, loop_pc, priority)) goto place_x;

        OpLdaAbsY(cpu, loop_pc, 0);
        OpAndImm(cpu, (uint16)(loop_pc + 3), 0x00ff);

        if (!priority) {
            uint16 command = direct ? 0x007f : 0x007e;
            OpCmpImm(cpu, (uint16)(loop_pc + 6), command);
            int is_command = cpu->_flag_Z;
            OpBranch(cpu, (uint16)(loop_pc + 9), 0xf0, is_command);
            if (is_command) {
                if (direct) {
                    DirectSelector(cpu);
                } else {
                    priority = QueuedPriority(cpu);
                }
                continue;
            }
        }

        uint16 priority_offset = priority_loop ? 5 : 0;
        OpCmpImm(cpu, (uint16)(loop_pc + 11 - priority_offset), 0x0080);
        int below = !cpu->_flag_C;
        OpBranch(cpu, (uint16)(loop_pc + 14 - priority_offset), 0x90, below); /* BCC y-add */
        if (!below) {
            int is_link = cpu->_flag_Z;
            OpBranch(cpu, (uint16)(loop_pc + 16 - priority_offset), 0xf0, is_link);
            if (is_link) {
                OpLdaAbsY(cpu, link_pc, 1);
                OpTay(cpu, (uint16)(link_pc + 3));
                OpBranch(cpu, (uint16)(link_pc + 4), 0x80, 1);
                continue;
            }
            OpOraImm(cpu, (uint16)(loop_pc + 18 - priority_offset), 0xff00);
            OpClc(cpu, (uint16)(loop_pc + 21 - priority_offset));
        }

        OpAdcDp(cpu, (uint16)(loop_pc + 22 - priority_offset), 0x38);
        OpCmpImm(cpu, (uint16)(loop_pc + 24 - priority_offset), 0x00e0);
        int accept_y = !cpu->_flag_C;
        OpBranch(cpu, (uint16)(loop_pc + 27 - priority_offset), 0x90, accept_y);
        if (!accept_y) {
            OpCmpImm(cpu, (uint16)(loop_pc + 29 - priority_offset), 0xffe0);
            accept_y = cpu->_flag_C;
            OpBranch(cpu, (uint16)(loop_pc + 32 - priority_offset), 0xb0, accept_y);
        }

        if (!accept_y) {
            OpSep(cpu, (uint16)(loop_pc + 34 - priority_offset), CPU_P_M);
            if (LayoutRejectedOrEnd(cpu, reject_pc, advance_pc, reject_branch_pc))
                return priority;
            continue;
        }

        OpStaDpX(cpu, direct ? 0x8a98 : (priority ? 0x8e5f : 0x8de4), 1);
        OpLdaAbsY(cpu, direct ? 0x8a9a : (priority ? 0x8e61 : 0x8de6), 1);
        if (priority) {
            OpAndImm(cpu, 0x8e64, 0xcfff);
            OpOraDp(cpu, 0x8e67, 0x3f);
        }
        OpStaDpX(cpu, direct ? 0x8a9d : (priority ? 0x8e69 : 0x8de9), 2);
        OpSep(cpu, direct ? 0x8a9f : (priority ? 0x8e6b : 0x8deb), CPU_P_M);

    place_x:
        if (NativePlaceX(&spans, cpu, xbase)) goto pack_high_bits;
        OpStzDp(cpu, xbase, 0x3a);
        OpLdaAbsY(cpu, (uint16)(xbase + 2), 3);
        int positive_dx = !cpu->_flag_N;
        OpBranch(cpu, (uint16)(xbase + 5), 0x10, positive_dx);
        if (!positive_dx)
            OpDecDp8(cpu, (uint16)(xbase + 7), 0x3a);
        OpClc(cpu, (uint16)(xbase + 9));
        OpAdcDp(cpu, (uint16)(xbase + 10), 0x36);
        OpStaDpX(cpu, (uint16)(xbase + 12), 0);
        OpLdaDp(cpu, (uint16)(xbase + 14), 0x3a);
        OpAdcDp(cpu, (uint16)(xbase + 16), 0x37);

        int high_zero = cpu->_flag_Z;
        OpBranch(cpu, (uint16)(xbase + 18), 0xf0, high_zero);
        int valid_x = high_zero;
        if (!high_zero) {
            OpCmpImm(cpu, (uint16)(xbase + 20), 0x00ff);
            valid_x = cpu->_flag_Z;
            int invalid = !valid_x;
            OpBranch(cpu, (uint16)(xbase + 22), 0xd0, invalid);
            if (invalid) {
                uint16 shared_reject = direct ? 0x8a91 : (priority ? 0x8e58 : 0x8ddd);
                uint16 shared_advance = direct ? 0x8a66 : (priority ? 0x8e32 : 0x8db2);
                uint16 shared_end_branch = direct ? 0x8a96 : (priority ? 0x8e5d : 0x8de2);
                if (LayoutRejectedOrEnd(cpu, shared_reject, shared_advance,
                                        shared_end_branch))
                    return priority;
                continue;
            }
        }

    pack_high_bits:
        if (NativePackHighBits(&spans, cpu, (uint16)(xbase + 24))) goto advance;
        OpRolA8(cpu, (uint16)(xbase + 24));
        OpRorDp8(cpu, (uint16)(xbase + 25), 0x31);
        OpLdaAbsY(cpu, (uint16)(xbase + 27), 4);
        OpRorA8(cpu, (uint16)(xbase + 30));
        OpRorDp8(cpu, (uint16)(xbase + 31), 0x31);
        int no_flush = !cpu->_flag_C;
        OpBranch(cpu, (uint16)(xbase + 33), 0x90, no_flush);
        if (!no_flush) {
            OpLdaDp(cpu, (uint16)(xbase + 35), 0x31);
            OpStaDpLong8(cpu, (uint16)(xbase + 37), 0x2e);
            OpIncDp8(cpu, (uint16)(xbase + 39), 0x2e);
            OpLdaImm(cpu, (uint16)(xbase + 41), 0x80);
            OpStaDp(cpu, (uint16)(xbase + 43), 0x31);
        }

        OpInx(cpu, (uint16)(xbase + 45));
        OpInx(cpu, (uint16)(xbase + 46));
        OpInx(cpu, (uint16)(xbase + 47));
        OpInx(cpu, (uint16)(xbase + 48));
        OpLdaAbsY(cpu, (uint16)(xbase + 49), 4);
    advance:
        if (NativeAdvance(&spans, cpu, (uint16)(xbase + 52))) continue;
        int end_record = cpu->_flag_N;
        OpBranch(cpu, (uint16)(xbase + 52), 0x30, end_record); /* BMI */
        if (end_record)
            return priority;
        OpCpxDp(cpu, (uint16)(xbase + 54), 0x32);
        int continue_layout = !cpu->_flag_C;
        OpBranch(cpu, (uint16)(xbase + 56), 0x90, continue_layout);
        if (!continue_layout)
            return priority;

        LayoutAdvance(cpu, advance_pc);
    }
}

#endif
