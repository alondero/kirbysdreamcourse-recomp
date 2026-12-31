/* The way a ball just came, as a ribbon that fades: see course_effects.h. It is drawn with the
 * pieces of the trajectory ribbon, on the CPU as on the GPU. */
#include "course_effects.h"

#include "course_trajectory.h"
#include "decomp_shot_state.h"

#include <math.h>
#include <string.h>

enum { SEATS = 2 };
typedef struct Sample { double x, y, z; unsigned ability; uint32_t color; bool here; } Sample;
static Sample samples[SEATS][KDC_TRAIL_FRAMES];            /* the newest first */

void KdcTrailsReset(void) { memset(samples, 0, sizeof(samples)); }

void KdcTrailsStep(unsigned seat, double x, double y, double z, unsigned ability, bool moving,
                   uint32_t color)
{
    if (seat >= SEATS) return;
    Sample *s = samples[seat];
    memmove(&s[1], &s[0], (KDC_TRAIL_FRAMES - 1) * sizeof(*s));
    s[0] = (Sample){x, y, z, ability, color, moving && isfinite(x + y + z)};
    /* A warp or a retry is not a way. */
    if (s[0].here && s[1].here && (hypot(x - s[1].x, y - s[1].y) > 1.5 || fabs(z - s[1].z) > 6))
        for (unsigned i = 1; i < KDC_TRAIL_FRAMES; ++i) s[i].here = false;
}

static uint32_t AbilityColor(unsigned ability, uint32_t own, double phase)
{
    switch (ability) {
    case FIREBALL: return phase < 0.5 ? 0xffff7a1a : 0xffffc23a;
    case SPARK: return phase < 0.5 ? 0xff9ef0ff : 0xfffff27a;
    case FREEZE: return phase < 0.5 ? 0xff8fd8ff : 0xffffffff;
    case TORNADO: return 0xffc9f5d9;
    case STONE: return 0xffb9a48a;
    case NEEDLE: return 0xffffe08a;
    case WHEEL: return phase < 0.5 ? 0xffff5a5a : 0xffffb05a;
    case HI_JUMP: return 0xff9dff8a;
    case PARASOL: return 0xffff9ad0;
    case UFO: return 0xffb08aff;
    default: return own;
    }
}

unsigned KdcTrailsDraw(int style, double clear, double alpha, double frame, const KdcCourseCamera *camera, int width,
                       int height, int scale, struct KdcTrajectorySegment *out, unsigned capacity)
{
    if (style == KDC_TRAIL_OFF || !(camera->zoom > 0)) return 0;
    alpha = isfinite(alpha) ? fmax(0, fmin(1, alpha)) : 1;
    const double half = (style == KDC_TRAIL_SUBTLE ? 2.4 : 5.0) * camera->zoom;
    const double strength = style == KDC_TRAIL_SUBTLE ? 0.40 : 0.92;
    unsigned count = 0;
    for (unsigned seat = 0; seat < SEATS; ++seat) {
        const Sample *s = samples[seat];
        KdcTrailPoint way[KDC_TRAIL_FRAMES];
        unsigned points = 0;
        for (unsigned i = 0; i + 1 < KDC_TRAIL_FRAMES && s[i].here && s[i + 1].here; ++i) {
            const double old = (double)i / (KDC_TRAIL_FRAMES - 1);
            const uint32_t color = style == KDC_TRAIL_ABILITY ?
                AbilityColor(s[i].ability, s[i].color, fmod(frame / 6 + i * 0.25, 1)) : s[i].color;
            way[points++] = (KdcTrailPoint){
                .x = s[i + 1].x + (s[i].x - s[i + 1].x) * alpha,
                .y = s[i + 1].y + (s[i].y - s[i + 1].y) * alpha,
                .z = s[i + 1].z + (s[i].z - s[i + 1].z) * alpha,
                .size = 1 - 0.75 * old,
                .color = (color & 0xffffffu) | (uint32_t)(255 * strength * (1 - old) * (1.15 - old) / 1.15) << 24,
            };
        }
        /* The ball itself is no place for a ribbon. */
        unsigned first = 0;
        while (first < points && hypot(hypot(way[first].x - way[0].x, way[first].y - way[0].y) * KDC_CELL_LENGTH,
                                       (way[first].z - way[0].z) * KDC_STEP_LENGTH) < clear) ++first;
        count += KdcTrajectoryTrail(way + first, points - first, half, style == KDC_TRAIL_SUBTLE ? 0 : 0.5,
                                    style == KDC_TRAIL_SUBTLE ? 0.4 : 1, camera, width, height, scale,
                                    out + count, capacity - count);
    }
    return count;
}
