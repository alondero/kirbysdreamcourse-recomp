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

/* A star that carries a player, as on the course. */
typedef struct {
    int character;
    uint16_t shades[5];
    unsigned frames;
    float turn, rock;               /* radians: to its left; its point to its left */
    float squash, slides, rush;     /* as KdcFigure; his way along the star, in its sizes; KdcRiderParts */
    float glow, light;              /* of the star; of the scene: 1, or less as it fades */
    const uint8_t *face;
} KdcRideFigure;
/* The middle of the star is at x, y, and its points are `size` away. */
void KdcRideDraw(KdcCanvas *c, float x, float y, float size, const KdcRideFigure *figure);
/* One without a rider. */
void KdcSolidStarDraw(KdcCanvas *c, float x, float y, float size, float turn, float rock, float glow, float light);

/* ---- For a scene with many of them ---- */

/* Anything put together from the parts of ball_forms.h. */
typedef struct {
    const KdcBallPart *parts;
    unsigned count;
    float body[9];                  /* rows: their axes to the picture's: x right, y up, z to the viewer */
    const uint8_t *face;            /* as in KdcFigure */
    float span;                     /* radii from the middle to the edge of its picture, at most */
    float light;
    /* If `rx` is not 0: he goes down a hole. Below its middle only what is within its ellipse shows.
     * In radii from his own middle, y down. */
    struct { float x, y, rx, ry; } hole;
} KdcPartsFigure;
/* Its middle is at x, y; `unit` is the length of a radius. */
void KdcPartsDraw(KdcCanvas *c, float x, float y, float unit, const KdcPartsFigure *figure);

/* A face for screens without a cartridge, as KdcFaceDecode makes them. */
const uint8_t *KdcFigureFace(void);

#endif
