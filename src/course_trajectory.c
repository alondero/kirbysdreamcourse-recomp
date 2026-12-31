/* See course_trajectory.h and docs/trajectory-ribbon.md. */
#include "course_trajectory.h"

#include "course_view.h"
#include "decomp_scene_memory.h"

#include <math.h>
#include <string.h>

enum {
    POINT_X = 0xbb46, POINT_Y = 0xc346, POINT_Z = 0xcb46,   /* whole parts of the guide's points */
    ART_IN_WATER = 0x8f6b,           /* MARKER_ART of a ball that lands in water */
    KIND_CUP = 8,
    GUIDE_POINTS = 512, GUIDE_MARKERS = 3, OBJECTS = 32,
    RING_SIDES = 28,
};
#define ELEVATION_STEP 23170.0       /* one terrain step in a 16.16 height */
#define GLOW_WIDTH 1.0f              /* of the soft edge, in half widths; the shader's too */
#define PI 3.14159265358979323846

static double Fixed(const uint8_t *ram, unsigned fraction, unsigned whole)
{
    return (int16_t)KdcReadWord(ram, whole) + KdcReadWord(ram, fraction) / 65536.0;
}
static double Height(const uint8_t *ram, unsigned fraction, unsigned whole)
{ return Fixed(ram, fraction, whole) * 65536.0 / ELEVATION_STEP; }

static double Distance(const KdcTrajectoryPoint *a, const KdcTrajectoryPoint *b)
{ return sqrt((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y)); }

static void Insert(KdcTrajectory *t, unsigned at, KdcTrajectoryPoint point)
{
    if (t->count == KDC_TRAJECTORY_POINTS) return;
    memmove(&t->points[at + 1], &t->points[at], (t->count - at) * sizeof(point));
    t->points[at] = point;
    ++t->count;
}

bool KdcTrajectoryFromGuide(const uint8_t *ram, KdcTrajectory *t)
{
    const unsigned count = KdcReadWord(ram, POINT_COUNT), markers = KdcReadWord(ram, MARKER_COUNT);
    t->count = 0;
    t->end = KDC_END_OPEN;
    t->predicted = t->cup = false;
    if (count > GUIDE_POINTS || markers > GUIDE_MARKERS || count + markers < 2) return false;
    for (unsigned i = 0; i < 2 * count; i += 2) {
        KdcTrajectoryPoint *p = &t->points[t->count++];
        p->x = Fixed(ram, POINT_X_FRACTION + i, POINT_X + i);
        p->y = Fixed(ram, POINT_Y_FRACTION + i, POINT_Y + i);
        p->z = Height(ram, POINT_Z_FRACTION + i, POINT_Z + i);
        p->ground = Height(ram, POINT_FLOOR_FRACTION + i, POINT_FLOOR + i);
        p->bounce = false;
    }
    /* A marker ends each leg. The game keeps no place in the path for it, and its height
     * only as the row it is drawn on. */
    unsigned from = 0;
    for (unsigned m = 0; m < markers; ++m) {
        KdcTrajectoryPoint p = {
            .x = Fixed(ram, MARKER_X_FRACTION + 2 * m, MARKER_X + 2 * m),
            .y = Fixed(ram, MARKER_Y_FRACTION + 2 * m, MARKER_Y + 2 * m), .bounce = true};
        const int row = (int16_t)(KdcReadWord(ram, COURSE_PIXEL_HEIGHT) -
                                  KdcReadWord(ram, MARKER_SCREEN_Y + 2 * m));
        p.z = p.ground = ((int16_t)KdcReadWord(ram, COURSE_ORIGIN_Y) - 16 * (p.y - p.x) - row) / 16.0;
        unsigned best = t->count;
        if (m + 1 < markers) {
            double detour = 1e30;
            for (unsigned i = from + 1; i < t->count; ++i) {
                const double d = Distance(&t->points[i - 1], &p) + Distance(&p, &t->points[i]) -
                                 Distance(&t->points[i - 1], &t->points[i]);
                if (d < detour - 1e-9) { detour = d; best = i; }
            }
        }
        Insert(t, best, p);
        from = best;
        if (m + 1 == markers && KdcReadWord(ram, MARKER_ART + 2 * m) == ART_IN_WATER)
            t->end = KDC_END_WATER;
    }
    if (KdcReadWord(ram, PAST_EDGE)) t->end = KDC_END_FALL;
    for (unsigned i = 0; i < 2 * OBJECTS; i += 2) {
        const unsigned kind = KdcReadWord(ram, OBJECT_KIND + i);
        if (kind == 0xffff) break;
        if (kind != KIND_CUP) continue;
        t->cup = true;
        t->cup_x = KdcReadWord(ram, OBJECT_X + i) + 0.5;
        t->cup_y = KdcReadWord(ram, OBJECT_Y + i) + 0.5;
        t->cup_z = Height(ram, OBJECT_Z_FRACTION + i, OBJECT_Z_LEVEL + i);
    }
    for (unsigned i = 0; i < t->count; ++i) {
        KdcTrajectoryPoint *p = &t->points[i];
        if (!(fabs(p->x) < 256 && fabs(p->y) < 256 && fabs(p->z) < 1024)) return false;
        if (!(fabs(p->ground) < 1024) || p->ground > p->z) p->ground = p->z;
    }
    return t->count >= 2;
}

