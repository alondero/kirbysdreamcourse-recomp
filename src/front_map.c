/* The course map: Kirby on his star over the island, the sky under it, and the panel. front_scenes.h,
 * docs/front-scenes.md. */
#include "front_scenes.h"

#include "ball_figure.h"
#include "course_view.h"
#include "decomp_scene_memory.h"
#include "host_parallel.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    /* docs/course-map.md */
    TASKS = 64, TASK_KIRBY = 0xa2, TASK_HOP_BURST = 0xa3, TASK_LEAVE_BURST = 0xa4, TASK_TRAIL_STAR = 0xa5, TASK_HOP_STAR = 0xa6,
    TASK_SHADOW = 0xa8, NO_PICTURE = 0xffff,
    /* Pictures of Kirby's task. */
    PICTURE_STANDS = 0, PICTURE_HOPS = 6, PICTURE_FLAT = 7, PICTURE_TURNS = 8, PICTURE_TURNED = 0xc, PICTURE_RIDES = 0xd, PICTURE_RIDES_LAST = 0x10,
    MAP_ISLAND = 0x51, MAP_CLOUDS = 0x59, MAP_SKY = 0x61, PANEL_TILES = 0x2800, PANEL_PLANES = 2, PANEL_INK = 3,
    CENTER_X = 0x80, CENTER_Y = 0x70, FRACTION = 0x10000,
    SKY_WIDTH = 1024, SKY_HEIGHT = 512, BANDS = 16,
};
#define PI 3.14159265f
#define RIDE_SIZE 17.0f             /* native pixels to a point of his star */
#define BODY 9.0f                   /* his radius */

static float Place(const uint8_t *ram, unsigned whole, unsigned fraction, unsigned slot)
{
    return (float)(int16_t)KdcReadWord(ram, whole + slot) + (float)KdcReadWord(ram, fraction + slot) / FRACTION;
}

bool KdcCourseMapCapture(const uint8_t *ram, const KdcFrontVideo *v, KdcCourseMap *out)
{
    memset(out, 0, sizeof(*out));
    out->burst = -1;
    if (v->map[0] != MAP_ISLAND || v->map[1] != MAP_CLOUDS || v->map[2] != MAP_SKY) return false;
    out->active = true;
    out->light = v->light;
    out->extra = KdcReadWord(ram, EXTRA_COURSES) != 0;
    out->course = KdcReadWord(ram, COURSE_MAP_COURSE);
    out->furthest = KdcReadWord(ram, COURSE_MAP_FURTHEST);
    if (out->course > KDC_MAP_LAST_COURSE) out->course = KDC_MAP_LAST_COURSE;
    if (out->furthest > KDC_MAP_LAST_COURSE) out->furthest = KDC_MAP_LAST_COURSE;
    out->lives = (int16_t)KdcReadWord(ram, LIVES);
    for (unsigned i = 0; i < KDC_MAP_COURSES; ++i) out->medal[i] = (uint8_t)(KdcReadWord(ram, COURSE_MEDALS + 2 * (i + (out->extra ? KDC_MAP_COURSES : 0))) & 3);
    KdcDrawingRead(v->vram, PANEL_TILES, PANEL_PLANES, PANEL_INK, &out->drawing);
    out->scroll_x = (float)(int16_t)KdcReadWord(ram, SCREEN_LEFT);
    out->scroll_y = (float)(int16_t)KdcReadWord(ram, SCREEN_TOP);
    for (unsigned slot = 0; slot < 2 * TASKS; slot += 2) {
        const unsigned type = KdcReadWord(ram, TASK_TYPE + slot), picture = KdcReadWord(ram, TASK_ANIMATION + slot);
        const float x = Place(ram, TASK_SCREEN_X, TASK_SCREEN_X_FRACTION, slot), y = Place(ram, TASK_SCREEN_Y, TASK_SCREEN_Y_FRACTION, slot);
        switch (type) {
        case TASK_KIRBY:
            out->x = x;
            out->y = y;
            if (picture == NO_PICTURE) break;
            out->pose = picture >= PICTURE_RIDES && picture <= PICTURE_RIDES_LAST ? KDC_MAP_ON_STAR : picture == PICTURE_FLAT ? KDC_MAP_FLAT : KDC_MAP_ON_FOOT;
            /* One turn in five pictures; the last is the first again. */
            if (picture >= PICTURE_TURNS && picture <= PICTURE_TURNED) out->turn = (float)(picture - PICTURE_TURNS + 1) * 2 * PI / 5;
            break;
        case TASK_SHADOW: out->shadow = picture != NO_PICTURE; break;
        case TASK_HOP_BURST: case TASK_LEAVE_BURST:
            out->burst = 0;
            out->burst_x = CENTER_X;
            out->burst_y = CENTER_Y;
            break;
        case TASK_TRAIL_STAR:           /* of the map */
            if (picture != NO_PICTURE) out->star[slot / 2] = (KdcMapStar){true, 0, x - out->scroll_x, y - out->scroll_y, 0};
            break;
        case TASK_HOP_STAR:             /* of the screen */
            if (picture != NO_PICTURE) out->star[slot / 2] = (KdcMapStar){true, 1, x, y, 0};
            break;
        default: break;
        }
    }
    return true;
}

