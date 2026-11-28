#include "regional_scenes.h"

#include "beam_frame_driver.h"
#include "common_rtl.h"
#include "cpu_state.h"
#include "dev_start.h"
#include "game_rtl.h"
#include "host_main.h"
#include "host_paths.h"
#include "snes/interp_bridge.h"
#include "snes_overlay_draw.h"
#include "snesrecomp_rom_identity.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t enter_title, title_loop, title_input, start_game, enter_attract;
    uint16_t idle_timer;
} SceneSites;

/* Title caller, idle loop, input check, Start/A branch and attract dispatch.
 * The PCs and WRAM timers belong to the verified revisions in rom_region.h. */
static const SceneSites sites[] = {
    [KDC_ROM_USA]   = {0x80f141, 0x83b647, 0x83b651, 0x83b675, 0x80f15d, 0xea82},
    [KDC_ROM_JAPAN] = {0x80ed51, 0x83b4a5, 0x83b4af, 0x83b4d3, 0x80ed6d, 0xea84},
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
static uint8_t primary_sram[8192];
static uint8_t *companion;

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
    KdcRegionSettings settings = KdcReadRegionSettings();
    if (!settings.enabled) settings.title = settings.intro = KDC_ROM_UNKNOWN;
    if (override_title) settings.title = overrides.title;
    if (override_intro) settings.intro = overrides.intro;
    title = settings.title ? settings.title : primary;
    intro = settings.intro ? settings.intro : primary;
    phase = BOOT;
    event = NO_EVENT;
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

void KdcRegionalInstallHooks(void)
{
    if (!mixed) return;
    const SceneSites *s = &sites[KdcActiveRegion()];
    if (!interp_bridge_add_pre_opcode_hook(s->enter_title, Observe) ||
        !interp_bridge_add_pre_opcode_hook(s->title_loop, Observe) ||
        !interp_bridge_add_pre_opcode_hook(s->title_input, Observe) ||
        !interp_bridge_add_pre_opcode_hook(s->start_game, Observe) ||
        !interp_bridge_add_pre_opcode_hook(s->enter_attract, Observe)) {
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

static bool ChangeScene(KdcRomRegion region, enum SeekTarget target)
{
    if (!LoadCartridge(region)) return false;
    if (target == COLD_BOOT) {
        snesrecomp_desktop_cart_changed();
        return true;
    }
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
    snesrecomp_desktop_cart_changed();
    return reached;
}

void KdcRegionalBeforeFrame(uint32_t *inputs)
{
    if (!mixed || RtlSpeculativeFrame() || KdcDevEnabled()) return;
    const enum SceneEvent seen = event;
    event = NO_EVENT;
    if (seen == START_GAME) start_frames = 0;
    bool ok = true;
    if (phase == BOOT) {
        if (KdcActiveRegion() != title) ok = ChangeScene(title, COLD_BOOT);
        phase = TITLE;
    } else if (phase == TITLE && seen == START_GAME) {
        if (KdcRegionalBorrowed()) {
            ok = ChangeScene(primary, SEEK_TITLE);
            if (ok) start_frames = 2;
        }
        phase = GAME;
    } else if (phase == TITLE && seen == ENTER_ATTRACT) {
        if (KdcActiveRegion() != intro) ok = ChangeScene(intro, SEEK_ATTRACT);
        phase = ATTRACT;
    } else if ((phase == GAME || phase == ATTRACT) && seen == ENTER_TITLE) {
        if (KdcActiveRegion() != title) ok = ChangeScene(title, SEEK_TITLE);
        phase = TITLE;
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

void KdcRegionalReset(void)
{
    phase = BOOT;
    event = NO_EVENT;
    start_frames = 0;
}

void KdcRegionalStateLoaded(void)
{
    phase = GAME;
    event = NO_EVENT;
    start_frames = 0;
}
