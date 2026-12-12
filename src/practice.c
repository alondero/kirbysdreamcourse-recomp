/* USA title-menu extension. Hardware and the hole loader remain framework/
 * guest owned; see docs/practice.md and docs/cpu-opponent.md for the
 * observed entry points. */
#include "practice.h"
#include "replay.h"
#include "hole_editor.h"
#include "editor_view.h"
#include "editor_orbit.h"
#include "editor_export.h"
#include "hole_import.h"
#include "course_pack.h"
#include "dev_start.h"
#include "cpu_opponent.h"
#include "netplay.h"
#include "common_rtl.h"
#include "cpu_state.h"
#include "snes/interp_bridge.h"
#include "snes/snes.h"
#include "snes/cart.h"
#include "snes_overlay_draw.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static KdcPracticeView view;
static uint32_t previous, swallowed;
static unsigned repeat;
static uint8_t *ordinary_sram;
static int ordinary_size;
static char ordinary_root[96];
static bool ability_pending, picker_reset, choosing, in_hole;
static bool editor_from_title;
static bool editor_music_active;
static bool custom_2p_boot, custom_2p_committed;
static struct {
    float x, y;
    int frame_width;
    bool present, down, was_down;
    bool secondary_down, was_secondary_down, secondary_dragging, secondary_orbiting;
    bool middle_down;
    float secondary_press_x, secondary_press_y;
    float wheel_y;
    uint32_t keys, was_keys;
    bool touch;
    bool dragging, press_valid;
    int press_x, press_y;
    float press_pointer_x, press_pointer_y;
    float last_x, last_y;
    bool have_last;
    bool armed;
    int armed_x, armed_y;
    uint64_t painted[64];
} pointer;
extern Snes *g_snes;
static const char *const modes[] = {"normal", "extra", "multi", "multi-extra"};
/* Root-menu and 2P-submenu return values this extension adds. */
enum {
    RESULT_TWO_PLAYER = 1,
    RESULT_MORE_COURSES = 2,
    RESULT_PRACTICE = 6,
    RESULT_CPU = 7,
    RESULT_EASY = 8,
    RESULT_EDITOR = 11,
    TITLE_MUSIC = 0x82,
    LEARN_THE_RULES_MUSIC = 0x99,
};

const char *KdcPracticeAbilityName(unsigned ability)
{
    /* Guest ability IDs, shared by D852/D854 and the conditions portraits
     * at 849E07. Keep labels in this order rather than a separate UI order. */
    static const char *const names[KDC_PRACTICE_ABILITIES] = {
        "NONE", "STONE", "PARASOL", "FIREBALL", "NEEDLE", "TORNADO",
        "WHEEL", "SPARK", "HI-JUMP", "FREEZE", "UFO"
    };
    return ability < KDC_PRACTICE_ABILITIES ? names[ability] : "NONE";
}

unsigned KdcPracticeGuestGlyph(char c)
{
    /* The title-menu font sheet the picker decodes at runtime (BG3,
     * character base 5, VRAM word 0x5000) is not ASCII-ordered. Reading
     * it out of the live title VRAM gives: digits at 16..25, the hyphen
     * at 29, the space at 31, '<' at 10, '>' at 12 and letters at
     * 33..58. ASCII-32 happens to match the digits and the letters, but
     * it points at the question mark for the hyphen, at '+' for '<' and
     * at a solid block for '>', so the sheet is addressed by its own
     * indices. Tiles 0, 5, 8, 26, 30, 32 and 59..63 hold blanks, blocks
     * and icons this table does not name. */
    switch (c) {
    case ' ': return 31u;
    case '!': return 9u;
    case '#': return 1u;
    case '%': return 2u;
    case '(': return 3u;
    case ')': return 4u;
    case '/': return 6u;
    case ':': return 7u;
    case '<': return 10u;
    case '=': return 11u;
    case '>': return 12u;
    case '?': return 13u;
    case '[': return 14u;
    case ']': return 15u;
    case '+': return 28u;
    case '-': return 29u;
    default: break;
    }
    if (c >= '0' && c <= '9') return (unsigned)(c - '0') + 16u;
    if (c >= 'A' && c <= 'Z') return (unsigned)(c - 'A') + 33u;
    return KDC_PRACTICE_NO_GLYPH;
}

static const KdcCoursePack *PracticeExternalPack(int mode, bool *two_player)
{
    if (mode < 4 || !KdcCoursePacksMenuEnabled()) return NULL;
    unsigned target = (unsigned)(mode - 4) / 2u;
    if (two_player) *two_player = ((mode - 4) & 1) != 0;
    unsigned seen = 0u;
    unsigned total = KdcCoursePackCount();
    for (unsigned i = 0; i < total; ++i) {
        const KdcCoursePack *p = KdcCoursePackGet(i);
        if (p && p->external) {
            if (seen == target) return p;
            ++seen;
        }
    }
    return NULL;
}

static int PracticeModeCount(void)
{
    if (!KdcCoursePacksMenuEnabled()) return 4;
    return 4 + 2 * (int)KdcCoursePackExternalCount();
}

static int PracticeCourseCount(int mode)
{
    if (mode < 2) return 8;
    if (mode < 4) return 4;
    const KdcCoursePack *p = PracticeExternalPack(mode, NULL);
    return p && p->course_count ? (int)p->course_count : 1;
}

static void ClampPracticeSelection(void)
{
    int mcount = PracticeModeCount();
    if (view.mode < 0 || view.mode >= mcount) view.mode = 0;
    int ccount = PracticeCourseCount(view.mode);
    if (view.course < 0) view.course = 0;
    if (view.course >= ccount) view.course = ccount - 1;
    if (view.hole < 0 || view.hole >= 8) view.hole = 0;
}

static void ClampPackSelection(void)
{
    int pcount = (int)KdcCoursePackCount();
    if (pcount <= 0) { view.pack = view.pack_course = 0; return; }
    if (view.pack < 0 || view.pack >= pcount) view.pack = 0;
    const KdcCoursePack *p = KdcCoursePackGet((unsigned)view.pack);
    int ccount = p && p->course_count ? (int)p->course_count : 1;
    if (view.pack_course < 0) view.pack_course = 0;
    if (view.pack_course >= ccount) view.pack_course = ccount - 1;
}

static bool FormatPracticeSelector(char *out, size_t out_size)
{
    if (kdc_editor_playing) {
        snprintf(out, out_size, "normal:1:1");
        return true;
    }
    ClampPracticeSelection();
    if (view.mode < 4) {
        snprintf(out, out_size, "%s:%d:%d", modes[view.mode],
                 view.course + 1, view.hole + 1);
        return true;
    }
    bool two_player = false;
    const KdcCoursePack *p = PracticeExternalPack(view.mode, &two_player);
    if (!p) return false;
    snprintf(out, out_size, "%s:%s:%d:%d", two_player ? "pack-2p" : "pack",
             p->id, view.course + 1, view.hole + 1);
    return true;
}

const KdcPracticeView *KdcPracticeCurrentView(void) { return &view; }
bool KdcPracticeVisible(void)
{
    return view.screen || (view.active && !view.cpu && !view.custom_match);
}
bool KdcPracticeSnapshotsAllowed(void)
{
    /* The CPU's private planning snapshot is restored within the same frame.
     * Keep custom course packs (including --dev-hole pack:*) out of ordinary
     * save-state slots and rewind buffers. */
    return KdcCpuPlanning() ||
           (!view.screen && !view.active && !KdcCoursePackHasActive() &&
            !KdcDevUsesCoursePack());
}

