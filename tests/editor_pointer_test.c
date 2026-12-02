#include "editor_pointer.h"
#include "display_aspect.h"
#include <math.h>
#include <stdio.h>

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "CHECK failed at %d: %s\n", __LINE__, #x); return 1; } } while (0)

static int Near(float actual, float expected)
{
    return fabsf(actual - expected) < 0.01f;
}

int main(void)
{
    float x = 0, y = 0;

    /* An exactly-fitting 4:3 window uses the whole surface. */
    CHECK(KdcEditorPointerFromWindow(384, 336, 768, 672, 256, 224,
                                     kSnesDisplayAspect_Crt4x3, false, &x, &y));
    CHECK(Near(x, 128) && Near(y, 112));

    /* A wider desktop window letterboxes the 4:3 image. The centre of a
     * 900x600 window is still logical coordinate (128,112), while a point in
     * the left border is outside the presented game image. */
    CHECK(KdcEditorPointerFromWindow(450, 300, 900, 600, 256, 224,
                                     kSnesDisplayAspect_Crt4x3, false, &x, &y));
    CHECK(Near(x, 128) && Near(y, 112));
    CHECK(!KdcEditorPointerFromWindow(20, 300, 900, 600, 256, 224,
                                      kSnesDisplayAspect_Crt4x3, false, &x, &y));

    /* Ignore-aspect presentation stretches over the full window. */
    CHECK(KdcEditorPointerFromWindow(450, 300, 900, 600, 256, 224,
                                     kSnesDisplayAspect_Crt4x3, true, &x, &y));
    CHECK(Near(x, 128) && Near(y, 112));



    /* Adaptive widescreen frames use their full composed width in the same
     * aspect fit. The centre of this near-16:9 presentation is the centre of
     * the 342-wide composed frame. */
    CHECK(KdcEditorPointerFromWindow(512, 288, 1024, 576, 342, 224,
                                     kSnesDisplayAspect_Crt4x3, false, &x, &y));
    CHECK(Near(x, 171) && Near(y, 112));

    /* A stationary mouse does not seize the editor from controller input.
     * Movement owns that frame, a press/hold continues ownership, and the
     * release frame is delivered so a stationary tap can complete. */
    KdcEditorPointerActivation activation = {0};
    CHECK(!KdcEditorPointerOwnsFrame(&activation, 10, 10, true, false));
    CHECK(!KdcEditorPointerOwnsFrame(&activation, 10, 10, true, false));
    CHECK(KdcEditorPointerOwnsFrame(&activation, 11, 10, true, false));
    CHECK(!KdcEditorPointerOwnsFrame(&activation, 11, 10, true, false));
    CHECK(KdcEditorPointerOwnsFrame(&activation, 11, 10, true, true));
    CHECK(KdcEditorPointerOwnsFrame(&activation, 11, 10, true, true));
    CHECK(KdcEditorPointerOwnsFrame(&activation, 11, 10, true, false));
    CHECK(!KdcEditorPointerOwnsFrame(&activation, 11, 10, true, false));

    /* Empty presentations cannot produce input coordinates. */
    CHECK(!KdcEditorPointerFromWindow(0, 0, 0, 600, 256, 224,
                                      kSnesDisplayAspect_Crt4x3, false, &x, &y));
    CHECK(!KdcEditorPointerFromWindow(0, 0, 900, 0, 256, 224,
                                      kSnesDisplayAspect_Crt4x3, false, &x, &y));
    return 0;
}
