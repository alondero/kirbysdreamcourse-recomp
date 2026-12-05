#include "editor_orbit.h"
#include "hole_editor.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t rom[0x100000];

static void ResetEditor(void)
{
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
}

static void ExpectPick(float x, float y, int width, int wanted_x, int wanted_y)
{
    int cell_x = -1, cell_y = -1;
    assert(KdcEditorOrbitCellAt(x, y, width, 224, rom, sizeof(rom), &cell_x, &cell_y));
    if (cell_x != wanted_x || cell_y != wanted_y) {
        fprintf(stderr, "pick %.1f,%.1f width %d -> %d,%d expected %d,%d;",
                x, y, width, cell_x, cell_y, wanted_x, wanted_y);
        assert(0);
    }
}

int main(void)
{
    ResetEditor();

    /* The default editor orbit uses the original isometric yaw. With the
     * camera pivoted at the centre of the flat opening hole, cell (4,5)
     * projects to the same logical position as the 2D editor preview. */
    ExpectPick(64, 96, 256, 4, 5);

    /* Void cells are pickable on the editor's ground plane so a creator can
     * expand the hole without first leaving the 3D view. In widescreen the
     * cell just outside the opening 12x12 terrain is visible. */
    ExpectPick(331, 208, 342, 11, 5);

    /* A quarter turn is a true camera rotation rather than a redraw-only
     * effect: the same cell's projected centre moves to the independently
     * calculated position (160,80). */
    for (int i = 0; i < 60; ++i)
        KdcEditorOrbitInput(32767, 0, false, 1.0 / 60.0);
    ExpectPick(160, 80, 256, 4, 5);

    /* Reset and zoom restore independent poses. At 2x zoom the centre of
     * cell (5,5), 32 native pixels left of the pivot, is at x=64. */
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    for (int i = 0; i < 60; ++i)
        KdcEditorOrbitInput(0, -32768, false, 1.0 / 60.0);
    ExpectPick(64, 112, 256, 5, 5);

    /* Mouse camera controls use the same camera state: a right-drag quarter
     * turn rotates picking, while four wheel steps double the zoom. */
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    KdcEditorOrbitDrag(196.34954084936207, 0);
    ExpectPick(160, 80, 256, 4, 5);
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    KdcEditorOrbitZoom(4);
    ExpectPick(64, 112, 256, 5, 5);

    /* Middle-drag panning moves the camera target instead of being a no-op;
     * reset restores the original centre-aligned picking pose. */
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    KdcEditorOrbitPan(128, 0);
    int cell_x = -1, cell_y = -1;
    assert(KdcEditorOrbitCellAt(64, 96, 256, 224, rom, sizeof(rom), &cell_x, &cell_y));
    assert(cell_x != 4 || cell_y != 5);
    KdcEditorOrbitInput(0, 0, true, 1.0 / 60.0);
    ExpectPick(64, 96, 256, 4, 5);
    return 0;
}
