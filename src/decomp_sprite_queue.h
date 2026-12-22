#ifndef KDC_DECOMP_SPRITE_QUEUE_H
#define KDC_DECOMP_SPRITE_QUEUE_H

#include "cpu_state.h"

RecompReturn KdcSpriteQueueReset(CpuState *cpu);
RecompReturn KdcSpriteQueueClearRtl(CpuState *cpu);
RecompReturn KdcSpriteQueueClearNear(CpuState *cpu);
RecompReturn KdcSpriteQueueEnqueueStaged(CpuState *cpu);
RecompReturn KdcSpriteQueueEnqueue(CpuState *cpu);
RecompReturn KdcSpriteQueueConsume(CpuState *cpu);
RecompReturn KdcSpriteLayoutExpandQueued(CpuState *cpu);
RecompReturn KdcSpriteLayoutExpandDirectOuter(CpuState *cpu);
RecompReturn KdcSpriteLayoutExpandDirect(CpuState *cpu);
RecompReturn KdcSpriteQueueConsumeBuckets(CpuState *cpu);
RecompReturn KdcSpriteLayoutExpandDirectLoop(CpuState *cpu);

#endif
