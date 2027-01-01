/* Where the parts of the modern HUD go, and how they look. docs/modern-hud.md. */
#include "ball_art.h"
#include "course_effects.h"
#include "modern_hud.h"
#include "portrait_art.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Layout ----------------------------------------------------------------------------- */

enum { MARGIN = 16, HOLE_W = 176, HOLE_H = 52, CARD_W = 256, CARD_H = 72, METER_W = 344, METER_H = 84,
       MAP_W = 164, MAP_H = 100, MAP_PAD = 8 };
static const float kShare = 0.175f; /* of the picture, at most */

static bool Overlap(KdcUiBox a, KdcUiBox b, float gap)
{
    return a.x < b.x + b.w + gap && b.x < a.x + a.w + gap && a.y < b.y + b.h + gap && b.y < a.y + a.h + gap;
}

static void Place(const KdcHudSnapshot *hud, KdcUiBox area, float u, int map_w, int map_h, KdcHudLayout *out)
{
    memset(out, 0, sizeof(*out));
    out->unit = u;
    const float m = MARGIN * u, right = area.x + area.w - m, bottom = area.y + area.h - m;
    KdcUiBox *b = out->box;
    bool *shown = out->shown;
    shown[KDC_HUD_HOLE] = shown[KDC_HUD_CARD_1] = true;
    b[KDC_HUD_HOLE] = (KdcUiBox){area.x + m, area.y + m, HOLE_W * u, HOLE_H * u};
    b[KDC_HUD_CARD_1] = (KdcUiBox){area.x + m, bottom - CARD_H * u, CARD_W * u, CARD_H * u};
    if (hud->versus) {
        shown[KDC_HUD_CARD_2] = true;
        b[KDC_HUD_CARD_2] = (KdcUiBox){right - CARD_W * u, bottom - CARD_H * u, CARD_W * u, CARD_H * u};
        if (Overlap(b[KDC_HUD_CARD_1], b[KDC_HUD_CARD_2], 0)) b[KDC_HUD_CARD_2].y -= (CARD_H + 8) * u;
    }
    if (map_w > 0 && map_h > 0) {
        /* The course seen as the original camera sees it: twice as wide as it is deep. */
        const float across = (float)(map_w + map_h), room_w = (MAP_W - 2 * MAP_PAD) * u, room_h = (MAP_H - 2 * MAP_PAD) * u;
        const float step = fminf(room_w / across, room_h / (across * 0.5f));
        const float w = across * step + 2 * MAP_PAD * u, h = across * 0.5f * step + 2 * MAP_PAD * u;
        shown[KDC_HUD_MAP] = true;
        b[KDC_HUD_MAP] = (KdcUiBox){right - w, area.y + m, w, h};
    }
    /* The shot meter stands between the cards, or over them where there is no room. */
    shown[KDC_HUD_METER] = true;
    b[KDC_HUD_METER] = (KdcUiBox){area.x + (area.w - METER_W * u) * 0.5f, bottom - METER_H * u, METER_W * u, METER_H * u};
    if (Overlap(b[KDC_HUD_METER], b[KDC_HUD_CARD_1], 4 * u) ||
        (hud->versus && Overlap(b[KDC_HUD_METER], b[KDC_HUD_CARD_2], 4 * u)))
        b[KDC_HUD_METER].y = fminf(b[KDC_HUD_CARD_1].y, hud->versus ? b[KDC_HUD_CARD_2].y : 1e9f) - (METER_H + 8) * u;
}

static bool Fits(const KdcHudLayout *l, KdcUiBox area)
{
    float sum = 0;
    for (int i = 0; i < KDC_HUD_PARTS; ++i) {
        if (!l->shown[i]) continue;
        const KdcUiBox a = l->box[i];
        if (a.x < area.x || a.y < area.y || a.x + a.w > area.x + area.w + 0.5f || a.y + a.h > area.y + area.h + 0.5f) return false;
        sum += a.w * a.h;
        for (int j = 0; j < i; ++j) if (l->shown[j] && Overlap(a, l->box[j], 0)) return false;
    }
    return sum <= kShare * area.w * area.h;
}

