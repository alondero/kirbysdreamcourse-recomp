#ifndef KDC_BALL_FIGURE_H
#define KDC_BALL_FIGURE_H

/* The solid players of the course on a canvas, without a graphics card: for screens beside the
 * game. The same shapes and nearly the same light as src/course_orbit_hw.c gives them. */

#include "ball_forms.h"
#include "editor_canvas.h"

typedef struct {
    int character;                  /* KDC_CHARACTER_* */
    uint16_t shades[5];             /* KdcCosmeticsShades */
    KdcBallForm form;
    unsigned frames;                /* of the game: he breathes, blinks and sways with them */
    float turn;                     /* radians to his left; 0 looks at the viewer */
    float squash;                   /* 0 as he is, up to 1 pressed flat, below 0 stretched */
    const uint8_t *face;            /* KdcFaceDecode, or NULL for one of our own */
} KdcFigure;

/* Stands with his feet at x, y; a ball without headwear has the radius `radius`. */
void KdcFigureDraw(KdcCanvas *c, float x, float y, float radius, const KdcFigure *figure);

/* A face for screens without a cartridge, as KdcFaceDecode makes them. */
const uint8_t *KdcFigureFace(void);

#endif
