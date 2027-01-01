/* See ball_figure.h. */
#include "ball_figure.h"

#include "host_parallel.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SPAN 2.3f                   /* radii from the middle of a figure to the edge of its picture */
#define RIDE_SPAN 2.15f             /* the same for a star with its rider, in sizes of the star */
#define LEAN 0.30f                  /* how far the viewer looks down, in radians */
enum { MOST = 512, ROWS = 16, BANDS = 12, PIECES = KDC_BALL_PARTS + 1 };

typedef struct { float x, y, z; } Vec;
static Vec V(float x, float y, float z) { return (Vec){x, y, z}; }
static Vec Add(Vec a, Vec b) { return V(a.x + b.x, a.y + b.y, a.z + b.z); }
static Vec Scale(Vec a, float s) { return V(a.x * s, a.y * s, a.z * s); }
static Vec Mul(Vec a, Vec b) { return V(a.x * b.x, a.y * b.y, a.z * b.z); }
static float Dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec Mix(Vec a, Vec b, float t) { return Add(a, Scale(Add(b, Scale(a, -1)), t)); }
static Vec Unit(Vec a) { return Scale(a, 1 / sqrtf(fmaxf(1e-12f, Dot(a, a)))); }
static float Step(float from, float to, float x)
{
    const float t = fmaxf(0, fminf(1, (x - from) / (to - from)));
    return t * t * (3 - 2 * t);
}
static Vec Turn(const float m[9], Vec a)
{
    return V(m[0] * a.x + m[1] * a.y + m[2] * a.z, m[3] * a.x + m[4] * a.y + m[5] * a.z, m[6] * a.x + m[7] * a.y + m[8] * a.z);
}

typedef struct {
    const KdcBallPart *part;
    float axes[9], back[9], normal[9];      /* its own to the picture's, the reverse, for directions */
    Vec at;
    bool sphere;
} Piece;

/* What lies in front at one point: of a sphere `own`, of a mesh a triangle and `own.y`, `own.z`, the
 * shares of its second and third corner. */
typedef struct { float depth; int piece; const KdcPropVertex *triangle; Vec own; } Sample;
typedef struct { int piece; Vec own, normal, paint; int slot; } Surface;

typedef struct {
    Piece piece[PIECES];
    unsigned count;
    const uint8_t *face;
    float span;                     /* from the middle to the edge */
    float light;                    /* of the scene: 1, or less as it fades */
    float hole_x, hole_y, hole_rx, hole_ry;     /* as KdcPartsFigure.hole */
    int side;                       /* pixels; four samples each */
    int x0, x1, y0, y1;             /* the pixels that the pieces can reach */
    Sample *samples;                /* of one stripe for each task */
    uint32_t *pixels;
} Scene;

/* In the picture x goes right, y up and z to the viewer. */
static void Inverse(const float m[9], float out[9])
{
    const float a = m[4] * m[8] - m[5] * m[7], b = m[5] * m[6] - m[3] * m[8], c = m[3] * m[7] - m[4] * m[6];
    const float whole = m[0] * a + m[1] * b + m[2] * c, k = fabsf(whole) > 1e-12f ? 1 / whole : 0;
    const float r[9] = {a, m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4], b, m[0] * m[8] - m[2] * m[6],
                        m[2] * m[3] - m[0] * m[5], c, m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3]};
    for (unsigned i = 0; i < 9; ++i) out[i] = r[i] * k;
}

static float Place(const Scene *s, float at) { return ((at + 0.5f) / (2 * (float)s->side) - 0.5f) * 2 * s->span; }
static float Pixel(const Scene *s, float at) { return (at / (2 * s->span) + 0.5f) * 2 * (float)s->side - 0.5f; }

static Surface SurfaceOf(const Sample *s)
{
    const KdcPropVertex *v = s->triangle;
    if (!v) return (Surface){s->piece, s->own, s->own, V(1, 1, 1), 0};
    const float b = s->own.y, c = s->own.z, a = 1 - b - c;
#define ALONG(field) (a * (float)v[0].field + b * (float)v[1].field + c * (float)v[2].field)
    return (Surface){s->piece, V(ALONG(x), ALONG(y), ALONG(z)), V(ALONG(normal[0]), ALONG(normal[1]), ALONG(normal[2])),
                     Scale(V(ALONG(color[0]), ALONG(color[1]), ALONG(color[2])), 1 / 255.0f), v[0].color[3] > 229 ? 8 : v[0].color[3] & 7};
#undef ALONG
}

