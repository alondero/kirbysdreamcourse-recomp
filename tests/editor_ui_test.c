/* Uses the editor the way a player does: a pointer, two fingers, a keyboard
 * and a controller, one frame at a time, finding controls by name. */
#include "editor_course.h"
#include "editor_parts.h"
#include "editor_ui.h"
#include "editor_view.h"
#include "editor_orbit.h"
#include "course_pack.h"
#include "practice.h"
#include "synthetic_ips.h"
#include "snes_overlay_draw.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { WIDTH = 341, LEFT = KDC_EDITOR_MOUSE_PRIMARY, RIGHT = KDC_EDITOR_MOUSE_SECONDARY,
       MIDDLE = KDC_EDITOR_MOUSE_MIDDLE };

/* The editor draws through these when the game runs. */
void PpuSetBackgroundSample(struct Ppu *ppu,
    bool (*sample)(const struct Ppu *, unsigned, int, int, uint16_t *, int *, int *, void *),
    void *context)
{
    (void)ppu; (void)sample; (void)context;
}
bool KdcIsCourse(const struct Ppu *ppu) { (void)ppu; return false; }

static char clipboard[16000];
static bool CopyText(const char *text) { snprintf(clipboard, sizeof(clipboard), "%s", text); return true; }
static size_t PasteText(char *text, size_t size) { snprintf(text, size, "%s", clipboard); return strlen(text); }

static uint8_t rom[0x100000];
static KdcEditorInput in;
static uint32_t pad_before;

static KdcEditorUiAction Frame(uint32_t pad)
{
    KdcEditorUiAction action = KdcEditorUiFrame(&in, pad, pad & ~pad_before, rom, sizeof(rom));
    pad_before = pad;
    in.wheel_x = in.wheel_y = 0;
    in.gesture = false;
    in.text[0] = 0;
    return action;
}
static KdcEditorUiAction Mouse(float x, float y, unsigned buttons)
{
    in.x = x; in.y = y; in.present = true; in.buttons = buttons;
    return Frame(0);
}
static KdcEditorUiAction Press(const char *control)
{
    float x, y;
    if (!KdcEditorUiFind(control, &x, &y)) {
        fprintf(stderr, "No control named %s\n", control);
        exit(1);
    }
    Mouse(x, y, 0);
    Mouse(x, y, LEFT);
    return Mouse(x, y, 0);
}
static void Tap(uint32_t pad) { Frame(pad); Frame(0); }
static void Key(uint32_t key)
{
    in.keys = key; Frame(0);
    in.keys = 0; Frame(0);
}
static void Type(const char *text)
{
    snprintf(in.text, sizeof(in.text), "%s", text);
    in.keyboard = true;
    Frame(0);
    in.keyboard = false;
}
/* Composed-frame position of a cell. */
static void At(int x, int y, float *px, float *py)
{
    double a, b;
    KdcEditorViewCellPoint(x, y, &a, &b);
    *px = (float)(a / KDC_EDITOR_UI_SCALE);
    *py = (float)(b / KDC_EDITOR_UI_SCALE);
    int cx, cy;
    CHECK(KdcEditorViewCellAt(a, b, &cx, &cy) && cx == x && cy == y);
}
static void Click(int x, int y, unsigned button)
{
    float px, py;
    At(x, y, &px, &py);
    Mouse(px, py, 0);
    Mouse(px, py, button);
    Mouse(px, py, 0);
}
static bool Clear(int x, int y)
{
    KdcEditorCell c = kdc_editor.cells[y][x];
    return !c.object && !c.edges;
}

/* The complaint this editor was rebuilt for: menus sit at the edges, and
 * going to them must never move the board. */
