#include "practice.h"
#include "hole_editor.h"
#include "editor_view.h"
#include "course_pack.h"
#include "course_hud.h"
#include "dev_start.h"
#include "cpu_opponent.h"
#include "common_rtl.h"
#include "cpu_state.h"
#include "snes/interp_bridge.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "snes_overlay_draw.h"
#include "hd_pack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
Snes *g_snes;
int snes_frame_counter = 1;
uint8 *g_sram;
int g_sram_size = 8192;
static uint8_t ram[0x20000], battery[8192], ordinary_file[8192], practice_file[8192];

void PpuSetBackgroundSample(Ppu *ppu,
    bool (*sample)(const Ppu *, unsigned, int, int, uint16_t *, int *, int *, void *),
    void *context)
{
    ppu->backgroundSample = sample;
    ppu->backgroundSampleContext = context;
}

bool KdcIsCourse(const Ppu *ppu)
{
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x51 && ppu->bgXsc[1] == 0x59 &&
           ((ppu->screenEnabled[0] | ppu->screenEnabled[1]) & 2) != 0;
}
static char root[96] = "saves";
static bool write_ok = true;
static int resets;
static uint32_t redirect, sites[32];
static InterpPreOpcodeHook hooks[32];
static unsigned count;
static unsigned cpu_selected, cpu_selections, cpu_frames;
static bool planning, rollback_load;
void KdcCpuReset(void) {}
/* Replay integration is covered by tests/replay_test.c and the end-to-end
 * driver; the practice harness only needs inert entry points. */
static int replay_browser_opens, replay_record_toggles, replay_ghost_toggles;
void KdcReplayOpenBrowser(bool over_title) { (void)over_title; ++replay_browser_opens; }
void KdcReplayToggleRecord(void) { ++replay_record_toggles; }
void KdcReplayToggleGhost(void) { ++replay_ghost_toggles; }
bool KdcReplaysPracticeGhostEnabled(void) { return false; }
void KdcCpuSelect(unsigned d) { cpu_selected = d; ++cpu_selections; }
void KdcCpuFrame(uint32_t *inputs) { (void)inputs; ++cpu_frames; }
bool KdcCpuPlanning(void) { return planning; }
const char *KdcCpuName(unsigned d) { return d == 1 ? "EASY" : d == 2 ? "MEDIUM" : d == 3 ? "HARD" : "HUMAN"; }
bool RtlIsRollbackLoad(void) { return rollback_load; }


bool interp_bridge_add_pre_opcode_hook(uint32_t pc, InterpPreOpcodeHook hook)
{
    CHECK(count < 32); sites[count] = pc; hooks[count++] = hook; return true;
}
void interp_bridge_pre_opcode_redirect(uint32_t pc) { redirect = pc; }
const char *RtlSaveRoot(void) { return root; }
void RtlSetSaveRoot(const char *value) { snprintf(root, sizeof(root), "%s", value); }
void RtlSetQuickSaveRoot(const char *value) { CHECK(!value); }
int RtlWriteSram(void)
{
    if (!write_ok) return 0;
    memcpy(!strcmp(root, "saves") ? ordinary_file : practice_file, g_sram, 8192);
    return 1;
}
void RtlReadSram(void)
{
    CHECK(!strcmp(root, "saves/practice") || !strcmp(root, "saves/cpu") ||
          !strcmp(root, "saves/custom"));
    memcpy(g_sram, practice_file, 8192);
}
void RtlReset(int mode) { CHECK(mode == 1); ++resets; KdcDevReset(); KdcPracticeReset(); }
static void Observe(CpuState *cpu, uint32_t pc)
{
    bool matched = false;
    for (unsigned i = 0; i < count; ++i) {
        if (sites[i] == pc) {
            uint32_t before = redirect;
            matched = true;
            hooks[i](cpu, pc);
            if (redirect != before) return;
        }
    }
    CHECK(matched);
}
static void Tap(uint32_t button)
{
    uint32_t input = 0; KdcPracticeFrame(&input);
    input = button; KdcPracticeFrame(&input);
}
/* Model the guest's own root menu: column 11, two rows apart, with the
 * guest's labels drawn in the menu's tilemap the way its builder draws
 * them, over a cleared tilemap. */
static void SetGuestMenu(uint8_t *ram, unsigned count, unsigned first_y)
{
    static const char *const labels[] = {
        "1PLAY GAME", "2PLAY GAME", "DEMO PLAY", "MAP SELECT",
        "SOUND ROOM", "DANCE SELECT"
    };
    memset(ram + 0x39da, 0, 0x800);
    ram[0x1e4a] = (uint8_t)count;
    for (unsigned i = 0; i < count; ++i) {
        unsigned y = first_y + 2 * i;
        ram[0xea8e + i] = 11;
        ram[0xea97 + i] = (uint8_t)y;
        ram[0xeaa0 + i] = (uint8_t)i;
        for (unsigned c = 0; labels[i][c]; ++c) {
            unsigned at = 0x39da + 2 * (y * 32 + 11 + c);
            ram[at] = (uint8_t)KdcPracticeGuestGlyph(labels[i][c]);
            ram[at + 1] = 0x20;
        }
    }
}
/* Read a menu row back out of the tilemap. */
static const char *MenuRowText(const uint8_t *ram, unsigned y)
{
    static char text[32];
    unsigned n = 0;
    for (unsigned x = 11; x < 32; ++x) {
        unsigned glyph = ram[0x39da + 2 * (y * 32 + x)];
        if (!glyph) break;
        text[n++] = glyph == 31 ? ' ' : (char)(glyph + 32);
    }
    text[n] = 0;
    return text;
}
static void ChoosePlay(void) { for (int i = 0; i < 4; ++i) Tap(SNES_PAD_DOWN); Tap(SNES_PAD_A); }
static void OpenPause(void) { Tap(SNES_PAD_START); CHECK(KdcPracticeCurrentView()->screen == 2); }

static uint32_t LoromAddress(unsigned offset)
{
    return (((offset / 0x8000) + 0x80) << 16) | (0x8000 + (offset & 0x7fff));
}

static void PutTablePointer(uint8_t *rom, unsigned table, unsigned map, unsigned data_offset)
{
    uint32_t address = LoromAddress(data_offset);
    unsigned at = table + 3 * map;
    rom[at] = (uint8_t)address;
    rom[at + 1] = (uint8_t)(address >> 8);
    rom[at + 2] = (uint8_t)(address >> 16);
}

static unsigned PutLiteralStream(uint8_t *rom, unsigned at, const uint8_t *data, size_t length)
{
    while (length) {
        size_t chunk = length > 32 ? 32 : length;
        rom[at++] = (uint8_t)(chunk - 1);
        memcpy(rom + at, data, chunk);
        data += chunk;
        at += chunk;
        length -= chunk;
    }
    rom[at++] = 0xff;
    return at;
}

