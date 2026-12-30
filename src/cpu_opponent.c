/* Game-specific second-seat opponent for the USA ROM.
 *
 * This file follows the match: turns, handicaps, the order roll and the scorecard. The
 * planner (cpu_plan.c) picks a shot off-screen, and the seat (cpu_seat.c) plays it through
 * the ordinary controls. There is no host physics; see docs/cpu-opponent.md. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 199309L
#endif
#include "cpu_opponent.h"
#include "decomp_scene_memory.h"
#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "cpu_plan.h"
#include "cpu_preview.h"
#include "cpu_seat.h"
#include "cpu_state.h"
#include "flow_points.h"
#include "offscreen.h"
#include "snes/cart.h"
#include "snes/snes.h"
#include "snes_overlay_draw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

enum { PAD_2_NOW = 0x51 };           /* direct page: the buttons of the second pad */

static unsigned difficulty, turn, score_wait;
static unsigned order_frames, order_delay;
static bool order_rolling, order_pressed;
static uint32_t rng, ability_rng, order_rng;
static KdcCpuSeat seat;
static bool use_ability;
/* KDC_CPU_PLAN_VERIFY=1: play without slips, then compare the shot with its rollout. */
static bool verify, moved, profile;
static KdcCpuPlan predicted;

static unsigned Word(const uint8_t *r, unsigned a) { return KdcCpuWord(r, a); }
static void Put(uint8_t *r, unsigned a, unsigned v) { KdcCpuPut(r, a, v); }
static uint32_t NextRandom(uint32_t *state)
{ *state ^= *state << 13; *state ^= *state >> 17; *state ^= *state << 5; return *state; }
static uint32_t Random(void) { return NextRandom(&rng); }

const char *KdcCpuName(unsigned d)
{
    static const char *const names[] = {"HUMAN", "EASY", "MEDIUM", "HARD"};
    return names[d < 4 ? d : 0];
}
unsigned KdcCpuHandicap(unsigned d) { return d >= 1 && d <= 3 ? 3 - d : 0; }
unsigned KdcCpuDifficulty(void) { return difficulty; }

void KdcCpuReset(void)
{
    turn = score_wait = 0;
    memset(&seat, 0, sizeof(seat));
    predicted.simulated = false;
    rng = 0x4b444331;
    ability_rng = 0x4142494c;
    order_rng = 0x44494345;
    order_frames = order_delay = 0;
    order_rolling = order_pressed = false;
}
void KdcCpuSelect(unsigned d) { difficulty = d <= 3 ? d : 0; KdcCpuReset(); }

static bool Flag(const char *name)
{
    const char *v = getenv(name);
    return v && !strcmp(v, "1");
}
static bool Match(const uint8_t *r) { return difficulty && Word(r, TWO_PLAYER) == 1; }
static bool OwnTurn(const uint8_t *r) { return difficulty && KdcCpuOwnTurn(r); }

/* Host time, for KDC_CPU_PROFILE=1 only: it never decides anything. */
static double Milliseconds(void)
{
#ifdef _WIN32
    LARGE_INTEGER frequency, now;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1000.0 / (double)frequency.QuadPart;
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec * 1000.0 + (double)now.tv_nsec / 1e6;
#endif
}
static const KdcCpuPlan *Plan(void)
{
    static double total, longest;
    if (!profile) return KdcCpuPlanStep();
    const double start = Milliseconds();
    const KdcCpuPlan *plan = KdcCpuPlanStep();
    const double took = Milliseconds() - start;
    total += took;
    if (took > longest) longest = took;
    if (plan) {
        fprintf(stderr, "CPU profile: turn %u planning %.2f ms, longest frame %.2f ms\n", turn,
                total, longest);
        total = longest = 0;
    }
    return plan;
}

