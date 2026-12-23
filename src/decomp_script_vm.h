#ifndef KDC_DECOMP_SCRIPT_VM_H
#define KDC_DECOMP_SCRIPT_VM_H

#include "cpu_state.h"

RecompReturn KdcHleScriptClearAll(CpuState *cpu);
RecompReturn KdcHleScriptStart(CpuState *cpu);
RecompReturn KdcHleScriptStop(CpuState *cpu);
RecompReturn KdcHleScriptRun(CpuState *cpu);
/* Continuations of KdcHleScriptRun, for src/recovered_entries.c. */
RecompReturn KdcHleScriptChannel(CpuState *cpu);
RecompReturn KdcHleScriptNextChannel(CpuState *cpu);
RecompReturn KdcHleScriptCallbacks(CpuState *cpu);
RecompReturn KdcHleScriptFetch(CpuState *cpu);

#endif
