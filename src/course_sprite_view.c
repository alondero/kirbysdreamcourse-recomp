#include "course_sprite_view.h"
#include "course_sprites.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Verified USA-ROM table addresses; see docs/orbit-camera.md. */
enum {
    kObjVramBase = 0x6000,
    kBallBank = 0x87,
    kParasolBank = 0x85,
    kBallScriptsP1 = 0xab5e,
    kBallScriptsP2 = 0xc9cb,
    kBallMirrorsP1 = 0xab4e,
    kBallMirrorsP2 = 0xc9bb,
    kParasolMirrors = 0xb539,
    kParasolUpScriptsP1 = 0xb3bc,
    kParasolUpScriptsP2 = 0xb3cc,
    kParasolUpOffsets = 0xb3ff,
    kParasolTiltScriptsP1 = 0xb54d,
    kParasolTiltScriptsP2 = 0xb56d,
    kParasolTiltOffsets = 0xb5d9,
    kParasolSideScriptsP1 = 0xb6a1,
    kParasolSideScriptsP2 = 0xb6b1,
    kParasolSideOffsets = 0xb6dc,
    /* Tables in kBallBank by direction: the upload lists of an image, and the layouts. */
    kFireballUploads1P1 = 0xa55d, kFireballUploads1P2 = 0xc3e3,
    kFireballUploads2P1 = 0xa583, kFireballUploads2P2 = 0xc409,
    kFireballLayoutsP1 = 0xa537, kFireballLayoutsP2 = 0xc3bd,
    kWheelUploads1P1 = 0xa7de, kWheelUploads1P2 = 0xc654,
    kWheelUploads2P1 = 0xa840, kWheelUploads2P2 = 0xc6b6,
    kWheelUploads3P1 = 0xa74d, kWheelUploads3P2 = 0xc5c3,
    kWheelLayouts1P1 = 0xa7c8, kWheelLayouts1P2 = 0xc63e,    /* of the first image */
    kWheelLayoutsP1 = 0xa82a, kWheelLayoutsP2 = 0xc6a0,
    kHiJumpStartUploadsP1 = 0xa8cc, kHiJumpStartUploadsP2 = 0xc742,    /* of pose 18 */
    kHiJumpUploads1P1 = 0xa8f3, kHiJumpUploads1P2 = 0xc769,
    kHiJumpUploads2P1 = 0xa919, kHiJumpUploads2P2 = 0xc78f,
    kHiJumpUploads3P1 = 0xa93f, kHiJumpUploads3P2 = 0xc7b5,
    kHiJumpUploads4P1 = 0xa965, kHiJumpUploads4P2 = 0xc7db,
    kHiJumpUploads5P1 = 0xa98b, kHiJumpUploads5P2 = 0xc801,
    kHiJumpUploads6P1 = 0xa9b1, kHiJumpUploads6P2 = 0xc827,
    kHiJumpLayoutsP1 = 0xa2f9, kHiJumpLayoutsP2 = 0xc19e,
    kUfoLayoutsP1 = 0xaa4e, kUfoLayoutsP2 = 0xc8c4,
    kUfoUploadsP1 = 0xb88a, kUfoUploadsP2 = 0xd6f7,    /* one list, not a table */
    kPhaseStride = 9,  /* one queued script per animation phase */
    kBallPhases = 3,
};

typedef struct Transfer { unsigned source, destination, length; } Transfer;
typedef struct Transfers { Transfer items[4]; unsigned count; } Transfers;

static unsigned Offset(unsigned bank, unsigned address)
{ return ((bank & 0x7f) << 15) | (address & 0x7fff); }

static unsigned Word(const uint8_t *rom, unsigned bank, unsigned address)
{
    unsigned offset = Offset(bank, address);
    return rom[offset] | (unsigned)rom[offset + 1] << 8;
}

/* $80:8696 queues these eight-byte DMA records until FF. This reader
 * deliberately accepts only the mode-0 ROM-to-VRAM copies used below. */
