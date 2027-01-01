/* The solids of a scene on the window. See stage_scene.h and docs/stage-actors.md. */
#include "stage_scene.h"

#include "ball_figure.h"
#include "stage_picture.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265f
#define LEAN 0.14f                  /* how far the viewer looks down on an actor, in radians: his face is the scene */
#define FLOOR_LEAN 0.56f            /* and on the floor, which the game shows steeper */
enum { PICTURE_WIDTH = 256, PICTURE_HEIGHT = 224 };
/* The inside of the frame that an introduction plays in: native pixels. */
#define FRAME_LEFT 24.0f
#define FRAME_RIGHT 232.0f
#define FRAME_TOP 23.0f
#define FRAME_BOTTOM 159.0f

typedef struct {
    KdcStageItem item;
    float x, y, unit, light;        /* pixels of the window; of a native pixel; of the scene */
    int character;
    const uint8_t *face;
    float hole_x, hole_y;           /* pixels of the window */
} ItemContext;

/* ---- Tools --------------------------------------------------------------------------- */

static float Clamp(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float Smooth(float from, float to, float at) { const float t = Clamp((at - from) / (to - from)); return t * t * (3 - 2 * t); }
/* Fast away and slow at the end, as if the air held it. */
static float Out(float t) { t = Clamp(t); return 1 - (1 - t) * (1 - t) * (1 - t); }

static uint32_t Lit(uint32_t color, float light)
{
    const uint32_t r = (uint32_t)((float)(color >> 16 & 255) * light), g = (uint32_t)((float)(color >> 8 & 255) * light);
    return (color & 0xff000000u) | r << 16 | g << 8 | (uint32_t)((float)(color & 255) * light);
}
static uint32_t Seen(uint32_t rgb, float alpha, float light) { return Lit((rgb & 0xffffff) | (uint32_t)(255 * Clamp(alpha)) << 24, light); }
static uint32_t Blend(uint32_t a, uint32_t b, float t) { return KdcCanvasMix(a | 0xff000000u, b | 0xff000000u, t) & 0xffffff; }

/* The palette cycles through dark shades; something that flies and glitters has none. */
static uint32_t Bright(uint32_t color, float least)
{
    const float r = (float)(color >> 16 & 255), g = (float)(color >> 8 & 255), b = (float)(color & 255), most = fmaxf(r, fmaxf(g, b));
    if (most >= least || most < 1) return color;
    const float k = least / most;
    return (uint32_t)(r * k) << 16 | (uint32_t)(g * k) << 8 | (uint32_t)(b * k);
}

static KdcBallPart PartOf(KdcShape shape, float x, float y, float z, float wide, float deep, float tall, uint32_t lit, uint32_t shade, uint32_t dark)
{
    return (KdcBallPart){.shape = shape, .kind = KDC_PROP_SOLID, .axes = {wide, 0, 0, 0, deep, 0, 0, 0, tall}, .place = {x, y, z},
                         .colors = {lit, shade, dark}, .opacity = 1, .gloss = 0.8f, .ramp = true, .round = shape == KDC_SHAPE_SPHERE};
}

/* Axes that lie on the floor: x to the right, y away from the viewer, z up. */
static void FloorAxes(float turn, float out[9])
{
    const float c = cosf(turn), s = sinf(turn), up = cosf(FLOOR_LEAN), in = sinf(FLOOR_LEAN);
    const float body[9] = {c, -s, 0, s * in, c * in, up, -s * up, -c * up, in};
    memcpy(out, body, sizeof(body));
}
/* A star's: x to its right, y out of its face, z to its point. */
static void StarAxes(float turn, float rock, float out[9])
{
    const float co = cosf(turn), si = sinf(turn), cr = cosf(rock), sr = sinf(rock);
    const float body[9] = {-co * cr, si, co * sr, sr, 0, cr, si * cr, co, -si * sr};
    memcpy(out, body, sizeof(body));
}

static void Star(KdcCanvas *c, float x, float y, float size, float turn, float rock, uint32_t light, uint32_t shade, float glow, float lit)
{
    if (size < 0.6f) return;
    KdcBallPart star = PartOf(KDC_SHAPE_STAR, 0, 0, 0, 1, 1, 1, light, Blend(light, shade, 0.5f), shade);
    star.glow = glow;
    star.gloss = 1;
    KdcPartsFigure f = {.parts = &star, .count = 1, .span = 1.15f, .light = lit};
    StarAxes(turn, rock, f.body);
    KdcPartsDraw(c, x, y, size, &f);
}

/* Four points that flash. */
static void Glint(KdcCanvas *c, float x, float y, float size, float turn, uint32_t rim, float alpha, float light)
{
    for (unsigned layer = 0; layer < 2; ++layer) {
        const float reach = size * (layer ? 0.66f : 1), waist = size * (layer ? 0.15f : 0.26f);
        const uint32_t color = Seen(layer ? 0xffffff : rim, alpha, light);
        for (unsigned i = 0; i < 4; ++i) {
            const float a = turn + (float)i * PI / 2, co = cosf(a), si = sinf(a);
            KdcCanvasTriangle(c, x + reach * si, y - reach * co, x + waist * co, y + waist * si, x - waist * co, y - waist * si, color);
        }
        KdcCanvasEllipse(c, x, y, waist, waist, 0, color, color);
    }
}

static void Smoke(KdcCanvas *c, float x, float y, float size, float alpha, float light)
{
    const uint32_t top = Seen(0xffffff, alpha, light), low = Seen(0xcfc6e0, alpha, light);
    KdcCanvasEllipse(c, x, y, size, size, 0, top, low);
}

/* ---- Kirby --------------------------------------------------------------------------- */

static void PaintKirby(KdcCanvas *c, const ItemContext *k)
{
    const KdcStageItem *it = &k->item;
    KdcBallPart parts[KDC_BALL_PARTS];
    unsigned count;
    const bool own = it->form == KDC_FORM_PLAIN;
    if (own) count = KdcActorParts(&it->body.rig, it->row, (unsigned)k->character, (KdcActorEyes)it->eyes, it->frames, parts);
    else {
        const KdcBallMotion ball = {.valid = true, .legs = 1, .size = 1, .frames = it->frames, .form_frames = it->frames, .form = (KdcBallForm)it->form,
                                    .left = (KdcBallForm)it->form, .left_time = 1000, .time = it->frames, .spin = it->spin};
        count = KdcBallParts(&ball, it->row, (unsigned)k->character, it->player, parts);
    }
    if (it->rock > 0.02f)
        for (unsigned i = 0; i < count; ++i) parts[i].glow += 0.75f * it->rock;
    /* Turned, then pressed along the screen's own upright: he keeps his size. */
    const float *q = it->body.turn, x = q[0], y = q[1], z = q[2], w = q[3];
    const float turn[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w),
                           2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                           2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)};
    const float tall = expf(it->body.stretch), wide = 1 / sqrtf(tall), cp = cosf(LEAN), sp = sinf(LEAN);
    KdcPartsFigure f = {.parts = parts, .count = count, .face = k->face, .span = own ? 2.5f : 3.1f, .light = k->light};
    if (it->hole_r > 0) {
        const float radius = it->size * k->unit, across = k->unit * it->hole_r * 1.04f / radius;
        f.hole.x = (k->hole_x - k->x) / radius;
        f.hole.y = (k->hole_y - k->y) / radius;
        f.hole.rx = across;
        f.hole.ry = across * sinf(FLOOR_LEAN);
    }
    for (unsigned i = 0; i < 3; ++i) {
        const float right = turn[i] * wide, up = turn[3 + i] * tall, near = turn[6 + i] * wide;
        f.body[i] = right;
        f.body[3 + i] = cp * up - sp * near;
        f.body[6 + i] = sp * up + cp * near;
    }
    KdcPartsDraw(c, k->x, k->y, it->size * k->unit, &f);
}

