/* See portrait_art.h. */
#include "portrait_art.h"
#include "hd_scaler.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

enum {
    /* The upload lists of src/decomp_status_bar.c, and the colors for them. */
    PORTRAIT_UPLOADS = 0x849e07, PORTRAIT_COLORS = 0x94a849,
    ROM_BYTES = 0x100000, BORDER = 3, SEATS = 2,
};

static unsigned Byte(const uint8_t *rom, unsigned address)
{
    return rom[(address >> 16 & 0x1f) << 15 | (address & 0x7fff)];
}
static unsigned Word(const uint8_t *rom, unsigned address) { return Byte(rom, address) | Byte(rom, address + 1) << 8; }

/* Two strips of 256 bytes, eight rows of the picture in turn. */
static unsigned Ink(const uint8_t *rom, unsigned script, unsigned x, unsigned y)
{
    const unsigned strip = script + y % 16 / 8 * 8;
    const unsigned row = (Word(rom, strip + 3) | Byte(rom, strip + 5) << 16) + (y / 16 * 4 + x / 8) * 32 + y % 8 * 2, bit = 7 - x % 8;
    return (Byte(rom, row) >> bit & 1) | (Byte(rom, row + 1) >> bit & 1) << 1 |
           (Byte(rom, row + 16) >> bit & 1) << 2 | (Byte(rom, row + 17) >> bit & 1) << 3;
}

static void ToHue(const float rgb[3], float *hue, float *vivid, float *value)
{
    const float most = fmaxf(rgb[0], fmaxf(rgb[1], rgb[2])), least = fminf(rgb[0], fminf(rgb[1], rgb[2])), range = most - least;
    *value = most;
    *vivid = most > 0 ? range / most : 0;
    if (range <= 0) *hue = 0;
    else if (most == rgb[0]) *hue = fmodf((rgb[1] - rgb[2]) / range + 6, 6);
    else if (most == rgb[1]) *hue = (rgb[2] - rgb[0]) / range + 2;
    else *hue = (rgb[0] - rgb[1]) / range + 4;
}

static uint32_t FromHue(float hue, float vivid, float value)
{
    uint32_t out = 0xff;
    for (unsigned k = 0; k < 3; ++k) {
        const float at = fmodf(hue + (k ? k > 1 ? 2.0f : 4.0f : 0.0f) + 12, 6);
        const float share = fmaxf(0, fminf(1, fabsf(at - 3) - 1));
        out = out << 8 | (uint32_t)lroundf(255 * value * (1 - vivid * (1 - share)));
    }
    return out;
}

/* From Kirby's pink to somebody else's colour. */
static uint32_t Dyed(uint32_t rgb, uint32_t color, bool spent)
{
    static const float kPink = 5.6f;            /* sixths of the circle */
    const float own[3] = {(float)(rgb >> 16 & 255) / 255, (float)(rgb >> 8 & 255) / 255, (float)(rgb & 255) / 255};
    const float wanted[3] = {(float)(color >> 16 & 255) / 255, (float)(color >> 8 & 255) / 255, (float)(color & 255) / 255};
    float hue, vivid, value, to, much, light;
    ToHue(own, &hue, &vivid, &value);
    ToHue(wanted, &to, &much, &light);
    const float turn = remainderf(to - kPink, 6);
    if (fabsf(turn) > 0.5f) {
        /* All of the picture is between pink and red; both come close to the colour. */
        hue = to + 0.45f * remainderf(hue - kPink, 6) * (turn < 0 ? -1.0f : 1.0f);
        vivid *= 0.35f + 0.65f * fminf(1, much * 1.4f);
    }
    if (spent) { vivid *= 0.22f; value = 0.25f + 0.55f * value; }
    return FromHue(hue, vivid, value);
}

const KdcImage *KdcPortrait(const uint8_t *rom, size_t rom_size, unsigned portrait, uint32_t color, int spent, int seat)
{
    enum { SIDE = KDC_PORTRAIT_SIDE, LARGE = SIDE * KDC_PORTRAIT_SCALE };
    static struct { KdcImage image; const uint8_t *rom; unsigned portrait; uint32_t color; int spent; } kept[SEATS];
    if (!rom || rom_size != ROM_BYTES || portrait >= KDC_PORTRAITS || seat < 0 || seat >= SEATS) return NULL;
    if (kept[seat].image.levels[0] && kept[seat].rom == rom && kept[seat].portrait == portrait &&
        kept[seat].color == color && kept[seat].spent == spent) return &kept[seat].image;
    KdcImageFree(&kept[seat].image);

    uint32_t colors[16];
    float luma[256] = {0};
    for (unsigned i = 0; i < 16; ++i) {
        const unsigned c = Word(rom, PORTRAIT_COLORS + 2 * i);
        const uint32_t rgb = (c & 31) * 255 / 31 << 16 | (c >> 5 & 31) * 255 / 31 << 8 | (c >> 10 & 31) * 255 / 31;
        luma[i] = KdcXbrLuma555((uint16_t)c);
        colors[i] = Dyed(rgb, color, spent != 0);
    }
    uint8_t small[SIDE * SIDE];
    const unsigned script = 0x840000 | Word(rom, PORTRAIT_UPLOADS + portrait * 4);
    for (unsigned y = 0; y < SIDE; ++y)
        for (unsigned x = 0; x < SIDE; ++x) small[y * SIDE + x] = (uint8_t)Ink(rom, script, x + BORDER, y + BORDER);
    uint8_t *large = malloc(LARGE * LARGE);
    uint32_t *pixels = malloc(LARGE * LARGE * sizeof(*pixels));
    if (large && pixels) {
        KdcXbrScale(small, SIDE, SIDE, luma, KDC_PORTRAIT_SCALE, large);
        const float round = LARGE * 0.17f;
        for (int y = 0; y < LARGE; ++y)
            for (int x = 0; x < LARGE; ++x) {
                const float dx = fmaxf(0, round - fminf((float)x + 0.5f, LARGE - 0.5f - (float)x));
                const float dy = fmaxf(0, round - fminf((float)y + 0.5f, LARGE - 0.5f - (float)y));
                const float share = fmaxf(0, fminf(1, round - hypotf(dx, dy) + 0.5f));
                const uint32_t c = colors[large[y * LARGE + x] & 15], a = (uint32_t)lroundf(255 * share);
                /* The canvas has its colours multiplied already. */
                pixels[y * LARGE + x] = a << 24 | (c >> 16 & 255) * a / 255 << 16 | (c >> 8 & 255) * a / 255 << 8 | (c & 255) * a / 255;
            }
        free(large);
        if (KdcImageInit(&kept[seat].image, pixels, LARGE, LARGE)) {
            kept[seat].rom = rom;
            kept[seat].portrait = portrait;
            kept[seat].color = color;
            kept[seat].spent = spent;
            return &kept[seat].image;
        }
        return NULL;
    }
    free(large);
    free(pixels);
    return NULL;
}
