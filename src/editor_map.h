#ifndef KDC_EDITOR_MAP_H
#define KDC_EDITOR_MAP_H
#include <stdbool.h>
#include <stdint.h>

enum {
    KDC_WATER_FIRST_CHAR = 0x180, KDC_WATER_CHARS = 44,
    KDC_EDITOR_WATER_CHAR = 0x360, KDC_EDITOR_WATER_PALETTE = 1
};

/* Original projected map coordinates for the editor's entire canvas. */
void KdcEditorPreparePreview(void);
void KdcEditorPreviewCenter(int x, int y, int *u, int *v);
void KdcEditorPreviewMap(uint8_t *ram, int left, int top, int width, int height);
int KdcEditorPreviewDepth(int u, int v);

/* Guest cell planes and packed isometric tilemap. */
bool KdcEditorMapFits(void);
void KdcEditorLoadMap(uint8_t *ram, bool visual);
#endif