/* A sphere under any axes, met exactly by every line of sight. */
static void Sphere(const Scene *s, int index, Sample *out, int y0, int y1)
{
    const Piece *p = &s->piece[index];
    const float *b = p->back;
    const Vec way = V(b[2], b[5], b[8]);
    const float a = Dot(way, way);
    if (a < 1e-12f) return;             /* pressed to nothing */
    float wide = 0, high = 0;
    for (unsigned k = 0; k < 3; ++k) { wide += p->axes[k] * p->axes[k]; high += p->axes[3 + k] * p->axes[3 + k]; }
    wide = sqrtf(wide); high = sqrtf(high);
    const int width = 2 * s->side;
    const int x0 = (int)fmaxf(2 * (float)s->x0, floorf(Pixel(s, p->at.x - wide))), x1 = (int)fminf(2 * (float)s->x1, ceilf(Pixel(s, p->at.x + wide)) + 1);
    for (int y = y0; y < y1; ++y) {
        const float up = -Place(s, (float)y) - p->at.y;
        if (fabsf(up) > high) continue;
        for (int x = x0; x < x1; ++x) {
            const float side = Place(s, (float)x) - p->at.x;
            const Vec from = V(b[0] * side + b[1] * up, b[3] * side + b[4] * up, b[6] * side + b[7] * up);
            const float half = Dot(from, way), rest = half * half - a * (Dot(from, from) - 1);
            if (rest < 0) continue;
            const float z = (-half + sqrtf(rest)) / a;
            if (z + p->at.z <= out[(y - y0) * width + x].depth) continue;
            out[(y - y0) * width + x] = (Sample){z + p->at.z, index, NULL, Add(from, Scale(way, z))};
        }
    }
}

static void Mesh(const Scene *s, int index, const KdcPropVertex *v, unsigned count, Sample *out, int y0, int y1)
{
    const Piece *p = &s->piece[index];
    const int width = 2 * s->side;
    for (unsigned i = 0; i + 2 < count; i += 3, v += 3) {
        Vec at[3];
        float x[3], y[3];
        for (unsigned k = 0; k < 3; ++k) {
            at[k] = Add(p->at, Turn(p->axes, V(v[k].x, v[k].y, v[k].z)));
            x[k] = Pixel(s, at[k].x);
            y[k] = Pixel(s, -at[k].y);
        }
        const int top = (int)fmaxf((float)y0, ceilf(fminf(y[0], fminf(y[1], y[2]))));
        const int bottom = (int)fminf((float)y1 - 1, floorf(fmaxf(y[0], fmaxf(y[1], y[2]))));
        const int left = (int)fmaxf(2 * (float)s->x0, ceilf(fminf(x[0], fminf(x[1], x[2]))));
        const int right = (int)fminf(2 * (float)s->x1 - 1, floorf(fmaxf(x[0], fmaxf(x[1], x[2]))));
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (fabsf(area) < 1e-6f || top > bottom || left > right) continue;
        /* The shares of the corners change evenly along a row. */
        const float whole = 1 / area, b_step = (y[2] - y[0]) * whole, c_step = -(y[1] - y[0]) * whole;
        for (int row = top; row <= bottom; ++row) {
            const float py = (float)row, b_0 = (-x[0] * (y[2] - y[0]) - (x[2] - x[0]) * (py - y[0])) * whole;
            const float c_0 = ((x[1] - x[0]) * (py - y[0]) + x[0] * (y[1] - y[0])) * whole;
            Sample *to = &out[(row - y0) * width + left];
            for (int column = left; column <= right; ++column, ++to) {
                const float b = b_0 + b_step * (float)column, c = c_0 + c_step * (float)column, a = 1 - b - c;
                if (a < 0 || b < 0 || c < 0) continue;
                const float depth = a * at[0].z + b * at[1].z + c * at[2].z;
                if (depth > to->depth) *to = (Sample){depth, index, v, V(0, b, c)};
            }
        }
    }
}

