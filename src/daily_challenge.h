#ifndef KDC_DAILY_CHALLENGE_H
#define KDC_DAILY_CHALLENGE_H

/* One hole a day, the same for everybody, without a server. docs/daily-challenge.md. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { KDC_DAILY_HISTORY = 1000 };

typedef struct {
    int32_t day;              /* since 1970-01-01, UTC */
    bool extra;
    int course, hole;         /* from 0 */
    int ability;              /* that Kirby starts with; 0 for none */
} KdcDaily;

int32_t KdcDailyDay(int64_t unix_seconds);
KdcDaily KdcDailyFor(int32_t day);
void KdcDailyDate(int32_t day, int *year, int *month, int *date);
void KdcDailyName(int32_t day, char out[11]);          /* 2026-12-31 */
int32_t KdcDailyParse(const char *name);               /* INT32_MIN when it is none */

/* What the player made of the days, the oldest first. */
typedef struct {
    int32_t day;
    int strokes;              /* the best; 0 while it is not finished */
    int medal;                /* 1 bronze to 3 gold */
    int tries;
} KdcDailyResult;
typedef struct { int count; KdcDailyResult result[KDC_DAILY_HISTORY]; } KdcDailyLog;

const KdcDailyResult *KdcDailyFind(const KdcDailyLog *log, int32_t day);
/* One more try began. False when there is no memory of so old a day. */
bool KdcDailyTry(KdcDailyLog *log, int32_t day);
/* A finished try. True for a new best. */
bool KdcDailyFinish(KdcDailyLog *log, int32_t day, int strokes, int medal);
/* Finished days in a row up to `today`, which may still be open. */
int KdcDailyStreak(const KdcDailyLog *log, int32_t today);
int KdcDailyBestStreak(const KdcDailyLog *log);
/* Our own: gold with no more shots than enemies, silver with one more, bronze with two more. */
int KdcDailyMedal(int enemies, int strokes);

/* Lines of "2026-12-31 strokes medal tries". Lines that make no sense are left out. */
void KdcDailyLogParse(const char *text, KdcDailyLog *log);
size_t KdcDailyLogFormat(const KdcDailyLog *log, char *out, size_t cap);

#endif
