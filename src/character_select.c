/* See character_select.h. The screen without the game: tests run it alone. */
#include "character_select.h"

#include "ball_art.h"
#include "ball_figure.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { LEAVE_MS = 900, HOP_MS = 460, COLORS = KDC_COLOR_CUSTOM + 1 };

/* ---- The characters ----------------------------------------------------------------------- */

static const struct { const char *name, *line; int color[2]; } kCast[KDC_CHARACTER_COUNT] = {
    {"Kirby", "The original. Good at everything.", {KDC_COLOR_ORIGINAL, KDC_COLOR_ORIGINAL}},
    {"Korby", "Strong and heavy. Knocks rivals away.", {KDC_COLOR_CORAL, KDC_COLOR_ROYAL}},
    {"Kurvy", "Bends shots around any corner.", {KDC_COLOR_MINT, KDC_COLOR_SHADOW}},
    {"Kippy", "Springs high and never stops rolling.", {KDC_COLOR_ICE, KDC_COLOR_NAVY}},
};

const char *KdcCharacterName(unsigned character) { return kCast[character < KDC_CHARACTER_COUNT ? character : 0].name; }
const char *KdcCharacterLine(unsigned character) { return kCast[character < KDC_CHARACTER_COUNT ? character : 0].line; }

int KdcCharacterTrait(unsigned character, KdcTrait trait)
{
    const KdcCharacterTuning *t = KdcCharacterTuningOf(character);
    double factor = 1;
    switch (trait) {
    case KDC_TRAIT_POWER: factor = t->speed / 256.0; break;
    case KDC_TRAIT_CURVE: factor = t->spin / 256.0; break;
    case KDC_TRAIT_BOUNCE: factor = t->bounce_height / 256.0; break;
    case KDC_TRAIT_ROLL: factor = t->friction ? 256.0 / t->friction : 1; break;
    default: break;
    }
    return (int)lround((factor - 1) * 100);
}

static int OwnColor(unsigned character, bool second)
{
    return kCast[character < KDC_CHARACTER_COUNT ? character : 0].color[second];
}

void KdcCharacterLooks(const KdcSettings *settings, bool characters, const unsigned character[2], KdcPlayerLook out[2])
{
    static const KdcPlayerLook original;
    for (unsigned p = 0; p < 2; ++p) {
        out[p] = settings->player_colors ? settings->look[p] : original;
        if (characters && out[p].color == KDC_COLOR_ORIGINAL)
            out[p].color = OwnColor(character[p], p && character[0] == character[1]);
    }
}

/* ---- The choice --------------------------------------------------------------------------- */

static KdcCast cast;
static int focus;                         /* the card that the first player's buttons move */
static int character[2], color[2];
static bool ready[2];
static uint32_t ready_at, hop_at[2], now;
static bool turns[2];                    /* somebody else came: he turns around once */
static uint8_t rom_face[KDC_FACE_SIDE * KDC_FACE_SIDE * 4];
static const uint8_t *face;
static struct { KdcUiBox card, left, right, chip[KDC_CHARACTER_COUNT], swatch[COLORS], button; } places[2];

static bool Shown(int seat)
{
    return cast.mode == KDC_CAST_SOLO ? seat == 0 : cast.mode == KDC_CAST_ONLINE ? seat == cast.seat : true;
}

static bool OwnPad(void) { return cast.mode == KDC_CAST_VERSUS && cast.second_pad && cast.second_pad(); }

static bool AllReady(void) { return (!Shown(0) || ready[0]) && (!Shown(1) || ready[1]); }

static KdcPlayerLook LookOf(int seat)
{
    KdcPlayerLook look = KdcSettingsSaved()->look[seat];
    look.color = color[seat];
    if (look.color == KDC_COLOR_ORIGINAL)
        look.color = OwnColor((unsigned)character[seat], seat && Shown(0) && character[0] == character[1]);
    return look;
}

/* 0xRRGGBB of the middle shade. */
static uint32_t Body(int seat, const KdcPlayerLook *look)
{
    uint16_t shades[KDC_SHADES];
    KdcCosmeticsShades((unsigned)seat, look, shades);
    const uint32_t c = shades[2];
    return (c & 31) << 19 | (c >> 5 & 31) << 11 | (c >> 10 & 31) << 3;
}

