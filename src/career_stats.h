#ifndef KDC_CAREER_STATS_H
#define KDC_CAREER_STATS_H

#include "modern_hud.h"
#include "window_screens.h"

#include <stdbool.h>
#include <stdint.h>

/* What the player has done, in stats.json beside the settings. It is read off the running game
 * and never writes to it or to its save. docs/career-stats.md. */

enum { KDC_STATS_ABILITIES = 11, KDC_STATS_KEY = 48, KDC_STATS_RECORDS = 4096 };

/* A best result: of a hole, or of a course with hole 0. `set` is "original", "extra", or the
 * first 16 digits of a pack's SHA-256; `rules` is "", "casual", "characters" or both. */
typedef struct {
    char key[KDC_STATS_KEY];       /* "set/course/hole" and "+rules" */
    int best, times;               /* strokes; how often it was finished */
    int medal;                     /* courses: 0 none, 1 bronze, 2 silver, 3 gold */
} KdcStatsRecord;

typedef struct {
    int holes, shots, holes_in_one, quick_holes, foes, best_sweep;
    double longest_shot;           /* cells that the ball travelled */
    int ability[KDC_STATS_ABILITIES];  /* how often each was used */
    int cpu_wins, cpu_losses, cpu_ties, versus, net_wins, net_losses, net_ties;
    int record_count;
    KdcStatsRecord record[KDC_STATS_RECORDS];
} KdcStats;

/* ---- The file ---- */
/* False when the text is no statistics; `out` is then empty. */
bool KdcStatsParse(const char *json, size_t length, KdcStats *out);
/* Returns the length, or 0 when it does not fit. */
size_t KdcStatsFormat(const KdcStats *stats, char *out, size_t size);
/* A file that cannot be read is kept beside the new one, as "<path>.bad". */
void KdcStatsLoad(const char *path, KdcStats *out);
bool KdcStatsSave(const char *path, const KdcStats *stats);

void KdcStatsKey(char out[KDC_STATS_KEY], const char *set, int course, int hole, const char *rules);
const KdcStatsRecord *KdcStatsFind(const KdcStats *stats, const char *key);
/* True when it is better than the one before; the first one is. */
bool KdcStatsPut(KdcStats *stats, const char *key, int strokes, int medal);
int KdcStatsFavourite(const KdcStats *stats);  /* an ability, or 0 */

/* ---- One hole, frame by frame ---- */
/* Bits for what was remarkable, in the words of this game, which knows shots and enemies but no
 * par. Quick: with no more shots than the hole had enemies. A sweep: three or more of them with
 * one shot. Replays keep these bits; the first ones had two for a quick hole. */
enum {
    KDC_FEAT_HOLE_IN_ONE = 1, KDC_FEAT_QUICK_BEFORE = 2, KDC_FEAT_QUICK = 4, KDC_FEAT_SWEEP = 8, KDC_FEAT_COMEBACK = 16
};
typedef struct {
    bool started;
    int seat;                      /* whose deeds count */
    int foes_first, foes_now, sweep, best_sweep, defeated, shot, behind;
    double way, longest;
    int ability[KDC_STATS_ABILITIES];
    bool spent;
    KdcHudSnapshot last;
} KdcStatsHole;
void KdcStatsHoleBegin(KdcStatsHole *hole, int seat);
void KdcStatsHoleFrame(KdcStatsHole *hole, const KdcHudSnapshot *now);
/* The hole is over after so many strokes, `won` by our seat. Returns the feats. */
unsigned KdcStatsHoleEnd(KdcStats *stats, const KdcStatsHole *hole, int strokes, bool won);
/* Up to 40 letters: "HOLE IN ONE!", "4 ENEMIES IN ONE SHOT!". */
void KdcStatsFeatText(unsigned feats, int foes, char *out, size_t size);
/* The medal for a course's total, by the game's own limits. */
int KdcStatsMedal(const uint8_t limits[4], int total);

/* ---- In the game (career_stats_host.c) ---- */
void KdcCareerInitialize(void);
void KdcCareerFrame(const uint8_t *ram);
void KdcCareerStateLoaded(void);
void KdcCareerRolledBack(void);        /* a network match continues from an earlier frame */
void KdcCareerSessionReset(void);
void KdcCareerHoleRestarted(void);
/* What the hole that has just ended had, for its replay. */
unsigned KdcCareerFeats(int *foes);
const KdcStats *KdcCareer(void);
extern const KdcScreen kKdcCareerScreen;
void KdcCareerOpen(void);

#endif
