#include "course_sprites.h"
#include "ball_place.h"
#include "course_view.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include "snes/cart.h"
#include "snes/interp_bridge.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A routine's address in its own bank. */
#define NEAR(Routine) ((uint16_t)AT(Routine))

/* Guest memory that the shared map does not name. */
enum {
    /* Direct page: of the sprite queue, of the projection, and the running index of the
     * loops that submit the markers and the path. */
    SPRITE_BASE_X = 0x36, SPRITE_BASE_Y = 0x38, LAYOUT_BANK = 0x9e,
    DP_LAYOUT = 0xc0, DP_SCREEN_X = 0xc2, DP_ACTOR_LAYOUT = 0xe6,
    PLACE_X_FRACTION = 0x40, PLACE_X_CELL = 0x42, PLACE_Y_FRACTION = 0x44,
    PLACE_Y_CELL = 0x46, PLACE_Z_FRACTION = 0x48, PLACE_Z_LEVEL = 0x4a,
    DP_MARKER = 0, DP_POINT = 2,
    FOE_HOME_X = 0x5a1c, FOE_HOME_Y = 0x5a9c,   /* of a foe's task, by task */
    POINT_X = 0xbb46, POINT_Y = 0xc346, POINT_Z = 0xcb46,
    PARASOL_STAND_X = 0x85b6dc, PARASOL_STAND_Y = 0x85b6de,     /* ROM, by direction */
};

/* Calls inside a routine that submit a sprite, without the FastROM bit. */
enum {
    BALL_OVERLAY_CALL = 0x01a0b6,                               /* KdcHleBallOverlaySubmit */
    PANEL_CALL_SLIDE_1 = 0x04902a, PANEL_CALL_SLIDE_2 = 0x049049,       /* ShotPanel */
    PANEL_CALL_SLIDE_3 = 0x049068,
    PANEL_CALL_POWER = 0x0490b6, PANEL_CALL_POINT = 0x0490e8,            /* ShotPanelDraw */
    PANEL_CALL_AHEAD = 0x0490ff, PANEL_CALL_BALL = 0x04910b, PANEL_CALL_METER_FRAME = 0x049129,
    PANEL_CALL_ENERGY = 0x049192,                               /* ShotPanelEnergyDraw */
    LAST_BREATH_END = 0xe1ef,        /* in bank $85: LastBreathKirby counts LIFE_SCENE_DONE */
};

/* Types of tasks, kinds of objects and layout tables. */
enum {
    TASK_SHOT_PANEL = 0x10, TASK_SHOT_NUMBER = 0x12, TASK_POWER_GLOW = 0x18, TASK_FOE = 0x49, TASK_CUP_RIM = 0x4a, TASK_GORDO = 0x4c,
    TASK_GORDO_BOBS = 0x4d, TASK_KRACKO = 0x51, TASK_LIGHTNING = 0x54, TASK_SPARK_UP = 0x55,
    TASK_SPARK_DOWN_RIGHT = 0x5b, TASK_REWARD_MARK = 0x5d, TASK_GOAL_STAR = 0x61,
    TASK_GOAL_STAR_TWIN = 0x62, TASK_TEE_MARKER = 0x6c, TASK_SCORE_NUMBER = 0x8c,
    TASK_SCORE_FLASH = 0x8d, TASK_STAR_SPARK = 0x84, TASK_CARD_STAR = 0x88, TASK_CARD_STAR_FIGURE = 0x89,
    SCENE_SCORE_CARD = 1,            /* of CUP_SCENE_KIND */
    TASK_LAST_BREATH = 0xbe,
    TASK_RETURN_CARRIER = 0xaa, TASK_RETURN_DIZZY = 0xad,       /* and those between: the way back after a fall */
    TASK_RIDE_AWAY = 0x80, TASK_RIDE_FLAME = 0x86, TASK_RIDE_GLITTER = 0xbf,
    TASK_READY_FIGURE = 0x68, TASK_READY_SIGN = 0x6b,
    TASK_BALL_STANCE = 0x1a,         /* draws the ball while the player aims */
    KIND_CUP = 8, KIND_GORDO = 0x80, KIND_GORDO_BOBS_LATE = 0x94, KIND_KRACKO = 0xac,
    LAYOUTS_GOAL_STAR = 0xc885, LAYOUTS_GOAL_STAR_TWIN = 0xc895, LAYOUTS_KRACKO = 0xccd3,
    LAYOUTS_CUP = 0xcbcb, LAYOUTS_CUP_SLOPE_1 = 0xcbd5, LAYOUTS_CUP_SLOPE_2 = 0xcbdf,
};

/* Abilities and poses of the ball, as in decomp_shot_state.h. */
enum {
    PARASOL = 2, FIREBALL = 3, WHEEL = 6, HI_JUMP = 8,
    POSE_ROLLS_UP = 0x06, POSE_UNROLLS = 0x07, POSE_ACTIVATING = 0x08, POSE_FIREBALL = 0x15,
    POSE_HI_JUMP = 0x18, POSE_HI_JUMP_FALLS = 0x19, POSE_WHEEL = 0x1a, POSE_WHEEL_AIR = 0x1b,
    POSE_UFO = 0x25,
};

/* Host bounds, independent of the 128 native OAM slots. Exceeding either
 * bound invalidates the whole list and reports it instead of truncating it. */
enum { kMaxPieces = 4096, kMaxRequests = 1024, kMaxLayoutSteps = 1024 };
typedef struct OrbitAnchor {
    double x, y, z;
    int16_t origin_x, origin_y;
    uint32_t source_pc;
    bool world, unresolved, ground;
    bool hud;                       /* shot panel, number of the shot, portraits */
    bool ride;                      /* a star of the score card, its rider and its sparks */
    uint64_t motion_id;
} OrbitAnchor;
typedef struct Piece {
    int16_t world_x, world_y;
    uint16_t attributes;
    uint8_t large, bucket;
    bool recovered;
    OrbitAnchor anchor;
    uint32_t piece_id;
    int16_t motion_x, motion_y;
    KdcSpriteView view;
    uint16_t actor;                 /* of the list below */
    /* Where the game puts it on screen: under the camera of its own submission, which can
     * move before the queue is done. */
    int16_t screen_x, screen_y;
} Piece;
typedef struct DrawList {
    Piece pieces[kMaxPieces];
    unsigned count;
    int16_t camera_x, camera_y; /* world origin of the pieces' screen positions */
    bool invalid;
    KdcSpriteActor actors[kMaxRequests];
    unsigned actor_count;
} DrawList;

extern Snes *g_snes;
static DrawList building, displayed;
static bool begun;                  /* the queue was reset, and nothing has been made of the new one */
typedef struct Request {
    int16_t world_x, world_y;
    int16_t camera_x, camera_y;
    uint16_t layout;
    uint8_t bank, bucket;
    bool direct, recovered;
    OrbitAnchor anchor;
    KdcSpriteView view;
    KdcSpriteActor actor;
} Request;
static Request requests[kMaxRequests];
static unsigned request_count;
static PpuExtraObject objects[kMaxPieces];
static uint16_t pixels[kMaxPieces][64];
static unsigned left_pixels, right_pixels;
static unsigned recovered_left, recovered_right;
static FILE *diagnostic;
static FILE *orbit_diagnostic;
static bool reported_invalid, hide_hud, hide_ride, hide_all;
static OrbitAnchor projections[1024], task_anchors[64], pending_anchor;
static unsigned projection_count, projection_next;
static uint16_t anchor_map;
static bool pending_anchor_valid;
static int16_t pending_x, pending_y;
static uint32_t source_pc;
static uint32_t task_generation[64];
static const uint16_t kActorWords[4] = {TASK_WORD_A, TASK_WORD_B, TASK_DRIFT_X, TASK_DRIFT_Y};

static bool (*hides_task)(unsigned type);

static bool Hidden(const Piece *piece)
{
    if (hides_task && piece->actor < displayed.actor_count && hides_task(displayed.actors[piece->actor].type)) return true;
    if (hide_all) return piece->actor >= displayed.actor_count || displayed.actors[piece->actor].type != KDC_ACTOR_STAGE_TREES;
    return (hide_hud && piece->anchor.hud) || (hide_ride && piece->anchor.ride);
}

static uint64_t TaskMotion(unsigned slot)
{
    if (slot >= 128 || (slot & 1)) return 0;
    return ((uint64_t)task_generation[slot / 2] << 32) | (0x10000u + slot);
}
static void SetPendingAnchor(OrbitAnchor anchor, int x, int y);
static OrbitAnchor ResolveAnchor(const CpuState *cpu, int x, int y);
static OrbitAnchor EnemyBaseAnchor(const CpuState *cpu, unsigned slot);

/* Side-effect-free reads for this verified LoROM. Low WRAM mirrors in
 * bank $89 hold the game's generated layouts; never read those from ROM. */
static bool ReadByte(const CpuState *cpu, unsigned bank, uint16_t address,
                     uint8_t *value)
{
    if (bank == 0x7e || bank == 0x7f) {
        *value = cpu->ram[((bank - 0x7e) << 16) | address];
    } else if ((bank & 0x7f) < 0x40 && address < 0x2000) {
        *value = cpu->ram[address];
    } else if (address >= 0x8000 && g_snes && g_snes->cart &&
               g_snes->cart->romImageSize == 0x100000) {
        unsigned offset = ((bank & 0x7f) << 15) | (address & 0x7fff);
        if (offset >= g_snes->cart->romImageSize) return false;
        *value = g_snes->cart->rom[offset];
    } else {
        return false;
    }
    return true;
}