/* Two balls of the same color could not be told apart. */
static bool Taken(int seat, int wanted)
{
    if (!Shown(0) || !Shown(1)) return false;
    const int kept = color[seat];
    color[seat] = wanted;
    const KdcPlayerLook a = LookOf(0), b = LookOf(1);
    color[seat] = kept;
    return Body(0, &a) == Body(1, &b);
}

static void Recolor(int seat, int step)
{
    for (int i = 0; i < COLORS; ++i) {
        color[seat] = (color[seat] + step + COLORS) % COLORS;
        if (!Taken(seat, color[seat])) return;
    }
}

static void Become(int seat, int who)
{
    if (ready[seat]) return;
    character[seat] = (who + KDC_CHARACTER_COUNT) % KDC_CHARACTER_COUNT;
    hop_at[seat] = now;
    turns[seat] = true;
    /* A color of the other's own may have become this one's. */
    const int other = !seat;
    if (Taken(seat, color[seat])) Recolor(ready[other] ? seat : other, 1);
}

static void Ready(int seat, bool is)
{
    if (ready[seat] == is) return;
    ready[seat] = is;
    hop_at[seat] = ready_at = now;
    turns[seat] = false;
}

static void Finish(void)
{
    KdcSettings settings = *KdcSettingsSaved();
    for (int seat = 0; seat < 2; ++seat) {
        if (!settings.player_colors) settings.look[seat].color = KDC_COLOR_ORIGINAL;
        if (!Shown(seat)) continue;
        settings.character[seat] = character[seat];
        settings.look[seat].color = color[seat];
    }
    settings.player_colors = settings.look[0].color != KDC_COLOR_ORIGINAL || settings.look[1].color != KDC_COLOR_ORIGINAL;
    KdcSettingsUse(&settings);
    if (!KdcSettingsSave(KdcSettingsSaved()))
        KdcToast(KDC_TOAST_WARNING, "The choice could not be saved. It holds until you quit.");
    void (*const chosen)(void) = cast.chosen;
    KdcScreenClose();
    if (chosen) chosen();
}

void KdcCharacterSelectOpen(const KdcCast *wanted)
{
    cast = *wanted;
    const uint8_t *picture = KdcFacePicture(cast.rom, cast.rom_size);
    face = picture && KdcFaceDecode(picture, rom_face) ? rom_face : KdcFigureFace();
    const KdcSettings *s = KdcSettingsCurrent();
    for (int seat = 0; seat < 2; ++seat) {
        character[seat] = s->character[seat] >= 0 && s->character[seat] < KDC_CHARACTER_COUNT ? s->character[seat] : 0;
        color[seat] = s->player_colors ? s->look[seat].color : KDC_COLOR_ORIGINAL;
        ready[seat] = false;
        hop_at[seat] = 0;
    }
    focus = cast.mode == KDC_CAST_ONLINE ? cast.seat : 0;
    if (Taken(1, color[1])) Recolor(1, 1);
    memset(places, 0, sizeof(places));
    KdcScreenOpen(&kKdcCharacterSelect);
}

static void Drive(int seat, uint32_t pressed)
{
    if (!ready[seat]) {
        if (pressed & KDC_UI_GO_LEFT) Become(seat, character[seat] - 1);
        if (pressed & KDC_UI_GO_RIGHT) Become(seat, character[seat] + 1);
        if (pressed & (KDC_UI_UP | KDC_UI_PREVIOUS)) Recolor(seat, -1);
        if (pressed & (KDC_UI_DOWN | KDC_UI_NEXT)) Recolor(seat, 1);
        if (pressed & (KDC_UI_CONFIRM | KDC_UI_MENU)) Ready(seat, true);
    } else if (pressed & KDC_UI_BACK) Ready(seat, false);
}

