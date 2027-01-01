/* The numbers of abilities, reactions and poses. No code: the solid shapes use them as well. */
#ifndef DECOMP_ABILITY_NAMES_H
#define DECOMP_ABILITY_NAMES_H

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
    POSE_HIDDEN = 0x00, POSE_READY = 0x03, POSE_ROLLS_UP = 0x06, POSE_UNROLLS = 0x07, POSE_ACTIVATING = 0x08,
    POSE_TIRED = 0x0b,
    POSE_BOUNCING = 0x0d, POSE_ROLLING = 0x0e, POSE_ROLLING_SPIN_MORE = 0x0f, POSE_ROLLING_SPIN = 0x10,
    POSE_IN_WATER = 0x13, POSE_STONE = 0x14, POSE_FIREBALL = 0x15, POSE_NEEDLE = 0x16,
    POSE_HI_JUMP = 0x18, POSE_HI_JUMP_FALLS = 0x19, POSE_WHEEL = 0x1a, POSE_WHEEL_AIR = 0x1b,
    POSE_WHEEL_CRASH = 0x1c, POSE_PARASOL = 0x1d, POSE_TORNADO = 0x20, POSE_TORNADO_ENDS = 0x23,
    POSE_FREEZE = 0x24, POSE_UFO = 0x25, POSE_UFO_LEAVES = 0x26, POSE_UFO_CRASH = 0x27,
    POSE_BLOWN = 0x28, POSE_BLOWN_DOWN = 0x29, POSE_WHIRLED = 0x2a, POSE_RUN_OVER = 0x2b,
    POSE_FROZEN = 0x2c, POSE_THAWING = 0x2d, POSE_FLATTENED = 0x2e, POSE_FLAT_JUMP = 0x2f,
    POSE_FLAT_LAND = 0x30, POSE_KNOCKED = 0x31, POSE_ICED_IN = 0x32,
};

#endif
