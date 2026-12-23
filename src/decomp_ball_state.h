/* Memory names and small instruction sequences shared by the ball physics
 * (decomp_ball_physics.c), the obstacle collisions (decomp_obstacle.c) and the
 * special floors (decomp_special_floors.c). Names record observed use. */
#ifndef DECOMP_BALL_STATE_H
#define DECOMP_BALL_STATE_H

#include "decomp_65816.h"

enum {
    /* The ball's record. A step first copies $D9EC-$DA0B to $DA0C-$DA2B. */
    LOFT = 0xd9b6, ACTIVE_EFFECT = 0xd9c8,
    SPIN_X = 0xd9cc, SPIN_Y = 0xd9ce, SPINNING = 0xd9d0, FELL_OUT = 0xd9d2,
    VELOCITY_X = 0xd9d4, VELOCITY_Y = 0xd9d6, VELOCITY_Z = 0xd9d8,
    HEADING = 0xd9da, HEADING_HALF_STEP = 0xd9de, HEADING_STEP = 0xd9e0,
    LAST_HEADING = 0xd9e2,
    WALL_SIDE = 0xd9e4, EDGE_SIDE = 0xd9e6,      /* negative: none */
    FENCE_RESPONSE = 0xd9e8,
    AIRBORNE = 0xd9ec, IN_WATER = 0xd9ee,
    X_FRACTION = 0xd9f0, X_CELL = 0xd9f2, Y_FRACTION = 0xd9f4, Y_CELL = 0xd9f6,
    Z_FRACTION = 0xd9f8, Z_LEVEL = 0xd9fa,
    CELL = 0xd9fc, SHAPE = 0xd9fe, ELEVATION = 0xda00, ORIENTATION = 0xda02,
    SURFACE = 0xda04, FLOOR_FRACTION = 0xda06, FLOOR_LEVEL = 0xda08, FLOOR_KIND = 0xda0a,
    OLD_X_FRACTION = 0xda10, OLD_X_CELL = 0xda12,
    OLD_Y_FRACTION = 0xda14, OLD_Y_CELL = 0xda16,
    OLD_CELL = 0xda1c, OLD_SHAPE = 0xda1e, OLD_ELEVATION = 0xda20,
    OLD_ORIENTATION = 0xda22, OLD_SURFACE = 0xda24,
    OLD_FLOOR_FRACTION = 0xda26, OLD_FLOOR_LEVEL = 0xda28,
    DEFAULT_BOUNCE_SPEED = 0xda30, DEFAULT_BOUNCE_HEIGHT = 0xda32,
    GRAVITY = 0xda38, FRICTION = 0xda3a,
    BOUNCE_SPEED = 0xda3c, BOUNCE_HEIGHT = 0xda3e,
    WALL_RESTITUTION = 0xda40, WALL_RESTITUTION_Z = 0xda42,
    AIR_STEPS = 0xda48, HEIGHT_CHANGE = 0xda4c,
    LANDED = 0xda4e, HIT_WALL = 0xda50, HIT_EDGE = 0xda52, SPECIAL_FLOOR_EVENT = 0xda54,
    ROLL_MODE = 0xda76, ROLL_MODE_TIME = 0xda7a,
    EFFECT_5_REDUCED = 0xd762,

    CONTACT_SOUND = 0x6a6c,                      /* negative: none */
    LANDING_SOUND_OVERRIDE = 0x68f0,
    STOP_REASON = 0x6a6e, STOP_DISABLED = 0x6a70,
    STOP_HELD = 0x6a7c, STOP_PRESSED = 0x6a7e,
    FRICTION_RECORD = 0x6a72,
    CROSSING_ORDER = 0x6a74, MIDDLE_CELL = 0x6a76,
    CROSSING = 0x6a78,                           /* 0-7; negative: same cell */
    SEAM_STEPS = 0x6a7a,
    SPIN_MARKS = 0x6ac0,
    FLOOR_STATE = 0x69d8,                        /* 1 on ice */
    /* Latches per player: standing on a floor that acts once per visit. */
    PLAYER_ON_FLOOR = 0x6a68, PLAYER_ON_SKY_SWITCH = 0x6a36, PLAYER_ON_WARP = 0x6a42,

