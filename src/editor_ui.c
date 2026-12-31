#include "editor_ui.h"
#include "course_share_code.h"
#include "editor_course.h"
#include "editor_map.h"
#include "editor_orbit.h"
#include "editor_parts.h"
#include "editor_view.h"
#include "hole_editor.h"
#include "hole_import.h"
#include "snes_overlay_draw.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Everything is laid out in square units, KDC_EDITOR_UI_HEIGHT to the height
 * of the screen, so controls keep their shape and size at every width. */
enum { H = KDC_EDITOR_UI_HEIGHT, MAX_WIDGETS = 200, MAX_PANELS = 12, NAME = KDC_COURSE_NAME };

typedef enum {
    W_NONE, W_MENU, W_UNDO, W_REDO, W_PAINT, W_ERASE, W_HAND,
    W_EXIT, W_ZOOM_IN, W_ZOOM_OUT, W_FIT, W_ORBIT, W_PLAY, W_COURSE,
    W_ROTATE, W_CLOSE, W_FIELD, W_NEW, W_DELETE, W_CLEAR,
    W_SOURCE_USE, W_ADD, W_EXPORT, W_HAND_OVER, W_COPY_CODE, W_PASTE_CODE, W_OPEN, W_SAVE_EXIT,
    W_HOLE = 100, W_TAB = 110, W_DRAWER_TAB = 120, W_COPY = 130, W_SWAP = 140,
    W_SOURCE = 150, W_VARIANT = 200, W_LIBRARY = 300, W_PART = 400
} WidgetId;
typedef enum { ICON, BUTTON, STRONG, TILE, VARIANT, TAB, CHIP, ROW, FIELD, STEP } WidgetKind;
typedef struct {
    int id;
    WidgetKind kind;
    float x, y, w, h;
    float clip0, clip1; /* visible columns, or rows for the course list */
    bool on, disabled;
    const char *text;
} Widget;
typedef struct { float x, y, w, h; } Box;

typedef enum { TOOL_PAINT, TOOL_ERASE, TOOL_HAND } Tool;
typedef enum { DRAWER_NONE, DRAWER_COURSE, DRAWER_HOLE, DRAWER_SHARE } Drawer;
typedef enum {
    CAPTURE_NONE, CAPTURE_WIDGET, CAPTURE_PANEL, CAPTURE_STROKE, CAPTURE_PAN,
    CAPTURE_ORBIT, CAPTURE_CARRY, CAPTURE_IGNORE
} Capture;

/* What the picture depends on, apart from the board itself. */
typedef struct {
    int width;
    float aspect;
    int tab, part, variant[96], tab_part[KDC_PART_TABS];
    Tool tool;
    Drawer drawer;
    float strip, list; /* scroll positions */
    bool orbit, pad, focused, typing, replacing, confirm_delete, erasing, touch;
    int focus, hover, pressed;
    bool cell_shown;
    int cell_x, cell_y;
    int source[3]; /* original hole: kind, course, hole */
    char name[NAME];
    int caret;
    char notice[160];
    bool exported;
} UiState;
static UiState ui;

/* What it does not. */
static struct {
    bool opened, fit, was_primary, was_secondary, was_middle, dragged, blocked, erase_land;
    uint32_t was_keys, pad_block;
    Capture capture;
    float x, y, press_x, press_y, last_x, last_y, press_scroll, stroke_x, stroke_y;
    float strip_target;
    int stroke_cell_x, stroke_cell_y;
    uint64_t painted[KDC_EDITOR_SIZE];
    unsigned repeat, notice_frames, idle, confirm_frames;
    unsigned idle_revision;
    bool save_failed, keep;
    char exported_path[1024];
    KdcEditorUiAction action;
    const uint8_t *rom;
    size_t rom_size;
} run;

static KdcEditorHost host;
static Widget widgets[MAX_WIDGETS];
static int widget_count, drawer_widgets; /* the drawer's own come first */
static Box panels[MAX_PANELS];
static int panel_count;

static const uint32_t kInk = 0xff2c2350, kPaper = 0xf4fffdf7, kPaperLow = 0xf4f3edf8,
    kMuted = 0xff7a7298, kLine = 0xffd9d0e6, kPink = 0xfff0579b, kWhite = 0xffffffff;
static const uint32_t kTabInk[KDC_PART_TABS] = {
    0xff43a94a, 0xfff0579b, 0xffee7f22, 0xff2f8fe8, 0xff8b5cd6
};

/* ---- Layout --------------------------------------------------------- */

static float Width(void) { return ui.width * ui.aspect; }

static Widget *Add(int id, WidgetKind kind, float x, float y, float w, float h, const char *text)
{
    static Widget spare;
    Widget *out = widget_count < MAX_WIDGETS ? &widgets[widget_count++] : &spare;
    *out = (Widget){id, kind, x, y, w, h, -1e6f, 1e6f, false, false, text};
    return out;
}

static void Panel(float x, float y, float w, float h)
{
    if (panel_count < MAX_PANELS) panels[panel_count++] = (Box){x, y, w, h};
}

enum {
    EDGE = 14, BUTTON_SIZE = 76, GAP = 10, SHELF_X = EDGE + BUTTON_SIZE + 14,
    TILE_SIZE = 88, TILE_STEP = 94, SHELF_TOP = 50, SHELF_BOTTOM = SHELF_TOP + TILE_SIZE + 18,
    VARIANT_TOP = SHELF_BOTTOM + 8, VARIANT_HEIGHT = 58,
    DRAWER_WIDTH = 452, LIST_TOP = 306, LIST_BOTTOM = 610, LIST_STEP = 56,
    BAR_TOP = H - 14 - 104
};

static int TabStart(int tab)
{
    int part = 0;
    while (part < KdcEditorPartCount() && KdcEditorPartGet(part)->tab != tab) ++part;
    return part;
}

static int TabParts(int tab)
{
    int count = 0;
    for (int part = 0; part < KdcEditorPartCount(); ++part) count += KdcEditorPartGet(part)->tab == tab;
    return count;
}

/* Columns between the side tools, or beside the open drawer. */
static float Middle(float *room)
{
    float left = ui.drawer ? EDGE + DRAWER_WIDTH + 14 : SHELF_X, right = Width() - SHELF_X;
    if (room) *room = right - left;
    return (left + right) / 2;
}

/* The shelf keeps its place whichever tab is open. */
static Box StripBox(void)
{
    float room, middle = Middle(&room);
    int most = 0;
    for (int tab = 0; tab < KDC_PART_TABS; ++tab)
        if (TabParts(tab) > most) most = TabParts(tab);
    float width = fminf(most * (float)TILE_STEP + 14, room);
    return (Box){middle - width / 2, SHELF_TOP, width, SHELF_BOTTOM - SHELF_TOP};
}

static float StripLimit(void)
{
    float over = TabParts(ui.tab) * (float)TILE_STEP + 14 - StripBox().w;
    return over > 0 ? over : 0;
}

static float ListLimit(void)
{
    float over = KdcEditorCourseCount() * (float)LIST_STEP - (LIST_BOTTOM - LIST_TOP);
    return over > 0 ? over : 0;
}

static float Bound(float value, float low, float high)
{
    return value < low ? low : value > high ? high : value;
}

static void LayoutDrawer(void)
{
    static const char *const tabs[] = {"Course", "This hole", "Share"};
    static const char *const digits[] = {"1", "2", "3", "4", "5", "6", "7", "8"};
    float x = EDGE + 22, w = DRAWER_WIDTH - 44;
    Panel(EDGE, EDGE, DRAWER_WIDTH, H - 2 * EDGE);
    for (int i = 0; i < 3; ++i)
        Add(W_DRAWER_TAB + i, TAB, x + i * 116.f, EDGE + 18, 110, 52, tabs[i])->on =
            ui.drawer == (Drawer)(i + 1);
    Add(W_CLOSE, ICON, x + w - 52, EDGE + 18, 52, 52, NULL);
    Add(W_SAVE_EXIT, BUTTON, x, H - EDGE - 82, w, 60, "Save and exit");
    if (ui.drawer == DRAWER_COURSE) {
        Add(W_FIELD, FIELD, x, 146, w, 62, NULL)->on = ui.typing;
        Add(W_NEW, BUTTON, x, 228, w, 56, "New course");
        for (int i = 0; i < KdcEditorCourseCount(); ++i) {
            Widget *row = Add(W_LIBRARY + i, ROW, x, LIST_TOP + i * (float)LIST_STEP - ui.list,
                              w, LIST_STEP - 6, KdcEditorCourseName(i));
            row->clip0 = LIST_TOP;
            row->clip1 = LIST_BOTTOM;
            row->on = i == KdcEditorCourseCurrent();
        }
        Add(W_DELETE, BUTTON, x, LIST_BOTTOM + 24, w, 56,
            ui.confirm_delete ? "Press again to delete" : "Delete this course")->on = ui.confirm_delete;
    } else if (ui.drawer == DRAWER_HOLE) {
        Add(W_CLEAR, BUTTON, x, 146, w, 56, "Clear this hole");
        for (int i = 0; i < KDC_COURSE_HOLES; ++i) {
            float at = x + i * (w - 46) / 7;
            Add(W_COPY + i, CHIP, at, 258, 46, 50, digits[i])->disabled = i == KdcEditorCourseHole();
            Add(W_SWAP + i, CHIP, at, 358, 46, 50, digits[i])->disabled = i == KdcEditorCourseHole();
        }
        for (int row = 0; row < 3; ++row) {
            Add(W_SOURCE + 2 * row, STEP, x, 462 + row * 62.f, 56, 52, "<");
            Add(W_SOURCE + 2 * row + 1, STEP, x + w - 56, 462 + row * 62.f, 56, 52, ">");
        }
        Add(W_SOURCE_USE, STRONG, x, 656, w, 60, "Use this hole");
    } else {
        const float half = (w - 12) / 2;
        Add(W_ADD, STRONG, x, 210, w, 60, "Add to my game");
        if (ui.exported && host.hand_over) {
            Add(W_EXPORT, STRONG, x, 384, half, 60, "Save again");
            Add(W_HAND_OVER, BUTTON, x + half + 12, 384, half, 60, host.hand_over_label);
        } else Add(W_EXPORT, STRONG, x, 384, w, 60, "Save as a file");
        if (host.copy_text) Add(W_COPY_CODE, STRONG, x, 536, half, 60, "Copy code");
        if (host.paste_text) Add(W_PASTE_CODE, BUTTON, x + half + 12, 536, half, 60, "Paste code");
        if (host.open_file) Add(W_OPEN, BUTTON, x, 684, w, 56, "Open a file");
    }
}

