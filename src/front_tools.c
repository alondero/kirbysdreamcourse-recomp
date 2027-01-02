/* What the scenes of front_scenes.h have in common. */
#include "front_scenes.h"

#include "ball_figure.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { TILES_ACROSS = 4, TILE = 8, SCREEN_WIDTH = 256, SCREEN_HEIGHT = 224, DESIGN_HEIGHT = 720, DRAWING_BORDER = 2 };

void KdcDrawingRead(const uint16_t *vram, unsigned tiles, unsigned planes, unsigned ink, KdcDrawing *out)
{
    memset(out, 0, sizeof(*out));
    const unsigned words = 4 * planes;
    for (unsigned y = 0; y < KDC_DRAWING_HEIGHT; ++y) {
        for (unsigned x = 0; x < KDC_DRAWING_WIDTH; ++x) {
            const unsigned tile = tiles + (y / TILE * TILES_ACROSS + x / TILE) * words, bit = TILE - 1 - x % TILE;
            unsigned color = 0;
            for (unsigned plane = 0; plane < planes; ++plane) {
                const uint16_t word = vram[(tile + plane / 2 * TILE + y % TILE) & 0x7fff];
                color |= (unsigned)(word >> (bit + (plane & 1) * 8) & 1) << plane;
            }
            if (color == ink) out->row[y] |= 0x80000000u >> x;
        }
    }
}

bool KdcDrawingEmpty(const KdcDrawing *drawing)
{
    for (unsigned y = 0; y < KDC_DRAWING_HEIGHT; ++y) if (drawing->row[y]) return false;
    return true;
}

static bool Inked(const KdcDrawing *d, int x, int y)
{
    return x >= 0 && y >= 0 && x < KDC_DRAWING_WIDTH && y < KDC_DRAWING_HEIGHT && (d->row[y] & 0x80000000u >> x) != 0;
}

uint32_t KdcFrontLit(uint32_t color, float light)
{
    const uint32_t a = color & 0xff000000u;
    return a | (uint32_t)((float)(color >> 16 & 255) * light) << 16 | (uint32_t)((float)(color >> 8 & 255) * light) << 8 |
           (uint32_t)((float)(color & 255) * light);
}

/* The members of the cartridge are written in black on a sheet that is filled. */
static bool Sheet(const KdcDrawing *d)
{
    unsigned count = 0;
    for (int y = 0; y < KDC_DRAWING_HEIGHT; ++y) for (int x = 0; x < KDC_DRAWING_WIDTH; ++x) count += Inked(d, x, y);
    return count > (KDC_DRAWING_WIDTH - 2 * DRAWING_BORDER) * (KDC_DRAWING_HEIGHT - 2 * DRAWING_BORDER) / 2;
}

static KdcDrawing Negative(const KdcDrawing *d)
{
    KdcDrawing out = {{0}};
    for (int y = DRAWING_BORDER; y < KDC_DRAWING_HEIGHT - DRAWING_BORDER; ++y)
        for (int x = DRAWING_BORDER; x < KDC_DRAWING_WIDTH - DRAWING_BORDER; ++x)
            if (!Inked(d, x, y)) out.row[y] |= 0x80000000u >> x;
    return out;
}

void KdcDrawingPaint(KdcCanvas *c, const KdcDrawing *drawing, KdcUiBox box, float radius, float light)
{
    const bool sheet = Sheet(drawing);
    const KdcDrawing negative = Negative(drawing);
    if (sheet) drawing = &negative;
    const uint32_t ink = KdcFrontLit(sheet ? 0xff3c2150 : 0xffffffff, light);
    KdcCanvasRect(c, box.x, box.y, box.w, box.h, radius, KdcFrontLit(sheet ? 0xffffffff : 0xff3a2456, light),
                  KdcFrontLit(sheet ? 0xfff6fbff : 0xff54357a, light));
    const float side = fminf(box.w / KDC_DRAWING_WIDTH, box.h / KDC_DRAWING_HEIGHT);
    const float left = box.x + (box.w - side * KDC_DRAWING_WIDTH) / 2, top = box.y + (box.h - side * KDC_DRAWING_HEIGHT) / 2;
    /* A pixel is a dot of the pen, and a stroke goes to each neighbor that is drawn too. */
    static const int8_t ways[4][2] = {{1, 0}, {0, 1}, {1, 1}, {-1, 1}};
    for (int y = 0; y < KDC_DRAWING_HEIGHT; ++y) {
        for (int x = 0; x < KDC_DRAWING_WIDTH; ++x) {
            if (!Inked(drawing, x, y)) continue;
            const float px = left + ((float)x + 0.5f) * side, py = top + ((float)y + 0.5f) * side;
            bool alone = true;
            for (unsigned i = 0; i < 4; ++i) {
                const int nx = x + ways[i][0], ny = y + ways[i][1];
                if (Inked(drawing, x - ways[i][0], y - ways[i][1])) alone = false;
                if (!Inked(drawing, nx, ny)) continue;
                alone = false;
                /* Around a corner that is filled the diagonal adds nothing. */
                if (i >= 2 && (Inked(drawing, nx, y) || Inked(drawing, x, ny))) continue;
                KdcCanvasLine(c, px, py, px + (float)ways[i][0] * side, py + (float)ways[i][1] * side, 1.15f * side, ink);
            }
            if (alone) KdcCanvasEllipse(c, px, py, 0.66f * side, 0.66f * side, 0, ink, ink);
        }
    }
}

