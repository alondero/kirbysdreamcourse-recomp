/* See hole_retry.h and docs/casual-rules.md. */
#include "hole_retry.h"
#include "career_stats.h"

#include "common_rtl.h"
#include "course_orbit.h"
#include "course_sprites.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include "kdc_config.h"
#include "netplay.h"
#include "practice.h"
#ifndef __ANDROID__
#include "config.h"
#include "desktop/sdl_compat.h"
#endif
#include "replay.h"
#include "snes/snes.h"
#include "snes_osd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern Snes *g_snes;

enum {
    MENU_TEXT_DRAWN = 0x83afd8,    /* MenuOpened: the window is built and not uploaded yet */
    MENU_UPLOAD = 0x83afdc,        /* MenuUpload */

    /* Rows and columns of the window, ten rows of 32 tiles in WINDOW_TILES. */
    ROW_BYTES = 64, FIRST_ROW = 2, ROW_STEP = 2, ENTRIES = 4, CURSOR_COLUMN = 7, TEXT_COLUMN = 9,
    INSIDE_LEFT = 3, INSIDE_RIGHT = 28,
    TILE_BLANK = 0x3c1f, TILE_CURSOR = 0x3c40, TILE_TEXT = 0x3c00,
    RETRY_ENTRY = 1,               /* CONTINUE, RETRY HOLE, COURSE SELECT SCREEN, QUIT */

    BUTTON_A = 0x80, BUTTON_DOWN = 0x400, BUTTON_UP = 0x800,
};

static uint8_t *start;
static size_t start_size, start_capacity;
static bool have_start, wait_for_turn, copy_now;
static bool requested, retried, copying, loading;
static bool playback, playback_menu;
static bool menu_ours;             /* the open menu has our entry */
static bool menu_upload;           /* its cursor moved */
static unsigned menu_entry;
static uint32_t swallowed;

bool KdcHoleRetrySnapshotActive(void) { return copying || loading; }
bool KdcHoleRetryLoading(void) { return loading; }
bool KdcHoleRetryUsed(void) { return retried; }

static unsigned Word(const uint8_t *ram, unsigned address)
{
    return ram[address] | (unsigned)ram[address + 1] << 8;
}

static void Write(uint8_t *ram, unsigned address, unsigned value)
{
    ram[address] = (uint8_t)value;
    ram[address + 1] = (uint8_t)(value >> 8);
}

static bool Enabled(void)
{
    return playback ? playback_menu : KdcSettingsCurrent()->quick_retry && !KdcNetplayGated();
}

bool KdcHoleRetryInMenu(void) { return Enabled(); }

void KdcHoleRetryPlayback(bool playing, bool in_menu)
{
    static bool kept_menu;
    static unsigned kept_entry;
    if (playing && !playback) {
        kept_menu = menu_ours;
        kept_entry = menu_entry;
    }
    /* The menu that was open is back, too. */
    menu_ours = !playing && playback && kept_menu;
    if (menu_ours) menu_entry = kept_entry;
    playback = playing;
    playback_menu = playing && in_menu;
    requested = false;
}

void KdcHoleRetryForget(void)
{
    have_start = wait_for_turn = copy_now = requested = retried = false;
    menu_ours = menu_upload = false;
}

bool KdcHoleRetryAvailable(void)
{
    return have_start && !playback && Enabled();
}

bool KdcHoleRetryRequest(void)
{
    if (!KdcHoleRetryAvailable()) return false;
    requested = true;
    return true;
}

/* One player, on a hole of a course: not a demonstration or a lesson. */
static bool Offered(const uint8_t *ram)
{
    return Enabled() && !Word(ram, TWO_PLAYER) && !Word(ram, DEMO_MODE) && !Word(ram, LESSON) &&
           !Word(ram, FINAL_BATTLE) && !Word(ram, SINGLE_HOLE);
}

/* ---- The entry in the game's own menu ------------------------------------------------ */

