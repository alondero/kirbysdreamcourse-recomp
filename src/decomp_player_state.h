#ifndef KDC_DECOMP_PLAYER_STATE_H
#define KDC_DECOMP_PLAYER_STATE_H

#include "cpu_state.h"

RecompReturn KdcHlePlayerStateLoad(CpuState *cpu);
RecompReturn KdcHlePlayerStateStore(CpuState *cpu);
RecompReturn KdcHlePlayerMotionClear(CpuState *cpu);
RecompReturn KdcHleBallStateSnapshot(CpuState *cpu);
RecompReturn KdcHleBallStateRestore(CpuState *cpu);
RecompReturn KdcHleBallTerrainRestore(CpuState *cpu);

#endif
