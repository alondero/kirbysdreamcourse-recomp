#pragma once

#include "decomp_scene_ops.h"
#include "snes/interp_bridge.h"

/* The routines of one generated file. */
typedef struct KdcSceneUnit {
    const KdcRoutine *routines;
    const unsigned *count;
} KdcSceneUnit;
extern const KdcSceneUnit kdc_scene_units[];
extern const unsigned kdc_scene_unit_count;

/* Pass every routine and resume point to `add`. */
void KdcSceneEntriesInstall(void (*add)(uint32_t pc, uint8_t frame_size, unsigned flags,
                                        InterpRecoveredBody body));
bool KdcSceneEntryActive(uint32_t pc);