void KdcTrajectoryBlend(const KdcTrajectory *from, const KdcTrajectory *to, double alpha,
                        KdcTrajectory *out)
{
    *out = *to;
    if (!(alpha >= 0 && alpha < 1) || from->count != to->count || from->end != to->end ||
        from->predicted != to->predicted) return;
    for (unsigned i = 0; i < to->count; ++i)
        if (from->points[i].bounce != to->points[i].bounce ||
            Distance(&from->points[i], &to->points[i]) > 2) return;
    for (unsigned i = 0; i < to->count; ++i) {
        const KdcTrajectoryPoint *a = &from->points[i], *b = &to->points[i];
        out->points[i].x = a->x + (b->x - a->x) * alpha;
        out->points[i].y = a->y + (b->y - a->y) * alpha;
        out->points[i].z = a->z + (b->z - a->z) * alpha;
        out->points[i].ground = a->ground + (b->ground - a->ground) * alpha;
    }
}

/* ---- Pieces on the screen ----------------------------------------------------------- */

typedef struct Vertex { double x, y, depth, size; uint32_t color; } Vertex;   /* size: of perspective */
typedef struct Pieces {
    KdcTrajectorySegment *segments;
    unsigned count, capacity;
    const KdcCourseCamera *camera;
    int width, height;
    double half, pixel;              /* half the ribbon's width; output pixels per native one */
} Pieces;

static uint32_t Mix(uint32_t a, uint32_t b, double t)
{
    uint32_t out = 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        const double x = (a >> shift) & 255, y = (b >> shift) & 255;
        out |= (uint32_t)(x + (y - x) * t + 0.5) << shift;
    }
    return out;
}
static uint32_t Fade(uint32_t color, double strength)
{ return (color & 0xffffffu) | (uint32_t)((color >> 24) * strength + 0.5) << 24; }

static Vertex Place(const Pieces *s, double x, double y, double z, uint32_t color)
{
    const KdcCameraPoint p = KdcCameraProject(s->camera, x, y, z, s->width, s->height);
    const double size = s->camera->fov > 0 ?
        KdcCameraScaleAt(s->camera, p.depth, s->height) / s->camera->zoom : 1;
    return (Vertex){p.x, p.y, p.depth, size, color};
}

/* Consecutive capsules through the vertices, cut at the bisector of every bend. */
static void Strip(Pieces *s, const Vertex *v, unsigned count, bool closed, double half,
                  double core, double glow)
{
    /* On the ground, a pixel lower on the screen is this much nearer: two units by default. */
    const KdcCameraLean lean = KdcCameraLeanOf(s->camera);
    const double bias = lean.up / lean.down * half * (1 + GLOW_WIDTH * glow) / s->camera->zoom + 2;
    const unsigned pieces = closed ? count : count - 1;
    if (count < 2) return;
    for (unsigned i = 0; i < pieces; ++i) {
        const Vertex *a = &v[i], *b = &v[(i + 1) % count];
        const double dx = b->x - a->x, dy = b->y - a->y, length = hypot(dx, dy);
        if (s->count == s->capacity) return;
        if (!(length < 1e5)) continue;
        KdcTrajectorySegment *out = &s->segments[s->count];
        *out = (KdcTrajectorySegment){
            (float)a->x, (float)a->y, (float)(a->depth + bias), (float)(half * a->size),
            (float)b->x, (float)b->y, (float)(b->depth + bias), (float)(half * b->size),
            {0, 0, 1}, {0, 0, 1}, a->color, b->color, (float)core, (float)glow};
        for (unsigned end = 0; end < 2; ++end) {
            if (!closed && (end ? i + 1 == pieces : i == 0)) continue;
            const Vertex *joint = end ? b : a;
            const Vertex *before = &v[(i + end + count - 1) % count], *after = &v[(i + end + 1) % count];
            double ax = joint->x - before->x, ay = joint->y - before->y;
            double bx = after->x - joint->x, by = after->y - joint->y;
            const double la = hypot(ax, ay), lb = hypot(bx, by);
            if (la < 1e-6 || lb < 1e-6) continue;
            double nx = ax / la + bx / lb, ny = ay / la + by / lb;
            if (hypot(nx, ny) < 1e-3) { nx = ax / la; ny = ay / la; }
            const double sign = end ? -1 : 1, scale = sign / hypot(nx, ny);
            float *clip = end ? out->b_clip : out->a_clip;
            clip[0] = (float)(nx * scale);
            clip[1] = (float)(ny * scale);
            clip[2] = (float)-(nx * scale * joint->x + ny * scale * joint->y);
        }
        int x0, y0, x1, y1;
        if (KdcTrajectoryBounds(out, s->width, s->height, &x0, &y0, &x1, &y1)) ++s->count;
    }
}

