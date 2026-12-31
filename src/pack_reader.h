#ifndef KDC_PACK_READER_H
#define KDC_PACK_READER_H

/* What packs that a player supplies have in common: JSON, and files that stay in their folder. */

#include <stdbool.h>
#include <stddef.h>

typedef enum { J_NULL, J_FALSE, J_TRUE, J_NUMBER, J_STRING, J_ARRAY, J_OBJECT } KdcJsonKind;
typedef struct KdcJson {
    KdcJsonKind kind;
    const char *key, *text;         /* ended by a zero, in the reader's own copy */
    double number;
    struct KdcJson *child, *next;
} KdcJson;

typedef struct KdcJsonText { const KdcJson *root; } KdcJsonText;    /* root: NULL for bad JSON */
/* Reads UTF-8 text of at most `nodes` values. One free() releases all. NULL without memory. */
KdcJsonText *KdcJsonRead(const char *json, size_t length, unsigned nodes);
const KdcJson *KdcJsonMember(const KdcJson *object, const char *key);
/* A whole number from 0 to `most`; `missing` if there is no such member. -1 for anything else. */
long KdcJsonIndex(const KdcJson *object, const char *key, long most, long missing);

/* Whether `path` exists and leads into `folder` once every link is followed. */
bool KdcPathInside(const char *folder, const char *path);

#endif