static Vec Rgb(uint32_t c) { return Scale(V((float)(c >> 16 & 255), (float)(c >> 8 & 255), (float)(c & 255)), 1 / 255.0f); }

static void Face(const uint8_t *face, float u, float v, float out[4])
{
    u = fmaxf(0, fminf(KDC_FACE_SIDE - 1.001f, u * KDC_FACE_SIDE - 0.5f));
    v = fmaxf(0, fminf(KDC_FACE_SIDE - 1.001f, v * KDC_FACE_SIDE - 0.5f));
    const int x = (int)u, y = (int)v;
    const float s = u - (float)x, t = v - (float)y;
    const uint8_t *a = face + 4 * (y * KDC_FACE_SIDE + x), *b = a + 4 * KDC_FACE_SIDE;
    for (unsigned k = 0; k < 4; ++k)
        out[k] = (((float)a[k] * (1 - s) + (float)a[4 + k] * s) * (1 - t) + ((float)b[k] * (1 - s) + (float)b[4 + k] * s) * t) / 255;
}

static Vec Lift(Vec base, Vec light)
{
    const Vec lit = Mul(base, V(fminf(light.x, 1), fminf(light.y, 1), fminf(light.z, 1)));
    const Vec more = V(fmaxf(light.x - 1, 0), fmaxf(light.y - 1, 0), fmaxf(light.z - 1, 0));
    return Add(lit, Scale(Mul(Mul(V(1 - lit.x, 1 - lit.y, 1 - lit.z), lit), more), 1.4f));
}
static Vec Toward(Vec lit, Vec much) { return Add(lit, Mul(V(1 - lit.x, 1 - lit.y, 1 - lit.z), much)); }

/* An actor's wide mouth and laughing eyes at `x`, `z` of his face: how much of the lips, of the
 * inside and of the tongue, and of the eyes' lines. */
typedef struct { float lips, inside, tongue, eyes; } Laugh;
static Laugh LaughAt(float x, float z, float smile)
{
    Laugh l;
    const float a = fabsf(x);
    l.eyes = a > 0.06f && a < 0.36f ? 1 - Step(0.022f, 0.050f, fabsf(z - 0.27f + 5.0f * (a - 0.21f) * (a - 0.21f))) : 0;
    /* Straight above with the corners drawn up, and round below. */
    const float wide = 0.11f + 0.09f * smile, deep = 0.06f + 0.20f * smile, k = x / wide;
    const float top = -0.165f + 0.055f * k * k, round = sqrtf(fmaxf(0, 1 - k * k)), low = top - deep * round;
    const float in = fminf((wide - a) * 1.2f, fminf(top - z, (z - low) * (0.45f + 0.55f * round)));
    l.lips = Step(-0.030f, -0.008f, in);
    l.inside = Step(0.000f, 0.020f, in);
    const float tx = x / (wide * 0.66f), tz = (z - (-0.165f - deep * 0.92f)) / (deep * 0.50f);
    l.tongue = (1 - Step(0.82f, 1.10f, sqrtf(tx * tx + tz * tz))) * l.inside;
    return l;
}