void KdcCourseMapStep(const KdcCourseMap *before, KdcCourseMap *now)
{
    if (!now->active) return;
    if (!before->active) { now->course_age = 1000; return; }
    now->age = before->age + 1;
    now->course_age = before->course == now->course ? before->course_age + 1 : 0;
    now->pose_age = before->pose == now->pose ? before->pose_age + 1 : 0;
    if (now->burst == 0 && before->burst >= 0) now->burst = before->burst + 1;
    /* He lands with a bounce that dies away. */
    now->squash = now->pose == KDC_MAP_FLAT ? 0.55f * expf(-0.16f * now->pose_age) * cosf(0.42f * now->pose_age) : before->squash * 0.8f;
    for (unsigned i = 0; i < KDC_MAP_STARS; ++i) {
        const KdcMapStar *was = &before->star[i];
        KdcMapStar *is = &now->star[i];
        if (was->shown && is->shown && was->kind == is->kind && fabsf(was->x - is->x) + fabsf(was->y - is->y) < 24) is->age = was->age + 1;
    }
}

void KdcCourseMapBetween(const KdcCourseMap *from, const KdcCourseMap *to, double alpha, KdcCourseMap *out)
{
    const float t = (float)alpha;
    *out = *to;
    if (!from->active || !to->active || to->age < from->age) return;
#define GOES(field) out->field = from->field + (to->field - from->field) * t
    GOES(light); GOES(age); GOES(squash);
    if (to->pose_age > 0) GOES(pose_age);
    if (to->course_age > 0) GOES(course_age);
    if (to->burst > 0) GOES(burst);
    if (fabsf(from->x - to->x) + fabsf(from->y - to->y) < 24) { GOES(x); GOES(y); }
    if (to->turn >= from->turn) GOES(turn);
    for (unsigned i = 0; i < KDC_MAP_STARS; ++i)
        if (to->star[i].age > 0 && from->star[i].shown) { GOES(star[i].x); GOES(star[i].y); GOES(star[i].age); }
#undef GOES
}

/* ---- The sky, or the meadow under the island of the extra courses ------------------------------------------------------------------------ */

typedef struct { uint8_t cover, light; } CloudTexel;
enum { SHEETS = 2, FAR_CLOUDS = 0, NEAR_CLOUDS, MEADOW, ALL_SHEETS };
static CloudTexel *sheet[ALL_SHEETS];   /* each joins itself on all sides */
/* What is on the meadow has a third of the ramp each, by `light`. */
enum { ON_PATCH = 0, ON_BUSH = 85, ON_LAKE = 170, TONES = 84 };