/* A circle on the course around a point, as the slope there lies. */
static void Ring(Pieces *s, const KdcCourseGeometry *geometry, double x, double y, double z,
                 double radius, uint32_t color, double half, double glow)
{
    Vertex ring[RING_SIDES];
    for (unsigned i = 0; i < RING_SIDES; ++i) {
        const double turn = 2 * PI * i / RING_SIDES;
        const double u = x + radius * cos(turn), v = y + radius * sin(turn);
        double height;
        if (!geometry || !KdcCourseGeometrySample(geometry, u, v, &height) ||
            fabs(height - z) > 0.75) height = z;
        ring[i] = Place(s, u, v, height, color);
    }
    Strip(s, ring, RING_SIDES, true, half, 0, glow);
}

static const uint32_t cyan = 0xe83fd8ff, gold = 0xf8ffc93a, red = 0xf0ff4a3d, shadow = 0x5c10203c;

static uint32_t EndColor(KdcTrajectoryEnd end)
{
    return end == KDC_END_CUP ? gold : end == KDC_END_FALL || end == KDC_END_WATER ? red : cyan;
}

unsigned KdcTrajectoryBuild(const KdcTrajectory *t, const KdcCourseCamera *camera,
                            const KdcCourseGeometry *geometry, int width, int height, int scale,
                            double phase, KdcTrajectorySegment *segments, unsigned capacity)
{
    static Vertex line[KDC_TRAJECTORY_POINTS];
    static double along[KDC_TRAJECTORY_POINTS];
    if (t->count < 2 || t->count > KDC_TRAJECTORY_POINTS || !(camera->zoom > 0)) return 0;
    /* The ribbon grows with the course, but slower, so it stays readable from afar and
     * hides nothing up close. */
    const double native_zoom = camera->zoom / scale;
    const double half = 1.35 * scale * sqrt(native_zoom);
    Pieces s = {segments, 0, capacity, camera, width, height, half, scale};
    along[0] = 0;
    for (unsigned i = 1; i < t->count; ++i)
        along[i] = along[i - 1] + Distance(&t->points[i - 1], &t->points[i]) +
                   0.5 * fabs(t->points[i].z - t->points[i - 1].z);
    const double total = along[t->count - 1];

    /* The path's shadow on the course, wherever the ball is off the ground. */
    unsigned held = 0;
    for (unsigned i = 0; i <= t->count; ++i) {
        const KdcTrajectoryPoint *p = i < t->count ? &t->points[i] : NULL;
        if (p && p->z - p->ground > 0.12) {
            const Vertex v = Place(&s, p->x, p->y, p->ground, shadow);
            if (!held || hypot(v.x - line[held - 1].x, v.y - line[held - 1].y) >= 2 * scale)
                line[held++] = v;
            continue;
        }
        if (held > 1) Strip(&s, line, held, false, half * 0.9, 0, 0.5);
        held = 0;
    }
    /* Plumb lines from the path to the course, a cell apart. */
    double next = 0.75;
    for (unsigned i = 1; i < t->count; ++i) {
        const KdcTrajectoryPoint *p = &t->points[i];
        if (along[i] < next) continue;
        next = along[i] + 1;
        if (p->z - p->ground < 0.4) continue;
        const Vertex drop[2] = {Place(&s, p->x, p->y, p->z, Fade(cyan, 0.42)),
                                Place(&s, p->x, p->y, p->ground, Fade(cyan, 0.1))};
        Strip(&s, drop, 2, false, half * 0.4, 0, 0);
    }
    /* Where it lands. */
    unsigned bounces = 0;
    for (unsigned i = 0; i < t->count; ++i) {
        const KdcTrajectoryPoint *p = &t->points[i];
        const bool last = i + 1 == t->count;
        if (last && t->end == KDC_END_CUP) {
            Ring(&s, geometry, t->cup_x, t->cup_y, t->cup_z, 0.42, gold, half * 0.8, 1);
            Ring(&s, geometry, t->cup_x, t->cup_y, t->cup_z, 0.24, Fade(gold, 0.7), half * 0.5, 0);
        } else if (last && t->end != KDC_END_FALL) {
            Ring(&s, geometry, p->x, p->y, p->ground, 0.34, EndColor(t->end), half * 0.65, 0.8);
            Ring(&s, geometry, p->x, p->y, p->ground, 0.13, EndColor(t->end), half * 0.5, 0);
        } else if (p->bounce && !last) {
            Ring(&s, geometry, p->x, p->y, p->ground, 0.26, Fade(cyan, 0.85 - 0.15 * (bounces > 2)),
                 half * 0.5, 0.5);
            ++bounces;
        }
    }
    /* The ribbon over all of it. */
    held = 0;
    for (unsigned i = 0; i < t->count; ++i) {
        const KdcTrajectoryPoint *p = &t->points[i];
        const double left = total - along[i];
        const double wave = 0.5 + 0.5 * cos(2 * PI * (along[i] / 2.5 - phase));
        uint32_t color = Mix(cyan, 0xf0ffffff, 0.55 * wave * wave * wave * wave);
        if (t->end == KDC_END_CUP) color = Mix(gold, color, left / 2 - 0.4);
        else if (t->end == KDC_END_FALL || t->end == KDC_END_WATER) color = Mix(red, color, left / 2 - 0.4);
        else if (t->cup && fabs(p->z - t->cup_z) < 0.5) {
            /* The guide does not know about the cup: just light up where it crosses one. */
            const double d = hypot(p->x - t->cup_x, p->y - t->cup_y);
            color = Mix(gold, color, d / 0.45 - 0.35);
        }
        /* It leaves the ball gently, and thins out where the guide merely stops. */
        double strength = fmin(1, 0.25 + along[i] / 0.6);
        if (t->end == KDC_END_FALL) strength *= fmin(1, 0.15 + left / 0.8);
        const Vertex v = Place(&s, p->x, p->y, p->z, Fade(color, strength));
        const bool must = p->bounce || i + 1 == t->count;
        if (held && hypot(v.x - line[held - 1].x, v.y - line[held - 1].y) < (must ? 0.05 : 3) * scale)
            continue;
        line[held++] = v;
    }
    if (held > 1) Strip(&s, line, held, false, half, 1, 1);
    return s.count;
}