static bool ReadTransfers(const uint8_t *rom, unsigned bank, unsigned address,
                           Transfers *result)
{
    *result = (Transfers){0};
    for (unsigned i = 0; i <= 4; ++i, address += 8) {
        if (address < 0x8000 || address > 0xfff7) return false;
        const uint8_t *p = rom + Offset(bank, address);
        if (p[0] == 0xff) return result->count != 0;
        if (i == 4 || p[0] != 0 || p[5] < 0x80 || p[5] > 0x9f) return false;
        unsigned length = p[1] | (unsigned)p[2] << 8;
        unsigned source = p[3] | (unsigned)p[4] << 8;
        unsigned destination = p[6] | (unsigned)p[7] << 8;
        if (!length || (length & 1) || source < 0x8000 ||
            length > 0x10000 - source || destination >= 0x8000 ||
            length / 2 > 0x8000 - destination) return false;
        result->items[result->count++] = (Transfer){Offset(p[5], source),
                                                   destination, length};
    }
    return false;
}

static bool Matches(const uint8_t *rom, const uint16_t *vram, const Transfers *list)
{
    for (unsigned i = 0; i < list->count; ++i) {
        const Transfer *t = &list->items[i];
        for (unsigned j = 0; j < t->length; j += 2) {
            unsigned expected = rom[t->source + j] | (unsigned)rom[t->source + j + 1] << 8;
            if (vram[t->destination + j / 2] != expected) return false;
        }
    }
    return true;
}

/* OAM attribute bit 14: horizontal flip. */
static unsigned ObjMirror(unsigned attributes) { return (attributes >> 14) & 1; }

/* The animation phase whose graphics are resident in VRAM, or -1. The
 * matching transfer list is returned in resident when requested. */
static int ResidentPhase(const uint8_t *rom, const uint16_t *vram, unsigned bank,
                         unsigned script, unsigned phase_count, Transfers *resident)
{
    for (unsigned phase = 0; phase < phase_count; ++phase) {
        Transfers list;
        if (ReadTransfers(rom, bank, script + phase * kPhaseStride, &list) &&
            Matches(rom, vram, &list)) {
            if (resident) *resident = list;
            return (int)phase;
        }
    }
    return -1;
}

/* A directional stage: count script entries at scripts, entry i showing
 * direction i * step, with per-direction mirror flags at mirrors. */
typedef struct ViewTable {
    unsigned bank, scripts, mirrors, count, step, phases;
} ViewTable;

/* For a stage whose RAM direction can be stale: a direction whose graphics
 * are resident and whose mirror flag matches the OBJ. Directions sharing
 * both are indistinguishable to VRAM; the first of the ranked directions
 * (-1 for none) among them wins, otherwise the lowest. False when none
 * matches. */
static bool RecoverDirection(const uint8_t *rom, const uint16_t *vram, const ViewTable *t,
                             unsigned mirror, const int ranked[2], uint8_t *direction)
{
    int lowest = -1, best_rank = 2;
    for (unsigned i = 0; i < t->count; ++i) {
        int d = (int)(i * t->step);
        if (rom[Offset(t->bank, t->mirrors + (unsigned)d)] != mirror ||
            ResidentPhase(rom, vram, t->bank, Word(rom, t->bank, t->scripts + 2 * i),
                          t->phases, NULL) < 0)
            continue;
        if (lowest < 0) lowest = d;
        for (int rank = 0; rank < best_rank; ++rank)
            if (ranked[rank] == d) { *direction = (uint8_t)d; best_rank = rank; }
    }
    if (lowest < 0) return false;
    if (best_rank == 2) *direction = (uint8_t)lowest;
    return true;
}

static unsigned TileSource(const Transfers *list, unsigned address)
{
    /* Later transfers win, matching DMA. Require the complete tile. */
    for (unsigned i = list->count; i > 0; --i) {
        const Transfer *t = &list->items[i - 1];
        if (address >= t->destination && (address - t->destination) * 2 + 32 <= t->length)
            return t->source + (address - t->destination) * 2;
    }
    return 0;
}

/* Script-driven ability poses of $87:9ADE (player 1) and $87:B990 (player 2):
 * 16 directions, one upload-list table per animation phase, and the drawing
 * layout chosen with it. Layouts come in exact mirror pairs, so a table entry
 * equal to the mirrored layout is the OBJ mirror flag. The layout entries are
 * bytes or little-endian words; the low byte is enough. */
