#pragma once

#include <stdbool.h>

#include "display_aspect.h"

/* Portrait Android play places the game frame at the top of the safe area and
 * reserves the rest of the safe area for the on-screen controls. Landscape
 * keeps the host viewport unchanged. */
typedef struct {
    bool portrait;
    SnesDisplayViewport viewport;
    int controls_x, controls_y, controls_width, controls_height;
} KdcPortraitLayout;

/* Returns true when drawable_height > drawable_width and fills out. The safe
 * rectangle is in drawable pixels; an empty or invalid rectangle falls back to
 * the full drawable. Both the game viewport and the controls rectangle are in
 * drawable pixels. */
bool KdcPortraitLayoutCompute(int frame_width, int frame_height,
                              int drawable_width, int drawable_height,
                              int safe_x, int safe_y, int safe_width, int safe_height,
                              int display_aspect, bool ignore_aspect,
                              KdcPortraitLayout *out);
