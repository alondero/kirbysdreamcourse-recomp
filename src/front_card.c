/* The score cards: after a hole, after a course, of a match, and both cards of a game that is over.
 * front_scenes.h, docs/front-scenes.md. */
#include "front_scenes.h"

#include "course_view.h"
#include "decomp_scene_memory.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum {
    TASKS = 64, TASK_SCORE_NUMBER = 0x8c, BLANK_DIGIT = 0xa,
    /* Words of ScoreNumberTask in src/decomp_score_card.c. */
    NUMBER_ONES = TASK_WORD_C, NUMBER_TENS = TASK_WORD_A, NUMBER_HUNDREDS = TASK_WORD_B, NUMBER_X = TASK_WORD_H,
    NUMBER_Y = TASK_WORD_I, NUMBER_SHOWN = TASK_CLONE_NUMBER, NUMBER_SOUND = TASK_CLONE_PARENT, NUMBER_HAS_MARK = TASK_WORD_E,
    /* Background 1: where it is after a hole, and after a course, when the card has the page below. */
    MAP_AFTER_HOLE = 0x51, MAP_AFTER_COURSE = 0x52, MAP_OF_RANKING = 0x44, CARD_PAGE = 0x5000, RESULT_PAGE = 0x5400, RANKING_PAGE = 0x4400, PAGE_LINES = 256,
    /* Entries of the maps of the cards that no other scene has in these places. */
    SOLO_COLUMN = 17, BEST_COLUMN = 2, SOLO_TOP = 2, SOLO_BOTTOM = 25, SOLO_TOP_TILE = 0x28cf, SOLO_BOTTOM_TILE = 0x28cc,
    BEST_TOP_TILE = 0x2ccf, BEST_BOTTOM_TILE = 0x2ccc,
    MATCH_COLUMN = 8, MATCH_TOP = 2, MATCH_BOTTOM = 26, MATCH_TOP_TILE = 0x0801, MATCH_BOTTOM_TILE = 0x0852,
    /* Member pictures: characters of background 1, four bit planes. */
    MEMBER_TILES = 0x0a0, BEST_TILES = 0x0b0, RANKING_TILES = 0x5000, TILE_WORDS = 16, PLANES = 4, INK = 15,
    /* Places of the numbers: docs/score-cards.md. */
    ROWS = 4, SOLO_FIRST_Y = 0x6f, SOLO_STEP_Y = 0x12, SOLO_TOTAL_Y = 0xba, SOLO_HALF_X = 0xcb, BEST_HALF_X = 0x53,
    SOLO_SPLIT_X = 0x80, MATCH_FIRST_Y = 0x3f, MATCH_STEP_Y = 0x10, MATCH_TOTAL_Y = 0xc2, MATCH_SPLIT_X = 0x89,
    NORMAL_COURSES = 8, MATCH_COURSES = 4, LONG_AGO = 1000,
};

static uint16_t Entry(const KdcFrontVideo *v, unsigned page, unsigned column, unsigned row) { return v->vram[page + row * 32 + column]; }

static int Number(const uint8_t *ram, unsigned slot)
{
    static const unsigned place[3] = {NUMBER_HUNDREDS, NUMBER_TENS, NUMBER_ONES};
    int value = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned digit = KdcReadWord(ram, place[i] + slot);
        value = value * 10 + (digit < BLANK_DIGIT ? (int)digit : 0);
    }
    return value;
}

/* The cell that has its last digit here, or NULL. */
static KdcCardCell *CellAt(KdcScoreCards *cards, int x, int y)
{
    const bool match = cards->kind == KDC_CARD_MATCH || cards->kind == KDC_CARD_MATCH_RESULT;
    if (match) {
        KdcCardCell *side = cards->cell[x >= MATCH_SPLIT_X];
        if (y >= MATCH_TOTAL_Y) return &side[KDC_CARD_HOLES];
        const int row = (y - MATCH_FIRST_Y) / MATCH_STEP_Y;
        return y >= MATCH_FIRST_Y && row < KDC_CARD_HOLES ? &side[row] : NULL;
    }
    KdcCardCell *side = cards->cell[x < SOLO_SPLIT_X];
    if (y >= SOLO_TOTAL_Y) return &side[KDC_CARD_HOLES];
    const int row = (y - SOLO_FIRST_Y) / SOLO_STEP_Y, half = x >= (x < SOLO_SPLIT_X ? BEST_HALF_X : SOLO_HALF_X);
    return y >= SOLO_FIRST_Y && row < ROWS ? &side[row + half * ROWS] : NULL;
}

