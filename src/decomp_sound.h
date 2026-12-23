#ifndef KDC_DECOMP_SOUND_H
#define KDC_DECOMP_SOUND_H

#include "cpu_state.h"

RecompReturn KdcHleMusicPlay(CpuState *cpu);
RecompReturn KdcHleMusicStart(CpuState *cpu);
RecompReturn KdcHleMusicLoad(CpuState *cpu);
RecompReturn KdcHleSoundEffectPlay(CpuState *cpu);
RecompReturn KdcHleSoundEffectClaim(CpuState *cpu);
RecompReturn KdcHleSoundEffectReserve(CpuState *cpu);
RecompReturn KdcHleSoundSilence(CpuState *cpu);
RecompReturn KdcHleVolumeFull(CpuState *cpu);
RecompReturn KdcHleVolumeSet(CpuState *cpu);
RecompReturn KdcHleVolumeAdjust(CpuState *cpu);
RecompReturn KdcHleVolumeFade(CpuState *cpu);
RecompReturn KdcHleSoundBankLoad(CpuState *cpu);
RecompReturn KdcHleSongLoad(CpuState *cpu);
RecompReturn KdcHleApuTransferSend(CpuState *cpu);
RecompReturn KdcHleApuTransferEnd(CpuState *cpu);
RecompReturn KdcHleApuTransferBegin(CpuState *cpu);
/* Continuations of the transfer loops, for src/recovered_entries.c. */
RecompReturn KdcHleApuTransferNextBlock(CpuState *cpu);
RecompReturn KdcHleApuTransferNextWord(CpuState *cpu);
RecompReturn KdcHleApuTransferPollWord(CpuState *cpu);
RecompReturn KdcHleApuTransferPollIdle(CpuState *cpu);
RecompReturn KdcHleApuTransferPollReady(CpuState *cpu);

#endif