static void Point(const KdcUiInput *in)
{
    for (int seat = 0; seat < 2; ++seat) {
        if (!Shown(seat)) continue;
        if (KdcUiInside(places[seat].button, in->x, in->y)) {
            Ready(seat, !ready[seat]);
            return;
        }
        if (ready[seat]) continue;
        for (int i = 0; i < KDC_CHARACTER_COUNT; ++i)
            if (KdcUiInside(places[seat].chip[i], in->x, in->y)) Become(seat, i);
        for (int i = 0; i < COLORS; ++i)
            if (KdcUiInside(places[seat].swatch[i], in->x, in->y) && !Taken(seat, i)) color[seat] = i;
        if (KdcUiInside(places[seat].left, in->x, in->y)) Become(seat, character[seat] - 1);
        if (KdcUiInside(places[seat].right, in->x, in->y)) Become(seat, character[seat] + 1);
    }
}

static void Tick(const KdcUiInput *in)
{
    now = in->milliseconds;
    if (AllReady()) {
        /* A moment to see it, and to take it back. */
        if ((in->any & KDC_UI_BACK) || (in->pointer && in->click)) {
            if (!OwnPad()) Ready(focus, false);
            else for (int seat = 0; seat < 2; ++seat)
                if (in->click || (in->pressed[seat] & KDC_UI_BACK)) Ready(seat, false);
            return;
        }
        if (now - ready_at >= LEAVE_MS) Finish();
        return;
    }
    if (in->pointer && in->click) Point(in);
    if (OwnPad()) {
        Drive(0, in->pressed[0]);
        Drive(1, in->pressed[1]);
        focus = 0;
        return;
    }
    /* One pair of hands: the first card, then the second. */
    if (Shown(0) && Shown(1)) focus = ready[0];
    if (focus == 1 && Shown(0) && !ready[1] && (in->any & KDC_UI_BACK)) {
        Ready(0, false);
        focus = 0;
        return;
    }
    Drive(focus, in->any);
}

KdcCastView KdcCharacterSelectView(void)
{
    return (KdcCastView){Shown(0) + Shown(1), focus, {character[0], character[1]}, {color[0], color[1]}, {ready[0], ready[1]}};
}

/* ---- Drawing ------------------------------------------------------------------------------ */

/* In the looks of the original's score card: a pink card with a purple rim over the night sky. */
#define RIM_DARK  0xff180c38u
#define RIM       0xff7a48c8u
#define CARD      0xfff694c4u
#define CARD_LOW  0xffe97bb2u
#define CREAM     0xfffcf8ecu
#define LILAC     0xfff6d6eau
#define PURPLE    0xff5b2a9eu
#define YELLOW    0xfffcd45cu
#define YELLOW_LOW 0xffeebc3cu
#define TEAL      0xff42d896u
#define TEAL_LOW  0xff2cbc7cu

/* White letters with a dark edge. */
static void Lettering(KdcCanvas *c, KdcUiBox b, float size, int align, const char *text)
{
    const float edge = fmaxf(1, size * 0.085f);
    for (int i = 0; i < 12; ++i) {
        const float a = (float)i * 0.5235988f;
        KdcUiLabel(c, (KdcUiBox){b.x + cosf(a) * edge, b.y + sinf(a) * edge + edge * 0.35f, b.w, b.h}, size, align, 0xff3a2848u, text);
    }
    KdcUiLabel(c, b, size, align, 0xffffffffu, text);
}

static void Strip(KdcCanvas *c, KdcUiBox b, float u, uint32_t top, uint32_t low, uint32_t edge)
{
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, 7 * u, edge, edge);
    KdcCanvasRect(c, b.x + 2.5f * u, b.y + 2 * u, b.w - 5 * u, b.h - 5.5f * u, 5 * u, KdcCanvasMix(top, 0xffffffffu, 0.55f), top);
    KdcCanvasRect(c, b.x + 2.5f * u, b.y + 4.5f * u, b.w - 5 * u, b.h - 8 * u, 4 * u, top, low);
}

static void Cloud(KdcCanvas *c, float x, float y, float size, uint32_t light, uint32_t dark)
{
    static const float puff[][3] = {{-0.95f, 0.10f, 0.36f}, {-0.50f, -0.14f, 0.48f}, {0.04f, -0.24f, 0.56f}, {0.56f, -0.08f, 0.46f}, {0.98f, 0.12f, 0.34f}};
    for (int pass = 0; pass < 2; ++pass) {
        const uint32_t color = pass ? light : dark;
        const float down = pass ? 0 : 0.16f * size;
        for (unsigned i = 0; i < sizeof(puff) / sizeof(puff[0]); ++i)
            KdcCanvasEllipse(c, x + puff[i][0] * size, y + puff[i][1] * size + down, puff[i][2] * size, puff[i][2] * size * 0.86f, 0, color, color);
        KdcCanvasRect(c, x - 1.2f * size, y + down, 2.4f * size, 0.42f * size, 0.21f * size, color, color);
    }
}

