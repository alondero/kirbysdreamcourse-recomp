/* The career statistics in the running game: when something counts. docs/career-stats.md. */
#include "career_stats.h"

#include "casual_rules.h"
#include "course_pack.h"
#include "cpu_opponent.h"
#include "cpu_preview.h"
#include "decomp_scene_memory.h"
#include "dev_start.h"
#include "flow_points.h"
#include "hole_editor.h"
#include "kdc_config.h"
#include "netplay.h"
#include "netplay_match.h"
#include "practice.h"
#include "regional_scenes.h"
#include "replay.h"
#include "course_view.h"
#include "snes/cart.h"
#include "snes/ppu.h"
#include "snes/snes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern Snes *g_snes;
extern uint8_t g_ram[0x20000];

static KdcStats stats;
static KdcStatsHole hole;
static bool loaded, saved_once_warned;
static unsigned feats;
static int feats_combo;
/* A course in one go gives a course's record; so does a match its result. */
typedef struct { bool going, match, cpu, net; int holes, total, course; char set[24], rules[24]; } Run;
static Run run;

/* A network match plays frames ahead of the other player's buttons, and again when they turn
 * out different. So all of this goes back with it, and a result counts only once it is too old
 * for that. */
enum { MOMENTS = 64, SETTLED = 60 };   /* frames; a rollback reaches back 40 at most */
typedef struct {
    enum { RESULT_NONE, RESULT_HOLE, RESULT_MATCH } kind;
    uint32_t at;
    KdcStatsHole hole;
    int strokes, result;
    bool won, cpu, net;
} Result;
static Result waiting;
static uint32_t counted;               /* the frame of the last result that counts, plus 1 */
static struct {
    bool valid;
    uint32_t frame;
    KdcStatsHole hole;
    Run run;
    unsigned feats;
    int feats_combo;
    Result waiting;
} moments[MOMENTS];

static const char *Path(void) { return "stats.json"; }

const KdcStats *KdcCareer(void)
{
    if (!loaded) KdcStatsLoad(Path(), &stats);
    loaded = true;
    return &stats;
}

unsigned KdcCareerFeats(int *combo) { *combo = feats_combo; return feats; }

static void Save(void)
{
    if (KdcStatsSave(Path(), &stats) || saved_once_warned) return;
    saved_once_warned = true;
    KdcToast(KDC_TOAST_WARNING, "The statistics could not be saved.");
}

static int Seat(void) { return KdcNetplayGated() && KdcNetplaySeat() == 1; }

/* Whether what happens now is the player's own doing. */
static bool Counts(const uint8_t *ram)
{
    if (KdcNetplayGated() && KdcNetplaySeat() < 0) return false;     /* watching */
    return KdcUseUsEnhancements() && !KdcCpuPlanning() && !KdcReplayIsPlaying() && !KdcReadWord(ram, DEMO_MODE) &&
           !KdcReadWord(ram, LESSON) && !kdc_editor_playing && !KdcPracticeVisible() && KdcReadWord(ram, TWO_PLAYER) < 2;
}

static void Where(char set[24], char rules[24], int *course)
{
    const KdcCoursePack *pack = KdcCoursePackActiveIsExternal() ? KdcCoursePackActivePack() : NULL;
    if (pack) {
        for (int i = 0; i < 8; ++i) snprintf(set + 2 * i, 3, "%02x", pack->content_sha256[i]);
        *course = KdcCoursePackActiveCourse() ? (int)(KdcCoursePackActiveCourse() - pack->courses) + 1 : 1;
    } else {
        snprintf(set, 24, "%s", KdcReadWord(g_ram, COURSE) >= 8 || KdcReadWord(g_ram, EXTRA_COURSES) ? "extra" : "original");
        *course = (int)(KdcReadWord(g_ram, COURSE) & 7) + 1;
    }
    const unsigned rule = KdcRules();
    snprintf(rules, 24, "%s%s%s", rule & KDC_RULE_CASUAL ? "casual" : "",
             (rule & KDC_RULE_CASUAL) && (rule & KDC_RULE_CHARACTERS) ? "-" : "", rule & KDC_RULE_CHARACTERS ? "characters" : "");
}

