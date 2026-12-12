/* .kdcreplay container implementation. The fixed header is exactly 264
 * bytes; docs/replays.md documents every offset. All integers are written
 * explicitly little-endian -- never raw struct dumps -- so files are
 * portable across hosts. */
#include "replay_format.h"

#include "crc32.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define KDC_REPLAY_MAGIC "KDCR"
#define KDC_REPLAY_HEADER_SIZE 264u

/* Fixed header offsets (see docs/replays.md). */
enum {
    OFF_MAGIC = 0,           /* 4   "KDCR" */
    OFF_VERSION = 4,         /* 4   u32 */
    OFF_FLAGS = 8,           /* 4   u32 */
    OFF_CREATED = 12,        /* 8   u64 */
    OFF_MODE = 20,           /* 1   u8 */
    OFF_COURSE = 21,         /* 1   u8 */
    OFF_HOLE = 22,           /* 1   u8 */
    OFF_ABILITY = 23,        /* 1   u8 */
    OFF_CPU_DIFF = 24,       /* 1   u8 */
    OFF_STROKE0 = 25,        /* 1   u8 */
    OFF_STROKE1 = 26,        /* 1   u8 */
    OFF_RESERVED = 27,       /* 1   must be zero */
    OFF_ROM_SHA = 28,        /* 32 */
    OFF_PACK_SHA = 60,       /* 32 */
    OFF_PACK_ID = 92,        /* 24 */
    OFF_BUILD = 116,         /* 32 */
    OFF_GIT = 148,           /* 64 */
    OFF_PROFILE = 212,       /* 32 */
    OFF_MODSET_LEN = 244,    /* 2   u16 */
    OFF_SRAM_LEN = 246,      /* 2   u16 */
    OFF_CP_RAW_LEN = 248,    /* 4   u32 */
    OFF_CP_STORED_LEN = 252, /* 4   u32 */
    OFF_FRAME_COUNT = 256,   /* 4   u32 */
    OFF_DIGEST_COUNT = 260,  /* 2   u16 */
    OFF_GHOST_COUNT = 262,   /* 2   u16 */
};

static size_t FixedLen(const char *s, size_t cap)
{
    size_t n = 0;
    while (n < cap && s[n]) ++n;
    return n;
}

static void Put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void Put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void Put64(uint8_t *p, uint64_t v)
{
    for (unsigned i = 0; i < 8; ++i) p[i] = (uint8_t)(v >> (8u * i));
}

static uint16_t Get16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t Get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t Get64(const uint8_t *p)
{
    uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i) v |= (uint64_t)p[i] << (8u * i);
    return v;
}

static void Fail(char *err, size_t cap, const char *msg)
{
    if (err && cap) snprintf(err, cap, "%s", msg);
}

static void Failf(char *err, size_t cap, const char *fmt, unsigned value)
{
    if (err && cap) snprintf(err, cap, fmt, value);
}

void KdcReplayDataFree(KdcReplayData *r)
{
    if (!r) return;
    free(r->checkpoint);
    free(r->inputs);
    free(r->digests);
    free(r->ghost_samples);
    r->checkpoint = NULL;
    r->inputs = NULL;
    r->digests = NULL;
    r->ghost_samples = NULL;
}

/* ---- PackBits-style byte RLE ---------------------------------------------
 * Command byte 0x00..0x7F: copy N+1 literal bytes.
 * Command byte 0x80..0xFF: repeat the next byte (257 - cmd) times. */

static size_t RleEncodedBound(size_t raw)
{
    return raw + raw / 128u + 2u;
}

static size_t RleEncode(const uint8_t *src, size_t size, uint8_t *dst)
{
    size_t in = 0, out = 0;
    while (in < size) {
        size_t run = 1;
        while (in + run < size && run < 129u && src[in + run] == src[in])
            ++run;
        if (run >= 2u) {
            dst[out++] = (uint8_t)(257u - run);
            dst[out++] = src[in];
            in += run;
            continue;
        }
        size_t start = in;
        in += run;
        while (in < size && in - start < 128u) {
            run = 1;
            while (in + run < size && run < 129u && src[in + run] == src[in])
                ++run;
            if (run >= 2u) break;
            in += run;
        }
        size_t count = in - start;
        dst[out++] = (uint8_t)(count - 1u);
        memcpy(dst + out, src + start, count);
        out += count;
    }
    return out;
}

/* Decodes exactly out_cap bytes; returns the number of consumed input bytes
 * or 0 on malformed input. *out_size receives the decoded byte count, which
 * must equal out_cap for a valid stream. */
