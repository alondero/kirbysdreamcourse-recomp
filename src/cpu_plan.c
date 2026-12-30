/* Shot planning for the CPU opponent.
 *
 * First the game's own aiming guide judges many candidate shots; it knows the course, but no
 * abilities, moving enemies or collisions. Then the best few are played to their end
 * off-screen, by the same hands that will play the shot, and what happened decides: see
 * offscreen.h, cpu_seat.h. No physics is written here. Every budget is a count and never a
 * clock, so that a turn repeats exactly. */
#include "cpu_plan.h"
#include "cpu_opponent.h"
#include "cpu_preview.h"
#include "decomp_routines.h"
#include "decomp_scene_memory.h"
#include "offscreen.h"
#include "snes_overlay_draw.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The path of the guide: whole cells and levels, after the fractions of the shared map. */
enum { POINT_X = 0xbb46, POINT_Y = 0xc346, POINT_Z = 0xcb46 };

#define MAX_CANDIDATES 128u
#define MAX_POINTS 1024u
#define MAX_RANKED 256u
#define MAX_FINALISTS 8u
#define CHECKPOINTS 14u              /* of a flight, this many frames apart: */
#define CHECKPOINT_GAP 64u
#define LONGEST_FLIGHT 900u
#define PI 3.14159265358979323846

/* By difficulty. Easy keeps to direct ground shots; Medium adds low lofts and spin; Hard
 * adds banks and high lofts. Handicaps do the rest. */
typedef struct {
    unsigned targets, lofts, step;
    bool banks, spin;
    unsigned previews;               /* a frame */
    unsigned finalists;              /* played off-screen */
    unsigned timings;                /* moments to try the ability, for each finalist */
    unsigned rollout;                /* off-screen frames a frame */
    unsigned frames;                 /* the length of planning */
} Policy;
static const Policy policies[4] = {
    {0},
    {.targets = 3, .step = 4, .previews = 4, .frames = 16},
    {.targets = 4, .lofts = 1, .step = 2, .spin = true, .previews = 8,
     .finalists = 3, .rollout = 120, .frames = 28},
    {.targets = 4, .lofts = 2, .step = 1, .banks = true, .spin = true, .previews = 16,
     .finalists = MAX_FINALISTS, .timings = 5, .rollout = 160, .frames = 36},
};

/* The turn. */
static const Policy *policy;
static unsigned difficulty, max_power, horizon, bounces;
static bool abilities;
static CpuState regs;
static uint8_t *image;
static KdcCpuTargets targets;
static KdcCpuPlan plan;

/* Candidates for the guide, and how it judged them, best first. */
static KdcCpuShot queue[MAX_CANDIDATES];
static struct { KdcCpuShot shot; double score; } ranked[MAX_RANKED];
static unsigned queued, evaluated, ranked_count;
static bool refined;
static KdcCpuPoint path[MAX_POINTS];

static unsigned Word(const uint8_t *r, unsigned a) { return KdcCpuWord(r, a); }
static double Fixed(const uint8_t *r, unsigned lo, unsigned hi) { return KdcCpuFixed(r, lo, hi); }

/* ---- Candidates ------------------------------------------------------------------- */

static void Enqueue(KdcCpuShot s)
{
    if (queued >= MAX_CANDIDATES) return;
    if (s.power < 1) s.power = 1;
    if (s.power > max_power) s.power = max_power;
    for (unsigned i = 0; i < queued; ++i)
        if (!memcmp(&queue[i], &s, sizeof(s))) return;
    queue[queued++] = s;
}

/* The angles of the chosen targets, nearest first, and banks off to the sides. Then direct,
 * banked and lofted approaches at a spread of powers. */
