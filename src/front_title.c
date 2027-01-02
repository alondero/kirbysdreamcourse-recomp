/* The title and the menu on it. front_scenes.h, docs/front-scenes.md. */
#include "front_scenes.h"

#include "course_view.h"
#include "decomp_scene_memory.h"
#include "practice.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    /* Video memory: the picture is background 1, the text background 3. */
    PICTURE_MAP = 0x4000, TEXT_MAP = 0x5800, TILE_WORDS = 16, MAP_COLUMNS = 32,
    /* Entries that only the title of the USA game has: the lettering, and the first line of the copyright. */
    LOGO_ROW = 3, LOGO_COLUMN = 7, LOGO_ENTRY = 0x0c10, RIGHTS_ROW = 23, RIGHTS_COLUMN = 4, RIGHTS_ENTRY = 0x24df,
    LOGO_ROWS = 15, LOGO_WIDTH = 256, LOGO_HEIGHT = LOGO_ROWS * 8 + 8, LOGO_SCALE = 6,
    /* Entries of the drawn Kirby have this palette. */
    KIRBY_PALETTE = 5, FIRST_WORD = 3, LOGO_COLORS = 16,
    TEXT_ROWS = 22, CHARACTER_MASK = 0x3ff, BLANK = 0, SPACE = 31,
    TASKS = 64, TASK_MENU_POINTER = 0x04, NO_ROW = -1,
    MENU_COMES = 20,                /* frames */
};
#define PI 3.14159265f

static char Letter(unsigned character)
{
    for (int c = ' ' + 1; c < 127; ++c) if (!islower(c) && KdcPracticeGuestGlyph((char)c) == character) return (char)c;
    return 0;
}

/* Reads the rows of text. False for anything that is none. */
static bool ReadMenu(const KdcFrontVideo *v, KdcTitleScene *out)
{
    for (unsigned y = 0; y < TEXT_ROWS; ++y) {
        char text[MAP_COLUMNS + 1];
        int first = MAP_COLUMNS, last = -1;
        for (int x = 0; x < MAP_COLUMNS; ++x) {
            const unsigned character = v->vram[TEXT_MAP + y * MAP_COLUMNS + (unsigned)x] & CHARACTER_MASK;
            if (character == BLANK || character == SPACE) { text[x] = ' '; continue; }
            text[x] = Letter(character);
            if (!text[x]) return false;
            if (x < first) first = x;
            last = x;
        }
        if (last < 0) continue;
        if (out->count == KDC_MENU_ROWS) return false;
        KdcMenuRow *row = &out->row[out->count++];
        row->line = (uint8_t)y;
        row->column = (uint8_t)first;
        memcpy(row->text, text + first, (size_t)(last - first + 1));
    }
    return true;
}

bool KdcTitleCapture(const uint8_t *ram, const KdcFrontVideo *v, KdcTitleScene *out)
{
    memset(out, 0, sizeof(*out));
    out->chosen = NO_ROW;
    if (v->vram[PICTURE_MAP + LOGO_ROW * MAP_COLUMNS + LOGO_COLUMN] != LOGO_ENTRY ||
        v->vram[TEXT_MAP + RIGHTS_ROW * MAP_COLUMNS + RIGHTS_COLUMN] != RIGHTS_ENTRY || !ReadMenu(v, out)) return false;
    out->active = true;
    out->light = v->light;
    out->menu = out->count > 0;
    for (unsigned slot = 0; out->menu && slot < 2 * TASKS; slot += 2) {
        if (KdcReadWord(ram, TASK_TYPE + slot) != TASK_MENU_POINTER) continue;
        const int y = (int16_t)KdcReadWord(ram, TASK_SCREEN_Y + slot);
        int nearest = 1000;
        for (unsigned i = 0; i < out->count; ++i) {
            const int away = abs(8 * out->row[i].line + 4 - y);
            if (away < nearest) { nearest = away; out->chosen = (int)i; }
        }
        if (nearest > 12) out->chosen = NO_ROW;
    }
    out->pointer = (float)out->chosen;
    return true;
}

static bool SameText(const KdcTitleScene *a, const KdcTitleScene *b) { return a->count == b->count && !memcmp(a->row, b->row, sizeof(a->row)); }

void KdcTitleStep(const KdcTitleScene *before, KdcTitleScene *now)
{
    if (!now->active) return;
    if (!before->active) { now->menu_share = now->menu ? 1 : 0; return; }
    now->age = before->age + 1;
    now->menu_share = fmaxf(0, fminf(1, before->menu_share + (now->menu ? 1.0f : -1.0f) / MENU_COMES));
    const bool same = SameText(before, now);
    now->menu_age = same ? before->menu_age + 1 : 0;
    if (same && before->chosen != NO_ROW && now->chosen != NO_ROW) now->pointer = before->pointer + ((float)now->chosen - before->pointer) * 0.38f;
    if (!now->menu && before->count) {
        /* It fades out with the text that it had. */
        now->count = now->menu_share > 0 ? before->count : 0;
        memcpy(now->row, before->row, sizeof(now->row));
        now->chosen = before->chosen;
        now->pointer = before->pointer;
        now->menu_age = before->menu_age + 1;
    }
}