static void CheckEdgesDoNotScroll(void)
{
    unsigned stamp = KdcEditorViewStamp(), revision = kdc_editor.revision;
    for (int side = 0; side < 4; ++side)
        for (int i = 0; i < 90; ++i) {
            float along = (float)i / 89;
            Mouse(side < 2 ? along * (WIDTH - 1) : side == 2 ? 0 : WIDTH - 1,
                  side >= 2 ? along * 223 : side ? 223 : 0, 0);
        }
    static const char *const controls[] = {"menu", "undo", "erase", "exit", "3d", "Tee", "hole 0", "play"};
    for (unsigned i = 0; i < sizeof(controls) / sizeof(*controls); ++i) {
        float x, y;
        CHECK(KdcEditorUiFind(controls[i], &x, &y));
        for (int frame = 0; frame < 30; ++frame) Mouse(x, y, 0);
    }
    in.present = false;
    for (int i = 0; i < 30; ++i) Frame(0);
    CHECK(KdcEditorViewStamp() == stamp && kdc_editor.revision == revision);

    /* The wheel turns the shelf there and zooms the board only over it. */
    float x, y;
    CHECK(KdcEditorUiFind("Tee", &x, &y));
    Mouse(x, y, 0);
    in.wheel_y = 1; Frame(0);
    CHECK(KdcEditorViewStamp() == stamp);
    double zoom = KdcEditorViewScale();
    At(kdc_editor.origin_x + 5, kdc_editor.origin_y + 5, &x, &y);
    Mouse(x, y, 0);
    in.wheel_y = 1; Frame(0);
    CHECK(KdcEditorViewScale() > zoom);
    Press("fit");
    CHECK(fabs(KdcEditorViewScale() - zoom) < 1e-9);
}

static void CheckPainting(int ox, int oy)
{
    Press("Tee");
    Click(ox + 2, oy + 5, LEFT);
    CHECK(kdc_editor.cells[oy + 5][ox + 2].object == 0x0c);
    /* The controls work at once: no second click to arm, no pop-up. */
    Press("tab 1");
    Press("Waddle Dee");
    Click(ox + 6, oy + 5, LEFT);
    CHECK(kdc_editor.cells[oy + 5][ox + 6].object == 0x40);
    Press("Rocky");
    Click(ox + 8, oy + 5, LEFT);
    CHECK(kdc_editor.cells[oy + 5][ox + 8].object == 0x41);

    /* A quick drag has no gaps and is one undo step. */
    Press("tab 2");
    Press("Sand");
    float x0, y0, x1, y1;
    At(ox + 2, oy + 2, &x0, &y0);
    At(ox + 9, oy + 2, &x1, &y1);
    Mouse(x0, y0, LEFT);
    Mouse(x1, y1, LEFT);
    Mouse(x1, y1, 0);
    for (int x = 2; x <= 9; ++x) CHECK(kdc_editor.cells[oy + 2][ox + x].object == 4);
    Key(KDC_EDITOR_KEY_UNDO);
    for (int x = 2; x <= 9; ++x) CHECK(Clear(ox + x, oy + 2));
    Key(KDC_EDITOR_KEY_REDO);
    for (int x = 2; x <= 9; ++x) CHECK(!Clear(ox + x, oy + 2));
    /* Right button erases what stands there and leaves the land. */
    Mouse(x0, y0, RIGHT);
    Mouse(x1, y1, RIGHT);
    Mouse(x1, y1, 0);
    for (int x = 2; x <= 9; ++x)
        CHECK(Clear(ox + x, oy + 2) && kdc_editor.cells[oy + 2][ox + x].terrain == 1);

    /* Raising changes a cell once however long it is held. */
    Press("tab 0");
    Press("Raise land");
    At(ox + 4, oy + 8, &x0, &y0);
    Mouse(x0, y0, LEFT);
    for (int i = 0; i < 20; ++i) Mouse(x0, y0, LEFT);
    Mouse(x0, y0, 0);
    CHECK(kdc_editor.cells[oy + 8][ox + 4].height == 1);
    Press("undo");
    CHECK(kdc_editor.cells[oy + 8][ox + 4].height == 0);

    /* Dragging a part off the shelf drops one where it is let go. */
    Press("tab 1");
    CHECK(KdcEditorUiFind("Waddle Doo", &x0, &y0));
    At(ox + 6, oy + 8, &x1, &y1);
    Mouse(x0, y0, LEFT);
    for (int i = 1; i <= 8; ++i) Mouse(x0 + (x1 - x0) * i / 8, y0 + (y1 - y0) * i / 8, LEFT);
    CHECK(Clear(ox + 6, oy + 8));
    Mouse(x1, y1, 0);
    CHECK(kdc_editor.cells[oy + 8][ox + 6].object == 0x42);
    Press("undo");

    /* The eraser stays on until something else is chosen. */
    Press("erase");
    Click(ox + 8, oy + 5, LEFT);
    CHECK(Clear(ox + 8, oy + 5));
    Press("undo");
    Press("place");

    /* The middle button copies whatever it is clicked on. */
    Click(ox + 6, oy + 5, MIDDLE);
    Click(ox + 8, oy + 8, LEFT);
    CHECK(kdc_editor.cells[oy + 8][ox + 8].object == 0x40);
    Press("undo");
    CHECK(Clear(ox + 8, oy + 8));

    /* A part's directions are buttons beside it, and also turn by key. */
    Press("tab 4");
    Press("Arrow");
    Press("variant 2");
    Click(ox + 4, oy + 8, LEFT);
    CHECK(kdc_editor.cells[oy + 8][ox + 4].object == 0x16);
    Key(KDC_EDITOR_KEY_ROTATE);
    Click(ox + 5, oy + 8, LEFT);
    CHECK(kdc_editor.cells[oy + 8][ox + 5].object == 0x17);
    Press("undo");
    Press("undo");
    CHECK(Clear(ox + 4, oy + 8) && Clear(ox + 5, oy + 8));
}