typedef struct {
    int character, squash, rise, turn;          /* in 32nds: as KdcFigure, of his radius, of a radian */
    unsigned frames;
    uint16_t shades[KDC_SHADES];
} FigureContext;

static void Stand(KdcCanvas *c, float x, float y, float radius, const FigureContext *k)
{
    KdcFigure f = {.character = k->character, .frames = k->frames, .turn = (float)k->turn / 32,
                   .squash = (float)k->squash / 32, .face = face};
    memcpy(f.shades, k->shades, sizeof(f.shades));
    const float up = (float)k->rise / 32, wide = 1 - 0.35f * fminf(1, up);
    KdcCanvasEllipse(c, x, y, radius * 1.02f * wide, radius * 0.27f * wide, 0, 0x66180830u, 0x66180830u);
    KdcFigureDraw(c, x, y + 0.06f * radius - up * radius, radius, &f);
}

/* Those who were not chosen wait on their clouds. */
typedef struct { int count; FigureContext waits[KDC_CHARACTER_COUNT]; } SceneContext;

static void PaintScene(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const SceneContext *k = context;
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, 0, 0xff080a58u, 0xff2c3aa4u);
    unsigned seed = 7;
    for (int i = 0; i < 70; ++i) {
        seed = seed * 1103515245u + 12345u;
        const float x = b.x + b.w * (float)(seed >> 16 & 1023) / 1023;
        seed = seed * 1103515245u + 12345u;
        const float y = b.y + b.h * 0.9f * (float)(seed >> 16 & 1023) / 1023;
        const int kind = (int)(seed >> 8 & 15);
        if (kind < 3) KdcStarDraw(c, x, y, (5 + 2 * (float)kind) * u, 0xfffff2a0u, 0xffffc83cu);
        else KdcCanvasEllipse(c, x, y, (1 + 0.14f * (float)kind) * u, (1 + 0.14f * (float)kind) * u, 0, 0xa0c8d4ffu, 0xa0c8d4ffu);
    }
    static const float cloud[][3] = {{0.07f, 0.17f, 62}, {0.90f, 0.13f, 74}, {0.24f, 0.07f, 36}, {0.76f, 0.06f, 32}, {0.50f, 1.00f, 120},
                                     {0.10f, 0.99f, 150}, {0.90f, 1.00f, 160}, {0.28f, 1.03f, 120}, {0.71f, 1.03f, 110}};
    for (unsigned i = 0; i < sizeof(cloud) / sizeof(cloud[0]); ++i)
        Cloud(c, b.x + b.w * cloud[i][0], b.y + b.h * cloud[i][1], cloud[i][2] * u, i < 4 ? 0xff8894d8u : 0xff4a58b0u, i < 4 ? 0xff5a69bcu : 0xff3c4aa0u);
    static const float place[][2] = {{0.17f, 0.50f}, {0.83f, 0.45f}, {0.15f, 0.84f}, {0.85f, 0.82f}};
    for (int i = 0; i < k->count; ++i) {
        const float x = b.x + b.w * place[i][0], y = b.y + b.h * place[i][1];
        Cloud(c, x, y + 20 * u, 84 * u, 0xfff4f7ffu, 0xffa9b8eeu);
        Stand(c, x, y, 40 * u, &k->waits[i]);
    }
}

typedef struct {
    int seat, character, color, ready, focus, second, waits;
    uint32_t body, swatch[COLORS];
    unsigned taken;
    uint16_t shades[KDC_CHARACTER_COUNT][KDC_SHADES];
    char title[32];
} CardContext;

static const char *const kTraits[KDC_TRAITS] = {"Power", "Curve", "Bounce", "Roll"};