void KdcTitleBetween(const KdcTitleScene *from, const KdcTitleScene *to, double alpha, KdcTitleScene *out)
{
    const float t = (float)alpha;
    *out = *to;
    if (!from->active || !to->active || to->age < from->age) return;
#define GOES(field) out->field = from->field + (to->field - from->field) * t
    GOES(light); GOES(age); GOES(menu_share);
    if (SameText(from, to)) { GOES(menu_age); GOES(pointer); }
#undef GOES
}

/* ---- The lettering ------------------------------------------------------------------- */

/* The cartridge has it in 195 by 98 pixels, with its edges already softened. From how much of each pixel
 * is letter come smooth outlines, and letters that are round like the other solids. Its colors flash there
 * on every other frame; here they stay. */
enum { LOGO_PIXELS = LOGO_WIDTH * LOGO_HEIGHT, LARGE_WIDTH = LOGO_WIDTH * LOGO_SCALE, LARGE_HEIGHT = LOGO_HEIGHT * LOGO_SCALE, LARGE_PIXELS = LARGE_WIDTH * LARGE_HEIGHT };

static KdcImage logo;
static uint64_t logo_hash;
static uint8_t logo_ink[LOGO_PIXELS], logo_first[LOGO_PIXELS];     /* 0 to 255: of both words, and of "Kirby's" alone */
static bool logo_known, logo_built;
static float logo_box[4];                       /* of its pixels in the image: left, top, right, bottom */

bool KdcTitleLogo(const KdcFrontVideo *v)
{
    /* How much is letter, of 15, by the color: first "Dream Course", then "Kirby's". */
    static const uint8_t ink[KIRBY_PALETTE][LOGO_COLORS] = {
        [1] = {[4] = 4, [5] = 8, [6] = 15, [7] = 15, [8] = 15, [9] = 5, [10] = 1},
        [3] = {[2] = 15, [3] = 3, [4] = 15, [5] = 7, [6] = 10, [7] = 15, [8] = 15, [9] = 14, [10] = 7, [11] = 8},
    };
    uint64_t hash = 0xcbf29ce484222325ull;
    for (unsigned i = 0; i < LOGO_ROWS * MAP_COLUMNS; ++i) {
        const unsigned entry = v->vram[PICTURE_MAP + i];
        const uint16_t *tile = v->vram + (entry & CHARACTER_MASK) * TILE_WORDS;
        hash = (hash ^ entry) * 0x100000001b3ull;
        for (unsigned word = 0; word < TILE_WORDS; ++word) hash = (hash ^ tile[word]) * 0x100000001b3ull;
    }
    if (logo_known && hash == logo_hash) return true;
    unsigned found = 0;
    for (unsigned y = 0; y < LOGO_ROWS * 8; ++y) {
        for (unsigned x = 0; x < LOGO_WIDTH; ++x) {
            const unsigned entry = v->vram[PICTURE_MAP + y / 8 * MAP_COLUMNS + x / 8], palette = entry >> 10 & 7;
            const unsigned bit = entry & 0x4000 ? x & 7 : 7 - (x & 7), line = entry & 0x8000 ? 7 - (y & 7) : y & 7;
            const uint16_t *tile = v->vram + (entry & CHARACTER_MASK) * TILE_WORDS + line;
            const unsigned color = (tile[0] >> bit & 1u) | (tile[0] >> (bit + 8) & 1u) << 1 | (tile[8] >> bit & 1u) << 2 | (tile[8] >> (bit + 8) & 1u) << 3;
            logo_ink[y * LOGO_WIDTH + x] = palette < KIRBY_PALETTE ? (uint8_t)(17 * ink[palette][color]) : 0;
            logo_first[y * LOGO_WIDTH + x] = palette == FIRST_WORD ? logo_ink[y * LOGO_WIDTH + x] : 0;
            found += logo_ink[y * LOGO_WIDTH + x] == 255;
        }
    }
    logo_hash = hash;
    logo_built = false;
    return logo_known = found > LOGO_PIXELS / 20;
}