void KdcHudArrange(const KdcHudSnapshot *hud, const KdcUi *ui, int percent, int map_w, int map_h, KdcHudLayout *out)
{
    /* In the picture where there are borders, and clear of notches. */
    KdcUiBox area = ui->safe;
    const KdcUiBox p = ui->picture;
    if (p.w > 0 && p.h > 0) {
        const float x0 = fmaxf(area.x, p.x), y0 = fmaxf(area.y, p.y);
        const float x1 = fminf(area.x + area.w, p.x + p.w), y1 = fminf(area.y + area.h, p.y + p.h);
        if (x1 - x0 > 160 && y1 - y0 > 120) area = (KdcUiBox){x0, y0, x1 - x0, y1 - y0};
    }
    float u = ui->unit * (float)percent / 100;
    /* As large as asked for, as long as the course stays in view. */
    for (int tries = 0; tries < 40; ++tries, u *= 0.95f) {
        Place(hud, area, u, map_w, map_h, out);
        if (Fits(out, area)) break;
    }
    out->shown[KDC_HUD_METER] = hud->panel;
    for (int i = 0; i < KDC_HUD_PARTS; ++i) {
        KdcUiBox *b = &out->box[i];
        b->x = roundf(b->x);
        b->y = roundf(b->y);
    }
}

/* ---- Painting --------------------------------------------------------------------------- */

static void Glass(KdcCanvas *c, KdcUiBox b, float u, uint32_t edge, float thick)
{
    const float r = 16 * u;
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, r, 0xc8302850u, 0xd8171230u);
    KdcCanvasRect(c, b.x + r, b.y + 1.5f * u, b.w - 2 * r, 1.2f * u, u, 0x38ffffffu, 0x38ffffffu);
    KdcCanvasFrame(c, b.x, b.y, b.w, b.h, r, fmaxf(1, thick * u), edge);
}

typedef struct { float u, fade; int course, hole, shot, versus, recording; char who[32]; uint32_t color; } HoleContext;

static void PaintHole(KdcCanvas *c, KdcUiBox b, float unit, const void *context)
{
    (void)unit;
    const HoleContext *h = context;
    const float u = h->u;
    char text[48];
    c->fade = h->fade;
    Glass(c, b, u, KDC_UI_EDGE, 1.4f);
    /* The number of the hole on a flag's cloth. */
    const float x = b.x + 12 * u, y = b.y + 9 * u;
    KdcCanvasRect(c, x, y, 34 * u, 34 * u, 10 * u, 0xffff8fb4u, 0xffe5588au);
    snprintf(text, sizeof(text), "%d", h->hole);
    KdcUiLabel(c, (KdcUiBox){x, y, 34 * u, 34 * u}, 25 * u, KDC_UI_CENTER, 0xffffffffu, text);
    snprintf(text, sizeof(text), "Course %d", h->course);
    KdcUiLabel(c, (KdcUiBox){x + 44 * u, b.y + 7 * u, b.w - 66 * u, 17 * u}, 14 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, text);
    snprintf(text, sizeof(text), "Shot %d", h->shot);
    KdcUiLabel(c, (KdcUiBox){x + 44 * u, b.y + 23 * u, b.w - 66 * u, 23 * u}, 21 * u, KDC_UI_LEFT, KDC_UI_INK, text);
    if (h->recording) KdcCanvasRect(c, b.x + b.w - 20 * u, b.y + 11 * u, 9 * u, 9 * u, 4.5f * u, 0xffff5a5au, 0xffe03030u);
    c->fade = 0;
}

typedef struct {
    float u, fade;
    KdcHudPlayer of;
    int versus, character, stake;      /* stake: the shot being aimed costs a tomato */
    int portrait, pale, seat;
    const uint8_t *rom;
    size_t rom_size;
    uint32_t color;
    char name[32];
} CardContext;

/* What the original status bar would show, and more of his moods. */
static int Portrait(const KdcHudSnapshot *hud, const KdcHudPlayer *of)
{
    if (of->won) return KDC_PORTRAIT_GLAD;
    if (of->hurt) return KDC_PORTRAIT_SHOCKED;
    if (of->ability) return (int)of->ability;
    if (of->rolling) return KDC_PORTRAIT_ROLLS;
    if (of->energy <= 1) return KDC_PORTRAIT_WORRIED;
    return hud->panel && of->turn ? KDC_PORTRAIT_AIMS : KDC_PORTRAIT_SMILES;
}

