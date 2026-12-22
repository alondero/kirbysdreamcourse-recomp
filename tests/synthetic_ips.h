/* Builds a small third-party style course pack (19 courses) for tests. */
#ifndef KDC_SYNTHETIC_IPS_H
#define KDC_SYNTHETIC_IPS_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *data;
    size_t len, cap;
} Buf;

static void BufPut(Buf *b, const void *src, size_t n)
{
    if (b->len + n > b->cap) {
        b->cap = (b->cap ? b->cap * 2u : 4096u) + n;
        b->data = realloc(b->data, b->cap);
    }
    memcpy(b->data + b->len, src, n);
    b->len += n;
}

static void BufRec(Buf *b, uint32_t offset, const void *payload, uint16_t size)
{
    uint8_t hdr[5] = {
        (uint8_t)(offset >> 16), (uint8_t)(offset >> 8), (uint8_t)offset,
        (uint8_t)(size >> 8), (uint8_t)size,
    };
    BufPut(b, hdr, 5);
    BufPut(b, payload, size);
}

static uint8_t *BuildSyntheticGdcIpsEx(size_t *out_size, uint8_t shape_val,
                                       uint8_t tee_val, unsigned s1_len,
                                       unsigned s2_len, unsigned tee_pos,
                                       unsigned s3_len, unsigned s4_len)
{
    Buf b = {0};
    BufPut(&b, "PATCH", 5);

    /* One shared valid hole placed at file 0x140000 ($A8:8000):
     * Stream 0 (32 bytes): 4x4 hole, origins 0x10 / 0x20, name "MAP80       ".
     * Streams 1..10: minimal HAL-LZSS compressed streams (literal/RLE + 0xFF). */
    uint8_t hdr32[32] = {0};
    hdr32[0] = 0xff; hdr32[1] = 0xff;
    hdr32[2] = 4; hdr32[4] = 4; /* width=4, height=4 (16 cells) */
    hdr32[8] = 0x10; hdr32[10] = 0x20; hdr32[14] = 0x40;
    memcpy(hdr32 + 16, "MAP80       ", 12);

    uint8_t s1[3] = {(uint8_t)(0x20u | ((s1_len - 1u) & 0x1fu)), shape_val, 0xff};
    uint8_t s2_raw[36] = {0};
    s2_raw[0] = (uint8_t)((s2_len - 1u) & 0x1fu);
    if (tee_pos < s2_len) s2_raw[1u + tee_pos] = tee_val;
    if (tee_pos != 1u && 1u < s2_len) s2_raw[2] = 0x40;
    if (tee_pos != 2u && 2u < s2_len) s2_raw[3] = 0x41;
    s2_raw[1u + s2_len] = 0xff;
    uint8_t s3[3] = {(uint8_t)(0x20u | ((s3_len - 1u) & 0x1fu)), 0x02, 0xff};
    uint8_t s4[3] = {(uint8_t)(0x20u | ((s4_len - 1u) & 0x1fu)), 0x01, 0xff};
    uint8_t s5[4] = {0x01, 0x00, 0x00, 0xff};
    uint8_t s6[4] = {0x01, 0x04, 0x00, 0xff};
    uint8_t s7[4] = {0x01, 0x00, 0x00, 0xff};
    uint8_t s8[5] = {0x41, 0x34, 0x01, 0xff, 0}; /* 2 words of 0x0134 */
    uint8_t s9[5] = {0x41, 0x56, 0x02, 0xff, 0}; /* 2 words of 0x0256 */
    uint8_t s10[3] = {0x27, 0xff, 0xff}; /* 8 bytes of 0xFF */

    const uint8_t *blobs[11] = {hdr32, s1, s2_raw, s3, s4, s5, s6, s7, s8, s9, s10};
    const uint16_t lens[11] = {32, 3, (uint16_t)(s2_len + 2u), 3, 3, 4, 4, 4, 4, 4, 3};
    uint32_t ptrs[11];
    uint32_t cur = 0x140000u;
    for (unsigned t = 0; t < 11u; ++t) {
        ptrs[t] = 0xa88000u + (cur - 0x140000u);
        BufRec(&b, cur, blobs[t], lens[t]);
        cur += lens[t];
    }

    /* 11 pointer tables at 0x52670 + t*0x300 (152 * 3 bytes each). */
    uint8_t tbl[152 * 3];
    for (unsigned t = 0; t < 11u; ++t) {
        for (unsigned h = 0; h < 152u; ++h) {
            tbl[h * 3 + 0] = (uint8_t)(ptrs[t] & 0xffu);
            tbl[h * 3 + 1] = (uint8_t)((ptrs[t] >> 8) & 0xffu);
            tbl[h * 3 + 2] = (uint8_t)((ptrs[t] >> 16) & 0xffu);
        }
        BufRec(&b, 0x52670u + t * 0x300u, tbl, (uint16_t)sizeof(tbl));
    }

    /* 19 course names at 0x4652A (using GDC punctuation [, <, =). */
    uint8_t names[19 * 16];
    memset(names, ' ', sizeof(names));
    memcpy(names + 0 * 16, "Danny[s Woods   ", 16);
    memcpy(names + 1 * 16, "Barry < Kevin   ", 16);
    memcpy(names + 11 * 16, "Buckley B=List  ", 16);
    memcpy(names + 18 * 16, "Too Much Water  ", 16);
    BufRec(&b, 0x4652au, names, (uint16_t)sizeof(names));

    /* 19 palette pointers at 0x5425 (course 0 -> pal 9, course 1 -> pal 1). */
    uint8_t pal1[19 * 2];
    for (unsigned c = 0; c < 19u; ++c) {
        unsigned idx = (c == 0u) ? 9u : (c % 9u);
        unsigned v = 0xd4a9u + idx * 0x20u;
        pal1[c * 2] = (uint8_t)(v & 0xffu);
        pal1[c * 2 + 1] = (uint8_t)(v >> 8);
    }
    BufRec(&b, 0x5425u, pal1, (uint16_t)sizeof(pal1));

    /* 19 animated palette pointers at 0x204AF (course 0 -> anim 9). */
    uint8_t apal[19 * 2];
    for (unsigned c = 0; c < 19u; ++c) {
        unsigned idx = (c == 0u) ? 9u : (c % 9u);
        unsigned v = 0xa444u + idx * 0x120u;
        apal[c * 2] = (uint8_t)(v & 0xffu);
        apal[c * 2 + 1] = (uint8_t)(v >> 8);
    }
    BufRec(&b, 0x204afu, apal, (uint16_t)sizeof(apal));

    /* 152 music IDs at 0x7440. */
    uint8_t music[152];
    memset(music, 0x85, sizeof(music));
    music[0] = 0x9au; /* JP 0x9A -> USA 0x99 */
    music[1] = 0x8du; /* JP 0x8D -> USA 0x8C */
    music[2] = 0x7eu; /* JP 0x7E -> USA 0x7E */
    music[3] = 0x82u; /* JP 0x82 -> USA 0x82 */
    music[4] = 0x9fu; /* JP 0x9F -> USA 0x9E */
    BufRec(&b, 0x7440u, music, (uint16_t)sizeof(music));

    BufPut(&b, "EOF", 3);
    *out_size = b.len;
    return b.data;
}

static uint8_t *BuildSyntheticGdcIps(size_t *out_size, uint8_t shape_val, uint8_t tee_val)
{
    return BuildSyntheticGdcIpsEx(out_size, shape_val, tee_val, 16u, 16u, 0u, 16u, 16u);
}

#endif