static bool ReadWord(const CpuState *cpu, unsigned bank, uint16_t address,
                     uint16_t *value)
{
    uint8_t lo, hi;
    if (!ReadByte(cpu, bank, address, &lo) ||
        !ReadByte(cpu, bank, (uint16_t)(address + 1), &hi)) return false;
    *value = (uint16_t)(lo | (unsigned)hi << 8);
    return true;
}

static uint16_t DirectWord(const CpuState *cpu, unsigned offset)
{
    return KdcReadWord(cpu->ram, (uint16_t)(cpu->D + offset));
}

static uint16_t AbsoluteWord(const CpuState *cpu, uint16_t address)
{
    uint16_t value = 0;
    /* Absolute operands use DB; DP operands always use bank zero. Reject
     * unsupported mappings rather than guessing WRAM or touching MMIO. */
    if (!ReadWord(cpu, cpu->DB, address, &value)) building.invalid = true;
    return value;
}

static double Fixed(const uint8_t *ram, unsigned low, unsigned high)
{
    return (int16_t)KdcReadWord(ram, high) + KdcReadWord(ram, low) / 65536.0;
}

static double Elevation(double physical)
{
    /* One terrain elevation step is $5A82 / 65536 physical units. */
    return physical * (65536.0 / 23170.0);
}

static void CheckAnchorMap(const uint8_t *ram)
{
    uint16_t map = KdcReadWord(ram, MAP_ID);
    if (map == anchor_map) return;
    anchor_map = map;
    projection_count = projection_next = 0;
    memset(task_anchors, 0, sizeof(task_anchors));
    pending_anchor_valid = false;
}

void KdcObserveProjection(const CpuState *cpu, uint32_t pc)
{
    unsigned site = pc & 0x7fffff;
    if (cpu->m_flag || cpu->x_flag || cpu->emulation) return;
    CheckAnchorMap(cpu->ram);
    if (site == KDC_SITE(KdcHleEnemyShadowSubmit)) {
        unsigned slot = DirectWord(cpu, DP_TASK);
        if (slot >= 128 || (slot & 1)) return;
        OrbitAnchor anchor = EnemyBaseAnchor(cpu, slot);
        if (!anchor.world)
            anchor = ResolveAnchor(cpu, (int16_t)AbsoluteWord(cpu, TASK_SCREEN_X + slot),
                                   (int16_t)AbsoluteWord(cpu, TASK_SCREEN_Y + slot));
        if (!anchor.world && task_anchors[slot / 2].world) anchor = task_anchors[slot / 2];
        anchor.source_pc = pc;
        if (anchor.world) {
            anchor.origin_x = cpu->X; anchor.origin_y = cpu->Y;
            anchor.z = ((int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_Y) -
                        16 * (anchor.y - anchor.x) - (int16_t)cpu->Y) / 16.0;
            anchor.ground = true; anchor.source_pc = pc;
        }
        SetPendingAnchor(anchor, cpu->X, cpu->Y);
        return;
    }
    if (site == KDC_SITE(KdcHleTrailTerrain) || site == KDC_SITE(KdcHleTrailOccluder) ||
        site == KDC_SITE(KdcHleTrailExtra) ||
        site == KDC_SITE(KdcHleMarkerTerrain) || site == KDC_SITE(KdcHleMarkerOccluder)) {
        bool landing = site == KDC_SITE(KdcHleMarkerTerrain) ||
                       site == KDC_SITE(KdcHleMarkerOccluder);
        unsigned i = 2u * DirectWord(cpu, landing ? DP_MARKER : DP_POINT);
        if (i >= (landing ? 6u : 1024u)) return;
        int x = (int16_t)(DirectWord(cpu, DP_SCREEN_X) + AbsoluteWord(cpu, SCREEN_LEFT));
        int y = (int16_t)(cpu->Y + AbsoluteWord(cpu, SCREEN_TOP));
        OrbitAnchor anchor = {
            Fixed(cpu->ram, (landing ? MARKER_X_FRACTION : POINT_X_FRACTION) + i,
                           (landing ? MARKER_X : POINT_X) + i),
            Fixed(cpu->ram, (landing ? MARKER_Y_FRACTION : POINT_Y_FRACTION) + i,
                           (landing ? MARKER_Y : POINT_Y) + i),
            0, x, y, pc, true, false, false, 0
        };
        if (landing) {
            /* The marker renderer retains U/V and its projected origin;
             * some creation paths do not retain Z. With U/V known, height
             * is determined up to the original one-pixel raster rounding. */
            int projected_y = (int16_t)(AbsoluteWord(cpu, COURSE_PIXEL_HEIGHT) -
                                        AbsoluteWord(cpu, MARKER_SCREEN_Y + i));
            anchor.z = ((int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_Y) -
                        16 * (anchor.y - anchor.x) - projected_y) / 16.0;
        } else {
            bool ground = site == KDC_SITE(KdcHleTrailExtra);
            anchor.ground = ground;
            anchor.z = Elevation(Fixed(cpu->ram,
                (ground ? POINT_FLOOR_FRACTION : POINT_Z_FRACTION) + i,
                (ground ? POINT_FLOOR : POINT_Z) + i));
        }
        anchor.motion_id = 0x20000u + (landing ? 0x1000u : 0) + i;
        SetPendingAnchor(anchor, x, y);
        return;
    }
    if (site != KDC_SITE(KdcHleProjectPositionReturn)) return;
    unsigned d = cpu->D;
    if (d > 0xffb4) return;
    OrbitAnchor anchor = {
        Fixed(cpu->ram, d + PLACE_X_FRACTION, d + PLACE_X_CELL),
        Fixed(cpu->ram, d + PLACE_Y_FRACTION, d + PLACE_Y_CELL),
        Elevation(Fixed(cpu->ram, d + PLACE_Z_FRACTION, d + PLACE_Z_LEVEL)),
        (int16_t)AbsoluteWord(cpu, WORLD_X),
        (int16_t)(AbsoluteWord(cpu, COURSE_PIXEL_HEIGHT) - AbsoluteWord(cpu, WORLD_Y)),
        pc, true, false, false, 0
    };
    projections[projection_next] = anchor;
    projection_next = (projection_next + 1) % 1024;
    if (projection_count < 1024) ++projection_count;
}

static OrbitAnchor ResolveAnchor(const CpuState *cpu, int x, int y)
{
    const uint8_t *ram = cpu->ram;
    CheckAnchorMap(ram);
    OrbitAnchor result = {.origin_x = x, .origin_y = y, .source_pc = source_pc,
                          .unresolved = true};
    if (cpu->DB == 0x7f) return result;
    /* Ball and its shadow are resolved by their separate live projected
     * origins. Prefer actual ball height when the two happen to coincide. */
    for (unsigned player = 0; player < 4; player += 2) {
        if ((int16_t)KdcReadWord(ram, ACTOR_SCRIPT + player) < 0) continue;
        int bx = (int16_t)KdcReadWord(ram, BALL_SPRITE_X + player);
        int by = (int16_t)KdcReadWord(ram, BALL_SPRITE_Y + player);
        if (x == bx && y == by) {
            double at[3];
            KdcBallPlace(ram, player, at);
            result.x = at[0]; result.y = at[1]; result.z = at[2];
            result.world = true; result.unresolved = false;
            result.motion_id = 0x100u + player;
            return result;
        }
    }
    /* Initial map objects can keep drawing without rerunning projection.
     * Only use this source while its current task origin still agrees. */
    for (unsigned i = 0; i < 64; i += 2) {
        if (KdcReadWord(ram, OBJECT_KIND + i) == 0xffff) break;
        unsigned slot = KdcReadWord(ram, OBJECT_TASK + i);
        if (slot >= 128 || (slot & 1) ||
            (int16_t)KdcReadWord(ram, TASK_TYPE + slot) < 0 ||
            x != (int16_t)KdcReadWord(ram, OBJECT_SCREEN_X + i) ||
            y != (int16_t)KdcReadWord(ram, OBJECT_SCREEN_Y + i)) continue;
        double u = KdcReadWord(ram, OBJECT_X + i), v = KdcReadWord(ram, OBJECT_Y + i);
        double z = Fixed(ram, OBJECT_Z_FRACTION + i, OBJECT_Z_LEVEL + i);
        double projected_x = 32 * (u + v) + (int16_t)KdcReadWord(ram, COURSE_ORIGIN_X);
        double projected_y = (int16_t)KdcReadWord(ram, COURSE_ORIGIN_Y) - 16 * (v - u) -
                             z * (11586.0 / 256);
        if (projected_x - x < -1 || projected_x - x > 1 ||
            projected_y - y < -1 || projected_y - y > 1) continue;
        /* Map entities are stored at the cell corner; their layouts and
         * ground-shadow helper place the visual center 32 pixels to the
         * right ($85:9772). Rotate that half-cell ground displacement. */
        result.x = u + 0.5; result.y = v + 0.5; result.z = Elevation(z);
        result.origin_x = (int16_t)(x + 32);
        result.world = true; result.unresolved = false;
        result.motion_id = TaskMotion(slot);
        return result;
    }
    for (unsigned n = 0; n < projection_count; ++n) {
        unsigned i = (projection_next + 1023 - n) % 1024;
        if (projections[i].origin_x == x && projections[i].origin_y == y) {
            result = projections[i]; result.source_pc = source_pc;
            return result;
        }
    }
    return result;
}

