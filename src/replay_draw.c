/* Replay overlay rendering. Colours and layout follow the practice panel's
 * purple/gold/pink styling so the browser reads as the same family of UI.
 * Everything here is draw-only: no WRAM, no inputs, no state mutation. */
#include "replay_draw.h"

#include "course_geometry.h"
#include "course_orbit.h"
#include "course_view.h"
#include "replay.h"
#include "replay_format.h"

#include "snes/cart.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "snes_overlay_draw.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

extern Snes *g_snes;
extern uint8_t g_ram[0x20000];

/* Draw-side accessors published by replay.c. */
size_t KdcReplayBrowserCount(void);
int KdcReplayBrowserSelected(void);
int KdcReplayBrowserScroll(void);
bool KdcReplayBrowserImporting(void);
bool KdcReplayBrowserConfirming(int *action);
const char *KdcReplayBrowserStatus(void);
bool KdcReplayEntryInfo(size_t index, KdcReplayHeader *out, char *filename, size_t cap,
                        bool *valid, bool *compatible, bool *proof, bool *best, char *error,
                        size_t err_cap);
int KdcReplayPlaybackState(void);
uint32_t KdcReplayPlaybackFrame(void);
uint32_t KdcReplayPlaybackFrameCount(void);
int KdcReplayPlaybackSpeedIndex(void);
const char *KdcReplayPlaybackMessage(void);
const KdcReplayData *KdcReplayGhostData(void);
unsigned KdcReplayGhostElapsed(void);

enum {
    PLAYBACK_ACTIVE = 2,
    PLAYBACK_PAUSED = 3,
    PLAYBACK_FINISHED = 4,
    PLAYBACK_MISMATCH = 5,
};

#define COL_PANEL   0xFF1828C8u
#define COL_BORDER  0xFFFFD24Du
#define COL_TEXT    0xFFF8F0FFu
#define COL_DIM     0xFFB0A0C8u
#define COL_GOLD    0xFFFFD24Du
#define COL_PINK    0xFFFF70C0u
#define COL_RED     0xFFFF4040u
#define COL_GREEN   0xFF6BE06Bu
#define COL_BAR     0xFF14122Au
#define COL_GHOST   0x9080E0FFu

static unsigned Div255(unsigned v)
{
    v += 128u;
    return (v + (v >> 8)) >> 8;
}

static uint32_t Blend(uint32_t background, uint32_t ink)
{
    const unsigned a = ink >> 24;
    if (a == 255u) return ink;
    if (!a) return background;
    const unsigned under = background >> 24;
    if (under != 255u) {                   /* a layer that is laid over the picture later */
        const unsigned left = Div255(under * (255u - a)), sum = a + left;
        uint32_t out = sum << 24;
        for (unsigned shift = 0; shift < 24; shift += 8)
            out |= (((ink >> shift & 255u) * a + (background >> shift & 255u) * left) / sum) << shift;
        return out;
    }
    const unsigned inv = 255u - a;
    const unsigned r = Div255(((ink >> 16) & 255u) * a + ((background >> 16) & 255u) * inv);
    const unsigned g = Div255(((ink >> 8) & 255u) * a + ((background >> 8) & 255u) * inv);
    const unsigned b = Div255((ink & 255u) * a + (background & 255u) * inv);
    return 0xff000000u | r << 16 | g << 8 | b;
}

typedef struct {
    uint32_t *pixels;
    int stride, height, left, scale, width;
} Canvas;

static bool CanvasInit(Canvas *c, uint8_t *dst, size_t pitch, int width, int height,
                       unsigned scale)
{
    if (!dst || width <= 0 || height <= 0) return false;
    c->pixels = (uint32_t *)dst;
    c->stride = (int)(pitch / 4u);
    c->height = height * (int)scale;
    c->width = width;
    c->scale = scale ? (int)scale : 1;
    /* The native field is centered inside a possibly wider presentation. */
    c->left = 0;
    if (scale == 1 && width > 256) c->left = (width - 256) / 2;
    if (scale > 1) c->left = (width - 256) / 2;
    if (c->left < 0) c->left = 0;
    return true;
}