/* A saucer that nobody is in. */
static void PaintSaucer(KdcCanvas *c, const ItemContext *k)
{
    const KdcStageItem *it = &k->item;
    KdcBallPart parts[KDC_BALL_PARTS];
    const KdcBallMotion ball = {.valid = true, .legs = 1, .size = 1, .frames = it->frames, .form_frames = it->frames, .form = KDC_FORM_UFO,
                                .left = KDC_FORM_UFO, .left_time = 1000, .time = it->frames, .spin = it->spin};
    const unsigned all = KdcBallParts(&ball, it->row, 0, 0, parts);
    unsigned count = 0;
    for (unsigned i = 0; i < all; ++i) if (!parts[i].role) parts[count++] = parts[i];
    parts[count++] = PartOf(KDC_SHAPE_SPHERE, 0, 0, 0.02f, 0.80f, 0.80f, 0.34f, 0x40485c, 0x2c3244, 0x1a1e2c);
    const float cr = cosf(it->rock), sr = sinf(it->rock), cp = cosf(0.34f), sp = sinf(0.34f);
    KdcPartsFigure f = {.parts = parts, .count = count, .span = 3.1f, .light = k->light, .body = {-cr, 0, sr, sr * cp, -sp, cr * cp, sr * sp, cp, cr * sp}};
    KdcPartsDraw(c, k->x, k->y, it->size * k->unit, &f);
}

/* ---- The cup ------------------------------------------------------------------------- */

static void PaintHole(KdcCanvas *c, const ItemContext *k)
{
    const float r = k->item.size * k->item.open * k->unit, in = sinf(FLOOR_LEAN);
    if (r < 1) return;
    KdcCanvasEllipse(c, k->x, k->y, r * 1.12f, r * 1.12f * in, 0, Seen(0x05030c, 1, 1), Seen(0x171026, 1, k->light));
    /* The far wall catches a little light. */
    KdcCanvasEllipse(c, k->x, k->y - r * 0.10f, r * 0.94f, r * 0.80f * in, 0, Seen(0x2a2148, 1, k->light), Seen(0x07040f, 1, k->light));
    KdcCanvasEllipse(c, k->x, k->y + r * 0.10f, r * 0.94f, r * 0.82f * in, 0, Seen(0x0a0616, 1, k->light), Seen(0x07040f, 1, k->light));
}

static void PaintCup(KdcCanvas *c, const ItemContext *k)
{
    const KdcStageItem *it = &k->item;
    if (it->open < 0.05f) return;
    uint32_t vivid = it->vivid;
    KdcBallPart parts[2] = {PartOf(KDC_SHAPE_CUP_RING, 0, 0, 0, 1, 1, 1, vivid, 0xffffff, 0xffffff),
                            PartOf(KDC_SHAPE_CUP_LIP, 0, 0, 0.05f, 1, 1, 1, vivid, 0xffffff, 0xffffff)};
    if (it->rainbow) {
        /* As on a course when somebody has holed out. */
        static const uint32_t kRainbow[4] = {0xff1468, 0xffcc28, 0x28e040, 0x6838d8};
        parts[0].shape = KDC_SHAPE_CUP_RAINBOW;
        memcpy(parts[0].colors, kRainbow, sizeof(kRainbow));
    }
    for (unsigned i = 0; i < 2; ++i) { parts[i].ramp = false; parts[i].gloss = 1; }
    parts[0].glow = 0.05f;
    KdcPartsFigure f = {.parts = parts, .count = 2, .span = 2.1f, .light = k->light};
    FloorAxes(it->turn, f.body);
    KdcPartsDraw(c, k->x, k->y, it->size * it->open * k->unit, &f);
}

