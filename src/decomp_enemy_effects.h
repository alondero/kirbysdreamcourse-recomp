#ifndef KDC_DECOMP_ENEMY_EFFECTS_H
#define KDC_DECOMP_ENEMY_EFFECTS_H

#include "cpu_state.h"

RecompReturn KdcHleRewardRise(CpuState *cpu);
RecompReturn KdcHleRewardSlow(CpuState *cpu);
RecompReturn KdcHleRewardSettle(CpuState *cpu);
RecompReturn KdcHleRewardHold(CpuState *cpu);
RecompReturn KdcHleRewardEnd(CpuState *cpu);
RecompReturn KdcHleEnemyShadow(CpuState *cpu);
RecompReturn KdcHleEnemyShadowSubmit(CpuState *cpu);

#endif
