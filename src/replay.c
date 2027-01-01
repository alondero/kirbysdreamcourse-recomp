/* Runtime replay recording, playback, browsing, sharing and Practice ghost.
 *
 * Recording captures a hole-start snapshot through the ordinary guarded
 * save-state serializer, then one input word per frame. Playback restores
 * the checkpoint in a fresh or running process and feeds the recorded inputs
 * back, verifying partitioned simulation digests at the recorded checkpoints
 * -- a tampered or incompatible file is refused before it runs, and a
 * divergence stops at the exact frame naming the subsystem.
 *
 * Everything is inactive during netplay: rollback netplay owns the same
 * digest and snapshot machinery, and the two must never mix. */
#ifdef _WIN32
/* windows.h must precede the framework headers: including cpu_state.h first
 * makes winnt.h's extern-inline fiber accessors emit a strong definition in
 * this object, colliding with the one cpu_opponent.c legitimately owns. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
/* types.h re-defines FORCEINLINE for itself; keep the two definitions from
 * colliding in this translation unit. */
#undef FORCEINLINE
#endif

#include "replay.h"
#include "decomp_scene_memory.h"

#include "replay_format.h"
#include "casual_rules.h"
#include "hole_retry.h"
#include "career_stats.h"
#include "kdc_config.h"
#include "course_pack.h"
#include "course_view.h"
#include "course_orbit.h"
#include "course_sprites.h"
#include "cpu_opponent.h"
#include "dev_start.h"
#include "editor_course.h"
#include "game_rtl.h"
#include "hole_editor.h"
#include "launcher_settings.h"
#include "netplay.h"
#include "practice.h"

#include "common_rtl.h"
#include "cpu_state.h"
#include "sha256.h"
#include "snes/cart.h"
#include "flow_points.h"
#include "snes/snes.h"
#include "snes_osd.h"
#include "snes_overlay_draw.h"
#include "snes_state_digest.h"
#include "snesrecomp_rom_identity.h"

#if defined(SNESRECOMP_ENABLE_MODS)
#include "mod_runtime.h"
#endif

#ifndef __ANDROID__
#include "desktop/sdl_compat.h"
#include "config.h"
#include "host_api.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifndef SNES_GAME_VERSION
#define SNES_GAME_VERSION "dev"
#endif
#ifndef SNES_GAME_REVISION
#define SNES_GAME_REVISION "unknown"
#endif

extern Snes *g_snes;
extern uint8_t g_ram[0x20000];

/* ------------------------------------------------------------------ CLI -- */

static char cli_play_path[1024];
static char cli_record_path[1024];
static uint32_t cli_record_frame_cap;
static char cli_import_path[1024];
static char cli_dir[1024];
static bool cli_exit_on_end, cli_course, cli_overwrite, cli_list;
static bool cli_still;
static uint32_t cli_still_frame;
static char cli_still_path[1024];

static char tries_path[1024];
static void (*tries_kept)(const char *path, unsigned strokes, bool own_rules);

static void ReplayCliHelp(void)
{
    puts("Replays:\n"
         "  --replay-play PATH        Validate and play back a .kdcreplay\n"
         "  --replay-exit-on-end      Exit when --replay-play finishes (0 = verified)\n"
         "  --replay-record PATH      Record the next hole/course to PATH\n"
         "  --replay-record-frames N  Stop and save the recording after N frames\n"
         "  --replay-course           Record a full course instead of one hole\n"
         "  --replay-overwrite        Allow overwriting existing files\n"
         "  --replay-dir PATH         Replay library directory (default: replays)\n"
         "  --replay-still FRAME:PATH Export a PNG still at a playback frame\n"
         "  --replay-import PATH      Import a .kdcreplay into the library\n"
         "  --replay-list             List the replay library and exit");
}

int KdcReplayParseArgs(int *argc, char **argv)
{
    int write = 1;
    for (int read = 1; read < *argc; ++read) {
        const char *arg = argv[read];
        bool consumed = true;
        if (!strcmp(arg, "--replay-play") && read + 1 < *argc)
            snprintf(cli_play_path, sizeof(cli_play_path), "%s", argv[++read]);
        else if (!strcmp(arg, "--replay-exit-on-end"))
            cli_exit_on_end = true;
        else if (!strcmp(arg, "--replay-record") && read + 1 < *argc)
            snprintf(cli_record_path, sizeof(cli_record_path), "%s", argv[++read]);
        else if (!strcmp(arg, "--replay-record-frames") && read + 1 < *argc)
            cli_record_frame_cap = (uint32_t)strtoul(argv[++read], NULL, 10);
        else if (!strcmp(arg, "--replay-course"))
            cli_course = true;
        else if (!strcmp(arg, "--replay-overwrite"))
            cli_overwrite = true;
        else if (!strcmp(arg, "--replay-dir") && read + 1 < *argc)
            snprintf(cli_dir, sizeof(cli_dir), "%s", argv[++read]);
        else if (!strcmp(arg, "--replay-still") && read + 1 < *argc) {
            const char *spec = argv[++read];
            const char *colon = strchr(spec, ':');
            unsigned long frame = strtoul(spec, NULL, 10);
            /* Windows drive letters carry a colon at index 1; the frame
             * number precedes the separator, so scan past the digits. */
            if (!colon || colon == spec) {
                fprintf(stderr, "--replay-still expects FRAME:PATH\n");
                return -1;
            }
            cli_still = true;
            cli_still_frame = (uint32_t)frame;
            snprintf(cli_still_path, sizeof(cli_still_path), "%s", colon + 1);
        } else if (!strcmp(arg, "--replay-import") && read + 1 < *argc)
            snprintf(cli_import_path, sizeof(cli_import_path), "%s", argv[++read]);
        else if (!strcmp(arg, "--replay-list"))
            cli_list = true;
        else if (!strcmp(arg, "--replay-help")) {
            ReplayCliHelp();
            return 1;
        } else
            consumed = false;
        if (!consumed) argv[write++] = argv[read];
    }
    argv[write] = NULL;
    *argc = write;
    return 0;
}

/* ------------------------------------------------------------- identity -- */

static uint8_t rom_sha256[32];
static bool rom_sha256_set;

void KdcReplaySetRomInfo(const char *usa_rom_sha256_hex)
{
    if (usa_rom_sha256_hex && KdcReplayParseHexSha256(usa_rom_sha256_hex, rom_sha256)) {
        rom_sha256_set = true;
    }
}

static void EnsureRomInfo(void)
{
    if (!rom_sha256_set)
        rom_sha256_set = KdcReplayParseHexSha256(SNESRECOMP_ROM_EXPECTED_SHA256, rom_sha256);
}

static bool HasPackHash(const uint8_t hash[32]);

static void BuildCurrentEnv(KdcReplayEnv *env, char *modset_buf, size_t modset_cap)
{
    EnsureRomInfo();
    memset(env, 0, sizeof(*env));
    memcpy(env->rom_sha256, rom_sha256, 32);
    env->build_version = SNES_GAME_VERSION;
    env->git_revision = SNES_GAME_REVISION;
    env->snapshot_profile = KdcGameSnapshotIdentity();
#if defined(SNESRECOMP_ENABLE_MODS)
    if (modset_buf && modset_cap) {
        int len = snes_mod_runtime_effective_set_c(modset_buf, (uint32_t)modset_cap);
        if (len < 0 || (size_t)len >= modset_cap)
            snprintf(modset_buf, modset_cap, "(none)\n");
    }
#else
    if (modset_buf && modset_cap) snprintf(modset_buf, modset_cap, "(none)\n");
#endif
    env->modset = modset_buf;
    env->has_pack_hash = HasPackHash;
}

/* Hash of the hole being edited, wherever it lies on the canvas. */
static void EditorCellsHash(uint8_t out[32])
{
    static KdcHoleEditor hole;
    KdcEditorCrop(&kdc_editor, &hole);
    sha256_compute((const uint8_t *)hole.cells, sizeof(hole.cells), out);
}

static bool CustomCourseFileHash(uint8_t out[32])
{
    char path[1024];
    if (!KdcEditorCoursePatchPath(path, sizeof(path))) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool ok = false;
    if (fseek(file, 0, SEEK_END) == 0) {
        long len = ftell(file);
        if (len > 0 && fseek(file, 0, SEEK_SET) == 0) {
            uint8_t *bytes = malloc((size_t)len);
            if (bytes) {
                if (fread(bytes, 1u, (size_t)len, file) == (size_t)len) {
                    sha256_compute(bytes, (size_t)len, out);
                    ok = true;
                }
                free(bytes);
            }
        }
    }
    fclose(file);
    return ok;
}

static bool HasPackHash(const uint8_t hash[32])
{
    if (KdcCoursePackFindByHash(hash) >= 0) return true;
    uint8_t editor_hash[32];
    EditorCellsHash(editor_hash);
    if (!memcmp(editor_hash, hash, 32)) return true;
    if (CustomCourseFileHash(editor_hash) && !memcmp(editor_hash, hash, 32)) return true;
    return false;
}

/* --------------------------------------------------------------- digest -- */

static void ComputeDigest(KdcReplayDigestEntry *out, uint32_t frame, uint32_t kind)
{
    snes_state_digest_set_extra(KdcGameDigestExtra);
    SnesStateDigestParts parts;
    snes_state_digest_parts(&parts);
    snes_state_digest_set_extra(NULL);
    out->frame = frame;
    out->kind = kind;
    out->master = parts.master;
    out->cpu = parts.cpu;
    out->wram = parts.wram;
    out->apu = parts.apu;
    out->ppu = parts.ppu;
    out->dma = parts.dma;
    out->cart = parts.cart;
}

/* ----------------------------------------------------------- directories -- */

static const char *ReplayDir(void)
{
    return cli_dir[0] ? cli_dir : "replays";
}

static void EnsureDir(const char *path)
{
#ifdef _WIN32
    CreateDirectoryA(path, NULL);
#else
    mkdir(path, 0777);
#endif
}

/* -------------------------------------------------------------- recording -- */

static bool hook_hole_start, hook_hole_end, hook_score_commit;
static bool hook_scorecard_total, hook_title_return, hook_course_start;

static struct {
    bool loaded;
    bool attempted;        /* load tried this hole; do not rescan every frame */
    bool hole_active;      /* hole-start hook seen; course renders before it */
    KdcReplayData data;
    char path[1100];
    unsigned hole_elapsed;
    bool visible;
} ghost;

static struct {
    bool active;
    bool manual;             /* started with Ctrl+Shift+R rather than auto */
    bool completed;
    bool waiting_scorecard;
    unsigned scorecard_wait;
    KdcReplayData data;
    uint32_t frame_count;
    uint32_t inputs_cap, digests_cap, ghost_cap;
    uint32_t pending_input;
    bool have_input;
    /* Ghost sampling edge detection. */
    uint8_t last_in_flight;
    int16_t last_u, last_v, last_z;
} rec;

enum {
    PLAY_NONE,
    PLAY_STARTING,
    PLAY_ACTIVE,
    PLAY_PAUSED,
    PLAY_FINISHED,
    PLAY_MISMATCH,
};

