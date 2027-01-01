#include "window_ui.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* A picture of more rows than this costs more to paint than anybody sees. */
enum { ROWS_MAX = 1440, WIDGETS_MAX = 512, ARENA = 64 * 1024, DAMAGE_MAX = 8 };

typedef struct { int x0, y0, x1, y1; } Rect;
typedef struct {
    Rect rect;
    KdcUiBox box;
    KdcUiPaint *paint;
    size_t at, size;
} Widget;
typedef struct {
    Widget widgets[WIDGETS_MAX];
    int count;
    _Alignas(16) unsigned char arena[ARENA];
    size_t used;
    float unit;
} List;

static List lists[2], *now = &lists[0], *before = &lists[1];
static uint32_t *pixels;
static size_t room;
static int width, height;
static uint64_t revision;

static Rect Cut(Rect a, Rect b)
{
    if (a.x0 < b.x0) a.x0 = b.x0;
    if (a.y0 < b.y0) a.y0 = b.y0;
    if (a.x1 > b.x1) a.x1 = b.x1;
    if (a.y1 > b.y1) a.y1 = b.y1;
    return a;
}
static bool Empty(Rect r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }
static Rect Join(Rect a, Rect b)
{
    if (Empty(a)) return b;
    if (Empty(b)) return a;
    if (b.x0 < a.x0) a.x0 = b.x0;
    if (b.y0 < a.y0) a.y0 = b.y0;
    if (b.x1 > a.x1) a.x1 = b.x1;
    if (b.y1 > a.y1) a.y1 = b.y1;
    return a;
}
static long Area(Rect r) { return Empty(r) ? 0 : (long)(r.x1 - r.x0) * (r.y1 - r.y0); }

void KdcUiBegin(KdcUi *ui, int window_width, int window_height, KdcUiBox safe, KdcUiBox picture,
                double alpha, uint32_t milliseconds)
{
    float shrink = window_height > ROWS_MAX ? (float)ROWS_MAX / (float)window_height : 1;
    if ((float)window_width * shrink > 2.5f * ROWS_MAX * 1.8f)
        shrink = 2.5f * ROWS_MAX * 1.8f / (float)window_width;
    memset(ui, 0, sizeof(*ui));
    ui->width = (int)lroundf((float)window_width * shrink);
    ui->height = (int)lroundf((float)window_height * shrink);
    if (ui->width < 1) ui->width = 1;
    if (ui->height < 1) ui->height = 1;
    ui->safe = (KdcUiBox){safe.x * shrink, safe.y * shrink, safe.w * shrink, safe.h * shrink};
    ui->picture = (KdcUiBox){picture.x * shrink, picture.y * shrink, picture.w * shrink, picture.h * shrink};
    /* A narrow window, such as a telephone held upright, is as wide as 900 units instead. */
    ui->unit = fminf((float)ui->height / 720, (float)ui->width / 900);
    ui->alpha = alpha;
    ui->milliseconds = milliseconds;
    now->count = 0;
    now->used = 0;
    now->unit = ui->unit;
    if (width != ui->width || height != ui->height) {
        const size_t need = (size_t)ui->width * (size_t)ui->height;
        if (need > room) {
            uint32_t *grown = realloc(pixels, need * sizeof(*pixels));
            if (!grown) {
                width = height = 0;
                return;
            }
            pixels = grown;
            room = need;
        }
        width = ui->width;
        height = ui->height;
        memset(pixels, 0, need * sizeof(*pixels));
        before->count = 0;
        revision += 2;          /* nothing of the last picture holds */
    }
}

void KdcUiAdd(const KdcUi *ui, KdcUiBox box, KdcUiPaint *paint, const void *context, size_t size)
{
    (void)ui;
    if (now->count >= WIDGETS_MAX || size > KDC_UI_CONTEXT_MAX || now->used + size > ARENA || !width) return;
    Widget *w = &now->widgets[now->count];
    /* Bytes that a comparison sees must not be left over from another frame. */
    memset(w, 0, sizeof(*w));
    w->box = box;
    w->rect = Cut((Rect){(int)floorf(box.x), (int)floorf(box.y), (int)ceilf(box.x + box.w),
                         (int)ceilf(box.y + box.h)}, (Rect){0, 0, width, height});
    if (Empty(w->rect)) return;
    w->paint = paint;
    w->at = now->used;
    w->size = size;
    if (size) memcpy(now->arena + now->used, context, size);
    now->used += (size + 15) & ~(size_t)15;
    now->count++;
}

static bool Same(const Widget *a, const Widget *b)
{
    return a->paint == b->paint && a->size == b->size && !memcmp(&a->box, &b->box, sizeof(a->box)) &&
           !memcmp(now->arena + a->at, before->arena + b->at, a->size);
}

/* Rectangles that together cover `r` and the others, none overlapping another. */
static int Damage(Rect *list, int count, Rect r)
{
    if (Empty(r)) return count;
    for (int i = 0; i < count;) {
        const Rect joined = Join(list[i], r);
        if (Empty(Cut(list[i], r)) && Area(joined) > (Area(list[i]) + Area(r)) * 5 / 4) {
            ++i;
            continue;
        }
        r = joined;
        list[i] = list[--count];
        i = 0;
    }
    if (count == DAMAGE_MAX) {
        /* No room for another: it goes with the one that grows least by it. */
        int best = 0;
        long least = 0;
        for (int i = 0; i < count; ++i) {
            const long grows = Area(Join(list[i], r)) - Area(list[i]);
            if (!i || grows < least) { best = i; least = grows; }
        }
        r = Join(list[best], r);
        list[best] = list[--count];
        return Damage(list, count, r);          /* it may reach into others now */
    }
    list[count++] = r;
    return count;
}