/* The last foe swells, bursts, and a whirl of stars opens the cup. */
static void PaintBorn(KdcCanvas *c, const ItemContext *k)
{
    const KdcStageItem *it = &k->item;
    const float t = it->turn * 2, u = k->unit, y = k->y - 7 * u;
    if (t < 16) {
        const float swell = 1 + 0.50f * Smooth(3, 15, t) + 0.10f * sinf(t * 1.9f) * Smooth(2, 12, t), tall = 1 - 0.30f * expf(-t * 0.35f) * cosf(t * 0.9f);
        KdcBallPart ball = PartOf(KDC_SHAPE_SPHERE, 0, 0, 0, swell / sqrtf(tall), swell / sqrtf(tall), swell * tall, 0xffec58, 0xfcc430, 0xe8861c);
        ball.glow = 0.05f + 0.5f * Smooth(6, 16, t);
        for (unsigned i = 0; i < 10 && t > 5; ++i) {
            const float a = (float)i * PI / 5 + t * 0.05f, reach = (11 + 11 * Smooth(5, 15, t) * (i & 1 ? 0.75f : 1)) * u, w = 0.10f;
            KdcCanvasTriangle(c, k->x + reach * cosf(a), y + reach * sinf(a), k->x + 7 * u * cosf(a - w * 2), y + 7 * u * sinf(a - w * 2),
                              k->x + 7 * u * cosf(a + w * 2), y + 7 * u * sinf(a + w * 2), Seen(0xfff6b0, 0.85f, k->light));
        }
        KdcPartsFigure f = {.parts = &ball, .count = 1, .body = {1, 0, 0, 0, 0, 1, 0, 1, 0}, .span = 2, .light = k->light};
        KdcPartsDraw(c, k->x, y, 8 * u, &f);
        return;
    }
    const float s = t - 16;
    if (s < 9) {
        const float r = (12 + 22 * Out(s / 9)) * u;
        KdcCanvasArc(c, k->x, y, r, 0, 2 * PI, 5 * u * (1 - s / 9), Seen(0xffffff, 0.9f * (1 - s / 9), k->light));
        KdcCanvasEllipse(c, k->x, y, 15 * u * (1 - s / 9), 15 * u * (1 - s / 9), 0, Seen(0xffffff, 1 - s / 12, k->light), Seen(0xfff2a0, 1 - s / 12, k->light));
    }
    /* They go round faster than the eye, rise, and slow down. */
    for (unsigned i = 0; i < 7 && s < 44; ++i) {
        const float a = (float)i * 2 * PI / 7 + 7.0f * Out(s / 44), r = (4 + 19 * Out(s / 18) + 5 * Smooth(18, 44, s)) * u, rise = (15 * sinf(PI * Clamp(s / 44)) + 3) * u;
        Star(c, k->x + r * cosf(a), k->y + r * sinf(a) * 0.5f - rise, (4.4f - 4.2f * Smooth(24, 44, s)) * u, s * 0.25f + (float)i, a * 0.4f, 0xffee5c, 0xf8a024, 0.2f, k->light);
    }
}

/* ---- Effects ------------------------------------------------------------------------- */

static void PaintPoof(KdcCanvas *c, const ItemContext *k)
{
    enum { LASTS = 21, STARS = 7 };
    const float t = k->item.age / LASTS, u = k->unit;
    if (t >= 1.05f) return;
    /* A soft ring and a puff first, and then the stars through it. */
    if (t < 0.55f) {
        const float s = t / 0.55f;
        for (unsigned i = 0; i < 6; ++i) {
            const float a = (float)i * PI / 3 + 0.4f, r = (3 + 10 * Out(s)) * u;
            Smoke(c, k->x + r * cosf(a), k->y + 0.8f * r * sinf(a), (6.5f - 5.5f * s * s) * u, 0.95f * (1 - s * s), k->light);
        }
        KdcCanvasArc(c, k->x, k->y, (6 + 15 * Out(s)) * u, 0, 2 * PI, 2.6f * (1 - s) * u, Seen(0xffffff, 1 - s, k->light));
    }
    for (unsigned i = 0; i < STARS; ++i) {
        const float a = (float)i * 2 * PI / STARS - PI / 2, far = (4 + (i & 1 ? 17 : 23) * Out(t)) * u;
        const float size = (i & 1 ? 3.6f : 5.0f) * Smooth(0, 0.16f, t) * (1 - Smooth(0.62f, 1, t));
        Star(c, k->x + far * cosf(a), k->y + 0.85f * far * sinf(a) + 7 * t * t * u, size * u, t * 5 + (float)i, a + t * 2.5f, 0xffee5c, 0xf8a024, 0.15f, k->light);
    }
}

/* The star of an ability over him, and its company. */
static void PaintAwakes(KdcCanvas *c, const ItemContext *k)
{
    enum { LASTS = 24 };
    const float t = k->item.age, u = k->unit, s = t / LASTS, on = Smooth(0, 5, t) * (1 - Smooth(LASTS - 6, LASTS, t));
    if (on <= 0) return;
    const float pop = 1 + 0.35f * expf(-t * 0.22f) * cosf(t * 0.55f);
    for (unsigned i = 0; i < 8; ++i) {
        const float a = (float)i * PI / 4 + 2.6f * Out(s), r = (8 + 15 * Out(s)) * u;
        if (i & 1) Glint(c, k->x + r * cosf(a), k->y + r * sinf(a), 4.2f * on * u, a, 0xffd850, 1, k->light);
        else Star(c, k->x + r * cosf(a), k->y + r * sinf(a), 4.0f * on * u, t * 0.2f, a, 0xffee5c, 0xf8a024, 0.2f, k->light);
    }
    Star(c, k->x, k->y, 11.5f * on * pop * u, 0.5f * sinf(t * 0.26f), t * 0.21f, 0xfffbe0, 0xffc834, 0.35f, k->light);
}

