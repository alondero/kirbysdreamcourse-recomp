/* The title, the course map and the score cards: what is read of memory and video memory made up here,
 * what moves, and that they are painted. */
#include "front_scenes.h"

#include "casual_rules.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include "practice.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum {
    WIDTH = 1280, HEIGHT = 720, CARD_NUMBER = 0x8c, MAP_KIRBY = 0xa2, MAP_SHADOW = 0xa8, MAP_BURST = 0xa3, MAP_TRAIL = 0xa5, POINTER = 0x04,
    CARD_PAGE = 0x5000, RESULT_PAGE = 0x5400, RANKING_PAGE = 0x4400, TITLE_PICTURE = 0x4000, TITLE_TEXT = 0x5800,
    DIGITS = 16, HYPHEN = 29, SPACE = 31, LETTERS = 33,
};

unsigned KdcRules(void) { return 0; }
bool KdcFlowOnInside(uint32_t pc, KdcFlowHandler with) { (void)pc; (void)with; return true; }
bool KdcFlowOn(uint32_t pc, KdcFlowHandler with) { (void)pc; (void)with; return true; }
unsigned KdcPracticeGuestGlyph(char c)
{
    if (c >= '0' && c <= '9') return (unsigned)(DIGITS + c - '0');
    if (c >= 'A' && c <= 'Z') return (unsigned)(LETTERS + c - 'A');
    return c == '-' ? HYPHEN : c == ' ' ? SPACE : 0xffff;
}

static uint8_t ram[0x20000];
static uint16_t vram[0x8000], colors[256];
static KdcFrontStyle style = {.shades = {{0x7fff, 0x5b5f, 0x421f, 0x2d1f, 0x1c17}, {0x7fff, 0x5b5f, 0x421f, 0x2d1f, 0x1c17}}};

static void Word(unsigned at, int value)
{
    ram[at] = (uint8_t)value;
    ram[at + 1] = (uint8_t)((unsigned)value >> 8);
}

static KdcFrontVideo Video(unsigned map1, unsigned map2, unsigned map3)
{
    return (KdcFrontVideo){.vram = vram, .colors = colors, .map = {(uint8_t)map1, (uint8_t)map2, (uint8_t)map3}, .light = 1};
}

static void Clear(void)
{
    memset(ram, 0, sizeof(ram));
    memset(vram, 0, sizeof(vram));
}

/* A number on a card. It is made with no sound if it was there before. */
static void Number(unsigned task, int value, int x, int y, bool sound, bool one)
{
    const unsigned at = 2 * task;
    Word(TASK_TYPE + at, CARD_NUMBER);
    Word(TASK_CLONE_NUMBER + at, 1);
    Word(TASK_WORD_B + at, value > 99 ? value / 100 : 0xa);
    Word(TASK_WORD_A + at, value > 9 ? value / 10 % 10 : 0xa);
    Word(TASK_WORD_C + at, value % 10);
    Word(TASK_WORD_H + at, x);
    Word(TASK_WORD_I + at, y);
    Word(TASK_CLONE_PARENT + at, sound);
    Word(TASK_WORD_E + at, one);
}

static KdcUi Ui(uint32_t now)
{
    KdcUi ui;
    const KdcUiBox all = {0, 0, WIDTH, HEIGHT}, middle = {160, 0, 960, HEIGHT};
    KdcUiBegin(&ui, WIDTH, HEIGHT, all, middle, 1, now);
    return ui;
}

/* Pixels that are painted, and that none is outside of the picture of the game. */
static unsigned PaintedWithin(int x0, int x1)
{
    KdcUiPicture p;
    unsigned count = 0;
    KdcUiEnd(&p);
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x) {
            const bool painted = p.pixels[y * p.width + x] != 0;
            CHECK(!painted || (x >= x0 && x < x1));
            count += painted;
        }
    return count;
}

static unsigned Painted(void) { return PaintedWithin(160, 1120); }

