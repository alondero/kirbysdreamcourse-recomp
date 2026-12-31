#ifndef KDC_PLAYER_COSMETICS_H
#define KDC_PLAYER_COSMETICS_H

/* Colors of the players' Kirbys, on the course, in the portraits and in the other scenes that
 * draw them as sprites: docs/player-colors.md.
 *
 * The game keeps five shades of a Kirby in a row of the sprite palette. They are changed only
 * in what is drawn. Emulated color memory, replays and netplay never see them. */

#include <stdbool.h>
#include <stdint.h>

typedef struct Ppu Ppu;

typedef enum {
    KDC_COLOR_ORIGINAL,         /* pink for player 1, yellow for player 2 */
    KDC_COLOR_PINK,
    KDC_COLOR_YELLOW,
    KDC_COLOR_SHADOW,
    KDC_COLOR_NAVY,
    KDC_COLOR_ROYAL,
    KDC_COLOR_MINT,
    KDC_COLOR_ICE,
    KDC_COLOR_CORAL,
    KDC_COLOR_CUSTOM,
    KDC_COLOR_COUNT
} KdcPlayerColor;

typedef struct {
    int color;                  /* KDC_COLOR_* */
    int hue, tint;              /* custom: degrees and percent */
} KdcPlayerLook;

enum { KDC_SHADES = 5 };

void KdcCosmeticsSet(const KdcPlayerLook looks[2]);
bool KdcCosmeticsActive(void);

/* The five shades of a look for a player, dark to light, as SNES colors. */
void KdcCosmeticsShades(unsigned player, const KdcPlayerLook *look, uint16_t shades[KDC_SHADES]);
/* The color a player is known by, as 0xRRGGBB: for a trail. */
uint32_t KdcCosmeticsAccent(unsigned player);
/* Recolor the sprite half of a palette of 256 colors in place. Returns the number changed. */
unsigned KdcCosmeticsRecolor(uint16_t *colors);

/* The palette to draw with: the emulated one, or a recolored copy that is valid until the next
 * call. */
const uint16_t *KdcCosmeticsPalette(const Ppu *ppu);
/* Put the recolored palette in for one picture, and take it out again. */
void KdcCosmeticsApply(Ppu *ppu);
void KdcCosmeticsRestore(Ppu *ppu);

#endif