static void PaintCard(KdcCanvas *c, KdcUiBox b, float unit, const void *context)
{
    (void)unit;
    const CardContext *p = context;
    const float u = p->u, r = 28 * u, cx = b.x + 40 * u, cy = b.y + b.h * 0.5f;
    const uint32_t color = 0xff000000u | p->color;
    const bool lit = p->of.turn || !p->versus;
    char text[32];
    c->fade = p->fade;
    Glass(c, b, u, lit && p->versus ? color : KDC_UI_EDGE, lit && p->versus ? 2.6f : 1.4f);
    const KdcImage *portrait = KdcPortrait(p->rom, p->rom_size, p->portrait, p->color, p->pale, p->seat);
    if (portrait) {
        /* The original picture in a frame of its own. */
        const float half = 32 * u, edge = 3 * u, side = 2 * (half - edge);
        KdcCanvasRect(c, cx - half, cy - half, 2 * half, 2 * half, 13 * u, KdcCanvasMix(color, 0xffffffffu, 0.35f),
                      KdcCanvasMix(color, 0xff171230u, 0.25f));
        KdcCanvasImage(c, portrait, cx - half + edge, cy - half + edge, side / (float)portrait->width,
                       side / (float)portrait->height, 1);
    } else {
        KdcCanvasEllipse(c, cx, cy, r, r, 0, KdcCanvasMix(color, 0xff171230u, 0.45f), KdcCanvasMix(color, 0xff171230u, 0.75f));
        const KdcBall ball = {p->character, p->color, p->of.won ? KDC_MOOD_HAPPY : p->of.hurt ? KDC_MOOD_HURT : KDC_MOOD_CALM, 0, 0};
        KdcBallDraw(c, cx, cy + 1.5f * u, r * 0.76f, &ball);
        if (p->of.ability) KdcAbilityDraw(c, cx + 20 * u, cy + 19 * u, 13 * u, p->of.ability, p->of.ability_spent);
    }

    if (p->of.seconds >= 0) {
        /* The UFO's time runs out where the original shows it: in the box of the ability. */
        const float half = 29 * u;
        snprintf(text, sizeof(text), "%d", p->of.seconds);
        KdcCanvasRect(c, cx - half, cy - half, 2 * half, 2 * half, 10 * u, 0x8c171230u, 0x8c171230u);
        KdcUiLabel(c, (KdcUiBox){cx - half, cy - 22 * u, 2 * half, 44 * u}, 42 * u, KDC_UI_CENTER,
                   p->of.seconds > 3 ? KDC_UI_YELLOW : 0xffff6a76u, text);
    }

    const float x = b.x + 80 * u, right = b.x + b.w - 14 * u;
    const float count = 62 * u;
    KdcUiLabel(c, (KdcUiBox){x, b.y + 11 * u, right - x - count, 24 * u}, 19 * u, KDC_UI_LEFT,
               lit ? KDC_UI_INK : KDC_UI_INK_SOFT, p->name);
    snprintf(text, sizeof(text), "%d", p->versus ? p->of.stars : p->of.lives);
    const float wide = KdcUiLabel(c, (KdcUiBox){right - count, b.y + 11 * u, count, 24 * u}, 20 * u, KDC_UI_RIGHT,
                                  KDC_UI_INK, text);
    const float ix = right - wide - 13 * u, iy = b.y + 23 * u;
    if (p->versus) KdcStarDraw(c, ix, iy + u, 10 * u, 0xffffe27au, 0xffffb02eu);
    else {
        const KdcBall life = {p->character, p->color, KDC_MOOD_CALM, 0, 0};
        KdcBallDraw(c, ix, iy, 9.5f * u, &life);
    }
    /* Energy, as the game counts it: a tomato each. */
    const float all = p->versus ? 118 * u : 98 * u, w = all / (float)p->of.energy_max, y = b.y + 45 * u;
    for (int i = 0; i < p->of.energy_max; ++i) {
        const float px = x + ((float)i + 0.5f) * w, size = fminf(12.5f * u, w * 0.54f);
        const bool full = i < p->of.energy, stake = p->stake && i == p->of.energy - 1;
        if (!full || stake) KdcTomatoDraw(c, px, y + 5 * u, size, true);
        if (!full) continue;
        if (stake) c->fade = 1 - (1 - p->fade) * 0.55f;     /* the shot will cost it */
        KdcTomatoDraw(c, px, y + 5 * u, size, false);
        c->fade = p->fade;
    }
    if (p->versus && p->of.hole_stars) { /* won on this hole so far */
        snprintf(text, sizeof(text), "+%d", p->of.hole_stars);
        KdcUiLabel(c, (KdcUiBox){right - 44 * u, y - 5 * u, 44 * u, 21 * u}, 17 * u, KDC_UI_RIGHT, KDC_UI_YELLOW, text);
    } else if (p->of.ability && !p->versus) {
        KdcUiLabel(c, (KdcUiBox){x + all + 6 * u, y - 5 * u, right - x - all - 6 * u, 21 * u}, 14 * u, KDC_UI_RIGHT,
                   p->of.ability_spent ? KDC_UI_INK_DIM : KdcCanvasMix(KdcAbilityColor(p->of.ability), 0xffffffffu, 0.35f),
                   KdcAbilityName(p->of.ability));
    }
    c->fade = 0;
}