void KdcFrontLetters(KdcCanvas *c, float x, float y, float size, float rim, const char *text, uint32_t top, uint32_t around)
{
    KdcCanvasTextWider(c, x, y + 0.07f * size, size, rim, text, KdcCanvasMix(around & 0xffffff, around, 0.35f));
    KdcCanvasTextWider(c, x, y, size, rim, text, around);
    KdcCanvasText(c, x, y, size, text, top);
}

float KdcFrontLettersCentered(KdcCanvas *c, float x, float y, float size, float rim, const char *text, uint32_t top, uint32_t around)
{
    const float width = KdcCanvasTextWidth(text, size);
    KdcFrontLetters(c, x - width / 2, y, size, rim, text, top, around);
    return width;
}

float KdcFrontSmooth(float from, float to, float at)
{
    const float t = fmaxf(0, fminf(1, (at - from) / (to - from)));
    return t * t * (3 - 2 * t);
}

float KdcFrontPop(float t)
{
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    return 1 - expf(-5.5f * t) * cosf(8.5f * t) * (1 - t);
}

KdcFrontPlace KdcFrontPlaceOf(const KdcUi *ui, int extra)
{
    const KdcUiBox *p = &ui->picture;
    const float across = p->w / (float)(SCREEN_WIDTH + 2 * extra);
    return (KdcFrontPlace){p->x + (float)extra * across, p->y, across, p->h / SCREEN_HEIGHT, p->h / DESIGN_HEIGHT};
}

void KdcFrontAdd(const KdcUi *ui, KdcUiBox box, KdcUiPaint *paint, const void *context, size_t size)
{
    const KdcUiBox *p = &ui->picture;
    const float x0 = fmaxf(p->x, box.x), x1 = fminf(p->x + p->w, box.x + box.w);
    const float y0 = fmaxf(p->y, box.y), y1 = fminf(p->y + p->h, box.y + box.h);
    if (x1 > x0 && y1 > y0) KdcUiAdd(ui, (KdcUiBox){x0, y0, x1 - x0, y1 - y0}, paint, context, size);
}

typedef struct { float x, y, size, turn, rock, glow, light; } StarContext;

static void PaintStar(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const StarContext *k = context;
    KdcSolidStarDraw(c, k->x, k->y, k->size, k->turn, k->rock, k->glow, k->light);
}

void KdcFrontStar(const KdcUi *ui, float x, float y, float size, float turn, float rock, float glow, float light)
{
    if (size < 1 || light <= 0) return;
    StarContext k;
    memset(&k, 0, sizeof(k));
    k = (StarContext){x, y, size, turn, rock, glow, light};
    const float reach = 1.2f * size;
    KdcFrontAdd(ui, (KdcUiBox){x - reach, y - reach, 2 * reach, 2 * reach}, PaintStar, &k, sizeof(k));
}

typedef struct { KdcFrontKirby kirby; int character; uint16_t shades[KDC_SHADES]; const uint8_t *face; } KirbyContext;