static void CheckTouch(int ox, int oy)
{
    float x, y, x1, y1;
    in.touch = true;
    Press("tab 2");
    Press("Spikes");
    At(ox + 3, oy + 3, &x, &y);
    At(ox + 6, oy + 3, &x1, &y1);
    Mouse(x, y, LEFT);
    Mouse(x1, y1, LEFT);
    CHECK(kdc_editor.cells[oy + 3][ox + 4].object == 5);
    /* A second finger means the first was not painting after all. */
    double before_x, before_y, after_x, after_y;
    KdcEditorViewCellPoint(ox + 3, oy + 3, &before_x, &before_y);
    in.gesture = true; in.gesture_dx = 20; in.gesture_dy = 10; in.gesture_zoom = 1;
    Mouse(x1, y1, LEFT);
    for (int i = 3; i <= 6; ++i) CHECK(Clear(ox + i, oy + 3));
    KdcEditorViewCellPoint(ox + 3, oy + 3, &after_x, &after_y);
    CHECK(fabs(after_x - before_x - 80) < 1 && fabs(after_y - before_y - 40) < 1);
    /* Lifting one finger does not go back to painting. */
    unsigned revision = kdc_editor.revision;
    Mouse(x, y, LEFT);
    Mouse(x1, y1, LEFT);
    Mouse(x1, y1, 0);
    CHECK(kdc_editor.revision == revision);
    double zoom = KdcEditorViewScale();
    in.gesture = true; in.gesture_dx = in.gesture_dy = 0; in.gesture_zoom = 1.5f;
    Mouse(x, y, LEFT);
    CHECK(KdcEditorViewScale() > zoom * 1.4);
    Mouse(x, y, 0);
    in.touch = false;
    Press("fit");
    /* The hand moves the view and never paints. */
    Press("hand");
    revision = kdc_editor.revision;
    unsigned stamp = KdcEditorViewStamp();
    Mouse(x, y, LEFT); Mouse(x + 30, y, LEFT); Mouse(x + 30, y, 0);
    CHECK(kdc_editor.revision == revision && KdcEditorViewStamp() != stamp);
    Press("place");
    Press("fit");
}

