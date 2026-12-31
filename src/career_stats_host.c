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
static struct { bool going, match, cpu, net; int holes, total, course; char set[24], rules[24]; } run;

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

/* Whether what happens now is the player's own doing. */
static bool Counts(const uint8_t *ram)
{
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
    KdcStatsHoleBegin(&hole, 0);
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

static void MatchOver(void)
{
    const int own = KdcReadWord(g_ram, TOTAL_SCORE), other = KdcReadWord(g_ram, TOTAL_SCORE_PLAYER_2);
    const int result = own > other ? 0 : own < other ? 1 : 2;
    ++stats.versus;
    if (run.cpu) ++*(result == 0 ? &stats.cpu_wins : result == 1 ? &stats.cpu_losses : &stats.cpu_ties);
    if (run.net) ++*(result == 0 ? &stats.net_wins : result == 1 ? &stats.net_losses : &stats.net_ties);
}

static void HoleFinished(void)
{
    if (!hole.started) return;
    (void)KdcCareer();
    const unsigned counter = KdcReadWord(g_ram, PLAYER_SHOT_NUMBER);
    const int strokes = counter > 1 && counter < 99 ? (int)counter - 1 : (int)counter;
    const bool won = KdcReadWord(g_ram, HOLE_WINNER) == 0;
    feats = KdcStatsHoleEnd(&stats, &hole, strokes, won);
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
    Save();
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
            Save();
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

void KdcCareerFrame(const uint8_t *ram)
{
    if (!hole.started || !g_snes || !Counts(ram)) return;
    static KdcHudSnapshot now;
    const Ppu *ppu = g_snes->ppu;
    KdcHudCapture(ram, KdcIsCourse(ppu) && !PPU_forcedBlank(ppu), KDC_NATIVE_STATUS, 15, &now);
    KdcStatsHoleFrame(&hole, &now);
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
