#ifndef KDC_DECOMP_FRAME_CORE_H
#define KDC_DECOMP_FRAME_CORE_H

#include "cpu_state.h"

/* Services of the NMI handler at $80:819E. */
RecompReturn KdcHleBrightnessFade(CpuState *cpu);
RecompReturn KdcHlePaletteUpload(CpuState *cpu);
RecompReturn KdcHleJoypadRead(CpuState *cpu);
RecompReturn KdcHleScrollUpload(CpuState *cpu);
RecompReturn KdcHleVramRequestsUpload(CpuState *cpu);
RecompReturn KdcHleHdmaCommit(CpuState *cpu);
RecompReturn KdcHleHdmaChannelCommit(CpuState *cpu);
RecompReturn KdcHleVblankCallback(CpuState *cpu);

RecompReturn KdcHleHdmaChannelCommitLong(CpuState *cpu);
RecompReturn KdcHleContextSave(CpuState *cpu);
RecompReturn KdcHleContextRestore(CpuState *cpu);
RecompReturn KdcHleFrameWaitLong(CpuState *cpu);
RecompReturn KdcHleFrameWait(CpuState *cpu);
RecompReturn KdcHleFrameWaitDone(CpuState *cpu);
RecompReturn KdcHleBlankWaitLong(CpuState *cpu);
RecompReturn KdcHleBlankWait(CpuState *cpu);
RecompReturn KdcHleBlankWaitDone(CpuState *cpu);

#endif
