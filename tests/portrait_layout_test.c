/* Portrait layout unit tests. Compiles standalone with portrait_layout.c. */
#include "portrait_layout.h"

#include <stdio.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #condition, __FILE__, __LINE__); \
        return 1; \
    } \
} while (0)

int main(void) {
    KdcPortraitLayout layout;
    /* Landscape stays on the host viewport. */
    CHECK(!KdcPortraitLayoutCompute(256, 224, 2400, 1080, 0, 0, 2400, 1080,
                                    0, false, &layout));
    CHECK(!layout.portrait);

    /* Phone portrait 4:3: full safe width, top aligned below the cutout,
     * controls fill the rest above the bottom inset. */
    CHECK(KdcPortraitLayoutCompute(256, 224, 1080, 2400, 0, 100, 1080, 2160,
                                   0, false, &layout));
    CHECK(layout.portrait);
    CHECK(layout.viewport.x == 0 && layout.viewport.y == 100);
    CHECK(layout.viewport.width == 1080 && layout.viewport.height == 810);
    CHECK(layout.controls_x == 0 && layout.controls_y == 910);
    CHECK(layout.controls_width == 1080 && layout.controls_height == 1350);

    /* 8:7 square pixels: 256x224 presents at 8:7 (height 945 at width 1080). */
    CHECK(KdcPortraitLayoutCompute(256, 224, 1080, 2400, 0, 0, 1080, 2400,
                                   1, false, &layout));
    CHECK(layout.viewport.width == 1080 && layout.viewport.height == 945);
    CHECK(layout.controls_y == 945 && layout.controls_height == 1455);

    /* 1:1 square frame in a short window is height-capped to 60% of the safe
     * height and letterboxed horizontally inside the safe area. */
    CHECK(KdcPortraitLayoutCompute(256, 224, 1080, 1600, 0, 60, 1080, 1480,
                                   2, false, &layout));
    CHECK(layout.viewport.height == 888);
    CHECK(layout.viewport.width == 888);
    CHECK(layout.viewport.x == 96 && layout.viewport.y == 60);
    CHECK(layout.controls_y == 948 && layout.controls_height == 592);

    /* Ignoring aspect fills the top 60% of the safe area. */
    CHECK(KdcPortraitLayoutCompute(256, 224, 1080, 2400, 20, 100, 1040, 2160,
                                   0, true, &layout));
    CHECK(layout.viewport.x == 20 && layout.viewport.y == 100);
    CHECK(layout.viewport.width == 1040 && layout.viewport.height == 1296);
    CHECK(layout.controls_x == 20 && layout.controls_y == 1396);
    CHECK(layout.controls_width == 1040 && layout.controls_height == 864);

    /* An empty safe rectangle falls back to the full drawable. */
    CHECK(KdcPortraitLayoutCompute(256, 224, 1080, 2400, 0, 0, 0, 0,
                                   0, false, &layout));
    CHECK(layout.viewport.y == 0 && layout.viewport.height == 810);
    CHECK(layout.controls_y == 810 && layout.controls_height == 1590);

    /* Out-of-bounds safe insets are clamped to the drawable. */
    CHECK(KdcPortraitLayoutCompute(256, 224, 1080, 2400, -10, 100, 1100, 2400,
                                   0, false, &layout));
    CHECK(layout.viewport.x == 0 && layout.viewport.y == 100);
    CHECK(layout.viewport.width == 1080 && layout.viewport.height == 810);
    CHECK(layout.controls_x == 0 && layout.controls_y == 910);
    CHECK(layout.controls_height >= 0);
    return 0;
}
