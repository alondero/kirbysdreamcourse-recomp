#pragma once

#include "cpu_state.h"

#ifdef __cplusplus
extern "C" {
#endif

RecompReturn KdcHleCourseStreamDecode(CpuState *cpu);
RecompReturn KdcHleCourseCollisionLoad(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceQuery(CpuState *cpu);
RecompReturn KdcHleCourseEdgeQuery(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceFlat(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceX(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceY(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceInverseX(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceInverseY(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceDiagonalSumZero(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceDiagonalSum(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceDiagonalInverseX(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceDiagonalInverseY(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceDiagonalInverseBoth(CpuState *cpu);
RecompReturn KdcHleCourseSurfaceSampler(CpuState *cpu);
RecompReturn KdcHleCourseSamplerFlat(CpuState *cpu);
RecompReturn KdcHleCourseSamplerX(CpuState *cpu);
RecompReturn KdcHleCourseSamplerY(CpuState *cpu);
RecompReturn KdcHleCourseSamplerInverseX(CpuState *cpu);
RecompReturn KdcHleCourseSamplerInverseY(CpuState *cpu);
RecompReturn KdcHleCourseSamplerDiagonalSumZero(CpuState *cpu);
RecompReturn KdcHleCourseSamplerDiagonalSum(CpuState *cpu);
RecompReturn KdcHleCourseSamplerDiagonalInverseX(CpuState *cpu);
RecompReturn KdcHleCourseSamplerDiagonalInverseY(CpuState *cpu);
RecompReturn KdcHleCourseSamplerDiagonalInverseBoth(CpuState *cpu);

#ifdef __cplusplus
}
#endif