/* The ink under a soft round brush of `spread` pixels, LOGO_SCALE times as large. */
static void Soften(const uint8_t *from, float spread, float *across, float *out)
{
    enum { REACH = 6, WEIGHTS = 2 * REACH + 1 };
    float weight[LOGO_SCALE][WEIGHTS];
    for (int i = 0; i < LOGO_SCALE; ++i) {
        float sum = 0;
        for (int k = 0; k < WEIGHTS; ++k) {
            const float d = ((float)i + 0.5f) / LOGO_SCALE - 0.5f - (float)(k - REACH);
            sum += weight[i][k] = expf(-d * d / (2 * spread * spread));
        }
        for (int k = 0; k < WEIGHTS; ++k) weight[i][k] /= sum * 255;
    }
    for (int y = 0; y < LOGO_HEIGHT; ++y)
        for (int x = 0; x < LARGE_WIDTH; ++x) {
            float sum = 0;
            for (int k = 0; k < WEIGHTS; ++k) {
                const int sx = x / LOGO_SCALE + k - REACH;
                if (sx >= 0 && sx < LOGO_WIDTH) sum += weight[x % LOGO_SCALE][k] * from[y * LOGO_WIDTH + sx];
            }
            across[y * LARGE_WIDTH + x] = sum;
        }
    for (int y = 0; y < LARGE_HEIGHT; ++y)
        for (int x = 0; x < LARGE_WIDTH; ++x) {
            float sum = 0;
            for (int k = 0; k < WEIGHTS; ++k) {
                const int sy = y / LOGO_SCALE + k - REACH;
                if (sy >= 0 && sy < LOGO_HEIGHT) sum += 255 * weight[y % LOGO_SCALE][k] * across[sy * LARGE_WIDTH + x];
            }
            out[y * LARGE_WIDTH + x] = sum;
        }
}

/* One line of the distances to the nearest letter, squared: the lowest of the parabolas over it. */
static void LowestParabolas(float *line, int count, int step, float *value, int *at, float *from)
{
    for (int i = 0; i < count; ++i) value[i] = line[i * step];
    int top = 0;
    at[0] = 0;
    from[0] = -1e20f;
    from[1] = 1e20f;
    for (int i = 1; i < count; ++i) {
        float meet;
        while ((meet = ((value[i] + (float)(i * i)) - (value[at[top]] + (float)(at[top] * at[top]))) / (float)(2 * (i - at[top]))) <= from[top]) --top;
        at[++top] = i;
        from[top] = meet;
        from[top + 1] = 1e20f;
    }
    for (int i = 0, k = 0; i < count; ++i) {
        while (from[k + 1] < (float)i) ++k;
        line[i * step] = (float)((i - at[k]) * (i - at[k])) + value[at[k]];
    }
}

static float Nearer(const float *away, int x, int y, float right, float down)
{
    /* The dark side of the letters goes down to the right, like a block that is cut out. */
    enum { STEPS = 6 };
    float least = 1e9f;
    for (int i = 0; i <= STEPS; ++i) {
        const int sx = x - (int)(right * (float)i / STEPS), sy = y - (int)(down * (float)i / STEPS);
        if (sx >= 0 && sy >= 0) least = fminf(least, away[sy * LARGE_WIDTH + sx]);
    }
    return least;
}

static void BuildLogo(void)
{
    if (logo_built || !logo_known) return;
    logo_built = true;
    enum { LINE = LARGE_WIDTH > LARGE_HEIGHT ? LARGE_WIDTH : LARGE_HEIGHT };
    float *work = malloc((5 * (size_t)LARGE_PIXELS + 2 * LINE + 2) * sizeof(*work));
    int *at = malloc(LINE * sizeof(*at));
    uint32_t *pixels = malloc(LARGE_PIXELS * sizeof(*pixels));
    if (!work || !at || !pixels) { free(work); free(at); free(pixels); return; }
    float *edge = work, *bulge = edge + LARGE_PIXELS, *first = bulge + LARGE_PIXELS, *away = first + LARGE_PIXELS, *across = away + LARGE_PIXELS, *value = across + LARGE_PIXELS, *from = value + LINE;
    Soften(logo_ink, 0.82f, across, edge);
    Soften(logo_ink, 1.9f, across, bulge);
    Soften(logo_first, 1.9f, across, first);
    for (int i = 0; i < LARGE_PIXELS; ++i) away[i] = edge[i] >= 0.5f ? 0 : 1e9f;
    for (int x = 0; x < LARGE_WIDTH; ++x) LowestParabolas(away + x, LARGE_HEIGHT, LARGE_WIDTH, value, at, from);
    for (int y = 0; y < LARGE_HEIGHT; ++y) LowestParabolas(away + y * LARGE_WIDTH, LARGE_WIDTH, 1, value, at, from);
    for (int i = 0; i < LARGE_PIXELS; ++i) away[i] = sqrtf(away[i]);
    const float px = LOGO_SCALE;
    float x0 = LARGE_WIDTH, y0 = LARGE_HEIGHT, x1 = 0, y1 = 0;
    for (int y = 0; y < LARGE_HEIGHT; ++y) {
        /* "Kirby's" stands in rows 16 to 63, the course below it to 106. */
        const uint32_t body[2] = {KdcCanvasMix(0xffff5f74, 0xffe81a44, fmaxf(0, fminf(1, ((float)y / px - 66) / 38))),
                                  KdcCanvasMix(0xffff9a1f, 0xffffe042, fmaxf(0, fminf(1, ((float)y / px - 18) / 42)))};
        static const uint32_t dark[2] = {0xff5c0f38, 0xff7a2a12}, shine[2] = {0xffffe9ee, 0xfffffbe0}, deep[2] = {0xffa60b3a, 0xffd9620c};
        for (int x = 0; x < LARGE_WIDTH; ++x) {
            const int i = y * LARGE_WIDTH + x;
            pixels[i] = 0;
            const float side = Nearer(away, x, y, 1.1f * px, 2.3f * px);
            const float rim = fmaxf(0, fminf(1, 3.5f * px - side + 0.5f)), block = fmaxf(0, fminf(1, 1.5f * px - side + 0.5f));
            if (rim <= 0) continue;
            const unsigned word = first[i] * 2 > bulge[i];
            uint32_t color = KdcCanvasMix(0xffffffff, dark[word], block);
            /* The softened ink rises steeply at the edge of a letter. */
            const float letter = fmaxf(0, fminf(1, (edge[i] - 0.5f) * px * 1.5f + 0.5f));
            if (letter > 0 && x > 0 && y > 0 && x + 1 < LARGE_WIDTH && y + 1 < LARGE_HEIGHT) {
                const float gx = (bulge[i + 1] - bulge[i - 1]) * px, gy = (bulge[i + LARGE_WIDTH] - bulge[i - LARGE_WIDTH]) * px;
                const float light = 2.6f * (0.35f * gx + 0.94f * gy);
                uint32_t face = light > 0 ? KdcCanvasMix(body[word], shine[word], fminf(0.62f, 0.75f * light)) : KdcCanvasMix(body[word], deep[word], fminf(0.75f, -light));
                face = KdcCanvasMix(face, 0xffffffff, 0.75f * KdcFrontSmooth(0.52f, 0.72f, light));
                color = KdcCanvasMix(color, face, letter);
            }
            pixels[i] = (color & 0xffffff) | (uint32_t)(255 * rim + 0.5f) << 24;
            x0 = fminf(x0, (float)x);
            x1 = fmaxf(x1, (float)x + 1);
            y0 = fminf(y0, (float)y);
            y1 = fmaxf(y1, (float)y + 1);
        }
    }
    free(work);
    free(at);
    KdcImageFree(&logo);
    if (!KdcImageInit(&logo, pixels, LARGE_WIDTH, LARGE_HEIGHT)) return;
    logo_box[0] = x0;
    logo_box[1] = y0;
    logo_box[2] = x1;
    logo_box[3] = y1;
    logo.anchor_x = (x0 + x1) / 2;
    logo.anchor_y = (y0 + y1) / 2;
}