/* Everything in units from the corner of the card; also where the pointer finds it. */
enum { CARD_W = 408, CARD_H = 560, FLOOR = 174 };
static KdcUiBox In(KdcUiBox card, float u, float x, float y, float w, float h)
{
    return (KdcUiBox){card.x + x * u, card.y + y * u, w * u, h * u};
}
static KdcUiBox ChipBox(KdcUiBox card, float u, int i) { return In(card, u, 68 + 70 * (float)i, 218, 62, 54); }
static KdcUiBox SwatchBox(KdcUiBox card, float u, int i) { return In(card, u, 26 + 36 * (float)i, 456, 32, 32); }
static KdcUiBox ButtonBox(KdcUiBox card, float u) { return In(card, u, 24, 498, CARD_W - 48, 44); }

/* A piece of a course in the sky, as its first hole looks. */
static void PaintStage(KdcCanvas *c, KdcUiBox b, float u)
{
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, 9 * u, 0xff2c2068u, 0xff2c2068u);
    KdcCanvasRect(c, b.x + 3 * u, b.y + 3 * u, b.w - 6 * u, b.h - 6 * u, 7 * u, 0xff4a8cf0u, 0xffb6e4ffu);
    Cloud(c, b.x + 62 * u, b.y + 46 * u, 25 * u, 0xfffafcffu, 0xffc2daf8u);
    Cloud(c, b.x + b.w - 66 * u, b.y + 68 * u, 30 * u, 0xfffafcffu, 0xffc2daf8u);
    enum { CELLS = 4 };
    const float x = b.x + b.w * 0.5f, y = b.y + (FLOOR - 50) * u, half = 120 * u, high = half * 0.22f, deep = 10 * u;
    KdcCanvasTriangle(c, x - half, y, x, y + high, x - half, y + deep, 0xff3c4c94u);
    KdcCanvasTriangle(c, x, y + high, x, y + high + deep, x - half, y + deep, 0xff3c4c94u);
    KdcCanvasTriangle(c, x, y + high, x + half, y, x + half, y + deep, 0xff2a3878u);
    KdcCanvasTriangle(c, x, y + high, x + half, y + deep, x, y + high + deep, 0xff2a3878u);
    for (int i = 0; i < CELLS; ++i)
        for (int k = 0; k < CELLS; ++k) {
            /* From the left corner: i goes down to the right, k up to the right. */
            const float sx = half / CELLS, sy = high / CELLS;
            const float px = x - half + (float)(i + k) * sx, py = y + (float)(i - k) * sy;
            const uint32_t color = (i + k) & 1 ? 0xff5c74c0u : 0xfff4f0d8u;
            KdcCanvasTriangle(c, px, py, px + sx, py - sy, px + 2 * sx, py, color);
            KdcCanvasTriangle(c, px, py, px + 2 * sx, py, px + sx, py + sy, color);
        }
    for (int side = -1; side <= 1; side += 2) {     /* the rail at the back */
        KdcCanvasLine(c, x + (float)side * half, y - 3 * u, x, y - high - 3 * u, 8 * u, 0xff12883cu);
        KdcCanvasLine(c, x + (float)side * half, y - 5 * u, x, y - high - 5 * u, 4.5f * u, 0xff4ce868u);
    }
}

