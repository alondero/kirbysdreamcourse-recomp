/* The page with the career statistics, over the frozen game. docs/career-stats.md. */
#include "career_stats.h"

#include "ball_art.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { LINES = 11 };

static int page, pages = 1;
static KdcUiBox left_box, right_box;

static void Open(void) { page = 0; }

static void Tick(const KdcUiInput *in)
{
    const uint32_t pressed = in->pressed[0] | in->pressed[1];
    if (pressed & (KDC_UI_BACK | KDC_UI_MENU | KDC_UI_CONFIRM)) { KdcScreenClose(); return; }
    int step = ((pressed & (KDC_UI_GO_RIGHT | KDC_UI_NEXT | KDC_UI_DOWN)) != 0) -
               ((pressed & (KDC_UI_GO_LEFT | KDC_UI_PREVIOUS | KDC_UI_UP)) != 0);
    if (in->click) step = KdcUiInside(right_box, in->x, in->y) - KdcUiInside(left_box, in->x, in->y);
    page = (page + step + pages) % pages;
}

typedef struct { char name[32], value[32], more[28]; int medal; bool head, odd; } Line;

static void PaintLine(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const Line *l = context;
    if (l->odd) KdcCanvasRect(c, b.x, b.y, b.w, b.h, 7 * u, 0x14ffffffu, 0x14ffffffu);
    const float size = (l->head ? 15 : 17) * u;
    KdcUiLabel(c, (KdcUiBox){b.x + 12 * u, b.y, b.w * 0.6f, b.h}, size, KDC_UI_LEFT, l->head ? KDC_UI_YELLOW : KDC_UI_INK, l->name);
    KdcUiLabel(c, (KdcUiBox){b.x + b.w * 0.5f, b.y, b.w * 0.5f - 12 * u, b.h}, size, KDC_UI_RIGHT, KDC_UI_INK, l->value);
    if (*l->more)
        KdcUiLabel(c, (KdcUiBox){b.x + b.w * 0.4f, b.y, b.w * 0.36f, b.h}, 13 * u, KDC_UI_RIGHT, KDC_UI_INK_DIM, l->more);
    static const uint32_t metal[3] = {0xffd08a56u, 0xffd5dde8u, 0xffffce4au};
    if (l->medal) {
        const float x = b.x + b.w * 0.44f, y = b.y + b.h / 2;
        KdcCanvasEllipse(c, x, y, 9 * u, 9 * u, 0, metal[l->medal - 1], KdcCanvasMix(metal[l->medal - 1], 0xff40280cu, 0.35f));
    }
}

static void Add(const KdcUi *ui, KdcUiBox b, int row, const Line *line)
{
    const float u = ui->unit;
    KdcUiAdd(ui, (KdcUiBox){b.x, b.y + row * 34 * u, b.w, 32 * u}, PaintLine, line, sizeof(*line));
}

static void Number(const KdcUi *ui, KdcUiBox b, int row, const char *name, const char *value)
{
    Line line;
    memset(&line, 0, sizeof(line));
    snprintf(line.name, sizeof(line.name), "%s", name);
    snprintf(line.value, sizeof(line.value), "%s", value);
    line.odd = row & 1;
    Add(ui, b, row, &line);
}

static void Deeds(const KdcUi *ui, KdcUiBox b)
{
    const KdcStats *s = KdcCareer();
    char text[32];
    int row = 0;
#define NUMBER(name, ...) (snprintf(text, sizeof(text), __VA_ARGS__), Number(ui, b, row++, name, text))
    NUMBER("Holes finished", "%d", s->holes);
    NUMBER("Shots", "%d", s->shots);
    NUMBER("Enemies defeated", "%d", s->foes);
    NUMBER("Holes-in-one", "%d", s->holes_in_one);
    NUMBER("Albatrosses", "%d", s->albatrosses);
    NUMBER("Eagles", "%d", s->eagles);
    NUMBER("Best combo", s->best_combo ? "%dx" : "None yet", s->best_combo);
    NUMBER("Longest shot", "%.1f cells", s->longest_shot);
    NUMBER("Favorite ability", "%s", KdcStatsFavourite(s) ? KdcAbilityName((unsigned)KdcStatsFavourite(s)) : "None yet");
    NUMBER("Against the CPU", "%d won, %d lost", s->cpu_wins, s->cpu_losses);
    NUMBER("Online", "%d won, %d lost", s->net_wins, s->net_losses);
#undef NUMBER
}

/* "original/3/5+casual" in words. */
static void Record(const KdcStatsRecord *r, Line *line)
{
    char set[24] = "";
    int course = 0, hole = 0;
    const char *rules = strchr(r->key, '+');
    sscanf(r->key, "%23[^/]/%d/%d", set, &course, &hole);
    const char *of = !strcmp(set, "original") ? "" : !strcmp(set, "extra") ? "Extra " : "Custom ";
    if (hole) snprintf(line->name, sizeof(line->name), "%s%d-%d", of, course, hole);
    else snprintf(line->name, sizeof(line->name), "%sCourse %d", of, course);
    snprintf(line->value, sizeof(line->value), "%d", r->best);
    if (rules) snprintf(line->more, sizeof(line->more), "%s", rules + 1);
    line->medal = r->medal;
    line->head = !hole;
}

