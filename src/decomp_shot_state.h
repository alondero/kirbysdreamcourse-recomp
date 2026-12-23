/* Memory names shared by the units that run a course and its shots: decomp_course_entry.c,
 * decomp_course_objects.c, decomp_shot.c, decomp_abilities.c and decomp_reactions.c.
 * They add to decomp_ball_state.h. A word "per player" has player 2's copy two bytes on. */
#ifndef DECOMP_SHOT_STATE_H
#define DECOMP_SHOT_STATE_H

#include "decomp_ball_state.h"
#include "decomp_scene_ops.h"

enum {
    /* A shot. */
    TURN = 0x1801, WAITING_INDEX = 0x1805,                      /* index of the player who does not shoot */
    CAMERA_OFFSET_X = 0x38c6, CAMERA_OFFSET_Y = 0x38c8,
    SHOT_STARTED = 0x6ac0, POWER = 0x6b3a,
    SHOT_CAMERA_X = 0x6b44, SHOT_CAMERA_Y = 0x6b46,
    STOPPED = 0xd9be,                            /* the ball has been slow for 30 frames */
    PLAYER_STOPPED = 0xd842,                     /* per player */
    SHOT_CUT_SHORT = 0xd74a,                     /* a boss ended the shot */
    LAST_SCENE_BUSY = 0x68f4,
    SHOT_NUMBER = 0xd9b2, PLAYER_SHOT_NUMBER = 0xd82a,
    PLAYER_ENERGY = 0xd7f0, LIVES = 0xd7f4,
    BALL_OCCLUSION = 0xda74, PLAYER_OCCLUSION = 0xd96a,

    /* The saved half of the ball's record, per player; decomp_player_state.c copies it. */
    PLAYER_AIM = 0xd82e, PLAYER_LOFT = 0xd832, PLAYER_SPIN_SIDE = 0xd836, PLAYER_SPIN_AHEAD = 0xd83a,
    PLAYER_FELL_OUT = 0xd876,
    PLAYER_VELOCITY_X = 0xd87a, PLAYER_VELOCITY_Y = 0xd87e, PLAYER_VELOCITY_Z = 0xd882,
    PLAYER_SPINNING = 0xd86e, PLAYER_HEADING = 0xd886, PLAYER_AIRBORNE = 0xd8a6,
    PLAYER_X_FRACTION = 0xd8aa, PLAYER_X_CELL = 0xd8ae, PLAYER_Y_FRACTION = 0xd8b2,
    PLAYER_Y_CELL = 0xd8b6, PLAYER_Z_FRACTION = 0xd8ba, PLAYER_Z_LEVEL = 0xd8be,
    PLAYER_BOUNCE_SPEED = 0xd922, PLAYER_BOUNCE_HEIGHT = 0xd926, PLAYER_FRICTION = 0xd92e,
    PLAYER_GRAVITY = 0xd932, PLAYER_SINKING = 0xd956,
    PLAYER_LAYER = 0xd95e, PLAYER_PRIORITY = 0xd962,
    PLAYER_VIEW_X = 0xd972, PLAYER_VIEW_Y = 0xd97a,
    PLAYER_ROLL_MODE = 0xd9a6,

    /* Two balls that touch. */
    BALLS_TOUCH = 0xd746,                        /* latched until they are apart */
    CONTACTS_OFF = 0xd768,                       /* a flattened or run-over ball lies there */
    BALL_CONTACT = 0xd76a, CONTACTS_LEFT = 0xd74c,

    /* Pictures of a ball: $87:AB24 uploads the image and mirrors by the other word. */
    PLAYER_MIRROR = 0xd75a, PLAYER_IMAGE = 0xd75e,

    /* Work words of the ability that is active. Each ability uses them its own way. */
    ABILITY_TIME = 0xd762, WHEEL_VELOCITY_X = 0xd764, WHEEL_VELOCITY_Y = 0xd766,
    ABILITY_STEP = 0xd770, ABILITY_PUSH_X = 0xd772, ABILITY_PUSH_Y = 0xd774,
    ABILITY_COUNT = 0xd776, ABILITY_PHASE = 0xd778,

    /* Reactions, per player except the first. */
    FLAT_STEP = 0xd77e, REACTION_TIME = 0xd784, REACTION_LANDED = 0xd788,
    REACTION_NUMBER = 0xd78c, FLAT_FACING = 0xd790, IN_ICE_BLOCK = 0xd79a,

    OLD_AIRBORNE = 0xda0c, OLD_IN_WATER = 0xda0e, ROLL_MODE_WAIT = 0xda78,
    SAND_CLOUD_ENDS = 0x693e,

    SPRITE_BUCKET = 0x0b1e, SHADOW_BUCKET = 0x0b22,

    /* The course. */
    LAST_SKY = 0x6a56,
    CELL_COUNT = 0x8b90, MAP_ID = 0xabb2, MAP_WORD = 0xabb4, MAP_LONG = 0xabb6,
};

/* PLAYER_ABILITY, ABILITY, LAST_EFFECT, ACTIVE_EFFECT and PLAYER_EFFECT. The reactions
 * are named after the abilities that cause them ($80:DF29). */
enum {
    NO_EFFECT, STONE, PARASOL, FIREBALL, NEEDLE, TORNADO, WHEEL, SPARK, HI_JUMP, FREEZE, UFO,
    ABILITY_COUNT_ALL,
    BURNT = 12, WHIRLED, RUN_OVER, SHOCKED, FROZEN, FLATTENED, REACTION_UNUSED,
    FLUNG,                           /* by a foe; PLAYER_REACTION asks for it */
    KNOCKED,                         /* by a ball without an ability */
    ICED_IN,                         /* the water around the ball froze */
};