bool KdcUiEnd(KdcUiPicture *out)
{
    memset(out, 0, sizeof(*out));
    if (!width) return false;
    Rect damage[DAMAGE_MAX], used = {0};
    int parts = 0;
    /* The lists are in painting order. What is equal at either end did not change. */
    int head = 0, a = now->count, b = before->count;
    if (now->unit == before->unit) {
        while (head < a && head < b && Same(&now->widgets[head], &before->widgets[head])) ++head;
        while (a > head && b > head && Same(&now->widgets[a - 1], &before->widgets[b - 1])) --a, --b;
    }
    if (a - head == b - head) {
        for (int i = head; i < a; ++i)
            if (!Same(&now->widgets[i], &before->widgets[i])) {
                parts = Damage(damage, parts, now->widgets[i].rect);
                parts = Damage(damage, parts, before->widgets[i].rect);
            }
    } else {
        for (int i = head; i < a; ++i) parts = Damage(damage, parts, now->widgets[i].rect);
        for (int i = head; i < b; ++i) parts = Damage(damage, parts, before->widgets[i].rect);
    }
    for (int i = 0; i < parts; ++i) {
        const Rect r = damage[i];
        for (int y = r.y0; y < r.y1; ++y)
            memset(pixels + (size_t)y * width + r.x0, 0, (size_t)(r.x1 - r.x0) * sizeof(*pixels));
        for (int j = 0; j < now->count; ++j) {
            const Widget *w = &now->widgets[j];
            const Rect cut = Cut(w->rect, r);
            if (Empty(cut)) continue;
            KdcCanvas canvas = {.pixels = pixels, .stride = width, .width = width, .height = height,
                                .aspect = 1, .clip_y0 = cut.y0, .clip_y1 = cut.y1,
                                .clip_x0 = (float)cut.x0, .clip_x1 = (float)cut.x1, .layer = true};
            w->paint(&canvas, w->box, now->unit, now->arena + w->at);
        }
        const int part[4] = {r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0};
        memcpy(out->changed[i], part, sizeof(part));
    }
    for (int i = 0; i < now->count; ++i) used = Join(used, now->widgets[i].rect);
    if (parts) ++revision;
    List *swap = now;
    now = before;
    before = swap;
    out->pixels = pixels;
    out->width = width;
    out->height = height;
    out->changed_count = parts;
    out->revision = revision;
    const int all[4] = {used.x0, used.y0, used.x1 - used.x0, used.y1 - used.y0};
    memcpy(out->used, all, sizeof(all));
    return before->count > 0;
}

int KdcUiBoxes(KdcUiBox *out, int max)
{
    int n = 0;
    for (; n < before->count && n < max; ++n) out[n] = before->widgets[n].box;
    return before->count;
}

/* ---- Common widgets ---------------------------------------------------------------------- */

typedef struct { float radius; uint32_t top, bottom, frame; } PanelContext;

static void PaintPanel(KdcCanvas *c, KdcUiBox b, float unit, const void *context)
{
    const PanelContext *p = context;
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, p->radius, p->top, p->bottom);
    if (p->frame >> 24) KdcCanvasFrame(c, b.x, b.y, b.w, b.h, p->radius, fmaxf(1, 1.5f * unit), p->frame);
}

void KdcUiPanel(const KdcUi *ui, KdcUiBox box, float radius, uint32_t top, uint32_t bottom,
                uint32_t frame)
{
    const PanelContext context = {radius, top, bottom, frame};
    KdcUiAdd(ui, box, PaintPanel, &context, sizeof(context));
}

float KdcUiLabel(KdcCanvas *c, KdcUiBox b, float size, int align, uint32_t color, const char *text)
{
    char cut[192];
    float wide = KdcCanvasTextWidth(text, size);
    if (wide > b.w && wide > 0) {
        size *= fmaxf(0.8f, b.w / wide);
        wide = KdcCanvasTextWidth(text, size);
        if (wide > b.w * 1.005f) {
            size_t length = strlen(text);
            if (length > sizeof(cut) - 4) length = sizeof(cut) - 4;
            memcpy(cut, text, length);
            do {
                while (length && cut[length - 1] == ' ') --length;
                memcpy(cut + length, "...", 4);
                wide = KdcCanvasTextWidth(cut, size);
            } while (wide > b.w && length--);
            text = cut;
        }
    }
    const float x = align == KDC_UI_RIGHT ? b.x + b.w - wide :
                    align == KDC_UI_CENTER ? b.x + (b.w - wide) * 0.5f : b.x;
    KdcCanvasText(c, x, b.y + (b.h - size) * 0.5f, size, text, color);
    return wide;
}

typedef struct { float size; int align; uint32_t color; char text[192]; } TextContext;

static void PaintText(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)unit;
    const TextContext *t = context;
    KdcUiLabel(c, box, t->size, t->align, t->color, t->text);
}

void KdcUiText(const KdcUi *ui, KdcUiBox box, float size, int align, uint32_t color,
               const char *text)
{
    TextContext context;
    memset(&context, 0, sizeof(context));
    context.size = size;
    context.align = align;
    context.color = color;
    strncpy(context.text, text, sizeof(context.text) - 1);
    KdcUiAdd(ui, box, PaintText, &context, offsetof(TextContext, text) + strlen(context.text) + 1);
}