/* As kHwPropFragment of src/course_orbit_hw_shader.h, under one lamp of a studio. */
static Vec Shade(const Scene *s, const Surface *at)
{
    const Piece *p = &s->piece[at->piece];
    const KdcBallPart *part = p->part;
    const Vec lamp = Unit(V(-0.42f, 0.72f, 0.62f)), warm = V(0.96f, 0.92f, 0.84f);
    const Vec above = V(0.86f, 0.92f, 1), below = V(0.78f, 0.62f, 0.80f);
    Vec n = Unit(Turn(p->normal, at->normal));
    if (n.z < 0) n = Scale(n, -1);
    const Vec base = at->slot == 8 ? at->paint : Mul(Rgb(part->colors[at->slot]), at->paint);
    const bool ramp = at->slot == 0 && part->ramp;
    const float sunny = Dot(n, lamp), wrapped = Step(-0.55f, 0.95f, sunny);
    const Vec shaded = ramp ? Rgb(part->colors[1]) : Mul(base, V(0.66f, 0.60f, 0.74f));
    const Vec deep = ramp ? Rgb(part->colors[2]) : Mul(base, V(0.40f, 0.34f, 0.50f));
    Vec body = Mix(shaded, base, Step(0.18f, 0.72f, wrapped));
    body = Mix(Mix(shaded, deep, 0.55f), body, Step(0, 0.34f, wrapped));
    const Vec sky = Mix(below, above, 0.5f + 0.5f * n.y);
    Vec light = Add(V(0.8f + 0.2f * sky.x, 0.8f + 0.2f * sky.y, 0.8f + 0.2f * sky.z), Scale(warm, fmaxf(0, sunny) * 0.55f));
    light = Scale(light, 0.8f + 0.2f * Step(-0.95f, 0.1f, n.y));
    float ink = 0, shine = 0;
    Laugh laugh = {0, 0, 0, 0};
    if (part->face && s->face && at->own.y > 0) {
        const float out = sqrtf(at->own.x * at->own.x + at->own.z * at->own.z), bend = out > 0.001f ? asinf(fminf(out, 1)) / out : 1;
        const float front = Step(0, 0.25f, at->own.y);
        float drawn[4];
        Face(s->face, 0.5f + 0.5f * at->own.x * bend, 0.5f - 0.5f * at->own.z * bend, drawn);
        ink = (part->asleep ? drawn[3] : drawn[0]) * front;
        shine = part->asleep ? 0 : drawn[2] * front;
        if (part->smile > 0.02f || part->joy) {
            const float x = at->own.x * bend, z = at->own.z * bend;
            laugh = LaughAt(x, z, part->smile);
            /* In place of the small mouth, and of the open eyes. */
            const float own_mouth = part->smile > 0.02f ? 1 - Step(-0.10f, -0.04f, z) : 0, own_eyes = part->joy ? Step(-0.10f, -0.04f, z) : 0;
            ink *= 1 - fmaxf(own_mouth, own_eyes);
            shine *= 1 - own_eyes;
            if (part->joy) ink = fmaxf(ink, laugh.eyes * front);
            if (part->smile <= 0.02f) laugh.lips = laugh.inside = laugh.tongue = 0;
            laugh.lips *= front; laugh.inside *= front; laugh.tongue *= front;
        }
        body = Mix(body, Mix(Rgb(part->colors[2]), Rgb(part->colors[1]), 0.35f), drawn[1] * front * 0.62f);
    }
    Vec lit = Lift(body, light);
    const float half = fmaxf(1e-6f, Dot(n, Unit(Add(lamp, V(0, 0, 1)))));
    const float spot = (powf(half, 46) * 0.55f + powf(half, 9) * 0.16f) * part->gloss;
    lit = Toward(lit, V(spot, spot, spot));
    const float edge = powf(fmaxf(1 - n.z, 1e-6f), 3.2f) * (0.22f + 0.40f * Step(-0.4f, 0.8f, n.y)) * (0.45f + 0.55f * part->gloss);
    lit = Toward(lit, Scale(Mix(V(1, 1, 1), above, 0.35f), edge));
    lit = Mix(lit, Rgb(part->colors[5]), ink);
    lit = Mix(lit, V(0.98f, 0.98f, 0.98f), shine);
    lit = Mix(lit, V(0.30f, 0.03f, 0.10f), laugh.lips);
    lit = Mix(lit, V(0.62f, 0.07f, 0.18f), laugh.inside);
    lit = Mix(lit, V(1.00f, 0.46f, 0.54f), laugh.tongue);
    lit = Add(lit, Scale(base, part->glow));
    return V(fmaxf(0, fminf(1, lit.x)), fmaxf(0, fminf(1, lit.y)), fmaxf(0, fminf(1, lit.z)));
}

