/* Colors and characters of the players, without a ROM. */
#include "casual_rules.h"
#include "character_archetypes.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "player_cosmetics.h"
#include "replay_format.h"
#include "snes/ppu.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static unsigned rules;
unsigned KdcRules(void) { return rules; }
static uint32_t points[16];
static unsigned point_count;
bool KdcFlowOnInside(uint32_t pc, KdcFlowHandler handler)
{
    CHECK(handler == KdcCharacterTune && point_count < 16);
    points[point_count++] = pc;
    return true;
}

static uint16_t Rgb(unsigned hex)
{
    return (uint16_t)((hex >> 19 & 31) | (hex >> 11 & 31) << 5 | (hex >> 3 & 31) << 10);
}
static double Luma(uint16_t c) { return 0.299 * (c & 31) + 0.587 * (c >> 5 & 31) + 0.114 * (c >> 10 & 31); }
static void Rising(const uint16_t *shade, const char *what, int a, int b)
{
    for (unsigned i = 1; i < KDC_SHADES; ++i)
        if (Luma(shade[i]) <= Luma(shade[i - 1])) {
            fprintf(stderr, "%s %d/%d: shade %u is no lighter than the one before\n", what, a, b, i);
            exit(1);
        }
}

static const unsigned kPink[5] = {0xe02058, 0xf84888, 0xf870c0, 0xf898f0, 0xf8d0f8};
static const unsigned kPinkGlow[5] = {0x801020, 0xb02028, 0xe02058, 0xf84888, 0xf870c0};
static const unsigned kPinkWet[5] = {0x784860, 0xa07088, 0xb098b8, 0xc0b8e0, 0xd0e8f8};
static const unsigned kPinkPortrait[5] = {0x481830, 0xf83078, 0xf870c0, 0xf898f0, 0xf8d0f8};
static const unsigned kYellow[5] = {0xa03000, 0xc87820, 0xe0c060, 0xe8d8a0, 0xf8f8d0};
static const unsigned kFire[5] = {0xd02058, 0xd85860, 0xe88870, 0xf0c078, 0xf8f080};

static void Put(uint16_t *colors, unsigned at, const unsigned *shades)
{
    for (unsigned i = 0; i < 5; ++i) colors[at + i] = Rgb(shades[i]);
}

static void Palette(uint16_t *c)
{
    for (unsigned i = 0; i < 256; ++i) c[i] = (uint16_t)(i * 97 & 0x7fff);
    Put(c, 0x82, kPink);
    Put(c, 0x92, kYellow);
    Put(c, 0x9a, kPinkPortrait);
}