    PLAYER = 0x180b,                             /* word offset */
    PLAYER_POSE = 0xd7d4, PLAYER_SPIN_A = 0x6b54, PLAYER_SPIN_B = 0x6b58,
    PAD_HELD = 0x0067, PAD_PRESSED = 0x006b,
    TASK_PLAYER = 0x551c, TASK_WORD_A = 0x539c, TASK_WORD_B = 0x531c,
    COURSE_WIDTH = 0x8b92, COURSE_HEIGHT = 0x8b94,
    CELL_SHAPES = 0x6b90, CELL_ELEVATIONS = 0x7390, CELL_FENCES = 0x7b90,
    CELL_FLOOR_KINDS = 0x8390,
    PRODUCT = 0x389e, PRODUCT_MID = 0x389f, PRODUCT_HIGH = 0x38a0,
    WRMPYA = 0x4202, RDMPYL = 0x4216, M7A = 0x211b, M7B = 0x211c, MPYL = 0x2134, MPYM = 0x2135,
    HANDLER_ADDRESS = 0x1ebc,                    /* HANDLER, with D = $1E00 */

    FIRST_WALL_SURFACE = 9, WALL_SOUND = 4,

    /* Players, by word offset, and the turn. */
    PAD_BUTTONS = 0x005f, TWO_PLAYERS = 0x17ff, TURN_PLAYER = 0x1803, WAITING_PLAYER = 0x1807,
    PLAYER_INDEX = 0x1809, TURN_INDEX = 0x180d, OTHER_PLAYER = 0x180f, PLAYER_AT_KRACKO = 0x69c6,
    PLAYER_TOOK_FOE = 0x6a0c, PLAYER_STARS = 0x6a10, PLAYER_MISSES = 0xd76c, UFO_CONTACT = 0xd77a,
    PLAYER_REACTION = 0xd780, SAVED_SPINNING = 0xd842, PLAYER_ANIMATION = 0xd84a,
    PLAYER_ABILITY = 0xd852, PLAYER_EFFECT_TIMER = 0xd856, PLAYER_EFFECT = 0xd85a,
    PLAYER_ABILITY_TIMER = 0xd862, PLAYER_IN_WATER = 0xd872, SAVED_OBJECT_CONTACT = 0xd8a6,
    SAVED_X_FRACTION = 0xd8aa, SAVED_Y_FRACTION = 0xd8b2, SAVED_Z_FRACTION = 0xd8ba,
    SAVED_Z_LEVEL = 0xd8be, SAVED_CELL = 0xd8c2, SAVED_ELEVATION = 0xd8ca,
    SAVED_FLOOR_KIND = 0xd8de, SAVED_GRAVITY = 0xd932, SAVED_LAYER_A = 0xd95e,
    SAVED_CAMERA_X = 0xd972, SAVED_CAMERA_Y = 0xd97a, SAVED_LAYER_B = 0xd996,

    /* The ball's record, continued. */
    HIT_EFFECT_OBJECT = 0xd9c2, ABILITY = 0xd9c4, LAST_EFFECT = 0xd9c6, ABILITY_SPENT = 0xd9ca,
    OLD_Z_FRACTION = 0xda18, OLD_Z_LEVEL = 0xda1a, OLD_FLOOR_KIND = 0xda2a,
    WARP_HEADING_BASE = 0xda2c, SINKING = 0xda4a, BALL_LAYER = 0xda6a, BALL_PRIORITY = 0xda6c,
    BALL_PRIORITY_NEXT = 0xda70,

    /* Water, frozen or drained. */
    WATER_OFF = 0x69ca, WATER_DEPTH = 0x69cc, WATER_FRACTION = 0x69ce, WATER_LEVEL = 0x69d0,
    BED_FRACTION = 0x69d2, BED_LEVEL = 0x69d4, BED_SURFACE = 0x69d6, WATER_FROZEN = 0x69da,
    SKIPS_LEFT = 0x69dc,

    /* Foes, stars and the ability roulette. */
    FOE_OBJECTS = 0x69de, LAST_FOE_TASK = 0x69fe, LAST_FOE_KIND = 0x6a00, CUP_SCENE_TASK = 0x6a04,
    ROULETTE_RUNNING = 0x6a06, LAST_FOE_OBJECT = 0x6a0a,

    /* The other floors. */
    BOOST_TIMER = 0x699a, WARP_READY = 0x699c, LAST_BUMPER_SIDE = 0x6a18,
    PLAYER_VENT_EFFECT = 0x6a1a, PLAYER_IN_VENT = 0x6a1e, GORDO_CONTACT = 0x6a22,
    GORDO_MISSED_BY = 0x6a24, BELT_CARRIES = 0x6a28, SPINNERS_ON = 0x6a2a,
    ON_SPINNER_SWITCH = 0x6a2c, IS_NIGHT = 0x6a2e, SKY_CHANGE_STEP = 0x6a30,
    PLAYER_SKY_SWITCH = 0x6a32, SKY_SWITCH_USES = 0x6a3a, SKY_CHANGING = 0x6a3c,
    PLAYER_HIDDEN = 0x6a3e, WARPING = 0x6a48, PAUSED_TASKS = 0x6a4a, PAUSED_TASKS_TOP = 0x6a54,
    SHOT_ROLLS = 0x6ad8, GORDO_COUNT = 0xb6b8, GORDO_OBJECTS = 0xb6ba,

