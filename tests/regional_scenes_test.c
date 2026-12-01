#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "regional_scenes.h"
#include "practice.h"
#include "game_rtl.h"
#include "course_view.h"
#include "common_rtl.h"
#include "cpu_state.h"
#include "snes/interp_bridge.h"
#include "snes/ppu.h"
#include "snes/snes.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

uint8 g_ram[0x20000];
uint8 *g_sram;
const uint8 *g_rom;
int g_sram_size = 8192;
Snes *g_snes;
Ppu *g_ppu;
int snes_frame_counter;

static uint8_t battery[8192], swapped_battery[8192];
static KdcRomRegion active;
static uint32_t redirect;
static unsigned preroll_frames, fast_forward_calls, reload_calls, cart_changed_calls;
static unsigned swap_calls;
static const uint8_t *swapped_rom;
static int swapped_size;
static bool speculative;

KdcRomRegion KdcActiveRegion(void) { return active; }
void KdcSetActiveRegion(KdcRomRegion region) { active = region; }
KdcRomRegion KdcIdentifyRom(const uint8_t *rom, size_t size) { (void)size; return (KdcRomRegion)rom[0]; }
KdcRegionSettings KdcReadRegionSettings(void) { return (KdcRegionSettings){0}; }

bool interp_bridge_add_pre_opcode_hook(uint32_t pc, InterpPreOpcodeHook hook)
{
    (void)pc; (void)hook; return true;
}
void interp_bridge_pre_opcode_redirect(uint32_t pc) { redirect = pc; }

bool RtlSpeculativeFrame(void) { return speculative; }
bool RtlReloadRom(const uint8_t *rom, int size)
{
    (void)rom; (void)size; ++reload_calls; return true;
}
void RtlSetBatteryImageOverride(const uint8_t *image) { (void)image; }
void RtlAudioSetFastForward(bool active) { (void)active; ++fast_forward_calls; }
void RtlRunPrerollFrame(void) { ++preroll_frames; }
void RtlSetRomCoverageIdentity(void) {}
static int apu_lock_depth, apu_locks, apu_unlocks, rollback_load_lock_depth;
void RtlApuLock(void) { ++apu_lock_depth; ++apu_locks; }
void RtlApuUnlock(void) { --apu_lock_depth; ++apu_unlocks; }
size_t RtlRollbackSnapshotBound(void) { return 16; }
size_t RtlRollbackSaveToMemory(void *data, size_t capacity)
{
    (void)data; (void)capacity; return 16;
}
static unsigned rollback_loads;
bool RtlRollbackLoadFromMemory(const void *data, size_t size)
{
    (void)data; (void)size; ++rollback_loads; rollback_load_lock_depth = apu_lock_depth; return true;
}
void snes_beam_frame_driver_draw_ppu_frame_state_only(void) {}
void snesrecomp_desktop_cart_changed(void) { ++cart_changed_calls; }
int snesrecomp_abspath(const char *path, char *out, size_t size)
{
    return snprintf(out, size, "%s", path) < (int)size;
}

bool snes_loadRom(Snes *snes, const uint8_t *data, int length)
{
    ++swap_calls; swapped_rom = data; swapped_size = length;
    snes->cart->rom = (uint8_t *)data; snes->cart->romSize = length;
    snes->cart->ram = swapped_battery; snes->cart->ramSize = sizeof(swapped_battery); return true;
}

int KdcDevEnabled(void) { return 0; }
bool KdcIsTitle(const Ppu *ppu) { (void)ppu; return true; }
static KdcPracticeView practice_view;
const KdcPracticeView *KdcPracticeCurrentView(void) { return &practice_view; }
const RtlGameInfo kGameInfo;

#include "../src/regional_scenes.c"

int main(void)
{
    static uint8_t usa[16], japan[16], cached_state[16];
    usa[0] = KDC_ROM_USA;
    japan[0] = KDC_ROM_JAPAN;
    static Snes snes;
    static Cart cart;
    static Ppu ppu;
    static Apu apu;
    static Spc spc;
    static Dsp dsp;
    snes.cart = &cart;
    snes.apu = &apu;
    apu.spc = &spc;
    apu.dsp = &dsp;
    spc.apu = &apu;
    dsp.apu_ram = apu.ram;
    g_snes = &snes;
    g_ppu = &ppu;
    g_sram = battery;
    primary = KDC_ROM_USA;
    title = KDC_ROM_JAPAN;
    intro = KDC_ROM_JAPAN;
    mixed = true;
    phase = TITLE;
    seek = COLD_BOOT;
    event = START_GAME;
    active = KDC_ROM_JAPAN;
    images[KDC_ROM_USA] = (RomImage){usa, sizeof(usa)};
    images[KDC_ROM_JAPAN] = (RomImage){japan, sizeof(japan)};
    primary_title_state = malloc(sizeof(cached_state));
    memcpy(primary_title_state, cached_state, sizeof(cached_state));
    primary_title_state_size = sizeof(cached_state);
    primary_title_state_valid = true;
    memset(primary_sram, 0x5a, sizeof(primary_sram));

    uint32_t inputs = 0;
    KdcRegionalBeforeFrame(&inputs);

    CHECK(active == KDC_ROM_USA);
    CHECK(rollback_loads == 1);
    CHECK(swap_calls == 1 && swapped_rom == usa && swapped_size == (int)sizeof(usa));
    CHECK(preroll_frames == 0);
    CHECK(fast_forward_calls == 0);
    CHECK(reload_calls == 0);
    CHECK(cart_changed_calls == 0);
    CHECK(inputs & SNES_PAD_START);
    CHECK(start_frames == 1);
    CHECK(rollback_load_lock_depth > 0);
    CHECK(apu_lock_depth == 0);
    CHECK(apu_locks == apu_unlocks);

    phase = BOOT;
    event = NO_EVENT;
    title = primary;
    active = primary;
    primary_title_state_valid = false;
    preroll_frames = 0;
    inputs = 0;
    KdcRegionalBeforeFrame(&inputs);
    CHECK(preroll_frames == 0);

    primary_title_state_valid = true;
    CHECK(KdcPrepareRegionalScenes(usa, sizeof(usa), "usa.sfc") == NULL);
    CHECK(!primary_title_state_valid);
    CHECK(primary_title_state == NULL);
    CHECK(primary_title_state_size == 0);
    return 0;
}