static struct {
    int state;
    KdcReplayData data;
    uint32_t play_frame;
    int speed;               /* 0: 0.25x, 1: 0.5x, 2: 1x, 3: 2x, 4: 3x */
    unsigned slow_phase;
    unsigned digest_next;
    char message[256];
    bool pending_load;
    bool leave;              /* back to the game at the next frame */
    /* SRAM isolation. */
    uint8_t *sram_backup;
    int sram_size;
    char previous_root[96];
    bool sram_isolated;
    /* Still export. */
    bool still_pending;
    uint32_t still_frame;
    char still_path[1024];
    bool manual_still;
    bool step_once;
    uint32_t live_previous;
} play;

/* The game a replay interrupted, from the frame before it: watching never changes where the
 * player is. Kept from the start of the first replay until the viewer is left. */
static struct {
    uint8_t *state;
    size_t size;
    int pack, pack_course;   /* -1: none */
    bool held;
    bool browser, over_title;
    char path[1100];         /* the entry to choose again */
} before;

static bool snapshot_active, loading_snapshot;
static bool manual_armed;

static void GhostCacheInvalidate(void);
static void GhostTryLoad(void);
static void RunCliActions(void);
static void GhostFrameTick(void);

bool KdcReplaySnapshotActive(void) { return snapshot_active; }
bool KdcReplayLoadingSnapshot(void) { return loading_snapshot; }
bool KdcReplayIsRecording(void) { return rec.active; }
bool KdcReplayIsPlaying(void)
{
    return play.state != PLAY_NONE;
}

static void AbandonPlayback(void);

static void FreeRecording(void)
{
    KdcReplayDataFree(&rec.data);
    memset(&rec.data, 0, sizeof(rec.data));
    rec.active = false;
    rec.frame_count = 0;
    rec.inputs_cap = rec.digests_cap = rec.ghost_cap = 0;
    rec.have_input = false;
}

void KdcReplaySessionReset(void)
{
    /* A reset abandons any in-progress recording without saving: the hole
     * never completed, so there is nothing worth keeping. A playback that has
     * not begun is independent of resets: its checkpoint re-establishes
     * everything. One that is being watched ends. */
    if (before.state) AbandonPlayback();
    if (rec.active) {
        FreeRecording();
        snes_osd_push("Recording discarded (reset).", 2000);
    }
    hook_hole_start = hook_hole_end = hook_score_commit = false;
    hook_scorecard_total = hook_title_return = hook_course_start = false;
    manual_armed = false;
    GhostCacheInvalidate();
}

void KdcReplayHoleRestarted(void)
{
    /* What was recorded belongs to the abandoned attempt; the new one starts here. */
    if (rec.active) FreeRecording();
    hook_hole_start = true;
}

void KdcReplayStateLoaded(void)
{
    /* States have a folder of their own during a playback, so this one is of the replayed game,
     * which is not for the player to go on with: back to his own at the next frame. */
    if (before.state) play.leave = true;
    /* An ordinary save-state load invalidates any recording in progress:
     * the input stream no longer describes a contiguous run. */
    if (rec.active) {
        FreeRecording();
        snes_osd_push("Recording discarded (state load).", 2000);
    }
}

/* --------------------------------------------------------- pre-opcode hooks -- */

static void LeavePlayedHole(void);

static void Observe(CpuState *cpu, uint32_t pc)
{
    (void)cpu;
    switch (pc & 0x7fffff) {
    case KDC_SITE(KdcFlowNewGameReady): hook_course_start = true; break;
    case KDC_SITE(KdcFlowHoleLoaded): hook_hole_start = true; break;
    case KDC_SITE(KdcFlowHoleFinished):
        hook_hole_end = true;
        LeavePlayedHole();
        break;
    case KDC_SITE(KdcFlowScoreStored): hook_score_commit = true; break;
    case KDC_SITE(KdcFlowScorecardColumn): hook_scorecard_total = true; break;
    case KDC_SITE(KdcFlowEnterTitle): hook_title_return = true; break;
    }
}

void KdcReplayInitialize(void)
{
    static const uint32_t sites[] = {
        AT(KdcFlowNewGameReady), AT(KdcFlowHoleLoaded), AT(KdcFlowHoleFinished),
        AT(KdcFlowScoreStored), AT(KdcFlowScorecardColumn), AT(KdcFlowEnterTitle),
    };
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!KdcFlowOn(sites[i], Observe)) {
            fputs("Unable to register replay hooks\n", stderr);
            abort();
        }
}


/* ------------------------------------------------------------ mode detect -- */

static uint16_t W(unsigned address)
{
    return KdcReadWord(g_ram, address);
}

static uint8_t DetectMode(bool *two_player, int *cpu_difficulty)
{
    const KdcPracticeView *view = KdcPracticeCurrentView();
    bool multi = W(TWO_PLAYER) == 1;
    bool extra = W(EXTRA_COURSES) != 0;
    *two_player = multi;
    *cpu_difficulty = 0;
    if (kdc_editor_playing) return KDC_REPLAY_MODE_EDITOR;
    if (KdcCoursePackActiveIsExternal())
        return multi ? KDC_REPLAY_MODE_CUSTOM_PACK_2P : KDC_REPLAY_MODE_CUSTOM_PACK_1P;
    if (view->active && !view->cpu && !view->custom_match)
        return multi ? KDC_REPLAY_MODE_PRACTICE_2P : KDC_REPLAY_MODE_PRACTICE_1P;
    if (view->cpu) {
        *cpu_difficulty = view->cpu;
        return KDC_REPLAY_MODE_1P_VS_CPU;
    }
    if (multi) return extra ? KDC_REPLAY_MODE_2P_EXTRA : KDC_REPLAY_MODE_2P_NORMAL;
    return extra ? KDC_REPLAY_MODE_1P_EXTRA : KDC_REPLAY_MODE_1P_NORMAL;
}

/* ------------------------------------------------------------ recording -- */

static bool GrowInputs(void)
{
    if (rec.frame_count < rec.inputs_cap) return true;
    uint32_t next = rec.inputs_cap ? rec.inputs_cap * 2u : 1024u;
    if (next > KDC_REPLAY_MAX_FRAMES) next = KDC_REPLAY_MAX_FRAMES;
    if (next <= rec.inputs_cap) return false;
    uint32_t *grown = realloc(rec.data.inputs, next * sizeof(uint32_t));
    if (!grown) return false;
    rec.data.inputs = grown;
    rec.inputs_cap = next;
    return true;
}

static bool AppendDigest(uint32_t kind)
{
    KdcReplayHeader *h = &rec.data.header;
    if (h->digest_count >= KDC_REPLAY_MAX_DIGESTS) return false;
    if (h->digest_count >= rec.digests_cap) {
        uint32_t next = rec.digests_cap ? rec.digests_cap * 2u : 16u;
        KdcReplayDigestEntry *grown = realloc(rec.data.digests,
                                              next * sizeof(KdcReplayDigestEntry));
        if (!grown) return false;
        rec.data.digests = grown;
        rec.digests_cap = next;
    }
    KdcReplayDigestEntry *entry = &rec.data.digests[h->digest_count];
    ComputeDigest(entry, rec.frame_count, kind);
    /* Identical consecutive digests (both score hooks in one frame) collapse. */
    if (h->digest_count > 0) {
        KdcReplayDigestEntry *prev = &rec.data.digests[h->digest_count - 1];
        if (prev->frame == entry->frame && prev->kind == entry->kind)
            return true;
    }
    ++h->digest_count;
    return true;
}

static bool AppendGhostSample(void)
{
    KdcReplayHeader *h = &rec.data.header;
    if (!g_snes || !g_snes->ppu || !KdcIsCourse(g_snes->ppu)) return true;
    if (h->ghost_sample_count >= KDC_REPLAY_MAX_GHOST_SAMPLES) return true;
    unsigned player = W(TURN) & 1u;
    bool in_flight = W(LIVE_PLAYER) == 2;
    double u = (int16_t)W(X_CELL) + W(X_FRACTION) / 65536.0;
    double v = (int16_t)W(Y_CELL) + W(Y_FRACTION) / 65536.0;
    double z = (int16_t)W(Z_LEVEL) + W(Z_FRACTION) / 65536.0;
    int16_t uq = (int16_t)(u * 256.0), vq = (int16_t)(v * 256.0), zq = (int16_t)(z * 256.0);
    bool flight_edge = (uint8_t)in_flight != rec.last_in_flight;
    bool moved = uq != rec.last_u || vq != rec.last_v || zq != rec.last_z;
    bool emit = flight_edge ||
                (in_flight && (rec.frame_count % 2u) == 0) ||
                (!in_flight && moved && (rec.frame_count % 15u) == 0);
    if (!emit) {
        rec.last_in_flight = (uint8_t)in_flight;
        return true;
    }
    if (h->ghost_sample_count >= rec.ghost_cap) {
        uint32_t next = rec.ghost_cap ? rec.ghost_cap * 2u : 128u;
        KdcReplayGhostSample *grown = realloc(rec.data.ghost_samples,
                                              next * sizeof(KdcReplayGhostSample));
        if (!grown) return false;
        rec.data.ghost_samples = grown;
        rec.ghost_cap = next;
    }
    KdcReplayGhostSample *sample = &rec.data.ghost_samples[h->ghost_sample_count++];
    sample->frame = rec.frame_count;
    sample->player = (uint8_t)player;
    sample->shot = (uint8_t)(W(PLAYER_SHOT_NUMBER + 2u * player) & 0xffu);
    sample->in_flight = (uint8_t)in_flight;
    sample->pad = 0;
    sample->u_q8 = uq;
    sample->v_q8 = vq;
    sample->z_q8 = zq;
    sample->hole_index = (uint16_t)(W(HOLE) & 7u);
    rec.last_in_flight = (uint8_t)in_flight;
    rec.last_u = uq;
    rec.last_v = vq;
    rec.last_z = zq;
    return true;
}

static void FillReplayIdentity(KdcReplayHeader *h)
{
    char modset_buf[1024];
    KdcReplayEnv env;
    BuildCurrentEnv(&env, modset_buf, sizeof(modset_buf));
    h->format_version = KDC_REPLAY_FORMAT_VERSION;
    h->created_utc = (uint64_t)time(NULL);
    memcpy(h->rom_sha256, env.rom_sha256, 32);
    snprintf(h->build_version, sizeof(h->build_version), "%s",
             env.build_version ? env.build_version : "");
    snprintf(h->git_revision, sizeof(h->git_revision), "%s",
             env.git_revision ? env.git_revision : "");
    snprintf(h->snapshot_profile, sizeof(h->snapshot_profile), "%s",
             env.snapshot_profile ? env.snapshot_profile : "");
    h->modset_len = (uint32_t)strlen(modset_buf);
    if (h->modset_len > KDC_REPLAY_MAX_MODSET) h->modset_len = KDC_REPLAY_MAX_MODSET;
    memcpy(rec.data.modset, modset_buf, h->modset_len);
    rec.data.modset[h->modset_len] = '\0';
}