typedef struct { float u, fade, power, power_max, side, ahead, chosen, last; int power_on, numbers; uint32_t color; } MeterContext;

static uint32_t Heat(float t)
{
    return t < 0.5f ? KdcCanvasMix(0xff59d98eu, 0xffffd24au, t * 2) : KdcCanvasMix(0xffffd24au, 0xffff4a5cu, t * 2 - 1);
}

/* The bar inside a box: where the test looks for the edge of the filling. */
static KdcUiBox BarOf(KdcUiBox b, float u) { return (KdcUiBox){b.x + 92 * u, b.y + 40 * u, b.w - 110 * u, 20 * u}; }

static void PaintMeter(KdcCanvas *c, KdcUiBox b, float unit, const void *context)
{
    (void)unit;
    const MeterContext *m = context;
    const float u = m->u, r = 30 * u, cx = b.x + 46 * u, cy = b.y + b.h * 0.5f;
    c->fade = m->fade;
    Glass(c, b, u, KDC_UI_EDGE, 1.4f);
    /* Where the ball is hit. */
    KdcCanvasEllipse(c, cx, cy, r + 3 * u, r + 3 * u, 0, 0x90000000u, 0x90000000u);
    KdcCanvasEllipse(c, cx, cy, r, r, 0, KdcCanvasMix(0xff000000u | m->color, 0xffffffffu, 0.35f),
                     KdcCanvasMix(0xff000000u | m->color, 0xff1c1030u, 0.25f));
    KdcCanvasLine(c, cx - r * 0.86f, cy, cx + r * 0.86f, cy, 1.6f * u, 0x60ffffffu);
    KdcCanvasLine(c, cx, cy - r * 0.86f, cx, cy + r * 0.86f, 1.6f * u, 0x60ffffffu);
    const float reach = r * 0.7f, px = cx + m->side * reach, py = cy - m->ahead * reach, qy = cy - m->chosen * reach;
    KdcCanvasTriangle(c, cx + r + 1.5f * u, qy, cx + r + 9 * u, qy - 4.5f * u, cx + r + 9 * u, qy + 4.5f * u, KDC_UI_YELLOW);
    KdcCanvasEllipse(c, px, py, 7.5f * u, 7.5f * u, 0, 0xff241637u, 0xff241637u);
    KdcCanvasEllipse(c, px, py, 5.2f * u, 5.2f * u, 0, 0xffffffffu, 0xffffe27au);

    const KdcUiBox bar = BarOf(b, u);
    const float limit = m->power_max / 63, t = m->power_on ? fminf(1, m->power / 63) : 0;
    KdcUiLabel(c, (KdcUiBox){bar.x, b.y + 12 * u, bar.w * 0.6f, 24 * u}, 18 * u, KDC_UI_LEFT,
               m->power_on ? KDC_UI_INK : KDC_UI_INK_SOFT, m->power_on ? "Power" : "Spin");
    if (m->power_on && m->numbers) {
        char text[16];
        const bool full = m->power >= m->power_max - 0.01f;
        if (full) snprintf(text, sizeof(text), "MAX");
        else snprintf(text, sizeof(text), "%d%%", (int)lroundf(100 * m->power / m->power_max));
        KdcUiLabel(c, (KdcUiBox){bar.x + bar.w * 0.5f, b.y + 10 * u, bar.w * 0.5f, 28 * u}, 24 * u, KDC_UI_RIGHT,
                   full ? KDC_UI_YELLOW : KDC_UI_INK, text);
    }
    KdcCanvasRect(c, bar.x - 2 * u, bar.y - 2 * u, bar.w + 4 * u, bar.h + 4 * u, 12 * u, 0xa0000000u, 0x80000000u);
    if (limit < 0.99f) /* a handicap's end of the bar */
        KdcCanvasRect(c, bar.x + bar.w * limit, bar.y, bar.w * (1 - limit), bar.h, 4 * u, 0x38ff6464u, 0x38ff6464u);
    if (t > 0) {
        /* A white edge at exactly the value, between pixels too. */
        const float end = bar.x + bar.w * t;
        KdcCanvasRect(c, bar.x, bar.y, fmaxf(bar.w * t, 2 * u), bar.h, fminf(10 * u, bar.w * t * 0.5f),
                      KdcCanvasMix(Heat(t), 0xffffffffu, 0.25f), Heat(t));
        KdcCanvasRect(c, end - 2 * u, bar.y - 4 * u, 4 * u, bar.h + 8 * u, 2 * u, 0xffffffffu, 0xffffffffu);
    }
    for (int i = 1; i < 4; ++i)
        KdcCanvasRect(c, bar.x + bar.w * (float)i / 4 - 0.75f * u, bar.y + bar.h * 0.55f, 1.5f * u, bar.h * 0.45f, 0,
                      0x70ffffffu, 0x70ffffffu);
    if (m->last >= 0) { /* the last shot's power, to find it again */
        const float x = bar.x + bar.w * m->last;
        KdcCanvasTriangle(c, x, bar.y + bar.h + 2 * u, x - 5.5f * u, bar.y + bar.h + 11 * u, x + 5.5f * u,
                          bar.y + bar.h + 11 * u, KDC_UI_BLUE);
    }
    c->fade = 0;
}

