/* The character screen without the game: buttons, two pads, the pointer, what it writes, and
 * what it says about each character. Runs in an empty folder. */
#include "character_select.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

unsigned KdcRules(void) { return 0; }
bool KdcFlowOnInside(uint32_t pc, KdcFlowHandler with) { (void)pc; (void)with; return true; }
bool KdcFlowOn(uint32_t pc, KdcFlowHandler with) { (void)pc; (void)with; return true; }

static uint32_t now = 1000;
static int width = 1280, height = 720, taken_over;
static bool pads;
static KdcUiPicture picture;
static KdcUiBox boxes[16];
static int box_count;
static float unit;

static bool Pads(void) { return pads; }
static void Chosen(void) { ++taken_over; }

static void Draw(void)
{
    KdcUi ui;
    float blur, dim;
    const KdcUiBox all = {0, 0, (float)width, (float)height};
    KdcUiBegin(&ui, width, height, all, all, 1, now);
    unit = ui.unit; /* a very large window has a smaller layer */
    KdcScreensDraw(&ui, &blur, &dim);
    (void)KdcUiEnd(&picture);
    box_count = KdcUiBoxes(boxes, 16);
    for (int i = 0; i < box_count && i < 16; ++i)
        CHECK(boxes[i].x >= -1 && boxes[i].y >= -1 && boxes[i].x + boxes[i].w <= (float)width + 1 &&
              boxes[i].y + boxes[i].h <= (float)height + 1);
}

static void Press2(uint32_t one, uint32_t two)
{
    KdcUiInput in;
    memset(&in, 0, sizeof(in));
    in.milliseconds = now += 100;
    in.pressed[0] = one;
    in.pressed[1] = two;
    in.any = one | two;
    KdcScreensTick(&in);
    if (KdcScreenCurrent()) Draw();
}
static void Press(uint32_t button) { Press2(button, 0); }

static void Click(float x, float y)
{
    KdcUiInput in;
    memset(&in, 0, sizeof(in));
    in.milliseconds = now += 100;
    in.pointer = in.click = in.down = true;
    in.x = x;
    in.y = y;
    KdcScreensTick(&in);
    if (KdcScreenCurrent()) Draw();
}

static void Open(KdcCastMode mode, int seat)
{
    taken_over = 0;
    const KdcCast cast = {.mode = mode, .seat = seat, .cpu = mode == KDC_CAST_CPU ? "hard" : NULL, .second_pad = Pads, .chosen = Chosen};
    KdcCharacterSelectOpen(&cast);
    Draw();
}

static void Leave(void)
{
    for (int i = 0; i < 10 && KdcScreenCurrent(); ++i) Press(0);
    CHECK(!KdcScreenCurrent() && taken_over == 1);
}

static KdcCastView View(void) { return KdcCharacterSelectView(); }
static const KdcSettings *Now(void) { return KdcSettingsCurrent(); }

static void Start(int one, int two)
{
    KdcSettings s = *KdcSettingsSaved();
    s.characters = 1;
    s.character[0] = one;
    s.character[1] = two;
    s.player_colors = 0;
    CHECK(KdcSettingsSave(&s));
}

static void Buttons(void)
{
    /* Like the game's own screens: the right-hand button confirms and the lower one goes back. */
    static const struct { KdcPadFamily family; const char *confirm, *back; } pads[] = {
        {KDC_PAD_XBOX, "B", "A"}, {KDC_PAD_PLAYSTATION, "Circle", "Cross"},
        {KDC_PAD_SWITCH, "A", "B"}, {KDC_PAD_DECK, "B", "A"},
    };
    for (size_t i = 0; i < sizeof(pads) / sizeof(pads[0]); ++i) {
        const KdcPadFamily family = pads[i].family;
        CHECK(KdcGlyphConfirm(family) == KDC_BUTTON_EAST);
        CHECK(KdcGlyphButton(family, KDC_GLYPH_CONFIRM) == KDC_BUTTON_EAST);
        CHECK(KdcGlyphButton(family, KDC_GLYPH_BACK) == KDC_BUTTON_SOUTH);
        KdcGlyphUse(family);
        CHECK(!strcmp(KdcGlyphText(KDC_GLYPH_CONFIRM), pads[i].confirm));
        CHECK(!strcmp(KdcGlyphText(KDC_GLYPH_BACK), pads[i].back));
    }
}