static void CheckPad(void)
{
    in.present = false;
    kdc_editor.x = kdc_editor.origin_x + 5;
    kdc_editor.y = kdc_editor.origin_y + 7;
    int x = kdc_editor.x, y = kdc_editor.y;
    /* Y opens the shelf, R moves to the next group, A takes the part back
     * to the board. */
    Tap(SNES_PAD_Y);
    for (int tab = 0; tab < KDC_PART_TABS; ++tab) {
        Tap(SNES_PAD_A);
        const KdcEditorBrush *brush = KdcEditorActiveBrush();
        if (brush->value == 0x40) break;
        Tap(SNES_PAD_Y);
        Tap(SNES_PAD_R);
    }
    Tap(SNES_PAD_A);
    CHECK(kdc_editor.cells[y][x].object == 0x40);
    /* Holding A paints along the way. */
    Frame(SNES_PAD_A);
    Frame(SNES_PAD_A | SNES_PAD_RIGHT);
    Frame(SNES_PAD_A);
    Frame(SNES_PAD_A | SNES_PAD_RIGHT);
    Frame(0);
    CHECK(kdc_editor.cells[y][x + 1].object == 0x40 && kdc_editor.cells[y][x + 2].object == 0x40);
    /* B erases, also while held. */
    Frame(SNES_PAD_B);
    Frame(SNES_PAD_B | SNES_PAD_LEFT);
    Frame(SNES_PAD_B);
    Frame(SNES_PAD_B | SNES_PAD_LEFT);
    Frame(0);
    CHECK(Clear(x, y) && Clear(x + 1, y) && Clear(x + 2, y));
    CHECK(kdc_editor.cells[y][x].terrain == 1);
    /* Select opens the course page, and closes it with the hole intact. */
    unsigned revision = kdc_editor.revision;
    float px, py;
    Tap(SNES_PAD_SELECT);
    CHECK(KdcEditorUiFind("new course", &px, &py));
    Tap(SNES_PAD_R);
    CHECK(KdcEditorUiFind("clear", &px, &py));
    Tap(SNES_PAD_R);
    CHECK(KdcEditorUiFind("export", &px, &py));
    Tap(SNES_PAD_B);
    CHECK(!KdcEditorUiFind("export", &px, &py) && kdc_editor.revision == revision);
    in.present = true;
}

static uint8_t *ReadAll(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    CHECK(file);
    uint8_t *bytes = malloc(1u << 20);
    *size = fread(bytes, 1, 1u << 20, file);
    fclose(file);
    return bytes;
}