static bool StartRecording(void)
{
    if (!g_snes) return false;
    FreeRecording();
    rec.data.header = (KdcReplayHeader){0};
    KdcReplayHeader *h = &rec.data.header;
    bool two_player = false;
    int cpu_difficulty = 0;
    h->mode = DetectMode(&two_player, &cpu_difficulty);
    h->cpu_difficulty = (uint8_t)cpu_difficulty;
    if (two_player) h->flags |= KDC_REPLAY_FLAG_TWO_PLAYER;
    if (cli_course) h->flags |= KDC_REPLAY_FLAG_COURSE_RUN;
    if (KdcRules() & KDC_RULE_CASUAL) h->flags |= KDC_REPLAY_FLAG_CASUAL;
    if (KdcRules() & KDC_RULE_HOLD_ABILITY) h->flags |= KDC_REPLAY_FLAG_HOLD_ABILITY;
    if (KdcRules() & KDC_RULE_CHARACTERS)
        h->flags |= KDC_REPLAY_FLAG_CHARACTERS |
                    (KdcRules() & KDC_RULE_CHARACTER_MASK) << KDC_REPLAY_CHARACTER_SHIFT;
    if (KdcHoleRetryUsed()) h->flags |= KDC_REPLAY_FLAG_RETRIED;
    if (KdcHoleRetryInMenu()) h->flags |= KDC_REPLAY_FLAG_RETRY_MENU;
    if (KdcSettingsCurrent()->true_physics) h->flags |= KDC_REPLAY_FLAG_TRUE_PREVIEW;

    if (h->mode == KDC_REPLAY_MODE_EDITOR) {
        h->flags |= KDC_REPLAY_FLAG_HAS_PACK;
        EditorCellsHash(h->pack_sha256);
        snprintf(h->pack_id, sizeof(h->pack_id), "editor");
    } else if (KdcCoursePackActiveIsExternal()) {
        const KdcCoursePack *pack = KdcCoursePackActivePack();
        if (pack) {
            h->flags |= KDC_REPLAY_FLAG_HAS_PACK;
            memcpy(h->pack_sha256, pack->content_sha256, 32);
            snprintf(h->pack_id, sizeof(h->pack_id), "%s", pack->id);
        }
    }

    if (KdcCoursePackActiveIsExternal() && KdcCoursePackActivePack() &&
        KdcCoursePackActiveCourse()) {
        const KdcCoursePack *pack = KdcCoursePackActivePack();
        h->course = (uint8_t)(KdcCoursePackActiveCourse() - pack->courses) + 1u;
    } else {
        h->course = (uint8_t)((W(COURSE) & 7u) + 1u);
    }
    h->hole = (uint8_t)((W(HOLE) & 7u) + 1u);
    h->starting_ability = g_ram[PLAYER_ABILITY];

    if (g_sram && g_sram_size == (int)KDC_REPLAY_MAX_SRAM) {
        h->sram_len = KDC_REPLAY_MAX_SRAM;
        memcpy(rec.data.initial_sram, g_sram, KDC_REPLAY_MAX_SRAM);
    }

    /* Hole-start checkpoint through the ordinary guarded serializer. */
    snapshot_active = true;
    size_t capacity = RtlSaveSnapshotToMemory(NULL, 0);
    snapshot_active = false;
    if (!capacity) {
        fputs("Replay: snapshot capacity unavailable; not recording.\n", stderr);
        return false;
    }
    if (capacity > KDC_REPLAY_MAX_CHECKPOINT) {
        fputs("Replay: snapshot too large; not recording.\n", stderr);
        return false;
    }
    uint8_t *checkpoint = malloc(capacity);
    if (!checkpoint) return false;
    snapshot_active = true;
    size_t size = RtlSaveSnapshotToMemory(checkpoint, capacity);
    snapshot_active = false;
    if (!size) {
        free(checkpoint);
        fputs("Replay: could not capture hole-start checkpoint.\n", stderr);
        return false;
    }
    rec.data.checkpoint = checkpoint;
    h->checkpoint_raw_len = (uint32_t)size;

    FillReplayIdentity(h);
    rec.active = true;
    rec.frame_count = 0;
    rec.completed = false;
    rec.waiting_scorecard = false;
    rec.scorecard_wait = 0;
    rec.have_input = false;
    rec.last_in_flight = 0;
    rec.last_u = rec.last_v = rec.last_z = 0x7fff;
    /* The START digest describes the checkpoint state: frame 0, zero inputs. */
    if (!AppendDigest(KDC_REPLAY_DIGEST_START)) {
        FreeRecording();
        return false;
    }
    fprintf(stderr, "Replay: recording started (%s c%u h%u)\n",
            KdcReplayModeShortName(h->mode), h->course, h->hole);
    return true;
}

static void ReadStrokes(void)
{
    KdcReplayHeader *h = &rec.data.header;
    unsigned hole_index = W(HOLE) & 7u;
    unsigned p1 = W(SCORES + 2u * hole_index);
    if (p1) h->strokes[0] = (uint16_t)p1;
    if (h->flags & KDC_REPLAY_FLAG_TWO_PLAYER) {
        unsigned p2 = W(SCORES_PLAYER_2 + 2u * hole_index);
        if (p2) h->strokes[1] = (uint16_t)p2;
    }
}

static void ReadStrokesFallback(void)
{
    KdcReplayHeader *h = &rec.data.header;
    if (!h->strokes[0]) {
        unsigned val = W(PLAYER_SHOT_NUMBER);
        h->strokes[0] = (uint16_t)(val > 0 && val != 99u ? val - 1u : val);
    }
    if ((h->flags & KDC_REPLAY_FLAG_TWO_PLAYER) && !h->strokes[1]) {
        unsigned val = W(PLAYER_SHOT_NUMBER + PLAYER_2);
        h->strokes[1] = (uint16_t)(val > 0 && val != 99u ? val - 1u : val);
    }
}

static void EnsureEndDigest(void)
{
    KdcReplayHeader *h = &rec.data.header;
    if (h->digest_count > 0) {
        const KdcReplayDigestEntry *last = &rec.data.digests[h->digest_count - 1];
        if (last->kind == KDC_REPLAY_DIGEST_END && last->frame == rec.frame_count)
            return;
    }
    AppendDigest(KDC_REPLAY_DIGEST_END);
}

static void FinishRecording(bool save)
{
    if (!rec.active) return;
    if (!save) {
        FreeRecording();
        return;
    }
    EnsureEndDigest();
    if (rec.completed) rec.data.header.flags |= KDC_REPLAY_FLAG_COMPLETED;
    else rec.data.header.flags &= ~KDC_REPLAY_FLAG_COMPLETED;
    rec.data.header.frame_count = rec.frame_count;
    if (!rec.data.header.frame_count || !rec.data.inputs) {
        fputs("Replay: empty recording; not saved.\n", stderr);
        FreeRecording();
        return;
    }

    char err[256] = {0};
    KdcReplayStatus status;
    if (tries_path[0] && !cli_record_path[0]) {
        const KdcReplayHeader *h = &rec.data.header;
        if (rec.completed && h->strokes[0]) {
            EnsureDir("replays");
            status = KdcReplaySaveFile(tries_path, &rec.data, true, err, sizeof(err));
            if (status != KDC_REPLAY_OK) fprintf(stderr, "Replay: could not save: %s\n", err);
            if (tries_kept)
                tries_kept(status == KDC_REPLAY_OK ? tries_path : NULL, h->strokes[0],
                           (h->flags & (KDC_REPLAY_FLAG_CASUAL | KDC_REPLAY_FLAG_HOLD_ABILITY | KDC_REPLAY_FLAG_CHARACTERS)) != 0);
        }
        FreeRecording();
        return;
    }
    if (cli_record_path[0]) {
        status = KdcReplaySaveFile(cli_record_path, &rec.data, cli_overwrite, err, sizeof(err));
        if (status == KDC_REPLAY_ERR_EXISTS) {
            fprintf(stderr, "Replay: %s exists; use --replay-overwrite to replace it.\n",
                    cli_record_path);
            snes_osd_push("Replay file exists; not overwriting.", 3000);
        } else if (status != KDC_REPLAY_OK) {
            fprintf(stderr, "Replay: could not save: %s\n", err);
            snes_osd_push("Replay save failed.", 3000);
        } else {
            fprintf(stderr, "Replay: saved to %s\n", cli_record_path);
            snes_osd_push("Replay saved.", 2000);
        }
    } else {
        EnsureDir(ReplayDir());
        char path[1100];
        time_t now = time(NULL);
        struct tm stamp;
#ifdef _WIN32
        gmtime_s(&stamp, &now);
#else
        gmtime_r(&now, &stamp);
#endif
        char base[160];
        snprintf(base, sizeof(base), "%s-c%u-h%u-%04d%02d%02d-%02d%02d%02d",
                 KdcReplayModeShortName(rec.data.header.mode),
                 rec.data.header.course, rec.data.header.hole,
                 stamp.tm_year + 1900, stamp.tm_mon + 1, stamp.tm_mday,
                 stamp.tm_hour, stamp.tm_min, stamp.tm_sec);
        status = KDC_REPLAY_ERR_EXISTS;
        for (unsigned attempt = 0; attempt < 100u && status == KDC_REPLAY_ERR_EXISTS; ++attempt) {
            if (!attempt)
                snprintf(path, sizeof(path), "%s/%s.kdcreplay", ReplayDir(), base);
            else
                snprintf(path, sizeof(path), "%s/%s-%u.kdcreplay", ReplayDir(), base, attempt + 1u);
            status = KdcReplaySaveFile(path, &rec.data, false, err, sizeof(err));
        }
        if (status != KDC_REPLAY_OK) {
            fprintf(stderr, "Replay: could not save: %s\n", err);
            snes_osd_push("Replay save failed.", 3000);
        } else {
            fprintf(stderr, "Replay: saved to %s\n", path);
            snes_osd_push("Replay saved.", 2000);
        }
    }
    /* A command-line record target is a single-run affair: once the hole or
     * course is written the arm is spent, so later holes stay unrecorded. */
    cli_record_path[0] = '\0';
    bool was_completed = (rec.data.header.flags & KDC_REPLAY_FLAG_COMPLETED) != 0;
    uint8_t mode = rec.data.header.mode;
    FreeRecording();
    if (was_completed && KdcReplaysPracticeGhostEnabled() &&
        (mode == KDC_REPLAY_MODE_PRACTICE_1P || mode == KDC_REPLAY_MODE_PRACTICE_2P ||
         mode == KDC_REPLAY_MODE_CUSTOM_PACK_1P || mode == KDC_REPLAY_MODE_CUSTOM_PACK_2P ||
         mode == KDC_REPLAY_MODE_EDITOR))
        GhostCacheInvalidate();
}

/* --------------------------------------------------------- playback core -- */

static void PlaybackRestoreSram(void)
{
    if (!play.sram_isolated) return;
    if (play.sram_backup && g_sram && g_sram_size == play.sram_size)
        memcpy(g_sram, play.sram_backup, (size_t)play.sram_size);
    free(play.sram_backup);
    play.sram_backup = NULL;
    RtlSetSaveRoot(play.previous_root[0] ? play.previous_root : NULL);
    play.sram_isolated = false;
}

/* Practice left the recorded hole for the title at once, so the last frame is the same only when
 * the playback does too. */
static void LeavePlayedHole(void)
{
    const uint8_t mode = play.data.header.mode;
    if (play.state != PLAY_NONE && !play.pending_load &&
        (mode == KDC_REPLAY_MODE_PRACTICE_1P || mode == KDC_REPLAY_MODE_PRACTICE_2P || mode == KDC_REPLAY_MODE_EDITOR))
        KdcFlowRedirect(AT(KdcFlowEnterTitle));
}