static void BuildImportFixture(uint8_t *rom)
{
    enum { MAP = 63, WIDTH = 62, HEIGHT = 6, CELLS = WIDTH * HEIGHT };
    uint8_t shape[CELLS] = {0}, object[CELLS] = {0}, elevation[CELLS] = {0}, edges[CELLS] = {0};
    shape[0] = shape[1] = shape[2] = 1;
    object[0] = 0x40;
    object[1] = 0x41;
    object[2] = 0x80;
    shape[4 * WIDTH + 61] = 1;
    elevation[4 * WIDTH + 61] = 15;
    object[4 * WIDTH + 61] = 0x0c;
    edges[4 * WIDTH + 61] = 15;
    shape[2 * WIDTH + 30] = 15;
    elevation[2 * WIDTH + 30] = 1;
    object[2 * WIDTH + 30] = 0x6f;
    edges[2 * WIDTH + 30] = 10;

    unsigned at = 0x50000;
    memset(rom, 0, 0x100000);
    PutTablePointer(rom, 0x42770, MAP, at);
    rom[at] = CELLS & 0xff;
    rom[at + 1] = CELLS >> 8;
    rom[at + 2] = WIDTH;
    rom[at + 4] = HEIGHT;
    at += 32;
    static const unsigned tables[] = {0x42a70, 0x42d70, 0x43070, 0x43370};
    const uint8_t *planes[] = {shape, object, elevation, edges};
    for (unsigned i = 0; i < 4; ++i) {
        PutTablePointer(rom, tables[i], MAP, at);
        at = PutLiteralStream(rom, at, planes[i], CELLS);
    }
    CHECK(at < 0x58000);
}

static void CheckImportFixtureSeedsEditor(void)
{
    static uint8_t fixture[0x100000];
    static Snes snes_state;
    static Cart cart;
    static uint32_t fb[256 * 224];
    BuildImportFixture(fixture);
    memset(&snes_state, 0, sizeof(snes_state));
    memset(&cart, 0, sizeof(cart));
    cart.rom = fixture;
    cart.romImageSize = sizeof(fixture);
    snes_state.cart = &cart;
    g_snes = &snes_state;

    Tap(SNES_PAD_DOWN);
    for (int i = 0; i < 7; ++i) Tap(SNES_PAD_RIGHT);
    Tap(SNES_PAD_DOWN);
    for (int i = 0; i < 7; ++i) Tap(SNES_PAD_RIGHT);
    for (int i = 0; i < 3; ++i) Tap(SNES_PAD_DOWN);
    CHECK(KdcPracticeCurrentView()->row == 5);
    Tap(SNES_PAD_A);
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BOARD);

    CHECK(kdc_editor.cells[5][4].terrain == 0);
    CHECK(kdc_editor.cells[4][61].terrain == 1);
    CHECK(kdc_editor.cells[4][61].height == 15);
    CHECK(kdc_editor.cells[4][61].object == 0x0c);
    CHECK(kdc_editor.cells[4][61].edges == 15);
    CHECK(kdc_editor.cells[2][30].terrain == 15);
    CHECK(kdc_editor.cells[2][30].height == 1);
    CHECK(kdc_editor.cells[2][30].object == 0x6f);
    CHECK(kdc_editor.cells[2][30].edges == 10);
    CHECK(kdc_editor.cells[5][0].terrain == 0);
    int width, height;
    KdcEditorDimensions(&width, &height);
    CHECK(width == 62 && height == 6);
    CHECK(kdc_editor.x == 61 && kdc_editor.y == 4);
    CHECK(!KdcEditorCheck());

    Tap(SNES_PAD_B);
    CHECK(KdcPracticeCurrentView()->screen == 1 && KdcPracticeCurrentView()->row == 5);
    memset(fb, 0, sizeof(fb));
    KdcPracticeDraw((uint8_t *)fb, 256 * 4, 256, 224);
    bool starts_at_edit_column = false, reaches_hole_end = false;
    for (int y = 196; y < 204; ++y) {
        for (int x = 72; x < 80; ++x)
            starts_at_edit_column |= fb[y * 256 + x] == 0xffffe890;
        for (int x = 176; x < 184; ++x)
            reaches_hole_end |= fb[y * 256 + x] == 0xffffe890;
    }
    CHECK(starts_at_edit_column && reaches_hole_end);
    Tap(SNES_PAD_DOWN);
    Tap(SNES_PAD_DOWN);
    for (int i = 0; i < 7; ++i) Tap(SNES_PAD_LEFT);
    Tap(SNES_PAD_DOWN);
    for (int i = 0; i < 7; ++i) Tap(SNES_PAD_LEFT);
    Tap(SNES_PAD_UP);
    Tap(SNES_PAD_UP);
    CHECK(KdcPracticeCurrentView()->row == 0 && !KdcPracticeCurrentView()->course &&
          !KdcPracticeCurrentView()->hole);
    g_snes = NULL;
}

static void CheckPracticeBadgeHudPlacement(void)
{
    static Snes snes_state;
    static Ppu ppu;
    static uint32_t fb[256 * 224];
    memset(&snes_state, 0, sizeof(snes_state));
    memset(&ppu, 0, sizeof(ppu));
    snes_state.ppu = &ppu;
    g_snes = &snes_state;

    ppu.bgmode = 9;
    ppu.bgXsc[0] = 0x51;
    ppu.bgXsc[1] = 0x59;
    ppu.bgXsc[2] = 0x3c;
    ppu.bgTileAdr = 0x400;
    ppu.screenEnabled[0] = 23;
    ppu.screenWindowed[0] = 19;
    ppu.inidisp = 15;
    ppu.obsel = 3;
    ppu.windowsel = 0x220000;
    ppu.cgwsel = 0x10;
    ppu.cgadsub = 0x33;
    ppu.fixedColor = 0x7fff;
    ppu.window1left = 128;
    ppu.window1right = 127;
    ppu.renderFlags = kPpuRenderFlags_NewRenderer;
    for (unsigned player = 0; player < 2; ++player)
        for (unsigned i = 0; i < 4; ++i) {
            unsigned slot = player * 4 + i;
            int x = player ? 208 : 16;
            int y = 171;
            ppu.oam[slot * 2] = (uint16_t)(x + (i & 1) * 16 + ((y + (i >> 1) * 16) << 8));
            ppu.oam[slot * 2 + 1] = (uint16_t)((player ? 0x35a8 : 0x33a0) + i * 2);
            ppu.highOam[slot / 4] |= (uint8_t)(2u << ((slot & 3) * 2));
        }
    ppu.vram[0x3c00 + 21 * 32 + 4] = 0x34e7;
    KdcPrepareHud(&ppu, ram, 96, true);

    /* Display blanked over scanlines 0..39 and enabled on scanlines 40..60:
     * no top strip was drawn, so KdcHudTopStripActive must stay false and the
     * badge must stay at y = 3 even though KdcHudActive is true at draw time. */
    ram[0x17ff] = 1;
    ppu.window1left = 128;
    ppu.window1right = 127;
    for (int line = 40; line <= 60; ++line)
        ppu.presentationPrepare(&ppu, line, NULL);
    CHECK(KdcHudActive(&ppu) && !KdcHudTopStripActive(&ppu));
    memset(fb, 0, sizeof(fb));
    KdcPracticeDraw((uint8_t *)fb, 256 * 4, 256, 224);
    CHECK(fb[3 * 256 + 84] == 0xff30206a && fb[38 * 256 + 84] == 0);

    /* 1P mode: top-center strip is inactive, so badge draws at y = 3. */
    ram[0x17ff] = 0;
    for (int line = 0; line < 36; ++line)
        ppu.presentationPrepare(&ppu, line, NULL);
    memset(fb, 0, sizeof(fb));
    KdcPracticeDraw((uint8_t *)fb, 256 * 4, 256, 224);
    CHECK(fb[3 * 256 + 84] == 0xff30206a && fb[38 * 256 + 84] == 0);

    /* 2P expanded Edge HUD: top-center strip active on scanlines 7..34 moves
     * badge to y = 38 even if end-of-frame scanline 223 disables hud.active. */
    ram[0x17ff] = 1;
    ppu.window1left = 128;
    ppu.window1right = 127;
    for (int line = 0; line < 36; ++line)
        ppu.presentationPrepare(&ppu, line, NULL);
    ppu.window1left = 0;
    ppu.window1right = 255;
    ppu.presentationPrepare(&ppu, 223, NULL);
    CHECK(!KdcHudActive(&ppu) && KdcHudTopStripActive(&ppu));
    /* Late register writes after the top strip (scanlines 7..34) must not
     * clear the latched top-strip state at end-of-frame draw time. */
    ppu.hScroll[2] = 1;
    CHECK(KdcHudTopStripActive(&ppu));
    ppu.hScroll[2] = 0;
    ppu.inidisp = 14;
    CHECK(KdcHudTopStripActive(&ppu));
    ppu.inidisp = 15;
    memset(fb, 0, sizeof(fb));
    KdcPracticeDraw((uint8_t *)fb, 256 * 4, 256, 224);
    CHECK(fb[38 * 256 + 84] == 0xff30206a && fb[3 * 256 + 84] == 0);

    /* Run-ahead model: speculative frames advance snes_frame_counter during
     * RunaheadCapture (which calls GameDrawPpuFrame -> KdcPrepareHud), then
     * snes_runahead restores snes_frame_counter before KdcPracticeDraw. The
     * badge must still follow the presented speculative draw at y = 38. */
    int saved_counter = snes_frame_counter;
    snes_frame_counter = saved_counter + 2;
    KdcPrepareHud(&ppu, ram, 96, true);
    ppu.window1left = 128;
    ppu.window1right = 127;
    for (int line = 0; line < 36; ++line)
        ppu.presentationPrepare(&ppu, line, NULL);
    snes_frame_counter = saved_counter;
    CHECK(KdcHudTopStripActive(&ppu));
    memset(fb, 0, sizeof(fb));
    KdcPracticeDraw((uint8_t *)fb, 256 * 4, 256, 224);
    CHECK(fb[38 * 256 + 84] == 0xff30206a && fb[3 * 256 + 84] == 0);

    /* On a subsequent forced-blank frame, GameDrawPpuFrame calls KdcPrepareHud
     * at the start of the draw and ppu_runLine skips presentationPrepare; the
     * previous frame's top_strip latch must be cleared. */
    ++snes_frame_counter;
    ppu.inidisp = 0x80;
    KdcPrepareHud(&ppu, ram, 96, true);
    CHECK(!KdcHudTopStripActive(&ppu));
    memset(fb, 0, sizeof(fb));
    KdcPracticeDraw((uint8_t *)fb, 256 * 4, 256, 224);
    CHECK(fb[3 * 256 + 84] == 0xff30206a && fb[38 * 256 + 84] == 0);
    ppu.inidisp = 15;

    /* Next frame in 1P mode resets top_strip in KdcPrepareHud and restores y = 3. */
    KdcPrepareHud(&ppu, ram, 96, true);
    ram[0x17ff] = 0;
    ppu.window1left = 128;
    ppu.window1right = 127;
    for (int line = 0; line < 36; ++line)
        ppu.presentationPrepare(&ppu, line, NULL);
    memset(fb, 0, sizeof(fb));
    KdcPracticeDraw((uint8_t *)fb, 256 * 4, 256, 224);
    CHECK(fb[3 * 256 + 84] == 0xff30206a && fb[38 * 256 + 84] == 0);
    g_snes = NULL;
}

