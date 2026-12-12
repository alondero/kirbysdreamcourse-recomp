#ifndef GAME_RTL_H
#define GAME_RTL_H

#include "common_cpu_infra.h"

/* One frame of Kirby Dream Course. See game_rtl.c — this is the port. */
void GameRunOneFrame(void);
void GameDrawPpuFrame(void);
void GameSessionReset(void);

/* Digest of the title-owned execution/raster state that ordinary hardware
 * digests do not cover. Netplay folds this into the WRAM partition. */
uint32_t KdcGameDigestExtra(void);

/* Snapshot guard profile of the running build, used as the replay
 * container's snapshot compatibility identity. */
const char *KdcGameSnapshotIdentity(void);

extern const RtlGameInfo kGameInfo;

#endif /* GAME_RTL_H */
