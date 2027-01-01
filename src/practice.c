/* USA title-menu extension. Hardware and the hole loader remain framework/
 * guest owned; see docs/practice.md and docs/cpu-opponent.md for the
 * observed entry points. */
#include "practice.h"
#include "casual_rules.h"
#include "decomp_scene_memory.h"
#include "replay.h"
#include "hole_editor.h"
#include "editor_course.h"
#include "editor_ui.h"
#include "hole_import.h"
#include "course_pack.h"
#include "dev_start.h"
#include "cpu_opponent.h"
#include "cpu_preview.h"
#include "netplay.h"
#include "common_rtl.h"
#include "cpu_state.h"
#include "flow_points.h"
#include "snes/snes.h"
#include "snes/cart.h"
#include "snes_overlay_draw.h"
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
static void (*share_copy)(const KdcPracticeView *view);
static bool (*share_paste)(void);
static KdcEditorInput editor_input = {.frame_width = 256};
extern Snes *g_snes;
/* The menus of decomp_mode_menu.c. */
enum {
    ENTRY_COUNT = 0x4a,              /* direct page, while a menu is built */
    ENTRY_Y = 0xea97, ENTRY_RESULT = 0xeaa0,
    STACK_TOP = 0x1fff,
    /* Return addresses on the stack, as JSR pushes them, all in bank $83. */
    MENU_RETURN = 0xbb46,            /* RunMenu called MenuBuild */
    ROOT_MENU_RETURN = 0xb744,       /* RebuildMenuWithoutUnlocks called RunMenu */
    TWO_PLAYER_MENU_RETURN = 0xb835, /* TwoPlayerMenu called RunMenu */
    COURSE_SELECT_LEAVES = 0x83d6d6, /* the RTL of MatchCourseSelect */
};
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
     * save-state slots and rewind buffers. Those of a network match say whether
     * its course is in use (netplay_match.h), and without them no rollback works. */
    return KdcCpuPlanning() || KdcNetplayGated() ||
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
        unsigned at = TEXT_TILEMAP + 2 * (y * 32 + x + i);
        ram[at] = (uint8_t)(glyph == KDC_PRACTICE_NO_GLYPH ? 31u : glyph);
        ram[at + 1] = 0x20;
    }
}

/* Swap the battery image so the session's own writes land in `root`. The
 * session starts from a copy of the ordinary save, so the game sees the same
 * unlocks; the ordinary image is restored, byte for byte, when it ends. */
