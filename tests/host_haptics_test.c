/* Rumble and shake without a pad: what each event asks of the motors, and when. */
#include "host_haptics.h"
#include "kdc_config.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

int snes_frame_counter;
static bool live = true;
bool snesrecomp_host_frame_is_live(void) { return live; }

static struct { unsigned seat; KdcHapticPulse pulse; } got[64];
static unsigned count;
static void Sink(void *context, unsigned seat, const KdcHapticPulse *pulse)
{
    CHECK(context == &count && count < 64);
    got[count].seat = seat;
    got[count++].pulse = *pulse;
}
static void Frames(unsigned n) { while (n--) KdcHapticsFrame((unsigned)++snes_frame_counter); }
static void Fresh(int rumble, int shake)
{
    KdcHapticsConfigure(rumble, shake);
    KdcHapticsReset();
    Frames(60);
    count = 0;
}
static bool Is(unsigned i, unsigned seat, unsigned low, unsigned high, unsigned trigger, unsigned ms)
{
    const KdcHapticPulse *p = &got[i].pulse;
    if (i < count && got[i].seat == seat && p->low == low && p->high == high && p->trigger == trigger && p->ms == ms)
        return true;
    fprintf(stderr, "pulse %u of %u: seat %u, %u %u %u for %u ms\n", i, count, got[i].seat, p->low, p->high, p->trigger, p->ms);
    return false;
}

static void EveryEvent(void)
{
    static const struct { unsigned low, high, trigger, ms; bool twice; } want[KDC_HAPTIC_EVENTS] = {
        [KDC_HAPTIC_PUTT_LAUNCH] = {45875, 36044, 39321, 110, false},
        [KDC_HAPTIC_WALL_BOUNCE] = {32768, 39321, 0, 70, false},
        [KDC_HAPTIC_BUMPER_BOUNCE] = {45875, 52428, 22937, 100, false},
        [KDC_HAPTIC_LANDING] = {29491, 13107, 0, 60, false},
        [KDC_HAPTIC_BALL_HIT] = {42598, 42598, 19661, 90, false},
        [KDC_HAPTIC_ENEMY_HIT] = {9830, 49151, 16384, 55, false},
        [KDC_HAPTIC_STAR_COLLECT] = {3277, 36044, 0, 45, false},
        [KDC_HAPTIC_ABILITY] = {16384, 29491, 13107, 80, false},
        [KDC_HAPTIC_ABILITY_STONE_SLAM] = {65535, 39321, 32768, 180, false},
        [KDC_HAPTIC_ABILITY_SPARK] = {6554, 55705, 29491, 160, false},
        [KDC_HAPTIC_ABILITY_TORNADO_TICK] = {19661, 13107, 0, 90, false},
        [KDC_HAPTIC_ABILITY_FIREBALL] = {49151, 29491, 32768, 200, false},
        [KDC_HAPTIC_WATER_SPLASH] = {29491, 19661, 0, 170, false},
        [KDC_HAPTIC_OOB_FALL] = {36044, 6554, 0, 260, false},
        [KDC_HAPTIC_CUP_SINK] = {29491, 45875, 13107, 90, true},
        [KDC_HAPTIC_HOLE_IN_ONE] = {58982, 65535, 39321, 140, true},
    };
    for (unsigned e = 0; e < KDC_HAPTIC_EVENTS; ++e)
        for (unsigned seat = 0; seat < 2; ++seat) {
            CHECK(*KdcHapticsName(e));
            Fresh(100, KDC_SHAKE_OFF);
            KdcHapticsEmit(e, (uint8_t)seat, 1);
            CHECK(count == 1 && Is(0, seat, want[e].low, want[e].high, want[e].trigger, want[e].ms));
            Frames(60);                      /* the pair's second pulse is like the first */
            CHECK(count == (want[e].twice ? 2u : 1u));
            if (want[e].twice) CHECK(Is(1, seat, want[e].low, want[e].high, want[e].trigger, want[e].ms));

            /* Half the setting is half the strength for as long; none is nothing at all. */
            Fresh(50, KDC_SHAKE_OFF);
            KdcHapticsEmit(e, (uint8_t)seat, 1);
            CHECK(count == 1 && abs((int)got[0].pulse.low * 2 - (int)want[e].low) <= 2 &&
                  abs((int)got[0].pulse.high * 2 - (int)want[e].high) <= 2 && got[0].pulse.ms == want[e].ms);
            Fresh(0, KDC_SHAKE_OFF);
            KdcHapticsEmit(e, (uint8_t)seat, 1);
            Frames(60);
            CHECK(!count);
        }
}

static void Intensity(void)
{
    unsigned last = 0;
    for (unsigned power = 0; power <= 63; ++power) {
        Fresh(100, KDC_SHAKE_OFF);
        KdcHapticsEmit(KDC_HAPTIC_PUTT_LAUNCH, 0, power / 63.0f);
        CHECK(count == 1 && got[0].pulse.low > last);
        last = got[0].pulse.low;
    }
    Fresh(100, KDC_SHAKE_OFF);
    KdcHapticsEmit(KDC_HAPTIC_PUTT_LAUNCH, 0, 9);        /* clamped */
    CHECK(count == 1 && got[0].pulse.low == last);
    Fresh(100, KDC_SHAKE_OFF);
    KdcHapticsEmit(KDC_HAPTIC_WALL_BOUNCE, 0, NAN);
    CHECK(count == 1 && got[0].pulse.low == 4915);
    KdcHapticsEmit(KDC_HAPTIC_WALL_BOUNCE, 2, 1);        /* no such seat, no such event */
    KdcHapticsEmit(KDC_HAPTIC_EVENTS, 0, 1);
    CHECK(count == 1);
}