static void PlaybackStop(void)
{
    PlaybackRestoreSram();
    KdcReplayDataFree(&play.data);
    KdcRulesPlayback(false, 0);
    KdcHoleRetryPlayback(false, false);
    play.state = PLAY_NONE;
    play.play_frame = 0;
    play.pending_load = false;
    play.manual_still = false;
}

static void BrowserBackTo(const char *path, bool over_title);

/* Before the first checkpoint, at a frame boundary. */
static bool SetGameAside(void)
{
    if (before.state) return true;
    snapshot_active = true;
    const size_t capacity = RtlSaveSnapshotToMemory(NULL, 0);
    before.state = capacity ? malloc(capacity) : NULL;
    before.size = before.state ? RtlSaveSnapshotToMemory(before.state, capacity) : 0;
    snapshot_active = false;
    if (!before.size) {
        free(before.state);
        before.state = NULL;
        return false;
    }
    KdcPracticeSetAside(true);
    return true;
}

static void RestorePack(void)
{
    KdcCoursePackClearActive();
    if (before.pack >= 0) KdcCoursePackSelect((unsigned)before.pack, (unsigned)before.pack_course);
}

/* The end of the viewer, at a frame boundary: back to exactly where the player was. */
static void TakeGameBack(void)
{
    const bool browser_was = before.browser, over_title = before.over_title, was = before.state != NULL;
    RestorePack();
    if (before.state) {
        snapshot_active = loading_snapshot = true;
        const bool ok = RtlLoadSnapshotFromMemory(before.state, before.size);
        loading_snapshot = snapshot_active = false;
        if (!ok) fputs("Replay: could not go back to the game before it\n", stderr);
        KdcPracticeSetAside(false);
        KdcOrbitReset();
        KdcResetSprites(g_snes ? g_snes->ppu : NULL);
        GhostCacheInvalidate();
    }
    PlaybackStop();
    char path[sizeof(before.path)];
    snprintf(path, sizeof(path), "%s", before.path);
    free(before.state);
    memset(&before, 0, sizeof(before));
    fputs(was ? "Replay: back to the game before it\n" : "Replay: closed\n", stderr);
    if (browser_was) BrowserBackTo(path, over_title);
}

/* A reset or a match has taken over the game: the viewer closes, and what was set aside for it is
 * no longer where the player is. A match has chosen its own course by then. */
static void AbandonPlayback(void)
{
    if (!KdcNetplayGated()) RestorePack();
    PlaybackStop();
    free(before.state);
    memset(&before, 0, sizeof(before));
    play.leave = false;
    fputs("Replay: closed, the game went elsewhere\n", stderr);
}

static bool PlaybackIsolateSram(void)
{
    if (play.sram_isolated) return true;  /* from the start once more */
    if (!g_sram || g_sram_size <= 0) return true; /* Nothing to protect. */
    uint8_t *copy = malloc((size_t)g_sram_size);
    if (!copy) return false;
    /* Persist live progress before touching anything, then hold the bytes
     * in memory: replay SRAM writes go to saves/replay and are dropped. */
    if (!RtlWriteSram()) {
        free(copy);
        return false;
    }
    memcpy(copy, g_sram, (size_t)g_sram_size);
    play.sram_backup = copy;
    play.sram_size = g_sram_size;
    snprintf(play.previous_root, sizeof(play.previous_root), "%s", RtlSaveRoot());
    EnsureDir("saves");
    RtlSetSaveRoot("saves/replay");
    EnsureDir("saves/replay");
    play.sram_isolated = true;
    return true;
}

static bool PlaybackLoadCheckpoint(char *err, size_t err_cap)
{
    if (!SetGameAside()) {
        snprintf(err, err_cap, "Could not set the running game aside for playback.");
        return false;
    }
    if (!PlaybackIsolateSram()) {
        snprintf(err, err_cap, "Could not isolate player SRAM for playback.");
        return false;
    }
    snapshot_active = true;
    loading_snapshot = true;
    bool ok = RtlLoadSnapshotFromMemory(play.data.checkpoint,
                                        play.data.header.checkpoint_raw_len);
    loading_snapshot = false;
    snapshot_active = false;
    if (!ok) {
        snprintf(err, err_cap, "Replay checkpoint failed to load.");
        PlaybackRestoreSram();
        return false;
    }
    KdcOrbitReset();
    KdcResetSprites(g_snes ? g_snes->ppu : NULL);
    /* Verify the START digest immediately: the checkpoint must reproduce
     * exactly before a single recorded input runs. */
    KdcReplayDigestEntry actual;
    ComputeDigest(&actual, 0, KDC_REPLAY_DIGEST_START);
    const KdcReplayDigestEntry *want = &play.data.digests[0];
    if (actual.master != want->master) {
        snprintf(err, err_cap,
                 "Replay checkpoint does not match its START digest (got %08x, want %08x).",
                 actual.master, want->master);
        PlaybackRestoreSram();
        return false;
    }
    return true;
}

static bool StartPlayback(const char *path, char *err, size_t err_cap)
{
    if (KdcNetplayGated()) {
        snprintf(err, err_cap, "Replays are disabled during netplay.");
        return false;
    }
    /* Looked at first, so that one that is refused changes nothing, in a viewer either. */
    KdcReplayData next;
    memset(&next, 0, sizeof(next));
    KdcReplayStatus status = KdcReplayLoadFile(path, &next, err, err_cap);
    if (status == KDC_REPLAY_OK) {
        char modset_buf[1024];
        KdcReplayEnv env;
        BuildCurrentEnv(&env, modset_buf, sizeof(modset_buf));
        status = KdcReplayCheckCompatibility(&next.header, next.modset, &env, err, err_cap);
    }
    if (status != KDC_REPLAY_OK) {
        KdcReplayDataFree(&next);
        return false;
    }
    if (play.state != PLAY_NONE) PlaybackStop();
    play.data = next;
    if (!before.held) {
        before.held = true;
        before.pack = before.pack_course = -1;
        const KdcCoursePack *pack = KdcCoursePackActivePack();
        for (unsigned i = 0; pack && i < KdcCoursePackCount(); ++i)
            if (KdcCoursePackGet(i) == pack && KdcCoursePackActiveCourse()) {
                before.pack = (int)i;
                before.pack_course = (int)(KdcCoursePackActiveCourse() - pack->courses);
            }
    }
    snprintf(before.path, sizeof(before.path), "%s", path);
    if ((play.data.header.flags & KDC_REPLAY_FLAG_HAS_PACK) &&
        play.data.header.mode != KDC_REPLAY_MODE_EDITOR) {
        int pack_idx = KdcCoursePackFindByHash(play.data.header.pack_sha256);
        if (pack_idx >= 0) {
            const KdcCoursePack *pack = KdcCoursePackGet((unsigned)pack_idx);
            if (pack && play.data.header.course >= 1 &&
                play.data.header.course <= pack->course_count)
                KdcCoursePackSelect((unsigned)pack_idx, play.data.header.course - 1u);
        }
    }
    play.leave = false;
    play.live_previous = 0xffffffu; /* what is held now is not for the player */
    play.speed = 2;
    play.slow_phase = 0;
    play.message[0] = '\0';
    play.still_pending = cli_still;
    play.still_frame = cli_still_frame;
    snprintf(play.still_path, sizeof(play.still_path), "%s", cli_still_path);
    play.manual_still = false;
    play.state = PLAY_STARTING;
    play.pending_load = true;
    fprintf(stderr, "Replay: playing %s\n", path);
    return true;
}

static void PlaybackMismatch(const KdcReplayDigestEntry *want,
                             const KdcReplayDigestEntry *actual)
{
    SnesStateDigestParts have = {
        .cpu = actual->cpu, .wram = actual->wram, .apu = actual->apu,
        .ppu = actual->ppu, .dma = actual->dma, .cart = actual->cart,
        .master = actual->master,
    };
    SnesStateDigestParts need = {
        .cpu = want->cpu, .wram = want->wram, .apu = want->apu,
        .ppu = want->ppu, .dma = want->dma, .cart = want->cart,
        .master = want->master,
    };
    unsigned part = snes_state_digest_first_diff(&have, &need);
    const char *name = snes_state_digest_part_name(part);
    uint32_t got = actual->master, expected = want->master;
    switch (part) {
    case SNES_DIGEST_PART_CPU: got = actual->cpu; expected = want->cpu; break;
    case SNES_DIGEST_PART_WRAM: got = actual->wram; expected = want->wram; break;
    case SNES_DIGEST_PART_APU: got = actual->apu; expected = want->apu; break;
    case SNES_DIGEST_PART_PPU: got = actual->ppu; expected = want->ppu; break;
    case SNES_DIGEST_PART_DMA: got = actual->dma; expected = want->dma; break;
    case SNES_DIGEST_PART_CART: got = actual->cart; expected = want->cart; break;
    default: break;
    }
    snprintf(play.message, sizeof(play.message),
             "MISMATCH AT FRAME %u (%s, %s: GOT %08X WANT %08X)",
             want->frame, KdcReplayDigestKindName(want->kind), name, got, expected);
    fprintf(stderr, "Replay: %s\n", play.message);
    play.state = PLAY_MISMATCH;
    if (cli_exit_on_end) {
        fflush(stderr);
        exit(1);
    }
}

static void PlaybackFinish(void)
{
    const KdcReplayHeader *h = &play.data.header;
    unsigned end_digest = 0;
    for (uint32_t i = 0; i < h->digest_count; ++i)
        if (play.data.digests[i].kind == KDC_REPLAY_DIGEST_END)
            end_digest = play.data.digests[i].master;
    fprintf(stderr, "Replay verified: mode=%s course=%u hole=%u frames=%u strokes=%u/%u completed=%d end_digest=%08x\n",
            KdcReplayModeShortName(h->mode), h->course, h->hole, h->frame_count,
            h->strokes[0], h->strokes[1],
            (h->flags & KDC_REPLAY_FLAG_COMPLETED) != 0, end_digest);
    play.state = PLAY_FINISHED;
    if (cli_exit_on_end && !play.still_pending) {
        fflush(stderr);
        exit(0);
    }
}

static void PlaybackFrameEnd(void)
{
    if (play.state != PLAY_ACTIVE) return;
    bool repause = play.step_once;
    play.step_once = false;
    ++play.play_frame;
    /* Verify every digest scheduled at this frame. */
    while (play.digest_next < play.data.header.digest_count) {
        const KdcReplayDigestEntry *entry = &play.data.digests[play.digest_next];
        if (entry->frame > play.play_frame) break;
        if (entry->frame == play.play_frame) {
            KdcReplayDigestEntry actual;
            ComputeDigest(&actual, play.play_frame, entry->kind);
            if (actual.master != entry->master || actual.cpu != entry->cpu ||
                actual.wram != entry->wram || actual.apu != entry->apu ||
                actual.ppu != entry->ppu || actual.dma != entry->dma ||
                actual.cart != entry->cart) {
                PlaybackMismatch(entry, &actual);
                return;
            }
        }
        ++play.digest_next;
    }
    if (play.still_pending && play.play_frame == play.still_frame) {
        /* DrawFrame/DrawHdFrame picks this up on this very frame. */
    }
    if (repause && play.state == PLAY_ACTIVE &&
        play.play_frame < play.data.header.frame_count)
        play.state = PLAY_PAUSED;
    if (play.play_frame >= play.data.header.frame_count && play.state == PLAY_ACTIVE)
        PlaybackFinish();
}

