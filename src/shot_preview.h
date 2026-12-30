#ifndef KDC_SHOT_PREVIEW_H
#define KDC_SHOT_PREVIEW_H

/* The true physics preview: while a person aims, their shot is played off-screen by the
 * game's own code, and the ribbon shows its whole path. See docs/trajectory-ribbon.md. */

#include <stdbool.h>
#include <stdint.h>

struct KdcTrajectory;

/* Once, after KdcCpuInitialize. */
void KdcShotPreviewInitialize(void);
void KdcShotPreviewReset(void);
/* The setting is on, and this game may use it: never in netplay. */
bool KdcShotPreviewEnabled(void);
/* The path of the shot as it is aimed now; false while there is none. */
bool KdcShotPreviewTrajectory(struct KdcTrajectory *trajectory);
/* After each frame of the game: follows a shot to its end for KDC_TRAJECTORY_DUMP. */
void KdcShotPreviewFrameEnd(const uint8_t *ram);

#endif
