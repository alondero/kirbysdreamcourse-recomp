#ifndef KDC_CARD_RIDE_H
#define KDC_CARD_RIDE_H

/* The stars that carry the players past the score card, as solids over the window in place of their
 * sprites: docs/star-ride.md. Reads the game's memory and never writes it. */

#include "player_cosmetics.h"
#include "window_ui.h"

#include <stdbool.h>
#include <stdint.h>

enum { KDC_CARD_SPARKS = 64 };            /* by the slot of their task */

typedef struct {
    bool shown;
    float x, y;                 /* native pixels: the middle of the star */
    float age;                  /* frames since it set out */
} KdcCardStar;

typedef struct {
    bool active;
    float light;                /* 0 to 1, with the fades of the game */
    KdcCardStar star[2];        /* by player */
    KdcCardStar spark[KDC_CARD_SPARKS];
} KdcCardRide;

/* What the game has on the score card, if it is there. `brightness`: 0 to 15. */
void KdcCardRideCapture(const uint8_t *ram, int brightness, KdcCardRide *out);
void KdcCardRideBetween(const KdcCardRide *from, const KdcCardRide *to, double alpha, KdcCardRide *out);

typedef struct {
    int character[2];
    uint16_t shades[2][KDC_SHADES];
    const uint8_t *face;        /* as in KdcRideFigure */
    int extra;                  /* columns of the picture on each side of the 256 */
} KdcCardRideStyle;
void KdcCardRidePaint(const KdcUi *ui, const KdcCardRide *ride, const KdcCardRideStyle *style);

/* ---- The game's side (card_ride_host.c) ---- */
struct Ppu;
/* Before a frame is drawn. True: the sprites of the ride are to be left out. */
bool KdcCardRideFrame(const struct Ppu *ppu, const uint8_t *ram, const KdcPlayerLook looks[2]);
void KdcCardRideDraw(const KdcUi *ui);

#endif
