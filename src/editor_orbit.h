#ifndef KDC_EDITOR_ORBIT_H
#define KDC_EDITOR_ORBIT_H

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

/* Logical composed-frame picking. Terrain hits win by depth; otherwise the
 * ground plane picks void cells inside the editor canvas so holes can grow. */
bool KdcEditorOrbitCellAt(float x, float y, int width, int height,
                          const uint8_t *rom, size_t rom_size,
                          int *cell_x, int *cell_y);

void KdcEditorOrbitDrawCourse(uint32_t *dst, int stride, int width, int height,
                              int scale, const uint8_t *rom, size_t rom_size);

#endif