static uint32_t Shade(uint16_t color)
{
    const uint32_t r = color & 31, g = color >> 5 & 31, b = color >> 10 & 31;
    return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

static void PaintKirby(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    enum { ROW_LINE = 1, ROW_SHADES = 2, ROW_WHITE = 7 };
    const KirbyContext *k = context;
    const KdcFrontKirby *f = &k->kirby;
    uint32_t row[16] = {0};
    row[ROW_LINE] = 0x200818;
    for (unsigned i = 0; i < KDC_SHADES; ++i) row[ROW_SHADES + i] = Shade(k->shades[i]);
    row[ROW_WHITE] = 0xf8f8f8;
    KdcBallPart parts[KDC_BALL_PARTS];
    KdcPartsFigure p = {.parts = parts, .face = k->face, .span = 2.5f, .light = f->light};
    p.count = KdcActorParts(&f->rig, row, (unsigned)k->character, f->eyes, f->frames, parts);
    /* His own axes are right, front and up. He turns about the last, is pressed along it, and leans; the
     * viewer looks down on him a little. */
    const float ct = cosf(f->turn), st = sinf(f->turn), cl = cosf(f->lean), sl = sinf(f->lean);
    const float tall = expf(f->stretch), wide = 1 / sqrtf(tall), cp = cosf(0.14f), sp = sinf(0.14f);
    const float right[3] = {-ct * wide, st * wide, 0}, up[3] = {0, 0, tall}, near[3] = {st * wide, ct * wide, 0};
    for (unsigned i = 0; i < 3; ++i) {
        const float x = cl * right[i] + sl * up[i], y = cl * up[i] - sl * right[i];
        p.body[i] = x;
        p.body[3 + i] = cp * y - sp * near[i];
        p.body[6 + i] = sp * y + cp * near[i];
    }
    KdcPartsDraw(c, f->x, f->y, f->radius, &p);
}

void KdcFrontKirbyAdd(const KdcUi *ui, const KdcFrontKirby *kirby, const KdcFrontStyle *style)
{
    KirbyContext k;
    memset(&k, 0, sizeof(k));
    k.kirby = *kirby;
    k.character = style->character[kirby->player];
    memcpy(k.shades, style->shades[kirby->player], sizeof(k.shades));
    k.face = style->face;
    const float reach = 2.5f * kirby->radius;
    KdcFrontAdd(ui, (KdcUiBox){kirby->x - reach, kirby->y - reach, 2 * reach, 2 * reach}, PaintKirby, &k, sizeof(k));
}

bool KdcFrontStillBegin(KdcFrontStill *still, int width, int height, uint64_t key, KdcCanvas *c)
{
    if (still->pixels && still->width == width && still->height == height && still->key == key) return false;
    KdcFrontStillFree(still);
    if (width < 1 || height < 1 || !(still->pixels = calloc((size_t)width * (size_t)height, sizeof(*still->pixels)))) return false;
    still->width = width;
    still->height = height;
    still->key = key;
    ++still->number;
    *c = (KdcCanvas){.pixels = still->pixels, .stride = width, .width = width, .height = height, .aspect = 1, .clip_y1 = height,
                     .clip_x1 = (float)width, .layer = true};
    return true;
}

void KdcFrontStillFree(KdcFrontStill *still)
{
    free(still->pixels);
    still->pixels = NULL;
}

/* `number` is for the window alone, which compares contexts: a still made anew is painted again. */
typedef struct { const KdcFrontStill *still; uint32_t number; int x, y; float left, top, scale; } StillContext;

static void PaintStill(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const StillContext *k = context;
    const KdcFrontStill *s = k->still;
    if (!s->pixels) return;
    const int x0 = k->x > (int)c->clip_x0 ? k->x : (int)c->clip_x0, x1 = k->x + s->width < (int)c->clip_x1 ? k->x + s->width : (int)c->clip_x1;
    const int y0 = k->y > c->clip_y0 ? k->y : c->clip_y0, y1 = k->y + s->height < c->clip_y1 ? k->y + s->height : c->clip_y1;
    for (int y = y0; y < y1; ++y) {
        const uint32_t *from = s->pixels + (size_t)(y - k->y) * (size_t)s->width - k->x;
        uint32_t *to = c->pixels + (size_t)y * (size_t)c->stride;
        for (int x = x0; x < x1; ++x) {
            const uint32_t over = from[x], a = over >> 24;
            if (a == 255) { to[x] = over; continue; }
            if (!a) continue;
            const uint32_t keep = 256 - a - (a >> 7), under = to[x];
            to[x] = over + ((under & 0xff00ff) * keep >> 8 & 0xff00ff) + ((under >> 8 & 0xff00ff) * keep & 0xff00ff00);
        }
    }
}

static void PaintScaledStill(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const StillContext *k = context;
    const KdcFrontStill *s = k->still;
    if (!s->pixels) return;
    const KdcImage image = {.width = s->width, .height = s->height, .levels = {s->pixels}};
    KdcCanvasImage(c, &image, k->left, k->top, k->scale, k->scale, 1);
}

void KdcFrontStillAdd(const KdcUi *ui, const KdcFrontStill *still, float x, float y)
{
    StillContext k;
    memset(&k, 0, sizeof(k));
    k.still = still;
    k.number = still->number;
    k.x = (int)floorf(x + 0.5f);
    k.y = (int)floorf(y + 0.5f);
    KdcFrontAdd(ui, (KdcUiBox){(float)k.x, (float)k.y, (float)still->width, (float)still->height}, PaintStill, &k, sizeof(k));
}

void KdcFrontStillAddScaled(const KdcUi *ui, const KdcFrontStill *still, float x, float y, float scale)
{
    StillContext k;
    memset(&k, 0, sizeof(k));
    k.still = still;
    k.number = still->number;
    k.scale = scale;
    const float w = (float)still->width * scale, h = (float)still->height * scale;
    /* The box is cut to the picture, and the place of the still is not. */
    k.left = x - w / 2;
    k.top = y - h / 2;
    KdcFrontAdd(ui, (KdcUiBox){k.left, k.top, w, h}, PaintScaledStill, &k, sizeof(k));
}