/* The game's own courses first, then the extra ones, then packs. */
static int Compare(const char *a, const char *b)
{
    const int x = !strncmp(a, "original/", 9) ? 0 : !strncmp(a, "extra/", 6) ? 1 : 2;
    const int y = !strncmp(b, "original/", 9) ? 0 : !strncmp(b, "extra/", 6) ? 1 : 2;
    return x != y ? x - y : strcmp(a, b);
}

static void Bests(const KdcUi *ui, KdcUiBox b)
{
    const KdcStats *s = KdcCareer();
    static int order[KDC_STATS_RECORDS], ordered = -1;
    if (ordered != s->record_count) {
        ordered = s->record_count;
        for (int i = 0; i < ordered; ++i) {
            int at = i;
            for (; at > 0 && Compare(s->record[order[at - 1]].key, s->record[i].key) > 0; --at) order[at] = order[at - 1];
            order[at] = i;
        }
    }
    pages = (s->record_count + LINES - 1) / LINES;
    if (pages < 1) pages = 1;
    if (page >= pages) page = pages - 1;
    if (!s->record_count)
        KdcUiText(ui, (KdcUiBox){b.x, b.y + 120 * ui->unit, b.w, 40 * ui->unit}, 17 * ui->unit, KDC_UI_CENTER, KDC_UI_INK_DIM,
                  "Finish a hole and it appears here.");
    for (int i = 0; i < LINES && page * LINES + i < s->record_count; ++i) {
        Line line;
        memset(&line, 0, sizeof(line));
        Record(&s->record[order[page * LINES + i]], &line);
        line.odd = i & 1;
        Add(ui, b, i, &line);
    }
}

static void Draw(const KdcUi *ui)
{
    const float u = ui->unit;
    const float w = fminf(980 * u, ui->safe.w - 40 * u), h = 550 * u;
    const float squeeze = fminf(1, (ui->safe.h - 40 * u) / h);
    const KdcUiBox b = {ui->safe.x + (ui->safe.w - w) / 2, ui->safe.y + (ui->safe.h - h * squeeze) / 2, w, h * squeeze};
    KdcUiPanel(ui, b, 22 * u, KDC_UI_GLASS | 0xf4000000u, KDC_UI_GLASS_2 | 0xf4000000u, KDC_UI_EDGE);
    KdcUiText(ui, (KdcUiBox){b.x + 28 * u, b.y + 18 * u, w - 56 * u, 44 * u}, 30 * u, KDC_UI_LEFT, KDC_UI_YELLOW, "Career");
    const float half = (w - 84 * u) / 2, top = b.y + 104 * u;
    const KdcUiBox deeds = {b.x + 28 * u, top, half, LINES * 34 * u};
    const KdcUiBox bests = {b.x + w - 28 * u - half, top, half, LINES * 34 * u};
    KdcUiText(ui, (KdcUiBox){deeds.x + 12 * u, deeds.y - 32 * u, half, 26 * u}, 16 * u, KDC_UI_LEFT, KDC_UI_PINK, "So far");
    KdcUiText(ui, (KdcUiBox){bests.x + 12 * u, bests.y - 32 * u, half, 26 * u}, 16 * u, KDC_UI_LEFT, KDC_UI_PINK, "Your best, in strokes");
    Deeds(ui, deeds);
    Bests(ui, bests);
    left_box = right_box = (KdcUiBox){0, 0, 0, 0};
    if (pages > 1) {
        char text[32];
        snprintf(text, sizeof(text), "%d / %d", page + 1, pages);
        const float y = bests.y - 34 * u, x = bests.x + half;
        KdcUiText(ui, (KdcUiBox){x - 104 * u, y, 72 * u, 28 * u}, 15 * u, KDC_UI_CENTER, KDC_UI_INK_SOFT, text);
        left_box = (KdcUiBox){x - 132 * u, y, 28 * u, 28 * u};
        right_box = (KdcUiBox){x - 32 * u, y, 28 * u, 28 * u};
        KdcUiText(ui, left_box, 20 * u, KDC_UI_CENTER, KDC_UI_INK, "<");
        KdcUiText(ui, right_box, 20 * u, KDC_UI_CENTER, KDC_UI_INK, ">");
    }
    const KdcHint back[] = {{KDC_GLYPH_BACK, "Back"}, {KDC_GLYPH_MOVE, pages > 1 ? "Page" : NULL}, {0, NULL}};
    KdcUiHints(ui, (KdcUiBox){b.x + 28 * u, b.y + b.h - 44 * u, w - 56 * u, 28 * u}, 23 * u, back);
}

const KdcScreen kKdcCareerScreen = {.open = Open, .tick = Tick, .draw = Draw};
void KdcCareerOpen(void) { KdcScreenOpen(&kKdcCareerScreen); }