static bool Match(void) { return KdcReadWord(g_ram, TWO_PLAYER) == 1; }

static void HoleLoaded(void)
{
    char set[24], rules[24];
    int course;
    feats = 0;
    feats_combo = 0;
    KdcStatsHoleBegin(&hole, Seat());
    Where(set, rules, &course);
    const int number = (int)(KdcReadWord(g_ram, HOLE) & 7);
    const bool follows = run.going && run.holes == number && run.course == course && run.match == Match() &&
                         !strcmp(run.set, set) && !strcmp(run.rules, rules);
    if (follows) return;
    memset(&run, 0, sizeof(run));
    run.going = number == 0 && !KdcDevEnabled();
    run.match = Match();
    run.cpu = KdcCpuDifficulty() != 0;
    run.net = KdcNetplayGated();
    run.course = course;
    snprintf(run.set, sizeof(run.set), "%s", set);
    snprintf(run.rules, sizeof(run.rules), "%s", rules);
}

static void Count(const Result *r)
{
    (void)KdcCareer();
    if (r->kind == RESULT_HOLE) (void)KdcStatsHoleEnd(&stats, &r->hole, r->strokes, r->won);
    else {
        ++stats.versus;
        if (r->cpu) ++*(r->result == 0 ? &stats.cpu_wins : r->result == 1 ? &stats.cpu_losses : &stats.cpu_ties);
        if (r->net) ++*(r->result == 0 ? &stats.net_wins : r->result == 1 ? &stats.net_losses : &stats.net_ties);
    }
}

/* Counts what waited, once: a rollback may bring it back after that. */
static void CountWaiting(void)
{
    if (waiting.kind && waiting.at + 1 > counted) {
        counted = waiting.at + 1;
        Count(&waiting);
        Save();
    }
    waiting.kind = RESULT_NONE;
}

static void Take(const Result *r)
{
    if (!KdcNetplayGated()) { Count(r); return; }
    CountWaiting();                    /* results are many seconds apart */
    waiting = *r;
    waiting.at = KdcNetplayMatchFrames();
}

static void MatchOver(void)
{
    const int own = KdcReadWord(g_ram, TOTAL_SCORE + 2 * Seat()), other = KdcReadWord(g_ram, TOTAL_SCORE + 2 * !Seat());
    Take(&(Result){.kind = RESULT_MATCH, .result = own > other ? 0 : own < other ? 1 : 2, .cpu = run.cpu, .net = run.net});
}

static void HoleFinished(void)
{
    if (!hole.started) return;
    (void)KdcCareer();
    const unsigned counter = KdcReadWord(g_ram, PLAYER_SHOT_NUMBER + 2 * Seat());
    const int strokes = counter > 1 && counter < 99 ? (int)counter - 1 : (int)counter;
    const bool won = KdcReadWord(g_ram, HOLE_WINNER) == Seat();
    static KdcStats alone;             /* only for what was remarkable */
    feats = KdcStatsHoleEnd(&alone, &hole, strokes, won);
    Take(&(Result){.kind = RESULT_HOLE, .hole = hole, .strokes = strokes, .won = won});
    feats_combo = hole.best_combo;
    hole.started = false;
    ++run.holes;
    run.total += strokes;
    if (!Match() && won) {
        char set[24], rules[24], key[KDC_STATS_KEY], text[40];
        int course;
        Where(set, rules, &course);
        KdcStatsKey(key, set, course, (int)(KdcReadWord(g_ram, HOLE) & 7) + 1, rules);
        const KdcStatsRecord *before = KdcStatsFind(&stats, key);
        const int was = before ? before->best : 0;
        const bool better = KdcStatsPut(&stats, key, strokes, 0);
        KdcStatsFeatText(feats, feats_combo, text, sizeof(text));
        if (KdcSettingsCurrent()->hud_style == KDC_HUD_MODERN && (*text || (better && was)))
            KdcToast(KDC_TOAST_MEDAL, "%s%sHole %u in %d%s", text, *text ? "   " : "", (KdcReadWord(g_ram, HOLE) & 7) + 1,
                     strokes, better && was ? ", your best" : "");
        if (run.going && run.holes == 8) {
            KdcStatsKey(key, set, course, 0, rules);
            const unsigned at = (MEDAL_LIMITS & 0x7fff) | (MEDAL_LIMITS >> 16 & 0x3f) << 15;
            const uint8_t *limits = !strcmp(set, "original") || !strcmp(set, "extra")
                ? g_snes->cart->rom + at + 4 * (KdcReadWord(g_ram, COURSE) & 15) : NULL;
            KdcStatsPut(&stats, key, run.total, limits && at + 64 < g_snes->cart->romImageSize ? KdcStatsMedal(limits, run.total) : 0);
            run.going = false;
        }
    }
    if (!KdcNetplayGated()) Save();
}

