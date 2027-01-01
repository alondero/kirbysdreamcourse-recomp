/* The menu over the game without a window: every row by buttons and by pointer, what it writes,
 * and the pictures of buttons. Runs in an empty folder. */
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

#include "ingame_overlay.h"
#include "kdc_config.h"
#include "launcher_settings.h"
#include "look_offer.h"
#include "netplay_courses.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool KdcHdEnabled(void) { return false; }
bool KdcGameAudioInspect(const char *path, char *status, size_t size)
{
    snprintf(status, size, "No pack.");
    return *path != 0;
}

bool KdcGameModelsInspect(const char *path, char *status, size_t size)
{
    return KdcGameAudioInspect(path, status, size);
}

/* The menu does not open during a match, and offers no course for one. */
void KdcNetplayCoursesRefresh(void) {}
int KdcNetplayCourseCount(void) { return 0; }
bool KdcNetplayCourseGet(int index, char value[KDC_NETPLAY_COURSE_TEXT], char *label, size_t label_size)
{
    (void)index; (void)value; (void)label; (void)label_size;
    return false;
}
bool KdcNetplayCourseOffer(const char *value, KdcCourseOffer *offer, uint8_t **file, char *message, size_t message_size)
{
    (void)value; (void)offer; (void)file; (void)message; (void)message_size;
    return false;
}

static int retried, photos, replayed, states, rewound, launched, titled, quitted, changes, saves;
static int volume = 40, shader;
static bool wide, full;
static const char *no_retry;
static void Retry(void) { ++retried; }
static const char *RetryWhyNot(void) { return no_retry; }
static void Photo(void) { ++photos; }
static void Replays(void) { ++replayed; }
static void States(void) { ++states; }
static void Rewind(void) { ++rewound; }
static void Launcher(void) { ++launched; }
static void Title(void) { ++titled; }
static void Quit(void) { ++quitted; }
static bool Wide(void) { return wide; }
static void SetWide(bool on) { wide = on; }
static int Volume(void) { return volume; }
static void SetVolume(int to) { volume = to; }
static bool Full(void) { return full; }
static void SetFull(bool on) { full = on; }
static int Shaders(void) { return 3; }
static const char *ShaderName(int i) { return i == 0 ? "None" : i == 1 ? "First" : "Second"; }
static int Shader(void) { return shader; }
static void SetShader(int to) { shader = to; }
static void Changed(void) { ++changes; }
static void Save(void) { ++saves; CHECK(KdcSettingsSave(KdcSettingsSaved())); }

static uint32_t now = 1000;
static int width = 1280, height = 720, room;   /* room: the safe part, 0 for all of it */
static KdcUiPicture picture;

static void Draw(void)
{
    KdcUi ui;
    float blur, dim;
    const KdcUiBox all = {0, 0, (float)width, (float)height}, safe = {0, 0, (float)width, (float)(room ? room : height)};
    KdcUiBegin(&ui, width, height, safe, all, 1, now);
    KdcScreensDraw(&ui, &blur, &dim);
    CHECK(blur >= 0 && blur <= 1 && dim >= 0 && dim <= 1);
    (void)KdcUiEnd(&picture);
    KdcUiBox boxes[256];
    const int count = KdcUiBoxes(boxes, 256);
    for (int i = 0; i < count; ++i)
        CHECK(boxes[i].x >= -1 && boxes[i].y >= -1 && boxes[i].x + boxes[i].w <= (float)width + 1 &&
              boxes[i].y + boxes[i].h <= (float)height + 1);
}

static void Press(uint32_t button)
{
    KdcUiInput in;
    memset(&in, 0, sizeof(in));
    in.milliseconds = now += 100;
    in.seconds = 0.1f;
    in.any = in.pressed[0] = in.held[0] = button;
    KdcScreensTick(&in);
    if (KdcScreenCurrent()) Draw();
}

static bool finger;
static void Point(float x, float y, bool click, bool down)
{
    KdcUiInput in;
    memset(&in, 0, sizeof(in));
    in.milliseconds = now += 100;
    in.pointer = in.moved = true;
    in.x = x;
    in.y = y;
    in.click = click;
    in.touch = finger;
    in.down = down;
    KdcScreensTick(&in);
    if (KdcScreenCurrent()) Draw();
}

static void Open(void)
{
    if (!KdcScreenCurrent()) KdcScreenOpen(&kKdcOverlay);
    Draw();
}

static KdcOverlayView View(void) { return KdcOverlayCurrentView(); }

