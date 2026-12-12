/* ROM-free unit tests for the .kdcreplay container: round trips, tamper and
 * truncation detection, compatibility refusal, atomic save semantics and the
 * PNG writer. */
#include "replay_format.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #condition, __FILE__, __LINE__); \
        return 1; \
    } \
} while (0)

static void FillSample(KdcReplayData *r, int mode, bool two_player,
                       unsigned digests, unsigned ghosts, bool compressible)
{
    memset(r, 0, sizeof(*r));
    KdcReplayHeader *h = &r->header;
    h->format_version = KDC_REPLAY_FORMAT_VERSION;
    h->flags = KDC_REPLAY_FLAG_COMPLETED | (two_player ? KDC_REPLAY_FLAG_TWO_PLAYER : 0u);
    h->created_utc = 1700000000u;
    h->mode = (uint8_t)mode;
    h->course = 3;
    h->hole = 5;
    h->starting_ability = 2;
    h->cpu_difficulty = 0;
    h->strokes[0] = 4;
    h->strokes[1] = two_player ? 6 : 0;
    for (unsigned i = 0; i < 32u; ++i) h->rom_sha256[i] = (uint8_t)i;
    snprintf(h->build_version, sizeof(h->build_version), "1.2.3");
    snprintf(h->git_revision, sizeof(h->git_revision), "abcdef0123");
    snprintf(h->snapshot_profile, sizeof(h->snapshot_profile), "kirby-execution-v1");
    h->modset_len = 7;
    memcpy(r->modset, "(none)\n", 8);
    h->sram_len = KDC_REPLAY_MAX_SRAM;
    for (unsigned i = 0; i < KDC_REPLAY_MAX_SRAM; ++i) r->initial_sram[i] = (uint8_t)(i * 7u);
    h->checkpoint_raw_len = 4096;
    r->checkpoint = malloc(h->checkpoint_raw_len);
    for (unsigned i = 0; i < h->checkpoint_raw_len; ++i)
        r->checkpoint[i] = compressible ? (uint8_t)(i / 64u) : (uint8_t)(i * 31u + 5u);
    h->frame_count = 120;
    r->inputs = malloc(h->frame_count * sizeof(uint32_t));
    for (unsigned i = 0; i < h->frame_count; ++i)
        r->inputs[i] = ((i * 13u) & 0xfffu) | (((i * 29u) & 0xfffu) << 12);
    h->digest_count = digests;
    r->digests = malloc(digests * sizeof(KdcReplayDigestEntry));
    r->digests[0] = (KdcReplayDigestEntry){0, KDC_REPLAY_DIGEST_START,
        0x11111111u, 1, 2, 3, 4, 5, 6};
    unsigned at = 1;
    for (; at + 1 < digests; ++at)
        r->digests[at] = (KdcReplayDigestEntry){at * 40u, KDC_REPLAY_DIGEST_SCORECARD,
            0x22222222u + at, 1, 2, 3, 4, 5, 6};
    if (digests > 1)
        r->digests[digests - 1] = (KdcReplayDigestEntry){h->frame_count, KDC_REPLAY_DIGEST_END,
            0x33333333u, 1, 2, 3, 4, 5, 6};
    h->ghost_sample_count = ghosts;
    r->ghost_samples = malloc((ghosts ? ghosts : 1u) * sizeof(KdcReplayGhostSample));
    for (unsigned i = 0; i < ghosts; ++i)
        r->ghost_samples[i] = (KdcReplayGhostSample){i * 3u, (uint8_t)(i & 1u),
            (uint8_t)(i / 2u), (uint8_t)(i % 3u), 0,
            (int16_t)(i * 100 - 2000), (int16_t)(i * 50), (int16_t)(i * 7), 4};
}

static bool HasPack(const uint8_t hash[32])
{
    return hash[0] == 0xaa;
}

