#ifndef KDC_WINDOW_UI_H
#define KDC_WINDOW_UI_H

#include "editor_canvas.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* What lies over the window, at the window's own resolution: the HUD, screens
 * such as the menu, and short messages. Each frame the parts are listed again as
 * widgets; only what differs from the last frame is painted. See docs/window-ui.md. */

typedef struct { float x, y, w, h; } KdcUiBox;

enum { KDC_UI_CONTEXT_MAX = 512 };

typedef struct {
    int width, height;     /* the picture, in pixels: the window's, or less on a very large one */
    float unit;            /* pixels per unit of design: 720 of them are the window's height */
    KdcUiBox safe;         /* pixels: clear of notches and screen corners */
    KdcUiBox picture;      /* pixels: where the game's frame is */
    double alpha;          /* between the last two simulated frames, 0 to 1 */
    uint32_t milliseconds; /* a running clock for animation */
} KdcUi;

/* Paints a widget. `context` is the copy that KdcUiAdd took. Nothing outside the box shows. */
typedef void KdcUiPaint(KdcCanvas *c, KdcUiBox box, float unit, const void *context);

/* Adds a widget over the earlier ones. It is painted again when its place or any byte of its
 * context differs, so clear a context's padding: start it with memset. `ui->unit` is what it
 * paints with, so a screen can draw itself larger through a copy of `ui`. */
void KdcUiAdd(const KdcUi *ui, KdcUiBox box, KdcUiPaint *paint, const void *context, size_t size);

/* ---- Common widgets ---- */
void KdcUiPanel(const KdcUi *ui, KdcUiBox box, float radius, uint32_t top, uint32_t bottom,
                uint32_t frame);
enum { KDC_UI_LEFT, KDC_UI_CENTER, KDC_UI_RIGHT };
/* One line; it shrinks, and then is cut short, to fit the box. */
void KdcUiText(const KdcUi *ui, KdcUiBox box, float size, int align, uint32_t color,
               const char *text);
/* Within a paint function. Returns the width it took. */
float KdcUiLabel(KdcCanvas *c, KdcUiBox box, float size, int align, uint32_t color,
                 const char *text);

/* ---- One frame, for the host ---- */
typedef struct {
    const uint32_t *pixels;
    int width, height;
    int used[4], changed[8][4]; /* x, y, width, height */
    int changed_count;
    uint64_t revision;
} KdcUiPicture;

/* `safe` and `picture` in window pixels. Then add widgets, then KdcUiEnd. False when there is
 * nothing to show. */
void KdcUiBegin(KdcUi *ui, int width, int height, KdcUiBox safe, KdcUiBox picture, double alpha,
                uint32_t milliseconds);
bool KdcUiEnd(KdcUiPicture *out);
/* For tests: the boxes of the last frame, in pixels. */
int KdcUiBoxes(KdcUiBox *out, int room);

/* ---- Colors shared by everything over the window ---- */
#define KDC_UI_INK      0xfffffaf2u
#define KDC_UI_INK_SOFT 0xffc9c3dau
#define KDC_UI_INK_DIM  0xff9089a8u
#define KDC_UI_GLASS    0xd01b1730u
#define KDC_UI_GLASS_2  0xd0120f22u
#define KDC_UI_EDGE     0x40ffffffu
#define KDC_UI_PINK     0xffff7fa8u
#define KDC_UI_YELLOW   0xffffce4au
#define KDC_UI_BLUE     0xff6ac4ffu
#define KDC_UI_GREEN    0xff7fdc8fu
#define KDC_UI_RED      0xffff6464u

#endif
