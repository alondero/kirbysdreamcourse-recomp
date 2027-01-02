/* Stage 4 entries (docs/decompilation.md): the two waits for a frame, $80:8471 and
 * $80:84CC, and the returns of tasks to the scheduler's pass, $80:E178-$80:E3D4. */
#include "decomp_stage4_entries.h"

#include "decomp_65816.h"
#include "decomp_frame_core.h"
#include "decomp_task_scheduler.h"

enum {
    FRAME_FLAG = 0x4d,               /* the NMI sets it */
    FRAME_POLL = 0x8471, BLANK_POLL = 0x84cc,
    POLL_BRANCH = 3,                 /* from a poll to its BEQ */
    POLL_OPERAND = 0xfb,             /* the BEQ's operand, left on the bus when taken */
};

/* A wait is LDA FRAME_FLAG, BEQ back to it. Only the NMI sets the flag, so inside a
 * quiet window every turn finds it clear: charge all the turns that fit at once. The
 * turn that follows settles the beam like any other instruction. */
static void SkipIdleTurns(CpuState *cpu, uint16_t poll) {
    enum { FETCHED = 5, TURN_CYCLES = 7 };       /* LDA 4 cycles; BEQ, taken, 3 */
    GuestBoundary(cpu, poll);
    if (!GuestQuiet(cpu) || cpu_wram_offset(cpu->DB, FRAME_FLAG) != FRAME_FLAG || cpu->ram[FRAME_FLAG]) return;
    const unsigned turn = FETCHED * FetchClocks(cpu, poll) + SNES_CYC_SLOW + SNES_CYC_INTERNAL;
    const uint64_t turns = (g_guest_quiet_until - 1 - cpu->master_cycles) / turn;
    if (!turns) return;
    cpu->master_cycles += turns * turn;
    cpu->cycles += turns * TURN_CYCLES;
    cpu->open_bus = POLL_OPERAND;
    SetA(cpu, 0);
}

/* Until the flag is set. The end of a frame can leave the wait at either instruction. */
static void PollFrameFlag(CpuState *cpu, uint16_t poll) {
    bool load = g_guest_resume_pc == poll;
    g_guest_resume_pc = 0;
    do {
        if (load) {
            SkipIdleTurns(cpu, poll);
            LdaAbs(cpu, poll, FRAME_FLAG);
        }
        load = true;
        if (!Beq(cpu, (uint16_t)(poll + POLL_BRANCH))) return;
        cpu->open_bus = POLL_OPERAND;
    } while (true);
}
static RecompReturn FramePoll(CpuState *cpu) {
    PollFrameFlag(cpu, FRAME_POLL);
    Bra(cpu, 0x8476);
    return KdcHleFrameWaitDone(cpu);
}
static RecompReturn BlankPoll(CpuState *cpu) {
    PollFrameFlag(cpu, BLANK_POLL);
    return KdcHleBlankWaitDone(cpu);
}

/* Enter a body that reads in g_guest_resume_pc where it goes on. */
static RecompReturn EnterAt(CpuState *cpu, bool supported, GuestBody body) {
    const uint16_t pc = (uint16_t)interp_bridge_recovered_pc();
    if (!supported) return GuestDecline(cpu, pc);
    g_guest_resume_pc = pc;
    return GuestContinue(cpu, pc, body);
}
RecompReturn KdcHleFramePoll(CpuState *cpu) {
    return EnterAt(cpu, GuestNative(cpu) && cpu->m_flag, FramePoll);
}
RecompReturn KdcHleBlankPoll(CpuState *cpu) {
    return EnterAt(cpu, GuestNative(cpu) && cpu->m_flag, BlankPoll);
}
RecompReturn KdcHleTaskFrameReturn(CpuState *cpu) {
    return EnterAt(cpu, GuestNative16(cpu), KdcTaskFrameContinue);
}