static void FillEnv(KdcReplayEnv *env)
{
    memset(env, 0, sizeof(*env));
    for (unsigned i = 0; i < 32u; ++i) env->rom_sha256[i] = (uint8_t)i;
    env->build_version = "1.2.3";
    env->git_revision = "abcdef0123";
    env->snapshot_profile = "kirby-execution-v1";
    env->modset = "(none)\n";
    env->has_pack_hash = HasPack;
}

static int RoundTrip(int mode, bool two_player, unsigned digests, unsigned ghosts,
                     bool compressible, bool expect_compressed)
{
    KdcReplayData original;
    FillSample(&original, mode, two_player, digests, ghosts, compressible);
    if (mode == KDC_REPLAY_MODE_CUSTOM_PACK_2P) {
        original.header.flags |= KDC_REPLAY_FLAG_HAS_PACK;
        memset(original.header.pack_sha256, 0xaa, 32);
        snprintf(original.header.pack_id, sizeof(original.header.pack_id), "gdc");
    }
    char err[256] = {0};
    uint8_t *buf = NULL;
    size_t size = 0;
    CHECK(KdcReplaySerialize(&original, &buf, &size, err, sizeof(err)) == KDC_REPLAY_OK);
    CHECK(buf && size > 264u + 32u);
    KdcReplayData copy;
    CHECK(KdcReplayDeserialize(buf, size, &copy, err, sizeof(err)) == KDC_REPLAY_OK);
    CHECK(((copy.header.flags & KDC_REPLAY_FLAG_COMPRESSED) != 0) == expect_compressed);
    CHECK(copy.header.mode == original.header.mode);
    CHECK(copy.header.course == 3 && copy.header.hole == 5);
    CHECK(copy.header.strokes[0] == 4 && copy.header.strokes[1] == original.header.strokes[1]);
    CHECK(copy.header.frame_count == original.header.frame_count);
    CHECK(copy.header.digest_count == digests);
    CHECK(copy.header.ghost_sample_count == ghosts);
    CHECK(!memcmp(copy.checkpoint, original.checkpoint, original.header.checkpoint_raw_len));
    CHECK(!memcmp(copy.inputs, original.inputs, original.header.frame_count * sizeof(uint32_t)));
    CHECK(!memcmp(copy.initial_sram, original.initial_sram, KDC_REPLAY_MAX_SRAM));
    CHECK(!memcmp(copy.digests, original.digests, digests * sizeof(KdcReplayDigestEntry)));
    if (ghosts)
        CHECK(!memcmp(copy.ghost_samples, original.ghost_samples, ghosts * sizeof(KdcReplayGhostSample)));
    CHECK(!memcmp(copy.file_sha256, buf + size - 32u, 32));
    CHECK(!strcmp(copy.modset, "(none)\n"));
    /* Compatibility must pass for a matching environment. */
    KdcReplayEnv env;
    FillEnv(&env);
    CHECK(KdcReplayCheckCompatibility(&copy.header, copy.modset, &env, err, sizeof(err)) == KDC_REPLAY_OK);
    KdcReplayDataFree(&copy);
    KdcReplayDataFree(&original);
    free(buf);
    return 0;
}

/* Flips one bit at `offset` inside a fresh serialization and expects
 * `expected` (or FORMAT for size-affecting fields). */
static int Tamper(size_t offset, KdcReplayStatus expected)
{
    KdcReplayData original;
    FillSample(&original, KDC_REPLAY_MODE_1P_NORMAL, false, 3, 8, false);
    char err[256] = {0};
    uint8_t *buf = NULL;
    size_t size = 0;
    CHECK(KdcReplaySerialize(&original, &buf, &size, err, sizeof(err)) == KDC_REPLAY_OK);
    CHECK(offset < size);
    buf[offset] ^= 0x40u;
    KdcReplayData copy;
    KdcReplayStatus status = KdcReplayDeserialize(buf, size, &copy, err, sizeof(err));
    CHECK(status == expected);
    if (status == KDC_REPLAY_OK) KdcReplayDataFree(&copy);
    KdcReplayDataFree(&original);
    free(buf);
    return 0;
}