/* ---------------------------------------------------------------- frames -- */

static bool BrowserConsumeInput(uint32_t *inputs);
static bool BrowserActive(void);

int KdcReplayPlaybackSpeed(void)
{
    if ((play.state == PLAY_ACTIVE) && play.speed == 3) return 2;
    if ((play.state == PLAY_ACTIVE) && play.speed == 4) return 3;
    return 1;
}

bool KdcReplayFrameBegin(uint32_t *inputs, bool *handled_practice)
{
    *handled_practice = false;
    if (KdcNetplayGated()) {
        if (play.state != PLAY_NONE || before.held) AbandonPlayback();
        return true;
    }

    if (play.leave) {
        play.leave = false;
        TakeGameBack();
    }
    /* Apply a pending playback start at the frame boundary. */
    if (play.pending_load) {
        char err[256] = {0};
        play.pending_load = false;
        if (PlaybackLoadCheckpoint(err, sizeof(err))) {
            const uint32_t flags = play.data.header.flags;
            KdcRulesPlayback(true, (flags & KDC_REPLAY_FLAG_CASUAL ? KDC_RULE_CASUAL : 0) |
                                   (flags & KDC_REPLAY_FLAG_HOLD_ABILITY ? KDC_RULE_HOLD_ABILITY : 0) |
                                   (flags & KDC_REPLAY_FLAG_CHARACTERS ? KDC_RULE_CHARACTERS |
                                    (flags & KDC_REPLAY_CHARACTER_MASK) >> KDC_REPLAY_CHARACTER_SHIFT : 0));
            KdcHoleRetryPlayback(true, flags & KDC_REPLAY_FLAG_RETRY_MENU);
            play.state = PLAY_ACTIVE;
            play.play_frame = 0;
            play.digest_next = 1; /* digests[0] was verified with the checkpoint */
        } else {
            fprintf(stderr, "Replay: playback refused: %s\n", err);
            snes_osd_push("This replay can't be played here.", 3000);
            TakeGameBack();
            if (cli_exit_on_end) {
                fflush(stderr);
                exit(1);
            }
        }
    }

    /* What is held when the list or the viewer closes was meant for it, until it is let go. */
    static uint32_t swallowed;
    if (BrowserActive() || play.state != PLAY_NONE) swallowed = *inputs;
    else *inputs &= ~(swallowed &= *inputs);

    if (BrowserActive()) {
        *handled_practice = true;
        bool freeze = BrowserConsumeInput(inputs);
        *inputs = 0;
        return !freeze;
    }

    if (play.state == PLAY_ACTIVE || play.state == PLAY_PAUSED ||
        play.state == PLAY_FINISHED || play.state == PLAY_MISMATCH) {
        /* The live pad belongs to the playback controls, never the guest:
         * sample edges before substituting the recorded input stream. */
        uint32_t live = *inputs & 0xffffffu;
        uint32_t pressed = live & ~play.live_previous;
        play.live_previous = live;
        bool ended = play.state == PLAY_FINISHED || play.state == PLAY_MISMATCH;
        if ((pressed & SNES_PAD_A) && ended) play.pending_load = true; /* once more */
        else if (pressed & SNES_PAD_A)
            play.state = play.state == PLAY_ACTIVE ? PLAY_PAUSED : PLAY_ACTIVE;
        if ((pressed & SNES_PAD_X) && play.state == PLAY_PAUSED) {
            play.state = PLAY_ACTIVE;
            play.step_once = true;
        }
        if (pressed & SNES_PAD_L) { if (play.speed > 0) --play.speed; }
        if (pressed & SNES_PAD_R) { if (play.speed < 4) ++play.speed; }
        if (pressed & SNES_PAD_Y) {
            play.manual_still = true;
            play.still_pending = true;
            play.still_frame = play.play_frame;
            snprintf(play.still_path, sizeof(play.still_path), "replay-still.png");
        }
        if (pressed & SNES_PAD_B) {
            play.leave = true;
            return false;
        }
        *handled_practice = true;
        if (play.state == PLAY_PAUSED || ended) return false;
        /* Slow-motion speeds freeze the guest on a fraction of frames. */
        if (play.speed == 0 && (play.slow_phase++ % 4u) != 0) return false;
        if (play.speed == 1 && (play.slow_phase++ % 2u) != 0) return false;
        if (play.play_frame < play.data.header.frame_count)
            *inputs = play.data.inputs[play.play_frame] & 0xffffffu;
        else
            *inputs = 0;
        return true;
    }
    play.live_previous = 0;
    return true;
}

void KdcReplayRecordInput(uint32_t inputs)
{
    rec.pending_input = inputs & 0xffffffu;
    rec.have_input = true;
}

static bool RecordingArmed(void)
{
    return tries_path[0] || KdcReplaysAutoRecordEnabled() || manual_armed || cli_record_path[0];
}

static void RecordingFrameEnd(void)
{
    if (play.state != PLAY_NONE) return;  /* a recording goes on where the replay interrupted it */
    if (!rec.active) {
        if (hook_hole_start && RecordingArmed() && !KdcNetplayGated())
            (void)StartRecording();
        return;
    }

    /* Course-run continuation: a new hole starting mid-recording does not
     * restart the recording when --replay-course is active. Single-hole
     * recordings would already have finished. */

    /* Append this frame's input. The start frame itself is skipped because
     * the snapshot already contains it (frame 0 is the next frame). */
    if (!hook_hole_start || rec.frame_count > 0) {
        if (rec.have_input && rec.frame_count < KDC_REPLAY_MAX_FRAMES) {
            if (GrowInputs()) {
                rec.data.inputs[rec.frame_count++] = rec.pending_input;
                rec.data.header.frame_count = rec.frame_count;
            }
        }
        if (rec.have_input &&
            (rec.frame_count >= KDC_REPLAY_MAX_FRAMES ||
             (cli_record_frame_cap && rec.frame_count >= cli_record_frame_cap))) {
            /* Reached the 30-minute cap: finalize whatever we have. */
            fputs("Replay: frame cap reached; finishing recording.\n", stderr);
            FinishRecording(true);
            return;
        }
    }
    rec.have_input = false;

    (void)AppendGhostSample();

    bool scored = hook_score_commit || hook_scorecard_total;
    if (scored) {
        ReadStrokes();
        (void)AppendDigest(KDC_REPLAY_DIGEST_SCORECARD);
        bool single_hole = !(rec.data.header.flags & KDC_REPLAY_FLAG_COURSE_RUN);
        if (single_hole && rec.waiting_scorecard) {
            FinishRecording(true);
            return;
        }
    }
    if (hook_hole_end) {
        rec.completed = true;
        int foes;
        const unsigned feats = KdcCareerFeats(&foes);
        if (feats)
            rec.data.header.flags |= feats << KDC_REPLAY_FEAT_SHIFT |
                                     (uint32_t)(foes < 15 ? foes : 15) << KDC_REPLAY_SWEEP_SHIFT;
        ReadStrokesFallback();
        uint8_t mode = rec.data.header.mode;
        if (mode == KDC_REPLAY_MODE_PRACTICE_1P || mode == KDC_REPLAY_MODE_PRACTICE_2P ||
            mode == KDC_REPLAY_MODE_EDITOR) {
            /* Practice and the editor redirect straight back to their menus;
             * there is no scorecard to wait for. */
            FinishRecording(true);
            return;
        }
        if (!(rec.data.header.flags & KDC_REPLAY_FLAG_COURSE_RUN))
            rec.waiting_scorecard = true;
    }
    if (rec.waiting_scorecard) {
        /* Some modes can skip the scorecard hooks entirely; never lose the
         * recording to a missing commit. */
        if (++rec.scorecard_wait >= 600u || scored) {
            if (!scored) ReadStrokesFallback();
            if (!scored) {
                FinishRecording(true);
                return;
            }
        }
    }
    if (hook_title_return) {
        /* Exiting early or finishing hole 8 returns to the title; either
         * way the run ends here. */
        ReadStrokesFallback();
        FinishRecording(true);
        return;
    }
}

static void GhostFrameTick(void)
{
    /* Practice ghost: load the matching personal best when a practice hole
     * begins, then animate along the recorded timeline. */
    const KdcPracticeView *view = KdcPracticeCurrentView();
    if (play.state != PLAY_NONE || !view->active || view->cpu) {
        if (ghost.loaded || ghost.attempted || ghost.hole_active) GhostCacheInvalidate();
        ghost.visible = false;
        return;
    }
    if (hook_hole_start) {
        /* A new hole (or a restart of the same hole) starts the timeline
         * over and retries the disk scan once. The course can render before
         * this hook fires, so loading is gated on it to avoid scanning twice.
         * Tracked even while the ghost is off so a mid-hole toggle on knows
         * the hole has already started. */
        GhostCacheInvalidate();
        ghost.hole_active = true;
    }
    if (!KdcReplaysPracticeGhostEnabled()) return;
    ghost.visible = true;
    if (ghost.hole_active && g_snes && g_snes->ppu && KdcIsCourse(g_snes->ppu)) {
        if (!ghost.loaded && !ghost.attempted) {
            ghost.attempted = true;
            GhostTryLoad();
        } else if (ghost.loaded) {
            ++ghost.hole_elapsed;
        }
    }
}

void KdcReplayFrameEnd(void)
{
    RunCliActions();
    GhostFrameTick();
    if (KdcNetplayGated()) {
        hook_hole_start = hook_hole_end = hook_score_commit = false;
        hook_scorecard_total = hook_title_return = hook_course_start = false;
        return;
    }
    RecordingFrameEnd();
    PlaybackFrameEnd();
    hook_hole_start = hook_hole_end = hook_score_commit = false;
    hook_scorecard_total = hook_title_return = hook_course_start = false;
}

/* ------------------------------------------------------------- host input -- */

static bool StartPlaybackOrToast(const char *path)
{
    char err[256] = {0};
    if (StartPlayback(path, err, sizeof(err))) return true;
    fprintf(stderr, "Replay: %s\n", err);
    snes_osd_push(err, 3500);
    return false;
}

void KdcReplayToggleRecord(void)
{
    if (KdcNetplayGated()) {
        snes_osd_push("Replays are disabled during netplay.", 2500);
        return;
    }
    if (rec.active) {
        /* Manual stop saves whatever has been recorded so far. */
        snes_osd_push("Recording stopped; saving replay.", 2000);
        FinishRecording(true);
        manual_armed = false;
        return;
    }
    manual_armed = !manual_armed;
    snes_osd_push(manual_armed ? "Will record the next hole." : "Recording disarmed.", 2000);
}

/* ------------------------------------------------------------ ghost cache -- */


static void GhostCacheInvalidate(void)
{
    if (ghost.loaded) KdcReplayDataFree(&ghost.data);
    bool keep_visible = ghost.visible;
    memset(&ghost, 0, sizeof(ghost));
    ghost.visible = keep_visible;
}