static void Bounds(Scene *s, const KdcPropVertex *vertices, const KdcShapeRange *ranges)
{
    float low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f};
    for (unsigned i = 0; i < s->count; ++i) {
        const Piece *p = &s->piece[i];
        const float at[2] = {p->at.x, -p->at.y};
        float least[2] = {1e9f, 1e9f}, most[2] = {-1e9f, -1e9f};
        if (p->sphere) {
            for (unsigned k = 0; k < 2; ++k) {
                const float *a = &p->axes[3 * k];
                most[k] = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
                least[k] = -most[k];
            }
        } else {
            const KdcPropVertex *v = vertices + ranges[p->part->shape].first;
            for (unsigned n = 0; n < ranges[p->part->shape].count; ++n, ++v) {
                const Vec to = Turn(p->axes, V(v->x, v->y, v->z));
                least[0] = fminf(least[0], to.x); most[0] = fmaxf(most[0], to.x);
                least[1] = fminf(least[1], -to.y); most[1] = fmaxf(most[1], -to.y);
            }
        }
        for (unsigned k = 0; k < 2; ++k) {
            low[k] = fminf(low[k], at[k] + least[k]);
            high[k] = fmaxf(high[k], at[k] + most[k]);
        }
    }
    const float side = (float)s->side;
    s->x0 = (int)fmaxf(0, floorf(Pixel(s, low[0]) / 2) - 1); s->x1 = (int)fminf(side, ceilf(Pixel(s, high[0]) / 2) + 2);
    s->y0 = (int)fmaxf(0, floorf(Pixel(s, low[1]) / 2) - 1); s->y1 = (int)fminf(side, ceilf(Pixel(s, high[1]) / 2) + 2);
}

static void Stripe(void *context, unsigned index)
{
    Scene *s = context;
    const int width = 2 * s->side, y0 = s->y0 + (int)index * ROWS, rows = y0 + ROWS < s->y1 ? ROWS : s->y1 - y0;
    Sample *samples = s->samples + (size_t)index * ROWS * 2 * (size_t)width;
    for (int y = 0; y < rows * 2; ++y)
        for (int x = 2 * s->x0; x < 2 * s->x1; ++x) samples[y * width + x].depth = -1e9f;
    KdcShapeRange ranges[KDC_SHAPES];
    unsigned count;
    const KdcPropVertex *vertices = KdcShapeVertices(ranges, &count);
    for (unsigned i = 0; i < s->count; ++i) {
        const KdcShapeRange *range = &ranges[s->piece[i].part->shape];
        if (s->piece[i].sphere) Sphere(s, (int)i, samples, 2 * y0, 2 * (y0 + rows));
        else Mesh(s, (int)i, vertices + range->first, range->count, samples, 2 * y0, 2 * (y0 + rows));
    }
    for (int y = 0; y < rows; ++y)
        for (int x = s->x0; x < s->x1; ++x) {
            const Sample *four[4] = {&samples[2 * y * width + 2 * x], &samples[2 * y * width + 2 * x + 1],
                                     &samples[(2 * y + 1) * width + 2 * x], &samples[(2 * y + 1) * width + 2 * x + 1]};
            Vec sum = V(0, 0, 0);
            unsigned hit = 0;
            if (four[0]->depth < -1e8f && four[1]->depth < -1e8f && four[2]->depth < -1e8f && four[3]->depth < -1e8f) {
                s->pixels[(y0 - s->y0 + y) * (s->x1 - s->x0) + x - s->x0] = 0;
                continue;
            }
            Surface at[4];
            for (unsigned k = 0; k < 4; ++k) if (four[k]->depth > -1e8f) at[k] = SurfaceOf(four[k]);
            const bool one = four[0]->depth > -1e8f && four[1]->depth > -1e8f && four[2]->depth > -1e8f && four[3]->depth > -1e8f &&
                at[0].piece == at[1].piece && at[0].piece == at[2].piece && at[0].piece == at[3].piece &&
                at[0].slot == at[1].slot && at[0].slot == at[2].slot && at[0].slot == at[3].slot;
            if (one) {
                Surface middle = at[0];
                middle.own = Scale(Add(Add(at[0].own, at[1].own), Add(at[2].own, at[3].own)), 0.25f);
                middle.normal = Add(Add(at[0].normal, at[1].normal), Add(at[2].normal, at[3].normal));
                sum = Scale(Shade(s, &middle), 4);
                hit = 4;
            } else for (unsigned k = 0; k < 4; ++k) {
                if (four[k]->depth < -1e8f) continue;
                sum = Add(sum, Shade(s, &at[k]));
                ++hit;
            }
            if (s->hole_rx > 0) {
                const float px = Place(s, 2 * (float)x + 0.5f) - s->hole_x, py = Place(s, 2 * (float)y + 2 * (float)y0 + 0.5f) - s->hole_y;
                const float r = sqrtf(px * px / (s->hole_rx * s->hole_rx) + py * py / (s->hole_ry * s->hole_ry)), edge = 2 * s->span / (float)s->side / s->hole_ry;
                if (py > 0) {
                    const float keep = fmaxf(0, fminf(1, (1 - r) / edge + 0.5f));
                    sum = Scale(sum, keep);
                    hit = (unsigned)lrintf((float)hit * 64 * keep);
                } else hit *= 64;
            } else hit *= 64;
            const float to = 255 / 4.0f * s->light;
            s->pixels[(y0 - s->y0 + y) * (s->x1 - s->x0) + x - s->x0] = (uint32_t)(hit * 255 / 256) << 24 | (uint32_t)(sum.x * to) << 16 |
                (uint32_t)(sum.y * to) << 8 | (uint32_t)(sum.z * to);
        }
}

