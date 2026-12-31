#ifndef KDC_COURSE_CAMERA_H
#define KDC_COURSE_CAMERA_H

#include <stdbool.h>

/* Presentation coordinates: x/y are course cells, z is upward elevation
 * (one elevation step is 16 pixels in the original view). No guest writes.
 * The camera orbits and zooms about target (the player's ground point).
 * lead_x/lead_y is the original framing offset from target to the native
 * view center. It turns with the course but is not magnified by zoom, so
 * the player remains within that original distance of the screen center. */
typedef struct KdcCourseCamera {
    double yaw, zoom;
    double target_x, target_y, target_z;
    double lead_x, lead_y;
    double shake_x, shake_y;       /* output pixels; of the presented view only */
    /* Radians above (+) or below the original view, which looks down at KDC_CAMERA_PITCH. Kept
     * as a difference so that zero is exactly the original projection. */
    double tilt;
    /* Vertical field of view in radians, or 0 for the original parallel projection. */
    double fov;
    bool active;
} KdcCourseCamera;

#define KDC_CAMERA_PI 3.14159265358979323846
#define KDC_CAMERA_PITCH (KDC_CAMERA_PI / 6)           /* asin(0.5): 2:1 tiles */
#define KDC_CAMERA_PITCH_MIN (18 * KDC_CAMERA_PI / 180)
#define KDC_CAMERA_PITCH_MAX (85 * KDC_CAMERA_PI / 180)
#define KDC_CAMERA_FOV_MIN (20 * KDC_CAMERA_PI / 180)
#define KDC_CAMERA_FOV_MAX (45 * KDC_CAMERA_PI / 180)
/* Course nearer the eye than this share of the distance to the target is not drawn. */
#define KDC_CAMERA_NEAR 0.2

typedef struct KdcCameraPoint { double x, y, depth; } KdcCameraPoint;

/* How the projection leans, all relative to the original view: a cell offset of (horizontal,
 * depth) pixels and z steps lands at y = depth*down - 16*z*up, with a viewing depth of
 * depth*up + 16*z*down. Down is 1/2 and up is 1 in the original view. */
typedef struct KdcCameraLean { double down, up; } KdcCameraLean;
KdcCameraLean KdcCameraLeanOf(const KdcCourseCamera *camera);
double KdcCameraPitch(const KdcCourseCamera *camera);
/* Sets the pitch in radians above the horizon, within the limits. */
void KdcCameraSetPitch(KdcCourseCamera *camera, double pitch);
/* The ground's height at a point; false over the void. */
typedef bool (*KdcCameraGroundAt)(void *context, double x, double y, double *height);
/* The lowest pitch, `pitch` or above and within the limits, from which the ground on this side of
 * a point does not hide it: along the line from the point to the eye, for the camera's yaw,
 * target and field of view in a picture of that height. */
double KdcCameraClearPitch(const KdcCourseCamera *camera, double x, double y, double z,
                           double pitch, int height, KdcCameraGroundAt ground, void *context);
/* Perspective divides by w = 1 - K*depth. K is 0 in parallel projection. `height` is of the
 * picture that `camera` projects to, so the picture's middle keeps its scale. */
double KdcCameraPerspective(const KdcCourseCamera *camera, int height);
/* The magnification of an upright picture at this viewing depth, zoom included. */
double KdcCameraScaleAt(const KdcCourseCamera *camera, double depth, int height);
/* Where every line of sight at the target meets: the point perspective shrinks towards. */
void KdcCameraPivot(const KdcCourseCamera *camera, int width, int height, double *x, double *y);

void KdcCameraReset(KdcCourseCamera *camera);
/* Axes are signed SDL units. Up (negative Y) zooms in. Call once per
 * simulated frame, never from a presenter that may run more often. */
void KdcCameraStep(KdcCourseCamera *camera, int horizontal, int vertical,
                   bool reset, double seconds);
/* The same with the camera's third axis: pitch, up positive, in SDL units. */
void KdcCameraTilt(KdcCourseCamera *camera, int axis, double seconds);

/* Smooth moves: home after a reset, and up to a plan view of the course and back. Each value
 * is a critically damped spring, so it never overshoots and can be redirected at any time. */
typedef struct KdcCameraSpring { double velocity; } KdcCameraSpring;
double KdcCameraSpringStep(KdcCameraSpring *spring, double value, double goal, double rate,
                           double seconds);
typedef enum KdcCameraMove { KDC_MOVE_NONE, KDC_MOVE_HOME, KDC_MOVE_PLAN, KDC_MOVE_BACK } KdcCameraMove;
typedef struct KdcCameraRig {
    KdcCameraMove move;
    KdcCameraSpring yaw, zoom, tilt;
    double from_yaw, from_zoom, from_tilt;  /* what BACK returns to */
    bool from_active;
} KdcCameraRig;
/* HOME returns to the original view; PLAN toggles between the plan view and where it was. */
void KdcCameraRigStart(KdcCameraRig *rig, KdcCourseCamera *camera, KdcCameraMove move);
/* One simulated frame. True when a move has just ended in the original view. */
bool KdcCameraRigStep(KdcCameraRig *rig, KdcCourseCamera *camera, double seconds);
/* Turn by a drag of `pixels` on a picture of `width`, and zoom by notches of a wheel. */
void KdcCameraDrag(KdcCourseCamera *camera, double pixels, double width, int notches);
/* Lean by a vertical drag: down looks more steeply down, as if tipping the course. */
void KdcCameraDragTilt(KdcCourseCamera *camera, double pixels, double height);
/* A pinch, as the ratio of the fingers' distances. */
void KdcCameraPinch(KdcCourseCamera *camera, double ratio);
/* Larger depth is nearer the viewer. Depth does not depend on zoom or perspective. Points at
 * or behind the near limit land far outside the picture. */
KdcCameraPoint KdcCameraProject(const KdcCourseCamera *camera,
                               double x, double y, double z,
                               int width, int height);
/* Inverses of KdcCameraProject: from a screen position and its depth, or
 * from a screen position on the horizontal plane at height z. */
bool KdcCameraUnproject(const KdcCourseCamera *camera, double screen_x,
                        double screen_y, double depth, int width, int height,
                        double *x, double *y, double *z);
bool KdcCameraUnprojectPlane(const KdcCourseCamera *camera, double screen_x,
                             double screen_y, double z, int width, int height,
                             double *x, double *y, double *depth);

#endif