static void CheckCourse(void)
{
    /* Renaming: typing replaces the old name; no window opens. */
    Press("menu");
    Press("name");
    Type("Moon"); Type("x\b Walk");
    Key(KDC_EDITOR_KEY_SUBMIT);
    CHECK(!strcmp(KdcEditorCourseName(KdcEditorCourseCurrent()), "Moon Walk"));
    Press("name");
    Type("Never");
    Key(KDC_EDITOR_KEY_BACK);
    CHECK(!strcmp(KdcEditorCourseName(KdcEditorCourseCurrent()), "Moon Walk"));

    /* Eight holes from one, then two of them trade places. */
    static KdcHoleEditor first;
    KdcEditorCrop(&kdc_editor, &first);
    char control[16];
    float x, y;
    Press("page 1");
    CHECK(KdcEditorCourseHole() == 0);
    for (int i = 1; i < 8; ++i) {
        snprintf(control, sizeof(control), "copy %d", i);
        Press(control);
        CHECK(KdcEditorCourseHoleState(i) == KDC_HOLE_READY);
    }
    Press("close");
    CHECK(!KdcEditorUiFind("copy 1", &x, &y));
    Press("hole 3");
    CHECK(KdcEditorCourseHole() == 3);
    static KdcHoleEditor cropped;
    KdcEditorCrop(&kdc_editor, &cropped);
    CHECK(!memcmp(cropped.cells, first.cells, sizeof(first.cells)));
    int ox, oy;
    KdcEditorCropOrigin(&ox, &oy);
    Press("tab 2");
    Press("Spikes");
    Click(ox + 9, oy + 9, LEFT);
    CHECK(kdc_editor.cells[oy + 9][ox + 9].object == 5);
    /* Each hole has its own undo history. */
    Press("hole 0");
    KdcEditorCropOrigin(&ox, &oy);
    CHECK(Clear(ox + 9, oy + 9));
    Press("hole 3");
    Press("undo");
    CHECK(Clear(ox + 9, oy + 9));
    Press("redo");
    Press("menu");
    Press("page 1");
    Press("swap 5");
    CHECK(KdcEditorCourseHole() == 5);
    Press("close");
    KdcEditorCropOrigin(&ox, &oy);
    CHECK(kdc_editor.cells[oy + 9][ox + 9].object == 5);

    /* It is saved without being asked. */
    in.present = false;
    for (int i = 0; i < 40; ++i) Frame(0);
    CHECK(!KdcEditorCourseDirty());
    KdcEditorCourseReset();
    KdcEditorUiOpen();
    Frame(0);
    CHECK(!strcmp(KdcEditorCourseName(KdcEditorCourseCurrent()), "Moon Walk"));
    for (int i = 0; i < 8; ++i) CHECK(KdcEditorCourseHoleState(i) == KDC_HOLE_READY);
    Press("hole 5");
    KdcEditorCropOrigin(&ox, &oy);
    CHECK(kdc_editor.cells[oy + 9][ox + 9].object == 5);

    /* The patch opens again as the same course. */
    static KdcHoleEditor eighth, again;
    Press("hole 5");
    KdcEditorCrop(&kdc_editor, &eighth);
    char path[1024];
    CHECK(KdcEditorCoursePatchPath(path, sizeof(path)));
    Press("menu");
    Press("page 2");
    Press("export");
    size_t size;
    uint8_t *bytes = ReadAll(path, &size);
    CHECK(size > 100 && !memcmp(bytes, "PATCH", 5) && !memcmp(bytes + size - 3, "EOF", 3));
    int courses = KdcEditorCourseCount();
    KdcEditorUiFile(bytes, size, "friend.ips");
    CHECK(KdcEditorCourseCount() == courses + 1);
    for (int i = 0; i < 8; ++i) CHECK(KdcEditorCourseHoleState(i) == KDC_HOLE_READY);
    Press("close");
    Press("hole 5");
    KdcEditorCrop(&kdc_editor, &again);
    CHECK(!memcmp(again.cells, eighth.cells, sizeof(eighth.cells)));

    /* The added pack is found by the game's own course list. */
    unsigned packs = KdcCoursePackCount();
    Press("menu");
    Press("page 2");
    Press("add to game");
    CHECK(KdcCoursePackCount() == packs + 1);
    /* Adding it again replaces it. */
    Press("add to game");
    CHECK(KdcCoursePackCount() == packs + 1);
    free(bytes);

    /* Damaged files change nothing. */
    static const uint8_t junk[] = "PATCHnonsense";
    unsigned revision = kdc_editor.revision;
    KdcEditorUiFile(junk, sizeof(junk), "junk.ips");
    KdcEditorUiFile(junk + 5, 4, "junk.bin");
    CHECK(kdc_editor.revision == revision && KdcEditorCourseCount() == courses + 1);

    /* A hole as text, to an empty hole of this course or a new one. */
    static char text[16000];
    Press("copy code");
    CHECK(!strncmp(clipboard, "KDC1-", 5));
    snprintf(text, sizeof(text), "Look: %.15900s", clipboard);
    snprintf(clipboard, sizeof(clipboard), "%s", text);
    KdcEditorCrop(&kdc_editor, &eighth);
    Press("paste code");           /* no hole is empty here */
    CHECK(KdcEditorCourseCount() == courses + 2 && KdcEditorCourseHole() == 0);
    KdcEditorCrop(&kdc_editor, &again);
    CHECK(!memcmp(again.cells, eighth.cells, sizeof(eighth.cells)));
    Press("paste code");
    CHECK(KdcEditorCourseCount() == courses + 2 && KdcEditorCourseHole() == 1);
    clipboard[strlen(clipboard) - 3] ^= 1;
    revision = kdc_editor.revision;
    Press("paste code");
    CHECK(kdc_editor.revision == revision && KdcEditorCourseHole() == 1);
    Press("page 0");
    Press("delete course");
    Press("delete course");
    CHECK(KdcEditorCourseCount() == courses + 1);

    /* Deleting asks for a second press and forgets the first. */
    Press("page 0");
    Press("delete course");
    CHECK(KdcEditorCourseCount() == courses + 1);
    Press("page 1");
    Press("page 0");
    Press("delete course");
    CHECK(KdcEditorCourseCount() == courses + 1);
    Press("delete course");
    CHECK(KdcEditorCourseCount() == courses);
    Press("close");
}

