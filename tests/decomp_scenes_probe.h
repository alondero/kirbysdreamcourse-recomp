/* Compiled into everything that tests/decomp_scenes_test.c runs, before any other
 * header: the helpers of src/decomp_65816.h ask it at branches and direct calls. */
#pragma once

#include <stdbool.h>
#include "cpu_state.h"

void KdcTestBranchProbe(CpuState *cpu, uint16_t pc, uint8_t op);
bool KdcTestSkipCall(CpuState *cpu, uint16_t pc, uint8_t frame_size);
#define GUEST_BRANCH_PROBE KdcTestBranchProbe
#define GUEST_SKIP_CALL KdcTestSkipCall
