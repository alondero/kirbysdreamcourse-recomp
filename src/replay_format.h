#ifndef KDC_REPLAY_FORMAT_H
#define KDC_REPLAY_FORMAT_H

/* Self-contained .kdcreplay container: serialization, integrity, atomic file
 * operations, compatibility checks and a pure-C PNG still writer.
 *
 * This module is ROM-free and host-independent: no SDL, no PPU, no SNES
 * globals. It depends only on the framework runner's sha256.h and crc32.h.
 * The exact byte layout is documented in docs/replays.md. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KDC_REPLAY_FORMAT_VERSION 1u

#define KDC_REPLAY_FLAG_COMPLETED   (1u << 0)
#define KDC_REPLAY_FLAG_HAS_PACK    (1u << 1)
#define KDC_REPLAY_FLAG_COMPRESSED  (1u << 2)
#define KDC_REPLAY_FLAG_COURSE_RUN  (1u << 3)
#define KDC_REPLAY_FLAG_TWO_PLAYER  (1u << 4)
/* Assists: the run was made with other rules than the original's (casual_rules.h), started
 * over with a quick retry, or was shown where a shot would go. */
#define KDC_REPLAY_FLAG_CASUAL       (1u << 5)
#define KDC_REPLAY_FLAG_HOLD_ABILITY (1u << 6)
#define KDC_REPLAY_FLAG_RETRIED      (1u << 7)
#define KDC_REPLAY_FLAG_TRUE_PREVIEW (1u << 8)
#define KDC_REPLAY_FLAG_CHARACTERS   (1u << 10)
/* Who the players were: KDC_RULE_CHARACTER_MASK of casual_rules.h, moved up. */
#define KDC_REPLAY_CHARACTER_SHIFT   7
#define KDC_REPLAY_CHARACTER_MASK    0x7800u
#define KDC_REPLAY_FLAG_ASSISTS      0x5e0u
/* Not an assist: the game's menu offered a retry, so it has one entry more. */
#define KDC_REPLAY_FLAG_RETRY_MENU   (1u << 9)
/* What was remarkable, for the browser: KDC_FEAT_* of career_stats.h and the most enemies in one shot. */
#define KDC_REPLAY_FEAT_SHIFT        16
#define KDC_REPLAY_FEAT_MASK         0x1f0000u
#define KDC_REPLAY_SWEEP_SHIFT       21
#define KDC_REPLAY_SWEEP_MASK        0x1e00000u
#define KDC_REPLAY_FLAG_KNOWN_MASK   0x1ff7fffu

enum {
    KDC_REPLAY_MODE_1P_NORMAL = 0,
    KDC_REPLAY_MODE_1P_EXTRA = 1,
    KDC_REPLAY_MODE_2P_NORMAL = 2,
    KDC_REPLAY_MODE_2P_EXTRA = 3,
    KDC_REPLAY_MODE_1P_VS_CPU = 4,
    KDC_REPLAY_MODE_PRACTICE_1P = 5,
    KDC_REPLAY_MODE_PRACTICE_2P = 6,
    KDC_REPLAY_MODE_CUSTOM_PACK_1P = 7,
    KDC_REPLAY_MODE_CUSTOM_PACK_2P = 8,
    KDC_REPLAY_MODE_EDITOR = 9,
};

enum {
    KDC_REPLAY_DIGEST_START = 1u,
    KDC_REPLAY_DIGEST_SCORECARD = 2u,
    KDC_REPLAY_DIGEST_END = 3u,
};

enum {
    KDC_REPLAY_MAX_MODSET = 1024u,
    KDC_REPLAY_MAX_SRAM = 8192u,
    KDC_REPLAY_MAX_CHECKPOINT = 2u * 1024u * 1024u,
    KDC_REPLAY_MAX_FRAMES = 108000u, /* 30 min @ 60 Hz */
    KDC_REPLAY_MAX_DIGESTS = 256u,
    KDC_REPLAY_MAX_GHOST_SAMPLES = 16384u,
};

/* Serialized little-endian, 36 bytes each. */
typedef struct {
    uint32_t frame, kind, master, cpu, wram, apu, ppu, dma, cart;
} KdcReplayDigestEntry;

/* Serialized little-endian, 16 bytes each. Positions are signed Q8.8 fixed
 * point of the live 16.16 ball position. */
typedef struct {
    uint32_t frame;
    uint8_t player, shot, in_flight, pad;
    int16_t u_q8, v_q8, z_q8;
    uint16_t hole_index;
} KdcReplayGhostSample;

