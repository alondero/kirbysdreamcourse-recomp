/* See stage_pose.h. */
#include "stage_pose.h"

#include <math.h>
#include <string.h>

#define STEP_ANGLE 0.39269908f              /* a sixteenth of a turn */
enum {
    PICTURE_SETS = 0x87db32,                /* decomp_kirby_pictures.c */
    LOOKS_AT = 64,                          /* words of a picture that tell it from the others */
    MOST = 448, LAYOUT_LONG_START = 0x7e, ROM_BYTES = 0x100000,
};

typedef struct { uint32_t source, hash; KdcStagePose pose; } Known;
static Known known[MOST];
static unsigned known_count;
static const uint8_t *known_rom;

static size_t Offset(uint32_t address) { return (address >> 16 & 0x1f) << 15 | (address & 0x7fff); }
static unsigned Word(const uint8_t *rom, size_t at) { return rom[at] | (unsigned)rom[at + 1] << 8; }

static uint32_t Mixed(uint32_t hash, unsigned word) { return (hash ^ word) * 0x01000193u; }

static void Know(const uint8_t *rom, uint32_t source, KdcStagePoseKind kind, unsigned n, float sixteenths)
{
    const size_t at = Offset(source);
    if ((source >> 16) < 0x80 || (source >> 16) > 0x9f || at + 2 * LOOKS_AT > ROM_BYTES || known_count == MOST) return;
    for (unsigned i = 0; i < known_count; ++i) if (known[i].source == source) return;
    uint32_t hash = 0x811c9dc5u;
    for (unsigned i = 0; i < LOOKS_AT; ++i) hash = Mixed(hash, Word(rom, at + 2 * i));
    known[known_count++] = (Known){source, hash, {kind, (uint8_t)n, sixteenths * STEP_ANGLE, source}};
}

/* The pictures that decomp_kirby_pictures.c builds: sets with rows for the directions, where 0 is to
 * the viewer's front right, 2 right, 6 away and 14 to the viewer. */
static void KnowSets(const uint8_t *rom)
{
    static const struct { uint8_t set, rows; KdcStagePoseKind kind; } kSets[] = {
        {1, 8, KDC_STAGE_STANDS}, {2, 16, KDC_STAGE_FLIPS}, {3, 1, KDC_STAGE_CHEERS}, {4, 2, KDC_STAGE_WALKS},
        {5, 8, KDC_STAGE_CROUCHES}, {6, 8, KDC_STAGE_ARMS_UP}, {7, 8, KDC_STAGE_SWAYS}, {8, 16, KDC_STAGE_TWIRLS}, {9, 4, KDC_STAGE_STARES},
    };
    for (unsigned i = 0; i < sizeof(kSets) / sizeof(kSets[0]); ++i) {
        const size_t head = Offset(0x870000u | Word(rom, Offset(PICTURE_SETS) + 2 * kSets[i].set));
        const unsigned pictures = rom[head], shift = rom[head + 2];
        size_t row = Offset(0x870000u | Word(rom, head + 3));
        for (unsigned r = 0; r < kSets[i].rows; ++r, row += 2 + 2 * pictures)
            for (unsigned n = 0; n < pictures; ++n) {
                /* A mirrored picture is known by its original. */
                size_t layout = Offset(0x890000u | Word(rom, row));
                if (rom[layout] == LAYOUT_LONG_START) layout += 3;
                const size_t upload = Offset(0x870000u | Word(rom, row + 2 + 2 * n));
                if (rom[layout + 2] & 0x40) continue;
                KdcStagePoseKind kind = kSets[i].kind;
                float way = (float)((r << shift) + 2);
                unsigned number = n;
                if (kind == KDC_STAGE_STANDS && n) kind = KDC_STAGE_STEPS;
                if (kind == KDC_STAGE_CHEERS) { kind = (KdcStagePoseKind)(KDC_STAGE_CHEERS + n); number = 0; way = n == 1 || n == 2 ? 6 : 0; }
                if (kind == KDC_STAGE_WALKS) way = r ? -4.5f : 6;
                if (kind == KDC_STAGE_STARES) { number = (r * 2 + n * 1) & 7; way = 0; }
                Know(rom, Word(rom, upload + 3) | (uint32_t)rom[upload + 5] << 16, kind, number, way);
            }
    }
}

