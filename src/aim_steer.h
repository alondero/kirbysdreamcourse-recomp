#ifndef KDC_AIM_STEER_H
#define KDC_AIM_STEER_H

/* Turning the aim to a chosen heading with the buttons of the original pad. Pure: no host, no
 * guest memory. See docs/modern-aiming.md for the timings that it is built on. */

#include "course_camera.h"

#include <stdbool.h>
#include <stdint.h>

/* As the game reads the pad. */
enum {
    KDC_PAD_R = 0x0010, KDC_PAD_L = 0x0020, KDC_PAD_X = 0x0040, KDC_PAD_A = 0x0080,
    KDC_PAD_RIGHT = 0x0100, KDC_PAD_LEFT = 0x0200, KDC_PAD_DOWN = 0x0400, KDC_PAD_UP = 0x0800,
    KDC_PAD_START = 0x1000, KDC_PAD_SELECT = 0x2000, KDC_PAD_Y = 0x4000, KDC_PAD_B = 0x8000,
    KDC_PAD_CROSS = 0x0f00,
    /* Those that keep the game's repeat counter going. */
    KDC_PAD_TURN = KDC_PAD_CROSS | KDC_PAD_L | KDC_PAD_R,
};
enum { KDC_AIM_CIRCLE = 360, KDC_AIM_CHARGED = 15, KDC_AIM_BUSY = 2 };

/* What the game knows of the aim. */
typedef struct KdcAimState {
    int angle;                     /* 0 to 359 degrees; Left raises it */
    int repeat;                    /* its counter: at 15 a turn is three degrees */
    unsigned held;                 /* the buttons of its last pass */
} KdcAimState;

/* From a to b the short way, -180 to 179. */
int KdcAimArc(int a, int b);
/* The buttons for the next pass that bring the aim nearer to the target. Fine: single
 * degrees only. Zero once there. */
unsigned KdcAimSteer(const KdcAimState *state, int target, bool fine);
/* What the game does with them, as $81:B555. True if the aim changed: the guide is computed
 * again, and the game reads no pad for KDC_AIM_BUSY more frames. */
bool KdcAimPass(KdcAimState *state, unsigned held);

/* The heading, in degrees, of a stick pushed to (x, y), y down, in the view of the camera.
 * False in the dead zone, a radius from 0 to 1. */
bool KdcAimFromStick(const KdcCourseCamera *camera, double x, double y, double dead_zone, double *heading);
/* The heading from the ball to the place on its level that a pointer shows. False if the
 * pointer is on the ball. */
bool KdcAimFromPointer(const KdcCourseCamera *camera, double x, double y, int width, int height,
                       const double ball[3], double *heading);
#endif