static void AddPuff(CloudTexel *to, float x, float y, float r, float top, float high)
{
    const int x0 = (int)floorf(x - r), x1 = (int)ceilf(x + r), y0 = (int)floorf(y - r), y1 = (int)ceilf(y + r);
    for (int py = y0; py <= y1; ++py) {
        for (int px = x0; px <= x1; ++px) {
            const float dx = ((float)px - x) / r, dy = ((float)py - y) / r, away = sqrtf(dx * dx + dy * dy);
            const float cover = fmaxf(0, fminf(1, (1 - away) * r * 0.5f));
            if (cover <= 0) continue;
            CloudTexel *t = &to[((unsigned)py & (SKY_HEIGHT - 1)) * SKY_WIDTH + ((unsigned)px & (SKY_WIDTH - 1))];
            /* Lit from above, by its own curve and by its place in the whole cloud. */
            const float whole = fmaxf(0, fminf(1, ((float)py - top) / high)), light = fmaxf(0, fminf(1, 1.02f - 0.24f * fmaxf(0, dy + 0.15f) - 0.60f * whole * whole));
            t->light = (uint8_t)((float)t->light + (255 * light - (float)t->light) * cover + 0.5f);
            t->cover = (uint8_t)fmaxf(t->cover, 255 * cover);
        }
    }
}

static void AddPatch(CloudTexel *to, float x, float y, float rx, float ry, unsigned on, float top, float bottom, float strength)
{
    for (int py = (int)floorf(y - ry); py <= (int)ceilf(y + ry); ++py) {
        for (int px = (int)floorf(x - rx); px <= (int)ceilf(x + rx); ++px) {
            const float dx = ((float)px - x) / rx, dy = ((float)py - y) / ry;
            const float cover = strength * fmaxf(0, fminf(1, (1 - sqrtf(dx * dx + dy * dy)) * ry * 0.5f));
            CloudTexel *t = &to[((unsigned)py & (SKY_HEIGHT - 1)) * SKY_WIDTH + ((unsigned)px & (SKY_WIDTH - 1))];
            /* The thirds do not blend with each other. */
            if (cover > 0.5f * strength || (cover > 0 && !t->cover)) t->light = (uint8_t)((float)on + TONES * (top + (bottom - top) * (dy + 1) / 2));
            t->cover = (uint8_t)fmaxf(t->cover, 255 * cover);
        }
    }
}

static float Random(uint32_t *seed) { return (float)((*seed = *seed * 1664525u + 1013904223u) >> 16) / 65536; }

static void BuildMeadow(CloudTexel *to)
{
    enum { PATCHES = 26, LAKES = 9, PARTS = 4, BUSHES = 90 };
    static const float part[PARTS][4] = {{0, 0, 1, 1}, {-0.75f, 0.25f, 0.62f, 0.7f}, {0.8f, -0.2f, 0.6f, 0.72f}, {0.35f, 0.5f, 0.6f, 0.62f}};
    uint32_t seed = 0x1f123bb5u;
    for (unsigned i = 0; i < PATCHES; ++i)
        AddPatch(to, Random(&seed) * SKY_WIDTH, Random(&seed) * SKY_HEIGHT, 60 + 70 * Random(&seed), 16 + 18 * Random(&seed), ON_PATCH, 0.2f, 1, 0.42f);
    for (unsigned i = 0; i < BUSHES; ++i) {
        const float x = Random(&seed) * SKY_WIDTH, y = Random(&seed) * SKY_HEIGHT, size = 5 + 5 * Random(&seed);
        for (int k = -1; k <= 1; ++k) AddPatch(to, x + (float)k * 0.95f * size, y + 0.2f * size * (float)(k * k), size * (k ? 0.75f : 1), size * (k ? 0.62f : 0.9f), ON_BUSH, 1, 0, 1);
    }
    for (unsigned i = 0; i < LAKES; ++i) {
        const float x = fmodf(0.618034f * (float)i + 0.1f, 1) * SKY_WIDTH, y = ((float)i + 0.5f) / LAKES * SKY_HEIGHT, rx = 46 + 26 * Random(&seed), ry = 0.25f * rx;
        /* The bank, the water, and light on it. */
        for (unsigned k = 0; k < PARTS; ++k) AddPatch(to, x + part[k][0] * rx, y + part[k][1] * ry - 1, part[k][2] * rx + 5, part[k][3] * ry + 5, ON_BUSH, 0.15f, 0.05f, 1);
        for (unsigned k = 0; k < PARTS; ++k) AddPatch(to, x + part[k][0] * rx, y + part[k][1] * ry + 2, part[k][2] * rx, part[k][3] * ry, ON_LAKE, 0.25f, 0.55f, 1);
        AddPatch(to, x - 0.2f * rx, y + 1, 0.45f * rx, 2.4f, ON_LAKE, 1, 1, 1);
        AddPatch(to, x + 0.45f * rx, y + 0.35f * ry + 2, 0.25f * rx, 2, ON_LAKE, 1, 1, 1);
    }
}

