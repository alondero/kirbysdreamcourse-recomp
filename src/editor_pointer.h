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

/* The buttons of a mouse that plays. A press on the border of the picture is none, and stays none
 * until its release; one on the picture lasts until its release wherever the mouse goes. */
typedef struct KdcPointerPress { unsigned held, down; } KdcPointerPress;
/* `down` are the buttons that are down now or were since the last call. Gives those that count
 * and the place, which a drag may take out of the picture. False if the place does not count. */
bool KdcPointerFollow(KdcPointerPress *press, float x, float y, int frame_width, int frame_height,
                      const SnesDisplayViewport *viewport, unsigned down, float *frame_x, float *frame_y);
