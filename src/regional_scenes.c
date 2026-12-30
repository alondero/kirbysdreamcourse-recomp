#include "regional_scenes.h"
#include "decomp_scene_memory.h"

#include "beam_frame_driver.h"
#include "common_rtl.h"
#include "course_view.h"
#include "cpu_state.h"
#include "dev_start.h"
#include "decomp_routines.h"
#include "game_rtl.h"
#include "host_main.h"
#include "host_paths.h"
#include "practice.h"
#include "flow_points.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "snes_overlay_draw.h"
#include "snesrecomp_rom_identity.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t enter_title, title_loop, title_input, start_game, enter_attract;
    uint16_t idle_timer;
} SceneSites;

/* The routines and addresses that decomp_*.h name are those of the USA ROM. VOLUME and
 * CURRENT_SONG are the same in both. */
enum { JAPAN_SCREEN_TIMER = 0xea84 };

/* Title caller, idle loop, input check, Start/A branch and attract dispatch.
 * The PCs and WRAM timers belong to the verified revisions in rom_region.h. */
static const SceneSites sites[] = {
    [KDC_ROM_USA]   = {AT(KdcFlowRunTitle), AT(KdcFlowTitleFrame), AT(KdcFlowTitleInput),
                       AT(KdcFlowTitleAccepted), AT(KdcFlowEnterDemo), SCREEN_TIMER},
    [KDC_ROM_JAPAN] = {0x80ed51, 0x83b4a5, 0x83b4af, 0x83b4d3, 0x80ed6d, JAPAN_SCREEN_TIMER},
};

typedef struct {
    const uint8_t *data;
    size_t size;
} RomImage;

enum ScenePhase { BOOT, TITLE, ATTRACT, GAME };
enum SceneEvent { NO_EVENT, ENTER_TITLE, READY, START_GAME, ENTER_ATTRACT };
enum SeekTarget { COLD_BOOT, SEEK_TITLE, SEEK_ATTRACT };

static RomImage images[3];
static KdcRomRegion primary, title, intro;
static KdcRegionSettings overrides;
static bool override_title, override_intro;
static enum ScenePhase phase;
static enum SceneEvent event;
static enum SeekTarget seek;
static unsigned start_frames;
static bool mixed;
static uint8_t *primary_title_state;
static size_t primary_title_state_size;
static bool primary_title_state_valid;
static uint8_t primary_sram[8192];
static uint8_t *companion;

/* Both title layouts share the same VRAM addresses. The front of BG3's map
 * and character bank belongs to the gameplay ROM's menus and font. */
typedef struct {
    uint16_t colors[0x80], kirby_colors[0x20];
    uint16_t oam[0x100];
    uint8_t high_oam[0x20];
} TitlePaletteAndObjects;

static TitlePaletteAndObjects borrowed_art, live_art;
static uint16_t borrowed_vram[0x5c00], title_render_vram[0x8000];
static const uint16_t *live_render_vram;
static bool have_title_art;

static void CopyTitleVram(uint16_t *dst, const uint16_t *src)
{
    memcpy(dst, src, 0x4000 * sizeof(*dst));                    /* BG1/BG2 tiles */
    memcpy(dst + 0x4000, src + 0x4000, 0x400 * sizeof(*dst));   /* BG1 logo map */
    memcpy(dst + 0x4800, src + 0x4800, 0x400 * sizeof(*dst));   /* BG2 scenery map */
    memcpy(dst + 0x5680, src + 0x5680, 0x100 * sizeof(*dst));   /* BG3 copyright tiles */
    memcpy(dst + 0x5ac0, src + 0x5ac0, 0x140 * sizeof(*dst));   /* BG3 copyright rows */
}

static void CaptureTitlePaletteAndObjects(TitlePaletteAndObjects *art, const Ppu *ppu)
{
    memcpy(art->colors, ppu->cgram, sizeof(art->colors));
    memcpy(art->kirby_colors, ppu->cgram + 0xc0, sizeof(art->kirby_colors));
    memcpy(art->oam, ppu->oam, sizeof(art->oam));
    memcpy(art->high_oam, ppu->highOam, sizeof(art->high_oam));
}

/* Kirby Bowl draws Kirby in priority-2 objects using OBJ palettes 4/5
 * and the second OBJ character bank. The menu cursor has priority 3. */
static bool IsTitleKirby(const uint16_t *oam, unsigned slot)
{
    unsigned attr = oam[2 * slot + 1] >> 8;
    return (attr & 0x3d) == 0x29;
}

