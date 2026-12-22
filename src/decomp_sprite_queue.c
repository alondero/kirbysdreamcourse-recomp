#include "decomp_sprite_queue.h"

#include <stdbool.h>
#include <setjmp.h>

#include "beam_frame_driver.h"
#include "common_cpu_infra.h"
#include "course_sprites.h"
#include "snes/snes.h"
#include "snes/snes_cycles.h"

extern Snes *g_snes;

static unsigned ChargeBusCycles(CpuState *cpu, uint8 op) {
    unsigned memory_width = cpu->m_flag ? 1u : 2u;
    unsigned index_width = cpu->x_flag ? 1u : 2u;
    switch (op) {
        case 0x0a: case 0x18: case 0x2a: case 0x6a: case 0x8a:
        case 0x98: case 0xa8: case 0xaa: case 0xc8: case 0xe8:
        case 0xeb:
            return 1;
        case 0x09: case 0x29: case 0xa9: case 0xc9:
            return 1 + memory_width;
        case 0xa0: case 0xa2:
            return 1 + index_width;
        case 0xc2: case 0xe2:
            return 2;
        case 0x10: case 0x30: case 0x50: case 0x70: case 0x80:
        case 0x90: case 0xb0: case 0xd0: case 0xf0:
            return 2;
        case 0x05: case 0x65: case 0xa5:
            return 2 + memory_width;
        case 0xa6: case 0xe4:
            return 2 + index_width;
        case 0x64: case 0x85: case 0x95:
            return 2 + memory_width;
        case 0x84: case 0x86:
            return 2 + index_width;
        case 0x66: case 0xc6: case 0xe6:
            return 2 + memory_width * 2u;
        case 0xa7: case 0xb7: case 0x87:
            return 5 + memory_width;
        case 0xad:
            return 3 + memory_width;
        case 0xae:
            return 3 + index_width;
        case 0x8e:
            return 3 + index_width;
        case 0x9c: case 0x9d:
            return 3 + memory_width;
        case 0xb9:
            return 3 + memory_width;
        case 0xbf: case 0xcf:
            return 4 + memory_width;
        case 0x4c:
            return 3;
        case 0x7c: case 0x20:
            return 5;
        case 0x60:
            return 3;
        case 0x6b:
            return 4;
        case 0x48: case 0x68:
            return 1 + memory_width;
        case 0x5a: case 0xda: case 0xfa:
            return 1 + index_width;
        case 0x08: case 0x28: case 0x8b: case 0xab:
            return 2;
        case 0x0b: case 0x2b:
            return 3;
        case 0xf4:
            return 5;
        default:
            return 1;
    }
}

static unsigned FetchBytes(CpuState *cpu, uint8 op) {
    unsigned memory_width = cpu->m_flag ? 1u : 2u;
    unsigned index_width = cpu->x_flag ? 1u : 2u;
    switch (op) {
        case 0x09: case 0x29: case 0xa9: case 0xc9:
            return 1 + memory_width;
        case 0xa0: case 0xa2:
            return 1 + index_width;
        case 0x05: case 0x10: case 0x30: case 0x50: case 0x64:
        case 0x65: case 0x66: case 0x70: case 0x80: case 0x84:
        case 0x85: case 0x86: case 0x87: case 0x90: case 0x95:
        case 0xa5: case 0xa6: case 0xa7: case 0xb0: case 0xb7:
        case 0xc2: case 0xc6: case 0xd0: case 0xe2: case 0xe4:
        case 0xe6: case 0xf0:
            return 2;
        case 0x20: case 0x4c: case 0x7c: case 0xad: case 0xae:
        case 0x8e: case 0x9c: case 0x9d: case 0xb9: case 0xf4:
            return 3;
        case 0xbf: case 0xcf:
            return 4;
        default:
            return 1;
    }
}

/* The previous instruction's paced data transfers are complete when the next
 * instruction is charged. That is the same boundary at which the interpreted
 * path samples the frame driver's scheduling deadline. Service any HDMA slot
 * first, as the driver does, then hand control back before the next guest
 * instruction so NMI/IRQ/frame-boundary ownership stays with the scheduler. */
#define DEADLINE_YIELD_DEPTH 16
static jmp_buf s_deadline_yield_env[DEADLINE_YIELD_DEPTH];
static unsigned s_deadline_yield_depth;
static uint32_t s_deadline_yield_pc;

