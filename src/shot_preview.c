/* See shot_preview.h and docs/trajectory-ribbon.md. */
#include "shot_preview.h"

#include "common_rtl.h"
#include "course_trajectory.h"
#include "cpu_opponent.h"
#include "cpu_seat.h"
#include "cpu_state.h"
#include "host_api.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include "kdc_config.h"
#include "netplay.h"
#include "offscreen.h"
#include "snes/cart.h"
#include "snes/snes.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEBOUNCE = 8,                    /* frames the aim rests before a shot is played */
    FRAMES_A_FRAME = 100,            /* off-screen frames in one of the game's */
    LONGEST = 900,                   /* frames of a flight */
    EVERY = 3,                       /* frames between two points of a path */
    CACHE = 96,
    KIND_CUP = 8, KIND_FOE = 0x40, KIND_FOE_END = 0x58, TASK_FOE = 0x49, OBJECTS = 32,
};
#define ELEVATION_STEP 23170.0

/* Everything a shot depends on that the player can change, and which shot it is. */
typedef struct Key {
    KdcCpuShot shot;
    unsigned map, hole, count, player;
} Key;
typedef struct Result {
    Key key;
    unsigned long used;              /* 0: free */
    unsigned frames;                 /* of the flight */
    unsigned hits;                   /* enemies met */
    KdcTrajectory path;
} Result;
typedef struct Outcome {
    bool over, cup, fell, water;
    unsigned foes, ability;
    double x, y, z;
} Outcome;

extern Snes *g_snes;
extern const uint8_t *g_rom;
static Result *cache;
static unsigned long uses;
static const Result *shown;          /* what the ribbon shows, while seen */
static int seen;                     /* the last frame somebody aimed */
static Key resting;
static unsigned rested;

/* The shot being played. */
static KdcOffscreen console;
static KdcCpuSeat seat;
static Result playing;
static bool busy, moved;
static unsigned foes, previous_vz;
/* The shot in the running game, for KDC_TRAJECTORY_DUMP. */
static FILE *dump;
static bool dumping, following, live_moved;
static const char *predicted_as = "aimed";

bool KdcShotPreviewEnabled(void)
{
    return KdcSettingsCurrent()->true_physics && !KdcNetplayGated();
}

static unsigned Word(const uint8_t *r, unsigned a) { return KdcCpuWord(r, a); }
static double Height(const uint8_t *r, unsigned fraction, unsigned level)
{ return KdcCpuFixed(r, fraction, level) * 65536.0 / ELEVATION_STEP; }

static unsigned Foes(const uint8_t *r)
{
    unsigned count = 0;
    for (unsigned i = 0; i < 2 * OBJECTS; i += 2) {
        const unsigned kind = Word(r, OBJECT_KIND + i), slot = Word(r, OBJECT_TASK + i);
        if (kind == 0xffff) break;
        count += kind >= KIND_FOE && kind < KIND_FOE_END && slot < 128 && !(slot & 1) &&
                 Word(r, TASK_TYPE + slot) == TASK_FOE;
    }
    return count;
}

static Outcome Read(const uint8_t *r, unsigned player, bool *has_moved)
{
    Outcome o = {0};
    o.cup = Word(r, PLAYER_SINKING + player) != 0;
    o.fell = Word(r, PLAYER_FELL_OUT + player) & 1;
    o.water = Word(r, PLAYER_IN_WATER + player) != 0;
    if (!Word(r, PLAYER_STOPPED + player)) *has_moved = true;
    const bool stopped = *has_moved && Word(r, PLAYER_STOPPED + player) &&
        (!Word(r, TWO_PLAYER) || Word(r, PLAYER_STOPPED + (player ^ 2)));
    o.over = o.cup || o.fell || stopped;
    o.foes = Foes(r);
    o.ability = Word(r, PLAYER_ABILITY + player);
    o.x = KdcCpuFixed(r, PLAYER_X_FRACTION + player, PLAYER_X_CELL + player);
    o.y = KdcCpuFixed(r, PLAYER_Y_FRACTION + player, PLAYER_Y_CELL + player);
    o.z = Height(r, PLAYER_Z_FRACTION + player, PLAYER_Z_LEVEL + player);
    return o;
}

/* ---- Playing a shot off-screen ------------------------------------------------------- */

static void Watch(void *context, KdcOffscreen *c, uint32_t pc)
{ KdcCpuSeatObserve(context, c->cpu.ram, pc); }

static void Record(const uint8_t *r, const Outcome *o, bool bounce, bool last)
{
    KdcTrajectory *path = &playing.path;
    if (path->count >= KDC_TRAJECTORY_POINTS) return;
    if (!bounce && !last && playing.frames % EVERY) return;
    double ground = Height(r, FLOOR_FRACTION, FLOOR_LEVEL);
    if (!(ground <= o->z) || ground < o->z - 60) ground = o->z;
    path->points[path->count++] = (KdcTrajectoryPoint){o->x, o->y, o->z, ground, bounce};
}

