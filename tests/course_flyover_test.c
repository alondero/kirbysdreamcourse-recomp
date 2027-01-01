/* The way of the flyover: smooth, and at its end exactly the player's view. */
#include "course_flyover.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static KdcCourseCamera Player(double yaw, double tilt)
{
    KdcCourseCamera view;
    memset(&view, 0, sizeof(view));
    KdcCameraReset(&view);
    view.yaw = yaw;
    view.tilt = tilt;
    view.zoom = 1.25;
    view.target_x = 7.25; view.target_y = 30.5; view.target_z = 3;
    view.lead_x = 2; view.lead_y = -1;
    return view;
}

static void Values(const KdcCourseCamera *c, double out[8])
{
    out[0] = c->yaw; out[1] = c->tilt; out[2] = c->zoom; out[3] = c->target_x / 10;
    out[4] = c->target_y / 10; out[5] = c->target_z / 10; out[6] = c->lead_x; out[7] = c->lead_y;
}

int main(void)
{
    static const double goals[][3] = {{26, 9, 8}, {7.25, 30.5, 3}, {0.5, 31, 0}, {40, 0.5, 20}, {8, 29, 3}};
    static const double skips[] = {-1, 1, 20, 60, 100};
    const double ball[3] = {7.25, 30.5, 3}, step = 0.25;
    for (unsigned g = 0; g < 5; ++g)
        for (unsigned v = 0; v < 3; ++v)
            for (unsigned k = 0; k < 5; ++k) {
                const KdcCourseCamera player = Player(v * 1.3, v * 0.3);
                const KdcFlyoverPath path = KdcFlyoverPlan(goals[g], ball);
                double before[8], speed[8] = {0}, skipped_at = skips[k];
                KdcCourseCamera view = player;
                KdcFlyoverView(&path, 0, -1, &view);
                CHECK(hypot(view.target_x - goals[g][0], view.target_y - goals[g][1]) < 1e-9 && view.lead_x == 0);
                Values(&view, before);
                double f = step;
                for (;; f += step) {
                    const double skipped = skipped_at >= 0 && f >= skipped_at ? f - skipped_at : -1;
                    view = player;
                    KdcFlyoverView(&path, f, skipped, &view);
                    double now[8];
                    Values(&view, now);
                    /* C1: neither the place nor the speed jumps, whatever ends it. */
                    for (int i = 0; i < 8; ++i) {
                        const double rate = (now[i] - before[i]) / step;
                        CHECK(fabs(now[i] - before[i]) < 0.13);
                        CHECK(fabs(rate - speed[i]) < 0.12);
                        speed[i] = rate;
                        before[i] = now[i];
                    }
                    CHECK(view.zoom > 0.5 && KdcCameraPitch(&view) <= KDC_CAMERA_PITCH_MAX + 1e-9);
                    if (KdcFlyoverOver(f, skipped)) break;
                }
                CHECK(!memcmp(&view, &player, sizeof(view)));
                for (int i = 0; i < 8; ++i) CHECK(fabs(speed[i]) < 0.01);
                CHECK(skipped_at < 0 ? f == KDC_FLYOVER_FRAMES : f <= skipped_at + KDC_FLYOVER_SETTLE);
            }
    puts("flyover passed");
    return 0;
}