static bool BeginSession(const char *root, bool fresh)
{
    if (!g_sram || g_sram_size <= 0 ||
        !KdcRulesSaveRoot(RtlSaveRoot())) {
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
    view.active = view.daily = false;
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
    while (width < limit && ram[TEXT_TILEMAP + 2 * (y * 32 + x + width)])
        ++width;
    return width;
}

/* Blank a label's cells with the guest's empty tile. */
static void MenuClearLabel(uint8_t *ram, unsigned x, unsigned y, unsigned width)
{
    for (unsigned i = 0; i < width && x + i < 32; ++i) {
        unsigned at = TEXT_TILEMAP + 2 * (y * 32 + x + i);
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
        entry->x = ram[ENTRY_X + i];
        entry->y = ram[ENTRY_Y + i];
        entry->result = ram[ENTRY_RESULT + i];
        entry->width = MenuLabelWidth(ram, entry->x, entry->y);
        for (unsigned c = 0; c < entry->width; ++c) {
            unsigned at = TEXT_TILEMAP + 2 * (entry->y * 32 + entry->x + c);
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
    unsigned extension_y = ram[ENTRY_Y + n - 1] + 2;
    for (unsigned i = 0; i < EXT_COUNT; ++i) slots[slot_count++] = extension_y + 2 * i;

    /* Blank the guest's labels, then draw every entry in its new row. */
    for (unsigned i = 0; i < guest_count; ++i)
        MenuClearLabel(ram, guest[i].x, guest[i].y, guest[i].width);
    for (unsigned k = 0; k < order_count; ++k) {
        int item = order[k];
        unsigned row_x = ram[ENTRY_X], row_y = slots[k];
        uint8_t result;
        if (item >= 0) {
            const MenuEntry *entry = &guest[item];
            row_x = entry->x;
            result = entry->result;
            for (unsigned c = 0; c < entry->width && row_x + c < 32; ++c) {
                unsigned at = TEXT_TILEMAP + 2 * (row_y * 32 + row_x + c);
                ram[at] = entry->glyph[c];
                ram[at + 1] = entry->attr[c];
            }
        } else {
            unsigned which = (unsigned)(-item - 1);
            result = extension_results[which];
            Label(ram, row_x, row_y, extension_labels[which],
                  (unsigned)strlen(extension_labels[which]));
        }
        ram[ENTRY_X + k] = (uint8_t)row_x;
        ram[ENTRY_Y + k] = (uint8_t)row_y;
        ram[ENTRY_RESULT + k] = result;
    }
    ram[count_address] = (uint8_t)order_count;
}

/* BBD8 runs after the root menu's entries are laid out and before the
 * tilemap upload. Either list the menu in this extension's order, or (after
 * 1P VS CPU) turn the same menu into the difficulty choice. */
static void RootMenu(CpuState *cpu, uint8_t *ram)
{
    unsigned count_address = (cpu->D + ENTRY_COUNT) & 0xffff;
    unsigned n = Word(ram, count_address);
    if (n < 3 || n > 6) return;
    unsigned x = ram[ENTRY_X], y = ram[ENTRY_Y + n - 1] + 2;
    if (x > 23 || y > 21) return;
    if (choosing) {
        static const char *const names[] = {"EASY", "MEDIUM", "HARD"};
        for (unsigned i = 0; i < n; ++i)
            Label(ram, ram[ENTRY_X + i], ram[ENTRY_Y + i], i < 3 ? names[i] : "", 12);
        for (unsigned i = 0; i < 3; ++i) ram[ENTRY_RESULT + i] = (uint8_t)(RESULT_EASY + i);
        ram[count_address] = 3;
        ram[MENU_CAN_CANCEL] = 1; /* Let B cancel, as the guest's submenus do. */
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
    unsigned count_address = (cpu->D + ENTRY_COUNT) & 0xffff;
    unsigned n = Word(ram, count_address);
    if (n < 1 || n > 4) return;
    unsigned x = ram[ENTRY_X], y = ram[ENTRY_Y + n - 1] + 2;
    if (x > 20 || y > 21) return;
    ram[ENTRY_X + n] = (uint8_t)x;
    ram[ENTRY_Y + n] = (uint8_t)y;
    ram[ENTRY_RESULT + n] = RESULT_MORE_COURSES;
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
    if (Word(cpu->ram, CURRENT_SONG) == music) {
        if (!editing) editor_music_active = false;
        return;
    }
    /* Borrow the input-update call boundary: resume at $80:8F5B when the
     * music routine consumes this temporary far-return frame. */
    cpu->S = (uint16_t)(cpu->S - 3);
    WriteWord(cpu->ram, (uint16_t)(cpu->S + 1), (uint16_t)(AT(KdcFlowFrameStep) - 1));
    cpu->ram[(uint16_t)(cpu->S + 3)] = (uint8_t)(AT(KdcFlowFrameStep) >> 16);
    cpu->A = music;
    KdcFlowRedirect(AT(KdcHleMusicPlay));
}

static void Observe(CpuState *cpu, uint32_t pc)
{
    uint8_t *ram = cpu->ram;
    switch (pc & 0x7fffff) {
    case KDC_SITE(KdcFlowFrameStep):
        EditorMusic(cpu);
        break;
    case KDC_SITE(KdcFlowBootReady):
        if (!custom_2p_boot) return;
        custom_2p_boot = false;
        WriteWord(ram, TWO_PLAYER, 1u);
        WriteWord(ram, EXTRA_COURSES, 0u);
        KdcFlowRedirect(AT(GameStart));
        break;
    case KDC_SITE(KdcFlowHoleLoaded):
        in_hole = true;
        /* The loader has cleared abilities; seed both players before C342
         * creates their objects and the conditions portraits. */
        if (ability_pending) {
            ram[PLAYER_ABILITY] = ram[PLAYER_2_ABILITY] = (uint8_t)view.ability;
            ram[PLAYER_ABILITY + 1] = ram[PLAYER_2_ABILITY + 1] = 0;
            ability_pending = false;
        }
        break;
    case KDC_SITE(KdcFlowHoleFinished):
        in_hole = false;
        /* Both modes finish here, before score screens and hole progression.
         * F120 is the ordinary title entry on this same main-loop stack. CPU
         * and custom 2P matches carry on through results and course menus. */
        if (!view.active || view.title_background || view.cpu || view.custom_match) return;
        view.screen = kdc_editor_playing ? KDC_EDITOR_BOARD : 1;
        if (kdc_editor_playing) KdcEditorUiOpen();
        view.row = 4;
        view.title_background = true;
        view.error = NULL;
        swallowed |= previous;
        KdcDevSelect(NULL);
        KdcFlowRedirect(AT(KdcFlowEnterTitle));
        fputs(kdc_editor_playing ? "Practice: hole finished, returned to editor\n" :
              "Practice: hole finished, returned to picker\n", stderr);
        break;
    case KDC_SITE(KdcFlowTitlePoll):
        /* Returning from a hole needs no second press of title-screen Start. */
        if (view.title_background) KdcFlowRedirect(AT(KdcFlowTitleAccepted));
        break;
    case KDC_SITE(KdcFlowMenuLaidOut):
        /* BB4A's caller is BB44, whose caller identifies the specific menu:
         * B744 is the root mode menu; B835 is the 2P PLAY/EXTRA submenu. */
        if (cpu->S > STACK_TOP - 4 || Word(ram, cpu->S + 1) != MENU_RETURN) return;
        if (Word(ram, cpu->S + 3) == ROOT_MENU_RETURN) {
            RootMenu(cpu, ram);
        } else if (Word(ram, cpu->S + 3) == TWO_PLAYER_MENU_RETURN) {
            TwoPlayerSubmenu(cpu, ram);
        }
        break;
    case KDC_SITE(KdcFlowRootMenuResult):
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
                KdcFlowRedirect(AT(RebuildMenuWithoutUnlocks));
            }
            return;
        }
        if (cpu->A == RESULT_CPU) {
            /* Rebuild the root menu on its original stack as the choice of
             * CPU difficulty, with the cursor on the first entry. */
            choosing = true;
            ram[MENU_CURSOR] = ram[MENU_CURSOR + 1] = 0;
            KdcFlowRedirect(AT(RebuildMenuWithoutUnlocks));
            return;
        }
        if (cpu->A != RESULT_PRACTICE && cpu->A != RESULT_EDITOR) return;
        editor_from_title = cpu->A == RESULT_EDITOR;
        if (editor_from_title) KdcEditorUiOpen();
        view.cpu = 0;
        view.custom_match = false;
        ClampPracticeSelection();
        view.screen = editor_from_title ? KDC_EDITOR_BOARD : 1;
        view.title_background = true;
        view.row = 0;
        view.error = NULL;
        /* Rebuild the root menu on its original stack. Run it without guest
         * input underneath the picker, preserving animation and music. */
        KdcFlowRedirect(AT(RebuildMenuWithoutUnlocks));
        break;
    case KDC_SITE(KdcFlowTwoPlayerMenuResult):
        if (cpu->A == RESULT_MORE_COURSES) {
            ClampPackSelection();
            view.screen = 3;
            view.row = 0;
            view.title_background = true;
            view.error = NULL;
            KdcFlowRedirect(AT(TwoPlayerMenu));
            return;
        }
        /* Regular PLAY COURSE (0), EXTRA COURSE (1), or B (< 0). */
        KdcCoursePackClearActive();
        view.custom_match = false;
        break;
    case KDC_SITE(KdcFlowTwoPlayerChosen):
        /* The 2P menu has committed to a match ($17FF := 1). A CPU match
         * keeps its records in its own save from here on. */
        if (!view.cpu || view.active) return;
        if (BeginSession("saves/cpu", false))
            fprintf(stderr, "CPU match: started (%s)\n", KdcCpuName((unsigned)view.cpu));
        else
            fprintf(stderr, "CPU match: %s; results will use the ordinary save\n", view.error);
        break;
    case KDC_SITE(KdcFlowCourseSelect):
        /* Two-player course select screen entry. */
        if (!view.custom_match || !KdcCoursePackHasActive()) return;
        if (custom_2p_committed) {
            custom_2p_committed = false;
            WriteWord(ram, IN_COURSE_SELECT, 2u);
            WriteWord(ram, PLAYER_ABILITY, 0u);
            WriteWord(ram, PLAYER_2_ABILITY, 0u);
            WriteWord(ram, COURSE, 16u);
            WriteWord(ram, COURSE_WORD, 32u);
            WriteWord(ram, COURSE_NOT_CHOSEN, 0u);
            KdcFlowRedirect(COURSE_SELECT_LEAVES);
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
        KdcFlowRedirect(AT(KdcFlowEnterTitle));
        fputs("Custom 2P: returned to course picker\n", stderr);
        break;
    }
}

void KdcPracticeInitialize(void)
{
    static const uint32_t sites[] = {
        AT(KdcFlowBootReady), AT(KdcFlowMenuLaidOut), AT(KdcFlowRootMenuResult),
        AT(KdcFlowTwoPlayerMenuResult), AT(KdcFlowTwoPlayerChosen), AT(KdcFlowCourseSelect),
        AT(KdcFlowHoleLoaded), AT(KdcFlowHoleFinished), AT(KdcFlowTitlePoll), AT(KdcFlowFrameStep),
    };
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!KdcFlowOn(sites[i], Observe)) {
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

void KdcPracticeSetAside(bool away)
{
    static KdcPracticeView kept;
    static bool flags[7], playing;
    static unsigned cpu;
    bool *const live[] = {&ability_pending, &picker_reset, &choosing, &in_hole, &editor_from_title,
                          &custom_2p_boot, &custom_2p_committed};
    for (unsigned i = 0; i < sizeof(live) / sizeof(live[0]); ++i) {
        if (away) flags[i] = *live[i];
        else *live[i] = flags[i];
    }
    if (away) {
        kept = view;
        playing = kdc_editor_playing;
        cpu = KdcCpuDifficulty();
    } else {
        view = kept;
        kdc_editor_playing = playing;
        KdcCpuSelect(cpu);
    }
    KdcDevSetAside(away);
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

/* Copies the chosen hole into the first empty hole of the open course, or a
 * new course when that one is full. */
static bool OpenSelectedHoleEditor(void)
{
    if (view.mode >= 4) {
        view.error = "PACK HOLES CANNOT BE EDITED";
        return false;
    }
    view.error = "THAT HOLE CANNOT BE EDITED";
    if (!g_snes || !g_snes->cart || !g_snes->cart->rom) return false;
    KdcEditorUiOpen();
    int hole = KdcEditorCourseHole();
    for (int i = 0; i < KDC_COURSE_HOLES &&
         KdcEditorCourseHoleState(hole) != KDC_HOLE_EMPTY; ++i)
        hole = i;
    if (KdcEditorCourseHoleState(hole) == KDC_HOLE_EMPTY) KdcEditorCourseGo(hole);
    else if (!KdcEditorCourseNew()) {
        view.error = "NO ROOM FOR ANOTHER COURSE";
        return false;
    }
    KdcEditorStrokeBegin();
    const char *error = KdcEditorImportRomHole(g_snes->cart->rom, g_snes->cart->romImageSize,
                                               PracticeRomMap());
    KdcEditorStrokeEnd();
    if (error) return false;
    KdcEditorUiOpen();
    view.screen = KDC_EDITOR_BOARD;
    view.error = NULL;
    editor_from_title = false;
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
    KdcDevSelect(selector);
    RtlReset(1);
    KdcPracticeReset();
    fprintf(stderr, "Practice: %s\n", kdc_editor_playing ? "editor hole" : selector);
    return true;
}

void KdcPracticeSetSharing(void (*copy)(const KdcPracticeView *), bool (*pasted)(void))
{
    share_copy = copy;
    share_paste = pasted;
}

bool KdcPracticeOnTitle(void)
{
    return (view.title || (view.title_background && view.screen == 1)) && !KdcNetplayGated();
}

bool KdcPracticePlay(int mode, int course, int hole, int ability, bool daily)
{
    if (!KdcPracticeOnTitle()) return false;
    KdcPracticeView was = view;
    view.mode = mode;
    view.course = course;
    view.hole = hole;
    view.ability = ability;
    view.cpu = 0;
    view.custom_match = false;
    kdc_editor_playing = false;
    if (!StartHole()) {
        view.mode = was.mode; view.course = was.course; view.hole = was.hole; view.ability = was.ability;
        return false;
    }
    view.daily = daily;
    return true;
}

/* Copy and paste in the pickers. True when the editor took over. */
static bool Share(uint32_t pressed)
{
    if ((pressed & SNES_PAD_L) && share_copy) share_copy(&view);
    if (!(pressed & SNES_PAD_R) || !share_paste || !share_paste()) return false;
    KdcEditorUiOpen();
    view.screen = KDC_EDITOR_BOARD;
    view.error = NULL;
    editor_from_title = false;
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
    view.screen = 0;
    RtlReset(1);
    KdcPracticeReset();
    fputs(cpu ? "CPU match: returned to ordinary title\n" :
          custom ? "Custom 2P: returned to ordinary title\n" :
                   "Practice: returned to ordinary title\n", stderr);
}

void KdcPracticeLeave(void) { if (view.active && view.screen == 1) ExitPractice(); }

/* The host samples once per presented frame and the guest reads once per
 * emulated one, so anything counted since the last read adds up. */
void KdcPracticeEditorInput(const KdcEditorInput *input)
{
    KdcEditorInput next = {.frame_width = 256}, last = editor_input;
    if (input) next = *input;
    next.wheel_x += last.wheel_x;
    next.wheel_y += last.wheel_y;
    if (last.gesture) {
        next.gesture_dx += last.gesture_dx;
        next.gesture_dy += last.gesture_dy;
        if (last.gesture_zoom > 0)
            next.gesture_zoom = last.gesture_zoom * (next.gesture_zoom > 0 ? next.gesture_zoom : 1);
        next.gesture = true;
    }
    size_t used = strlen(last.text);
    if (used) {
        memmove(next.text + used, next.text, sizeof(next.text) - used);
        memcpy(next.text, last.text, used);
        next.text[sizeof(next.text) - 1] = 0;
    }
    editor_input = next;
}

static void LeaveEditor(void)
{
    kdc_editor_playing = false;
    if (editor_from_title && view.active) {
        ExitPractice();
        return;
    }
    view.title_background = !editor_from_title;
    view.screen = editor_from_title ? 0 : 1;
    view.row = 5;
}

/* False when the guest was reset underneath the editor. */
static bool EditorFrame(uint32_t held, uint32_t pressed)
{
    KdcEditorInput input = editor_input;
    editor_input.wheel_x = editor_input.wheel_y = 0;
    editor_input.gesture = false;
    editor_input.gesture_dx = editor_input.gesture_dy = editor_input.gesture_zoom = 0;
    editor_input.text[0] = 0;
    const uint8_t *rom = g_snes && g_snes->cart ? g_snes->cart->rom : NULL;
    size_t rom_size = rom ? g_snes->cart->romImageSize : 0;
    switch (KdcEditorUiFrame(&input, held, pressed, rom, rom_size)) {
    case KDC_EDITOR_UI_PLAY:
        if (!view.active && !BeginSession("saves/practice", true)) {
            KdcEditorUiNotice("The practice save couldn't be set aside. Check the free space");
            view.error = NULL;
            return true;
        }
        kdc_editor_playing = true;
        view.screen = 0;
        StartHole();
        return false;
    case KDC_EDITOR_UI_EXIT: {
        bool session = editor_from_title && view.active;
        LeaveEditor();
        return !session;
    }
    default: return true;
    }
}

bool KdcPracticeFrame(uint32_t *inputs)
{
    /* What follows keeps state that a rollback does not restore. */
    if (KdcNetplayGated()) return true;
    uint32_t held = *inputs & 0xffffff;
    /* Keyboard chords are editor commands, not simultaneous presses of the
     * SNES key physically underneath them (notably Ctrl+Z versus keyboard B). */
    if (view.screen >= KDC_EDITOR_BOARD &&
        (editor_input.keys & (KDC_EDITOR_KEY_UNDO | KDC_EDITOR_KEY_REDO | KDC_EDITOR_KEY_SAVE)))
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
    /* Both controller seats belong to the overlay while the title runs. */
    *inputs = 0;
    if (view.screen >= KDC_EDITOR_BOARD) return EditorFrame(held, pressed);
    uint32_t directions = held & (SNES_PAD_UP | SNES_PAD_DOWN | SNES_PAD_LEFT | SNES_PAD_RIGHT);
    if (!directions || (pressed & directions)) repeat = 0;
    else if (++repeat >= 20 && (repeat - 20) % 6 == 0) pressed |= directions;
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
        if (Share(pressed)) return true;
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
            if (view.row == 4) { view.daily = false; StartHole(); return false; }
            else if (view.row == 5) OpenSelectedHoleEditor();
            else ++view.row;
        }
    } else if (view.screen == 3) {
        if (Share(pressed)) return true;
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
            if (kdc_editor_playing) KdcEditorUiOpen();
            view.title_background = true;
            view.row = 0;
            break;
        case 3: ExitPractice(); break;
        }
    }
    return view.title_background;
}