static void Go(int tab, const char *label)
{
    Open();
    while (View().tab != tab) Press(KDC_UI_NEXT);
    for (int i = 0; i < View().rows; ++i) {
        if (!strcmp(View().label, label)) return;
        Press(KDC_UI_DOWN);
    }
    fprintf(stderr, "No row %s on page %d\n", label, tab);
    CHECK(false);
}

static int answers, answer;
static void Answered(bool modern) { CHECK(!KdcScreenCurrent()); ++answers; answer = modern; }

/* The question about the look: no answer by accident, and one by every device. */
static void Offer(uint32_t button, bool expected)
{
    const int before = answers;
    KdcScreenOpen(&kKdcLookOffer);
    Draw();
    Press(KDC_UI_CONFIRM); /* pressed to skip the titles */
    CHECK(KdcScreenCurrent() && answers == before);
    now += 1000;
    Press(0);
    if (button == KDC_UI_DOWN) { Press(button); button = KDC_UI_CONFIRM; }
    Press(button);
    CHECK(!KdcScreenCurrent() && answers == before + 1 && answer == expected);
}

int main(void)
{
    KdcOverlayGame game = {
        .retry = Retry, .retry_why_not = RetryWhyNot, .photo = Photo, .replays = Replays, .states = States,
        .rewind = Rewind, .launcher = Launcher, .title = Title, .quit = Quit, .widescreen = Wide,
        .set_widescreen = SetWide, .volume = Volume, .set_volume = SetVolume, .fullscreen = Full,
        .set_fullscreen = SetFull, .shaders = Shaders, .shader_name = ShaderName, .shader = Shader,
        .set_shader = SetShader, .changed = Changed, .save = Save,
    };
    KdcOverlayConnect(&game);
    CHECK(!KdcScreenCurrent());

    /* Every page and row, downwards and round again, at sizes from a phone to a wide screen. */
    static const int sizes[][2] = {{1280, 720}, {1280, 800}, {3440, 1440}, {720, 1280}, {640, 448}, {3840, 2160}};
    for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); ++s) {
        width = sizes[s][0];
        height = sizes[s][1];
        Open();
        CHECK(View().tab == 0 && View().row == 0 && !strcmp(View().label, "Resume"));
        for (int t = 0; t < View().tabs; ++t) {
            CHECK(View().tab == t && View().rows > 0);
            const int rows = View().rows;
            for (int i = 0; i < rows; ++i) {
                CHECK(View().row == i && View().label && *View().label);
                Press(KDC_UI_DOWN);
            }
            CHECK(View().row == 0);
            Press(KDC_UI_NEXT);
        }
        CHECK(View().tab == 0);
        Press(KDC_UI_PREVIOUS);
        CHECK(View().tab == View().tabs - 1);
        Press(KDC_UI_BACK);
        CHECK(!KdcScreenCurrent());
    }
    width = 1280;
    height = 720;
    CHECK(!saves && !changes); /* looking changes nothing */

    /* The actions close the menu first; Title and Quit want a second press. */
    Go(0, "Resume"); Press(KDC_UI_CONFIRM); CHECK(!KdcScreenCurrent());
    no_retry = "Not now.";
    Go(0, "Retry hole"); CHECK(!View().enabled); Press(KDC_UI_CONFIRM); CHECK(KdcScreenCurrent() && !retried);
    no_retry = NULL;
    Draw(); Press(KDC_UI_CONFIRM); CHECK(!KdcScreenCurrent() && retried == 1);
    static const struct { const char *label; int *count; bool twice; } actions[] = {
        {"Photo mode", &photos, false}, {"Replays", &replayed, false}, {"Save states", &states, false},
        {"Rewind", &rewound, false}, {"Full launcher and netplay", &launched, false},
        {"Back to the title screen", &titled, true}, {"Quit game", &quitted, true},
    };
    for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i) {
        Go(0, actions[i].label);
        Press(KDC_UI_CONFIRM);
        if (actions[i].twice) {
            CHECK(KdcScreenCurrent() && *actions[i].count == 0);
            now += 5000; /* too late */
            Press(0);
            Press(KDC_UI_CONFIRM);
            CHECK(KdcScreenCurrent() && *actions[i].count == 0);
            Press(KDC_UI_CONFIRM);
        }
        CHECK(!KdcScreenCurrent() && *actions[i].count == 1);
    }

    /* Every setting: one step there changes it, one step back restores it. */
    int settings = 0;
    for (int t = 1; t < 4; ++t) {
        Open();
        while (View().tab != t) Press(KDC_UI_NEXT);
        for (int i = 0; i < View().rows; ++i) {
            while (View().row != i) Press(KDC_UI_DOWN);
            if (!strcmp(View().label, "Style") || !strcmp(View().label, "Preset") ||
                strstr(View().label, "preset")) continue; /* sets many at once; tried below */
            char before[48], moved[48];
            snprintf(before, sizeof(before), "%s", View().value);
            Press(KDC_UI_GO_RIGHT);
            snprintf(moved, sizeof(moved), "%s", View().value);
            if (!strcmp(before, moved)) { /* at the end of a slider */
                Press(KDC_UI_GO_LEFT);
                CHECK(strcmp(before, View().value));
                Press(KDC_UI_GO_RIGHT);
            } else Press(KDC_UI_GO_LEFT);
            if (strcmp(before, View().value)) {
                fprintf(stderr, "%s: %s became %s\n", View().label, before, View().value);
                CHECK(false);
            }
            ++settings;
        }
        Press(KDC_UI_MENU);
    }
    CHECK(settings > 25 && saves == 3 && changes >= 2 * settings);

    /* What is set here is what the launcher and the file hold. */
    Go(1, "Modern HUD");
    const bool modern = KdcSettingsSaved()->hud_style;
    Press(KDC_UI_CONFIRM);
    CHECK(KdcSettingsSaved()->hud_style != modern);
    Press(KDC_UI_BACK);
    char text[8192] = "";
    FILE *file = fopen("kdc-settings.ini", "r");
    CHECK(file && fread(text, 1, sizeof(text) - 1, file) > 0);
    fclose(file);
    CHECK(strstr(text, modern ? "hud_style = classic" : "hud_style = modern"));

    /* The mouse: a page, a slider to its end and back beyond its start. */
    Open();
    CHECK(View().tab == 0);
    Point(20 + 18 + 416 * 0.625f, 20 + 58 + 18, true, true);
    Point(1000, 700, false, false);
    CHECK(View().tab == 2);
    const float y = 20 + 104 + 18, start = 38 + 416 - 416 * 0.46f - 8, bar = 416 * 0.46f - 62;
    Point(start + bar * 0.5f, y, true, true);
    CHECK(volume == 50 && !strcmp(View().label, "Master volume"));
    Point(start + bar + 200, 600, false, true); /* still held, elsewhere */
    CHECK(volume == 100);
    Point(0, 600, false, true);
    CHECK(volume == 0);
    Point(start + bar, y, false, false);
    CHECK(volume == 0);
    Press(KDC_UI_BACK);

    /* The room for the menu shrinks while a slider is held, and the wheel scrolls it out of
     * sight. It lets go of the value. */
    Go(2, "Master volume");
    Point(start + bar * 0.5f, y, true, true);
    CHECK(volume == 50);
    room = 360;
    Draw();
    for (int i = 0; i < 5; ++i) {
        KdcUiInput in;
        memset(&in, 0, sizeof(in));
        in.milliseconds = now += 100;
        in.pointer = in.down = true;
        in.wheel = -1;
        KdcScreensTick(&in);
        Draw();
        Point(start + bar, y, false, true);
    }
    CHECK(volume == 50 || volume == 100);  /* the first step can still see it */
    volume = 50;
    Point(start + bar, y, false, true);
    CHECK(volume == 50);
    room = 0;
    Point(0, 0, false, false);
    volume = 0;
    Press(KDC_UI_BACK);

    /* A finger: rows act when it leaves, and it scrolls to those that do not fit. */
    finger = true;
    room = 480;                                /* five rows */
    const float fifth = y + 4 * 40;
    Open();
    Point(100, y, true, true);
    CHECK(KdcScreenCurrent());                 /* on Resume, but not yet */
    Point(100, y + 4, false, true);
    Point(100, y + 4, false, false);
    CHECK(!KdcScreenCurrent());
    const int quits = quitted;
    Open();
    Point(100, fifth, true, true);
    CHECK(View().row == 4);
    Point(100, fifth - 400, false, true);      /* up, past the end */
    Point(100, y, false, true);                /* and back where it began, less four rows */
    Point(100, fifth - 400, false, true);
    Point(100, y, false, false);               /* leaving after a swipe does nothing */
    CHECK(KdcScreenCurrent() && quitted == quits);
    for (int i = 0; i < 2; ++i) {              /* Quit is last in view now, and wants to be sure */
        CHECK(quitted == quits && KdcScreenCurrent());
        Point(100, fifth, true, true);
        CHECK(!strcmp(View().label, "Quit game"));
        Point(100, fifth, false, false);
    }
    CHECK(quitted == quits + 1 && !KdcScreenCurrent());
    room = 0;
    Go(2, "Master volume");
    Point(start + bar * 0.5f, y, true, true);
    CHECK(volume == 50);
    Point(start + bar, y + 200, false, true);
    CHECK(volume == 100);
    Point(start + bar, y + 200, false, false);
    volume = 0;
    Press(KDC_UI_BACK);

    /* Held upright, a telephone gives the menu its whole width. */
    width = 1080;
    height = 2340;
    Open();
    KdcUiBox first_box[1];
    CHECK(KdcUiBoxes(first_box, 1) > 1 && first_box[0].w > 0.9f * (float)picture.width);
    Press(KDC_UI_BACK);
    width = 1280;
    height = 720;
    finger = false;

    /* A frame in which nothing changes paints nothing. */
    Open();
    for (int i = 0; i < 20; ++i) { now += 16; Draw(); }
    CHECK(picture.changed_count == 0 && picture.pixels);
    Press(KDC_UI_DOWN);
    CHECK(picture.changed_count > 0);
    Press(KDC_UI_BACK);

    /* Held directions repeat, other buttons do not. */
    uint32_t next = 0;
    CHECK(KdcUiPresses(KDC_UI_DOWN | KDC_UI_CONFIRM, 0, 100, &next) == (KDC_UI_DOWN | KDC_UI_CONFIRM));
    CHECK(KdcUiPresses(KDC_UI_DOWN | KDC_UI_CONFIRM, KDC_UI_DOWN | KDC_UI_CONFIRM, 200, &next) == 0);
    CHECK(KdcUiPresses(KDC_UI_DOWN | KDC_UI_CONFIRM, KDC_UI_DOWN | KDC_UI_CONFIRM, 600, &next) == KDC_UI_DOWN);

    /* Buttons by what is on them. */
    static const struct { KdcPadFamily family; const char *confirm, *back; } pads[] = {
        {KDC_PAD_XBOX, "B", "A"}, {KDC_PAD_PLAYSTATION, "Circle", "Cross"}, {KDC_PAD_SWITCH, "A", "B"},
        {KDC_PAD_DECK, "B", "A"}, {KDC_PAD_KEYBOARD, "Enter", "Esc"},
    };
    for (size_t i = 0; i < sizeof(pads) / sizeof(pads[0]); ++i) {
        KdcGlyphUse(pads[i].family);
        CHECK(!strcmp(KdcGlyphText(KDC_GLYPH_CONFIRM), pads[i].confirm));
        CHECK(!strcmp(KdcGlyphText(KDC_GLYPH_BACK), pads[i].back));
        for (int g = KDC_GLYPH_CONFIRM; g < KDC_GLYPH_END; ++g) {
            CHECK(*KdcGlyphText((KdcGlyph)g));
            CHECK(KdcGlyphDraw(NULL, 0, 0, 24, pads[i].family, (KdcGlyph)g) > 0);
        }
    }
    for (int family = KDC_PAD_XBOX; family <= KDC_PAD_DECK; ++family) {
        CHECK(KdcGlyphConfirm((KdcPadFamily)family) == KDC_BUTTON_EAST);
        CHECK(KdcGlyphButton((KdcPadFamily)family, KDC_GLYPH_BACK) == KDC_BUTTON_SOUTH);
    }

    KdcLookOfferConnect(Answered);
    for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); ++s) {
        width = sizes[s][0];
        height = sizes[s][1];
        Offer(KDC_UI_CONFIRM, true);
        Offer(KDC_UI_DOWN, false);
        Offer(KDC_UI_BACK, false);
    }
    width = 1280;
    height = 720;
    KdcScreenOpen(&kKdcLookOffer);
    Draw();
    Press(0);
    now += 1000;
    Point(100, 100, true, true);               /* beside it */
    CHECK(KdcScreenCurrent());
    Point(640, 430, true, true);
    CHECK(!KdcScreenCurrent() && !answer);

    /* Messages come, stack without covering each other, and go. */
    KdcScreensReset();
    KdcToast(KDC_TOAST_GOOD, "One");
    KdcToast(KDC_TOAST_MEDAL, "Two %d", 2);
    Draw();
    now += 400;
    Draw();
    KdcUiBox boxes[8];
    CHECK(KdcUiBoxes(boxes, 8) == 2 && boxes[1].y >= boxes[0].y + boxes[0].h);
    now += 5000;
    Draw();
    CHECK(KdcUiBoxes(boxes, 8) == 0);
    puts("in-game overlay passed");
    return 0;
}