static void SetPendingAnchor(OrbitAnchor anchor, int x, int y)
{
    pending_anchor = anchor;
    pending_x = x; pending_y = y;
    pending_anchor_valid = true;
}

static OrbitAnchor EnemyBaseAnchor(const CpuState *cpu, unsigned slot)
{
    OrbitAnchor anchor = {.source_pc = source_pc, .unresolved = true};
    if (slot >= 128 || (slot & 1) || AbsoluteWord(cpu, TASK_TYPE + slot) != TASK_FOE) return anchor;
    /* The $85:91xx enemy animator retains its ground origin in FOE_HOME_X and
     * FOE_HOME_Y while bobbing/raising the TASK_SCREEN_X, TASK_SCREEN_Y draw origin.
     * Match that saved base to this task's registry entry; a projected XY cache alone cannot
     * identify an airborne enemy's ground position. */
    int x = (int16_t)AbsoluteWord(cpu, FOE_HOME_X + slot);
    int y = (int16_t)AbsoluteWord(cpu, FOE_HOME_Y + slot);
    for (unsigned i = 0; i < 64; i += 2) {
        if (AbsoluteWord(cpu, OBJECT_KIND + i) == 0xffff) break;
        if (AbsoluteWord(cpu, OBJECT_TASK + i) != slot ||
            x != (int16_t)AbsoluteWord(cpu, OBJECT_SCREEN_X + i) ||
            y != (int16_t)AbsoluteWord(cpu, OBJECT_SCREEN_Y + i)) continue;
        double u = AbsoluteWord(cpu, OBJECT_X + i), v = AbsoluteWord(cpu, OBJECT_Y + i);
        double physical_z = Fixed(cpu->ram, OBJECT_Z_FRACTION + i, OBJECT_Z_LEVEL + i);
        double px = 32 * (u + v) + (int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_X);
        double py = (int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_Y) - 16 * (v - u) -
                    physical_z * (11586.0 / 256);
        if (px - x < -1 || px - x > 1 || py - y < -1 || py - y > 1) continue;
        anchor.x = u + 0.5; anchor.y = v + 0.5; anchor.z = Elevation(physical_z);
        anchor.origin_x = (int16_t)(x + 32); anchor.origin_y = y;
        anchor.world = true; anchor.unresolved = false;
        anchor.motion_id = TaskMotion(slot);
        break;
    }
    return anchor;
}

static OrbitAnchor SpecialEnemyAnchor(const CpuState *cpu, unsigned slot, int x, int y, bool ground)
{
    OrbitAnchor anchor = {.source_pc = source_pc, .unresolved = true};
    if (slot >= 128 || (slot & 1) || (AbsoluteWord(cpu, LAYOUT_BANK) & 0xff) != 0x89 ||
        (AbsoluteWord(cpu, TASK_DRAW_BANK + slot) & 0x7f) != 4) return anchor;
    unsigned type = AbsoluteWord(cpu, TASK_TYPE + slot);
    unsigned draw = AbsoluteWord(cpu, TASK_DRAW_PC + slot);
    bool cloud = type >= TASK_KRACKO && type <= TASK_KRACKO + 2 && draw == NEAR(KrackoDraw) &&
                 AbsoluteWord(cpu, TASK_LAYOUTS + slot) == LAYOUTS_KRACKO;
    bool moving_gordo = type == TASK_GORDO && draw == NEAR(DrawGordo);
    bool stationary_gordo = type == TASK_GORDO_BOBS && draw == NEAR(GordoDraw);
    bool gordo = moving_gordo || stationary_gordo;
    if (!cloud && !gordo) return anchor;
    /* The cloud and Gordo drawers bypass E55E and submit their shadows
     * separately through E60B. Verify the owning registry task and the
     * live draw origin because other tasks reuse these fields. */
    unsigned ox = gordo && ground ? TASK_WORD_E : TASK_SCREEN_X;
    unsigned oy = gordo && ground ? TASK_WORD_F : TASK_SCREEN_Y;
    if (x != (int16_t)AbsoluteWord(cpu, ox + slot) ||
        y != (int16_t)AbsoluteWord(cpu, oy + slot)) return anchor;
    for (unsigned i = 0; i < 64; i += 2) {
        unsigned kind = AbsoluteWord(cpu, OBJECT_KIND + i);
        if (kind == 0xffff) break;
        if (AbsoluteWord(cpu, OBJECT_TASK + i) != slot) continue;
        if (cloud) {
            if (kind != type - TASK_KRACKO + KIND_KRACKO) continue;
            double u = AbsoluteWord(cpu, OBJECT_X + i), v = AbsoluteWord(cpu, OBJECT_Y + i);
            double z = Fixed(cpu->ram, OBJECT_Z_FRACTION + i, OBJECT_Z_LEVEL + i);
            int rx = (int16_t)AbsoluteWord(cpu, OBJECT_SCREEN_X + i);
            int ry = (int16_t)AbsoluteWord(cpu, OBJECT_SCREEN_Y + i);
            double px = 32 * (u + v) + (int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_X);
            double py = (int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_Y) - 16 * (v - u) -
                        z * (11586.0 / 256);
            if (px - rx < -1 || px - rx > 1 || py - ry < -1 || py - ry > 1 ||
                x != (int16_t)(rx + 32) || y != (int16_t)(ry - 1)) continue;
            /* $84:E166 centers the original corner origin and raises it
             * one pixel. Keep that pixel as local art displacement. */
            anchor.x = u + 0.5; anchor.y = v + 0.5; anchor.z = Elevation(z);
            anchor.origin_x = (int16_t)(rx + 32); anchor.origin_y = ry;
        } else {
            if (moving_gordo ? (kind < KIND_GORDO || kind >= KIND_GORDO_BOBS_LATE)
                             : kind != KIND_GORDO_BOBS_LATE) continue;
            /* Both variants store their centered world position in the task.
             * The stationary variant leaves the registry's projected origin
             * at the cell corner and can draw without rerunning projection. */
            anchor.x = Fixed(cpu->ram, TASK_X_FRACTION + slot, TASK_X_CELL + slot);
            anchor.y = Fixed(cpu->ram, GORDO_Y_FRACTION + slot, GORDO_Y_CELL + slot);
            anchor.z = Elevation(Fixed(cpu->ram, TASK_Z_FRACTION + slot, TASK_Z_LEVEL + slot));
            anchor.origin_x = (int16_t)AbsoluteWord(cpu, TASK_WORD_E + slot);
            anchor.origin_y = (int16_t)AbsoluteWord(cpu, TASK_WORD_F + slot);
            double px = 32 * (anchor.x + anchor.y) + (int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_X);
            double py = (int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_Y) -
                        16 * (anchor.y - anchor.x + anchor.z);
            if (px - anchor.origin_x < -1 || px - anchor.origin_x > 1 ||
                py - anchor.origin_y < -1 || py - anchor.origin_y > 1) continue;
        }
        anchor.world = true; anchor.unresolved = false; anchor.ground = ground;
        anchor.motion_id = TaskMotion(slot);
        break;
    }
    return anchor;
}

/* The cell of the cup, which the registry entry LAST_FOE_OBJECT has once $82:8B7A marked it. */
static OrbitAnchor CupAnchor(const CpuState *cpu, unsigned slot)
{
    OrbitAnchor anchor = {.source_pc = source_pc, .unresolved = true};
    unsigned cup = AbsoluteWord(cpu, LAST_FOE_TASK), i = AbsoluteWord(cpu, LAST_FOE_OBJECT);
    if (cup >= 128 || (cup & 1) || i >= 64 || (i & 1) ||
        AbsoluteWord(cpu, OBJECT_KIND + i) != KIND_CUP ||
        AbsoluteWord(cpu, OBJECT_TASK + i) != cup) return anchor;
    double u = AbsoluteWord(cpu, OBJECT_X + i), v = AbsoluteWord(cpu, OBJECT_Y + i);
    double z = Fixed(cpu->ram, OBJECT_Z_FRACTION + i, OBJECT_Z_LEVEL + i);
    int x = (int16_t)AbsoluteWord(cpu, OBJECT_SCREEN_X + i);
    int y = (int16_t)AbsoluteWord(cpu, OBJECT_SCREEN_Y + i);
    double px = 32 * (u + v) + (int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_X);
    double py = (int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_Y) - 16 * (v - u) - z * (11586.0 / 256);
    if (px - x < -1 || px - x > 1 || py - y < -1 || py - y > 1) return anchor;
    anchor.x = u + 0.5; anchor.y = v + 0.5; anchor.z = Elevation(z);
    anchor.origin_x = (int16_t)(x + 32); anchor.origin_y = (int16_t)y;
    anchor.world = true; anchor.unresolved = false;
    anchor.motion_id = TaskMotion(slot);
    return anchor;
}

