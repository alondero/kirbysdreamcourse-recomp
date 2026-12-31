#include "course_camera.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "line %d: %s\n", __LINE__, #c); return 1; } } while (0)
#define CLOSE(a,b) (fabs((a)-(b)) < 0.00001)

static double Random(double low, double high)
{
    static uint32_t state = 0x2545f491;
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    return low + (high - low) * (state / 4294967296.0);
}

/* The original projection, written out as it was before the camera could lean. */
static int Identity(void)
{
    for (int i = 0; i < 1000; ++i) {
        KdcCourseCamera camera = {.yaw = Random(-3, 3), .zoom = Random(0.25, 4),
            .target_x = Random(0, 20), .target_y = Random(0, 20), .target_z = Random(0, 10),
            .lead_x = Random(-3, 3), .lead_y = Random(-3, 3)};
        const double x = Random(-5, 25), y = Random(-5, 25), z = Random(0, 12);
        const double c = cos(camera.yaw), s = sin(camera.yaw);
        const double dx = x - camera.target_x, dy = y - camera.target_y, dz = z - camera.target_z;
        const double right = 32 * (dx + dy), forward = 32 * (dx - dy);
        const double lead_right = 32 * (camera.lead_x + camera.lead_y);
        const double lead_forward = 32 * (camera.lead_x - camera.lead_y);
        const double depth = s * right + c * forward;
        const KdcCameraPoint p = KdcCameraProject(&camera, x, y, z, 342, 224);
        CHECK(fabs(p.x - (171 - (c * lead_right - s * lead_forward) +
                          camera.zoom * (c * right - s * forward))) < 1e-12 * 4096);
        CHECK(fabs(p.y - (112 - (s * lead_right + c * lead_forward) * 0.5 +
                          camera.zoom * (depth * 0.5 - 16 * dz))) < 1e-12 * 4096);
        CHECK(fabs(p.depth - (depth + 8 * dz)) < 1e-12 * 4096);
    }
    return 0;
}

static int RoundTrips(bool perspective)
{
    unsigned visible = 0;
    for (int i = 0; i < 1000; ++i) {
        KdcCourseCamera camera = {.yaw = Random(-3, 3), .zoom = Random(0.25, 2),
            .target_x = Random(0, 20), .target_y = Random(0, 20), .target_z = Random(0, 10),
            .lead_x = Random(-3, 3), .lead_y = Random(-3, 3),
            .fov = perspective ? Random(KDC_CAMERA_FOV_MIN, KDC_CAMERA_FOV_MAX) : 0};
        KdcCameraSetPitch(&camera, Random(KDC_CAMERA_PITCH_MIN, KDC_CAMERA_PITCH_MAX));
        const double x = Random(-5, 25), y = Random(-5, 25), z = Random(0, 12);
        double ux, uy, uz, depth;
        const KdcCameraPoint p = KdcCameraProject(&camera, x, y, z, 342, 224);
        if (1 - KdcCameraPerspective(&camera, 224) * p.depth < KDC_CAMERA_NEAR) continue;
        ++visible;
        CHECK(KdcCameraUnproject(&camera, p.x, p.y, p.depth, 342, 224, &ux, &uy, &uz));
        CHECK(fabs(ux - x) < 1e-6 && fabs(uy - y) < 1e-6 && fabs(uz - z) < 1e-6);
        CHECK(KdcCameraUnprojectPlane(&camera, p.x, p.y, z, 342, 224, &ux, &uy, &depth));
        CHECK(fabs(ux - x) < 1e-6 && fabs(uy - y) < 1e-6 && fabs(depth - p.depth) < 1e-6);
    }
    CHECK(visible > (perspective ? 600 : 999));
    return 0;
}

