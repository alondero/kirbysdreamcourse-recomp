#ifndef KDC_EDITOR_VIEW_H
#define KDC_EDITOR_VIEW_H

#include "editor_canvas.h"
#include "hole_editor.h"
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* The editor's own camera over the whole canvas. Positions are pixels of the
 * drawn surface. It moves only when asked to, never because the pointer is
 * near an edge. */
#define KDC_EDITOR_ZOOM_MIN 0.75
#define KDC_EDITOR_ZOOM_MAX 6.0
void KdcEditorViewResize(int width, int height);
void KdcEditorViewPan(double dx, double dy);
/* Keeps the point at (x, y) still. */
void KdcEditorViewZoom(double factor, double x, double y);
double KdcEditorViewScale(void);
/* Shows the whole hole inside the rectangle. */
void KdcEditorViewFit(double left, double top, double right, double bottom);
/* One step towards bringing a cell inside the rectangle; false once it is. */
bool KdcEditorViewKeep(int x, int y, double left, double top, double right, double bottom);
void KdcEditorViewCellPoint(int x, int y, double *px, double *py);
/* The visible cell, or empty board, at a position. */
bool KdcEditorViewCellAt(double px, double py, int *cell_x, int *cell_y);
/* Changes whenever the picture may have. */
unsigned KdcEditorViewStamp(void);

/* Draws the draft and its backdrop using the USA course art in the verified
 * cartridge, enlarged at the drawn resolution. */
bool KdcEditorDrawCourse(KdcCanvas *canvas, const uint8_t *rom, size_t rom_size);
/* A single cell for palettes and placement previews: four image pixels per
 * original pixel, anchored in the middle of the cell's top surface. */
const KdcImage *KdcEditorCellImage(KdcEditorCell cell);

/* An object's sprite, four image pixels per original pixel, or NULL. */
const KdcImage *KdcEditorObjectImage(unsigned object);

/* Prepares and exposes the course artwork shared by the 2D and 3D editor
 * renderers. The ROM remains the only source of art. */
bool KdcEditorPrepareCourseArt(const uint8_t *rom, size_t rom_size);
const uint16_t *KdcEditorCourseChars(void);
const uint16_t *KdcEditorCoursePalette(void);
const uint16_t *KdcEditorCourseTerrainPalette(void);

/* Transparent course sprite for an object brush, with optional dimensions. */
const uint32_t *KdcEditorObjectPose(unsigned object, int *width, int *height);

#endif
