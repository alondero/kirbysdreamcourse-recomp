/*
 * Kirby Dream Course — per-game runtime glue.
 *
 * THIS FILE IS THE PORT. Everything else the scaffold produced is layout,
 * build wiring, and packaging; this is where the actual work happens.
 *
 * The framework does not, and cannot, drive an arbitrary SNES game on its
 * own. Two responsibilities always land on the game host:
 *
 *   1. Deciding what "one frame" means for THIS title, and returning from
 *      run_frame() at that boundary. A real ROM's reset vector never
 *      returns — it enters a main loop that waits on vblank — so somebody
 *      has to choose the yield point.
 *   2. Delivering NMI/IRQ at the hardware edge (see
 *      snesrecomp/docs/FRAME_MODEL_HOSTS.md).
 *
 * A new port starts on the framework's beam-aligned driver
 * (runner/src/beam_frame_driver.h): one frame is one PPU field, cut at the
 * beam's vblank edge; interrupts -- raster splits and a coprocessor's IRQ
 * line -- are taken where the beam latches them; parked time still runs the
 * beam, APU and coprocessors; and the field is rasterized from the raster
 * journal with real HDMA. It is the framework's, so a fix to it reaches this
 * port on a submodule pull.
 *
 * This file used to hold its own copy of a simpler driver: frames measured
 * from wherever the CPU last stopped, NMI delivered at an arbitrary beam
 * position, the field drawn with end-of-frame register state. A game that
 * uploads in vblank between INIDISP=$80 and $0F flickered black, and one
 * that chains raster splits fell apart. Replace these calls only for what
 * the driver does not do; MetalWarriorsSNESRecomp's src/mw_rtl.c and
 * GundamWingEndlessDuelSNESRecomp's src/game_rtl.c are developed examples of
 * title-specific drivers.
 */

#include "aim_modern_input.h"
#include "audio_tempo.h"
#include "game_audio.h"
#include "game_rtl.h"
#include "decomp_scene_memory.h"

#include "beam_frame_driver.h"
#include "card_ride.h"
#include "front_scenes.h"
#include "stage_scene.h"
#include "cpu_state.h"
#include "snes/interp_bridge.h"
#include "snes/snes.h"
#include "snes/apu.h"
#ifdef KDC_EXPERIMENTAL_STATE
#include "snes/saveload.h"
#endif
#include "common_rtl.h"
#include "crc32.h"
#include "widescreen.h"
#include "snes/ws_shadow.h"
#include "course_view.h"
#include "course_sprites.h"
#include "character_select.h"
#include "course_hud.h"
#include "modern_hud.h"
#include "launcher_settings.h"
#include "course_pack.h"
#include "course_orbit.h"
#include "transitions.h"
#include "dev_start.h"
#include "practice.h"
#include "replay.h"
#include "cpu_opponent.h"
#include "cpu_preview.h"
#include "cpu_label.h"
#include "flow_points.h"
#include "game_effects.h"
#include "game_haptics.h"
#include "host_haptics.h"
#include "recovered_entries.h"
#include "regional_scenes.h"
#include "career_stats.h"
#include "casual_rules.h"
#include "progress_save.h"
#include "daily_host.h"
#include "share_host.h"
#include "course_flyover.h"
#include "photo_mode.h"
#include "kdc_config.h"
#include "player_cosmetics.h"
#include "hole_retry.h"
#include "netplay.h"
#include "netplay_match.h"
#include "shot_preview.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Instructions that wait for the NMI handler, inside these routines. */
enum {
    FRAME_POLL = 0x808471,           /* KdcHleFrameWait */
    BLANK_POLL = 0x8084cc,           /* KdcHleBlankWait */
    SCREEN_SHOW_POLL = 0x8084e5,     /* ScreenShowWait */
    UPLOAD_QUEUE_POLL = 0x8086fc,    /* KdcHleUploadQueue */
    UPLOAD_BUFFER_POLL = 0x80878c,   /* KdcHleUploadBufferReserve */
};

/* Optional local diagnostic: record actual interpreter-to-compiled calls. */
static FILE *bounce_log;
static FILE *frame_log;
static FILE *apu_state_log;
extern Snes *g_snes;
extern CpuState g_cpu;
extern int snes_frame_counter;
static void observe_bounce(uint32_t pc, int m, int x)
{
    fprintf(bounce_log, "%d %06x %d %d\n", snes_frame_counter, pc, m, x);
}