static void PaintScatter(KdcCanvas *c, const ItemContext *k)
{
    static const uint32_t kColors[4] = {0x38d060, 0xffffff, 0xffe050, 0xff8ab8};
    const float t = k->item.age / 20, u = k->unit;
    if (t >= 1) return;
    for (unsigned i = 0; i < 11; ++i) {
        const float a = (float)i * 2.4f, r = (4 + (float)(8 + i * 5 % 13) * Out(t)) * u;
        Glint(c, k->x + r * cosf(a), k->y + 0.8f * r * sinf(a) + 10 * t * t * u, (i % 3 ? 3.0f : 4.6f) * (1 - t * t) * u, a + t * 2, kColors[i & 3], 1, k->light);
    }
}

static void PaintSmoke(KdcCanvas *c, const ItemContext *k)
{
    const float t = k->item.age / 16, u = k->unit, r = k->item.size * u;
    if (t >= 1.4f) return;
    const float size = r * (0.55f + 0.7f * Out(t)) * (1 - Smooth(0.7f, 1.4f, t)), a = k->item.rock;
    for (unsigned i = 0; i < 3; ++i) {
        const float w = a + (float)i * 2.1f, off = size * (0.35f + 0.35f * t);
        Smoke(c, k->x + off * cosf(w), k->y + off * sinf(w) - 3 * t * u, size * (i ? 0.66f : 0.9f), 0.95f, k->light);
    }
}

static void PaintFlame(KdcCanvas *c, const ItemContext *k)
{
    const float t = k->item.age / 15, u = k->unit;
    if (t >= 1.15f) return;
    static const uint32_t kHot[4] = {0xfff6a8, 0xffc23a, 0xff7420, 0xc8341c};
    for (unsigned i = 0; i < 4; ++i) {
        const float late = Clamp(t - 0.12f * (float)i), a = k->item.rock + (float)i * 1.7f, off = (2 + 4 * t) * u;
        const float size = (7.5f - 1.2f * (float)i) * (1 - late) * u;
        const unsigned at = (unsigned)(late * 3);
        const uint32_t color = Blend(kHot[at], kHot[at < 3 ? at + 1 : 3], late * 3 - (float)at);
        if (size > 0.5f) KdcCanvasEllipse(c, k->x + off * cosf(a), k->y + off * sinf(a) - 5 * t * u, size, size, 0, Seen(color, 0.95f, k->light), Seen(Blend(color, 0xe03810, 0.45f), 0.95f, k->light));
    }
}

/* Two things have met: a star of light, for a few frames. */
static void PaintImpact(KdcCanvas *c, const ItemContext *k)
{
    const float t = k->item.age, u = k->unit, out = 0.72f + 0.45f * Out(t / 4), alpha = 1 - Smooth(3, 7, t);
    for (unsigned layer = 0; layer < 3; ++layer) {
        static const uint32_t kColor[3] = {0xf88c18, 0xffe248, 0xffffff};
        const float reach = (19 - 4.5f * (float)layer) * out * u, in = reach * 0.50f;
        const uint32_t color = Seen(kColor[layer], alpha, k->light);
        for (unsigned i = 0; i < 9; ++i) {
            const float a = k->item.rock + (float)i * 2 * PI / 9, w = PI / 9, far = reach * (i % 3 ? 0.86f : 1.1f);
            KdcCanvasTriangle(c, k->x + far * cosf(a), k->y + far * sinf(a), k->x + in * cosf(a - w), k->y + in * sinf(a - w), k->x + in * cosf(a + w), k->y + in * sinf(a + w), color);
        }
        KdcCanvasEllipse(c, k->x, k->y, in * 0.97f, in * 0.97f, 0, color, color);
    }
}

/* Lightning that runs off him: another way every other frame, as the game has it. */
static void PaintBolt(KdcCanvas *c, const ItemContext *k)
{
    const float u = k->unit, r = k->item.size * u * 1.15f, a = k->item.rock * 7 + (float)(k->item.look >> 1) * 1.4f;
    float x[5], y[5];
    for (unsigned i = 0; i < 5; ++i) {
        const float along = ((float)i / 2 - 1) * r, side = (i & 1 ? 0.42f : -0.42f) * r * (i == 0 || i == 4 ? 0.3f : 1);
        x[i] = k->x + along * cosf(a) - side * sinf(a);
        y[i] = k->y + along * sinf(a) + side * cosf(a);
    }
    for (unsigned layer = 0; layer < 2; ++layer)
        for (unsigned i = 0; i < 4; ++i)
            KdcCanvasLine(c, x[i], y[i], x[i + 1], y[i + 1], (layer ? 1.3f : 3.6f) * u, Seen(layer ? 0xffffff : 0xffe23c, 1, k->light));
}

/* What the twister tears off the ground. */
static void PaintWind(KdcCanvas *c, const ItemContext *k)
{
    const float t = k->item.age, u = k->unit, r = (10 + k->item.size * 0.5f) * u, a = k->item.rock + t * 0.7f;
    KdcCanvasArc(c, k->x, k->y, r, a, a + 1.1f, 1.9f * u, Seen(0xffffff, 0.75f, k->light));
    KdcCanvasArc(c, k->x, k->y, r * 0.78f, a + 2.4f, a + 3.2f, 1.4f * u, Seen(0xffd0e4, 0.7f, k->light));
}

