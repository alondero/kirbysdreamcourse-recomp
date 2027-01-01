/* The career statistics without the game: what counts, and the file. */
#include "career_stats.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static KdcStats stats, again;
static char text[1 << 20];

static KdcHudSnapshot Hole(int foes)
{
    KdcHudSnapshot hud;
    memset(&hud, 0, sizeof(hud));
    hud.active = true;
    hud.course = hud.hole = hud.shot = 1;
    hud.player[0].energy = 4;
    hud.foes = foes;
    return hud;
}

static void Counting(void)
{
    /* Three enemies: two at once with the fire ball, and the last one is the cup. */
    static KdcStatsHole hole;
    KdcHudSnapshot hud = Hole(3);
    KdcStatsHoleBegin(&hole, 0);
    KdcStatsHoleFrame(&hole, &hud);
    CHECK(hole.foes_first == 3);
    hud.player[0].ability = 3;
    hud.player[0].rolling = true;
    for (int i = 0; i < 60; ++i) { hud.player[0].x += 0.1f; KdcStatsHoleFrame(&hole, &hud); }
    hud.player[0].ability_spent = true;
    hud.foe[0].star = true;            /* it turns into a star, and is gone when that is */
    KdcStatsHoleFrame(&hole, &hud);
    hud.foe[0] = hud.foe[1];
    hud.foes = 1;
    KdcStatsHoleFrame(&hole, &hud);
    CHECK(hole.defeated == 2 && hole.best_sweep == 2 && hole.ability[3] == 1);
    hud.foes = 0;
    hud.open_cup = true;
    KdcStatsHoleFrame(&hole, &hud);
    CHECK(hole.defeated == 2);
    CHECK(fabs(hole.longest - 6) < 0.01);
    hud.player[0].x = 40;              /* put back to the tee: no shot is that long */
    KdcStatsHoleFrame(&hole, &hud);
    CHECK(hole.longest < 6.01);
    hud.shot = 2;
    hud.player[0].x += 0.5f;
    KdcStatsHoleFrame(&hole, &hud);
    CHECK(hole.way < 1);

    memset(&stats, 0, sizeof(stats));
    unsigned feats = KdcStatsHoleEnd(&stats, &hole, 4, true);
    CHECK(feats == 0 && stats.quick_holes == 0 && stats.holes == 1 && stats.shots == 4 && stats.foes == 2);
    CHECK(KdcStatsHoleEnd(&stats, &hole, 3, true) == KDC_FEAT_QUICK && stats.quick_holes == 1);
    CHECK(KdcStatsHoleEnd(&stats, &hole, 1, true) == KDC_FEAT_HOLE_IN_ONE);
    CHECK(KdcStatsHoleEnd(&stats, &hole, 1, false) == 0 && stats.holes_in_one == 1);
    CHECK(KdcStatsFavourite(&stats) == 3);
    hole.best_sweep = 4;
    hole.behind = 1;
    feats = KdcStatsHoleEnd(&stats, &hole, 6, true);
    CHECK(feats == (KDC_FEAT_SWEEP | KDC_FEAT_COMEBACK) && stats.best_sweep == 4);
    char feat[40];
    KdcStatsFeatText(feats, 4, feat, sizeof(feat));
    CHECK(!strcmp(feat, "4 ENEMIES IN ONE SHOT!"));
    KdcStatsFeatText(KDC_FEAT_COMEBACK, 1, feat, sizeof(feat));
    CHECK(!strcmp(feat, "COMEBACK!"));
    KdcStatsFeatText(0, 1, feat, sizeof(feat));
    CHECK(!*feat);

    /* What the other player does is not ours. */
    hud = Hole(3);
    hud.versus = true;
    hud.turn = 1;
    KdcStatsHoleBegin(&hole, 0);
    KdcStatsHoleFrame(&hole, &hud);
    hud.foes = 1;
    KdcStatsHoleFrame(&hole, &hud);
    CHECK(hole.defeated == 0);

    const uint8_t limits[4] = {40, 33, 24, 0};
    CHECK(KdcStatsMedal(limits, 41) == 0 && KdcStatsMedal(limits, 40) == 1 && KdcStatsMedal(limits, 33) == 2 && KdcStatsMedal(limits, 10) == 3);
}