static void Prepare(const uint8_t *r)
{
    const Policy *p = policy;
    max_power = Word(r, POWER_MAX);
    if (!max_power || max_power > 63) max_power = 63;
    /* The guide handicap (3, 2 or 1 lofted bounces) also sets how far ahead
     * the CPU judges a roll: all of it, about half, or the on-screen guide. */
    bounces = Word(r, MARKERS_ALLOWED);
    if (bounces < 1 || bounces > 3) bounces = 3;
    horizon = bounces == 3 ? 240 : bounces == 2 ? 120 : 40;
    KdcCpuCollectTargets(r, &targets);
    double ox = Fixed(r, PLAYER_X_FRACTION + PLAYER_2, PLAYER_X_CELL + PLAYER_2);
    double oy = Fixed(r, PLAYER_Y_FRACTION + PLAYER_2, PLAYER_Y_CELL + PLAYER_2);
    unsigned angles[8], angle_count = 0, chosen = 0;
    for (unsigned j = 0; j < targets.count && j < p->targets; ++j) {
        double nearest = 1e30;
        unsigned next = KDC_CPU_TARGETS;
        for (unsigned t = 0; t < targets.count; ++t) {
            if ((chosen & (1u << t)) || (targets.open && !targets.cup[t])) continue;
            double dx = targets.at[t].x - ox, dy = targets.at[t].y - oy, d = dx * dx + dy * dy;
            if (targets.gives_ability[t]) d /= 1.08; /* A small preference, not a long detour. */
            if (d < nearest) { nearest = d; next = t; }
        }
        if (next == KDC_CPU_TARGETS) break;
        chosen |= 1u << next;
        int a = (int)lround(atan2(targets.at[next].y - oy, targets.at[next].x - ox) * 180 / PI);
        angles[angle_count++] = (unsigned)((a + 360) % 360);
    }
    if (!angle_count) angles[angle_count++] = Word(r, AIM_ANGLE) % 360;
    if (p->banks) {
        angles[angle_count++] = (angles[0] + 45) % 360;
        angles[angle_count++] = (angles[0] + 315) % 360;
    }
    queued = evaluated = 0;
    ranked_count = 0;
    refined = false;
    for (unsigned a = 0; a < angle_count; ++a)
        for (unsigned step = 1; step <= 5; ++step)
            for (unsigned loft = 0; loft <= p->lofts; ++loft)
                Enqueue((KdcCpuShot){angles[a], loft * 30, 6, 6, (max_power * step + 4) / 5});
}

/* Read the preview path. Past the CPU's look-ahead, continue it in a straight
 * line, slowing as the guide itself shows (or at the usual rolling rate). The
 * guess cannot see walls or slopes: that is the cost of a shorter guide. */
static unsigned ReadPath(const uint8_t *r)
{
    unsigned count = Word(r, POINT_COUNT);
    if (!count || count > 512) return 0;
    for (unsigned i = 0; i < count; ++i) {
        unsigned o = i * 2;
        path[i] = (KdcCpuPoint){Fixed(r, POINT_X_FRACTION + o, POINT_X + o),
                                Fixed(r, POINT_Y_FRACTION + o, POINT_Y + o),
                                Fixed(r, POINT_Z_FRACTION + o, POINT_Z + o)};
    }
    if (count < 3) return count;
    KdcCpuPoint a = path[count - 2], b = path[count - 1];
    double vx = b.x - a.x, vy = b.y - a.y, v = sqrt(vx * vx + vy * vy);
    if (v < 1e-4) return count;
    double v0 = hypot(path[1].x - path[0].x, path[1].y - path[0].y);
    double decel = (v0 - v) / (count - 2);
    if (decel < KDC_CPU_DECEL / 4) decel = KDC_CPU_DECEL;
    double ux = vx / v, uy = vy / v;
    while (count < MAX_POINTS && (v -= decel) > 0) {
        b.x += ux * v;
        b.y += uy * v;
        path[count++] = b;
    }
    return count;
}

