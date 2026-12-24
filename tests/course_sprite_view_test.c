/* Synthetic ROM tables and graphics; no extracted game data. */
#include "course_sprite_view.h"
#include "course_sprites.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static uint8_t rom[0x100000];
static uint16_t vram[0x8000];
static unsigned Offset(unsigned bank, unsigned address)
{ return ((bank & 0x7f) << 15) | (address & 0x7fff); }
static void Word(unsigned bank, unsigned address, unsigned value)
{
    unsigned o = Offset(bank, address);
    rom[o] = value; rom[o + 1] = value >> 8;
}
static void Script(unsigned bank, unsigned address, unsigned source,
                   unsigned destination, unsigned length)
{
    unsigned o = Offset(bank, address);
    rom[o] = 0;
    Word(bank, address + 1, length);
    Word(bank, address + 3, source);
    rom[o + 5] = 0x8d;
    Word(bank, address + 6, destination);
    rom[o + 8] = 0xff;
    for (unsigned i = 0; i < length; ++i)
        rom[Offset(0x8d, source) + i] = (uint8_t)(source / 32 + i);
}
static void Load(unsigned source, unsigned destination, unsigned length)
{
    unsigned o = Offset(0x8d, source);
    for (unsigned i = 0; i < length; i += 2)
        vram[destination + i / 2] = rom[o + i] | (unsigned)rom[o + i + 1] << 8;
}
static int failures;
#define EXPECT(c) do { if (!(c)) { fprintf(stderr, "line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
/* Ability poses: direction tables, upload lists and layouts with the shape of
 * docs/orbit-camera.md; every picture is a synthetic pattern. */
typedef struct AbilityFixture {
    unsigned family, uploads[2][7], layouts[2][7], phases, stride, plain, mirrored, columns, shared;
} AbilityFixture;
static const uint8_t kShownImage[16] = {0,1,2,3,4,5,6,5,4,3,2,1,0,7,8,7};
static void AbilityTest(const AbilityFixture *f, unsigned player)
{
    const double pi = 3.14159265358979323846;
    const unsigned p = player / 2, base = player ? 0x7e00 : 0x7c00, length = f->columns * 32;
    /* Lists live in free space, not in the tables under test. */
    for (unsigned phase = 0; phase < f->phases; ++phase) {
        for (unsigned d = 0; d < 16; ++d) {
            /* The turning wheel repeats every half turn. */
            unsigned image = kShownImage[(f->shared && !phase) ? d & 7 : d];
            unsigned list = 0xe000 + 0x20 * (9 * phase + image);
            Script(0x87, list, 0x8000 + 0x200 * (9 * phase + image), base, length);
            Script(0x87, list + 8, 0x8100 + 0x200 * (9 * phase + image), base + 0x100, length);
            Word(0x87, f->uploads[p][phase] + 2 * d, list);
            bool flip = f->shared && !phase ? (d & 7) < 2 || (d & 7) == 7 : d >= 7 && d <= 13;
            rom[Offset(0x87, f->layouts[p][phase] + f->stride * d)] = flip ? f->mirrored : f->plain;
        }
    }
    /* A different word everywhere, so no two images are equal. */
    for (unsigned i = 0; i < 0x4000; ++i) Word(0x8d, 0x8000 + 2 * i, i + 1);
    for (unsigned phase = 0; phase < f->phases; ++phase) {
        for (unsigned d = 0; d < 16; ++d) {
            const bool half = f->shared && !phase;
            unsigned image = kShownImage[half ? d & 7 : d];
            unsigned source = 0x8000 + 0x200 * (9 * phase + image);
            Load(source, base, length); Load(source + 0x100, base + 0x100, length);
            unsigned flip = rom[Offset(0x87, f->layouts[p][phase] + f->stride * d)] == f->mirrored;
            const KdcOrbitSprite shown = {.attributes = (uint16_t)((player ? 0x31e2 : 0x31c2) | flip << 14),
                .offset_x = 4, .offset_y = -17, .world = true};
            /* The capture is right, or one step behind the heading. */
            for (int lag = -1; lag <= 1; ++lag) {
                KdcSpriteView view = {.family = (uint8_t)f->family, .player = (uint8_t)player,
                    .direction = (uint8_t)((d + (unsigned)lag) & 15)};
                for (int turn = -7; turn <= 8; ++turn) {
                    KdcOrbitSprite s = shown;
                    bool changed = KdcApplySpriteView(rom, sizeof(rom), vram, view, turn * pi / 8, 8, &s);
                    if (!turn) { EXPECT(!changed && !memcmp(&s, &shown, sizeof(s))); continue; }
                    unsigned target = (d - (unsigned)turn) & 15;
                    unsigned next = 9 * phase + kShownImage[half ? target & 7 : target];
                    unsigned next_flip = rom[Offset(0x87, f->layouts[p][phase] + f->stride * target)] == f->mirrored;
                    EXPECT(changed);
                    EXPECT(s.view_tiles[0] == Offset(0x8d, 0x8040 + 0x200 * next));
                    EXPECT(((s.attributes >> 14) & 1) == next_flip);
                    EXPECT(s.offset_x == (flip == next_flip ? 4 : -12) && s.offset_y == -17);
                }
            }
        }
    }
    /* A neutral or changed picture keeps the original artwork. */
    vram[base] ^= 1;
    KdcOrbitSprite s = {.attributes = player ? 0x31e2 : 0x31c2, .world = true}, before = s;
    EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram,
        (KdcSpriteView){.family = (uint8_t)f->family, .player = (uint8_t)player}, pi / 2, 8, &s));
    EXPECT(!memcmp(&s, &before, sizeof(s)));
}