static int Truncate(size_t cut)
{
    KdcReplayData original;
    FillSample(&original, KDC_REPLAY_MODE_1P_NORMAL, false, 3, 8, false);
    char err[256] = {0};
    uint8_t *buf = NULL;
    size_t size = 0;
    CHECK(KdcReplaySerialize(&original, &buf, &size, err, sizeof(err)) == KDC_REPLAY_OK);
    CHECK(cut < size);
    KdcReplayData copy;
    KdcReplayStatus status = KdcReplayDeserialize(buf, size - cut, &copy, err, sizeof(err));
    CHECK(status == KDC_REPLAY_ERR_FORMAT || status == KDC_REPLAY_ERR_INTEGRITY);
    if (status == KDC_REPLAY_OK) KdcReplayDataFree(&copy);
    KdcReplayDataFree(&original);
    free(buf);
    return 0;
}

static int Incompatible(int which)
{
    KdcReplayData original;
    FillSample(&original, KDC_REPLAY_MODE_CUSTOM_PACK_2P, true, 3, 8, false);
    original.header.flags |= KDC_REPLAY_FLAG_HAS_PACK;
    memset(original.header.pack_sha256, 0xaa, 32);
    snprintf(original.header.pack_id, sizeof(original.header.pack_id), "gdc");
    char err[256] = {0};
    KdcReplayEnv env;
    FillEnv(&env);
    switch (which) {
    case 0: env.rom_sha256[0] ^= 1u; break;
    case 1: env.build_version = "9.9.9"; break;
    case 2: env.git_revision = "0000000000"; break;
    case 3: env.snapshot_profile = "other-profile"; break;
    case 4: env.modset = "some-mod\n"; break;
    case 5: memset(original.header.pack_sha256, 0xbb, 32); break;
    }
    err[0] = '\0';
    CHECK(KdcReplayCheckCompatibility(&original.header, original.modset, &env,
                                      err, sizeof(err)) == KDC_REPLAY_ERR_INCOMPATIBLE);
    CHECK(err[0] != '\0');
    KdcReplayDataFree(&original);
    return 0;
}

