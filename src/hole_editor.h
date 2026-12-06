#ifndef KDC_HOLE_EDITOR_H
#define KDC_HOLE_EDITOR_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum { KDC_EDITOR_START_SIZE = 12, KDC_EDITOR_SIZE = 64, KDC_EDITOR_MAX_HEIGHT = 15, KDC_EDITOR_MAX_CELLS = 2048 };
typedef enum {
    EDIT_TERRAIN, EDIT_TEE, EDIT_ENEMIES, EDIT_OBSTACLES, EDIT_CLEAR, EDIT_CATEGORY_COUNT
} KdcEditorCategory;
typedef struct { const char *name; uint8_t value; } KdcEditorBrush;
typedef struct {
    const char *name;
    const KdcEditorBrush *brushes;
    int count;
} KdcEditorBrushGroup;
typedef struct {
    const KdcEditorBrushGroup *groups;
    int count;
} KdcEditorPalette;
typedef struct { uint8_t terrain, height, object, edges; } KdcEditorCell;
typedef struct {
    KdcEditorCell cells[KDC_EDITOR_SIZE][KDC_EDITOR_SIZE];
    int x, y, slot;
    int min_width, min_height;
    KdcEditorCategory category;
    int group[EDIT_CATEGORY_COUNT], brush[EDIT_CATEGORY_COUNT];
    unsigned revision;
} KdcHoleEditor;

extern bool kdc_editor_playing;
extern KdcHoleEditor kdc_editor;
extern const KdcEditorPalette kdc_editor_palettes[EDIT_CATEGORY_COUNT];
const KdcEditorBrush *KdcEditorActiveBrush(void);
void KdcEditorOpen(void);
void KdcEditorDimensions(int *width, int *height);
void KdcEditorPaint(void);
bool KdcEditorAdjustHeight(int direction);
bool KdcEditorAdjustHeightWithHistory(int direction);
void KdcEditorHistoryReset(void);
void KdcEditorHistoryCheckpoint(void);
bool KdcEditorUndo(void);
bool KdcEditorRedo(void);
const char *KdcEditorCheck(void);
const char *KdcEditorFile(bool save);
bool KdcEditorStoragePath(const char *leaf, char *out, size_t out_size);
const char *KdcEditorReadSlot(int slot, KdcHoleEditor *out);
bool KdcEditorWaterObject(unsigned object);
unsigned KdcEditorGordoEdges(unsigned object);
#endif