static OrbitAnchor CupStarAnchor(const CpuState *cpu, unsigned slot)
{
    OrbitAnchor anchor = {.source_pc = source_pc, .unresolved = true};
    if (slot >= 128 || (slot & 1) || (AbsoluteWord(cpu, LAYOUT_BANK) & 0xff) != 0x89) return anchor;
    unsigned type = AbsoluteWord(cpu, TASK_TYPE + slot);
    /* The star that carries the player off, with figure, sparks and flames, starts at the cup and
     * flies in screen pixels: $84:A7D2. On the score card and the award stage it has no cup. */
    if ((type >= TASK_RIDE_AWAY && type <= TASK_RIDE_FLAME) || type == TASK_RIDE_GLITTER) {
        const unsigned scene = AbsoluteWord(cpu, CUP_SCENE_KIND);
        return scene == 0 || scene == 2 ? CupAnchor(cpu, slot) : anchor;
    }
    unsigned table = AbsoluteWord(cpu, TASK_LAYOUTS + slot);
    if ((type != TASK_GOAL_STAR && type != TASK_GOAL_STAR_TWIN) ||
        AbsoluteWord(cpu, TASK_DRAW_PC + slot) != NEAR(TaskMotionDrawWorld) ||
        (AbsoluteWord(cpu, TASK_DRAW_BANK + slot) & 0x7f) != 0 ||
        (table != LAYOUTS_GOAL_STAR && table != LAYOUTS_GOAL_STAR_TWIN)) return anchor;
    /* $84:D74E places the goal star from the corner origin of the cup task and animates it in
     * screen pixels; $84:D91B adds a short-lived twin. Keep the rise and bob as art displacement
     * above the cell center. */
    return CupAnchor(cpu, slot);
}

static OrbitAnchor BallAnchor(const CpuState *cpu, unsigned player)
{
    OrbitAnchor anchor = {.source_pc = source_pc, .unresolved = true};
    if (player > 2 || (player & 1)) return anchor;
    double at[3];
    KdcBallPlace(cpu->ram, player, at);
    anchor.x = at[0]; anchor.y = at[1]; anchor.z = at[2];
    anchor.origin_x = (int16_t)AbsoluteWord(cpu, BALL_SPRITE_X + player);
    anchor.origin_y = (int16_t)AbsoluteWord(cpu, BALL_SPRITE_Y + player);
    anchor.world = true; anchor.unresolved = false;
    anchor.motion_id = 0x100u + player;
    return anchor;
}

/* The player rides in on a star, $84:B6DB, in screen pixels with the camera at rest over the
 * tee: figure, star, sparks and sign have their places around the ball that waits there. */
static OrbitAnchor ArrivalAnchor(const CpuState *cpu, unsigned slot)
{
    OrbitAnchor anchor = {.source_pc = source_pc};
    const unsigned type = AbsoluteWord(cpu, TASK_TYPE + slot);
    if (type < TASK_READY_FIGURE || type > TASK_READY_SIGN) return anchor;
    anchor = BallAnchor(cpu, AbsoluteWord(cpu, TURN_PLAYER));
    if (!anchor.world) return anchor;
    anchor.origin_x = (int16_t)(32 * (anchor.x + anchor.y) + (int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_X));
    anchor.origin_y = (int16_t)((int16_t)AbsoluteWord(cpu, COURSE_ORIGIN_Y) - 16 * (anchor.y - anchor.x + anchor.z));
    anchor.motion_id = TaskMotion(slot);
    return anchor;
}

static OrbitAnchor RecoverEffectAnchor(const CpuState *cpu, unsigned slot)
{
    OrbitAnchor anchor = {.source_pc = source_pc, .unresolved = true};
    if (slot >= 128 || (slot & 1)) return anchor;
    if (task_anchors[slot / 2].world) {
        anchor = task_anchors[slot / 2];
        anchor.motion_id = TaskMotion(slot);
        return anchor;
    }
    unsigned type = AbsoluteWord(cpu, TASK_TYPE + slot);
    if ((type == TASK_LIGHTNING && AbsoluteWord(cpu, TASK_DRAW_PC + slot) == NEAR(LightningDraw) &&
         (AbsoluteWord(cpu, TASK_DRAW_BANK + slot) & 0x7f) == 4) ||
        (type >= TASK_SPARK_UP && type <= TASK_SPARK_DOWN_RIGHT &&
         AbsoluteWord(cpu, TASK_CALLBACK_PC + slot) == NEAR(SparkUpdate) &&
         (AbsoluteWord(cpu, TASK_CALLBACK_BANK + slot) & 0x7f) == 4)) {
        /* $84:E5CF stores the lightning's cloud parent in TASK_WORD_G;
         * $84:E6xx copies that parent into each spark. Recover the same
         * frozen world anchor even after a host metadata reset. */
        unsigned parent = AbsoluteWord(cpu, TASK_WORD_G + slot);
        if (parent < 128 && !(parent & 1))
            anchor = SpecialEnemyAnchor(cpu, parent,
                (int16_t)AbsoluteWord(cpu, TASK_SCREEN_X + parent),
                (int16_t)AbsoluteWord(cpu, TASK_SCREEN_Y + parent), false);
    } else if (type == TASK_REWARD_MARK &&
        AbsoluteWord(cpu, TASK_DRAW_PC + slot) == NEAR(RewardMarkDraw) &&
        (AbsoluteWord(cpu, TASK_DRAW_BANK + slot) & 0x7f) == 4) {
        anchor = EnemyBaseAnchor(cpu, AbsoluteWord(cpu, TASK_ENEMY + slot));
    } else if (type == TASK_LAST_BREATH && AbsoluteWord(cpu, LIFE_SCENE_DONE) == 0) {
        unsigned root = AbsoluteWord(cpu, TASK_CLONE_NUMBER + slot) == 0 ? slot :
                        AbsoluteWord(cpu, TASK_CLONE_PARENT + slot);
        /* The two BE creators suspend gameplay until the root increments
         * LIFE_SCENE_DONE at $85:E1EF. Ball zero's physical/projected coordinates stay
         * frozen through this animation, so a loaded state needs no host
         * spawn history. Validate the live root before recovering it. */
        if (root < 128 && !(root & 1) &&
            AbsoluteWord(cpu, TASK_TYPE + root) == TASK_LAST_BREATH &&
            AbsoluteWord(cpu, TASK_CLONE_NUMBER + root) == 0 &&
            (AbsoluteWord(cpu, TASK_RESUME_BANK + root) & 0x7f) == 5 &&
            AbsoluteWord(cpu, TASK_RESUME_PC + root) >= NEAR(LastBreathKirby) &&
            AbsoluteWord(cpu, TASK_RESUME_PC + root) <= LAST_BREATH_END)
            anchor = BallAnchor(cpu, 0);
    }
    if (anchor.world) {
        anchor.motion_id = TaskMotion(slot);
        task_anchors[slot / 2] = anchor;
    }
    return anchor;
}

static bool ShotHudCaller(uint32_t pc)
{
    /* ShotPanelDraw draws the shot meter/crosshair relative to the fixed HUD
     * origin METER_X/METER_Y. ShotPanelEnergyDraw draws the remaining energy. */
    switch (pc & 0x7fffff) {
    case PANEL_CALL_SLIDE_1: case PANEL_CALL_SLIDE_2: case PANEL_CALL_SLIDE_3:
    case PANEL_CALL_POWER: case PANEL_CALL_POINT: case PANEL_CALL_AHEAD: case PANEL_CALL_BALL:
    case PANEL_CALL_METER_FRAME: case PANEL_CALL_ENERGY: return true;
    default: return false;
    }
}

static bool ScorecardTask(const CpuState *cpu, unsigned task)
{
    if (task >= 128 || (task & 1) ||
        (AbsoluteWord(cpu, TASK_CALLBACK_BANK + task) & 0x7f) != 3) return false;
    unsigned type = AbsoluteWord(cpu, TASK_TYPE + task);
    unsigned callback = AbsoluteWord(cpu, TASK_CALLBACK_PC + task);
    /* $83:D081 takes fixed scorecard coordinates from ROM tables and
     * creates type8C digits. Its type8D children animate those same digits
     * at $83:D296; neither path subtracts the course camera. */
    return (type == TASK_SCORE_NUMBER && callback == NEAR(ScoreNumberUpdate)) ||
           (type == TASK_SCORE_FLASH && callback == NEAR(ScoreDigitFlashDraw));
}