static bool BuildSheets(void)
{
    if (sheet[ALL_SHEETS - 1]) return true;
    static const struct { unsigned clouds; float size; } kinds[SHEETS] = {{26, 17}, {9, 36}};
    for (unsigned s = 0; s < SHEETS; ++s) {
        free(sheet[s]);
        sheet[s] = calloc((size_t)SKY_WIDTH * SKY_HEIGHT, sizeof(**sheet));
        if (!sheet[s]) return false;
        uint32_t seed = 0x2545f491u + 77u * s;
        for (unsigned i = 0; i < kinds[s].clouds; ++i) {
            /* Spread over the sheet by steps that never line up. */
            const float cx = fmodf(0.618034f * (float)i, 1) * SKY_WIDTH, cy = ((float)i + 0.5f * Random(&seed)) / (float)kinds[s].clouds * SKY_HEIGHT;
            const float size = kinds[s].size * (0.7f + 0.6f * Random(&seed)), high = 2.5f * size;
            const unsigned heads = 5 + (unsigned)(3 * Random(&seed));
            for (unsigned k = 0; k < heads; ++k) {
                const float along = ((float)k + 0.5f) / (float)heads * 2 - 1, r = size * (0.62f + 0.55f * Random(&seed)) * (1.15f - 0.55f * along * along);
                AddPuff(sheet[s], cx + along * 2.5f * size, cy - 0.35f * r - 0.25f * size * (1 - along * along), r, cy - 1.5f * size, high);
            }
            for (unsigned k = 0; k < 4; ++k) AddPuff(sheet[s], cx + ((float)k - 1.5f) * 1.15f * size, cy + 0.22f * size, size * 0.62f, cy - 1.5f * size, high);
        }
    }
    CloudTexel *meadow = calloc((size_t)SKY_WIDTH * SKY_HEIGHT, sizeof(*meadow));
    if (!meadow) return false;
    BuildMeadow(meadow);
    sheet[MEADOW] = meadow;
    return true;
}

typedef struct { uint32_t top, bottom, shade[SHEETS], white[SHEETS]; unsigned strength[SHEETS]; } SkyColors;
static const SkyColors kDay = {0xff2f8ef2, 0xffa9e0ff, {0xff77bdfa, 0xffa9cdfb}, {0xffcfeaff, 0xffffffff}, {190, 250}};
/* The clouds over the meadow are thin. */
static const SkyColors kMeadow = {0xff8fdc6a, 0xff3fae4a, {0, 0xffcfe6f6}, {0, 0xffffffff}, {256, 205}};
static const uint32_t kOnMeadow[3][2] = {{0xffb4ec7c, 0xff2f9a46}, {0xff1c7a3c, 0xff6fd05a}, {0xff2f7fe0, 0xffcdf2ff}};

typedef struct {
    uint8_t *to;
    size_t pitch;
    int width, height;
    uint32_t key;
    const SkyColors *colors;
    const CloudTexel *sheets[SHEETS];
    uint32_t ramp[SHEETS][256];
    int shift_x[SHEETS], shift_y[SHEETS];
    float light;
} SkyJob;