bool KdcScoreCardsCapture(const uint8_t *ram, const KdcFrontVideo *v, KdcScoreCards *out)
{
    memset(out, 0, sizeof(*out));
    if (v->map[0] != MAP_AFTER_HOLE && v->map[0] != MAP_AFTER_COURSE && v->map[0] != MAP_OF_RANKING) return false;
    const bool result = v->map[0] == MAP_AFTER_COURSE, ranking = v->map[0] == MAP_OF_RANKING;
    const unsigned page = result ? RESULT_PAGE : ranking ? RANKING_PAGE : CARD_PAGE;
    if (Entry(v, page, SOLO_COLUMN, SOLO_TOP) == SOLO_TOP_TILE && Entry(v, page, SOLO_COLUMN, SOLO_BOTTOM) == SOLO_BOTTOM_TILE)
        out->kind = result ? KDC_CARD_RESULT : ranking ? KDC_CARD_RANKING : KDC_CARD_SOLO;
    else if (!ranking && Entry(v, page, MATCH_COLUMN, MATCH_TOP) == MATCH_TOP_TILE && Entry(v, page, MATCH_COLUMN, MATCH_BOTTOM) == MATCH_BOTTOM_TILE)
        out->kind = result ? KDC_CARD_MATCH_RESULT : KDC_CARD_MATCH;
    else return false;
    out->best = out->kind == KDC_CARD_SOLO && Entry(v, page, BEST_COLUMN, SOLO_TOP) == BEST_TOP_TILE &&
                Entry(v, page, BEST_COLUMN, SOLO_BOTTOM) == BEST_BOTTOM_TILE;
    out->light = v->light;
    out->below = result ? (float)(PAGE_LINES - (v->scroll_y & (2 * PAGE_LINES - 1))) : 0;
    out->course = ranking ? (KdcReadWord(ram, RECORDS_PAGE) & (NORMAL_COURSES - 1)) + (KdcReadWord(ram, EXTRA_COURSES) ? NORMAL_COURSES : 0) : KdcReadWord(ram, COURSE);
    if (out->kind != KDC_CARD_MATCH && out->kind != KDC_CARD_MATCH_RESULT) {
        KdcDrawingRead(v->vram, (ranking ? RANKING_TILES : 0) + MEMBER_TILES * TILE_WORDS, PLANES, INK, &out->drawing[0]);
        if (out->best) KdcDrawingRead(v->vram, BEST_TILES * TILE_WORDS, PLANES, INK, &out->drawing[1]);
    }
    for (unsigned slot = 0; slot < 2 * TASKS; slot += 2) {
        if (KdcReadWord(ram, TASK_TYPE + slot) != TASK_SCORE_NUMBER || !KdcReadWord(ram, NUMBER_SHOWN + slot)) continue;
        KdcCardCell *cell = CellAt(out, (int16_t)KdcReadWord(ram, NUMBER_X + slot), (int16_t)KdcReadWord(ram, NUMBER_Y + slot));
        if (!cell) continue;
        cell->shown = true;
        cell->value = (int16_t)Number(ram, slot);
        cell->one = KdcReadWord(ram, NUMBER_HAS_MARK + slot) != 0;
        /* One without a sound was there from the start. */
        cell->age = KdcReadWord(ram, NUMBER_SOUND + slot) ? 0 : LONG_AGO;
    }
    return true;
}

void KdcScoreCardsStep(const KdcScoreCards *before, KdcScoreCards *now)
{
    if (before->kind != now->kind) return;
    for (unsigned side = 0; side < KDC_CARD_SIDES; ++side)
        for (unsigned i = 0; i < KDC_CARD_CELLS; ++i) {
            const KdcCardCell *was = &before->cell[side][i];
            KdcCardCell *is = &now->cell[side][i];
            if (was->shown && is->shown) is->age = fminf(was->age + 1, LONG_AGO);
        }
}

