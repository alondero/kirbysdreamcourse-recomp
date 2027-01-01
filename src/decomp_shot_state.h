/* Names of abilities, poses and tasks shared by the units that run a course and its shots:
 * decomp_course_entry.c, decomp_course_objects.c, decomp_shot.c, decomp_abilities.c and
 * decomp_reactions.c.
 * The memory they share is in decomp_scene_memory.h. */
#ifndef DECOMP_SHOT_STATE_H
#define DECOMP_SHOT_STATE_H

#include "decomp_ability_names.h"
#include "decomp_ball_state.h"
#include "decomp_scene_ops.h"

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

#endif
