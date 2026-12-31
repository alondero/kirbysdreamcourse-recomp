#include "course_camera.h"
#include <math.h>

static const double pi = KDC_CAMERA_PI;

void KdcCameraReset(KdcCourseCamera *camera)
{
    *camera = (KdcCourseCamera){.zoom = 1.0};
}

void KdcCameraStep(KdcCourseCamera *camera, int horizontal, int vertical,
                   bool reset, double seconds)
{
    if (reset) { KdcCameraReset(camera); return; }
    if (!isfinite(seconds) || seconds <= 0) return;
    /* Do not jump after a breakpoint or a suspended window. */
    if (seconds > 0.1) seconds = 0.1;
    double x = horizontal / 32768.0, y = vertical / 32768.0;
    double magnitude = sqrt(x * x + y * y);
    const double deadzone = 0.2;
    if (magnitude <= deadzone) return;
    double strength = (fmin(magnitude, 1.0) - deadzone) / (1.0 - deadzone);
    x *= strength / magnitude;
    y *= strength / magnitude;
    camera->active = true;
    camera->yaw = remainder(camera->yaw + x * (pi / 2) * seconds, 2 * pi);
    camera->zoom = fmax(0.25, fmin(4.0, camera->zoom * exp2(-y * seconds)));
}

void KdcCameraDrag(KdcCourseCamera *camera, double pixels, double width, int notches)
{
    if (!(width > 0) || !isfinite(pixels) || (!pixels && !notches)) return;
    camera->active = true;
    /* The course follows the hand; across the picture is half a turn. */
    camera->yaw = remainder(camera->yaw - pixels / width * pi, 2 * pi);
    camera->zoom = fmax(0.25, fmin(4.0, camera->zoom * exp2(notches / 6.0)));
}

void KdcCameraTilt(KdcCourseCamera *camera, int axis, double seconds)
{
    if (!isfinite(seconds) || seconds <= 0) return;
    if (seconds > 0.1) seconds = 0.1;
    const double deadzone = 0.2, amount = fmin(1, fabs(axis / 32768.0));
    if (amount <= deadzone) return;
    camera->active = true;
    KdcCameraSetPitch(camera, KdcCameraPitch(camera) +
        copysign((amount - deadzone) / (1 - deadzone), axis) * (pi / 3) * seconds);
}

void KdcCameraDragTilt(KdcCourseCamera *camera, double pixels, double height)
{
    if (!(height > 0) || !isfinite(pixels) || !pixels) return;
    camera->active = true;
    KdcCameraSetPitch(camera, KdcCameraPitch(camera) + pixels / height * (pi / 2));
}

void KdcCameraPinch(KdcCourseCamera *camera, double ratio)
{
    if (!isfinite(ratio) || !(ratio > 0) || ratio == 1) return;
    camera->active = true;
    camera->zoom = fmax(0.25, fmin(4.0, camera->zoom * ratio));
}

double KdcCameraPitch(const KdcCourseCamera *camera) { return KDC_CAMERA_PITCH + camera->tilt; }

void KdcCameraSetPitch(KdcCourseCamera *camera, double pitch)
{
    if (!isfinite(pitch)) return;
    camera->tilt = fmax(KDC_CAMERA_PITCH_MIN, fmin(KDC_CAMERA_PITCH_MAX, pitch)) - KDC_CAMERA_PITCH;
    if (fabs(camera->tilt) < 1e-9) camera->tilt = 0;
}

double KdcCameraClearPitch(const KdcCourseCamera *camera, double x, double y, double z,
                           double pitch, int height, KdcCameraGroundAt ground, void *context)
{
    /* Native pixels along the ground, in steps that grow with the distance. */
    enum { NEAR_BY = 8, FAR_AWAY = 1024, TRIES = 5 };
    const double margin = 2 * KDC_CAMERA_PI / 180, low = pitch;
    KdcCourseCamera view = *camera;
    /* The eye rises with the pitch, and the line of sight nearly as much. */
    for (int i = 0; i < TRIES; ++i) {
        KdcCameraSetPitch(&view, pitch);
        const KdcCameraPoint point = KdcCameraProject(&view, x, y, z, 0, height);
        double qx, qy, qz;
        if (!KdcCameraUnproject(&view, point.x, point.y, point.depth + 1, 0, height, &qx, &qy, &qz)) break;
        const double along = 32 * sqrt(2) * hypot(qx - x, qy - y);
        if (along < 1e-3) break;                    /* straight down */
        const double k = KdcCameraPerspective(&view, height);
        const double eye = k > 0 ? (1 / k - point.depth) * along : FAR_AWAY;
        double steepest = -INFINITY;
        for (double d = NEAR_BY; d <= FAR_AWAY && d < eye; d += fmax(1, d / 48)) {
            const double t = d / along;
            double top;
            if (ground(context, x + (qx - x) * t, y + (qy - y) * t, &top))
                steepest = fmax(steepest, 16 * (top - z) / d);
        }
        /* A line of sight rises by down / (16 up) steps for each pixel towards the viewer. */
        const double short_by = atan(steepest / cos(KDC_CAMERA_PITCH)) + margin -
            atan(16 * (qz - z) / along / cos(KDC_CAMERA_PITCH));
        if (short_by < 1e-3) break;
        pitch += short_by;
        if (pitch >= KDC_CAMERA_PITCH_MAX) break;
    }
    return fmax(KDC_CAMERA_PITCH_MIN, fmin(KDC_CAMERA_PITCH_MAX, fmax(low, pitch)));
}

