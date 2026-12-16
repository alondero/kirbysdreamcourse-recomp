#include "portrait_layout.h"

bool KdcPortraitLayoutCompute(int frame_width, int frame_height,
                              int drawable_width, int drawable_height,
                              int safe_x, int safe_y, int safe_width, int safe_height,
                              int display_aspect, bool ignore_aspect,
                              KdcPortraitLayout *out) {
    if (!out) return false;
    *out = (KdcPortraitLayout){0};
    if (drawable_width <= 0 || drawable_height <= 0 ||
        frame_width <= 0 || frame_height <= 0)
        return false;
    if (drawable_height <= drawable_width) return false;

    if (safe_width <= 0 || safe_height <= 0) {
        safe_x = 0;
        safe_y = 0;
        safe_width = drawable_width;
        safe_height = drawable_height;
    }
    if (safe_x < 0) {
        safe_width += safe_x;
        safe_x = 0;
    }
    if (safe_y < 0) {
        safe_height += safe_y;
        safe_y = 0;
    }
    if (safe_x + safe_width > drawable_width)
        safe_width = drawable_width - safe_x;
    if (safe_y + safe_height > drawable_height)
        safe_height = drawable_height - safe_y;
    if (safe_width <= 0 || safe_height <= 0) {
        safe_x = 0;
        safe_y = 0;
        safe_width = drawable_width;
        safe_height = drawable_height;
    }

    /* Reserve at least two fifths of the safe height for the touch controls,
     * so near-square portrait windows still leave room to play. */
    int cap_height = safe_height * 3 / 5;
    if (cap_height < 1) cap_height = 1;
    SnesDisplayViewport fit;
    SnesDisplayAspect_ComputeViewport(frame_width, frame_height,
                                      safe_width, cap_height,
                                      SnesDisplayAspect_Clamp(display_aspect),
                                      ignore_aspect, false, &fit);
    if (fit.width <= 0 || fit.height <= 0) return false;
    fit.x += safe_x;
    fit.y = safe_y;
    int game_bottom = fit.y + fit.height;
    int safe_bottom = safe_y + safe_height;
    if (game_bottom > safe_bottom) game_bottom = safe_bottom;

    out->portrait = true;
    out->viewport = fit;
    out->controls_x = safe_x;
    out->controls_y = game_bottom;
    out->controls_width = safe_width;
    out->controls_height = safe_bottom - game_bottom;
    return true;
}
