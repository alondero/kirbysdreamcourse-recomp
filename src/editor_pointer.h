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
