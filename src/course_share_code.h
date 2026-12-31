#ifndef KDC_COURSE_SHARE_CODE_H
#define KDC_COURSE_SHARE_CODE_H

/* A hole as text that fits into a message: KDC1-<hole>-<CRC-32>. docs/sharing.md. */

#include <stddef.h>
#include <stdint.h>

enum {
    KDC_SHARE_HOLE_BYTES = 12 + 64 * 64 * 4, /* the largest .kdchole file */
    KDC_SHARE_CODE_CHARS = 40000,            /* the longest code, with its zero */
};

typedef enum {
    KDC_SHARE_OK, KDC_SHARE_NO_CODE, KDC_SHARE_TOO_LONG, KDC_SHARE_BAD_LETTER, KDC_SHARE_CUT_SHORT,
    KDC_SHARE_NEWER, KDC_SHARE_DAMAGED, KDC_SHARE_BAD_HOLE,
} KdcShareResult;
/* A sentence for the player. */
const char *KdcShareProblem(KdcShareResult result);

/* The bytes of a .kdchole file, which are checked first. 0: not a hole, or `cap` is too small. */
size_t KdcShareEncode(const uint8_t *hole, size_t size, char *code, size_t cap);
/* Finds the code in `text`, which may have spaces, line breaks and other words around it, small
 * letters, and O or I for 0 and 1. On success the bytes are those that were encoded. */
KdcShareResult KdcShareDecode(const char *text, size_t length, uint8_t hole[KDC_SHARE_HOLE_BYTES], size_t *size);

uint32_t KdcShareCrc(const uint8_t *bytes, size_t size);

#endif