/* `a` of 256 parts of `over`, both opaque. */
static inline uint32_t Lay(uint32_t under, uint32_t over, unsigned a)
{
    const uint32_t rb = ((under & 0xff00ff) * (256 - a) + (over & 0xff00ff) * a) >> 8 & 0xff00ff;
    return 0xff000000u | rb | (((under >> 8 & 0xff) * (256 - a) + (over >> 8 & 0xff) * a) & 0xff00);
}

static void SkyBand(void *context, unsigned band)
{
    const SkyJob *j = context;
    for (int y = j->height * (int)band / BANDS; y < j->height * ((int)band + 1) / BANDS; ++y) {
        uint32_t *row = (uint32_t *)(j->to + (size_t)y * j->pitch);
        const uint32_t sky = KdcFrontLit(KdcCanvasMix(j->colors->top, j->colors->bottom, (float)y / (float)j->height), j->light);
        const CloudTexel *from[SHEETS];
        for (unsigned s = 0; s < SHEETS; ++s) from[s] = j->sheets[s] + (size_t)((unsigned)(y + j->shift_y[s]) & (SKY_HEIGHT - 1)) * SKY_WIDTH;
        for (int x = 0; x < j->width; ++x) {
            if (row[x] != j->key) continue;
            uint32_t color = sky;
            for (unsigned s = 0; s < SHEETS; ++s) {
                const CloudTexel t = from[s][(unsigned)(x + j->shift_x[s]) & (SKY_WIDTH - 1)];
                if (t.cover) color = Lay(color, j->ramp[s][t.light], t.cover * j->colors->strength[s] >> 8);
            }
            row[x] = color;
        }
    }
}

void KdcCourseMapSky(uint8_t *to, size_t pitch, int width, int height, uint32_t key, const KdcCourseMap *map, double frames)
{
    if (!BuildSheets()) return;
    static const struct { float follows, drifts; } move[SHEETS] = {{0.9f, 0.16f}, {1.9f, 0.42f}};
    SkyJob job = {.to = to, .pitch = pitch, .width = width, .height = height, .key = key, .colors = map->extra ? &kMeadow : &kDay, .sheets = {sheet[map->extra ? MEADOW : FAR_CLOUDS], sheet[NEAR_CLOUDS]}, .light = map->light};
    for (unsigned s = 0; s < SHEETS; ++s) {
        job.shift_x[s] = (int)floor(map->scroll_x * move[s].follows + frames * move[s].drifts);
        job.shift_y[s] = (int)floorf(map->scroll_y * move[s].follows);
        for (unsigned i = 0; i < 256; ++i) {
            const unsigned third = i / (TONES + 1) > 2 ? 2 : i / (TONES + 1);
            job.ramp[s][i] = KdcFrontLit(map->extra && s == 0 ? KdcCanvasMix(kOnMeadow[third][0], kOnMeadow[third][1], (float)(i - third * (TONES + 1)) / TONES)
                                                      : KdcCanvasMix(job.colors->shade[s], job.colors->white[s], (float)i / 255), map->light);
        }
    }
    KdcParallelFor(BANDS, SkyBand, &job);
}

/* ---- Painting ------------------------------------------------------------------------ */

typedef struct { float x, y, size; KdcRideFigure figure; } RideContext;
typedef struct { float x, y, rx, ry; uint32_t color; } SpotContext;
typedef struct {
    float x, y, unit, light, grown, beat;
    uint8_t course, furthest, extra, lives, medal[KDC_MAP_COURSES];
    KdcDrawing drawing;
} PanelContext;

static void PaintRide(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const RideContext *k = context;
    KdcRideDraw(c, k->x, k->y, k->size, &k->figure);
}

static void PaintSpot(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const SpotContext *k = context;
    KdcCanvasSoftEllipse(c, k->x, k->y, k->rx, k->ry, 0.25f, k->color);
}

