#ifndef KDC_PORTRAIT_ART_H
#define KDC_PORTRAIT_ART_H

#include "editor_canvas.h"

#include <stddef.h>
#include <stdint.h>

/* The pictures of Kirby in the original status bar, decoded from the player's own cartridge
 * while the game runs; nothing of them is in this repository or written anywhere. */

/* 0 is a rolling ball, 1 to 10 are the abilities of decomp_ability_names.h. */
enum {
    KDC_PORTRAIT_ROLLS = 0, KDC_PORTRAIT_SMILES = 12, KDC_PORTRAIT_AIMS = 13, KDC_PORTRAIT_GLAD = 17,
    KDC_PORTRAIT_WORRIED = 19, KDC_PORTRAIT_SHOCKED = 20, KDC_PORTRAIT_SAD = 22, KDC_PORTRAITS = 24
};
enum { KDC_PORTRAIT_SIDE = 26, KDC_PORTRAIT_SCALE = 8 };    /* pixels inside the frame, and how much larger it is made */

/* In the colours of a player (0xRRGGBB; pink leaves them as they are), with round corners, and
 * pale when `spent`. NULL without a verified cartridge. Kept for `seat` until it asks for another. */
const KdcImage *KdcPortrait(const uint8_t *rom, size_t rom_size, unsigned portrait, uint32_t color, int spent, int seat);

#endif
