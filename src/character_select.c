/* See character_select.h. The screen without the game: tests run it alone. */
#include "character_select.h"

#include "ball_art.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { LEAVE_MS = 650, HOP_MS = 420, COLORS = KDC_COLOR_CUSTOM + 1 };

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
    /* A color of the other's own may have become this one's. */
    const int other = !seat;
    if (Taken(seat, color[seat])) Recolor(ready[other] ? seat : other, 1);
}

static void Ready(int seat, bool is)
{
    if (ready[seat] == is) return;
    ready[seat] = is;
    hop_at[seat] = ready_at = now;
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

static void PaintScene(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    (void)context;
    KdcCanvasRect(c, b.x, b.y, b.w, b.h * 0.62f + 1, 0, 0xff3a2a72u, 0xff8a4a9cu);
    KdcCanvasRect(c, b.x, b.y + b.h * 0.62f, b.w, b.h * 0.38f, 0, 0xff8a4a9cu, 0xffe9809cu);
    /* Soft hills and a few stars, always in the same places. */
    KdcCanvasEllipse(c, b.x + b.w * 0.16f, b.y + b.h * 1.12f, b.w * 0.42f, b.h * 0.34f, 0, 0xff6b3f8cu, 0xff4d2f75u);
    KdcCanvasEllipse(c, b.x + b.w * 0.86f, b.y + b.h * 1.16f, b.w * 0.46f, b.h * 0.42f, 0, 0xff5a3782u, 0xff42296bu);
    unsigned seed = 7;
    for (int i = 0; i < 46; ++i) {
        seed = seed * 1103515245u + 12345u;
        const float x = b.x + b.w * (float)(seed >> 16 & 1023) / 1023;
        seed = seed * 1103515245u + 12345u;
        const float y = b.y + b.h * 0.7f * (float)(seed >> 16 & 1023) / 1023;
        const float r = (float)(2 + (seed >> 8) % 5) * u;
        KdcStarDraw(c, x, y, r, 0xb0ffffffu, 0x90ffe27au);
    }
}

typedef struct {
    int seat, character, color, ready, focus, second, bounce, waits;
    uint32_t body, swatch[COLORS];
    unsigned taken;
    char title[32];
} CardContext;

static const char *const kTraits[KDC_TRAITS] = {"Power", "Curve", "Bounce", "Roll"};
static const uint32_t kTraitColors[KDC_TRAITS] = {0xffff7f7au, 0xffb08cffu, 0xffffd24au, 0xff6fdc9cu};

/* Everything in units from the corner of the card; also where the pointer finds it. */
enum { CARD_W = 408, CARD_H = 560 };
static KdcUiBox In(KdcUiBox card, float u, float x, float y, float w, float h)
{
    return (KdcUiBox){card.x + x * u, card.y + y * u, w * u, h * u};
}
static KdcUiBox ChipBox(KdcUiBox card, float u, int i) { return In(card, u, 68 + 70 * (float)i, 214, 62, 54); }
static KdcUiBox SwatchBox(KdcUiBox card, float u, int i) { return In(card, u, 26 + 36 * (float)i, 456, 32, 32); }
static KdcUiBox ButtonBox(KdcUiBox card, float u) { return In(card, u, 24, 500, CARD_W - 48, 44); }

static void PaintCard(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const CardContext *k = context;
    const uint32_t body = 0xff000000u | k->body;
    const float r = 22 * u, mid = b.x + b.w * 0.5f;
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, r, 0xee2b2450u, 0xf41a1538u);
    KdcCanvasFrame(c, b.x, b.y, b.w, b.h, r, (k->focus || k->ready ? 3 : 1.5f) * u, k->ready ? KDC_UI_GREEN : k->focus ? body : KDC_UI_EDGE);
    KdcUiLabel(c, In(b, u, 20, 14, CARD_W - 40, 26), 19 * u, KDC_UI_CENTER, KDC_UI_INK_SOFT, k->title);
    /* The stage. */
    KdcCanvasEllipse(c, mid, b.y + 122 * u, 92 * u, 82 * u, 0, KdcCanvasMix(body, 0xff2b2450u, 0.55f), KdcCanvasMix(body, 0xff1a1538u, 0.85f));
    KdcCanvasEllipse(c, mid, b.y + 190 * u, 58 * u, 9 * u, 0, 0x70000000u, 0x70000000u);
    const float hop = (float)k->bounce / 32;
    const KdcBall ball = {k->character, k->body, k->ready ? KDC_MOOD_HAPPY : KDC_MOOD_CALM, 0, hop < 0 ? -hop : 0};
    KdcBallDraw(c, mid, b.y + (126 - (hop > 0 ? hop * 26 : 0)) * u, 56 * u, &ball);
    if (!k->ready) {
        const uint32_t arrow = k->focus ? 0xffffffffu : 0x70ffffffu;
        const float y = b.y + 122 * u;
        KdcCanvasTriangle(c, b.x + 38 * u, y, b.x + 56 * u, y - 14 * u, b.x + 56 * u, y + 14 * u, arrow);
        KdcCanvasTriangle(c, b.x + b.w - 38 * u, y, b.x + b.w - 56 * u, y - 14 * u, b.x + b.w - 56 * u, y + 14 * u, arrow);
    }
    for (int i = 0; i < KDC_CHARACTER_COUNT; ++i) {
        const KdcUiBox chip = ChipBox(b, u, i);
        const bool on = i == k->character;
        KdcCanvasRect(c, chip.x, chip.y, chip.w, chip.h, 12 * u, on ? 0x60ffffffu : 0x40000000u, on ? 0x38ffffffu : 0x40000000u);
        if (on) KdcCanvasFrame(c, chip.x, chip.y, chip.w, chip.h, 12 * u, 2 * u, body);
        const KdcPlayerLook look = {OwnColor((unsigned)i, k->second), 0, 0};
        const KdcBall small = {i, on ? k->body : Body(k->seat, &look), KDC_MOOD_CALM, 0, 0};
        KdcBallDraw(c, chip.x + chip.w * 0.5f, chip.y + chip.h * 0.56f, 16 * u, &small);
    }
    KdcUiLabel(c, In(b, u, 20, 274, CARD_W - 40, 36), 32 * u, KDC_UI_CENTER, KDC_UI_INK, KdcCharacterName((unsigned)k->character));
    KdcUiLabel(c, In(b, u, 20, 310, CARD_W - 40, 22), 17 * u, KDC_UI_CENTER, KDC_UI_INK_SOFT, KdcCharacterLine((unsigned)k->character));
    for (int i = 0; i < KDC_TRAITS; ++i) {
        const float y = 340 + 27 * (float)i;
        const int percent = KdcCharacterTrait((unsigned)k->character, (KdcTrait)i);
        const KdcUiBox bar = In(b, u, 104, y + 7, 214, 11);
        /* Kirby stands in the middle; a third more or less is an end. */
        const float t = fmaxf(0.06f, fminf(1, 0.5f + (float)percent / 66));
        KdcUiLabel(c, In(b, u, 26, y, 74, 25), 17 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, kTraits[i]);
        KdcCanvasRect(c, bar.x, bar.y, bar.w, bar.h, bar.h * 0.5f, 0x70000000u, 0x70000000u);
        KdcCanvasRect(c, bar.x, bar.y, bar.w * t, bar.h, bar.h * 0.5f, KdcCanvasMix(kTraitColors[i], 0xffffffffu, 0.25f), kTraitColors[i]);
        KdcCanvasRect(c, bar.x + bar.w * 0.5f - u, bar.y - 3 * u, 2 * u, bar.h + 6 * u, 0, 0xa0ffffffu, 0xa0ffffffu);
        char text[16];
        if (percent) snprintf(text, sizeof(text), "%+d%%", percent);
        else snprintf(text, sizeof(text), "normal");
        KdcUiLabel(c, In(b, u, 324, y, 62, 25), (percent ? 17.0f : 14.0f) * u, KDC_UI_RIGHT,
                   percent > 0 ? KDC_UI_GREEN : percent ? 0xffff9a8au : KDC_UI_INK_DIM, text);
    }
    for (int i = 0; i < COLORS; ++i) {
        const KdcUiBox s = SwatchBox(b, u, i);
        const float x = s.x + s.w * 0.5f, y = s.y + s.h * 0.5f;
        const bool taken = k->taken >> i & 1;
        const uint32_t fill = 0xff000000u | k->swatch[i];
        if (i == k->color) KdcCanvasEllipse(c, x, y, 15.5f * u, 15.5f * u, 0, 0xffffffffu, 0xffffffffu);
        KdcCanvasEllipse(c, x, y, 12.5f * u, 12.5f * u, 0, 0xff1a1538u, 0xff1a1538u);
        KdcCanvasEllipse(c, x, y, 11 * u, 11 * u, 0, taken ? KdcCanvasMix(fill, 0xff1a1538u, 0.75f) : KdcCanvasMix(fill, 0xffffffffu, 0.25f),
                         taken ? KdcCanvasMix(fill, 0xff1a1538u, 0.75f) : fill);
        if (i == KDC_COLOR_ORIGINAL) KdcStarDraw(c, x, y, 6.5f * u, 0xffffffffu, 0xffffffffu); /* its own */
        if (i == KDC_COLOR_CUSTOM) KdcUiLabel(c, s, 13 * u, KDC_UI_CENTER, 0xff1a1538u, "+");
    }
    const KdcUiBox go = ButtonBox(b, u);
    KdcCanvasRect(c, go.x, go.y, go.w, go.h, 14 * u, k->ready ? 0xff59d98eu : k->focus ? 0xffff86adu : 0x40ffffffu,
                  k->ready ? 0xff2fa869u : k->focus ? 0xffe9608fu : 0x28ffffffu);
    KdcUiLabel(c, go, 21 * u, KDC_UI_CENTER, k->focus || k->ready ? 0xffffffffu : KDC_UI_INK_SOFT,
               k->ready ? "Ready!" : k->waits ? "Next" : "Choose");
}

