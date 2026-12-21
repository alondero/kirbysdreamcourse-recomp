#ifndef KDC_EDITOR_PARTS_H
#define KDC_EDITOR_PARTS_H

#include "hole_editor.h"

/* What the hole editor's shelf offers: each part is one tile, and parts that
 * face a direction or come in kinds have variants to rotate through. */
enum { KDC_PART_TABS = 5, KDC_PART_VARIANTS = 16 };
typedef struct {
    const char *name;
    uint8_t tab, category, count;
    uint8_t values[KDC_PART_VARIANTS]; /* brush values of the category */
    const char *const *labels;         /* one per variant, or NULL */
} KdcEditorPart;

int KdcEditorPartCount(void);
const KdcEditorPart *KdcEditorPartGet(int part);
const char *KdcEditorPartTabName(int tab);
/* Makes the variant the active brush. */
void KdcEditorPartUse(int part, int variant);
/* A cell showing the variant on suitable land. */
KdcEditorCell KdcEditorPartSample(int part, int variant);
/* The part that would paint this cell, or false for empty board. */
bool KdcEditorPartOf(KdcEditorCell cell, int *part, int *variant);

#endif
