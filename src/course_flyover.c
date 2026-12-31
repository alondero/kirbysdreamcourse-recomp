/* The way of the flyover before a hole. docs/photo-and-flyover.md. */
#include "course_flyover.h"

#include <math.h>

static double Clamp(double v, double low, double high) { return v < low ? low : v > high ? high : v; }

/* From 0 to 1, with neither speed nor acceleration at the ends. */
static double Ease(double t)
{
    t = Clamp(t, 0, 1);
    return t * t * t * (t * (t * 6 - 15) + 10);
}

KdcFlyoverPath KdcFlyoverPlan(const double goal[3], const double ball[3])
{
    KdcFlyoverPath path = {.x = goal[0], .y = goal[1], .z = goal[2]};
    const double dx = goal[0] - ball[0], dy = goal[1] - ball[1], way = hypot(dx, dy);
    /* Around the outside: from the side on which the goal lies, more for a longer way. */
    path.swing = (dx + dy < 0 ? 1 : -1) * Clamp(0.45 + way * 0.03, 0.45, 1.05);
    path.lift = 5 * KDC_CAMERA_PI / 180;
    path.away = 1.12;
    return path;
}

bool KdcFlyoverOver(double frames, double skipped)
{
    return frames >= KDC_FLYOVER_FRAMES || skipped >= KDC_FLYOVER_SETTLE;
}

void KdcFlyoverView(const KdcFlyoverPath *path, double frames, double skipped, KdcCourseCamera *view)
{
    if (KdcFlyoverOver(frames, skipped)) return;
    /* Off quickly and in slowly: the player comes down on a star meanwhile, and lands as it ends. */
    const double t = Ease(1 - pow(1 - Clamp(frames / KDC_FLYOVER_FRAMES, 0, 1), 1.9));
    double left = 1 - t;
    if (skipped > 0) left *= 1 - Ease(skipped / KDC_FLYOVER_SETTLE);
    /* All of it is a difference from the player's view, so that it ends there exactly. In the
     * middle of a long way the camera is higher and farther off. */
    const double way = hypot(path->x - view->target_x, path->y - view->target_y);
    const double middle = 4 * left * (1 - left) * Clamp(way / 14, 0, 1);
    view->target_x += (path->x - view->target_x) * left;
    view->target_y += (path->y - view->target_y) * left;
    view->target_z += (path->z - view->target_z) * left;
    view->lead_x *= 1 - left;
    view->lead_y *= 1 - left;
    view->yaw += path->swing * left;
    view->zoom *= 1 + (path->away - 1) * left - 0.22 * middle;
    if (left > 0) KdcCameraSetPitch(view, KdcCameraPitch(view) + path->lift * left + 0.14 * middle);
}