static void CopyTitleCursor(Ppu *ppu, const uint16_t *vram)
{
    /* The first four OAM slots can draw the cursor as one 16px object or
     * four 8px objects. Its tiles overlap the other edition's BG banks.
     * These four 2x2 tile blocks are free in both title layouts. */
    static const unsigned cursor_tiles[] = {0x1e6, 0x1e8, 0x1ea, 0x1ec};
    for (unsigned slot = 0; slot < 4; ++slot) {
        uint16_t *obj = &ppu->oam[2 * slot + 1];
        if ((*obj & 0x3000) != 0x3000) continue;
        unsigned tile = *obj & 0x1ff;
        unsigned width = ((ppu->highOam[0] >> (2 * slot)) & 2) ? 2 : 1;
        for (unsigned y = 0; y < width; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                unsigned src = (tile & ~0xfu) + y * 16 + ((tile + x) & 0xf);
                unsigned dst = cursor_tiles[slot] + y * 16 + x;
                memcpy(title_render_vram + dst * 16, vram + src * 16, 16 * sizeof(*vram));
            }
        }
        *obj = (*obj & ~0x1ffu) | cursor_tiles[slot];
    }
}

KdcRomRegion KdcRegionalApplyTitleArt(Ppu *ppu)
{
    if (!mixed || KdcRegionalBorrowed() || !have_title_art || !KdcIsTitle(ppu) || ppu->obsel)
        return KdcActiveRegion();

    const uint16_t *vram = PpuRenderVram(ppu);
    live_render_vram = ppu->renderVram;
    memcpy(title_render_vram, vram, sizeof(title_render_vram));
    CopyTitleVram(title_render_vram, borrowed_vram);
    ppu->renderVram = title_render_vram;
    CaptureTitlePaletteAndObjects(&live_art, ppu);
    memcpy(ppu->cgram, borrowed_art.colors, sizeof(borrowed_art.colors));
    if (primary == KDC_ROM_JAPAN) {
        for (unsigned slot = 0; slot < 128; ++slot)
            if (IsTitleKirby(ppu->oam, slot))
                ppu->oam[2 * slot] = (ppu->oam[2 * slot] & 0xff) | 0xe000;
    } else {
        /* Preserve the pose seen at handoff using the borrowed OBJ tiles.
         * Leave the running menu's cursor in its own slots. */
        memcpy(ppu->cgram + 0xc0, borrowed_art.kirby_colors, sizeof(borrowed_art.kirby_colors));
        unsigned dst = 116;
        for (unsigned slot = 0; slot < 128 && dst < 128; ++slot) {
            if (!IsTitleKirby(borrowed_art.oam, slot)) continue;
            memcpy(ppu->oam + 2 * dst, borrowed_art.oam + 2 * slot, 2 * sizeof(ppu->oam[0]));
            unsigned shift = 2 * (dst % 4);
            unsigned high = (borrowed_art.high_oam[slot / 4] >> (2 * (slot % 4))) & 3;
            ppu->highOam[dst / 4] = (ppu->highOam[dst / 4] & ~(3u << shift)) | (high << shift);
            ++dst;
        }
    }
    CopyTitleCursor(ppu, vram);
    return title;
}

void KdcRegionalRestoreTitleArt(Ppu *ppu)
{
    ppu->renderVram = live_render_vram;
    memcpy(ppu->cgram, live_art.colors, sizeof(live_art.colors));
    memcpy(ppu->cgram + 0xc0, live_art.kirby_colors, sizeof(live_art.kirby_colors));
    memcpy(ppu->oam, live_art.oam, sizeof(live_art.oam));
    memcpy(ppu->highOam, live_art.high_oam, sizeof(live_art.high_oam));
}

static KdcRomRegion ParseChoice(const char *value)
{
    if (!strcmp(value, "usa")) return KDC_ROM_USA;
    if (!strcmp(value, "japan")) return KDC_ROM_JAPAN;
    return KDC_ROM_UNKNOWN;
}

int KdcParseRegionalArgs(int *argc, char **argv)
{
    int count = 1;
    for (int i = 1; i < *argc; ++i) {
        const char *arg = argv[i];
        bool is_title = !strcmp(arg, "--title-region");
        bool is_intro = !strcmp(arg, "--intro-region");
        if (!is_title && !is_intro && strcmp(arg, "--companion-rom")) {
            argv[count++] = argv[i];
            continue;
        }
        if (++i >= *argc) {
            fprintf(stderr, "%s requires a value.\n", arg);
            return 0;
        }
        if (!is_title && !is_intro) {
            if (!snesrecomp_abspath(argv[i], overrides.companion, sizeof(overrides.companion))) {
                fputs("Could not resolve the companion ROM path.\n", stderr);
                return 0;
            }
        } else {
            KdcRomRegion region = ParseChoice(argv[i]);
            if (!region && strcmp(argv[i], "default")) {
                fprintf(stderr, "%s accepts default, usa or japan.\n", arg);
                return 0;
            }
            if (is_title) { overrides.title = region; override_title = true; }
            else { overrides.intro = region; override_intro = true; }
        }
    }
    argv[count] = NULL;
    *argc = count;
    return 1;
}

