#include "ball_art.h"

#include "character_archetypes.h"

#include <math.h>

#define PI 3.14159265f

static uint32_t Shade(uint32_t rgb, float t)
{
    return KdcCanvasMix(0xff000000u | rgb, t < 0 ? 0xff1c1030u : 0xffffffffu, fabsf(t));
}

/* Draws around x, y with r as the unit, turned by an angle. */
typedef struct { KdcCanvas *c; float x, y, r, cosine, sine, angle; } Pen;

static void Oval(const Pen *p, float x, float y, float rx, float ry, float angle, uint32_t top, uint32_t bottom)
{
    KdcCanvasEllipse(p->c, p->x + (x * p->cosine - y * p->sine) * p->r, p->y + (x * p->sine + y * p->cosine) * p->r,
                     rx * p->r, ry * p->r, p->angle + angle, top, bottom);
}
static void Stroke(const Pen *p, float x0, float y0, float x1, float y1, float wide, uint32_t color)
{
    KdcCanvasLine(p->c, p->x + (x0 * p->cosine - y0 * p->sine) * p->r, p->y + (x0 * p->sine + y0 * p->cosine) * p->r,
                  p->x + (x1 * p->cosine - y1 * p->sine) * p->r, p->y + (x1 * p->sine + y1 * p->cosine) * p->r,
                  wide * p->r, color);
}
static void Wedge(const Pen *p, const float at[6], uint32_t color)
{
    float to[6];
    for (int i = 0; i < 6; i += 2) {
        to[i] = p->x + (at[i] * p->cosine - at[i + 1] * p->sine) * p->r;
        to[i + 1] = p->y + (at[i] * p->sine + at[i + 1] * p->cosine) * p->r;
    }
    KdcCanvasTriangle(p->c, to[0], to[1], to[2], to[3], to[4], to[5], color);
}

/* What each wears: Korby a champion's headband, Kurvy a curled antenna, Kippy a pair of springs. */
static void WearBehind(const Pen *p, const KdcBall *ball)
{
    const uint32_t line = Shade(ball->color, -0.62f);
    if (ball->character == KDC_CHARACTER_KORBY) {
        static const float tail[2][6] = {{0.72f, -0.42f, 1.32f, -0.62f, 1.16f, -0.26f},
                                         {0.72f, -0.34f, 1.22f, -0.18f, 1.02f, 0.06f}};
        for (int i = 0; i < 2; ++i) Wedge(p, tail[i], i ? 0xffc22a3cu : 0xffe64552u);
    } else if (ball->character == KDC_CHARACTER_KIPPY) {
        for (int side = -1; side <= 1; side += 2) {
            const float s = (float)side;
            float x = 0.42f * s, y = -0.78f;
            for (int i = 0; i < 4; ++i) {
                const float nx = (0.42f + (i & 1 ? 0.02f : 0.22f)) * s, ny = y - 0.13f;
                Stroke(p, x, y, nx, ny, 0.13f, line);
                Stroke(p, x, y, nx, ny, 0.07f, 0xffd9dfeau);
                x = nx;
                y = ny;
            }
            Oval(p, x, y - 0.08f, 0.17f, 0.17f, 0, line, line);
            Oval(p, x, y - 0.08f, 0.125f, 0.125f, 0, 0xffffe27au, 0xfff2a531u);
        }
    }
}