typedef struct AbilityPhase { unsigned uploads[2], layouts[2], stride, mirrored; } AbilityPhase;
static const AbilityPhase kFireball[] = {
    {{kFireballUploads1P1, kFireballUploads1P2}, {kFireballLayoutsP1, kFireballLayoutsP2}, 2, 0x0b},
    {{kFireballUploads2P1, kFireballUploads2P2}, {kFireballLayoutsP1, kFireballLayoutsP2}, 2, 0x0b},
};
/* The first wheel phase shows the turning spokes: it repeats every half turn
 * and has a layout table of its own. */
static const AbilityPhase kWheel[] = {
    {{kWheelUploads1P1, kWheelUploads1P2}, {kWheelLayouts1P1, kWheelLayouts1P2}, 1, 0x07},
    {{kWheelUploads2P1, kWheelUploads2P2}, {kWheelLayoutsP1, kWheelLayoutsP2}, 1, 0x07},
    {{kWheelUploads3P1, kWheelUploads3P2}, {kWheelLayoutsP1, kWheelLayoutsP2}, 1, 0x07},
};
/* Pose 18, then the phases of pose 19. Getting up (poses 06 and 07) shows the
 * same images in another order. */
static const AbilityPhase kHiJump[] = {
    {{kHiJumpStartUploadsP1, kHiJumpStartUploadsP2}, {kHiJumpLayoutsP1, kHiJumpLayoutsP2}, 1, 0x07},
    {{kHiJumpUploads1P1, kHiJumpUploads1P2}, {kHiJumpLayoutsP1, kHiJumpLayoutsP2}, 1, 0x07},
    {{kHiJumpUploads2P1, kHiJumpUploads2P2}, {kHiJumpLayoutsP1, kHiJumpLayoutsP2}, 1, 0x07},
    {{kHiJumpUploads3P1, kHiJumpUploads3P2}, {kHiJumpLayoutsP1, kHiJumpLayoutsP2}, 1, 0x07},
    {{kHiJumpUploads4P1, kHiJumpUploads4P2}, {kHiJumpLayoutsP1, kHiJumpLayoutsP2}, 1, 0x07},
    {{kHiJumpUploads5P1, kHiJumpUploads5P2}, {kHiJumpLayoutsP1, kHiJumpLayoutsP2}, 1, 0x07},
    {{kHiJumpUploads6P1, kHiJumpUploads6P2}, {kHiJumpLayoutsP1, kHiJumpLayoutsP2}, 1, 0x07},
};

static unsigned AbilityMirror(const uint8_t *rom, const AbilityPhase *phase,
                              unsigned player, unsigned direction)
{
    return rom[Offset(kBallBank, phase->layouts[player] + direction * phase->stride)] == phase->mirrored;
}

/* Upload and layout follow the heading separately and can be a frame apart,
 * so neither RAM direction is authoritative. Find the direction the resident
 * image and the OBJ mirror show together; the nearest to the capture wins. */
static bool ApplyAbilityView(const uint8_t *rom, const uint16_t *vram, const KdcSpriteView *view,
                             int turn, unsigned size, KdcOrbitSprite *sprite)
{
    const AbilityPhase *phases;
    unsigned count;
    switch (view->family) {
    case KDC_SPRITE_VIEW_FIREBALL: phases = kFireball; count = sizeof(kFireball) / sizeof(*kFireball); break;
    case KDC_SPRITE_VIEW_WHEEL: phases = kWheel; count = sizeof(kWheel) / sizeof(*kWheel); break;
    case KDC_SPRITE_VIEW_HIJUMP: phases = kHiJump; count = sizeof(kHiJump) / sizeof(*kHiJump); break;
    default: return false;
    }
    const unsigned player = view->player / 2, mirror = ObjMirror(sprite->attributes);
    const unsigned tile = sprite->attributes & 0x1ff;
    for (; count > 0; --count, ++phases) {
        int shown = -1, best = 16;
        Transfers source, target;
        for (unsigned d = 0; d < 16; ++d) {
            int apart = abs((int)((d - view->direction + 8) & 15) - 8);
            if (apart >= best || AbilityMirror(rom, phases, player, d) != mirror) continue;
            Transfers list;
            if (!ReadTransfers(rom, kBallBank, Word(rom, kBallBank, phases->uploads[player] + 2 * d), &list) ||
                !Matches(rom, vram, &list)) continue;
            shown = (int)d; best = apart; source = list;
        }
        if (shown < 0) continue;
        const unsigned direction = (unsigned)(shown - turn) & 15;
        if (!ReadTransfers(rom, kBallBank,
                Word(rom, kBallBank, phases->uploads[player] + 2 * direction), &target)) return false;
        KdcOrbitSprite result = *sprite;
        memset(result.view_tiles, 0, sizeof(result.view_tiles));
        for (unsigned y = 0; y < size / 8; ++y) {
            for (unsigned x = 0; x < size / 8; ++x) {
                const unsigned address = kObjVramBase + (tile + y * 16 + x) * 16;
                const unsigned offset = TileSource(&target, address);
                if (!offset || !TileSource(&source, address)) return false;
                result.view_tiles[y * (size / 8) + x] = offset;
            }
        }
        if (AbilityMirror(rom, phases, player, direction) != mirror) {
            result.offset_x = 2 * result.motion_x - result.offset_x - size;
            result.attributes ^= 0x4000;
        }
        *sprite = result;
        return true;
    }
    return false;
}