static uint8_t *LoadCompanion(const char *path, KdcRomRegion region, size_t size)
{
    FILE *file = path[0] ? fopen(path, "rb") : NULL;
    if (!file) return NULL;
    uint8_t *data = malloc(size);
    bool complete = data && fread(data, 1, size, file) == size &&
                    fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (complete && KdcIdentifyRom(data, size) == region) return data;
    free(data);
    return NULL;
}

const char *KdcPrepareRegionalScenes(const uint8_t *data, size_t size, const char *path)
{
    primary = KdcIdentifyRom(data, size);
    if (!primary) return "The loaded file does not match either supported headerless ROM.";
    if (primary == KDC_ROM_JAPAN && KdcDevEnabled())
        return "Developer hole starts require the USA ROM.";
    KdcSetActiveRegion(primary);
    images[primary] = (RomImage){data, size};
    free(primary_title_state);
    primary_title_state = NULL;
    primary_title_state_size = 0;
    primary_title_state_valid = false;
    KdcRegionSettings settings = KdcReadRegionSettings();
    if (!settings.enabled) settings.title = settings.intro = KDC_ROM_UNKNOWN;
    if (override_title) settings.title = overrides.title;
    if (override_intro) settings.intro = overrides.intro;
    title = settings.title ? settings.title : primary;
    intro = settings.intro ? settings.intro : primary;
    phase = BOOT;
    event = NO_EVENT;
    have_title_art = false;
    mixed = !KdcDevEnabled() && (title != primary || intro != primary);
    if (!mixed && !overrides.companion[0]) return NULL;

    KdcRomRegion other = primary == KDC_ROM_USA ? KDC_ROM_JAPAN : KDC_ROM_USA;
    const size_t other_size = other == KDC_ROM_JAPAN ? KDC_JAPAN_ROM_SIZE : KDC_USA_ROM_SIZE;
#ifdef __ANDROID__
    /* The importer keeps both ROMs together in internal app storage. */
    const char *filename = other == KDC_ROM_JAPAN ? "course-japan.sfc" : "course.sfc";
#else
    const char *filename = other == KDC_ROM_JAPAN ? KDC_JAPAN_ROM_FILE : SNESRECOMP_ROM_FILE;
#endif
    free(companion);
    companion = NULL;
    if (overrides.companion[0]) {
        companion = LoadCompanion(overrides.companion, other, other_size);
        if (!companion) return "The companion ROM must be a verified ROM from the other region.";
    } else {
        companion = LoadCompanion(settings.companion, other, other_size);
        if (!companion) {
            const char *last = strrchr(path, '/');
            const char *backslash = strrchr(path, '\\');
            if (backslash && (!last || backslash > last)) last = backslash;
            char sibling[kKdcRomPathMax];
            int len = snprintf(sibling, sizeof(sibling), "%.*s%s",
                               last ? (int)(last - path + 1) : 0, path, filename);
            if (len >= 0 && (size_t)len < sizeof(sibling))
                companion = LoadCompanion(sibling, other, other_size);
        }
        if (!companion) companion = LoadCompanion(filename, other, other_size);
    }
    if (companion) {
        images[other] = (RomImage){companion, other_size};
        return NULL;
    }
    mixed = false;
    if (override_title || override_intro)
        return "The selected scenes require both verified ROMs. Add a companion ROM.";
    fputs("Regional scenes: companion ROM unavailable. Using the selected game ROM for all scenes.\n",
          stderr);
    return NULL;
}

bool KdcRegionalMixEnabled(void) { return mixed; }
bool KdcRegionalBorrowed(void) { return mixed && KdcActiveRegion() != primary; }
bool KdcRegionalSeeking(void) { return seek != COLD_BOOT; }
bool KdcUseUsEnhancements(void) { return KdcActiveRegion() == KDC_ROM_USA && !KdcRegionalBorrowed(); }