static void UfoTest(unsigned player)
{
    const double pi = 3.14159265358979323846;
    static const uint8_t layout[8] = {0x27,0x28,0x23,0x23,0x23,0x24,0x25,0x26};
    static const uint8_t tile[6] = {5,7,9,11,9,7};
    const unsigned base = player ? 0x7e50 : 0x7c50, first = player ? 0x31e0 : 0x31c0;
    const unsigned list = player ? 0xd6f7 : 0xb88a;
    Script(0x87, list, 0x8000, base, 0x140);
    Script(0x87, list + 8, 0x8140, base + 0x100, 0x140);
    Load(0x8000, base, 0x140); Load(0x8140, base + 0x100, 0x140);
    for (unsigned d = 0; d < 8; ++d) Word(0x87, (player ? 0xc8c4 : 0xaa4e) + 2 * d, layout[d]);
    for (unsigned d = 0; d < 8; ++d) {
        for (int turn = -7; turn <= 8; ++turn) {
            unsigned from = layout[d] - 0x23, to = layout[(d - (unsigned)turn) & 7] - 0x23;
            KdcOrbitSprite s = {.attributes = (uint16_t)((first + tile[from]) | (from >= 4) << 14),
                .offset_x = -8, .offset_y = -17, .world = true}, before = s;
            bool turned = KdcApplySpriteView(rom, sizeof(rom), vram,
                (KdcSpriteView){.family = KDC_SPRITE_VIEW_UFO, .facing = (uint8_t)d,
                                .player = (uint8_t)player}, turn * pi / 4, 16, &s);
            EXPECT(turned == (((unsigned)turn & 7) != 0));
            before.attributes = (uint16_t)((first + tile[to]) | (to >= 4) << 14);
            EXPECT(!memcmp(&s, &before, sizeof(s)));
        }
    }
    /* Directions 2, 3 and 4 share one image. The capture, which can lag the
     * drawn layout, picks among them: the nearest, or the lowest of two
     * equally near. The eight directions wrap, so 7 is nearest to 2 and 4. */
    static const uint8_t resolved[8] = {2,2,2,3,4,4,4,2};
    for (unsigned facing = 0; facing < 16; ++facing) {
        for (int turn = -3; turn <= 4; ++turn) {
            if (!turn) continue;
            KdcOrbitSprite s = {.attributes = (uint16_t)(first + tile[0]),
                .offset_x = -8, .offset_y = -17, .world = true}, before = s;
            bool turned = KdcApplySpriteView(rom, sizeof(rom), vram,
                (KdcSpriteView){.family = KDC_SPRITE_VIEW_UFO, .facing = (uint8_t)facing,
                                .player = (uint8_t)player}, turn * pi / 4, 16, &s);
            /* $D75A holds heading / 2 in this pose; 8..15 is another pose's. */
            EXPECT(turned == (facing < 8));
            if (facing < 8) {
                unsigned to = layout[(resolved[facing] - (unsigned)turn) & 7] - 0x23;
                before.attributes = (uint16_t)((first + tile[to]) | (to >= 4) << 14);
            }
            EXPECT(!memcmp(&s, &before, sizeof(s)));
        }
    }
    /* A lagging capture must not override an image only one direction has. */
    for (unsigned lag = 0; lag < 8; ++lag) {
        KdcOrbitSprite s = {.attributes = (uint16_t)(first + tile[1]), .offset_x = -8, .world = true};
        EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram,
            (KdcSpriteView){.family = KDC_SPRITE_VIEW_UFO, .facing = (uint8_t)lag,
                            .player = (uint8_t)player}, pi / 4, 16, &s));
        EXPECT(s.attributes == first + tile[0]); /* 5 turned to 4 */
    }
    vram[base] ^= 1;
    KdcOrbitSprite s = {.attributes = (uint16_t)(first + 5), .world = true};
    EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram,
        (KdcSpriteView){.family = KDC_SPRITE_VIEW_UFO, .facing = 2, .player = (uint8_t)player},
        pi / 2, 16, &s));
}

