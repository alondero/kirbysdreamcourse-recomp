#pragma once

#include "cpu_state.h"

#ifdef __cplusplus
extern "C" {
#endif

RecompReturn KdcHleProjectPosition(CpuState *cpu);
RecompReturn KdcHleProjectPositionReturn(CpuState *cpu);
RecompReturn KdcHleTerrainOcclusionClassify(CpuState *cpu);

#ifdef __cplusplus
}
#endif
