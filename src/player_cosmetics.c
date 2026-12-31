/* See player_cosmetics.h and docs/player-colors.md. */
#include "player_cosmetics.h"

#include "snes/ppu.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int r, g, b; } Rgb;    /* 0-255 */

/* What the original shows for each player: the shades at rest, those at the far end of the
 * glow of a shot, and those under water. The glow goes from the first to the second and back
 * in ten steps. */
static const Rgb kRest[2][KDC_SHADES] = {
    {{0xe0, 0x20, 0x58}, {0xf8, 0x48, 0x88}, {0xf8, 0x70, 0xc0}, {0xf8, 0x98, 0xf0}, {0xf8, 0xd0, 0xf8}},
    {{0xa0, 0x30, 0x00}, {0xc8, 0x78, 0x20}, {0xe0, 0xc0, 0x60}, {0xe8, 0xd8, 0xa0}, {0xf8, 0xf8, 0xd0}},
};
static const Rgb kGlow[2][KDC_SHADES] = {
    {{0x80, 0x10, 0x20}, {0xb0, 0x20, 0x28}, {0xe0, 0x20, 0x58}, {0xf8, 0x48, 0x88}, {0xf8, 0x70, 0xc0}},
    {{0x40, 0x10, 0x00}, {0x70, 0x18, 0x00}, {0xa0, 0x28, 0x00}, {0xd8, 0x58, 0x00}, {0xe8, 0x68, 0x00}},
};
static const Rgb kWater[2][KDC_SHADES] = {
    {{0x78, 0x48, 0x60}, {0xa0, 0x70, 0x88}, {0xb0, 0x98, 0xb8}, {0xc0, 0xb8, 0xe0}, {0xd0, 0xe8, 0xf8}},
    {{0x60, 0x50, 0x38}, {0x88, 0x88, 0x58}, {0xa8, 0xc0, 0x88}, {0xb8, 0xd8, 0xb8}, {0xd0, 0xf8, 0xe0}},
};
/* The portraits have a row for each player, with an outline first. Player 2's is another one on
 * the map of a course. */
enum { PORTRAIT_ROW = 0x90, PORTRAIT_SHADE = 0xa, PORTRAIT_KINDS = 2 };
static const Rgb kPortrait[2][PORTRAIT_KINDS][KDC_SHADES] = {
    {{{0x48, 0x18, 0x30}, {0xf8, 0x30, 0x78}, {0xf8, 0x70, 0xc0}, {0xf8, 0x98, 0xf0}, {0xf8, 0xd0, 0xf8}},
     {{0x48, 0x18, 0x30}, {0xf8, 0x30, 0x78}, {0xf8, 0x70, 0xc0}, {0xf8, 0x98, 0xf0}, {0xf8, 0xd0, 0xf8}}},
    {{{0x50, 0x28, 0x08}, {0xa8, 0x58, 0x08}, {0xf8, 0xb8, 0x08}, {0xf8, 0xf8, 0x00}, {0xf8, 0xf8, 0x80}},
     {{0x40, 0x30, 0x18}, {0x88, 0x70, 0x10}, {0xb8, 0xa0, 0x00}, {0xf8, 0xc8, 0x00}, {0xf8, 0xf8, 0xb8}}},
};
/* Dark to light: the feet and the shadow side come first. */
static const Rgb kLooks[KDC_COLOR_COUNT][KDC_SHADES] = {
    [KDC_COLOR_SHADOW] = {{0x28, 0x28, 0x38}, {0x48, 0x48, 0x60}, {0x70, 0x70, 0x90}, {0x98, 0x98, 0xb8}, {0xc8, 0xc8, 0xe0}},
    [KDC_COLOR_NAVY] = {{0x18, 0x18, 0x58}, {0x20, 0x38, 0x98}, {0x38, 0x58, 0xc8}, {0x68, 0x90, 0xe8}, {0xb0, 0xd0, 0xf8}},
    [KDC_COLOR_ROYAL] = {{0x78, 0x00, 0x18}, {0xb8, 0x10, 0x28}, {0xe0, 0x38, 0x28}, {0xf0, 0x98, 0x38}, {0xf8, 0xe0, 0x90}},
    [KDC_COLOR_MINT] = {{0x08, 0x60, 0x40}, {0x18, 0xa0, 0x68}, {0x50, 0xd0, 0x98}, {0x90, 0xf0, 0xc0}, {0xd0, 0xf8, 0xe8}},
    [KDC_COLOR_ICE] = {{0x20, 0x68, 0xb0}, {0x48, 0xa0, 0xe0}, {0x80, 0xc8, 0xf8}, {0xb0, 0xe0, 0xf8}, {0xe0, 0xf8, 0xf8}},
    [KDC_COLOR_CORAL] = {{0xa0, 0x28, 0x48}, {0xe0, 0x50, 0x40}, {0xf8, 0x88, 0x58}, {0xf8, 0xb8, 0x88}, {0xf8, 0xe0, 0xc0}},
};
/* A shade this near to the original is recolored whole, and one beyond the second not at all:
 * those are the colors of fire, ice and sparks. */
