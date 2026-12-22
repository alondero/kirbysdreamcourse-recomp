/* Reads editor actions from standard input, one per line; see editor_shot.py. */
#include "course_pack.h"
#include "editor_course.h"
#include "editor_ui.h"
#include "editor_view.h"
#include "hole_editor.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The editor draws through these when the game runs. */
void PpuSetBackgroundSample(struct Ppu *ppu,
    bool (*sample)(const struct Ppu *, unsigned, int, int, uint16_t *, int *, int *, void *),
    void *context)
{
    (void)ppu; (void)sample; (void)context;
}
bool KdcIsCourse(const struct Ppu *ppu) { (void)ppu; return false; }

static uint8_t rom[0x100000];
static KdcEditorInput in;
static const char *action = "stay";

static void Frame(uint32_t pad)
{
    static uint32_t before;
    KdcEditorUiAction result = KdcEditorUiFrame(&in, pad, pad & ~before, rom, sizeof(rom));
    before = pad;
    in.text[0] = 0;
    if (result != KDC_EDITOR_UI_STAY) action = result == KDC_EDITOR_UI_PLAY ? "play" : "exit";
}

static void Click(float x, float y, unsigned button)
{
    in.x = x; in.y = y; in.present = true;
    in.buttons = 0; Frame(0);
    in.buttons = button; Frame(0);
    in.buttons = 0; Frame(0);
}

static bool Shot(const char *path)
{
    int width = in.frame_width * KDC_EDITOR_UI_SCALE;
    size_t count = (size_t)width * KDC_EDITOR_UI_HEIGHT;
    uint32_t *pixels = calloc(count, sizeof(*pixels));
    FILE *file = fopen(path, "wb");
    bool ok = pixels && file;
    if (ok) {
        KdcEditorUiDraw(pixels, width, width, KDC_EDITOR_UI_HEIGHT, rom, sizeof(rom));
        fprintf(file, "P6\n%d %d\n255\n", width, KDC_EDITOR_UI_HEIGHT);
        for (size_t i = 0; i < count; ++i) {
            unsigned char rgb[] = {(unsigned char)(pixels[i] >> 16), (unsigned char)(pixels[i] >> 8),
                                   (unsigned char)pixels[i]};
            fwrite(rgb, 1, sizeof(rgb), file);
        }
        ok = !ferror(file);
    }
    if (file && fclose(file)) ok = false;
    free(pixels);
    return ok;
}

static bool Key(const char *name)
{
    static const struct { const char *name; uint32_t key; } keys[] = {
        {"undo", KDC_EDITOR_KEY_UNDO}, {"redo", KDC_EDITOR_KEY_REDO}, {"save", KDC_EDITOR_KEY_SAVE},
        {"rotate", KDC_EDITOR_KEY_ROTATE}, {"raise", KDC_EDITOR_KEY_RAISE},
        {"lower", KDC_EDITOR_KEY_LOWER}, {"back", KDC_EDITOR_KEY_BACK},
        {"submit", KDC_EDITOR_KEY_SUBMIT}, {"orbit", KDC_EDITOR_KEY_TOGGLE_ORBIT},
    };
    for (unsigned i = 0; i < sizeof(keys) / sizeof(*keys); ++i)
        if (!strcmp(name, keys[i].name)) {
            in.keys = keys[i].key; Frame(0);
            in.keys = 0; Frame(0);
            return true;
        }
    return false;
}

static const char *Run(char *line)
{
    int x, y, ox, oy;
    float px, py;
    char *rest = strchr(line, ' ');
    if (rest) *rest++ = 0;
    else rest = line + strlen(line);
    if (!strcmp(line, "press") || !strcmp(line, "point")) {
        if (!KdcEditorUiFind(rest, &px, &py)) return "no visible control has that name";
        if (px < 0 || px >= in.frame_width || py < 0 || py >= 224)
            return "that control is outside the window";
        if (*line == 'p' && line[1] == 'r') Click(px, py, KDC_EDITOR_MOUSE_PRIMARY);
        else { in.x = px; in.y = py; in.present = true; Frame(0); }
    } else if (!strcmp(line, "place") || !strcmp(line, "erase")) {
        double a, b;
        int cx, cy;
        if (sscanf(rest, "%d %d", &x, &y) != 2) return "expected a column and row";
        KdcEditorCropOrigin(&ox, &oy);
        x += ox; y += oy;
        if (x < 0 || y < 0 || x >= KDC_EDITOR_SIZE || y >= KDC_EDITOR_SIZE) return "outside the board";
        KdcEditorViewCellPoint(x, y, &a, &b);
        if (!KdcEditorViewCellAt(a, b, &cx, &cy) || cx != x || cy != y) return "that cell is hidden";
        Click((float)(a / KDC_EDITOR_UI_SCALE), (float)(b / KDC_EDITOR_UI_SCALE),
              *line == 'p' ? KDC_EDITOR_MOUSE_PRIMARY : KDC_EDITOR_MOUSE_SECONDARY);
    } else if (!strcmp(line, "type")) {
        snprintf(in.text, sizeof(in.text), "%s", rest);
        in.keyboard = true; Frame(0); in.keyboard = false;
    } else if (!strcmp(line, "key")) {
        if (!Key(rest)) return "unknown key";
    } else if (!strcmp(line, "wait")) {
        for (int i = atoi(rest); i > 0; --i) Frame(0);
    } else if (!strcmp(line, "state")) {
        int width, height;
        const char *problem = KdcEditorCheck();
        KdcEditorCropOrigin(&ox, &oy);
        KdcEditorDimensions(&width, &height);
        printf("  hole %dx%d, %s, last action: %s\n", width, height,
               problem ? problem : "playable", action);
        for (y = oy; y < oy + height; ++y)
            for (x = ox; x < ox + width; ++x)
                if (kdc_editor.cells[y][x].object)
                    printf("  cell %d %d: object 0x%02x, height %d\n", x - ox, y - oy,
                           kdc_editor.cells[y][x].object, kdc_editor.cells[y][x].height);
    } else if (!strcmp(line, "shot")) {
        if (!Shot(rest)) return "could not write the picture";
    } else return "unknown action";
    return NULL;
}

int main(int argc, char **argv)
{
    char line[1024];
    if (argc != 5) return 2;
    if (*argv[4]) {
        FILE *file = fopen(argv[4], "rb");
        size_t size = file ? fread(rom, 1, sizeof(rom), file) : 0;
        if (file) fclose(file);
        if (size != sizeof(rom)) { fprintf(stderr, "Cannot read the ROM\n"); return 2; }
    }
    if (!KdcCoursePacksSetDropinDir(argv[1])) return 2;
    KdcCoursePacksEnsureLoaded();
    in.frame_width = atoi(argv[2]);
    in.pixel_aspect = 7.0f / 6.0f;
    KdcEditorUiOpen();
    Frame(0);
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        printf("%s\n", line);
        const char *problem = Run(line);
        if (problem) {
            printf("FAIL: %s\n", problem);
            Shot(argv[3]);
            return 1;
        }
    }
    return 0;
}