static double Score(const uint8_t *r, const KdcCpuShot *s)
{
    unsigned count = ReadPath(r);
    if (!count || !targets.count) return -1e20;
    double score = 0, nearest = 1e20;
    KdcCpuPoint end = path[count - 1];
    bool outside = end.x < 0 || end.y < 0 || end.x >= Word(r, COURSE_WIDTH) ||
                   end.y >= Word(r, COURSE_HEIGHT);
    bool planned_drop = false;
    /* Hard can deliberately loft over the cup and use Stone to drop into
     * it. This only proposes the shot: a rollout tells whether it works. */
    bool stone_drop = difficulty == KDC_CPU_HARD && abilities && s->loft &&
                      Word(image, ABILITY) == 1 && !(Word(image, ABILITY_SPENT) & 0x8000);
    double angle = s->angle * PI / 180;
    for (unsigned t = 0; t < targets.count; ++t) {
        if (targets.open && !targets.cup[t]) continue;
        double distance = 1e20, drop_distance = 1e20, previous_forward = 0;
        for (unsigned i = 0; i < count; ++i) {
            KdcCpuPoint q = path[i];
            double dx = q.x - targets.at[t].x, dy = q.y - targets.at[t].y, dz = q.z - targets.at[t].z;
            double d = dx * dx + dy * dy + dz * dz;
            if (stone_drop && targets.cup[t] && i < Word(r, POINT_COUNT) && dz > 0.25 &&
                dx * dx + dy * dy < drop_distance)
                drop_distance = dx * dx + dy * dy;
            if (targets.cup[t] && i) {
                double vx = q.x - path[i - 1].x, vy = q.y - path[i - 1].y;
                d += 4 * (vx * vx + vy * vy); /* A soft entry beats a fast pass. */
            }
            if (difficulty == KDC_CPU_EASY) {
                /* Easy only trusts the initial straight, forward corridor. */
                double fx = q.x - path[0].x, fy = q.y - path[0].y;
                double forward = fx * cos(angle) + fy * sin(angle);
                if (fabs(fx * sin(angle) - fy * cos(angle)) > 0.35 ||
                    forward + 0.01 < previous_forward) break;
                previous_forward = forward;
            }
            if (d < distance) distance = d;
        }
        if (distance < 0.20) score += 100 + (targets.gives_ability[t] ? 8 : 0);
        else if (drop_distance < 0.04) {
            score += 92;
            distance = drop_distance;
            planned_drop = true;
        }
        if (distance < nearest) nearest = distance;
    }
    /* A planned Stone drop stops before the unused tail of the guide. */
    if (outside && !planned_drop) score -= 500;
    /* Prefer closer approaches and modest power when predicted hits tie. */
    return score - sqrt(nearest) * 10 - s->power * 0.01;
}

static void Refine(void)
{
    const Policy *p = policy;
    KdcCpuShot centre = ranked[0].shot;
    queued = evaluated = 0;
    for (int da = -2; da <= 2; ++da)
        for (int dp = -3; dp <= 3; dp += 3) {
            KdcCpuShot s = centre;
            s.angle = (unsigned)(((int)s.angle + da * (int)p->step + 360) % 360);
            s.power = (unsigned)((int)s.power + dp < 1 ? 1 : (int)s.power + dp);
            Enqueue(s);
        }
    if (p->spin) {
        static const unsigned spins[][2] = {{3, 6}, {9, 6}, {6, 3}, {6, 9}};
        for (unsigned i = 0; i < 4; ++i) {
            if (!centre.loft && spins[i][1] != 6) continue; /* Top/backspin acts on landing. */
            KdcCpuShot s = centre;
            s.spin_x = spins[i][0];
            s.spin_y = spins[i][1];
            Enqueue(s);
        }
    }
    refined = true;
}

/* Judge one candidate; earlier ones win ties. */
static void Judge(void)
{
    const KdcCpuShot s = queue[evaluated++];
    ++plan.previews;
    const uint8_t *r = KdcCpuPreview(&regs, image, &s, horizon, bounces);
    if (!r || ranked_count == MAX_RANKED) return;
    for (unsigned i = 0; i < ranked_count; ++i)
        if (!memcmp(&ranked[i].shot, &s, sizeof(s))) return;
    const double score = Score(r, &s);
    unsigned at = ranked_count++;
    for (; at && ranked[at - 1].score < score; --at) ranked[at] = ranked[at - 1];
    ranked[at].shot = s;
    ranked[at].score = score;
}