static void Layout(void)
{
    static const char *const digits[] = {"1", "2", "3", "4", "5", "6", "7", "8"};
    float width = Width();
    widget_count = panel_count = 0;
    if (ui.width < 1) return;

    if (ui.drawer) LayoutDrawer();
    drawer_widgets = widget_count;
    float x = EDGE, y = EDGE;
    Add(W_MENU, ICON, x, y, BUTTON_SIZE, BUTTON_SIZE, "Menu");
    y = 226;
    Add(W_UNDO, ICON, x, y, BUTTON_SIZE, 66, "Undo")->disabled = !KdcEditorCanUndo();
    Add(W_REDO, ICON, x, y + 76, BUTTON_SIZE, 66, "Redo")->disabled = !KdcEditorCanRedo();
    y += 176;
    Add(W_PAINT, ICON, x, y, BUTTON_SIZE, 72, "Place")->on = ui.tool == TOOL_PAINT;
    Add(W_ERASE, ICON, x, y + 82, BUTTON_SIZE, 72, "Erase")->on = ui.tool == TOOL_ERASE;
    Add(W_HAND, ICON, x, y + 164, BUTTON_SIZE, 72, "Move the view")->on = ui.tool == TOOL_HAND;
    x = width - EDGE - BUTTON_SIZE;
    Add(W_EXIT, ICON, x, EDGE, BUTTON_SIZE, BUTTON_SIZE, "Save and exit");
    Add(W_ZOOM_IN, ICON, x, 226, BUTTON_SIZE, 66, "Closer");
    Add(W_ZOOM_OUT, ICON, x, 302, BUTTON_SIZE, 66, "Farther");
    Add(W_FIT, ICON, x, 402, BUTTON_SIZE, 72, "Show the whole hole");
    Add(W_ORBIT, ICON, x, 484, BUTTON_SIZE, 72, "3D view")->on = ui.orbit;

    Box strip = StripBox();
    float tab_width = (strip.w - 24) / KDC_PART_TABS;
    if (tab_width > 190) tab_width = 190;
    float room, middle = Middle(&room);
    float tab_x = middle - tab_width * KDC_PART_TABS / 2;
    for (int i = 0; i < KDC_PART_TABS; ++i)
        Add(W_TAB + i, TAB, tab_x + i * tab_width + 3, 10, tab_width - 6, SHELF_TOP - 8,
            KdcEditorPartTabName(i))->on = i == ui.tab;
    Panel(strip.x, strip.y, strip.w, strip.h);
    int start = TabStart(ui.tab), count = TabParts(ui.tab);
    float first = strip.x + 10 - ui.strip;
    for (int i = 0; i < count; ++i) {
        Widget *tile = Add(W_PART + start + i, TILE, first + i * (float)TILE_STEP, strip.y + 9,
                           TILE_SIZE, TILE_SIZE, KdcEditorPartGet(start + i)->name);
        tile->clip0 = strip.x + 6;
        tile->clip1 = strip.x + strip.w - 6;
        tile->on = start + i == ui.part && ui.tool != TOOL_ERASE;
    }
    const KdcEditorPart *part = KdcEditorPartGet(ui.part);
    if (part->count > 1) {
        float chip = part->count > 12 ? 48 : 54;
        float name = KdcCanvasTextWidth(part->name, 25);
        float rest = 24 + name + 16 + 58 + 12;
        int first_chip = 0, chips = part->count;
        if (rest + chips * chip > room) chip = (room - rest) / chips;
        if (chip < 40) {
            /* No room for them all: show the current one beside Turn. */
            chip = 54;
            first_chip = ui.variant[ui.part];
            chips = 1;
        }
        float total = rest + chips * chip;
        float at = middle - total / 2;
        Panel(at, VARIANT_TOP, total, VARIANT_HEIGHT);
        Add(W_ROTATE, ICON, at + 24 + name + 10, VARIANT_TOP + 4, 50, 50, "Turn");
        at += 24 + name + 16 + 58;
        for (int i = 0; i < chips; ++i)
            Add(W_VARIANT + first_chip + i, VARIANT, at + i * chip, VARIANT_TOP + 4, chip - 4, 50,
                part->labels[first_chip + i])->on = ui.variant[ui.part] == first_chip + i;
    }

    Add(W_PLAY, STRONG, EDGE, H - EDGE - 92, 194, 92, "Play");
    float bar = KDC_COURSE_HOLES * 62.f + 20;
    float bar_x = middle - bar / 2;
    if (!ui.drawer && bar_x < EDGE + 194 + 14) bar_x = EDGE + 194 + 14;
    Panel(bar_x, BAR_TOP, bar, 104);
    Add(W_COURSE, BUTTON, bar_x + 10, BAR_TOP + 6, bar - 20, 34,
        KdcEditorCourseName(KdcEditorCourseCurrent()));
    for (int i = 0; i < KDC_COURSE_HOLES; ++i)
        Add(W_HOLE + i, CHIP, bar_x + 13 + i * 62.f, BAR_TOP + 44, 56, 52, digits[i])->on =
            i == KdcEditorCourseHole();
}

static const Widget *FindWidget(int id)
{
    for (int i = 0; i < widget_count; ++i) if (widgets[i].id == id) return &widgets[i];
    return NULL;
}

static bool Clipped(const Widget *w, float x, float y)
{
    float along = w->kind == ROW ? y : x;
    return along < w->clip0 || along >= w->clip1;
}

static const Widget *WidgetAt(float x, float y)
{
    float slack = ui.touch ? 5 : 0;
    bool drawer = ui.drawer && x < EDGE + DRAWER_WIDTH;
    for (int i = 0; i < (drawer ? drawer_widgets : widget_count); ++i) {
        const Widget *w = &widgets[i];
        if (x >= w->x - slack && x < w->x + w->w + slack && y >= w->y - slack &&
            y < w->y + w->h + slack && !Clipped(w, x, y)) return w;
    }
    return NULL;
}

static bool OverPanel(float x, float y)
{
    for (int i = 0; i < panel_count; ++i)
        if (x >= panels[i].x && x < panels[i].x + panels[i].w &&
            y >= panels[i].y && y < panels[i].y + panels[i].h) return true;
    return false;
}

/* The part of the board not covered by controls, in surface pixels. */
static void ClearArea(double *left, double *top, double *right, double *bottom)
{
    *left = (ui.drawer ? EDGE + DRAWER_WIDTH + 20 : EDGE + BUTTON_SIZE + 20) / ui.aspect;
    *right = (Width() - EDGE - BUTTON_SIZE - 20) / ui.aspect;
    *top = VARIANT_TOP + VARIANT_HEIGHT + 10;
    *bottom = BAR_TOP - 24;
}

static void FitBoard(void)
{
    double left, top, right, bottom;
    if (ui.width < 1) {
        run.fit = true;
        return;
    }
    ClearArea(&left, &top, &right, &bottom);
    KdcEditorViewResize(ui.width, H);
    KdcEditorViewFit(left, top, right, bottom);
    KdcEditorOrbitReset();
    run.fit = false;
}

/* A new picture; whatever was said about the last one is over. */
static void FitView(void)
{
    ui.notice[0] = 0;
    FitBoard();
}

/* ---- Actions -------------------------------------------------------- */

void KdcEditorUiSetHost(const KdcEditorHost *services)
{
    host = services ? *services : (KdcEditorHost){0};
}

void KdcEditorUiNotice(const char *text)
{
    snprintf(ui.notice, sizeof(ui.notice), "%.159s", text);
    run.notice_frames = 210;
}

static void StopTyping(bool keep)
{
    if (!ui.typing) return;
    ui.typing = false;
    if (keep) KdcEditorCourseRename(ui.name);
    if (host.text_input) host.text_input(false);
}

static void StartTyping(void)
{
    snprintf(ui.name, sizeof(ui.name), "%s", KdcEditorCourseName(KdcEditorCourseCurrent()));
    ui.caret = (int)strlen(ui.name);
    ui.typing = ui.replacing = true;
    if (host.text_input) host.text_input(true);
}

static void SelectPart(int part)
{
    ui.part = part;
    ui.tab = KdcEditorPartGet(part)->tab;
    ui.tab_part[ui.tab] = part;
    if (ui.tool != TOOL_PAINT) ui.tool = TOOL_PAINT;
    KdcEditorPartUse(part, ui.variant[part]);
}

static void SelectVariant(int variant)
{
    int count = KdcEditorPartGet(ui.part)->count;
    ui.variant[ui.part] = (variant + count) % count;
    KdcEditorPartUse(ui.part, ui.variant[ui.part]);
}

/* Brings the selected tile into view. */
static void ShowPart(void)
{
    float at = (ui.part - TabStart(ui.tab)) * (float)TILE_STEP, room = StripBox().w - 20;
    if (at < run.strip_target + TILE_SIZE / 2) run.strip_target = at - TILE_SIZE / 2;
    if (at + TILE_SIZE * 1.5f > run.strip_target + room)
        run.strip_target = at + TILE_SIZE * 1.5f - room;
    run.strip_target = Bound(run.strip_target, 0, StripLimit());
}

static void SelectTab(int tab)
{
    ui.tab = tab;
    SelectPart(ui.tab_part[tab] ? ui.tab_part[tab] : TabStart(tab));
    run.strip_target = 0;
    ShowPart();
    ui.strip = run.strip_target;
}

static void StepPart(int direction)
{
    int count = KdcEditorPartCount(), tab = ui.tab;
    SelectPart((ui.part + direction + count) % count);
    if (tab != ui.tab) {
        run.strip_target = 0;
        ShowPart();
        ui.strip = run.strip_target;
    } else {
        ShowPart();
    }
}

static void Leave(KdcEditorUiAction action)
{
    KdcEditorStrokeEnd();
    StopTyping(true);
    if (!KdcEditorCourseSave()) {
        KdcEditorUiNotice("Your course couldn't be saved. Check the free space");
        return;
    }
    run.action = action;
}

static void Play(void)
{
    const char *problem = KdcEditorCourseHoleProblem(KdcEditorCourseHole());
    if (problem) {
        KdcEditorUiNotice(problem);
        return;
    }
    Leave(KDC_EDITOR_UI_PLAY);
}

static int SourceCourses(void) { return ui.source[0] < 2 ? 8 : 4; }

static void UseOriginalHole(void)
{
    unsigned course = (unsigned)ui.source[1] + (ui.source[0] >= 2 ? 16u : 0u) +
        (ui.source[0] & 1 ? 8u : 0u);
    KdcEditorStrokeBegin();
    const char *error = KdcEditorImportRomHole(run.rom, run.rom_size,
                                               course * 8 + (unsigned)ui.source[2]);
    if (error) {
        KdcEditorStrokeCancel();
        KdcEditorUiNotice(error);
        return;
    }
    KdcEditorStrokeEnd();
    FitView();
    KdcEditorUiNotice("Copied. Undo brings your hole back");
}

static void SetTool(Tool tool)
{
    ui.tool = ui.tool == tool ? TOOL_PAINT : tool;
}

static void ZoomView(double factor, double x, double y)
{
    if (ui.orbit) KdcEditorOrbitZoom(log2(factor) * 4);
    else KdcEditorViewZoom(factor, x, y);
}

static void GoToHole(int hole)
{
    KdcEditorCourseGo(hole);
    KdcEditorPartUse(ui.part, ui.variant[ui.part]);
    FitView();
}

static void OpenDrawer(Drawer drawer)
{
    StopTyping(true);
    ui.drawer = drawer;
    ui.confirm_delete = false;
    if (drawer == DRAWER_COURSE)
        ui.list = Bound(KdcEditorCourseCurrent() * (float)LIST_STEP - LIST_STEP, 0, ListLimit());
    if (!drawer) ui.focused = false;
}