static void Observe(CpuState *cpu, uint32_t pc)
{
    if (RtlSpeculativeFrame()) return;
    const SceneSites *s = &sites[KdcActiveRegion()];
    (void)cpu;
    pc |= 0x800000;
    if (pc == s->title_loop && seek == SEEK_ATTRACT) {
        /* Let the destination ROM take its own timeout and fade path. */
        g_ram[s->idle_timer] = 0;
        g_ram[s->idle_timer + 1] = 0;
    } else if (pc == s->title_input && seek == SEEK_TITLE) {
        /* The first idle-loop entry can precede a complete joypad poll. */
        event = READY;
    } else if (pc == s->enter_title) event = ENTER_TITLE;
    else if (pc == s->start_game) event = START_GAME;
    else if (pc == s->enter_attract) event = ENTER_ATTRACT;
}

#define JAPAN_TITLE_MENU_MUSIC_CALL 0x83b4ecu
#define JAPAN_TITLE_MENU_AFTER_MUSIC 0x83b4f0u

static void SkipJapanTitleMusicRestart(CpuState *cpu, uint32_t pc)
{
    (void)cpu;
    pc |= 0x800000;
    if (pc == JAPAN_TITLE_MENU_MUSIC_CALL)
        KdcFlowRedirect(JAPAN_TITLE_MENU_AFTER_MUSIC);
}

void KdcRegionalInstallHooks(void)
{
    bool ok = true;
    if (KdcActiveRegion() == KDC_ROM_JAPAN)
        ok = KdcFlowOn(JAPAN_TITLE_MENU_MUSIC_CALL, SkipJapanTitleMusicRestart);
    if (mixed) {
        const SceneSites *s = &sites[KdcActiveRegion()];
        ok = KdcFlowOn(s->enter_title, Observe) &&
             KdcFlowOn(s->title_loop, Observe) &&
             KdcFlowOn(s->title_input, Observe) &&
             KdcFlowOn(s->start_game, Observe) &&
             KdcFlowOn(s->enter_attract, Observe) && ok;
    }
    if (!ok) {
        fputs("Unable to register regional scene hooks.\n", stderr);
        abort();
    }
}

static bool LoadCartridge(KdcRomRegion region)
{
    const bool from_primary = KdcActiveRegion() == primary;
    if (g_sram_size != sizeof(primary_sram)) return false;
    if (from_primary) memcpy(primary_sram, g_sram, sizeof(primary_sram));
    if (kGameInfo.session_reset) kGameInfo.session_reset();
    RomImage image = images[region];
    if (!RtlReloadRom(image.data, (int)image.size)) return false;
    KdcSetActiveRegion(region);
    if (region == primary) memcpy(g_sram, primary_sram, sizeof(primary_sram));
    RtlSetBatteryImageOverride(region == primary ? NULL : primary_sram);
    return true;
}

static bool SeekCurrentScene(enum SeekTarget target)
{
    seek = target;
    event = NO_EVENT;
    enum SceneEvent wanted = target == SEEK_TITLE ? READY : ENTER_ATTRACT;
    RtlAudioSetFastForward(true);
    for (int i = 0; i < 600 && event != wanted; ++i) {
        RtlRunPrerollFrame();
        snes_beam_frame_driver_draw_ppu_frame_state_only();
    }
    RtlAudioSetFastForward(false);
    seek = COLD_BOOT;
    bool reached = event == wanted;
    event = NO_EVENT;
    return reached;
}

static bool ChangeScene(KdcRomRegion region, enum SeekTarget target)
{
    if (!LoadCartridge(region)) return false;
    if (target == COLD_BOOT) {
        snesrecomp_desktop_cart_changed();
        return true;
    }
    bool reached = SeekCurrentScene(target);
    snesrecomp_desktop_cart_changed();
    return reached;
}

static void CapturePrimaryTitle(void)
{
    if (title == primary || primary_title_state_valid || KdcActiveRegion() != primary) return;
    if (!SeekCurrentScene(SEEK_TITLE)) return;
    size_t capacity = RtlRollbackSnapshotBound();
    uint8_t *data = malloc(capacity);
    if (!data) return;
    size_t size = RtlRollbackSaveToMemory(data, capacity);
    if (size) {
        free(primary_title_state);
        primary_title_state = data;
        primary_title_state_size = size;
        primary_title_state_valid = true;
    } else {
        free(data);
    }
}

static bool SwapCartridgeImage(KdcRomRegion region)
{
    const bool from_primary = KdcActiveRegion() == primary;
    if (!g_snes || g_sram_size != (int)sizeof(primary_sram)) return false;
    if (from_primary) memcpy(primary_sram, g_sram, sizeof(primary_sram));
    RomImage image = images[region];
    if (!image.data || !snes_loadRom(g_snes, image.data, (int)image.size)) return false;
    g_rom = g_snes->cart->rom;
    g_sram = g_snes->cart->ram;
    g_sram_size = g_snes->cart->ramSize;
    KdcSetActiveRegion(region);
    if (region == primary) memcpy(g_sram, primary_sram, sizeof(primary_sram));
    RtlSetBatteryImageOverride(region == primary ? NULL : primary_sram);
    RtlSetRomCoverageIdentity();
    return true;
}