/* Poses 25 of both players: one piece whose layout ($87:AA4E/$C8C4) shows the
 * rider in eight directions with four images, all of them resident. The
 * script indexes that eight-entry table with $D75A, where $82:CCF6 stored half
 * the 16-direction heading, so view->facing is already in table units. A
 * larger value cannot belong to this pose: keep the original artwork. */
static bool ApplyUfoView(const uint8_t *rom, const uint16_t *vram, const KdcSpriteView *view,
                         double yaw, unsigned size, KdcOrbitSprite *sprite)
{
    /* Layouts 23 to 28 of $89:9295/$89:92F3. */
    static const struct { uint8_t tile, mirror; } layouts[] =
        {{0xc5, 0}, {0xc7, 0}, {0xc9, 0}, {0xcb, 0}, {0xc9, 1}, {0xc7, 1}};
    const unsigned table = view->player ? kUfoLayoutsP2 : kUfoLayoutsP1;
    const unsigned page = view->player ? 0x120 : 0x100;
    const int turn = (int)lround(yaw * (4 / 3.14159265358979323846));
    Transfers list;
    if (!(turn & 7) || size != 16 || view->facing >= 8 ||
        !ReadTransfers(rom, kBallBank, view->player ? kUfoUploadsP2 : kUfoUploadsP1, &list) ||
        !Matches(rom, vram, &list)) return false;
    int shown = -1, best = 8;
    unsigned selected[8];
    for (unsigned d = 0; d < 8; ++d) {
        selected[d] = Word(rom, kBallBank, table + 2 * d) - 0x23;
        if (selected[d] >= sizeof(layouts) / sizeof(*layouts)) return false;
        const int apart = abs((int)((d - view->facing + 4) & 7) - 4);
        if (apart < best && layouts[selected[d]].mirror == ObjMirror(sprite->attributes) &&
            page + layouts[selected[d]].tile == (sprite->attributes & 0x1ffu)) {
            shown = (int)d; best = apart;
        }
    }
    if (shown < 0) return false;
    const unsigned target = selected[(shown - turn) & 7];
    if (target == selected[shown]) return true;
    if (layouts[target].mirror != ObjMirror(sprite->attributes))
        sprite->offset_x = 2 * sprite->motion_x - sprite->offset_x - size;
    sprite->attributes = (uint16_t)((sprite->attributes & ~0x41ffu) | (page + layouts[target].tile) |
                                    layouts[target].mirror * 0x4000u);
    memset(sprite->view_tiles, 0, sizeof(sprite->view_tiles));
    return true;
}

