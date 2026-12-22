#ifndef KDC_DECOMP_SPRITE_FINISH_H
#define KDC_DECOMP_SPRITE_FINISH_H

#include "cpu_state.h"

RecompReturn KdcHleOamFinish(CpuState *cpu);
RecompReturn KdcHleBallsSubmit(CpuState *cpu);
RecompReturn KdcHleBallOverlayBefore(CpuState *cpu);
RecompReturn KdcHleBallOverlayAfter(CpuState *cpu);
RecompReturn KdcHleBallOverlaySubmit(CpuState *cpu);
RecompReturn KdcHleBallDrawOrder(CpuState *cpu);
RecompReturn KdcHleCourseMarkersSubmit(CpuState *cpu);
RecompReturn KdcHleTrailSubmit(CpuState *cpu);
RecompReturn KdcHleOccluderTest(CpuState *cpu);
RecompReturn KdcHleOccluderBucket(CpuState *cpu);

#endif