static unsigned Word(const uint8_t *ram, unsigned a)
{
    return ram[a] | ((unsigned)ram[a + 1] << 8);
}

static void WriteWord(uint8_t *ram, unsigned a, unsigned value)
{
    ram[a] = (uint8_t)(value & 0xffu);
    ram[a + 1] = (uint8_t)((value >> 8) & 0xffu);
}

/* Write a label into the root menu's tilemap, which the guest uploads right
 * after BBD8. Missing glyphs become spaces. */
static void Label(uint8_t *ram, unsigned x, unsigned y, const char *text, unsigned width)
{
    size_t length = strlen(text);
    for (unsigned i = 0; i < width && x + i < 32; ++i) {
        unsigned glyph = i < length ? KdcPracticeGuestGlyph(text[i]) : 31u;
        unsigned at = 0x39da + 2 * (y * 32 + x + i);
        ram[at] = (uint8_t)(glyph == KDC_PRACTICE_NO_GLYPH ? 31u : glyph);
        ram[at + 1] = 0x20;
    }
}

/* Swap the battery image so the session's own writes land in `root`. The
 * session starts from a copy of the ordinary save, so the game sees the same
 * unlocks; the ordinary image is restored, byte for byte, when it ends. */
static bool BeginSession(const char *root, bool fresh)
{
    if (!g_sram || g_sram_size <= 0 || strcmp(RtlSaveRoot(), "saves")) {
        view.error = "SAVE SESSION UNAVAILABLE";
        return false;
    }
    uint8_t *copy = malloc((size_t)g_sram_size);
    if (!copy) { view.error = "NOT ENOUGH MEMORY"; return false; }
    memcpy(copy, g_sram, (size_t)g_sram_size);
    if (!RtlWriteSram()) {
        free(copy);
        view.error = "COULD NOT SAVE PROGRESS";
        return false;
    }
    ordinary_sram = copy;
    ordinary_size = g_sram_size;
    snprintf(ordinary_root, sizeof(ordinary_root), "%s", RtlSaveRoot());
    RtlSetSaveRoot(root);
    RtlSetQuickSaveRoot(NULL);
    if (fresh) {
        memset(g_sram, 0, (size_t)g_sram_size);
        RtlReadSram();
    }
    view.active = true;
    return true;
}

/* `force` gives up the session's own unsaved writes rather than stay in it. */
static bool EndSession(bool force)
{
    if (!RtlWriteSram()) {
        view.error = "COULD NOT SAVE SESSION";
        if (!force) return false;
    }
    /* SRAM shape cannot change while the supported ROM is running. */
    if (g_sram_size != ordinary_size || !ordinary_sram) {
        view.error = "SAVE SESSION UNAVAILABLE";
        return false;
    }
    memcpy(g_sram, ordinary_sram, (size_t)ordinary_size);
    free(ordinary_sram);
    ordinary_sram = NULL;
    RtlSetSaveRoot(ordinary_root);
    KdcDevSelect(NULL);
    KdcCoursePackClearActive();
    kdc_editor_playing = false;
    view.active = false;
    view.cpu = 0;
    view.custom_match = false;
    custom_2p_boot = false;
    custom_2p_committed = false;
    in_hole = false;
    KdcCpuSelect(0);
    return true;
}

/* The root menu's entries live in three parallel WRAM arrays: the column
 * and the row of each entry, and the result byte the guest dispatches on.
 * The guest draws its own labels into the menu's tilemap before the upload
 * and does not draw them again afterwards, so an entry keeps its text when
 * its cells are copied to another row. */
enum { MENU_ROWS_MAX = 9, MENU_TEXT_MAX = 21 };

typedef struct {
    unsigned x, y;
    uint8_t result;
    unsigned width;
    uint8_t glyph[MENU_TEXT_MAX];
    uint8_t attr[MENU_TEXT_MAX];
} MenuEntry;

/* The guest clears the menu's tilemap before it draws, so a label ends at
 * the first blank cell of its row. A label cannot reach past the row. */
static unsigned MenuLabelWidth(const uint8_t *ram, unsigned x, unsigned y)
{
    unsigned limit = x < 32 ? 32 - x : 0;
    unsigned width = 0;
    if (limit > MENU_TEXT_MAX) limit = MENU_TEXT_MAX;
    while (width < limit && ram[0x39da + 2 * (y * 32 + x + width)])
        ++width;
    return width;
}

/* Blank a label's cells with the guest's empty tile. */
static void MenuClearLabel(uint8_t *ram, unsigned x, unsigned y, unsigned width)
{
    for (unsigned i = 0; i < width && x + i < 32; ++i) {
        unsigned at = 0x39da + 2 * (y * 32 + x + i);
        ram[at] = 0;
        ram[at + 1] = 0;
    }
}

/* List the title menu as 1 PLAY GAME, 1P VS CPU, 2 PLAY GAME, PRACTICE,
 * HOLE EDITOR and DEMO PLAY, with the guest's further unlocked rows after
 * them. The rows keep the positions they were built with; only the entries
 * they hold change. */
static void RootMenuOrder(uint8_t *ram, unsigned n, unsigned count_address)
{
    enum { EXT_CPU, EXT_PRACTICE, EXT_EDITOR, EXT_COUNT };
    static const char *const extension_labels[] = {
        "1P VS CPU", "PRACTICE", "HOLE EDITOR"
    };
    static const uint8_t extension_results[] = {
        RESULT_CPU, RESULT_PRACTICE, RESULT_EDITOR
    };

    MenuEntry guest[MENU_ROWS_MAX];
    unsigned guest_count = 0;
    for (unsigned i = 0; i < n && guest_count < MENU_ROWS_MAX; ++i) {
        MenuEntry *entry = &guest[guest_count++];
        entry->x = ram[0xea8e + i];
        entry->y = ram[0xea97 + i];
        entry->result = ram[0xeaa0 + i];
        entry->width = MenuLabelWidth(ram, entry->x, entry->y);
        for (unsigned c = 0; c < entry->width; ++c) {
            unsigned at = 0x39da + 2 * (entry->y * 32 + entry->x + c);
            entry->glyph[c] = ram[at];
            entry->attr[c] = ram[at + 1];
        }
    }
    /* The guest lists its rows by result byte: 0 is 1 PLAY GAME, 1 is
     * 2 PLAY GAME and 2 is DEMO PLAY. */
    for (unsigned i = 1; i < guest_count; ++i) {
        MenuEntry value = guest[i];
        unsigned j = i;
        while (j && guest[j - 1].result > value.result) {
            guest[j] = guest[j - 1];
            --j;
        }
        guest[j] = value;
    }

    /* The extension's entries sit between the guest's: 1P VS CPU follows
     * 1 PLAY GAME, and PRACTICE and HOLE EDITOR follow 2 PLAY GAME. */
    int order[MENU_ROWS_MAX + EXT_COUNT];
    unsigned order_count = 0;
    for (unsigned i = 0; i < guest_count; ++i) {
        order[order_count++] = (int)i;
        if (i == 0) order[order_count++] = -EXT_CPU - 1;
        else if (i == 1) {
            order[order_count++] = -EXT_PRACTICE - 1;
            order[order_count++] = -EXT_EDITOR - 1;
        }
    }

    /* The rows keep the positions they were built with: the guest's rows
     * first, then this extension's. */
    unsigned slots[MENU_ROWS_MAX + EXT_COUNT];
    unsigned slot_count = 0;
    for (unsigned i = 0; i < guest_count; ++i) slots[slot_count++] = guest[i].y;
    for (unsigned i = 1; i < slot_count; ++i) {
        unsigned value = slots[i];
        unsigned j = i;
        while (j && slots[j - 1] > value) {
            slots[j] = slots[j - 1];
            --j;
        }
        slots[j] = value;
    }
    unsigned extension_y = ram[0xea97 + n - 1] + 2;
    for (unsigned i = 0; i < EXT_COUNT; ++i) slots[slot_count++] = extension_y + 2 * i;

    /* Blank the guest's labels, then draw every entry in its new row. */
    for (unsigned i = 0; i < guest_count; ++i)
        MenuClearLabel(ram, guest[i].x, guest[i].y, guest[i].width);
    for (unsigned k = 0; k < order_count; ++k) {
        int item = order[k];
        unsigned row_x = ram[0xea8e], row_y = slots[k];
        uint8_t result;
        if (item >= 0) {
            const MenuEntry *entry = &guest[item];
            row_x = entry->x;
            result = entry->result;
            for (unsigned c = 0; c < entry->width && row_x + c < 32; ++c) {
                unsigned at = 0x39da + 2 * (row_y * 32 + row_x + c);
                ram[at] = entry->glyph[c];
                ram[at + 1] = entry->attr[c];
            }
        } else {
            unsigned which = (unsigned)(-item - 1);
            result = extension_results[which];
            Label(ram, row_x, row_y, extension_labels[which],
                  (unsigned)strlen(extension_labels[which]));
        }
        ram[0xea8e + k] = (uint8_t)row_x;
        ram[0xea97 + k] = (uint8_t)row_y;
        ram[0xeaa0 + k] = result;
    }
    ram[count_address] = (uint8_t)order_count;
}

