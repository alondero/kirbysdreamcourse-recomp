#include "input_glyphs.h"

#include <math.h>
#include <stddef.h>

static KdcPadFamily family_now = KDC_PAD_KEYBOARD;
static KdcPadButton (*pad_binding)(int);
static const char *(*key_binding)(int);

void KdcGlyphUse(KdcPadFamily family) { if (family < KDC_PAD_COUNT) family_now = family; }
KdcPadFamily KdcGlyphFamily(void) { return family_now; }
void KdcGlyphBindings(KdcPadButton (*pad)(int), const char *(*key)(int))
{
    pad_binding = pad;
    key_binding = key;
}

KdcPadButton KdcGlyphConfirm(KdcPadFamily family)
{
    return family == KDC_PAD_SWITCH ? KDC_BUTTON_EAST : KDC_BUTTON_SOUTH;
}

/* B Y Select Start Up Down Left Right A X L R, as SNES_PAD_* counts them. */
static const KdcPadButton kUsual[12] = {
    KDC_BUTTON_SOUTH, KDC_BUTTON_WEST, KDC_BUTTON_SELECT, KDC_BUTTON_START, KDC_BUTTON_UP, KDC_BUTTON_DOWN,
    KDC_BUTTON_LEFT, KDC_BUTTON_RIGHT, KDC_BUTTON_EAST, KDC_BUTTON_NORTH, KDC_BUTTON_L1, KDC_BUTTON_R1,
};

KdcPadButton KdcGlyphButton(KdcPadFamily family, KdcGlyph glyph)
{
    if (glyph >= KDC_GLYPH_SNES && glyph < KDC_GLYPH_END) {
        const int button = glyph - KDC_GLYPH_SNES;
        const KdcPadButton bound = pad_binding ? pad_binding(button) : KDC_BUTTON_NONE;
        return bound < KDC_BUTTON_NONE ? bound : kUsual[button];
    }
    switch (glyph) {
    case KDC_GLYPH_CONFIRM: return KdcGlyphConfirm(family);
    case KDC_GLYPH_BACK: return family == KDC_PAD_SWITCH ? KDC_BUTTON_SOUTH : KDC_BUTTON_EAST;
    case KDC_GLYPH_EXTRA: return KDC_BUTTON_NORTH;
    case KDC_GLYPH_OTHER: return KDC_BUTTON_WEST;
    case KDC_GLYPH_TABS: return KDC_BUTTON_L1;
    case KDC_GLYPH_MENU: return KDC_BUTTON_START;
    case KDC_GLYPH_MOVE: return KDC_BUTTON_DPAD;
    case KDC_GLYPH_CAMERA: return KDC_BUTTON_RIGHT_STICK;
    case KDC_GLYPH_ZOOM: return KDC_BUTTON_L2;
    case KDC_GLYPH_PAN: return KDC_BUTTON_LEFT_STICK;
    default: return KDC_BUTTON_NONE;
    }
}

const char *KdcButtonText(KdcPadFamily family, KdcPadButton button)
{
    static const char *const faces[KDC_PAD_COUNT][4] = {
        [KDC_PAD_KEYBOARD] = {"A", "B", "X", "Y"}, [KDC_PAD_XBOX] = {"A", "B", "X", "Y"},
        [KDC_PAD_PLAYSTATION] = {"Cross", "Circle", "Square", "Triangle"},
        [KDC_PAD_SWITCH] = {"B", "A", "Y", "X"}, [KDC_PAD_DECK] = {"A", "B", "X", "Y"},
    };
    /* Select, Start, L1, R1, L2, R2 */
    static const char *const others[KDC_PAD_COUNT][6] = {
        [KDC_PAD_KEYBOARD] = {"Select", "Start", "L", "R", "LT", "RT"},
        [KDC_PAD_XBOX] = {"View", "Menu", "LB", "RB", "LT", "RT"},
        [KDC_PAD_PLAYSTATION] = {"Create", "Options", "L1", "R1", "L2", "R2"},
        [KDC_PAD_SWITCH] = {"-", "+", "L", "R", "ZL", "ZR"},
        [KDC_PAD_DECK] = {"View", "Menu", "L1", "R1", "L2", "R2"},
    };
    if (family >= KDC_PAD_COUNT) family = KDC_PAD_XBOX;
    switch (button) {
    case KDC_BUTTON_SOUTH: case KDC_BUTTON_EAST: case KDC_BUTTON_WEST: case KDC_BUTTON_NORTH:
        return faces[family][button];
    case KDC_BUTTON_SELECT: return others[family][0];
    case KDC_BUTTON_START: return others[family][1];
    case KDC_BUTTON_L1: return others[family][2];
    case KDC_BUTTON_R1: return others[family][3];
    case KDC_BUTTON_L2: return others[family][4];
    case KDC_BUTTON_R2: return others[family][5];
    case KDC_BUTTON_GUIDE: return "Home";
    case KDC_BUTTON_L3: return "L3";
    case KDC_BUTTON_R3: return "R3";
    case KDC_BUTTON_UP: return "Up";
    case KDC_BUTTON_DOWN: return "Down";
    case KDC_BUTTON_LEFT: return "Left";
    case KDC_BUTTON_RIGHT: return "Right";
    case KDC_BUTTON_DPAD: return "D-pad";
    case KDC_BUTTON_LEFT_STICK: return "Left stick";
    case KDC_BUTTON_RIGHT_STICK: return "Right stick";
    default: return "";
    }
}

