/* The career statistics, without the game. docs/career-stats.md. */
#include "career_stats.h"

#include "decomp_shot_state.h"
#include "pack_reader.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { VERSION = 1 };

static const char *const kAbilities[KDC_STATS_ABILITIES] = {
    "", "stone", "parasol", "fireball", "needle", "tornado", "wheel", "spark", "hi-jump", "freeze", "ufo",
};

/* The plain numbers, by their names in the file. */
static const struct { const char *name; size_t at; } kCounts[] = {
#define COUNT(name, field) {name, offsetof(KdcStats, field)}
    COUNT("holes", holes), COUNT("shots", shots), COUNT("holes_in_one", holes_in_one), COUNT("quick_holes", quick_holes),
    COUNT("foes", foes), COUNT("most_foes_in_a_shot", best_sweep),
    COUNT("cpu_wins", cpu_wins), COUNT("cpu_losses", cpu_losses), COUNT("cpu_ties", cpu_ties),
    COUNT("versus_matches", versus), COUNT("net_wins", net_wins), COUNT("net_losses", net_losses),
    COUNT("net_ties", net_ties),
#undef COUNT
};
enum { COUNTS = sizeof(kCounts) / sizeof(kCounts[0]), MOST = 1000000000 };

static int *Count(KdcStats *stats, int i) { return (int *)((char *)stats + kCounts[i].at); }

/* ---- The file ---- */

static int Whole(const KdcJson *object, const char *key)
{
    const long value = KdcJsonIndex(object, key, MOST, 0);
    return value < 0 ? 0 : (int)value;
}

/* Keys are written without escapes, so they may hold only this. */
static bool GoodKey(const char *key)
{
    const size_t length = strlen(key);
    if (!length || length >= KDC_STATS_KEY) return false;
    for (const char *c = key; *c; ++c)
        if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '/' || *c == '+' || *c == '-')) return false;
    return true;
}

bool KdcStatsParse(const char *json, size_t length, KdcStats *out)
{
    memset(out, 0, sizeof(*out));
    KdcJsonText *text = KdcJsonRead(json, length, 5 * KDC_STATS_RECORDS + 200);
    const KdcJson *root = text ? text->root : NULL;
    const bool good = root && root->kind == J_OBJECT && KdcJsonIndex(root, "version", MOST, 0) == VERSION;
    if (good) {
        for (int i = 0; i < COUNTS; ++i) *Count(out, i) = Whole(root, kCounts[i].name);
        /* The first files had two names for a quick hole, by how quick it was. */
        if (!KdcJsonMember(root, "quick_holes")) out->quick_holes = Whole(root, "eagles") + Whole(root, "albatrosses");
        if (!KdcJsonMember(root, "most_foes_in_a_shot")) out->best_sweep = Whole(root, "best_combo");
        const KdcJson *way = KdcJsonMember(root, "longest_shot");
        if (way && way->kind == J_NUMBER && way->number >= 0 && way->number < 1e6) out->longest_shot = way->number;
        const KdcJson *used = KdcJsonMember(root, "abilities");
        for (int i = 1; used && used->kind == J_OBJECT && i < KDC_STATS_ABILITIES; ++i) out->ability[i] = Whole(used, kAbilities[i]);
        const KdcJson *records = KdcJsonMember(root, "records");
        for (const KdcJson *r = records && records->kind == J_OBJECT ? records->child : NULL;
             r && out->record_count < KDC_STATS_RECORDS; r = r->next) {
            if (r->kind != J_OBJECT || !r->key || !GoodKey(r->key) || KdcStatsFind(out, r->key)) continue;
            KdcStatsRecord *to = &out->record[out->record_count];
            snprintf(to->key, sizeof(to->key), "%s", r->key);
            to->best = Whole(r, "best");
            to->times = Whole(r, "times");
            to->medal = Whole(r, "medal") > 3 ? 0 : Whole(r, "medal");
            if (to->best) ++out->record_count;
            else memset(to, 0, sizeof(*to));
        }
    }
    free(text);
    return good;
}

typedef struct { char *text; size_t size, length; bool full; } Out;
static void Put(Out *out, const char *format, ...)
{
    if (out->full) return;
    va_list arguments;
    va_start(arguments, format);
    const int length = vsnprintf(out->text + out->length, out->size - out->length, format, arguments);
    va_end(arguments);
    if (length < 0 || (size_t)length >= out->size - out->length) out->full = true;
    else out->length += (size_t)length;
}

