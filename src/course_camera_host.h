#ifndef KDC_COURSE_CAMERA_HOST_H
#define KDC_COURSE_CAMERA_HOST_H

#include <stdbool.h>

/* Called only for real simulation ticks by the desktop host.
 * `stick_tilts`: up and down on the right stick raise the camera instead of zooming. */
void KdcOrbitBeforeFrame(bool stick_tilts);
/* The field of view in radians: that of the settings, or of a camera script. */
double KdcOrbitFieldOfView(double degrees);

#endif