/* BBD8 runs after the root menu's entries are laid out and before the
 * tilemap upload. Either list the menu in this extension's order, or (after
 * 1P VS CPU) turn the same menu into the difficulty choice. */
static void RootMenu(CpuState *cpu, uint8_t *ram)
{
    unsigned count_address = (cpu->D + 0x4a) & 0xffff;
    unsigned n = Word(ram, count_address);
    if (n < 3 || n > 6) return;
    unsigned x = ram[0xea8e], y = ram[0xea97 + n - 1] + 2;
    if (x > 23 || y > 21) return;
    if (choosing) {
        static const char *const names[] = {"EASY", "MEDIUM", "HARD"};
        for (unsigned i = 0; i < n; ++i)
            Label(ram, ram[0xea8e + i], ram[0xea97 + i], i < 3 ? names[i] : "", 12);
        for (unsigned i = 0; i < 3; ++i) ram[0xeaa0 + i] = (uint8_t)(RESULT_EASY + i);
        ram[count_address] = 3;
        ram[0xea8a] = 1; /* Let B cancel, as the guest's submenus do. */
        return;
    }
    if ((view.cpu || view.custom_match) && !view.title_background) {
        /* Back at the title menu from a CPU or custom 2P match. */
        bool was_cpu = view.cpu != 0;
        if (view.active && !EndSession(true))
            fprintf(stderr, "%s: %s\n", was_cpu ? "CPU match" : "Custom 2P", view.error);
        view.cpu = 0;
        view.custom_match = false;
        view.error = NULL;
        KdcCoursePackClearActive();
        KdcCpuSelect(0);
        fputs(was_cpu ? "CPU match: returned to title menu\n"
                      : "Custom 2P: returned to title menu\n", stderr);
    }
    if (!KdcNetplayGated()) RootMenuOrder(ram, n, count_address);
    view.title = true;
}

/* Append MORE COURSES to the 2P submenu ($83:B824) when extra courses are
 * enabled. PLAY COURSE (0) and EXTRA COURSE (1) remain unchanged. */
static void TwoPlayerSubmenu(CpuState *cpu, uint8_t *ram)
{
    if (KdcNetplayGated() || !KdcCoursePacksMenuEnabled() || !KdcCoursePackCount()) return;
    unsigned count_address = (cpu->D + 0x4a) & 0xffff;
    unsigned n = Word(ram, count_address);
    if (n < 1 || n > 4) return;
    unsigned x = ram[0xea8e], y = ram[0xea97 + n - 1] + 2;
    if (x > 20 || y > 21) return;
    ram[0xea8e + n] = (uint8_t)x;
    ram[0xea97 + n] = (uint8_t)y;
    ram[0xeaa0 + n] = RESULT_MORE_COURSES;
    Label(ram, x, y, "MORE COURSES", 12);
    ram[count_address] = (uint8_t)(n + 1);
    view.title = true;
}

static void EditorMusic(CpuState *cpu)
{
    bool editing = view.title && view.screen >= KDC_EDITOR_BOARD;
    uint8_t music = 0;
    if (editing) {
        editor_music_active = true;
        music = LEARN_THE_RULES_MUSIC;
    } else if (editor_music_active && view.title) {
        music = TITLE_MUSIC;
    }
    if (!music) return;
    /* $80:B4AC records the accepted music ID at $1004 before uploading it. */
    if (Word(cpu->ram, 0x1004) == music) {
        if (!editing) editor_music_active = false;
        return;
    }
    /* Borrow the input-update call boundary: resume at $80:8F5B when the
     * music routine consumes this temporary far-return frame. */
    cpu->S = (uint16_t)(cpu->S - 3);
    WriteWord(cpu->ram, (uint16_t)(cpu->S + 1), 0x8f5a);
    cpu->ram[(uint16_t)(cpu->S + 3)] = 0x80;
    cpu->A = music;
    interp_bridge_pre_opcode_redirect(0x80b4ac);
}

