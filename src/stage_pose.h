#ifndef KDC_STAGE_POSE_H
#define KDC_STAGE_POSE_H

/* Which pose a picture of Kirby in the course introductions and the award ceremony shows.
 * docs/stage-actors.md. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum KdcStagePoseKind {
    KDC_STAGE_NONE,                 /* not one of his pictures */
    KDC_STAGE_BALL, KDC_STAGE_SQUASHED, KDC_STAGE_HURT,     /* n: how far his dizzy face has turned */
    KDC_STAGE_STANDS, KDC_STAGE_STEPS,                      /* n: 1 or 2, a foot ahead */
    KDC_STAGE_WALKS,                                        /* n: 0 to 6 of a stride, seen from behind */
    KDC_STAGE_FLIPS,                                        /* n: 0 arms up, to 5 once over, 6 down on his heels */
    KDC_STAGE_CHEERS, KDC_STAGE_LEANS, KDC_STAGE_DUCKS, KDC_STAGE_STRETCHES,
    KDC_STAGE_CROUCHES, KDC_STAGE_ARMS_UP, KDC_STAGE_SWAYS, /* n: 0 or 1, the side */
    KDC_STAGE_TWIRLS, KDC_STAGE_STARES,                     /* wide eyes; n: eighths of a turn to his side */
    KDC_STAGE_DAZED, KDC_STAGE_WAVES,                       /* n: 0 arms down, 1 up */
    KDC_STAGE_LIES, KDC_STAGE_GETS_UP, KDC_STAGE_REACHES, KDC_STAGE_TIRED, KDC_STAGE_FLATTENED,
    KDC_STAGE_TUMBLES, KDC_STAGE_RIDES, KDC_STAGE_STUCK,
    KDC_STAGE_PARASOL,                                      /* n: 0 lifts it, 1 floats */
    KDC_STAGE_UFO, KDC_STAGE_TORNADO, KDC_STAGE_FIRE,       /* n: how steep, 0 to 4 */
    KDC_STAGE_BURNS, KDC_STAGE_SHOCKED, KDC_STAGE_NEEDLES, KDC_STAGE_STONE, KDC_STAGE_WHEEL,
    KDC_STAGE_POSES
} KdcStagePoseKind;

typedef struct KdcStagePose {
    KdcStagePoseKind kind;
    uint8_t n;
    float yaw;                      /* radians to the viewer's right; 0 looks at the viewer */
    uint32_t source;                /* of its picture in the ROM */
} KdcStagePose;

/* `tiles`: the words of video memory where his picture starts; `flipped`: shown mirrored. */
KdcStagePose KdcStagePoseOf(const uint8_t *rom, size_t rom_size, const uint16_t *tiles, unsigned words, bool flipped);

#endif
