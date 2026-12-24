/* Routines of the maintained scene units that other files call directly: lifted code, or
 * another of these units. Every routine is also in its unit's KdcRoutine table. */
#ifndef DECOMP_COURSE_SCENES_H
#define DECOMP_COURSE_SCENES_H

#include "cpu_state.h"

RecompReturn PausedTaskPush(CpuState *cpu);                   /* $82:AC94 */
RecompReturn ComputeMapNumber(CpuState *cpu);                 /* $82:B0A4 */
RecompReturn TurnBallShow(CpuState *cpu);                     /* $82:B103 */
RecompReturn ObjectsBuild(CpuState *cpu);                     /* $82:B2EB */
RecompReturn MapFoesBuild(CpuState *cpu);                     /* $82:B497 */
RecompReturn SpinnersBuild(CpuState *cpu);                    /* $82:BBAE */
RecompReturn RollingPose(CpuState *cpu);                      /* $82:C808 */
RecompReturn CheckAbilityActivation(CpuState *cpu);           /* $82:C875 */
RecompReturn AirbornePlain(CpuState *cpu);                    /* $82:CDFF */
RecompReturn IceMelts(CpuState *cpu);                         /* $82:D9C2 */
RecompReturn FindFloorKind(CpuState *cpu);                    /* $82:EEED */
RecompReturn ReturnPointsSave(CpuState *cpu);                 /* $82:F399 */
RecompReturn ReturnPointsLoad(CpuState *cpu);                 /* $82:F43D */
RecompReturn LessonProgressClear(CpuState *cpu);              /* $82:F8E4 */

#endif
