#ifndef KDC_COURSE_ORBIT_H
#define KDC_COURSE_ORBIT_H

#include "course_camera.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Host presentation hooks. Input advances once per simulation tick; drawing
 * is read-only with respect to the emulated machine. */
void KdcOrbitInput(int horizontal, int vertical, bool reset);
void KdcOrbitReset(void);
/* High-refresh history is captured once after the native raster completes. */
void KdcOrbitConfigure(bool high_refresh, bool orbit_controls);
/* Draw the aiming guide as a ribbon in the course, in place of the game's dots. `predict`
 * may supply a simulated shot instead: it returns false when it has none. NULL for none. */
struct KdcTrajectory;
typedef bool KdcOrbitPrediction(struct KdcTrajectory *trajectory);
void KdcOrbitConfigureRibbon(bool enabled, KdcOrbitPrediction *predict);
/* Hands on the same camera: a drag in pixels of the picture and wheel notches, a pinch as the
 * ratio of two fingers' distances, and the pitch as a stick axis, up positive. */
void KdcOrbitDrag(double x, double y, int width, int height, int notches);
void KdcOrbitPinch(double ratio);
void KdcOrbitTilt(int axis);
/* A smooth way home, or to the plan view of the course and back. */
void KdcOrbitMove(KdcCameraMove move);
/* The pitch in radians at once, for camera scripts. */
void KdcOrbitSetPitch(double pitch);
/* A field of view in radians draws the course in perspective, on the GPU; 0 for the original
 * parallel projection. `follow_shot` leans in as the ball rolls up to the open cup. */
void KdcOrbitConfigureCamera(double fov, bool follow_shot);
/* The view of a picture of this size, centered on the ball or as it is, and the ball of the player on turn (cells and elevation
 * steps), whether or not the camera has moved. False without a course. */
bool KdcOrbitAimView(int width, int height, bool center, KdcCourseCamera *view, double ball[3]);
/* The original view looks ahead to where the shot goes, so it moves as the aim turns, and a
 * pointer at rest would point elsewhere. While the mouse aims (now) the ball is eased to the
 * middle instead. When possible, the course is always drawn here. */
void KdcOrbitConfigureCentering(bool possible, bool now);

/* How fast the stick and the keys move the camera: 1 is the usual speed. */
void KdcOrbitConfigureSpeed(double times);
/* Someone else has the camera for a while: the flyover before a hole, photo mode. `direct` gets
 * the view that would be drawn, `ahead` frames after the last simulated one (zero or less), and
 * changes it. The player's camera stays as it is. NULL gives it back. */
typedef void KdcOrbitDirector(KdcCourseCamera *view, int width, int height, double ahead);
void KdcOrbitDirect(KdcOrbitDirector *direct);
/* While no frames are simulated: makes sure that the course is drawn here, for pictures of this
 * size. False when there is none to draw. */
bool KdcOrbitWatch(unsigned frame, int width, int height);
/* Turn the sun around the course, in radians. */
void KdcOrbitTurnSun(double angle);

/* What docs/diorama.md adds to the course. All but the trails need the GPU. */
struct KdcCourseEffects;
void KdcOrbitConfigureEffects(const struct KdcCourseEffects *effects);
/* Once after every live simulated frame, before KdcOrbitCapture. */
void KdcOrbitStepEffects(void);
/* For a display shader: the viewing depth of the player's ball in the last composed frame, and
 * the factor that makes half a picture's height of level ground, in the original view, 1. */
void KdcOrbitFocus(double *depth, double *scale);

/* Shake the presented course: `shake` tells by how many native pixels, `ahead` frames after
 * the last one (zero or less). The interface stays still. NULL for none. */
typedef void KdcOrbitShake(double ahead, double *x, double *y);
void KdcOrbitConfigureShake(KdcOrbitShake *shake);
void KdcOrbitCapture(unsigned frame, int width, int height);
void KdcOrbitPrewarm(int width, int height, bool cpu_depth);
int KdcOrbitDraw(uint8_t *dst, size_t pitch, const uint8_t *field,
                  int width, int height, double alpha);
/* Native dimensions/field, HD destination. */
int KdcOrbitDrawHd(uint8_t *dst, size_t pitch, const uint8_t *field,
                  int width, int height, double alpha, unsigned scale);
/* The largest scale of KdcOrbitDrawHdGpu, for photos: 2240 rows. */
enum { KDC_ORBIT_PHOTO_SCALE = 10 };
#ifndef __ANDROID__
/* GPU-resident OpenGL HD composition. Returns an RGBA8 texture ID or 0 to
 * fall back to CPU composition. */
unsigned KdcOrbitDrawHdGpu(const uint8_t *field, int width, int height,
                           double alpha, unsigned scale);
#endif
/* True when the latest KdcOrbitDraw composed the presented frame and the
 * view is still ready, so the PPU's own HD tile composition would not be
 * shown. A declined draw clears it, so the next frame keeps its HD tiles. */
bool KdcOrbitComposing(void);
/* 0 to 1: how far the game has faded while this view shows. The host darkens the picture. */
double KdcOrbitDarkness(void);
/* True when the upcoming HD orbit composition is guaranteed to overwrite the
 * whole HD surface at width x height without reading the native PPU buffer. */
bool KdcOrbitCanSkipNativeRaster(int width, int height);
void KdcOrbitNoteNativeRasterSkipped(bool skipped);

/* Read-only projection of a course-space point into composed screen
 * coordinates, using the same interpolated camera as the current draw.
 * Returns false when the orbit compositor is not presenting. */
bool KdcOrbitProjectPoint(double x, double y, double z, int width, int height,
                          double alpha, double *screen_x, double *screen_y);

#endif