double KdcCameraSpringStep(KdcCameraSpring *spring, double value, double goal, double rate,
                           double seconds)
{
    /* The exact solution of a critically damped spring over one step: stable at any rate. */
    const double away = value - goal, push = spring->velocity + rate * away;
    const double fade = exp(-rate * seconds);
    spring->velocity = (spring->velocity - rate * push * seconds) * fade;
    return goal + (away + push * seconds) * fade;
}

void KdcCameraRigStart(KdcCameraRig *rig, KdcCourseCamera *camera, KdcCameraMove move)
{
    if (move == KDC_MOVE_PLAN) {
        if (rig->move == KDC_MOVE_PLAN) move = KDC_MOVE_BACK;
        else if (rig->move != KDC_MOVE_BACK) {
            rig->from_active = camera->active;
            rig->from_yaw = camera->yaw;
            rig->from_zoom = camera->zoom;
            rig->from_tilt = camera->tilt;
        }
    }
    if (rig->move == KDC_MOVE_NONE)
        rig->yaw = rig->zoom = rig->tilt = (KdcCameraSpring){0};
    rig->move = move;
    if (move != KDC_MOVE_NONE) camera->active = true;
}

bool KdcCameraRigStep(KdcCameraRig *rig, KdcCourseCamera *camera, double seconds)
{
    if (rig->move == KDC_MOVE_NONE || !isfinite(seconds) || seconds <= 0) return false;
    if (seconds > 0.1) seconds = 0.1;
    const double rate = 9;           /* settles in about two thirds of a second */
    double yaw = 0, zoom = 1, tilt = 0;
    if (rig->move == KDC_MOVE_BACK) {
        yaw = rig->from_yaw;
        zoom = rig->from_zoom;
        tilt = rig->from_tilt;
    } else if (rig->move == KDC_MOVE_PLAN) {
        /* Down onto the course as it is turned, and far enough away for the hole. */
        yaw = camera->yaw;
        zoom = fmin(rig->from_zoom, 0.6);
        tilt = 80 * pi / 180 - KDC_CAMERA_PITCH;
    }
    /* The short way round, and zoom in octaves so in and out feel alike. */
    camera->yaw = remainder(yaw + KdcCameraSpringStep(&rig->yaw, remainder(camera->yaw - yaw, 2 * pi),
                                                      0, rate, seconds), 2 * pi);
    camera->zoom = exp2(KdcCameraSpringStep(&rig->zoom, log2(camera->zoom), log2(zoom), rate, seconds));
    camera->tilt = KdcCameraSpringStep(&rig->tilt, camera->tilt, tilt, rate, seconds);
    if (rig->move == KDC_MOVE_PLAN) return false;
    if (fabs(remainder(camera->yaw - yaw, 2 * pi)) > 0.001 || fabs(log2(camera->zoom / zoom)) > 0.002 ||
        fabs(camera->tilt - tilt) > 0.001) return false;
    camera->yaw = yaw;
    camera->zoom = zoom;
    camera->tilt = tilt;
    const bool original = rig->move == KDC_MOVE_HOME || !rig->from_active;
    rig->move = KDC_MOVE_NONE;
    return original;
}

KdcCameraLean KdcCameraLeanOf(const KdcCourseCamera *camera)
{
    if (camera->tilt == 0) return (KdcCameraLean){0.5, 1};
    const double pitch = KdcCameraPitch(camera);
    return (KdcCameraLean){sin(pitch), cos(pitch) / cos(KDC_CAMERA_PITCH)};
}

double KdcCameraPerspective(const KdcCourseCamera *camera, int height)
{
    if (!(camera->fov > 0) || height <= 0) return 0;
    /* The eye is where the picture's height fills the field of view. */
    const double distance = height * 0.5 / tan(camera->fov * 0.5);
    return camera->zoom * cos(KDC_CAMERA_PITCH) / distance;
}

double KdcCameraScaleAt(const KdcCourseCamera *camera, double depth, int height)
{
    const double k = KdcCameraPerspective(camera, height);
    return k > 0 ? camera->zoom / fmax(KDC_CAMERA_NEAR, 1 - k * depth) : camera->zoom;
}