static void Spot(const KdcUi *ui, float x, float y, float rx, float ry, uint32_t color)
{
    SpotContext k;
    memset(&k, 0, sizeof(k));
    k = (SpotContext){x, y, rx, ry, color};
    KdcFrontAdd(ui, (KdcUiBox){x - rx, y - ry, 2 * rx, 2 * ry}, PaintSpot, &k, sizeof(k));
}

#define PANEL_WIDE 720.0f
#define PANEL_HIGH 104.0f

/* A plain star with round points, for the places of the panel. */
static void FlatStar(KdcCanvas *c, float x, float y, float r, uint32_t color)
{
    for (unsigned i = 0; i < 5; ++i) {
        const float a = (float)i * 2 * PI / 5, w = 0.52f * r;
        KdcCanvasTriangle(c, x + r * sinf(a), y - r * cosf(a), x + w * sinf(a + 0.9f), y - w * cosf(a + 0.9f), x + w * sinf(a - 0.9f), y - w * cosf(a - 0.9f), color);
    }
    KdcCanvasEllipse(c, x, y, 0.50f * r, 0.50f * r, 0, color, color);
}

static void PaintPanel(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    static const uint32_t metal[3][2] = {{0xffe8a06a, 0xffb0642c}, {0xfff0f4fa, 0xffa9b4c8}, {0xffffe56a, 0xfff0a51e}};
    const PanelContext *k = context;
    const float u = k->unit, l = k->light, h = PANEL_HIGH * u;
#define X(v) (k->x + (v) * u)
#define Y(v) (k->y + (v) * u)
#define C(v) KdcFrontLit(v, l)
    KdcCanvasShadow(c, X(8), Y(12), (PANEL_WIDE - 16) * u, h - 8 * u, 44 * u, 18 * u, C(0x60203070));
    KdcCanvasRect(c, X(0), Y(0), PANEL_WIDE * u, h, 50 * u, C(0xffffa9cb), C(0xfff66a9f));
    KdcCanvasFrame(c, X(1.5f), Y(1.5f), (PANEL_WIDE - 3) * u, h - 3 * u, 49 * u, 3 * u, C(0x90ffffff));
    KdcCanvasRect(c, X(9), Y(9), (PANEL_WIDE - 18) * u, h - 18 * u, 42 * u, C(0xfffffdfe), C(0xffffeef5));
    /* The member's own drawing. */
    KdcCanvasRect(c, X(20), Y(18), 104 * u, 68 * u, 30 * u, C(0xffb7efd9), C(0xff8fe0c2));
    if (KdcDrawingEmpty(&k->drawing)) {
        KdcCanvasRect(c, X(25), Y(23), 94 * u, 58 * u, 25 * u, C(0xffffffff), C(0xfff6fbff));
        KdcCanvasTextCentered(c, X(72), Y(40), 21 * u, "Player", C(0xffb9b3cc));
    } else KdcDrawingPaint(c, &k->drawing, (KdcUiBox){X(25), Y(23), 94 * u, 58 * u}, 25 * u, l);
    /* The name of the course pops as it changes. */
    char name[24];
    if (k->course == KDC_MAP_LAST_COURSE) snprintf(name, sizeof(name), "Dedede");
    else snprintf(name, sizeof(name), "%s %u", k->extra ? "Extra" : "Course", k->course + 1u);
    const float size = 41 * u * (0.82f + 0.18f * k->grown);
    KdcFrontLettersCentered(c, X(344), Y(34) - 0.60f * size, size, 4 * u, name, C(0xffffffff), C(0xff8a5be0));
    /* A place for each course: closed, open, or with the medal that was won there. */
    const unsigned places = k->furthest >= KDC_MAP_LAST_COURSE ? KDC_MAP_COURSES + 1 : KDC_MAP_COURSES;
    for (unsigned i = 0; i < places; ++i) {
        const float x = X(344 + 43 * ((float)i - (float)(places - 1) / 2)), y = Y(75);
        const bool open = i <= k->furthest, here = i == k->course;
        const unsigned medal = i < KDC_MAP_COURSES ? k->medal[i] : 0;
        if (i + 1 < places) KdcCanvasLine(c, x + 13 * u, y, x + 30 * u, y, 4 * u, C(i < k->furthest ? 0xffffb9d3 : 0xffe4dcea));
        if (here) KdcCanvasEllipse(c, x, y, (15.5f + 1.2f * k->beat) * u, (15.5f + 1.2f * k->beat) * u, 0, C(0xffff8fb9), C(0xfff25f97));
        KdcCanvasEllipse(c, x, y, 11.5f * u, 11.5f * u, 0, C(medal ? metal[medal - 1][0] : open ? 0xffffffff : 0xffe4dcea), C(medal ? metal[medal - 1][1] : open ? 0xffffe3ee : 0xffd6cde0));
        if (!here && open && !medal) KdcCanvasArc(c, x, y, 11 * u, 0, 2 * PI, 2 * u, C(0xffffa9cb));
        if (here || medal) FlatStar(c, x, y, 8.5f * u, C(medal ? 0xffffffff : 0xffffc42e));
    }
    /* His lives. */
    KdcCanvasRect(c, X(572), Y(18), 128 * u, 68 * u, 30 * u, C(0xffffe49a), C(0xffffcb5a));
    char lives[8];
    snprintf(lives, sizeof(lives), "%u", k->lives);
    KdcCanvasText(c, X(634), Y(42), 24 * u, "x", C(0xff9a5a18));
    KdcFrontLetters(c, X(652), Y(28), 40 * u, 3 * u, lives, C(0xffffffff), C(0xff9a5a18));
#undef X
#undef Y
#undef C
}

