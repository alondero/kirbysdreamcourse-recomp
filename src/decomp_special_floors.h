#ifndef DECOMP_SPECIAL_FLOORS_H
#define DECOMP_SPECIAL_FLOORS_H

#include "cpu_state.h"

/* Special floors; see decomp_special_floors.c. */
typedef struct {
    uint32_t pc;
    uint8_t frame_size;                          /* bytes its return pops */
    RecompReturn (*body)(CpuState *cpu);
} KdcFloorEntry;
extern const KdcFloorEntry kdc_special_floor_entries[];
extern const unsigned kdc_special_floor_entry_count;

RecompReturn KdcHleFloorCameraGoalFromWorld(CpuState *cpu);           /* $81:A430 */
RecompReturn KdcHleFloorWaterDragUnder(CpuState *cpu);                /* $82:8344 */
RecompReturn KdcHleFloorWaterDragSinking(CpuState *cpu);              /* $82:836E */
RecompReturn KdcHleFloorWaterHeight(CpuState *cpu);                   /* $82:83B9 */
RecompReturn KdcHleFloorWaterDepth(CpuState *cpu);                    /* $82:83DD */
RecompReturn KdcHleFloorBumperTest(CpuState *cpu);                    /* $82:9019 */
RecompReturn KdcHleFloorCupBallTask(CpuState *cpu);                   /* $82:AD13 */
RecompReturn KdcHleFloorCupDepthAt(CpuState *cpu);                    /* $82:AFE9 */
RecompReturn KdcHleFloorHudEventPlayer(CpuState *cpu);                /* $83:ABAD */
RecompReturn KdcHleFloorHudEventHurt(CpuState *cpu);                  /* $83:ABC5 */
RecompReturn KdcHleFloorNearestFoe(CpuState *cpu);                    /* $82:8E41 */
RecompReturn KdcHleFloorBeltHalfFar(CpuState *cpu);                   /* $82:9E96 */
RecompReturn KdcHleFloorFindTee(CpuState *cpu);                       /* $82:ACBF */
RecompReturn KdcHleFloorTasks5E(CpuState *cpu);                       /* $82:AF90 */
RecompReturn KdcHleFloorCupDirection(CpuState *cpu);                  /* $82:AFB0 */
RecompReturn KdcHleFloorOverWater(CpuState *cpu);                     /* $82:C85F */

#endif