bool KdcReplayGhostVisible(void)
{
    const KdcPracticeView *view = KdcPracticeCurrentView();
    return ghost.visible && ghost.loaded && play.state == PLAY_NONE &&
           view->active && !view->cpu &&
           !KdcNetplayGated() && KdcReplaysPracticeGhostEnabled();
}

const KdcReplayData *KdcReplayGhostData(void)
{
    return ghost.loaded ? &ghost.data : NULL;
}

unsigned KdcReplayGhostElapsed(void)
{
    return ghost.hole_elapsed;
}

void KdcReplayToggleGhost(void)
{
    bool enabled = !KdcReplaysPracticeGhostEnabled();
    KdcReplaysSetPracticeGhostEnabled(enabled);
    ghost.visible = enabled;
    if (enabled) ghost.hole_elapsed = 0;
    snes_osd_push(enabled ? "Practice ghost ON (recorded, not live)." :
                  "Practice ghost OFF.", 2000);
    if (!enabled) {
        /* Keep the hole-start flag so toggling back on mid-hole reloads
         * immediately instead of waiting for a restart. */
        bool was_active = ghost.hole_active;
        GhostCacheInvalidate();
        ghost.hole_active = was_active;
    }
}

/* Scan support is shared with the browser; see replay_browser below. */
static bool ScanReplayBest(const char *want_mode_path, uint8_t mode, unsigned course,
                           unsigned hole, const uint8_t *pack_hash, char *out_path,
                           size_t out_cap, uint16_t *out_strokes);

static void GhostTryLoad(void)
{
    if (!KdcReplaysPracticeGhostEnabled() || !ghost.visible) return;
    const KdcPracticeView *view = KdcPracticeCurrentView();
    if (!view->active || view->cpu) return;
    bool two_player = false;
    int cpu_difficulty = 0;
    uint8_t mode = DetectMode(&two_player, &cpu_difficulty);
    unsigned course;
    if (KdcCoursePackActiveIsExternal() && KdcCoursePackActivePack() &&
        KdcCoursePackActiveCourse()) {
        const KdcCoursePack *pack = KdcCoursePackActivePack();
        course = (unsigned)(KdcCoursePackActiveCourse() - pack->courses) + 1u;
    } else {
        course = (W(COURSE) & 7u) + 1u;
    }
    unsigned hole = (W(HOLE) & 7u) + 1u;
    uint8_t zero[32] = {0};
    uint8_t pack_hash_storage[32] = {0};
    const uint8_t *pack_hash = zero;
    if (mode == KDC_REPLAY_MODE_EDITOR) {
        EditorCellsHash(pack_hash_storage);
        pack_hash = pack_hash_storage;
    } else if (KdcCoursePackActiveIsExternal() && KdcCoursePackActivePack()) {
        memcpy(pack_hash_storage, KdcCoursePackActivePack()->content_sha256, 32);
        pack_hash = pack_hash_storage;
    }
    char path[1100] = {0};
    uint16_t strokes = 0;
    if (!ScanReplayBest(NULL, mode, course, hole, pack_hash, path, sizeof(path), &strokes))
        return;
    bool was_active = ghost.hole_active;
    GhostCacheInvalidate();
    ghost.hole_active = was_active;
    ghost.attempted = true;
    ghost.visible = true;
    if (KdcReplayLoadFile(path, &ghost.data, NULL, 0) == KDC_REPLAY_OK) {
        ghost.loaded = true;
        ghost.hole_elapsed = 0;
        snprintf(ghost.path, sizeof(ghost.path), "%s", path);
        fprintf(stderr, "Replay: practice ghost loaded (%u strokes) from %s\n", strokes, path);
    }
}

/* ------------------------------------------------------------- browser -- */

typedef struct {
    char path[1100];
    char filename[280];
    KdcReplayHeader header;
    bool valid, compatible, is_proof, is_personal_best;
    char error[96];
} ReplayEntry;

static struct {
    bool open;
    bool over_title;
    bool importing;        /* file-picker sub-view */
    bool confirming;       /* overwrite confirmation modal */
    int confirm_action;    /* 1: export, 2: import, 3: attach */
    ReplayEntry *entries;
    size_t count, cap;
    int selected;
    int scroll;
    char status[160];
    uint32_t previous_input;
    bool dirty;            /* rescan needed */
    /* Import picker listing. */
    char import_dir[1100];
} browser;

enum { CONFIRM_EXPORT = 1, CONFIRM_IMPORT = 2, CONFIRM_ATTACH = 3 };

bool KdcReplayBrowserOpen(void) { return browser.open; }
static bool BrowserActive(void) { return browser.open && !KdcNetplayGated(); }

static bool HasSuffix(const char *name, const char *suffix)
{
    size_t nl = strlen(name), sl = strlen(suffix);
    if (nl < sl) return false;
    return strcmp(name + nl - sl, suffix) == 0;
}

static bool PushEntry(ReplayEntry **list, size_t *count, size_t *cap)
{
    if (*count >= *cap) {
        size_t next = *cap ? *cap * 2u : 32u;
        ReplayEntry *grown = realloc(*list, next * sizeof(*grown));
        if (!grown) return false;
        *list = grown;
        *cap = next;
    }
    memset(&(*list)[(*count)++], 0, sizeof(ReplayEntry));
    return true;
}

static void ScanOneReplay(const char *path, const char *filename, bool is_proof)
{
    KdcReplayHeader header;
    char modset[1024];
    char err[160] = {0};
    KdcReplayStatus status = KdcReplayReadSummaryFile(path, &header, modset, sizeof(modset),
                                                      err, sizeof(err));
    if (!PushEntry(&browser.entries, &browser.count, &browser.cap)) return;
    ReplayEntry *entry = &browser.entries[browser.count - 1];
    snprintf(entry->path, sizeof(entry->path), "%s", path);
    snprintf(entry->filename, sizeof(entry->filename), "%s", filename);
    entry->is_proof = is_proof;
    entry->header = header;
    entry->valid = status == KDC_REPLAY_OK;
    if (!entry->valid) {
        snprintf(entry->error, sizeof(entry->error), "%s", err[0] ? err : "Invalid replay.");
        return;
    }
    char modset_buf[1024];
    KdcReplayEnv env;
    BuildCurrentEnv(&env, modset_buf, sizeof(modset_buf));
    entry->compatible = KdcReplayCheckCompatibility(&header, modset, &env, err, sizeof(err)) ==
                        KDC_REPLAY_OK;
    if (!entry->compatible)
        snprintf(entry->error, sizeof(entry->error), "%s", err[0] ? err : "Incompatible.");
}

static void ScanDirectoryReplays(const char *dir, bool is_proof)
{
#ifdef _WIN32
    char pattern[1100];
    snprintf(pattern, sizeof(pattern), "%s\\*.kdcreplay", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if ((fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE)) != 0)
            continue;
        char path[1100];
        snprintf(path, sizeof(path), "%s/%s", dir, fd.cFileName);
        ScanOneReplay(path, fd.cFileName, is_proof);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *ent;
    while ((ent = readdir(dp)) != NULL) {
        if (!HasSuffix(ent->d_name, ".kdcreplay")) continue;
        char path[1100];
        snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        ScanOneReplay(path, ent->d_name, is_proof);
    }
    closedir(dp);
#endif
}

static uint16_t BestStroke(const KdcReplayHeader *h)
{
    if (!(h->flags & KDC_REPLAY_FLAG_TWO_PLAYER)) return h->strokes[0];
    if (!h->strokes[0]) return h->strokes[1];
    if (!h->strokes[1]) return h->strokes[0];
    return h->strokes[0] < h->strokes[1] ? h->strokes[0] : h->strokes[1];
}


/* Keeps the cursor inside the current list after scans shrink or grow it. */
static void BrowserClampSelection(void)
{
    if (!browser.count) {
        browser.selected = 0;
        browser.scroll = 0;
        return;
    }
    if (browser.selected < 0) browser.selected = 0;
    if (browser.selected >= (int)browser.count) browser.selected = (int)browser.count - 1;
    if (browser.scroll < 0) browser.scroll = 0;
    if (browser.selected < browser.scroll) browser.scroll = browser.selected;
    if (browser.selected >= browser.scroll + 11) browser.scroll = browser.selected - 10;
}


static void ScanReplays(void)
{
    free(browser.entries);
    browser.entries = NULL;
    browser.count = browser.cap = 0;
    ScanDirectoryReplays(ReplayDir(), false);
    /* Proof replays beside every loaded external pack. */
    for (unsigned i = 0; i < KdcCoursePackCount(); ++i) {
        const KdcCoursePack *pack = KdcCoursePackGet(i);
        if (!pack || !pack->external) continue;
        char proof[1100];
        if (!KdcCoursePackProofReplayPath(pack, proof, sizeof(proof))) continue;
        FILE *probe = fopen(proof, "rb");
        if (!probe) continue;
        fclose(probe);
        const char *leaf = strrchr(proof, '/');
        const char *leaf2 = strrchr(proof, '\\');
        if (leaf2 && (!leaf || leaf2 > leaf)) leaf = leaf2;
        ScanOneReplay(proof, leaf ? leaf + 1 : proof, true);
    }
    /* Personal best: lowest stroke count per (mode, course, hole, pack). */
    for (size_t i = 0; i < browser.count; ++i) {
        ReplayEntry *a = &browser.entries[i];
        if (!a->valid || !(a->header.flags & KDC_REPLAY_FLAG_COMPLETED) || !BestStroke(&a->header))
            continue;
        bool best = true;
        for (size_t j = 0; j < browser.count && best; ++j) {
            if (j == i) continue;
            ReplayEntry *b = &browser.entries[j];
            if (!b->valid || !(b->header.flags & KDC_REPLAY_FLAG_COMPLETED) ||
                !BestStroke(&b->header)) continue;
            if (a->header.mode != b->header.mode || a->header.course != b->header.course ||
                a->header.hole != b->header.hole ||
                memcmp(a->header.pack_sha256, b->header.pack_sha256, 32) != 0) continue;
            if (BestStroke(&b->header) < BestStroke(&a->header) ||
                (BestStroke(&b->header) == BestStroke(&a->header) && j < i))
                best = false;
        }
        a->is_personal_best = best;
    }
    browser.dirty = false;
    BrowserClampSelection();
}

/* Linear scan used by the practice ghost: find the completed personal best
 * matching (mode, course, hole, pack hash). */
static bool ScanReplayBest(const char *unused, uint8_t mode, unsigned course,
                           unsigned hole, const uint8_t *pack_hash, char *out_path,
                           size_t out_cap, uint16_t *out_strokes)
{
    (void)unused;
    ScanReplays();
    bool found = false;
    uint16_t best = 0xffffu;
    for (size_t i = 0; i < browser.count; ++i) {
        const ReplayEntry *entry = &browser.entries[i];
        if (!entry->valid || !(entry->header.flags & KDC_REPLAY_FLAG_COMPLETED)) continue;
        if (entry->header.mode != mode || entry->header.course != course ||
            entry->header.hole != hole) continue;
        if (!BestStroke(&entry->header) || BestStroke(&entry->header) >= best) continue;
        bool pack_match;
        if (entry->header.flags & KDC_REPLAY_FLAG_HAS_PACK)
            pack_match = pack_hash && !memcmp(entry->header.pack_sha256, pack_hash, 32);
        else {
            uint8_t zero[32] = {0};
            pack_match = !pack_hash || !memcmp(pack_hash, zero, 32);
        }
        if (!pack_match) continue;
        best = BestStroke(&entry->header);
        snprintf(out_path, out_cap, "%s", entry->path);
        if (out_strokes) *out_strokes = best;
        found = true;
    }
    return found;
}