static KdcSpriteView PlayerView(const CpuState *cpu, unsigned player, bool attachment)
{
    if (player > 2 || (player & 1)) return (KdcSpriteView){0};
    unsigned direction = AbsoluteWord(cpu, PLAYER_IMAGE + player);
    unsigned facing = AbsoluteWord(cpu, PLAYER_MIRROR + player);
    if (direction >= 16 || facing >= 16) return (KdcSpriteView){0};
    KdcSpriteView view = {.family = KDC_SPRITE_VIEW_BALL, .direction = (uint8_t)direction,
        .facing = (uint8_t)facing, .player = (uint8_t)player, .attachment = attachment};
    /* The $82 shot code stores the aim HEADING_HALF_STEP for LIVE_PLAYER. It only
     * chooses between ball views VRAM cannot tell apart. */
    unsigned aim = AbsoluteWord(cpu, HEADING_HALF_STEP);
    if (player == AbsoluteWord(cpu, LIVE_PLAYER) && aim < 16) {
        view.aimed = true;
        view.aim = (uint8_t)aim;
    }
    /* The active parasol task uses the active player, unlike the detached
     * closing effect. Validate both callback and bank before selecting its
     * graphics family; the renderer additionally verifies the DMA source. */
    if (player == AbsoluteWord(cpu, TURN_PLAYER) &&
        AbsoluteWord(cpu, PLAYER_EFFECT + player) == PARASOL) {
        for (unsigned slot = 0; slot < 128; slot += 2) {
            if ((int16_t)AbsoluteWord(cpu, TASK_TYPE + slot) < 0) continue;
            unsigned update = AbsoluteWord(cpu, TASK_CALLBACK_PC + slot);
            unsigned draw = AbsoluteWord(cpu, TASK_DRAW_PC + slot);
            if ((AbsoluteWord(cpu, TASK_DRAW_BANK + slot) & 0x7f) == 5 &&
                draw == NEAR(ParasolStandDraw)) {
                /* This stage freezes its displacement at entry. Recover
                 * that facing from the saved pair, not today's direction. */
                unsigned matches = 0;
                for (unsigned i = 0; i < 8; ++i) {
                    uint16_t x, y;
                    if (!ReadWord(cpu, PARASOL_STAND_X >> 16,
                                  (uint16_t)PARASOL_STAND_X + 4 * i, &x) ||
                        !ReadWord(cpu, PARASOL_STAND_Y >> 16,
                                  (uint16_t)PARASOL_STAND_Y + 4 * i, &y)) return (KdcSpriteView){0};
                    if (x == AbsoluteWord(cpu, TASK_WORD_E + slot) &&
                        y == AbsoluteWord(cpu, TASK_WORD_F + slot)) {
                        view.facing = 2 * i;
                        ++matches;
                    }
                }
                if (matches != 1) return (KdcSpriteView){0};
                view.family = KDC_SPRITE_VIEW_PARASOL_SIDE;
            } else if ((AbsoluteWord(cpu, TASK_CALLBACK_BANK + slot) & 0x7f) == 5 &&
                       update == NEAR(ParasolFloatUpdate))
                view.family = KDC_SPRITE_VIEW_PARASOL_UP;
            else if ((AbsoluteWord(cpu, TASK_CALLBACK_BANK + slot) & 0x7f) == 5 &&
                     update == NEAR(ParasolRollUpdate))
                view.family = KDC_SPRITE_VIEW_PARASOL_TILT;
            else continue;
            return view;
        }
    }
    if (attachment) return (KdcSpriteView){0};
    /* The pose the ball's script plays. POSE_ACTIVATING shows the first image
     * of the ability in PLAYER_EFFECT in turn with the neutral ball. */
    unsigned ability = AbsoluteWord(cpu, PLAYER_EFFECT + player);
    switch (AbsoluteWord(cpu, PLAYER_POSE + player)) {
    case POSE_FIREBALL: view.family = KDC_SPRITE_VIEW_FIREBALL; break;
    case POSE_WHEEL: case POSE_WHEEL_AIR: view.family = KDC_SPRITE_VIEW_WHEEL; break;
    case POSE_ROLLS_UP: case POSE_UNROLLS: case POSE_HI_JUMP: case POSE_HI_JUMP_FALLS:
        view.family = KDC_SPRITE_VIEW_HIJUMP; break;
    case POSE_UFO: view.family = KDC_SPRITE_VIEW_UFO; break;
    case POSE_ACTIVATING:
        if (ability == FIREBALL) view.family = KDC_SPRITE_VIEW_FIREBALL;
        else if (ability == WHEEL) view.family = KDC_SPRITE_VIEW_WHEEL;
        else if (ability == HI_JUMP) view.family = KDC_SPRITE_VIEW_HIJUMP;
        break;
    }
    return view;
}

static void Expand(const CpuState *cpu, const Request *request)
{
    if (building.invalid) return;
    unsigned bank = request->bank;
    uint16_t layout = request->layout;
    int priority = -1;
    for (unsigned step = 0; step < kMaxLayoutSteps; ++step) {
        uint8_t dy, dx, flags;
        uint16_t word;
        if (!ReadByte(cpu, bank, layout, &dy) ||
            !ReadWord(cpu, bank, (uint16_t)(layout + 1), &word)) break;
        if (dy == 0x80) { layout = word; continue; }
        if (!request->direct && dy == 0x7e) {
            priority = (KdcReadWord(cpu->ram, word) & 3) << 12;
            layout = (uint16_t)(layout + 3);
            continue;
        }
        if (request->direct && dy == 0x7f) {
            /* $80:8A45: an index in WRAM selects a linked layout. */
            uint16_t index = KdcReadWord(cpu->ram, word);
            uint16_t target;
            if (!ReadWord(cpu, bank, (uint16_t)(layout + 3 + 2 * index), &target)) break;
            layout = target;
            continue;
        }
        if (!ReadByte(cpu, bank, (uint16_t)(layout + 3), &dx) ||
            !ReadByte(cpu, bank, (uint16_t)(layout + 4), &flags)) break;
        if (building.count == kMaxPieces) break;
        building.camera_x = request->camera_x;
        building.camera_y = request->camera_y;
        Piece *piece = &building.pieces[building.count++];
        *piece = (Piece){
            (int16_t)(request->world_x + (int8_t)dx),
            (int16_t)(request->world_y + (int8_t)dy),
            (uint16_t)(priority < 0 ? word : (word & 0xcfff) | priority),
            flags & 1, request->bucket, request->recovered, request->anchor,
            (bank << 16) | layout,
            (int16_t)(request->world_x - request->anchor.origin_x),
            (int16_t)(request->world_y - request->anchor.origin_y), request->view,
            (uint16_t)building.actor_count,
            (int16_t)(request->world_x - request->camera_x + (int8_t)dx),
            (int16_t)(request->world_y - request->camera_y + (int8_t)dy)
        };
        if (flags & 0x80) {
            if (building.actor_count < kMaxRequests) building.actors[building.actor_count++] = request->actor;
            return;
        }
        layout = (uint16_t)(layout + 5);
    }
    building.invalid = true; /* invalid pointer, cycle, or host capacity */
}

static void Capture(const CpuState *cpu, unsigned bank, uint16_t layout,
                    int x, int y, unsigned bucket, bool direct, bool recovered)
{
    if (building.invalid) return;
    if (bucket >= 10 || request_count == kMaxRequests) {
        building.invalid = true;
        return;
    }
    Request *request = &requests[request_count++];
    *request = (Request){
        .world_x = (int16_t)(x + AbsoluteWord(cpu, SCREEN_LEFT)),
        .world_y = (int16_t)(y + AbsoluteWord(cpu, SCREEN_TOP)),
        .camera_x = (int16_t)AbsoluteWord(cpu, SCREEN_LEFT),
        .camera_y = (int16_t)AbsoluteWord(cpu, SCREEN_TOP),
        .layout = layout, .bank = (uint8_t)bank, .bucket = (uint8_t)bucket,
        .direct = direct, .recovered = recovered
    };
    request->anchor = ResolveAnchor(cpu, request->world_x, request->world_y);
    unsigned task = DirectWord(cpu, DP_TASK);
    request->actor = (KdcSpriteActor){.slot = -1, .x = (int16_t)x, .y = (int16_t)y, .layout = layout, .bucket = (uint8_t)bucket};
    if (task < 128 && !(task & 1)) {
        request->actor.slot = (int16_t)task;
        request->actor.type = AbsoluteWord(cpu, TASK_TYPE + task);
        request->actor.clone = AbsoluteWord(cpu, TASK_CLONE_NUMBER + task);
        request->actor.animation = AbsoluteWord(cpu, TASK_ANIMATION + task);
        request->actor.layouts = AbsoluteWord(cpu, TASK_LAYOUTS + task);
        for (unsigned i = 0; i < 4; ++i) request->actor.word[i] = AbsoluteWord(cpu, kActorWords[i] + task);
        request->actor.generation = task_generation[task / 2];
    }
    bool used_pending = false;
    if (direct) {
        request->anchor.world = request->anchor.unresolved = false;
    } else if (pending_anchor_valid && pending_x == request->world_x &&
               pending_y == request->world_y) {
        request->anchor = pending_anchor;
        used_pending = true;
    }
    pending_anchor_valid = false;
    /* A translated dispatch can reach the same queue observer again through
     * fallback without another producer hook. Keep the producer's anchor
     * for an immediately repeated identical request; retain both draws. */
    if (!used_pending && !direct && request_count > 1) {
        const Request *previous = &requests[request_count - 2];
        if (previous->world_x == request->world_x && previous->world_y == request->world_y &&
            previous->layout == layout && previous->bank == bank && previous->bucket == bucket &&
            previous->anchor.source_pc == request->anchor.source_pc)
            request->anchor = previous->anchor;
    }
    if (task < 128 && !(task & 1) && task == AbsoluteWord(cpu, SOLO_TASK) &&
        AbsoluteWord(cpu, TASK_TYPE + task) == TASK_SHOT_NUMBER) {
        /* $81:BF18 seeds the floating shot-number label from the active
         * ball's screen position (the stock creation path is single-player).
         * Its bob/rise remains a billboard. */
        request->anchor = BallAnchor(cpu, AbsoluteWord(cpu, TURN_PLAYER));
        request->anchor.hud = true;
    } else if (ShotHudCaller(source_pc) || ScorecardTask(cpu, task) ||
               (task < 128 && !(task & 1) &&
                AbsoluteWord(cpu, TASK_DRAW_PC + task) == NEAR(StatusBarDraw) &&
                (AbsoluteWord(cpu, TASK_DRAW_BANK + task) & 0x7f) == 4)) {
        request->anchor.world = request->anchor.unresolved = false;
        request->anchor.hud = !ScorecardTask(cpu, task);
    }
    /* These fly over the screen, not the course. The solid shapes want to know whose they are. */
    if (task < 128 && !(task & 1) && !request->anchor.world) {
        const unsigned type = AbsoluteWord(cpu, TASK_TYPE + task);
        if (type >= TASK_RETURN_CARRIER && type <= TASK_RETURN_DIZZY) request->anchor.motion_id = TaskMotion(task);
    }
    /* The picture of the ball in the shot panel is an actor of the panel's own task. */
    if (task < 128 && !(task & 1) && task == AbsoluteWord(cpu, SPIN_TASK) &&
        AbsoluteWord(cpu, TASK_TYPE + task) == TASK_SHOT_PANEL) request->anchor.hud = true;
    if (task < 128 && !(task & 1) && task == AbsoluteWord(cpu, METER_TASK) &&
        AbsoluteWord(cpu, TASK_TYPE + task) == TASK_POWER_GLOW) request->anchor.hud = true;
    if (task < 128 && !(task & 1) && AbsoluteWord(cpu, CUP_SCENE_KIND) == SCENE_SCORE_CARD) {
        const unsigned type = AbsoluteWord(cpu, TASK_TYPE + task);
        request->anchor.ride = type == TASK_CARD_STAR || type == TASK_CARD_STAR_FIGURE || type == TASK_STAR_SPARK;
    }
    /* $81:A0B6 queues the held object from the player's screen-space
     * attachment registers. Its displaced origin is not a projection-cache
     * key. Keep the ball anchor and retain the displacement as motion. */
    unsigned player = cpu->X;
    if (!direct && (source_pc & 0x7fffff) == BALL_OVERLAY_CALL && player <= 2 && !(player & 1) &&
        bank == 0x89 && layout == AbsoluteWord(cpu, OVERLAY_LAYOUT + player) &&
        (int16_t)x == (int16_t)AbsoluteWord(cpu, OVERLAY_X + player) &&
        (int16_t)y == (int16_t)AbsoluteWord(cpu, OVERLAY_Y + player)) {
        KdcSpriteView view = PlayerView(cpu, player, true);
        if (view.family) {
            request->anchor = BallAnchor(cpu, player);
            request->anchor.source_pc = source_pc;
            request->anchor.motion_id = 0x300u + player;
            request->view = view;
        }
    } else if (request->anchor.world && !request->anchor.ground &&
               (request->anchor.motion_id == 0x100 || request->anchor.motion_id == 0x102) &&
               ((request->anchor.source_pc & 0x7fffff) == KDC_SITE(KdcHleCourseActorCull) ||
                (request->anchor.source_pc & 0x7fffff) == KDC_SITE(KdcHleActorSpriteCull))) {
        request->view = PlayerView(cpu, (unsigned)(request->anchor.motion_id - 0x100), false);
    }
    /* Resolve queued layouts at $8C12, after the dynamic-layout updater.
     * A direct expander invoked later observes its memory at that call. */
    if (direct) Expand(cpu, request);
}

