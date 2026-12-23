#ifndef DECOMP_AIM_PREVIEW_H
#define DECOMP_AIM_PREVIEW_H

#include "cpu_state.h"

/* The aiming preview; see decomp_aim_preview.c. */
RecompReturn KdcHleAimRefresh(CpuState *cpu);         /* $81:A956 */
RecompReturn KdcHleAimIdle(CpuState *cpu);            /* $81:A98F */
RecompReturn KdcHleAimPath(CpuState *cpu);            /* $81:A9B8 */
RecompReturn KdcHleAimLeaveCourse(CpuState *cpu);     /* $81:AC3D */
RecompReturn KdcHleAimAddPoint(CpuState *cpu);        /* $81:AC93 */
RecompReturn KdcHleAimAddMarker(CpuState *cpu);       /* $81:AD97 */
RecompReturn KdcHleAimStep(CpuState *cpu);            /* $81:AF82 */
RecompReturn KdcHleAimLaunch(CpuState *cpu);          /* $81:BA0B */
RecompReturn KdcHleAimLaunchAt(CpuState *cpu);        /* $81:BA0E */
RecompReturn KdcHleAimHorizontalPart(CpuState *cpu);  /* $81:BA63 */
RecompReturn KdcHleAimBallToStart(CpuState *cpu);     /* $81:BB18 */
RecompReturn KdcHleAimBallToFloor(CpuState *cpu);     /* $81:BB3D */
RecompReturn KdcHleAimViewAngle(CpuState *cpu);       /* $81:BB4A */
RecompReturn KdcHleAimPointPriority(CpuState *cpu);   /* $81:BB62 */
RecompReturn KdcHleAimSpin(CpuState *cpu);            /* $81:C1D5 */
RecompReturn KdcHleAimShotSpeed(CpuState *cpu);       /* $81:C2E9 */
RecompReturn KdcHleAimObjectOrder(CpuState *cpu);     /* $82:E26B */

/* $81:AA17, continued from KdcFlowPredictionLength; the caller's frame is on the stack. */
RecompReturn KdcAimPreviewFollow(CpuState *cpu);

#endif