bool KdcApplySpriteView(const uint8_t *rom, size_t rom_size,
                        const uint16_t *vram, KdcSpriteView view, double yaw,
                        unsigned size, KdcOrbitSprite *sprite)
{
    if (!rom || rom_size != 0x100000 || !vram || !sprite ||
        !isfinite(yaw) || (size != 8 && size != 16) ||
        view.direction >= 16 || view.facing >= 16 || (view.player != 0 && view.player != 2))
        return false;
    const double pi = 3.14159265358979323846;
    yaw = remainder(yaw, 2 * pi);
    int turn = (int)lround(yaw * (8 / pi));
    if (!(turn & 15)) return false;
    /* Every family is named here, so that a new one keeps the original
     * artwork until it has a case, instead of matching as a plain ball. */
    switch (view.family) {
    case KDC_SPRITE_VIEW_BALL:
    case KDC_SPRITE_VIEW_PARASOL_UP:
    case KDC_SPRITE_VIEW_PARASOL_TILT:
    case KDC_SPRITE_VIEW_PARASOL_SIDE:
        break;
    case KDC_SPRITE_VIEW_FIREBALL:
    case KDC_SPRITE_VIEW_WHEEL:
    case KDC_SPRITE_VIEW_HIJUMP:
        if (ApplyAbilityView(rom, vram, &view, turn, size, sprite)) return true;
        /* The pose has changed but its first upload is still queued. */
        view.family = KDC_SPRITE_VIEW_BALL;
        break;
    case KDC_SPRITE_VIEW_UFO:
        return ApplyUfoView(rom, vram, &view, yaw, size, sprite);
    default:
        return false;
    }
    if (view.family == KDC_SPRITE_VIEW_PARASOL_SIDE) {
        /* $85:B62B uploads this stage once. Later motion can change D75E;
         * recover the frozen view from the latched tiles and uniform OBJ
         * mirror in body layouts 9603/9624 and attachment A144/A165. */
        const ViewTable side = {kParasolBank,
            view.player ? kParasolSideScriptsP2 : kParasolSideScriptsP1, kParasolMirrors, 8, 2, 1};
        const int none[2] = {-1, -1};
        if (!RecoverDirection(rom, vram, &side, ObjMirror(sprite->attributes), none, &view.direction))
            return false;
    }
    if (view.family == KDC_SPRITE_VIEW_BALL) {
        /* $87:AB24 uploads the $D75E image and stores the $D75A mirror flag.
         * While aiming, the shot code copies $D9DE into both ($82:C98C) and
         * later clears them ($82:CAAD, $82:CB3E), so the capture can be a
         * stale 0/0. Five images are shared by direction pairs and the mirror
         * flag separates the eight views, so VRAM cannot reject a stale 0
         * when the aim is its partner 1. Choose among the views VRAM and the
         * OBJ show: the aim first, then the capture, otherwise the lowest. */
        const ViewTable ball = {kBallBank, view.player ? kBallScriptsP2 : kBallScriptsP1,
            view.player ? kBallMirrorsP2 : kBallMirrorsP1, 16, 1, kBallPhases};
        unsigned mirror = ObjMirror(sprite->attributes);
        bool captured = rom[Offset(ball.bank, ball.mirrors + view.facing)] == mirror &&
            ResidentPhase(rom, vram, ball.bank, Word(rom, ball.bank, ball.scripts + view.direction * 2),
                          ball.phases, NULL) >= 0;
        if (!captured || (view.aimed && view.aim != view.direction)) {
            const int ranked[2] = {view.aimed ? view.aim : -1, view.direction};
            uint8_t shown;
            if (!RecoverDirection(rom, vram, &ball, mirror, ranked, &shown)) return false;
            /* A kept capture retains its own facing. */
            if (!captured || shown != view.direction) view.facing = shown;
            view.direction = shown;
        }
    }
    unsigned direction = (view.direction - turn) & 15;
    unsigned facing = (view.facing - turn) & 15;
    unsigned bank, table, mirror_table, offset_table = 0, phase_count = 1;
    unsigned source_index = view.direction, target_index = direction;
    unsigned source_facing = view.facing, target_facing = facing;
    switch (view.family) {
    case KDC_SPRITE_VIEW_BALL:
        bank = kBallBank; table = view.player ? kBallScriptsP2 : kBallScriptsP1;
        mirror_table = view.player ? kBallMirrorsP2 : kBallMirrorsP1;
        phase_count = kBallPhases;
        break;
    case KDC_SPRITE_VIEW_PARASOL_UP:
        bank = kParasolBank; table = view.player ? kParasolUpScriptsP2 : kParasolUpScriptsP1;
        mirror_table = kParasolMirrors; offset_table = kParasolUpOffsets;
        source_index >>= 1; target_index >>= 1;
        source_facing >>= 1; target_facing >>= 1;
        break;
    case KDC_SPRITE_VIEW_PARASOL_TILT:
        bank = kParasolBank; table = view.player ? kParasolTiltScriptsP2 : kParasolTiltScriptsP1;
        mirror_table = kParasolMirrors; offset_table = kParasolTiltOffsets;
        break;
    case KDC_SPRITE_VIEW_PARASOL_SIDE:
        bank = kParasolBank; table = view.player ? kParasolSideScriptsP2 : kParasolSideScriptsP1;
        mirror_table = kParasolMirrors; offset_table = kParasolSideOffsets;
        source_index >>= 1; target_index >>= 1;
        source_facing >>= 1; target_facing >>= 1;
        break;
    default: return false;
    }
    unsigned source_script = Word(rom, bank, table + source_index * 2);
    unsigned target_script = Word(rom, bank, table + target_index * 2);
    Transfers source, target;
    int phase = ResidentPhase(rom, vram, bank, source_script, phase_count, &source);
    if (phase < 0 || !ReadTransfers(rom, bank, target_script + phase * kPhaseStride, &target))
        return false;

    KdcOrbitSprite result = *sprite;
    memset(result.view_tiles, 0, sizeof(result.view_tiles));
    unsigned tile = sprite->attributes & 0x1ff;
    /* These verified producers use the OBJ page at VRAM $6000. Checking
     * membership in both DMA lists rejects unrelated sprites/changed art. */
    for (unsigned y = 0; y < size / 8; ++y) {
        for (unsigned x = 0; x < size / 8; ++x) {
            unsigned piece_tile = tile + y * 16 + x;
            unsigned address = kObjVramBase + piece_tile * 16;
            unsigned offset = TileSource(&target, address);
            unsigned player_tile = piece_tile - (view.player ? 0x20 : 0);
            bool static_canopy = view.attachment &&
                (view.family == KDC_SPRITE_VIEW_PARASOL_UP || view.family == KDC_SPRITE_VIEW_PARASOL_SIDE) &&
                ((player_tile >= 0x1c9 && player_tile <= 0x1ce) ||
                 (player_tile >= 0x1d9 && player_tile <= 0x1de));
            /* UP/SIDE scripts only upload Kirby; their A144/A165 canopy
             * uses resident tiles. It still changes mirror and placement. */
            if (!offset || !TileSource(&source, address)) {
                if (!static_canopy) return false;
                offset = 0;
            }
            result.view_tiles[y * (size / 8) + x] = offset;
        }
    }
    unsigned old_mirror = view.family == KDC_SPRITE_VIEW_BALL ? view.facing : view.direction;
    unsigned new_mirror = view.family == KDC_SPRITE_VIEW_BALL ? facing : direction;
    if (view.family == KDC_SPRITE_VIEW_PARASOL_UP || view.family == KDC_SPRITE_VIEW_PARASOL_SIDE) {
        old_mirror &= 14; new_mirror &= 14;
    }
    if (rom[Offset(bank, mirror_table + old_mirror)] != rom[Offset(bank, mirror_table + new_mirror)]) {
        result.offset_x = 2 * result.motion_x - result.offset_x - size;
        result.attributes ^= 0x4000;
    }
    if (view.attachment && offset_table) {
        int dx = (int16_t)Word(rom, bank, offset_table + 4 * target_facing) -
                 (int16_t)Word(rom, bank, offset_table + 4 * source_facing);
        int dy = (int16_t)Word(rom, bank, offset_table + 4 * target_facing + 2) -
                 (int16_t)Word(rom, bank, offset_table + 4 * source_facing + 2);
        result.offset_x += dx; result.offset_y += dy;
        result.motion_x += dx; result.motion_y += dy;
        /* $85:B58D moves a tilted canopy across Kirby as its facing
         * crosses directions 3 and 10. The other two stages stay in front. */
        result.view_order = view.family == KDC_SPRITE_VIEW_PARASOL_TILT &&
            !(target_facing >= 3 && target_facing < 10) ? -1 : 1;
    }
    *sprite = result;
    return true;
}