    /* The cup and its scene. */
    CUP_FLAG_TASK = 0x693c, CUP_X_FRACTION = 0x6b6c, CUP_X_CELL = 0x6b6e, CUP_Y_FRACTION = 0x6b70,
    CUP_Y_CELL = 0x6b72, CUP_Z_FRACTION = 0x6b74, CUP_Z_LEVEL = 0x6b76, CUP_BALL_TASK = 0x6b7c,
    CUP_DEPTH = 0x6b7e, SINK_FRACTION = 0x6b80, SINK_LEVEL = 0x6b82, HOLE_WINNER = 0x6b84,
    CUP_SHAPE = 0x6b86, CUP_SCENE_A = 0x6b88, CUP_SCENE_B = 0x6b8a, CUP_SCENE_C = 0x6b8c,
    CUP_SCENE_D = 0x6b8e,
    TEE_X = 0x6b64, TEE_Y = 0x6b66, TEE_LEVEL = 0x6b68, TEE_CELL = 0x6b6a,

    /* Aiming. */
    FIRST_MARKER_SCREEN_X = 0x6aaa, FIRST_MARKER_SCREEN_Y = 0x6aac, VIEW_ANGLE = 0x6abe,
    PREVIEW_KIND = 0x6ad6, EXTEND_DELAY = 0x6ada, PREVIEW_STALE = 0x6ae0,
    START_X_FRACTION = 0x6ae2, START_X = 0x6ae4, START_Y_FRACTION = 0x6ae6,
    START_Y = 0x6ae8, START_Z_FRACTION = 0x6aea, START_Z = 0x6aec, TRAIL_TIMER = 0x6af0,
    TRAIL_PHASE = 0x6af2, POWER_MAX = 0x6b3c, SPIN_SIDE = 0x6b50, SPIN_AHEAD = 0x6b52,
    AIM_ANGLE = 0xd9b4, CHOSEN_SPIN_SIDE = 0xd9b8, CHOSEN_SPIN_AHEAD = 0xd9ba,
    FINAL_BATTLE = 0xed07,

    /* Screen, camera and scene. */
    SCREEN_LEFT = 0x0086, SCREEN_TOP = 0x0088, FADE_BUSY = 0x00ab, ROM_CHECK = 0x3798,
    CAMERA_CENTER_X = 0x38ac, CAMERA_CENTER_Y = 0x38ae, SAVED_CENTER_X = 0x38b4,
    SAVED_CENTER_Y = 0x38b6, CAMERA_SPEED_X = 0x38c2, CAMERA_SPEED_Y = 0x38c6,
    SCENE_HOLD_C = 0x68f2, HUD_EVENT_CURSOR = 0x68f8, HUD_EVENTS = 0x68fa, SCENE_HOLD_B = 0x6976,
    WORLD_X_FRACTION = 0x6a80, WORLD_X = 0x6a82, WORLD_Y_FRACTION = 0x6a84, WORLD_Y = 0x6a86,
    SCENE_HOLD_A = 0x6a8c, CAMERA_ARRIVED = 0x6ab0, COURSE_PIXEL_HEIGHT = 0x8b9a,
    CAMERA_X_FRACTION = 0xda56, CAMERA_X = 0xda58, CAMERA_Y_FRACTION = 0xda5a, CAMERA_Y = 0xda5c,
    CAMERA_X_FRACTION_OLD = 0xda5e, CAMERA_X_OLD = 0xda60, CAMERA_Y_FRACTION_OLD = 0xda62,
    CAMERA_Y_OLD = 0xda64, CAMERA_GOAL_X = 0xecbb, CAMERA_GOAL_Y = 0xecbd,

    /* Course objects: a registry of 32 words per field, and the cells they are in. */
    CELL_OBJECT = 0xabb8, OBJECT_KIND = 0xb4b8, OBJECT_TASK = 0xb4f8, OBJECT_X = 0xb538,
    OBJECT_Y = 0xb578, OBJECT_Z_FRACTION = 0xb5b8, OBJECT_Z_LEVEL = 0xb5f8,

    /* Task records, by task slot. */
    TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c, TASK_WORD_E = 0x561c, TASK_WORD_F = 0x569c,
    TASK_WORD_G = 0x579c, TASK_X_FRACTION = 0x581c, TASK_X_CELL = 0x589c,
    TASK_Y_FRACTION = 0x591c, TASK_Y_CELL = 0x599c, TASK_Z_FRACTION = 0x5a1c,
    TASK_Z_LEVEL = 0x5a9c, TASK_HEIGHT = 0x5b1c, TASK_FRAME = 0x5d9c, TASK_PRIORITY = 0x5e9c,
    TASK_SCREEN_X = 0x5f1c, TASK_SCREEN_Y = 0x5f9c,

