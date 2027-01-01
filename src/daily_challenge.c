/* The hole of the day. All 128 one-player holes come once in every 128 days, in an order of
 * its own for each such round, so no hole comes back within half a round. Only whole numbers
 * of known size decide, so every platform and version agrees; never change the numbers. */
#include "daily_challenge.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

enum { HOLES = 128, HALF = HOLES / 2 };

int32_t KdcDailyDay(int64_t seconds)
{
    int64_t day = seconds / 86400;
    if (seconds % 86400 < 0) --day;
    return (int32_t)day;
}

static uint64_t Mix(uint64_t x)     /* splitmix64 */
{
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ x >> 30) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ x >> 27) * UINT64_C(0x94d049bb133111eb);
    return x ^ x >> 31;
}

/* The holes are in two halves that never change; each round shuffles both. So a hole that
 * ends one round is at least HALF days away from its place in the next. */
static int HoleOf(int32_t round, int place)
{
    uint8_t order[HOLES];
    for (int i = 0; i < HOLES; ++i) order[i] = (uint8_t)i;
    for (int i = HOLES - 1; i > 0; --i) {               /* the halves */
        const int j = (int)(Mix(0x4b44430000u + (uint64_t)i) % (uint64_t)(i + 1));
        const uint8_t t = order[i]; order[i] = order[j]; order[j] = t;
    }
    for (int half = 0; half < 2; ++half)
        for (int i = HALF - 1; i > 0; --i) {
            const uint64_t seed = Mix((uint64_t)(int64_t)round * 2 + (uint64_t)half) + (uint64_t)i;
            const int a = half * HALF + i, b = half * HALF + (int)(Mix(seed) % (uint64_t)(i + 1));
            const uint8_t t = order[a]; order[a] = order[b]; order[b] = t;
        }
    return order[place];
}

KdcDaily KdcDailyFor(int32_t day)
{
    int32_t round = day / HOLES, place = day % HOLES;
    if (place < 0) { place += HOLES; --round; }
    const int hole = HoleOf(round, place);
    KdcDaily out = {.day = day, .extra = hole >= 64, .course = hole / 8 % 8, .hole = hole % 8};
    /* Two days in three with an ability of the game's ten. */
    const uint64_t luck = Mix(UINT64_C(0x6162696c69747900) + (uint64_t)(int64_t)day);
    if (luck % 3) out.ability = 1 + (int)(luck / 3 % 10);
    return out;
}

void KdcDailyDate(int32_t day, int *year, int *month, int *date)
{
    /* Eras of 400 years that begin in March. */
    int64_t z = (int64_t)day + 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    *date = (int)(doy - (153 * mp + 2) / 5 + 1);
    *month = (int)(mp < 10 ? mp + 3 : mp - 9);
    *year = (int)(yoe + era * 400 + (*month <= 2));
}

void KdcDailyName(int32_t day, char out[11])
{
    int y, m, d;
    KdcDailyDate(day, &y, &m, &d);
    if (y < 0 || y > 9999) y = 0;
    char text[40];
    snprintf(text, sizeof(text), "%04d-%02d-%02d", y, m, d);
    memcpy(out, text, 10);
    out[10] = 0;
}

int32_t KdcDailyParse(const char *name)
{
    int y, m, d, end = 0;
    if (sscanf(name, "%4d-%2d-%2d%n", &y, &m, &d, &end) != 3 || end != 10 || y < 1970 || m < 1 || m > 12 || d < 1 || d > 31)
        return INT32_MIN;
    const int64_t year = y - (m <= 2), era = year / 400, yoe = year - era * 400;
    const int64_t doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const int32_t day = (int32_t)(era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468);
    char back[11];
    KdcDailyName(day, back);
    return strncmp(back, name, 10) ? INT32_MIN : day;    /* no February 30 */
}

const KdcDailyResult *KdcDailyFind(const KdcDailyLog *log, int32_t day)
{
    for (int i = log->count - 1; i >= 0; --i) if (log->result[i].day == day) return &log->result[i];
    return NULL;
}

static KdcDailyResult *Entry(KdcDailyLog *log, int32_t day)
{
    KdcDailyResult *found = (KdcDailyResult *)KdcDailyFind(log, day);
    if (found) return found;
    if (log->count == KDC_DAILY_HISTORY) {
        if (day < log->result[0].day) return NULL;
        memmove(log->result, log->result + 1, (size_t)--log->count * sizeof(log->result[0]));
    }
    int at = log->count++;
    for (; at > 0 && log->result[at - 1].day > day; --at) log->result[at] = log->result[at - 1];
    log->result[at] = (KdcDailyResult){.day = day};
    return &log->result[at];
}

bool KdcDailyTry(KdcDailyLog *log, int32_t day)
{
    KdcDailyResult *r = Entry(log, day);
    if (r && r->tries < 9999) ++r->tries;
    return r != NULL;
}

bool KdcDailyFinish(KdcDailyLog *log, int32_t day, int strokes, int medal)
{
    KdcDailyResult *r = strokes > 0 ? Entry(log, day) : NULL;
    if (!r) return false;
    if (medal > r->medal) r->medal = medal;
    if (r->strokes && strokes >= r->strokes) return false;
    r->strokes = strokes;
    return true;
}

int KdcDailyStreak(const KdcDailyLog *log, int32_t today)
{
    int32_t want = today;
    int run = 0;
    for (int i = log->count - 1; i >= 0; --i) {
        const KdcDailyResult *r = &log->result[i];
        if (r->day > today || (r->day == today && !r->strokes)) continue;
        if (!run && want == today && r->day == today - 1) want = today - 1;
        if (r->day != want || !r->strokes) break;
        ++run;
        --want;
    }
    return run;
}

int KdcDailyBestStreak(const KdcDailyLog *log)
{
    int best = 0, run = 0;
    for (int i = 0; i < log->count; ++i) {
        if (!log->result[i].strokes) { run = 0; continue; }
        run = i && log->result[i - 1].day == log->result[i].day - 1 && log->result[i - 1].strokes ? run + 1 : 1;
        if (run > best) best = run;
    }
    return best;
}

int KdcDailyMedal(int enemies, int strokes)
{
    const int under = enemies + 2 - strokes;
    return strokes < 1 || under < 0 ? 0 : under >= 2 ? 3 : under + 1;
}

void KdcDailyLogParse(const char *text, KdcDailyLog *log)
{
    log->count = 0;
    while (*text) {
        int strokes, medal, tries;
        const int32_t day = KdcDailyParse(text);
        if (day != INT32_MIN && text[10] == ' ' && sscanf(text + 10, "%4d %4d %4d", &strokes, &medal, &tries) == 3 &&
            strokes >= 0 && strokes < 100 && medal >= 0 && medal <= 3 && tries >= 0) {
            KdcDailyResult *r = Entry(log, day);
            if (r) *r = (KdcDailyResult){day, strokes, strokes ? medal : 0, tries};
        }
        text += strcspn(text, "\n");
        if (*text) ++text;
    }
}

size_t KdcDailyLogFormat(const KdcDailyLog *log, char *out, size_t cap)
{
    size_t at = 0;
    for (int i = 0; i < log->count; ++i) {
        const KdcDailyResult *r = &log->result[i];
        char name[11];
        KdcDailyName(r->day, name);
        const int wrote = snprintf(out + at, cap - at, "%s %d %d %d\n", name, r->strokes, r->medal, r->tries);
        if (wrote < 0 || (size_t)wrote >= cap - at) return 0;
        at += (size_t)wrote;
    }
    return at;
}