enum { NEAR = 20, FAR = 52 };

static KdcPlayerLook looks[2];
static Rgb rest[2][KDC_SHADES], glow[2][KDC_SHADES], water[2][KDC_SHADES], portrait[2][KDC_SHADES];
static bool active;
static uint16_t kept[128], changed[256];
static bool applied;

static Rgb Unpack(uint16_t color)
{
    return (Rgb){(color & 31) << 3, (color >> 5 & 31) << 3, (color >> 10 & 31) << 3};
}

static uint16_t Pack(Rgb c)
{
    const int r = (c.r + 4) >> 3, g = (c.g + 4) >> 3, b = (c.b + 4) >> 3;
    return (uint16_t)((r > 31 ? 31 : r) | (g > 31 ? 31 : g) << 5 | (b > 31 ? 31 : b) << 10);
}

static double Luma(double r, double g, double b) { return 0.299 * r + 0.587 * g + 0.114 * b; }

static int Mix1(int a, int b, double t) { return (int)lrint(a + (b - a) * t); }
static Rgb Mix(Rgb a, Rgb b, double t) { return (Rgb){Mix1(a.r, b.r, t), Mix1(a.g, b.g, t), Mix1(a.b, b.b, t)}; }

/* A hue as bright as an original shade, so any choice is shaded like pink Kirby. */
static Rgb Custom(int hue, int tint, Rgb like)
{
    double c[3];
    const double turn = ((hue % 360) + 360) % 360 / 60.0;
    for (unsigned i = 0; i < 3; ++i) {
        const double away = fabs(fmod(turn - i * 2.0 + 9, 6) - 3);
        c[i] = fmax(0, fmin(1, 2 - away));
    }
    const double pure = Luma(c[0], c[1], c[2]), wanted = Luma(like.r, like.g, like.b) / 255;
    const double strength = fmax(0, fmin(100, tint)) / 100;
    int out[3];
    for (unsigned i = 0; i < 3; ++i) {
        const double full = wanted <= pure ? c[i] * wanted / pure : c[i] + (1 - c[i]) * (wanted - pure) / (1 - pure);
        out[i] = (int)lrint(255 * (wanted + (full - wanted) * strength));
    }
    return (Rgb){out[0], out[1], out[2]};
}

static void Shades(unsigned player, const KdcPlayerLook *look, Rgb out[KDC_SHADES])
{
    const int color = look->color < 0 || look->color >= KDC_COLOR_COUNT ? KDC_COLOR_ORIGINAL : look->color;
    for (unsigned i = 0; i < KDC_SHADES; ++i)
        switch (color) {
        case KDC_COLOR_ORIGINAL: out[i] = kRest[player & 1][i]; break;
        case KDC_COLOR_PINK: out[i] = kRest[0][i]; break;
        case KDC_COLOR_YELLOW: out[i] = kRest[1][i]; break;
        case KDC_COLOR_CUSTOM: out[i] = Custom(look->hue, look->tint, kRest[0][i]); break;
        default: out[i] = kLooks[color][i]; break;
        }
}

void KdcCosmeticsShades(unsigned player, const KdcPlayerLook *look, uint16_t shades[KDC_SHADES])
{
    Rgb colors[KDC_SHADES];
    Shades(player, look, colors);
    for (unsigned i = 0; i < KDC_SHADES; ++i) shades[i] = Pack(colors[i]);
}

static bool Recolored(unsigned player)
{
    return memcmp(rest[player], kRest[player], sizeof(rest[player])) != 0;
}

void KdcCosmeticsSet(const KdcPlayerLook wanted[2])
{
    if (!memcmp(looks, wanted, sizeof(looks))) return;
    memcpy(looks, wanted, sizeof(looks));
    active = false;
    for (unsigned player = 0; player < 2; ++player) {
        Rgb *shade = rest[player];
        Shades(player, &looks[player], shade);
        active |= Recolored(player);
        for (unsigned i = 0; i < KDC_SHADES; ++i) {
            /* The original glow is two shades darker at its far end. */
            glow[player][i] = i >= 2 ? shade[i - 2] : Mix((Rgb){0, 0, 0}, shade[0], i ? 0.78 : 0.56);
            water[player][i] = Mix(kWater[player][i], shade[i], 0.5);
            portrait[player][i] = i >= 2 ? shade[i] :
                i ? Mix(shade[0], shade[1], 0.5) : Mix((Rgb){0, 0, 0}, shade[0], 0.35);
        }
    }
}