    /* Sprites of the two balls. */
    SPRITE_X_A = 0x091e, SPRITE_X_B = 0x0922, SPRITE_Y_A = 0x093e, SPRITE_Y_B = 0x0942,
    SPRITE_FRAME_A = 0x0b7e, SPRITE_FRAME_B = 0x0b82,
};

/* A = -A; EOR and INC. */
static inline void NegateA(CpuState *cpu, uint16_t pc) {
    EorImm(cpu, pc, 0xffff);
    IncA(cpu, (uint16_t)(pc + 0x03));
}
static inline void NegateIfMinus(CpuState *cpu, uint16_t pc) {
    if (!Bpl(cpu, pc)) NegateA(cpu, (uint16_t)(pc + 0x02));
}
/* The 32-bit value at direct-page address d, negated. */
static inline void NegateLong(CpuState *cpu, uint16_t pc, uint8_t d) {
    LdaDp(cpu, pc, (uint8_t)(d + 2));
    EorImm(cpu, (uint16_t)(pc + 0x02), 0xffff);
    StaDp(cpu, (uint16_t)(pc + 0x05), (uint8_t)(d + 2));
    LdaDp(cpu, (uint16_t)(pc + 0x07), d);
    EorImm(cpu, (uint16_t)(pc + 0x09), 0xffff);
    Clc(cpu, (uint16_t)(pc + 0x0c));
    AdcImm(cpu, (uint16_t)(pc + 0x0d), 1);
    StaDp(cpu, (uint16_t)(pc + 0x10), d);
    LdaDp(cpu, (uint16_t)(pc + 0x12), (uint8_t)(d + 2));
    AdcImm(cpu, (uint16_t)(pc + 0x14), 0);
    StaDp(cpu, (uint16_t)(pc + 0x17), (uint8_t)(d + 2));
}
/* Flags of the 32-bit comparison of A and B, high words first: carry set if A >= B. */
static inline void CompareLong(CpuState *cpu, uint16_t pc, uint16_t a_high, uint16_t b_high,
                               uint16_t a_low, uint16_t b_low) {
    LdaAbs(cpu, pc, a_high);
    CmpAbs(cpu, (uint16_t)(pc + 0x03), b_high);
    if (!Bne(cpu, (uint16_t)(pc + 0x06))) {
        LdaAbs(cpu, (uint16_t)(pc + 0x08), a_low);
        CmpAbs(cpu, (uint16_t)(pc + 0x0b), b_low);
    }
}
/* Carry set: the ball is at the floor or below it. */
static inline void CompareFloorToBall(CpuState *cpu, uint16_t pc) {
    CompareLong(cpu, pc, FLOOR_LEVEL, Z_LEVEL, FLOOR_FRACTION, Z_FRACTION);
}
/* Whether the ball is in the given part of its cell, limits as fractions. */
static inline bool WithinCell(CpuState *cpu, uint16_t pc, uint16_t x_low, uint16_t x_high,
                              uint16_t y_low, uint16_t y_high) {
    LdaAbs(cpu, pc, X_FRACTION);
    CmpImm(cpu, (uint16_t)(pc + 0x03), x_low);
    if (Bcc(cpu, (uint16_t)(pc + 0x06))) return false;
    CmpImm(cpu, (uint16_t)(pc + 0x08), x_high);
    if (Bcs(cpu, (uint16_t)(pc + 0x0b))) return false;
    LdaAbs(cpu, (uint16_t)(pc + 0x0d), Y_FRACTION);
    CmpImm(cpu, (uint16_t)(pc + 0x10), y_low);
    if (Bcc(cpu, (uint16_t)(pc + 0x13))) return false;
    CmpImm(cpu, (uint16_t)(pc + 0x15), y_high);
    return !Bcs(cpu, (uint16_t)(pc + 0x18));
}
static inline void StopSpin(CpuState *cpu, uint16_t pc) {
    StzAbs(cpu, pc, SPIN_X);
    StzAbs(cpu, (uint16_t)(pc + 0x03), SPIN_Y);
    StzAbs(cpu, (uint16_t)(pc + 0x06), SPINNING);
}
/* X = registry offset of the object in the ball's cell. */
static inline void LoadCellObject(CpuState *cpu, uint16_t pc) {
    LdxAbs(cpu, pc, CELL);
    LdaAbsX(cpu, (uint16_t)(pc + 0x03), CELL_OBJECT);
    AndImm(cpu, (uint16_t)(pc + 0x06), 0x00ff);
    Tax(cpu, (uint16_t)(pc + 0x09));
}

#endif
