#ifndef KDC_DECOMP_SPRITE_SUBMIT_H
#define KDC_DECOMP_SPRITE_SUBMIT_H

#include "cpu_state.h"

RecompReturn KdcHleSpriteDrawWorld(CpuState *cpu);
RecompReturn KdcHleSpriteDrawWorldCull(CpuState *cpu);
RecompReturn KdcHleSpriteDrawScreen(CpuState *cpu);
RecompReturn KdcHleSpriteDrawScreenCull(CpuState *cpu);
RecompReturn KdcHleSpritePositionUpdate(CpuState *cpu);
RecompReturn KdcHleSpriteSubmitWorld(CpuState *cpu);
RecompReturn KdcHleSpriteSubmitScreen(CpuState *cpu);
RecompReturn KdcHleActorSpriteSubmit(CpuState *cpu);
RecompReturn KdcHleCourseActorSubmit(CpuState *cpu);
RecompReturn KdcHleActorSpriteCull(CpuState *cpu);
RecompReturn KdcHleCourseActorCull(CpuState *cpu);

#endif