typedef struct {
    Apu apu;
    Spc spc;
    Dsp dsp;
} LiveAudioState;

static void CaptureLiveAudio(LiveAudioState *state)
{
    RtlApuLock();
    state->apu = *g_snes->apu;
    state->spc = *g_snes->apu->spc;
    state->dsp = *g_snes->apu->dsp;
    RtlApuUnlock();
}

static void RestoreLiveAudio(const LiveAudioState *state)
{
    RtlApuLock();
    *g_snes->apu = state->apu;
    *g_snes->apu->spc = state->spc;
    *g_snes->apu->dsp = state->dsp;
    RtlApuUnlock();
}

static bool RestorePrimaryTitle(void)
{
    if (!primary_title_state_valid) return false;
    const int live_frame = snes_frame_counter;
    const uint8_t music_control = g_ram[VOLUME];
    const uint16_t music_id = (uint16_t)(g_ram[CURRENT_SONG] | g_ram[CURRENT_SONG + 1] << 8);
    LiveAudioState audio;
    bool ok;
    RtlApuLock();
    CaptureLiveAudio(&audio);
    ok = SwapCartridgeImage(primary);
    if (ok) ok = RtlRollbackLoadFromMemory(primary_title_state, primary_title_state_size);
    if (ok) {
        snes_frame_counter = live_frame;
        memcpy(g_sram, primary_sram, sizeof(primary_sram));
        g_ram[VOLUME] = music_control;
        g_ram[CURRENT_SONG] = (uint8_t)music_id;
        g_ram[CURRENT_SONG + 1] = (uint8_t)(music_id >> 8);
        RestoreLiveAudio(&audio);
    }
    RtlApuUnlock();
    return ok;
}

void KdcRegionalBeforeFrame(uint32_t *inputs)
{
    if (!mixed || RtlSpeculativeFrame() || KdcDevEnabled()) return;
    const enum SceneEvent seen = event;
    event = NO_EVENT;
    if (seen == START_GAME) start_frames = 0;
    bool ok = true;
    if (phase == BOOT) {
        CapturePrimaryTitle();
        if (KdcActiveRegion() != title) ok = ChangeScene(title, COLD_BOOT);
        phase = TITLE;
    } else if (phase == TITLE && seen == START_GAME) {
        if (KdcRegionalBorrowed()) {
            have_title_art = KdcIsTitle(g_ppu) && !g_ppu->obsel;
            if (have_title_art) {
                CopyTitleVram(borrowed_vram, g_ppu->vram);
                CaptureTitlePaletteAndObjects(&borrowed_art, g_ppu);
            }
            ok = RestorePrimaryTitle();
            if (!ok) ok = ChangeScene(primary, SEEK_TITLE);
            if (ok) start_frames = 2;
        }
        phase = GAME;
    } else if (phase == TITLE && seen == ENTER_ATTRACT) {
        if (KdcActiveRegion() != intro) ok = ChangeScene(intro, SEEK_ATTRACT);
        phase = ATTRACT;
    } else if ((phase == GAME || phase == ATTRACT) && seen == ENTER_TITLE) {
        const KdcPracticeView *practice = KdcPracticeCurrentView();
        /* Keep the gameplay ROM behind its pickers and through the title
         * menu callback that closes a reset CPU or custom 2P session. */
        if (!KdcUseUsEnhancements() || (!practice->active && !practice->title_background)) {
            if (KdcActiveRegion() != title) ok = ChangeScene(title, SEEK_TITLE);
            phase = TITLE;
        }
    }
    if (ok) {
        if (start_frames) {
            *inputs |= SNES_PAD_START;
            --start_frames;
        }
        return;
    }
    fputs("Regional scene could not start. Returning to the selected game ROM.\n", stderr);
    if (!LoadCartridge(primary)) abort();
    mixed = false;
    snesrecomp_desktop_cart_changed();
}

void KdcRegionalReset(bool keep_gameplay_rom)
{
    /* Pending hole loads and active sessions need their gameplay ROM's
     * boot hooks, including a reset that reopens the Practice picker. */
    phase = keep_gameplay_rom ? GAME : BOOT;
    event = NO_EVENT;
    start_frames = 0;
}

void KdcRegionalStateLoaded(void)
{
    phase = GAME;
    event = NO_EVENT;
    start_frames = 0;
}
