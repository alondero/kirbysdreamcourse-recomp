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
/* The mouse on the same camera, in pixels of the picture and notches. */
void KdcOrbitDrag(double pixels, int width, int notches, bool reset);
/* The view of a picture of this size, centered on the ball or as it is, and the ball of the player on turn (cells and elevation
 * steps), whether or not the camera has moved. False without a course. */
bool KdcOrbitAimView(int width, int height, bool center, KdcCourseCamera *view, double ball[3]);
/* The original view looks ahead to where the shot goes, so it moves as the aim turns, and a
 * pointer at rest would point elsewhere. While the mouse aims (now) the ball is eased to the
 * middle instead. When possible, the course is always drawn here. */
void KdcOrbitConfigureCentering(bool possible, bool now);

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