static const char *KeyText(KdcGlyph glyph)
{
    static const char *const usual[12] = {"Z", "A", "Right Shift", "Enter", "Up", "Down", "Left",
                                          "Right", "X", "S", "C", "V"};
    if (glyph >= KDC_GLYPH_SNES && glyph < KDC_GLYPH_END) {
        const int button = glyph - KDC_GLYPH_SNES;
        const char *bound = key_binding ? key_binding(button) : NULL;
        return bound && *bound ? bound : usual[button];
    }
    switch (glyph) {
    case KDC_GLYPH_CONFIRM: return "Enter";
    case KDC_GLYPH_BACK: return "Esc";
    case KDC_GLYPH_EXTRA: return "F";
    case KDC_GLYPH_OTHER: return "R";
    case KDC_GLYPH_TABS: return "Tab";
    case KDC_GLYPH_MENU: return "Esc";
    case KDC_GLYPH_MOVE: return "Arrows";
    case KDC_GLYPH_CAMERA: return "Drag";
    case KDC_GLYPH_ZOOM: return "Wheel";
    case KDC_GLYPH_PAN: return "Right drag";
    default: return "";
    }
}

const char *KdcGlyphText(KdcGlyph glyph)
{
    return family_now == KDC_PAD_KEYBOARD ? KeyText(glyph) :
        KdcButtonText(family_now, KdcGlyphButton(family_now, glyph));
}

/* ---- Drawing --------------------------------------------------------------------------- */

enum { INK = 0xfffffaf2, KEY_TOP = 0xff4a4366, KEY_BOTTOM = 0xff332d4c, KEY_EDGE = 0x60ffffff };

static float Cap(KdcCanvas *c, float x, float y, float s, const char *text, float radius, bool key)
{
    const float size = s * 0.58f, wide = KdcCanvasTextWidth(text, size);
    const float w = fmaxf(s, wide + s * 0.55f);
    if (!c) return w;
    if (key) KdcCanvasRect(c, x, y + s * 0.08f, w, s * 0.92f, radius, 0xff1a1630, 0xff1a1630);
    KdcCanvasRect(c, x, y, w, key ? s * 0.9f : s, radius, KEY_TOP, KEY_BOTTOM);
    KdcCanvasFrame(c, x, y, w, key ? s * 0.9f : s, radius, fmaxf(1, s * 0.05f), KEY_EDGE);
    KdcCanvasText(c, x + (w - wide) * 0.5f, y + ((key ? s * 0.9f : s) - size) * 0.5f, size, text, INK);
    return w;
}

static void Shape(KdcCanvas *c, KdcPadButton b, float cx, float cy, float s)
{
    const float r = s * 0.22f, t = s * 0.085f;
    switch (b) {
    case KDC_BUTTON_SOUTH:
        KdcCanvasLine(c, cx - r, cy - r, cx + r, cy + r, t, 0xff9bc0ff);
        KdcCanvasLine(c, cx - r, cy + r, cx + r, cy - r, t, 0xff9bc0ff);
        break;
    case KDC_BUTTON_EAST: KdcCanvasArc(c, cx, cy, r * 1.1f, 0, 6.2831853f, t, 0xffff8c94); break;
    case KDC_BUTTON_WEST: KdcCanvasFrame(c, cx - r, cy - r, 2 * r, 2 * r, 0, t, 0xfff2a5dc); break;
    default: {
        const float up = r * 1.15f;
        KdcCanvasLine(c, cx, cy - up, cx + r * 1.1f, cy + r * 0.75f, t, 0xff7fe0c0);
        KdcCanvasLine(c, cx + r * 1.1f, cy + r * 0.75f, cx - r * 1.1f, cy + r * 0.75f, t, 0xff7fe0c0);
        KdcCanvasLine(c, cx - r * 1.1f, cy + r * 0.75f, cx, cy - up, t, 0xff7fe0c0);
    }
    }
}

