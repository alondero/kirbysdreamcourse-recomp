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

/* Builds an IPS patch against the verified 1 MiB USA ROM. The patch replaces
 * the 11 stream pointers for 1P Course 1 holes 1-8 with compressed streams in
 * the expanded LoROM area, so standard emulator patchers can apply it without
 * any recomp-specific runtime support. dst must be at least
 * KDC_EDITOR_IPS_CAPACITY bytes for the supported editor limits. */
bool KdcEditorExportBuildIps(const KdcHoleEditor holes[KDC_EXPORT_COURSE_HOLES],
                             uint8_t *dst, size_t dst_cap, size_t *out_size,
                             char *error, size_t error_size);

/* File-menu integration. The export uses saved slots hole-01..hole-08 and
 * writes custom-course.ips in the same storage directory atomically. */
bool KdcEditorExportPath(char *out, size_t out_size);
const char *KdcEditorExportCourse(void);

#endif