static void Colors(void)
{
    static uint16_t before[256], after[256];
    KdcPlayerLook looks[2] = {{KDC_COLOR_ORIGINAL, 0, 0}, {KDC_COLOR_ORIGINAL, 0, 0}};
    Palette(before);
    memcpy(after, before, sizeof(after));
    KdcCosmeticsSet(looks);
    CHECK(!KdcCosmeticsActive() && !KdcCosmeticsRecolor(after) && !memcmp(before, after, sizeof(after)));
    /* The color a player has anyway changes nothing either. */
    looks[0].color = KDC_COLOR_PINK; looks[1].color = KDC_COLOR_YELLOW;
    KdcCosmeticsSet(looks);
    CHECK(!KdcCosmeticsActive());

    /* Every look, and every custom hue and tint, is shaded from dark to light. */
    for (int color = 0; color < KDC_COLOR_COUNT; ++color)
        for (int hue = 0; hue < (color == KDC_COLOR_CUSTOM ? 360 : 1); hue += 3)
            for (int tint = 0; tint <= 100; tint += 25)
                for (unsigned player = 0; player < 2; ++player) {
                    const KdcPlayerLook look = {color, hue, tint};
                    uint16_t shade[KDC_SHADES];
                    KdcCosmeticsShades(player, &look, shade);
                    Rising(shade, "look", color, hue);
                }

    for (int color = KDC_COLOR_PINK; color < KDC_COLOR_COUNT; ++color) {
        for (unsigned player = 0; player < 2; ++player) {
            looks[player] = (KdcPlayerLook){color, 210, 100};
            looks[!player] = (KdcPlayerLook){KDC_COLOR_ORIGINAL, 0, 0};
            KdcCosmeticsSet(looks);
            Palette(before);
            memcpy(after, before, sizeof(after));
            KdcCosmeticsRecolor(after);
            uint16_t shade[KDC_SHADES];
            KdcCosmeticsShades(player, &looks[player], shade);
            for (unsigned i = 0; i < 256; ++i) {
                const unsigned row = player ? 0x92 : 0x82;
                if (i >= row && i < row + 5) CHECK(after[i] == shade[i - row]);
                else if (!player && i >= 0x9a && i < 0x9f) continue;
                else CHECK(after[i] == before[i]);    /* color 0, outlines and all others */
            }
            if (!player) Rising(after + 0x9a, "portrait", color, 0);
        }
    }

    /* The glow of a shot and water stay shaded; the glow moves in steps, without a jump. */
    looks[0] = (KdcPlayerLook){KDC_COLOR_NAVY, 0, 0};
    looks[1] = (KdcPlayerLook){KDC_COLOR_ORIGINAL, 0, 0};
    KdcCosmeticsSet(looks);
    CHECK((KdcCosmeticsAccent(0) & 0xff) > (KdcCosmeticsAccent(0) >> 16) && KdcCosmeticsAccent(1) == 0xe0c060);
    uint16_t last[KDC_SHADES] = {0};
    for (unsigned step = 0; step <= 10; ++step) {
        Palette(after);
        for (unsigned i = 0; i < 5; ++i) {
            unsigned mixed = 0;
            for (unsigned part = 0; part < 24; part += 8) {
                const int a = kPink[i] >> part & 255, b = kPinkGlow[i] >> part & 255;
                mixed |= (unsigned)(a + (b - a) * (int)step / 10) << part;
            }
            after[0x82 + i] = Rgb(mixed);
        }
        KdcCosmeticsRecolor(after);
        Rising(after + 0x82, "glow", (int)step, 0);
        for (unsigned i = 0; i < 5; ++i) {
            CHECK((after[0x82 + i] >> 10) >= (after[0x82 + i] & 31));     /* no pink comes through */
            if (step) CHECK(fabs(Luma(after[0x82 + i]) - Luma(last[i])) < 4);
            last[i] = after[0x82 + i];
        }
    }
    Palette(after);
    Put(after, 0x82, kPinkWet);
    KdcCosmeticsRecolor(after);
    Rising(after + 0x82, "water", 0, 0);
    CHECK(after[0x83] != Rgb(kPinkWet[1]));
    /* Fire is fire. */
    Palette(before);
    Put(before, 0x82, kFire);
    memcpy(after, before, sizeof(after));
    KdcCosmeticsRecolor(after);
    CHECK(!memcmp(after + 0x80, before + 0x80, 16 * sizeof(*after)));

    /* Emulated color memory is as before once a picture is drawn. */
    static Ppu ppu;
    Palette(ppu.cgram);
    Palette(before);
    const uint16_t *shown = KdcCosmeticsPalette(&ppu);
    CHECK(shown != ppu.cgram && shown[0x84] != before[0x84] && !memcmp(ppu.cgram, before, sizeof(before)));
    KdcCosmeticsApply(&ppu);
    KdcCosmeticsApply(&ppu);
    CHECK(ppu.cgram[0x84] == shown[0x84] && KdcCosmeticsPalette(&ppu) == ppu.cgram);
    KdcCosmeticsRestore(&ppu);
    KdcCosmeticsRestore(&ppu);
    CHECK(!memcmp(ppu.cgram, before, sizeof(before)));
}

static uint8_t ram[0x20000], kept[0x20000];
static void Write(unsigned a, unsigned v) { ram[a] = (uint8_t)v; ram[a + 1] = (uint8_t)(v >> 8); }
static int Read(unsigned a) { return (int16_t)(ram[a] | ram[a + 1] << 8); }

