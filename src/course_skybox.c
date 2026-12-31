/* Colours for the sky all around the course, from the wallpaper that the hole shows. The GPU
 * paints it (kOrbitSkyFragment). See docs/diorama.md. */
#include "course_effects.h"

#include <math.h>
#include <string.h>

typedef struct Tone { double rgb[3], light, weight; } Tone;

static void Unpack(uint32_t color, double rgb[3])
{
    for (unsigned k = 0; k < 3; ++k) rgb[k] = ((color >> (16 - 8 * k)) & 255) / 255.0;
}
static double Light(const double rgb[3]) { return 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2]; }

static void Mix(float out[3], const double a[3], const double b[3], double t)
{
    for (unsigned k = 0; k < 3; ++k) out[k] = (float)fmax(0, fmin(1, a[k] + (b[k] - a[k]) * t));
}

void KdcSkyFromScenery(const uint8_t *texels, uint64_t revision, const uint32_t colors[32],
                       uint32_t backdrop, KdcSky *sky)
{
    enum { SIDE = 256, STEP = 2 };
    static const uint8_t *counted;
    static uint64_t counted_revision;
    static unsigned counts[32];
    if (texels && (texels != counted || revision != counted_revision)) {
        memset(counts, 0, sizeof(counts));
        for (unsigned y = 0; y < SIDE; y += STEP)
            for (unsigned x = 0; x < SIDE; x += STEP) ++counts[texels[y * SIDE + x] & 31];
        counted = texels;
        counted_revision = revision;
    }
    *sky = (KdcSky){.enabled = true};
    Tone tones[32];
    double average[3] = {0}, total = 0;
    for (unsigned i = 0; i < 32; ++i) {
        Unpack(i && texels && colors ? colors[i] : backdrop, tones[i].rgb);
        tones[i].light = Light(tones[i].rgb);
        tones[i].weight = texels ? counts[i] : i == 0;
        for (unsigned k = 0; k < 3; ++k) average[k] += tones[i].rgb[k] * tones[i].weight;
        total += tones[i].weight;
    }
    for (unsigned k = 0; k < 3; ++k) average[k] /= total;
    /* The most common colour, and the one that is common and most unlike it. */
    unsigned first = 0, second = 0;
    double best = -1;
    for (unsigned i = 0; i < 32; ++i) if (tones[i].weight > tones[first].weight) first = i;
    for (unsigned i = 0; i < 32; ++i) {
        double unlike = 0;
        for (unsigned k = 0; k < 3; ++k) unlike += fabs(tones[i].rgb[k] - tones[first].rgb[k]);
        const double score = sqrt(tones[i].weight / total) * unlike;
        if (score > best) { best = score; second = i; }
    }
    const Tone *dark = &tones[first], *bright = &tones[second];
    if (dark->light > bright->light) { const Tone *swap = dark; dark = bright; bright = swap; }
    static const double white[3] = {1, 1, 1}, black[3] = {0.012, 0.016, 0.05};
    const double light = Light(average);
    sky->stars = light < 0.27;
    double soft[3];
    for (unsigned k = 0; k < 3; ++k) soft[k] = 0.55 * bright->rgb[k] + 0.45 * average[k];
    if (sky->stars) {
        Mix(sky->near_color, dark->rgb, black, 0.72);
        Mix(sky->far_color, average, black, 0.45);
        Mix(sky->patch_color, bright->rgb, average, 0.35);
        Mix(sky->cloud_color, bright->rgb, white, 0.6);
        Mix(sky->haze_color, average, black, 0.25);
    } else {
        Mix(sky->near_color, dark->rgb, average, 0.15);
        Mix(sky->far_color, soft, dark->rgb, 0.30);
        Mix(sky->patch_color, bright->rgb, dark->rgb, 0.45);
        Mix(sky->cloud_color, white, bright->rgb, 0.10);
        Mix(sky->haze_color, soft, white, 0.45);
    }
    for (unsigned k = 0; k < 3; ++k)
        sky->average |= (uint32_t)(average[k] * 255 + 0.5) << (16 - 8 * k);
}