const uint8_t *KdcFigureFace(void)
{
    static uint8_t face[KDC_FACE_SIDE * KDC_FACE_SIDE * 4];
    static bool made;
    if (made) return face;
    made = true;
    for (int y = 0; y < KDC_FACE_SIDE; ++y)
        for (int x = 0; x < KDC_FACE_SIDE; ++x) {
            const float u = ((float)x + 0.5f) * 2 / KDC_FACE_SIDE - 1, v = 1 - ((float)y + 0.5f) * 2 / KDC_FACE_SIDE, a = fabsf(u);
#define INSIDE(cx, cy, rx, ry) (1 - Step(0.86f, 1.14f, sqrtf((a - (cx)) * (a - (cx)) / ((rx) * (rx)) + (v - (cy)) * (v - (cy)) / ((ry) * (ry)))))
            const float mouth = INSIDE(0.0f, -0.20f, 0.13f, 0.09f), eye = INSIDE(0.21f, 0.20f, 0.085f, 0.23f);
            const float lid = a > 0.1f && a < 0.32f ? 1 - Step(0.02f, 0.05f, fabsf(v - 0.12f - 3 * (a - 0.21f) * (a - 0.21f))) : 0;
            uint8_t *to = face + 4 * (y * KDC_FACE_SIDE + x);
            to[0] = (uint8_t)(255 * fmaxf(eye, mouth));
            to[1] = (uint8_t)(255 * INSIDE(0.47f, -0.06f, 0.13f, 0.07f));
            to[2] = (uint8_t)(255 * INSIDE(0.21f, 0.30f, 0.045f, 0.09f));
            to[3] = (uint8_t)(255 * fmaxf(lid, mouth));
#undef INSIDE
        }
    return face;
}

static uint32_t Color(uint16_t c) { return (uint32_t)(c & 31) << 19 | (uint32_t)(c >> 5 & 31) << 11 | (uint32_t)(c >> 10 & 31) << 3; }

/* `body` turns the axes of the parts into the picture's; their middle is at `middle`. */
static void Assemble(Scene *s, const KdcBallPart *parts, unsigned count, const float body[9], float size, Vec middle)
{
    for (unsigned i = 0; i < count && s->count < PIECES; ++i) {
        if (parts[i].kind != KDC_PROP_SOLID) continue;
        Piece *p = &s->piece[s->count++];
        p->part = &parts[i];
        p->sphere = parts[i].shape == KDC_SHAPE_SPHERE;
        for (unsigned r = 0; r < 3; ++r)
            for (unsigned k = 0; k < 3; ++k) {
                p->axes[r * 3 + k] = 0;
                for (unsigned m = 0; m < 3; ++m) p->axes[r * 3 + k] += size * body[r * 3 + m] * (float)parts[i].axes[m * 3 + k];
            }
        p->at = Add(middle, Scale(Turn(body, V((float)parts[i].place[0], (float)parts[i].place[1], (float)parts[i].place[2])), size));
        Inverse(p->axes, p->back);
        for (unsigned r = 0; r < 3; ++r)
            for (unsigned k = 0; k < 3; ++k) p->normal[r * 3 + k] = p->back[k * 3 + r];
    }
}

typedef struct { KdcCanvas canvas; const KdcImage *image; float x, y, scale; int y0, y1; } Laying;

