#ifndef KDC_DECOMP_BALL_PHYSICS_H
#define KDC_DECOMP_BALL_PHYSICS_H

#include "cpu_state.h"

RecompReturn KdcHleBallStep(CpuState *cpu);
RecompReturn KdcHleBallAirborneFloor(CpuState *cpu);
RecompReturn KdcHleBallGroundFloor(CpuState *cpu);
RecompReturn KdcHleBallObjectContactMaintain(CpuState *cpu);
RecompReturn KdcHleBallAirMove(CpuState *cpu);
RecompReturn KdcHleBallAirCollide(CpuState *cpu);
RecompReturn KdcHleBallGravity(CpuState *cpu);
RecompReturn KdcHleBallFallOut(CpuState *cpu);
RecompReturn KdcHleBallGroundMove(CpuState *cpu);
RecompReturn KdcHleBallGroundCollide(CpuState *cpu);
RecompReturn KdcHleBallWallHitStop(CpuState *cpu);
RecompReturn KdcHleBallLandingHitStop(CpuState *cpu);
RecompReturn KdcHleBallSpinRelease(CpuState *cpu);
RecompReturn KdcHleBallSpinCurveTurn(CpuState *cpu);
RecompReturn KdcHleBallGroundStepEnd(CpuState *cpu);
RecompReturn KdcHleBallVelocityTransform(CpuState *cpu);
RecompReturn KdcHleBallVelocityTransformFar(CpuState *cpu);
RecompReturn KdcHleBallHeadingUpdate(CpuState *cpu);
RecompReturn KdcHleBallCellCrossing(CpuState *cpu);
RecompReturn KdcHleBallEdgeHeightDifference(CpuState *cpu);
RecompReturn KdcHleBallCornerCompare(CpuState *cpu);
RecompReturn KdcHleBallEdgeBounce(CpuState *cpu);
RecompReturn KdcHleBallWallBounce(CpuState *cpu);
RecompReturn KdcHleBallSurfaceReflect(CpuState *cpu);
RecompReturn KdcHleBallFixedMultiplyRounded(CpuState *cpu);
RecompReturn KdcHleBallFixedMultiply(CpuState *cpu);
RecompReturn KdcHleBallSeamTest(CpuState *cpu);
RecompReturn KdcHleBallSpinMarksSpawn(CpuState *cpu);
RecompReturn KdcHleBallSpinTrailKind(CpuState *cpu);
RecompReturn KdcHleBallContactSound(CpuState *cpu);
RecompReturn KdcHleBallCellUpdate(CpuState *cpu);
RecompReturn KdcHleBallFenceTest(CpuState *cpu);
/* For src/recovered_entries.c. */
RecompReturn KdcHleBallLandingPlain(CpuState *cpu);
RecompReturn KdcHleBallLanding(CpuState *cpu);
RecompReturn KdcHleBallLandingContact(CpuState *cpu);
RecompReturn KdcHleBallGravityJump(CpuState *cpu);
RecompReturn KdcHleBallRollPlain(CpuState *cpu);
RecompReturn KdcHleBallRoll(CpuState *cpu);
RecompReturn KdcHleBallHitStopFrameDone(CpuState *cpu);
RecompReturn KdcHleBallSpinCurve(CpuState *cpu);

#endif
