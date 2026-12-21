#ifndef KDC_EDITOR_ORBIT_H
#define KDC_EDITOR_ORBIT_H

#include "editor_canvas.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Editor-owned orbit camera and draft renderer. Unlike the gameplay orbit,
 * its geometry source is the editor draft rather than live guest RAM. */
void KdcEditorOrbitReset(void);
void KdcEditorOrbitInput(int horizontal, int vertical, bool reset, double seconds);
void KdcEditorOrbitDrag(double dx, double dy);
void KdcEditorOrbitPan(double dx, double dy);
void KdcEditorOrbitZoom(double steps);

/* Changes whenever the camera has moved. */
unsigned KdcEditorOrbitStamp(void);

/* Logical composed-frame picking, in cells of the editing canvas. Terrain
 * hits win by depth; otherwise the ground plane picks empty board so holes
 * can grow. */
bool KdcEditorOrbitCellAt(float x, float y, int width, int height,
                          const uint8_t *rom, size_t rom_size,
                          int *cell_x, int *cell_y);

/* Fills a surface `KDC_ORBIT_SCALE` times the logical frame. */
enum { KDC_ORBIT_SCALE = 4 };
void KdcEditorOrbitDrawCourse(KdcCanvas *canvas, bool show_cell,
                              const uint8_t *rom, size_t rom_size);

#endif
