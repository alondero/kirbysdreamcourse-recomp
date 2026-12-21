#ifndef KDC_EDITOR_EXPORT_H
#define KDC_EDITOR_EXPORT_H

#include "hole_editor.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    KDC_EXPORT_COURSE_HOLES = 8,
    KDC_EDITOR_IPS_CAPACITY = 1024u * 1024u,
};

/* Builds an IPS patch against the verified 1 MiB USA ROM, whose bytes are
 * needed only to compute the patched checksum; none are copied. The patch
 * points 1P Course 1 at streams in the expanded LoROM area, so any IPS
 * patcher can apply it and the result needs no recomp-specific support.
 * Holes whose bit in `include` is clear keep the original Course 1 hole.
 * The same file loads as a course pack and opens again in the editor. */
bool KdcEditorExportBuildIps(const KdcHoleEditor holes[KDC_EXPORT_COURSE_HOLES],
                             unsigned include, const char *name,
                             const uint8_t *rom, size_t rom_size,
                             uint8_t *dst, size_t dst_cap, size_t *out_size,
                             char *error, size_t error_size);

#endif
