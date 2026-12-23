#ifndef DECOMP_AIM_CONTROLS_H
#define DECOMP_AIM_CONTROLS_H

#include "cpu_state.h"

/* The aiming controls; see decomp_aim_controls.c. */
typedef struct {
    uint32_t pc;
    uint8_t frame_size;                          /* bytes its return pops */
    RecompReturn (*body)(CpuState *cpu);
} KdcAimEntry;
extern const KdcAimEntry kdc_aim_control_entries[];
extern const unsigned kdc_aim_control_entry_count;

RecompReturn KdcHleAimRomCheck(CpuState *cpu);        /* $81:8000 */
RecompReturn KdcHleAimTurnShot(CpuState *cpu);        /* $81:B555 */
RecompReturn KdcHleAimSnapAngle(CpuState *cpu);       /* $81:B6C3 */
RecompReturn KdcHleAimLookLimits(CpuState *cpu);      /* $81:B8EB */
RecompReturn KdcHleAimArrowsDraw(CpuState *cpu);      /* $81:B908 */
RecompReturn KdcHleAimLookMove(CpuState *cpu);        /* $81:B9A2 */
RecompReturn KdcHleAimStartSave(CpuState *cpu);       /* $81:BAF3 */
RecompReturn KdcHleAimFaceAim(CpuState *cpu);         /* $81:BCA0 */
RecompReturn KdcHleAimShotStart(CpuState *cpu);       /* $81:BE7A */
RecompReturn KdcHleAimShotTasksRemove(CpuState *cpu); /* $81:C100 */
RecompReturn KdcHleAimSpinMove(CpuState *cpu);        /* $81:C12E */
RecompReturn KdcHleAimStatusShow(CpuState *cpu);      /* $83:AEEB */
RecompReturn KdcHleAimStatusHide(CpuState *cpu);      /* $83:AF82 */
RecompReturn KdcHleAimStatusClear(CpuState *cpu);     /* $83:AF96 */
RecompReturn KdcHleAimMenuUpload(CpuState *cpu);      /* $83:AFDC */
RecompReturn KdcHleAimSpinWindow(CpuState *cpu);      /* $83:B214 */
RecompReturn KdcHleAimWindowErase(CpuState *cpu);     /* $83:B326 */

/* Continued from the flow points of the same names, which come first. */
RecompReturn KdcAimTurnBegin(CpuState *cpu);
RecompReturn KdcAimAimFrame(CpuState *cpu);
RecompReturn KdcAimSpinFrame(CpuState *cpu);
RecompReturn KdcAimSpinButtons(CpuState *cpu);
RecompReturn KdcAimPowerFrame(CpuState *cpu);

#endif