static void Fill(Canvas *c, int x, int y, int w, int h, uint32_t color)
{
    int s = c->scale;
    snes_ovl_fill_rect(c->pixels, c->stride, c->height, (c->left + x) * s, y * s, w * s, h * s,
                       color);
}

static void Stroke(Canvas *c, int x, int y, int w, int h, uint32_t color)
{
    int s = c->scale;
    snes_ovl_stroke_rect(c->pixels, c->stride, c->height, (c->left + x) * s, y * s, w * s, h * s,
                         color);
}

static void Text(Canvas *c, int x, int y, const char *text, uint32_t color, int text_scale)
{
    int s = c->scale;
    snes_ovl_draw_text(c->pixels, c->stride, c->height, (c->left + x) * s, y * s, text, color,
                       s * text_scale);
}

static void BlendPixel(Canvas *c, int x, int y, uint32_t ink)
{
    if (y < 0 || y >= c->height) return;
    if (x < 0 || x >= c->stride) return;
    uint32_t *row = c->pixels + (size_t)y * (size_t)c->stride;
    row[x] = Blend(row[x], ink);
}

static void BlendDisc(Canvas *c, int cx, int cy, int r, uint32_t ink)
{
    for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy > r * r) continue;
            BlendPixel(c, cx + dx, cy + dy, ink);
        }
}

static void BlendLine(Canvas *c, double x0, double y0, double x1, double y1, uint32_t ink)
{
    double dx = x1 - x0, dy = y1 - y0;
    double steps = fabs(dx) > fabs(dy) ? fabs(dx) : fabs(dy);
    if (steps < 1) steps = 1;
    uint32_t half = (ink & 0x00ffffffu) | (((ink >> 24) / 2u) << 24);
    for (int i = 0; i <= (int)steps; ++i) {
        double t = i / steps;
        int x = (int)(x0 + dx * t + 0.5), y = (int)(y0 + dy * t + 0.5);
        BlendPixel(c, x, y, ink);
        BlendPixel(c, x, y + 1, half);
    }
}

/* ------------------------------------------------------------- ghost -- */

static bool ProjectGhostPoint(double u, double v, double z, int width, int height,
                              double alpha, double *sx, double *sy)
{
    if (KdcOrbitComposing())
        return KdcOrbitProjectPoint(u, v, z, width, height, alpha, sx, sy);
    /* Native fallback: the original isometric projection minus live scroll. */
    if (!g_snes || !g_snes->cart || !g_snes->ppu) return false;
    KdcCourseGeometry geometry;
    if (!KdcCourseGeometryInit(&geometry, g_ram, 0x20000, g_snes->cart->rom,
                               g_snes->cart->romImageSize))
        return false;
    double px, py;
    KdcCourseGeometryProject(&geometry, u, v, z, &px, &py);
    double cx = KdcCourseScroll(g_snes->ppu->hScroll[0], KdcReadWord(g_ram, 0x86)) + 128;
    double cy = KdcCourseScroll(g_snes->ppu->vScroll[0], KdcReadWord(g_ram, 0x88)) + 113;
    *sx = px - cx + width / 2.0;
    *sy = py - cy + 113;
    return true;
}

