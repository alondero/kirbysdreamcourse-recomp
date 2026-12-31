#ifndef KDC_BALL_ART_H
#define KDC_BALL_ART_H

#include "editor_canvas.h"

#include <stdbool.h>
#include <stdint.h>

/* The players and their abilities, drawn from shapes at any size: for the HUD and the character
 * screen. Nothing here comes from the game's own artwork. */

typedef enum { KDC_MOOD_CALM, KDC_MOOD_HAPPY, KDC_MOOD_HURT, KDC_MOOD_ROLLING } KdcMood;

typedef struct {
    int character;        /* KDC_CHARACTER_* */
    uint32_t color;       /* of the body, 0xRRGGBB */
    KdcMood mood;
    float turn;           /* radians, for a ball that rolls */
    float bounce;         /* 0 to 1: how far it is squashed */
} KdcBall;

/* Within a circle of `radius` around x, y; feet and headwear reach a little beyond it. */
void KdcBallDraw(KdcCanvas *c, float x, float y, float radius, const KdcBall *ball);

/* An ability of decomp_shot_state.h, from 1 on, on a round badge. A spent one is gray. */
void KdcAbilityDraw(KdcCanvas *c, float x, float y, float radius, unsigned ability, bool spent);
const char *KdcAbilityName(unsigned ability); /* "" for none */
uint32_t KdcAbilityColor(unsigned ability);   /* 0xAARRGGBB, opaque */

/* A tomato with an M, the energy of this game, or the leaves that an eaten one leaves behind. */
void KdcTomatoDraw(KdcCanvas *c, float x, float y, float radius, bool eaten);

/* A five-pointed star with rounded looks. */
void KdcStarDraw(KdcCanvas *c, float x, float y, float radius, uint32_t top, uint32_t bottom);

#endif