static void PaintDizzy(KdcCanvas *c, const ItemContext *k)
{
    const float u = k->unit, turn = k->item.spin;
    /* Round his head: what is behind comes first. A chick, a star and a glint, as ever. */
    for (unsigned pass = 0; pass < 2; ++pass)
        for (unsigned i = 0; i < 3; ++i) {
            const float a = turn + (float)i * 2 * PI / 3, near = sinf(a);
            if ((near > 0) != (pass == 1)) continue;
            const float x = k->x + 13.5f * cosf(a) * u, y = k->y + (4.0f * near + 1.2f * sinf(a * 2)) * u, size = 1 + 0.16f * near;
            if (i == 1) { Star(c, x, y, 5.2f * size * u, a * 1.5f, 0.2f * sinf(a * 2), 0xffee5c, 0xf8a024, 0.15f, k->light); continue; }
            if (i == 2) { Glint(c, x, y, 5.0f * size * u, 0.3f * sinf(a * 3), 0xffc840, 1, k->light); continue; }
            /* It looks where it flies, and flaps. */
            const float flap = 0.5f * sinf(k->item.age * 0.9f), side = near > 0 ? -1 : 1, look = side * 0.9f + 0.5f * cosf(a) * (near > 0 ? 1 : -1);
            KdcBallPart p[7];
            p[0] = PartOf(KDC_SHAPE_SPHERE, 0, 0, 0, 1, 1, 0.96f, 0xffe94a, 0xfcc62c, 0xd88a18);
            p[1] = PartOf(KDC_SHAPE_SPHERE, 0, 1.02f, -0.04f, 0.26f, 0.36f, 0.17f, 0xff9a30, 0xf07418, 0xb84c10);
            for (unsigned e = 0; e < 2; ++e) {
                const float s = e ? -1 : 1;
                p[2 + e] = PartOf(KDC_SHAPE_SPHERE, s * 0.40f, 0.87f, 0.30f, 0.15f, 0.10f, 0.21f, 0x201018, 0x201018, 0x100810);
                p[4 + e] = PartOf(KDC_SHAPE_SPHERE, s * (1.0f + 0.1f * flap), -0.15f, 0.12f + 0.45f * flap, 0.46f, 0.36f, 0.20f, 0xffe038, 0xf4b424, 0xc87c14);
            }
            p[6] = PartOf(KDC_SHAPE_SPHERE, 0, -0.1f, 1.02f, 0.14f, 0.14f, 0.30f, 0xffe038, 0xf4b424, 0xc87c14);
            const float co = cosf(look), si = sinf(look), cp = cosf(LEAN), sp = sinf(LEAN);
            KdcPartsFigure f = {.parts = p, .count = 7, .body = {-co, si, 0, -sp * si, -sp * co, cp, cp * si, cp * co, sp}, .span = 1.9f, .light = k->light};
            KdcPartsDraw(c, x, y, 4.3f * size * u, &f);
        }
}

static void PaintParasol(KdcCanvas *c, const ItemContext *k)
{
    const float open = k->item.open, wide = 0.30f + 1.35f * open, high = 1.45f - 0.35f * open, tilt = k->item.rock;
    KdcBallPart p[3] = {PartOf(KDC_SHAPE_ROD, 0, 0, 0.10f, 0.07f, 0.07f, 1.5f, 0xf4ecd8, 0xc8b890, 0x7c6c4c),
                        PartOf(KDC_SHAPE_CANOPY, 0, 0, 0.72f, wide, wide, high, 0x20c048, 0xffffff, 0x0c6428),
                        PartOf(KDC_SHAPE_SPHERE, 0, 0, 0.78f + high, 0.13f, 0.13f, 0.13f, 0xffd84c, 0xf2a531, 0xb86a18)};
    p[0].ramp = p[1].ramp = false;
    const float cr = cosf(tilt), sr = sinf(tilt), cp = cosf(LEAN), sp = sinf(LEAN);
    KdcPartsFigure f = {.parts = p, .count = 3, .body = {cr, 0, sr, -sr * cp, sp, cr * cp, -sr * sp, -cp, cr * sp}, .span = 3, .light = k->light};
    KdcPartsDraw(c, k->x, k->y, k->item.size * k->unit, &f);
}

static void PaintDot(KdcCanvas *c, const ItemContext *k)
{
    KdcBallPart ball = PartOf(KDC_SHAPE_SPHERE, 0, 0, 0, 1, 1, 1, 0xffb040, 0xf47818, 0xa84408);
    ball.gloss = 1;
    KdcPartsFigure f = {.parts = &ball, .count = 1, .body = {1, 0, 0, 0, 0, 1, 0, 1, 0}, .span = 1.2f, .light = k->light};
    KdcPartsDraw(c, k->x, k->y, 2.9f * k->unit, &f);
}

static void PaintFlash(KdcCanvas *c, const ItemContext *k)
{
    const float t = k->item.age, r = k->item.size * (1 + 0.5f * Out(t / 5)) * k->unit;
    KdcCanvasEllipse(c, k->x, k->y, r, r, 0, Seen(0xffffff, 0.9f, k->light), Seen(0xfff2b8, 0.9f, k->light));
    KdcCanvasArc(c, k->x, k->y, r * 1.35f, 0, 2 * PI, 1.6f * k->unit, Seen(0xffe060, 0.8f, k->light));
}

