#include "daily_host.h"

#include "ball_art.h"
#include "career_stats.h"
#include "daily_challenge.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include "hole_editor.h"
#include "modern_hud.h"
#include "practice.h"
#include "replace_file.h"
#include "replay.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "course_view.h"
#include "window_screens.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern Snes *g_snes;
static const char *const kMedals[] = {"", "Bronze", "Silver", "Gold"};

static KdcDailyLog history;
static bool loaded, left;
static int32_t playing;                /* the day whose hole is played: it stays over midnight */
static int foes;
static struct { bool any, best, own_rules; int strokes, medal; } last;
static KdcUiBox play_box, watch_box;

static int32_t Today(void)
{
    /* For tests, and nothing else: the results still go by this date. */
    const char *date = getenv("KDC_DAILY_DATE");
    const int32_t day = date ? KdcDailyParse(date) : INT32_MIN;
    return day != INT32_MIN ? day : KdcDailyDay((int64_t)time(NULL));
}

static void Load(void)
{
    if (loaded) return;
    loaded = true;
    static char text[64 * 1024];
    char path[1024];
    FILE *file = KdcEditorStoragePath("daily.txt", path, sizeof(path)) ? fopen(path, "rb") : NULL;
    if (!file) return;
    text[fread(text, 1, sizeof(text) - 1, file)] = 0;
    fclose(file);
    KdcDailyLogParse(text, &history);
}

static void Save(void)
{
    static char text[64 * 1024];
    char path[1024];
    const size_t size = KdcDailyLogFormat(&history, text, sizeof(text));
    if (!size || !KdcEditorStoragePath("daily.txt", path, sizeof(path)) || !KdcEditorWriteFile(path, text, size))
        fputs("Daily challenge: the results could not be saved\n", stderr);
}

static void ReplayPath(int32_t day, const char *more, char *out, size_t size)
{
    char name[11];
    KdcDailyName(day, name);
    snprintf(out, size, "replays/daily-%s%s.kdcreplay", name, more);
}
static bool HasReplay(int32_t day)
{
    char path[64];
    ReplayPath(day, "", path, sizeof(path));
    FILE *file = fopen(path, "rb");
    if (file) fclose(file);
    return file != NULL;
}

/* A finished try. `path` is its recording, or NULL when it could not be written. */
static void Kept(const char *path, unsigned strokes, bool own_rules)
{
    const int medal = own_rules ? 0 : KdcDailyMedal(foes, (int)strokes);
    last.any = true;
    last.strokes = (int)strokes;
    last.medal = medal;
    last.own_rules = own_rules;
    last.best = KdcDailyFinish(&history, playing, (int)strokes, medal);
    if (path && (last.best || !HasReplay(playing))) {
        char best[64];
        ReplayPath(playing, "", best, sizeof(best));
        if (!KdcReplaceFile(path, best)) fputs("Daily challenge: the recording could not be kept\n", stderr);
    } else if (path) (void)remove(path);
    Save();
    fprintf(stderr, "Daily challenge: %u strokes, medal %d\n", strokes, medal);
}

static void Observe(struct CpuState *cpu, uint32_t pc)
{
    (void)cpu; (void)pc;
    if (!KdcPracticeCurrentView()->daily || KdcReplayIsPlaying()) return;
    foes = 0;
    Load();
    if (KdcDailyTry(&history, playing)) Save();
}

void KdcDailyInitialize(void)
{
    if (!KdcFlowOn(AT(KdcFlowHoleLoaded), Observe)) { fputs("Unable to register the daily challenge\n", stderr); abort(); }
}

void KdcDailyFrame(const uint8_t *ram)
{
    const KdcPracticeView *view = KdcPracticeCurrentView();
    static bool was;
    if (was && !view->daily) KdcReplayKeepTries(NULL, NULL);
    was = view->daily;
    if (view->daily && !view->screen && g_snes && KdcIsCourse(g_snes->ppu)) {
        static KdcHudSnapshot now;
        KdcHudCapture(ram, true, KDC_NATIVE_STATUS, 15, &now);
        if (now.active && now.foes > foes) foes = now.foes;
    }
}

void KdcDailyReturn(void)
{
    static int waited;
    const KdcPracticeView *view = KdcPracticeCurrentView();
    if (!view->daily || view->screen != 1 || KdcScreenCurrent() || KdcReplayIsPlaying()) waited = 0;
    else if (left) { left = false; KdcPracticeLeave(); }
    else if (++waited > 20) KdcDailyOpen();
}

const char *KdcDailyWhyNot(void) { return KdcPracticeOnTitle() ? NULL : "From the title menu"; }

/* ---- The screen --------------------------------------------------------------------------- */

static void Open(void) { Load(); left = false; play_box = watch_box = (KdcUiBox){0, 0, 0, 0}; }

static void Play(void)
{
    const KdcDaily daily = KdcDailyFor(Today());
    char path[64];
    KdcScreenClose();
    playing = daily.day;
    last.any = left = false;
    ReplayPath(playing, "-try", path, sizeof(path));
    if (!KdcPracticePlay(daily.extra, daily.course, daily.hole, daily.ability, true)) {
        KdcToast(KDC_TOAST_WARNING, "The hole couldn't be started");
        return;
    }
    KdcReplayKeepTries(path, Kept);
}