static void CheckOrbitAndPlay(void)
{
    int ox, oy;
    KdcEditorCropOrigin(&ox, &oy);
    Press("3d");
    unsigned stamp = KdcEditorOrbitStamp(), revision = kdc_editor.revision;
    /* The 3D view keeps still at the edges too, and turns with the right button. */
    for (int i = 0; i < 60; ++i) Mouse(WIDTH - 1, 100, 0);
    CHECK(KdcEditorOrbitStamp() == stamp);
    Mouse(WIDTH / 2.f, 120, 0);
    Mouse(WIDTH / 2.f, 120, RIGHT);
    Mouse(WIDTH / 2.f + 40, 120, RIGHT);
    Mouse(WIDTH / 2.f + 40, 120, 0);
    CHECK(KdcEditorOrbitStamp() != stamp && kdc_editor.revision == revision);
    Press("3d");

    /* An unfinished hole says what it needs instead of starting. */
    Press("menu");
    Press("new course");
    Press("close");
    CHECK(Press("play") == KDC_EDITOR_UI_STAY);
    KdcEditorCropOrigin(&ox, &oy);
    Press("tab 0"); Press("Tee"); Click(ox + 2, oy + 5, LEFT);
    Press("tab 1"); Press("Waddle Dee");
    Click(ox + 6, oy + 5, LEFT); Click(ox + 8, oy + 5, LEFT);
    CHECK(Press("play") == KDC_EDITOR_UI_PLAY);
    CHECK(!KdcEditorCourseDirty());
    KdcEditorUiOpen();
    in.buttons = 0;
    Frame(0);
    CHECK(Press("exit") == KDC_EDITOR_UI_EXIT);
}

/* Every part with choices can be turned by controller and by clicking, at
 * the narrowest window with the menu open as well as at a wide one. */
static void CheckVariants(void)
{
    static const int widths[] = {256, WIDTH};
    float x, y;
    char control[16];
    for (int w = 0; w < 2; ++w) {
        in.frame_width = widths[w];
        Frame(0);
        for (int drawer = 0; drawer < 2; ++drawer) {
            if (drawer) Press("menu");
            for (int part = 0; part < KdcEditorPartCount(); ++part) {
                const KdcEditorPart *p = KdcEditorPartGet(part);
                if (p->count < 2) continue;
                snprintf(control, sizeof(control), "tab %d", p->tab);
                Press(control);
                for (int i = 0; !KdcEditorUiFind(p->name, &x, &y); ++i) {
                    CHECK(i < 200);
                    Key(KDC_EDITOR_KEY_PART_NEXT);
                    for (int f = 0; f < 20; ++f) Frame(0);
                }
                Press(p->name);
                CHECK(KdcEditorUiFind("turn", &x, &y) && x > 0 && x < widths[w]);
                int before = KdcEditorActiveBrush()->value;
                Press("turn");
                CHECK(KdcEditorActiveBrush()->value != before);
                if (drawer) continue;
                for (int i = 0; i < p->count; ++i) {
                    snprintf(control, sizeof(control), "variant %d", i);
                    Press(control);
                    CHECK(KdcEditorActiveBrush()->value == p->values[i]);
                }
                /* Down reaches the choices, Right moves along them. */
                Press("variant 0");
                in.present = false;
                Tap(SNES_PAD_Y);
                Tap(SNES_PAD_DOWN);
                Tap(SNES_PAD_RIGHT);
                CHECK(KdcEditorActiveBrush()->value == p->values[1]);
                Tap(SNES_PAD_B);
                in.present = true;
            }
            if (drawer) Press("close");
        }
    }
}

/* Another author's pack is added whole or not at all. */
static void CheckOtherPacks(const char *courses)
{
    char message[160], path[1100];
    size_t size;
    uint8_t *ips = BuildSyntheticGdcIps(&size, 5u, 0x0cu);
    unsigned packs = KdcCoursePackCount();
    static const char *const names[] = {"pack.zip", ".ips", "folder/", ""};
    for (unsigned i = 0; i < 4; ++i)
        CHECK(!KdcEditorCourseImport(ips, size, names[i], message, sizeof(message)));
    CHECK(strstr(message, ".ips"));
    snprintf(path, sizeof(path), "%s/taken.ips", courses);
    FILE *file = fopen(path, "wb");
    CHECK(file && fputs("mine", file) >= 0 && !fclose(file));
    CHECK(!KdcEditorCourseImport(ips, size, "from/taken.ips", message, sizeof(message)));
    CHECK(strstr(message, "already"));
    CHECK(KdcCoursePackCount() == packs);
    CHECK(!remove(path));
    CHECK(KdcEditorCourseImport(ips, size, "from/Other.IPS", message, sizeof(message)));
    CHECK(KdcCoursePackCount() == packs + 1);
    snprintf(path, sizeof(path), "%s/Other.IPS", courses);
    CHECK(!strcmp(KdcCoursePackGet(packs)->source_path, path));
    free(ips);
}

