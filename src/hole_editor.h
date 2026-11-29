#ifndef KDC_HOLE_EDITOR_H
#define KDC_HOLE_EDITOR_H
#include <stdbool.h>
#include <stdint.h>

enum { KDC_EDITOR_SIZE = 12, KDC_EDITOR_MAX_HEIGHT = 4 };
typedef enum {
    EDIT_GRASS, EDIT_VOID, EDIT_RAISE, EDIT_LOWER, EDIT_TEE, EDIT_WADDLE,
    EDIT_ROCKY, EDIT_SAND, EDIT_CLEAR, EDIT_TOOL_COUNT
} KdcEditorTool;
typedef struct { uint8_t land, height, object; } KdcEditorCell;
typedef struct {
    KdcEditorCell cells[KDC_EDITOR_SIZE][KDC_EDITOR_SIZE];
    int x, y, tool, slot;
} KdcHoleEditor;
extern bool kdc_editor_playing;
extern KdcHoleEditor kdc_editor;
extern const char *const kdc_editor_tools[EDIT_TOOL_COUNT];
void KdcEditorOpen(void);
const char *KdcEditorPaint(void);
const char *KdcEditorCheck(void);
const char *KdcEditorFile(bool save);
int KdcEditorPeak(void);
void KdcEditorCenter(int x, int y, int peak, int *u, int *v);
/* Optional 0x3400-byte depth plane follows the packed visual tile indices. */
void KdcEditorLoadMap(uint8_t *ram, bool visual, uint8_t *tile_depth);
#endif