static void Watch(void)
{
    char path[64], message[200] = "";
    ReplayPath(Today(), "", path, sizeof(path));
    KdcScreenClose();
    if (!KdcReplayWatch(path, message, sizeof(message))) KdcToast(KDC_TOAST_WARNING, "%s", message);
}

static void Tick(const KdcUiInput *in)
{
    const uint32_t pressed = in->pressed[0] | in->pressed[1];
    if (pressed & (KDC_UI_BACK | KDC_UI_MENU)) { left = true; KdcScreenClose(); return; }
    if ((pressed & KDC_UI_CONFIRM) || (in->click && KdcUiInside(play_box, in->x, in->y))) { Play(); return; }
    if (((pressed & KDC_UI_EXTRA) || (in->click && KdcUiInside(watch_box, in->x, in->y))) && HasReplay(Today())) Watch();
}

static const uint32_t kMetal[4] = {0x30ffffffu, 0xffd08a56u, 0xffd5dde8u, 0xffffce4au};

typedef struct { int ability; } AbilityPicture;
static void PaintAbility(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const AbilityPicture *a = context;
    (void)u;
    KdcAbilityDraw(c, b.x + b.w / 2, b.y + b.h / 2, b.h * 0.42f, (unsigned)a->ability, false);
}

typedef struct { int date, medal; bool done, today, tried; } DayPicture;
static void PaintDay(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const DayPicture *d = context;
    char text[8];
    if (d->today) KdcCanvasFrame(c, b.x + u, b.y + u, b.w - 2 * u, b.h - 2 * u, 9 * u, 2 * u, KDC_UI_PINK);
    const float x = b.x + b.w / 2, y = b.y + b.h / 2;
    if (d->done) {
        const uint32_t metal = d->medal ? kMetal[d->medal] : KDC_UI_GREEN;
        KdcCanvasEllipse(c, x, y, 15 * u, 15 * u, 0, metal, KdcCanvasMix(metal, 0xff40280cu, 0.35f));
    } else if (d->tried) KdcCanvasEllipse(c, x, y, 15 * u, 15 * u, 0, 0x38ffffffu, 0x38ffffffu);
    snprintf(text, sizeof(text), "%d", d->date % 100);
    KdcUiLabel(c, b, 15 * u, KDC_UI_CENTER, d->done ? 0xff2c2350u : KDC_UI_INK_DIM, text);
}

typedef struct { char text[24]; bool strong; } Button;
static void PaintButton(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const Button *k = context;
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, 12 * u, k->strong ? KDC_UI_PINK : 0x24ffffffu, k->strong ? 0xffe85f8eu : 0x24ffffffu);
    KdcUiLabel(c, b, 19 * u, KDC_UI_CENTER, k->strong ? 0xff2c1030u : KDC_UI_INK, k->text);
}
static void AddButton(const KdcUi *ui, KdcUiBox b, const char *text, bool strong)
{
    Button k;
    memset(&k, 0, sizeof(k));
    snprintf(k.text, sizeof(k.text), "%s", text);
    k.strong = strong;
    KdcUiAdd(ui, b, PaintButton, &k, sizeof(k));
}