static void InitializeUsaHooks(void)
{
    KdcRecoveredEntriesInstall();    /* before anything subscribes to a flow point */
    /* Kirby's Dream Course (USA) polls NMI-updated WRAM flags instead of
     * executing WAI: $004D (incremented in NMI $80:81B5) and $0026 (cleared
     * when NMI drains the VRAM DMA queue). Declaring these pure wait PCs lets
     * the interpreter replay the loop to the next beam/HDMA deadline with
     * exact cycle, refresh, open-bus and APU timing (docs/IDLE_POLL.md). */
    interp_bridge_set_idle_poll(FRAME_POLL);
    interp_bridge_set_idle_poll(BLANK_POLL);
    interp_bridge_set_idle_poll(SCREEN_SHOW_POLL);
    interp_bridge_set_idle_poll(UPLOAD_QUEUE_POLL);
    interp_bridge_set_idle_poll(UPLOAD_BUFFER_POLL);
    KdcInitializeSprites();
    if (g_snes && g_snes->cart && g_snes->cart->rom)
        KdcCoursePackSetRom(g_snes->cart->rom, g_snes->cart->romImageSize);
    KdcCoursePacksSetEnabled(KdcExtraCoursesEnabled());
    KdcCoursePackInitialize();
    KdcRulesInitialize();
    KdcCharacterSelectInitialize();
    KdcFlyoverInitialize();
    KdcCareerInitialize();
    KdcDailyInitialize();
    KdcShareInitialize();
    KdcDevInitialize();
    KdcReplayInitialize();         /* before practice, which leaves a finished hole at once */
    KdcNetplayMatchInitialize();
    KdcPracticeInitialize();
    KdcHoleRetryInitialize();      /* before all that watch the aim: see MenuFrame there */
    KdcCpuInitialize();
    KdcShotPreviewInitialize();
    KdcGameHapticsInitialize();
    KdcGameEffectsInitialize();
    KdcAimInputInitialize();
    KdcTransitionsInitialize();
}

static void ConfigureRegionHooks(void)
{
    static KdcRomRegion installed;
    if (installed == KdcActiveRegion()) return;
    installed = KdcActiveRegion();
    interp_bridge_set_pre_opcode_hook(0, NULL);
    KdcRecoveredEntriesClear();
    KdcFlowClear();
    interp_bridge_clear_idle_polls();
    if (KdcUseUsEnhancements()) InitializeUsaHooks();
    KdcRegionalInstallHooks();
    if (KdcUseUsEnhancements() && interp_bridge_recovered_code_enabled() &&
        KdcFlowInterpreterHooks()) {
        fprintf(stderr, "%u flow points lie outside recovered code\n", KdcFlowInterpreterHooks());
        abort();
    }
}

static void InitializeFrameLogs(void)
{
    static bool initialized;
    if (initialized) return;
    initialized = true;
    const char *apu_path = getenv("KDC_APU_STATE_LOG");
    if (apu_path && *apu_path) {
        apu_state_log = fopen(apu_path, "w");
        if (!apu_state_log) fprintf(stderr, "Unable to open APU state log: %s\n", apu_path);
    }
    const char *frame_path = getenv("KDC_FRAME_LOG");
    if (frame_path && *frame_path) {
        frame_log = fopen(frame_path, "w");
        if (!frame_log) fprintf(stderr, "Unable to open frame log: %s\n", frame_path);
    }
    const char *path = getenv("KDC_BOUNCE_LOG");
    if (!path || !*path) return;
    bounce_log = fopen(path, "w");
    if (!bounce_log) {
        fprintf(stderr, "Unable to open bounce log: %s\n", path);
        return;
    }
    g_interp_bridge_bounce_hook = observe_bounce;
}

/* In a CPU match, player 2's HUD name box reads "CPU" and the difficulty.
 * The game uploads its own box once per hole; replace it when it appears. */
static void LabelCpuSeat(void)
{
    unsigned difficulty = KdcCpuDifficulty();
    if (!difficulty || !g_snes || !g_snes->ppu || g_ram[TWO_PLAYER] != 1) return;
    KdcCpuLabelPatch(g_snes->ppu->vram, PPU_bgTileAdr(g_snes->ppu, 2), KdcCpuName(difficulty));
}

/* The CPU planner rewinds the guest within a frame to hide its previews.
 * Only guest state goes back: the session and host presentation caches
 * describe what is on screen, which the previews never changed. */
static bool PlannerRollback(void) { return RtlIsRollbackLoad() && KdcCpuPlanning(); }

