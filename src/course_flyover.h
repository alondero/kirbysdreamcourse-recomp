#ifndef KDC_COURSE_FLYOVER_H
#define KDC_COURSE_FLYOVER_H

#include "course_camera.h"
#include "window_ui.h"

#include <stdbool.h>
#include <stdint.h>

/* A look at the hole before it starts: from the last enemy, or the open cup, to the ball.
 * It is only a view of the course; the game runs as ever. docs/photo-and-flyover.md. */

/* ---- The way (course_flyover.c) ---- */
enum {
    KDC_FLYOVER_FRAMES = 108,      /* 1.8 seconds */
    KDC_FLYOVER_SETTLE = 14,       /* after a button, to the player's view */
};
typedef struct {
    double x, y, z;                /* what it starts over */
    double swing, lift, away;      /* the start's turn and lean in radians, and its zoom */
} KdcFlyoverPath;
/* `goal`: the farthest place to play to. Both in cells and elevation steps. */
KdcFlyoverPath KdcFlyoverPlan(const double goal[3], const double ball[3]);
/* The view after `frames`; from KDC_FLYOVER_FRAMES on `view` is left as it is. `skipped` counts
 * the frames since a button, or is negative. */
void KdcFlyoverView(const KdcFlyoverPath *path, double frames, double skipped, KdcCourseCamera *view);
bool KdcFlyoverOver(double frames, double skipped);

/* ---- In the game (course_flyover_host.c) ---- */
void KdcFlyoverInitialize(void);
/* Before a frame runs: a button ends the flyover and is not seen by the game until it is
 * released. True while the mouse and the sticks must not aim either. */
bool KdcFlyoverInputs(uint32_t *inputs);
void KdcFlyoverCancel(void);
void KdcFlyoverReset(void);            /* a new session: also what it knew and held back */
/* Whether the status bar and the like are to stay away. */
bool KdcFlyoverRunning(void);
/* What lies over the picture: a fade from black, and which hole this is. */
void KdcFlyoverDraw(const KdcUi *ui);

#endif