static void ServiceCrossedHdma(CpuState *cpu) {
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

static void BeamInstructionBoundary(CpuState *cpu, uint16 pc) {
    ServiceCrossedHdma(cpu);
    if (s_deadline_yield_depth && interp_bridge_lle_master_deadline_reached(cpu)) {
        s_deadline_yield_pc = ((uint32_t)cpu->PB << 16) | pc;
        longjmp(s_deadline_yield_env[s_deadline_yield_depth - 1], 1);
    }
}

static void BeamReturnBoundary(CpuState *cpu) {
    ServiceCrossedHdma(cpu);
}

static RecompReturn RunProtected(CpuState *cpu, RecompReturn (*body)(CpuState *)) {
    if (s_deadline_yield_depth >= DEADLINE_YIELD_DEPTH)
        return body(cpu);
    unsigned slot = s_deadline_yield_depth++;
    if (setjmp(s_deadline_yield_env[slot]) != 0) {
        uint32_t resume_pc = s_deadline_yield_pc;
        s_deadline_yield_depth = slot;
        return interp_bridge_lle_yield_unwind(cpu, resume_pc);
    }
    RecompReturn result = body(cpu);
    s_deadline_yield_depth = slot;
    return result;
}

static void Charge(CpuState *cpu, uint16 pc, uint8 op, int branch_taken) {
    BeamInstructionBoundary(cpu, pc);
    int cycles = snes_instr_cpu_cycles(op, cpu->m_flag, cpu->x_flag,
                                       cpu->emulation, (cpu->D & 0xff) != 0,
                                       0, branch_taken, 0);
    unsigned bus_cycles = ChargeBusCycles(cpu, op);
    unsigned fetch_bytes = FetchBytes(cpu, op);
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

static void SetNZ16(CpuState *cpu, uint16 value) {
    cpu->P = (uint8)((cpu->P & ~(CPU_P_N | CPU_P_Z)) |
                     (value == 0 ? CPU_P_Z : 0) |
                     (value & 0x8000 ? CPU_P_N : 0));
    cpu_p_to_mirrors(cpu);
}

static void Rep(CpuState *cpu, uint8 mask) {
    cpu->P = (uint8)(cpu->P & ~mask);
    cpu_p_to_mirrors(cpu);
}

static uint16 ReadDp16(CpuState *cpu, uint8 addr) {
    return cpu_read16_paced(cpu, 0, (uint16)(cpu->D + addr));
}

static uint16 ReadAbs16(CpuState *cpu, uint16 addr) {
    return cpu_read16_paced(cpu, cpu->DB, addr);
}

static void WriteAbs16(CpuState *cpu, uint16 addr, uint16 value) {
    cpu_write16_paced(cpu, cpu->DB, addr, value);
}

static void WriteAbsX16(CpuState *cpu, uint16 addr, uint16 value) {
    uint32_t effective = ((uint32_t)cpu->DB << 16) + addr + cpu->X;
    cpu_write16_paced(cpu, (uint8)(effective >> 16), (uint16)effective, value);
}

#include "decomp_sprite_queue_ops.h"
#include "decomp_sprite_queue_expander.h"

static void Observe(CpuState *cpu, uint16 pc) {
    KdcObserveSprites(cpu, 0x800000u | pc);
}

static int NativeBinary16(CpuState *cpu) {
    return !cpu->emulation && !cpu->_flag_D && !cpu->m_flag && !cpu->x_flag;
}

static RecompReturn RunOriginal(CpuState *cpu, uint16 pc, uint8 frame_size) {
    uint32_t target = ((uint32_t)cpu->PB << 16) | pc;
    return interp_tier_run_call_frame(cpu, target, target, frame_size, NULL);
}

static void ClearQueueWords(CpuState *cpu, uint16 first_pc) {
    static const uint8 op_stz_abs = 0x9c;
    for (unsigned bucket = 0; bucket < 10; ++bucket) {
        uint16 count_addr = (uint16)(0x2884 + bucket * 0x182 + 0x180);
        Charge(cpu, (uint16)(first_pc + bucket * 3), op_stz_abs, 0);
        WriteAbs16(cpu, count_addr, 0);
    }
}

static RecompReturn KdcSpriteQueueClearRtlImpl(CpuState *cpu) {
    if (cpu->emulation || cpu->m_flag)
        return RunOriginal(cpu, 0x8841, 3);
    Observe(cpu, 0x8841);
    ClearQueueWords(cpu, 0x8841);
    Charge(cpu, 0x885f, 0x6b, 0);       /* RTL */
    (void)Pop16(cpu);
    (void)Pop8(cpu);
    BeamReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn KdcSpriteQueueClearNearImpl(CpuState *cpu) {
    if (cpu->emulation || cpu->_flag_D)
        return RunOriginal(cpu, 0x8ae1, 2);
    Observe(cpu, 0x8ae1);
    Charge(cpu, 0x8ae1, 0xc2, 0);       /* REP #$20 */
    Rep(cpu, CPU_P_M);
    ClearQueueWords(cpu, 0x8ae3);
    Charge(cpu, 0x8b01, 0x60, 0);       /* RTS */
    (void)Pop16(cpu);
    BeamReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn KdcSpriteQueueResetImpl(CpuState *cpu) {
    if (!NativeBinary16(cpu))
        return RunOriginal(cpu, 0x8823, 3);
    Observe(cpu, 0x8823);

    static const struct { uint16 value, address, pc; } init[] = {
        { 0x0600, 0x002c, 0x8823 },
        { 0x0800, 0x002e, 0x8829 },
        { 0x0800, 0x0032, 0x882f },
        { 0x0820, 0x0034, 0x8835 },
        { 0x8000, 0x0030, 0x883b },
    };
    for (unsigned i = 0; i < sizeof(init) / sizeof(init[0]); ++i) {
        Charge(cpu, init[i].pc, 0xa2, 0);          /* LDX # */
        cpu->X = init[i].value;
        SetNZ16(cpu, cpu->X);
        Charge(cpu, (uint16)(init[i].pc + 3), 0x8e, 0); /* STX abs */
        WriteAbs16(cpu, init[i].address, cpu->X);
    }

    Observe(cpu, 0x8841);
    ClearQueueWords(cpu, 0x8841);
    Charge(cpu, 0x885f, 0x6b, 0);       /* RTL */
    (void)Pop16(cpu);
    (void)Pop8(cpu);
    BeamReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn EnqueueCommon(CpuState *cpu, uint16 entry_pc) {
    if (cpu->A > 9) {
        uint16 fallback_pc = entry_pc == 0x8b02 ? 0x8b09 : entry_pc;
        return RunOriginal(cpu, fallback_pc, 3);
    }

    Observe(cpu, 0x8b09);

    Charge(cpu, 0x8b09, 0x0a, 0);       /* ASL A */
    uint8 carry = (uint8)(cpu->A >> 15);
    cpu->A = (uint16)(cpu->A << 1);
    cpu->P = (uint8)((cpu->P & ~CPU_P_C) | carry);
    cpu_p_to_mirrors(cpu);
    SetNZ16(cpu, cpu->A);

    Charge(cpu, 0x8b0a, 0xaa, 0);       /* TAX */
    cpu->X = cpu->A;
    SetNZ16(cpu, cpu->X);

    Charge(cpu, 0x8b0b, 0x7c, 0);       /* JMP ($8b0e,X) */
    unsigned bucket = cpu->X / 2;
    uint16 base = (uint16)(0x2884 + bucket * 0x182);
    uint32_t vector = (((uint32_t)cpu->PB << 16) + 0x8b0e + cpu->X) & 0xffffffu;
    uint16 arm_pc = Read16At(cpu, vector);

    Charge(cpu, arm_pc, 0xa5, 0);       /* LDA $c0 */
    cpu->A = ReadDp16(cpu, 0xc0);
    SetNZ16(cpu, cpu->A);

    Charge(cpu, (uint16)(arm_pc + 2), 0xae, 0); /* LDX count */
    cpu->X = ReadAbs16(cpu, (uint16)(base + 0x180));
    SetNZ16(cpu, cpu->X);

    Charge(cpu, (uint16)(arm_pc + 5), 0x9d, 0); /* STA layout,X */
    WriteAbsX16(cpu, base, cpu->A);

    Charge(cpu, (uint16)(arm_pc + 8), 0xa5, 0); /* LDA $c2 */
    cpu->A = ReadDp16(cpu, 0xc2);
    SetNZ16(cpu, cpu->A);

    Charge(cpu, (uint16)(arm_pc + 10), 0x9d, 0); /* STA x,X */
    WriteAbsX16(cpu, (uint16)(base + 0x80), cpu->A);

    Charge(cpu, (uint16)(arm_pc + 13), 0x98, 0); /* TYA */
    cpu->A = cpu->Y;
    SetNZ16(cpu, cpu->A);

    Charge(cpu, (uint16)(arm_pc + 14), 0x9d, 0); /* STA y,X */
    WriteAbsX16(cpu, (uint16)(base + 0x100), cpu->A);

    Charge(cpu, (uint16)(arm_pc + 17), 0xe8, 0); /* INX */
    cpu->X = (uint16)(cpu->X + 1);
    SetNZ16(cpu, cpu->X);
    Charge(cpu, (uint16)(arm_pc + 18), 0xe8, 0); /* INX */
    cpu->X = (uint16)(cpu->X + 1);
    SetNZ16(cpu, cpu->X);

    Charge(cpu, (uint16)(arm_pc + 19), 0x8e, 0); /* STX count */
    WriteAbs16(cpu, (uint16)(base + 0x180), cpu->X);

    Charge(cpu, (uint16)(arm_pc + 22), 0x6b, 0); /* RTL */
    (void)Pop16(cpu);
    (void)Pop8(cpu);
    BeamReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn KdcSpriteQueueEnqueueStagedImpl(CpuState *cpu) {
    if (!NativeBinary16(cpu))
        return RunOriginal(cpu, 0x8b02, 3);

    Charge(cpu, 0x8b02, 0x85, 0);       /* STA $c0 */
    cpu_write16_paced(cpu, 0, (uint16)(cpu->D + 0xc0), cpu->A);

    Charge(cpu, 0x8b04, 0x86, 0);       /* STX $c2 */
    cpu_write16_paced(cpu, 0, (uint16)(cpu->D + 0xc2), cpu->X);

    Charge(cpu, 0x8b06, 0xad, 0);       /* LDA $2880 */
    cpu->A = ReadAbs16(cpu, 0x2880);
    SetNZ16(cpu, cpu->A);

    return EnqueueCommon(cpu, 0x8b02);
}

static RecompReturn KdcSpriteQueueEnqueueImpl(CpuState *cpu) {
    if (!NativeBinary16(cpu))
        return RunOriginal(cpu, 0x8b09, 3);
    return EnqueueCommon(cpu, 0x8b09);
}

static uint16 ReadLongX16(CpuState *cpu, uint32_t base) {
    uint32_t effective = (base + cpu->X) & 0xffffffu;
    return Read16At(cpu, effective);
}

static void OpLdxImm(CpuState *cpu, uint16 pc, uint16 value) {
    Charge(cpu, pc, 0xa2, 0);
    LdxValue(cpu, value);
}

static void OpLdaLongX(CpuState *cpu, uint16 pc, uint32_t base) {
    Charge(cpu, pc, 0xbf, 0);
    LdaValue(cpu, ReadLongX16(cpu, base));
}

static void OpCmpLong(CpuState *cpu, uint16 pc, uint32_t base) {
    Charge(cpu, pc, 0xcf, 0);
    CmpA(cpu, Read16At(cpu, base));
}

static void OpLdaAbs(CpuState *cpu, uint16 pc, uint16 address) {
    Charge(cpu, pc, 0xad, 0);
    LdaValue(cpu, cpu_read16_paced(cpu, cpu->DB, address));
}

static RecompReturn ExpandQueuedBodyUnchecked(CpuState *cpu) {
    Charge(cpu, 0x8d89, 0xa6, 0);       /* LDX $2c */
    LdxValue(cpu, ReadDpXWidth(cpu, 0x2c));
    OpCpxDp(cpu, 0x8d8b, 0x32);
    int has_capacity = !cpu->_flag_C;
    OpBranch(cpu, 0x8d8d, 0x90, has_capacity);
    if (!has_capacity) {
        OpRts(cpu, 0x8d8f);
        return RECOMP_RETURN_NORMAL;
    }

    int priority = ExpansionLoop(cpu, 0);

    if (priority) {
        Charge(cpu, 0x8ea7, 0x86, 0);   /* STX $2c */
        WriteDpIndexWidth(cpu, 0x2c, cpu->X);
        OpRep(cpu, 0x8ea9, CPU_P_M);
        OpRts(cpu, 0x8eab);
    } else {
        Charge(cpu, 0x8e27, 0x86, 0);   /* STX $2c */
        WriteDpIndexWidth(cpu, 0x2c, cpu->X);
        OpRep(cpu, 0x8e29, CPU_P_M);
        OpRts(cpu, 0x8e2b);
    }
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn ExpandQueuedBody(CpuState *cpu) {
    return ExpandQueuedBodyUnchecked(cpu);
}

static RecompReturn KdcSpriteLayoutExpandQueuedImpl(CpuState *cpu) {
    if (cpu->emulation || cpu->_flag_D || cpu->m_flag || cpu->x_flag)
        return RunOriginal(cpu, 0x8d89, 2);
    return ExpandQueuedBody(cpu);
}

static RecompReturn KdcSpriteQueueConsumeImpl(CpuState *cpu) {
    if (cpu->emulation || cpu->_flag_D)
        return RunOriginal(cpu, 0x8c08, 2);

    OpRep(cpu, 0x8c08, CPU_P_M | CPU_P_X);
    OpLdaAbs(cpu, 0x8c0a, 0x2882);
    int skip_updater = cpu->_flag_N;
    OpBranch(cpu, 0x8c0d, 0x30, skip_updater);
    if (!skip_updater) {
        Charge(cpu, 0x8c0f, 0x20, 0);   /* JSR $8ed8 */
        PushReturn16(cpu, 0x8c11);
        uint32_t target = ((uint32_t)cpu->PB << 16) | 0x8ed8;
        uint32_t source = ((uint32_t)cpu->PB << 16) | 0x8c0f;
        RecompReturn r = cpu_dispatch_call_pc_pushed(cpu, target, source, 2, NULL);
        if (r != RECOMP_RETURN_NORMAL)
            return (RecompReturn)(r - 1);
    }

    Observe(cpu, 0x8c12);
    OpPhd(cpu, 0x8c12);
    OpPea(cpu, 0x8c13, 0);
    OpPld(cpu, 0x8c16);
    OpLdaAbs(cpu, 0x8c17, 0x009e);
    OpPea(cpu, 0x8c1a, 0x7e89);
    OpPlb(cpu, 0x8c1d);

    for (unsigned bucket = 0; bucket < 10; ++bucket) {
        uint16 base = (uint16)(0x2884 + bucket * 0x182);
        uint16 bucket_pc = (uint16)(0x8c1e + bucket * 0x24);
        uint16 call_pc = (uint16)(0x8c35 + bucket * 0x24);
        OpLdxImm(cpu, bucket_pc, 0);
        OpBranch(cpu, (uint16)(bucket_pc + 3), 0x80, 1);
        for (;;) {
            OpTxa(cpu, (uint16)(bucket_pc + 0x1d));
            OpCmpLong(cpu, (uint16)(bucket_pc + 0x1e),
                       0x7e0000u + (uint16)(base + 0x180));
            int process = !cpu->_flag_C;
            OpBranch(cpu, (uint16)(bucket_pc + 0x22), 0x90, process);
            if (!process)
                break;

            OpPhx(cpu, (uint16)(bucket_pc + 5));
            OpLdaLongX(cpu, (uint16)(bucket_pc + 6),
                       0x7e0000u + (uint16)(base + 0x80));
            OpStaDp(cpu, (uint16)(bucket_pc + 10), 0x36);
            OpLdaLongX(cpu, (uint16)(bucket_pc + 12),
                       0x7e0000u + (uint16)(base + 0x100));
            OpStaDp(cpu, (uint16)(bucket_pc + 16), 0x38);
            OpLdaLongX(cpu, (uint16)(bucket_pc + 18),
                       0x7e0000u + base);
            OpTay(cpu, (uint16)(bucket_pc + 22));

            Charge(cpu, call_pc, 0x20, 0);       /* JSR expander */
            PushReturn16(cpu, (uint16)(call_pc + 2));
            RecompReturn r = ExpandQueuedBody(cpu);
            if (r != RECOMP_RETURN_NORMAL)
                return (RecompReturn)(r - 1);

            OpPlx(cpu, (uint16)(call_pc + 3));
            OpInx(cpu, (uint16)(call_pc + 4));
            OpInx(cpu, (uint16)(call_pc + 5));
        }
    }

    OpPlb(cpu, 0x8d86);
    OpPld(cpu, 0x8d87);
    OpRts(cpu, 0x8d88);
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn ExpandDirectBody(CpuState *cpu) {
    OpPhp(cpu, 0x8a1e);
    OpPhd(cpu, 0x8a1f);
    OpPea(cpu, 0x8a20, 0);
    OpPld(cpu, 0x8a23);
    OpRep(cpu, 0x8a24, CPU_P_M | CPU_P_X);

    Charge(cpu, 0x8a26, 0x86, 0);       /* STX $36 */
    WriteDpIndexWidth(cpu, 0x36, cpu->X);
    Charge(cpu, 0x8a28, 0x84, 0);       /* STY $38 */
    WriteDpIndexWidth(cpu, 0x38, cpu->Y);
    OpTay(cpu, 0x8a2a);
    Charge(cpu, 0x8a2b, 0xa6, 0);       /* LDX $2c */
    LdxValue(cpu, ReadDpXWidth(cpu, 0x2c));
    OpCpxDp(cpu, 0x8a2d, 0x32);
    int has_capacity = !cpu->_flag_C;
    OpBranch(cpu, 0x8a2f, 0x90, has_capacity);
    if (!has_capacity) {
        OpPld(cpu, 0x8a31);
        OpPlp(cpu, 0x8a32);
        OpRts(cpu, 0x8a33);
        return RECOMP_RETURN_NORMAL;
    }

    OpPhb(cpu, 0x8a34);
    OpSep(cpu, 0x8a35, CPU_P_M);
    OpLdaDp(cpu, 0x8a37, 0x41);
    Charge(cpu, 0x8a39, 0x48, 0);       /* PHA */
    Push8(cpu, (uint8)(cpu->A & 0xff));
    OpPlb(cpu, 0x8a3a);
    OpRep(cpu, 0x8a3b, CPU_P_M);
    Observe(cpu, 0x8a3d);
    OpBranch(cpu, 0x8a3d, 0x80, 1);

    ExpansionLoop(cpu, 1);

    Charge(cpu, 0x8adb, 0x86, 0);       /* STX $2c */
    WriteDpIndexWidth(cpu, 0x2c, cpu->X);
    OpPlb(cpu, 0x8add);
    OpPld(cpu, 0x8ade);
    OpPlp(cpu, 0x8adf);
    OpRts(cpu, 0x8ae0);
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn KdcSpriteLayoutExpandDirectImpl(CpuState *cpu) {
    if (cpu->emulation || cpu->_flag_D)
        return RunOriginal(cpu, 0x8a1e, 2);
    return ExpandDirectBody(cpu);
}

static RecompReturn KdcSpriteLayoutExpandDirectOuterImpl(CpuState *cpu) {
    if (cpu->emulation || cpu->_flag_D)
        return RunOriginal(cpu, 0x8a1a, 3);

    Charge(cpu, 0x8a1a, 0x20, 0);       /* JSR $8a1e */
    PushReturn16(cpu, 0x8a1c);
    RecompReturn r = ExpandDirectBody(cpu);
    if (r != RECOMP_RETURN_NORMAL)
        return (RecompReturn)(r - 1);
    OpRtl(cpu, 0x8a1d);
    return RECOMP_RETURN_NORMAL;
}


RecompReturn KdcSpriteQueueClearRtl(CpuState *cpu) {
    return RunProtected(cpu, KdcSpriteQueueClearRtlImpl);
}

RecompReturn KdcSpriteQueueClearNear(CpuState *cpu) {
    return RunProtected(cpu, KdcSpriteQueueClearNearImpl);
}

RecompReturn KdcSpriteQueueReset(CpuState *cpu) {
    return RunProtected(cpu, KdcSpriteQueueResetImpl);
}

RecompReturn KdcSpriteQueueEnqueueStaged(CpuState *cpu) {
    return RunProtected(cpu, KdcSpriteQueueEnqueueStagedImpl);
}

RecompReturn KdcSpriteQueueEnqueue(CpuState *cpu) {
    return RunProtected(cpu, KdcSpriteQueueEnqueueImpl);
}

RecompReturn KdcSpriteLayoutExpandQueued(CpuState *cpu) {
    return RunProtected(cpu, KdcSpriteLayoutExpandQueuedImpl);
}

RecompReturn KdcSpriteQueueConsume(CpuState *cpu) {
    return RunProtected(cpu, KdcSpriteQueueConsumeImpl);
}

RecompReturn KdcSpriteLayoutExpandDirect(CpuState *cpu) {
    return RunProtected(cpu, KdcSpriteLayoutExpandDirectImpl);
}

RecompReturn KdcSpriteLayoutExpandDirectOuter(CpuState *cpu) {
    return RunProtected(cpu, KdcSpriteLayoutExpandDirectOuterImpl);
}