void KdcScoreCardsBetween(const KdcScoreCards *from, const KdcScoreCards *to, double alpha, KdcScoreCards *out)
{
    const float t = (float)alpha;
    *out = *to;
    if (!from->kind || from->kind != to->kind) return;
    out->light = from->light + (to->light - from->light) * t;
    if (fabsf(from->below - to->below) < 32) out->below = from->below + (to->below - from->below) * t;
    for (unsigned side = 0; side < KDC_CARD_SIDES; ++side)
        for (unsigned i = 0; i < KDC_CARD_CELLS; ++i)
            if (from->cell[side][i].shown && to->cell[side][i].age < LONG_AGO) out->cell[side][i].age = from->cell[side][i].age + (to->cell[side][i].age - from->cell[side][i].age) * t;
}

/* ---- Painting ------------------------------------------------------------------------ */

/* Sizes in the units of a picture 720 high. */
#define CARD_WIDE 424.0f
#define CARD_HIGH 648.0f
#define MATCH_WIDE 500.0f
#define AROUND 44.0f                /* for its shadow */
#define POP_FRAMES 22.0f

typedef struct { uint32_t edge_top, edge_bottom, paper_top, paper_bottom, band_top, band_bottom, ink, badge_top, badge_bottom, cell_top, cell_bottom, name_top, name_bottom; } Theme;

static const Theme kMine = {0xffffa9cb, 0xfff66a9f, 0xfffffcfd, 0xffffeef5, 0xffff8fb9, 0xfff4649b, 0xff5b2a63, 0xffb58cf5, 0xff8a5be0, 0xffffffff, 0xfffff5fa, 0xff7fe3bd, 0xff45c697};
static const Theme kBest = {0xffffd98a, 0xfff0a040, 0xfffffdf6, 0xfffff2dc, 0xffffc25a, 0xfff09030, 0xff6a3a18, 0xffffbf5e, 0xfff08c34, 0xffffffff, 0xfffffaf0, 0xffffd27a, 0xfff4ac44};
static const Theme kMatch = {0xffc3a4ff, 0xff8f63ea, 0xfffdfcff, 0xfff0ebff, 0xffa67df8, 0xff7d50dd, 0xff43286e, 0xffb58cf5, 0xff8a5be0, 0xffffffff, 0xfff7f4ff, 0, 0};
/* A match: pink on the left, gold on the right. */
static const uint32_t kPlayers[2][4] = {{0xffff94bd, 0xfff4649b, 0xffffe6f0, 0xffffd6e6}, {0xffffcc62, 0xfff0a030, 0xfffff4da, 0xffffeabd}};

typedef struct {
    float x, y, unit, light;        /* pixels: its upper left corner; of a unit */
    uint8_t kind, best, one[KDC_CARD_SIDES];      /* one: a bit for each hole */
    uint8_t shown[KDC_CARD_SIDES + 1];
    uint16_t course;
    uint8_t total;
    KdcDrawing drawing;
} CardContext;
typedef struct { float x, y, size, light, age; int16_t value; uint8_t one, total; uint32_t ink, rim; } NumberContext;

typedef struct { float x, y, w, h, unit, light, share; uint8_t gold; } FieldContext;

/* Darkens as the game fades. */
/* Behind the cards where the game has flashing paper, or nothing: large stars, tone on tone. */
static void PaintField(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    enum { ACROSS = 9, DOWN = 5 };
    const FieldContext *k = context;
    const float u = k->unit, l = k->light;
    const uint32_t top = k->gold ? 0xff5d79e8 : 0xff8f6df0, bottom = k->gold ? 0xffa9a4ff : 0xffff9cc8;
    KdcCanvas on = *c;
    on.fade = 1 - (1 - c->fade) * k->share;
    KdcCanvasRect(&on, k->x - 1, k->y - 1, k->w + 2, k->h + 2, 0, KdcFrontLit(top, l), KdcFrontLit(bottom, l));
    for (int row = 0; row < DOWN; ++row)
        for (int column = 0; column < ACROSS; ++column) {
            const float x = k->x + k->w / 2 + 190 * u * ((float)column - ACROSS / 2 + (row & 1 ? 0.5f : 0)), y = k->y + (40 + 160 * (float)row) * u;
            const float r = (row + column) % 3 ? 62 * u : 84 * u, turn = 0.35f * (float)((row * 5 + column * 3) % 7 - 3);
            /* Of one color, so that its parts can overlap. */
            const uint32_t paper = KdcCanvasMix(top, bottom, fmaxf(0, fminf(1, (y - k->y) / k->h))), color = KdcFrontLit(KdcCanvasMix(paper, 0xffffffff, (row + 2 * column) % 3 ? 0.10f : 0.19f), l);
            for (unsigned i = 0; i < 5; ++i) {
                const float a = turn + 1.256637f * (float)i, in = 0.60f * r, left = a - 1.05f, right = a + 1.05f;
                KdcCanvasTriangle(&on, x + r * sinf(a), y - r * cosf(a), x + in * sinf(left), y - in * cosf(left), x + in * sinf(right), y - in * cosf(right), color);
            }
            KdcCanvasEllipse(&on, x, y, 0.5f * r, 0.5f * r, 0, color, color);
        }
    KdcCanvasSoftEllipse(&on, k->x + k->w / 2, k->y + k->h / 2, 0.62f * k->w, 0.7f * k->h, 0, KdcFrontLit(0x40ffffff, l));
}