bool KdcCosmeticsActive(void) { return active; }

uint32_t KdcCosmeticsAccent(unsigned player)
{
    Rgb c = kRest[player & 1][2];
    if (active) c = rest[player & 1][2];
    return (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | (uint32_t)c.b;
}

static int Apart(Rgb a, Rgb b)
{
    const int r = abs(a.r - b.r), g = abs(a.g - b.g), blue = abs(a.b - b.b);
    return r > g ? (r > blue ? r : blue) : (g > blue ? g : blue);
}

/* How far five colors are from a player's, step by step through the glow. */
static int Closest(const Rgb seen[KDC_SHADES], const Rgb from[KDC_SHADES], const Rgb to[KDC_SHADES],
                   unsigned steps, double *place)
{
    int best = 256;
    for (unsigned step = 0; step <= steps; ++step) {
        const double t = steps ? (double)step / steps : 0;
        int worst = 0;
        for (unsigned i = 0; i < KDC_SHADES && worst < best; ++i) {
            const int apart = Apart(seen[i], Mix(from[i], to[i], t));
            if (apart > worst) worst = apart;
        }
        if (worst < best) { best = worst; *place = t; }
    }
    return best;
}

/* Move five colors to `to`, the less the further they were from the original. */
static unsigned Replace(uint16_t shade[KDC_SHADES], const Rgb seen[KDC_SHADES], const Rgb to[KDC_SHADES], int apart)
{
    unsigned count = 0;
    const double weight = apart <= NEAR ? 1 : (double)(FAR - apart) / (FAR - NEAR);
    for (unsigned i = 0; i < KDC_SHADES; ++i) {
        const uint16_t color = Pack(Mix(seen[i], to[i], weight));
        count += color != (shade[i] & 0x7fff);
        shade[i] = color;
    }
    return count;
}

unsigned KdcCosmeticsRecolor(uint16_t *colors)
{
    enum { FIRST_SHADE = 2, GLOW_STEPS = 10 };
    unsigned count = 0;
    if (!active) return 0;
    for (unsigned row = 128; row < 256; row += 16) {
        uint16_t *shade = colors + row + FIRST_SHADE;
        Rgb seen[KDC_SHADES];
        for (unsigned i = 0; i < KDC_SHADES; ++i) seen[i] = Unpack(shade[i]);
        int best = FAR;
        unsigned player = 0;
        bool wet = false;
        double place = 0;
        for (unsigned p = 0; p < 2; ++p) {
            double t = 0;
            int apart = Closest(seen, kRest[p], kGlow[p], GLOW_STEPS, &t);
            if (apart < best) { best = apart; player = p; place = t; wet = false; }
            apart = Closest(seen, kWater[p], kWater[p], 0, &t);
            if (apart < best) { best = apart; player = p; wet = true; }
        }
        if (best >= FAR || !Recolored(player)) continue;
        Rgb to[KDC_SHADES];
        for (unsigned i = 0; i < KDC_SHADES; ++i)
            to[i] = wet ? water[player][i] : Mix(rest[player][i], glow[player][i], place);
        count += Replace(shade, seen, to, best);
    }
    for (unsigned player = 0; player < 2; ++player) {
        if (!Recolored(player)) continue;
        uint16_t *shade = colors + PORTRAIT_ROW + 16 * player + PORTRAIT_SHADE;
        Rgb seen[KDC_SHADES];
        for (unsigned i = 0; i < KDC_SHADES; ++i) seen[i] = Unpack(shade[i]);
        int best = FAR;
        double unused;
        for (unsigned kind = 0; kind < PORTRAIT_KINDS; ++kind) {
            const int apart = Closest(seen, kPortrait[player][kind], kPortrait[player][kind], 0, &unused);
            if (apart < best) best = apart;
        }
        if (best < FAR) count += Replace(shade, seen, portrait[player], best);
    }
    return count;
}

const uint16_t *KdcCosmeticsPalette(const Ppu *ppu)
{
    if (!active || applied) return ppu->cgram;
    memcpy(changed, ppu->cgram, sizeof(changed));
    KdcCosmeticsRecolor(changed);
    return changed;
}

void KdcCosmeticsApply(Ppu *ppu)
{
    if (!active || applied) return;
    memcpy(kept, ppu->cgram + 128, sizeof(kept));
    KdcCosmeticsRecolor(ppu->cgram);
    applied = true;
}

void KdcCosmeticsRestore(Ppu *ppu)
{
    if (!applied) return;
    memcpy(ppu->cgram + 128, kept, sizeof(kept));
    applied = false;
}