static void Observe(struct CpuState *cpu, uint32_t pc)
{
    (void)cpu;
    if (!Counts(g_ram)) { hole.started = false; return; }
    switch (pc & 0x7fffff) {
    case KDC_SITE(KdcFlowHoleLoaded): HoleLoaded(); break;
    case KDC_SITE(KdcFlowHoleFinished): HoleFinished(); break;
    case KDC_SITE(KdcFlowEnterTitle):
    case KDC_SITE(KdcFlowCourseSelect):
        if (run.match && run.going && run.holes == 8) {
            MatchOver();
            if (!KdcNetplayGated()) Save();
        }
        run.going = false;
        hole.started = false;
        break;
    }
}

void KdcCareerInitialize(void)
{
    static const uint32_t sites[] = {
        AT(KdcFlowHoleLoaded), AT(KdcFlowHoleFinished), AT(KdcFlowEnterTitle), AT(KdcFlowCourseSelect),
    };
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!KdcFlowOn(sites[i], Observe)) {
            fputs("Unable to register the career statistics\n", stderr);
            abort();
        }
}

static void Follow(const uint8_t *ram)
{
    if (!hole.started || !g_snes || !Counts(ram)) return;
    static KdcHudSnapshot now;
    const Ppu *ppu = g_snes->ppu;
    KdcHudCapture(ram, KdcIsCourse(ppu) && !PPU_forcedBlank(ppu), KDC_NATIVE_STATUS, 15, &now);
    KdcStatsHoleFrame(&hole, &now);
}

void KdcCareerFrame(const uint8_t *ram)
{
    Follow(ram);
    if (!KdcNetplayGated()) return;
    const uint32_t now = KdcNetplayMatchFrames();
    if (waiting.kind && now >= waiting.at + SETTLED) CountWaiting();
    const unsigned i = now % MOMENTS;
    moments[i].valid = true;
    moments[i].frame = now;
    moments[i].hole = hole;
    moments[i].run = run;
    moments[i].feats = feats;
    moments[i].feats_combo = feats_combo;
    moments[i].waiting = waiting;
}

void KdcCareerRolledBack(void)
{
    const uint32_t frame = KdcNetplayMatchFrames();
    const unsigned i = frame % MOMENTS;
    if (!moments[i].valid || moments[i].frame != frame) return;
    hole = moments[i].hole;
    run = moments[i].run;
    feats = moments[i].feats;
    feats_combo = moments[i].feats_combo;
    waiting = moments[i].waiting;
}

void KdcCareerSessionReset(void)
{
    CountWaiting();
    counted = 0;
    memset(moments, 0, sizeof(moments));
    KdcCareerStateLoaded();
}

/* Another moment of the game: what led here is not known, so it does not count. */
void KdcCareerStateLoaded(void)
{
    hole.started = false;
    run.going = false;
}

void KdcCareerHoleRestarted(void)
{
    KdcStatsHoleBegin(&hole, 0);
    run.going = false;             /* not a course in one go any more */
}