void GameRunOneFrame(void)
{
    static uint32_t last_pack_gen;
    if (!KdcRegionalSeeking()) InitializeFrameLogs();
    ConfigureRegionHooks();
    snes_beam_frame_driver_run_frame();
    if (KdcRegionalSeeking()) return;
    if (KdcNetplayGated()) KdcNetplayMatchFrame();
    const bool usa = KdcUseUsEnhancements();
    if (usa && KdcCoursePackGeneration() != last_pack_gen) {
        last_pack_gen = KdcCoursePackGeneration();
        KdcOrbitReset();
        KdcResetSprites(g_snes ? g_snes->ppu : NULL);
    }
    if (usa) {
        KdcTransitionsFrame();
        LabelCpuSeat();
    }
    if (apu_state_log && g_snes && g_snes->apu) {
        RtlApuLock();
        Apu *apu = g_snes->apu;
        fprintf(apu_state_log, "%d %llu %04x %02x %02x %02x %02x %02x %02x %02x %02x %u\n",
                snes_frame_counter, (unsigned long long)apu->portClock, apu->spc->pc,
                apu->spc->a, apu->spc->x, apu->spc->y, apu->spc->sp,
                apu->inPorts[0], apu->inPorts[1], apu->outPorts[0], apu->outPorts[1],
                apu->cpuCyclesLeft);
        RtlApuUnlock();
    }
    if (frame_log)
        fprintf(frame_log, "%d %llu %llu %06x %04x %04x %04x %04x %d %d\n",
                snes_frame_counter, (unsigned long long)g_cpu.master_cycles,
                (unsigned long long)g_cpu.cycles, interp_bridge_lle_resume_pc(),
                g_cpu.A, g_cpu.X, g_cpu.Y, g_cpu.S, g_cpu.m_flag, g_cpu.x_flag);
}

void GameDrawPpuFrame(void)
{
    Ppu *ppu = g_snes->ppu;
    const KdcRomRegion title_art = KdcRegionalApplyTitleArt(ppu);
    const bool alternate_title = title_art != KdcActiveRegion();
    const bool usa = KdcUseUsEnhancements();
    /* The pinned desktop host narrows the margin to uint8_t. Reapply the
     * full buffer-supported budget here, including very wide displays. */
    PpuSetExtraSpace(ppu, g_ws_extra);
    KdcPlayerLook looks[2];
    const unsigned characters[2] = {KdcCharacterShown(g_ram, 0), KdcCharacterShown(g_ram, 1)};
    KdcCharacterLooks(KdcSettingsCurrent(), (KdcRules() & KDC_RULE_CHARACTERS) != 0 && !(g_ram[DEMO_MODE] | g_ram[DEMO_MODE + 1]), characters, looks);
    KdcCosmeticsSet(looks);
    KdcCosmeticsApply(ppu);
    if (!usa || title_art == KDC_ROM_JAPAN)
        KdcPrepareRegionalView(ppu, g_ram, g_ws_extra, title_art == KDC_ROM_JAPAN);
    else
        KdcPrepareCourseView(ppu, g_ram, g_ws_extra);
    const uint8_t *rom = g_snes->cart ? g_snes->cart->rom : NULL;
    const size_t rom_size = g_snes->cart ? g_snes->cart->romImageSize : 0;
    if (!usa) {
        KdcPrepareSelectSky(ppu, rom, rom_size);
        snes_beam_frame_driver_draw_ppu_frame();
        KdcCosmeticsRestore(ppu);
        if (alternate_title) KdcRegionalRestoreTitleArt(ppu);
        return;
    }
    static int state_dump_checked, state_dump_enabled;
    if (!state_dump_checked) {
        state_dump_checked = 1;
        const char *dump = getenv("SNESRECOMP_STATE_DUMP");
        const char *sprite_log = getenv("KDC_SPRITE_LOG");
        state_dump_enabled = (dump && *dump && *dump != '0') || (sprite_log && *sprite_log);
    }
    const int frame_width = 256 + 2 * g_ws_extra;
    const bool skip_raster = !state_dump_enabled && KdcOrbitCanSkipNativeRaster(frame_width, 224);
    if (skip_raster) {
        PpuSetExtraObjects(g_snes->ppu, NULL, 0);
        PpuSetExtraObjectProvider(g_snes->ppu, NULL, NULL);
    } else {
        KdcPrepareSprites(g_snes->ppu, g_ram, g_ws_extra);
    }
    KdcPrepareHud(g_snes->ppu, g_ram, g_ws_extra, KdcHudEdges());
    const bool modern_hud = KdcModernHudFrame(g_snes->ppu, g_ram);
    /* While the camera is not the player's, there is only the course. */
    const bool no_hud = modern_hud || KdcFlyoverRunning() || KdcPhotoOpened();
    KdcModernHudHide(KdcFlyoverRunning() || KdcPhotoOpened());
    if (no_hud) KdcHideHud(g_snes->ppu, g_ram);
    const bool stage = KdcStageFrameBegin(g_snes->ppu, g_ram);
    const bool front = KdcFrontFrame(g_snes->ppu, g_ram, looks, !alternate_title);
    KdcHideSpriteTasks(front ? KdcFrontHides : NULL);
    KdcHideSprites(g_snes->ppu, no_hud, KdcCardRideFrame(g_snes->ppu, g_ram, looks), stage);
    KdcPrepareSelectSky(ppu, rom, rom_size);
    if (skip_raster) {
        /* Orbit HD with an interface pack overwrites 100% of g_hd_surface and
         * never reads g_my_pixels. Reuse the beam driver's raster walk with
         * ppu_runLineState so mid-frame HUD/window detection stays exact. */
        snes_beam_frame_driver_draw_ppu_frame_state_only();
    } else {
        snes_beam_frame_driver_draw_ppu_frame();
    }
    KdcFrontRestore(ppu);
    KdcCosmeticsRestore(ppu);
    if (alternate_title) KdcRegionalRestoreTitleArt(ppu);
    KdcOrbitNoteNativeRasterSkipped(skip_raster);
    KdcPracticeCaptureFont(g_snes->ppu);
    KdcReportSprites(snes_frame_counter);
}

