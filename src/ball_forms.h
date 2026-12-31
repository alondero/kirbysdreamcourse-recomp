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
} KdcBallPart;

enum { KDC_BALL_PARTS = 40 };
/* `row`: the live palette of the ball's sprite. `character`: character_archetypes.h. */
unsigned KdcBallParts(const KdcBallMotion *ball, const uint32_t row[16], unsigned character, unsigned seat,
                      KdcBallPart out[KDC_BALL_PARTS]);

#endif