/* An installed texture pack that does not cover a portrait character must
 * leave the game's own pixels visible, not an empty hole in the panel. */
static void CheckPortraitPackChange(void)
{
    static Snes snes_state;
    static Cart cart;
    static uint8_t rom[0x100000];
    static uint32_t fb[1024 * 896];
    static uint8_t pack[24 + 16 + 32 * 32 * 5];
    memset(&snes_state, 0, sizeof(snes_state));
    memset(&cart, 0, sizeof(cart));
    memset(rom, 0, sizeof(rom));
    memset(rom, 0xff, 0x400);                  /* every portrait pixel uses colour 15 */
    rom[0x14 * 0x8000 + 0x2849 + 29] = 0x7c;   /* colour 14 = pure blue */
    rom[0x14 * 0x8000 + 0x2849 + 30] = 0x1f;   /* colour 15 = pure red */
    cart.rom = rom;
    cart.romImageSize = sizeof(rom);
    snes_state.cart = &cart;
    g_snes = &snes_state;
    memset(pack, 0, sizeof(pack));
    memcpy(pack, "KDCHDUI1", 8);
    pack[8] = 1; pack[12] = 1; pack[16] = 4;
    pack[24] = 1;                              /* one entry for an unrelated character */
    pack[34] = 4; pack[35] = 4; pack[32] = 0xff; pack[33] = 0xff;
    pack[36] = 40;
    CHECK(KdcHdPackLoadMemory(pack, sizeof(pack)));
    memset(fb, 0, sizeof(fb));
    KdcPracticeDrawHd((uint8_t *)fb, 1024 * 4, 256, 224, 4);
    CHECK(fb[(145 * 4) * 1024 + 97 * 4] == 0xffff0000);

    /* Replace the pack without changing the selected ability or its palette. */
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (unsigned i = 0; i < 32; ++i)
        hash = (hash ^ 0xffu) * UINT64_C(0x100000001b3);
    for (unsigned i = 0; i < 8; ++i)
        pack[24 + i] = (uint8_t)(hash >> (8 * i));
    for (unsigned i = 40; i < sizeof(pack); i += 5) {
        pack[i] = 14;
        pack[i + 2] = 255;
    }
    CHECK(KdcHdPackLoadMemory(pack, sizeof(pack)));
    KdcPracticeDrawHd((uint8_t *)fb, 1024 * 4, 256, 224, 4);
    CHECK(fb[(145 * 4) * 1024 + 97 * 4] == 0xff0000ff);
    KdcHdPackUnload();
    g_snes = NULL;
}


static bool PointerFrame(float x, float y, bool present, bool down)
{
    KdcPracticePointerInput(x, y, present, down, 256);
    uint32_t input = 0;
    return KdcPracticeFrame(&input);
}

static bool PointerTap(float x, float y)
{
    bool down_continue = PointerFrame(x, y, true, true);
    bool up_continue = PointerFrame(x, y, true, false);
    return down_continue && up_continue;
}

static bool EditorInputFrame(float x, float y, bool present, unsigned buttons,
                             float wheel_y, uint32_t keys)
{
    KdcEditorInput input = {
        .x = x, .y = y, .frame_width = 256, .present = present,
        .buttons = buttons, .wheel_y = wheel_y, .keys = keys
    };
    KdcPracticeEditorInput(&input);
    uint32_t pads = 0;
    return KdcPracticeFrame(&pads);
}

static void EditorKeyTap(uint32_t keys)
{
    CHECK(EditorInputFrame(0, 0, false, 0, 0, keys));
    CHECK(EditorInputFrame(0, 0, false, 0, 0, 0));
}

static void CellPoint(int wanted_x, int wanted_y, int *point_x, int *point_y)
{
    for (int y = 37; y < 198; ++y)
        for (int x = 0; x < 256; ++x) {
            int cell_x, cell_y;
            if (KdcEditorViewCellAt((float)x, (float)y, 256, &cell_x, &cell_y) &&
                cell_x == wanted_x && cell_y == wanted_y) {
                *point_x = x;
                *point_y = y;
                return;
            }
        }
    CHECK(!"cell point not found");
}