static unsigned Tile(unsigned entry, unsigned column)
{
    return WINDOW_TILES + (FIRST_ROW + entry * ROW_STEP) * ROW_BYTES + 2 * column;
}

static void MenuAdd(uint8_t *ram)
{
    static const char text[] = "RETRY HOLE";
    /* Make room below CONTINUE: the two other entries move down. */
    for (unsigned entry = ENTRIES - 1; entry > RETRY_ENTRY; --entry)
        memcpy(ram + Tile(entry, INSIDE_LEFT), ram + Tile(entry - 1, INSIDE_LEFT),
               2 * (INSIDE_RIGHT + 1 - INSIDE_LEFT));
    for (unsigned column = INSIDE_LEFT; column <= INSIDE_RIGHT; ++column) {
        const unsigned i = column - TEXT_COLUMN;
        Write(ram, Tile(RETRY_ENTRY, column),
              column >= TEXT_COLUMN && i < sizeof(text) - 1
                  ? TILE_TEXT | KdcPracticeGuestGlyph(text[i]) : TILE_BLANK);
    }
    menu_ours = true;
    menu_upload = false;
    menu_entry = 0;
}

/* Our menu has one entry more than the game knows. The cursor is ours; when a choice is
 * made, the game is told which of its own three it was. */
static void MenuFrame(CpuState *cpu)
{
    uint8_t *ram = cpu->ram;
    unsigned pressed = Word(ram, PAD_PRESSED);
    unsigned entry = menu_entry;
    if ((pressed & BUTTON_UP) && entry) --entry;
    else if ((pressed & BUTTON_DOWN) && entry + 1 < ENTRIES) ++entry;
    pressed &= ~(unsigned)(BUTTON_UP | BUTTON_DOWN);
    if (entry != menu_entry) {
        Write(ram, Tile(menu_entry, CURSOR_COLUMN), TILE_BLANK);
        Write(ram, Tile(entry, CURSOR_COLUMN), TILE_CURSOR);
        menu_entry = entry;
        menu_upload = true;
    }
    if (entry == RETRY_ENTRY) {
        if ((pressed & BUTTON_A) && !playback) requested = true;
        pressed &= ~(unsigned)BUTTON_A;
    } else {
        Write(ram, MENU_CHOICE, entry ? entry - 1 : 0);
    }
    Write(ram, PAD_PRESSED, pressed);
    if (!menu_upload) return;
    /* Call the game's upload of the window and come back to this frame of aiming, which reaches
     * KdcFlowAimFrame a second time. A redirect ends the first pass, so the handlers registered
     * after this one only see the second: KdcHoleRetryInitialize goes before all of them. */
    menu_upload = false;
    const uint32_t back = AT(KdcFlowAimFrame) - 1;
    cpu->S = (uint16_t)(cpu->S - 3);
    Write(ram, (uint16_t)(cpu->S + 1), back & 0xffff);
    ram[(uint16_t)(cpu->S + 3)] = (uint8_t)(back >> 16);
    KdcFlowRedirect(MENU_UPLOAD);
}

/* ---- The hole's start ---------------------------------------------------------------- */

static void Observe(CpuState *cpu, uint32_t pc)
{
    uint8_t *ram = cpu->ram;
    switch (pc & 0x7fffff) {
    case KDC_SITE(KdcFlowEnterTitle):
    case KDC_SITE(KdcFlowCourseSelect):
    case KDC_SITE(KdcFlowLoadHole):
    case KDC_SITE(KdcFlowHoleFinished):
        if (!playback) KdcHoleRetryForget();
        break;
    case KDC_SITE(KdcFlowHoleLoaded):
        if (playback) break;
        KdcHoleRetryForget();
        wait_for_turn = true;
        break;
    case KDC_SITE(KdcFlowTurnBegin):
        if (wait_for_turn && !playback && Offered(ram)) copy_now = true;
        if (!playback) wait_for_turn = false;
        menu_ours = false;
        break;
    case MENU_TEXT_DRAWN & 0x7fffff:
        menu_ours = false;
        if (Offered(ram) && (have_start || playback)) MenuAdd(ram);
        break;
    case KDC_SITE(KdcFlowAimFrame):
        if (!Word(ram, MENU_OPEN)) menu_ours = false;
        if (menu_ours) MenuFrame(cpu);
        break;
    }
}