/* ---- Painting ------------------------------------------------------------------------ */

typedef struct { float x, y, w, h, unit; } SceneryContext;

static void Puff(KdcCanvas *c, float x, float y, float r, uint32_t top, uint32_t bottom) { KdcCanvasEllipse(c, x, y, r, r, 0, top, bottom); }

/* A bank of clouds: round heads over a straight foot. */
static void PaintBank(KdcCanvas *c, const SceneryContext *k, float level, float size, float shift, uint32_t top, uint32_t bottom)
{
    static const float head[8][2] = {{0.0f, 0.90f}, {0.9f, 1.25f}, {2.0f, 0.95f}, {2.9f, 1.45f}, {4.2f, 1.05f}, {5.1f, 0.80f}, {5.9f, 1.20f}, {7.0f, 1.0f}};
    const float u = k->unit, step = 7.8f * size * u, foot = k->y + k->h;
    for (float x = k->x - step + shift * u; x < k->x + k->w + step; x += step)
        for (unsigned i = 0; i < 8; ++i) Puff(c, x + head[i][0] * size * u, k->y + level * u, head[i][1] * size * u, top, bottom);
    KdcCanvasRect(c, k->x, k->y + (level + size * 0.5f) * u, k->w, foot - k->y - (level + size * 0.5f) * u, 0, bottom, bottom);
}

static void PaintScenery(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const SceneryContext *k = context;
    const float u = k->unit, cx = k->x + k->w / 2, cy = k->y + 250 * u, far = k->w + k->h;
    KdcCanvasRect(c, k->x, k->y, k->w, k->h * 0.55f + 1, 0, 0xff2f63e8, 0xff6fa2ff);
    KdcCanvasRect(c, k->x, k->y + k->h * 0.55f, k->w, k->h * 0.45f + 1, 0, 0xff6fa2ff, 0xffffc9e6);
    for (unsigned i = 0; i < 16; ++i) {
        const float a = (float)i * PI / 8 + 0.1f, b = a + PI / 16;
        KdcCanvasTriangle(c, cx, cy, cx + far * cosf(a), cy + far * sinf(a), cx + far * cosf(b), cy + far * sinf(b), 0x13ffffff);
    }
    KdcCanvasSoftEllipse(c, cx, cy, 700 * u, 430 * u, 0.1f, 0x50ffffff);
    PaintBank(c, k, 640, 62, 20, 0xffe3dcff, 0xffcdc6fb);
    PaintBank(c, k, 690, 52, 190, 0xffffffff, 0xffffe3f2);
}

typedef struct { float x, y, scale; uint64_t letters; } PlaqueContext;      /* x, y: its middle */
#define PLAQUE_WIDE 900.0f
#define PLAQUE_HIGH 430.0f
#define PLAQUE_AROUND 46.0f