/* A player made of light, on the way to becoming a star. */
static void PaintCharm(KdcCanvas *c, const ItemContext *k)
{
    const float tall = expf(k->item.open), wide = 1 / sqrtf(tall), u = k->unit;
    if (k->item.look >= 6) {
        const float s = k->item.look == 6 ? 0.8f : 1.1f;
        Star(c, k->x, k->y, 13 * s * u, 0.2f, k->item.age * 0.3f, 0xffffff, 0xffe050, 0.6f, k->light);
        Glint(c, k->x, k->y, 24 * s * u, k->item.age * 0.06f, 0xffe050, 0.9f, k->light);
        return;
    }
    KdcBallPart ball = PartOf(KDC_SHAPE_SPHERE, 0, 0, 0, wide, wide, tall, 0xffee5c, 0xfcc430, 0xe08a1c);
    ball.glow = 0.28f;
    ball.gloss = 1;
    KdcPartsFigure f = {.parts = &ball, .count = 1, .body = {1, 0, 0, 0, 0, 1, 0, 1, 0}, .span = 2.2f, .light = k->light};
    KdcPartsDraw(c, k->x, k->y, k->item.size * u, &f);
    for (unsigned i = 0; i < 4; ++i) {
        const float a = k->item.age * 0.22f + (float)i * PI / 2;
        Glint(c, k->x + 15 * cosf(a) * u, k->y + 9 * sinf(a) * u, 3.4f * u, a, 0xffd850, 0.9f, k->light);
    }
}

/* ---- The star with a window ---------------------------------------------------------- */

static void PaintWindow(KdcCanvas *c, const ItemContext *k)
{
    const KdcStageItem *it = &k->item;
    KdcBallPart parts[40];
    unsigned count = 0;
    parts[count] = PartOf(KDC_SHAPE_STAR, 0, 0, 0, 1, 1, 1, 0xffe848, 0xfcc430, 0xf89818);
    parts[count].glow = 0.16f;
    parts[count++].gloss = 1;
    KdcBallPart *p = &parts[count++];
    *p = PartOf(KDC_SHAPE_SPHERE, 0, 0.37f, 0, 0.345f, 0.06f, 0.345f, 0x241a38, 0x171026, 0x0c0816);
    /* A rim about the way out of its face: its own z becomes y. */
    p = &parts[count++];
    *p = PartOf(KDC_SHAPE_CUP_LIP, 0, 0.34f, 0, 0, 0, 0, 0xfff0cc, 0xfff0cc, 0xfff0cc);
    p->axes[0] = 0.335f; p->axes[5] = 0.45f; p->axes[7] = -0.335f;
    p->glow = 0.3f;
    p->ramp = false;
    static const struct { float up, wide, tall; uint32_t lit, dark; } kEngine[3] =
        {{-0.53f, 0.20f, 0.13f, 0x3fb4ff, 0x1463c8}, {-0.63f, 0.31f, 0.11f, 0x2a8cf0, 0x0d47a0}, {-0.73f, 0.19f, 0.09f, 0x8fe0ff, 0x2a8cf0}};
    for (unsigned i = 0; i < 3; ++i)
        parts[count++] = PartOf(KDC_SHAPE_SPHERE, 0, 0, kEngine[i].up, kEngine[i].wide, kEngine[i].wide, kEngine[i].tall, kEngine[i].lit, kEngine[i].dark, Blend(kEngine[i].dark, 0x081840, 0.5f));
    /* He looks out, and waves. */
    const KdcBallMotion ball = {.valid = true, .form = KDC_FORM_RIDER, .left = KDC_FORM_RIDER, .time = 1000, .size = 1, .legs = 1, .frames = it->frames, .form_frames = it->frames};
    KdcBallPart rider[KDC_BALL_PARTS];
    const unsigned riders = KdcRiderParts(&ball, it->row, (unsigned)k->character, it->player, 1, 0, 1, rider);
    const double small = KDC_BALL_RADIUS / 31;
    for (unsigned i = 0; i < riders && count < sizeof(parts) / sizeof(parts[0]); ++i) {
        KdcBallPart r = rider[i];
        for (unsigned n = 0; n < 9; ++n) r.axes[n] *= small;
        for (unsigned n = 0; n < 3; ++n) r.place[n] *= small;
        r.place[1] += 0.37;
        r.place[2] -= 0.02;
        parts[count++] = r;
    }
    /* Its engine burns. */
    const float u = k->unit, burn = 1 + 0.18f * sinf(it->age * 1.3f) + 0.1f * sinf(it->age * 2.9f), x = k->x + 26 * sinf(it->rock) * u, y = k->y + 24 * u;
    for (unsigned i = 0; i < 3; ++i) {
        static const uint32_t kFire[3] = {0xff8a20, 0xffd848, 0xffffff};
        const float w = (6.5f - 2 * (float)i) * u, h = (19 - 5.5f * (float)i) * burn * u;
        KdcCanvasEllipse(c, x, y, w, w, 0, Seen(kFire[i], 0.9f, k->light), Seen(kFire[i], 0.9f, k->light));
        KdcCanvasTriangle(c, x - w * 0.97f, y + w * 0.2f, x + w * 0.97f, y + w * 0.2f, x, y + h, Seen(kFire[i], 0.9f, k->light));
    }
    KdcPartsFigure f = {.parts = parts, .count = count, .face = k->face, .span = 1.25f, .light = k->light};
    StarAxes(it->turn, it->rock, f.body);
    KdcPartsDraw(c, k->x, k->y, it->size * u, &f);
}

/* ---- Pictures ------------------------------------------------------------------------ */

