#ifndef KDC_HOST_HAPTICS_H
#define KDC_HOST_HAPTICS_H

/* Rumble and screen shake for what happens to the ball. Presentation only: nothing here
 * reads or writes the game. docs/haptics.md. */

#include <stdbool.h>
#include <stdint.h>

typedef enum KdcHapticEvent {
    KDC_HAPTIC_PUTT_LAUNCH,        /* intensity: power 0 to 63 over 63 */
    KDC_HAPTIC_WALL_BOUNCE,        /* these four: speed of the impact */
    KDC_HAPTIC_BUMPER_BOUNCE,
    KDC_HAPTIC_LANDING,
    KDC_HAPTIC_BALL_HIT,           /* the players' balls touch */
    KDC_HAPTIC_ENEMY_HIT,
    KDC_HAPTIC_STAR_COLLECT,
    KDC_HAPTIC_ABILITY,            /* one starts that has no event of its own */
    KDC_HAPTIC_ABILITY_STONE_SLAM,
    KDC_HAPTIC_ABILITY_SPARK,
    KDC_HAPTIC_ABILITY_TORNADO_TICK,
    KDC_HAPTIC_ABILITY_FIREBALL,
    KDC_HAPTIC_WATER_SPLASH,
    KDC_HAPTIC_OOB_FALL,
    KDC_HAPTIC_CUP_SINK,
    KDC_HAPTIC_HOLE_IN_ONE,
    KDC_HAPTIC_EVENTS
} KdcHapticEvent;

typedef struct KdcHapticPulse {
    uint16_t low, high, trigger;   /* motor strengths */
    unsigned ms;
} KdcHapticPulse;

/* Where pulses go: a pad, or a test. */
typedef void KdcHapticSink(void *context, unsigned seat, const KdcHapticPulse *pulse);
void KdcHapticsSetSink(KdcHapticSink *sink, void *context);

/* Told of every event of a live frame, whatever the settings are. */
typedef void KdcHapticObserver(KdcHapticEvent event, uint8_t player_seat, float intensity);
void KdcHapticsSetObserver(KdcHapticObserver *observer);

/* rumble in percent; shake as KDC_SHAKE_*. */
void KdcHapticsConfigure(int rumble, int shake);
/* While quiet, events do nothing and what plays ends: fast-forward, a pause. */
void KdcHapticsQuiet(bool rumble, bool shake);
/* intensity 0 to 1. Ignored during a speculative or replayed frame. */
void KdcHapticsEmit(KdcHapticEvent event, uint8_t player_seat, float intensity);
/* Once after each live frame: starts the second pulse of a pair, and ages the shake. */
void KdcHapticsFrame(unsigned frame);
void KdcHapticsReset(void);

const char *KdcHapticsName(KdcHapticEvent event);

/* The shake in native pixels, `ahead` frames after the last KdcHapticsFrame. At most
 * KDC_SHAKE_LIMIT, and exactly zero once it is over. */
#define KDC_SHAKE_LIMIT 4.0
double KdcHapticsShakeEnvelope(double ahead);
void KdcHapticsShake(double ahead, double *x, double *y);

#endif