static void Observe(CpuState *cpu, uint32_t pc)
{
    uint8_t *ram = cpu->ram;
    switch (pc & 0x7fffff) {
    case 0x008f5b:
        EditorMusic(cpu);
        break;
    case 0x00f0ff:
        if (!custom_2p_boot) return;
        custom_2p_boot = false;
        WriteWord(ram, 0x17ff, 1u);
        WriteWord(ram, 0xeab9, 0u);
        interp_bridge_pre_opcode_redirect(0x80f1db);
        break;
    case 0x00f266:
        in_hole = true;
        /* The loader has cleared abilities; seed both players before C342
         * creates their objects and the conditions portraits. */
        if (ability_pending) {
            ram[0xd852] = ram[0xd854] = (uint8_t)view.ability;
            ram[0xd853] = ram[0xd855] = 0;
            ability_pending = false;
        }
        break;
    case 0x00f48c:
        in_hole = false;
        /* Both modes finish here, before score screens and hole progression.
         * F120 is the ordinary title entry on this same main-loop stack. CPU
         * and custom 2P matches carry on through results and course menus. */
        if (!view.active || view.title_background || view.cpu || view.custom_match) return;
        view.screen = kdc_editor_playing ? KDC_EDITOR_BOARD : 1;
        view.row = 4;
        view.title_background = true;
        view.error = NULL;
        swallowed |= previous;
        KdcDevSelect(NULL);
        interp_bridge_pre_opcode_redirect(0x80f120);
        fputs(kdc_editor_playing ? "Practice: hole finished, returned to editor\n" :
              "Practice: hole finished, returned to picker\n", stderr);
        break;
    case 0x03b64b:
        /* Returning from a hole needs no second press of title-screen Start. */
        if (view.title_background) interp_bridge_pre_opcode_redirect(0x83b675);
        break;
    case 0x03bbd8:
        /* BB4A's caller is BB44, whose caller identifies the specific menu:
         * B744 is the root mode menu; B835 is the 2P PLAY/EXTRA submenu. */
        if (cpu->S > 0x1ffb || Word(ram, cpu->S + 1) != 0xbb46) return;
        if (Word(ram, cpu->S + 3) == 0xb744) {
            RootMenu(cpu, ram);
        } else if (Word(ram, cpu->S + 3) == 0xb835) {
            TwoPlayerSubmenu(cpu, ram);
        }
        break;
    case 0x03b74e:
        view.title = false;
        if (choosing) {
            choosing = false;
            if (cpu->A >= RESULT_EASY && cpu->A < RESULT_EASY + 3) {
                /* Continue into the original two-player menus. The CPU owns
                 * the second controller from here on. */
                view.cpu = (int)(cpu->A - RESULT_EASY) + 1;
                KdcCpuSelect((unsigned)view.cpu);
                cpu->A = RESULT_TWO_PLAYER;
                fprintf(stderr, "CPU match: %s\n", KdcCpuName((unsigned)view.cpu));
            } else {
                /* B: rebuild the ordinary title menu. */
                interp_bridge_pre_opcode_redirect(0x83b720);
            }
            return;
        }
        if (cpu->A == RESULT_CPU) {
            /* Rebuild the root menu on its original stack as the choice of
             * CPU difficulty, with the cursor on the first entry. */
            choosing = true;
            ram[0xea86] = ram[0xea87] = 0;
            interp_bridge_pre_opcode_redirect(0x83b720);
            return;
        }
        if (cpu->A != RESULT_PRACTICE && cpu->A != RESULT_EDITOR) return;
        editor_from_title = cpu->A == RESULT_EDITOR;
        if (editor_from_title) KdcEditorOpen();
        view.cpu = 0;
        view.custom_match = false;
        ClampPracticeSelection();
        view.screen = editor_from_title ? KDC_EDITOR_BOARD : 1;
        view.title_background = true;
        view.row = 0;
        view.error = NULL;
        /* Rebuild the root menu on its original stack. Run it without guest
         * input underneath the picker, preserving animation and music. */
        interp_bridge_pre_opcode_redirect(0x83b720);
        break;
    case 0x03b836:
        if (cpu->A == RESULT_MORE_COURSES) {
            ClampPackSelection();
            view.screen = 3;
            view.row = 0;
            view.title_background = true;
            view.error = NULL;
            interp_bridge_pre_opcode_redirect(0x83b824);
            return;
        }
        /* Regular PLAY COURSE (0), EXTRA COURSE (1), or B (< 0). */
        KdcCoursePackClearActive();
        view.custom_match = false;
        break;
    case 0x03b83e:
        /* The 2P menu has committed to a match ($17FF := 1). A CPU match
         * keeps its records in its own save from here on. */
        if (!view.cpu || view.active) return;
        if (BeginSession("saves/cpu", false))
            fprintf(stderr, "CPU match: started (%s)\n", KdcCpuName((unsigned)view.cpu));
        else
            fprintf(stderr, "CPU match: %s; results will use the ordinary save\n", view.error);
        break;
    case 0x03d518:
        /* Two-player course select screen entry. */
        if (!view.custom_match || !KdcCoursePackHasActive()) return;
        if (custom_2p_committed) {
            custom_2p_committed = false;
            WriteWord(ram, 0xd7a4, 2u);
            WriteWord(ram, 0xd852, 0u);
            WriteWord(ram, 0xd854, 0u);
            WriteWord(ram, 0x6a5a, 16u);
            WriteWord(ram, 0x6a5c, 32u);
            WriteWord(ram, 0xd7a2, 0u);
            interp_bridge_pre_opcode_redirect(0x83d6d6);
            return;
        }
        /* Returned here after Hole 8 finale or pressing B on Handicap Grid:
         * reopen the extra-course picker over the animated title backdrop. */
        in_hole = false;
        ClampPackSelection();
        view.screen = 3;
        view.row = 1;
        view.title_background = true;
        view.error = NULL;
        swallowed |= previous;
        interp_bridge_pre_opcode_redirect(0x80f120);
        fputs("Custom 2P: returned to course picker\n", stderr);
        break;
    }
}

void KdcPracticeInitialize(void)
{
    static const uint32_t sites[] = {
        0x80f0ff, 0x83bbd8, 0x83b74e, 0x83b836, 0x83b83e, 0x83d518,
        0x80f266, 0x80f48c, 0x83b64b, 0x808f5b,
    };
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!interp_bridge_add_pre_opcode_hook(sites[i], Observe)) {
            fputs("Unable to register practice menu\n", stderr);
            abort();
        }
}

void KdcPracticeReset(void)
{
    if (view.active || view.screen) swallowed |= previous;
    if (view.screen >= KDC_EDITOR_BOARD) {
        /* A user reset while drafting must never boot an incomplete layout. */
        KdcDevSelect(NULL);
        kdc_editor_playing = false;
        view.title_background = true;
        view.title = false;
        in_hole = false;
        return;
    }
    view.screen = 0;
    view.title = false;
    view.title_background = false;
    view.error = NULL;
    choosing = in_hole = false;
    if (custom_2p_boot) {
        /* Intentional reset entering a custom 2P / CPU course. */
        KdcCpuSelect((unsigned)view.cpu);
        return;
    }
    if (view.cpu || view.custom_match) {
        /* A CPU or custom 2P match restarts from the title, where RootMenu ends it. */
        KdcCpuSelect((unsigned)view.cpu);
        return;
    }
    /* Ctrl+R also replays the selected hole while viewing the returned picker. */
    if (view.active && !picker_reset && !KdcDevEnabled()) {
        char selector[64];
        if (FormatPracticeSelector(selector, sizeof(selector))) {
            KdcDevSelect(selector);
            KdcDevReset();
        }
    }
    ability_pending = view.active && KdcDevEnabled();
    KdcCpuSelect(0);
}

void KdcPracticeStateLoaded(void)
{
    /* The CPU planner's own rollbacks are not a change of session. */
    if (RtlIsRollbackLoad()) return;
    KdcPracticeReset();
}

static unsigned PracticeRomMap(void)
{
    unsigned course = (unsigned)view.course;
    if (view.mode >= 2) course += 16;
    if (view.mode & 1) course += 8;
    return course * 8 + (unsigned)view.hole;
}

static bool OpenSelectedHoleEditor(void)
{
    if (view.mode >= 4) {
        view.error = "PACK HOLE IMPORT UNAVAILABLE";
        return false;
    }
    const char *error = "ROM HOLE UNAVAILABLE";
    if (g_snes && g_snes->cart && g_snes->cart->rom)
        error = KdcEditorImportRomHole(g_snes->cart->rom, g_snes->cart->romImageSize,
                                       PracticeRomMap());
    if (error) {
        view.error = error;
        return false;
    }
    view.screen = KDC_EDITOR_BOARD;
    view.error = NULL;
    pointer.armed = false;
    return true;
}

