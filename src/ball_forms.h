#ifndef KDC_BALL_FORMS_H
#define KDC_BALL_FORMS_H

/* What a ball looks like as a solid: a round Kirby and everything he turns into, put together from
 * the shapes of course_3d_props.h. docs/models.md. */

#include "course_3d_props.h"

/* Which form the game shows. `look` is what its picture shows, `before` the form of the last frame
 * and `frames` for how long. */
KdcBallForm KdcBallFormOf(const KdcBallLook *look, unsigned pose, unsigned ability, bool tired,
                          KdcBallForm before, unsigned frames);
/* These stand upright and look where they go; the others roll. */
bool KdcBallFormUpright(KdcBallForm form);

/* Its shape has all that the game draws beside the ball for it: a parasol, a saucer, wind. */
bool KdcBallFormHasParts(KdcBallForm form);
/* On his feet. */
bool KdcBallStands(KdcBallForm form);

typedef struct KdcBallPart {
    KdcShape shape;
    KdcPropKind kind;
    double axes[9], place[3];       /* on the ball's own axes, in radii: x right, y forwards, z up */
    uint32_t colors[KDC_PROP_COLORS];
    float opacity, glow, gloss;
    bool round, ramp, face, asleep;
    uint8_t role;                   /* the same in all forms that have it: a head, an arm, a foot; or 0 */
} KdcBallPart;

enum { KDC_BALL_PARTS = 40 };
/* `row`: the live palette of the ball's sprite. `character`: character_archetypes.h. */
unsigned KdcBallParts(const KdcBallMotion *ball, const uint32_t row[16], unsigned character, unsigned seat,
                      KdcBallPart out[KDC_BALL_PARTS]);

/* The star that carries a player: its size in native pixels, and where the middle of its rider is on
 * it, in its sizes: across to his right, out of its face, and up. */
#define KDC_RIDE_SIZE 17.0
#define KDC_RIDER_ACROSS 0.50
#define KDC_RIDER_OUT (-0.27)
#define KDC_RIDER_UP 0.75

/* Lies over the top of a star and holds on, seen from the front of the star: `rush` from 0 to 1 as
 * it shoots off, `on` from 0, free with `reach`, to 1. The axes are those of the star's front.
 * `inside` from 0 to 1: he looks out of the window of a large one instead, and waves. */
unsigned KdcRiderParts(const KdcBallMotion *ball, const uint32_t row[16], unsigned character, unsigned seat,
                       double on, double rush, double inside, KdcBallPart out[KDC_BALL_PARTS]);

#endif
