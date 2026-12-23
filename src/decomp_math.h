#ifndef KDC_DECOMP_MATH_H
#define KDC_DECOMP_MATH_H

#include "cpu_state.h"

RecompReturn KdcHleRandom(CpuState *cpu);
RecompReturn KdcHlePacedStreamDecode(CpuState *cpu);
RecompReturn KdcHleMultiplySignedByByte(CpuState *cpu);
RecompReturn KdcHleMultiplyMixed(CpuState *cpu);
RecompReturn KdcHleMultiplySigned(CpuState *cpu);
RecompReturn KdcHleMultiplyBytes(CpuState *cpu);
RecompReturn KdcHleMultiplyUnsigned(CpuState *cpu);
RecompReturn KdcHleMultiplyByByte(CpuState *cpu);
RecompReturn KdcHleCosine(CpuState *cpu);
RecompReturn KdcHleSine(CpuState *cpu);
RecompReturn KdcHleDirection(CpuState *cpu);
RecompReturn KdcHleRoundToByte(CpuState *cpu);

#endif