static void Dump(const char *kind, const Key *key, const Outcome *o, unsigned frames,
                 const KdcTrajectory *path)
{
    if (!dumping) {
        dumping = true;
        const char *name = getenv("KDC_TRAJECTORY_DUMP");
        if (name && *name && !(dump = fopen(name, "w")))
            fprintf(stderr, "KDC_TRAJECTORY_DUMP: cannot write %s\n", name);
    }
    if (!dump) return;
    fprintf(dump, "{\"kind\": \"%s\", \"frame\": %d, \"angle\": %u, \"loft\": %u, \"spin\": [%u, %u], "
            "\"power\": %u, \"end\": \"%s\", \"cell\": [%d, %d], \"at\": [%.5f, %.5f, %.5f], "
            "\"foes\": %u, \"ability\": %u, \"flight\": %u",
            kind, snes_frame_counter, key->shot.angle, key->shot.loft, key->shot.spin_x,
            key->shot.spin_y, key->shot.power,
            o->cup ? "cup" : o->fell ? "fall" : o->water ? "water" : o->over ? "rest" : "open",
            (int)floor(o->x), (int)floor(o->y), o->x, o->y, o->z, o->foes, o->ability, frames);
    if (path) {
        fputs(", \"path\": [", dump);
        for (unsigned i = 0; i < path->count; ++i)
            fprintf(dump, "%s[%.3f, %.3f, %.3f]", i ? ", " : "", path->points[i].x,
                    path->points[i].y, path->points[i].z);
        fputc(']', dump);
    }
    fputs("}\n", dump);
    fflush(dump);
}

static void Finish(const Outcome *o)
{
    busy = false;
    KdcTrajectory *path = &playing.path;
    path->end = o->cup ? KDC_END_CUP : o->fell ? KDC_END_FALL : o->water ? KDC_END_WATER
              : o->over ? KDC_END_REST : KDC_END_OPEN;
    path->predicted = true;
    if (o->cup) {
        path->cup = true;
        path->cup_x = floor(o->x) + 0.5;
        path->cup_y = floor(o->y) + 0.5;
        path->cup_z = o->z;
    }
    Dump(predicted_as, &playing.key, o, playing.frames, path);
    if (path->count < 2) return;
    Result *slot = &cache[0];
    for (unsigned i = 1; i < CACHE; ++i) if (cache[i].used < slot->used) slot = &cache[i];
    *slot = playing;
    slot->used = ++uses;
}

/* `pc` is where the running game is: the aim, the spin or the power. */
static void Begin(const CpuState *cpu, uint32_t pc, KdcCpuPhase phase, const Key *key)
{
    if (!cache) cache = calloc(CACHE, sizeof(*cache));
    if (!console.cpu.ram) console.cpu.ram = malloc(KDC_OFFSCREEN_RAM);
    if (!cache || !console.cpu.ram || !g_snes || !g_snes->cart ||
        !KdcOffscreenSetRom(g_rom, g_snes->cart->type == CART_LOROM ? g_snes->cart->romSize : 0) ||
        !KdcOffscreenWatch(kdc_cpu_seat_sites, KDC_CPU_SEAT_SITES)) return;
    memset(&seat, 0, sizeof(seat));
    seat.phase = phase;
    seat.planned = true;
    seat.shot = key->shot;
    playing.key = *key;
    playing.frames = playing.hits = playing.path.count = 0;
    playing.path.cup = false;
    moved = false;
    previous_vz = 0;
    foes = Foes(cpu->ram);
    KdcOffscreenBegin(&console, console.cpu.ram, cpu, cpu->ram, pc);
    busy = KdcOffscreenFinishFrame(&console, Watch, &seat);
}

static void Play(unsigned frames)
{
    for (unsigned waited = 0; busy && waited < frames; ++waited) {
        console.pads[0] = console.pads[1] = 0;
        const uint8_t *r = console.cpu.ram;
        if (!KdcOffscreenFrame(&console, Watch, &seat)) { busy = false; return; }
        if (seat.phase != KDC_SEAT_FLIGHT) continue;
        const Outcome o = Read(r, playing.key.player, &moved);
        const unsigned vz = Word(r, VELOCITY_Z);
        const bool bounce = (previous_vz & 0x8000) && !(vz & 0x8000) && moved;
        previous_vz = vz;
        if (o.foes < foes) playing.hits += foes - o.foes;
        foes = o.foes;
        const bool over = o.over || ++playing.frames >= LONGEST;
        if (moved) Record(r, &o, bounce, over);
        if (over) Finish(&o);
    }
}

/* ---- The running game ---------------------------------------------------------------- */

static bool Same(const Key *a, const Key *b) { return !memcmp(a, b, sizeof(*a)); }

