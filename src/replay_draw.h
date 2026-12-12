#ifndef KDC_REPLAY_DRAW_H
#define KDC_REPLAY_DRAW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Replay overlay rendering: the Practice ghost trail, the replay browser,
 * the playback bar and the recording badge. Native resolution variants
 * draw at scale 1; the HD variants take the presenter's integer scale. */
void KdcReplayDrawGhost(uint8_t *dst, size_t pitch, int width, int height, double alpha);
void KdcReplayDrawGhostHd(uint8_t *dst, size_t pitch, int width, int height,
                          double alpha, unsigned scale);
void KdcReplayDrawOverlay(uint8_t *dst, size_t pitch, int width, int height);
void KdcReplayDrawOverlayHd(uint8_t *dst, size_t pitch, int width, int height,
                            unsigned scale);

#endif /* KDC_REPLAY_DRAW_H */