/* ---- The map ---------------------------------------------------------------------------- */

static KdcImage map_image;
static uint64_t map_seen;
static int map_seen_w, map_seen_h;

static uint32_t Ground(int material, float height)
{
    static const uint32_t kinds[] = {0xff8fcf7au, 0xffe8cf8au, 0xffc4ecffu, 0xff4f9df0u, 0xffe8605au, 0xffffa14au, 0xffffffffu};
    const uint32_t base = kinds[material >= 0 && material < 7 ? material : 0];
    return height < 0.5f ? KdcCanvasMix(base, 0xff1f2747u, 0.5f - height) : KdcCanvasMix(base, 0xffffffffu, (height - 0.5f) * 0.5f);
}

/* Painted once per course and size; the balls go over it. */
static void MakeMap(const KdcHudStyle *s, int w, int h)
{
    if (map_image.levels[0] && map_seen == s->map_revision && map_seen_w == w && map_seen_h == h) return;
    KdcImageFree(&map_image);
    uint32_t *pixels = w > 0 && h > 0 ? calloc((size_t)w * (size_t)h, sizeof(*pixels)) : NULL;
    if (!pixels) return;
    const float across = (float)(s->map_w + s->map_h);
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px) {
            unsigned a = 0, r = 0, g = 0, b = 0;
            for (int k = 0; k < 9; ++k) {
                /* Right is x + y, down is x - y. */
                const float right = ((float)px + ((float)(k % 3) + 0.5f) / 3) / (float)w * across;
                const float down = ((float)py + ((float)(k / 3) + 0.5f) / 3) / (float)h * across - (float)s->map_h;
                const float x = (right + down) * 0.5f, y = (right - down) * 0.5f;
                if (x < 0 || y < 0 || x >= (float)s->map_w || y >= (float)s->map_h) continue;
                const int i = (int)y * s->map_w + (int)x;
                if (s->map_material[i] == 0xff) continue;
                uint32_t color = Ground(s->map_material[i], s->map_height[i]);
                /* A step down towards the viewer is a wall. */
                const float fx = x - floorf(x), fy = y - floorf(y);
                const bool last_x = (int)x + 1 >= s->map_w || s->map_material[i + 1] == 0xff;
                const bool first_y = (int)y == 0 || s->map_material[i - s->map_w] == 0xff;
                const float below = fx > 0.72f ? (last_x ? -1 : s->map_height[i + 1]) :
                                    fy < 0.28f ? (first_y ? -1 : s->map_height[i - s->map_w]) : 2;
                if (below < s->map_height[i] - 0.09f) color = KdcCanvasMix(color, 0xff2a2140u, 0.55f);
                else if (((int)x + (int)y) & 1) color = KdcCanvasMix(color, 0xff2a2140u, 0.1f);
                ++a;
                r += color >> 16 & 255;
                g += color >> 8 & 255;
                b += color & 255;
            }
            if (a) pixels[py * w + px] = (a * 255 / 9) << 24 | (r / 9) << 16 | (g / 9) << 8 | b / 9;
        }
    if (!KdcImageInit(&map_image, pixels, w, h)) return;
    map_seen = s->map_revision;
    map_seen_w = w;
    map_seen_h = h;
}