static bool Rejected(int x, int y, int low_x, int low_y)
{
    return x < low_x || x >= 296 || y < low_y || y >= 280;
}

void KdcObserveSprites(const CpuState *cpu, uint32_t pc)
{
    source_pc = pc;
    unsigned address = pc & 0xffff;
    if ((pc & 0x7fffff) == KDC_SITE(KdcHleRewardRise) && cpu->Y < 128 && !(cpu->Y & 1)) {
        /* Enemy reward marker: $84:EFD0 copies its parent task's origin,
         * adds (+33,-10), then animates upward entirely in screen pixels. */
        unsigned parent = AbsoluteWord(cpu, TASK_ENEMY + cpu->Y);
        OrbitAnchor anchor = EnemyBaseAnchor(cpu, parent);
        if (!anchor.world && parent < 128 && !(parent & 1))
            anchor = task_anchors[parent / 2];
        task_anchors[cpu->Y / 2] = anchor;
        return;
    }
    if ((pc & 0x7fffff) == KDC_SITE(KdcHleTaskCreateWorldReturn) && cpu->Y < 128 && !(cpu->Y & 1)) {
        int x = (int16_t)AbsoluteWord(cpu, TASK_SCREEN_X + cpu->Y);
        int y = (int16_t)AbsoluteWord(cpu, TASK_SCREEN_Y + cpu->Y);
        OrbitAnchor anchor = ResolveAnchor(cpu, x, y);
        /* Both stock type-BE creators ($82:E230 and $87:E8E7) explicitly
         * copy ball zero's origin. Save it before the radial animation and
         * its clones move, including when the ball actor is hidden. */
        if (AbsoluteWord(cpu, TASK_TYPE + cpu->Y) == TASK_LAST_BREATH &&
            x == (int16_t)AbsoluteWord(cpu, BALL_SPRITE_X) &&
            y == (int16_t)AbsoluteWord(cpu, BALL_SPRITE_Y))
            anchor = BallAnchor(cpu, 0);
        task_anchors[cpu->Y / 2] = anchor;
        return;
    }
    if (address == NEAR(KdcHleTaskCreateInSlot) && cpu->Y < 128 && !(cpu->Y & 1)) {
        ++task_generation[cpu->Y / 2];
        task_anchors[cpu->Y / 2] = (OrbitAnchor){0};
        return;
    }
    if (address == NEAR(KdcHleTaskCloneStop) && cpu->X < 128 && cpu->Y < 128 &&
        !(cpu->X & 1) && !(cpu->Y & 1)) {
        ++task_generation[cpu->Y / 2];
        task_anchors[cpu->Y / 2] = task_anchors[cpu->X / 2];
        return;
    }
    if (address == NEAR(KdcSpriteQueueReset)) {
        building.count = building.actor_count = 0;
        building.invalid = false;
        begun = true;
        request_count = 0;
        pending_anchor_valid = false;
        return;
    }
    if (address == NEAR(KdcSpriteQueueClearRtl) || address == NEAR(KdcSpriteQueueClearNear)) {
        /* Unlike KdcSpriteQueueReset, this clears queues without resetting the OAM
         * allocation pointer. Keep pieces already expanded into that OAM. */
        request_count = 0;
        return;
    }
    if (address == NEAR(KdcSpriteQueueConsumeBuckets)) {
        begun = false;
        for (unsigned i = 0; i < request_count; ++i)
            if (!requests[i].direct) Expand(cpu, &requests[i]);
        /* Each request needs only one presentation copy, even if the game
         * consumes the same native queue again before clearing its headers. */
        request_count = 0;
        return;
    }
    if (address == NEAR(KdcHleOamUploadStart)) {
        /* Immediately before the fixed OAM_SHADOW -> OAM DMA, not at the end of
         * a host frame, when the next simulation camera can be staged. When a step takes
         * more than a frame, OAM_SHADOW still has the sprites of the last one. */
        if (begun && !building.count && !building.invalid) return;
        displayed = building;
        if (displayed.invalid && !reported_invalid) {
            fprintf(stderr, "Course sprite presentation list rejected: invalid layout or host capacity exceeded\n");
            reported_invalid = true;
        }
        return;
    }
    if (cpu->m_flag || cpu->x_flag || cpu->emulation) return;
    unsigned bank = AbsoluteWord(cpu, LAYOUT_BANK) & 0xff;
    uint16_t layout;
    int x, y;
    unsigned bucket;
    bool recovered = true;
    switch (address) {
    case NEAR(KdcHleSpriteDrawWorldCull): case NEAR(KdcHleSpriteDrawScreenCull): {
        unsigned slot = DirectWord(cpu, DP_TASK);
        if (slot >= 0x80 || (slot & 1)) return;
        uint16_t animation = AbsoluteWord(cpu, TASK_ANIMATION + slot);
        if (animation & 0x8000) return; /* intentionally hidden/deleted */
        x = (int16_t)AbsoluteWord(cpu, TASK_SCREEN_X + slot);
        y = (int16_t)AbsoluteWord(cpu, TASK_SCREEN_Y + slot);
        if (address == NEAR(KdcHleSpriteDrawWorldCull)) {
            OrbitAnchor anchor = EnemyBaseAnchor(cpu, slot);
            if (!anchor.world) anchor = CupStarAnchor(cpu, slot);
            unsigned type = AbsoluteWord(cpu, TASK_TYPE + slot);
            if (!anchor.world && (type == TASK_LAST_BREATH || type == TASK_REWARD_MARK ||
                                  (type >= TASK_LIGHTNING && type <= TASK_SPARK_DOWN_RIGHT)))
                anchor = RecoverEffectAnchor(cpu, slot);
            if (!anchor.world) anchor = ResolveAnchor(cpu, x, y);
            if (slot == AbsoluteWord(cpu, METER_TASK) &&
                AbsoluteWord(cpu, TASK_TYPE + slot) == TASK_BALL_STANCE)
                anchor = BallAnchor(cpu, AbsoluteWord(cpu, TURN_PLAYER));
            if (AbsoluteWord(cpu, TASK_TYPE + slot) == TASK_TEE_MARKER &&
                x == (int16_t)AbsoluteWord(cpu, TEE_PICTURE_X) &&
                y == (int16_t)AbsoluteWord(cpu, TEE_PICTURE_Y)) {
                /* Fixed tee marker: do not follow Kirby after the shot.
                 * $80:C3CB seeds the tee U/V with half-cell fractions;
                 * $80:C3BF stores the marker one pixel above its ground. */
                anchor = (OrbitAnchor){
                    AbsoluteWord(cpu, TEE_X) + 0.5, AbsoluteWord(cpu, TEE_Y) + 0.5,
                    AbsoluteWord(cpu, TEE_LEVEL), x, (int16_t)(y + 1), pc,
                    true, false, true, 0
                };
            }
            /* $85:91F3 turns the last enemy into the cup interior (frame
             * zero); $84:D2F6 sets its separate TASK_CUP_RIM to frame one.
             * The tables at $85:9268/$84:D38D select these three variants.
             * Both lie on the terrain: billboard depth would raise the
             * back rim above a ball that merely touches it. Other actors
             * and animation frames retain their original classification. */
            unsigned cup_table = AbsoluteWord(cpu, TASK_LAYOUTS + slot);
            unsigned cup_type = AbsoluteWord(cpu, TASK_TYPE + slot);
            if (anchor.world && bank == 0x89 &&
                (cup_table == LAYOUTS_CUP || cup_table == LAYOUTS_CUP_SLOPE_1 ||
                 cup_table == LAYOUTS_CUP_SLOPE_2) &&
                ((cup_type == TASK_FOE && animation == 0) ||
                 (cup_type == TASK_CUP_RIM && animation == 1)))
                anchor.ground = true;
            if (anchor.world) task_anchors[slot / 2] = anchor;
            else if (task_anchors[slot / 2].world) anchor = task_anchors[slot / 2];
            if (anchor.world) anchor.motion_id = TaskMotion(slot);
            SetPendingAnchor(anchor, x, y);
        } else {
            OrbitAnchor anchor = ArrivalAnchor(cpu, slot);
            const unsigned ride = AbsoluteWord(cpu, TASK_TYPE + slot);
            if (ride >= TASK_RIDE_AWAY && ride <= TASK_RIDE_FLAME) anchor = CupStarAnchor(cpu, slot);
            if (!anchor.world) anchor = (OrbitAnchor){.source_pc = pc};
            SetPendingAnchor(anchor, x + AbsoluteWord(cpu, SCREEN_LEFT), y + AbsoluteWord(cpu, SCREEN_TOP));
        }
        if (address == NEAR(KdcHleSpriteDrawWorldCull)) {
            x = (int16_t)(x - AbsoluteWord(cpu, SCREEN_LEFT));
            y = (int16_t)(y - AbsoluteWord(cpu, SCREEN_TOP));
        }
        if (!Rejected(x, y, -48, -32)) return; /* queue observer owns it */
        uint16_t table = AbsoluteWord(cpu, TASK_LAYOUTS + slot);
        if (!ReadWord(cpu, bank, (uint16_t)(table + 2 * animation), &layout)) {
            building.invalid = true;
            return;
        }
        bucket = AbsoluteWord(cpu, TASK_SPRITE_BUCKET + slot);
        break;
    }
    case NEAR(KdcHleSpriteSubmitWorld): case NEAR(KdcHleSpriteSubmitScreen):
        x = (int16_t)cpu->X;
        y = (int16_t)cpu->Y;
        if (address == NEAR(KdcHleSpriteSubmitWorld)) {
            /* A specialized producer (e.g. an enemy ground shadow) may
             * already have supplied exact provenance before this helper. */
            if (!pending_anchor_valid || pending_x != x || pending_y != y) {
                OrbitAnchor anchor = ResolveAnchor(cpu, x, y);
                unsigned slot = DirectWord(cpu, DP_TASK);
                OrbitAnchor enemy = (cpu->A == 4 || cpu->A == 8) ?
                    SpecialEnemyAnchor(cpu, slot, x, y, cpu->A == 8) : (OrbitAnchor){0};
                if (enemy.world) {
                    anchor = enemy;
                } else {
                    OrbitAnchor effect = RecoverEffectAnchor(cpu, slot);
                    if (slot < 128 && !(slot & 1) && effect.world &&
                        x == (int16_t)AbsoluteWord(cpu, TASK_SCREEN_X + slot) &&
                        y == (int16_t)AbsoluteWord(cpu, TASK_SCREEN_Y + slot))
                        anchor = effect;
                }
                SetPendingAnchor(anchor, x, y);
            }
        }
        else SetPendingAnchor((OrbitAnchor){.source_pc = pc},
            x + AbsoluteWord(cpu, SCREEN_LEFT), y + AbsoluteWord(cpu, SCREEN_TOP));
        if (address == NEAR(KdcHleSpriteSubmitWorld)) {
            x = (int16_t)(x - AbsoluteWord(cpu, SCREEN_LEFT));
            y = (int16_t)(y - AbsoluteWord(cpu, SCREEN_TOP));
        }
        if (!Rejected(x, y, -48, -32)) return;
        layout = DirectWord(cpu, DP_LAYOUT);
        bucket = cpu->A;
        break;
    case KDC_SITE(KdcHleActorSpriteCull): case KDC_SITE(KdcHleCourseActorCull):
        if (cpu->X >= 0x20 || (cpu->X & 1)) return;
        x = (int16_t)AbsoluteWord(cpu, ACTOR_SCREEN_X + cpu->X);
        y = (int16_t)cpu->Y;
        {
            int wx = (int16_t)(x + AbsoluteWord(cpu, SCREEN_LEFT));
            int wy = (int16_t)(y + AbsoluteWord(cpu, SCREEN_TOP));
            OrbitAnchor anchor = ResolveAnchor(cpu, wx, wy);
            if (cpu->X == 4 || cpu->X == 6) {
                unsigned player = cpu->X - 4;
                double at[3];
                KdcBallPlace(cpu->ram, player, at);
                anchor.x = at[0]; anchor.y = at[1];
                anchor.z = at[2] +
                    ((int16_t)AbsoluteWord(cpu, BALL_SPRITE_Y + player) - wy) / 16.0;
                anchor.world = true; anchor.unresolved = false;
                anchor.ground = true;
                anchor.motion_id = 0x100u + player;
            }
            SetPendingAnchor(anchor, wx, wy);
        }
        if (!Rejected(x, y, address == KDC_SITE(KdcHleCourseActorCull) ? -24 : -48,
                      address == KDC_SITE(KdcHleCourseActorCull) ? -24 : -32)) return;
        layout = DirectWord(cpu, DP_ACTOR_LAYOUT);
        bucket = AbsoluteWord(cpu, SPRITE_PRIORITY);
        break;
    case NEAR(KdcSpriteQueueEnqueue):
        {
            /* A direct JSL caller identifies otherwise unclassified draws
             * in diagnostics. Do not interpret arbitrary stack bytes as PC. */
            unsigned stack = (uint16_t)(cpu->S + 1);
            uint16_t ret = cpu->ram[stack] | (unsigned)cpu->ram[(uint16_t)(stack + 1)] << 8;
            unsigned caller_bank = cpu->ram[(uint16_t)(cpu->S + 3)];
            uint8_t opcode;
            if (ret >= 0x8003 && ReadByte(cpu, caller_bank, ret - 3, &opcode) && opcode == 0x22)
                source_pc = (caller_bank << 16) | (ret - 3);
        }
        recovered = false;
        x = (int16_t)DirectWord(cpu, DP_SCREEN_X);
        y = (int16_t)cpu->Y;
        layout = DirectWord(cpu, DP_LAYOUT);
        bucket = cpu->A;
        break;
    case NEAR(KdcSpriteLayoutExpandDirectLoop):
        Capture(cpu, cpu->DB, cpu->Y, (int16_t)DirectWord(cpu, SPRITE_BASE_X),
                (int16_t)DirectWord(cpu, SPRITE_BASE_Y), 0, true, false);
        return;
    default: return;
    }
    Capture(cpu, bank, layout, x, y, bucket, false, recovered);
}