unsigned KdcTrajectoryTrail(const KdcTrailPoint *points, unsigned count, double half, double core,
                            double glow, const KdcCourseCamera *camera, int width, int height, int scale,
                            KdcTrajectorySegment *segments, unsigned capacity)
{
    Vertex line[64];
    Pieces s = {segments, 0, capacity, camera, width, height, half, scale};
    unsigned held = 0;
    if (!(camera->zoom > 0)) return 0;
    for (unsigned i = 0; i < count && held < sizeof(line) / sizeof(line[0]); ++i) {
        Vertex v = Place(&s, points[i].x, points[i].y, points[i].z, points[i].color);
        v.size *= points[i].size;
        if (held && hypot(v.x - line[held - 1].x, v.y - line[held - 1].y) < 2 * scale) continue;
        line[held++] = v;
    }
    if (held > 1) Strip(&s, line, held, false, half, core, glow);
    return s.count;
}

/* ---- Pixels: kOrbitTrajectoryFragment does the same ---------------------------------- */

bool KdcTrajectoryBounds(const KdcTrajectorySegment *s, int width, int height,
                         int *x0, int *y0, int *x1, int *y1)
{
    const float reach = fmaxf(s->a_half, s->b_half) * (1 + GLOW_WIDTH * (s->glow > 0)) + 1;
    const float left = fminf(s->ax, s->bx) - reach, right = fmaxf(s->ax, s->bx) + reach;
    const float top = fminf(s->ay, s->by) - reach, bottom = fmaxf(s->ay, s->by) + reach;
    if (!(left < width && right > 0 && top < height && bottom > 0)) return false;
    *x0 = left > 0 ? (int)left : 0;
    *y0 = top > 0 ? (int)top : 0;
    *x1 = right < width - 1 ? (int)right + 1 : width;
    *y1 = bottom < height - 1 ? (int)bottom + 1 : height;
    return *x0 < *x1 && *y0 < *y1;
}

