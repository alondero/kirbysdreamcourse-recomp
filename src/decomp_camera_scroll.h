#ifndef KDC_DECOMP_CAMERA_SCROLL_H
#define KDC_DECOMP_CAMERA_SCROLL_H

#include "cpu_state.h"

RecompReturn KdcHleTilemapDrawAll(CpuState *cpu);
RecompReturn KdcHleTilemapCameraColumn(CpuState *cpu);
RecompReturn KdcHleTilemapCameraRow(CpuState *cpu);
RecompReturn KdcHleTilemapDrawRow(CpuState *cpu);
RecompReturn KdcHleTilemapDrawColumn(CpuState *cpu);
RecompReturn KdcHleTilemapScroll(CpuState *cpu);
RecompReturn KdcHleCameraCommit(CpuState *cpu);
RecompReturn KdcHleCameraEase(CpuState *cpu);

#endif
