/* See game_haptics.h and docs/haptics.md. */
#include "game_haptics.h"

#include "common_rtl.h"
#include "course_orbit.h"
#include "cpu_opponent.h"
#include "cpu_state.h"
#include "decomp_ball_state.h"
#include "decomp_scene_memory.h"
#include "decomp_shot_state.h"
#include "flow_points.h"
#include "haptic_points.h"
#include "host_api.h"
#include "host_main.h"
#include "kdc_config.h"
#include "replay.h"
#include "netplay/snes_netplay.h"
#include "transitions.h"

#include <stdio.h>
#include <stdlib.h>

#define FASTEST 63.0f              /* the power meter */
enum {
    HARD_IMPACT = 0x0c00,          /* a speed that is felt in full */
    SOFT_IMPACT = 0x0080,          /* and one below which nothing is */
    SOFT_LANDING = 0x0200,
    TICK = 8,                      /* frames between two of a tornado */
};

extern int snes_frame_counter;

static unsigned Word(const uint8_t *ram, unsigned a) { return ram[a] | (unsigned)ram[a + 1] << 8; }
static unsigned Size(const uint8_t *ram, unsigned a) { return (unsigned)abs((int16_t)Word(ram, a)); }

/* player: a word offset, as the game's per-player words have it. */
static void Feel(KdcHapticEvent event, unsigned player, float intensity)
{
    if (player <= PLAYER_2 && !(player & 1)) KdcHapticsEmit(event, (uint8_t)(player / 2), intensity);
}

static float Impact(unsigned speed) { return (float)speed / HARD_IMPACT; }

void KdcHapticsObserve(const CpuState *cpu, KdcHapticEvent event)
{
    const uint8_t *ram = cpu->ram;
    /* The aiming guide runs the same routines before the shot. */
    if (!Word(ram, SHOT_STARTED)) return;
    const unsigned player = Word(ram, LIVE_PLAYER);
    const unsigned along = Size(ram, VELOCITY_X) + Size(ram, VELOCITY_Y);
    switch (event) {
    case KDC_HAPTIC_WALL_BOUNCE:
        if (along >= SOFT_IMPACT) Feel(event, player, Impact(along));
        break;
    case KDC_HAPTIC_BUMPER_BOUNCE:
        Feel(event, player, Impact(along));
        break;
    case KDC_HAPTIC_LANDING: {
        const unsigned down = Size(ram, VELOCITY_Z);
        if (down >= SOFT_LANDING) Feel(event, player, Impact(down));
        break;
    }
    case KDC_HAPTIC_ABILITY_STONE_SLAM:
        Feel(event, player, Impact(Size(ram, VELOCITY_Z)));
        break;
    case KDC_HAPTIC_BALL_HIT:
        Feel(event, 0, 1);
        Feel(event, 2, 1);
        break;
    case KDC_HAPTIC_ABILITY: {
        const unsigned ability = Word(ram, ABILITY);
        Feel(ability == SPARK ? KDC_HAPTIC_ABILITY_SPARK :
             ability == FIREBALL ? KDC_HAPTIC_ABILITY_FIREBALL : event, player, 1);
        break;
    }
    case KDC_HAPTIC_ABILITY_TORNADO_TICK: {
        static int last = -1;      /* one frame can pass both of its routines */
        if (!Word(ram, ACTIVE_EFFECT) || snes_frame_counter % TICK || snes_frame_counter == last) break;
        last = snes_frame_counter;
        Feel(event, player, 1);
        break;
    }
    case KDC_HAPTIC_CUP_SINK:
        if (Word(ram, SINKING)) return;
        Feel(Word(ram, SHOT_COUNT + player) ? event : KDC_HAPTIC_HOLE_IN_ONE, player, 1);
        break;
    default:
        Feel(event, player, 1);
    }
}

static void Launch(CpuState *cpu, uint32_t pc)
{
    (void)pc;
    Feel(KDC_HAPTIC_PUTT_LAUNCH, Word(cpu->ram, TURN_PLAYER),
         Word(cpu->ram, POWER) / FASTEST);
}

static void Pad(void *context, unsigned seat, const KdcHapticPulse *pulse)
{
    (void)context;
    /* In netplay the other player's hands are elsewhere, and a computer has none. */
    const int local = snes_netplay_local_slot();
    if (local >= 0) {
        if ((int)seat != local) return;
        seat = 0;
    } else if (seat && KdcCpuDifficulty() && Word(g_ram, TWO_PLAYER) == 1) return;
    snesrecomp_desktop_rumble((int)seat, pulse->low, pulse->high, pulse->trigger, pulse->ms);
}

void KdcGameHapticsInitialize(void)
{
    KdcHapticsSetSink(Pad, NULL);
    if (!KdcFlowOn(AT(KdcFlowShotCommitted), Launch)) {
        fputs("Unable to register the haptics\n", stderr);
        abort();
    }
}

void KdcGameHapticsConfigure(void)
{
    const KdcSettings *settings = KdcSettingsCurrent();
    KdcHapticsConfigure(settings->rumble, settings->screen_shake);
    const bool fast = KdcTransitionsSpeed() > 1 || KdcReplayPlaybackSpeed() > 1;
    /* A replay is watched, not played: it can shake the picture and not the pad. */
    KdcHapticsQuiet(fast || KdcReplayIsPlaying(), fast);
    KdcOrbitConfigureShake(settings->screen_shake ? KdcHapticsShake : NULL);
}

void KdcGameHapticsFrameEnd(void)
{
    if (snesrecomp_host_frame_is_live()) KdcHapticsFrame((unsigned)snes_frame_counter);
}
