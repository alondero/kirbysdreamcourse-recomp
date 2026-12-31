#ifndef KDC_COURSE_TRAJECTORY_H
#define KDC_COURSE_TRAJECTORY_H

/* The aiming guide as a ribbon in the course: see docs/trajectory-ribbon.md. It only reads
 * guest memory, and draws the same from the CPU (KdcTrajectoryRows) and the GPU. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "course_camera.h"
#include "course_geometry.h"

enum {
    KDC_TRAJECTORY_POINTS = 520,     /* the game's 512 and its markers */
    KDC_TRAJECTORY_SEGMENTS = 3072,
    KDC_TRAJECTORY_WORDS = 18,       /* of a segment, for the GPU */
};

/* What happens to the ball at the end of the path. */
typedef enum KdcTrajectoryEnd {
    KDC_END_OPEN,                    /* the guide just ends */
    KDC_END_REST, KDC_END_CUP, KDC_END_WATER, KDC_END_FALL,
} KdcTrajectoryEnd;

typedef struct KdcTrajectoryPoint {
    double x, y, z;                  /* cells, and elevation steps */
    double ground;                   /* height of the course beneath */
    bool bounce;                     /* the ball lands here */
} KdcTrajectoryPoint;

typedef struct KdcTrajectory {
    KdcTrajectoryPoint points[KDC_TRAJECTORY_POINTS];
    unsigned count;
    KdcTrajectoryEnd end;
    bool predicted;                  /* a simulated shot, not the game's guide */
    bool cup;                        /* an open cup at cup_x, cup_y, cup_z */
    double cup_x, cup_y, cup_z;
} KdcTrajectory;

/* The game's guide as it is in guest memory. False when there is none to draw. */
bool KdcTrajectoryFromGuide(const uint8_t *ram, KdcTrajectory *trajectory);
/* `alpha` between two guides of the same shape; otherwise the newer one. */
void KdcTrajectoryBlend(const KdcTrajectory *from, const KdcTrajectory *to, double alpha,
                        KdcTrajectory *out);

/* A capsule on the screen, cut by a line at each end so neighbours never overlap. */
typedef struct KdcTrajectorySegment {
    float ax, ay, a_depth, a_half;
    float bx, by, b_depth, b_half;
    float a_clip[3], b_clip[3];      /* drawn where x*clip[0] + y*clip[1] + clip[2] >= 0 */
    uint32_t a_color, b_color;       /* AARRGGBB, not premultiplied */
    float core, glow;                /* white centre and soft edge, 0 to 1 */
} KdcTrajectorySegment;

/* The pieces to draw, in order. `camera` is that of the output surface, `scale` its pixels
 * per native pixel; `phase` in turns moves the highlights. */
unsigned KdcTrajectoryBuild(const KdcTrajectory *trajectory, const KdcCourseCamera *camera,
                            const KdcCourseGeometry *geometry, int width, int height, int scale,
                            double phase, KdcTrajectorySegment *segments, unsigned capacity);
/* Any other way through the course, fading and thinning as its points say. `half` is half the
 * width in output pixels. Points closer than a few pixels are skipped. */
typedef struct KdcTrailPoint { double x, y, z, size; uint32_t color; } KdcTrailPoint;
unsigned KdcTrajectoryTrail(const KdcTrailPoint *points, unsigned count, double half, double core,
                            double glow, const KdcCourseCamera *camera, int width, int height, int scale,
                            KdcTrajectorySegment *segments, unsigned capacity);
/* The bounds of a segment's pixels, end exclusive, within the surface. */
bool KdcTrajectoryBounds(const KdcTrajectorySegment *segment, int width, int height,
                         int *x0, int *y0, int *x1, int *y1);
/* Blend rows [y0, y1) into 0xffRRGGBB pixels where the ribbon is nearer than `depth`. */
void KdcTrajectoryRows(const KdcTrajectorySegment *segments, unsigned count, uint8_t *pixels,
                       size_t pitch, const float *depth, int width, int height, int y0, int y1);

#endif