/* PLAYER_POSE: which animation the ball's task plays. Named after what sets it. */
enum {
    POSE_HIDDEN = 0x00, POSE_READY = 0x03, POSE_GETTING_UP = 0x06, POSE_ACTIVATING = 0x08,
    POSE_BOUNCING = 0x0d, POSE_ROLLING = 0x0e, POSE_ROLLING_SPIN_MORE = 0x0f, POSE_ROLLING_SPIN = 0x10,
    POSE_IN_WATER = 0x13, POSE_STONE = 0x14, POSE_FIREBALL = 0x15, POSE_NEEDLE = 0x16,
    POSE_HI_JUMP = 0x18, POSE_HI_JUMP_FALLS = 0x19, POSE_WHEEL = 0x1a, POSE_WHEEL_AIR = 0x1b,
    POSE_WHEEL_CRASH = 0x1c, POSE_PARASOL = 0x1d, POSE_TORNADO = 0x20, POSE_TORNADO_ENDS = 0x23,
    POSE_FREEZE = 0x24, POSE_UFO = 0x25, POSE_UFO_LEAVES = 0x26, POSE_UFO_CRASH = 0x27,
    POSE_BLOWN = 0x28, POSE_BLOWN_DOWN = 0x29, POSE_WHIRLED = 0x2a, POSE_RUN_OVER = 0x2b,
    POSE_FROZEN = 0x2c, POSE_THAWING = 0x2d, POSE_FLATTENED = 0x2e, POSE_FLAT_JUMP = 0x2f,
    POSE_FLAT_LAND = 0x30, POSE_KNOCKED = 0x31, POSE_ICED_IN = 0x32,
};

/* Task types that show something. Named after when they appear. */
enum {
    TASK_ABILITY_STAR = 0x15, TASK_FULL_POWER = 0x16, TASK_SHOT_PUFF = 0x19, TASK_FREEZE_RAY = 0x1b,
    TASK_STONE_LANDS = 0x1c, TASK_LANDING_STARS = 0x1d, TASK_LANDING_PUFF = 0x1e,
    TASK_FIRE_SPARK = 0x20, TASK_TORNADO_A = 0x21, TASK_TORNADO_B = 0x22, TASK_JUMP_STAR = 0x23,
    TASK_SPARK_A = 0x24, TASK_SPARK_B = 0x25, TASK_SPARK_C = 0x26, TASK_TAKE_OFF = 0x28,
    TASK_SAND_CLOUD = 0x2a, TASK_SAND_SPLASH = 0x2c, TASK_BALLS_CLASH = 0x2e,
    TASK_UFO_BEAM = 0x31, TASK_UFO_LIGHT = 0x32, TASK_PARASOL_OPENS = 0x33, TASK_STONE_FALLS = 0x34,
    TASK_ICE_LANDING = 0x41, TASK_ICE_TRAIL = 0x42, TASK_CLASH_SPLASH = 0x44,
    TASK_SHOT_TRAIL = 0x7c, TASK_BRAKE_PUFF = 0x78, TASK_LAST_BREATH = 0xbe,
};

/* Services of the frame, screen and task code. */
#define FRAME_STEP 0x808f5bu             /* menus: input and display, no tasks of a course */
#define FRAME_WAIT 0x808f78u
#define WAIT_FRAMES 0x808fb6u            /* A frames */
#define FADE_IN 0x808fc2u
#define FADE_IN_WAIT 0x808fc8u
#define FADE_OUT_MENU 0x808fd8u
#define FADE_OUT 0x808ffeu
#define FRAME_WAIT_LONG 0x80845fu
#define CONTEXT_SAVE 0x80841au
#define LONG_JUMP 0x80843eu
#define STREAM_DECODE 0x809f18u
#define UPLOAD_LIST 0x808696u
#define SOUND_SILENCE 0x80b5d6u
#define VOLUME_FULL 0x80b5f1u
#define COURSE_MUSIC 0x80c967u
#define TILEMAP_DRAW_ALL 0x80bb8bu
#define SCENERY_LOAD 0x80cc81u           /* A = set */
#define GRAPHICS_LOAD 0x80ce45u          /* A = set */
#define PALETTE_LOAD 0x80d2feu           /* A = set */
#define SWITCH_TILES 0x80d7b5u           /* A = 0 sun and moon, 1 spinners, 2 water */
#define SKY_PALETTE 0x80d82bu            /* A = 0 day, 1 night */
#define TASK_CREATE 0x80dfbau
#define TASK_CREATE_WORLD 0x80e4f2u
#define TASK_CREATE_WORLD_FLIPPED 0x80e4b6u
#define TASK_CREATE_SCREEN 0x80e526u
#define ENERGY_LOSS 0x83abc5u            /* A = word offset of the player */
#define STATUS_BAR_TEXT 0x83ae80u
#define STATUS_SHOW 0x83aeebu

/* Arithmetic. */
#define MULTIPLY_SIGNED_BY_BYTE 0x80a342u
#define MULTIPLY_MIXED 0x80a367u
#define MULTIPLY_SIGNED 0x80a378u
#define COSINE 0x80a4b3u
#define SINE 0x80a4bau
#define DIRECTION 0x80a4c1u
#define FIXED_MULTIPLY 0x8197a9u
#define WORLD_TO_SCREEN 0x81a4c6u

/* Gravity of an ordinary ball, and by ABILITY; 16-bit fractions, negative. */
#define ROLLING_GRAVITY 0x80db6du
#define EFFECT_GRAVITY 0x80dc1du

#define PLAYER_STATE_LOAD 0x82efcfu
#define PLAYER_STATE_STORE 0x82f15fu
#define CAMERA_EASE 0x81ba8au

#endif
