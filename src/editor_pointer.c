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

bool KdcPointerFollow(KdcPointerPress *press, float x, float y, int frame_width, int frame_height,
                      const SnesDisplayViewport *viewport, unsigned down, float *frame_x, float *frame_y) {
    const bool inside = KdcEditorPointerFromViewport(x, y, frame_width, frame_height, viewport, frame_x, frame_y);
    if (inside) press->held |= down & ~press->down;
    press->held &= down;
    press->down = down;
    if (inside) return true;
    if (!press->held || !isfinite(x) || !isfinite(y) || viewport->width <= 0 || viewport->height <= 0) return false;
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