static void Activate(int id)
{
    char message[160];
    const Widget *w = FindWidget(id);
    if (!w || w->disabled) return;
    if (id != W_FIELD) StopTyping(true);
    if (id != W_DELETE) ui.confirm_delete = false;
    if (id >= W_PART) {
        SelectPart(id - W_PART);
        ShowPart();
        return;
    }
    if (id >= W_LIBRARY) {
        if (id - W_LIBRARY != KdcEditorCourseCurrent()) {
            if (KdcEditorCourseOpen(id - W_LIBRARY)) FitView();
            else KdcEditorUiNotice("That course couldn't be opened");
        }
        return;
    }
    if (id >= W_VARIANT) {
        SelectVariant(id - W_VARIANT);
        if (ui.tool == TOOL_ERASE) ui.tool = TOOL_PAINT;
        return;
    }
    if (id >= W_SOURCE) {
        int row = (id - W_SOURCE) / 2, step = (id - W_SOURCE) & 1 ? 1 : -1;
        int limit = row == 0 ? 4 : row == 1 ? SourceCourses() : 8;
        ui.source[row] = (ui.source[row] + step + limit) % limit;
        if (ui.source[1] >= SourceCourses()) ui.source[1] = 0;
        return;
    }
    if (id >= W_SWAP) {
        KdcEditorCourseSwap(id - W_SWAP);
        snprintf(message, sizeof(message), "Now hole %d", id - W_SWAP + 1);
        KdcEditorUiNotice(message);
        return;
    }
    if (id >= W_COPY) {
        if (KdcEditorCourseHoleState(id - W_COPY) != KDC_HOLE_EMPTY) {
            snprintf(message, sizeof(message), "Hole %d is in use. Clear it first", id - W_COPY + 1);
        } else {
            KdcEditorCourseDuplicate(id - W_COPY);
            snprintf(message, sizeof(message), "Copied to hole %d", id - W_COPY + 1);
        }
        KdcEditorUiNotice(message);
        return;
    }
    if (id >= W_DRAWER_TAB) {
        OpenDrawer((Drawer)(id - W_DRAWER_TAB + 1));
        return;
    }
    if (id >= W_TAB) {
        SelectTab(id - W_TAB);
        return;
    }
    if (id >= W_HOLE) {
        GoToHole(id - W_HOLE);
        return;
    }
    switch (id) {
    case W_MENU: OpenDrawer(ui.drawer ? DRAWER_NONE : DRAWER_COURSE); break;
    case W_CLOSE: OpenDrawer(DRAWER_NONE); break;
    case W_COURSE: OpenDrawer(DRAWER_COURSE); break;
    case W_UNDO: KdcEditorUndo(); break;
    case W_REDO: KdcEditorRedo(); break;
    case W_PAINT: ui.tool = TOOL_PAINT; break;
    case W_ERASE: SetTool(TOOL_ERASE); break;
    case W_HAND: SetTool(TOOL_HAND); break;
    case W_ZOOM_IN: ZoomView(1.25, ui.width * 0.5, H * 0.5); break;
    case W_ZOOM_OUT: ZoomView(0.8, ui.width * 0.5, H * 0.5); break;
    case W_FIT: FitView(); break;
    case W_ORBIT:
        ui.orbit = !ui.orbit;
        KdcEditorOrbitReset();
        break;
    case W_ROTATE: SelectVariant(ui.variant[ui.part] + 1); break;
    case W_PLAY: Play(); break;
    case W_EXIT:
    case W_SAVE_EXIT: Leave(KDC_EDITOR_UI_EXIT); break;
    case W_FIELD: StartTyping(); break;
    case W_NEW:
        if (KdcEditorCourseNew()) {
            ui.list = ListLimit();
            FitView();
            StartTyping();
        } else {
            KdcEditorUiNotice("There's no room for another course");
        }
        break;
    case W_DELETE:
        if (!ui.confirm_delete) {
            ui.confirm_delete = true;
            run.confirm_frames = 180;
            break;
        }
        ui.confirm_delete = false;
        if (KdcEditorCourseDelete(KdcEditorCourseCurrent())) {
            ui.list = Bound(ui.list, 0, ListLimit());
            FitView();
            KdcEditorUiNotice("Course deleted");
        } else {
            KdcEditorUiNotice("That course couldn't be deleted");
        }
        break;
    case W_CLEAR:
        KdcEditorCourseClear();
        FitView();
        KdcEditorUiNotice("Cleared. Undo brings it back");
        break;
    case W_SOURCE_USE: UseOriginalHole(); break;
    case W_ADD:
        (void)KdcEditorCourseAddToGame(run.rom, run.rom_size, message, sizeof(message));
        KdcEditorUiNotice(message);
        break;
    case W_EXPORT:
        ui.exported = KdcEditorCourseExport(run.rom, run.rom_size, run.exported_path,
                                            sizeof(run.exported_path), message, sizeof(message));
        KdcEditorUiNotice(message);
        break;
    case W_HAND_OVER:
        if (host.hand_over && !host.hand_over(run.exported_path)) KdcEditorUiNotice(run.exported_path);
        break;
    case W_COPY_CODE: {
        static uint8_t bytes[KDC_EDITOR_HOLE_BYTES];
        static char code[KDC_SHARE_CODE_CHARS];
        KdcEditorStrokeEnd();
        const char *problem = KdcEditorCourseHoleProblem(KdcEditorCourseHole());
        if (problem) { KdcEditorUiNotice(problem); break; }
        const size_t letters = KdcShareEncode(bytes, KdcEditorEncodeHole(&kdc_editor, bytes), code, sizeof(code));
        if (letters && host.copy_text(code)) {
            snprintf(message, sizeof(message), "Copied! %u letters, ready to paste in a message", (unsigned)letters);
            KdcEditorUiNotice(message);
        } else KdcEditorUiNotice("The code couldn't be copied");
        break;
    }
    case W_PASTE_CODE: {
        static uint8_t bytes[KDC_SHARE_HOLE_BYTES];
        static char text[KDC_SHARE_CODE_CHARS + 4096];
        size_t size;
        const KdcShareResult result = KdcShareDecode(text, host.paste_text(text, sizeof(text)), bytes, &size);
        if (result != KDC_SHARE_OK) { KdcEditorUiNotice(KdcShareProblem(result)); break; }
        KdcEditorStrokeEnd();
        if (KdcEditorCourseAddHole(bytes, size, message, sizeof(message))) {
            snprintf(message, sizeof(message), "Pasted as hole %d", KdcEditorCourseHole() + 1);
            FitView();
        }
        KdcEditorUiNotice(message);
        break;
    }
    case W_OPEN:
        if (!host.open_file()) KdcEditorUiNotice("Drop the file on this window instead");
        break;
    default: break;
    }
}

void KdcEditorUiFile(const uint8_t *bytes, size_t size, const char *name)
{
    char message[160];
    StopTyping(true);
    KdcEditorStrokeEnd();
    run.capture = CAPTURE_NONE;
    if (KdcEditorCourseImport(bytes, size, name, message, sizeof(message))) FitView();
    KdcEditorPartUse(ui.part, ui.variant[ui.part]);
    KdcEditorUiNotice(message);
}

void KdcEditorUiOpen(void)
{
    KdcEditorCourseStart();
    if (!run.opened) {
        run.opened = true;
        SelectPart(0);
        ui.aspect = 7.0f / 6.0f;
    }
    KdcEditorPartUse(ui.part, ui.variant[ui.part]);
    ui.drawer = DRAWER_NONE;
    ui.typing = ui.confirm_delete = ui.focused = ui.cell_shown = false;
    ui.hover = ui.pressed = 0;
    ui.notice[0] = 0;
    run.capture = CAPTURE_IGNORE;
    run.pad_block = ~0u;
    run.fit = true;
    run.idle_revision = kdc_editor.revision;
}

/* ---- Painting ------------------------------------------------------- */

static bool CellAt(float x, float y, int *cell_x, int *cell_y)
{
    float px = x / ui.aspect;
    if (ui.orbit)
        return KdcEditorOrbitCellAt(px / KDC_EDITOR_UI_SCALE, y / KDC_EDITOR_UI_SCALE,
                                    ui.width / KDC_EDITOR_UI_SCALE, H / KDC_EDITOR_UI_SCALE,
                                    run.rom, run.rom_size, cell_x, cell_y);
    return KdcEditorViewCellAt(px, y, cell_x, cell_y);
}

static void ApplyCell(int x, int y)
{
    if (x < 0 || y < 0 || x >= KDC_EDITOR_SIZE || y >= KDC_EDITOR_SIZE) return;
    if (run.painted[y] >> x & 1) return;
    run.painted[y] |= 1ull << x;
    kdc_editor.x = x;
    kdc_editor.y = y;
    if (ui.erasing) KdcEditorErase(run.erase_land);
    else KdcEditorPaint();
}

/* Every cell between two, so a quick drag leaves no holes. */
static void ApplyLine(int x0, int y0, int x1, int y1)
{
    int dx = abs(x1 - x0), dy = abs(y1 - y0), steps = dx > dy ? dx : dy;
    for (int i = 1; i <= steps; ++i)
        ApplyCell(x0 + (int)lround((double)(x1 - x0) * i / steps),
                  y0 + (int)lround((double)(y1 - y0) * i / steps));
    if (!steps) ApplyCell(x1, y1);
}

static void BeginStroke(int x, int y, bool erase)
{
    KdcEditorCell cell = kdc_editor.cells[y][x];
    memset(run.painted, 0, sizeof(run.painted));
    ui.erasing = erase;
    /* A stroke that starts on an object clears objects and leaves the land. */
    run.erase_land = !cell.object && !cell.edges;
    if (!erase) {
        const char *problem = KdcEditorPaintProblem(cell);
        if (problem) KdcEditorUiNotice(problem);
    }
    KdcEditorStrokeBegin();
    ApplyCell(x, y);
    run.stroke_cell_x = x;
    run.stroke_cell_y = y;
}

static void EndStroke(void)
{
    KdcEditorStrokeEnd();
    ui.erasing = false;
}

static void PickPart(int x, int y)
{
    int part, variant;
    if (!KdcEditorPartOf(kdc_editor.cells[y][x], &part, &variant)) return;
    ui.variant[part] = variant;
    SelectPart(part);
    ShowPart();
}

static void AdjustHeight(int direction)
{
    KdcEditorStrokeBegin();
    KdcEditorAdjustHeight(direction);
    KdcEditorStrokeEnd();
}

/* ---- Pointer -------------------------------------------------------- */

static bool InStrip(float x, float y)
{
    Box strip = StripBox();
    return x >= strip.x && x < strip.x + strip.w && y >= strip.y && y < strip.y + strip.h;
}

static bool InList(float x, float y)
{
    return ui.drawer == DRAWER_COURSE && x < EDGE + DRAWER_WIDTH && y >= LIST_TOP && y < LIST_BOTTOM;
}

static void PressBoard(unsigned button)
{
    int x, y;
    bool hit = CellAt(run.x, run.y, &x, &y);
    run.stroke_x = run.x;
    run.stroke_y = run.y;
    if (button == KDC_EDITOR_MOUSE_MIDDLE ||
        (button == KDC_EDITOR_MOUSE_PRIMARY && ui.tool == TOOL_HAND)) {
        run.capture = CAPTURE_PAN;
        return;
    }
    if (button == KDC_EDITOR_MOUSE_SECONDARY && ui.orbit) {
        run.capture = CAPTURE_ORBIT;
        return;
    }
    if (!hit) {
        /* Beyond the canvas there is nothing to paint; move the view. */
        run.capture = CAPTURE_PAN;
        return;
    }
    BeginStroke(x, y, button == KDC_EDITOR_MOUSE_SECONDARY || ui.tool == TOOL_ERASE);
    run.capture = CAPTURE_STROKE;
}

static void Press(unsigned button)
{
    const Widget *w = WidgetAt(run.x, run.y);
    run.press_x = run.last_x = run.x;
    run.press_y = run.last_y = run.y;
    run.dragged = false;
    ui.focused = false;
    if (ui.typing && (!w || w->id != W_FIELD)) StopTyping(true);
    if (w || OverPanel(run.x, run.y)) {
        run.capture = button != KDC_EDITOR_MOUSE_PRIMARY ? CAPTURE_IGNORE :
            w ? CAPTURE_WIDGET : CAPTURE_PANEL;
        run.press_scroll = InList(run.x, run.y) ? ui.list : ui.strip;
        ui.pressed = run.capture == CAPTURE_WIDGET ? w->id : 0;
        return;
    }
    PressBoard(button);
}

static void Drag(void)
{
    float dx = run.x - run.last_x, dy = run.y - run.last_y;
    float total_x = run.x - run.press_x, total_y = run.y - run.press_y;
    if (total_x * total_x + total_y * total_y > (ui.touch ? 196 : 64)) run.dragged = true;
    switch (run.capture) {
    case CAPTURE_WIDGET:
    case CAPTURE_PANEL:
        if (!run.dragged) break;
        if (InStrip(run.press_x, run.press_y)) {
            /* Pulling a part down off the shelf carries it to the board. */
            if (ui.pressed >= W_PART && !WidgetAt(run.x, run.y) && !OverPanel(run.x, run.y) &&
                run.y > SHELF_BOTTOM) {
                Activate(ui.pressed);
                ui.pressed = 0;
                run.capture = CAPTURE_CARRY;
                break;
            }
            ui.strip = run.strip_target = Bound(run.press_scroll - total_x, 0, StripLimit());
        } else if (InList(run.press_x, run.press_y)) {
            ui.list = Bound(run.press_scroll - total_y, 0, ListLimit());
        }
        break;
    case CAPTURE_PAN:
        if (ui.orbit) KdcEditorOrbitPan(dx / ui.aspect / KDC_EDITOR_UI_SCALE, dy / KDC_EDITOR_UI_SCALE);
        else KdcEditorViewPan(dx / ui.aspect, dy);
        break;
    case CAPTURE_ORBIT:
        if (run.dragged)
            KdcEditorOrbitDrag(dx / ui.aspect / KDC_EDITOR_UI_SCALE, dy / KDC_EDITOR_UI_SCALE);
        break;
    case CAPTURE_STROKE: {
        /* Raised land moves under a still pointer; only real movement paints. */
        float mx = run.x - run.stroke_x, my = run.y - run.stroke_y;
        int x, y;
        if (mx * mx + my * my < 16 || WidgetAt(run.x, run.y) || OverPanel(run.x, run.y) ||
            !CellAt(run.x, run.y, &x, &y)) break;
        run.stroke_x = run.x;
        run.stroke_y = run.y;
        ApplyLine(run.stroke_cell_x, run.stroke_cell_y, x, y);
        run.stroke_cell_x = x;
        run.stroke_cell_y = y;
        break;
    }
    default: break;
    }
    run.last_x = run.x;
    run.last_y = run.y;
}