/* Another state took the place of the running game. */
static void UsaStateLoaded(void)
{
    KdcResetSprites(g_snes ? g_snes->ppu : NULL);
    /* What the host still does for the frames that were left behind. A netplay rollback plays
     * the same moment again, and must not cut off its rumble or its aim. */
    if (!RtlIsRollbackLoad()) {
        KdcFlyoverCancel();
        KdcHapticsReset();
        KdcAimInputReset();
        KdcShotPreviewReset();
        KdcAudioTempoReset();
        KdcGameAudioLoaded();
        KdcStageStateLoaded();
        KdcFrontStateLoaded();
    }
    /* A quick retry goes back within the same session, whose hole transitions stay fast:
     * KdcTransitionsReset would end that. None runs on a hole that can be retried. */
    if (KdcHoleRetryLoading()) return;
    /* A replay sets the session aside and brings it back to the same frame. */
    if (KdcReplayLoadingSnapshot()) {
        KdcDevStateLoaded();
        KdcPracticeStateLoaded();
        return;
    }
    if (!RtlIsRollbackLoad()) {
        KdcRulesStateLoaded();
        KdcProgressStateLoaded();
        KdcCareerStateLoaded();
    }
    KdcDevStateLoaded();
    KdcPracticeStateLoaded();
    KdcTransitionsReset();
    KdcHoleRetryForget();
    KdcReplayStateLoaded();
}

void GameSessionReset(void)
{
    /* Rematch / soft-return: clear anything that must not survive a new
     * session. recomp-ai-rules/NETPLAY.md §3 — sticky state that "has always
     * been fine" is the usual desync culprit, because single-player never
     * re-enters the boot path twice in one process. */
    snes_beam_frame_driver_reset();
    WsShadowReset();
    if (!KdcUseUsEnhancements()) return;
    KdcResetSprites(g_snes ? g_snes->ppu : NULL);
    KdcDevReset();
    KdcPracticeReset();
    KdcTransitionsReset();
    KdcReplaySessionReset();
    KdcFlyoverReset();
    KdcCareerSessionReset();
    KdcHoleRetryForget();
    KdcShotPreviewReset();
    KdcHapticsReset();
    KdcAimInputReset();
    KdcAudioTempoReset();
    KdcGameAudioLoaded();
}

static bool GameFrameBegin(uint32_t *inputs)
{
    KdcRegionalBeforeFrame(inputs);
    if (!KdcUseUsEnhancements()) return true;
    if (KdcRulesResumeRefused()) {
        RtlReset(1);
        return false;
    }
    bool handled_practice = false;
    if (!KdcReplayFrameBegin(inputs, &handled_practice)) return false;
    if (!handled_practice) KdcHoleRetryFrameBegin(inputs);
    if (!handled_practice && !KdcPracticeFrame(inputs)) return false;
    if (!handled_practice && !KdcFlyoverInputs(inputs)) KdcAimInputFrame(inputs);
    KdcReplayRecordInput(*inputs);
    return true;
}

