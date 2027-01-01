#include "window_screens.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { TOASTS = 4, TOAST_MS = 4200, TOAST_IN = 180, TOAST_OUT = 260, FADE_MS = 45,
       REPEAT_AFTER = 380, REPEAT_EVERY = 75 };

static const KdcScreen *current;
static uint32_t clock_now, changed_at;
static float seen_blur, seen_dim;
static struct { char text[120]; KdcToastIcon icon; uint32_t since; bool live, started; } toasts[TOASTS];

const KdcScreen *KdcScreenCurrent(void) { return current; }

void KdcScreenClose(void)
{
    const KdcScreen *closing = current;
    current = NULL;
    if (closing && closing->close) closing->close();
}

void KdcScreenOpen(const KdcScreen *screen)
{
    KdcScreenClose();
    current = screen;
    if (screen && screen->open) screen->open();
}

void KdcScreensReset(void)
{
    current = NULL;
    memset(toasts, 0, sizeof(toasts));
    seen_blur = seen_dim = 0;
}

void KdcScreensTick(const KdcUiInput *in)
{
    if (current && current->tick) current->tick(in);
}

uint32_t KdcUiPresses(uint32_t held, uint32_t was, uint32_t now, uint32_t *next)
{
    uint32_t pressed = held & ~was;
    if (pressed & KDC_UI_DIRECTIONS) *next = now + REPEAT_AFTER;
    else if (!(held & KDC_UI_DIRECTIONS)) *next = 0;
    else if (*next && (int32_t)(now - *next) >= 0) {
        pressed |= held & KDC_UI_DIRECTIONS;
        *next = now + REPEAT_EVERY;
    }
    return pressed;
}

bool KdcUiInside(KdcUiBox b, float x, float y)
{
    return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h;
}

void KdcToast(KdcToastIcon icon, const char *format, ...)
{
    int slot = 0;
    for (int i = 0; i < TOASTS; ++i) {
        if (!toasts[i].live) { slot = i; break; }
        if (toasts[i].started && (int32_t)(toasts[slot].since - toasts[i].since) > 0) slot = i;
    }
    memset(&toasts[slot], 0, sizeof(toasts[slot]));
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(toasts[slot].text, sizeof(toasts[slot].text), format, arguments);
    va_end(arguments);
    toasts[slot].icon = icon;
    toasts[slot].live = true;
}

typedef struct { float opacity; int icon; char text[120]; } ToastContext;

static uint32_t Fade(uint32_t color, float opacity)
{
    return (color & 0xffffff) | (uint32_t)((float)(color >> 24) * opacity + 0.5f) << 24;
}

static void PaintToast(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    static const uint32_t tints[] = {KDC_UI_BLUE, KDC_UI_GREEN, KDC_UI_YELLOW, KDC_UI_PINK};
    const ToastContext *t = context;
    const float r = 14 * u, cx = b.x + 26 * u, cy = b.y + b.h * 0.5f;
    const uint32_t tint = Fade(tints[t->icon & 3], t->opacity), dark = Fade(0xff1b1730, t->opacity);
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, r, Fade(0xf0272140, t->opacity), Fade(0xf01b1730, t->opacity));
    KdcCanvasFrame(c, b.x, b.y, b.w, b.h, r, fmaxf(1, 1.5f * u), Fade(KDC_UI_EDGE, t->opacity));
    KdcCanvasRect(c, cx - 12 * u, cy - 12 * u, 24 * u, 24 * u, 12 * u, tint, tint);
    switch (t->icon) {
    case KDC_TOAST_GOOD:
        KdcCanvasLine(c, cx - 5 * u, cy, cx - 1 * u, cy + 5 * u, 3 * u, dark);
        KdcCanvasLine(c, cx - 1 * u, cy + 5 * u, cx + 6 * u, cy - 4 * u, 3 * u, dark);
        break;
    case KDC_TOAST_WARNING: KdcCanvasTextCentered(c, cx, cy - 9 * u, 18 * u, "!", dark); break;
    case KDC_TOAST_MEDAL: KdcCanvasTextCentered(c, cx, cy - 8 * u, 17 * u, "*", dark); break;
    default: KdcCanvasTextCentered(c, cx, cy - 9 * u, 18 * u, "i", dark); break;
    }
    KdcUiLabel(c, (KdcUiBox){b.x + 48 * u, b.y, b.w - 62 * u, b.h}, 18 * u, KDC_UI_LEFT,
               Fade(KDC_UI_INK, t->opacity), t->text);
}

