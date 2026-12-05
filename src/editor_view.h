#ifndef KDC_EDITOR_VIEW_H
#define KDC_EDITOR_VIEW_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* Draw the draft using the USA course art in the verified cartridge. */
void KdcEditorDrawCourse(uint32_t *dst, int stride, int width, int height,
                         int scale, const uint8_t *rom, size_t rom_size);

/* Prepares and exposes the course artwork shared by the 2D and 3D editor
 * renderers. The ROM remains the only source of art. */
bool KdcEditorPrepareCourseArt(const uint8_t *rom, size_t rom_size);
const uint16_t *KdcEditorCourseChars(void);
const uint16_t *KdcEditorCoursePalette(void);
const uint16_t *KdcEditorCourseTerrainPalette(void);

/* Finds the editor cell whose projected terrain or object occupies a logical
 * composed-frame position. Coordinates use native, unscaled frame pixels. */
bool KdcEditorViewCellAt(float x, float y, int width, int *cell_x, int *cell_y);

/* Transparent course sprite for an object brush, with optional dimensions. */
const uint32_t *KdcEditorObjectPose(unsigned object, int *width, int *height);

#endif