/* ---- Rollouts --------------------------------------------------------------------- */

typedef struct { KdcOffscreen console; KdcCpuSeat seat; bool moved; } Playing;

/* A shot to play. First each is played without touching an ability it holds. */
typedef struct {
    KdcCpuShot shot;
    double worth;                    /* of that flight; and what was seen in it: */
    unsigned rules_frame, closest_frame, flight_frames;
    Playing checkpoints[CHECKPOINTS];
    unsigned checkpoint_count;
} Finalist;
/* Then again from a checkpoint, with B at some moment. */
typedef struct { Finalist *of; KdcCpuPress press; unsigned frame; } Retry;

static Playing base, playing;
static Finalist finalists[MAX_FINALISTS], *finalist;
static Retry retries[MAX_FINALISTS * 6];
static unsigned finalist_count, played, retry_count, retried;
static bool retrying;
static double closest;
static unsigned plain_end;            /* off-screen frames after which an ability gets the rest */
static enum { PREVIEWS, BASE, NEXT, PLAY, DONE } stage;

bool KdcCpuShotOver(const KdcCpuSeat *seat, const uint8_t *r, bool *moved)
{
    if (seat->phase != KDC_SEAT_FLIGHT) return false;
    /* Won; off the course. */
    if (Word(r, HOLE_WINNER) != 0xffff || Word(r, PLAYER_2_FELL_OUT) & 1) return true;
    if (!Word(r, PLAYER_2_STOPPED)) *moved = true;
    return *moved && Word(r, PLAYER_STOPPED) && Word(r, PLAYER_2_STOPPED) && !Word(r, SINKING);
}
KdcCpuOutcome KdcCpuReadOutcome(const uint8_t *r)
{
    KdcCpuOutcome o;
    memset(&o, 0, sizeof(o));
    o.winner = Word(r, HOLE_WINNER);
    o.fell = Word(r, PLAYER_2_FELL_OUT) & 1;
    o.stars[0] = Word(r, PLAYER_STARS);
    o.stars[1] = Word(r, OTHER_PLAYER_STARS);
    for (unsigned i = 0; i < 6; ++i)
        memcpy(o.place + i * 2, r + PLAYER_X_FRACTION + PLAYER_2 + i * 4, 2);
    return o;
}

static double Worth(const uint8_t *r, const KdcCpuShot *shot, const KdcCpuOutcome *o)
{
    const double effort = shot->power * 0.01;
    if (o->winner == 1) return 1000 - effort;
    if (o->winner == 0) return -1000;    /* it has holed the other ball */
    double worth = 120 * ((double)o->stars[1] - Word(image, OTHER_PLAYER_STARS)) +
                   60 * ((double)Word(image, PLAYER_STARS) - o->stars[0]) - effort;
    if (o->fell) return worth - 400;
    if (Word(r, ABILITY)) worth += 8;     /* an ability for the next shot, as in the guide */
    KdcCpuTargets left;
    KdcCpuCollectTargets(r, &left);
    double x = Fixed(r, PLAYER_X_FRACTION + PLAYER_2, PLAYER_X_CELL + PLAYER_2);
    double y = Fixed(r, PLAYER_Y_FRACTION + PLAYER_2, PLAYER_Y_CELL + PLAYER_2), nearest = 1e20;
    for (unsigned t = 0; t < left.count; ++t)
        if (!left.open || left.cup[t]) nearest = fmin(nearest, hypot(left.at[t].x - x, left.at[t].y - y));
    return nearest < 1e20 ? worth - nearest * 10 : worth;
}

