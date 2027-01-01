#ifndef KDC_INPUT_GLYPHS_H
#define KDC_INPUT_GLYPHS_H

#include "editor_canvas.h"

#include <stdbool.h>
#include <stdint.h>

/* The buttons of whatever the player used last, by shape and name: a controller family that
 * SDL recognises, or the keyboard. Drawn, so no artwork is needed. */
typedef enum {
    KDC_PAD_KEYBOARD, KDC_PAD_XBOX, KDC_PAD_PLAYSTATION, KDC_PAD_SWITCH, KDC_PAD_DECK, KDC_PAD_COUNT
} KdcPadFamily;

/* By what it does, first in our own screens, then as a button of the original controller. */
typedef enum {
    KDC_GLYPH_NONE,
    KDC_GLYPH_CONFIRM, KDC_GLYPH_BACK, KDC_GLYPH_EXTRA, KDC_GLYPH_OTHER,
    KDC_GLYPH_TABS, KDC_GLYPH_MENU, KDC_GLYPH_MOVE, KDC_GLYPH_CAMERA, KDC_GLYPH_ZOOM, KDC_GLYPH_PAN,
    KDC_GLYPH_SNES,                     /* plus the bit number in SNES_PAD_* */
    KDC_GLYPH_END = KDC_GLYPH_SNES + 12
} KdcGlyph;

/* Physical buttons, in the order of kGamepadBtn_* of the host's config.h. */
typedef enum {
    KDC_BUTTON_SOUTH, KDC_BUTTON_EAST, KDC_BUTTON_WEST, KDC_BUTTON_NORTH, KDC_BUTTON_SELECT,
    KDC_BUTTON_GUIDE, KDC_BUTTON_START, KDC_BUTTON_L3, KDC_BUTTON_R3, KDC_BUTTON_L1, KDC_BUTTON_R1,
    KDC_BUTTON_UP, KDC_BUTTON_DOWN, KDC_BUTTON_LEFT, KDC_BUTTON_RIGHT, KDC_BUTTON_L2, KDC_BUTTON_R2,
    KDC_BUTTON_DPAD, KDC_BUTTON_LEFT_STICK, KDC_BUTTON_RIGHT_STICK, KDC_BUTTON_NONE
} KdcPadButton;

void KdcGlyphUse(KdcPadFamily family);
KdcPadFamily KdcGlyphFamily(void);
/* Where the player bound a button of the original controller. NULL: the usual places. */
void KdcGlyphBindings(KdcPadButton (*pad)(int snes_button), const char *(*key)(int snes_button));

/* Nintendo's controllers confirm with the right one of the four buttons, others with the lower. */
KdcPadButton KdcGlyphConfirm(KdcPadFamily family);
KdcPadButton KdcGlyphButton(KdcPadFamily family, KdcGlyph glyph);
/* What is on the button or key, in plain text: "A", "Cross", "Enter". */
const char *KdcGlyphText(KdcGlyph glyph);
const char *KdcButtonText(KdcPadFamily family, KdcPadButton button);

/* `size` high, with its left at x. Returns its width; with no canvas it only measures. */
float KdcGlyphDraw(KdcCanvas *c, float x, float y, float size, KdcPadFamily family, KdcGlyph glyph);

#endif
