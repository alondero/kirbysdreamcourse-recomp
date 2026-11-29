#ifndef KDC_EDITOR_VIEW_H
#define KDC_EDITOR_VIEW_H

#include <stddef.h>
#include <stdint.h>

/* Draw the draft using the USA course art in the verified cartridge. */
void KdcEditorDrawCourse(uint32_t *dst, int stride, int width, int height,
                         int scale, const uint8_t *rom, size_t rom_size);

/* Transparent 24x24 course sprite for an object brush. */
const uint32_t *KdcEditorToolPose(int tool);

#endif