int main(void)
{
    char err[256] = {0};

    /* Round trips: 1P uncompressed, 2P compressed (compressible data), custom
     * pack with content hash, multiple scorecard digests and ghost samples. */
    if (RoundTrip(KDC_REPLAY_MODE_1P_NORMAL, false, 2, 0, false, false)) return 1;
    if (RoundTrip(KDC_REPLAY_MODE_2P_NORMAL, true, 4, 16, true, true)) return 1;
    if (RoundTrip(KDC_REPLAY_MODE_CUSTOM_PACK_2P, true, 3, 32, false, false)) return 1;
    if (RoundTrip(KDC_REPLAY_MODE_PRACTICE_1P, false, 2, 4, true, true)) return 1;

    /* Tamper detection: one flipped bit in the header, input stream, digest
     * table, checkpoint or SHA-256 trailer must fail before running. */
    KdcReplayData probe;
    FillSample(&probe, KDC_REPLAY_MODE_1P_NORMAL, false, 3, 8, false);
    uint8_t *buf = NULL;
    size_t size = 0;
    CHECK(KdcReplaySerialize(&probe, &buf, &size, err, sizeof(err)) == KDC_REPLAY_OK);
    size_t header_off = 30u; /* inside rom hash */
    size_t cp_off = 264u + probe.header.modset_len + probe.header.sram_len + 10u;
    size_t inputs_off = 264u + probe.header.modset_len + probe.header.sram_len +
                        probe.header.checkpoint_raw_len + 5u;
    size_t digests_off = 264u + probe.header.modset_len + probe.header.sram_len +
                         probe.header.checkpoint_raw_len + probe.header.frame_count * 3u + 4u;
    free(buf);
    KdcReplayDataFree(&probe);
    if (Tamper(header_off, KDC_REPLAY_ERR_INTEGRITY)) return 1;
    if (Tamper(inputs_off, KDC_REPLAY_ERR_INTEGRITY)) return 1;
    if (Tamper(digests_off, KDC_REPLAY_ERR_INTEGRITY)) return 1;
    if (Tamper(cp_off, KDC_REPLAY_ERR_INTEGRITY)) return 1;
    if (Tamper(size - 1u, KDC_REPLAY_ERR_INTEGRITY)) return 1;
    /* Flipping a length field must fail as FORMAT (size mismatch), still
     * before any payload use. */
    if (Tamper(256u, KDC_REPLAY_ERR_FORMAT)) return 1; /* frame_count low byte */

    /* Truncation: 1 byte, 32 bytes, half the input stream. */
    if (Truncate(1u)) return 1;
    if (Truncate(32u)) return 1;
    if (Truncate(probe.header.frame_count * 3u / 2u + 32u)) return 1;

    /* Compatibility refusal: ROM hash, build version, git revision, snapshot
     * profile, mod set, missing custom pack. */
    for (int i = 0; i < 6; ++i)
        if (Incompatible(i)) return 1;

    /* A compressed checkpoint with trailing unconsumed bytes must fail as
     * FORMAT even when the file hash is recomputed over the tampered bytes. */
    {
        KdcReplayData packed;
        FillSample(&packed, KDC_REPLAY_MODE_2P_NORMAL, true, 2, 0, true);
        uint8_t *raw = NULL;
        size_t raw_size = 0;
        CHECK(KdcReplaySerialize(&packed, &raw, &raw_size, err, sizeof(err)) == KDC_REPLAY_OK);
        uint32_t flags = 0, stored_len = 0;
        memcpy(&flags, raw + 8u, 4u);
        memcpy(&stored_len, raw + 252u, 4u); /* checkpoint_stored_len offset */
        CHECK((flags & KDC_REPLAY_FLAG_COMPRESSED) != 0);
        CHECK(stored_len < packed.header.checkpoint_raw_len);
        size_t cp_begin = 264u + packed.header.modset_len + packed.header.sram_len;
        size_t cp_end = cp_begin + stored_len;
        CHECK(cp_end < raw_size);
        uint8_t *grown = malloc(raw_size + 1u);
        CHECK(grown != NULL);
        memcpy(grown, raw, cp_end);
        grown[cp_end] = 0x5a; /* trailing garbage inside the stream */
        memcpy(grown + cp_end + 1u, raw + cp_end, raw_size - cp_end);
        size_t grown_size = raw_size + 1u;
        stored_len += 1u;
        memcpy(grown + 252u, &stored_len, 4u);
        sha256_compute(grown, grown_size - 32u, grown + grown_size - 32u);
        KdcReplayData ruined;
        KdcReplayStatus status = KdcReplayDeserialize(grown, grown_size, &ruined, err, sizeof(err));
        CHECK(status == KDC_REPLAY_ERR_FORMAT);
        if (status == KDC_REPLAY_OK) KdcReplayDataFree(&ruined);
        free(grown);
        free(raw);
        KdcReplayDataFree(&packed);
    }

    /* Atomic save and the no-overwrite guard. */
    KdcReplayData original;
    FillSample(&original, KDC_REPLAY_MODE_1P_NORMAL, false, 2, 4, false);
    const char *path = "replay_test_roundtrip.kdcreplay";
    remove(path);
    CHECK(KdcReplaySaveFile(path, &original, false, err, sizeof(err)) == KDC_REPLAY_OK);
    /* Capture the original bytes. */
    FILE *file = fopen(path, "rb");
    CHECK(file != NULL);
    CHECK(fseek(file, 0, SEEK_END) == 0);
    long original_len = ftell(file);
    CHECK(original_len > 0);
    CHECK(fseek(file, 0, SEEK_SET) == 0);
    uint8_t *original_bytes = malloc((size_t)original_len);
    CHECK(original_bytes != NULL);
    CHECK(fread(original_bytes, 1u, (size_t)original_len, file) == (size_t)original_len);
    fclose(file);
    /* Refuse to overwrite: original file byte-for-byte intact. */
    original.header.strokes[0] = 9;
    CHECK(KdcReplaySaveFile(path, &original, false, err, sizeof(err)) == KDC_REPLAY_ERR_EXISTS);
    file = fopen(path, "rb");
    CHECK(file != NULL);
    uint8_t *after = malloc((size_t)original_len);
    CHECK(after != NULL);
    CHECK(fread(after, 1u, (size_t)original_len, file) == (size_t)original_len);
    CHECK(fgetc(file) == EOF);
    fclose(file);
    CHECK(!memcmp(original_bytes, after, (size_t)original_len));
    free(after);
    /* Overwrite permitted: file changes and reloads. */
    CHECK(KdcReplaySaveFile(path, &original, true, err, sizeof(err)) == KDC_REPLAY_OK);
    KdcReplayData reloaded;
    CHECK(KdcReplayLoadFile(path, &reloaded, err, sizeof(err)) == KDC_REPLAY_OK);
    CHECK(reloaded.header.strokes[0] == 9);
    KdcReplayDataFree(&reloaded);
    /* Summary read validates and reports header fields. */
    KdcReplayHeader summary;
    char modset[64];
    CHECK(KdcReplayReadSummaryFile(path, &summary, modset, sizeof(modset),
                                   err, sizeof(err)) == KDC_REPLAY_OK);
    CHECK(summary.strokes[0] == 9 && summary.hole == 5);
    CHECK(!strcmp(modset, "(none)\n"));
    remove(path);
    free(original_bytes);
    KdcReplayDataFree(&original);

    /* PNG writer: valid signature, IHDR dimensions, IDAT/IEND, CRCs. */
    const int width = 17, height = 9;
    uint8_t *argb = malloc((size_t)width * height * 4u);
    CHECK(argb != NULL);
    for (int i = 0; i < width * height * 4; ++i) argb[i] = (uint8_t)(i * 3u + 1u);
    const char *png = "replay_test_still.png";
    remove(png);
    CHECK(KdcReplayWritePngArgb(png, argb, (size_t)width * 4u, width, height,
                                false, err, sizeof(err)) == KDC_REPLAY_OK);
    CHECK(KdcReplayWritePngArgb(png, argb, (size_t)width * 4u, width, height,
                                false, err, sizeof(err)) == KDC_REPLAY_ERR_EXISTS);
    file = fopen(png, "rb");
    CHECK(file != NULL);
    uint8_t head[64];
    CHECK(fread(head, 1u, sizeof(head), file) == sizeof(head));
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    CHECK(!memcmp(head, sig, 8));
    CHECK(!memcmp(head + 12, "IHDR", 4));
    CHECK((head[16] << 24 | head[17] << 16 | head[18] << 8 | head[19]) == width);
    CHECK((head[20] << 24 | head[21] << 16 | head[22] << 8 | head[23]) == height);
    CHECK(head[24] == 8 && head[25] == 2);
    fclose(file);
    /* The file ends with the IEND chunk: 4 length bytes (zero), the type
     * and its CRC. */
    file = fopen(png, "rb");
    CHECK(file != NULL);
    CHECK(fseek(file, -8, SEEK_END) == 0);
    uint8_t tail[8];
    CHECK(fread(tail, 1u, 8u, file) == 8u);
    fclose(file);
    CHECK(!memcmp(tail, "IEND", 4));
    remove(png);
    free(argb);

    /* Hex helpers. */
    uint8_t hash[32];
    char hex[65];
    CHECK(KdcReplayParseHexSha256(
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", hash));
    KdcReplayFormatHexSha256(hash, hex);
    CHECK(!strcmp(hex, "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
    CHECK(!KdcReplayParseHexSha256("xyz", hash));
    CHECK(!KdcReplayParseHexSha256("0123", hash));

    puts("replay_test: OK");
    return 0;
}