static void Words(void)
{
    /* What the bars say is what the ball does. */
    CHECK(KdcCharacterTrait(KDC_CHARACTER_KORBY, KDC_TRAIT_POWER) == 12);
    CHECK(KdcCharacterTrait(KDC_CHARACTER_KORBY, KDC_TRAIT_BOUNCE) == -30);
    CHECK(KdcCharacterTrait(KDC_CHARACTER_KURVY, KDC_TRAIT_CURVE) == 25);
    CHECK(KdcCharacterTrait(KDC_CHARACTER_KURVY, KDC_TRAIT_ROLL) == -13);
    CHECK(KdcCharacterTrait(KDC_CHARACTER_KIPPY, KDC_TRAIT_ROLL) == 28);
    for (int t = 0; t < KDC_TRAITS; ++t) CHECK(KdcCharacterTrait(KDC_CHARACTER_KIRBY, (KdcTrait)t) == 0);
    for (unsigned a = 0; a < KDC_CHARACTER_COUNT; ++a)
        for (unsigned b = 0; b < a; ++b) CHECK(strcmp(KdcCharacterLine(a), KdcCharacterLine(b)));
}

static void Colors(void)
{
    KdcSettings s = *KdcSettingsSaved();
    s.player_colors = 0;
    s.look[0].color = KDC_COLOR_NAVY; /* chosen once, and switched off since */
    KdcPlayerLook look[2];
    uint16_t one[KDC_SHADES], two[KDC_SHADES];
    /* Nothing differs from the original while the rule is off, or with Kirby. */
    KdcCharacterLooks(&s, false, (const unsigned[]){1, 2}, look);
    CHECK(look[0].color == KDC_COLOR_ORIGINAL && look[1].color == KDC_COLOR_ORIGINAL);
    KdcCharacterLooks(&s, true, (const unsigned[]){0, 0}, look);
    CHECK(look[0].color == KDC_COLOR_ORIGINAL && look[1].color == KDC_COLOR_ORIGINAL);
    /* Any two can be told apart. */
    for (unsigned a = 0; a < KDC_CHARACTER_COUNT; ++a)
        for (unsigned b = 0; b < KDC_CHARACTER_COUNT; ++b) {
            KdcCharacterLooks(&s, true, (const unsigned[]){a, b}, look);
            KdcCosmeticsShades(0, &look[0], one);
            KdcCosmeticsShades(1, &look[1], two);
            CHECK(memcmp(one, two, sizeof(one)));
        }
    s.player_colors = 1;
    KdcCharacterLooks(&s, true, (const unsigned[]){2, 2}, look);
    CHECK(look[0].color == KDC_COLOR_NAVY);
}

static void Solo(void)
{
    Start(KDC_CHARACTER_KIRBY, KDC_CHARACTER_KURVY);
    Open(KDC_CAST_SOLO, 0);
    CHECK(View().seats == 1 && View().character[0] == 0);
    Press(KDC_UI_GO_LEFT);
    CHECK(View().character[0] == KDC_CHARACTER_KIPPY);
    Press(KDC_UI_GO_RIGHT);
    Press(KDC_UI_GO_RIGHT);
    CHECK(View().character[0] == KDC_CHARACTER_KORBY);
    Press(KDC_UI_CONFIRM);
    CHECK(View().ready[0]);
    Press(KDC_UI_GO_RIGHT);      /* settled */
    CHECK(View().character[0] == KDC_CHARACTER_KORBY);
    Press(KDC_UI_BACK);          /* and taken back */
    CHECK(!View().ready[0]);
    Press(KDC_UI_DOWN);
    CHECK(View().color[0] == KDC_COLOR_PINK);
    Press(KDC_UI_CONFIRM);
    Leave();
    CHECK(Now()->character[0] == KDC_CHARACTER_KORBY && Now()->character[1] == KDC_CHARACTER_KURVY);
    CHECK(Now()->player_colors && Now()->look[0].color == KDC_COLOR_PINK && Now()->look[1].color == KDC_COLOR_ORIGINAL);
    /* Remembered, by the file too. */
    KdcSettingsForget();
    Open(KDC_CAST_SOLO, 0);
    CHECK(View().character[0] == KDC_CHARACTER_KORBY && View().color[0] == KDC_COLOR_PINK);
    Press(KDC_UI_UP);
    Press(KDC_UI_CONFIRM);
    Leave();
    CHECK(!Now()->player_colors);
}