static const Result *Find(const Key *key)
{
    for (unsigned i = 0; cache && i < CACHE; ++i)
        if (cache[i].used && Same(&cache[i].key, key)) {
            cache[i].used = ++uses;
            return &cache[i];
        }
    return NULL;
}

static Key Aimed(const uint8_t *r)
{
    Key key;
    memset(&key, 0, sizeof(key));
    key.shot = (KdcCpuShot){Word(r, AIM_ANGLE) % 360, Word(r, LOFT), Word(r, CHOSEN_SPIN_SIDE),
                            Word(r, CHOSEN_SPIN_AHEAD), Word(r, POWER_MAX)};
    key.map = Word(r, MAP_ID);
    key.hole = Word(r, HOLE);
    key.count = Word(r, SHOT_COUNT);
    key.player = Word(r, TURN_PLAYER) & 2;
    return key;
}

static Key Hit(const uint8_t *r)
{
    Key key = Aimed(r);
    key.shot.spin_x = Word(r, SPIN_SIDE);
    key.shot.spin_y = Word(r, SPIN_AHEAD);
    key.shot.power = Word(r, POWER);
    return key;
}

/* What the live shot came to, next to its prediction. */
static void Follow(const uint8_t *r)
{
    static Key key;
    static unsigned frames;
    if (!following) {
        following = true;
        live_moved = false;
        frames = 0;
        key = Hit(r);
        return;
    }
    ++frames;
    const Outcome o = Read(r, key.player, &live_moved);
    if (!o.over) return;
    Dump("played", &key, &o, frames, NULL);
    following = false;
}

static void Observe(CpuState *cpu, uint32_t pc)
{
    uint8_t *r = cpu->ram;
    if (!KdcShotPreviewEnabled() || !snesrecomp_host_frame_is_live()) return;
    const uint32_t at = pc & 0x7fffff;
    if (at == KDC_SITE(KdcFlowShotCommitted)) {
        busy = false;                /* the ribbon goes with the meter */
        shown = NULL;
        following = false;
        if (!getenv("KDC_TRAJECTORY_DUMP")) return;
        /* The shot as it is hit, then what comes of it. */
        const Key hit = Hit(r);
        predicted_as = "hit";
        Begin(cpu, pc, KDC_SEAT_FLIGHT, &hit);
        Play(2 * LONGEST);
        busy = false;                /* never carry an unfinished one into the next aim */
        predicted_as = "aimed";
        Follow(r);
        return;
    }
    if (KdcCpuDifficulty() && KdcCpuOwnTurn(r)) return;
    if (Word(r, FINAL_BATTLE) || Word(r, LESSON)) return;
    Key key = Aimed(r);
    seen = snes_frame_counter;
    if (at == KDC_SITE(KdcFlowAimFrame)) {
        /* A shot is only played for an aim that rests, and then only once. */
        if (!Same(&key, &resting)) {
            resting = key;
            rested = 0;
            busy = false;
        }
        const Result *known = Find(&key);
        shown = known;
        if (!known && !busy && ++rested > DEBOUNCE) Begin(cpu, pc, KDC_SEAT_THINK, &key);
        else if (!known && busy) Play(FRAMES_A_FRAME);
        return;
    }
    /* The spin marker and the power meter never rest: finish one shot, then play the one of
     * that moment. After a sweep or two they are all known. */
    const bool power = at == KDC_SITE(KdcFlowPowerFrame);
    key = Hit(r);
    if (!power) key.shot.power = Word(r, POWER_MAX);
    if (power && !key.shot.power) return;
    if (busy) Play(FRAMES_A_FRAME);
    const Result *known = Find(&key);
    if (known) shown = known;
    else if (!busy) Begin(cpu, pc, power ? KDC_SEAT_POWER : KDC_SEAT_SPIN, &key);
}

bool KdcShotPreviewTrajectory(KdcTrajectory *trajectory)
{
    if (!KdcShotPreviewEnabled() || !shown || !shown->used || snes_frame_counter - seen > 2 ||
        snes_frame_counter < seen) return false;
    *trajectory = shown->path;
    return true;
}

void KdcShotPreviewFrameEnd(const uint8_t *ram)
{
    if (following && snesrecomp_host_frame_is_live()) Follow(ram);
}

void KdcShotPreviewReset(void)
{
    busy = following = false;
    shown = NULL;
    rested = 0;
    memset(&resting, 0, sizeof(resting));
    if (cache) for (unsigned i = 0; i < CACHE; ++i) cache[i].used = 0;
}

void KdcShotPreviewInitialize(void)
{
    static const uint32_t sites[] = {AT(KdcFlowAimFrame), AT(KdcFlowSpinFrame),
                                     AT(KdcFlowPowerFrame), AT(KdcFlowShotCommitted)};
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!KdcFlowOn(sites[i], Observe)) {
            fputs("Unable to register the shot preview\n", stderr);
            abort();
        }
}