static void Watch(void *context, KdcOffscreen *console, uint32_t pc)
{ KdcCpuSeatObserve(context, console->cpu.ram, pc); }

static void CopyPlaying(Playing *to, const Playing *from)
{
    if (!to->console.cpu.ram && !(to->console.cpu.ram = malloc(KDC_OFFSCREEN_RAM))) {
        fputs("CPU planner: out of memory\n", stderr);
        abort();
    }
    KdcOffscreenCopy(&to->console, &from->console);
    to->seat = from->seat;
    to->moved = from->moved;
}

/* Sixteen buttons as the joypad registers have them: the first host button is the top bit. */
static uint16_t Joypad(unsigned pad)
{
    uint16_t v = 0;
    for (unsigned i = 0; i < 12; ++i) if (pad >> i & 1) v |= (uint16_t)(0x8000u >> i);
    return v;
}
static bool PlayFrame(Playing *p)
{
    ++plan.simulated_frames;
    p->console.pads[1] = Joypad(KdcCpuSeatPad(&p->seat, p->console.cpu.ram));
    return KdcOffscreenFrame(&p->console, Watch, &p->seat);
}

static bool HasAbility(void)
{
    const unsigned ability = Word(image, ABILITY);
    return abilities && ability >= 1 && ability <= 10 && !(Word(image, ABILITY_SPENT) & 0x8000);
}

static void AddFinalist(KdcCpuShot shot)
{
    if (finalist_count == policy->finalists) return;
    finalists[finalist_count++].shot = shot;
}
/* An ability can carry a ball that the guide sees fall short. */
static void AddHardShots(void)
{
    const double x = Fixed(image, PLAYER_X_FRACTION + PLAYER_2, PLAYER_X_CELL + PLAYER_2);
    const double y = Fixed(image, PLAYER_Y_FRACTION + PLAYER_2, PLAYER_Y_CELL + PLAYER_2);
    double nearest = 1e30, angle = 0;
    for (unsigned t = 0; t < targets.count; ++t) {
        const double dx = targets.at[t].x - x, dy = targets.at[t].y - y;
        if ((targets.open && !targets.cup[t]) || hypot(dx, dy) >= nearest) continue;
        nearest = hypot(dx, dy);
        angle = atan2(dy, dx) * 180 / PI;
    }
    for (unsigned loft = 0; loft <= 30 && nearest < 1e30; loft += 30)
        AddFinalist((KdcCpuShot){(unsigned)((int)lround(angle) + 360) % 360, loft, 6, 6, max_power});
}
/* The best shots of the guide that differ enough to be worth playing. */
static void ChooseFinalists(void)
{
    finalist_count = 0;
    for (unsigned i = 0; i < ranked_count && finalist_count < policy->finalists; ++i) {
        const KdcCpuShot *s = &ranked[i].shot;
        bool fresh = true;
        for (unsigned j = 0; j < finalist_count; ++j) {
            const KdcCpuShot *f = &finalists[j].shot;
            const int turn = abs((int)(s->angle + 540 - f->angle) % 360 - 180);
            if (turn < 3 && s->loft == f->loft && abs((int)s->power - (int)f->power) < 4)
                fresh = false;
        }
        if (!fresh) continue;
        AddFinalist(*s);
        if (finalist_count == 4 && policy->timings && HasAbility()) AddHardShots();
    }
    played = retry_count = retried = 0;
}