static void GameFrameEnd(void)
{
    KdcReplayFrameEnd();
    KdcHoleRetryFrameEnd();
    KdcShotPreviewFrameEnd(g_ram);
    KdcGameHapticsFrameEnd();
    KdcCareerFrame(g_ram);
    KdcDailyFrame(g_ram);
    if (!RtlSpeculativeFrame() && !KdcCpuPlanning())
        KdcProgressFrame(KdcUseUsEnhancements() && !KdcNetplayGated() && !KdcReplayIsPlaying() &&
                         !KdcRegionalBorrowed() && KdcRulesProgressOpen());
}

static bool GameSnapshotsAllowed(void)
{
    if (KdcReplaySnapshotActive() || KdcHoleRetrySnapshotActive()) return true;
    return !KdcRegionalBorrowed() &&
           (!KdcUseUsEnhancements() || KdcPracticeSnapshotsAllowed());
}

static void GameHardwareReset(void)
{
    GameSessionReset();
    KdcRegionalReset(KdcDevEnabled() || KdcPracticeCurrentView()->active);
}

#ifdef KDC_EXPERIMENTAL_STATE
static uint32_t saved_beam_pc;
static bool saved_beam_wai;
static bool saved_beam_valid;
static uint32_t saved_match[KDC_NETPLAY_MATCH_WORDS];
#ifdef KDC_EXPERIMENTAL_RASTER_STATE
static PpuRasterSnapshot saved_raster;
#endif
#ifdef KDC_EXPERIMENTAL_FIELD_STATE
static uint32_t saved_field_state[3];
#endif
#ifdef KDC_EXPERIMENTAL_BEAM_HDMA_STATE
static uint32_t saved_hdma_state[3];
#endif
#ifdef KDC_EXPERIMENTAL_LATE_NMI_STATE
static uint32_t saved_late_nmi_state[4];
#endif
#ifdef KDC_EXPERIMENTAL_PPU2_BUS_STATE
static uint32_t saved_ppu2_bus_state[5];
#endif

static const char *GameSnapshotProfile(void)
{
#ifdef KDC_EXPERIMENTAL_APU_BOUNDARY_STATE
    return "kirby-apu-boundary-v1";
#elif defined(KDC_EXPERIMENTAL_SPC_D4_STATE)
    return "kirby-spc-d4-phase-v1";
#elif defined(KDC_EXPERIMENTAL_AUTOJOY_STATE)
    return "kirby-autojoy-phase-v1";
#elif defined(KDC_EXPERIMENTAL_SPC_C4_STATE)
    return "kirby-spc-c4-phase-v1";
#elif defined(KDC_EXPERIMENTAL_PPU2_BUS_STATE)
    return "kirby-ppu2-latch-v2";
#elif defined(KDC_EXPERIMENTAL_LATE_NMI_STATE)
    return "kirby-late-nmi-v1";
#elif defined(KDC_EXPERIMENTAL_BEAM_HDMA_STATE)
    return "kirby-beam-hdma-v1";
#elif defined(KDC_EXPERIMENTAL_DSP_STATE)
    return "kirby-dsp-field-v4";
#elif defined(KDC_EXPERIMENTAL_FIELD_STATE)
    return "kirby-execution-raster-field-v3";
#elif defined(KDC_EXPERIMENTAL_RASTER_STATE)
    return "kirby-execution-raster-v2";
#else
    return "kirby-execution-v1";
#endif
}

static const char *GameSnapshotIdentity(void)
{
    const char *profile = GameSnapshotProfile();
    if (KdcActiveRegion() == KDC_ROM_USA) return profile;
    /* Preserve the runner's 31-character limit for every snapshot profile. */
    static char japan[32];
    snprintf(japan, sizeof(japan), "bowl%s", profile + sizeof("kirby") - 1);
    return japan;
}