static void Think(const uint8_t *r)
{
    const KdcCpuPlan *plan = Plan();
    if (!plan) return;
    /* One-frame reaction slips. The power meter moves a unit a frame; the lofted spin marker
     * moves a step every `marker` frames, so the faster marker of a more handicapped CPU
     * turns more slips into a wrong step. */
    unsigned marker = Word(r, CURL_PERIOD);
    if (marker < 1 || marker > 3) marker = 1;
    const int slip = (int)(Random() % 3) - 1;
    const int spin_slip = plan->shot.loft && Random() % marker == 0 ? slip : 0;
    const int power_slip = (int)(Random() % 3) - 1;
    seat.planned = true;
    seat.shot = plan->shot;
    seat.spin_slip = verify ? 0 : spin_slip;
    seat.power_slip = verify ? 0 : power_slip;
    if (difficulty != KDC_CPU_EASY) {        /* Easy tries at a random moment. */
        seat.press = plan->press;
        seat.press_frame = plan->press_frame;
    }
    predicted = *plan;
    const KdcCpuShot *s = &plan->shot;
    fprintf(stderr, "CPU %s: turn %u angle %u loft %u spin %u/%u power %u score %.2f "
            "(%u previews over %u frames)\n", KdcCpuName(difficulty), turn, s->angle, s->loft,
            s->spin_x, s->spin_y, s->power, plan->score, plan->previews, plan->frames);
    if (plan->rollouts)
        fprintf(stderr, "CPU %s: turn %u rollouts %u (%u frames) press %s %u, without %.2f\n",
                KdcCpuName(difficulty), turn, plan->rollouts, plan->simulated_frames,
                plan->press == KDC_PRESS_AT ? "at" : plan->press == KDC_PRESS_RULES ? "rules" : "never",
                plan->press_frame, plan->without);
    KdcCpuPreviewReport();
}

static void PrintOutcome(const char *label, const KdcCpuOutcome *o)
{
    fprintf(stderr, " %s winner %04x fell %u stars %u/%u place ", label, o->winner, o->fell,
            o->stars[0], o->stars[1]);
    for (unsigned i = 0; i < 12; i += 2) fprintf(stderr, "%02x%02x", o->place[i + 1], o->place[i]);
}
static void VerifyShot(const uint8_t *r)
{
    if (!predicted.simulated || !KdcCpuShotOver(&seat, r, &moved)) return;
    const KdcCpuOutcome o = KdcCpuReadOutcome(r);
    fprintf(stderr, "CPU plan: turn %u ability %u effect %u %s", turn, Word(r, ABILITY),
            Word(r, LAST_EFFECT),
            memcmp(&o, &predicted.outcome, sizeof(o)) ? "MISMATCH" : "MATCH");
    PrintOutcome("predicted", &predicted.outcome);
    PrintOutcome("played", &o);
    fputc('\n', stderr);
    predicted.simulated = false;
}

void KdcCpuFrame(uint32_t *inputs)
{
    if (!difficulty) return;
    *inputs &= 0xfff; /* The physical second seat is CPU-owned. */
    const uint8_t *r = g_cpu.ram;
    bool rolling = Match(r) && Word(r, DICE_ROLLING) && !Word(r, DIE_2_RESULT);
    if (rolling) {
        if (!order_rolling) {
            order_rolling = true;
            order_pressed = false;
            order_frames = 0;
            order_delay = 30 + NextRandom(&order_rng) % 151; /* 0.5-3 seconds at 60 fps. */
        }
        if (!order_pressed && ++order_frames >= order_delay) {
            *inputs |= SNES_PAD_A << 12;
            order_pressed = true;
        }
    } else {
        order_rolling = order_pressed = false;
        order_frames = order_delay = 0;
    }
    if (seat.phase == KDC_SEAT_THINK && seat.thought && !seat.planned) Think(r);
    if (verify) VerifyShot(r);
    *inputs |= KdcCpuSeatPad(&seat, r) << 12;
}