void KdcReplayOpenBrowser(bool over_title)
{
    if (KdcNetplayGated()) {
        snes_osd_push("Replays are disabled during netplay.", 2500);
        return;
    }
    browser.open = true;
    browser.over_title = over_title;
    browser.importing = false;
    browser.confirming = false;
    browser.status[0] = '\0';
    browser.previous_input = 0;
    ScanReplays();
    browser.selected = 0;
    browser.scroll = 0;
}

static void BrowserBackTo(const char *path, bool over_title)
{
    KdcReplayOpenBrowser(over_title);
    browser.previous_input = 0xffffffu;  /* the button that stopped the replay is still down */
    for (size_t i = 0; i < browser.count; ++i)
        if (!strcmp(browser.entries[i].path, path)) browser.selected = (int)i;
    if (browser.selected >= 11) browser.scroll = browser.selected - 10;
}

static void BrowserClose(void)
{
    browser.open = false;
    free(browser.entries);
    browser.entries = NULL;
    browser.count = browser.cap = 0;
}

static void BrowserExportSelected(void)
{
    if (browser.selected < 0 || (size_t)browser.selected >= browser.count) return;
    const ReplayEntry *entry = &browser.entries[browser.selected];
    if (!entry->valid) {
        snprintf(browser.status, sizeof(browser.status), "Cannot export an invalid replay.");
        return;
    }
    EnsureDir("replay-export");
    char dst[1100];
    snprintf(dst, sizeof(dst), "replay-export/%s", entry->filename);
    char err[160] = {0};
    KdcReplayStatus status = KdcReplayCopyFileAtomic(entry->path, dst, false, err, sizeof(err));
    if (status == KDC_REPLAY_ERR_EXISTS) {
        browser.confirming = true;
        browser.confirm_action = CONFIRM_EXPORT;
        return;
    }
    snprintf(browser.status, sizeof(browser.status), "%s",
             status == KDC_REPLAY_OK ? "Exported to replay-export/." :
             (err[0] ? err : "Export failed."));
}

static const char *BaseName(const char *path)
{
    const char *leaf = strrchr(path, '/');
    const char *leaf2 = strrchr(path, '\\');
    if (leaf2 && (!leaf || leaf2 > leaf)) leaf = leaf2;
    return leaf ? leaf + 1 : path;
}

static bool ImportOne(const char *src_path, bool allow_overwrite, char *err, size_t err_cap)
{
    /* Validate integrity fully before the file earns a place in the library. */
    KdcReplayData data;
    KdcReplayStatus status = KdcReplayLoadFile(src_path, &data, err, err_cap);
    if (status != KDC_REPLAY_OK) return false;
    KdcReplayDataFree(&data);
    EnsureDir(ReplayDir());
    char dst[1100];
    snprintf(dst, sizeof(dst), "%s/%s", ReplayDir(), BaseName(src_path));
    status = KdcReplayCopyFileAtomic(src_path, dst, allow_overwrite, err, err_cap);
    if (status != KDC_REPLAY_OK) return false;
    return true;
}

bool KdcReplayImportFile(const char *path, char *message, size_t size)
{
    char err[160] = {0};
    const bool ok = ImportOne(path, false, err, sizeof(err));
    if (ok) snprintf(message, size, "Added to your replays");
    else if (strstr(err, "exists")) snprintf(message, size, "That replay is already in your library");
    else snprintf(message, size, "%s", err[0] ? err : "That replay couldn't be added");
    browser.dirty = browser.dirty || browser.open;
    return ok;
}

void KdcReplayKeepTries(const char *path, void (*kept)(const char *path, unsigned strokes, bool own_rules))
{
    snprintf(tries_path, sizeof(tries_path), "%s", path ? path : "");
    tries_kept = path ? kept : NULL;
}

bool KdcReplayWatch(const char *path, char *message, size_t size) { return StartPlayback(path, message, size); }

static void BrowserAttachSelected(void)
{
    if (browser.selected < 0 || (size_t)browser.selected >= browser.count) return;
    const ReplayEntry *entry = &browser.entries[browser.selected];
    if (!entry->valid || !(entry->header.flags & KDC_REPLAY_FLAG_HAS_PACK)) {
        snprintf(browser.status, sizeof(browser.status), "Replay has no course pack to attach to.");
        return;
    }
    char proof[1100] = {0};
    bool resolved = false;
    if (entry->header.mode == KDC_REPLAY_MODE_EDITOR) {
        char ips[1024];
        if (KdcEditorCoursePatchPath(ips, sizeof(ips))) {
            snprintf(proof, sizeof(proof), "%s", ips);
            size_t len = strlen(proof);
            if (len >= 4u && !strcmp(proof + len - 4u, ".ips"))
                snprintf(proof + len - 4u, sizeof(proof) - (len - 4u), ".kdcreplay");
            resolved = true;
        }
    } else {
        int idx = KdcCoursePackFindByHash(entry->header.pack_sha256);
        if (idx >= 0)
            resolved = KdcCoursePackProofReplayPath(KdcCoursePackGet((unsigned)idx),
                                                    proof, sizeof(proof));
    }
    if (!resolved) {
        snprintf(browser.status, sizeof(browser.status), "Matching course pack is not loaded.");
        return;
    }
    char err[160] = {0};
    KdcReplayStatus status = KdcReplayCopyFileAtomic(entry->path, proof, false, err, sizeof(err));
    if (status == KDC_REPLAY_ERR_EXISTS) {
        browser.confirming = true;
        browser.confirm_action = CONFIRM_ATTACH;
        return;
    }
    snprintf(browser.status, sizeof(browser.status), "%s",
             status == KDC_REPLAY_OK ? "Attached as the pack's proof replay." :
             (err[0] ? err : "Attach failed."));
    if (status == KDC_REPLAY_OK) browser.dirty = true;
}

static void BrowserConfirmYes(void)
{
    if (browser.selected < 0 || (size_t)browser.selected >= browser.count) {
        browser.confirming = false;
        return;
    }
    const ReplayEntry *entry = &browser.entries[browser.selected];
    char err[160] = {0};
    bool ok = false;
    if (browser.confirm_action == CONFIRM_EXPORT) {
        char dst[1100];
        snprintf(dst, sizeof(dst), "replay-export/%s", entry->filename);
        ok = KdcReplayCopyFileAtomic(entry->path, dst, true, err, sizeof(err)) == KDC_REPLAY_OK;
    } else if (browser.confirm_action == CONFIRM_IMPORT) {
        ok = ImportOne(entry->path, true, err, sizeof(err));
        if (ok) browser.importing = false;
    } else if (browser.confirm_action == CONFIRM_ATTACH) {
        /* Reuse the attach path resolution with overwrite enabled. */
        char proof[1100] = {0};
        bool resolved = false;
        if (entry->header.mode == KDC_REPLAY_MODE_EDITOR) {
            char ips[1024];
            if (KdcEditorCoursePatchPath(ips, sizeof(ips))) {
                snprintf(proof, sizeof(proof), "%s", ips);
                size_t len = strlen(proof);
                if (len >= 4u && !strcmp(proof + len - 4u, ".ips"))
                    snprintf(proof + len - 4u, sizeof(proof) - (len - 4u), ".kdcreplay");
                resolved = true;
            }
        } else {
            int idx = KdcCoursePackFindByHash(entry->header.pack_sha256);
            if (idx >= 0)
                resolved = KdcCoursePackProofReplayPath(KdcCoursePackGet((unsigned)idx),
                                                        proof, sizeof(proof));
        }
        ok = resolved && KdcReplayCopyFileAtomic(entry->path, proof, true, err, sizeof(err)) ==
             KDC_REPLAY_OK;
    }
    snprintf(browser.status, sizeof(browser.status), "%s",
             ok ? "Done." : (err[0] ? err : "Operation failed."));
    browser.confirming = false;
    browser.dirty = true;
}

/* Import picker: lists replay-import/*.kdcreplay beside the library. */
static void ScanImportPicker(void)
{
    free(browser.entries);
    browser.entries = NULL;
    browser.count = browser.cap = 0;
    ScanDirectoryReplays("replay-import", false);
    browser.selected = 0;
    browser.scroll = 0;
    BrowserClampSelection();
}

/* Returns true when the guest must freeze (modal browser mid-hole). */
static bool BrowserConsumeInput(uint32_t *inputs)
{
    uint32_t held = *inputs & 0xffffffu;
    uint32_t pressed = held & ~browser.previous_input;
    browser.previous_input = held;
    bool freeze = !browser.over_title;
    if (browser.dirty) {
        if (browser.importing) ScanImportPicker();
        else ScanReplays();
        browser.dirty = false;
    }

    if (browser.confirming) {
        if (pressed & SNES_PAD_A) BrowserConfirmYes();
        else if (pressed & SNES_PAD_B) {
            browser.confirming = false;
            browser.status[0] = '\0';
        }
        return freeze;
    }

    if (pressed & (SNES_PAD_B | SNES_PAD_START)) {
        if (browser.importing) {
            browser.importing = false;
            ScanReplays();
        } else {
            BrowserClose();
        }
        return freeze;
    }
    if (!browser.count) {
        if (pressed & SNES_PAD_L) {
            browser.importing = true;
            ScanImportPicker();
        }
        return freeze;
    }
    if (pressed & SNES_PAD_UP) {
        if (--browser.selected < 0) browser.selected = (int)browser.count - 1;
    }
    if (pressed & SNES_PAD_DOWN) {
        if (++browser.selected >= (int)browser.count) browser.selected = 0;
    }
    if (browser.selected < browser.scroll) browser.scroll = browser.selected;
    if (browser.selected >= browser.scroll + 11) browser.scroll = browser.selected - 10;

    BrowserClampSelection();
    const ReplayEntry *entry = &browser.entries[browser.selected];
    if (pressed & SNES_PAD_A) {
        if (browser.importing) {
            char err[160] = {0};
            if (ImportOne(entry->path, false, err, sizeof(err))) {
                browser.importing = false;
                browser.dirty = true;
                snprintf(browser.status, sizeof(browser.status), "Imported into the replay library.");
                ScanReplays();
            } else if (strstr(err, "exists")) {
                browser.confirming = true;
                browser.confirm_action = CONFIRM_IMPORT;
            } else {
                snprintf(browser.status, sizeof(browser.status), "%s",
                         err[0] ? err : "Import failed.");
            }
        } else if (entry->valid && entry->compatible) {
            char path[1100];
            snprintf(path, sizeof(path), "%s", entry->path);
            const bool first = !before.held;
            const bool over_title = browser.over_title;
            BrowserClose();
            if (StartPlaybackOrToast(path) && first) {
                before.browser = true;
                before.over_title = over_title;
            }
        } else {
            snprintf(browser.status, sizeof(browser.status), "%s",
                     entry->error[0] ? entry->error : "Replay is not compatible.");
        }
    }
    if (!browser.importing) {
        if (pressed & SNES_PAD_X) BrowserExportSelected();
        if (pressed & SNES_PAD_Y) BrowserAttachSelected();
        if (pressed & SNES_PAD_L) {
            browser.importing = true;
            ScanImportPicker();
        }
    }
    return freeze;
}