static int Leaning(void)
{
    KdcCourseCamera camera;
    KdcCameraReset(&camera);
    CHECK(fabs(KdcCameraPitch(&camera) - asin(0.5)) < 1e-12);
    /* Limits, from the axis and from a drag. */
    for (int i = 0; i < 600; ++i) KdcCameraTilt(&camera, 32767, 1.0 / 60);
    CHECK(CLOSE(KdcCameraPitch(&camera), KDC_CAMERA_PITCH_MAX) && camera.active);
    KdcCameraDragTilt(&camera, -10000, 224);
    CHECK(CLOSE(KdcCameraPitch(&camera), KDC_CAMERA_PITCH_MIN));
    /* Seen from above, height hardly moves a point and depth fills the screen. */
    KdcCameraSetPitch(&camera, 80 * KDC_CAMERA_PI / 180);
    const KdcCameraPoint low = KdcCameraProject(&camera, 1, 0, 0, 256, 224);
    const KdcCameraPoint high = KdcCameraProject(&camera, 1, 0, 1, 256, 224);
    CHECK(low.y - high.y < 4 && low.y - 112 > 31 && high.depth > low.depth);
    /* Zero-length and sideways gestures change nothing; a pinch stays within the zoom. */
    const KdcCourseCamera before = camera;
    KdcCameraDragTilt(&camera, 0, 224);
    KdcCameraPinch(&camera, 1);
    KdcCameraPinch(&camera, NAN);
    CHECK(camera.zoom == before.zoom && camera.tilt == before.tilt);
    KdcCameraPinch(&camera, 1.5);
    CHECK(CLOSE(camera.zoom, 1.5));
    KdcCameraPinch(&camera, 100);
    CHECK(camera.zoom == 4);
    /* In perspective the target keeps its place and size, and nearer is larger. */
    KdcCameraReset(&camera);
    camera.fov = 30 * KDC_CAMERA_PI / 180;
    CHECK(CLOSE(KdcCameraScaleAt(&camera, 0, 224), 1));
    CHECK(KdcCameraScaleAt(&camera, 100, 224) > 1.2 && KdcCameraScaleAt(&camera, -100, 224) < 0.85);
    return 0;
}

static int Moves(void)
{
    KdcCourseCamera camera;
    KdcCameraRig rig = {0};
    KdcCameraReset(&camera);
    camera.active = true;
    camera.yaw = 2.8; camera.zoom = 3; camera.tilt = 0.5;
    KdcCameraRigStart(&rig, &camera, KDC_MOVE_HOME);
    double last = camera.yaw;
    int frames = 0;
    while (!KdcCameraRigStep(&rig, &camera, 1.0 / 60)) {
        CHECK(camera.yaw <= last + 1e-12 && camera.yaw >= -1e-9);   /* no overshoot */
        CHECK(last - camera.yaw < 0.2);                             /* nor a jump */
        last = camera.yaw;
        CHECK(++frames < 120);
    }
    CHECK(frames > 20 && camera.yaw == 0 && camera.zoom == 1 && camera.tilt == 0);
    /* To the plan view and back, from a turned camera, interrupting the way there. */
    camera.yaw = 1; camera.zoom = 1.5; camera.active = true;
    KdcCameraRigStart(&rig, &camera, KDC_MOVE_PLAN);
    for (int i = 0; i < 20; ++i) CHECK(!KdcCameraRigStep(&rig, &camera, 1.0 / 60));
    CHECK(camera.tilt > 0.3 && camera.zoom < 1.2);
    KdcCameraRigStart(&rig, &camera, KDC_MOVE_PLAN);
    for (int i = 0; i < 200; ++i) CHECK(!KdcCameraRigStep(&rig, &camera, 1.0 / 60));
    CHECK(rig.move == KDC_MOVE_NONE && camera.yaw == 1 && camera.zoom == 1.5 && camera.tilt == 0);
    /* From the camera at rest, coming back is the original view again. */
    KdcCameraReset(&camera);
    KdcCameraRigStart(&rig, &camera, KDC_MOVE_PLAN);
    for (int i = 0; i < 200; ++i) CHECK(!KdcCameraRigStep(&rig, &camera, 1.0 / 60));
    CHECK(CLOSE(KdcCameraPitch(&camera), 80 * KDC_CAMERA_PI / 180));
    KdcCameraRigStart(&rig, &camera, KDC_MOVE_PLAN);
    bool original = false;
    for (int i = 0; i < 200 && !original; ++i) original = KdcCameraRigStep(&rig, &camera, 1.0 / 60);
    CHECK(original);
    /* The same whatever the frame rate. */
    KdcCameraSpring a = {0}, b = {0};
    double x = 1, y = 1;
    for (int i = 0; i < 30; ++i) x = KdcCameraSpringStep(&a, x, 0, 9, 1.0 / 60);
    for (int i = 0; i < 120; ++i) y = KdcCameraSpringStep(&b, y, 0, 9, 1.0 / 240);
    CHECK(fabs(x - y) < 1e-9);
    return 0;
}

/* A wall two steps high with its near side 1.5 cells from the point at (0, 0), all around it. */
static bool Yard(void *context, double x, double y, double *height)
{
    if (hypot(x, y) > 8) return false;
    *height = hypot(x, y) > 1.5 ? *(double *)context : 0;
    return true;
}

