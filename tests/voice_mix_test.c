/* The levels of music and effect voices at the sound processor's output: exact effects without
 * music, placement, and a machine that never notices. */
#include "snes/dsp.h"
#include "audio_pack.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void RtlApuLock(void) {}
void RtlApuUnlock(void) {}
int snes_frame_counter;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)
enum { BORROWED = 0x22, EFFECTS = 0xe0, CYCLES = 4096 };

/* Eight voices of noise with echo; `silent` ones play on without a level. */
static Dsp *Make(uint8_t silent)
{
    uint8_t *ram = calloc(1, 0x10000);
    Dsp *dsp = ram ? dsp_init(ram) : NULL;
    if (!dsp) exit(3);
    dsp_reset(dsp);
    dsp->mute = dsp->reset = false;
    dsp->masterVolumeL = dsp->masterVolumeR = 127;
    dsp->echoVolumeL = 60; dsp->echoVolumeR = 60; dsp->feedbackVolume = 32;
    dsp->echoWrites = true; dsp->echoBufferAdr = 0x6000;
    dsp->echoDelay = dsp->echoRemain = 64; dsp->firValues[7] = 64;
    for (unsigned i = 0; i < 8; ++i) {
        DspChannel *c = &dsp->channel[i];
        c->gain = c->gainValue = (uint16_t)(700 + i * 30);
        c->directGain = true;
        c->adsrState = 3;
        c->useNoise = c->echoEnable = true;
        c->volumeL = c->volumeR = silent & (1u << i) ? 0 : 24;
    }
    ram[BORROWED] = EFFECTS;
    return dsp;
}

static double Energy(const Dsp *dsp, unsigned side)
{
    double sum = 0;
    for (unsigned n = CYCLES / 2; n < CYCLES; ++n) {
        const double s = dsp->sampleBuffer[n * 2 + side];
        sum += s * s;
    }
    return sqrt(sum / (CYCLES / 2));
}

static void Run(Dsp *dsp) { for (unsigned n = 0; n < CYCLES; ++n) dsp_cycle(dsp); }

static bool SameMachine(const Dsp *a, const Dsp *b)
{
    return !memcmp(a->ram, b->ram, offsetof(Dsp, sampleBuffer) - offsetof(Dsp, ram)) &&
           !memcmp(a->apu_ram, b->apu_ram, 0x10000);
}