static void DrawToasts(const KdcUi *ui)
{
    const float u = ui->unit;
    float y = ui->safe.y + 18 * u;
    for (int i = 0; i < TOASTS; ++i) {
        if (!toasts[i].live) continue;
        if (!toasts[i].started) {
            toasts[i].started = true;
            toasts[i].since = ui->milliseconds;
        }
        const uint32_t age = ui->milliseconds - toasts[i].since;
        if (age >= TOAST_MS) {
            toasts[i].live = false;
            continue;
        }
        ToastContext context;
        memset(&context, 0, sizeof(context));
        float show = fminf(1, (float)age / TOAST_IN);
        if (age > TOAST_MS - TOAST_OUT) show = (float)(TOAST_MS - age) / TOAST_OUT;
        context.opacity = show;
        context.icon = toasts[i].icon;
        memcpy(context.text, toasts[i].text, sizeof(context.text));
        const float w = fminf(KdcCanvasTextWidth(context.text, 18 * u) + 66 * u, ui->safe.w - 24 * u);
        const float rise = (1 - show) * (1 - show) * 14 * u;
        KdcUiAdd(ui, (KdcUiBox){roundf(ui->safe.x + (ui->safe.w - w) * 0.5f), roundf(y - rise), w, 44 * u},
                 PaintToast, &context, sizeof(context));
        y += 52 * u;
    }
}

void KdcScreensDraw(const KdcUi *ui, float *blur, float *dim)
{
    clock_now = ui->milliseconds;
    float want_blur = current ? 1 : 0, want_dim = current ? 0.35f : 0;
    if (current && current->backdrop) current->backdrop(&want_blur, &want_dim);
    /* Ease towards what is wanted, whatever the display's rate. */
    const float t = 1 - expf(-(float)(clock_now - changed_at) / FADE_MS);
    changed_at = clock_now;
    seen_blur += (want_blur - seen_blur) * t;
    seen_dim += (want_dim - seen_dim) * t;
    if (fabsf(seen_blur - want_blur) < 0.02f) seen_blur = want_blur;
    if (fabsf(seen_dim - want_dim) < 0.01f) seen_dim = want_dim;
    *blur = seen_blur;
    *dim = seen_dim;
    if (current && current->draw) current->draw(ui);
    DrawToasts(ui);
}

/* ---- Hints ------------------------------------------------------------------------------ */

typedef struct { int family, glyph; float size; char word[24]; } HintContext;

static void PaintHint(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const HintContext *h = context;
    const float w = KdcGlyphDraw(c, b.x, b.y + (b.h - h->size) * 0.5f, h->size, (KdcPadFamily)h->family,
                                 (KdcGlyph)h->glyph);
    KdcUiLabel(c, (KdcUiBox){b.x + w + 7 * u, b.y, b.w - w - 7 * u, b.h}, h->size * 0.72f, KDC_UI_LEFT,
               KDC_UI_INK_SOFT, h->word);
}

void KdcUiHints(const KdcUi *ui, KdcUiBox box, float size, const KdcHint *hints)
{
    const float u = ui->unit;
    const KdcPadFamily family = KdcGlyphFamily();
    int count = 0;
    while (hints[count].word) ++count;
    float x = box.x + box.w;
    for (int i = count - 1; i >= 0; --i) {
        HintContext context;
        memset(&context, 0, sizeof(context));
        context.family = family;
        context.glyph = hints[i].glyph;
        context.size = size;
        strncpy(context.word, hints[i].word, sizeof(context.word) - 1);
        const float w = KdcGlyphDraw(NULL, 0, 0, size, family, hints[i].glyph) + 9 * u +
                        KdcCanvasTextWidth(context.word, size * 0.72f);
        x -= w;
        if (x < box.x) return;
        KdcUiAdd(ui, (KdcUiBox){x, box.y, w, box.h}, PaintHint, &context, sizeof(context));
        x -= 20 * u;
    }
}

void KdcUiHintBar(const KdcUi *ui, float middle, float bottom, const KdcHint *hints)
{
    const float u = ui->unit, room = ui->safe.w - 60 * u;
    float size = 24 * u, w = 0;
    for (int pass = 0; pass < 2; ++pass) {      /* smaller letters when the window is narrow */
        w = 0;
        for (int i = 0; hints[i].word; ++i)
            w += KdcGlyphDraw(NULL, 0, 0, size, KdcGlyphFamily(), hints[i].glyph) + 9 * u +
                 KdcCanvasTextWidth(hints[i].word, size * 0.72f) + (i ? 20 * u : 0);
        if (w <= room) break;
        size *= room / w * 0.94f;
    }
    if (w <= 0) return;
    const float least = ui->safe.x + 22 * u, most = ui->safe.x + ui->safe.w - w - 22 * u;
    const KdcUiBox b = {fmaxf(least, fminf(most, middle - w / 2)), bottom - 38 * u, w + 1, 38 * u};
    KdcUiPanel(ui, (KdcUiBox){b.x - 16 * u, b.y, b.w + 32 * u, b.h}, 19 * u, (KDC_UI_GLASS & 0xffffffu) | 0xe8000000u,
               (KDC_UI_GLASS_2 & 0xffffffu) | 0xe8000000u, KDC_UI_EDGE);
    KdcUiHints(ui, b, size, hints);
}