static bool StartHole(void)
{
    char selector[64];
    if (!FormatPracticeSelector(selector, sizeof(selector))) {
        view.error = "COURSE PACK UNAVAILABLE";
        return false;
    }
    /* Retain the exact ordinary battery image across practice, including an
     * ordinary session with no save file. Never import practice SRAM. */
    if (!view.active && !BeginSession("saves/practice", true)) return false;
    if (kdc_editor_playing || view.mode < 4) KdcCoursePackClearActive();
    pointer.armed = false;
    KdcDevSelect(selector);
    RtlReset(1);
    KdcPracticeReset();
    fprintf(stderr, "Practice: %s\n", kdc_editor_playing ? "editor hole" : selector);
    return true;
}

static bool StartCustomCourse(void)
{
    ClampPackSelection();
    const KdcCoursePack *p = KdcCoursePackGet((unsigned)view.pack);
    if (!p || (unsigned)view.pack_course >= p->course_count) {
        view.error = "COURSE PACK UNAVAILABLE";
        return false;
    }
    if (!view.active && !BeginSession(view.cpu ? "saves/cpu" : "saves/custom", false))
        return false;
    if (!KdcCoursePackSelect((unsigned)view.pack, (unsigned)view.pack_course)) {
        view.error = "COURSE PACK UNAVAILABLE";
        return false;
    }
    KdcDevSelect(NULL);
    view.custom_match = true;
    custom_2p_boot = true;
    custom_2p_committed = true;
    RtlReset(1);
    KdcPracticeReset();
    fprintf(stderr, "Custom 2P%s: %s / %s\n",
            view.cpu ? " (CPU)" : "", p->name, p->courses[view.pack_course].name);
    return true;
}

static void ExitPractice(void)
{
    bool cpu = view.cpu != 0;
    bool custom = view.custom_match;
    if (!EndSession(false)) return;
    pointer.armed = false;
    view.screen = 0;
    RtlReset(1);
    KdcPracticeReset();
    fputs(cpu ? "CPU match: returned to ordinary title\n" :
          custom ? "Custom 2P: returned to ordinary title\n" :
                   "Practice: returned to ordinary title\n", stderr);
}

void KdcPracticeEditorInput(const KdcEditorInput *input)
{
    KdcEditorInput empty = {.frame_width = 256};
    if (!input) input = &empty;
    pointer.x = input->x;
    pointer.y = input->y;
    pointer.present = input->present;
    pointer.down = (input->buttons & KDC_EDITOR_MOUSE_PRIMARY) != 0;
    pointer.secondary_down = (input->buttons & KDC_EDITOR_MOUSE_SECONDARY) != 0;
    pointer.middle_down = (input->buttons & KDC_EDITOR_MOUSE_MIDDLE) != 0;
    pointer.wheel_y = input->wheel_y;
    pointer.keys = input->keys;
    pointer.touch = input->touch;
    pointer.frame_width = input->frame_width > 0 ? input->frame_width : 256;
}

void KdcPracticePointerInput(float x, float y, bool present, bool primary_down,
                             int frame_width)
{
    KdcEditorInput input = {
        .x = x, .y = y, .frame_width = frame_width, .present = present,
        .buttons = primary_down ? KDC_EDITOR_MOUSE_PRIMARY : 0u
    };
    KdcPracticeEditorInput(&input);
}

static bool PointerIn(int x, int y, int left, int top, int width, int height)
{
    return x >= left && x < left+width && y >= top && y < top+height;
}

static bool EditorPaletteAvailable(void)
{
    const KdcEditorPalette *palette = &kdc_editor_palettes[kdc_editor.category];
    return palette->count > 1 || palette->groups[0].count > 1;
}

static void PointerApplyCell(int x, int y, KdcEditorCategory category)
{
    int old_x = kdc_editor.x, old_y = kdc_editor.y;
    KdcEditorCategory old_category = kdc_editor.category;
    kdc_editor.x = x;
    kdc_editor.y = y;
    kdc_editor.category = category;
    KdcEditorPaint();
    kdc_editor.category = old_category;
    kdc_editor.x = old_x;
    kdc_editor.y = old_y;
}

static void PointerPaintCell(int x, int y)
{
    if (x < 0 || x >= KDC_EDITOR_SIZE || y < 0 || y >= KDC_EDITOR_SIZE) return;
    uint64_t bit = 1ull << x;
    if (pointer.painted[y] & bit) return;
    pointer.painted[y] |= bit;
    PointerApplyCell(x, y, kdc_editor.category);
}

static void PointerEraseCell(int x, int y)
{
    if (x < 0 || x >= KDC_EDITOR_SIZE || y < 0 || y >= KDC_EDITOR_SIZE) return;
    PointerApplyCell(x, y, EDIT_CLEAR);
}

static void PointerOpenBrushes(void)
{
    if (!EditorPaletteAvailable()) return;
    view.screen = KDC_EDITOR_BRUSHES;
    view.editor_group = kdc_editor.group[kdc_editor.category];
    view.row = kdc_editor.brush[kdc_editor.category];
}

static bool PointerPlayEditor(void)
{
    view.error = KdcEditorCheck();
    if (view.error || (!view.active && !BeginSession("saves/practice", true))) return false;
    kdc_editor_playing = true;
    view.screen = 0;
    StartHole();
    return true;
}

static bool PointerExitEditor(void)
{
    if (editor_from_title && view.active) {
        ExitPractice();
        return true;
    }
    kdc_editor_playing = false;
    pointer.armed = false;
    view.title_background = !editor_from_title;
    view.screen = editor_from_title ? 0 : 1;
    view.row = 5;
    return false;
}

static bool EditorBoardCellAt(float x, float y, int width, int *cell_x, int *cell_y)
{
    if (!view.editor_orbit)
        return KdcEditorViewCellAt(x, y, width, cell_x, cell_y);
    if (!g_snes || !g_snes->cart) return false;
    return KdcEditorOrbitCellAt(x, y, width, 224, g_snes->cart->rom,
                                g_snes->cart->romImageSize, cell_x, cell_y);
}