static void DrawGhost(Canvas *c, int width, int height, double alpha)
{
    if (!KdcReplayGhostVisible()) return;
    const KdcReplayData *data = KdcReplayGhostData();
    if (!data || !data->ghost_samples || !data->header.ghost_sample_count) return;
    if (!g_snes || !g_snes->ppu || !KdcIsCourse(g_snes->ppu)) return;
    unsigned count = data->header.ghost_sample_count;
    unsigned elapsed = KdcReplayGhostElapsed();
    double s = c->scale;

    /* Full recorded shot lines stay visible for the whole hole. */
    for (unsigned i = 0; i + 1 < count; ++i) {
        const KdcReplayGhostSample *a = &data->ghost_samples[i];
        const KdcReplayGhostSample *b = &data->ghost_samples[i + 1];
        if (a->shot != b->shot || a->player != b->player) continue;
        if (!a->in_flight && !b->in_flight) continue;
        double ax, ay, bx, by;
        if (!ProjectGhostPoint(a->u_q8 / 256.0, a->v_q8 / 256.0, a->z_q8 / 256.0,
                               width, height, alpha, &ax, &ay) ||
            !ProjectGhostPoint(b->u_q8 / 256.0, b->v_q8 / 256.0, b->z_q8 / 256.0,
                               width, height, alpha, &bx, &by))
            continue;
        BlendLine(c, (int)(ax * s), (int)(ay * s),
                  (int)(bx * s), (int)(by * s), COL_GHOST);
    }

    /* The orb walks the recorded timeline as practice time passes. */
    const KdcReplayGhostSample *at = NULL, *next = NULL;
    for (unsigned i = 0; i < count; ++i) {
        if (data->ghost_samples[i].frame <= elapsed) at = &data->ghost_samples[i];
        if (data->ghost_samples[i].frame > elapsed) {
            next = &data->ghost_samples[i];
            break;
        }
    }
    if (at) {
        double u = at->u_q8 / 256.0, v = at->v_q8 / 256.0, z = at->z_q8 / 256.0;
        if (next && next->frame > at->frame) {
            double t = (double)(elapsed - at->frame) / (double)(next->frame - at->frame);
            u += (next->u_q8 / 256.0 - u) * t;
            v += (next->v_q8 / 256.0 - v) * t;
            z += (next->z_q8 / 256.0 - z) * t;
        }
        double sx, sy;
        if (ProjectGhostPoint(u, v, z, width, height, alpha, &sx, &sy))
            BlendDisc(c, (int)(sx * s + 0.5), (int)(sy * s + 0.5),
                      4 * c->scale, COL_GHOST);
    }

    /* The badge says plainly what this is: a recording, never live physics.
     * It sits below the top-center PRACTICE badge so the two never overlap. */
    Fill(c, 4, 19, 126, 11, COL_BAR);
    Text(c, 7, 21, "GHOST(RECORDED)", COL_PINK, 1);
}

void KdcReplayDrawGhost(uint8_t *dst, size_t pitch, int width, int height, double alpha)
{
    Canvas c;
    if (!CanvasInit(&c, dst, pitch, width, height, 1)) return;
    DrawGhost(&c, width, height, alpha);
}

void KdcReplayDrawGhostHd(uint8_t *dst, size_t pitch, int width, int height, double alpha,
                          unsigned scale)
{
    Canvas c;
    if (!CanvasInit(&c, dst, pitch, width, height, scale)) return;
    DrawGhost(&c, width, height, alpha);
}

/* ------------------------------------------------------------ browser -- */

static void FormatStrokes(const KdcReplayHeader *h, char *out, size_t cap)
{
    if (!(h->flags & KDC_REPLAY_FLAG_COMPLETED)) {
        snprintf(out, cap, "DNF");
    } else if (h->flags & KDC_REPLAY_FLAG_TWO_PLAYER) {
        snprintf(out, cap, "%u-%u", h->strokes[0], h->strokes[1]);
    } else {
        snprintf(out, cap, "%u ST", h->strokes[0]);
    }
}