static void CourseName(unsigned course, bool match, char *out, size_t size)
{
    static const char *const names[MATCH_COURSES] = {"Whispy Woods Course", "Shine & Bright Course", "Kracko Course", "Gordo Course"};
    if (match) snprintf(out, size, "%s", names[course % MATCH_COURSES]);
    else snprintf(out, size, "%s %u", course < NORMAL_COURSES ? "Course" : "Extra", course % NORMAL_COURSES + 1);
}

/* The sheet with its rim, its band for the heading, and a pattern of dots on that. */
static void PaintSheet(KdcCanvas *c, const CardContext *k, const Theme *t, float w, const char *heading)
{
    const float u = k->unit, l = k->light, x = k->x, y = k->y, h = CARD_HIGH * u;
    KdcCanvasShadow(c, x + 4 * u, y + 14 * u, w - 8 * u, h - 6 * u, 40 * u, 26 * u, KdcFrontLit(0x70180c30, l));
    KdcCanvasRect(c, x, y, w, h, 42 * u, KdcFrontLit(t->edge_top, l), KdcFrontLit(t->edge_bottom, l));
    KdcCanvasFrame(c, x + 1.5f * u, y + 1.5f * u, w - 3 * u, h - 3 * u, 41 * u, 3 * u, KdcFrontLit(0x90ffffff, l));
    KdcCanvasRect(c, x + 11 * u, y + 84 * u, w - 22 * u, h - 95 * u, 32 * u, KdcFrontLit(t->paper_top, l), KdcFrontLit(t->paper_bottom, l));
    for (unsigned i = 0; i < 26; ++i) {
        const float dx = 22 + 32 * (float)(i % 13) + (i >= 13 ? 16 : 0), dy = i >= 13 ? 56 : 24;
        if (dx * u < w - 20 * u) KdcCanvasEllipse(c, x + dx * u, y + dy * u, 5 * u, 5 * u, 0, KdcFrontLit(0x26ffffff, l), KdcFrontLit(0x26ffffff, l));
    }
    KdcFrontLettersCentered(c, x + w / 2, y + 17 * u, 47 * u, 4.5f * u, heading, KdcFrontLit(0xffffffff, l), KdcFrontLit(KdcCanvasMix(t->ink, t->band_bottom, 0.25f), l));
}

static void PaintPill(KdcCanvas *c, float x, float y, float w, float h, float r, float u, float l, uint32_t top, uint32_t bottom)
{
    KdcCanvasRect(c, x, y + 3 * u, w, h, r, KdcFrontLit(KdcCanvasMix(bottom, 0xff402050, 0.28f), l), KdcFrontLit(KdcCanvasMix(bottom, 0xff402050, 0.28f), l));
    KdcCanvasRect(c, x, y, w, h, r, KdcFrontLit(top, l), KdcFrontLit(bottom, l));
    KdcCanvasRect(c, x + r * 0.5f, y + 2.5f * u, w - r, h * 0.28f, h * 0.14f, KdcFrontLit(0x50ffffff, l), KdcFrontLit(0x18ffffff, l));
}

/* Where the numbers stand, in units from the corner of the card: their middle. */
static void SoloPlace(unsigned cell, float *x, float *y)
{
    if (cell == KDC_CARD_HOLES) { *x = 314; *y = 592; return; }
    *x = cell < ROWS ? 158 : 350;
    *y = 262 + 71 * (float)(cell % ROWS);
}
static void MatchPlace(unsigned side, unsigned cell, float *x, float *y)
{
    *x = side ? MATCH_WIDE - 110 : 110;
    *y = cell == KDC_CARD_HOLES ? 598 : 184 + 46.5f * (float)cell;
}