static void PaintCard(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const CardContext *k = context;
    const bool on = k->focus || k->ready;
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, 16 * u, RIM_DARK, RIM_DARK);
    const uint32_t rim = k->ready ? TEAL : k->focus ? RIM : 0xff54458cu;
    KdcCanvasRect(c, b.x + 2 * u, b.y + 2 * u, b.w - 4 * u, b.h - 4 * u, 14 * u, KdcCanvasMix(rim, 0xffffffffu, 0.35f), rim);
    KdcCanvasRect(c, b.x + 6 * u, b.y + 6 * u, b.w - 12 * u, b.h - 12 * u, 10 * u, RIM_DARK, RIM_DARK);
    KdcCanvasRect(c, b.x + 8 * u, b.y + 8 * u, b.w - 16 * u, b.h - 16 * u, 8 * u, CARD, CARD_LOW);
    Strip(c, In(b, u, 16, 14, CARD_W - 32, 32), u, k->seat ? TEAL : YELLOW, k->seat ? TEAL_LOW : YELLOW_LOW, k->seat ? 0xff146444u : 0xff8a5a10u);
    Lettering(c, In(b, u, 20, 14, CARD_W - 40, 30), 20 * u, KDC_UI_CENTER, k->title);
    PaintStage(c, In(b, u, 16, 50, CARD_W - 32, 162), u);
    if (!k->ready)
        for (int side = -1; side <= 1; side += 2) {
            const float x = b.x + b.w * 0.5f + (float)side * 166 * u, y = b.y + 128 * u, s = (float)side * u;
            KdcCanvasTriangle(c, x + 15 * s, y, x - 11 * s, y - 20 * u, x - 11 * s, y + 20 * u, 0xff3a2848u);
            KdcCanvasTriangle(c, x + 10 * s, y, x - 8 * s, y - 14 * u, x - 8 * s, y + 14 * u, k->focus ? YELLOW : 0xffc8c0d8u);
        }
    for (int i = 0; i < KDC_CHARACTER_COUNT; ++i) {
        const KdcUiBox chip = ChipBox(b, u, i);
        const bool own = i == k->character;
        KdcCanvasRect(c, chip.x - 2 * u, chip.y - 2 * u, chip.w + 4 * u, chip.h + 4 * u, 9 * u, own ? PURPLE : 0xffc4588eu, own ? PURPLE : 0xffc4588eu);
        KdcCanvasRect(c, chip.x + u, chip.y + u, chip.w - 2 * u, chip.h - 2 * u, 7 * u, own ? 0xfffff6c8u : LILAC, own ? 0xffffe488u : LILAC);
        KdcFigure f = {.character = i, .frames = 40, .turn = 0.25f, .face = face};
        memcpy(f.shades, k->shades[i], sizeof(f.shades));
        KdcFigureDraw(c, chip.x + chip.w * 0.5f, chip.y + chip.h * 0.93f, 14.5f * u, &f);
    }
    Lettering(c, In(b, u, 20, 275, CARD_W - 40, 34), 30 * u, KDC_UI_CENTER, KdcCharacterName((unsigned)k->character));
    KdcUiLabel(c, In(b, u, 20, 310, CARD_W - 40, 22), 17 * u, KDC_UI_CENTER, 0xff5a1848u, KdcCharacterLine((unsigned)k->character));
    for (int i = 0; i < KDC_TRAITS; ++i) {
        const float y = 338 + 28 * (float)i;
        const int percent = KdcCharacterTrait((unsigned)k->character, (KdcTrait)i);
        const KdcUiBox name = In(b, u, 24, y, 96, 25), value = In(b, u, 122, y, CARD_W - 146, 25);
        KdcCanvasRect(c, name.x, name.y, name.w, name.h, 5 * u, CREAM, CREAM);
        KdcCanvasRect(c, value.x, value.y, value.w, value.h, 5 * u, LILAC, LILAC);
        KdcUiLabel(c, (KdcUiBox){name.x + 9 * u, name.y, name.w - 9 * u, name.h}, 17 * u, KDC_UI_LEFT, PURPLE, kTraits[i]);
        /* Kirby has three of five. */
        const int stars = (int)fmaxf(1, fminf(5, roundf(3 + (float)percent / 12)));
        for (int n = 0; n < 5; ++n) {
            const float x = value.x + (22 + 29 * (float)n) * u, at = value.y + value.h * 0.52f;
            KdcStarDraw(c, x, at, 11.5f * u, n < stars ? 0xff9a5a00u : 0x50805090u, n < stars ? 0xff9a5a00u : 0x50805090u);
            KdcStarDraw(c, x, at, 9 * u, n < stars ? 0xffffe878u : 0xffe8c4dcu, n < stars ? 0xffffb81cu : 0xffe8c4dcu);
        }
        char text[16];
        if (percent) snprintf(text, sizeof(text), "%+d%%", percent);
        else snprintf(text, sizeof(text), "normal");
        KdcUiLabel(c, (KdcUiBox){value.x, value.y, value.w - 10 * u, value.h}, (percent ? 17.0f : 15.0f) * u, KDC_UI_RIGHT,
                   percent > 0 ? 0xff087848u : percent ? 0xffc02048u : 0xff8a6494u, text);
    }
    for (int i = 0; i < COLORS; ++i) {
        const KdcUiBox s = SwatchBox(b, u, i);
        const float x = s.x + s.w * 0.5f, y = s.y + s.h * 0.5f;
        const bool taken = k->taken >> i & 1;
        const uint32_t fill = taken ? KdcCanvasMix(0xff000000u | k->swatch[i], CARD_LOW, 0.72f) : 0xff000000u | k->swatch[i];
        if (i == k->color) KdcCanvasEllipse(c, x, y, 16 * u, 16 * u, 0, PURPLE, PURPLE);
        KdcCanvasEllipse(c, x, y, 13.5f * u, 13.5f * u, 0, i == k->color ? 0xffffffffu : 0xffb04c80u, i == k->color ? 0xffffffffu : 0xffb04c80u);
        KdcCanvasEllipse(c, x, y, 11 * u, 11 * u, 0, KdcCanvasMix(fill, 0xffffffffu, taken ? 0 : 0.35f), fill);
        if (i == KDC_COLOR_ORIGINAL) KdcStarDraw(c, x, y, 6.5f * u, 0xffffffffu, 0xffffffffu); /* its own */
        if (i == KDC_COLOR_CUSTOM) KdcUiLabel(c, s, 13 * u, KDC_UI_CENTER, 0xff1a1538u, "+");
    }
    const KdcUiBox go = ButtonBox(b, u);
    Strip(c, go, u, k->ready ? TEAL : on ? 0xff9468ecu : 0xffb890c8u, k->ready ? TEAL_LOW : on ? 0xff7444d0u : 0xffa478b8u,
          k->ready ? 0xff146444u : on ? 0xff3c1a80u : 0xff7c5090u);
    Lettering(c, (KdcUiBox){go.x, go.y, go.w, go.h - 2 * u}, 22 * u, KDC_UI_CENTER, k->ready ? "Ready!" : k->waits ? "Next" : "Choose");
}