typedef struct {
    float u, fade;
    int map_w, map_h, foes, versus, turn, open_cup, players;
    uint64_t revision;
    float cup[2], ball[2][2];
    uint32_t color[2];
    int16_t foe[KDC_HUD_FOES][3];
} MapContext;

static void PaintMap(KdcCanvas *c, KdcUiBox b, float unit, const void *context)
{
    (void)unit;
    const MapContext *m = context;
    const float u = m->u, pad = MAP_PAD * u;
    c->fade = m->fade;
    Glass(c, b, u, KDC_UI_EDGE, 1.4f);
    if (map_image.levels[0]) KdcCanvasImage(c, &map_image, b.x + pad, b.y + pad, 1, 1, 1);
    const float step = (b.w - 2 * pad) / (float)(m->map_w + m->map_h);
#define MAP_X(cx, cy) (b.x + pad + ((cx) + (cy)) * step)
#define MAP_Y(cx, cy) (b.y + pad + ((cx) - (cy) + (float)m->map_h) * step * 0.5f)
    for (int i = 0; i < m->foes; ++i) {
        const float x = (float)m->foe[i][0] / 16, y = (float)m->foe[i][1] / 16;
        const float sx = MAP_X(x, y), sy = MAP_Y(x, y);
        if (m->foe[i][2]) KdcStarDraw(c, sx, sy, 5 * u, 0xffffe27au, 0xffffb02eu);
        else {
            KdcCanvasEllipse(c, sx, sy, 4.4f * u, 4.4f * u, 0, 0xff241637u, 0xff241637u);
            KdcCanvasEllipse(c, sx, sy, 3 * u, 3 * u, 0, 0xffffa14au, 0xfff0703au);
        }
    }
    if (m->open_cup) {
        const float sx = MAP_X(m->cup[0], m->cup[1]), sy = MAP_Y(m->cup[0], m->cup[1]);
        KdcCanvasEllipse(c, sx, sy, 5 * u, 3 * u, 0, 0xff241637u, 0xff241637u);
        KdcCanvasLine(c, sx, sy, sx, sy - 15 * u, 1.8f * u, 0xffffffffu);
        KdcCanvasTriangle(c, sx, sy - 16 * u, sx + 10 * u, sy - 12 * u, sx, sy - 8 * u, 0xffff5f86u);
    }
    for (int k = 0; k < m->players; ++k) { /* the one on turn last, over the other */
        const int p = m->players == 2 ? (k ? m->turn : !m->turn) : 0;
        const float sx = MAP_X(m->ball[p][0], m->ball[p][1]), sy = MAP_Y(m->ball[p][0], m->ball[p][1]);
        if (m->ball[p][0] < -1 || m->ball[p][1] < -1) continue;
        const float r = p == m->turn ? 5.6f * u : 4.6f * u;
        KdcCanvasEllipse(c, sx, sy, r, r, 0, 0xffffffffu, 0xffffffffu);
        KdcCanvasEllipse(c, sx, sy, r - 1.6f * u, r - 1.6f * u, 0, 0xff000000u | m->color[p], 0xff000000u | m->color[p]);
    }
#undef MAP_X
#undef MAP_Y
    c->fade = 0;
}