static void File(void)
{
    char key[KDC_STATS_KEY];
    KdcStatsKey(key, "original", 3, 5, "");
    CHECK(!strcmp(key, "original/3/5"));
    CHECK(KdcStatsPut(&stats, key, 4, 0) && !KdcStatsPut(&stats, key, 5, 0) && !KdcStatsPut(&stats, key, 4, 0) && KdcStatsPut(&stats, key, 3, 0));
    CHECK(KdcStatsFind(&stats, key)->best == 3 && KdcStatsFind(&stats, key)->times == 4);
    KdcStatsKey(key, "0123456789abcdef", 8, 0, "casual-characters");
    CHECK(KdcStatsPut(&stats, key, 30, 2) && !KdcStatsPut(&stats, key, 32, 1) && KdcStatsFind(&stats, key)->medal == 2);
    CHECK(!KdcStatsPut(&stats, "a\"b", 3, 0) && !KdcStatsPut(&stats, "", 3, 0));
    size_t length = KdcStatsFormat(&stats, text, sizeof(text));
    CHECK(length && KdcStatsParse(text, length, &again));
    CHECK(fabs(again.longest_shot - stats.longest_shot) < 0.006);
    again.longest_shot = stats.longest_shot;
    CHECK(!memcmp(&stats, &again, sizeof(stats)));
    CHECK(!KdcStatsFormat(&stats, text, 200));

    /* The most there can be still fits what is read back. */
    static KdcStats full;
    for (int i = 0; i < KDC_STATS_RECORDS; ++i) {
        snprintf(key, sizeof(key), "%016x/%d/%d", i, i % 8 + 1, i % 9);
        CHECK(KdcStatsPut(&full, key, i % 90 + 1, i % 4));
    }
    CHECK(!KdcStatsPut(&full, "one/too/many", 1, 0));
    CHECK(KdcStatsSave("stats.json", &full));
    KdcStatsLoad("stats.json", &again);
    CHECK(!memcmp(&full, &again, sizeof(full)));

    CHECK(KdcStatsSave("stats.json", &stats));
    KdcStatsLoad("stats.json", &again);
    CHECK(again.holes == stats.holes && again.record_count == 2);
    /* Something else in its place is kept, and never read as nonsense. */
    static const char *const bad[] = {"", "{", "[]", "{\"version\": 2}", "{\"version\": 1, \"holes\": }", "\xff\xfe"};
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        FILE *file = fopen("stats.json", "wb");
        fputs(bad[i], file);
        fclose(file);
        KdcStatsLoad("stats.json", &again);
        CHECK(!again.holes && !again.record_count);
        file = fopen("stats.json.bad", "rb");
        CHECK(file);
        fclose(file);
    }
    /* The first files named a quick hole by how quick it was. Only without the present names are they read. */
    const char *first = "{\"version\":1,\"holes\":9,\"eagles\":3,\"albatrosses\":2,\"best_combo\":4}";
    CHECK(KdcStatsParse(first, strlen(first), &again) && again.holes == 9 && again.quick_holes == 5 && again.best_sweep == 4);
    const char *both = "{\"version\":1,\"eagles\":3,\"quick_holes\":1,\"best_combo\":4,\"most_foes_in_a_shot\":2}";
    CHECK(KdcStatsParse(both, strlen(both), &again) && again.quick_holes == 1 && again.best_sweep == 2);
    const char *odd = "{\"version\":1,\"holes\":-4,\"shots\":\"x\",\"longest_shot\":-1,\"records\":{\"a b\":{\"best\":1},\"x/1/1\":{\"best\":2,\"medal\":9}}}";
    CHECK(KdcStatsParse(odd, strlen(odd), &again) && !again.holes && !again.shots && again.record_count == 1 && !again.record[0].medal);
}

int main(void)
{
    Counting();
    File();
    puts("career statistics passed");
    return 0;
}