static bool PointerBoard(int y, int ui_x, bool press, bool release, bool frame_moved)
{
    static const int positions[] = {3, 47, 86, 142, 208, 253};
    if (press && PointerIn(ui_x, y, 0, 16, 256, 17)) {
        for (int i = 0; i < EDIT_CATEGORY_COUNT; ++i) {
            if (ui_x >= positions[i] && ui_x < positions[i+1]-2) {
                kdc_editor.category = (KdcEditorCategory)i;
                pointer.armed = false;
                view.error = NULL;
                return false;
            }
        }
    }
    if (press && PointerIn(ui_x, y, 0, 209, 256, 14)) {
        if (PointerIn(ui_x, y, 2, 209, 60, 14)) PointerOpenBrushes();
        else if (PointerIn(ui_x, y, 66, 209, 60, 14)) return PointerPlayEditor();
        else if (PointerIn(ui_x, y, 130, 209, 60, 14)) {
            view.screen = KDC_EDITOR_FILES;
            view.row = 0;
        } else if (PointerIn(ui_x, y, 194, 209, 60, 14)) return PointerExitEditor();
        pointer.press_valid = false;
        pointer.dragging = false;
        return false;
    }

    if (release && pointer.press_valid && !pointer.dragging) {
        kdc_editor.x = pointer.press_x;
        kdc_editor.y = pointer.press_y;
        pointer.armed = true;
        pointer.armed_x = pointer.press_x;
        pointer.armed_y = pointer.press_y;
        pointer.press_valid = false;
        return false;
    }

    int cell_x, cell_y;
    bool hit = y >= 37 && y < 198 &&
        EditorBoardCellAt(pointer.x, pointer.y, pointer.frame_width, &cell_x, &cell_y);
    if (!hit) {
        if (!pointer.down) pointer.press_valid = false;
        return false;
    }
    kdc_editor.x = cell_x;
    kdc_editor.y = cell_y;
    if (press) {
        pointer.press_valid = true;
        pointer.press_x = cell_x;
        pointer.press_y = cell_y;
        pointer.press_pointer_x = pointer.x;
        pointer.press_pointer_y = pointer.y;
        pointer.dragging = false;
        memset(pointer.painted, 0, sizeof(pointer.painted));
        if (pointer.armed && pointer.armed_x == cell_x && pointer.armed_y == cell_y) {
            KdcEditorHistoryCheckpoint();
            PointerPaintCell(cell_x, cell_y);
            pointer.dragging = true;
        }
    } else if (pointer.down && pointer.press_valid) {
        bool drag_motion = fabsf(pointer.x - pointer.press_pointer_x) >= 1.0f ||
            fabsf(pointer.y - pointer.press_pointer_y) >= 1.0f;
        if (!pointer.dragging && drag_motion) {
            pointer.dragging = true;
            KdcEditorHistoryCheckpoint();
            PointerPaintCell(pointer.press_x, pointer.press_y);
            PointerPaintCell(cell_x, cell_y);
        } else if (pointer.dragging && frame_moved) {
            PointerPaintCell(cell_x, cell_y);
        }
    }
    if (!pointer.down) pointer.press_valid = false;
    return false;
}

static void PointerBrushes(int x, int y)
{
    KdcEditorCategory category = kdc_editor.category;
    const KdcEditorPalette *palette = &kdc_editor_palettes[category];
    const KdcEditorBrushGroup *group = &palette->groups[view.editor_group];
    enum { VISIBLE = 8 };
    if (PointerIn(x, y, 13, 44, 230, 15) && palette->count > 1) {
        view.editor_group = (view.editor_group + 1) % palette->count;
        view.row = view.editor_group == kdc_editor.group[category] ? kdc_editor.brush[category] : 0;
        return;
    }
    if (y >= 176 && y < 195) {
        view.screen = KDC_EDITOR_BOARD;
        return;
    }
    int first = view.row < VISIBLE ? 0 : view.row - VISIBLE + 1;
    if (first + VISIBLE > group->count)
        first = group->count > VISIBLE ? group->count - VISIBLE : 0;
    if (PointerIn(x, y, 239, 62, 4, 14*VISIBLE) && group->count > VISIBLE) {
        int range = group->count - VISIBLE;
        int offset = (y - 62) * range / (14*VISIBLE - 1);
        view.row = offset + VISIBLE/2;
        if (view.row >= group->count) view.row = group->count - 1;
        return;
    }
    if (!PointerIn(x, y, 15, 62, 222, 14*VISIBLE)) return;
    int row = first + (y - 62)/14;
    if (row >= group->count) return;
    view.row = row;
    kdc_editor.group[category] = view.editor_group;
    kdc_editor.brush[category] = view.row;
    view.screen = KDC_EDITOR_BOARD;
}

static void PointerFiles(int x, int y)
{
    if (PointerIn(x, y, 20, 50, 216, 18)) {
        if (x < 107) kdc_editor.slot = (kdc_editor.slot+8)%9;
        else if (x >= 149) kdc_editor.slot = (kdc_editor.slot+1)%9;
        return;
    }
    if (PointerIn(x, y, 20, 74, 216, 16)) {
        view.error = KdcEditorFile(true);
        view.screen = KDC_EDITOR_BOARD;
    } else if (PointerIn(x, y, 20, 90, 216, 16)) {
        view.error = KdcEditorFile(false);
        pointer.armed = false;
        view.screen = KDC_EDITOR_BOARD;
    } else if (PointerIn(x, y, 20, 106, 216, 16)) {
        view.error = KdcEditorExportCourse();
        view.screen = KDC_EDITOR_BOARD;
    } else if (PointerIn(x, y, 20, 172, 216, 18)) {
        view.screen = KDC_EDITOR_BOARD;
    }
}

static bool ProcessEditorPointer(void)
{
    bool down = pointer.down, press = down && !pointer.was_down;
    bool release = !down && pointer.was_down;
    bool secondary_press = pointer.secondary_down && !pointer.was_secondary_down;
    bool secondary_release = !pointer.secondary_down && pointer.was_secondary_down;
    pointer.was_down = down;
    pointer.was_secondary_down = pointer.secondary_down;
    if (!pointer.present || view.screen < KDC_EDITOR_BOARD) {
        pointer.press_valid = false;
        pointer.dragging = false;
        pointer.secondary_dragging = false;
        pointer.secondary_orbiting = false;
        return false;
    }
    bool frame_moved = pointer.have_last &&
        (pointer.x != pointer.last_x || pointer.y != pointer.last_y);
    float drag_x = pointer.have_last ? pointer.x - pointer.last_x : 0;
    float drag_y = pointer.have_last ? pointer.y - pointer.last_y : 0;
    pointer.last_x = pointer.x;
    pointer.last_y = pointer.y;
    pointer.have_last = true;
    if (secondary_press) {
        pointer.secondary_dragging = true;
        pointer.secondary_orbiting = false;
        pointer.secondary_press_x = pointer.x;
        pointer.secondary_press_y = pointer.y;
    }
    if (view.screen == KDC_EDITOR_BOARD && view.editor_orbit) {
        if (pointer.secondary_down && pointer.secondary_dragging) {
            float total_x = pointer.x - pointer.secondary_press_x;
            float total_y = pointer.y - pointer.secondary_press_y;
            if (!pointer.secondary_orbiting && total_x * total_x + total_y * total_y >= 16)
                pointer.secondary_orbiting = true;
            if (pointer.secondary_orbiting && frame_moved)
                KdcEditorOrbitDrag(drag_x, drag_y);
        }
        if (pointer.middle_down && frame_moved)
            KdcEditorOrbitPan(drag_x, drag_y);
    }
    if (secondary_release) {
        if (pointer.secondary_dragging && !pointer.secondary_orbiting) {
            int cell_x, cell_y;
            if (pointer.y >= 37 && pointer.y < 198 &&
                EditorBoardCellAt(pointer.x, pointer.y, pointer.frame_width,
                                  &cell_x, &cell_y)) {
                KdcEditorHistoryCheckpoint();
                PointerEraseCell(cell_x, cell_y);
            }
        }
        pointer.secondary_dragging = false;
        pointer.secondary_orbiting = false;
    }
    int x = (int)floorf(pointer.x), y = (int)floorf(pointer.y);
    int ui_x = x - (pointer.frame_width - 256)/2;
    if (view.screen == KDC_EDITOR_BOARD)
        return PointerBoard(y, ui_x, press, release, frame_moved);
    if (press && view.screen == KDC_EDITOR_BRUSHES) PointerBrushes(ui_x, y);
    else if (press && view.screen == KDC_EDITOR_FILES) PointerFiles(ui_x, y);
    return false;
}

