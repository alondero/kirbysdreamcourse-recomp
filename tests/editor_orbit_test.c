#include "editor_orbit.h"
#include "hole_editor.h"
#include "editor_map.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static uint8_t rom[0x100000];

static void ResetEditor(void)
{
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
}

/* Pixels at 1x from the view centre, for a hole of 12x12 whose first cell is
 * canvas cell (origin, origin) and which the reset camera fits to the view. */
static double Home(int width) { return fmin((width - 60) / (32.0 * 24), 136 / (16.0 * 24 + 32)); }

static void ExpectPick(double right, double down, double zoom, int width, int x, int y)
{
    int origin_x, origin_y, cell_x = -1, cell_y = -1;
    KdcEditorCropOrigin(&origin_x, &origin_y);
    assert(KdcEditorOrbitCellAt((float)(width / 2 + right * zoom), (float)(112 + down * zoom),
                                width, 224, rom, sizeof(rom), &cell_x, &cell_y));
    if (cell_x != origin_x + x || cell_y != origin_y + y) {
        fprintf(stderr, "pick %.1f,%.1f width %d -> %d,%d expected %d,%d\n",
                right, down, width, cell_x - origin_x, cell_y - origin_y, x, y);
        assert(0);
    }
}

int main(void)
{
    ResetEditor();
    int width, height;
    KdcEditorDimensions(&width, &height);
    assert(width == 12 && height == 12);
    double home = Home(256);

    /* The reset pose shows the whole hole from the original isometric yaw:
     * a cell lies at 32*(dx + dy), 16*(dx - dy) from the hole's centre. */
    ExpectPick(-64, -16, home, 256, 4, 5);
    /* The board beyond the hole can be picked too, so holes can grow. */
    ExpectPick(192, 112, Home(342), 342, 12, 5);
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    ExpectPick(-64, -16, home, 256, 4, 5);

    /* A quarter turn is a true camera rotation rather than a redraw-only
     * effect, and moves the camera stamp the drawing cache depends on. */
    unsigned stamp = KdcEditorOrbitStamp();
    for (int i = 0; i < 60; ++i)
        KdcEditorOrbitInput(32767, 0, false, 1.0 / 60.0);
    assert(KdcEditorOrbitStamp() != stamp);
    ExpectPick(32, -32, home, 256, 4, 5);

    /* One second of zoom doubles the scale; reset restores it. */
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    for (int i = 0; i < 60; ++i)
        KdcEditorOrbitInput(0, -32768, false, 1.0 / 60.0);
    ExpectPick(-32, 0, home * 2, 256, 5, 5);

    /* The mouse uses the same camera: a right-drag quarter turn, and four
     * wheel steps for twice the size. */
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    KdcEditorOrbitDrag(196.34954084936207, 0);
    ExpectPick(32, -32, home, 256, 4, 5);
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    KdcEditorOrbitZoom(4);
    ExpectPick(-32, 0, home * 2, 256, 5, 5);

    /* Panning moves the board with the pointer. */
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    KdcEditorOrbitPan(32 * home, 0);
    ExpectPick(-32, -16, home, 256, 4, 5);

    /* Growing the hole renumbers its cells but must not move the picture. */
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    int x, y;
    KdcEditorCropOrigin(&x, &y);
    kdc_editor.cells[y - 1][x - 1] = (KdcEditorCell){.terrain = 1};
    ++kdc_editor.revision;
    KdcEditorMapInvalidate();
    ExpectPick(-64, -16, home, 256, 5, 6);
    return 0;
}