static void PaintPlaque(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    enum { COLUMNS = 11 };          /* and five rows */
    const PlaqueContext *k = context;
    const float s = k->scale, w = PLAQUE_WIDE * s, h = PLAQUE_HIGH * s, x = k->x - w / 2, y = k->y - h / 2;
    KdcCanvasShadow(c, x + 8 * s, y + 20 * s, w - 16 * s, h - 8 * s, 46 * s, 28 * s, 0x66102060);
    KdcCanvasRect(c, x, y, w, h, 50 * s, 0xffffe58c, 0xfff0a02c);
    KdcCanvasFrame(c, x + 2 * s, y + 2 * s, w - 4 * s, h - 4 * s, 48 * s, 4 * s, 0xa0fff8d8);
    KdcCanvasRect(c, x + 14 * s, y + 14 * s, w - 28 * s, h - 28 * s, 38 * s, 0xffc77b1c, 0xffd98f28);
    const float in = 19 * s, ix = x + in, iy = y + in, iw = w - 2 * in, ih = h - 2 * in, side = iw / COLUMNS;
    KdcCanvasRect(c, ix, iy, iw, ih, 34 * s, 0xfffdfdff, 0xffeceaff);
    /* The checker of a course; the squares at the corners are left out for the round ones. */
    const int rows = (int)ceilf(ih / side - 0.1f);
    for (int row = 0; row < rows; ++row)
        for (int column = row & 1; column < COLUMNS; column += 2) {
            const bool edge = (row == 0 || row == rows - 1) && (column == 0 || column == COLUMNS - 1);
            const float top = iy + (float)row * side, high = fminf(side, iy + ih - top);
            if (!edge) KdcCanvasRect(c, ix + (float)column * side, top, side, high, 0, 0xffc9c6fb, 0xffbdb8f6);
        }
    KdcCanvasSoftEllipse(c, k->x, k->y, 0.52f * iw, 0.62f * ih, 0.15f, 0x90ffffff);
    KdcCanvasRect(c, ix + 12 * s, iy + 8 * s, iw - 24 * s, 40 * s, 20 * s, 0x60ffffff, 0x08ffffff);
}

static void PaintLogo(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const PlaqueContext *k = context;
    KdcCanvasImage(c, &logo, k->x, k->y, k->scale, k->scale, 1);
}

static void PaintLight(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)unit;
    const float *dark = context;
    const uint32_t color = (uint32_t)(255 * *dark + 0.5f) << 24;
    KdcCanvasRect(c, box.x - 1, box.y - 1, box.w + 2, box.h + 2, 0, color, color);
}

typedef struct { float x, y, size, share; } GlintContext;

static void PaintGlint(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const GlintContext *k = context;
    const uint32_t color = (uint32_t)(255 * k->share) << 24 | 0xffffff;
    const float waist = 0.14f * k->size;
    for (unsigned i = 0; i < 4; ++i) {
        const float a = (float)i * PI / 2, co = cosf(a), si = sinf(a);
        KdcCanvasTriangle(c, k->x + k->size * si, k->y - k->size * co, k->x + waist * co, k->y + waist * si, k->x - waist * co, k->y - waist * si, color);
    }
    KdcCanvasSoftEllipse(c, k->x, k->y, 0.5f * k->size, 0.5f * k->size, 0, color);
}

typedef struct { float x, y, unit, share; } TextContext;

static void PaintStart(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const TextContext *k = context;
    KdcCanvas on = *c;
    on.fade = 1 - (1 - c->fade) * k->share;
    KdcFrontLettersCentered(&on, k->x, k->y - 22 * k->unit, 36 * k->unit, 4.5f * k->unit, "Press Start", 0xffffffff, 0xff3a3f9e);
}

/* The sign is not among the letters of the font. */
static float PaintRight(KdcCanvas *c, float x, float y, float size, const char *text, uint32_t color)
{
    KdcCanvasArc(c, x + 0.40f * size, y + 0.62f * size, 0.36f * size, 0, 2 * PI, 0.075f * size, color);
    KdcCanvasText(c, x + 0.235f * size, y + 0.26f * size, 0.60f * size, "c", color);
    KdcCanvasText(c, x + 0.92f * size, y, size, text, color);
    return 0.92f * size + KdcCanvasTextWidth(text, size);
}

static void PaintRights(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    static const char *const lines[2] = {"1994, 1995 HAL Laboratory, Inc.", "1994, 1995 Nintendo"};
    const TextContext *k = context;
    const float size = 19 * k->unit;
    for (unsigned i = 0; i < 2; ++i) {
        const float w = 0.92f * size + KdcCanvasTextWidth(lines[i], size);
        PaintRight(c, k->x - w / 2, k->y + 23 * (float)i * k->unit, size, lines[i], 0xff55508f);
    }
}