/* ------------------------------------------------------------------ host -- */

#ifndef __ANDROID__
static bool ReplayCommandKey(const uint8_t *keys, SDL_Scancode scan, SDL_Keycode code)
{
    return keys[scan] && !FindCmdForSdlKey(code, SDL_GetModState());
}
#endif

void KdcReplayHostSample(void)
{
#ifdef __ANDROID__
    /* Android playback control uses the pad chords only. */
    return;
#else
    if (!g_window) return;
    const uint8_t *keys = snesrecomp_sdl_get_keyboard_state();
    if (!keys) return;
    SDL_Keymod mod = SDL_GetModState();
    bool ctrl_shift = (mod & KMOD_CTRL) && (mod & KMOD_SHIFT) && !(mod & (KMOD_ALT | KMOD_GUI));
    bool plain = !(mod & (KMOD_CTRL | KMOD_ALT | KMOD_SHIFT | KMOD_GUI));
    static bool b_was, r_was, g_was;
    static bool space_was, dot_was, lb_was, rb_was, p_was, esc_was;
    bool b = ctrl_shift && ReplayCommandKey(keys, SDL_SCANCODE_B, SDLK_b);
    bool r = ctrl_shift && ReplayCommandKey(keys, SDL_SCANCODE_R, SDLK_r);
    bool g = ctrl_shift && ReplayCommandKey(keys, SDL_SCANCODE_G, SDLK_g);
    if (b && !b_was) {
        if (browser.open) BrowserClose();
        else {
            const KdcPracticeView *view = KdcPracticeCurrentView();
            KdcReplayOpenBrowser(view->title || !view->active);
        }
    }
    if (r && !r_was) KdcReplayToggleRecord();
    if (g && !g_was) KdcReplayToggleGhost();
    b_was = b;
    r_was = r;
    g_was = g;

    if (play.state == PLAY_ACTIVE || play.state == PLAY_PAUSED ||
        play.state == PLAY_FINISHED || play.state == PLAY_MISMATCH) {
        bool ended = play.state == PLAY_FINISHED || play.state == PLAY_MISMATCH;
        bool space = plain && keys[SDL_SCANCODE_SPACE];
        bool dot = plain && keys[SDL_SCANCODE_PERIOD];
        bool lb = plain && keys[SDL_SCANCODE_LEFTBRACKET];
        bool rb = plain && keys[SDL_SCANCODE_RIGHTBRACKET];
        bool pkey = plain && keys[SDL_SCANCODE_P];
        bool esc = plain && keys[SDL_SCANCODE_ESCAPE];
        if (space && !space_was && !ended)
            play.state = play.state == PLAY_ACTIVE ? PLAY_PAUSED : PLAY_ACTIVE;
        if (dot && !dot_was && !ended && play.state == PLAY_PAUSED) {
            play.state = PLAY_ACTIVE;
            play.step_once = true;
        }
        if (lb && !lb_was && !ended && play.speed > 0) --play.speed;
        if (rb && !rb_was && !ended && play.speed < 4) ++play.speed;
        if (pkey && !p_was) {
            play.manual_still = true;
            play.still_pending = true;
            play.still_frame = play.play_frame;
            snprintf(play.still_path, sizeof(play.still_path), "replay-still.png");
        }
        if (esc && !esc_was) {
            play.leave = true;
        }
        space_was = space;
        dot_was = dot;
        lb_was = lb;
        rb_was = rb;
        p_was = pkey;
        esc_was = esc;
    }
#endif
}

/* Pad-driven playback controls, evaluated inside the browser-free playback
 * path of KdcReplayFrameBegin's caller: handled here from FrameEnd using the
 * recorded inputs is wrong (they are the replay's own), so pad control comes
 * from the live host keyboard only on desktop. */

/* ------------------------------------------------------------- PNG still -- */

void KdcReplayCaptureStillIfPending(const uint8_t *argb, size_t pitch,
                                    int width, int height, unsigned scale)
{
    if (!play.still_pending) return;
    if (play.play_frame < play.still_frame) return;
    int full_width = width * (scale ? (int)scale : 1);
    int full_height = height * (scale ? (int)scale : 1);
    char err[160] = {0};
    bool overwrite = cli_overwrite;
    if (play.manual_still) {
        /* Interactive exports never overwrite: pick the first free name. */
        overwrite = false;
        for (unsigned attempt = 0; attempt < 100u; ++attempt) {
            if (!attempt)
                snprintf(play.still_path, sizeof(play.still_path),
                         "replay-still-f%05u.png", play.still_frame);
            else
                snprintf(play.still_path, sizeof(play.still_path),
                         "replay-still-f%05u-%u.png", play.still_frame, attempt + 1u);
            FILE *probe = fopen(play.still_path, "rb");
            if (!probe) break;
            fclose(probe);
        }
    }
    if (KdcReplayWritePngArgb(play.still_path, argb, pitch, full_width, full_height,
                              overwrite, err, sizeof(err)) == KDC_REPLAY_OK) {
        fprintf(stderr, "Replay: wrote still to %s\n", play.still_path);
        if (play.manual_still) {
            char toast[1100];
            snprintf(toast, sizeof(toast), "Still saved to %s", play.still_path);
            snes_osd_push(toast, 2500);
        }
    } else {
        fprintf(stderr, "Replay: still export failed: %s\n", err);
    }
    play.still_pending = false;
    play.manual_still = false;
    if (cli_exit_on_end && play.state == PLAY_FINISHED) {
        fflush(stderr);
        exit(0);
    }
}

/* -------------------------------------------------------------- lifecycle -- */

void KdcReplayShutdown(void)
{
    PlaybackStop();
    free(before.state);
    memset(&before, 0, sizeof(before));
    if (rec.active) FreeRecording();
    GhostCacheInvalidate();
    free(browser.entries);
    browser.entries = NULL;
    browser.count = browser.cap = 0;
    browser.open = false;
}

/* CLI-driven one-shot actions, evaluated once the runtime is up. */
static bool cli_actions_done;

static void RunCliActions(void)
{
    if (cli_actions_done) return;
    cli_actions_done = true;
    if (cli_list) {
        ScanReplays();
        printf("%-4s %-6s %-3s %-3s %-7s %-6s %s\n", "NUM", "MODE", "C", "H", "STROKES", "DATE", "FILE");
        for (size_t i = 0; i < browser.count; ++i) {
            const ReplayEntry *e = &browser.entries[i];
            if (!e->valid) {
                printf("%-4zu %-6s %-3s %-3s %-7s %-6s %s [invalid]\n", i + 1, "?", "?", "?", "?",
                       "?", e->filename);
                continue;
            }
            char date[16];
            time_t when = (time_t)e->header.created_utc;
#ifdef _WIN32
            struct tm stamp;
            if (gmtime_s(&stamp, &when) != 0) snprintf(date, sizeof(date), "--");
            else snprintf(date, sizeof(date), "%02d-%02d-%02d",
                          stamp.tm_year % 100, stamp.tm_mon + 1, stamp.tm_mday);
#else
            struct tm stamp;
            if (!gmtime_r(&when, &stamp)) snprintf(date, sizeof(date), "--");
            else snprintf(date, sizeof(date), "%02d-%02d-%02d",
                          stamp.tm_year % 100, stamp.tm_mon + 1, stamp.tm_mday);
#endif
            char strokes[24];
            if (!(e->header.flags & KDC_REPLAY_FLAG_COMPLETED))
                snprintf(strokes, sizeof(strokes), "DNF");
            else if (e->header.flags & KDC_REPLAY_FLAG_TWO_PLAYER)
                snprintf(strokes, sizeof(strokes), "%u-%u",
                         e->header.strokes[0], e->header.strokes[1]);
            else
                snprintf(strokes, sizeof(strokes), "%u", e->header.strokes[0]);
            printf("%-4zu %-6s %-3u %-3u %-7s %-6s %s%s%s\n", i + 1,
                   KdcReplayModeShortName(e->header.mode), e->header.course, e->header.hole,
                   strokes, date, e->filename,
                   e->is_personal_best ? " [best]" : "", e->is_proof ? " [proof]" : "");
        }
        fflush(stdout);
        exit(0);
    }
    if (cli_import_path[0]) {
        char err[256] = {0};
        if (!ImportOne(cli_import_path, cli_overwrite, err, sizeof(err))) {
            fprintf(stderr, "Replay import failed: %s\n", err);
        } else {
            fprintf(stderr, "Replay imported into %s\n", ReplayDir());
        }
        cli_import_path[0] = '\0';
    }
    if (cli_play_path[0]) {
        char err[256] = {0};
        if (!StartPlayback(cli_play_path, err, sizeof(err))) {
            fprintf(stderr, "Replay: %s\n", err);
            if (cli_exit_on_end) {
                fflush(stderr);
                exit(1);
            }
        }
        cli_play_path[0] = '\0';
    }
}


/* ----------------------------------------------------------- browser draw data -- */

size_t KdcReplayBrowserCount(void) { return browser.count; }
int KdcReplayBrowserSelected(void) { return browser.selected; }
int KdcReplayBrowserScroll(void) { return browser.scroll; }
bool KdcReplayBrowserImporting(void) { return browser.importing; }
bool KdcReplayBrowserConfirming(int *action)
{
    if (action) *action = browser.confirm_action;
    return browser.confirming;
}
const char *KdcReplayBrowserStatus(void) { return browser.status; }
int KdcReplayPlaybackState(void) { return play.state; }
uint32_t KdcReplayPlaybackFrame(void) { return play.play_frame; }
uint32_t KdcReplayPlaybackFrameCount(void)
{
    return play.state != PLAY_NONE ? play.data.header.frame_count : 0;
}
int KdcReplayPlaybackSpeedIndex(void) { return play.speed; }
const char *KdcReplayPlaybackMessage(void) { return play.message; }

bool KdcReplayEntryInfo(size_t index, KdcReplayHeader *out, char *filename, size_t cap,
                        bool *valid, bool *compatible, bool *proof, bool *best, char *error,
                        size_t err_cap)
{
    if (index >= browser.count) return false;
    const ReplayEntry *e = &browser.entries[index];
    if (out) *out = e->header;
    if (filename && cap) snprintf(filename, cap, "%s", e->filename);
    if (valid) *valid = e->valid;
    if (compatible) *compatible = e->compatible;
    if (proof) *proof = e->is_proof;
    if (best) *best = e->is_personal_best;
    if (error && err_cap) snprintf(error, err_cap, "%s", e->error);
    return true;
}


bool KdcReplayStillDue(void) { return play.still_pending && play.play_frame >= play.still_frame; }

bool KdcReplayOnlyRecording(void)
{
    return rec.active && !browser.open && play.state == PLAY_NONE && !KdcReplayGhostVisible();
}

bool KdcReplayOverlayVisible(void)
{
    if (KdcNetplayGated()) return false;
    if (browser.open) return true;
    if (play.state == PLAY_ACTIVE || play.state == PLAY_PAUSED ||
        play.state == PLAY_FINISHED || play.state == PLAY_MISMATCH) return true;
    if (rec.active) return true;
    if (KdcReplayGhostVisible()) return true;
    return false;
}