static void Learn(const uint8_t *rom)
{
    known_rom = rom;
    known_count = 0;
    /* Single pictures, by the upload lists of decomp_intro_pictures.h. */
    static const struct { uint32_t source; uint8_t kind, n; int8_t way; } kSingle[] = {
        {0x93f7d6, KDC_STAGE_BALL, 0, 0}, {0x90f4fc, KDC_STAGE_SQUASHED, 0, 0},
        {0x91d90f, KDC_STAGE_HURT, 0, 0}, {0x91da2f, KDC_STAGE_HURT, 1, 0}, {0x91db4f, KDC_STAGE_HURT, 2, 0},
        {0x8fc324, KDC_STAGE_DAZED, 0, 0}, {0x8fcb24, KDC_STAGE_WAVES, 0, 0}, {0x8fcda4, KDC_STAGE_WAVES, 1, 0},
        {0x94db28, KDC_STAGE_LIES, 0, 0}, {0x91a99b, KDC_STAGE_GETS_UP, 0, 0}, {0x918900, KDC_STAGE_REACHES, 0, 2},
        {0x93c471, KDC_STAGE_TIRED, 0, 0}, {0x93c591, KDC_STAGE_TIRED, 1, 0}, {0x93c6b1, KDC_STAGE_TIRED, 2, 0},
        {0x948fc0, KDC_STAGE_FLATTENED, 0, 0}, {0x9490e0, KDC_STAGE_FLATTENED, 1, 0},
        {0x93a777, KDC_STAGE_TUMBLES, 0, 0}, {0x93a8b7, KDC_STAGE_TUMBLES, 1, 0}, {0x93a9f7, KDC_STAGE_TUMBLES, 2, 0},
        {0x939800, KDC_STAGE_RIDES, 0, 0}, {0x9187e0, KDC_STAGE_STUCK, 0, 6},
        {0x8fdfe4, KDC_STAGE_PARASOL, 0, 2}, {0x8fe104, KDC_STAGE_PARASOL, 1, 2}, {0x938c00, KDC_STAGE_UFO, 0, 0},
        {0x908000, KDC_STAGE_TORNADO, 0, 0}, {0x908180, KDC_STAGE_TORNADO, 1, 0},
        {0x8babab, KDC_STAGE_FIRE, 0, 4}, {0x8bad2b, KDC_STAGE_FIRE, 0, 4}, {0x8baeab, KDC_STAGE_FIRE, 1, 4},
        {0x8bb02b, KDC_STAGE_FIRE, 1, 4}, {0x8bb1ab, KDC_STAGE_FIRE, 2, 4}, {0x8bb32b, KDC_STAGE_FIRE, 2, 4},
        {0x8bb4ab, KDC_STAGE_FIRE, 3, 4}, {0x8bb62b, KDC_STAGE_FIRE, 3, 4}, {0x8bb7ab, KDC_STAGE_FIRE, 4, 4},
        {0x8bb92b, KDC_STAGE_FIRE, 4, 4}, {0x8bbaab, KDC_STAGE_FIRE, 0, 0},
        {0x92a947, KDC_STAGE_BURNS, 0, 0}, {0x92aa87, KDC_STAGE_BURNS, 1, 0},
        {0x92abc7, KDC_STAGE_SHOCKED, 0, 0}, {0x92ad07, KDC_STAGE_SHOCKED, 1, 0},
        {0x8da625, KDC_STAGE_NEEDLES, 0, 0}, {0x8f8eb9, KDC_STAGE_STONE, 0, 0},
        {0x8ca818, KDC_STAGE_WHEEL, 0, 4}, {0x8ca938, KDC_STAGE_WHEEL, 1, 4}, {0x8caa58, KDC_STAGE_WHEEL, 2, 4},
        {0x8c9a98, KDC_STAGE_WHEEL, 0, 8}, {0x8c9bb8, KDC_STAGE_WHEEL, 1, 8}, {0x8c9cd8, KDC_STAGE_WHEEL, 2, 8},
        {0x8ca158, KDC_STAGE_WHEEL, 0, 6}, {0x8ca278, KDC_STAGE_WHEEL, 1, 6}, {0x8ca398, KDC_STAGE_WHEEL, 2, 6},
    };
    for (unsigned i = 0; i < sizeof(kSingle) / sizeof(kSingle[0]); ++i)
        Know(rom, kSingle[i].source, (KdcStagePoseKind)kSingle[i].kind, kSingle[i].n, kSingle[i].way);
    KnowSets(rom);
}

KdcStagePose KdcStagePoseOf(const uint8_t *rom, size_t rom_size, const uint16_t *tiles, unsigned words, bool flipped)
{
    KdcStagePose none = {KDC_STAGE_NONE, 0, 0, 0};
    if (!rom || rom_size != ROM_BYTES || !tiles || words < LOOKS_AT) return none;
    if (known_rom != rom) Learn(rom);
    uint32_t hash = 0x811c9dc5u;
    for (unsigned i = 0; i < LOOKS_AT; ++i) hash = Mixed(hash, tiles[i]);
    for (unsigned i = 0; i < known_count; ++i)
        if (known[i].hash == hash) {
            KdcStagePose pose = known[i].pose;
            if (flipped) pose.yaw = -pose.yaw;
            return pose;
        }
    return none;
}