static void Draw(const KdcUi *ui)
{
    const float u = ui->unit;
    const KdcUiBox all = {0, 0, (float)ui->width, (float)ui->height}, safe = ui->safe;
    const int nothing = 0;
    KdcUiAdd(ui, all, PaintScene, &nothing, sizeof(nothing));
    const int seats = Shown(0) + Shown(1);
    const float gap = 34 * u, w = CARD_W * u, h = CARD_H * u;
    const float wide = w * (float)seats + gap * (float)(seats - 1);
    const float top = safe.y + fmaxf(0, (safe.h - 700 * u) * 0.5f);
    KdcUiText(ui, (KdcUiBox){safe.x, top + 18 * u, safe.w, 50 * u}, 38 * u, KDC_UI_CENTER, KDC_UI_INK, "Choose your character");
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
        /* Hops when something was chosen, and breathes otherwise. */
        const float t = hop_at[seat] ? (float)(ui->milliseconds - hop_at[seat]) / HOP_MS : 2;
        k.bounce = t < 1 ? (int)lroundf(32 * sinf(t * 3.14159f)) :
                   k.focus ? -(int)lroundf(4 * (1 + sinf((float)(ui->milliseconds % 2400) / 2400 * 6.28319f))) : 0;
        if (seats == 1) snprintf(k.title, sizeof(k.title), "%s", cast.mode == KDC_CAST_ONLINE ? "You" : "One player");
        else if (seat && cast.mode == KDC_CAST_CPU) snprintf(k.title, sizeof(k.title), "Computer%s%s", cast.cpu ? ", " : "", cast.cpu ? cast.cpu : "");
        else snprintf(k.title, sizeof(k.title), "Player %d", seat + 1);
        KdcUiAdd(ui, card, PaintCard, &k, sizeof(k));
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