void KdcHudPaint(const KdcUi *ui, const KdcHudSnapshot *hud, const KdcHudStyle *style)
{
    if (!hud->active) return;
    KdcHudLayout l;
    KdcHudArrange(hud, ui, style->scale, style->map_w, style->map_h, &l);
    /* In steps, so that a still picture is not painted again. */
    const float fade = 1 - roundf(hud->opacity * 30) / 30;
    if (l.shown[KDC_HUD_MAP]) {
        const KdcUiBox b = l.box[KDC_HUD_MAP];
        MakeMap(style, (int)lroundf(b.w - 2 * MAP_PAD * l.unit), (int)lroundf(b.h - 2 * MAP_PAD * l.unit));
        MapContext m;
        memset(&m, 0, sizeof(m));
        m.u = l.unit;
        m.fade = fade;
        m.map_w = style->map_w;
        m.map_h = style->map_h;
        m.revision = style->map_revision;
        m.foes = hud->foes;
        m.versus = hud->versus;
        m.turn = hud->turn;
        m.players = hud->versus ? 2 : 1;
        m.open_cup = hud->open_cup;
        m.cup[0] = hud->cup_x;
        m.cup[1] = hud->cup_y;
        for (int p = 0; p < m.players; ++p) {
            m.color[p] = style->color[p];
            m.ball[p][0] = hud->player[p].present ? roundf(hud->player[p].x * 32) / 32 : -9;
            m.ball[p][1] = hud->player[p].present ? roundf(hud->player[p].y * 32) / 32 : -9;
        }
        for (int i = 0; i < hud->foes; ++i) {
            m.foe[i][0] = (int16_t)(hud->foe[i].x * 16);
            m.foe[i][1] = (int16_t)(hud->foe[i].y * 16);
            m.foe[i][2] = hud->foe[i].star;
        }
        KdcUiAdd(ui, b, PaintMap, &m, sizeof(m));
    }
    HoleContext h;
    memset(&h, 0, sizeof(h));
    h.u = l.unit;
    h.fade = fade;
    h.course = hud->course;
    h.hole = hud->hole;
    h.shot = hud->shot;
    h.recording = style->recording;
    KdcUiAdd(ui, l.box[KDC_HUD_HOLE], PaintHole, &h, sizeof(h));
    for (int p = 0; p < (hud->versus ? 2 : 1); ++p) {
        CardContext card;
        memset(&card, 0, sizeof(card));
        card.u = l.unit;
        card.fade = fade;
        memcpy(&card.of, &hud->player[p], sizeof(card.of));
        card.of.x = card.of.y = 0; /* not on the card */
        card.of.rolling = card.of.present = false;
        card.versus = hud->versus;
        card.stake = hud->panel && hud->player[p].turn;
        card.character = style->character[p];
        card.color = style->color[p];
        card.rom = style->rom;
        card.rom_size = style->rom_size;
        card.portrait = Portrait(hud, &hud->player[p]);
        card.pale = hud->player[p].ability && hud->player[p].ability_spent && !hud->player[p].rolling &&
                    card.portrait == (int)hud->player[p].ability;
        card.seat = p;
        snprintf(card.name, sizeof(card.name), "%s", style->name[p]);
        KdcUiAdd(ui, l.box[KDC_HUD_CARD_1 + p], PaintCard, &card, sizeof(card));
    }
    if (l.shown[KDC_HUD_METER]) {
        MeterContext m;
        memset(&m, 0, sizeof(m));
        m.u = l.unit;
        m.fade = fade;
        m.power = hud->power;
        m.power_max = hud->power_max;
        m.side = hud->spin_side;
        m.ahead = hud->spin_ahead;
        m.chosen = hud->spin_chosen;
        m.last = style->last_power[hud->turn];
        m.power_on = hud->power_on;
        m.numbers = style->numbers;
        m.color = style->color[hud->turn];
        KdcUiAdd(ui, l.box[KDC_HUD_METER], PaintMeter, &m, sizeof(m));
    }
}