static void Release(void)
{
    int x, y;
    Capture capture = run.capture;
    run.capture = CAPTURE_NONE;
    int pressed = ui.pressed;
    ui.pressed = 0;
    switch (capture) {
    case CAPTURE_WIDGET: {
        const Widget *w = WidgetAt(run.x, run.y);
        if (w && w->id == pressed && !(run.dragged && (w->kind == TILE || w->kind == ROW)))
            Activate(pressed);
        break;
    }
    case CAPTURE_STROKE: EndStroke(); break;
    case CAPTURE_PAN:
        if (!run.dragged && run.was_middle && CellAt(run.x, run.y, &x, &y)) PickPart(x, y);
        break;
    case CAPTURE_ORBIT:
        if (!run.dragged && CellAt(run.x, run.y, &x, &y)) {
            BeginStroke(x, y, true);
            EndStroke();
        }
        break;
    case CAPTURE_CARRY:
        if (!WidgetAt(run.x, run.y) && !OverPanel(run.x, run.y) && CellAt(run.x, run.y, &x, &y)) {
            BeginStroke(x, y, false);
            EndStroke();
        }
        break;
    default: break;
    }
}

static void Pointer(const KdcEditorInput *in)
{
    bool primary = in->buttons & KDC_EDITOR_MOUSE_PRIMARY;
    bool secondary = in->buttons & KDC_EDITOR_MOUSE_SECONDARY;
    bool middle = in->buttons & KDC_EDITOR_MOUSE_MIDDLE;
    bool any = primary || secondary || middle;
    if (in->present) {
        float x = in->x * KDC_EDITOR_UI_SCALE * ui.aspect, y = in->y * KDC_EDITOR_UI_SCALE;
        if (fabsf(x - run.x) > 0.5f || fabsf(y - run.y) > 0.5f || any || in->gesture) {
            ui.pad = false;
            ui.touch = in->touch;
            if (!any) ui.focused = false;
        }
        run.x = x;
        run.y = y;
    }
    if (in->gesture) {
        /* A second finger turns whatever the first began into a view move. */
        if (run.capture == CAPTURE_STROKE) {
            KdcEditorStrokeCancel();
            ui.erasing = false;
        }
        run.capture = CAPTURE_NONE;
        ui.pressed = 0;
        run.blocked = true;
        float dx = in->gesture_dx * KDC_EDITOR_UI_SCALE, dy = in->gesture_dy * KDC_EDITOR_UI_SCALE;
        if (ui.orbit) {
            KdcEditorOrbitDrag(in->gesture_dx, 0);
            KdcEditorOrbitPan(0, in->gesture_dy);
        } else {
            KdcEditorViewPan(dx, dy);
        }
        if (in->gesture_zoom > 0) ZoomView(in->gesture_zoom, in->x * KDC_EDITOR_UI_SCALE,
                                           in->y * KDC_EDITOR_UI_SCALE);
    } else if (run.blocked) {
        if (!any) run.blocked = false;
    } else if (run.capture != CAPTURE_NONE) {
        if (any) Drag();
        else Release();
    } else if (in->present) {
        if (primary && !run.was_primary) Press(KDC_EDITOR_MOUSE_PRIMARY);
        else if (secondary && !run.was_secondary) Press(KDC_EDITOR_MOUSE_SECONDARY);
        else if (middle && !run.was_middle) Press(KDC_EDITOR_MOUSE_MIDDLE);
    }
    run.was_primary = primary;
    run.was_secondary = secondary;
    run.was_middle = middle;

    const Widget *over = in->present && !ui.pad ? WidgetAt(run.x, run.y) : NULL;
    ui.hover = over && !in->touch && run.capture == CAPTURE_NONE ? over->id : 0;
    if (!ui.pad) {
        bool board = in->present && !over && !OverPanel(run.x, run.y) && !in->gesture &&
            (!in->touch || any) && ui.tool != TOOL_HAND &&
            (run.capture == CAPTURE_NONE || run.capture == CAPTURE_CARRY);
        int x, y;
        ui.cell_shown = board && CellAt(run.x, run.y, &x, &y);
        if (ui.cell_shown) {
            ui.cell_x = kdc_editor.x = x;
            ui.cell_y = kdc_editor.y = y;
        }
    }
    if (!in->present || (!in->wheel_x && !in->wheel_y)) return;
    if (InStrip(run.x, run.y)) {
        run.strip_target = Bound(run.strip_target + (in->wheel_x - in->wheel_y) * TILE_STEP * 1.5f,
                                 0, StripLimit());
    } else if (InList(run.x, run.y)) {
        ui.list = Bound(ui.list - in->wheel_y * LIST_STEP, 0, ListLimit());
    } else if (!over && !OverPanel(run.x, run.y) && in->wheel_y) {
        if (in->keys & KDC_EDITOR_KEY_SHIFT) {
            if (ui.cell_shown) AdjustHeight(in->wheel_y > 0 ? 1 : -1);
        } else {
            ZoomView(pow(1.15, in->wheel_y), run.x / ui.aspect, run.y);
        }
    }
}

/* ---- Keyboard and text ---------------------------------------------- */

/* The old name stays selected until something is done with it. */
static void Type(char c)
{
    if (ui.replacing) ui.name[ui.caret = 0] = 0;
    ui.replacing = false;
    size_t length = strlen(ui.name);
    if (length + 1 >= sizeof(ui.name) || c < ' ' || c > '~') return;
    memmove(ui.name + ui.caret + 1, ui.name + ui.caret, length - (size_t)ui.caret + 1);
    ui.name[ui.caret++] = c;
}

static void DeleteLetter(void)
{
    if (ui.replacing) ui.name[ui.caret = 0] = 0;
    ui.replacing = false;
    if (!ui.caret) return;
    --ui.caret;
    memmove(ui.name + ui.caret, ui.name + ui.caret + 1, strlen(ui.name + ui.caret));
}

static void Back(void)
{
    if (ui.typing) StopTyping(false);
    else if (ui.drawer) OpenDrawer(DRAWER_NONE);
    else if (ui.focused) ui.focused = false;
    else OpenDrawer(DRAWER_COURSE);
}

static void Keys(const KdcEditorInput *in)
{
    uint32_t pressed = in->keys & ~run.was_keys;
    run.was_keys = in->keys;
    if (ui.typing) {
        for (const char *c = in->text; *c; ++c)
            if (*c == '\b') DeleteLetter();
            else Type(*c);
        if (pressed & KDC_EDITOR_KEY_SUBMIT) StopTyping(true);
        if (pressed & KDC_EDITOR_KEY_BACK) Back();
        return;
    }
    if (pressed & KDC_EDITOR_KEY_BACK) Back();
    if (pressed & KDC_EDITOR_KEY_TOGGLE_ORBIT) Activate(W_ORBIT);
    if (pressed & KDC_EDITOR_KEY_UNDO) KdcEditorUndo();
    if (pressed & KDC_EDITOR_KEY_REDO) KdcEditorRedo();
    if (pressed & KDC_EDITOR_KEY_SAVE)
        KdcEditorUiNotice(KdcEditorCourseSave() ? "Saved" : "Your course couldn't be saved");
    if (pressed & KDC_EDITOR_KEY_PLAYTEST) Play();
    if (pressed & KDC_EDITOR_KEY_PART_PREVIOUS) StepPart(-1);
    if (pressed & KDC_EDITOR_KEY_PART_NEXT) StepPart(1);
    if (pressed & KDC_EDITOR_KEY_ROTATE_BACK) SelectVariant(ui.variant[ui.part] - 1);
    if (pressed & KDC_EDITOR_KEY_ROTATE) SelectVariant(ui.variant[ui.part] + 1);
    if (pressed & KDC_EDITOR_KEY_FIT) FitView();
    if (pressed & KDC_EDITOR_KEY_RAISE) AdjustHeight(1);
    if (pressed & KDC_EDITOR_KEY_LOWER) AdjustHeight(-1);
    if (pressed & KDC_EDITOR_KEY_ERASE) SetTool(TOOL_ERASE);
    if (pressed & KDC_EDITOR_KEY_HAND) SetTool(TOOL_HAND);
    for (int i = 0; i < KDC_PART_TABS; ++i)
        if (pressed & KDC_EDITOR_KEY_TAB_1 << i) SelectTab(i);
}

static void MoveCamera(const KdcEditorInput *in)
{
    float x = in->stick_x, y = in->stick_y;
    if (!ui.typing) {
        x += !!(in->keys & KDC_EDITOR_KEY_CAMERA_RIGHT) - !!(in->keys & KDC_EDITOR_KEY_CAMERA_LEFT);
        y += !!(in->keys & KDC_EDITOR_KEY_CAMERA_DOWN) - !!(in->keys & KDC_EDITOR_KEY_CAMERA_UP);
    }
    if (!x && !y) return;
    if (ui.orbit) {
        KdcEditorOrbitInput((int)(Bound(x, -1, 1) * 32767), (int)(Bound(y, -1, 1) * 32767),
                            false, 1.0 / 60.0);
    } else {
        KdcEditorViewPan(-x * 12, -y * 12);
        run.keep = false;
    }
}

/* ---- Controller ----------------------------------------------------- */

/* The nearest control in a direction, favouring ones straight ahead. */
static int Neighbour(int from, int dx, int dy)
{
    const Widget *a = FindWidget(from);
    if (!a) return W_NONE;
    float ax = a->x + a->w / 2, ay = a->y + a->h / 2, best = 1e9f;
    int found = from;
    for (int i = 0; i < widget_count; ++i) {
        const Widget *b = &widgets[i];
        if (b->id == from || b->disabled) continue;
        /* While the drawer is open the controller stays in it. */
        if (ui.drawer && i >= drawer_widgets) break;
        float bx = b->x + b->w / 2, by = b->y + b->h / 2;
        float along = dx ? (bx - ax) * dx : (by - ay) * dy;
        float gap = dx ? fmaxf(0, fabsf(by - ay) - (a->h + b->h) / 2)
                       : fmaxf(0, fabsf(bx - ax) - (a->w + b->w) / 2);
        float offset = dx ? fabsf(by - ay) : fabsf(bx - ax);
        if (along < 4) continue;
        float score = along + gap * 4 + offset * 0.3f;
        if (score < best) best = score, found = b->id;
    }
    return found;
}

/* Tabs, parts and directions are rows; left and right walk along them. */
static int AlongRow(int from, int dx)
{
    static const int rows[][2] = {
        {W_TAB, KDC_PART_TABS}, {W_VARIANT, KDC_PART_VARIANTS}, {W_PART, 1 << 20}
    };
    for (unsigned i = 0; i < sizeof(rows) / sizeof(*rows); ++i) {
        if (from < rows[i][0] || from >= rows[i][0] + rows[i][1]) continue;
        int next = from + dx;
        if (next >= rows[i][0] && next < rows[i][0] + rows[i][1] && FindWidget(next)) return next;
        return rows[i][0] == W_VARIANT ? from : dx < 0 ? W_MENU : W_EXIT;
    }
    return W_NONE;
}