static void CheckEditorPointerControls(void)
{
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BOARD);
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    CHECK(kdc_editor.x == 4 && kdc_editor.y == 5);
    uint32_t input = 0;
    CHECK(KdcPracticeFrame(&input));

    /* A stationary press near the camera pan boundary still counts as one
     * click even after the camera recentres the newly-selected cell. It arms
     * that cell without painting; the following click paints it. */
    int pan_x, pan_y;
    CellPoint(4, 4, &pan_x, &pan_y);
    CHECK(PointerFrame((float)pan_x, (float)pan_y, true, true));
    for (int i = 0; i < 4; ++i)
        CHECK(PointerFrame((float)pan_x, (float)pan_y, true, true));
    CHECK(PointerFrame((float)pan_x, (float)pan_y, true, false));
    CHECK(kdc_editor.x == 4 && kdc_editor.y == 4 && !kdc_editor.cells[4][4].object);
    CellPoint(4, 4, &pan_x, &pan_y);
    CHECK(PointerTap((float)pan_x, (float)pan_y));
    CHECK(kdc_editor.cells[4][4].object == 0x0c);
    kdc_editor.cells[4][4].object = 0;
    kdc_editor.x = 4;
    kdc_editor.y = 5;

    /* With a flat 12x12 hole the initial camera is fixed at (256,928). The
     * centres of cells (4,5), (5,5), (6,5), (7,5) and (8,5) are therefore
     * logical frame coordinates (64,96), (96,112), (128,128), (160,144) and
     * (192,160). */
    CHECK(PointerFrame(96, 112, true, false));
    CHECK(kdc_editor.x == 5 && kdc_editor.y == 5 && !kdc_editor.cells[5][5].object);
    kdc_editor.x = 4;
    CHECK(PointerFrame(120, 112, true, false));
    CHECK(kdc_editor.x == 5 && kdc_editor.y == 5);

    /* The first press and release only confirms the touched cell. Pressing the
     * already-selected cell applies the active brush. */
    CHECK(PointerTap(96, 112));
    CHECK(!kdc_editor.cells[5][5].object);
    CHECK(PointerFrame(96, 112, true, true));
    CHECK(kdc_editor.cells[5][5].object == 0x0c);
    CHECK(PointerFrame(96, 112, true, false));

    /* Category tabs are direct controls. */
    CHECK(PointerTap(20, 24));
    CHECK(kdc_editor.category == EDIT_TERRAIN);

    /* The brush button opens the brush menu, and rows choose directly. Row two
     * of the GROUND group is GAP. */
    CHECK(PointerTap(30, 216));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BRUSHES);
    CHECK(PointerTap(100, 82));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BOARD);
    CHECK(kdc_editor.brush[kdc_editor.category] == 1);

    /* Moving while pressed paints the starting cell and every newly-entered
     * cell even when the starting cell was not already selected. */
    CHECK(PointerFrame(128, 128, true, true));
    CHECK(PointerFrame(160, 144, true, true));
    CHECK(PointerFrame(160, 144, true, false));
    CHECK(!kdc_editor.cells[5][6].terrain && !kdc_editor.cells[5][7].terrain);

    /* Brush-menu group text cycles through terrain groups without closing. */
    CHECK(PointerTap(30, 216));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BRUSHES);
    unsigned group = kdc_editor.group[kdc_editor.category];
    CHECK(PointerTap(100, 52));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BRUSHES);
    CHECK(KdcPracticeCurrentView()->editor_group == (int)group + 1);
    CHECK(PointerFrame(100, 185, true, true));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BOARD);
    CHECK(PointerFrame(100, 185, true, false));

    /* Releasing a simple board tap ends that press. A later category-tab drag
     * must not reuse its cell as the start of a paint stroke. */
    int start_x, start_y, end_x, end_y;
    CellPoint(4, 5, &start_x, &start_y);
    CellPoint(8, 5, &end_x, &end_y);
    CHECK(PointerTap((float)start_x, (float)start_y));
    CHECK(kdc_editor.cells[5][4].terrain);
    CHECK(PointerFrame(20, 24, true, true));
    CHECK(PointerFrame((float)end_x, (float)end_y, true, true));
    CHECK(PointerFrame((float)end_x, (float)end_y, true, false));
    CHECK(kdc_editor.cells[5][4].terrain && kdc_editor.cells[5][8].terrain);

    /* The file menu supports slot arrows, save/load rows and the bottom
     * cancel area. Loading a hole also clears any previously armed cell. */
    CellPoint(4, 5, &start_x, &start_y);
    CHECK(PointerTap((float)start_x, (float)start_y));
    CHECK(kdc_editor.cells[5][4].terrain);
    CHECK(PointerTap(155, 216));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_FILES);
    int slot = kdc_editor.slot;
    CHECK(PointerTap(180, 58));
    CHECK(kdc_editor.slot == slot + 1);
    CHECK(PointerTap(120, 82));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BOARD);
    CHECK(PointerTap(155, 216));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_FILES);
    CHECK(PointerTap(120, 98));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BOARD);
    CellPoint(4, 5, &start_x, &start_y);
    CHECK(PointerTap((float)start_x, (float)start_y));
    CHECK(kdc_editor.cells[5][4].terrain);
    CellPoint(4, 5, &start_x, &start_y);
    CHECK(PointerTap((float)start_x, (float)start_y));
    CHECK(!kdc_editor.cells[5][4].terrain);
    CHECK(PointerTap(155, 216));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_FILES);
    CHECK(PointerTap(120, 180));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BOARD);

    /* A right-click erase is independent of the active category. Undo and
     * redo are keyboard-level editor operations and reverse that stroke. */
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    kdc_editor.cells[5][5].object = 0x40;
    kdc_editor.cells[5][5].edges = 15;
    ++kdc_editor.revision;
    CHECK(EditorInputFrame(96, 112, true, KDC_EDITOR_MOUSE_SECONDARY, 0, 0));
    CHECK(EditorInputFrame(96, 112, true, 0, 0, 0));
    CHECK(!kdc_editor.cells[5][5].object && !kdc_editor.cells[5][5].edges &&
          kdc_editor.cells[5][5].terrain && kdc_editor.category == EDIT_TEE);
    EditorKeyTap(KDC_EDITOR_KEY_UNDO);
    CHECK(kdc_editor.cells[5][5].object == 0x40 && kdc_editor.cells[5][5].edges == 15);
    EditorKeyTap(KDC_EDITOR_KEY_REDO);
    CHECK(!kdc_editor.cells[5][5].object && !kdc_editor.cells[5][5].edges);

    /* Keyboard view, category, brush and height controls act directly on the
     * board without opening the controller-oriented brush menu. */
    EditorKeyTap(KDC_EDITOR_KEY_TOGGLE_ORBIT);
    CHECK(KdcPracticeCurrentView()->editor_orbit);
    EditorKeyTap(KDC_EDITOR_KEY_TOGGLE_ORBIT);
    CHECK(!KdcPracticeCurrentView()->editor_orbit);
    EditorKeyTap(KDC_EDITOR_KEY_CATEGORY_TERRAIN);
    CHECK(kdc_editor.category == EDIT_TERRAIN);
    EditorKeyTap(KDC_EDITOR_KEY_CATEGORY_CLEAR);
    CHECK(kdc_editor.category == EDIT_CLEAR);
    EditorKeyTap(KDC_EDITOR_KEY_CATEGORY_TERRAIN);
    int brush = kdc_editor.brush[EDIT_TERRAIN];
    EditorKeyTap(KDC_EDITOR_KEY_BRUSH_NEXT);
    CHECK(kdc_editor.brush[EDIT_TERRAIN] == brush + 1);
    int terrain_group = kdc_editor.group[EDIT_TERRAIN];
    EditorKeyTap(KDC_EDITOR_KEY_GROUP_NEXT);
    CHECK(kdc_editor.group[EDIT_TERRAIN] == terrain_group + 1 &&
          kdc_editor.brush[EDIT_TERRAIN] == 0);
    kdc_editor.x = 5;
    kdc_editor.y = 5;
    kdc_editor.cells[5][5].height = 0;
    EditorKeyTap(KDC_EDITOR_KEY_RAISE);
    CHECK(kdc_editor.cells[5][5].height == 1);
    EditorKeyTap(KDC_EDITOR_KEY_LOWER);
    CHECK(kdc_editor.cells[5][5].height == 0);
    EditorKeyTap(KDC_EDITOR_KEY_UNDO);
    CHECK(kdc_editor.cells[5][5].height == 1);

    /* The mouse wheel adjusts elevation in the fixed 2D board view. Ordinary
     * left-button paint strokes are part of the same undo history. */
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    kdc_editor.x = 5;
    kdc_editor.y = 5;
    CHECK(EditorInputFrame(96, 112, true, 0, 1, 0));
    CHECK(kdc_editor.cells[5][5].height == 1);
    CHECK(EditorInputFrame(96, 112, true, 0, -1, 0));
    CHECK(kdc_editor.cells[5][5].height == 0);
    CHECK(EditorInputFrame(96, 112, true, 0, 0, 0));
    CHECK(PointerTap(96, 112));
    CHECK(PointerFrame(96, 112, true, true));
    CHECK(kdc_editor.cells[5][5].object == 0x0c);
    CHECK(PointerFrame(96, 112, true, false));
    EditorKeyTap(KDC_EDITOR_KEY_UNDO);
    CHECK(!kdc_editor.cells[5][5].object);

    /* A cumulative brush is applied once per cell during a drag, not once per
     * mouse-movement frame spent inside that cell. */
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    kdc_editor.category = EDIT_TERRAIN;
    kdc_editor.group[EDIT_TERRAIN] = 0;
    kdc_editor.brush[EDIT_TERRAIN] = 2; /* RAISE */
    CHECK(EditorInputFrame(96, 112, true, KDC_EDITOR_MOUSE_PRIMARY, 0, 0));
    CHECK(EditorInputFrame(97, 112, true, KDC_EDITOR_MOUSE_PRIMARY, 0, 0));
    CHECK(EditorInputFrame(97.5f, 112, true, KDC_EDITOR_MOUSE_PRIMARY, 0, 0));
    CHECK(EditorInputFrame(96.5f, 112.5f, true, KDC_EDITOR_MOUSE_PRIMARY, 0, 0));
    CHECK(EditorInputFrame(96.5f, 112.5f, true, 0, 0, 0));
    CHECK(kdc_editor.cells[5][5].height == 1);

    /* Wheel elevation is a board control, not an action for the top or bottom
     * UI bars even when board geometry projects underneath them. */
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    int bar_x = -1, bar_y = -1, bar_cell_x = -1, bar_cell_y = -1;
    for (int y = 0; y < 224 && bar_x < 0; ++y) {
        if (y >= 37 && y < 198) continue;
        for (int x = 0; x < 256; ++x) {
            int cell_x, cell_y;
            if (KdcEditorViewCellAt((float)x, (float)y, 256, &cell_x, &cell_y)) {
                bar_x = x;
                bar_y = y;
                bar_cell_x = cell_x;
                bar_cell_y = cell_y;
                break;
            }
        }
    }
    CHECK(bar_x >= 0);
    CHECK(EditorInputFrame((float)bar_x, (float)bar_y, true, 0, 1, 0));
    CHECK(kdc_editor.cells[bar_cell_y][bar_cell_x].height == 0);

    /* A no-op LOWER at height zero must not erase the redo branch. */
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    kdc_editor.x = 5;
    kdc_editor.y = 5;
    kdc_editor.cells[5][5].height = 0;
    EditorKeyTap(KDC_EDITOR_KEY_RAISE);
    CHECK(kdc_editor.cells[5][5].height == 1);
    EditorKeyTap(KDC_EDITOR_KEY_UNDO);
    CHECK(kdc_editor.cells[5][5].height == 0);
    EditorKeyTap(KDC_EDITOR_KEY_LOWER);
    CHECK(kdc_editor.cells[5][5].height == 0);
    EditorKeyTap(KDC_EDITOR_KEY_REDO);
    CHECK(kdc_editor.cells[5][5].height == 1);

    /* No-op height commands do not fill the fixed-size undo history with
     * duplicate snapshots. Sixty-four of them would otherwise evict the real
     * checkpoint for the successful RAISE. */
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    kdc_editor.x = 5;
    kdc_editor.y = 5;
    kdc_editor.cells[5][5].height = 0;
    kdc_editor.cells[5][6].height = 0;
    EditorKeyTap(KDC_EDITOR_KEY_RAISE);
    CHECK(kdc_editor.cells[5][5].height == 1);
    kdc_editor.x = 6;
    for (int i = 0; i < 64; ++i)
        EditorKeyTap(KDC_EDITOR_KEY_LOWER);
    EditorKeyTap(KDC_EDITOR_KEY_UNDO);
    CHECK(kdc_editor.cells[5][5].height == 0);

    /* Right-click erase remains available immediately after painting the same
     * cell, and clicks in the bottom action row do not erase through the UI. */
    memset(&kdc_editor, 0, sizeof(kdc_editor));
    KdcEditorOpen();
    CHECK(PointerTap(96, 112));
    CHECK(PointerFrame(96, 112, true, true));
    CHECK(kdc_editor.cells[5][5].object == 0x0c);
    CHECK(PointerFrame(96, 112, true, false));
    CHECK(EditorInputFrame(96, 112, true, KDC_EDITOR_MOUSE_SECONDARY, 0, 0));
    CHECK(EditorInputFrame(96, 112, true, 0, 0, 0));
    CHECK(!kdc_editor.cells[5][5].object);
    kdc_editor.cells[5][5].object = 0x40;
    ++kdc_editor.revision;
    CHECK(EditorInputFrame(96, 112, true, KDC_EDITOR_MOUSE_SECONDARY, 0, 0));
    CHECK(EditorInputFrame(96, 112, true, 0, 0, 0));
    CHECK(!kdc_editor.cells[5][5].object);
    kdc_editor.cells[5][5].object = 0x40;
    ++kdc_editor.revision;
    CHECK(EditorInputFrame(96, 216, true, KDC_EDITOR_MOUSE_SECONDARY, 0, 0));
    CHECK(EditorInputFrame(96, 216, true, 0, 0, 0));
    CHECK(kdc_editor.cells[5][5].object == 0x40);

    /* A keyboard chord used for an editor command must not simultaneously act
     * as the SNES key physically underneath it (Z is keyboard B by default). */
    KdcEditorInput chord = {
        .frame_width = 256, .keys = KDC_EDITOR_KEY_UNDO
    };
    KdcPracticeEditorInput(&chord);
    uint32_t pads = SNES_PAD_B;
    CHECK(KdcPracticeFrame(&pads));
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BOARD);
    chord.keys = 0;
    KdcPracticeEditorInput(&chord);
    pads = 0;
    CHECK(KdcPracticeFrame(&pads));

    /* Bottom-row editor actions remain directly clickable. Back from the
     * title editor ends the practice session, so that transition replaces the
     * guest frame just like the controller B path. */
    CHECK(!PointerFrame(220, 216, true, true));
    CHECK(KdcPracticeCurrentView()->screen != KDC_EDITOR_BOARD);
    CHECK(PointerFrame(220, 216, true, false));
    PointerFrame(0, 0, false, false);
}

