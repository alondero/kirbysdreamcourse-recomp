/* See aim_steer.h and docs/modern-aiming.md. */
#include "aim_steer.h"

#include <math.h>
#include <stdlib.h>

enum {
    SNAP = 45, FAST = 3,
    SHOULDERS = KDC_PAD_L | KDC_PAD_R, WAYS = KDC_PAD_LEFT | KDC_PAD_RIGHT,

    /* Frames. A pass that turns the aim takes three, any other one. */
    TURN_COST = 3, SNAP_COST = 4, STEP_COST = 4,
    CHARGE_COST = KDC_AIM_CHARGED - 1,                      /* after the first step of a held turn */
};

static const double half_circle = 180, pi = 3.14159265358979323846;

int KdcAimArc(int a, int b)
{
    return ((b - a) % KDC_AIM_CIRCLE + KDC_AIM_CIRCLE + KDC_AIM_CIRCLE / 2) % KDC_AIM_CIRCLE - KDC_AIM_CIRCLE / 2;
}

static int Wrapped(int angle) { return (angle % KDC_AIM_CIRCLE + KDC_AIM_CIRCLE) % KDC_AIM_CIRCLE; }

static int Snapped(int angle, bool left)
{
    return Wrapped(left ? (angle / SNAP + 1) * SNAP : ((angle + SNAP - 1) / SNAP - 1) * SNAP);
}

bool KdcAimPass(KdcAimState *state, unsigned held)
{
    if ((held & WAYS) == WAYS) held &= ~(unsigned)WAYS;     /* no pad can, and none is read so */
    const unsigned pressed = held & ~state->held;
    const int before = state->angle;
    state->held = held;
    if (!(held & KDC_PAD_TURN)) {
        state->repeat = 0;
        return false;
    }
    bool turned = false;
    for (int left = 0; left < 2; ++left) {              /* first right, then left */
        if (held & (left ? KDC_PAD_LEFT : KDC_PAD_RIGHT)) {
            const int way = left ? 1 : -1;
            if (state->repeat >= KDC_AIM_CHARGED) {
                state->angle = Wrapped(state->angle + way * FAST);
                turned = true;
            } else {
                if (!state->repeat) {
                    state->angle = Wrapped(state->angle + way);
                    turned = true;
                }
                ++state->repeat;
            }
        } else if (pressed & (left ? KDC_PAD_L : KDC_PAD_R)) {
            state->angle = Snapped(state->angle, left != 0);
            state->repeat = 0;
            turned = true;
        }
    }
    return turned || state->angle != before;
}

/* Frames for a turn by `arc` degrees without a snap. */
static int Fast(int arc) { return (arc + 1) / FAST * TURN_COST + (arc % FAST ? STEP_COST : 0); }
static int Slow(int arc)
{
    const int steps = arc * STEP_COST;
    const int held = TURN_COST + CHARGE_COST + (arc ? Fast(arc - 1) : 0);
    return steps < held ? steps : held;
}

/* A held direction, with the shoulder on its side. That one does nothing while the direction
 * is held, and by itself keeps the counter between turns, also from one side to the other. */
static unsigned Hold(const KdcAimState *state, unsigned way)
{
    const unsigned shoulder = state->held & SHOULDERS;
    return way | (shoulder ? shoulder : way == KDC_PAD_LEFT ? KDC_PAD_L : KDC_PAD_R);
}

unsigned KdcAimSteer(const KdcAimState *state, int target, bool fine)
{
    const bool charged = state->repeat >= KDC_AIM_CHARGED;
    const int arc = KdcAimArc(state->angle, target), size = abs(arc);
    const unsigned toward = arc > 0 ? KDC_PAD_LEFT : KDC_PAD_RIGHT;
    const unsigned away = toward ^ WAYS;
    if (!arc) return 0;
    /* A step: one degree, from rest. */
    const unsigned step = state->held & KDC_PAD_TURN ? 0 : toward;
    if (fine) return step;

    int best = charged ? Fast(size) : Slow(size), snaps = 0;
    bool snap_left = false;
    for (int left = 0; left < 2; ++left)
        for (int angle = state->angle, count = 1; count <= KDC_AIM_CIRCLE / SNAP / 2 + 1; ++count) {
            angle = Snapped(angle, left != 0);
            const int cost = count * SNAP_COST + Slow(abs(KdcAimArc(angle, target)));
            if (cost < best) { best = cost; snaps = count; snap_left = left != 0; }
        }
    if (snaps) {
        const unsigned button = snap_left ? KDC_PAD_L : KDC_PAD_R;
        return state->held & (button | WAYS) ? 0 : button;
    }
    if (charged) return size == 1 ? 0 : Hold(state, toward);
    /* Charging, by going on in the same direction. Worth it for what is left? */
    if (state->repeat && (state->held & WAYS) &&
        KDC_AIM_CHARGED - state->repeat + Fast(size) < size * STEP_COST)
        return Hold(state, state->held & WAYS);
    if (step && size * STEP_COST > Slow(size)) {
        /* The first step is one degree either way: leave a multiple of three. */
        return (size % FAST == FAST - 1 ? away : toward);
    }
    return step;
}

/* A direction on the screen, y down, as a heading in the course. */
static double Heading(double x, double y)
{
    double degrees = atan2(y, x) * half_circle / pi;
    if (degrees < 0) degrees += KDC_AIM_CIRCLE;
    return degrees < KDC_AIM_CIRCLE ? degrees : 0;         /* a hair below 0 rounds up to it */
}

bool KdcAimFromStick(const KdcCourseCamera *camera, double x, double y, double dead_zone, double *heading)
{
    if (!isfinite(x) || !isfinite(y) || !(hypot(x, y) > dead_zone)) return false;
    const double origin[3] = {camera->target_x, camera->target_y, camera->target_z};
    KdcCourseCamera level = {.yaw = camera->yaw, .zoom = 1,
        .target_x = origin[0], .target_y = origin[1], .target_z = origin[2]};
    /* The end of the stick as a pointer, on a screen with the ball in the middle. */
    return KdcAimFromPointer(&level, x * 1000, y * 1000, 0, 0, origin, heading);
}

bool KdcAimFromPointer(const KdcCourseCamera *camera, double x, double y, int width, int height,
                       const double ball[3], double *heading)
{
    enum { ON_BALL = 8 };          /* pixels of the original picture */
    const KdcCameraPoint at = KdcCameraProject(camera, ball[0], ball[1], ball[2], width, height);
    double u, v, depth;
    if (!(hypot(x - at.x, y - at.y) >= ON_BALL * fmax(1, camera->zoom)) ||
        !KdcCameraUnprojectPlane(camera, x, y, ball[2], width, height, &u, &v, &depth)) return false;
    *heading = Heading(u - ball[0], v - ball[1]);
    return true;
}