/* Recovered C reports every observed PC itself. Only the interpret-everything
 * reference (SNESRECOMP_LLE_BOUNCE=0) runs none of it and needs hooks. */
static void InterpretedObserver(CpuState *cpu, uint32_t pc)
{
    switch (pc >> 16 & 0x7f) {
    case 0x00: case 0x04: KdcObserveSprites(cpu, pc); break;
    default: KdcObserveProjection(cpu, pc); break;
    }
}

static void HookInterpreter(void)
{
    /* As numbers, because a test compares them with the port's own list. */
    static const uint32_t sites[] = {
        0x808823, 0x808841, 0x808ae1, 0x8082ca, 0x808c12, 0x80e55e, 0x80e5a6, 0x80e60b,
        0x80e635, 0x809e9e, 0x809eec, 0x808b09, 0x808a3d, 0x80dfc0, 0x80e776, 0x80e525,
        0x84efc1,
        0x81a5cc, 0x81aefc, 0x81af2d, 0x81af58, 0x81ae70, 0x81aea1, 0x85977a,
    };
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!interp_bridge_add_pre_opcode_hook(sites[i], InterpretedObserver)) {
            fprintf(stderr, "Unable to register course sprite observer\n");
            abort();
        }
}

void KdcInitializeSprites(void)
{
    if (!interp_bridge_recovered_code_enabled()) HookInterpreter();
    const char *path = getenv("KDC_SPRITE_LOG");
    if (!diagnostic && path && *path) {
        diagnostic = fopen(path, "w");
        if (!diagnostic) fprintf(stderr, "Unable to open sprite log: %s\n", path);
    }
    path = getenv("KDC_ORBIT_SPRITE_LOG");
    if (!orbit_diagnostic && path && *path) {
        orbit_diagnostic = fopen(path, "w");
        if (!orbit_diagnostic) fprintf(stderr, "Unable to open orbit sprite log: %s\n", path);
    }
}