/* "1PLAY GAME" as somebody would write it. */
static void Nicer(const char *text, char *out, size_t size)
{
    static const char *const words[][2] = {{"1PLAY", "1 Player"}, {"2PLAY", "2 Player"}, {"1P", "1P"}, {"2P", "2P"}, {"CPU", "CPU"}, {"VS", "vs"}, {"BGM", "BGM"}, {"GAME", "Game"}};
    size_t used = 0;
    while (*text && used + 1 < size) {
        if (*text == ' ') {
            if (used && out[used - 1] != ' ') out[used++] = ' ';
            ++text;
            continue;
        }
        size_t length = strcspn(text, " ");
        const char *known = NULL;
        for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
            if (strlen(words[i][0]) == length && !strncmp(text, words[i][0], length)) known = words[i][1];
        if (known) used += (size_t)snprintf(out + used, size - used, "%s", known);
        else for (size_t i = 0; i < length && used + 1 < size; ++i) out[used++] = (char)(i ? tolower((unsigned char)text[i]) : text[i]);
        if (used >= size) used = size - 1;
        text += length;
    }
    out[used] = 0;
}

typedef struct { float x, y, w, h, unit, step, bar, share; uint8_t count; } PanelContext;       /* bar: the middle of the chosen row, or below 0 */
typedef struct { float x, y, size, chosen, share; char text[KDC_MENU_LETTERS + 16]; } RowContext;

static void PaintPanel(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const PanelContext *k = context;
    const float u = k->unit;
    KdcCanvas on = *c;
    on.fade = 1 - (1 - c->fade) * k->share;
    KdcCanvasShadow(&on, k->x + 6 * u, k->y + 14 * u, k->w - 12 * u, k->h - 8 * u, 36 * u, 22 * u, 0x60203070);
    KdcCanvasRect(&on, k->x, k->y, k->w, k->h, 38 * u, 0xffffffff, 0xfff1edff);
    KdcCanvasFrame(&on, k->x, k->y, k->w, k->h, 38 * u, 5 * u, 0xffffa9cb);
    if (k->bar >= 0) {
        const float h = fminf(50 * u, k->step * 0.94f), y = k->bar - h / 2;
        KdcCanvasRect(&on, k->x + 18 * u, y + 4 * u, k->w - 36 * u, h, h / 2, 0xffc94a80, 0xffc94a80);
        KdcCanvasRect(&on, k->x + 18 * u, y, k->w - 36 * u, h, h / 2, 0xffff8fb9, 0xfff25f97);
        KdcCanvasRect(&on, k->x + 36 * u, y + 4 * u, k->w - 72 * u, h * 0.30f, h * 0.15f, 0x58ffffff, 0x18ffffff);
    }
}

static void PaintRow(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)unit;
    const RowContext *k = context;
    KdcCanvas on = *c;
    on.fade = 1 - (1 - c->fade) * k->share;
    KdcUiLabel(&on, box, k->size, KDC_UI_LEFT, KdcCanvasMix(0xff574b86, 0xffffffff, k->chosen), k->text);
}

static void ShowMenu(const KdcUi *ui, const KdcTitleScene *t, const KdcFrontPlace *p, float middle)
{
    const float share = KdcFrontSmooth(0.35f, 0.9f, t->menu_share), u = p->unit;
    if (share <= 0 || !t->count) return;
    size_t longest = 0;
    char text[KDC_MENU_ROWS][KDC_MENU_LETTERS + 16];
    for (unsigned i = 0; i < t->count; ++i) {
        Nicer(t->row[i].text, text[i], sizeof(text[i]));
        if (strlen(text[i]) > longest) longest = strlen(text[i]);
    }
    const float step = fminf(56, 342 / (float)t->count), size = fminf(36, step * 0.72f);
    const float pop = t->menu ? 0.9f + 0.1f * KdcFrontPop(t->menu_share) : 1;
    PanelContext k;
    memset(&k, 0, sizeof(k));
    k.unit = u;
    k.w = fminf(620, fmaxf(430, 120 + (float)longest * size * 0.60f)) * u * pop;
    k.h = (step * (float)t->count + 34) * u * pop;
    k.x = middle + 130 * u - k.w / 2;
    k.y = p->top + 464 * u - k.h / 2;
    k.step = step * u;
    k.share = share;
    k.count = (uint8_t)t->count;
    const float first = k.y + 17 * u * pop + k.step / 2;
    k.bar = t->chosen == NO_ROW ? -1 : first + t->pointer * k.step;
    const float around = 40 * u;
    KdcFrontAdd(ui, (KdcUiBox){k.x - around, k.y - around, k.w + 2 * around, k.h + 2 * around}, PaintPanel, &k, sizeof(k));
    for (unsigned i = 0; i < t->count; ++i) {
        RowContext r;
        memset(&r, 0, sizeof(r));
        /* One after the other from the right. */
        const float in = KdcFrontSmooth(0, 9, t->menu_age - 1.5f * (float)i);
        r.x = k.x + (84 + 26 * (1 - in)) * u;
        r.y = first + (float)i * k.step;
        r.size = size * u;
        r.share = share * in;
        r.chosen = t->chosen == NO_ROW ? 0 : fmaxf(0, 1 - 1.6f * fabsf(t->pointer - (float)i));
        memcpy(r.text, text[i], sizeof(r.text));
        KdcFrontAdd(ui, (KdcUiBox){r.x, r.y - k.step / 2, k.w - 100 * u, k.step}, PaintRow, &r, sizeof(r));
    }
    if (k.bar >= 0) KdcFrontStar(ui, k.x + 50 * u, k.bar, 0.38f * fminf(50 * u, k.step) * (1 + 0.06f * sinf(t->age * 0.16f)) * share, t->age * 0.045f, 0.10f, 0.12f, 1);
}