static void Cards(void)
{
    KdcScoreCards c, next;
    Clear();
    KdcFrontVideo v = Video(0x51, 0x59, 0x61);
    CHECK(!KdcScoreCardsCapture(ram, &v, &c));
    vram[CARD_PAGE + 2 * 32 + 17] = 0x28cf;
    vram[CARD_PAGE + 25 * 32 + 17] = 0x28cc;
    /* One pixel of the member's picture, in its lowest right corner. */
    for (unsigned plane = 0; plane < 2; ++plane) vram[0xab * 16 + 7 + 8 * plane] = 0x0101;
    Word(COURSE, 9);
    Number(3, 7, 0xb3, 0x6f, false, false);
    Number(4, 1, 0xe2, 0xa5, true, true);
    Number(5, 108, 0xd9, 0xba, true, false);
    CHECK(KdcScoreCardsCapture(ram, &v, &c));
    CHECK(c.kind == KDC_CARD_SOLO && !c.best && c.course == 9);
    CHECK(c.drawing[0].row[23] == 1 && c.drawing[0].row[22] == 0);
    CHECK(c.cell[0][0].shown && c.cell[0][0].value == 7 && c.cell[0][0].age > 100);
    CHECK(c.cell[0][7].shown && c.cell[0][7].one && c.cell[0][7].value == 1 && c.cell[0][7].age == 0);
    CHECK(c.cell[0][8].shown && c.cell[0][8].value == 108 && !c.cell[0][1].shown);
    CHECK(KdcScoreCardsCapture(ram, &v, &next));
    KdcScoreCardsStep(&c, &next);
    CHECK(next.cell[0][7].age == 1);
    KdcScoreCards half;
    KdcScoreCardsBetween(&c, &next, 0.5, &half);
    CHECK(half.cell[0][7].age == 0.5f);
    KdcUi ui = Ui(0);
    KdcScoreCardsPaint(&ui, &c, &style);
    CHECK(Painted() > 250000);

    /* The record beside it, and after a course the card that slides in. */
    vram[CARD_PAGE + 2 * 32 + 2] = 0x2ccf;
    vram[CARD_PAGE + 25 * 32 + 2] = 0x2ccc;
    Number(6, 12, 0x6a, 0x81, false, false);
    CHECK(KdcScoreCardsCapture(ram, &v, &c) && c.best && c.cell[1][5].value == 12);
    ui = Ui(1);
    KdcScoreCardsPaint(&ui, &c, &style);
    CHECK(Painted() == 960 * HEIGHT);
    v = Video(0x52, 0x59, 0x61);
    CHECK(!KdcScoreCardsCapture(ram, &v, &c));
    vram[RESULT_PAGE + 2 * 32 + 17] = 0x28cf;
    vram[RESULT_PAGE + 25 * 32 + 17] = 0x28cc;
    v.scroll_y = 56;
    CHECK(KdcScoreCardsCapture(ram, &v, &c) && c.kind == KDC_CARD_RESULT && c.below == 200);

    /* The ranking shows one on another page, with the course that is chosen there. */
    Clear();
    v = Video(0x44, 0x53, 0x40);
    vram[RANKING_PAGE + 2 * 32 + 17] = 0x28cf;
    vram[RANKING_PAGE + 25 * 32 + 17] = 0x28cc;
    for (unsigned plane = 0; plane < 2; ++plane) vram[0x5000 + 0xa0 * 16 + 8 * plane] = 0x8080;
    Word(COURSE, 5);
    Word(RECORDS_PAGE, 2);
    Word(EXTRA_COURSES, 1);
    CHECK(KdcScoreCardsCapture(ram, &v, &c) && c.kind == KDC_CARD_RANKING && c.course == 10 && !c.below);
    CHECK(c.drawing[0].row[0] == 0x80000000u);

    Clear();
    v = Video(0x51, 0x59, 0x61);
    vram[CARD_PAGE + 2 * 32 + 8] = 0x0801;
    vram[CARD_PAGE + 26 * 32 + 8] = 0x0852;
    Number(3, 4, 0x6a, 0x3f, true, false);
    Number(4, 2, 0xa9, 0xaf, true, false);
    Number(5, 31, 0xa9, 0xc2, true, false);
    CHECK(KdcScoreCardsCapture(ram, &v, &c) && c.kind == KDC_CARD_MATCH);
    CHECK(c.cell[0][0].value == 4 && c.cell[1][7].value == 2 && c.cell[1][8].value == 31);
    ui = Ui(2);
    KdcScoreCardsPaint(&ui, &c, &style);
    CHECK(Painted() > 280000);
}