size_t KdcStatsFormat(const KdcStats *stats, char *text, size_t size)
{
    Out out = {text, size, 0, size == 0};
    Put(&out, "{\n  \"version\": %d,\n", VERSION);
    for (int i = 0; i < COUNTS; ++i) Put(&out, "  \"%s\": %d,\n", kCounts[i].name, *Count((KdcStats *)stats, i));
    /* In hundredths, so that no locale writes a comma. */
    const long way = lround(stats->longest_shot * 100);
    Put(&out, "  \"longest_shot\": %ld.%02ld,\n  \"abilities\": {", way / 100, way % 100);
    for (int i = 1; i < KDC_STATS_ABILITIES; ++i) Put(&out, "%s\"%s\": %d", i > 1 ? ", " : "", kAbilities[i], stats->ability[i]);
    Put(&out, "},\n  \"records\": {");
    for (int i = 0; i < stats->record_count; ++i) {
        const KdcStatsRecord *r = &stats->record[i];
        Put(&out, "%s\n    \"%s\": {\"best\": %d, \"times\": %d", i ? "," : "", r->key, r->best, r->times);
        if (r->medal) Put(&out, ", \"medal\": %d", r->medal);
        Put(&out, "}");
    }
    Put(&out, "%s}\n}\n", stats->record_count ? "\n  " : "");
    return out.full ? 0 : out.length;
}

void KdcStatsLoad(const char *path, KdcStats *out)
{
    enum { LARGEST = 4 << 20 };
    memset(out, 0, sizeof(*out));
    FILE *file = fopen(path, "rb");
    if (!file) return;
    char *text = malloc(LARGEST);
    const size_t length = text ? fread(text, 1, LARGEST, file) : 0;
    fclose(file);
    if (text && !KdcStatsParse(text, length, out)) {
        char kept[1100];
        snprintf(kept, sizeof(kept), "%s.bad", path);
        remove(kept);
        if (!rename(path, kept)) fprintf(stderr, "Statistics: %s could not be read; it is kept as %s\n", path, kept);
    }
    free(text);
}

bool KdcStatsSave(const char *path, const KdcStats *stats)
{
    const size_t size = 4096 + (size_t)stats->record_count * 128;
    char *text = malloc(size), fresh[1100];
    const size_t length = text ? KdcStatsFormat(stats, text, size) : 0;
    snprintf(fresh, sizeof(fresh), "%s.new", path);
    FILE *file = length ? fopen(fresh, "wb") : NULL;
    bool good = file && fwrite(text, 1, length, file) == length;
    if (file && fclose(file)) good = false;
    free(text);
    /* Never a half-written file in the place of a good one. */
    if (good) good = KdcReplaceFile(fresh, path);
    if (file && !good) remove(fresh);
    return good;
}

/* ---- Records ---- */

void KdcStatsKey(char out[KDC_STATS_KEY], const char *set, int course, int hole, const char *rules)
{
    snprintf(out, KDC_STATS_KEY, "%s/%d/%d%s%s", set, course, hole, *rules ? "+" : "", rules);
}

const KdcStatsRecord *KdcStatsFind(const KdcStats *stats, const char *key)
{
    for (int i = 0; i < stats->record_count; ++i)
        if (!strcmp(stats->record[i].key, key)) return &stats->record[i];
    return NULL;
}

bool KdcStatsPut(KdcStats *stats, const char *key, int strokes, int medal)
{
    if (strokes < 1 || !GoodKey(key)) return false;
    KdcStatsRecord *r = (KdcStatsRecord *)KdcStatsFind(stats, key);
    if (!r) {
        if (stats->record_count == KDC_STATS_RECORDS) return false;
        r = &stats->record[stats->record_count++];
        memset(r, 0, sizeof(*r));
        snprintf(r->key, sizeof(r->key), "%s", key);
    }
    ++r->times;
    if (medal > r->medal) r->medal = medal;
    if (r->best && strokes >= r->best) return false;
    r->best = strokes;
    return true;
}

int KdcStatsFavourite(const KdcStats *stats)
{
    int best = 0;
    for (int i = 1; i < KDC_STATS_ABILITIES; ++i)
        if (stats->ability[i] > (best ? stats->ability[best] : 0)) best = i;
    return best;
}