static bool GameSnapshotPreflight(const void *data, size_t size)
{
    uint32_t current_version;
    size_t guest_size = RtlSnapshotGuestSize(&current_version);
    if (!data || !guest_size || size < guest_size || size - guest_size < 12u)
        return false;
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t version;
    memcpy(&version, bytes + sizeof(uint32_t), sizeof(version));
    if (version != current_version)
        return false;
    size_t remaining = size - guest_size;
    /* Only a network session adds its match, at the end. */
    if (KdcNetplayGated()) {
        uint32_t match[KDC_NETPLAY_MATCH_WORDS];
        if (remaining < sizeof(match)) return false;
        remaining -= sizeof(match);
        memcpy(match, bytes + guest_size + remaining, sizeof(match));
        if (!KdcNetplayMatchValid(match)) return false;
    }
    size_t execution = RtlValidateExecutionState(bytes + guest_size, remaining);
    if (!execution)
        return false;
    size_t offset = guest_size + execution;
#ifdef KDC_EXPERIMENTAL_RASTER_STATE
#ifdef KDC_EXPERIMENTAL_FIELD_STATE
#ifdef KDC_EXPERIMENTAL_PPU2_BUS_STATE
    if (remaining - execution != sizeof(PpuRasterSnapshot) + 72u)
#elif defined(KDC_EXPERIMENTAL_LATE_NMI_STATE)
    if (remaining - execution != sizeof(PpuRasterSnapshot) + 52u)
#elif defined(KDC_EXPERIMENTAL_BEAM_HDMA_STATE)
    if (remaining - execution != sizeof(PpuRasterSnapshot) + 36u)
#else
    if (remaining - execution != sizeof(PpuRasterSnapshot) + 24u)
#endif
#else
    if (remaining - execution != sizeof(PpuRasterSnapshot) + 12u)
#endif
        return false;
    PpuRasterSnapshot raster;
    memcpy(&raster, bytes + offset, sizeof(raster));
    if (!ppu_rasterSnapshotValidate(&raster))
        return false;
    offset += sizeof(raster);
#else
    if (remaining - execution != 12u)
        return false;
#endif
#ifdef KDC_EXPERIMENTAL_FIELD_STATE
    uint32_t field[3];
    memcpy(field, bytes + offset, sizeof(field));
    if (field[0] != 0x4b444346u || field[1] > 1u || field[2] > 1u)
        return false;
    offset += sizeof(field);
#endif
#ifdef KDC_EXPERIMENTAL_BEAM_HDMA_STATE
    uint32_t hdma[3];
    memcpy(hdma, bytes + offset, sizeof(hdma));
    if (hdma[0] != 0x4b444348u)
        return false;
    offset += sizeof(hdma);
#endif
#ifdef KDC_EXPERIMENTAL_LATE_NMI_STATE
    uint32_t late[4];
    memcpy(late, bytes + offset, sizeof(late));
    if (late[0] != 0x4b44434eu || late[1] > 1u ||
        (!late[1] && (late[2] || late[3])))
        return false;
    offset += sizeof(late);
#endif
#ifdef KDC_EXPERIMENTAL_PPU2_BUS_STATE
    uint32_t ppu2[5];
    memcpy(ppu2, bytes + offset, sizeof(ppu2));
    if (ppu2[0] != 0x4b444350u || ppu2[1] > 0xffu ||
        ppu2[2] > 0x1ffu || ppu2[3] > 0x1ffu || ppu2[4] > 7u)
        return false;
    offset += sizeof(ppu2);
#endif
    uint32_t state[3];
    memcpy(state, bytes + offset, sizeof(state));
    return state[0] == 0x4b444353u && state[1] <= 0xffffffu &&
           (state[1] == 0 || cpu_pc24_resumable(state[1])) &&
           state[2] <= 1u && (state[1] != 0 || state[2] == 0);
}

static void GameWriteHardwareExtra(struct SaveLoadInfo *sli)
{
#ifdef KDC_EXPERIMENTAL_RASTER_STATE
    PpuRasterSnapshot raster;
    if (!ppu_rasterSnapshotCapture(&raster)) {
        RtlStateStreamFail(sli);
        return;
    }
    sli->func(sli, &raster, sizeof(raster));
#endif
#ifdef KDC_EXPERIMENTAL_FIELD_STATE
    uint32_t field[3] = {0x4b444346u, g_ppu->evenFrame ? 1u : 0u,
                         g_ppu->frameInterlace ? 1u : 0u};
    sli->func(sli, field, sizeof(field));
#endif
#ifdef KDC_EXPERIMENTAL_BEAM_HDMA_STATE
    uint64_t event = snes_beam_frame_driver_get_hdma_event();
    uint32_t hdma[3] = {0x4b444348u, (uint32_t)event, (uint32_t)(event >> 32)};
    sli->func(sli, hdma, sizeof(hdma));
#endif
#ifdef KDC_EXPERIMENTAL_LATE_NMI_STATE
    uint64_t due = g_snes->lateNmiQueued ? g_snes->lateNmiDue : 0;
    uint32_t late[4] = {0x4b44434eu, g_snes->lateNmiQueued ? 1u : 0u,
                        (uint32_t)due, (uint32_t)(due >> 32)};
    sli->func(sli, late, sizeof(late));
#endif
#ifdef KDC_EXPERIMENTAL_PPU2_BUS_STATE
    uint32_t ppu2[5] = {0x4b444350u, g_ppu->ppu2OpenBus,
                        g_ppu->hCount, g_ppu->vCount,
                        (g_ppu->hCountSecond ? 1u : 0u) |
                        (g_ppu->vCountSecond ? 2u : 0u) |
                        (g_ppu->countersLatched ? 4u : 0u)};
    sli->func(sli, ppu2, sizeof(ppu2));
#endif
    uint32_t pc;
    bool wai;
    snes_beam_frame_driver_get_state(&pc, &wai);
    uint32_t state[3] = {0x4b444353u, pc, wai ? 1u : 0u};
    sli->func(sli, state, sizeof(state));
}

