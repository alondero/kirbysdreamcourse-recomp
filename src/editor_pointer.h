#pragma once

#include <stdbool.h>

#include "display_aspect.h"

/* Converts a window/drawable position into native composed-frame coordinates.
 * Returns false when the position lies in a letterbox/pillarbox border. */
bool KdcEditorPointerFromWindow(float x, float y, int window_width, int window_height,
                                int frame_width, int frame_height, int display_aspect,
                                bool ignore_aspect, float *frame_x, float *frame_y);

/* Maps a position through a host-provided presentation viewport, such as the
 * Android portrait game frame above the touch controls. */
bool KdcEditorPointerFromViewport(float x, float y, int frame_width, int frame_height,
                                  const SnesDisplayViewport *viewport,
                                  float *frame_x, float *frame_y);

typedef struct {
    float last_x, last_y;
    bool have_last, last_primary_down;
} KdcEditorPointerActivation;

/* Decides whether this frame's pointer should drive the editor. Movement,
 * primary hold and the release edge count; a stationary mouse does not. */
bool KdcEditorPointerOwnsFrame(KdcEditorPointerActivation *activation,
                               float x, float y, bool inside, bool primary_down);
