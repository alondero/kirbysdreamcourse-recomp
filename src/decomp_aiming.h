#pragma once

#include "cpu_state.h"

#ifdef __cplusplus
extern "C" {
#endif

RecompReturn KdcHleAimingPreview(CpuState *cpu);

/* Delegation seam for leaf routines whose boundaries are still being
 * recovered.  The implementation pushes a call frame for target_pc24 shaped
 * like the original call site (frame_size 2 for near JSR, 3 for long JSL;
 * frame_size 0 means the frame is already on the stack) and runs the original
 * bytes.  Production builds provide this through the interpreter tier bridge;
 * the oracle test harness provides an instrumented implementation. */
void KdcAimingOriginalCall(CpuState *cpu, uint32_t target_pc24,
                           uint32_t source_pc24, uint16_t return_minus_one,
                           uint8_t frame_size);

#ifdef __cplusplus
}
#endif
