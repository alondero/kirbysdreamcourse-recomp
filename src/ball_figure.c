/* See ball_figure.h. */
#include "ball_figure.h"

#include "host_parallel.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The picture reaches from -SPAN to SPAN radii around the middle of the ball. */
#define SPAN 2.3f
#define LEAN 0.30f                  /* how far the viewer looks down, in radians */
enum { MOST = 512, ROWS = 16 };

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

typedef struct { float depth; int piece; Vec own, normal, paint; int slot; } Sample;

typedef struct {
    Piece piece[KDC_BALL_PARTS];
    unsigned count;
    const uint8_t *face;
    int side;                       /* pixels; four samples each */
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

static float Place(const Scene *s, float at) { return ((at + 0.5f) / (2 * (float)s->side) - 0.5f) * 2 * SPAN; }
static float Pixel(const Scene *s, float at) { return (at / (2 * SPAN) + 0.5f) * 2 * (float)s->side - 0.5f; }

static void Put(Sample *to, float depth, int piece, Vec own, Vec normal, Vec paint, int slot)
{
    if (depth > to->depth) *to = (Sample){depth, piece, own, normal, paint, slot};
}

/* A sphere under any axes, met exactly by every line of sight. */
static void Sphere(const Scene *s, int index, Sample *out, int y0, int y1)
{
    const Piece *p = &s->piece[index];
    const float *b = p->back;
    const Vec way = V(b[2], b[5], b[8]);
    const float a = Dot(way, way);
    float wide = 0, high = 0;
    for (unsigned k = 0; k < 3; ++k) { wide += p->axes[k] * p->axes[k]; high += p->axes[3 + k] * p->axes[3 + k]; }
    wide = sqrtf(wide); high = sqrtf(high);
    const int width = 2 * s->side;
    const int x0 = (int)fmaxf(0, floorf(Pixel(s, p->at.x - wide))), x1 = (int)fminf((float)width, ceilf(Pixel(s, p->at.x + wide)) + 1);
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
            const Vec own = Add(from, Scale(way, z));
            Put(&out[(y - y0) * width + x], z + p->at.z, index, own, own, V(1, 1, 1), 0);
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
        const int left = (int)fmaxf(0, ceilf(fminf(x[0], fminf(x[1], x[2]))));
        const int right = (int)fminf((float)width - 1, floorf(fmaxf(x[0], fmaxf(x[1], x[2]))));
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (fabsf(area) < 1e-6f || top > bottom || left > right) continue;
        for (int row = top; row <= bottom; ++row)
            for (int column = left; column <= right; ++column) {
                const float px = (float)column, py = (float)row;
                const float b = ((px - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (py - y[0])) / area;
                const float c = ((x[1] - x[0]) * (py - y[0]) - (px - x[0]) * (y[1] - y[0])) / area, a = 1 - b - c;
                if (a < 0 || b < 0 || c < 0) continue;
                Sample *to = &out[(row - y0) * width + column];
                const float depth = a * at[0].z + b * at[1].z + c * at[2].z;
                if (depth <= to->depth) continue;
#define ALONG(field) (a * (float)v[0].field + b * (float)v[1].field + c * (float)v[2].field)
                Put(to, depth, index, V(ALONG(x), ALONG(y), ALONG(z)), V(ALONG(normal[0]), ALONG(normal[1]), ALONG(normal[2])),
                    Scale(V(ALONG(color[0]), ALONG(color[1]), ALONG(color[2])), 1 / 255.0f), v[0].color[3] > 229 ? 8 : v[0].color[3] & 7);
#undef ALONG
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

/* As kHwPropFragment of src/course_orbit_hw_shader.h, under one lamp of a studio. */
static Vec Shade(const Scene *s, const Sample *at)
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
    if (part->face && s->face && at->own.y > 0) {
        const float out = sqrtf(at->own.x * at->own.x + at->own.z * at->own.z), bend = out > 0.001f ? asinf(fminf(out, 1)) / out : 1;
        const float front = Step(0, 0.25f, at->own.y);
        float drawn[4];
        Face(s->face, 0.5f + 0.5f * at->own.x * bend, 0.5f - 0.5f * at->own.z * bend, drawn);
        ink = (part->asleep ? drawn[3] : drawn[0]) * front;
        shine = part->asleep ? 0 : drawn[2] * front;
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
    lit = Add(lit, Scale(base, part->glow));
    return V(fmaxf(0, fminf(1, lit.x)), fmaxf(0, fminf(1, lit.y)), fmaxf(0, fminf(1, lit.z)));
}

static void Stripe(void *context, unsigned index)
{
    Scene *s = context;
    const int width = 2 * s->side, y0 = (int)index * ROWS, rows = y0 + ROWS < s->side ? ROWS : s->side - y0;
    Sample *samples = s->samples + (size_t)index * ROWS * 2 * (size_t)width;
    for (int i = 0; i < rows * 2 * width; ++i) samples[i].depth = -1e9f;
    KdcShapeRange ranges[KDC_SHAPES];
    unsigned count;
    const KdcPropVertex *vertices = KdcShapeVertices(ranges, &count);
    for (unsigned i = 0; i < s->count; ++i) {
        const KdcShapeRange *range = &ranges[s->piece[i].part->shape];
        if (s->piece[i].sphere) Sphere(s, (int)i, samples, 2 * y0, 2 * (y0 + rows));
        else Mesh(s, (int)i, vertices + range->first, range->count, samples, 2 * y0, 2 * (y0 + rows));
    }
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < s->side; ++x) {
            const Sample *four[4] = {&samples[2 * y * width + 2 * x], &samples[2 * y * width + 2 * x + 1],
                                     &samples[(2 * y + 1) * width + 2 * x], &samples[(2 * y + 1) * width + 2 * x + 1]};
            Vec sum = V(0, 0, 0);
            unsigned hit = 0;
            const bool one = four[0]->depth > -1e8f && four[1]->depth > -1e8f && four[2]->depth > -1e8f && four[3]->depth > -1e8f &&
                four[0]->piece == four[1]->piece && four[0]->piece == four[2]->piece && four[0]->piece == four[3]->piece &&
                four[0]->slot == four[3]->slot;
            if (one) {
                Sample middle = *four[0];
                middle.own = Scale(Add(Add(four[0]->own, four[1]->own), Add(four[2]->own, four[3]->own)), 0.25f);
                middle.normal = Add(Add(four[0]->normal, four[1]->normal), Add(four[2]->normal, four[3]->normal));
                sum = Scale(Shade(s, &middle), 4);
                hit = 4;
            } else for (unsigned k = 0; k < 4; ++k) {
                if (four[k]->depth < -1e8f) continue;
                sum = Add(sum, Shade(s, four[k]));
                ++hit;
            }
            const float to = 255 / 4.0f;
            s->pixels[(y0 + y) * s->side + x] = (uint32_t)(hit * 255 / 4) << 24 | (uint32_t)(sum.x * to) << 16 |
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

void KdcFigureDraw(KdcCanvas *c, float x, float y, float radius, const KdcFigure *f)
{
    const int side = (int)fminf(MOST, fmaxf(24, ceilf(2 * SPAN * radius)));
    uint32_t row[16] = {0, 0x200818, Color(f->shades[0]), Color(f->shades[1]), Color(f->shades[2]), Color(f->shades[3]),
                        Color(f->shades[4]), 0xf8f8f8};
    const KdcBallMotion ball = {.valid = true, .legs = 1, .size = 1, .frames = f->frames, .form_frames = f->frames, .form = f->form,
                                .spin = f->frames * 0.12};
    KdcBallPart parts[KDC_BALL_PARTS];
    const unsigned count = KdcBallParts(&ball, row, (unsigned)f->character, 0, parts);
    static Scene scene;
    scene.count = 0;
    scene.face = f->face ? f->face : KdcFigureFace();
    scene.side = side;
    /* He keeps his size: what is pressed out of his height goes to the sides. */
    const float tall = expf(-0.55f * f->squash) * (1 + 0.014f * sinf((float)f->frames * 0.055f)), wide = 1 / sqrtf(tall);
    const float co = cosf(f->turn), si = sinf(f->turn), cp = cosf(LEAN), sp = sinf(LEAN);
    /* His right is on the viewer's left. */
    const float body[9] = {-co * wide, si * wide, 0,
                           -sp * si * wide, -sp * co * wide, cp * tall,
                           cp * si * wide, cp * co * wide, sp * tall};
    const float lift = 0.92f + 0.27f, ground = lift * tall * cp;     /* from the soles to the middle */
    for (unsigned i = 0; i < count; ++i) {
        if (parts[i].kind != KDC_PROP_SOLID) continue;
        Piece *p = &scene.piece[scene.count++];
        p->part = &parts[i];
        p->sphere = parts[i].shape == KDC_SHAPE_SPHERE;
        for (unsigned r = 0; r < 3; ++r)
            for (unsigned k = 0; k < 3; ++k) {
                p->axes[r * 3 + k] = 0;
                for (unsigned m = 0; m < 3; ++m) p->axes[r * 3 + k] += body[r * 3 + m] * (float)parts[i].axes[m * 3 + k];
            }
        p->at = Turn(body, V((float)parts[i].place[0], (float)parts[i].place[1], (float)parts[i].place[2]));
        Inverse(p->axes, p->back);
        for (unsigned r = 0; r < 3; ++r)
            for (unsigned k = 0; k < 3; ++k) p->normal[r * 3 + k] = p->back[k * 3 + r];
    }
    const unsigned stripes = (unsigned)((side + ROWS - 1) / ROWS);
    static size_t held;
    const size_t need = (size_t)stripes * ROWS * 2 * 2 * (size_t)side;
    if (held < need) {
        free(scene.samples);
        scene.samples = malloc(need * sizeof(*scene.samples));
        held = scene.samples ? need : 0;
    }
    scene.pixels = malloc((size_t)side * (size_t)side * sizeof(*scene.pixels));
    if (!scene.samples || !scene.pixels) { free(scene.pixels); return; }
    KdcShapeRange ranges[KDC_SHAPES];
    unsigned shapes;
    (void)KdcShapeVertices(ranges, &shapes);            /* made once, before the threads ask */
    KdcParallelFor(stripes, Stripe, &scene);
    KdcImage image;
    if (!KdcImageInit(&image, scene.pixels, side, side)) return;
    image.anchor_x = image.anchor_y = (float)side * 0.5f;
    const float scale = 2 * SPAN * radius / (float)side;
    KdcCanvasImage(c, &image, x, y - ground * radius, scale, scale, 1);
    KdcImageFree(&image);
}