static void WearInFront(const Pen *p, const KdcBall *ball)
{
    const uint32_t line = Shade(ball->color, -0.62f);
    if (ball->character == KDC_CHARACTER_KORBY) {
        /* The band follows the curve of the brow. */
        float x = -0.9f, y = -0.44f;
        for (int i = 1; i <= 12; ++i) {
            const float nx = -0.9f + 1.8f * (float)i / 12, ny = -0.44f - 0.16f * cosf(nx * PI / 1.9f);
            Stroke(p, x, y, nx, ny, 0.27f, 0xff8e1626u);
            x = nx;
            y = ny;
        }
        x = -0.89f, y = -0.44f;
        for (int i = 1; i <= 12; ++i) {
            const float nx = -0.89f + 1.78f * (float)i / 12, ny = -0.44f - 0.16f * cosf(nx * PI / 1.9f);
            Stroke(p, x, y, nx, ny, 0.19f, 0xffe64552u);
            x = nx;
            y = ny;
        }
        Oval(p, 0, -0.6f, 0.12f, 0.12f, 0, 0xffffe27au, 0xfff2a531u);
    } else if (ball->character == KDC_CHARACTER_KURVY) {
        float x = 0, y = -0.92f;
        for (int pass = 0; pass < 2; ++pass) {
            x = 0;
            y = -0.92f;
            for (int i = 1; i <= 22; ++i) {
                const float t = (float)i / 22, a = -PI * 0.5f + t * PI * 2.6f, r = 0.27f * (1 - 0.66f * t);
                const float cx = 0.06f, cy = -1.22f;
                const float nx = i < 5 ? 0.02f * (float)i : cx + r * cosf(a + PI * 0.9f);
                const float ny = i < 5 ? -0.92f - 0.05f * (float)i : cy + r * sinf(a + PI * 0.9f);
                Stroke(p, x, y, nx, ny, pass ? 0.085f : 0.16f, pass ? Shade(ball->color, 0.35f) : line);
                x = nx;
                y = ny;
            }
        }
    }
}

void KdcBallDraw(KdcCanvas *c, float x, float y, float radius, const KdcBall *ball)
{
    const float turn = ball->mood == KDC_MOOD_ROLLING ? ball->turn : 0;
    const Pen p = {c, x, y + radius * 0.02f, radius * 0.86f, cosf(turn), sinf(turn), turn};
    const uint32_t line = Shade(ball->color, -0.62f), foot = 0xffe8486au, foot_dark = 0xffb82a50u;
    const float squash = 1 - 0.18f * ball->bounce, wide = 1 + 0.1f * ball->bounce;
    WearBehind(&p, ball);
    /* Feet and hands behind the body; a rolling ball tucks them in. */
    if (ball->mood != KDC_MOOD_ROLLING) {
        for (int side = -1; side <= 1; side += 2) {
            const float s = (float)side;
            Oval(&p, 0.5f * s, 0.84f, 0.45f, 0.27f, 0.16f * s, line, line);
            Oval(&p, 0.5f * s, 0.83f, 0.38f, 0.205f, 0.16f * s, foot, foot_dark);
            const float up = ball->mood == KDC_MOOD_HAPPY ? -0.52f : 0.12f;
            Oval(&p, 0.96f * s, up, 0.27f, 0.21f, (ball->mood == KDC_MOOD_HAPPY ? -0.9f : 0.5f) * s, line, line);
            Oval(&p, 0.95f * s, up, 0.205f, 0.145f, (ball->mood == KDC_MOOD_HAPPY ? -0.9f : 0.5f) * s,
                 Shade(ball->color, 0.18f), Shade(ball->color, -0.1f));
        }
    }
    Oval(&p, 0, 0, 1.0f * wide, 1.0f * squash, 0, line, line);
    Oval(&p, 0, 0, 0.93f * wide, 0.93f * squash, 0, Shade(ball->color, 0.3f), Shade(ball->color, -0.16f));
    Oval(&p, -0.3f, -0.52f, 0.34f, 0.17f, -0.5f, 0x90ffffffu, 0x18ffffffu);
    WearInFront(&p, ball);

    /* The face. */
    const bool flat = ball->mood == KDC_MOOD_HURT, glad = ball->mood == KDC_MOOD_HAPPY;
    const uint32_t ink = 0xff241637u;
    for (int side = -1; side <= 1; side += 2) {
        const float s = (float)side, ex = 0.25f * s;
        Oval(&p, 0.58f * s, 0.24f, 0.17f, 0.1f, 0, 0xa0ff5f86u, 0x80ff5f86u);
        if (flat) {
            Stroke(&p, ex - 0.12f, -0.2f, ex + 0.12f, 0.02f, 0.08f, ink);
            Stroke(&p, ex - 0.12f, 0.02f, ex + 0.12f, -0.2f, 0.08f, ink);
        } else if (glad) {
            Stroke(&p, ex - 0.13f, -0.02f, ex, -0.2f, 0.09f, ink);
            Stroke(&p, ex, -0.2f, ex + 0.13f, -0.02f, 0.09f, ink);
        } else {
            Oval(&p, ex, -0.08f, 0.115f, 0.265f, 0, ink, 0xff3566c8u);
            Oval(&p, ex, -0.2f, 0.068f, 0.115f, 0, 0xffffffffu, 0xffffffffu);
        }
        if (ball->character == KDC_CHARACTER_KORBY && !glad)
            Stroke(&p, ex + 0.16f * s, -0.44f, ex - 0.12f * s, -0.33f, 0.09f, ink);
    }
    if (glad) {
        Oval(&p, 0, 0.27f, 0.17f, 0.16f, 0, ink, ink);
        Oval(&p, 0, 0.34f, 0.1f, 0.075f, 0, 0xffff6f86u, 0xffff6f86u);
    } else if (flat) {
        Oval(&p, 0, 0.3f, 0.09f, 0.07f, 0, ink, ink);
    } else if (ball->character == KDC_CHARACTER_KURVY) {
        Stroke(&p, -0.1f, 0.24f, 0.02f, 0.29f, 0.06f, ink);
        Stroke(&p, 0.02f, 0.29f, 0.13f, 0.2f, 0.06f, ink);
    } else {
        Stroke(&p, -0.09f, 0.25f, 0, 0.3f, 0.06f, ink);
        Stroke(&p, 0, 0.3f, 0.09f, 0.25f, 0.06f, ink);
    }
}