/* A wall whose height and distance change along it, beside open ground. */
static bool Ridge(void *context, double x, double y, double *height)
{
    if (fabs(x) > 12 || fabs(y) > 12) return false;
    const double top = *(double *)context + 0.8 * sin(3 * x) + 0.4 * y;
    *height = hypot(x, y) > 1.2 + 0.3 * sin(5 * x) && x + y > -3 ? fmax(0, top) : 0;
    return true;
}

/* Whether ground lies on the line from a point to the eye, walked in the camera's own picture. */
static bool Hidden(const KdcCourseCamera *camera, double x, double y, double z, double wall)
{
    const KdcCameraPoint point = KdcCameraProject(camera, x, y, z, 256, 224);
    for (double depth = point.depth + 4; depth < 1200; depth += 0.5) {
        double wx, wy, wz, top;
        if (!KdcCameraUnproject(camera, point.x, point.y, depth, 256, 224, &wx, &wy, &wz)) return false;
        if (Ridge(&wall, wx, wy, &top) && top > wz) return true;
    }
    return false;
}

/* The same in perspective, where a ball beside the middle is seen along a line of its own. */
static int SightInPerspective(void)
{
    const double low = 20 * KDC_CAMERA_PI / 180;
    unsigned raised = 0, needed = 0;
    for (unsigned i = 0; i < 8 * 3 * 3 * 4; ++i) {
        KdcCourseCamera camera;
        KdcCameraReset(&camera);
        camera.yaw = (i & 7) * KDC_CAMERA_PI / 4 + 0.1;
        camera.fov = (25 + 7.5 * (i / 8 % 3)) * KDC_CAMERA_PI / 180;
        camera.zoom = 1.4;
        camera.target_x = 1.5 * ((int)(i / 24 % 3) - 1);
        camera.target_y = -camera.target_x * 0.7;
        double wall = 1 + 2 * (i / 72);
        const double pitch = KdcCameraClearPitch(&camera, 0, 0, 0.5, low, 224, Ridge, &wall);
        CHECK(pitch >= low && pitch <= KDC_CAMERA_PITCH_MAX + 1e-9);
        if (pitch > KDC_CAMERA_PITCH_MAX - 1e-6) continue;     /* as high as the camera goes */
        KdcCameraSetPitch(&camera, pitch);
        CHECK(!Hidden(&camera, 0, 0, 0.5, wall));
        if (pitch < low + 0.1) continue;
        ++raised;
        KdcCameraSetPitch(&camera, pitch - 5 * KDC_CAMERA_PI / 180);
        needed += Hidden(&camera, 0, 0, 0.5, wall);
    }
    /* No higher than needed, but for the eye that rises on the way. */
    CHECK(raised > 200 && needed > raised * 3 / 4);
    return 0;
}

/* From the pitch it gives, no ground on this side of the point is drawn over it. */
static int Sight(void)
{
    const double low = 20 * KDC_CAMERA_PI / 180;
    for (int turn = 0; turn < 8; ++turn) {
        KdcCourseCamera camera;
        KdcCameraReset(&camera);
        camera.yaw = turn * KDC_CAMERA_PI / 4;
        double wall = 0;
        CHECK(CLOSE(KdcCameraClearPitch(&camera, 0, 0, 0.5, low, 224, Yard, &wall), low));
        for (wall = 1; wall <= 9; wall += 2) {
            const double pitch = KdcCameraClearPitch(&camera, 0, 0, 0.5, low, 224, Yard, &wall);
            CHECK(pitch >= low && pitch <= KDC_CAMERA_PITCH_MAX + 1e-9);
            for (int lower = 0; lower < 2; ++lower) {
                KdcCameraSetPitch(&camera, pitch - lower * 3 * KDC_CAMERA_PI / 180);
                const KdcCameraPoint point = KdcCameraProject(&camera, 0, 0, 0.5, 256, 224);
                bool hidden = false;
                for (int i = 0; i < 6400; ++i) {
                    const double a = i * KDC_CAMERA_PI / 3200;
                    const KdcCameraPoint top = KdcCameraProject(&camera, 1.52 * cos(a), 1.52 * sin(a), wall, 256, 224);
                    const KdcCameraPoint level = KdcCameraProject(&camera, 1.52 * cos(a), 1.52 * sin(a), 0.5, 256, 224);
                    if (level.depth > point.depth && fabs(top.x - point.x) < 1 && top.y < point.y) hidden = true;
                }
                if (!lower) CHECK(!hidden);
                else if (pitch > low + 0.1) CHECK(hidden);     /* and it is no higher than needed */
            }
        }
    }
    return 0;
}