static void PaintSolo(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const CardContext *k = context;
    const Theme *t = k->best ? &kBest : &kMine;
    const float u = k->unit, l = k->light, w = CARD_WIDE * u;
#define X(v) (k->x + (v) * u)
#define Y(v) (k->y + (v) * u)
    PaintSheet(c, k, t, w, k->best ? "Best score" : k->kind == KDC_CARD_RESULT || k->kind == KDC_CARD_RANKING ? "Result" : "Your score");
    char name[32];
    CourseName(k->course, false, name, sizeof(name));
    PaintPill(c, X(26), Y(100), 196 * u, 52 * u, 26 * u, u, l, 0xffffd766, 0xfff7b638);
    KdcCanvasTextCentered(c, X(26 + 98), Y(110), 31 * u, name, KdcFrontLit(0xff6a3c12, l));
    /* Who plays: what the member has drawn, as written on a label. */
    PaintPill(c, X(234), Y(100), 164 * u, 104 * u, 22 * u, u, l, t->name_top, t->name_bottom);
    if (KdcDrawingEmpty(&k->drawing)) {
        KdcCanvasRect(c, X(242), Y(108), 148 * u, 88 * u, 15 * u, KdcFrontLit(0xffffffff, l), KdcFrontLit(0xfff6fbff, l));
        KdcCanvasTextCentered(c, X(316), Y(136), 26 * u, "Player", KdcFrontLit(0xffb9b3cc, l));
    } else KdcDrawingPaint(c, &k->drawing, (KdcUiBox){X(242), Y(108), 148 * u, 88 * u}, 15 * u, l);
    KdcCanvasText(c, X(36), Y(170), 25 * u, "Shots", KdcFrontLit(KdcCanvasMix(t->ink, 0xffffffff, 0.35f), l));
    for (unsigned i = 0; i < KDC_CARD_HOLES; ++i) {
        float nx, ny;
        SoloPlace(i, &nx, &ny);
        const float left = i < ROWS ? 26 : 218;
        const bool one = k->one[0] >> i & 1, full = k->shown[0] >> i & 1;
        KdcCanvasRect(c, X(left), Y(ny - 27), 180 * u, 58 * u, 22 * u, KdcFrontLit(0x2a703a80, l), KdcFrontLit(0x2a703a80, l));
        KdcCanvasRect(c, X(left), Y(ny - 30), 180 * u, 58 * u, 22 * u, KdcFrontLit(one ? 0xfffff3b8 : full ? t->cell_top : KdcCanvasMix(t->cell_bottom, t->edge_top, 0.16f), l),
                      KdcFrontLit(one ? 0xffffdf7a : full ? t->cell_bottom : KdcCanvasMix(t->cell_bottom, t->edge_top, 0.22f), l));
        KdcCanvasFrame(c, X(left), Y(ny - 30), 180 * u, 58 * u, 22 * u, 1.5f * u, KdcFrontLit(one ? 0xfff2b63a : KdcCanvasMix(t->edge_top, 0xffffffff, 0.35f), l));
        KdcCanvasRect(c, X(left + 6), Y(ny - 24), 46 * u, 46 * u, 17 * u, KdcFrontLit(t->badge_top, l), KdcFrontLit(t->badge_bottom, l));
        const char number[2] = {(char)('1' + i), 0};
        KdcCanvasTextCentered(c, X(left + 29), Y(ny - 18), 32 * u, number, KdcFrontLit(0xffffffff, l));
    }
    PaintPill(c, X(26), Y(556), 372 * u, 68 * u, 34 * u, u, l, t->band_top, t->band_bottom);
    KdcCanvasRect(c, X(236), Y(564), 154 * u, 52 * u, 26 * u, KdcFrontLit(0x40401050, l), KdcFrontLit(0x28401050, l));
    KdcFrontLetters(c, X(56), Y(568), 36 * u, 3 * u, "Total", KdcFrontLit(0xffffffff, l), KdcFrontLit(KdcCanvasMix(t->ink, t->band_bottom, 0.25f), l));
#undef X
#undef Y
}