static bool RleDecode(const uint8_t *src, size_t src_size,
                      uint8_t *dst, size_t dst_cap, size_t *out_size)
{
    size_t in = 0, out = 0;
    while (in < src_size) {
        uint8_t cmd = src[in++];
        if (cmd < 0x80u) {
            size_t count = (size_t)cmd + 1u;
            if (count > src_size - in || count > dst_cap - out) return false;
            memcpy(dst + out, src + in, count);
            in += count;
            out += count;
        } else {
            size_t count = 257u - (size_t)cmd;
            if (in >= src_size || count > dst_cap - out) return false;
            memset(dst + out, src[in++], count);
            out += count;
        }
        if (out == dst_cap) break;
    }
    if (out_size) *out_size = out;
    return out == dst_cap && in == src_size;
}

/* ---- serialization ------------------------------------------------------- */

KdcReplayStatus KdcReplaySerialize(const KdcReplayData *r, uint8_t **out_buf,
                                   size_t *out_size, char *err, size_t err_cap)
{
    if (!r || !out_buf || !out_size) {
        Fail(err, err_cap, "Replay serialize: missing arguments.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    *out_buf = NULL;
    *out_size = 0;
    const KdcReplayHeader *h = &r->header;
    if (h->format_version != KDC_REPLAY_FORMAT_VERSION) {
        Fail(err, err_cap, "Replay serialize: unsupported format version.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (h->flags & ~KDC_REPLAY_FLAG_KNOWN_MASK) {
        Fail(err, err_cap, "Replay serialize: unknown flags set.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (h->mode > KDC_REPLAY_MODE_EDITOR || h->strokes[0] > 255u || h->strokes[1] > 255u) {
        Fail(err, err_cap, "Replay serialize: header field out of range.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (h->modset_len > KDC_REPLAY_MAX_MODSET || h->modset_len > strlen(r->modset)) {
        Fail(err, err_cap, "Replay serialize: mod set length invalid.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (h->sram_len != 0u && h->sram_len != KDC_REPLAY_MAX_SRAM) {
        Fail(err, err_cap, "Replay serialize: SRAM length must be 0 or 8192.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (!h->checkpoint_raw_len || h->checkpoint_raw_len > KDC_REPLAY_MAX_CHECKPOINT || !r->checkpoint) {
        Fail(err, err_cap, "Replay serialize: checkpoint missing or too large.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (!h->frame_count || h->frame_count > KDC_REPLAY_MAX_FRAMES || !r->inputs) {
        Fail(err, err_cap, "Replay serialize: input stream missing or too long.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (!h->digest_count || h->digest_count > KDC_REPLAY_MAX_DIGESTS || !r->digests) {
        Fail(err, err_cap, "Replay serialize: digest table missing or too long.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (h->ghost_sample_count > KDC_REPLAY_MAX_GHOST_SAMPLES ||
        (h->ghost_sample_count && !r->ghost_samples)) {
        Fail(err, err_cap, "Replay serialize: ghost sample table too long.");
        return KDC_REPLAY_ERR_FORMAT;
    }

    /* Encode the checkpoint; keep whichever form is smaller. */
    size_t rle_cap = RleEncodedBound(h->checkpoint_raw_len);
    uint8_t *rle = malloc(rle_cap);
    if (!rle) {
        Fail(err, err_cap, "Replay serialize: out of memory.");
        return KDC_REPLAY_ERR_OOM;
    }
    size_t rle_size = RleEncode(r->checkpoint, h->checkpoint_raw_len, rle);
    bool compressed = rle_size < h->checkpoint_raw_len;
    uint32_t stored_len = compressed ? (uint32_t)rle_size : h->checkpoint_raw_len;
    uint32_t flags = h->flags;
    if (compressed) flags |= KDC_REPLAY_FLAG_COMPRESSED;
    else flags &= ~KDC_REPLAY_FLAG_COMPRESSED;

    uint64_t total = (uint64_t)KDC_REPLAY_HEADER_SIZE + h->modset_len + h->sram_len +
                     stored_len + (uint64_t)h->frame_count * 3u +
                     (uint64_t)h->digest_count * 36u +
                     (uint64_t)h->ghost_sample_count * 16u + 32u;
    if (total > (uint64_t)SIZE_MAX / 2u) {
        free(rle);
        Fail(err, err_cap, "Replay serialize: file too large.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    uint8_t *buf = malloc((size_t)total);
    if (!buf) {
        free(rle);
        Fail(err, err_cap, "Replay serialize: out of memory.");
        return KDC_REPLAY_ERR_OOM;
    }
    uint8_t *p = buf;
    memcpy(p + OFF_MAGIC, KDC_REPLAY_MAGIC, 4);
    Put32(p + OFF_VERSION, h->format_version);
    Put32(p + OFF_FLAGS, flags);
    Put64(p + OFF_CREATED, h->created_utc);
    p[OFF_MODE] = h->mode;
    p[OFF_COURSE] = h->course;
    p[OFF_HOLE] = h->hole;
    p[OFF_ABILITY] = h->starting_ability;
    p[OFF_CPU_DIFF] = h->cpu_difficulty;
    p[OFF_STROKE0] = (uint8_t)h->strokes[0];
    p[OFF_STROKE1] = (uint8_t)h->strokes[1];
    p[OFF_RESERVED] = 0;
    memcpy(p + OFF_ROM_SHA, h->rom_sha256, 32);
    memcpy(p + OFF_PACK_SHA, h->pack_sha256, 32);
    memset(p + OFF_PACK_ID, 0, 24);
    memcpy(p + OFF_PACK_ID, h->pack_id, FixedLen(h->pack_id, 23u));
    memset(p + OFF_BUILD, 0, 32);
    memcpy(p + OFF_BUILD, h->build_version, FixedLen(h->build_version, 31u));
    memset(p + OFF_GIT, 0, 64);
    memcpy(p + OFF_GIT, h->git_revision, FixedLen(h->git_revision, 63u));
    memset(p + OFF_PROFILE, 0, 32);
    memcpy(p + OFF_PROFILE, h->snapshot_profile, FixedLen(h->snapshot_profile, 31u));
    Put16(p + OFF_MODSET_LEN, (uint16_t)h->modset_len);
    Put16(p + OFF_SRAM_LEN, (uint16_t)h->sram_len);
    Put32(p + OFF_CP_RAW_LEN, h->checkpoint_raw_len);
    Put32(p + OFF_CP_STORED_LEN, stored_len);
    Put32(p + OFF_FRAME_COUNT, h->frame_count);
    Put16(p + OFF_DIGEST_COUNT, (uint16_t)h->digest_count);
    Put16(p + OFF_GHOST_COUNT, (uint16_t)h->ghost_sample_count);
    p += KDC_REPLAY_HEADER_SIZE;

    memcpy(p, r->modset, h->modset_len);
    p += h->modset_len;
    memcpy(p, r->initial_sram, h->sram_len);
    p += h->sram_len;
    if (compressed) {
        memcpy(p, rle, rle_size);
        p += rle_size;
    } else {
        memcpy(p, r->checkpoint, h->checkpoint_raw_len);
        p += h->checkpoint_raw_len;
    }
    free(rle);
    for (uint32_t i = 0; i < h->frame_count; ++i) {
        uint32_t v = r->inputs[i] & 0xffffffu;
        p[0] = (uint8_t)v;
        p[1] = (uint8_t)(v >> 8);
        p[2] = (uint8_t)(v >> 16);
        p += 3;
    }
    for (uint32_t i = 0; i < h->digest_count; ++i) {
        const KdcReplayDigestEntry *d = &r->digests[i];
        Put32(p + 0, d->frame);
        Put32(p + 4, d->kind);
        Put32(p + 8, d->master);
        Put32(p + 12, d->cpu);
        Put32(p + 16, d->wram);
        Put32(p + 20, d->apu);
        Put32(p + 24, d->ppu);
        Put32(p + 28, d->dma);
        Put32(p + 32, d->cart);
        p += 36;
    }
    for (uint32_t i = 0; i < h->ghost_sample_count; ++i) {
        const KdcReplayGhostSample *g = &r->ghost_samples[i];
        Put32(p + 0, g->frame);
        p[4] = g->player;
        p[5] = g->shot;
        p[6] = g->in_flight;
        p[7] = g->pad;
        Put16(p + 8, (uint16_t)g->u_q8);
        Put16(p + 10, (uint16_t)g->v_q8);
        Put16(p + 12, (uint16_t)g->z_q8);
        Put16(p + 14, g->hole_index);
        p += 16;
    }
    sha256_compute(buf, (size_t)total - 32u, p);
    *out_buf = buf;
    *out_size = (size_t)total;
    return KDC_REPLAY_OK;
}

/* ---- deserialization ----------------------------------------------------- */

KdcReplayStatus KdcReplayDeserialize(const uint8_t *buf, size_t size,
                                     KdcReplayData *out, char *err, size_t err_cap)
{
    if (!buf || !out) {
        Fail(err, err_cap, "Replay load: missing arguments.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    memset(out, 0, sizeof(*out));
    if (size < KDC_REPLAY_HEADER_SIZE + 32u) {
        Fail(err, err_cap, "Replay file is too small.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (memcmp(buf + OFF_MAGIC, KDC_REPLAY_MAGIC, 4) != 0) {
        Fail(err, err_cap, "Not a .kdcreplay file (bad magic).");
        return KDC_REPLAY_ERR_FORMAT;
    }
    KdcReplayHeader *h = &out->header;
    h->format_version = Get32(buf + OFF_VERSION);
    if (h->format_version != KDC_REPLAY_FORMAT_VERSION) {
        Failf(err, err_cap, "Unsupported replay format version %u.", h->format_version);
        return KDC_REPLAY_ERR_FORMAT;
    }
    h->flags = Get32(buf + OFF_FLAGS);
    if (h->flags & ~KDC_REPLAY_FLAG_KNOWN_MASK) {
        Fail(err, err_cap, "Replay uses unknown feature flags.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    h->created_utc = Get64(buf + OFF_CREATED);
    h->mode = buf[OFF_MODE];
    h->course = buf[OFF_COURSE];
    h->hole = buf[OFF_HOLE];
    h->starting_ability = buf[OFF_ABILITY];
    h->cpu_difficulty = buf[OFF_CPU_DIFF];
    h->strokes[0] = buf[OFF_STROKE0];
    h->strokes[1] = buf[OFF_STROKE1];
    if (buf[OFF_RESERVED] != 0) {
        Fail(err, err_cap, "Replay header reserved byte is not zero.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    memcpy(h->rom_sha256, buf + OFF_ROM_SHA, 32);
    memcpy(h->pack_sha256, buf + OFF_PACK_SHA, 32);
    memcpy(h->pack_id, buf + OFF_PACK_ID, 24);
    h->pack_id[23] = '\0';
    memcpy(h->build_version, buf + OFF_BUILD, 32);
    h->build_version[31] = '\0';
    memcpy(h->git_revision, buf + OFF_GIT, 64);
    h->git_revision[63] = '\0';
    memcpy(h->snapshot_profile, buf + OFF_PROFILE, 32);
    h->snapshot_profile[31] = '\0';
    h->modset_len = Get16(buf + OFF_MODSET_LEN);
    h->sram_len = Get16(buf + OFF_SRAM_LEN);
    h->checkpoint_raw_len = Get32(buf + OFF_CP_RAW_LEN);
    h->checkpoint_stored_len = Get32(buf + OFF_CP_STORED_LEN);
    h->frame_count = Get32(buf + OFF_FRAME_COUNT);
    h->digest_count = Get16(buf + OFF_DIGEST_COUNT);
    h->ghost_sample_count = Get16(buf + OFF_GHOST_COUNT);

    if (h->mode > KDC_REPLAY_MODE_EDITOR) {
        Fail(err, err_cap, "Replay mode is out of range.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (h->modset_len > KDC_REPLAY_MAX_MODSET) {
        Fail(err, err_cap, "Replay mod set is too long.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (h->sram_len != 0u && h->sram_len != KDC_REPLAY_MAX_SRAM) {
        Fail(err, err_cap, "Replay SRAM length must be 0 or 8192.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (!h->checkpoint_raw_len || h->checkpoint_raw_len > KDC_REPLAY_MAX_CHECKPOINT) {
        Fail(err, err_cap, "Replay checkpoint size is out of range.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (!h->checkpoint_stored_len || h->checkpoint_stored_len > KDC_REPLAY_MAX_CHECKPOINT * 2u) {
        Fail(err, err_cap, "Replay stored checkpoint size is out of range.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (!(h->flags & KDC_REPLAY_FLAG_COMPRESSED) && h->checkpoint_stored_len != h->checkpoint_raw_len) {
        Fail(err, err_cap, "Uncompressed replay checkpoint size mismatch.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (!h->frame_count || h->frame_count > KDC_REPLAY_MAX_FRAMES) {
        Fail(err, err_cap, "Replay input stream length is out of range.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (!h->digest_count || h->digest_count > KDC_REPLAY_MAX_DIGESTS) {
        Fail(err, err_cap, "Replay digest table length is out of range.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (h->ghost_sample_count > KDC_REPLAY_MAX_GHOST_SAMPLES) {
        Fail(err, err_cap, "Replay ghost table length is out of range.");
        return KDC_REPLAY_ERR_FORMAT;
    }

    /* Overflow-safe exact total byte count: every field is already bounded
     * above, so the sum cannot overflow uint64. */
    uint64_t total = (uint64_t)KDC_REPLAY_HEADER_SIZE + h->modset_len + h->sram_len +
                     h->checkpoint_stored_len + (uint64_t)h->frame_count * 3u +
                     (uint64_t)h->digest_count * 36u +
                     (uint64_t)h->ghost_sample_count * 16u + 32u;
    if ((uint64_t)size != total) {
        Fail(err, err_cap, "Replay file is truncated or has trailing bytes.");
        return KDC_REPLAY_ERR_FORMAT;
    }

    /* Integrity first: never allocate or decompress for a tampered file. */
    uint8_t expect[32];
    sha256_compute(buf, size - 32u, expect);
    if (memcmp(expect, buf + size - 32u, 32) != 0) {
        Fail(err, err_cap, "Replay file failed its SHA-256 integrity check (tampered or truncated).");
        return KDC_REPLAY_ERR_INTEGRITY;
    }
    memcpy(out->file_sha256, buf + size - 32u, 32);

    const uint8_t *p = buf + KDC_REPLAY_HEADER_SIZE;
    memcpy(out->modset, p, h->modset_len);
    out->modset[h->modset_len] = '\0';
    p += h->modset_len;
    memcpy(out->initial_sram, p, h->sram_len);
    p += h->sram_len;

    out->checkpoint = malloc(h->checkpoint_raw_len);
    out->inputs = malloc((size_t)h->frame_count * sizeof(uint32_t));
    out->digests = malloc((size_t)h->digest_count * sizeof(KdcReplayDigestEntry));
    out->ghost_samples = malloc((size_t)(h->ghost_sample_count ? h->ghost_sample_count : 1u) *
                                sizeof(KdcReplayGhostSample));
    if (!out->checkpoint || !out->inputs || !out->digests || !out->ghost_samples) {
        KdcReplayDataFree(out);
        Fail(err, err_cap, "Replay load: out of memory.");
        return KDC_REPLAY_ERR_OOM;
    }

    if (h->flags & KDC_REPLAY_FLAG_COMPRESSED) {
        size_t decoded = 0;
        if (!RleDecode(p, h->checkpoint_stored_len, out->checkpoint,
                       h->checkpoint_raw_len, &decoded)) {
            KdcReplayDataFree(out);
            Fail(err, err_cap, "Replay checkpoint compression stream is malformed.");
            return KDC_REPLAY_ERR_FORMAT;
        }
    } else {
        memcpy(out->checkpoint, p, h->checkpoint_raw_len);
    }
    p += h->checkpoint_stored_len;

    for (uint32_t i = 0; i < h->frame_count; ++i) {
        out->inputs[i] = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
        p += 3;
    }
    for (uint32_t i = 0; i < h->digest_count; ++i) {
        KdcReplayDigestEntry *d = &out->digests[i];
        d->frame = Get32(p + 0);
        d->kind = Get32(p + 4);
        d->master = Get32(p + 8);
        d->cpu = Get32(p + 12);
        d->wram = Get32(p + 16);
        d->apu = Get32(p + 20);
        d->ppu = Get32(p + 24);
        d->dma = Get32(p + 28);
        d->cart = Get32(p + 32);
        p += 36;
    }
    for (uint32_t i = 0; i < h->ghost_sample_count; ++i) {
        KdcReplayGhostSample *g = &out->ghost_samples[i];
        g->frame = Get32(p + 0);
        g->player = p[4];
        g->shot = p[5];
        g->in_flight = p[6];
        g->pad = p[7];
        g->u_q8 = (int16_t)Get16(p + 8);
        g->v_q8 = (int16_t)Get16(p + 10);
        g->z_q8 = (int16_t)Get16(p + 12);
        g->hole_index = Get16(p + 14);
        p += 16;
    }

    /* Digest table rules: first entry is the hole-start checkpoint digest at
     * frame 0; frames never exceed the input stream and never decrease. */
    if (out->digests[0].kind != KDC_REPLAY_DIGEST_START || out->digests[0].frame != 0u) {
        KdcReplayDataFree(out);
        Fail(err, err_cap, "Replay does not start with a START digest at frame 0.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    for (uint32_t i = 0; i < h->digest_count; ++i) {
        if (out->digests[i].frame > h->frame_count ||
            (i && out->digests[i].frame < out->digests[i - 1].frame) ||
            (out->digests[i].kind != KDC_REPLAY_DIGEST_START &&
             out->digests[i].kind != KDC_REPLAY_DIGEST_SCORECARD &&
             out->digests[i].kind != KDC_REPLAY_DIGEST_END)) {
            KdcReplayDataFree(out);
            Fail(err, err_cap, "Replay digest table is inconsistent.");
            return KDC_REPLAY_ERR_FORMAT;
        }
    }
    return KDC_REPLAY_OK;
}

/* ---- file operations ----------------------------------------------------- */

static bool FileExists(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    fclose(file);
    return true;
}

static bool WriteFileAtomic(const char *path, const uint8_t *data, size_t size,
                            char *err, size_t err_cap)
{
    char tmp[1100];
#ifdef _WIN32
    snprintf(tmp, sizeof(tmp), "%s.%lu.tmp", path, (unsigned long)GetCurrentProcessId());
#else
    snprintf(tmp, sizeof(tmp), "%s.%d.tmp", path, (int)getpid());
#endif
    FILE *file = fopen(tmp, "wb");
    if (!file) {
        Fail(err, err_cap, "Could not open temporary file for writing.");
        return false;
    }
    bool ok = fwrite(data, 1u, size, file) == size;
    if (fclose(file) != 0) ok = false;
    if (!ok) {
        remove(tmp);
        Fail(err, err_cap, "Could not write file completely.");
        return false;
    }
#ifdef _WIN32
    if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) {
        remove(tmp);
        Fail(err, err_cap, "Could not move file into place.");
        return false;
    }
#else
    if (rename(tmp, path) != 0) {
        remove(tmp);
        Fail(err, err_cap, "Could not move file into place.");
        return false;
    }
#endif
    return true;
}

static uint8_t *ReadWholeFile(const char *path, size_t *out_size)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    long len = ftell(file);
    if (len < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    uint8_t *buf = malloc((size_t)len ? (size_t)len : 1u);
    if (!buf) {
        fclose(file);
        return NULL;
    }
    bool ok = fread(buf, 1u, (size_t)len, file) == (size_t)len;
    fclose(file);
    if (!ok) {
        free(buf);
        return NULL;
    }
    *out_size = (size_t)len;
    return buf;
}

KdcReplayStatus KdcReplaySaveFile(const char *path, const KdcReplayData *r,
                                  bool allow_overwrite, char *err, size_t err_cap)
{
    if (!path || !*path) {
        Fail(err, err_cap, "Replay save: missing path.");
        return KDC_REPLAY_ERR_IO;
    }
    if (!allow_overwrite && FileExists(path)) {
        Fail(err, err_cap, "Replay file already exists; not overwriting.");
        return KDC_REPLAY_ERR_EXISTS;
    }
    uint8_t *buf = NULL;
    size_t size = 0;
    KdcReplayStatus status = KdcReplaySerialize(r, &buf, &size, err, err_cap);
    if (status != KDC_REPLAY_OK) return status;
    if (!WriteFileAtomic(path, buf, size, err, err_cap)) {
        free(buf);
        return KDC_REPLAY_ERR_IO;
    }
    free(buf);
    return KDC_REPLAY_OK;
}

KdcReplayStatus KdcReplayLoadFile(const char *path, KdcReplayData *out,
                                  char *err, size_t err_cap)
{
    size_t size = 0;
    uint8_t *buf = ReadWholeFile(path, &size);
    if (!buf) {
        Fail(err, err_cap, "Could not read replay file.");
        return KDC_REPLAY_ERR_IO;
    }
    KdcReplayStatus status = KdcReplayDeserialize(buf, size, out, err, err_cap);
    free(buf);
    return status;
}

KdcReplayStatus KdcReplayReadSummaryFile(const char *path, KdcReplayHeader *out_header,
                                         char *out_modset, size_t modset_cap,
                                         char *err, size_t err_cap)
{
    /* Full validation, including the SHA-256 trailer; the payload is then
     * discarded and only the header and mod set string are retained. */
    KdcReplayData data;
    KdcReplayStatus status = KdcReplayLoadFile(path, &data, err, err_cap);
    if (status != KDC_REPLAY_OK) return status;
    if (out_header) *out_header = data.header;
    if (out_modset && modset_cap) {
        snprintf(out_modset, modset_cap, "%s", data.modset);
    }
    KdcReplayDataFree(&data);
    return KDC_REPLAY_OK;
}

KdcReplayStatus KdcReplayCopyFileAtomic(const char *src_path, const char *dst_path,
                                        bool allow_overwrite, char *err, size_t err_cap)
{
    if (!allow_overwrite && FileExists(dst_path)) {
        Fail(err, err_cap, "Target file already exists; not overwriting.");
        return KDC_REPLAY_ERR_EXISTS;
    }
    size_t size = 0;
    uint8_t *buf = ReadWholeFile(src_path, &size);
    if (!buf) {
        Fail(err, err_cap, "Could not read source file.");
        return KDC_REPLAY_ERR_IO;
    }
    if (!WriteFileAtomic(dst_path, buf, size, err, err_cap)) {
        free(buf);
        return KDC_REPLAY_ERR_IO;
    }
    free(buf);
    return KDC_REPLAY_OK;
}

/* ---- compatibility ------------------------------------------------------- */

static bool HexEquals(const char *a, const char *b)
{
    if (!a || !b) return false;
    return strcmp(a, b) == 0;
}

KdcReplayStatus KdcReplayCheckCompatibility(const KdcReplayHeader *h, const char *modset,
                                            const KdcReplayEnv *env,
                                            char *err, size_t err_cap)
{
    if (!h || !env) {
        Fail(err, err_cap, "Replay compatibility check: missing arguments.");
        return KDC_REPLAY_ERR_INCOMPATIBLE;
    }
    if (memcmp(h->rom_sha256, env->rom_sha256, 32) != 0) {
        char have[65], want[65];
        KdcReplayFormatHexSha256(env->rom_sha256, have);
        KdcReplayFormatHexSha256(h->rom_sha256, want);
        if (err && err_cap)
            snprintf(err, err_cap, "Replay was recorded on a different ROM (want %.16s..., have %.16s...).",
                     want, have);
        return KDC_REPLAY_ERR_INCOMPATIBLE;
    }
    if (!HexEquals(h->build_version, env->build_version) ||
        !HexEquals(h->git_revision, env->git_revision)) {
        if (err && err_cap)
            snprintf(err, err_cap, "Replay was recorded on a different build (%s/%s, have %s/%s).",
                     h->build_version, h->git_revision,
                     env->build_version ? env->build_version : "?",
                     env->git_revision ? env->git_revision : "?");
        return KDC_REPLAY_ERR_INCOMPATIBLE;
    }
    if (!HexEquals(h->snapshot_profile, env->snapshot_profile ? env->snapshot_profile : "")) {
        if (err && err_cap)
            snprintf(err, err_cap, "Replay was recorded with a different snapshot guard profile (%s, have %s).",
                     h->snapshot_profile, env->snapshot_profile ? env->snapshot_profile : "(none)");
        return KDC_REPLAY_ERR_INCOMPATIBLE;
    }
    if (!HexEquals(modset ? modset : "", env->modset ? env->modset : "")) {
        if (err && err_cap)
            snprintf(err, err_cap, "Replay was recorded with a different enabled mod set.");
        return KDC_REPLAY_ERR_INCOMPATIBLE;
    }
    if ((h->flags & KDC_REPLAY_FLAG_HAS_PACK) && env->has_pack_hash &&
        !env->has_pack_hash(h->pack_sha256)) {
        if (err && err_cap) {
            char hex[65];
            KdcReplayFormatHexSha256(h->pack_sha256, hex);
            snprintf(err, err_cap, "Replay requires custom course pack %.16s... (id '%s'), which is not loaded.",
                     hex, h->pack_id);
        }
        return KDC_REPLAY_ERR_INCOMPATIBLE;
    }
    return KDC_REPLAY_OK;
}

/* ---- small helpers ------------------------------------------------------- */

bool KdcReplayParseHexSha256(const char *hex, uint8_t out[32])
{
    if (!hex || strlen(hex) != 64u) return false;
    for (unsigned i = 0; i < 32u; ++i) {
        unsigned value = 0;
        for (unsigned nibble = 0; nibble < 2u; ++nibble) {
            char c = hex[i * 2u + nibble];
            unsigned digit;
            if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') digit = (unsigned)(c - 'a') + 10u;
            else if (c >= 'A' && c <= 'F') digit = (unsigned)(c - 'A') + 10u;
            else return false;
            value = value * 16u + digit;
        }
        out[i] = (uint8_t)value;
    }
    return true;
}

void KdcReplayFormatHexSha256(const uint8_t hash[32], char out[65])
{
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 32u; ++i) {
        out[i * 2u] = digits[hash[i] >> 4];
        out[i * 2u + 1u] = digits[hash[i] & 15u];
    }
    out[64] = '\0';
}

const char *KdcReplayModeShortName(uint8_t mode)
{
    switch (mode) {
    case KDC_REPLAY_MODE_1P_NORMAL: return "1p";
    case KDC_REPLAY_MODE_1P_EXTRA: return "1px";
    case KDC_REPLAY_MODE_2P_NORMAL: return "2p";
    case KDC_REPLAY_MODE_2P_EXTRA: return "2px";
    case KDC_REPLAY_MODE_1P_VS_CPU: return "cpu";
    case KDC_REPLAY_MODE_PRACTICE_1P: return "prac";
    case KDC_REPLAY_MODE_PRACTICE_2P: return "prac2";
    case KDC_REPLAY_MODE_CUSTOM_PACK_1P: return "pack";
    case KDC_REPLAY_MODE_CUSTOM_PACK_2P: return "pack2";
    case KDC_REPLAY_MODE_EDITOR: return "edit";
    default: return "run";
    }
}

const char *KdcReplayDigestKindName(uint32_t kind)
{
    switch (kind) {
    case KDC_REPLAY_DIGEST_START: return "start";
    case KDC_REPLAY_DIGEST_SCORECARD: return "scorecard";
    case KDC_REPLAY_DIGEST_END: return "end";
    default: return "unknown";
    }
}

/* ---- PNG writer ----------------------------------------------------------
 * 8-bit truecolour PNG (colour type 2), zlib stream of stored DEFLATE
 * blocks. No filtering: every scanline starts with filter byte 0. */

static void Put32BE(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint32_t Adler32(const uint8_t *data, size_t size)
{
    uint32_t a = 1u, b = 0;
    while (size) {
        size_t chunk = size > 5552u ? 5552u : size;
        size -= chunk;
        while (chunk--) {
            a = (a + *data++) % 65521u;
            b = (b + a) % 65521u;
        }
    }
    return (b << 16) | a;
}

KdcReplayStatus KdcReplayWritePngArgb(const char *path, const uint8_t *argb, size_t pitch,
                                      int width, int height, bool allow_overwrite,
                                      char *err, size_t err_cap)
{
    if (!path || !*path || !argb || width < 1 || height < 1 || width > 32767 || height > 32767) {
        Fail(err, err_cap, "PNG export: invalid arguments.");
        return KDC_REPLAY_ERR_FORMAT;
    }
    if (!allow_overwrite && FileExists(path)) {
        Fail(err, err_cap, "PNG file already exists; not overwriting.");
        return KDC_REPLAY_ERR_EXISTS;
    }
    size_t raw_size = (size_t)height * (1u + (size_t)width * 3u);
    size_t blocks = (raw_size + 65534u) / 65535u;
    size_t zlib_size = 2u + raw_size + blocks * 5u + 4u;
    size_t idat_len = zlib_size;
    size_t total = 8u + (12u + 13u) + (12u + idat_len) + 12u;
    uint8_t *buf = malloc(total);
    if (!buf) {
        Fail(err, err_cap, "PNG export: out of memory.");
        return KDC_REPLAY_ERR_OOM;
    }
    uint8_t *p = buf;
    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    memcpy(p, signature, 8);
    p += 8;

    /* IHDR */
    Put32BE(p, 13u);
    memcpy(p + 4, "IHDR", 4);
    Put32BE(p + 8, (uint32_t)width);
    Put32BE(p + 12, (uint32_t)height);
    p[16] = 8; /* bit depth */
    p[17] = 2; /* truecolour */
    p[18] = 0; /* compression */
    p[19] = 0; /* filter */
    p[20] = 0; /* interlace */
    uint32_t crc = crc32_final(crc32_update(CRC32_INIT, p + 4, 4u + 13u));
    Put32BE(p + 21, crc);
    p += 12u + 13u;

    /* IDAT */
    Put32BE(p, (uint32_t)idat_len);
    memcpy(p + 4, "IDAT", 4);
    uint8_t *z = p + 8;
    z[0] = 0x78;
    z[1] = 0x01;
    size_t zpos = 2;
    size_t raw_done = 0;
    /* Build the filtered RGB image into the deflate stream block by block. */
    uint8_t *raw = malloc(raw_size ? raw_size : 1u);
    if (!raw) {
        free(buf);
        Fail(err, err_cap, "PNG export: out of memory.");
        return KDC_REPLAY_ERR_OOM;
    }
    size_t at = 0;
    for (int y = 0; y < height; ++y) {
        raw[at++] = 0; /* filter: none */
        const uint8_t *row = argb + (size_t)y * pitch;
        for (int x = 0; x < width; ++x) {
            raw[at++] = row[x * 4 + 2]; /* R from ARGB little-endian layout B,G,R,A bytes */
            raw[at++] = row[x * 4 + 1]; /* G */
            raw[at++] = row[x * 4 + 0]; /* B */
        }
    }
    while (raw_done < raw_size) {
        size_t chunk = raw_size - raw_done;
        if (chunk > 65535u) chunk = 65535u;
        bool last = raw_done + chunk == raw_size;
        z[zpos++] = last ? 1u : 0u;
        z[zpos++] = (uint8_t)chunk;
        z[zpos++] = (uint8_t)(chunk >> 8);
        z[zpos++] = (uint8_t)~chunk;
        z[zpos++] = (uint8_t)(~chunk >> 8);
        memcpy(z + zpos, raw + raw_done, chunk);
        zpos += chunk;
        raw_done += chunk;
    }
    uint32_t adler = Adler32(raw, raw_size);
    free(raw);
    Put32BE(z + zpos, adler);
    zpos += 4;
    crc = crc32_final(crc32_update(CRC32_INIT, p + 4, 4u + idat_len));
    Put32BE(p + 8 + idat_len, crc);
    p += 12u + idat_len;

    /* IEND */
    Put32BE(p, 0u);
    memcpy(p + 4, "IEND", 4);
    crc = crc32_final(crc32_update(CRC32_INIT, p + 4, 4u));
    Put32BE(p + 8, crc);
    p += 12;

    bool ok = WriteFileAtomic(path, buf, (size_t)(p - buf), err, err_cap);
    free(buf);
    if (!ok) return KDC_REPLAY_ERR_IO;
    return KDC_REPLAY_OK;
}