int main(void)
{
    kdc_editor.slot = 1;
    CHECK(!strcmp(KdcEditorFile(false), "HOLE LOADED"));
    kdc_editor.slot = 0;
    CHECK(!strcmp(KdcEditorFile(true), "HOLE SAVED"));
    kdc_editor.slot = 2;
    CHECK(!strcmp(KdcEditorFile(false), "HOLE LOADED"));
    CHECK(kdc_editor.cells[0][0].object == 12 && kdc_editor.cells[0][1].object == 0x40 &&
          kdc_editor.cells[0][2].object == 0x41 && kdc_editor.min_width == 12 &&
          kdc_editor.min_height == 12);

    g_sram = battery;
    memset(battery, 0xa5, sizeof(battery));
    memset(practice_file, 0x33, sizeof(practice_file));
    KdcDevInitialize(); KdcPracticeInitialize();
    CHECK(count == 13 && KdcPracticeSnapshotsAllowed());
    uint32_t ordinary_input = SNES_PAD_A;
    CHECK(KdcPracticeFrame(&ordinary_input));
    KdcPracticeReset();
    ordinary_input = SNES_PAD_A;
    CHECK(KdcPracticeFrame(&ordinary_input) && ordinary_input == SNES_PAD_A);
    KdcPracticeStateLoaded();
    ordinary_input = SNES_PAD_A;
    CHECK(KdcPracticeFrame(&ordinary_input) && ordinary_input == SNES_PAD_A);
    CpuState cpu = {0}; cpu.ram = ram; cpu.S = 0x1f00; cpu.D = 0x1e00;
    ram[0x4b] = 1; /* Real menu uses a nonzero direct page. */
    SetGuestMenu(ram, 3, 9);
    Observe(&cpu, 0x83bbd8); CHECK(ram[0x1e4a] == 3); /* not root menu */
    ram[cpu.S + 1] = 0x46; ram[cpu.S + 2] = 0xbb;
    ram[cpu.S + 3] = 0x44; ram[cpu.S + 4] = 0xb7;
    Observe(&cpu, 0x83bbd8);
    /* The title menu reads 1 PLAY GAME, 1P VS CPU, 2 PLAY GAME, PRACTICE,
     * HOLE EDITOR and DEMO PLAY. */
    CHECK(ram[0x1e4a] == 6);
    for (unsigned i = 0; i < 6; ++i) {
        CHECK(ram[0xea8e + i] == 11);
        CHECK(ram[0xea97 + i] == 9 + 2 * i);
    }
    CHECK(ram[0xeaa0] == 0 && ram[0xeaa1] == 7 && ram[0xeaa2] == 1);
    CHECK(ram[0xeaa3] == 6 && ram[0xeaa4] == 11 && ram[0xeaa5] == 2);
    CHECK(!strcmp(MenuRowText(ram, 9), "1PLAY GAME"));
    CHECK(!strcmp(MenuRowText(ram, 11), "1P VS CPU"));
    CHECK(!strcmp(MenuRowText(ram, 13), "2PLAY GAME"));
    CHECK(!strcmp(MenuRowText(ram, 15), "PRACTICE"));
    CHECK(!strcmp(MenuRowText(ram, 17), "HOLE EDITOR"));
    CHECK(!strcmp(MenuRowText(ram, 19), "DEMO PLAY"));
    /* A fully unlocked root keeps that order and adds the guest's further
     * rows after DEMO PLAY. */
    SetGuestMenu(ram, 6, 7);
    Observe(&cpu, 0x83bbd8);
    CHECK(ram[0x1e4a] == 9);
    for (unsigned i = 0; i < 9; ++i) CHECK(ram[0xea97 + i] == 7 + 2 * i);
    CHECK(ram[0xeaa0] == 0 && ram[0xeaa1] == 7 && ram[0xeaa2] == 1);
    CHECK(ram[0xeaa3] == 6 && ram[0xeaa4] == 11 && ram[0xeaa5] == 2);
    CHECK(ram[0xeaa6] == 3 && ram[0xeaa7] == 4 && ram[0xeaa8] == 5);
    cpu.A = 0; Observe(&cpu, 0x83b74e); CHECK(!redirect);
    cpu.A = 6; Observe(&cpu, 0x83b74e);
    CHECK(redirect == 0x83b720 && !KdcPracticeSnapshotsAllowed());
    uint32_t menu_input = (SNES_PAD_A << 12);
    bool menu_continue = KdcPracticeFrame(&menu_input);
    CHECK(menu_continue);
    CHECK(menu_input == 0);
    /* Ability carousel wraps through all eleven entries. */
    for (int i = 0; i < 3; ++i) Tap(SNES_PAD_DOWN);
    Tap(SNES_PAD_LEFT); CHECK(KdcPracticeCurrentView()->ability == 10);
    Tap(SNES_PAD_RIGHT); CHECK(KdcPracticeCurrentView()->ability == 0);
    /* Verified USA conditions portraits, in guest ability-ID order. */
    static const char *const names[] = {
        "NONE", "STONE", "PARASOL", "FIREBALL", "NEEDLE", "TORNADO",
        "WHEEL", "SPARK", "HI-JUMP", "FREEZE", "UFO"
    };
    CHECK(sizeof(names) / sizeof(names[0]) == KDC_PRACTICE_ABILITIES);
    for (unsigned i = 0; i < KDC_PRACTICE_ABILITIES; ++i) {
        CHECK(KdcPracticeCurrentView()->ability == (int)i);
        const char *actual = KdcPracticeAbilityName(KdcPracticeCurrentView()->ability);
        if (strcmp(actual, names[i])) {
            fprintf(stderr, "Ability %u: expected %s, got %s\n", i, names[i], actual);
            return 1;
        }
        if (i + 1 < KDC_PRACTICE_ABILITIES) Tap(SNES_PAD_RIGHT);
    }
    CHECK(!strcmp(KdcPracticeAbilityName(KdcPracticeCurrentView()->ability), "UFO"));
    CheckPortraitPackChange();
    /* The title-menu font sheet is not ASCII-ordered: it carries the
     * hyphen at 29, the space at 31, '<' at 10, '>' at 12, digits at
     * 16..25 and letters at 33..58. ASCII-32 would draw the question
     * mark for the hyphen, '+' for '<' and a solid block for '>', which
     * is how the ability row read "HI?JUMP". */
    CHECK(KdcPracticeGuestGlyph(' ') == 31);
    CHECK(KdcPracticeGuestGlyph('-') == 29);
    CHECK(KdcPracticeGuestGlyph('?') == 13);
    CHECK(KdcPracticeGuestGlyph('<') == 10);
    CHECK(KdcPracticeGuestGlyph('>') == 12);
    CHECK(KdcPracticeGuestGlyph('=') == 11);
    CHECK(KdcPracticeGuestGlyph('+') == 28);
    CHECK(KdcPracticeGuestGlyph('0') == 16);
    CHECK(KdcPracticeGuestGlyph('9') == 25);
    CHECK(KdcPracticeGuestGlyph('A') == 33);
    CHECK(KdcPracticeGuestGlyph('Z') == 58);
    /* Characters the sheet does not carry are reported, not guessed. The
     * sheet's letters are uppercase only; the unnamed tiles hold blanks,
     * blocks and icons, so nothing else is claimed here. */
    CHECK(KdcPracticeGuestGlyph('a') == KDC_PRACTICE_NO_GLYPH);
    CHECK(KdcPracticeGuestGlyph('z') == KDC_PRACTICE_NO_GLYPH);
    for (int i = 0; i < 3; ++i) Tap(SNES_PAD_UP);
    CheckImportFixtureSeedsEditor();
    Tap(SNES_PAD_B); CHECK(KdcPracticeSnapshotsAllowed());
    Observe(&cpu, 0x83b74e);
    write_ok = false; ChoosePlay();
    CHECK(!KdcPracticeCurrentView()->active && !strcmp(root, "saves") && battery[0] == 0xa5);
    CHECK(KdcPracticeCurrentView()->error && resets == 0);
    write_ok = true; Tap(SNES_PAD_A);
    CHECK(KdcPracticeCurrentView()->active && !strcmp(root, "saves/practice"));
    CHECK(battery[0] == 0x33 && ordinary_file[0] == 0xa5 && resets == 1);
    CHECK(!KdcPracticeSnapshotsAllowed());
    Observe(&cpu, 0x80f266);
    CHECK(ram[0xd852] == 10 && ram[0xd854] == 10 && ram[0xd853] == 0);
    CheckPracticeBadgeHudPlacement();
    ram[0xd852] = 0; Observe(&cpu, 0x80f266); CHECK(ram[0xd852] == 0);
    /* A held confirm cannot leak into the first playable frame. */
    uint32_t input = SNES_PAD_A; CHECK(KdcPracticeFrame(&input) && input == 0);
    OpenPause(); Tap(SNES_PAD_DOWN); Tap(SNES_PAD_A); CHECK(resets == 2);
    Observe(&cpu, 0x80f266); CHECK(ram[0xd852] == 10);
    /* All four known course families use the same developer hook. */
    for (int mode = 0; mode < 4; ++mode) {
        OpenPause(); Tap(SNES_PAD_DOWN); Tap(SNES_PAD_DOWN); Tap(SNES_PAD_A);
        CHECK(KdcPracticeCurrentView()->screen == 1);
        if (mode) Tap(SNES_PAD_RIGHT);
        CHECK(KdcPracticeCurrentView()->mode == mode);
        ChoosePlay();
        Observe(&cpu, 0x80f0ff);
        CHECK(ram[0x17ff] == (mode >= 2) && ram[0xeab9] == (mode & 1));
        Observe(&cpu, 0x80f1df);
        CHECK(ram[0x6a5a] == (mode >= 2 ? 16 : 0) + (mode & 1) * 8);
        Observe(&cpu, 0x80c168);
    }
    /* The shared completion entry returns even for hole eight/multiplayer,
     * without restoring ordinary SRAM or allowing B to resume a finished hole. */
    Observe(&cpu, 0x80f48c);
    CHECK(redirect == 0x80f120 && KdcPracticeCurrentView()->screen == 1);
    CHECK(KdcPracticeCurrentView()->active && !KdcDevEnabled());
    menu_input = SNES_PAD_A << 12;
    CHECK(KdcPracticeFrame(&menu_input) && !menu_input);
    Observe(&cpu, 0x83b64b); CHECK(redirect == 0x83b675);
    menu_input = SNES_PAD_A | (SNES_PAD_A << 12);
    CHECK(!KdcPracticeFrame(&menu_input));
    CHECK(KdcDevEnabled() && KdcPracticeCurrentView()->screen == 0);
    menu_input = SNES_PAD_A | (SNES_PAD_A << 12);
    CHECK(KdcPracticeFrame(&menu_input) && !menu_input);
    Observe(&cpu, 0x80f48c);
    CHECK(!KdcDevEnabled());
    RtlReset(1); /* Ctrl+R from the returned picker restores the target too. */
    CHECK(KdcDevEnabled() && KdcPracticeCurrentView()->screen == 0);
    Observe(&cpu, 0x80f266); CHECK(ram[0xd852] == 10);
    memset(battery, 0x77, sizeof(battery));
    OpenPause(); Tap(SNES_PAD_DOWN); Tap(SNES_PAD_DOWN); Tap(SNES_PAD_DOWN);
    write_ok = false; Tap(SNES_PAD_A);
    CHECK(KdcPracticeCurrentView()->active && !strcmp(root, "saves/practice"));
    write_ok = true; Tap(SNES_PAD_A);
    CHECK(!KdcPracticeCurrentView()->active && !strcmp(root, "saves"));
    CHECK(battery[0] == 0xa5 && ordinary_file[0] == 0xa5 && practice_file[0] == 0x77);
    CHECK(KdcPracticeSnapshotsAllowed() && !KdcDevEnabled());
    redirect = 0; Observe(&cpu, 0x80f0ff); CHECK(!redirect);
    /* 1P VS CPU turns the guest's own root menu into a difficulty choice. */
    for (unsigned i = 0; i < 5; ++i) { ram[0xea8e + i] = 11; ram[0xea97 + i] = (uint8_t)(9 + 2 * i); }
    redirect = 0; cpu.A = 7; ram[0xea86] = 4; Observe(&cpu, 0x83b74e);
    CHECK(redirect == 0x83b720 && !ram[0xea86] && KdcPracticeCurrentView()->screen == 0);
    ram[0x1e4a] = 5; ram[0xea8a] = 0;
    Observe(&cpu, 0x83bbd8);
    CHECK(ram[0x1e4a] == 3 && ram[0xeaa0] == 8 && ram[0xeaa1] == 9 && ram[0xeaa2] == 10);
    CHECK(ram[0xea8a] == 1); /* B can cancel, as in the guest's submenus. */
    CHECK(ram[0x39da + 2 * (9 * 32 + 11)] == KdcPracticeGuestGlyph('E'));
    CHECK(ram[0x39da + 2 * (11 * 32 + 11)] == KdcPracticeGuestGlyph('M'));
    CHECK(ram[0x39da + 2 * (13 * 32 + 11)] == KdcPracticeGuestGlyph('H'));
    CHECK(ram[0x39da + 2 * (15 * 32 + 11)] == 31 && ram[0x39da + 2 * (17 * 32 + 15)] == 31);
    /* B returns to the ordinary title menu. */
    redirect = 0; cpu.A = 0xffff; Observe(&cpu, 0x83b74e);
    CHECK(redirect == 0x83b720 && !cpu_selected && !KdcPracticeCurrentView()->cpu);
    SetGuestMenu(ram, 3, 9); Observe(&cpu, 0x83bbd8);
    CHECK(ram[0x1e4a] == 6);
    CHECK(ram[0xeaa0] == 0 && ram[0xeaa1] == 7 && ram[0xeaa2] == 1);
    CHECK(ram[0xeaa3] == 6 && ram[0xeaa4] == 11 && ram[0xeaa5] == 2);
    CHECK(!strcmp(MenuRowText(ram, 11), "1P VS CPU"));
    CHECK(!strcmp(MenuRowText(ram, 19), "DEMO PLAY"));
    /* A difficulty continues into the original two-player menus. */
    cpu.A = 7; Observe(&cpu, 0x83b74e);
    ram[0x1e4a] = 5; Observe(&cpu, 0x83bbd8);
    redirect = 0; cpu.A = 9; Observe(&cpu, 0x83b74e);
    CHECK(!redirect && cpu.A == 1 && cpu_selected == 2 && KdcPracticeCurrentView()->cpu == 2);
    CHECK(!KdcPracticeCurrentView()->active && KdcPracticeSnapshotsAllowed());
    /* The game's own menus keep their use of Start; the CPU owns seat 2. */
    unsigned frames = cpu_frames;
    input = 0; KdcPracticeFrame(&input);
    input = SNES_PAD_START; CHECK(KdcPracticeFrame(&input) && input == SNES_PAD_START);
    CHECK(cpu_frames == frames + 2 && !KdcPracticeVisible());
    /* Committing to a match keeps playing, on the CPU's own save. */
    int resets_before = resets;
    Observe(&cpu, 0x83b83e);
    CHECK(KdcPracticeCurrentView()->active && !strcmp(root, "saves/cpu"));
    CHECK(resets == resets_before && battery[0] == 0xa5 && ordinary_file[0] == 0xa5);
    CHECK(!KdcPracticeSnapshotsAllowed() && !KdcPracticeVisible());
    planning = true; CHECK(KdcPracticeSnapshotsAllowed()); planning = false;
    /* The planner's own rollbacks do not restart the session. */
    unsigned selections = cpu_selections;
    rollback_load = true; KdcPracticeStateLoaded(); rollback_load = false;
    CHECK(cpu_selections == selections && KdcPracticeCurrentView()->active);
    /* Start pauses only during a hole, with RESUME and EXIT MATCH. */
    Observe(&cpu, 0x80f266);
    OpenPause(); Tap(SNES_PAD_DOWN); Tap(SNES_PAD_DOWN);
    CHECK(KdcPracticeCurrentView()->row == 0);
    Tap(SNES_PAD_A); CHECK(KdcPracticeCurrentView()->screen == 0);
    redirect = 0; Observe(&cpu, 0x80f48c); CHECK(!redirect);
    input = 0; KdcPracticeFrame(&input);
    input = SNES_PAD_START; CHECK(KdcPracticeFrame(&input) && input == SNES_PAD_START);
    /* Back at the title menu the session ends: ordinary save restored. */
    memset(battery, 0x55, sizeof(battery));
    ram[0x1e4a] = 3; Observe(&cpu, 0x83bbd8);
    CHECK(!KdcPracticeCurrentView()->active && !KdcPracticeCurrentView()->cpu && !cpu_selected);
    CHECK(!strcmp(root, "saves") && battery[0] == 0xa5 && practice_file[0] == 0x55);
    CHECK(resets == resets_before && ram[0x1e4a] == 6);
    /* EXIT MATCH from the pause leaves through a reset. */
    cpu.A = 7; Observe(&cpu, 0x83b74e);
    ram[0x1e4a] = 5; Observe(&cpu, 0x83bbd8);
    cpu.A = 10; Observe(&cpu, 0x83b74e); CHECK(cpu_selected == 3);
    Observe(&cpu, 0x83b83e); Observe(&cpu, 0x80f266);
    memset(battery, 0x66, sizeof(battery));
    OpenPause(); Tap(SNES_PAD_DOWN); Tap(SNES_PAD_A);
    CHECK(!KdcPracticeCurrentView()->active && resets == resets_before + 1 && !cpu_selected);
    CHECK(battery[0] == 0xa5 && practice_file[0] == 0x66 && KdcPracticeSnapshotsAllowed());

    /* Extra 2P courses: hidden when disabled, appended to 2P submenu when enabled. */
    ram[cpu.S + 1] = 0x46; ram[cpu.S + 2] = 0xbb;
    ram[cpu.S + 3] = 0x35; ram[cpu.S + 4] = 0xb8;
    ram[0x1e4a] = 2; ram[0xea8e] = 11; ram[0xea97] = 9; ram[0xea98] = 11;
    KdcCoursePacksSetEnabled(false);
    Observe(&cpu, 0x83bbd8);
    CHECK(ram[0x1e4a] == 2);
    KdcCoursePacksSetEnabled(true);
    Observe(&cpu, 0x83bbd8);
    CHECK(ram[0x1e4a] == 3 && ram[0xea90] == 11 && ram[0xea99] == 13 && ram[0xeaa2] == 2);
    CHECK(ram[0x39da + 2 * (13 * 32 + 11)] == KdcPracticeGuestGlyph('M'));

    /* Selecting MORE COURSES opens screen 3, launches 1P Extra Course 2 in 2P,
     * skips the 4-card vanilla selector, and returns to screen 3 after Hole 8. */
    redirect = 0; cpu.A = 2; Observe(&cpu, 0x83b836);
    CHECK(redirect == 0x83b824 && KdcPracticeCurrentView()->screen == 3);
    Tap(SNES_PAD_RIGHT); /* pack 1 = 1P EXTRA */
    Tap(SNES_PAD_DOWN);
    Tap(SNES_PAD_RIGHT); /* course 2 */
    Tap(SNES_PAD_DOWN);
    int r_before = resets;
    Tap(SNES_PAD_A);
    CHECK(resets == r_before + 1 && KdcPracticeCurrentView()->active &&
          KdcPracticeCurrentView()->custom_match && !KdcPracticeVisible() &&
          !strcmp(root, "saves/custom") && KdcCoursePackHasActive());
    redirect = 0; Observe(&cpu, 0x80f0ff);
    CHECK(redirect == 0x80f1db && ram[0x17ff] == 1 && ram[0xeab9] == 0);
    redirect = 0; Observe(&cpu, 0x83d518);
    CHECK(redirect == 0x83d6d6 && ram[0x6a5a] == 16 && ram[0x6a5c] == 32 && ram[0xd7a2] == 0);
    /* Returning to $83:D518 after Hole 8 reopens screen 3; B exits cleanly. */
    redirect = 0; Observe(&cpu, 0x83d518);
    CHECK(redirect == 0x80f120 && KdcPracticeCurrentView()->screen == 3);
    Tap(SNES_PAD_B);
    CHECK(!KdcPracticeCurrentView()->active && !KdcPracticeCurrentView()->custom_match &&
          !KdcCoursePackHasActive() && !strcmp(root, "saves") && battery[0] == 0xa5);
    /* Custom developer starts (--dev-hole pack:*) must also block snapshots/rewind. */
    CHECK(KdcPracticeSnapshotsAllowed());
    CHECK(KdcDevSelect("pack-2p:1p-normal:1:1"));
    CHECK(!KdcPracticeSnapshotsAllowed());
    CHECK(KdcCoursePackSelect(0u, 0u));
    CHECK(!KdcPracticeSnapshotsAllowed());
    CHECK(KdcDevSelect(NULL));
    CHECK(!KdcCoursePackHasActive() && KdcPracticeSnapshotsAllowed());
    KdcCoursePacksSetEnabled(false);

    /* Entering the editor queues the move-set lesson music at the next
     * input-update boundary. The boundary is re-entered after the guest call. */
    ram[cpu.S + 1] = 0x46; ram[cpu.S + 2] = 0xbb;
    ram[cpu.S + 3] = 0x44; ram[cpu.S + 4] = 0xb7;
    ram[0x1e4a] = 3;
    Observe(&cpu, 0x83bbd8);
    redirect = 0; cpu.A = 11; Observe(&cpu, 0x83b74e);
    CHECK(KdcPracticeCurrentView()->screen == KDC_EDITOR_BOARD);
    Observe(&cpu, 0x83bbd8);
    uint16_t input_sp = cpu.S;
    redirect = 0;
    Observe(&cpu, 0x808f5b);
    CHECK(redirect == 0x80b4ac && cpu.A == 0x99);
    CHECK(cpu.S == (uint16_t)(input_sp - 3));
    CHECK(ram[cpu.S + 1] == 0x5a && ram[cpu.S + 2] == 0x8f && ram[cpu.S + 3] == 0x80);
    CheckEditorPointerControls();
    return 0;
}
