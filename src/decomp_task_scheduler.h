#ifndef KDC_DECOMP_TASK_SCHEDULER_H
#define KDC_DECOMP_TASK_SCHEDULER_H

#include "cpu_state.h"

RecompReturn KdcHleTaskCreate(CpuState *cpu);
RecompReturn KdcHleTaskFree(CpuState *cpu);
RecompReturn KdcHleTaskRunFrame(CpuState *cpu);
RecompReturn KdcTaskFrameContinue(CpuState *cpu);      /* the body of KdcHleTaskFrameReturn */
RecompReturn KdcHleTaskSuspendAll(CpuState *cpu);
RecompReturn KdcHleTaskResumeOne(CpuState *cpu);
RecompReturn KdcHleTaskResumeAll(CpuState *cpu);
RecompReturn KdcHleTaskCreateWorldFlipped(CpuState *cpu);
RecompReturn KdcHleTaskCreateWorld(CpuState *cpu);
RecompReturn KdcHleTaskCreateScreen(CpuState *cpu);
RecompReturn KdcHleTaskFind(CpuState *cpu);
RecompReturn KdcHleTaskFreeType(CpuState *cpu);
RecompReturn KdcHleTaskClone(CpuState *cpu);
RecompReturn KdcHleTaskCloneStop(CpuState *cpu);
RecompReturn KdcHleTaskCreateInSlot(CpuState *cpu);
RecompReturn KdcHleTaskCreateWorldReturn(CpuState *cpu);

#endif