static void CycleEditorBrush(int direction)
{
    KdcEditorCategory category = kdc_editor.category;
    const KdcEditorBrushGroup *group =
        &kdc_editor_palettes[category].groups[kdc_editor.group[category]];
    if (group->count > 0)
        kdc_editor.brush[category] =
            (kdc_editor.brush[category] + group->count + direction) % group->count;
}

static void CycleEditorGroup(int direction)
{
    KdcEditorCategory category = kdc_editor.category;
    const KdcEditorPalette *palette = &kdc_editor_palettes[category];
    if (palette->count > 1)
        kdc_editor.group[category] =
            (kdc_editor.group[category] + palette->count + direction) % palette->count;
    kdc_editor.brush[category] = 0;
}

static bool ProcessEditorKeys(void)
{
    uint32_t pressed = pointer.keys & ~pointer.was_keys;
    pointer.was_keys = pointer.keys;
    if (view.screen != KDC_EDITOR_BOARD) return false;
    if (pressed & KDC_EDITOR_KEY_TOGGLE_ORBIT) {
        view.editor_orbit = !view.editor_orbit;
        KdcEditorOrbitReset();
        pointer.armed = false;
    }
    static const struct {
        uint32_t key;
        KdcEditorCategory category;
    } categories[] = {
        {KDC_EDITOR_KEY_CATEGORY_TERRAIN, EDIT_TERRAIN},
        {KDC_EDITOR_KEY_CATEGORY_TEE, EDIT_TEE},
        {KDC_EDITOR_KEY_CATEGORY_ENEMIES, EDIT_ENEMIES},
        {KDC_EDITOR_KEY_CATEGORY_OBSTACLES, EDIT_OBSTACLES},
        {KDC_EDITOR_KEY_CATEGORY_CLEAR, EDIT_CLEAR},
    };
    for (unsigned i = 0; i < sizeof(categories) / sizeof(*categories); ++i)
        if (pressed & categories[i].key) {
            kdc_editor.category = categories[i].category;
            pointer.armed = false;
        }
    if (pressed & KDC_EDITOR_KEY_BRUSH_PREVIOUS) CycleEditorBrush(-1);
    if (pressed & KDC_EDITOR_KEY_BRUSH_NEXT) CycleEditorBrush(1);
    if (pressed & KDC_EDITOR_KEY_GROUP_PREVIOUS) CycleEditorGroup(-1);
    if (pressed & KDC_EDITOR_KEY_GROUP_NEXT) CycleEditorGroup(1);
    if (pressed & (KDC_EDITOR_KEY_RAISE | KDC_EDITOR_KEY_LOWER)) {
        KdcEditorAdjustHeightWithHistory(pressed & KDC_EDITOR_KEY_RAISE ? 1 : -1);
        pointer.armed = false;
    }
    if (pressed & KDC_EDITOR_KEY_UNDO) {
        KdcEditorUndo();
        pointer.armed = false;
        view.error = NULL;
    }
    if (pressed & KDC_EDITOR_KEY_REDO) {
        KdcEditorRedo();
        pointer.armed = false;
        view.error = NULL;
    }
    if (pressed & KDC_EDITOR_KEY_SAVE)
        view.error = KdcEditorFile(true);
    if (pressed & KDC_EDITOR_KEY_PLAYTEST)
        return PointerPlayEditor();
    if (view.editor_orbit) {
        int horizontal = !!(pointer.keys & KDC_EDITOR_KEY_CAMERA_RIGHT) -
            !!(pointer.keys & KDC_EDITOR_KEY_CAMERA_LEFT);
        int vertical = !!(pointer.keys & KDC_EDITOR_KEY_CAMERA_OUT) -
            !!(pointer.keys & KDC_EDITOR_KEY_CAMERA_IN);
        KdcEditorOrbitInput(horizontal * 32767, vertical * 32767,
                            (pointer.keys & KDC_EDITOR_KEY_CAMERA_RESET) != 0, 1.0 / 60.0);
        if (pointer.wheel_y) KdcEditorOrbitZoom(pointer.wheel_y);
    } else if (pointer.wheel_y && pointer.present) {
        int cell_x, cell_y;
        if (pointer.y >= 37 && pointer.y < 198 &&
            EditorBoardCellAt(pointer.x, pointer.y, pointer.frame_width,
                              &cell_x, &cell_y)) {
            kdc_editor.x = cell_x;
            kdc_editor.y = cell_y;
            KdcEditorAdjustHeightWithHistory(pointer.wheel_y > 0 ? 1 : -1);
            pointer.armed = false;
        }
    }
    return false;
}