static void Lay(void *context, unsigned band)
{
    const Laying *l = context;
    KdcCanvas c = l->canvas;
    c.clip_y0 = l->y0 + (l->y1 - l->y0) * (int)band / BANDS;
    c.clip_y1 = l->y0 + (l->y1 - l->y0) * ((int)band + 1) / BANDS;
    KdcCanvasImage(&c, l->image, l->x, l->y, l->scale, l->scale, 1);
}

/* The middle of the scene comes to x, y; one of its units is `unit` long. */
static void Present(KdcCanvas *c, Scene *s, float x, float y, float unit)
{
    static Sample *samples;
    static size_t held;
    s->side = (int)fminf(MOST, fmaxf(24, ceilf(2 * s->span * unit)));
    KdcShapeRange ranges[KDC_SHAPES];
    unsigned shapes;
    Bounds(s, KdcShapeVertices(ranges, &shapes), ranges);       /* the shapes are made once, before the threads ask */
    if (s->x1 <= s->x0 || s->y1 <= s->y0) return;
    const unsigned stripes = (unsigned)((s->y1 - s->y0 + ROWS - 1) / ROWS);
    const size_t need = (size_t)stripes * ROWS * 2 * 2 * (size_t)s->side;
    if (held < need) {
        free(samples);
        samples = malloc(need * sizeof(*samples));
        held = samples ? need : 0;
    }
    const int wide = s->x1 - s->x0, high = s->y1 - s->y0;
    s->samples = samples;
    s->pixels = malloc((size_t)wide * (size_t)high * sizeof(*s->pixels));
    if (s->samples && s->pixels) {
        KdcParallelFor(stripes, Stripe, s);
        /* Drawn at about its own size, it needs no smaller copies. */
        const KdcImage image = {.width = wide, .height = high, .levels = {s->pixels},
                                .anchor_x = (float)s->side * 0.5f - (float)s->x0, .anchor_y = (float)s->side * 0.5f - (float)s->y0};
        const float scale = 2 * s->span * unit / (float)s->side;
        /* In bands over the rows that it can touch. */
        const float top = y - image.anchor_y * scale;
        Laying l = {.canvas = *c, .image = &image, .x = x, .y = y, .scale = scale,
                    .y0 = (int)fmaxf((float)c->clip_y0, floorf(top) - 2),
                    .y1 = (int)fminf((float)c->clip_y1, ceilf(top + (float)high * scale) + 2)};
        if (l.y1 > l.y0) KdcParallelFor(BANDS, Lay, &l);
    }
    free(s->pixels);
}

static void Row(const uint16_t shades[5], uint32_t row[16])
{
    memset(row, 0, 16 * sizeof(*row));
    row[1] = 0x200818;
    for (unsigned i = 0; i < 5; ++i) row[2 + i] = Color(shades[i]);
    row[7] = 0xf8f8f8;
}

void KdcFigureDraw(KdcCanvas *c, float x, float y, float radius, const KdcFigure *f)
{
    uint32_t row[16];
    Row(f->shades, row);
    const KdcBallMotion ball = {.valid = true, .legs = 1, .size = 1, .frames = f->frames, .form_frames = f->frames, .form = f->form,
                                .spin = f->frames * 0.12};
    KdcBallPart parts[KDC_BALL_PARTS];
    const unsigned count = KdcBallParts(&ball, row, (unsigned)f->character, 0, parts);
    static Scene scene;
    scene = (Scene){.face = f->face ? f->face : KdcFigureFace(), .span = SPAN, .light = 1};
    /* He keeps his size: what is pressed out of his height goes to the sides. */
    const float tall = expf(-0.55f * f->squash) * (1 + 0.014f * sinf((float)f->frames * 0.055f)), wide = 1 / sqrtf(tall);
    const float co = cosf(f->turn), si = sinf(f->turn), cp = cosf(LEAN), sp = sinf(LEAN);
    /* His right is on the viewer's left. */
    const float body[9] = {-co * wide, si * wide, 0,
                           -sp * si * wide, -sp * co * wide, cp * tall,
                           cp * si * wide, cp * co * wide, sp * tall};
    const float lift = 0.92f + 0.27f, ground = lift * tall * cp;     /* from the soles to the middle */
    Assemble(&scene, parts, count, body, 1, V(0, 0, 0));
    Present(c, &scene, x, y - ground * radius, radius);
}