typedef struct {
    uint32_t format_version, flags;
    uint64_t created_utc;
    uint8_t mode, course, hole, starting_ability, cpu_difficulty;
    uint16_t strokes[2];
    uint8_t rom_sha256[32];
    uint8_t pack_sha256[32];
    char pack_id[24];
    char build_version[32];
    char git_revision[64];
    char snapshot_profile[32];
    uint32_t modset_len, sram_len, checkpoint_raw_len, checkpoint_stored_len;
    uint32_t frame_count, digest_count, ghost_sample_count;
} KdcReplayHeader;

typedef struct {
    KdcReplayHeader header;
    char modset[KDC_REPLAY_MAX_MODSET + 1];
    uint8_t initial_sram[KDC_REPLAY_MAX_SRAM];
    uint8_t *checkpoint;       /* uncompressed, header.checkpoint_raw_len bytes */
    uint32_t *inputs;          /* header.frame_count entries, 24-bit P1 | (P2 << 12) */
    KdcReplayDigestEntry *digests;       /* header.digest_count entries */
    KdcReplayGhostSample *ghost_samples; /* header.ghost_sample_count entries */
    uint8_t file_sha256[32];
} KdcReplayData;

typedef enum {
    KDC_REPLAY_OK = 0,
    KDC_REPLAY_ERR_IO,
    KDC_REPLAY_ERR_EXISTS,
    KDC_REPLAY_ERR_FORMAT,
    KDC_REPLAY_ERR_INTEGRITY,
    KDC_REPLAY_ERR_INCOMPATIBLE,
    KDC_REPLAY_ERR_OOM,
} KdcReplayStatus;

/* Current runtime identity for compatibility checks. */
typedef struct {
    uint8_t rom_sha256[32];
    const char *build_version;
    const char *git_revision;
    const char *snapshot_profile;
    const char *modset;
    /* Optional; when NULL a required pack hash is not rejected. */
    bool (*has_pack_hash)(const uint8_t pack_sha256[32]);
} KdcReplayEnv;

void KdcReplayDataFree(KdcReplayData *r);

/* Serializes into a freshly allocated buffer (caller frees with free()). */
KdcReplayStatus KdcReplaySerialize(const KdcReplayData *r, uint8_t **out_buf,
                                   size_t *out_size, char *err, size_t err_cap);
KdcReplayStatus KdcReplayDeserialize(const uint8_t *buf, size_t size,
                                     KdcReplayData *out, char *err, size_t err_cap);

/* Validates the full file (integrity SHA-256 included) but retains only the
 * header and modset string; checkpoint/inputs are not loaded. */
KdcReplayStatus KdcReplayReadSummaryFile(const char *path, KdcReplayHeader *out_header,
                                         char *out_modset, size_t modset_cap,
                                         char *err, size_t err_cap);

/* Atomic write via <path>.<pid>.tmp + rename. When allow_overwrite is false
 * and the target exists, returns KDC_REPLAY_ERR_EXISTS without touching it. */
KdcReplayStatus KdcReplaySaveFile(const char *path, const KdcReplayData *r,
                                  bool allow_overwrite, char *err, size_t err_cap);
KdcReplayStatus KdcReplayLoadFile(const char *path, KdcReplayData *out,
                                  char *err, size_t err_cap);
KdcReplayStatus KdcReplayCopyFileAtomic(const char *src_path, const char *dst_path,
                                        bool allow_overwrite, char *err, size_t err_cap);

/* Checks in order: USA ROM SHA-256, build version & git revision, snapshot
 * guard profile, enabled mod set, pack content hash. Writes a clear
 * human-readable reason on mismatch. */
KdcReplayStatus KdcReplayCheckCompatibility(const KdcReplayHeader *h, const char *modset,
                                            const KdcReplayEnv *env,
                                            char *err, size_t err_cap);

bool KdcReplayParseHexSha256(const char *hex, uint8_t out[32]);
void KdcReplayFormatHexSha256(const uint8_t hash[32], char out[65]);
const char *KdcReplayModeShortName(uint8_t mode);
const char *KdcReplayDigestKindName(uint32_t kind);

/* Pure-C PNG writer: 8-bit RGB from an ARGB8888 source, stored zlib/DEFLATE
 * blocks, atomic temp+rename with the same overwrite guard. */
KdcReplayStatus KdcReplayWritePngArgb(const char *path, const uint8_t *argb, size_t pitch,
                                      int width, int height, bool allow_overwrite,
                                      char *err, size_t err_cap);

#endif /* KDC_REPLAY_FORMAT_H */