static void Together(void)
{
    /* Two pads at the same time. */
    pads = true;
    Start(0, 0);
    Open(KDC_CAST_VERSUS, 0);
    CHECK(View().seats == 2);
    Press2(KDC_UI_GO_RIGHT, KDC_UI_GO_LEFT);
    CHECK(View().character[0] == KDC_CHARACTER_KORBY && View().character[1] == KDC_CHARACTER_KIPPY);
    Press2(0, KDC_UI_CONFIRM);
    CHECK(View().ready[1] && !View().ready[0]);
    Press2(KDC_UI_GO_RIGHT, KDC_UI_GO_RIGHT);
    CHECK(View().character[0] == KDC_CHARACTER_KURVY && View().character[1] == KDC_CHARACTER_KIPPY);
    Press2(KDC_UI_CONFIRM, 0);
    CHECK(View().ready[0] && KdcScreenCurrent());
    Press2(0, KDC_UI_BACK);
    CHECK(!View().ready[1] && View().ready[0]);
    Press2(0, KDC_UI_CONFIRM);
    Leave();
    CHECK(Now()->character[0] == KDC_CHARACTER_KURVY && Now()->character[1] == KDC_CHARACTER_KIPPY);

    /* The same color is not to be had twice. */
    Start(0, 0);
    Open(KDC_CAST_VERSUS, 0);
    for (int i = 0; i < 24; ++i) {
        Press2(i & 1 ? KDC_UI_DOWN : 0, i % 3 ? KDC_UI_UP : KDC_UI_GO_RIGHT);
        KdcSettings s = *KdcSettingsSaved();
        KdcPlayerLook look[2];
        uint16_t one[KDC_SHADES], two[KDC_SHADES];
        s.player_colors = 1;
        s.look[0].color = View().color[0];
        s.look[1].color = View().color[1];
        KdcCharacterLooks(&s, true, (const unsigned[]){(unsigned)View().character[0], (unsigned)View().character[1]}, look);
        KdcCosmeticsShades(0, &look[0], one);
        KdcCosmeticsShades(1, &look[1], two);
        CHECK(memcmp(one, two, sizeof(one)));
    }
    Press2(KDC_UI_CONFIRM, KDC_UI_CONFIRM);
    Leave();

    /* One pad: one after the other, and back. */
    pads = false;
    for (int mode = KDC_CAST_VERSUS; mode <= KDC_CAST_CPU; ++mode) {
        Start(0, 0);
        Open((KdcCastMode)mode, 0);
        CHECK(View().focus == 0);
        Press(KDC_UI_GO_RIGHT);
        Press(KDC_UI_CONFIRM);
        CHECK(View().focus == 1 || (Press(0), View().focus == 1));
        Press(KDC_UI_GO_LEFT);
        CHECK(View().character[0] == KDC_CHARACTER_KORBY && View().character[1] == KDC_CHARACTER_KIPPY);
        Press(KDC_UI_BACK);
        CHECK(View().focus == 0 && !View().ready[0]);
        Press(KDC_UI_CONFIRM);
        Press(0);
        Press(KDC_UI_MENU);
        Leave();
        CHECK(Now()->character[0] == KDC_CHARACTER_KORBY && Now()->character[1] == KDC_CHARACTER_KIPPY);
    }
}

static void Online(void)
{
    Start(1, 2);
    for (int seat = 0; seat < 2; ++seat) {
        Open(KDC_CAST_ONLINE, seat);
        CHECK(View().seats == 1 && View().focus == seat);
        Press(KDC_UI_GO_RIGHT);
        Press(KDC_UI_CONFIRM);
        Leave();
    }
    CHECK(Now()->character[0] == 2 && Now()->character[1] == 3);
}

/* With a mouse or a finger: the places are found where they are drawn. */
static void Pointer(void)
{
    Start(0, 0);
    Open(KDC_CAST_CPU, 0);
    KdcUiBox card[2];
    int cards = 0;
    for (int i = 0; i < box_count; ++i)
        if (fabsf(boxes[i].w - 408 * unit) < 1 && fabsf(boxes[i].h - 560 * unit) < 1 && cards < 2) card[cards++] = boxes[i];
    CHECK(cards == 2);
#define AT_CARD(i, px, py) card[i].x + (px) * unit, card[i].y + (py) * unit
    Click(AT_CARD(1, 68 + 70 * 2 + 31, 240));  /* the third chip */
    CHECK(View().character[1] == KDC_CHARACTER_KURVY && View().character[0] == 0);
    Click(AT_CARD(0, 370, 122));               /* the arrow */
    CHECK(View().character[0] == KDC_CHARACTER_KORBY);
    Click(AT_CARD(0, 26 + 36 * 4 + 16, 472));  /* a color */
    CHECK(View().color[0] == KDC_COLOR_NAVY);
    Click(AT_CARD(1, 26 + 36 * 4 + 16, 472));  /* that one is gone */
    CHECK(View().color[1] != KDC_COLOR_NAVY);
    Click(AT_CARD(1, 200, 520));
    CHECK(View().ready[1] && !View().ready[0]);
    Click(AT_CARD(0, 200, 520));
    Leave();
    CHECK(Now()->character[1] == KDC_CHARACTER_KURVY && Now()->look[0].color == KDC_COLOR_NAVY);
}

int main(void)
{
    Buttons();
    Words();
    Colors();
    static const int windows[][2] = {{1280, 720}, {960, 720}, {1280, 800}, {3440, 1440}, {1080, 2400}, {640, 480}};
    for (size_t i = 0; i < sizeof(windows) / sizeof(windows[0]); ++i) {
        width = windows[i][0];
        height = windows[i][1];
        Solo();
        Together();
        Online();
        Pointer();
    }
    puts("character screen passed");
    return 0;
}
