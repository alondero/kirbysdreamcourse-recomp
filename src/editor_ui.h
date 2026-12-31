#ifndef KDC_EDITOR_UI_H
#define KDC_EDITOR_UI_H

#include "editor_canvas.h"
#include "practice.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The hole editor's interface: one screen, drawn over the board, that works
 * the same way with touch, a mouse and a controller. Nothing here blocks the
 * board; panels only take the input that lands on them. */
typedef enum { KDC_EDITOR_UI_STAY, KDC_EDITOR_UI_PLAY, KDC_EDITOR_UI_EXIT } KdcEditorUiAction;

/* Services of the window system. Any may be missing. */
typedef struct {
    void (*text_input)(bool on);         /* start or stop typed text */
    bool (*open_file)(void);             /* ask for a file; KdcEditorUiFile follows */
    bool (*hand_over)(const char *path); /* offer a finished file to the player */
    const char *hand_over_label;
    /* Text for and from other programs. `paste_text` fills `text` and returns its length. */
    bool (*copy_text)(const char *text);
    size_t (*paste_text)(char *text, size_t size);
} KdcEditorHost;
void KdcEditorUiSetHost(const KdcEditorHost *host);

void KdcEditorUiOpen(void);
/* What the controller does now, for the hints under the board. */
typedef enum { KDC_EDITOR_HELP_NONE, KDC_EDITOR_HELP_TYPING, KDC_EDITOR_HELP_DRAWER, KDC_EDITOR_HELP_CONTROLS,
               KDC_EDITOR_HELP_BOARD } KdcEditorHelp;
KdcEditorHelp KdcEditorUiHelp(void);
/* Where they go: the middle of their foot, as parts of the screen from 0 to 1. */
void KdcEditorUiHelpAt(float *x, float *y);
void KdcEditorUiNotice(const char *text);
/* A dropped or chosen file. */
void KdcEditorUiFile(const uint8_t *bytes, size_t size, const char *name);

/* One guest frame of input. `held` and `pressed` are SNES pad bits. */
KdcEditorUiAction KdcEditorUiFrame(const KdcEditorInput *input, uint32_t held, uint32_t pressed,
                                   const uint8_t *rom, size_t rom_size);
/* Draws the whole screen. `height` is KDC_EDITOR_UI_HEIGHT rows. */
enum { KDC_EDITOR_UI_SCALE = 4, KDC_EDITOR_UI_HEIGHT = 224 * KDC_EDITOR_UI_SCALE };
void KdcEditorUiDraw(uint32_t *dst, int stride, int width, int height,
                     const uint8_t *rom, size_t rom_size);

/* For tests: the centre of a named control in composed-frame coordinates. */
bool KdcEditorUiFind(const char *control, float *x, float *y);

#endif
