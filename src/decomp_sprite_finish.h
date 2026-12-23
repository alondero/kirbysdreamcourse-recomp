#ifndef KDC_DECOMP_SPRITE_FINISH_H
#define KDC_DECOMP_SPRITE_FINISH_H

#include "cpu_state.h"

RecompReturn KdcHleOamFinish(CpuState *cpu);
RecompReturn KdcHleBallsSubmit(CpuState *cpu);
RecompReturn KdcHleBallsSubmitNear(CpuState *cpu);
RecompReturn KdcHleBallOverlayBefore(CpuState *cpu);
RecompReturn KdcHleBallOverlayAfter(CpuState *cpu);
RecompReturn KdcHleBallOverlaySubmit(CpuState *cpu);
RecompReturn KdcHleBallDrawOrder(CpuState *cpu);
RecompReturn KdcHleCourseMarkersSubmit(CpuState *cpu);
RecompReturn KdcHleTrailSubmit(CpuState *cpu);
RecompReturn KdcHleOccluderTest(CpuState *cpu);
RecompReturn KdcHleOccluderBucket(CpuState *cpu);
RecompReturn KdcHleOamUpload(CpuState *cpu);
RecompReturn KdcHleOamUploadStart(CpuState *cpu);
RecompReturn KdcHleMarkerTerrain(CpuState *cpu);
RecompReturn KdcHleMarkerOccluder(CpuState *cpu);
RecompReturn KdcHleTrailTerrain(CpuState *cpu);
RecompReturn KdcHleTrailOccluder(CpuState *cpu);
RecompReturn KdcHleTrailExtra(CpuState *cpu);
RecompReturn KdcHleTerrainOcclusion(CpuState *cpu);

#endif