static void Focus(int id)
{
    ui.focus = id;
    if (id >= W_PART) {
        SelectPart(id - W_PART);
        ShowPart();
    } else if (id >= W_LIBRARY) {
        float at = (id - W_LIBRARY) * (float)LIST_STEP;
        ui.list = Bound(Bound(ui.list, at + 2 * LIST_STEP - (LIST_BOTTOM - LIST_TOP), at),
                        0, ListLimit());
    } else if (id >= W_VARIANT && id < W_VARIANT + KDC_PART_VARIANTS) {
        SelectVariant(id - W_VARIANT);
    } else if (id >= W_TAB && id < W_TAB + KDC_PART_TABS) {
        SelectTab(id - W_TAB);
    }
}

static void PadTyping(uint32_t pressed)
{
    static const char letters[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-'!?&";
    enum { COUNT = sizeof(letters) - 1 };
    if (pressed & (SNES_PAD_UP | SNES_PAD_DOWN | SNES_PAD_LEFT | SNES_PAD_RIGHT)) ui.replacing = false;
    int turn = !!(pressed & SNES_PAD_UP) - !!(pressed & SNES_PAD_DOWN);
    if (turn) {
        if (!ui.caret) Type('A');
        else {
            const char *at = strchr(letters, ui.name[ui.caret - 1]);
            int index = at && *at ? (int)(at - letters) : 0;
            ui.name[ui.caret - 1] = letters[(index + turn + COUNT) % COUNT];
        }
    }
    if ((pressed & SNES_PAD_LEFT) && ui.caret > 1) --ui.caret;
    if (pressed & SNES_PAD_RIGHT) {
        if (ui.name[ui.caret]) ++ui.caret;
        else Type(ui.caret ? 'a' : 'A');
    }
    if (pressed & SNES_PAD_B) DeleteLetter();
    if (pressed & (SNES_PAD_A | SNES_PAD_START)) StopTyping(true);
}

static void PadUi(uint32_t pressed)
{
    int dx = !!(pressed & SNES_PAD_RIGHT) - !!(pressed & SNES_PAD_LEFT);
    int dy = dx ? 0 : !!(pressed & SNES_PAD_DOWN) - !!(pressed & SNES_PAD_UP);
    if (dx || dy) {
        int next = dx ? AlongRow(ui.focus, dx) : W_NONE;
        if (!next) next = Neighbour(ui.focus, dx, dy);
        /* The drawer's top and bottom rows meet. */
        if (ui.drawer && dy && next == ui.focus)
            next = dy < 0 ? W_SAVE_EXIT : W_DRAWER_TAB + (int)ui.drawer - 1;
        /* Up and down go between a tab, its part and that part's choices. */
        if (dy > 0 && ui.focus >= W_TAB && ui.focus < W_TAB + KDC_PART_TABS) next = W_PART + ui.part;
        if (dy > 0 && ui.focus >= W_PART && KdcEditorPartGet(ui.part)->count > 1)
            next = W_VARIANT + ui.variant[ui.part];
        if (dy < 0 && ui.focus >= W_PART) next = W_TAB + ui.tab;
        if (dy < 0 && ui.focus >= W_VARIANT && ui.focus < W_LIBRARY) next = W_PART + ui.part;
        /* Down from the shelf's lowest row returns to the board. */
        const Widget *w = FindWidget(next);
        if (dy > 0 && !ui.drawer && (ui.focus >= W_PART ||
            (ui.focus >= W_VARIANT && ui.focus < W_LIBRARY) || ui.focus == W_ROTATE) &&
            (!w || w->y > VARIANT_TOP + 10)) {
            ui.focused = false;
            return;
        }
        if (next) Focus(next);
        Layout();
    }
    int direction = !!(pressed & SNES_PAD_R) - !!(pressed & SNES_PAD_L);
    if (direction) {
        if (ui.drawer) {
            int next = ((int)ui.drawer - 1 + direction + 3) % 3;
            OpenDrawer((Drawer)(next + 1));
            ui.focus = W_DRAWER_TAB + next;
        } else {
            SelectTab((ui.tab + direction + KDC_PART_TABS) % KDC_PART_TABS);
            if (ui.focus >= W_PART) ui.focus = W_PART + ui.part;
        }
    }
    if (pressed & SNES_PAD_X) {
        SelectVariant(ui.variant[ui.part] + 1);
        if (ui.focus >= W_VARIANT && ui.focus < W_LIBRARY) ui.focus = W_VARIANT + ui.variant[ui.part];
        Layout();
    }
    if (pressed & SNES_PAD_A) {
        bool shelf = ui.focus >= W_PART || (ui.focus >= W_VARIANT && ui.focus < W_LIBRARY);
        Activate(ui.focus);
        if (shelf) ui.focused = false;
        Layout();
        if (!FindWidget(ui.focus)) ui.focus = ui.drawer ? W_DRAWER_TAB + (int)ui.drawer - 1 : W_PART + ui.part;
    }
    if (pressed & (SNES_PAD_B | SNES_PAD_Y)) {
        ui.focused = false;
        if (ui.drawer) OpenDrawer(DRAWER_NONE);
    }
}

static void Pad(uint32_t held, uint32_t pressed)
{
    const uint32_t arrows = SNES_PAD_UP | SNES_PAD_DOWN | SNES_PAD_LEFT | SNES_PAD_RIGHT;
    /* Buttons still down from whatever opened the editor do nothing here. */
    run.pad_block &= held;
    held &= ~run.pad_block;
    pressed &= held;
    if (!(held & arrows) || (pressed & arrows)) run.repeat = 0;
    else if (++run.repeat >= 16 && (run.repeat - 16) % 4 == 0) pressed |= held & arrows;
    if (pressed && !ui.pad) {
        ui.pad = true;
        ui.hover = 0;
        run.keep = true;
        /* Start at Kirby, or on the hole, not where a mouse last crossed the
         * empty canvas. */
        if (!kdc_editor.cells[kdc_editor.y][kdc_editor.x].terrain) {
            int left, top, columns, rows;
            KdcEditorCropOrigin(&left, &top);
            KdcEditorDimensions(&columns, &rows);
            kdc_editor.x = left + columns / 2;
            kdc_editor.y = top + rows / 2;
            for (int row = top; row < top + rows; ++row)
                for (int column = left; column < left + columns; ++column)
                    if (kdc_editor.cells[row][column].object == 0x0c)
                        kdc_editor.x = column, kdc_editor.y = row;
        }
    }
    if (!ui.pad) return;
    if (ui.typing) {
        if (pressed) PadTyping(pressed);
        return;
    }
    if (run.capture != CAPTURE_NONE && run.capture != CAPTURE_STROKE) run.capture = CAPTURE_NONE;
    if (pressed & SNES_PAD_START) {
        Play();
        return;
    }
    if (pressed & SNES_PAD_SELECT) {
        EndStroke();
        run.capture = CAPTURE_NONE;
        OpenDrawer(ui.drawer ? DRAWER_NONE : DRAWER_COURSE);
        ui.focused = ui.drawer != DRAWER_NONE;
        ui.focus = W_DRAWER_TAB;
        return;
    }
    if (ui.focused) {
        ui.cell_shown = false;
        if (pressed) PadUi(pressed);
        return;
    }
    if (pressed & SNES_PAD_Y) {
        EndStroke();
        run.capture = CAPTURE_NONE;
        ui.focused = true;
        ui.focus = W_PART + ui.part;
        ShowPart();
        return;
    }
    int x = kdc_editor.x, y = kdc_editor.y;
    /* +X runs down-right across the course, +Y runs up-right. */
    if ((pressed & SNES_PAD_DOWN) && y) --y;
    if ((pressed & SNES_PAD_UP) && y + 1 < KDC_EDITOR_SIZE) ++y;
    if ((pressed & SNES_PAD_LEFT) && x) --x;
    if ((pressed & SNES_PAD_RIGHT) && x + 1 < KDC_EDITOR_SIZE) ++x;
    if (pressed & arrows) run.keep = true;
    kdc_editor.x = ui.cell_x = x;
    kdc_editor.y = ui.cell_y = y;
    ui.cell_shown = true;
    int direction = !!(pressed & SNES_PAD_R) - !!(pressed & SNES_PAD_L);
    if (direction) StepPart(direction);
    if (pressed & SNES_PAD_X) SelectVariant(ui.variant[ui.part] + 1);
    if (pressed & (SNES_PAD_A | SNES_PAD_B)) {
        EndStroke();
        BeginStroke(x, y, (pressed & SNES_PAD_B) || ui.tool == TOOL_ERASE);
        run.capture = CAPTURE_STROKE;
    } else if (run.capture == CAPTURE_STROKE) {
        if (!(held & (SNES_PAD_A | SNES_PAD_B))) {
            EndStroke();
            run.capture = CAPTURE_NONE;
        } else if (x != run.stroke_cell_x || y != run.stroke_cell_y) {
            ApplyLine(run.stroke_cell_x, run.stroke_cell_y, x, y);
            run.stroke_cell_x = x;
            run.stroke_cell_y = y;
        }
    }
}

/* ---- Frame ---------------------------------------------------------- */

static void AutoSave(void)
{
    if (run.idle_revision != kdc_editor.revision || run.capture != CAPTURE_NONE || ui.typing) {
        run.idle_revision = kdc_editor.revision;
        run.idle = 0;
        return;
    }
    if (++run.idle < 30 || !KdcEditorCourseDirty()) return;
    run.idle = 0;
    bool ok = KdcEditorCourseSave();
    if (!ok && !run.save_failed) KdcEditorUiNotice("Your course couldn't be saved. Check the free space");
    run.save_failed = !ok;
}

KdcEditorUiAction KdcEditorUiFrame(const KdcEditorInput *in, uint32_t held, uint32_t pressed,
                                   const uint8_t *rom, size_t rom_size)
{
    int width = (in->frame_width > 0 ? in->frame_width : 256) * KDC_EDITOR_UI_SCALE;
    float aspect = in->pixel_aspect > 0 ? in->pixel_aspect : 7.0f / 6.0f;
    if (width != ui.width || aspect != ui.aspect) {
        ui.width = width;
        ui.aspect = aspect;
        KdcEditorViewResize(width, H);
        run.fit = true;
    }
    run.rom = rom;
    run.rom_size = rom_size;
    run.action = KDC_EDITOR_UI_STAY;
    if (run.fit) FitBoard();
    Layout();
    /* A held controller button keeps its stroke; the pointer waits. */
    if (!(ui.pad && run.capture == CAPTURE_STROKE)) Pointer(in);
    Layout();
    /* Letters typed on a keyboard are also controller buttons. */
    if (ui.typing && in->keyboard) run.pad_block = ~0u;
    Keys(in);
    Pad(held, pressed);
    MoveCamera(in);
    if (ui.pad && !ui.focused && run.keep && !ui.orbit) {
        double left, top, right, bottom, room = 40 * KdcEditorViewScale();
        ClearArea(&left, &top, &right, &bottom);
        KdcEditorViewKeep(kdc_editor.x, kdc_editor.y, left + room, top + room / 2,
                          right - room, bottom - room / 2);
    }
    run.strip_target = Bound(run.strip_target, 0, StripLimit());
    float slide = run.strip_target - ui.strip;
    ui.strip = fabsf(slide) < 1 ? run.strip_target : ui.strip + slide * 0.3f;
    if (run.notice_frames && !--run.notice_frames) ui.notice[0] = 0;
    if (run.confirm_frames && !--run.confirm_frames) ui.confirm_delete = false;
    AutoSave();
    if (run.fit) FitBoard();
    Layout();
    return run.action;
}

/* ---- Drawing -------------------------------------------------------- */

/* Things the original artwork does not show: which way a Gordo looks and
 * travels, how a tile spins and which warps belong together. x, y is the
 * middle of the cell's top; one source pixel is `s` units high. */
static void DrawMarker(KdcCanvas *c, unsigned object, float x, float y, float s, float aspect)
{
    static const float way[4][2] = {{-16, 8}, {16, 8}, {16, -8}, {-16, -8}};
    float sx = s * aspect;
    int facing = -1, number = 0;
    uint32_t red = 0xffe8413c, dark = 0xe02c2350;
    unsigned path = KdcEditorGordoEdges(object);
    for (int i = 0; i < 4; ++i)
        if (path >> i & 1) {
            KdcCanvasLine(c, x, y, x + way[i][0] * sx, y + way[i][1] * s, 5 * s, 0xc0ffffff);
            KdcCanvasLine(c, x, y, x + way[i][0] * sx, y + way[i][1] * s, 2.6f * s, red);
        }
    if (object >= 0x80 && object <= 0x8f) facing = object >> 2 & 3;
    if (object >= 0x90 && object <= 0x97) facing = object & 3;
    if (object >= 0xb0 && object <= 0xb7) facing = object & 3, number = object < 0xb4 ? 1 : 2;
    if (object == 0xb8 || object == 0xb9) number = object - 0xb7;
    if (object == 0xad || object == 0xae) number = object - 0xac;
    if (object >= 0x70 && object <= 0x7b) {
        /* An ellipse with an arrow head, drawn as short lines. */
        bool counter = object & 1, slow = object >= 0x78 ? object >= 0x7a : object >> 1 & 1;
        uint32_t color = object < 0x74 ? 0xffee7f22 : object < 0x78 ? 0xffc93a8c : 0xff8b5cd6;
        float px = 0, py = 0;
        for (int i = 0; i <= 14; ++i) {
            float angle = (counter ? -1 : 1) * (0.4f + i * (slow ? 0.2f : 0.36f));
            float qx = x + cosf(angle) * 17 * sx, qy = y + sinf(angle) * 8.5f * s;
            if (i) KdcCanvasLine(c, px, py, qx, qy, 3.6f * s, color);
            if (i == 14) {
                float tx = -sinf(angle) * (counter ? -1 : 1), ty = cosf(angle) * 0.5f * (counter ? -1 : 1);
                KdcCanvasTriangle(c, qx + tx * 9 * sx, qy + ty * 9 * s,
                                  qx + ty * 9 * sx, qy - tx * 4.5f * s,
                                  qx - ty * 9 * sx, qy + tx * 4.5f * s, color);
            }
            px = qx;
            py = qy;
        }
    }
    if (facing >= 0) {
        float ex = x + way[facing][0] * 1.0f * sx, ey = y + way[facing][1] * 1.0f * s;
        float dx = way[facing][0] / 16, dy = way[facing][1] / 16;
        KdcCanvasTriangle(c, ex + dx * 9 * sx, ey + dy * 9 * s, ex - dy * 11 * sx - dx * 2 * sx,
                          ey + dx * 5 * s, ex + dy * 11 * sx - dx * 2 * sx, ey - dx * 5 * s, dark);
        KdcCanvasTriangle(c, ex + dx * 7 * sx, ey + dy * 7 * s, ex - dy * 7 * sx, ey + dx * 3 * s,
                          ex + dy * 7 * sx, ey - dx * 3 * s, 0xffffd84a);
    }
    if (number) {
        char digit[2] = {(char)('0' + number), 0};
        float nx = x + 17 * sx, ny = y - 9 * s, r = 6.5f * s;
        KdcCanvasRect(c, nx - r, ny - r, 2 * r, 2 * r, r, dark, dark);
        KdcCanvasTextCentered(c, nx, ny - r * 0.95f, r * 1.6f, digit, kWhite);
    }
}

/* A part's picture fitted into a box. */
static void DrawPart(KdcCanvas *c, int part, int variant, float x, float y, float w, float h, float alpha)
{
    KdcEditorCell cell = KdcEditorPartSample(part, variant);
    const KdcImage *image = KdcEditorCellImage(cell);
    if (!image) return;
    float across = image->width * c->aspect, fit = fminf(w / across, h / image->height);
    float left = x + (w - across * fit) / 2, top = y + (h - image->height * fit) / 2;
    KdcCanvasImage(c, image, left / c->aspect + image->anchor_x * fit, top + image->anchor_y * fit,
                   fit, fit, alpha);
    DrawMarker(c, cell.object, left + image->anchor_x * fit * c->aspect,
               top + image->anchor_y * fit, fit * 4, c->aspect);
}

static void Arrow(KdcCanvas *c, float x, float y, float r, bool left, uint32_t ink)
{
    float s = left ? -1 : 1;
    KdcCanvasArc(c, x, y + r * 0.25f, r * 0.62f, left ? 3.7f : 2.2f, left ? 7.1f : 5.8f, r * 0.24f, ink);
    KdcCanvasTriangle(c, x + s * r * 1.0f, y - r * 0.02f, x + s * r * 0.16f, y - r * 0.14f,
                      x + s * r * 0.72f, y - r * 0.82f, ink);
}

static void Icon(KdcCanvas *c, const Widget *w, uint32_t ink)
{
    float x = w->x + w->w / 2, y = w->y + w->h / 2, r = fminf(w->w, w->h) * 0.32f, t = r * 0.27f;
    switch (w->id) {
    case W_MENU:
        for (int i = -1; i <= 1; ++i) KdcCanvasLine(c, x - r * 0.85f, y + i * r * 0.62f, x + r * 0.85f, y + i * r * 0.62f, t, ink);
        break;
    case W_CLOSE:
        KdcCanvasLine(c, x - r * .6f, y - r * .6f, x + r * .6f, y + r * .6f, t, ink);
        KdcCanvasLine(c, x - r * .6f, y + r * .6f, x + r * .6f, y - r * .6f, t, ink);
        break;
    case W_EXIT:
        /* A door with a way out. */
        KdcCanvasLine(c, x + r * .1f, y - r * .9f, x - r * .8f, y - r * .9f, t, ink);
        KdcCanvasLine(c, x - r * .8f, y - r * .9f, x - r * .8f, y + r * .9f, t, ink);
        KdcCanvasLine(c, x - r * .8f, y + r * .9f, x + r * .1f, y + r * .9f, t, ink);
        KdcCanvasLine(c, x - r * .2f, y, x + r * .6f, y, t, ink);
        KdcCanvasTriangle(c, x + r * 1.05f, y, x + r * .45f, y - r * .5f, x + r * .45f, y + r * .5f, ink);
        break;
    case W_UNDO: Arrow(c, x, y, r, true, ink); break;
    case W_REDO: Arrow(c, x, y, r, false, ink); break;
    case W_PAINT:
        /* A pencil. */
        KdcCanvasLine(c, x - r * .35f, y + r * .35f, x + r * .62f, y - r * .62f, r * .5f, ink);
        KdcCanvasTriangle(c, x - r * .95f, y + r * .95f, x - r * .68f, y + r * .1f, x - r * .1f, y + r * .68f, ink);
        break;
    case W_ERASE:
        KdcCanvasLine(c, x - r * .3f, y + r * .2f, x + r * .45f, y - r * .5f, r * .95f, ink);
        KdcCanvasLine(c, x - r * .42f, y + r * .32f, x - r * .2f, y + r * .1f, r * .5f, w->on ? kPink : kWhite);
        KdcCanvasLine(c, x - r * .8f, y + r * 1.0f, x + r * .9f, y + r * 1.0f, t * .8f, ink);
        break;
    case W_HAND:
        for (int i = 0; i < 4; ++i) {
            float dx = i == 0 ? 1.f : i == 1 ? -1.f : 0.f, dy = i == 2 ? 1.f : i == 3 ? -1.f : 0.f;
            KdcCanvasLine(c, x, y, x + dx * r * .6f, y + dy * r * .6f, t, ink);
            KdcCanvasTriangle(c, x + dx * r * 1.08f, y + dy * r * 1.08f,
                              x + dx * r * .55f - dy * r * .4f, y + dy * r * .55f + dx * r * .4f,
                              x + dx * r * .55f + dy * r * .4f, y + dy * r * .55f - dx * r * .4f, ink);
        }
        break;
    case W_ZOOM_IN:
        KdcCanvasLine(c, x, y - r * .75f, x, y + r * .75f, t * 1.1f, ink); /* fall through */
    case W_ZOOM_OUT: KdcCanvasLine(c, x - r * .75f, y, x + r * .75f, y, t * 1.1f, ink); break;
    case W_FIT:
        for (int i = 0; i < 4; ++i) {
            float dx = i & 1 ? 1.f : -1.f, dy = i & 2 ? 1.f : -1.f;
            KdcCanvasLine(c, x + dx * r * .9f, y + dy * r * .8f, x + dx * r * .35f, y + dy * r * .8f, t, ink);
            KdcCanvasLine(c, x + dx * r * .9f, y + dy * r * .8f, x + dx * r * .9f, y + dy * r * .3f, t, ink);
        }
        break;
    case W_ORBIT: KdcCanvasTextCentered(c, x, y - 19, 34, "3D", ink); break;
    case W_ROTATE:
        KdcCanvasArc(c, x, y, r * .8f, 0.6f, 5.6f, t, ink);
        KdcCanvasTriangle(c, x + r * 1.15f, y - r * .1f, x + r * .15f, y - r * .25f, x + r * .95f, y - r * 1.05f, ink);
        break;
    default: break;
    }
}

static void Raised(KdcCanvas *c, const Widget *w, float radius, uint32_t top, uint32_t bottom, uint32_t edge)
{
    bool down = ui.pressed == w->id;
    float y = w->y + (down ? 3 : 0);
    if (!down) KdcCanvasRect(c, w->x, w->y + 4, w->w, w->h, radius, edge, edge);
    KdcCanvasRect(c, w->x, y, w->w, w->h, radius, top, bottom);
}

static void DrawWidget(KdcCanvas *c, const Widget *w)
{
    bool hover = ui.hover == w->id;
    float cx = w->x + w->w / 2, cy = w->y + w->h / 2;
    uint32_t tab_ink = kTabInk[ui.tab];
    switch (w->kind) {
    case ICON: {
        bool plain = w->id == W_ROTATE || w->id == W_CLOSE;
        uint32_t ink = w->disabled ? 0xffb9b1cb : w->on ? kWhite : kInk;
        if (plain) {
            if (hover) KdcCanvasRect(c, w->x, w->y, w->w, w->h, 14, 0x18000040, 0x18000040);
        } else {
            uint32_t face = w->on ? kPink : hover && !w->disabled ? 0xffffffff : kPaper;
            Raised(c, w, 20, face, w->on ? 0xffe03f88 : kPaperLow, 0x4d1c1440);
        }
        Icon(c, w, ink);
        break;
    }
    case TAB: {
        bool drawer = w->id >= W_DRAWER_TAB;
        uint32_t color = drawer ? kPink : kTabInk[w->id - W_TAB];
        if (drawer) {
            KdcCanvasRect(c, w->x, w->y, w->w, w->h, 16, w->on ? color : hover ? 0x20f0579b : 0,
                          w->on ? color : hover ? 0x20f0579b : 0);
            KdcCanvasTextCentered(c, cx, cy - 13, 22, w->text, w->on ? kWhite : kInk);
        } else {
            float lift = w->on ? 0 : hover ? 4 : 7;
            KdcCanvasRect(c, w->x, w->y + lift, w->w, w->h + 18 - lift, 14, color,
                          KdcCanvasMix(color, 0xff000000, w->on ? 0 : 0.12f));
            KdcCanvasTextCentered(c, cx, w->y + lift + 6, 25, w->text,
                                  w->on ? kWhite : 0xe6ffffff);
        }
        break;
    }
    case TILE: {
        c->clip_x0 = w->clip0;
        c->clip_x1 = w->clip1;
        if (w->on) {
            KdcCanvasRect(c, w->x, w->y, w->w, w->h, 18, KdcCanvasMix(kWhite, tab_ink, 0.22f),
                          KdcCanvasMix(kWhite, tab_ink, 0.38f));
            KdcCanvasFrame(c, w->x, w->y, w->w, w->h, 18, 5, tab_ink);
        } else if (hover) {
            KdcCanvasRect(c, w->x, w->y, w->w, w->h, 18, 0x1e000040, 0x1e000040);
        }
        int part = w->id - W_PART;
        float pad = w->on ? 9 : 11;
        DrawPart(c, part, ui.variant[part], w->x + pad, w->y + pad, w->w - 2 * pad, w->h - 2 * pad, 1);
        if (part >= 1 && part <= 2) {
            /* Raising and lowering look alike without a sign. */
            float s = part == 1 ? -1 : 1, x = w->x + w->w - 20, y = w->y + 22;
            KdcCanvasRect(c, x - 14, y - 14, 28, 28, 14, tab_ink, tab_ink);
            KdcCanvasTriangle(c, x, y + s * 8, x - 8, y - s * 5, x + 8, y - s * 5, kWhite);
        }
        c->clip_x0 = c->clip_x1 = 0;
        break;
    }
    case VARIANT:
        if (w->on || hover)
            KdcCanvasRect(c, w->x, w->y, w->w, w->h, 12, w->on ? KdcCanvasMix(kWhite, tab_ink, 0.3f) : 0x18000040,
                          w->on ? KdcCanvasMix(kWhite, tab_ink, 0.3f) : 0x18000040);
        if (w->on) KdcCanvasFrame(c, w->x, w->y, w->w, w->h, 12, 4, tab_ink);
        DrawPart(c, ui.part, w->id - W_VARIANT, w->x + 4, w->y + 4, w->w - 8, w->h - 8, 1);
        break;
    case CHIP: {
        bool main = w->id >= W_HOLE && w->id < W_HOLE + KDC_COURSE_HOLES;
        int hole = w->id - (main ? W_HOLE : w->id >= W_SWAP ? W_SWAP : W_COPY);
        KdcCourseHoleState state = KdcEditorCourseHoleState(hole);
        uint32_t face = w->on ? kPink : state == KDC_HOLE_EMPTY ? 0xffeae4f1 : kWhite;
        uint32_t ink = w->on ? kWhite : w->disabled ? 0xffc4bcd4 : state == KDC_HOLE_EMPTY ? kMuted : kInk;
        KdcCanvasRect(c, w->x, w->y, w->w, w->h, 15, face, face);
        if (!w->on) KdcCanvasFrame(c, w->x, w->y, w->w, w->h, 15, hover ? 4 : 2.5f, hover ? kPink : kLine);
        KdcCanvasTextCentered(c, cx, cy - 18, 30, w->text, ink);
        if (main && state != KDC_HOLE_EMPTY) {
            float x = w->x + w->w - 9, y = w->y + 9;
            uint32_t color = state == KDC_HOLE_READY ? 0xff43a94a : 0xffee9a22;
            KdcCanvasRect(c, x - 11, y - 11, 22, 22, 11, kWhite, kWhite);
            KdcCanvasRect(c, x - 9, y - 9, 18, 18, 9, color, color);
            if (state == KDC_HOLE_READY) {
                KdcCanvasLine(c, x - 4.5f, y, x - 1, y + 3.5f, 2.8f, kWhite);
                KdcCanvasLine(c, x - 1, y + 3.5f, x + 5, y - 3.5f, 2.8f, kWhite);
            } else {
                KdcCanvasLine(c, x, y - 5, x, y + 1, 2.8f, kWhite);
                KdcCanvasLine(c, x, y + 5, x, y + 5.1f, 2.8f, kWhite);
            }
        }
        break;
    }
    case STRONG: {
        bool play = w->id == W_PLAY;
        bool ready = !play || !KdcEditorCourseHoleProblem(KdcEditorCourseHole());
        uint32_t top = !ready ? 0xffbdb5cc : play ? 0xff5fce5a : 0xfff56aa8;
        uint32_t bottom = !ready ? 0xffa49bb8 : play ? 0xff36a83f : 0xffe5458c;
        if (hover && ready) top = KdcCanvasMix(top, kWhite, 0.18f);
        Raised(c, w, play ? 30 : 20, top, bottom, 0x661c1440);
        float size = play ? 42 : 27, width = KdcCanvasTextWidth(w->text, size);
        float x = cx - width / 2 + (play ? 24 : 0), y = cy + (ui.pressed == w->id ? 3 : 0);
        KdcCanvasText(c, x, y - size * 0.6f, size, w->text, kWhite);
        if (play) KdcCanvasTriangle(c, x - 16, y, x - 46, y - 20, x - 46, y + 20, kWhite);
        break;
    }
    case BUTTON: {
        if (w->id == W_COURSE) {
            if (hover) KdcCanvasRect(c, w->x, w->y, w->w, w->h, 12, 0x18000040, 0x18000040);
            KdcCanvasTextCentered(c, cx, cy - 14, 24, w->text, kInk);
            break;
        }
        uint32_t ink = w->id == W_DELETE ? 0xffd2324a : kInk;
        uint32_t face = w->on ? 0xffd2324a : hover ? 0xffffffff : 0xffece6f4;
        Raised(c, w, 18, face, w->on ? 0xffb92840 : hover ? 0xfff7f2fb : 0xffe2daed, 0x331c1440);
        KdcCanvasTextCentered(c, cx, cy - 15 + (ui.pressed == w->id ? 3 : 0), 25, w->text, w->on ? kWhite : ink);
        break;
    }
    case ROW: {
        if (w->y + w->h <= w->clip0 || w->y >= w->clip1) break;
        int y0 = c->clip_y0, y1 = c->clip_y1;
        if (c->clip_y0 < (int)w->clip0) c->clip_y0 = (int)w->clip0;
        if (c->clip_y1 > (int)w->clip1) c->clip_y1 = (int)w->clip1;
        KdcCanvasRect(c, w->x, w->y, w->w, w->h, 14, w->on ? 0x33f0579b : hover ? 0x18000040 : 0x0c000040,
                      w->on ? 0x33f0579b : hover ? 0x18000040 : 0x0c000040);
        KdcCanvasText(c, w->x + 18, cy - 15, 25, w->text, w->on ? 0xffc42e73 : kInk);
        c->clip_y0 = y0;
        c->clip_y1 = y1;
        break;
    }
    case FIELD: {
        const char *text = ui.typing ? ui.name : KdcEditorCourseName(KdcEditorCourseCurrent());
        KdcCanvasRect(c, w->x, w->y, w->w, w->h, 16, kWhite, kWhite);
        KdcCanvasFrame(c, w->x, w->y, w->w, w->h, 16, ui.typing ? 4 : 2.5f, ui.typing || hover ? kPink : kLine);
        if (ui.typing && ui.replacing)
            KdcCanvasRect(c, w->x + 14, cy - 20, KdcCanvasTextWidth(text, 28) + 8, 40, 6, 0x50f0579b, 0x50f0579b);
        KdcCanvasText(c, w->x + 18, cy - 17, 28, text, kInk);
        if (ui.typing && !ui.replacing) {
            char before[NAME];
            snprintf(before, sizeof(before), "%.*s", ui.caret, ui.name);
            float x = w->x + 19 + KdcCanvasTextWidth(before, 28);
            KdcCanvasLine(c, x, cy - 16, x, cy + 16, 3, kPink);
        } else {
            float x = w->x + w->w - 34;
            KdcCanvasLine(c, x - 5, cy + 5, x + 8, cy - 8, 7, kMuted);
            KdcCanvasTriangle(c, x - 13, cy + 13, x - 9, cy + 2, x - 2, cy + 9, kMuted);
        }
        break;
    }
    case STEP: {
        float s = w->text[0] == '<' ? -1 : 1;
        KdcCanvasRect(c, w->x, w->y, w->w, w->h, 16, hover ? 0xffffffff : 0xffece6f4, hover ? 0xffffffff : 0xffe2daed);
        KdcCanvasTriangle(c, cx + s * 11, cy, cx - s * 7, cy - 12, cx - s * 7, cy + 12, kInk);
        break;
    }
    }
    if (ui.focused && ui.pad && ui.focus == w->id && !Clipped(w, cx, cy)) {
        KdcCanvasFrame(c, w->x - 6, w->y - 6, w->w + 12, w->h + 12, 22, 5, 0xffffc928);
        KdcCanvasFrame(c, w->x - 8, w->y - 8, w->w + 16, w->h + 16, 24, 2, 0xb0302040);
    }
}

static void Bubble(KdcCanvas *c, float x, float y, float size, const char *text, bool centered)
{
    float w = KdcCanvasTextWidth(text, size) + size * 1.3f, h = size * 1.7f;
    if (centered) x -= w / 2;
    x = Bound(x, 8, Width() - w - 8);
    KdcCanvasRect(c, x, y, w, h, h / 2, 0xee2c2350, 0xee2c2350);
    KdcCanvasText(c, x + size * 0.65f, y + h * 0.5f - size * 0.6f, size, text, kWhite);
}

static void DrawDrawer(KdcCanvas *c)
{
    float x = EDGE + 22, w = DRAWER_WIDTH - 44;
    KdcCanvasShadow(c, EDGE, EDGE + 6, DRAWER_WIDTH, H - 2 * EDGE, 30, 26, 0x66180f38);
    KdcCanvasRect(c, EDGE, EDGE, DRAWER_WIDTH, H - 2 * EDGE, 30, 0xfcfffdf9, 0xfcf6f0fa);
    KdcCanvasRect(c, x, EDGE + 82, w, 3, 1, kLine, kLine);
    if (ui.drawer == DRAWER_COURSE) {
        KdcCanvasText(c, x + 4, 112, 22, "Course name", kMuted);
    } else if (ui.drawer == DRAWER_HOLE) {
        static const char *const kinds[] = {"1 player", "1 player extra", "2 player", "2 player extra"};
        char value[3][24];
        snprintf(value[0], sizeof(value[0]), "%s", kinds[ui.source[0]]);
        snprintf(value[1], sizeof(value[1]), "Course %d", ui.source[1] + 1);
        snprintf(value[2], sizeof(value[2]), "Hole %d", ui.source[2] + 1);
        char title[32];
        snprintf(title, sizeof(title), "Hole %d", KdcEditorCourseHole() + 1);
        KdcCanvasText(c, x + 4, 112, 22, title, kMuted);
        KdcCanvasText(c, x + 4, 226, 22, "Copy it to", kMuted);
        KdcCanvasText(c, x + 4, 326, 22, "Swap it with", kMuted);
        KdcCanvasText(c, x + 4, 428, 22, "Start from an original hole", kMuted);
        for (int i = 0; i < 3; ++i)
            KdcCanvasTextCentered(c, x + w / 2, 473 + i * 62.f, 26, value[i], kInk);
    } else {
        int ready = 0;
        for (int i = 0; i < KDC_COURSE_HOLES; ++i) ready += KdcEditorCourseHoleState(i) == KDC_HOLE_READY;
        char line[64];
        snprintf(line, sizeof(line), "%d of 8 holes finished", ready);
        KdcCanvasText(c, x + 4, 112, 25, line, kInk);
        KdcCanvasText(c, x + 4, 148, 20, "Holes you leave empty keep the", kMuted);
        KdcCanvasText(c, x + 4, 172, 20, "original Course 1 hole.", kMuted);
        KdcCanvasText(c, x + 4, 276, 20, "Play it in Practice and 2 player.", kMuted);
        KdcCanvasText(c, x + 4, 324, 20, "One file to share: friends open it here,", kMuted);
        KdcCanvasText(c, x + 4, 348, 20, "or patch their cartridge ROM with it.", kMuted);
        if (host.copy_text) {
            snprintf(line, sizeof(line), "Hole %d as text for a message.", KdcEditorCourseHole() + 1);
            KdcCanvasText(c, x + 4, 476, 20, line, kMuted);
            KdcCanvasText(c, x + 4, 500, 20, "A pasted hole goes to an empty one.", kMuted);
        }
        KdcCanvasText(c, x + 4, 622, 20, "Someone sent you a course? Open it,", kMuted);
        KdcCanvasText(c, x + 4, 646, 20, "or drop it on this window.", kMuted);
    }
}

static void DrawCellCursor(KdcCanvas *c)
{
    if (!ui.cell_shown || ui.orbit) return;
    int x = ui.cell_x, y = ui.cell_y;
    double px, py, zoom = KdcEditorViewScale();
    KdcEditorCell now = kdc_editor.cells[y][x];
    bool erase = ui.tool == TOOL_ERASE || ui.erasing;
    bool problem = !erase && KdcEditorPaintProblem(now);
    KdcEditorCell next = erase || problem ? now : KdcEditorPaintResult(now);
    KdcEditorViewCellPoint(x, y, &px, &py);
    py -= (next.height - now.height) * 16 * zoom;
    if (!erase && !problem && !(ui.pad && run.capture == CAPTURE_STROKE)) {
        /* Walls only matter in the preview when the land would rise. */
        bool same = !memcmp(&next, &now, sizeof(now));
        KdcEditorCell shown = next;
        if (now.terrain && next.height <= now.height) shown.height = 0;
        const KdcImage *image = same ? NULL : KdcEditorCellImage(shown);
        if (image && next.terrain)
            KdcCanvasImage(c, image, (float)px, (float)py, (float)zoom / 4, (float)zoom / 4, 0.72f);
        if (!same) DrawMarker(c, next.object, (float)px * ui.aspect, (float)py, (float)zoom, ui.aspect);
    }
    float cx = (float)px * ui.aspect, cy = (float)py;
    float w = 32 * (float)zoom * ui.aspect, h = 16 * (float)zoom;
    uint32_t color = erase || problem ? 0xffe8413c : 0xffffe04a;
    for (int pass = 0; pass < 2; ++pass) {
        float t = pass ? 4 : 8;
        uint32_t ink = pass ? color : 0xa02c2350;
        KdcCanvasLine(c, cx - w, cy, cx, cy - h, t, ink);
        KdcCanvasLine(c, cx, cy - h, cx + w, cy, t, ink);
        KdcCanvasLine(c, cx + w, cy, cx, cy + h, t, ink);
        KdcCanvasLine(c, cx, cy + h, cx - w, cy, t, ink);
    }
}

static void DrawMarkers(KdcCanvas *c)
{
    double zoom = KdcEditorViewScale();
    for (int y = KDC_EDITOR_SIZE - 1; y >= 0; --y)
        for (int x = 0; x < KDC_EDITOR_SIZE; ++x) {
            unsigned object = kdc_editor.cells[y][x].object;
            if (object < 0x70) continue;
            double px, py;
            KdcEditorViewCellPoint(x, y, &px, &py);
            if (px < -99 || py < -99 || px > ui.width + 99 || py > H + 99) continue;
            DrawMarker(c, object, (float)px * ui.aspect, (float)py, (float)zoom, ui.aspect);
        }
}

static void DrawInterface(KdcCanvas *c)
{
    float width = Width();
    /* The shelf, behind its tiles. */
    for (int i = 0; i < widget_count; ++i)
        if (widgets[i].id >= W_TAB && widgets[i].id < W_TAB + KDC_PART_TABS) DrawWidget(c, &widgets[i]);
    for (int i = ui.drawer ? 1 : 0; i < panel_count; ++i) {
        const Box *p = &panels[i];
        KdcCanvasShadow(c, p->x, p->y + 5, p->w, p->h, 24, 16, 0x50180f38);
        KdcCanvasRect(c, p->x, p->y, p->w, p->h, 24, kPaper, kPaperLow);
    }
    Box strip = StripBox();
    KdcCanvasRect(c, strip.x + 14, strip.y, strip.w - 28, 4, 2, kTabInk[ui.tab], kTabInk[ui.tab]);
    const KdcEditorPart *part = KdcEditorPartGet(ui.part);
    const Widget *turn = FindWidget(W_ROTATE);
    if (turn)
        KdcCanvasText(c, turn->x - 10 - KdcCanvasTextWidth(part->name, 25), VARIANT_TOP + 14, 25,
                      part->name, kInk);
    for (int i = 0; i < widget_count; ++i) {
        const Widget *w = &widgets[i];
        if (w->kind == TAB) continue;
        if (i < drawer_widgets) continue;
        DrawWidget(c, w);
    }
    /* More to see at either end of the shelf. */
    if (StripLimit() > 0) {
        float y = strip.y + strip.h / 2;
        if (ui.strip > 4) {
            KdcCanvasRect(c, strip.x + 4, y - 24, 30, 48, 15, 0xe6ffffff, 0xe6ffffff);
            KdcCanvasTriangle(c, strip.x + 10, y, strip.x + 25, y - 13, strip.x + 25, y + 13, kTabInk[ui.tab]);
        }
        if (ui.strip < StripLimit() - 4) {
            float x = strip.x + strip.w;
            KdcCanvasRect(c, x - 34, y - 24, 30, 48, 15, 0xe6ffffff, 0xe6ffffff);
            KdcCanvasTriangle(c, x - 10, y, x - 25, y - 13, x - 25, y + 13, kTabInk[ui.tab]);
        }
    }
    const char *problem = KdcEditorCourseHoleProblem(KdcEditorCourseHole());
    if (problem && !ui.drawer) Bubble(c, EDGE, H - EDGE - 92 - 48, 21, problem, false);

    if (ui.drawer) {
        DrawDrawer(c);
        for (int i = 0; i < drawer_widgets; ++i) DrawWidget(c, &widgets[i]);
        if (ui.drawer == DRAWER_COURSE && ListLimit() > 0) {
            float room = LIST_BOTTOM - LIST_TOP, size = room * room / (room + ListLimit());
            KdcCanvasRect(c, EDGE + DRAWER_WIDTH - 16, LIST_TOP + (room - size) * ui.list / ListLimit(),
                          7, size, 3.5f, 0x502c2350, 0x502c2350);
        }
    }

    /* Names of things under the pointer or the controller's focus. */
    const Widget *named = FindWidget(ui.pad && ui.focused ? ui.focus : ui.hover);
    if (named && named->text) {
        float y = named->y + named->h + 10;
        if (named->kind == TILE || named->kind == VARIANT)
            Bubble(c, named->x + named->w / 2, y, 21, named->text, true);
        else if (named->kind == ICON && named->id != W_CLOSE) {
            float wide = KdcCanvasTextWidth(named->text, 21) + 27;
            float x = named->x > width / 2 ? named->x - wide - 10 : named->x + named->w + 10;
            Bubble(c, x, named->y + named->h / 2 - 18, 21, named->text, false);
        }
    }
    if (ui.cell_shown && !ui.orbit && ui.tool != TOOL_ERASE && !ui.erasing && !ui.pad) {
        const char *why = KdcEditorPaintProblem(kdc_editor.cells[ui.cell_y][ui.cell_x]);
        double px, py;
        KdcEditorViewCellPoint(ui.cell_x, ui.cell_y, &px, &py);
        if (why) Bubble(c, (float)px * ui.aspect, (float)(py + 20 * KdcEditorViewScale()), 21, why, true);
    }
    if (ui.notice[0]) Bubble(c, Middle(NULL), BAR_TOP - 58, 27, ui.notice, true);
}

KdcEditorHelp KdcEditorUiHelp(void)
{
    if (!ui.pad || ui.notice[0]) return KDC_EDITOR_HELP_NONE;
    return ui.typing ? KDC_EDITOR_HELP_TYPING : ui.drawer ? KDC_EDITOR_HELP_DRAWER :
        ui.focused ? KDC_EDITOR_HELP_CONTROLS : KDC_EDITOR_HELP_BOARD;
}
void KdcEditorUiHelpAt(float *x, float *y)
{
    *x = Middle(NULL) / Width();
    *y = (float)(BAR_TOP - 8) / H;
}

void KdcEditorUiDraw(uint32_t *dst, int stride, int width, int height,
                     const uint8_t *rom, size_t rom_size)
{
    static uint32_t *board, *shown;
    static size_t capacity;
    static struct { unsigned view, revision, orbit; int width, hole, course; unsigned cell; } board_key, key;
    static UiState drawn;
    static bool board_ready, shown_ready;
    if (height != H || width < 256 * KDC_EDITOR_UI_SCALE || !run.opened) return;
    if (ui.width != width) {
        /* The window changed since the last input frame. */
        ui.width = width;
        KdcEditorViewResize(width, H);
        FitBoard();
        Layout();
        board_ready = shown_ready = false;
    }
    size_t pixels = (size_t)width * height;
    if (pixels > capacity) {
        free(board);
        free(shown);
        board = malloc(pixels * sizeof(*board));
        shown = malloc(pixels * sizeof(*shown));
        capacity = board && shown ? pixels : 0;
        if (!capacity) return;
        board_ready = shown_ready = false;
    }
    memset(&key, 0, sizeof(key));
    key.view = KdcEditorViewStamp();
    key.revision = kdc_editor.revision;
    key.orbit = ui.orbit ? KdcEditorOrbitStamp() : 0;
    key.width = width;
    key.hole = KdcEditorCourseHole();
    key.course = KdcEditorCourseCurrent();
    if (ui.orbit) key.cell = ui.cell_shown ? 1u + (unsigned)(ui.cell_y * KDC_EDITOR_SIZE + ui.cell_x) : 0u;
    KdcCanvas canvas = {.stride = width, .width = width, .height = height,
                        .aspect = ui.aspect, .clip_y0 = 0, .clip_y1 = height};
    if (!board_ready || memcmp(&key, &board_key, sizeof(key))) {
        canvas.pixels = board;
        if (ui.orbit) KdcEditorOrbitDrawCourse(&canvas, ui.cell_shown, rom, rom_size);
        else if (KdcEditorDrawCourse(&canvas, rom, rom_size)) DrawMarkers(&canvas);
        board_key = key;
        board_ready = true;
        shown_ready = false;
    }
    if (!shown_ready || memcmp(&ui, &drawn, sizeof(ui))) {
        memcpy(shown, board, pixels * sizeof(*shown));
        canvas.pixels = shown;
        DrawCellCursor(&canvas);
        DrawInterface(&canvas);
        memcpy(&drawn, &ui, sizeof(drawn)); /* padding too, for memcmp */
        shown_ready = true;
    }
    for (int y = 0; y < height; ++y)
        memcpy(dst + (size_t)y * stride, shown + (size_t)y * width, (size_t)width * sizeof(*dst));
}

bool KdcEditorUiFind(const char *control, float *x, float *y)
{
    static const struct { const char *name; int id; } names[] = {
        {"menu", W_MENU}, {"undo", W_UNDO}, {"redo", W_REDO}, {"place", W_PAINT},
        {"erase", W_ERASE}, {"hand", W_HAND}, {"exit", W_EXIT}, {"fit", W_FIT},
        {"zoom in", W_ZOOM_IN}, {"zoom out", W_ZOOM_OUT}, {"3d", W_ORBIT}, {"play", W_PLAY},
        {"turn", W_ROTATE}, {"close", W_CLOSE}, {"name", W_FIELD}, {"new course", W_NEW},
        {"delete course", W_DELETE}, {"clear", W_CLEAR}, {"use original", W_SOURCE_USE},
        {"add to game", W_ADD}, {"export", W_EXPORT}, {"copy code", W_COPY_CODE}, {"paste code", W_PASTE_CODE}, {"open", W_OPEN},
    };
    static const struct { const char *prefix; int id; } numbered[] = {
        {"hole ", W_HOLE}, {"tab ", W_TAB}, {"page ", W_DRAWER_TAB}, {"copy ", W_COPY},
        {"swap ", W_SWAP}, {"variant ", W_VARIANT}, {"course ", W_LIBRARY}, {"part ", W_PART},
    };
    int id = 0, number;
    for (unsigned i = 0; i < sizeof(names) / sizeof(*names); ++i)
        if (!strcmp(control, names[i].name)) id = names[i].id;
    for (unsigned i = 0; !id && i < sizeof(numbered) / sizeof(*numbered); ++i) {
        size_t length = strlen(numbered[i].prefix);
        if (!strncmp(control, numbered[i].prefix, length) &&
            sscanf(control + length, "%d", &number) == 1) id = numbered[i].id + number;
    }
    for (int part = 0; !id && part < KdcEditorPartCount(); ++part)
        if (!strcmp(control, KdcEditorPartGet(part)->name)) id = W_PART + part;
    const Widget *w = id ? FindWidget(id) : NULL;
    if (!w || Clipped(w, w->x + w->w / 2, w->y + w->h / 2)) return false;
    *x = (w->x + w->w / 2) / ui.aspect / KDC_EDITOR_UI_SCALE;
    *y = (w->y + w->h / 2) / KDC_EDITOR_UI_SCALE;
    return true;
}
