/* The hole of the day: the same everywhere, and none again soon. And what is kept of it. */
#include "daily_challenge.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static int Number(int32_t day)
{
    const KdcDaily d = KdcDailyFor(day);
    CHECK(d.day == day && d.course >= 0 && d.course < 8 && d.hole >= 0 && d.hole < 8 && d.ability >= 0 && d.ability <= 10);
    return d.extra * 64 + d.course * 8 + d.hole;
}

int main(int argc, char **argv)
{
    if (argc == 2) {                 /* for the test that compares with other builds */
        const KdcDaily d = KdcDailyFor(KdcDailyParse(argv[1]));
        printf("%s:%d:%d %d\n", d.extra ? "extra" : "normal", d.course + 1, d.hole + 1, d.ability);
        return 0;
    }
    char name[11];
    CHECK(KdcDailyParse("1970-01-01") == 0 && KdcDailyParse("2000-03-01") == 11017);
    CHECK(KdcDailyDay(0) == 0 && KdcDailyDay(86399) == 0 && KdcDailyDay(86400) == 1 && KdcDailyDay(-1) == -1);
    for (int32_t day = 0; day < 80000; ++day) { KdcDailyName(day, name); CHECK(KdcDailyParse(name) == day); }
    static const char *const bad[] = {"", "2026", "2026-02-30", "2026-13-01", "2026-1-1", "x026-01-01", "1969-12-31"};
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) CHECK(KdcDailyParse(bad[i]) == INT32_MIN);

    /* Every hole once in a round, and never twice within 64 days, over 30 years. */
    const int32_t first = KdcDailyParse("2026-01-01");
    int32_t last[128];
    for (int i = 0; i < 128; ++i) last[i] = -1000;
    int abilities[11] = {0};
    for (int32_t day = first; day < first + 11000; ++day) {
        const int hole = Number(day);
        CHECK(day - last[hole] >= 64);
        last[hole] = day;
        ++abilities[KdcDailyFor(day).ability];
        if (day >= first + 256) for (int i = 0; i < 128; ++i) CHECK(day - last[i] < 256);
    }
    for (int i = 0; i < 11; ++i) CHECK(abilities[i] > 500);

    static KdcDailyLog log, again;
    CHECK(KdcDailyStreak(&log, first) == 0);
    CHECK(KdcDailyTry(&log, first) && KdcDailyTry(&log, first) && KdcDailyFind(&log, first)->tries == 2);
    CHECK(KdcDailyStreak(&log, first) == 0);
    CHECK(KdcDailyFinish(&log, first, 4, 2) && !KdcDailyFinish(&log, first, 5, 0) && !KdcDailyFinish(&log, first, 4, 0));
    CHECK(KdcDailyFind(&log, first)->strokes == 4 && KdcDailyFind(&log, first)->medal == 2);
    for (int i = 1; i < 5; ++i) KdcDailyFinish(&log, first + i, 3, 3);
    CHECK(KdcDailyStreak(&log, first + 4) == 5 && KdcDailyStreak(&log, first + 5) == 5 && KdcDailyStreak(&log, first + 6) == 0);
    KdcDailyTry(&log, first + 5);                     /* begun, not finished */
    CHECK(KdcDailyStreak(&log, first + 5) == 5 && KdcDailyStreak(&log, first + 6) == 0);
    KdcDailyFinish(&log, first + 7, 3, 1);
    CHECK(KdcDailyStreak(&log, first + 7) == 1 && KdcDailyBestStreak(&log) == 5);
    KdcDailyFinish(&log, first - 1, 2, 3);            /* a clock that was put back */
    CHECK(log.result[0].day == first - 1 && KdcDailyBestStreak(&log) == 6);

    static char text[60000];
    CHECK(KdcDailyLogFormat(&log, text, sizeof(text)));
    KdcDailyLogParse(text, &again);
    CHECK(!memcmp(&log, &again, sizeof(log)));
    CHECK(!KdcDailyLogFormat(&log, text, 30));
    KdcDailyLogParse("nonsense\n2026-01-02 3 1 4\n2026-02-30 3 1 1\n2026-01-03 -3 1 1\n2026-01-04 3 9 1\n2026-01-01 0 3 2", &again);
    CHECK(again.count == 2 && !strcmp("ok", again.result[0].day == first ? "ok" : "") && !again.result[0].medal);
    KdcDailyLogParse("2026-01-011 2 3\n2026-01-01", &again);
    CHECK(again.count == 0);
    KdcDailyLogParse("", &again);
    for (int i = 0; i < 1100; ++i) KdcDailyFinish(&again, first + i, 3, 1);
    CHECK(again.count == KDC_DAILY_HISTORY && KdcDailyStreak(&again, first + 1099) == 1000 && !KdcDailyTry(&again, first));

    CHECK(KdcDailyMedal(3, 3) == 3 && KdcDailyMedal(3, 1) == 3 && KdcDailyMedal(3, 4) == 2 && KdcDailyMedal(3, 5) == 1 && !KdcDailyMedal(3, 6) && !KdcDailyMedal(3, 0));
    puts("daily challenge passed");
    return 0;
}
