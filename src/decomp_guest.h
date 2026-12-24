#ifndef KDC_DECOMP_GUEST_H
#define KDC_DECOMP_GUEST_H

/* Timing and yielding shared by recovered units. The state lives in
 * decomp_guest.c: one yield stack and one instruction in progress for every unit
 * on decomp_65816.h. The older sprite queue, submission and projection units use
 * only GuestDeadlineDue and keep their own yield stacks. */

#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>

#include "cpu_state.h"
#include "snes/interp_bridge.h"

typedef RecompReturn (*GuestBody)(CpuState *);

enum { GUEST_YIELD_DEPTH = 16 };
extern jmp_buf g_guest_yield_env[GUEST_YIELD_DEPTH];
extern unsigned g_guest_yield_depth;
extern uint32_t g_guest_yield_pc;
/* Where in its routine the next resumable body starts; 0: at the top. */
extern uint16_t g_guest_resume_pc;
extern int g_guest_op_internal_cycles;
extern uint64_t g_guest_op_start_master;

/* Access $2000-$5FFF at the clock the interpreter would: reads before the access
 * is charged, and the audio ports as of the start of the instruction, a word in
 * one go. A loop that polls the audio processor takes longer or shorter if
 * either is off by a few clocks. */
uint16_t GuestRegisterRead(CpuState *cpu, uint32_t ea, bool byte);
void GuestRegisterWrite(CpuState *cpu, uint32_t ea, bool byte, uint16_t value);

/* Do what the interpreter does between two instructions: settle DRAM refresh,
 * advance the beam and service crossed HDMA events. Returns true when a frame
 * deadline is due, in which case the caller must yield before executing or
 * observing the next instruction. */
bool GuestDeadlineDue(CpuState *cpu);
/* For Stage 4 code, right after GuestDeadlineDue returned false: the guest clock
 * up to which nothing can observe or interrupt the CPU. A span that ends before
 * it and touches only WRAM may commit its memory, registers and clocks at once.
 * Zero when there is no such span.
 *
 * One DRAM refresh may fall inside the window. It is allowed for, not excluded:
 * the window ends early enough to fit its 40 clocks, and the next boundary
 * charges it. */
uint64_t GuestQuietUntil(const CpuState *cpu);

/* Entry point of a recovered routine. The caller's return frame is already on
 * the guest stack; frame_size is 2 for JSR and 3 for JSL. An entry state the
 * recovered body does not describe runs the original bytes instead. */
RecompReturn GuestEnter(CpuState *cpu, uint16_t pc, uint8_t frame_size,
                        bool supported, GuestBody body);
/* Entry point of a continuation registered mid-routine in recovered_entries.c.
 * The return frame may lie below registers the routine has saved, so a body that
 * cannot run in this CPU state must return GuestDecline(cpu, pc). */
RecompReturn GuestContinue(CpuState *cpu, uint16_t pc, GuestBody body);
/* Leave the instruction at pc, and what follows, to the interpreter. */
RecompReturn GuestDecline(CpuState *cpu, uint16_t pc);
RecompReturn GuestRunOriginal(CpuState *cpu, uint16_t pc, uint8_t frame_size);

#endif