static void CheckLibraryLimits(void)
{
    char first[1024], second[1024], message[160];
    /* Names that make the same file name still get their own files. */
    CHECK(KdcEditorCourseNew());
    KdcEditorCourseRename("Twin Peaks");
    int twin = KdcEditorCourseCurrent();
    CHECK(KdcEditorCourseNew());
    KdcEditorCourseRename("twin-peaks!");
    CHECK(KdcEditorCoursePatchPath(second, sizeof(second)));
    CHECK(KdcEditorCourseOpen(twin));
    CHECK(KdcEditorCoursePatchPath(first, sizeof(first)));
    CHECK(strcmp(first, second));

    /* A full library says so and keeps the open course as it was. */
    size_t size;
    uint8_t *saved = ReadAll("../course-01.kdccourse", &size);
    CHECK(KdcEditorCourseImport(saved, size, "a.kdccourse", message, sizeof(message)));
    while (KdcEditorCourseNew()) {}
    CHECK(KdcEditorCourseCount() == KDC_COURSE_LIBRARY);
    KdcEditorCourseRename("Last");
    unsigned revision = kdc_editor.revision;
    CHECK(!KdcEditorCourseImport(saved, size, "a.kdccourse", message, sizeof(message)));
    CHECK(strstr(message, "room") && kdc_editor.revision == revision);
    CHECK(KdcEditorCourseHoleState(1) == KDC_HOLE_EMPTY);
    CHECK(!KdcEditorCourseImport(saved, size - 1, "a.kdccourse", message, sizeof(message)));
    CHECK(strstr(message, "damaged"));
    free(saved);
}

int main(int argc, char **argv)
{
    static uint32_t picture[WIDTH * 4 * KDC_EDITOR_UI_HEIGHT];
    CHECK(argc == 2);
    CHECK(KdcCoursePacksSetDropinDir(argv[1]));
    KdcCoursePacksEnsureLoaded();
    const KdcEditorHost host = {.copy_text = CopyText, .paste_text = PasteText};
    KdcEditorUiSetHost(&host);
    in.frame_width = WIDTH;
    in.pixel_aspect = 7.0f / 6.0f;
    KdcEditorUiOpen();
    Frame(0);

    /* Holes from before there were courses become one, in their places:
     * 02 is the shared 12x12 example, 03 the older 40x40 layout. */
    CHECK(KdcEditorCourseCount() == 1);
    CHECK(KdcEditorCourseHoleState(0) == KDC_HOLE_EMPTY);
    CHECK(KdcEditorCourseHoleState(1) == KDC_HOLE_READY);
    CHECK(KdcEditorCourseHoleState(2) != KDC_HOLE_EMPTY);
    Press("hole 1");
    int ox, oy;
    KdcEditorCropOrigin(&ox, &oy);
    CHECK(kdc_editor.cells[oy + 5][ox + 4].object == 0x0c &&
          kdc_editor.cells[oy + 5][ox + 5].object == 0x40);
    Press("hole 0");

    Press("menu");
    Press("new course");
    Type("Test");
    Key(KDC_EDITOR_KEY_SUBMIT);
    Press("close");
    Press("fit");
    KdcEditorCropOrigin(&ox, &oy);
    CheckEdgesDoNotScroll();
    CheckPainting(ox, oy);
    CheckTouch(ox, oy);
    CheckPad();
    CHECK(KdcEditorCourseHoleState(0) == KDC_HOLE_READY);
    CheckCourse();
    CheckOrbitAndPlay();
    KdcEditorUiOpen();
    in.buttons = 0;
    Frame(0);
    KdcEditorUiSetHost(NULL);
    CheckVariants();
    CheckOtherPacks(argv[1]);
    CheckLibraryLimits();

    /* Without a readable cartridge the interface still draws. */
    KdcEditorUiOpen();
    Frame(0);
    KdcEditorUiDraw(picture, WIDTH * 4, WIDTH * 4, KDC_EDITOR_UI_HEIGHT, rom, sizeof(rom));
    unsigned light = 0;
    for (size_t i = 0; i < sizeof(picture) / sizeof(*picture); ++i) light += (picture[i] & 0xff) > 0xe0;
    CHECK(light > 20000);
    return 0;
}
