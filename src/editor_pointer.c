#include "editor_pointer.h"

#include <math.h>

#include "display_aspect.h"

bool KdcEditorPointerFromViewport(float x, float y, int frame_width, int frame_height,
                                  const SnesDisplayViewport *viewport,
                                  float *frame_x, float *frame_y) {
    if (!frame_x || !frame_y || !viewport || !isfinite(x) || !isfinite(y) ||
        frame_width <= 0 || frame_height <= 0 ||
        viewport->width <= 0 || viewport->height <= 0)
        return false;
    if (x < viewport->x || y < viewport->y ||
        x >= viewport->x + viewport->width || y >= viewport->y + viewport->height)
        return false;
    *frame_x = (x - viewport->x) * frame_width / viewport->width;
    *frame_y = (y - viewport->y) * frame_height / viewport->height;
    return true;
}

bool KdcEditorPointerFromWindow(float x, float y, int window_width, int window_height,
                                int frame_width, int frame_height, int display_aspect,
                                bool ignore_aspect, float *frame_x, float *frame_y) {
    if (!frame_x || !frame_y || !isfinite(x) || !isfinite(y) ||
        window_width <= 0 || window_height <= 0 || frame_width <= 0 || frame_height <= 0)
        return false;
    SnesDisplayViewport viewport;
    SnesDisplayAspect_ComputeViewport(frame_width, frame_height, window_width, window_height,
                                      SnesDisplayAspect_Clamp(display_aspect), ignore_aspect,
                                      false, &viewport);
    return KdcEditorPointerFromViewport(x, y, frame_width, frame_height,
                                        &viewport, frame_x, frame_y);
}

bool KdcEditorPointerOwnsFrame(KdcEditorPointerActivation *activation,
                               float x, float y, bool inside, bool primary_down)
{
    if (!activation) return false;
    bool moved = activation->have_last &&
        (x != activation->last_x || y != activation->last_y);
    bool primary_release = activation->last_primary_down && !primary_down;
    activation->last_x = x;
    activation->last_y = y;
    activation->have_last = true;
    activation->last_primary_down = primary_down;
    return inside && (moved || primary_down || primary_release);
}