static void PaintMatch(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const CardContext *k = context;
    const Theme *t = &kMatch;
    const float u = k->unit, l = k->light, w = MATCH_WIDE * u;
#define X(v) (k->x + (v) * u)
#define Y(v) (k->y + (v) * u)
    char name[32];
    CourseName(k->course, true, name, sizeof(name));
    PaintSheet(c, k, t, w, k->kind == KDC_CARD_MATCH_RESULT ? "Result" : "Score");
    KdcCanvasTextCentered(c, X(MATCH_WIDE / 2), Y(91), 22 * u, name, KdcFrontLit(KdcCanvasMix(t->ink, 0xffffffff, 0.25f), l));
    for (unsigned side = 0; side < KDC_CARD_SIDES; ++side) {
        const uint32_t *p = kPlayers[side];
        const float left = side ? MATCH_WIDE - 24 - 172 : 24;
        PaintPill(c, X(left), Y(119), 172 * u, 36 * u, 18 * u, u, l, p[0], p[1]);
        KdcCanvasTextCentered(c, X(left + 86), Y(123), 26 * u, side ? "Player 2" : "Player 1", KdcFrontLit(side ? 0xff6a3c12 : 0xffffffff, l));
        for (unsigned i = 0; i < KDC_CARD_HOLES; ++i) {
            float nx, ny;
            MatchPlace(side, i, &nx, &ny);
            const bool full = k->shown[side] >> i & 1;
            KdcCanvasRect(c, X(left), Y(ny - 19.5f), 172 * u, 39 * u, 15 * u, KdcFrontLit(full ? 0xffffffff : p[2], l), KdcFrontLit(full ? p[2] : p[3], l));
            KdcCanvasFrame(c, X(left), Y(ny - 19.5f), 172 * u, 39 * u, 15 * u, 1.5f * u, KdcFrontLit(KdcCanvasMix(p[0], 0xffffffff, 0.45f), l));
        }
        PaintPill(c, X(left), Y(566), 172 * u, 60 * u, 28 * u, u, l, p[0], p[1]);
    }
    for (unsigned i = 0; i < KDC_CARD_HOLES; ++i) {
        const float y = 184 + 46.5f * (float)i;
        KdcCanvasRect(c, X(MATCH_WIDE / 2 - 21), Y(y - 20), 42 * u, 40 * u, 15 * u, KdcFrontLit(t->badge_top, l), KdcFrontLit(t->badge_bottom, l));
        const char number[2] = {(char)('1' + i), 0};
        KdcCanvasTextCentered(c, X(MATCH_WIDE / 2), Y(y - 15.5f), 28 * u, number, KdcFrontLit(0xffffffff, l));
    }
    KdcCanvasTextCentered(c, X(MATCH_WIDE / 2), Y(582), 24 * u, "Total", KdcFrontLit(t->ink, l));
#undef X
#undef Y
}

static void PaintNumber(KdcCanvas *c, KdcUiBox box, float unit, const void *context)
{
    (void)box; (void)unit;
    const NumberContext *k = context;
    const float pop = KdcFrontPop((k->age + 1) / POP_FRAMES), size = k->size * (0.35f + 0.65f * pop);
    /* A ring and sparks go out from where it lands. */
    if (k->age < POP_FRAMES) {
        const float t = k->age / POP_FRAMES, out = 1 - (1 - t) * (1 - t), fade = 1 - t;
        const uint32_t ring = KdcFrontLit((uint32_t)(220 * fade) << 24 | 0xffd84a, k->light), spark = KdcFrontLit((uint32_t)(255 * fade) << 24 | 0xfff0a0, k->light);
        KdcCanvasArc(c, k->x, k->y, k->size * (0.35f + 0.75f * out), 0, 6.2831853f, k->size * 0.16f * fade, ring);
        for (unsigned i = 0; i < 8; ++i) {
            const float a = 0.39f + 0.785398f * (float)i, r = k->size * (0.35f + 0.95f * out), s = k->size * 0.12f * fade;
            KdcCanvasEllipse(c, k->x + r * cosf(a), k->y + r * sinf(a), s, s, 0, spark, spark);
        }
    }
    char text[8];
    snprintf(text, sizeof(text), "%d", k->value);
    const float width = KdcCanvasTextWidth(text, size), x = k->x - width / 2, y = k->y - 0.60f * size;
    if (k->rim) KdcFrontLetters(c, x, y, size, 0.09f * size, text, KdcFrontLit(k->ink, k->light), KdcFrontLit(k->rim, k->light));
    else KdcCanvasText(c, x, y, size, text, KdcFrontLit(k->ink, k->light));
}