void KdcCourseMapPaint(const KdcUi *ui, const KdcCourseMap *m, const KdcFrontStyle *style)
{
    if (!m->active || m->light <= 0) return;
    const KdcFrontPlace p = KdcFrontPlaceOf(ui, style->extra);
#define X(v) (p.left + (v) * p.across)
#define Y(v) (p.top + (v) * p.down)
    const float s = p.down;
    /* The stars that he leaves behind. */
    for (unsigned i = 0; i < KDC_MAP_STARS; ++i) {
        const KdcMapStar *t = &m->star[i];
        if (!t->shown) continue;
        const float size = (t->kind ? 6.0f : 7.5f) * KdcFrontSmooth(-2, 5, t->age) * (1 - 0.75f * KdcFrontSmooth(t->kind ? 8 : 18, t->kind ? 20 : 42, t->age));
        KdcFrontStar(ui, X(t->x), Y(t->y - (t->kind ? 4 : 0)), size * s, t->age * 0.11f + (float)i, 0.35f * sinf(t->age * 0.08f + (float)i), 0.22f, m->light);
    }
    if (m->pose) {
        const bool rides = m->pose == KDC_MAP_ON_STAR;
        const float height = fmaxf(0, CENTER_Y - m->y) + (rides ? 9 + 2.2f * sinf(m->age * 0.062f) : 0), near = 1 / (1 + 0.022f * height);
        if (m->shadow) Spot(ui, X(CENTER_X), Y(CENTER_Y + 1), (rides ? 15 : 12) * s * near, (rides ? 6.5f : 5.2f) * s * near, (uint32_t)(150 * near * m->light) << 24 | 0x1a2048);
        if (rides) {
            RideContext k;
            memset(&k, 0, sizeof(k));
            k.x = X(m->x);
            k.y = Y(m->y - (m->shadow || m->pose_age < 2 ? 9 : 0) - 2.2f * sinf(m->age * 0.062f));
            k.size = RIDE_SIZE * s;
            KdcRideFigure *f = &k.figure;
            f->character = style->character[0];
            memcpy(f->shades, style->shades[0], sizeof(f->shades));
            f->frames = (unsigned)m->age;
            f->turn = 0.10f + 0.24f * sinf(m->age * 0.031f);
            f->rock = -0.06f + 0.09f * cosf(m->age * 0.045f);
            f->squash = 0.05f * sinf(m->age * 0.125f);
            f->slides = 0.03f * sinf(m->age * 0.07f);
            f->glow = 0.16f + 0.06f * sinf(m->age * 0.3f);
            f->light = m->light;
            f->face = style->face;
            const float reach = 2.15f * k.size;
            KdcFrontAdd(ui, (KdcUiBox){k.x - reach, k.y - reach, 2 * reach, 2 * reach}, PaintRide, &k, sizeof(k));
        } else {
            KdcFrontKirby f;
            memset(&f, 0, sizeof(f));
            const bool air = m->y < CENTER_Y - 2;
            f.radius = BODY * s;
            f.stretch = -m->squash + 0.02f * sinf(m->age * 0.10f) + (air ? 0.10f : 0);
            f.x = X(m->x);
            f.y = Y(m->y) - f.radius * expf(f.stretch);
            f.turn = m->turn >= 2 * PI ? 0 : m->turn;
            f.light = m->light;
            f.frames = (unsigned)m->age;
            f.eyes = m->pose == KDC_MAP_FLAT && m->pose_age < 8 ? KDC_EYES_SHUT : fmodf(m->age, 190) > 183 ? KDC_EYES_SHUT : KDC_EYES_OPEN;
            f.rig = (KdcActorRig){.legs = 1, .arm = {air ? 0.8f : -0.15f, air ? 0.8f : -0.15f}, .smile = air ? 0.7f : 0.15f};
            KdcFrontKirbyAdd(ui, &f, style);
        }
    }
    if (m->burst >= 0 && m->burst < 30) {
        /* A ring of stars over the ground. */
        const float t = m->burst / 30, out = 1 - (1 - t) * (1 - t) * (1 - t);
        Spot(ui, X(m->burst_x), Y(m->burst_y - 3), (12 + 34 * out) * s, (7 + 20 * out) * s, (uint32_t)(190 * (1 - t) * (1 - t) * m->light) << 24 | 0xfff6c0);
        for (unsigned i = 0; i < 8; ++i) {
            const float a = (float)i * PI / 4 + 0.4f * out;
            KdcFrontStar(ui, X(m->burst_x) + (6 + 34 * out) * cosf(a) * s, Y(m->burst_y - 4 - 10 * sinf(PI * t)) + (4 + 20 * out) * sinf(a) * s,
                         6.5f * s * (1 - t * t), 5 * out + (float)i, 0.2f, 0.25f, m->light);
        }
    }
    if (m->panel) {
        const float u = p.unit, comes = KdcFrontPop(m->age / 40);
        PanelContext k;
        memset(&k, 0, sizeof(k));
        k.unit = u;
        k.x = ui->picture.x + ui->picture.w / 2 - PANEL_WIDE * u / 2;
        k.y = p.top + (720 - PANEL_HIGH - 22 + 150 * (1 - comes)) * u;
        k.light = m->light;
        k.grown = KdcFrontPop((m->course_age + 1) / 20);
        k.beat = floorf(4 * sinf(m->age * 0.08f)) / 4;
        k.course = (uint8_t)m->course;
        k.furthest = (uint8_t)m->furthest;
        k.extra = m->extra;
        k.lives = (uint8_t)(m->lives < 0 ? 0 : m->lives > 99 ? 99 : m->lives);
        memcpy(k.medal, m->medal, sizeof(k.medal));
        k.drawing = m->drawing;
        const float around = 32 * u;
        KdcFrontAdd(ui, (KdcUiBox){k.x - around, k.y - around, PANEL_WIDE * u + 2 * around, PANEL_HIGH * u + 2 * around}, PaintPanel, &k, sizeof(k));
        KdcFrontKirby f;
        memset(&f, 0, sizeof(f));
        f.radius = 17 * u;
        f.x = k.x + 608 * u;
        f.y = k.y + 52 * u;
        f.light = m->light;
        f.turn = 0.15f;
        f.rig = (KdcActorRig){.legs = 1, .smile = 0.3f};
        KdcFrontKirbyAdd(ui, &f, style);
    }
#undef X
#undef Y
}