static void PaintFigure(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    Stand(c, b.x + b.w * 0.5f, b.y + b.h - 22 * u, 42 * u, context);
}

static void PaintTitle(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    (void)u;
    (void)context;
    Lettering(c, b, b.h * 0.72f, KDC_UI_CENTER, "Choose your character");
}

/* How he stands now: he hops when something was chosen, and turns around when he has just come. */
static FigureContext Pose(int seat, bool focused, uint32_t at)
{
    FigureContext k;
    memset(&k, 0, sizeof(k));
    k.character = character[seat];
    k.frames = focused || ready[seat] ? at / 33 * 2 : 40;
    const KdcPlayerLook look = LookOf(seat);
    KdcCosmeticsShades((unsigned)seat, &look, k.shades);
    const float t = hop_at[seat] ? (float)(at - hop_at[seat]) / HOP_MS : 2;
    float rise = 0, squash = 0, turn = 0.22f * sinf((float)k.frames * 0.021f);
    if (t < 0.16f) squash = 0.5f * t / 0.16f;
    else if (t < 1) {
        const float air = (t - 0.16f) / 0.84f;
        rise = 2.6f * air * (1 - air);
        squash = 0.5f - 0.8f * sinf(fminf(1, air * 1.6f) * 1.5708f) + 0.3f * air;
        if (turns[seat]) turn += 6.28319f * (1 - air) * (1 - air);
    } else if (t < 1.7f) squash = 0.45f * expf(-7 * (t - 1)) * cosf(16 * (t - 1));
    if (ready[seat] && t >= 1) rise = 0.32f * fabsf(sinf((t - 1) * 5));     /* glad, until the game begins */
    k.rise = (int)lroundf(32 * rise);
    k.squash = (int)lroundf(32 * squash);
    k.turn = (int)lroundf(32 * turn);
    return k;
}

