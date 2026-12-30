#ifndef KDC_HOLE_RETRY_H
#define KDC_HOLE_RETRY_H

/* Quick retry: start the hole again from its tee at once. Off by default.
 *
 * When the first turn of a hole begins, the whole console is copied to memory. A retry puts
 * it back, so strokes, energy, foes and the random numbers are as they were. It is offered
 * as RETRY HOLE in the game's own menu (Start while aiming) and on a key and button chord,
 * for one player. */

#include <stdbool.h>
#include <stdint.h>

void KdcHoleRetryInitialize(void);
/* The key, once per host frame. */
void KdcHoleRetryHostSample(void);
/* Before the frame runs: applies a retry asked for, and hides the pad that asked. */
void KdcHoleRetryFrameBegin(uint32_t *inputs);
/* After it ran: copies the hole's start. */
void KdcHoleRetryFrameEnd(void);
/* Ask for a retry. False when there is nothing to go back to. */
bool KdcHoleRetryRequest(void);
bool KdcHoleRetryAvailable(void);
/* A reset or another save state: the copy no longer belongs to this game. */
void KdcHoleRetryForget(void);

/* While the copy is taken or put back, for the save-state callbacks. */
bool KdcHoleRetrySnapshotActive(void);
bool KdcHoleRetryLoading(void);

/* For replays: was this hole retried, and does its menu offer a retry? */
bool KdcHoleRetryUsed(void);
bool KdcHoleRetryInMenu(void);
void KdcHoleRetryPlayback(bool playing, bool in_menu);

#endif