/* A drawing keeps its two sides: white on dark, and on a filled sheet dark on white. */
static void Drawings(void)
{
    static uint32_t pixels[64 * 48];
    KdcDrawing d = {{0}};
    CHECK(KdcDrawingEmpty(&d));
    for (unsigned sheet = 0; sheet < 2; ++sheet) {
        for (unsigned y = 2; y < 22; ++y) d.row[y] = sheet ? 0x3ffffffcu : 0;
        for (unsigned y = 10; y < 14; ++y) d.row[y] ^= 0x0003c000u;
        KdcCanvas c = {.pixels = pixels, .width = 64, .height = 48, .stride = 64, .aspect = 1, .clip_x1 = 64, .clip_y1 = 48};
        KdcDrawingPaint(&c, &d, (KdcUiBox){0, 0, 64, 48}, 0, 1);
        const unsigned middle = pixels[24 * 64 + 32] >> 8 & 255, corner = pixels[10 * 64 + 10] >> 8 & 255, edge = pixels[24 * 64 + 1] >> 8 & 255;
        CHECK(sheet ? middle < 90 && corner > 230 && edge > 230 : middle > 230 && corner < 90 && edge < 90);
    }
}

static void Text(unsigned line, unsigned column, const char *text)
{
    for (; *text; ++text, ++column) vram[TITLE_TEXT + line * 32 + column] = (uint16_t)(0x2000 | KdcPracticeGuestGlyph(*text));
}

static void Title(void)
{
    KdcTitleScene t, next;
    Clear();
    KdcFrontVideo v = Video(0x40, 0x48, 0x58);
    CHECK(!KdcTitleCapture(ram, &v, &t));
    vram[TITLE_TEXT + 23 * 32 + 4] = 0x24df;
    for (unsigned row = 3; row < 8; ++row) for (unsigned x = 7; x < 24; ++x) vram[TITLE_PICTURE + row * 32 + x] = 0x0c10;
    /* One block of letters in the first color of the word. */
    for (unsigned line = 0; line < 8; ++line) vram[0x10 * 16 + line] = 0xff00;
    CHECK(KdcTitleCapture(ram, &v, &t) && !t.menu && t.count == 0);
    CHECK(KdcTitleLogo(&v));
    Text(9, 11, "1PLAY GAME");
    Text(11, 11, "1P VS CPU");
    Word(TASK_TYPE + 6, POINTER);
    Word(TASK_SCREEN_Y + 6, 11 * 8 + 6);
    CHECK(KdcTitleCapture(ram, &v, &next) && next.menu && next.count == 2 && next.chosen == 1);
    CHECK(!strcmp(next.row[0].text, "1PLAY GAME") && !strcmp(next.row[1].text, "1P VS CPU") && next.row[1].line == 11);
    KdcTitleStep(&t, &next);
    CHECK(next.age == 1 && next.menu_share > 0 && next.menu_share < 0.1f);
    /* On its way aside the plaque is wider than a picture of square pixels, and stays within it; with its
     * letters or before they came. */
    for (unsigned i = 0; i < 2; ++i) {
        KdcTitleScene moving = next;
        moving.age = i ? 200 : 30;
        KdcUi between;
        KdcUiBegin(&between, WIDTH, HEIGHT, (KdcUiBox){0, 0, WIDTH, HEIGHT}, (KdcUiBox){228, 0, 824, HEIGHT}, 1, 5 + i);
        KdcTitlePaint(&between, &moving, &style);
        CHECK(PaintedWithin(228, 1052) == 824 * HEIGHT);
    }
    for (unsigned i = 0; i < 90; ++i) { t = next; KdcTitleCapture(ram, &v, &next); KdcTitleStep(&t, &next); }
    CHECK(next.menu_share == 1 && next.pointer == 1);
    KdcUi ui = Ui(3);
    KdcTitlePaint(&ui, &next, &style);
    CHECK(Painted() == 960 * HEIGHT);
    KdcTitleGone();
    /* What is no text is left to the game. */
    vram[TITLE_TEXT + 13 * 32 + 11] = 0x2003;
    CHECK(!KdcTitleCapture(ram, &v, &t));
}