/* A star that faces the viewer: `turn` to its left, `rock` with its point to its left, `back` leaning away. */
static void StarAxes(float turn, float rock, float back, float body[9])
{
    const float co = cosf(turn), si = sinf(turn), cb = cosf(back), sb = sinf(back), cr = cosf(rock), sr = sinf(rock);
    const Vec across = V(-co, 0, si), face = V(si * cb, sb, co * cb), up = V(-si * sb, cb, -co * sb);
    const Vec x = Add(Scale(across, cr), Scale(up, sr)), z = Add(Scale(up, cr), Scale(across, -sr));
    const float all[9] = {x.x, face.x, z.x, x.y, face.y, z.y, x.z, face.z, z.z};
    memcpy(body, all, sizeof(all));
}

static KdcBallPart StarPart(float glow)
{
    /* Only its outline is orange, as on the course. */
    return (KdcBallPart){.shape = KDC_SHAPE_STAR, .kind = KDC_PROP_SOLID, .axes = {1, 0, 0, 0, 1, 0, 0, 0, 1}, .colors = {0xffe848, 0xfcc430, 0xf89818},
                         .opacity = 1, .gloss = 1, .glow = glow, .ramp = true};
}

void KdcSolidStarDraw(KdcCanvas *c, float x, float y, float size, float turn, float rock, float glow, float light)
{
    static Scene scene;
    float body[9];
    const KdcBallPart star = StarPart(glow);
    scene = (Scene){.span = 1.15f, .light = light};
    StarAxes(turn, rock, 0.1f, body);
    Assemble(&scene, &star, 1, body, 1, V(0, 0, 0));
    Present(c, &scene, x, y, size);
}

void KdcRideDraw(KdcCanvas *c, float x, float y, float size, const KdcRideFigure *f)
{
    uint32_t row[16];
    Row(f->shades, row);
    const KdcBallMotion ball = {.valid = true, .form = KDC_FORM_RIDER, .left = KDC_FORM_RIDER, .time = 1000, .size = 1, .legs = 1,
                                .frames = f->frames, .form_frames = f->frames};
    KdcBallPart parts[KDC_BALL_PARTS];
    const KdcBallPart star = StarPart(f->glow);
    const unsigned count = KdcRiderParts(&ball, row, (unsigned)f->character, 0, 1, f->rush, 0, parts);
    static Scene scene;
    scene = (Scene){.face = f->face ? f->face : KdcFigureFace(), .span = RIDE_SPAN, .light = f->light};
    float body[9], own[9];
    StarAxes(f->turn, f->rock, 0.12f, body);
    const float tall = expf(-0.55f * f->squash), wide = 1 / sqrtf(tall);
    /* The star is stiffer than he is. */
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned k = 0; k < 3; ++k) own[r * 3 + k] = body[r * 3 + k] * (k == 2 ? 1 + 0.35f * (tall - 1) : 1 + 0.35f * (wide - 1));
    Assemble(&scene, &star, 1, own, 1, V(0, 0, 0));
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned k = 0; k < 3; ++k) own[r * 3 + k] = body[r * 3 + k] * (k == 2 ? tall : wide);
    const Vec lies = V(KDC_RIDER_ACROSS, KDC_RIDER_OUT, KDC_RIDER_UP + f->slides);
    Assemble(&scene, parts, count, own, (float)(KDC_BALL_RADIUS / KDC_RIDE_SIZE), Turn(body, lies));
    Present(c, &scene, x, y, size);
}

void KdcPartsDraw(KdcCanvas *c, float x, float y, float unit, const KdcPartsFigure *f)
{
    static Scene scene;
    scene = (Scene){.face = f->face ? f->face : KdcFigureFace(), .span = f->span, .light = f->light,
                    .hole_x = f->hole.x, .hole_y = f->hole.y, .hole_rx = f->hole.rx, .hole_ry = f->hole.ry};
    Assemble(&scene, f->parts, f->count, f->body, 1, V(0, 0, 0));
    Present(c, &scene, x, y, unit);
}