/* Those far away are small and slow, and behind the plaque. They move on in every second frame of the
 * game, one half of them in turn with the other, which nobody sees at their speed and saves their cost. */
static void ShowStars(const KdcUi *ui, const KdcTitleScene *t, const KdcFrontPlace *p)
{
    enum { STARS = 11 };
    const float u = p->unit, wide = ui->picture.w / u, loop = 860;
    for (unsigned i = 0; i < STARS; ++i) {
        const float age = 2 * floorf((t->age + (float)(i & 1)) / 2);
        const float seed = (float)(i * 73 % 101) / 101, size = 15 + 16 * (float)(i * 37 % 29) / 29;
        const float fall = 0.35f + 0.022f * size, way = fmodf(seed * loop * 7.3f + age * fall, loop) - 70;
        /* In the two strips beside the plaque, or anywhere if there is none. */
        const float strip = fmaxf(90, (wide - PLAQUE_WIDE) / 2 + 60), across = strip * (0.06f + 0.88f * (float)(i * 41 % 53) / 53);
        const float x = (i & 1 ? wide - across : across) + 14 * sinf(age * 0.012f + (float)i);
        KdcFrontStar(ui, ui->picture.x + x * u, p->top + way * u, size * u, age * (0.010f + 0.007f * seed) * (i & 2 ? 1 : -1) + seed * 6, 0.25f * sinf(age * 0.02f + (float)i),
                     0.10f, 1);
    }
}

enum { PLAQUE_COMES = 46, LETTERS_START = 14, LETTERS_COME = 40 };
#define SMALL_PLAQUE 0.57f
static KdcFrontStill scenery, bare_plaque, plaque, small_plaque;

static PlaqueContext LettersOn(float x, float y, float scale, float share)
{
    PlaqueContext k;
    memset(&k, 0, sizeof(k));
    const float wide = logo_box[2] - logo_box[0], high = logo_box[3] - logo_box[1];
    k.x = x;
    k.y = y - 10 * scale;
    k.scale = fminf(0.90f * PLAQUE_WIDE / wide, 0.84f * PLAQUE_HIGH / high) * scale * share;
    k.letters = logo_hash;
    return k;
}

static void PreparePlaque(KdcFrontStill *still, float scale, bool lettered)
{
    const float w = ceilf((PLAQUE_WIDE + 2 * PLAQUE_AROUND) * scale), h = ceilf((PLAQUE_HIGH + 2 * PLAQUE_AROUND) * scale);
    KdcCanvas c;
    if (!KdcFrontStillBegin(still, (int)w, (int)h, lettered ? logo_hash : 0, &c)) return;
    PlaqueContext k;
    memset(&k, 0, sizeof(k));
    k.x = w / 2;
    k.y = h / 2;
    k.scale = scale;
    PaintPlaque(&c, (KdcUiBox){0, 0, w, h}, scale, &k);
    if (!lettered) return;
    k = LettersOn(w / 2, h / 2, scale, 1);
    PaintLogo(&c, (KdcUiBox){0, 0, w, h}, scale, &k);
}

static void PrepareStills(int width, int height, float unit)
{
    KdcCanvas c;
    if (KdcFrontStillBegin(&scenery, width, height, 0, &c)) {
        const SceneryContext k = {0, 0, (float)width, (float)height, unit};
        PaintScenery(&c, (KdcUiBox){0, 0, (float)width, (float)height}, unit, &k);
    }
    PreparePlaque(&bare_plaque, unit, false);
    PreparePlaque(&plaque, unit, true);
    PreparePlaque(&small_plaque, SMALL_PLAQUE * unit, true);
}

void KdcTitleGone(void)
{
    KdcFrontStillFree(&scenery);
    KdcFrontStillFree(&bare_plaque);
    KdcFrontStillFree(&plaque);
    KdcFrontStillFree(&small_plaque);
}