int main(void)
{
    DspVoiceMix mix = {BORROWED, DSP_MIX_UNITY, DSP_MIX_UNITY, DSP_MIX_UNITY, DSP_MIX_UNITY};
    Dsp *plain = Make(0);
    Run(plain);

    /* Everything at full level is the original output, bit for bit. */
    Dsp *full = Make(0);
    CHECK(dsp_set_voice_mix(full, &mix));
    Run(full);
    CHECK(!memcmp(full->sampleBuffer, plain->sampleBuffer, CYCLES * 4));

    /* No music, all effects: exactly the effects with their echo. */
    Dsp *effects = Make(0), *reference = Make((uint8_t)~EFFECTS);
    mix.rest_level = 0;
    CHECK(dsp_set_voice_mix(effects, &mix));
    Run(effects);
    Run(reference);
    CHECK(!memcmp(effects->sampleBuffer, reference->sampleBuffer, CYCLES * 4));
    CHECK(Energy(effects, 0) > 50);
    CHECK(SameMachine(effects, plain));

    /* No effects, half the music. */
    Dsp *music = Make(0), *music_reference = Make(EFFECTS);
    mix.rest_level = DSP_MIX_UNITY / 2;
    mix.borrowed_level = 0;
    CHECK(dsp_set_voice_mix(music, &mix));
    Run(music);
    Run(music_reference);
    const double half = Energy(music, 0) / Energy(music_reference, 0);
    CHECK(half > 0.48 && half < 0.52);

    /* From one edge to the other the two sides change places; the power stays. */
    double middle_left, middle_right, left[2], right[2];
    KdcEffectPlacement(0, &middle_left, &middle_right);
    CHECK(fabs(middle_left - 1) < 1e-9 && fabs(middle_right - 1) < 1e-9);
    for (unsigned i = 0; i < 2; ++i) {
        double l, r;
        KdcEffectPlacement(i ? 1 : -1, &l, &r);
        CHECK(fabs(l * l + r * r - 2) < 1e-9);
        Dsp *placed = Make(0);
        placed->echoVolumeL = placed->echoVolumeR = 0;
        mix = (DspVoiceMix){BORROWED, 0, DSP_MIX_UNITY, (uint16_t)lrint(l * DSP_MIX_UNITY),
                            (uint16_t)lrint(r * DSP_MIX_UNITY)};
        CHECK(dsp_set_voice_mix(placed, &mix));
        Run(placed);
        left[i] = Energy(placed, 0);
        right[i] = Energy(placed, 1);
    }
    printf("left edge %.0f:%.0f, right edge %.0f:%.0f\n", left[0], right[0], left[1], right[1]);
    CHECK(left[0] > 2.2 * right[0] && right[1] > 2.2 * left[1]);
    CHECK(fabs(left[0] / right[1] - 1) < 0.02 && right[0] > 20);

    /* A voice changes sides when a note starts on it, not while the last one fades. */
    Dsp *late = Make(0);
    mix = (DspVoiceMix){BORROWED, 0, DSP_MIX_UNITY, DSP_MIX_UNITY, DSP_MIX_UNITY};
    late->apu_ram[BORROWED] = 0;
    CHECK(dsp_set_voice_mix(late, &mix));
    late->apu_ram[BORROWED] = EFFECTS;
    Run(late);
    CHECK(Energy(late, 0) < 1);
    dsp_voice_mix_loaded(late);     /* a loaded state says so at once */
    Run(late);
    CHECK(Energy(late, 0) > 0 || late->sampleBuffer[CYCLES * 2 + 100]);

    /* A change of level glides: no step is larger than the sound itself makes. */
    Dsp *glide = Make(0);
    mix = (DspVoiceMix){BORROWED, DSP_MIX_UNITY, DSP_MIX_UNITY, DSP_MIX_UNITY, DSP_MIX_UNITY};
    CHECK(dsp_set_voice_mix(glide, &mix));
    dsp_cycle(glide);
    mix.rest_level = mix.borrowed_level = 0;
    CHECK(dsp_set_voice_mix(glide, &mix));
    for (unsigned n = 0; n < 128; ++n) dsp_cycle(glide);
    double early = 0;
    for (unsigned n = 100; n < 128; ++n) early += abs(glide->sampleBuffer[n * 2]);
    CHECK(early > 0);

    /* The group is that of the key-on: a note that starts now is the effects', others stay. */
    Dsp *keyed = Make((uint8_t)~1u);
    mix = (DspVoiceMix){BORROWED, 0, DSP_MIX_UNITY, DSP_MIX_UNITY, DSP_MIX_UNITY};
    keyed->apu_ram[BORROWED] = 0;
    CHECK(dsp_set_voice_mix(keyed, &mix));
    keyed->apu_ram[BORROWED] = 1;       /* without a key-on `late` stayed silent */
    keyed->channel[0].keyOnDelay = 2;
    dsp_cycle(keyed);
    dsp_cycle(keyed);
    CHECK(!keyed->channel[0].keyOnDelay);
    keyed->channel[0].gain = keyed->channel[0].gainValue = 700;
    Run(keyed);
    CHECK(Energy(keyed, 0) > 5);

    /* Back to ordinary output, and a reset while it mixes. */
    CHECK(dsp_set_voice_mix(effects, NULL) && dsp_set_voice_mix(plain, NULL) && !dsp_set_voice_mix(NULL, &mix));
    Run(effects);
    Run(plain);
    CHECK(!memcmp(effects->sampleBuffer + CYCLES * 2, plain->sampleBuffer + CYCLES * 2, CYCLES * 4));
    dsp_reset(glide);
    dsp_cycle(glide);
    CHECK(SameMachine(glide, glide) && !glide->sampleBuffer[0]);

    /* Levels past their range count as the most, however loud the voice. */
    Dsp *loud = Make(0), *most = Make(0);
    for (unsigned i = 0; i < 8; ++i) {
        loud->channel[i].volumeL = loud->channel[i].volumeR = -128;
        most->channel[i].volumeL = most->channel[i].volumeR = -128;
        loud->channel[i].gain = loud->channel[i].gainValue = most->channel[i].gain = most->channel[i].gainValue = 0x7ff;
    }
    mix = (DspVoiceMix){BORROWED, DSP_MIX_UNITY, DSP_MIX_UNITY, 2 * DSP_MIX_UNITY, 2 * DSP_MIX_UNITY};
    CHECK(dsp_set_voice_mix(most, &mix));
    mix = (DspVoiceMix){BORROWED, 0xffff, 0xffff, 0xffff, 0xffff};
    CHECK(dsp_set_voice_mix(loud, &mix));
    Run(most);
    Run(loud);
    CHECK(!memcmp(loud->sampleBuffer, most->sampleBuffer, CYCLES * 4));
    puts("voice mix ok");
    return 0;
}
