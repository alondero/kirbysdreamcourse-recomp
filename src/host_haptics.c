/* See host_haptics.h and docs/haptics.md. */
#include "host_haptics.h"

#include "kdc_config.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Of the host; its header brings SDL. */
extern bool snesrecomp_host_frame_is_live(void);
extern int snes_frame_counter;

enum { SEATS = 2, PULSES = 6, FULL = 0xffff };
#define FRAME_MS (1000.0 / 60.0988)
#define SHAKE_HZ 14.0

typedef struct Profile {
    const char *name;
    float low, high, trigger;      /* strengths at intensity 1 */
    unsigned ms;
    float floor;                   /* what is left of them at intensity 0 */
    unsigned again;                /* frames until the second pulse of a pair, or 0 */
    float shake;                   /* native pixels at intensity 1 */
    unsigned shake_ms;
} Profile;

static const Profile kProfiles[KDC_HAPTIC_EVENTS] = {
    [KDC_HAPTIC_PUTT_LAUNCH] = {"PUTT_LAUNCH", 0.70f, 0.55f, 0.60f, 110, 0.20f, 0, 1.0f, 140},
    [KDC_HAPTIC_WALL_BOUNCE] = {"WALL_BOUNCE", 0.50f, 0.60f, 0.00f, 70, 0.15f, 0, 1.2f, 140},
    [KDC_HAPTIC_BUMPER_BOUNCE] = {"BUMPER_BOUNCE", 0.70f, 0.80f, 0.35f, 100, 0.40f, 0, 2.4f, 200},
    [KDC_HAPTIC_LANDING] = {"LANDING", 0.45f, 0.20f, 0.00f, 60, 0.10f, 0, 1.0f, 120},
    [KDC_HAPTIC_BALL_HIT] = {"BALL_HIT", 0.65f, 0.65f, 0.30f, 90, 0.40f, 0, 1.6f, 160},
    [KDC_HAPTIC_ENEMY_HIT] = {"ENEMY_HIT", 0.15f, 0.75f, 0.25f, 55, 1.00f, 0, 1.0f, 120},
    [KDC_HAPTIC_STAR_COLLECT] = {"STAR_COLLECT", 0.05f, 0.55f, 0.00f, 45, 1.00f, 0, 0.0f, 0},
    [KDC_HAPTIC_ABILITY] = {"ABILITY", 0.25f, 0.45f, 0.20f, 80, 1.00f, 0, 0.0f, 0},
    [KDC_HAPTIC_ABILITY_STONE_SLAM] = {"ABILITY_STONE_SLAM", 1.00f, 0.60f, 0.50f, 180, 0.50f, 0, 4.0f, 280},
    [KDC_HAPTIC_ABILITY_SPARK] = {"ABILITY_SPARK", 0.10f, 0.85f, 0.45f, 160, 1.00f, 0, 1.0f, 160},
    [KDC_HAPTIC_ABILITY_TORNADO_TICK] = {"ABILITY_TORNADO_TICK", 0.30f, 0.20f, 0.00f, 90, 1.00f, 0, 0.0f, 0},
    [KDC_HAPTIC_ABILITY_FIREBALL] = {"ABILITY_FIREBALL", 0.75f, 0.45f, 0.50f, 200, 1.00f, 0, 1.6f, 200},
    [KDC_HAPTIC_WATER_SPLASH] = {"WATER_SPLASH", 0.45f, 0.30f, 0.00f, 170, 0.50f, 0, 0.0f, 0},
    [KDC_HAPTIC_OOB_FALL] = {"OOB_FALL", 0.55f, 0.10f, 0.00f, 260, 1.00f, 0, 0.0f, 0},
    [KDC_HAPTIC_CUP_SINK] = {"CUP_SINK", 0.45f, 0.70f, 0.20f, 90, 1.00f, 9, 0.0f, 0},
    [KDC_HAPTIC_HOLE_IN_ONE] = {"HOLE_IN_ONE", 0.90f, 1.00f, 0.60f, 140, 1.00f, 13, 3.0f, 320},
};

typedef struct Playing { KdcHapticPulse pulse; unsigned from, until; bool started; } Playing;

static KdcHapticSink *sink;
static void *sink_context;
static int rumble_percent, shake_setting;
static bool rumble_quiet, shake_quiet;
static Playing playing[SEATS][PULSES];
static unsigned now;               /* frames */
static struct { double amplitude, frames, age, x, y; } shake;
static FILE *trace;
static bool trace_checked;

const char *KdcHapticsName(KdcHapticEvent event)
{ return (unsigned)event < KDC_HAPTIC_EVENTS ? kProfiles[event].name : ""; }

void KdcHapticsSetSink(KdcHapticSink *to, void *context) { sink = to; sink_context = context; }

static void Silence(void)
{
    static const KdcHapticPulse none;
    for (unsigned seat = 0; seat < SEATS; ++seat) {
        bool any = false;
        for (unsigned i = 0; i < PULSES; ++i) any |= playing[seat][i].started && playing[seat][i].until > now;
        memset(playing[seat], 0, sizeof(playing[seat]));
        if (any && sink) sink(sink_context, seat, &none);
    }
}

void KdcHapticsConfigure(int rumble, int shake_strength)
{
    if (rumble != rumble_percent && !rumble) Silence();
    if (!shake_strength) shake.amplitude = 0;
    rumble_percent = rumble < 0 ? 0 : rumble > 100 ? 100 : rumble;
    shake_setting = shake_strength;
}