static void MapTask(unsigned task, unsigned type, int picture, int x, int y)
{
    Word(TASK_TYPE + 2 * task, (int)type);
    Word(TASK_ANIMATION + 2 * task, picture);
    Word(TASK_SCREEN_X + 2 * task, x);
    Word(TASK_SCREEN_Y + 2 * task, y);
}

static void Map(void)
{
    enum { KEY = 0xffff00ff, OTHER = 0xff123456, SIDE = 64 };
    KdcCourseMap m, next;
    Clear();
    KdcFrontVideo v = Video(0x52, 0x59, 0x61);
    CHECK(!KdcCourseMapCapture(ram, &v, &m));
    v = Video(0x51, 0x59, 0x61);
    Word(COURSE_MAP_COURSE, 3);
    Word(COURSE_MAP_FURTHEST, 5);
    Word(COURSE_MEDALS + 2, 3);
    Word(COURSE_MEDALS + 2 * 8, 2);
    Word(LIVES, 4);
    Word(SCREEN_LEFT, 152);
    Word(SCREEN_TOP, 336);
    MapTask(4, MAP_KIRBY, 0xd, 0x80, 0x70);
    MapTask(5, MAP_SHADOW, 0, 0x80, 0x70);
    MapTask(6, MAP_TRAIL, 0, 252, 400);
    CHECK(KdcCourseMapCapture(ram, &v, &m));
    CHECK(m.course == 3 && m.furthest == 5 && m.lives == 4 && m.medal[1] == 3 && m.medal[0] == 0 && !m.extra);
    CHECK(m.pose == KDC_MAP_ON_STAR && m.shadow && m.burst < 0);
    CHECK(m.star[6].shown && m.star[6].x == 100 && m.star[6].y == 64);
    Word(EXTRA_COURSES, 1);
    MapTask(4, MAP_KIRBY, 7, 0x80, 0x70);
    MapTask(7, MAP_BURST, 0, 0x80, 0x70);
    CHECK(KdcCourseMapCapture(ram, &v, &next) && next.extra && next.medal[0] == 2 && next.pose == KDC_MAP_FLAT && next.burst == 0);
    next.panel = true;
    KdcCourseMapStep(&m, &next);
    CHECK(next.squash > 0.3f && next.age == 1);
    /* The panel needs a moment to come up. */
    for (unsigned i = 0; i < 60; ++i) { m = next; KdcCourseMapCapture(ram, &v, &next); next.panel = true; KdcCourseMapStep(&m, &next); }
    CHECK(next.burst == 60 && fabsf(next.squash) < 0.01f);
    KdcUi ui = Ui(4);
    KdcCourseMapPaint(&ui, &next, &style);
    CHECK(Painted() > 60000);
    /* The sky comes where the color is, and nowhere else. */
    static uint32_t pixels[SIDE * SIDE];
    for (unsigned extra = 0; extra < 2; ++extra) {
        for (unsigned i = 0; i < SIDE * SIDE; ++i) pixels[i] = i % 3 ? KEY : OTHER;
        next.extra = extra != 0;
        KdcCourseMapSky((uint8_t *)pixels, SIDE * sizeof(*pixels), SIDE, SIDE, KEY, &next, 100.5);
        for (unsigned i = 0; i < SIDE * SIDE; ++i) CHECK((pixels[i] == OTHER) == (i % 3 == 0) && pixels[i] != KEY && pixels[i] >> 24 == 255);
    }
}

int main(void)
{
    Cards();
    Drawings();
    Title();
    Map();
    return 0;
}