static void Overlap(void)
{
    /* A stronger pulse takes over at once; a weaker one waits for what is left of its time. */
    Fresh(100, KDC_SHAKE_OFF);
    KdcHapticsEmit(KDC_HAPTIC_OOB_FALL, 0, 1);
    Frames(2);
    KdcHapticsEmit(KDC_HAPTIC_ENEMY_HIT, 0, 1);
    CHECK(count == 2 && got[1].pulse.high == 49151);
    KdcHapticsEmit(KDC_HAPTIC_STAR_COLLECT, 0, 0);
    KdcHapticsEmit(KDC_HAPTIC_ABILITY_STONE_SLAM, 1, 1); /* the other pad is on its own */
    CHECK(count == 3 && got[2].seat == 1);
    Frames(4);
    CHECK(count == 4 && got[3].pulse.low == 36044 && got[3].pulse.ms > 150 && got[3].pulse.ms < 260);
    Frames(60);
    CHECK(count == 4);
}

static void Quiet(void)
{
    double x, y;
    /* Frames that are predicted, rolled back or replayed do not count. */
    Fresh(100, KDC_SHAKE_STANDARD);
    live = false;
    KdcHapticsEmit(KDC_HAPTIC_HOLE_IN_ONE, 0, 1);
    live = true;
    CHECK(!count && !KdcHapticsShakeEnvelope(0));
    /* Fast-forward stops what plays and starts nothing, not even the second of a pair. */
    KdcHapticsEmit(KDC_HAPTIC_HOLE_IN_ONE, 0, 1);
    CHECK(count == 1 && KdcHapticsShakeEnvelope(0) > 0);
    KdcHapticsQuiet(true, true);
    CHECK(count == 2 && Is(1, 0, 0, 0, 0, 0) && !KdcHapticsShakeEnvelope(0));
    KdcHapticsEmit(KDC_HAPTIC_BUMPER_BOUNCE, 0, 1);
    Frames(60);
    CHECK(count == 2 && !KdcHapticsShakeEnvelope(0));
    /* A replay: the picture may shake, the pad may not. */
    KdcHapticsQuiet(true, false);
    KdcHapticsEmit(KDC_HAPTIC_BUMPER_BOUNCE, 0, 1);
    CHECK(count == 2 && KdcHapticsShakeEnvelope(0) > 0);
    KdcHapticsQuiet(false, false);
    /* Switched off in the middle. */
    Fresh(100, KDC_SHAKE_STANDARD);
    KdcHapticsEmit(KDC_HAPTIC_HOLE_IN_ONE, 1, 1);
    KdcHapticsConfigure(0, KDC_SHAKE_OFF);
    CHECK(count == 2 && Is(1, 1, 0, 0, 0, 0));
    KdcHapticsShake(0, &x, &y);
    CHECK(x == 0 && y == 0);
}

static void Shaking(void)
{
    double x, y;
    for (unsigned e = 0; e < KDC_HAPTIC_EVENTS; ++e) {
        double peak[3] = {0};
        for (int strength = KDC_SHAKE_OFF; strength <= KDC_SHAKE_STANDARD; ++strength) {
            Fresh(0, strength);
            KdcHapticsEmit(e, 0, 1);
            double last = KdcHapticsShakeEnvelope(0);
            peak[strength] = last;
            CHECK(last <= KDC_SHAKE_LIMIT);
            unsigned frames = 0;
            for (; last > 0; ++frames) {
                for (unsigned step = 1; step <= 4; ++step) {   /* between frames too */
                    const double next = KdcHapticsShakeEnvelope(step / 4.0);
                    CHECK(next < last || (!next && !last));
                    last = next;
                    KdcHapticsShake(step / 4.0, &x, &y);
                    CHECK(hypot(x, y) <= next + 1e-12);
                }
                Frames(1);
                CHECK(fabs(KdcHapticsShakeEnvelope(0) - last) < 1e-12);
                last = KdcHapticsShakeEnvelope(0);
                CHECK(frames < 30);
            }
            Frames(1);
            KdcHapticsShake(0, &x, &y);
            CHECK(x == 0 && y == 0 && KdcHapticsShakeEnvelope(0) == 0);
        }
        CHECK(!peak[KDC_SHAKE_OFF] && fabs(peak[KDC_SHAKE_SUBTLE] * 2 - peak[KDC_SHAKE_STANDARD]) < 1e-6);
    }
    /* A weaker event does not cut a stronger one short. */
    Fresh(0, KDC_SHAKE_STANDARD);
    KdcHapticsEmit(KDC_HAPTIC_ABILITY_STONE_SLAM, 0, 1);
    CHECK(fabs(KdcHapticsShakeEnvelope(0) - 4) < 1e-6);
    KdcHapticsEmit(KDC_HAPTIC_LANDING, 0, 1);
    CHECK(fabs(KdcHapticsShakeEnvelope(0) - 4) < 1e-6);
}

int main(void)
{
    KdcHapticsSetSink(Sink, &count);
    EveryEvent();
    Intensity();
    Overlap();
    Quiet();
    Shaking();
    return 0;
}