static void Characters(void)
{
    enum { DP = 0x300, KNOCK = DP + 0x36 };
    static CpuState cpu;
    cpu.ram = ram;
    cpu.D = DP;
    /* The points are registered once, when first needed. */
    KdcCharactersInitialize();
    CHECK(!point_count);
    KdcCharactersUse();
    KdcCharactersUse();
    CHECK(point_count == 8);

    /* Kirby's numbers are the original ones, and with the rule off nobody counts. */
    for (int32_t v = -32768; v < 32768; ++v) CHECK((int16_t)KdcCharacterScale((uint16_t)v, KDC_TUNE_ONE) ==
                                                  (v == -32768 ? -32767 : v));
    for (unsigned character = 0; character < KDC_CHARACTER_COUNT; ++character) {
        const KdcCharacterTuning *t = KdcCharacterTuningOf(character);
        const uint16_t factors[] = {t->speed, t->spin, t->lift, t->friction, t->bounce_height, t->bounce_speed, t->knock};
        for (unsigned i = 0; i < 7; ++i) {
            if (!character) CHECK(factors[i] == KDC_TUNE_ONE);
            /* Extreme values keep their sign and their order, and stay in range. */
            int last = -40000;
            for (int32_t v = -32768; v < 32768; v += 13) {
                const int now = (int16_t)KdcCharacterScale((uint16_t)v, factors[i]);
                CHECK(now >= last && (v <= 0 || now >= 0) && (v >= 0 || now <= 0));
                last = now;
            }
        }
    }
    for (unsigned character = 0; character < KDC_CHARACTER_COUNT; ++character)
        for (unsigned on = 0; on < 2; ++on) {
            /* Player 2 plays the character; player 1 is always Kirby. */
            rules = (on ? KDC_RULE_CHARACTERS : 0) |
                    character << (KDC_RULE_CHARACTER_SHIFT + KDC_RULE_CHARACTER_BITS);
            CHECK(KdcCharacterOf(0) == KDC_CHARACTER_KIRBY && KdcCharacterOf(2) == (on ? character : 0));
            for (unsigned player = 0; player < 4; player += 2) {
                memset(ram, 0, sizeof(ram));
                Write(TURN_PLAYER, player); Write(LIVE_PLAYER, player);
                Write(LOFT, 60);
                Write(SHOT_SPEED, 4000); Write(SPIN_X, 0xff00); Write(SPIN_Y, 300);
                Write(VELOCITY_Z, 2000); Write(FRICTION, 0xc00);
                Write(BOUNCE_SPEED, 0x7d6f); Write(BOUNCE_HEIGHT, 0x5332);
                Write(KNOCK, 0xf000); Write(KNOCK + 2, 1000); Write(KNOCK + 4, 0);
                memcpy(kept, ram, sizeof(ram));
                for (unsigned i = 0; i < point_count; ++i)
                    if (points[i] >> 12 != 0x81b) KdcCharacterTune(&cpu, points[i]);
                if (!on || !player || !character) { CHECK(!memcmp(kept, ram, sizeof(ram))); continue; }
                const KdcCharacterTuning *t = KdcCharacterTuningOf(character);
                CHECK(Read(SHOT_SPEED) == 4000 * t->speed / 256 && Read(FRICTION) == 0xc00 * t->friction / 256);
                CHECK(Read(SPIN_X) == -256 * t->spin / 256 && Read(SPIN_Y) == 300 * t->spin / 256);
                CHECK(Read(BOUNCE_HEIGHT) == 0x5332 * t->bounce_height / 256 && Read(BOUNCE_SPEED) > 0);
                CHECK(Read(KNOCK) == -4096 * t->knock / 256 && Read(KNOCK + 4) == 0);
            }
        }
    CHECK(KdcCharacterTuningOf(KDC_CHARACTER_DEDEDE)->speed == 287);           /* 12% more */
    CHECK(KdcCharacterTuningOf(KDC_CHARACTER_META_KNIGHT)->spin == 320);       /* 25% more */

    /* A replay has room for both characters. */
    const unsigned all = KDC_RULE_CHARACTER_MASK << KDC_REPLAY_CHARACTER_SHIFT;
    CHECK(all == KDC_REPLAY_CHARACTER_MASK && !(all & ~KDC_REPLAY_FLAG_KNOWN_MASK) &&
          !(all & (KDC_REPLAY_FLAG_CHARACTERS | KDC_REPLAY_FLAG_RETRY_MENU | KDC_REPLAY_FLAG_ASSISTS)));
}

int main(void)
{
    Colors();
    Characters();
    puts("players passed");
    return 0;
}