static void GameWriteMatch(struct SaveLoadInfo *sli)
{
    if (!KdcNetplayGated()) return;
    uint32_t match[KDC_NETPLAY_MATCH_WORDS];
    KdcNetplayMatchWrite(match);
    sli->func(sli, match, sizeof(match));
}

static void GameWriteExtra(struct SaveLoadInfo *sli)
{
    RtlSaveExecutionState(sli);
    GameWriteHardwareExtra(sli);
    GameWriteMatch(sli);
}

/* Rollback's timing residue is local host bookkeeping and is deliberately not
 * part of the cross-peer digest. The deterministic raster/field hardware
 * extension remains in both the snapshot and digest domains. */
static void GameWriteDigestExtra(struct SaveLoadInfo *sli)
{
    GameWriteHardwareExtra(sli);
    GameWriteMatch(sli);
}

static void GameSaveExtra(struct SaveLoadInfo *sli)
{
    GameWriteExtra(sli);
}

typedef struct {
    SaveLoadInfo base;
    uint32_t crc;
} KdcExtraDigestStream;

static void KdcExtraDigestWrite(SaveLoadInfo *sli, void *data, size_t size)
{
    KdcExtraDigestStream *stream = (KdcExtraDigestStream *)sli;
    stream->crc = crc32_update(stream->crc, (const uint8_t *)data, size);
}

uint32_t KdcGameDigestExtra(void)
{
    KdcExtraDigestStream stream = {{&KdcExtraDigestWrite, NULL}, CRC32_INIT};
    GameWriteDigestExtra(&stream.base);
    return crc32_final(stream.crc);
}

static void GameLoadExtra(struct SaveLoadInfo *sli, uint32_t version)
{
    (void)version;
    saved_beam_valid = false;
    if (!RtlLoadExecutionState(sli)) {
        RtlStateStreamFail(sli);
        return;
    }
#ifdef KDC_EXPERIMENTAL_RASTER_STATE
    sli->func(sli, &saved_raster, sizeof(saved_raster));
    if (!ppu_rasterSnapshotValidate(&saved_raster)) {
        RtlStateStreamFail(sli);
        return;
    }
#endif
#ifdef KDC_EXPERIMENTAL_FIELD_STATE
    sli->func(sli, saved_field_state, sizeof(saved_field_state));
    if (saved_field_state[0] != 0x4b444346u || saved_field_state[1] > 1u ||
        saved_field_state[2] > 1u) {
        RtlStateStreamFail(sli);
        return;
    }
#endif
#ifdef KDC_EXPERIMENTAL_BEAM_HDMA_STATE
    sli->func(sli, saved_hdma_state, sizeof(saved_hdma_state));
    if (saved_hdma_state[0] != 0x4b444348u) {
        RtlStateStreamFail(sli);
        return;
    }
#endif
#ifdef KDC_EXPERIMENTAL_LATE_NMI_STATE
    sli->func(sli, saved_late_nmi_state, sizeof(saved_late_nmi_state));
    if (saved_late_nmi_state[0] != 0x4b44434eu || saved_late_nmi_state[1] > 1u ||
        (!saved_late_nmi_state[1] && (saved_late_nmi_state[2] || saved_late_nmi_state[3]))) {
        RtlStateStreamFail(sli);
        return;
    }
#endif
#ifdef KDC_EXPERIMENTAL_PPU2_BUS_STATE
    sli->func(sli, saved_ppu2_bus_state, sizeof(saved_ppu2_bus_state));
    if (saved_ppu2_bus_state[0] != 0x4b444350u || saved_ppu2_bus_state[1] > 0xffu ||
        saved_ppu2_bus_state[2] > 0x1ffu || saved_ppu2_bus_state[3] > 0x1ffu ||
        saved_ppu2_bus_state[4] > 7u) {
        RtlStateStreamFail(sli);
        return;
    }
#endif
    uint32_t state[3] = {0};
    sli->func(sli, state, sizeof(state));
    if (state[0] != 0x4b444353u || state[1] > 0xffffffu || state[2] > 1u) {
        RtlStateStreamFail(sli);
        return;
    }
    if (KdcNetplayGated()) {
        sli->func(sli, saved_match, sizeof(saved_match));
        if (!KdcNetplayMatchValid(saved_match)) {
            RtlStateStreamFail(sli);
            return;
        }
    }
    saved_beam_pc = state[1];
    saved_beam_wai = state[2] != 0;
    saved_beam_valid = true;
}

