#ifndef KDC_WINDOW_SCREENS_H
#define KDC_WINDOW_SCREENS_H

#include "input_glyphs.h"
#include "window_ui.h"

#include <stdbool.h>
#include <stdint.h>

/* Screens of our own over the frozen game, in the same window, and the short messages that
 * can appear at any time. No guest code runs while a screen is open. */

/* What a player asks for, whatever they hold in their hands. */
enum {
    KDC_UI_UP = 1u << 0, KDC_UI_DOWN = 1u << 1, KDC_UI_GO_LEFT = 1u << 2, KDC_UI_GO_RIGHT = 1u << 3,
    KDC_UI_CONFIRM = 1u << 4, KDC_UI_BACK = 1u << 5,
    KDC_UI_PREVIOUS = 1u << 6, KDC_UI_NEXT = 1u << 7, /* tabs */
    KDC_UI_EXTRA = 1u << 8, KDC_UI_OTHER = 1u << 9,   /* X and Y */
    KDC_UI_MENU = 1u << 10,                           /* Start, or the key that opened the menu */
    KDC_UI_DIRECTIONS = 15
};

typedef struct {
    uint32_t held[2];      /* by seat */
    uint32_t pressed[2];   /* since the last tick; directions repeat while they are held */
    uint32_t any;          /* pressed by either */
    bool pointer;          /* a mouse or a finger was used last, at */
    float x, y;            /* pixels of KdcUi */
    bool moved, down, click, touch; /* `down` while a button or a finger is, `click` at its start */
    bool drag_right;       /* the right button or two fingers */
    float drag_x, drag_y;  /* pixels since the last tick, while either is down */
    float wheel;           /* notches, away from the player positive */
    float left_x, left_y, right_x, right_y; /* sticks, -1 to 1 */
    float lower, raise;    /* triggers, 0 to 1 */
    uint32_t milliseconds; /* the clock */
    float seconds;         /* since the last tick, at most a tenth */
} KdcUiInput;

typedef struct KdcScreen {
    void (*open)(void);
    void (*tick)(const KdcUiInput *in);
    void (*draw)(const KdcUi *ui);
    void (*close)(void);
    /* How the game behind it looks. NULL: blurred and dimmed. */
    void (*backdrop)(float *blur, float *dim);
} KdcScreen;

/* One at a time: a screen that opens another takes its place. */
void KdcScreenOpen(const KdcScreen *screen);
void KdcScreenClose(void);
const KdcScreen *KdcScreenCurrent(void);

/* A line of text for a few seconds. `icon` is a KdcToastIcon. */
typedef enum { KDC_TOAST_INFO, KDC_TOAST_GOOD, KDC_TOAST_WARNING, KDC_TOAST_MEDAL } KdcToastIcon;
void KdcToast(KdcToastIcon icon, const char *format, ...)
#ifdef __GNUC__
    __attribute__((format(printf, 2, 3)))
#endif
    ;

/* ---- For the host side (window_host.c) and tests ---- */
void KdcScreensTick(const KdcUiInput *in);
void KdcScreensDraw(const KdcUi *ui, float *blur, float *dim);
void KdcScreensReset(void);

/* Buttons that a player holds become presses, with repeats. */
uint32_t KdcUiPresses(uint32_t held, uint32_t was, uint32_t now, uint32_t *next_repeat);

/* A row of what the buttons do, right-aligned in the box. Pairs of a glyph and a word; ends
 * with a NULL word. */
typedef struct { KdcGlyph glyph; const char *word; } KdcHint;
void KdcUiHints(const KdcUi *ui, KdcUiBox box, float size, const KdcHint *hints);
/* On a bar of their own, around `middle` and with its foot at `bottom`. */
void KdcUiHintBar(const KdcUi *ui, float middle, float bottom, const KdcHint *hints);
bool KdcUiInside(KdcUiBox box, float x, float y);

#endif