static void StartTurn(void)
{
    ++turn;
    memset(&seat, 0, sizeof(seat));
    seat.difficulty = difficulty;
    seat.phase = KDC_SEAT_THINK;
    seat.think_frames = KdcCpuPlanFrames(difficulty);
    /* Choose once, before planning, so that Hard can plan around a usable ability. */
    use_ability = difficulty == KDC_CPU_EASY ? NextRandom(&ability_rng) % 8 == 0 :
                  difficulty == KDC_CPU_MEDIUM ? NextRandom(&ability_rng) % 4 != 0 : true;
    seat.press = !use_ability ? KDC_PRESS_NEVER :
                 difficulty == KDC_CPU_EASY ? KDC_PRESS_AT : KDC_PRESS_RULES;
    seat.press_frame = 12 + NextRandom(&ability_rng) % 90;
    predicted.simulated = moved = false;
}

static void KeepHandicap(uint8_t *r)
{
    unsigned level = KdcCpuHandicap(difficulty);
    Put(r, POWER_LEVEL + PLAYER_2, level);
    Put(r, GUIDE_LEVEL + PLAYER_2, level);
    Put(r, SPIN_LEVEL + PLAYER_2, level);
}

static void Observe(CpuState *cpu, uint32_t pc)
{
    uint8_t *r = cpu->ram;
    pc &= 0x7fffff;
    if (KdcCpuPlanning()) {
        if (pc == KDC_SITE(KdcFlowPredictionLength)) KdcCpuPreviewObserve(r);
        return;
    }
    if (Match(r)) {
        switch (pc) {
        case KDC_SITE(KdcFlowHoleFinished): score_wait = 0; break;
        case KDC_SITE(KdcFlowScorecardWait):
            /* The scorecard waits for the hole winner's controller, not P1.
             * Give the human two seconds to read a CPU win, then accept it. */
            if (Word(r, HOLE_WINNER) == 1 && ++score_wait >= 120)
                Put(r, PAD_2_NOW, Word(r, PAD_2_NOW) | 0x80);
            break;
        /* $83:DD22 first draws the handicap grid; $83:DFC0 copies the
         * active player's column into play each turn. The CPU's column
         * shows, and plays under, its difficulty's settings. */
        case KDC_SITE(KdcFlowHandicapGrid):
        case KDC_SITE(KdcFlowHandicapApply): KeepHandicap(r); break;
        }
    }
    if (!OwnTurn(r)) return;
    if (pc == KDC_SITE(KdcFlowTurnBegin)) { StartTurn(); return; } /* Also consecutive CPU turns. */
    if (pc == KDC_SITE(KdcFlowAimFrame)) {
        if (seat.phase == KDC_SEAT_IDLE || seat.phase == KDC_SEAT_FLIGHT) StartTurn();
        if (seat.phase == KDC_SEAT_THINK && !seat.thought) {
            KdcOffscreenSetRom(g_rom, g_snes && g_snes->cart && g_snes->cart->type == CART_LOROM
                                          ? g_snes->cart->romSize : 0);
            KdcCpuPlanBegin(difficulty, use_ability, cpu, r);
        }
    }
    KdcCpuSeatObserve(&seat, r, pc);
}

void KdcCpuInitialize(void)
{
    verify = Flag("KDC_CPU_PLAN_VERIFY");
    profile = Flag("KDC_CPU_PROFILE");
    static const uint32_t sites[] = {
        AT(KdcFlowTurnBegin), AT(KdcFlowPredictionLength), AT(KdcFlowHoleFinished),
        AT(KdcFlowScorecardWait), AT(KdcFlowHandicapGrid), AT(KdcFlowHandicapApply)};
    bool ok = true;
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i) ok &= KdcFlowOn(sites[i], Observe);
    for (unsigned i = 0; i < KDC_CPU_SEAT_SITES; ++i) ok &= KdcFlowOn(kdc_cpu_seat_sites[i], Observe);
    if (!ok) {
        fputs("Unable to register CPU opponent\n", stderr);
        abort();
    }
}