int main(void)
{
    const double pi = 3.14159265358979323846;
    for (unsigned d = 0; d < 16; ++d) {
        Word(0x87, 0xab5e + 2 * d, 0x8000 + 32 * d);
        rom[Offset(0x87, 0xab4e + d)] = d >= 8;
        for (unsigned phase = 0; phase < 3; ++phase)
            Script(0x87, 0x8000 + 32 * d + 9 * phase,
                   0x8000 + 0x400 * d + 0x120 * phase, 0x7c00, 0x120);
    }
    Load(0x8240, 0x7c00, 0x120); /* direction zero, phase two */
    KdcOrbitSprite original = {.attributes = 0x31c0, .offset_x = -12,
        .offset_y = -19, .world = true};
    KdcOrbitSprite s = original;
    KdcSpriteView view = {.family = KDC_SPRITE_VIEW_BALL};
    EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram, view, pi / 2, 8, &s));
    EXPECT(s.view_tiles[0] == Offset(0x8d, 0xb240)); /* direction12, same phase */
    EXPECT(s.attributes == (original.attributes ^ 0x4000));
    EXPECT(s.offset_x == 4 && s.offset_y == -19);
    /* A family without a case must not be matched as this resident ball. */
    s = original;
    view.family = KDC_SPRITE_VIEW_UFO + 1;
    EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram, view, pi / 2, 8, &s));
    EXPECT(!memcmp(&s, &original, sizeof(s)));
    view.family = KDC_SPRITE_VIEW_BALL;
    s = original;
    EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram, view, 0, 8, &s));
    EXPECT(!memcmp(&s, &original, sizeof(s)));
    vram[0x7c00] ^= 1;
    EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram, view, pi / 2, 8, &s));
    EXPECT(!memcmp(&s, &original, sizeof(s)));
    vram[0x7c00] ^= 1;

    /* Stale directions (see KdcApplySpriteView). This table shape, five
     * images shared by direction pairs and told apart by the mirror flag,
     * follows the documented layout; the contents are synthetic. */
    static const uint8_t image[16] = {0,0,1,1,2,2,3,3,2,2,1,1,0,0,4,4};
    static const uint8_t mirror[16] = {0,0,0,0,1,1,0,0,0,0,1,1,1,1,0,0};
    for (unsigned k = 0; k < 5; ++k)
        for (unsigned phase = 0; phase < 3; ++phase)
            Script(0x87, 0x8000 + 32 * k + 9 * phase,
                   0x8000 + 0x400 * k + 0x120 * phase, 0x7c00, 0x120);
    for (unsigned player = 0; player <= 2; player += 2) {
        for (unsigned d = 0; d < 16; ++d) {
            Word(0x87, (player ? 0xc9cb : 0xab5e) + 2 * d, 0x8000 + 32 * image[d]);
            rom[Offset(0x87, (player ? 0xc9bb : 0xab4e) + d)] = mirror[d];
        }
        const KdcSpriteView stale = {.family = KDC_SPRITE_VIEW_BALL,
            .player = (uint8_t)player};
        original = (KdcOrbitSprite){.attributes = 0x31c0, .offset_x = -12,
            .offset_y = -19, .world = true};
        /* Aimed at 2 (image 1, unmirrored), phase one: a quarter turn shows
         * 14, the only image-4 view. */
        Load(0x8520, 0x7c00, 0x120);
        s = original;
        EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram, stale, pi / 2, 8, &s));
        EXPECT(s.view_tiles[0] == Offset(0x8d, 0x9120));
        EXPECT(s.attributes == original.attributes);
        /* Aimed at 10, the same image mirrored: 6 (image 3) is unmirrored. */
        KdcOrbitSprite mirrored = original;
        mirrored.attributes ^= 0x4000;
        s = mirrored;
        EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram, stale, pi / 2, 8, &s));
        EXPECT(s.view_tiles[0] == Offset(0x8d, 0x8d20));
        EXPECT(s.attributes == original.attributes);
        EXPECT(s.offset_x == 4);
        /* A captured direction that matches image and mirror is kept: 3
         * turned by a sixteenth is 2 (image 1); its partner 2 would give 1. */
        s = original;
        EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram,
            (KdcSpriteView){.family = KDC_SPRITE_VIEW_BALL, .direction = 3,
                            .facing = 3, .player = (uint8_t)player}, pi / 8, 8, &s));
        EXPECT(s.view_tiles[0] == Offset(0x8d, 0x8520));
        /* Otherwise the aim direction chooses within the resident pair; an
         * aim that is not resident is ignored and the lower one is used. */
        KdcSpriteView aimed = stale;
        aimed.aimed = true; aimed.aim = 3;
        s = original;
        EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram, aimed, pi / 8, 8, &s));
        EXPECT(s.view_tiles[0] == Offset(0x8d, 0x8520));
        aimed.aim = 5;
        s = original;
        EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram, aimed, pi / 8, 8, &s));
        EXPECT(s.view_tiles[0] == Offset(0x8d, 0x8120));
        /* Aimed at 12: image 0 like the stale 0, but mirrored. A quarter
         * turn shows 8 (image 2, unmirrored), not 12. */
        Load(0x8120, 0x7c00, 0x120);
        s = mirrored;
        EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram, stale, pi / 2, 8, &s));
        EXPECT(s.view_tiles[0] == Offset(0x8d, 0x8920));
        EXPECT(s.attributes == original.attributes);
        /* Every aim, with the cleared 0/0 capture: both members of each
         * shared pair (including 1, whose partner is the stale 0) must turn
         * from the aim, not from the capture. */
        for (unsigned aim = 0; aim < 16; ++aim) {
            Load(0x8000 + 0x400 * image[aim] + 0x120, 0x7c00, 0x120);
            KdcOrbitSprite shown = original;
            if (mirror[aim]) shown.attributes ^= 0x4000;
            KdcSpriteView cleared = stale;
            cleared.aimed = true; cleared.aim = (uint8_t)aim;
            for (unsigned turn = 1; turn <= 4; turn += 3) {
                unsigned target = (aim - turn) & 15;
                s = shown;
                EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram, cleared, turn * pi / 8, 8, &s));
                if (s.view_tiles[0] != Offset(0x8d, 0x8000 + 0x400 * image[target] + 0x120) ||
                    ((s.attributes >> 14) & 1) != mirror[target])
                    fprintf(stderr, "player %u aim %u turn %u\n", player, aim, turn);
                EXPECT(s.view_tiles[0] == Offset(0x8d, 0x8000 + 0x400 * image[target] + 0x120));
                EXPECT(((s.attributes >> 14) & 1) == mirror[target]);
            }
        }
        /* Graphics that match no direction keep the original artwork. */
        Load(0x8120, 0x7c00, 0x120);
        vram[0x7c00] ^= 1;
        s = original;
        EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram, stale, pi / 2, 8, &s));
        EXPECT(!memcmp(&s, &original, sizeof(s)));
        vram[0x7c00] ^= 1;
    }

    /* Tilted parasol uses separate body/umbrella DMA strips and signed
     * direction-dependent attachment offsets. The whole request moves. */
    for (unsigned d = 0; d < 16; ++d) {
        Word(0x85, 0xb54d + 2 * d, 0xc000 + 32 * d);
        Script(0x85, 0xc000 + 32 * d, 0xc000 + 0x200 * d, 0x7c90, 0xc0);
        Script(0x85, 0xc008 + 32 * d, 0xc0c0 + 0x200 * d, 0x7d90, 0xc0);
        rom[Offset(0x85, 0xb539 + d)] = d >= 8;
        Word(0x85, 0xb5d9 + 4 * d, (unsigned)(int)(d - 8));
        Word(0x85, 0xb5db + 4 * d, (unsigned)(int)(-20 + d));
    }
    Load(0xc000, 0x7c90, 0xc0); Load(0xc0c0, 0x7d90, 0xc0);
    original = (KdcOrbitSprite){.attributes = 0x31c9, .offset_x = -16,
        .offset_y = -28, .motion_x = -8, .motion_y = -20, .world = true};
    s = original;
    view = (KdcSpriteView){.family = KDC_SPRITE_VIEW_PARASOL_TILT, .attachment = true};
    EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram, view, pi / 2, 16, &s));
    EXPECT(s.motion_x == 4 && s.motion_y == -8);
    EXPECT(s.view_order == -1);
    EXPECT(s.offset_x == -4 && s.offset_y == -16);
    EXPECT(s.view_tiles[0] == Offset(0x8d, 0xd800));
    EXPECT(s.view_tiles[1] == Offset(0x8d, 0xd820));
    EXPECT(s.view_tiles[2] == Offset(0x8d, 0xd8c0));
    EXPECT(s.view_tiles[3] == Offset(0x8d, 0xd8e0));
    s = original;
    EXPECT(!KdcApplySpriteView(rom, sizeof(rom) - 1, vram, view, pi / 2, 16, &s));
    EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram, view, NAN, 16, &s));
    EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram, view, pi / 2, 32, &s));
    EXPECT(!memcmp(&s, &original, sizeof(s)));

    /* Both player pages and all parasol stages select complete 16px pieces,
     * with opposite turns choosing opposite view directions. */
    for (unsigned player = 0; player <= 2; player += 2) {
        for (unsigned family = KDC_SPRITE_VIEW_PARASOL_UP;
             family <= KDC_SPRITE_VIEW_PARASOL_SIDE; ++family) {
            bool full = family == KDC_SPRITE_VIEW_PARASOL_TILT;
            unsigned table = family == KDC_SPRITE_VIEW_PARASOL_UP ? 0xb3bc :
                             full ? 0xb54d : 0xb6a1;
            unsigned offsets = family == KDC_SPRITE_VIEW_PARASOL_UP ? 0xb3ff :
                               full ? 0xb5d9 : 0xb6dc;
            if (player) table += full ? 32 : 16;
            unsigned destination = player ? 0x7e00 : 0x7c00;
            for (unsigned d = 0; d < (full ? 16u : 8u); ++d) {
                Word(0x85, table + 2 * d, 0xd000 + 32 * d);
                Script(0x85, 0xd000 + 32 * d, 0xe000 + 0x200 * d, destination, 64);
                Script(0x85, 0xd008 + 32 * d, 0xe040 + 0x200 * d, destination + 0x100, 64);
                Word(0x85, offsets + 4 * d, d);
                Word(0x85, offsets + 4 * d + 2, (unsigned)(int)(-20 + d));
            }
            Load(0xe000, destination, 64); Load(0xe040, destination + 0x100, 64);
            original = (KdcOrbitSprite){.attributes = player ? 0x31e0 : 0x31c0,
                .offset_x = -8, .offset_y = -28, .motion_y = -20};
            if (!full) original.attributes += 9; /* resident canopy */
            view = (KdcSpriteView){.family = (uint8_t)family, .player = (uint8_t)player,
                                   .attachment = true};
            /* SIDE retains its original tiles after the live direction
             * changes: infer its source view, never use this stale index. */
            if (family == KDC_SPRITE_VIEW_PARASOL_SIDE) view.direction = 4;
            for (int turn = -1; turn <= 1; turn += 2) {
                s = original;
                unsigned target = turn > 0 ? 12 : 4;
                if (!full) target /= 2;
                EXPECT(KdcApplySpriteView(rom, sizeof(rom), vram, view, turn * pi / 2, 16, &s));
                EXPECT(s.view_tiles[0] == (full ? Offset(0x8d, 0xe000 + target * 0x200) : 0));
                EXPECT(s.view_tiles[3] == (full ? Offset(0x8d, 0xe060 + target * 0x200) : 0));
                EXPECT(s.motion_x == target && s.motion_y == -20 + (double)target);
                EXPECT(s.view_order == (full && turn > 0 ? -1 : 1));
            }
            s = original;
            EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram, view, 2 * pi, 16, &s));
            EXPECT(!memcmp(&s, &original, sizeof(s)));
        }
    }
    /* Recovered state-14 slow roll has two shared, direction-independent
     * frames (docs/orbit-rolling-artwork.md). They must never be mistaken
     * for the normal directional family. These are synthetic pixels and
     * deliberately separate P1/P2 records, not extracted artwork. */
    for (unsigned player = 0; player <= 2; player += 2) {
        unsigned destination = player ? 0x7e00 : 0x7c00;
        unsigned records = player ? 0xc9eb : 0xab7e;
        for (unsigned phase = 0; phase < 2; ++phase) {
            unsigned source = 0xf800 + phase * 0x120;
            Script(0x87, records + phase * 9, source, destination, 0x120);
            /* A unique pattern distinct from all directional fixtures. */
            memset(rom + Offset(0x8d, source), 0xf0 + phase, 0x120);
            Load(source, destination, 0x120);
            view = (KdcSpriteView){.family = KDC_SPRITE_VIEW_BALL,
                                  .player = (uint8_t)player};
            for (unsigned mirror = 0; mirror < 2; ++mirror) {
                original = (KdcOrbitSprite){.attributes = (player ? 0x31e0 : 0x31c0) | mirror * 0x4000,
                    .offset_x = -12, .offset_y = -19, .motion_x = 1, .world = true};
                for (int turn = -8; turn <= 8; ++turn) {
                    s = original;
                    EXPECT(!KdcApplySpriteView(rom, sizeof(rom), vram, view, turn * pi / 2, 8, &s));
                    EXPECT(!memcmp(&s, &original, sizeof(s)));
                }
            }
        }
    }
    static const AbilityFixture abilities[] = {
        {KDC_SPRITE_VIEW_FIREBALL, {{0xa55d, 0xa583}, {0xc3e3, 0xc409}},
         {{0xa537, 0xa537}, {0xc3bd, 0xc3bd}}, 2, 2, 0x09, 0x0b, 6, 0},
        {KDC_SPRITE_VIEW_WHEEL, {{0xa7de, 0xa840, 0xa74d}, {0xc654, 0xc6b6, 0xc5c3}},
         {{0xa7c8, 0xa82a, 0xa82a}, {0xc63e, 0xc6a0, 0xc6a0}}, 3, 1, 0x06, 0x07, 5, 1},
        {KDC_SPRITE_VIEW_HIJUMP,
         {{0xa8cc, 0xa8f3, 0xa919, 0xa93f, 0xa965, 0xa98b, 0xa9b1},
          {0xc742, 0xc769, 0xc78f, 0xc7b5, 0xc7db, 0xc801, 0xc827}},
         {{0xa2f9, 0xa2f9, 0xa2f9, 0xa2f9, 0xa2f9, 0xa2f9, 0xa2f9},
          {0xc19e, 0xc19e, 0xc19e, 0xc19e, 0xc19e, 0xc19e, 0xc19e}}, 7, 1, 0x06, 0x07, 5, 0},
    };
    for (unsigned player = 0; player <= 2; player += 2) {
        for (unsigned i = 0; i < sizeof(abilities) / sizeof(*abilities); ++i) {
            memset(rom, 0, sizeof(rom)); memset(vram, 0, sizeof(vram));
            AbilityTest(&abilities[i], player);
        }
        memset(rom, 0, sizeof(rom)); memset(vram, 0, sizeof(vram));
        UfoTest(player);
    }
    return failures ? 1 : 0;
}