/* Keep the part of [from, to) where slope*x + base >= 0, give or take a pixel. */
static void Cut(float slope, float base, int *from, int *to)
{
    if (fabsf(slope) < 1e-4f) {
        if (base < -1) *to = *from;
        return;
    }
    const float edge = -base / slope;
    if (slope > 0) { if (edge - 1 > *from) *from = edge < *to ? (int)(edge - 1) : *to; }
    else if (edge + 2 < *to) *to = edge + 2 > *from ? (int)(edge + 2) : *from;
}

static float Unit(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

void KdcTrajectoryRows(const KdcTrajectorySegment *segments, unsigned count, uint8_t *pixels,
                       size_t pitch, const float *depth, int width, int height, int y0, int y1)
{
    for (unsigned i = 0; i < count; ++i) {
        const KdcTrajectorySegment *s = &segments[i];
        int left, top, right, bottom;
        if (!KdcTrajectoryBounds(s, width, height, &left, &top, &right, &bottom)) continue;
        if (top < y0) top = y0;
        if (bottom > y1) bottom = y1;
        if (top >= bottom) continue;
        const float dx = s->bx - s->ax, dy = s->by - s->ay;
        const float length = sqrtf(dx * dx + dy * dy);
        const float ux = length > 0 ? dx / length : 1, uy = length > 0 ? dy / length : 0;
        const float turns = length > 0 ? 1 / length : 0;
        const float reach = fmaxf(s->a_half, s->b_half) * (1 + GLOW_WIDTH * (s->glow > 0)) + 1;
        const float soften = 1 / (1 + GLOW_WIDTH), glow = 0.45f * s->glow, white = 0.6f * s->core;
        const float half0 = s->a_half, half1 = s->b_half - s->a_half;
        const float depth0 = s->a_depth, depth1 = s->b_depth - s->a_depth;
        float c0[4], c1[4];
        for (unsigned k = 0; k < 4; ++k) {
            c0[k] = (float)(s->a_color >> (8 * k) & 255);
            c1[k] = (float)(s->b_color >> (8 * k) & 255) - c0[k];
        }
        for (int y = top; y < bottom; ++y) {
            uint32_t *row = (uint32_t *)(pixels + (size_t)y * pitch);
            const float *nearest = depth + (size_t)y * (size_t)width;
            const float oy = (float)y - s->ay;
            /* Only the pixels near the line, between its two cuts. Along and across the line
             * are both linear in x. */
            const float along0 = oy * uy - s->ax * ux, across0 = -s->ax * uy - oy * ux;
            const float a_cut = s->a_clip[1] * (float)y + s->a_clip[2];
            const float b_cut = s->b_clip[1] * (float)y + s->b_clip[2];
            int from = left, to = right;
            Cut(uy, across0 + reach, &from, &to);
            Cut(-uy, reach - across0, &from, &to);
            Cut(s->a_clip[0], a_cut, &from, &to);
            Cut(s->b_clip[0], b_cut, &from, &to);
            for (int x = from; x < to; ++x) {
                const float px = (float)x;
                const float along = along0 + px * ux, across = across0 + px * uy;
                float t = along * turns, d = fabsf(across);
                if (t < 0) { t = 0; d = sqrtf(across * across + along * along); }
                else if (t > 1) { t = 1; d = sqrtf(across * across + (along - length) * (along - length)); }
                const float half = half0 + half1 * t;
                const float inside = half + 0.5f - d;
                float cover = inside >= 1 ? 1 : inside > 0 ? inside : 0;
                if (half < 0.5f) cover *= 2 * half;
                if (cover < glow) {
                    const float soft = 1 - d * soften / half;
                    if (soft > 0 && glow * soft * soft > cover) cover = glow * soft * soft;
                }
                if (cover <= 0 || depth0 + depth1 * t < nearest[x] ||
                    s->a_clip[0] * px + a_cut < 0 || s->b_clip[0] * px + b_cut <= 0) continue;
                const float core = white * Unit(half * 0.4f + 0.5f - d);
                const float alpha = cover * (c0[3] + c1[3] * t) * (1 / 255.0f);
                const uint32_t under = row[x];
                uint32_t out = 0xff000000u;
                for (unsigned k = 0; k < 3; ++k) {
                    const float below = (float)(int)(under >> (8 * k) & 255);
                    const float tint = c0[k] + c1[k] * t;
                    const float over = tint + (255 - tint) * core;
                    out |= (uint32_t)(int)(below + (over - below) * alpha + 0.5f) << (8 * k);
                }
                row[x] = out;
            }
        }
    }
}
