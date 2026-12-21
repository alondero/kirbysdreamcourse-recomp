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
    /* The loaded hole's own grid. Cropping keeps at least this rectangle, so
     * an unchanged hole keeps its original size and cell positions. */
    int origin_x, origin_y, min_width, min_height;
    KdcEditorCategory category;
    int group[EDIT_CATEGORY_COUNT], brush[EDIT_CATEGORY_COUNT];
    unsigned revision;
} KdcHoleEditor;

extern bool kdc_editor_playing;
extern KdcHoleEditor kdc_editor;
extern const KdcEditorPalette kdc_editor_palettes[EDIT_CATEGORY_COUNT];
const KdcEditorBrush *KdcEditorActiveBrush(void);

/* Starts a new hole when nothing has been opened yet. */
void KdcEditorOpen(void);
/* A flat starting hole in the middle of the canvas. Keeps the slot. */
void KdcEditorNewHole(void);
/* Size of the cropped hole. */
void KdcEditorDimensions(int *width, int *height);
/* Canvas position of the cropped hole's first cell. */
void KdcEditorCropOrigin(int *x, int *y);
/* The rectangle of canvas a hole uses, moved to the first row and column. */
void KdcEditorCrop(const KdcHoleEditor *hole, KdcHoleEditor *out);
/* The reverse: places a cropped hole in the middle of the canvas. */
void KdcEditorCenter(KdcHoleEditor *hole);
bool KdcEditorEmpty(const KdcHoleEditor *hole);

void KdcEditorPaint(void);
/* What painting the active brush would leave in a cell, and why it would
 * not be playable there (NULL when it would). */
KdcEditorCell KdcEditorPaintResult(KdcEditorCell cell);
const char *KdcEditorPaintProblem(KdcEditorCell cell);
/* Clears whatever stands on the cell, or the land itself. */
void KdcEditorErase(bool land);
bool KdcEditorAdjustHeight(int direction);

/* Undo history, kept separately for each hole of a course. A stroke records
 * one step however many cells it changes, and none when it changes nothing. */
void KdcEditorHistoryReset(void);
void KdcEditorStrokeBegin(void);
void KdcEditorStrokeEnd(void);
void KdcEditorStrokeCancel(void);
bool KdcEditorUndo(void);
bool KdcEditorRedo(void);
bool KdcEditorCanUndo(void);
bool KdcEditorCanRedo(void);

/* NULL when the hole can be played, otherwise what it still needs. */
const char *KdcEditorCheck(void);

enum { KDC_EDITOR_HOLE_BYTES = 12 + KDC_EDITOR_SIZE * KDC_EDITOR_SIZE * 4 };
/* .kdchole contents. Encoding crops; decoding leaves the hole cropped and
 * changes nothing on failure. */
size_t KdcEditorEncodeHole(const KdcHoleEditor *hole, uint8_t bytes[KDC_EDITOR_HOLE_BYTES]);
const char *KdcEditorDecodeHole(const uint8_t *bytes, size_t length, KdcHoleEditor *out);
const char *KdcEditorReadSlot(int slot, KdcHoleEditor *out);
bool KdcEditorStoragePath(const char *leaf, char *out, size_t out_size);
/* Replaces the file only once the new contents are completely written. */
bool KdcEditorWriteFile(const char *path, const void *bytes, size_t size);
bool KdcEditorWaterObject(unsigned object);
unsigned KdcEditorGordoEdges(unsigned object);
#endif