/* Where a picture goes: what it stands on stays on the floor when he gives. */
static float PictureTop(const ItemContext *k, float *tall)
{
    const float low = k->y + (k->item.age - k->item.y) * k->unit;
    *tall = expf(k->item.open);
    return low + (k->y - low) * *tall;
}

static void PaintPicture(KdcCanvas *c, const ItemContext *k)
{
    const KdcImage *image = KdcStagePictureImage(k->item.picture);
    if (!image) return;
    KdcImage shown = *image;
    /* The fades of the scene. */
    static uint32_t dimmed[192 * 192 * 16];
    if (k->light < 0.995f) {
        const size_t size = (size_t)image->width * (size_t)image->height;
        if (size > sizeof(dimmed) / sizeof(dimmed[0])) return;
        for (size_t i = 0; i < size; ++i) dimmed[i] = Lit(image->levels[0][i], k->light);
        memset(shown.levels, 0, sizeof(shown.levels));
        shown.levels[0] = dimmed;
    }
    float tall;
    const float y = PictureTop(k, &tall);
    KdcCanvasImage(c, &shown, k->x, y, k->unit / 4, k->unit / 4 * tall, 1);
}

/* ---- All of it ------------------------------------------------------------------------ */

static void PaintItem(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const ItemContext *k = context;
    const KdcStageItem *it = &k->item;
    switch ((KdcStageKind)it->kind) {
    case KDC_STAGE_KIRBY: PaintKirby(c, k); break;
    case KDC_STAGE_SHADOW: {
        /* Darkest in the middle, and soft at its edge. */
        const float w = it->size * k->unit * 1.16f;
        KdcCanvasSoftEllipse(c, k->x, k->y, w, w * 0.50f, 0.54f, Seen(0x120818, it->alpha, 1));
        break;
    }
    case KDC_STAGE_STAR: Star(c, k->x, k->y, it->size * it->open * k->unit, it->turn, 0, it->light, it->shade, 0.06f, k->light); break;
    case KDC_STAGE_CHIP: Star(c, k->x, k->y, it->size * k->unit, it->turn, it->rock, Bright(it->light, 245), Bright(it->shade, 190), 0.18f, k->light); break;
    case KDC_STAGE_WARP: Star(c, k->x, k->y, it->size * it->open * k->unit, it->turn, it->rock, 0xffe848, 0xf89818, 0.16f, k->light); break;
    case KDC_STAGE_GLINT: Glint(c, k->x, k->y, it->size * k->unit, it->rock, it->vivid, 1, k->light); break;
    case KDC_STAGE_POOF: PaintPoof(c, k); break;
    case KDC_STAGE_AWAKES: PaintAwakes(c, k); break;
    case KDC_STAGE_SCATTER: PaintScatter(c, k); break;
    case KDC_STAGE_CUP_HOLE: PaintHole(c, k); break;
    case KDC_STAGE_CUP: PaintCup(c, k); break;
    case KDC_STAGE_SAUCER: PaintSaucer(c, k); break;
    case KDC_STAGE_CUP_BORN: PaintBorn(c, k); break;
    case KDC_STAGE_CHARM: PaintCharm(c, k); break;
    case KDC_STAGE_WINDOW: PaintWindow(c, k); break;
    case KDC_STAGE_SMOKE: PaintSmoke(c, k); break;
    case KDC_STAGE_FLAME: PaintFlame(c, k); break;
    case KDC_STAGE_IMPACT: PaintImpact(c, k); break;
    case KDC_STAGE_BOLT: PaintBolt(c, k); break;
    case KDC_STAGE_WIND: PaintWind(c, k); break;
    case KDC_STAGE_DIZZY: PaintDizzy(c, k); break;
    case KDC_STAGE_PARASOL_ONLY: PaintParasol(c, k); break;
    case KDC_STAGE_DOT: PaintDot(c, k); break;
    case KDC_STAGE_FLASH: PaintFlash(c, k); break;
    case KDC_STAGE_PICTURE: PaintPicture(c, k); break;
    default: break;
    }
}

/* How far it can reach from its place, in native pixels. */
static float Reach(const KdcStageItem *it)
{
    switch ((KdcStageKind)it->kind) {
    case KDC_STAGE_KIRBY: return it->form == KDC_FORM_PLAIN ? 24 : 30;
    case KDC_STAGE_SHADOW: return it->size * 1.16f + 1;
    case KDC_STAGE_STAR: case KDC_STAGE_CHIP: case KDC_STAGE_GLINT: return it->size * 1.4f + 2;
    case KDC_STAGE_WARP: return 26;
    case KDC_STAGE_CUP: case KDC_STAGE_CUP_HOLE: return 30;
    case KDC_STAGE_CUP_BORN: return 46;
    case KDC_STAGE_WINDOW: return 50;
    case KDC_STAGE_DOT: return 5;
    case KDC_STAGE_SMOKE: case KDC_STAGE_FLAME: return 18;
    default: return 36;
    }
}

static KdcUiBox BoxOf(const ItemContext *k)
{
    const KdcStageItem *it = &k->item;
    const float reach = Reach(it) * k->unit, high = it->kind == KDC_STAGE_SHADOW ? reach * 0.55f : reach;
    if (it->kind != KDC_STAGE_PICTURE) return (KdcUiBox){k->x - reach, k->y - high, 2 * reach, 2 * high};
    const KdcImage *image = KdcStagePictureImage(it->picture);
    if (!image) return (KdcUiBox){0, 0, 0, 0};
    const float scale = k->unit / 4;
    float tall;
    const float y = PictureTop(k, &tall);
    return (KdcUiBox){k->x - image->anchor_x * scale - 1, y - image->anchor_y * scale * tall - 1,
                      (float)image->width * scale + 2, (float)image->height * scale * tall + 2};
}

