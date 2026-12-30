#pragma once

#include <stdbool.h>

/* Samples the desktop/Android mouse or synthetic touch mouse into the editor
 * input seam. Called once before each live guest frame. */
void KdcEditorPointerSample(void);

/* The mouse during play: a second reader of the same events. While it is wanted, clicks and
 * the wheel are the game's and not the host's. */
typedef struct KdcPlayPointer {
    bool present;                  /* over the picture, or dragging */
    float x, y;                    /* pixels of the picture */
    unsigned buttons;              /* KDC_EDITOR_MOUSE_*: down, or since the last sample */
    int wheel;                     /* notches since then */
} KdcPlayPointer;
bool KdcPlayPointerSample(bool wanted, KdcPlayPointer *pointer);