/* ---- One hole ---- */

void KdcStatsHoleBegin(KdcStatsHole *hole, int seat)
{
    memset(hole, 0, sizeof(*hole));
    hole->started = true;
    hole->seat = seat;
}

static int Foes(const KdcHudSnapshot *hud)
{
    int count = 0;
    for (int i = 0; i < hud->foes; ++i) count += !hud->foe[i].star;
    return count;
}

void KdcStatsHoleFrame(KdcStatsHole *hole, const KdcHudSnapshot *now)
{
    if (!hole->started || !now->active) return;
    const KdcHudSnapshot *was = &hole->last;
    const KdcHudPlayer *own = &now->player[hole->seat], *other = &now->player[!hole->seat];
    const int foes = Foes(now);
    if (!was->active) {
        hole->foes_first = hole->foes_now = foes;
        hole->shot = now->shot;
        hole->last = *now;
        return;
    }
    const bool turn = !now->versus || now->turn == hole->seat;
    if (now->shot != hole->shot || now->turn != was->turn) {
        hole->shot = now->shot;
        hole->sweep = 0;
        hole->way = 0;
        hole->spent = false;
    }
    /* The last enemy becomes the cup: nobody defeated it. */
    const int gone = hole->foes_now - foes - (now->open_cup && !was->open_cup && foes == 0);
    if (gone > 0 && turn) {
        hole->defeated += gone;
        hole->sweep += gone;
        if (hole->sweep > hole->best_sweep) hole->best_sweep = hole->sweep;
    }
    hole->foes_now = foes;
    if (foes > hole->foes_first) hole->foes_first = foes;
    if (own->rolling) {
        const float step = hypotf(own->x - was->player[hole->seat].x, own->y - was->player[hole->seat].y);
        if (step < 1) hole->way += step;
        if (hole->way > hole->longest) hole->longest = hole->way;
        if (own->ability_spent && !was->player[hole->seat].ability_spent && !hole->spent &&
            was->player[hole->seat].ability < KDC_STATS_ABILITIES) {
            hole->spent = true;
            ++hole->ability[was->player[hole->seat].ability];
        }
    }
    if (own->energy == 1 || (now->versus && other->hole_stars + other->stars >= own->hole_stars + own->stars + 3)) hole->behind = 1;
    hole->last = *now;
}

unsigned KdcStatsHoleEnd(KdcStats *stats, const KdcStatsHole *hole, int strokes, bool won)
{
    unsigned feats = 0;
    if (!hole->started || strokes < 1) return 0;
    ++stats->holes;
    stats->shots += strokes;
    stats->foes += hole->defeated;
    if (hole->best_sweep > stats->best_sweep) stats->best_sweep = hole->best_sweep;
    if (hole->longest > stats->longest_shot) stats->longest_shot = hole->longest;
    for (int i = 1; i < KDC_STATS_ABILITIES; ++i) stats->ability[i] += hole->ability[i];
    if (hole->best_sweep >= 3) feats |= KDC_FEAT_SWEEP;
    if (won) {
        if (strokes == 1) { ++stats->holes_in_one; feats |= KDC_FEAT_HOLE_IN_ONE; }
        else if (strokes <= hole->foes_first) { ++stats->quick_holes; feats |= KDC_FEAT_QUICK; }
        if (hole->behind) feats |= KDC_FEAT_COMEBACK;
    }
    return feats;
}

void KdcStatsFeatText(unsigned feats, int foes, char *out, size_t size)
{
    if (feats & KDC_FEAT_HOLE_IN_ONE) snprintf(out, size, "HOLE IN ONE!");
    else if (feats & KDC_FEAT_SWEEP) snprintf(out, size, "%d ENEMIES IN ONE SHOT!", foes);
    else snprintf(out, size, "%s", feats & (KDC_FEAT_QUICK | KDC_FEAT_QUICK_BEFORE) ? "QUICK CLEAR!" :
                  feats & KDC_FEAT_COMEBACK ? "COMEBACK!" : "");
}

int KdcStatsMedal(const uint8_t limits[4], int total)
{
    int medal = 0;
    while (medal < 3 && limits[medal] && limits[medal] >= total) ++medal;
    return medal;
}