/* Only what PaintItem looks at: what stands still is not painted again because its age goes on. */
static KdcStageItem Needed(const KdcStageItem *it)
{
    KdcStageItem out;
    memset(&out, 0, sizeof(out));
    switch ((KdcStageKind)it->kind) {
    case KDC_STAGE_PICTURE: out.picture = it->picture; out.y = it->y; out.age = it->age; out.open = it->open; break;
    case KDC_STAGE_SHADOW: out.size = it->size; out.alpha = it->alpha; break;
    case KDC_STAGE_STAR: case KDC_STAGE_CHIP: case KDC_STAGE_WARP: case KDC_STAGE_GLINT:
        out.size = it->size; out.open = it->open; out.turn = it->turn; out.rock = it->rock;
        out.light = it->light; out.shade = it->shade; out.vivid = it->vivid;
        break;
    default: return *it;
    }
    out.kind = it->kind;
    return out;
}

typedef struct { char text[24]; float age, light, unit; } TitleContext;

/* The letters drop in one after the other, give as they land, and stand. */
static void PaintTitle(KdcCanvas *c, KdcUiBox b, float unit, const void *context)
{
    (void)unit;
    const TitleContext *t = context;
    const float size = 19 * t->unit, gap = 0.6f * t->unit, full = KdcCanvasTextWidth(t->text, size) + gap * (float)(strlen(t->text) - 1);
    float x = b.x + (b.w - full) / 2;
    for (unsigned i = 0; t->text[i]; ++i) {
        const char letter[2] = {t->text[i], 0};
        const float wide = KdcCanvasTextWidth(letter, size), at = t->age - 6 - 2.5f * (float)i;
        if (at > 0 && letter[0] != ' ') {
            const float fall = at < 9 ? 1 - (at / 9) * (at / 9) : 0, after = at - 9;
            const float hop = after > 0 && after < 9 ? 0.22f * sinf(PI * after / 9) : 0;
            const float grown = size * (1 + (after > 0 ? 0.12f * expf(-after * 0.25f) * cosf(after * 0.7f) : 0));
            const float y = b.y + b.h * 0.42f - fall * 46 * t->unit - hop * size, left = x + (wide - KdcCanvasTextWidth(letter, grown)) / 2, top = y + (size - grown);
            const float thick = 1.7f * t->unit, alpha = Smooth(0, 4, at);
            for (unsigned k = 0; k < 2; ++k)
                KdcCanvasTextWider(c, left, top + (float)k * t->unit, grown, thick, letter, Seen(0x2c1440, alpha, t->light));
            KdcCanvasText(c, left, top, grown, letter, Seen(0xffffff, alpha, t->light));
            /* Filled from white to yellow, as the letters of the title are. */
            KdcCanvas low = *c;
            const int from = (int)(top + grown * 0.55f);
            if (from > low.clip_y0) low.clip_y0 = from;
            if (low.clip_y1 > low.clip_y0) KdcCanvasText(&low, left, top, grown, letter, Seen(0xffe27a, alpha, t->light));
        }
        x += wide + gap;
    }
}

void KdcStagePaint(const KdcUi *ui, const KdcStageFrame *frame, const KdcStageStyle *style)
{
    if (!frame->scene || frame->light <= 0) return;
    const KdcUiBox *p = &ui->picture;
    const float across = p->w / (float)(PICTURE_WIDTH + 2 * style->extra), down = p->h / PICTURE_HEIGHT;
    if (frame->title[0]) {
        TitleContext t;
        memset(&t, 0, sizeof(t));
        memcpy(t.text, frame->title, sizeof(t.text));
        t.text[sizeof(t.text) - 1] = 0;
        t.age = fminf(frame->title_age, 90);
        t.light = frame->light;
        t.unit = down;
        const KdcUiBox box = {p->x + (float)style->extra * across, p->y + 24 * down, PICTURE_WIDTH * across, 44 * down};
        KdcUiAdd(ui, box, PaintTitle, &t, sizeof(t));
    }
    for (unsigned i = 0; i < frame->count; ++i) {
        const KdcStageItem *it = &frame->item[i];
        ItemContext k;
        _Static_assert(sizeof(k) <= KDC_UI_CONTEXT_MAX, "an actor fits in a widget");
        memset(&k, 0, sizeof(k));
        k.item = Needed(it);
        k.x = p->x + (it->x + (float)style->extra) * across;
        k.y = p->y + it->y * down;
        k.unit = down;
        k.light = frame->light;
        k.character = style->character[it->player & 1];
        k.face = style->face;
        k.hole_x = p->x + (it->hole_x + (float)style->extra) * across;
        k.hole_y = p->y + it->hole_y * down;
        KdcUiBox seen = *p;
        /* An introduction plays within a frame, which cuts off who leaves it. */
        if (!it->free) seen = (KdcUiBox){p->x + (FRAME_LEFT + (float)style->extra) * across, p->y + FRAME_TOP * down, (FRAME_RIGHT - FRAME_LEFT) * across, (FRAME_BOTTOM - FRAME_TOP) * down};
        const KdcUiBox own = BoxOf(&k);
        const float x0 = fmaxf(seen.x, own.x), x1 = fminf(seen.x + seen.w, own.x + own.w);
        const float y0 = fmaxf(seen.y, own.y), y1 = fminf(seen.y + seen.h, own.y + own.h);
        if (x1 > x0 && y1 > y0) KdcUiAdd(ui, (KdcUiBox){x0, y0, x1 - x0, y1 - y0}, PaintItem, &k, sizeof(k));
    }
}