int main(void)
{
    if (Sight() || SightInPerspective() || Identity() || RoundTrips(false) || RoundTrips(true) || Leaning() || Moves()) return 1;
    KdcCourseCamera camera;
    KdcCameraReset(&camera);
    CHECK(!camera.active && camera.zoom == 1);
    KdcCameraStep(&camera, 3000, -3000, false, 1.0 / 60);
    CHECK(!camera.active && camera.yaw == 0 && camera.zoom == 1);
    /* The original isometric projection is the zero-angle basis. */
    KdcCameraPoint p = KdcCameraProject(&camera, 1, 0, 1, 256, 224);
    CHECK(CLOSE(p.x, 160) && CLOSE(p.y, 112));
    for (int i = 0; i < 60; ++i)
        KdcCameraStep(&camera, -32768, 0, false, 1.0 / 60);
    CHECK(camera.active);
    p = KdcCameraProject(&camera, 1, 0, 1, 256, 224);
    CHECK(CLOSE(p.x, 160) && CLOSE(p.y, 80));
    for (int i = 0; i < 60; ++i)
        KdcCameraStep(&camera, 0, -32768, false, 1.0 / 60);
    CHECK(CLOSE(camera.zoom, 2));
    camera.target_x = 4; camera.target_y = 7; camera.target_z = 2;
    p = KdcCameraProject(&camera, 4, 7, 2, 800, 224);
    CHECK(CLOSE(p.x, 400) && CLOSE(p.y, 112));
    for (int i = 0; i < 600; ++i)
        KdcCameraStep(&camera, 0, -32768, false, 1.0 / 60);
    CHECK(camera.zoom == 4);
    for (int i = 0; i < 600; ++i)
        KdcCameraStep(&camera, 0, 32767, false, 1.0 / 60);
    CHECK(camera.zoom == 0.25);
    KdcCameraStep(&camera, 32767, -32768, true, 1.0 / 60);
    CHECK(!camera.active && camera.yaw == 0 && camera.zoom == 1);
    KdcCameraStep(&camera, 32767, -32768, false, NAN);
    CHECK(!camera.active);

    /* The original framing offset (lead) from the pivot to the native view
     * center is preserved exactly at the original pose... */
    KdcCameraReset(&camera);
    camera.target_x = 3; camera.target_y = 2; camera.target_z = 1;
    camera.lead_x = 1.5; camera.lead_y = -0.25;
    KdcCourseCamera centered = camera;
    centered.target_x += camera.lead_x; centered.target_y += camera.lead_y;
    centered.lead_x = centered.lead_y = 0;
    for (double x = 0; x < 6; x += 1.25) {
        KdcCameraPoint a = KdcCameraProject(&camera, x, 4 - x, 2, 342, 224);
        KdcCameraPoint b = KdcCameraProject(&centered, x, 4 - x, 2, 342, 224);
        CHECK(CLOSE(a.x, b.x) && CLOSE(a.y, b.y));
    }
    /* ...and turns with the course, but is never magnified by zoom: the
     * pivot stays at the same rotated offset from the screen center. */
    camera.yaw = 1.1;
    KdcCameraPoint pivot = KdcCameraProject(&camera, 3, 2, 1, 342, 224);
    camera.zoom = 4;
    p = KdcCameraProject(&camera, 3, 2, 1, 342, 224);
    CHECK(CLOSE(p.x, pivot.x) && CLOSE(p.y, pivot.y));
    CHECK(hypot(p.x - 171, p.y - 112) <= 32 * hypot(1.5, 0.25) + 0.001);

    /* Screen position and depth identify a unique world point; a screen
     * position and height identify one on that plane. */
    camera.zoom = 0.6;
    for (double x = -1; x < 7; x += 1.7) {
        double y = 5 - 0.6 * x, z = 0.3 * x, ux, uy, uz, depth;
        p = KdcCameraProject(&camera, x, y, z, 342, 224);
        CHECK(KdcCameraUnproject(&camera, p.x, p.y, p.depth, 342, 224, &ux, &uy, &uz));
        CHECK(CLOSE(ux, x) && CLOSE(uy, y) && CLOSE(uz, z));
        CHECK(KdcCameraUnprojectPlane(&camera, p.x, p.y, z, 342, 224, &ux, &uy, &depth));
        CHECK(CLOSE(ux, x) && CLOSE(uy, y) && CLOSE(depth, p.depth));
    }
    camera.zoom = 0;
    CHECK(!KdcCameraUnproject(&camera, 1, 1, 1, 342, 224, &p.x, &p.y, &p.depth));
    return 0;
}