static void FormatDate(uint64_t utc, char *out, size_t cap)
{
    time_t when = (time_t)utc;
    struct tm stamp;
#ifdef _WIN32
    if (gmtime_s(&stamp, &when) != 0) {
#else
    if (!gmtime_r(&when, &stamp)) {
#endif
        snprintf(out, cap, "--");
        return;
    }
    snprintf(out, cap, "%02d-%02d-%02d", stamp.tm_year % 100, stamp.tm_mon + 1, stamp.tm_mday);
}

static void DrawBrowser(Canvas *c)
{
    Fill(c, 8, 8, 240, 208, COL_PANEL);
    Stroke(c, 8, 8, 240, 208, COL_BORDER);
    bool importing = KdcReplayBrowserImporting();
    Text(c, 14, 13, importing ? "IMPORT REPLAY" : "REPLAYS", COL_GOLD, 1);
    Text(c, importing ? 132 : 148, 13, importing ? "REPLAY-IMPORT/" : "CTRL+SHIFT+B", COL_DIM, 1);

    size_t count = KdcReplayBrowserCount();
    int selected = KdcReplayBrowserSelected();
    int scroll = KdcReplayBrowserScroll();
    if (!count) {
        Text(c, 14, 40, importing ? "NO FILES IN REPLAY-IMPORT/" : "NO REPLAYS YET",
             COL_DIM, 1);
        Text(c, 14, 54, importing ? "COPY .KDCREPLAY FILES THERE"
                                  : "RECORD A HOLE WITH CTRL+SHIFT+R", COL_DIM, 1);
    }
    for (int row = 0; row < 11; ++row) {
        size_t index = (size_t)(scroll + row);
        if (index >= count) break;
        int y = 26 + row * 12;
        KdcReplayHeader h;
        char filename[280] = {0}, error[96] = {0};
        bool valid = false, compatible = false, proof = false, best = false;
        KdcReplayEntryInfo(index, &h, filename, sizeof(filename), &valid, &compatible,
                           &proof, &best, error, sizeof(error));
        if ((int)index == selected)
            Fill(c, 12, y - 1, 232, 11, 0xFF8C2D72u);
        char line[64];
        char strokes[16], date[16];
        if (valid) {
            FormatStrokes(&h, strokes, sizeof(strokes));
            FormatDate(h.created_utc, date, sizeof(date));
            snprintf(line, sizeof(line), "%s%s C%uH%u %-5s %s",
                     KdcReplayModeShortName(h.mode), best ? "*" : " ",
                     h.course, h.hole, strokes, date);
        } else {
            snprintf(line, sizeof(line), "%.30s", filename);
        }
        uint32_t color = !valid ? COL_RED : !compatible ? COL_DIM : COL_TEXT;
        if ((int)index == selected) color = valid && compatible ? COL_GOLD : color;
        Text(c, 14, y, line, color, 1);
        if (proof) Text(c, 206, y, "PROOF", COL_PINK, 1);
        else if (valid && !compatible) Text(c, 224, y, "!", COL_RED, 1);
    }

    int footer = 176;
    if ((size_t)selected < count) {
        KdcReplayHeader h;
        bool valid = false, compatible = false, proof = false, best = false;
        char error[96] = {0};
        KdcReplayEntryInfo((size_t)selected, &h, NULL, 0, &valid, &compatible,
                           &proof, &best, error, sizeof(error));
        if (valid && !compatible && error[0]) {
            char line[32];
            snprintf(line, sizeof(line), "%.28s", error);
            Text(c, 14, 164, line, COL_RED, 1);
        }
    }
    if (importing)
        Text(c, 14, footer, "A:IMPORT  B:BACK", COL_DIM, 1);
    else {
        Text(c, 14, footer, "A:PLAY  X:EXP  Y:PROOF", COL_DIM, 1);
        Text(c, 14, footer + 11, "L:IMPORT  B:CLOSE", COL_DIM, 1);
    }
    const char *status = KdcReplayBrowserStatus();
    if (status && status[0]) {
        char line[32];
        snprintf(line, sizeof(line), "%.28s", status);
        Text(c, 14, 199, line, COL_GREEN, 1);
    }

    int action = 0;
    if (KdcReplayBrowserConfirming(&action)) {
        Fill(c, 24, 88, 208, 48, 0xF0100808u);
        Stroke(c, 24, 88, 208, 48, COL_RED);
        Text(c, 32, 96, "FILE EXISTS - OVERWRITE?", COL_RED, 1);
        Text(c, 32, 116, "A:YES   B:NO", COL_TEXT, 1);
    }
}

/* --------------------------------------------------------- playback bar -- */

static const char *SpeedLabel(int speed)
{
    switch (speed) {
    case 0: return ".25X";
    case 1: return ".5X";
    case 3: return "2X";
    case 4: return "3X";
    default: return "1X";
    }
}

static void DrawPlaybackBar(Canvas *c)
{
    int state = KdcReplayPlaybackState();
    uint32_t frame = KdcReplayPlaybackFrame();
    uint32_t total = KdcReplayPlaybackFrameCount();
    int y0 = 224 - 24;
    Fill(c, 0, y0, 256, 24, COL_BAR);
    Stroke(c, 0, y0, 256, 24, 0xFF5A5090u);
    const char *label = state == PLAYBACK_PAUSED ? "PAUS" :
                        state == PLAYBACK_FINISHED ? "OK" :
                        state == PLAYBACK_MISMATCH ? "ERR" : "PLAY";
    uint32_t color = state == PLAYBACK_MISMATCH ? COL_RED :
                     state == PLAYBACK_FINISHED ? COL_GREEN : COL_TEXT;
    Text(c, 4, y0 + 4, label, color, 1);
    if (state == PLAYBACK_FINISHED)
        Text(c, 40, y0 + 4, "VERIFIED", COL_GREEN, 1);
    else if (state != PLAYBACK_MISMATCH)
        Text(c, 40, y0 + 4, SpeedLabel(KdcReplayPlaybackSpeedIndex()), COL_DIM, 1);
    char progress[24];
    snprintf(progress, sizeof(progress), "%05u/%05u", frame, total);
    Text(c, 76, y0 + 4, progress, COL_TEXT, 1);
    /* Progress bar. */
    int bar_x = 6, bar_w = 244, bar_y = y0 + 15;
    Fill(c, bar_x, bar_y, bar_w, 4, 0xFF202040u);
    if (total) {
        int fill = (int)((uint64_t)frame * (uint64_t)bar_w / total);
        if (fill > bar_w) fill = bar_w;
        Fill(c, bar_x, bar_y, fill, 4, state == PLAYBACK_MISMATCH ? COL_RED : COL_GOLD);
    }
    if (state == PLAYBACK_MISMATCH) {
        const char *message = KdcReplayPlaybackMessage();
        Fill(c, 0, y0 - 14, 256, 13, 0xF0400808u);
        char line[40];
        snprintf(line, sizeof(line), "%.31s", message && message[0] ? message : "MISMATCH");
        Text(c, 4, y0 - 11, line, COL_RED, 1);
    } else {
        Text(c, 170, y0 + 4, "A:II X+1 B", COL_DIM, 1);
    }
}

/* --------------------------------------------------------------- overlay -- */

static void DrawOverlay(Canvas *c, int width, int height)
{
    (void)width;
    (void)height;
    if (KdcReplayIsRecording()) {
        Fill(c, 256 - 56, 4, 52, 11, COL_BAR);
        Fill(c, 256 - 52, 7, 4, 4, COL_RED);
        Text(c, 256 - 44, 5, "REC", COL_RED, 1);
    }
    int state = KdcReplayPlaybackState();
    if (state == PLAYBACK_ACTIVE || state == PLAYBACK_PAUSED ||
        state == PLAYBACK_FINISHED || state == PLAYBACK_MISMATCH)
        DrawPlaybackBar(c);
    if (KdcReplayBrowserOpen())
        DrawBrowser(c);
}

void KdcReplayDrawOverlay(uint8_t *dst, size_t pitch, int width, int height)
{
    Canvas c;
    if (!CanvasInit(&c, dst, pitch, width, height, 1)) return;
    DrawOverlay(&c, width, height);
}

void KdcReplayDrawOverlayHd(uint8_t *dst, size_t pitch, int width, int height, unsigned scale)
{
    Canvas c;
    if (!CanvasInit(&c, dst, pitch, width, height, scale)) return;
    DrawOverlay(&c, width, height);
}