static void Cross(KdcCanvas *c, KdcPadButton b, float x, float y, float s)
{
    const float arm = s * 0.32f, cx = x + s * 0.5f, cy = y + s * 0.5f, r = s * 0.07f;
    KdcCanvasRect(c, cx - arm * 0.5f, y + s * 0.02f, arm, s * 0.96f, r, KEY_TOP, KEY_BOTTOM);
    KdcCanvasRect(c, x + s * 0.02f, cy - arm * 0.5f, s * 0.96f, arm, r, 0xff403958, 0xff403958);
    static const signed char way[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    for (int i = 0; i < 4; ++i) {
        const bool lit = b == KDC_BUTTON_DPAD || (int)b == KDC_BUTTON_UP + i;
        const float dx = way[i][0], dy = way[i][1], at = s * 0.34f, half = s * 0.1f;
        KdcCanvasTriangle(c, cx + dx * (at + half), cy + dy * (at + half),
                          cx + dx * (at - half) - dy * half, cy + dy * (at - half) + dx * half,
                          cx + dx * (at - half) + dy * half, cy + dy * (at - half) - dx * half,
                          lit ? INK : 0x50ffffff);
    }
}

float KdcGlyphDraw(KdcCanvas *c, float x, float y, float s, KdcPadFamily family, KdcGlyph glyph)
{
    if (family == KDC_PAD_KEYBOARD) {
        if (glyph == KDC_GLYPH_CAMERA || glyph == KDC_GLYPH_ZOOM || glyph == KDC_GLYPH_PAN) {
            /* A mouse, with the part to use lit. */
            const float w = s * 0.68f;
            if (!c) return w;
            KdcCanvasRect(c, x, y, w, s, w * 0.5f, KEY_TOP, KEY_BOTTOM);
            if (glyph == KDC_GLYPH_ZOOM)
                KdcCanvasRect(c, x + w * 0.38f, y + s * 0.14f, w * 0.24f, s * 0.3f, w * 0.12f, INK, INK);
            else {
                const float side = glyph == KDC_GLYPH_PAN ? w * 0.54f : w * 0.12f;
                KdcCanvasRect(c, x + side, y + s * 0.1f, w * 0.34f, s * 0.34f, w * 0.16f, INK, INK);
            }
            KdcCanvasFrame(c, x, y, w, s, w * 0.5f, fmaxf(1, s * 0.06f), KEY_EDGE);
            return w;
        }
        if (glyph == KDC_GLYPH_MOVE) {
            if (c) Cross(c, KDC_BUTTON_DPAD, x, y, s);
            return s;
        }
        return Cap(c, x, y, s, KeyText(glyph), s * 0.2f, true);
    }
    const KdcPadButton b = KdcGlyphButton(family, glyph);
    if (b >= KDC_BUTTON_NONE) return 0;
    const float cx = x + s * 0.5f, cy = y + s * 0.5f;
    if (b <= KDC_BUTTON_NORTH) {
        if (!c) return s;
        KdcCanvasRect(c, x, y, s, s, s, KEY_TOP, KEY_BOTTOM);
        KdcCanvasFrame(c, x, y, s, s, s, fmaxf(1, s * 0.05f), KEY_EDGE);
        if (family == KDC_PAD_PLAYSTATION) Shape(c, b, cx, cy, s);
        else {
            static const uint32_t xbox[4] = {0xff9be07a, 0xffff8c80, 0xff80b8ff, 0xffffd860};
            KdcCanvasTextCentered(c, cx, cy - s * 0.33f, s * 0.66f, KdcButtonText(family, b),
                                  family == KDC_PAD_XBOX ? xbox[b] : INK);
        }
        return s;
    }
    if (b == KDC_BUTTON_DPAD || (b >= KDC_BUTTON_UP && b <= KDC_BUTTON_RIGHT)) {
        if (c) Cross(c, b, x, y, s);
        return s;
    }
    if (b == KDC_BUTTON_LEFT_STICK || b == KDC_BUTTON_RIGHT_STICK) {
        if (!c) return s;
        KdcCanvasArc(c, cx, cy, s * 0.45f, 0, 6.2831853f, s * 0.07f, 0x90ffffff);
        KdcCanvasRect(c, x + s * 0.18f, y + s * 0.18f, s * 0.64f, s * 0.64f, s, KEY_TOP, KEY_BOTTOM);
        KdcCanvasTextCentered(c, cx, cy - s * 0.23f, s * 0.46f, b == KDC_BUTTON_LEFT_STICK ? "L" : "R", INK);
        return s;
    }
    if (glyph == KDC_GLYPH_TABS || glyph == KDC_GLYPH_ZOOM) { /* a pair */
        const KdcPadButton second = b == KDC_BUTTON_L1 ? KDC_BUTTON_R1 : KDC_BUTTON_R2;
        const float first = Cap(c, x, y + s * 0.1f, s * 0.8f, KdcButtonText(family, b), s * 0.2f, false);
        const float gap = s * 0.12f;
        return first + gap + Cap(c, x + first + gap, y + s * 0.1f, s * 0.8f, KdcButtonText(family, second),
                                 s * 0.2f, false);
    }
    return Cap(c, x, y + s * 0.08f, s * 0.84f, KdcButtonText(family, b), s * 0.24f, false);
}
