/* Memory names shared by the units that run a course and its shots: decomp_course_entry.c,
 * decomp_course_objects.c, decomp_shot.c, decomp_abilities.c and decomp_reactions.c.
 * They add to decomp_ball_state.h. A word "per player" has player 2's copy two bytes on. */
#ifndef DECOMP_SHOT_STATE_H
#define DECOMP_SHOT_STATE_H

#include "decomp_ball_state.h"
#include "decomp_scene_ops.h"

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
    TASK_STONE_LANDS = 0x1c, TASK_COOL_DOWN = 0x1d, TASK_LANDING_PUFF = 0x1e,
    TASK_FIRE_SPARK = 0x20, TASK_TORNADO_A = 0x21, TASK_TORNADO_B = 0x22, TASK_JUMP_STAR = 0x23,
    TASK_SPARK_A = 0x24, TASK_SPARK_B = 0x25, TASK_SPARK_C = 0x26, TASK_TAKE_OFF = 0x28,
    TASK_SAND_CLOUD = 0x2a, TASK_SAND_SPLASH = 0x2c, TASK_BALLS_CLASH = 0x2e,
    TASK_UFO = 0x31, TASK_UFO_LIGHT = 0x32, TASK_PARASOL_OPENS = 0x33, TASK_PARASOL_LOOSE = 0x34,
    TASK_ICE_LANDING = 0x41, TASK_ICE_TRAIL = 0x42, TASK_CLASH_SPLASH = 0x44,
    TASK_SHOT_TRAIL = 0x7c, TASK_BRAKE_PUFF = 0x78, TASK_LAST_BREATH = 0xbe,
};

/* Services of the frame, screen and task code. */

/* Arithmetic. */

/* Gravity of an ordinary ball, and by ABILITY; 16-bit fractions, negative. */


#endif