static void PrepareLine(Ppu *ppu, int line, void *context)
{
    const uint8_t *ram = context;
    static const uint8_t sizes[8][2] = {
        {8,16}, {8,32}, {8,64}, {16,32}, {16,64}, {32,64}, {16,32}, {16,32}
    };
    PpuSetExtraObjects(ppu, NULL, 0);
    PpuSetExtraObjectMargins(ppu, false);
    const bool course = KdcHasCourseTerrain(ppu, ram);
    if (displayed.invalid || (!course && !KdcIsScoreScene(ppu)) || PPU_objInterlace(ppu)) return;
    /* The complete recovered list supplies margin order independently of
     * native OAM slots. Native evaluation and center pixels stay intact. */
    PpuSetExtraObjectMargins(ppu, true);
    unsigned count = 0, order = 0;
    const uint16_t *vram = PpuRenderVram(ppu);
    /* Score scenes scroll their backgrounds independently of the sprites. */
    int camera_x = course ? KdcCourseScroll(ppu->hScroll[0], KdcReadWord(ram, SCREEN_LEFT))
                          : displayed.camera_x;
    int camera_y = course ? KdcCourseScroll(ppu->vScroll[0], KdcReadWord(ram, SCREEN_TOP))
                          : displayed.camera_y;
    for (unsigned bucket = 0; bucket < 10; ++bucket) {
        for (unsigned i = 0; i < displayed.count; ++i) {
            const Piece *piece = &displayed.pieces[i];
            if (piece->bucket != bucket) continue;
            ++order;
            if (Hidden(piece)) continue;
            int size = sizes[PPU_objSize(ppu)][piece->large];
            int x = (int16_t)(piece->world_x - camera_x);
            int y = (int16_t)(piece->world_y - camera_y);
            int row = line - y;
            if (row < 0 || row >= size || x >= 256 + ppu->extraRightCur ||
                x + size <= -ppu->extraLeftCur || (x >= 0 && x + size <= 256)) continue;
            uint16_t attr = piece->attributes;
            if (attr & 0x8000) row = size - 1 - row;
            unsigned base = attr & 0x100 ? PPU_objTileAdr2(ppu) : PPU_objTileAdr1(ppu);
            unsigned palette = 0x80 + 16 * ((attr >> 9) & 7);
            for (int column = 0; column < size; ++column) {
                pixels[count][column] = 0;
                int screen_x = x + column;
                /* The original center is always supplied by native OAM. */
                if (screen_x >= 0 && screen_x < 256) continue;
                int source_x = attr & 0x4000 ? size - 1 - column : column;
                unsigned tile = ((((attr & 0xff) >> 4) + (row >> 3)) << 4) |
                                (((attr & 15) + (source_x >> 3)) & 15);
                unsigned address = (base + tile * 16 + (row & 7)) & 0x7fff;
                uint32_t plane = vram[address] | (uint32_t)vram[(address + 8) & 0x7fff] << 16;
                unsigned shift = 7 - (source_x & 7);
                plane >>= shift;
                unsigned color = (plane & 1) | ((plane >> 7) & 2) |
                                 ((plane >> 14) & 4) | ((plane >> 21) & 8);
                if (!color) continue;
                pixels[count][column] = 0x8000 | ppu->cgram[palette + color];
                if (screen_x < 0) ++left_pixels; else ++right_pixels;
                if (piece->recovered) {
                    if (screen_x < 0) ++recovered_left; else ++recovered_right;
                }
            }
            objects[count] = (PpuExtraObject){x, line, (uint16_t)size, 1, 64,
                (attr >> 12) & 3, (attr & 0x800) != 0, 0, order, pixels[count]};
            ++count;
        }
    }
    PpuSetExtraObjects(ppu, objects, count);
}

void KdcPrepareSprites(Ppu *ppu, const uint8_t *ram, int extra)
{
    left_pixels = right_pixels = 0;
    recovered_left = recovered_right = 0;
    PpuSetExtraObjects(ppu, NULL, 0);
    const char *enabled = getenv("KDC_SPRITE_VIEW");
    if (enabled && !strcmp(enabled, "0")) extra = 0;
    PpuSetExtraObjectProvider(ppu, extra ? PrepareLine : NULL, (void *)ram);
}

void KdcResetSprites(Ppu *ppu)
{
    for (unsigned i = 0; i < 64; ++i) ++task_generation[i];
    memset(&building, 0, sizeof(building));
    memset(&displayed, 0, sizeof(displayed));
    begun = false;
    request_count = 0;
    projection_count = projection_next = 0;
    memset(task_anchors, 0, sizeof(task_anchors));
    pending_anchor_valid = false;
    if (ppu) KdcPrepareSprites(ppu, NULL, 0);
}

void KdcHideSpriteTasks(bool (*hides)(unsigned type)) { hides_task = hides; }

/* The native picture draws from OAM: move the same pieces out of it. */
void KdcHideSprites(Ppu *ppu, bool hud, bool ride, bool all)
{
    enum { FAR_AWAY = 2000 };
    hide_hud = hud;
    hide_ride = ride;
    hide_all = all;
    if ((!hud && !ride && !all && !hides_task) || displayed.invalid) return;
    for (unsigned i = 0; i < displayed.count; ++i) {
        const Piece *piece = &displayed.pieces[i];
        if (!Hidden(piece)) continue;
        const int x = piece->screen_x, y = piece->screen_y;
        for (unsigned slot = 0; slot < 128; ++slot) {
            const unsigned place = ppu->oam[slot * 2];
            const unsigned high = ppu->highOam[slot / 4] >> ((slot & 3) * 2) & 3;
            const int ox = (int)(place & 255) - (high & 1 ? 256 : 0), rows = (int)(place >> 8) - y;
            if (ppu->oam[slot * 2 + 1] == piece->attributes && ox == x && ((rows & 255) == 0 || (rows & 255) == 255))
                ppu->presentationObjShift[slot] = FAR_AWAY;
        }
    }
}

void KdcVisitOrbitSprites(const Ppu *ppu, const uint8_t *ram,
                         KdcOrbitSpriteVisitor visitor, void *context)
{
    if (!ppu || !ram || !visitor || displayed.invalid || !KdcHasCourseTerrain(ppu, ram)) return;
    int camera_x = KdcCourseScroll(ppu->hScroll[0], KdcReadWord(ram, SCREEN_LEFT));
    int camera_y = KdcCourseScroll(ppu->vScroll[0], KdcReadWord(ram, SCREEN_TOP));
    for (unsigned bucket = 0; bucket < 10; ++bucket) {
        for (unsigned i = 0; i < displayed.count; ++i) {
            const Piece *piece = &displayed.pieces[i];
            if (piece->bucket != bucket || Hidden(piece)) continue;
            const OrbitAnchor *anchor = &piece->anchor;
            KdcOrbitSprite sprite = {
                anchor->x, anchor->y, anchor->z,
                (int16_t)(piece->world_x - (anchor->world ? anchor->origin_x : camera_x)),
                (int16_t)(piece->world_y - (anchor->world ? anchor->origin_y : camera_y)),
                piece->attributes, piece->large, piece->bucket,
                anchor->world, anchor->unresolved, anchor->ground, false, anchor->source_pc,
                anchor->motion_id, piece->piece_id, piece->motion_x, piece->motion_y,
                piece->view, {0}, 0
            };
            visitor(&sprite, context);
        }
    }
}

bool KdcSceneSprites(KdcSceneSpriteVisitor visitor, void *context)
{
    if (displayed.invalid) return false;
    for (unsigned bucket = 0; bucket < 10; ++bucket)
        for (unsigned i = 0; i < displayed.count; ++i) {
            const Piece *piece = &displayed.pieces[i];
            if (piece->bucket != bucket || piece->actor >= displayed.actor_count) continue;
            const KdcScenePiece seen = {piece->screen_x, piece->screen_y, piece->attributes, piece->large != 0};
            visitor(&displayed.actors[piece->actor], piece->actor, &seen, context);
        }
    return true;
}

void KdcReportSprites(int frame)
{
    if (diagnostic)
        fprintf(diagnostic, "%d %u %u %u %u %u %u %u\n", frame, building.count,
                displayed.count, displayed.invalid, left_pixels, right_pixels,
                recovered_left, recovered_right);
    if (orbit_diagnostic) {
        for (unsigned i = 0; i < displayed.count; ++i) {
            const Piece *piece = &displayed.pieces[i];
            const OrbitAnchor *a = &piece->anchor;
            fprintf(orbit_diagnostic, "%d %u %06x %u %u %d %d %.6f %.6f %.6f %u %04x %d %d\n",
                    frame, i, a->source_pc, a->world, a->unresolved,
                    piece->world_x, piece->world_y, a->x, a->y, a->z,
                    a->ground, piece->attributes, a->origin_x, a->origin_y);
        }
    }
}