/* ---- Abilities -------------------------------------------------------------------------- */

static const struct { const char *name; uint32_t color; } kAbilities[] = {
    {"", 0xff8a84a0u}, {"Stone", 0xffa98a6au}, {"Parasol", 0xffff7fb0u}, {"Fireball", 0xffff7a3cu},
    {"Needle", 0xffe0b23au}, {"Tornado", 0xff7fc4c0u}, {"Wheel", 0xffe05a5au}, {"Spark", 0xffb9d63cu},
    {"Hi-Jump", 0xff63c46eu}, {"Freeze", 0xff6fc1f2u}, {"UFO", 0xffa27be8u},
};
enum { ABILITIES = sizeof(kAbilities) / sizeof(kAbilities[0]) };

const char *KdcAbilityName(unsigned ability) { return kAbilities[ability < ABILITIES ? ability : 0].name; }
uint32_t KdcAbilityColor(unsigned ability) { return kAbilities[ability < ABILITIES ? ability : 0].color; }

void KdcAbilityDraw(KdcCanvas *c, float x, float y, float radius, unsigned ability, bool spent)
{
    if (!ability || ability >= ABILITIES) return;
    const uint32_t color = spent ? 0xff77738au : kAbilities[ability].color, white = spent ? 0xffcfccd8u : 0xffffffffu;
    const uint32_t dark = Shade(color & 0xffffff, -0.45f);
    const Pen p = {c, x, y, radius, 1, 0, 0};
    Oval(&p, 0, 0, 1, 1, 0, 0xff1b1730u, 0xff1b1730u);
    Oval(&p, 0, 0, 0.88f, 0.88f, 0, Shade(color & 0xffffff, 0.22f), Shade(color & 0xffffff, -0.2f));
    switch (ability) {
    case 1: { /* Stone */
        static const float rock[4][6] = {{-0.56f, 0.4f, -0.4f, -0.2f, 0.56f, 0.4f}, {-0.4f, -0.2f, 0.1f, -0.52f, 0.56f, 0.4f},
                                         {0.1f, -0.52f, 0.5f, -0.1f, 0.56f, 0.4f}, {-0.1f, 0.4f, 0.1f, -0.52f, 0.2f, 0.1f}};
        for (int i = 0; i < 4; ++i) Wedge(&p, rock[i], i == 3 ? 0x60000000u : white);
        break;
    }
    case 2: /* Parasol */
        Oval(&p, 0, -0.06f, 0.6f, 0.5f, 0, white, white);
        KdcCanvasRect(c, x - radius * 0.62f, y - radius * 0.06f, radius * 1.24f, radius * 0.55f, 0,
                      Shade(color & 0xffffff, -0.02f), Shade(color & 0xffffff, -0.13f));
        for (int i = -1; i <= 1; ++i) Oval(&p, (float)i * 0.4f, -0.04f, 0.2f, 0.12f, 0, dark, dark);
        Stroke(&p, 0, -0.1f, 0, 0.5f, 0.1f, white);
        Stroke(&p, 0, 0.5f, 0.16f, 0.5f, 0.1f, white);
        break;
    case 3: { /* Fireball */
        static const float flame[3][6] = {{-0.44f, 0.05f, -0.3f, -0.42f, 0, 0}, {-0.2f, 0, 0.06f, -0.66f, 0.3f, 0.02f},
                                          {0.05f, 0, 0.42f, -0.36f, 0.44f, 0.1f}};
        for (int i = 0; i < 3; ++i) Wedge(&p, flame[i], white);
        Oval(&p, 0, 0.18f, 0.45f, 0.38f, 0, white, white);
        Oval(&p, 0, 0.28f, 0.22f, 0.22f, 0, color, color);
        break;
    }
    case 4: /* Needle */
        for (int i = 0; i < 8; ++i) {
            const float a = (float)i * PI / 4;
            const float at[6] = {0.64f * cosf(a), 0.64f * sinf(a), 0.3f * cosf(a + 0.6f), 0.3f * sinf(a + 0.6f),
                                 0.3f * cosf(a - 0.6f), 0.3f * sinf(a - 0.6f)};
            Wedge(&p, at, white);
        }
        Oval(&p, 0, 0, 0.32f, 0.32f, 0, white, white);
        Oval(&p, 0, 0, 0.15f, 0.15f, 0, dark, dark);
        break;
    case 5: /* Tornado */
        for (int i = 0; i < 5; ++i)
            Oval(&p, i & 1 ? 0.06f : -0.04f, -0.44f + 0.23f * (float)i, 0.54f - 0.1f * (float)i, 0.095f, 0.08f, white, white);
        break;
    case 6: /* Wheel */
        Oval(&p, 0, 0, 0.58f, 0.58f, 0, white, white);
        Oval(&p, 0, 0, 0.38f, 0.38f, 0, color, color);
        for (int i = 0; i < 3; ++i) {
            const float a = (float)i * PI / 3;
            Stroke(&p, 0.45f * cosf(a), 0.45f * sinf(a), -0.45f * cosf(a), -0.45f * sinf(a), 0.1f, white);
        }
        break;
    case 7: { /* Spark */
        static const float bolt[2][6] = {{0.2f, -0.66f, -0.42f, 0.1f, 0.12f, 0.08f}, {-0.2f, 0.66f, 0.42f, -0.12f, -0.12f, -0.08f}};
        for (int i = 0; i < 2; ++i) Wedge(&p, bolt[i], white);
        break;
    }
    case 8: { /* Hi-Jump */
        static const float arrow[6] = {0, -0.64f, -0.46f, -0.08f, 0.46f, -0.08f};
        Wedge(&p, arrow, white);
        Stroke(&p, 0, -0.1f, 0, 0.22f, 0.26f, white);
        Stroke(&p, -0.34f, 0.5f, 0.34f, 0.5f, 0.12f, white);
        break;
    }
    case 9: /* Freeze */
        for (int i = 0; i < 3; ++i) {
            const float a = (float)i * PI / 3 + PI / 6, cs = cosf(a), sn = sinf(a);
            Stroke(&p, 0.6f * cs, 0.6f * sn, -0.6f * cs, -0.6f * sn, 0.1f, white);
            for (int end = -1; end <= 1; end += 2)
                for (int side = -1; side <= 1; side += 2) {
                    const float e = (float)end, b = a + (float)side * 0.75f;
                    Stroke(&p, 0.36f * e * cs, 0.36f * e * sn, 0.36f * e * cs + 0.2f * e * cosf(b),
                           0.36f * e * sn + 0.2f * e * sinf(b), 0.08f, white);
                }
        }
        break;
    default: /* UFO */
        Oval(&p, 0, -0.14f, 0.32f, 0.34f, 0, 0xffd9f0ffu, 0xffa9c8f0u);
        Oval(&p, 0, 0.1f, 0.64f, 0.24f, 0, white, 0xffc9c3dau);
        for (int i = -1; i <= 1; ++i) Oval(&p, 0.32f * (float)i, 0.12f, 0.075f, 0.075f, 0, dark, dark);
        break;
    }
}