/* Rotate a horizontal cell offset into screen-aligned (horizontal, depth)
 * pixels of the original projection. */
static void Rotate(const KdcCourseCamera *camera, double x, double y,
                   double *horizontal, double *depth)
{
    double right = 32 * (x + y), forward = 32 * (x - y);
    double c = cos(camera->yaw), s = sin(camera->yaw);
    *horizontal = c * right - s * forward;
    *depth = s * right + c * forward;
}

/* Screen origin of the pivot: the view center, displaced by the rotated
 * but unmagnified original framing offset. */
void KdcCameraPivot(const KdcCourseCamera *camera, int width, int height, double *x, double *y)
{
    double horizontal, depth;
    Rotate(camera, camera->lead_x, camera->lead_y, &horizontal, &depth);
    *x = width * 0.5 - horizontal + camera->shake_x;
    *y = height * 0.5 - depth * KdcCameraLeanOf(camera).down + camera->shake_y;
}

KdcCameraPoint KdcCameraProject(const KdcCourseCamera *camera,
                               double x, double y, double z,
                               int width, int height)
{
    double horizontal, depth, origin_x, origin_y;
    z -= camera->target_z;
    Rotate(camera, x - camera->target_x, y - camera->target_y, &horizontal, &depth);
    KdcCameraPivot(camera, width, height, &origin_x, &origin_y);
    const KdcCameraLean lean = KdcCameraLeanOf(camera);
    const double near = depth * lean.up + 16 * lean.down * z;
    double scale = camera->zoom;
    const double k = KdcCameraPerspective(camera, height);
    if (k > 0) scale /= fmax(1e-6, 1 - k * near);
    return (KdcCameraPoint){
        origin_x + scale * horizontal,
        origin_y + scale * (depth * lean.down - 16 * lean.up * z),
        near,
    };
}

static void World(const KdcCourseCamera *camera, double horizontal,
                  double depth, double *x, double *y)
{
    double c = cos(camera->yaw), s = sin(camera->yaw);
    double right = c * horizontal + s * depth;
    double forward = -s * horizontal + c * depth;
    *x = camera->target_x + (right + forward) / 64;
    *y = camera->target_y + (right - forward) / 64;
}

bool KdcCameraUnproject(const KdcCourseCamera *camera, double screen_x,
                        double screen_y, double depth, int width, int height,
                        double *x, double *y, double *z)
{
    if (!(camera->zoom > 0) || !isfinite(depth)) return false;
    double origin_x, origin_y;
    KdcCameraPivot(camera, width, height, &origin_x, &origin_y);
    const KdcCameraLean lean = KdcCameraLeanOf(camera);
    const double w = 1 - KdcCameraPerspective(camera, height) * depth;
    if (!(w > 0)) return false;
    double horizontal = (screen_x - origin_x) / camera->zoom * w;
    double vertical = (screen_y - origin_y) / camera->zoom * w;
    /* vertical = down*d - 16*up*z and depth = up*d + 16*down*z, relative to the target. */
    const double size = 16 * (lean.down * lean.down + lean.up * lean.up);
    double relative_z = (depth * lean.down - vertical * lean.up) / size;
    World(camera, horizontal, (vertical * lean.down + depth * lean.up) * 16 / size, x, y);
    *z = camera->target_z + relative_z;
    return true;
}

bool KdcCameraUnprojectPlane(const KdcCourseCamera *camera, double screen_x,
                             double screen_y, double z, int width, int height,
                             double *x, double *y, double *depth)
{
    if (!(camera->zoom > 0) || !isfinite(z)) return false;
    double origin_x, origin_y;
    KdcCameraPivot(camera, width, height, &origin_x, &origin_y);
    const KdcCameraLean lean = KdcCameraLeanOf(camera);
    const double k = KdcCameraPerspective(camera, height);
    double horizontal = (screen_x - origin_x) / camera->zoom;
    double vertical = (screen_y - origin_y) / camera->zoom;
    double relative_z = z - camera->target_z;
    /* On the plane the depth, and with it w = 1 - k*depth, is linear in the planar distance:
     * down*planar - 16*up*z = vertical*w. */
    const double lift = 16 * lean.down * relative_z;
    const double slope = lean.down + vertical * k * lean.up;
    if (!(fabs(slope) > 1e-9)) return false;           /* along the plane */
    const double planar = (vertical * (1 - k * lift) + 16 * lean.up * relative_z) / slope;
    *depth = planar * lean.up + lift;
    const double w = 1 - k * *depth;
    if (!(w > 0)) return false;                        /* behind the eye: beyond the horizon */
    World(camera, horizontal * w, planar, x, y);
    return true;
}
