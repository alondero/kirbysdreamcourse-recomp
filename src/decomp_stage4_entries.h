#ifndef KDC_DECOMP_STAGE4_ENTRIES_H
#define KDC_DECOMP_STAGE4_ENTRIES_H

#include "cpu_state.h"

/* Places that the interpreter kept because recovered C could not run them any faster.
 * Installed only with GuestStage4(); src/recovered_entries.c lists their PCs. */
RecompReturn KdcHleFramePoll(CpuState *cpu);           /* $80:8471 and its branch */
RecompReturn KdcHleBlankPoll(CpuState *cpu);           /* $80:84CC and its branch */
RecompReturn KdcHleTaskFrameReturn(CpuState *cpu);     /* where a task returns to the pass */

#endif