void KdcHapticsQuiet(bool rumble, bool still)
{
    if (rumble && !rumble_quiet) Silence();
    if (still) shake.amplitude = 0;
    rumble_quiet = rumble;
    shake_quiet = still;
}

void KdcHapticsReset(void)
{
    Silence();
    shake.amplitude = 0;
}

static unsigned Strength(const KdcHapticPulse *p) { return p->low > p->high ? p->low : p->high; }

/* A pad plays one pulse at a time: the strongest that is due. A weaker one goes on after it. */
static void Play(unsigned seat)
{
    Playing *best = NULL, *current = NULL;
    for (unsigned i = 0; i < PULSES; ++i) {
        Playing *p = &playing[seat][i];
        if (p->until <= now) { *p = (Playing){0}; continue; }
        if (p->started) current = p;
        if (p->from <= now && (!best || Strength(&p->pulse) >= Strength(&best->pulse))) best = p;
    }
    if (!best || best == current) return;
    if (current) current->started = false;
    KdcHapticPulse pulse = best->pulse;
    if (now > best->from) pulse.ms = (unsigned)lround((best->until - now) * FRAME_MS);
    best->started = true;
    if (sink && pulse.ms) sink(sink_context, seat, &pulse);
}

static void Queue(unsigned seat, const KdcHapticPulse *pulse, unsigned delay)
{
    Playing *slot = &playing[seat][0];
    for (unsigned i = 1; i < PULSES; ++i)
        if (playing[seat][i].until < slot->until) slot = &playing[seat][i];
    *slot = (Playing){*pulse, now + delay, now + delay + (unsigned)ceil(pulse->ms / FRAME_MS), false};
}

static uint16_t Motor(float strength, float scale) { return (uint16_t)lroundf(FULL * strength * scale); }

static void Log(unsigned frame, KdcHapticEvent event, unsigned seat, float intensity,
                const KdcHapticPulse *pulse, double pixels)
{
    if (!trace_checked) {
        trace_checked = true;
        const char *path = getenv("KDC_HAPTICS_LOG");
        if (path && *path && !(trace = fopen(path, "w")))
            fprintf(stderr, "KDC_HAPTICS_LOG: cannot write %s\n", path);
    }
    if (!trace) return;
    fprintf(trace, "{\"frame\": %u, \"event\": \"%s\", \"seat\": %u, \"intensity\": %.4f, \"low\": %u, "
            "\"high\": %u, \"trigger\": %u, \"ms\": %u, \"shake\": %.3f}\n", frame, KdcHapticsName(event),
            seat, intensity, pulse->low, pulse->high, pulse->trigger, pulse->ms, pixels);
    fflush(trace);
}


static KdcHapticObserver *observer;
void KdcHapticsSetObserver(KdcHapticObserver *observe) { observer = observe; }

void KdcHapticsEmit(KdcHapticEvent event, uint8_t seat, float intensity)
{
    if ((unsigned)event >= KDC_HAPTIC_EVENTS || seat >= SEATS || !snesrecomp_host_frame_is_live()) return;
    const Profile *p = &kProfiles[event];
    if (!(intensity > 0)) intensity = 0;
    if (intensity > 1) intensity = 1;
    if (observer) observer(event, seat, intensity);
    const float scale = p->floor + (1 - p->floor) * intensity;
    const float loud = rumble_quiet ? 0 : scale * rumble_percent / 100;
    const KdcHapticPulse pulse = {Motor(p->low, loud), Motor(p->high, loud), Motor(p->trigger, loud), p->ms};
    const double pixels = shake_quiet || shake_setting == KDC_SHAKE_OFF ? 0 :
        p->shake * scale * (shake_setting == KDC_SHAKE_SUBTLE ? 0.5 : 1);
    if (loud > 0) {
        Queue(seat, &pulse, 0);
        if (p->again) Queue(seat, &pulse, p->again);
        Play(seat);
    }
    if (pixels > KdcHapticsShakeEnvelope(0)) {
        static unsigned turn;
        shake.amplitude = pixels < KDC_SHAKE_LIMIT ? pixels : KDC_SHAKE_LIMIT;
        shake.frames = p->shake_ms / FRAME_MS;
        shake.age = 0;
        /* Mostly up and down, leaning to either side in turn. */
        shake.x = turn++ & 1 ? 0.5 : -0.5;
        shake.y = 0.8660254037844386;
    }
    if (loud > 0 || pixels > 0) Log((unsigned)snes_frame_counter, event, seat, intensity, &pulse, pixels);
}

void KdcHapticsFrame(unsigned frame)
{
    (void)frame;
    ++now;
    for (unsigned seat = 0; seat < SEATS; ++seat) Play(seat);
    if (shake.amplitude && ++shake.age >= shake.frames) shake.amplitude = 0;
}

double KdcHapticsShakeEnvelope(double ahead)
{
    const double left = shake.amplitude ? 1 - (shake.age + ahead) / shake.frames : 0;
    return left <= 0 ? 0 : shake.amplitude * (left < 1 ? left * left : 1);
}

void KdcHapticsShake(double ahead, double *x, double *y)
{
    const double size = KdcHapticsShakeEnvelope(ahead);
    const double age = shake.age + ahead < 0 ? 0 : shake.age + ahead;
    const double wave = size ? size * cos(age * FRAME_MS / 1000 * SHAKE_HZ * 6.283185307179586) : 0;
    *x = wave * shake.x;
    *y = wave * shake.y;
}