bool KdcPracticeFrame(uint32_t *inputs)
{
    uint32_t held = *inputs & 0xffffff;
    /* Keyboard chords are editor commands, not simultaneous presses of the
     * SNES key physically underneath them (notably Ctrl+Z versus keyboard B). */
    if (view.screen >= KDC_EDITOR_BOARD &&
        (pointer.keys & (KDC_EDITOR_KEY_UNDO | KDC_EDITOR_KEY_REDO | KDC_EDITOR_KEY_SAVE)))
        held = 0;
    uint32_t pressed = held & ~previous;
    previous = held;
    swallowed &= held;
    *inputs &= ~swallowed;
    if (!view.screen) {
        if (view.title && (pressed & SNES_PAD_SELECT)) {
            KdcReplayOpenBrowser(true);
            swallowed |= held;
            *inputs = 0;
            return true;
        }
        /* CPU and custom 2P menus/results keep their own use of Start. */
        bool match = view.cpu || view.custom_match;
        bool pause = view.active && (pressed & SNES_PAD_START) && (!match || in_hole);
        if (!pause) { KdcCpuFrame(inputs); return true; }
        view.screen = 2;
        view.row = 0;
        view.error = NULL;
        swallowed |= held;
        return false;
    }
    swallowed |= held;
    /* Pointer helpers only return true for transitions that replace this
     * guest frame; ordinary pointer edits still let the frame continue. */
    if (ProcessEditorPointer()) return false;
    if (ProcessEditorKeys()) return false;
    /* Both controller seats belong to the overlay while the title runs. */
    *inputs = 0;
    uint32_t directions = held & (SNES_PAD_UP | SNES_PAD_DOWN | SNES_PAD_LEFT | SNES_PAD_RIGHT);
    if (!directions || (pressed & directions)) repeat = 0;
    else if (++repeat >= 20 && (repeat - 20) % 6 == 0) pressed |= directions;
    if (view.screen == KDC_EDITOR_FILES) {
        if (pressed & SNES_PAD_LEFT) kdc_editor.slot = (kdc_editor.slot+8)%9;
        if (pressed & SNES_PAD_RIGHT) kdc_editor.slot = (kdc_editor.slot+1)%9;
        if (pressed & SNES_PAD_UP) view.row = (view.row + 2) % 3;
        if (pressed & SNES_PAD_DOWN) view.row = (view.row + 1) % 3;
        if (pressed & SNES_PAD_A) {
            if (view.row == 2) view.error = KdcEditorExportCourse();
            else {
                view.error = KdcEditorFile(view.row == 0);
                if (view.row == 1) pointer.armed = false;
            }
            view.screen = KDC_EDITOR_BOARD;
        }
        if (pressed & SNES_PAD_B) view.screen = KDC_EDITOR_BOARD;
        return true;
    }
    if (view.screen == KDC_EDITOR_BRUSHES) {
        KdcEditorCategory category = kdc_editor.category;
        const KdcEditorPalette *palette = &kdc_editor_palettes[category];
        int direction = !!(pressed & SNES_PAD_R) - !!(pressed & SNES_PAD_L);
        if (direction && palette->count > 1) {
            view.editor_group = (view.editor_group + palette->count + direction) % palette->count;
            view.row = view.editor_group == kdc_editor.group[category] ? kdc_editor.brush[category] : 0;
        }
        int count = palette->groups[view.editor_group].count;
        direction = !!(pressed & SNES_PAD_DOWN) - !!(pressed & SNES_PAD_UP);
        view.row = (view.row + count + direction) % count;
        if (pressed & SNES_PAD_B) view.screen = KDC_EDITOR_BOARD;
        else if (pressed & SNES_PAD_A) {
            kdc_editor.group[category] = view.editor_group;
            kdc_editor.brush[category] = view.row;
            view.screen = KDC_EDITOR_BOARD;
        }
        return true;
    }
    if (view.screen == KDC_EDITOR_BOARD) {
        if (pressed) view.error = NULL;
        int x = kdc_editor.x, y = kdc_editor.y;
        /* +X runs down-right across the course, +Y runs up-right. */
        if ((pressed & SNES_PAD_DOWN) && kdc_editor.y) --kdc_editor.y;
        if ((pressed & SNES_PAD_UP) && kdc_editor.y+1 < KDC_EDITOR_SIZE) ++kdc_editor.y;
        if ((pressed & SNES_PAD_LEFT) && kdc_editor.x) --kdc_editor.x;
        if ((pressed & SNES_PAD_RIGHT) && kdc_editor.x+1 < KDC_EDITOR_SIZE) ++kdc_editor.x;
        int direction = !!(pressed & SNES_PAD_R) - !!(pressed & SNES_PAD_L);
        kdc_editor.category = (kdc_editor.category + EDIT_CATEGORY_COUNT + direction) % EDIT_CATEGORY_COUNT;
        KdcEditorCategory category = kdc_editor.category;
        if ((pressed & SNES_PAD_Y) && (category == EDIT_TERRAIN || category == EDIT_ENEMIES ||
                                       category == EDIT_OBSTACLES)) {
            view.screen = KDC_EDITOR_BRUSHES;
            view.editor_group = kdc_editor.group[category];
            view.row = kdc_editor.brush[category];
            return true;
        }
        if ((pressed & SNES_PAD_A) || ((held & SNES_PAD_A) && (x != kdc_editor.x || y != kdc_editor.y))) {
            if (pressed & SNES_PAD_A) KdcEditorHistoryCheckpoint();
            KdcEditorPaint();
        }
        if (pressed & SNES_PAD_SELECT) { view.screen = KDC_EDITOR_FILES; view.row = 0; }
        if (pressed & SNES_PAD_START) {
            view.error = KdcEditorCheck();
            if (!view.error && (view.active || BeginSession("saves/practice", true))) {
                kdc_editor_playing = true;
                view.screen = 0;
                StartHole();
                return false;
            }
        }
        if (pressed & SNES_PAD_B) {
            if (editor_from_title && view.active) {
                ExitPractice();
                return false;
            }
            kdc_editor_playing = false;
            pointer.armed = false;
            view.title_background = !editor_from_title;
            view.screen = editor_from_title ? 0 : 1;
            view.row = 5;
        }
        return true;
    }
    if (pressed & SNES_PAD_B) {
        if ((view.screen == 1 || view.screen == 3) && view.active) {
            ExitPractice();
            return false;
        }
        view.screen = 0;
        view.title_background = false;
        view.row = 0;
        view.error = NULL;
        return true;
    }
    bool match = view.cpu || view.custom_match;
    int rows = view.screen == 1 ? 6 : view.screen == 3 ? 3 : match ? 2 : 4;
    if (pressed & SNES_PAD_UP) view.row = (view.row + rows - 1) % rows;
    if (pressed & SNES_PAD_DOWN) view.row = (view.row + 1) % rows;
    if (view.screen == 1) {
        if (pressed & SNES_PAD_SELECT) { KdcReplayOpenBrowser(true); return true; }
        if (pressed & SNES_PAD_Y) { KdcReplayToggleGhost(); return true; }
        int direction = !!(pressed & SNES_PAD_RIGHT) - !!(pressed & SNES_PAD_LEFT);
        if (direction) {
            view.error = NULL;
            if (view.row == 0) {
                int mcount = PracticeModeCount();
                view.mode = (view.mode + direction + mcount) % mcount;
                ClampPracticeSelection();
            } else if (view.row == 1) {
                int count = PracticeCourseCount(view.mode);
                view.course = (view.course + direction + count) % count;
            } else if (view.row == 2) view.hole = (view.hole + direction + 8) % 8;
            else if (view.row == 3) view.ability =
                (view.ability + direction + KDC_PRACTICE_ABILITIES) % KDC_PRACTICE_ABILITIES;
        }
        if (pressed & (SNES_PAD_A | SNES_PAD_START)) {
            if (view.row == 4) { StartHole(); return false; }
            else if (view.row == 5) OpenSelectedHoleEditor();
            else ++view.row;
        }
    } else if (view.screen == 3) {
        int direction = !!(pressed & SNES_PAD_RIGHT) - !!(pressed & SNES_PAD_LEFT);
        if (direction) {
            view.error = NULL;
            int pcount = (int)KdcCoursePackCount();
            if (view.row == 0 && pcount > 0) {
                view.pack = (view.pack + direction + pcount) % pcount;
                view.pack_course = 0;
                ClampPackSelection();
            } else if (view.row == 1 && pcount > 0) {
                const KdcCoursePack *p = KdcCoursePackGet((unsigned)view.pack);
                int ccount = p && p->course_count ? (int)p->course_count : 1;
                view.pack_course = (view.pack_course + direction + ccount) % ccount;
            }
        }
        if (pressed & (SNES_PAD_A | SNES_PAD_START)) {
            if (view.row == 2) { StartCustomCourse(); return false; }
            else ++view.row;
        }
    } else if (view.screen == 2 && (pressed & SNES_PAD_SELECT)) {
        KdcReplayOpenBrowser(false);
        return true;
    } else if (view.screen == 2 && (pressed & SNES_PAD_X)) {
        KdcReplayToggleRecord();
        return true;
    } else if (view.screen == 2 && (pressed & SNES_PAD_Y)) {
        KdcReplayToggleGhost();
        return true;
    } else if (pressed & (SNES_PAD_A | SNES_PAD_START)) {
        /* A CPU or custom 2P match's pause offers only RESUME and EXIT MATCH. */
        switch (match && view.row == 1 ? 3 : view.row) {
        case 0: view.screen = 0; break;
        case 1: RtlReset(1); KdcPracticeReset(); break;
        case 2:
            KdcDevSelect(NULL);
            picker_reset = true;
            RtlReset(1);
            picker_reset = false;
            view.screen = kdc_editor_playing ? KDC_EDITOR_BOARD : 1;
            view.title_background = true;
            view.row = 0;
            break;
        case 3: ExitPractice(); break;
        }
    }
    return view.title_background;
}
