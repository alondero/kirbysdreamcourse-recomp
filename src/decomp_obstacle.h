#ifndef DECOMP_OBSTACLE_H
#define DECOMP_OBSTACLE_H

#include "cpu_state.h"

/* Obstacle collision geometry; see decomp_obstacle.c. */
RecompReturn KdcHleObstacleReflectFromCellCenter(CpuState *cpu);                   /* $82:E6B4 */
RecompReturn KdcHleObstacleReflectFromPoint(CpuState *cpu);                        /* $82:E6C1 */
RecompReturn KdcHleObstacleSphereTest(CpuState *cpu);                              /* $82:E701 */
RecompReturn KdcHleObstacleSphereCollision(CpuState *cpu);                         /* $82:E7B0 */
RecompReturn KdcHleObstaclePositionRestore(CpuState *cpu);                         /* $82:ECD7 */
RecompReturn KdcHleObstacleArrowTurn(CpuState *cpu);                               /* $82:ECFC */
RecompReturn KdcHleObstacleVelocityRotate(CpuState *cpu);                          /* $82:ED3B */
RecompReturn KdcHleObstacleVectorRotate(CpuState *cpu);                            /* $82:ED4C */
RecompReturn KdcHleObstacleQuarterBoxTest(CpuState *cpu);                          /* $82:EDD8 */
RecompReturn KdcHleObstacleMirrorInLine(CpuState *cpu);                            /* $82:EDE9 */
RecompReturn KdcHleObstacleSparkDestroyObject(CpuState *cpu);                      /* $82:EE9A */
RecompReturn KdcHleObstacleImpactEffect(CpuState *cpu);                            /* $82:EED8 */
RecompReturn KdcHleObstacleMinimumSpeed(CpuState *cpu);                            /* $82:EF23 */
RecompReturn KdcHleObstaclePairMinimum(CpuState *cpu);                             /* $82:EF9B */

#endif
