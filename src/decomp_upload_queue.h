#ifndef KDC_DECOMP_UPLOAD_QUEUE_H
#define KDC_DECOMP_UPLOAD_QUEUE_H

#include "cpu_state.h"

RecompReturn KdcHleUploadListQueue(CpuState *cpu);
RecompReturn KdcHleUploadQueue(CpuState *cpu);
RecompReturn KdcHleUploadBufferReserveLong(CpuState *cpu);
RecompReturn KdcHleUploadBufferReserve(CpuState *cpu);
RecompReturn KdcHleHdmaChannelStageLong(CpuState *cpu);
RecompReturn KdcHleHdmaChannelStage(CpuState *cpu);
RecompReturn KdcHleHdmaStageWindow1(CpuState *cpu);
RecompReturn KdcHleHdmaStageWindows(CpuState *cpu);
RecompReturn KdcHleHdmaDisableChannel4(CpuState *cpu);
RecompReturn KdcHlePaletteCopy(CpuState *cpu);

#endif