static void Draw(const KdcUi *ui)
{
    static const char *const months[] = {"January", "February", "March", "April", "May", "June", "July", "August",
                                         "September", "October", "November", "December"};
    const float u = ui->unit, w = fminf(860 * u, ui->safe.w - 40 * u), h = 470 * u;
    const KdcUiBox b = {ui->safe.x + (ui->safe.w - w) / 2, ui->safe.y + (ui->safe.h - h) / 2, w, h};
    const int32_t today = Today();
    const KdcDaily daily = KdcDailyFor(today);
    const KdcDailyResult *result = KdcDailyFind(&history, today);
    const float x = b.x + 32 * u, left = w * 0.5f - 32 * u;
    int year, month, date;
    char text[96];
    KdcDailyDate(today, &year, &month, &date);
    KdcUiPanel(ui, b, 22 * u, KDC_UI_GLASS | 0xf4000000u, KDC_UI_GLASS_2 | 0xf4000000u, KDC_UI_EDGE);
    KdcUiText(ui, (KdcUiBox){x, b.y + 20 * u, left, 44 * u}, 30 * u, KDC_UI_LEFT, KDC_UI_YELLOW, "Daily challenge");
    snprintf(text, sizeof(text), "%s %d, %d", months[month - 1], date, year);
    KdcUiText(ui, (KdcUiBox){x, b.y + 62 * u, left, 26 * u}, 17 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, text);

    snprintf(text, sizeof(text), "%sCourse %d, hole %d", daily.extra ? "Extra " : "", daily.course + 1, daily.hole + 1);
    KdcUiText(ui, (KdcUiBox){x, b.y + 112 * u, left, 40 * u}, 26 * u, KDC_UI_LEFT, KDC_UI_INK, text);
    if (daily.ability) {
        AbilityPicture a;
        memset(&a, 0, sizeof(a));
        a.ability = daily.ability;
        KdcUiAdd(ui, (KdcUiBox){x, b.y + 160 * u, 40 * u, 40 * u}, PaintAbility, &a, sizeof(a));
        snprintf(text, sizeof(text), "You start with %s", KdcAbilityName((unsigned)daily.ability));
        KdcUiText(ui, (KdcUiBox){x + 50 * u, b.y + 160 * u, left - 50 * u, 40 * u}, 18 * u, KDC_UI_LEFT, KDC_UI_INK, text);
    } else
        KdcUiText(ui, (KdcUiBox){x, b.y + 160 * u, left, 40 * u}, 18 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, "No ability to start with");

    if (last.any && playing == today) {
        snprintf(text, sizeof(text), "%d %s%s%s%s", last.strokes, last.strokes == 1 ? "stroke" : "strokes",
                 last.medal ? ", " : "", kMedals[last.medal], last.best ? ". Your best!" : "");
        KdcUiText(ui, (KdcUiBox){x, b.y + 220 * u, left, 34 * u}, 22 * u, KDC_UI_LEFT, KDC_UI_PINK, text);
    }
    if (result && result->strokes) snprintf(text, sizeof(text), "Best today: %d, in %d %s", result->strokes, result->tries, result->tries == 1 ? "try" : "tries");
    else snprintf(text, sizeof(text), "Everybody plays the same hole today");
    KdcUiText(ui, (KdcUiBox){x, b.y + 258 * u, left, 28 * u}, 17 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, text);
    if (last.any && last.own_rules && playing == today)
        KdcUiText(ui, (KdcUiBox){x, b.y + 286 * u, left, 26 * u}, 15 * u, KDC_UI_LEFT, KDC_UI_INK_DIM, "Medals need the original rules");
    const bool replay = HasReplay(today);
    play_box = (KdcUiBox){x, b.y + 326 * u, replay ? left * 0.52f : left, 56 * u};
    AddButton(ui, play_box, result && result->tries ? "Play again" : "Play", true);
    watch_box = (KdcUiBox){0, 0, 0, 0};
    if (replay) {
        watch_box = (KdcUiBox){x + left * 0.52f + 12 * u, play_box.y, left * 0.48f - 12 * u, 56 * u};
        AddButton(ui, watch_box, "Watch my best", false);
    }

    /* Four weeks, today at the end. */
    const float cx = b.x + w * 0.5f + 28 * u, cw = (w * 0.5f - 60 * u) / 7;
    const int streak = KdcDailyStreak(&history, today), best = KdcDailyBestStreak(&history);
    snprintf(text, sizeof(text), streak == 1 ? "%d day in a row" : "%d days in a row", streak);
    KdcUiText(ui, (KdcUiBox){cx, b.y + 24 * u, cw * 7, 36 * u}, 22 * u, KDC_UI_LEFT, KDC_UI_INK, text);
    snprintf(text, sizeof(text), "Longest: %d", best);
    KdcUiText(ui, (KdcUiBox){cx, b.y + 62 * u, cw * 7, 26 * u}, 16 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, text);
    for (int i = 0; i < 28; ++i) {
        const int32_t day = today - 27 + i;
        const KdcDailyResult *r = KdcDailyFind(&history, day);
        DayPicture d;
        int y, m;
        memset(&d, 0, sizeof(d));
        KdcDailyDate(day, &y, &m, &d.date);
        d.done = r && r->strokes;
        d.tried = r != NULL;
        d.medal = r ? r->medal : 0;
        d.today = day == today;
        KdcUiAdd(ui, (KdcUiBox){cx + (float)(i % 7) * cw, b.y + (112 + (float)(i / 7) * 46) * u, cw, 42 * u}, PaintDay, &d, sizeof(d));
    }
    int medals[4] = {0};
    for (int i = 0; i < history.count; ++i) ++medals[history.result[i].medal];
    snprintf(text, sizeof(text), "%d gold, %d silver, %d bronze", medals[3], medals[2], medals[1]);
    KdcUiText(ui, (KdcUiBox){cx, b.y + 326 * u, cw * 7, 30 * u}, 17 * u, KDC_UI_LEFT, KDC_UI_YELLOW, text);
    KdcUiText(ui, (KdcUiBox){cx, b.y + 354 * u, cw * 7, 26 * u}, 14 * u, KDC_UI_LEFT, KDC_UI_INK_DIM,
              "A new hole at midnight UTC");

    const KdcHint hints[] = {{KDC_GLYPH_CONFIRM, "Play"}, {KDC_GLYPH_BACK, "Back"}, {KDC_GLYPH_EXTRA, replay ? "Watch" : NULL}, {0, NULL}};
    KdcUiHints(ui, (KdcUiBox){x, b.y + h - 48 * u, w - 64 * u, 30 * u}, 23 * u, hints);
}

static const KdcScreen kDailyScreen = {.open = Open, .tick = Tick, .draw = Draw};
void KdcDailyOpen(void) { KdcScreenOpen(&kDailyScreen); }
