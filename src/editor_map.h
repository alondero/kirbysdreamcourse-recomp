#ifndef KDC_EDITOR_MAP_H
#define KDC_EDITOR_MAP_H
#include "hole_editor.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum {
    KDC_WATER_FIRST_CHAR = 0x180, KDC_WATER_CHARS = 44,
    KDC_EDITOR_WATER_CHAR = 0x360, KDC_EDITOR_WATER_PALETTE = 1
};

/* Original projected map coordinates for the editor's entire canvas. */
void KdcEditorPreparePreview(void);
void KdcEditorPreviewCenter(int x, int y, int *u, int *v);
void KdcEditorPreviewMap(uint8_t *ram, int left, int top, int width, int height);
int KdcEditorPreviewDepth(int u, int v);

enum {
    KDC_EDITOR_MAP_STREAMS = 11,
    KDC_EDITOR_MAP_ROW_BYTES = 2048,
    KDC_EDITOR_MAP_TILE_BYTES = 0x6800,
    KDC_EDITOR_MAP_OCCLUSION_BYTES = 256,
};

/* Uncompressed source bytes for the 11 ROM map streams, in stream order.
 * ExportData fills the size of every stream; unused bytes remain zero. */
typedef struct {
    uint8_t header[32];
    uint8_t shape[KDC_EDITOR_MAX_CELLS];
    uint8_t object[KDC_EDITOR_MAX_CELLS];
    uint8_t elevation[KDC_EDITOR_MAX_CELLS];
    uint8_t edges[KDC_EDITOR_MAX_CELLS];
    uint8_t row_first[KDC_EDITOR_MAP_ROW_BYTES];
    uint8_t row_last[KDC_EDITOR_MAP_ROW_BYTES];
    uint8_t tile_offset[KDC_EDITOR_MAP_ROW_BYTES];
    uint8_t ground[KDC_EDITOR_MAP_TILE_BYTES];
    uint8_t overlay[KDC_EDITOR_MAP_TILE_BYTES];
    uint8_t occlusion[KDC_EDITOR_MAP_OCCLUSION_BYTES];
    size_t stream_size[KDC_EDITOR_MAP_STREAMS];
} KdcEditorMapData;

/* Guest cell planes and packed isometric tilemap. */
bool KdcEditorMapFits(void);
void KdcEditorLoadMap(uint8_t *ram, bool visual);
bool KdcEditorMapExportData(KdcEditorMapData *out);
void KdcEditorMapInvalidate(void);
#endif