static void ShowNumbers(const KdcUi *ui, const KdcScoreCards *cards, unsigned side, bool match, float left, float top, float u)
{
    const Theme *t = side ? &kBest : &kMine;
    for (unsigned i = 0; i < KDC_CARD_CELLS; ++i) {
        const KdcCardCell *cell = &cards->cell[side][i];
        if (!cell->shown) continue;
        const bool total = i == KDC_CARD_HOLES;
        float x, y;
        if (match) MatchPlace(side, i, &x, &y);
        else SoloPlace(i, &x, &y);
        if (cell->one && !total) x += match ? 26 : 16;
        NumberContext k;
        memset(&k, 0, sizeof(k));
        k.x = left + x * u;
        k.y = top + y * u;
        k.size = (total ? 50 : match ? 35 : 46) * u;
        k.light = cards->light;
        k.age = fminf(cell->age, POP_FRAMES);
        k.value = cell->value;
        k.ink = total ? 0xffffffff : match ? kMatch.ink : t->ink;
        k.rim = total ? match ? side ? 0xff8a4a10 : 0xff9c2c62 : KdcCanvasMix(t->ink, t->band_bottom, 0.25f) : 0;
        k.total = total;
        const float reach = 1.5f * k.size;
        KdcFrontAdd(ui, (KdcUiBox){k.x - reach, k.y - reach, 2 * reach, 2 * reach}, PaintNumber, &k, sizeof(k));
        if (cell->one && !total) {
            const float pop = KdcFrontPop((cell->age + 1) / 30), spin = 9 * (1 - fminf(1, cell->age / 34));
            KdcFrontStar(ui, k.x - (match ? 46 : 42) * u, k.y, (match ? 17 : 21) * u * pop, spin * spin * 0.12f, 0.08f, 0.15f, cards->light);
        }
    }
}

void KdcScoreCardsPaint(const KdcUi *ui, const KdcScoreCards *cards, const KdcFrontStyle *style)
{
    if (!cards->kind || cards->light <= 0) return;
    const KdcFrontPlace p = KdcFrontPlaceOf(ui, style->extra);
    const float u = p.unit;
    const bool match = cards->kind == KDC_CARD_MATCH || cards->kind == KDC_CARD_MATCH_RESULT;
    const float wide = match ? MATCH_WIDE : CARD_WIDE;
    const unsigned count = cards->best ? 2 : 1;
    const bool result = cards->kind != KDC_CARD_SOLO && cards->kind != KDC_CARD_MATCH;
    if (result || cards->best) {
        /* After a course it comes with the card. */
        FieldContext f;
        memset(&f, 0, sizeof(f));
        f = (FieldContext){ui->picture.x, ui->picture.y, ui->picture.w, ui->picture.h, u, cards->light, 1 - KdcFrontSmooth(0, 224, cards->below), cards->best};
        if (f.share > 0) KdcFrontAdd(ui, ui->picture, PaintField, &f, sizeof(f));
    }
    for (unsigned side = 0; side < count; ++side) {
        /* The middles of the native cards: columns 188, 68 and 128. */
        const float middle = p.left + (match ? 128.0f : side ? 68.0f : 188.0f) * p.across;
        CardContext k;
        memset(&k, 0, sizeof(k));
        k.unit = u;
        k.x = floorf(middle - wide * u / 2);
        k.y = p.top + (720 - CARD_HIGH) / 2 * u + cards->below * p.down;
        k.light = cards->light;
        k.kind = (uint8_t)cards->kind;
        k.best = side != 0;
        k.course = (uint16_t)cards->course;
        k.drawing = cards->drawing[side];
        for (unsigned s = 0; s < KDC_CARD_SIDES; ++s)
            for (unsigned i = 0; i < KDC_CARD_HOLES; ++i) {
                const KdcCardCell *cell = &cards->cell[match ? s : side][i];
                k.shown[s] |= (uint8_t)(cell->shown << i);
                k.one[s] |= (uint8_t)((cell->shown && cell->one) << i);
            }
        KdcFrontAdd(ui, (KdcUiBox){k.x - AROUND * u, k.y - AROUND * u, (wide + 2 * AROUND) * u, (CARD_HIGH + 2 * AROUND) * u},
                    match ? PaintMatch : PaintSolo, &k, sizeof(k));
        ShowNumbers(ui, cards, side, match, k.x, k.y, u);
        if (match) ShowNumbers(ui, cards, 1, match, k.x, k.y, u);
    }
}
