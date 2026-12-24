#ifndef KDC_CPU_PREVIEW_H
#define KDC_CPU_PREVIEW_H

/* The game's aiming guide ($81:A9B8) for a shot that nobody has aimed. */

#include <stdbool.h>
#include <stdint.h>

#include "cpu_seat.h"
#include "cpu_state.h"

/* The work RAM after the guide of `shot`, valid until the next call; NULL if it failed.
 * `regs` and `image` are the state at $81:A680. A level guide looks `horizon` steps
 * ahead, a lofted one `bounces` bounces.
 *
 * KDC_CPU_PREVIEW_BRIDGE=1 runs the original routine through the interpreter bridge, inside
 * a private rollback snapshot of the running game. KDC_CPU_PREVIEW_VERIFY=1 does both and
 * compares the paths. */
const uint8_t *KdcCpuPreview(const CpuState *regs, const uint8_t *image, const KdcCpuShot *shot,
                             unsigned horizon, unsigned bounces);
/* Print and clear the counts of KDC_CPU_PREVIEW_VERIFY=1. */
void KdcCpuPreviewReport(void);

/* True only while the bridge holds that snapshot. */
bool KdcCpuPlanning(void);
/* The snapshot guard identity the runner should use: NULL (no envelope or checksum) for the
 * private snapshot, which never leaves its frame, `identity` otherwise. */
const char *KdcCpuSnapshotIdentity(const char *identity);
/* $81:AA0E in the running game: applies `horizon` to a bridged preview. */
void KdcCpuPreviewObserve(uint8_t *ram);

#endif