static void GameStateLoaded(uint32_t version)
{
    (void)version;
    if (!RtlIsRollbackLoad()) KdcRegionalStateLoaded();
    if (KdcActiveRegion() == KDC_ROM_USA && !PlannerRollback()) {
        UsaStateLoaded();
    }
    RtlApplyExecutionState();
    if (saved_beam_valid && KdcNetplayGated()) {
        KdcNetplayMatchRestore(saved_match);
        KdcCareerRolledBack();
    }
#ifdef KDC_EXPERIMENTAL_RASTER_STATE
    if (saved_beam_valid)
        ppu_rasterSnapshotRestore(&saved_raster);
#endif
#ifdef KDC_EXPERIMENTAL_FIELD_STATE
    if (saved_beam_valid) {
        g_ppu->evenFrame = saved_field_state[1] != 0;
        g_ppu->frameInterlace = saved_field_state[2] != 0;
    }
#endif
    if (saved_beam_valid)
        snes_beam_frame_driver_set_state(saved_beam_pc, saved_beam_wai);
#ifdef KDC_EXPERIMENTAL_BEAM_HDMA_STATE
    if (saved_beam_valid)
        snes_beam_frame_driver_set_hdma_event((uint64_t)saved_hdma_state[1] |
                                               ((uint64_t)saved_hdma_state[2] << 32));
#endif
#ifdef KDC_EXPERIMENTAL_LATE_NMI_STATE
    if (saved_beam_valid) {
        g_snes->lateNmiQueued = saved_late_nmi_state[1] != 0;
        g_snes->lateNmiDue = (uint64_t)saved_late_nmi_state[2] |
                             ((uint64_t)saved_late_nmi_state[3] << 32);
    }
#endif
#ifdef KDC_EXPERIMENTAL_PPU2_BUS_STATE
    if (saved_beam_valid) {
        g_ppu->ppu2OpenBus = (uint8_t)saved_ppu2_bus_state[1];
        g_ppu->hCount = (uint16_t)saved_ppu2_bus_state[2];
        g_ppu->vCount = (uint16_t)saved_ppu2_bus_state[3];
        g_ppu->hCountSecond = (saved_ppu2_bus_state[4] & 1u) != 0;
        g_ppu->vCountSecond = (saved_ppu2_bus_state[4] & 2u) != 0;
        g_ppu->countersLatched = (saved_ppu2_bus_state[4] & 4u) != 0;
    }
#endif
    saved_beam_valid = false;
}
#else
uint32_t KdcGameDigestExtra(void)
{
    return 0;
}

static const char *GameSnapshotIdentity(void)
{
    return KdcActiveRegion() == KDC_ROM_JAPAN ? "jp-kirby-legacy-v1" : NULL;
}

static void GameStateLoaded(uint32_t version)
{
    (void)version;
    if (!RtlIsRollbackLoad()) KdcRegionalStateLoaded();
    if (KdcActiveRegion() == KDC_ROM_USA && !PlannerRollback()) {
        UsaStateLoaded();
    }
}
#endif

static const char *GameSnapshotGuardIdentity(void)
{
    return KdcCpuSnapshotIdentity(GameSnapshotIdentity());
}

const char *KdcGameSnapshotIdentity(void)
{
    const char *identity = GameSnapshotIdentity();
    return identity ? identity : "kirby-execution-v1";
}

const RtlGameInfo kGameInfo = {
    .title = "kirbydreamcourse",
    .initialize = NULL,
    .frame_begin = GameFrameBegin,
    .frame_end = GameFrameEnd,
    .snapshot_allowed = GameSnapshotsAllowed,
    .run_frame = &GameRunOneFrame,
    .draw_ppu_frame = &GameDrawPpuFrame,
    .save_name_prefix = "save",
    .snapshot_guard_identity = &GameSnapshotGuardIdentity,
#ifdef KDC_EXPERIMENTAL_STATE
    .state_save_extra = &GameSaveExtra,
    .state_load_extra = &GameLoadExtra,
    .snapshot_preflight = &GameSnapshotPreflight,
#endif
    .on_state_loaded = &GameStateLoaded,
    .session_reset = &GameSessionReset,
    .hardware_reset = &GameHardwareReset,
};