void KdcHoleRetryInitialize(void)
{
    static const uint32_t sites[] = {
        AT(KdcFlowEnterTitle), AT(KdcFlowCourseSelect), AT(KdcFlowLoadHole),
        AT(KdcFlowHoleFinished), AT(KdcFlowHoleLoaded), AT(KdcFlowTurnBegin),
        MENU_TEXT_DRAWN, AT(KdcFlowAimFrame),
    };
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!KdcFlowOn(sites[i], Observe)) {
            fputs("Unable to register quick retry\n", stderr);
            abort();
        }
}

void KdcHoleRetryFrameEnd(void)
{
    if (!copy_now) return;
    copy_now = false;
    copying = true;
    const size_t capacity = RtlSaveSnapshotToMemory(NULL, 0);
    if (capacity > start_capacity) {
        uint8_t *grown = realloc(start, capacity);
        if (grown) {
            start = grown;
            start_capacity = capacity;
        }
    }
    start_size = capacity && capacity <= start_capacity
        ? RtlSaveSnapshotToMemory(start, start_capacity) : 0;
    copying = false;
    have_start = start_size != 0;
    if (!have_start) fputs("Quick retry: could not copy the start of the hole\n", stderr);
}

static void Retry(void)
{
    loading = true;
    const bool ok = RtlLoadSnapshotFromMemory(start, start_size);
    loading = false;
    menu_ours = menu_upload = wait_for_turn = copy_now = false;
    if (!ok) {
        have_start = false;
        fputs("Quick retry: could not go back to the start of the hole\n", stderr);
        snes_osd_push("The hole could not be started again.", 3000);
        return;
    }
    KdcOrbitReset();
    KdcResetSprites(g_snes ? g_snes->ppu : NULL);
    retried = true;
    KdcReplayHoleRestarted();
    KdcCareerHoleRestarted();
    fputs("Quick retry: hole started again\n", stderr);
}

void KdcHoleRetryFrameBegin(uint32_t *inputs)
{
    if (requested) {
        requested = false;
        if (have_start) {
            /* The button that asked must be released before the aim sees it. */
            swallowed |= *inputs;
            Retry();
        }
    }
    swallowed &= *inputs;
    *inputs &= ~swallowed;
}

void KdcHoleRetryHostSample(void)
{
#ifndef __ANDROID__
    static const struct { SDL_Scancode scan; SDL_Keycode code; } kKeys[] = {
        [KDC_RETRY_KEY_BACKSPACE] = {SDL_SCANCODE_BACKSPACE, SDLK_BACKSPACE},
        [KDC_RETRY_KEY_R] = {SDL_SCANCODE_R, SDLK_r},
        [KDC_RETRY_KEY_F12] = {SDL_SCANCODE_F12, SDLK_F12},
    };
    static bool was_down;
    const int key = KdcSettingsCurrent()->retry_key;
    if (key == KDC_RETRY_KEY_NONE || !KdcHoleRetryAvailable()) { was_down = true; return; }
    const uint8_t *keys = snesrecomp_sdl_get_keyboard_state();
    if (!keys) return;
    const bool modified = SDL_GetModState() & (KMOD_CTRL | KMOD_ALT | KMOD_SHIFT | KMOD_GUI);
    const bool down = !modified && keys[kKeys[key].scan] && !KdcReplayOverlayVisible() &&
                      !KdcPracticeVisible() && !FindCmdForSdlKey(kKeys[key].code, SDL_GetModState());
    if (down && !was_down) KdcHoleRetryRequest();
    was_down = down;
#endif
}