static int ByWorth(const void *a, const void *b)
{
    const Finalist *x = *(Finalist *const *)a, *y = *(Finalist *const *)b;
    if (x->worth != y->worth) return x->worth < y->worth ? 1 : -1;
    return x < y ? -1 : 1;
}
/* When to press B: for the best flights first, and first when the rules would. */
static void ChooseRetries(void)
{
    Finalist *order[MAX_FINALISTS];
    unsigned count = 0;
    for (unsigned i = 0; i < played; ++i)
        if (finalists[i].flight_frames) order[count++] = &finalists[i];
    qsort(order, count, sizeof(order[0]), ByWorth);
    for (unsigned i = 0; i < count; ++i)
        if (order[i]->rules_frame) retries[retry_count++] = (Retry){order[i], KDC_PRESS_RULES, 0};
    for (unsigned i = 0; i < count; ++i) {
        const Finalist *f = order[i];
        unsigned at[5] = {f->closest_frame > 4 ? f->closest_frame - 4 : 1};
        for (unsigned j = 1; j < 5; ++j) at[j] = 1 + f->flight_frames * (j - 1) / 5;
        for (unsigned j = 0; j < 5 && j < policy->timings; ++j) {
            bool fresh = at[j] != f->rules_frame;
            for (unsigned k = 0; k < j; ++k) fresh &= at[j] != at[k];
            if (fresh) retries[retry_count++] = (Retry){order[i], KDC_PRESS_AT, at[j]};
        }
    }
}

static void Finish(bool failed)
{
    ++plan.rollouts;
    stage = NEXT;
    if (!retrying) {
        finalist->flight_frames = playing.seat.flight_frames;
        finalist->worth = -1e30;
    }
    if (failed) return;
    const uint8_t *r = playing.console.cpu.ram;
    const KdcCpuOutcome o = KdcCpuReadOutcome(r);
    const double worth = Worth(r, &playing.seat.shot, &o);
    if (!retrying) {
        finalist->worth = worth;
        if (worth > plan.without) plan.without = worth;
    }
    if (plan.simulated && worth <= plan.score) return;
    plan.simulated = true;
    plan.score = worth;
    plan.shot = playing.seat.shot;
    plan.press = playing.seat.press;
    plan.press_frame = playing.seat.press_frame;
    plan.outcome = o;
}

/* Set up the next rollout, or be done. */
static void Next(void)
{
    stage = PLAY;
    if (plan.simulated && plan.outcome.winner == 1) { stage = DONE; return; }
    if (!retrying && played < finalist_count && !(HasAbility() && plan.simulated_frames > plain_end)) {
        finalist = &finalists[played++];
        finalist->checkpoint_count = finalist->rules_frame = finalist->closest_frame = 0;
        closest = 1e20;
        CopyPlaying(&playing, &base);
        playing.seat.shot = finalist->shot;
        playing.seat.planned = true;
        /* Without an ability yet, the ball may meet one on its way. */
        playing.seat.press = abilities && !HasAbility() ? KDC_PRESS_RULES : KDC_PRESS_NEVER;
        playing.seat.press_frame = 0;
        return;
    }
    if (!retrying) {
        retrying = true;
        if (HasAbility()) ChooseRetries();
    }
    if (retried == retry_count) { stage = DONE; return; }
    /* The flight is the same up to the press. */
    const Retry *retry = &retries[retried++];
    finalist = retry->of;
    const unsigned frame = retry->press == KDC_PRESS_RULES ? finalist->rules_frame : retry->frame;
    unsigned from = (frame - 1) / CHECKPOINT_GAP;
    if (from >= finalist->checkpoint_count) from = finalist->checkpoint_count - 1;
    CopyPlaying(&playing, &finalist->checkpoints[from]);
    playing.seat.press = retry->press;
    playing.seat.press_frame = retry->frame;
}