void KdcTitlePaint(const KdcUi *ui, const KdcTitleScene *t, const KdcFrontStyle *style)
{
    if (!t->active) return;
    BuildLogo();
    if (!logo.levels[0]) return;
    const KdcFrontPlace p = KdcFrontPlaceOf(ui, style->extra);
    const float u = p.unit, middle = ui->picture.x + ui->picture.w / 2, away = KdcFrontSmooth(0, 0.9f, t->menu_share);
    PrepareStills((int)ceilf(ui->picture.w), (int)ceilf(ui->picture.h), u);
    KdcFrontStillAdd(ui, &scenery, ui->picture.x, ui->picture.y);
    ShowStars(ui, t, &p);

    /* The plaque drops in, then the letters come; for the menu both are small. */
    const float drop = KdcFrontPop(t->age / PLAQUE_COMES), letters = KdcFrontPop((t->age - LETTERS_START) / LETTERS_COME);
    const float scale = (1 - (1 - SMALL_PLAQUE) * away) * u, py = p.top + ((1 - drop) * -420 + 240 + (143 - 240) * away) * u;
    /* The menu may open before all letters are there. */
    if (away >= 1 && letters >= 1) KdcFrontStillAdd(ui, &small_plaque, middle - (float)small_plaque.width / 2, py - (float)small_plaque.height / 2);
    else if (away > 0) KdcFrontStillAddScaled(ui, letters >= 1 ? &plaque : &bare_plaque, middle, py, scale / u);
    else KdcFrontStillAdd(ui, letters >= 1 ? &plaque : &bare_plaque, middle - (float)plaque.width / 2, py - (float)plaque.height / 2);
    const float wide = logo_box[2] - logo_box[0], high = logo_box[3] - logo_box[1];
    if (letters > 0) {
        const PlaqueContext l = LettersOn(middle, py, scale, letters);
        if (letters < 1) KdcFrontAdd(ui, (KdcUiBox){l.x - 0.52f * wide * l.scale, l.y - 0.53f * high * l.scale, 1.04f * wide * l.scale, 1.06f * high * l.scale}, PaintLogo, &l, sizeof(l));
        /* Light catches on the letters, here and there. */
        static const float at[6][2] = {{-0.30f, -0.36f}, {0.35f, 0.10f}, {0.02f, -0.30f}, {-0.43f, 0.20f}, {0.22f, -0.40f}, {-0.12f, 0.22f}};
        const float turn = (t->age - 70) / 52;
        if (turn > 0) {
            const unsigned i = (unsigned)turn % 6;
            const float part = turn - floorf(turn), share = sinf(PI * fminf(1, part * 2));
            GlintContext g;
            memset(&g, 0, sizeof(g));
            if (part < 0.5f) {
                g = (GlintContext){l.x + at[i][0] * wide * l.scale, l.y + at[i][1] * high * l.scale, (18 + 22 * share) * scale, share};
                KdcFrontAdd(ui, (KdcUiBox){g.x - g.size, g.y - g.size, 2 * g.size, 2 * g.size}, PaintGlint, &g, sizeof(g));
            }
        }
    }

    /* He hops in, and aside for the menu. */
    const float arrives = KdcFrontSmooth(20, 52, t->age), hop = sinf(PI * arrives) * 170 * (arrives < 1), beside = sinf(PI * away) * 70;
    const float beat = sinf(t->age * 0.085f);
    KdcFrontKirby f;
    memset(&f, 0, sizeof(f));
    f.radius = (86 + 6 * away) * u;
    f.x = middle + (-330 * (1 - arrives) - 292 * away) * u;
    f.y = p.top + (760 + (508 - 760) * arrives - hop - beside + 18 * away) * u;
    f.turn = 0.12f * sinf(t->age * 0.021f) - 0.30f * away;
    f.lean = 0.05f * sinf(t->age * 0.0425f);
    f.stretch = 0.022f * beat - 0.20f * expf(-fmaxf(0, t->age - 52) * 0.10f) * cosf(fmaxf(0, t->age - 52) * 0.32f) * (t->age > 52);
    f.light = 1;
    f.frames = (unsigned)t->age;
    f.eyes = fmodf(t->age, 210) > 203 ? KDC_EYES_SHUT : KDC_EYES_OPEN;
    f.rig = (KdcActorRig){.legs = 1, .arm = {0.72f + 0.20f * sinf(t->age * 0.17f) * (0.35f + 0.65f * away), 0.62f - 0.5f * away}, .smile = 0.30f + 0.25f * away,
                          .foot_fore = {0, 0.10f}, .foot_up = {0, 0.10f * (1 - away)}, .foot_tip = {0, 0.35f * (1 - away)}};
    KdcFrontKirbyAdd(ui, &f, style);

    TextContext x;
    memset(&x, 0, sizeof(x));
    x = (TextContext){middle, p.top + 634 * u, u, (1 - KdcFrontSmooth(0, 0.3f, t->menu_share)) * KdcFrontSmooth(60, 80, t->age) * (0.70f + 0.30f * sinf(t->age * 0.075f))};
    if (x.share > 0.01f) KdcFrontAdd(ui, (KdcUiBox){x.x - 190 * u, x.y - 34 * u, 380 * u, 68 * u}, PaintStart, &x, sizeof(x));
    x = (TextContext){middle, p.top + 665 * u, u, 1};
    KdcFrontAdd(ui, (KdcUiBox){x.x - 260 * u, x.y - 4 * u, 520 * u, 56 * u}, PaintRights, &x, sizeof(x));
    ShowMenu(ui, t, &p, middle);
    const float dark = 1 - t->light;
    if (dark > 0.002f) KdcFrontAdd(ui, ui->picture, PaintLight, &dark, sizeof(dark));
}