void KdcTomatoDraw(KdcCanvas *c, float x, float y, float radius, bool eaten)
{
    const Pen p = {c, x, y, radius, 1, 0, 0};
    const uint32_t ink = 0xff2a1230u;
    if (eaten) {
        /* Two leaves on an empty place. */
        for (int side = -1; side <= 1; side += 2) {
            const float s = (float)side;
            Oval(&p, 0.36f * s, 0.10f * s, 0.52f, 0.27f, -0.55f, 0x90203828u, 0x90203828u);
            Oval(&p, 0.36f * s, 0.10f * s, 0.43f, 0.19f, -0.55f, 0xa86fae7cu, 0xa84a8a5cu);
        }
        return;
    }
    Oval(&p, 0, 0.12f, 1.0f, 0.88f, 0, ink, ink);
    Oval(&p, 0, 0.12f, 0.88f, 0.76f, 0, 0xffff6a4eu, 0xffd81c34u);
    Oval(&p, -0.42f, -0.16f, 0.26f, 0.15f, -0.6f, 0xe0ffffffu, 0x60ffffffu);
    /* The M. */
    static const float kLetter[5][2] = {{-0.34f, 0.54f}, {-0.28f, 0.06f}, {0, 0.36f}, {0.28f, 0.06f}, {0.34f, 0.54f}};
    for (int i = 0; i < 4; ++i)
        Stroke(&p, kLetter[i][0], kLetter[i][1], kLetter[i + 1][0], kLetter[i + 1][1], 0.17f, 0xffffffffu);
    /* A crown of leaves. */
    for (int pass = 0; pass < 2; ++pass) {
        const float grow = pass ? 0 : 0.09f;
        const uint32_t top = pass ? 0xff8ee060u : ink, low = pass ? 0xff35a848u : ink;
        Stroke(&p, 0, -0.62f, 0.10f, -0.98f, 0.16f + 2 * grow, low);
        Oval(&p, -0.36f, -0.55f, 0.40f + grow, 0.15f + grow, 0.34f, top, low);
        Oval(&p, 0.36f, -0.55f, 0.40f + grow, 0.15f + grow, -0.34f, top, low);
        Oval(&p, 0, -0.46f, 0.15f + grow, 0.30f + grow, 0, top, low);
    }
}

void KdcStarDraw(KdcCanvas *c, float x, float y, float radius, uint32_t top, uint32_t bottom)
{
    float px[10], py[10];
    for (int i = 0; i < 10; ++i) {
        const float a = (float)i * PI / 5 - PI / 2, r = i & 1 ? radius * 0.5f : radius;
        px[i] = x + r * cosf(a);
        py[i] = y + r * sinf(a);
    }
    const uint32_t middle = KdcCanvasMix(top, bottom, 0.5f);
    KdcCanvasEllipse(c, x, y, radius * 0.5f, radius * 0.5f, 0, KdcCanvasMix(top, bottom, 0.25f), KdcCanvasMix(top, bottom, 0.75f));
    for (int i = 0; i < 10; i += 2) {
        const int before = (i + 9) % 10, after = i + 1;
        const float inward = 0.12f; /* overlaps the middle, so that no seam shows */
        KdcCanvasTriangle(c, px[i], py[i], px[before] + (x - px[before]) * inward, py[before] + (y - py[before]) * inward,
                          px[after] + (x - px[after]) * inward, py[after] + (y - py[after]) * inward,
                          i == 0 ? top : i == 4 || i == 6 ? bottom : middle);
    }
}