static void Play(void)
{
    const KdcCpuSeat *seat = &playing.seat;
    const uint8_t *r = playing.console.cpu.ram;
    Finalist *f = finalist;
    if (!retrying && seat->phase == KDC_SEAT_FLIGHT && HasAbility()) {
        if (f->checkpoint_count < CHECKPOINTS &&
            seat->flight_frames >= f->checkpoint_count * CHECKPOINT_GAP)
            CopyPlaying(&f->checkpoints[f->checkpoint_count++], &playing);
        if (seat->flight_frames) {
            const double x = Fixed(r, X_FRACTION, X_CELL), y = Fixed(r, Y_FRACTION, Y_CELL);
            for (unsigned t = 0; t < targets.count; ++t) {
                const double d = hypot(targets.at[t].x - x, targets.at[t].y - y);
                if ((targets.open && !targets.cup[t]) || d >= closest) continue;
                closest = d;
                f->closest_frame = seat->flight_frames;
            }
            /* The seat counts the coming frame before it looks. */
            if (!f->rules_frame && KdcCpuAbilityUsable(r) &&
                KdcCpuRulesPad(difficulty, seat->flight_frames + 1, r) == SNES_PAD_B)
                f->rules_frame = seat->flight_frames + 1;
        }
    }
    if (!PlayFrame(&playing)) Finish(true);
    else if (KdcCpuShotOver(&playing.seat, r, &playing.moved)) Finish(false);
    else if (playing.seat.flight_frames > LONGEST_FLIGHT) Finish(true);
}

/* ---- The turn ----------------------------------------------------------------------- */

unsigned KdcCpuPlanFrames(unsigned d) { return policies[d <= 3 ? d : 0].frames; }

void KdcCpuPlanBegin(unsigned d, bool use_abilities, const CpuState *cpu, const uint8_t *ram)
{
    if (!image && !(image = malloc(KDC_OFFSCREEN_RAM))) {
        fputs("CPU planner: out of memory\n", stderr);
        abort();
    }
    difficulty = d;
    policy = &policies[d <= 3 ? d : 0];
    abilities = use_abilities;
    regs = *cpu;
    memcpy(image, ram, KDC_OFFSCREEN_RAM);
    memset(&plan, 0, sizeof(plan));
    Prepare(image);
    plan.shot = queue[0];
    plan.press = abilities ? KDC_PRESS_RULES : KDC_PRESS_NEVER;
    plan.without = -1e30;
    stage = PREVIEWS;
}

/* The wait until the seat may aim, the same for every shot. */
static void BeginBase(void)
{
    if (ranked_count) {
        plan.shot = ranked[0].shot;
        plan.score = ranked[0].score;
    }
    if (!policy->finalists) { stage = DONE; return; }
    ChooseFinalists();
    if (!KdcOffscreenWatch(kdc_cpu_seat_sites, KDC_CPU_SEAT_SITES)) { stage = DONE; return; }
    memset(&base.seat, 0, sizeof(base.seat));
    base.moved = false;
    base.seat.difficulty = difficulty;
    base.seat.phase = KDC_SEAT_THINK;
    base.seat.think_frames = policy->frames;
    if (!base.console.cpu.ram && !(base.console.cpu.ram = malloc(KDC_OFFSCREEN_RAM))) {
        fputs("CPU planner: out of memory\n", stderr);
        abort();
    }
    KdcOffscreenBegin(&base.console, base.console.cpu.ram, &regs, image, AT(KdcFlowAimFrame));
    retrying = false;
    stage = KdcOffscreenFinishFrame(&base.console, Watch, &base.seat) ? BASE : DONE;
}

const KdcCpuPlan *KdcCpuPlanStep(void)
{
    ++plan.frames;
    if (stage == PREVIEWS) {
        for (unsigned n = 0; n < policy->previews && evaluated < queued; ++n) Judge();
        if (evaluated == queued) {
            if (!refined && ranked_count) Refine();
            else BeginBase();
        }
    } else {
        const unsigned end = plan.simulated_frames + policy->rollout;
        while (stage != DONE && plan.simulated_frames < end) {
            if (stage == BASE) {
                if (!PlayFrame(&base)) stage = DONE;
                else if (base.seat.thought == base.seat.think_frames) {
                    /* Half of what this turn has left. */
                    plain_end = plan.simulated_frames +
                        (end - plan.simulated_frames + (policy->frames - plan.frames) * policy->rollout) / 2;
                    stage = NEXT;
                }
            } else if (stage == NEXT) {
                Next();
            } else {
                Play();
            }
        }
    }
    return stage == DONE || plan.frames >= policy->frames ? &plan : NULL;
}
