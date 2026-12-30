/* A tone through KdcAudioTempo: as long as the device needs, at the same pitch, no clicks. */
#include "audio_tempo.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { FRAME = 534, RATE = 32040, CAPACITY = 8192, ALL = RATE * 12 };
static int16_t all[ALL * 2];
static double phase;
static const double kHz = 440;

static void Tone(int16_t *out)
{
    for (int i = 0; i < FRAME; ++i, phase += 2 * 3.14159265358979 * kHz / RATE)
        out[i * 2] = out[i * 2 + 1] = (int16_t)(9000 * sin(phase));
}

int main(void)
{
    static int16_t in[FRAME * 2], out[CAPACITY * 2];
    for (int speed = 2; speed <= 3; ++speed) {
        KdcAudioTempoReset();
        phase = 0;
        int queued = 2136, made = 0, lowest = CAPACITY, highest = 0;
        /* A second at normal speed, five fast ones, a second at normal speed. */
        for (int i = 0; i < 60; ++i) { Tone(in); for (int s = 0; s < FRAME * 2; ++s) all[made * 2 + s] = in[s]; made += FRAME; }
        const int fast_from = made;
        for (int i = 0; i < 300 * speed; ++i) {
            Tone(in);
            const int n = KdcAudioTempo(in, FRAME, queued, false, out, CAPACITY - queued);
            CHECK(n >= 0 && n <= CAPACITY - queued && made + n < ALL);
            for (int s = 0; s < n * 2; ++s) all[made * 2 + s] = out[s];
            made += n;
            queued += n;
            if (i % speed == speed - 1) queued -= FRAME; /* the device plays in real time */
            if (i > 60) {
                if (queued < lowest) lowest = queued;
                if (queued > highest) highest = queued;
            }
        }
        const int n = KdcAudioTempo(NULL, 0, queued, true, out, CAPACITY - queued);
        for (int s = 0; s < n * 2; ++s) all[made * 2 + s] = out[s];
        made += n;
        const int fast_to = made;
        for (int i = 0; i < 60; ++i) { Tone(in); for (int s = 0; s < FRAME * 2; ++s) all[made * 2 + s] = in[s]; made += FRAME; }
        /* Never empty, never full. */
        printf("speed %d: queue %d..%d\n", speed, lowest, highest);
        CHECK(lowest > 500 && highest < 6000);
        /* The pitch: rising zero crossings per second. */
        int crossings = 0;
        for (int i = fast_from + 1; i < fast_to; ++i) crossings += all[i * 2 - 2] < 0 && all[i * 2] >= 0;
        const double heard = crossings * (double)RATE / (fast_to - fast_from);
        printf("speed %d: %.1f Hz, %.2f s\n", speed, heard, (fast_to - fast_from) / (double)RATE);
        CHECK(fabs(heard - kHz) < 6);
        CHECK(fabs((fast_to - fast_from) / (double)RATE - 5) < 0.25);
        /* A click is a step no tone of this size makes; the seams include both ends. */
        const double steepest = 9000 * 2 * 3.14159265358979 * kHz / RATE;
        for (int i = 1; i < made; ++i) {
            const int step = abs(all[i * 2] - all[i * 2 - 2]);
            if (step > steepest * 1.35) { fprintf(stderr, "click of %d at %d\n", step, i); return 1; }
        }
        CHECK(!KdcAudioTempo(NULL, 0, 0, true, out, CAPACITY));
    }
    return 0;
}