static void Draw(const KdcUi *ui)
{
    const float u = ui->unit;
    const KdcUiBox all = {0, 0, (float)ui->width, (float)ui->height}, safe = ui->safe;
    const int seats = Shown(0) + Shown(1);
    SceneContext scene;
    memset(&scene, 0, sizeof(scene));
    for (int i = 0; i < KDC_CHARACTER_COUNT && seats == 1 && all.w > 1000 * u; ++i) {
        const int seat = Shown(1);
        if (i == character[seat]) continue;
        FigureContext *waits = &scene.waits[scene.count++];
        waits->character = i;
        waits->frames = 40;
        waits->turn = scene.count & 1 ? 12 : -12;
        const KdcPlayerLook look = {OwnColor((unsigned)i, false), 0, 0};
        KdcCosmeticsShades((unsigned)seat, &look, waits->shades);
    }
    KdcUiAdd(ui, all, PaintScene, &scene, sizeof(scene));
    const float gap = 34 * u, w = CARD_W * u, h = CARD_H * u;
    const float wide = w * (float)seats + gap * (float)(seats - 1);
    const float top = safe.y + fmaxf(0, (safe.h - 700 * u) * 0.5f);
    KdcUiAdd(ui, (KdcUiBox){safe.x, top + 14 * u, safe.w, 54 * u}, PaintTitle, NULL, 0);
    float x = safe.x + (safe.w - wide) * 0.5f;
    const float y = top + 82 * u;
    for (int seat = 0; seat < 2; ++seat) {
        if (!Shown(seat)) continue;
        const KdcUiBox card = {roundf(x), roundf(y), w, h};
        x += w + gap;
        places[seat].card = card;
        places[seat].left = In(card, u, 14, 78, 70, 90);
        places[seat].right = In(card, u, CARD_W - 84, 78, 70, 90);
        for (int i = 0; i < KDC_CHARACTER_COUNT; ++i) places[seat].chip[i] = ChipBox(card, u, i);
        for (int i = 0; i < COLORS; ++i) places[seat].swatch[i] = SwatchBox(card, u, i);
        places[seat].button = ButtonBox(card, u);
        CardContext k;
        memset(&k, 0, sizeof(k));
        k.seat = seat;
        k.character = character[seat];
        k.color = color[seat];
        k.ready = ready[seat];
        k.focus = OwnPad() || seat == focus;
        k.waits = !k.focus;
        k.second = seat && Shown(0) && character[0] == character[1];
        const KdcPlayerLook look = LookOf(seat);
        k.body = Body(seat, &look);
        for (int i = 0; i < COLORS; ++i) {
            const int kept = color[seat];
            k.taken |= (unsigned)Taken(seat, i) << i;
            color[seat] = i;
            const KdcPlayerLook each = LookOf(seat);
            color[seat] = kept;
            k.swatch[i] = Body(seat, &each);
        }
        for (int i = 0; i < KDC_CHARACTER_COUNT; ++i) {
            const KdcPlayerLook each = {OwnColor((unsigned)i, k.second), 0, 0};
            KdcCosmeticsShades((unsigned)seat, i == k.character ? &look : &each, k.shades[i]);
        }
        if (seats == 1) snprintf(k.title, sizeof(k.title), "%s", cast.mode == KDC_CAST_ONLINE ? "You" : "One player");
        else if (seat && cast.mode == KDC_CAST_CPU) snprintf(k.title, sizeof(k.title), "Computer%s%s", cast.cpu ? ", " : "", cast.cpu ? cast.cpu : "");
        else snprintf(k.title, sizeof(k.title), "Player %d", seat + 1);
        KdcUiAdd(ui, card, PaintCard, &k, sizeof(k));
        const FigureContext pose = Pose(seat, k.focus, ui->milliseconds);
        KdcUiAdd(ui, In(card, u, 104, 4, 200, FLOOR + 18), PaintFigure, &pose, sizeof(pose));
    }
    const KdcHint hints[] = {{KDC_GLYPH_MOVE, "Character and color"}, {KDC_GLYPH_CONFIRM, "Choose"},
                             {KDC_GLYPH_BACK, ready[0] || ready[1] ? "Back" : NULL}, {0, NULL}};
    KdcUiHints(ui, (KdcUiBox){safe.x + 24 * u, y + h + 14 * u, safe.w - 48 * u, 30 * u}, 24 * u, hints);
}

static void Backdrop(float *blur, float *dim)
{
    *blur = 1;
    *dim = 0.5f;
}

const KdcScreen kKdcCharacterSelect = {.tick = Tick, .draw = Draw, .backdrop = Backdrop};
