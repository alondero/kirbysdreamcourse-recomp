#ifndef KDC_GPU_OVERLAY_H
#define KDC_GPU_OVERLAY_H

#include <stdint.h>

/* Lays a picture (0xAARRGGBB, transparent where alpha is 0) over a completed frame that lives on
 * the GPU, so a badge or a panel does not cost the frame its GPU renderer. `pixels` is as wide
 * as the frame; only x..x+w, y..y+h of it is used. `revision` 0 always uploads; otherwise the
 * picture is uploaded when it changes. `depth` may name the frame's depth (docs/diorama.md):
 * what the picture covers then counts as interface. Returns whether it was drawn. */
int KdcGpuOverlay(unsigned texture, unsigned depth, int frame_width, int frame_height,
                  const uint32_t *pixels, int x, int y, int w, int h, uint64_t revision);
/* A 1x1 depth texture that says "all of it is interface". */
unsigned KdcGpuFlatDepth(void);
/* The frame's pixels, for a still. */
int KdcGpuRead(unsigned texture, int width, int height, uint32_t *pixels);

#endif
