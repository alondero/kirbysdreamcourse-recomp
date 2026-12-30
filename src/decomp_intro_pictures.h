/* The pictures of the two Kirbys in the introductions of the courses: upload lists in bank $86.
 *
 * Each list sends the tiles of one pose to the place that its Kirby has in VRAM: the first
 * Kirby to $7C00, the second (KIRBY_2) to $7E00. The layout of the task stays the same, so to
 * change the picture is to queue the next list. Lists with an effect (star, parasol, saucer,
 * fire) also or only fill the tiles behind it, from $7C50 on.
 *
 * The names say what the tiles show. They face to the right or to the front; the layout
 * mirrors them for a Kirby who faces left. Numbered pictures are the frames of one movement.
 * The numbers of the jumps are the places in the row of pictures of that direction; 7 is
 * the crouch at the landing. */
#ifndef DECOMP_INTRO_PICTURES_H
#define DECOMP_INTRO_PICTURES_H

enum {
    /* Standing. */
    KIRBY_STANDS_FRONT = 0xbf6b, KIRBY_STANDS_BACK_RIGHT = 0xbf74, KIRBY_STANDS_RIGHT = 0xbf7d,
    KIRBY_STANDS_BACK = 0xbf86, KIRBY_STANDS_FRONT_RIGHT = 0xbf8f,
    KIRBY_WIDE_EYES = 0xbf03, KIRBY_DIZZY_TILTED = 0xbf0c, KIRBY_DIZZY_SIDEWAYS = 0xbf15,
    KIRBY_DAZED = 0xbfb3,                   /* tilted, with crossed eyes */
    KIRBY_WAVES_ARMS_DOWN = 0xbfc4, KIRBY_WAVES_ARMS_UP = 0xbfd5,
    KIRBY_LIES_FLAT = 0xbfe6, KIRBY_GETS_UP = 0xbff7,
    KIRBY_ARMS_FORWARD = 0xc211,            /* turned away to the right */
    KIRBY_TIRED_1 = 0xc2c2, KIRBY_TIRED_2 = 0xc2cb, KIRBY_TIRED_3 = 0xc2d4,
    KIRBY_FLATTENED_1 = 0xc354, KIRBY_FLATTENED_2 = 0xc35d,

    /* Walking. Away is to the back right. */
    KIRBY_WALKS_LEFT_1 = 0xc21a, KIRBY_WALKS_LEFT_2 = 0xc223, KIRBY_WALKS_LEFT_3 = 0xc22c,
    KIRBY_WALKS_LEFT_4 = 0xc235,
    KIRBY_WALKS_AWAY_1 = 0xc259, KIRBY_WALKS_AWAY_2 = 0xc262, KIRBY_WALKS_AWAY_3 = 0xc26b,
    KIRBY_WALKS_AWAY_4 = 0xc274, KIRBY_WALKS_AWAY_5 = 0xc27d, KIRBY_WALKS_AWAY_6 = 0xc286,
    KIRBY_WALKS_AWAY_7 = 0xc28f,
    KIRBY_STEPS_FRONT_RIGHT_1 = 0xc432, KIRBY_STEPS_FRONT_RIGHT_2 = 0xc43b,

    /* As a ball. */
    KIRBY_BALL = 0xbf37, KIRBY_BALL_SQUASHED = 0xbf40,
    KIRBY_HURT_BALL_1 = 0xbf98, KIRBY_HURT_BALL_2 = 0xbfa1, KIRBY_HURT_BALL_3 = 0xbfaa,

    /* Jumping. The second set of the jump to the right shows the same frames. */
    KIRBY_JUMP_FRONT_1 = 0xc008, KIRBY_JUMP_FRONT_6 = 0xc019, KIRBY_JUMP_FRONT_7 = 0xbf49,
    KIRBY_JUMP_FRONT_RIGHT_1 = 0xc03b, KIRBY_JUMP_FRONT_RIGHT_2 = 0xc04c,
    KIRBY_JUMP_FRONT_RIGHT_3 = 0xc05d, KIRBY_JUMP_BACK_RIGHT_7 = 0xbf5a,
    KIRBY_JUMP_RIGHT_1 = 0xc06e, KIRBY_JUMP_RIGHT_2 = 0xc07f, KIRBY_JUMP_RIGHT_3 = 0xc090,
    KIRBY_JUMP_RIGHT_4 = 0xc0a1, KIRBY_JUMP_RIGHT_5 = 0xc0b2, KIRBY_JUMP_RIGHT_6 = 0xc0c3,
    KIRBY_JUMP_RIGHT_7 = 0xc0d4,
    KIRBY_JUMP_RIGHT_AGAIN_1 = 0xc0e5, KIRBY_JUMP_RIGHT_AGAIN_2 = 0xc0f6,
    KIRBY_JUMP_RIGHT_AGAIN_3 = 0xc107, KIRBY_JUMP_RIGHT_AGAIN_4 = 0xc118,
    KIRBY_JUMP_RIGHT_AGAIN_5 = 0xc129, KIRBY_JUMP_RIGHT_AGAIN_6 = 0xc13a,
    KIRBY_JUMP_RIGHT_AGAIN_7 = 0xc14b,

    /* On and off the star. */
    KIRBY_TUMBLES_1 = 0xbedf, KIRBY_TUMBLES_2 = 0xbee8, KIRBY_TUMBLES_3 = 0xbef1,
    KIRBY_ON_STAR = 0xbefa, KIRBY_STAR_AND_RIDER = 0xbf1e,

    /* Turning on the spot, from the front to the back, and the kick after it. */
    KIRBY_SPINS_1 = 0xc1b3, KIRBY_SPINS_2 = 0xc1c4, KIRBY_SPINS_3 = 0xc1d5,
    KIRBY_SPINS_4 = 0xc1e6, KIRBY_SPINS_5 = 0xc1f7, KIRBY_KICKS_STUCK = 0xc208,

    /* The parasol. */
    KIRBY_PARASOL_LIFTS = 0xc15c, KIRBY_PARASOL_FLOATS = 0xc16d, PARASOL_TILES_CLEAR = 0xc17e,
    PARASOL_OPEN_TILES = 0xc191, PARASOL_CLOSED_TILES = 0xc1a2,

    /* The UFO: the saucer with a face or without it, and with Kirby inside. */
    SAUCER_AND_FACE_TILES = 0xc298, SAUCER_TILES = 0xc2a8, KIRBY_IN_UFO = 0xc2b9,

    /* The tornado, and the turning Kirby inside when it slows down. */
    KIRBY_TORNADO_1 = 0xc2dd, KIRBY_TORNADO_2 = 0xc2ee, KIRBY_TWIRL_BACK = 0xc2ff,
    KIRBY_TWIRL_BACK_RIGHT = 0xc310, KIRBY_TWIRL_RIGHT = 0xc321,
    KIRBY_TWIRL_FRONT_RIGHT = 0xc332, KIRBY_TWIRL_FRONT = 0xc343,

    /* The fireball, in light and dark, from level to straight down in four steps. */
    FIREBALL_LEVEL_LIGHT = 0xc366, FIREBALL_LEVEL_DARK = 0xc377,
    FIREBALL_DOWN_1_LIGHT = 0xc3aa, FIREBALL_DOWN_1_DARK = 0xc3bb,
    FIREBALL_DOWN_2_LIGHT = 0xc388, FIREBALL_DOWN_2_DARK = 0xc399,
    FIREBALL_DOWN_3_LIGHT = 0xc3ee, FIREBALL_DOWN_3_DARK = 0xc3ff,
    FIREBALL_DOWN_4_LIGHT = 0xc3cc, FIREBALL_DOWN_4_DARK = 0xc3dd,
    FIREBALL_ROUND = 0xc410, FIREBALL_TRAIL_TILES = 0xc421,

    /* The second Kirby. */
    KIRBY_2_BALL = 0xda21, KIRBY_2_BALL_SQUASHED = 0xda2a,
    KIRBY_2_STANDS_FRONT = 0xda55, KIRBY_2_STANDS_BACK_RIGHT = 0xda5e,
    KIRBY_2_STANDS_RIGHT = 0xda67, KIRBY_2_STANDS_BACK = 0xda70,
    KIRBY_2_STANDS_FRONT_RIGHT = 0xda79,
    KIRBY_2_BURNS_1 = 0xda82, KIRBY_2_BURNS_2 = 0xda93,
    KIRBY_2_SHOCKED_1 = 0xdaa4, KIRBY_2_SHOCKED_2 = 0xdab5,
    KIRBY_2_HURT_BALL_1 = 0xdac6, KIRBY_2_HURT_BALL_2 = 0xdacf, KIRBY_2_HURT_BALL_3 = 0xdad8,
    KIRBY_2_JUMP_FRONT_1 = 0xdaf2, KIRBY_2_JUMP_FRONT_6 = 0xdb03, KIRBY_2_JUMP_FRONT_7 = 0xdb14,
    KIRBY_2_JUMP_FRONT_RIGHT_1 = 0xdb25, KIRBY_2_JUMP_FRONT_RIGHT_3 = 0xdb47,
    KIRBY_2_JUMP_FRONT_RIGHT_6 = 0xdb7a, KIRBY_2_JUMP_FRONT_RIGHT_7 = 0xdb8b,
    KIRBY_2_JUMP_BACK_RIGHT_1 = 0xdc13, KIRBY_2_JUMP_BACK_RIGHT_2 = 0xdc24,
    KIRBY_2_JUMP_BACK_RIGHT_3 = 0xdc35, KIRBY_2_JUMP_BACK_RIGHT_4 = 0xdc46,
    KIRBY_2_JUMP_BACK_RIGHT_5 = 0xdc57, KIRBY_2_JUMP_BACK_RIGHT_6 = 0xdc68,
    KIRBY_2_JUMP_BACK_RIGHT_7 = 0xdc79, KIRBY_2_KICKS = 0xdc93,
    KIRBY_2_WALKS_AWAY_2 = 0xdce4, KIRBY_2_WALKS_AWAY_3 = 0xdced, KIRBY_2_WALKS_AWAY_4 = 0xdcf6,
    KIRBY_2_WALKS_AWAY_5 = 0xdcff, KIRBY_2_WALKS_AWAY_6 = 0xdd08, KIRBY_2_WALKS_AWAY_7 = 0xdd11,
    KIRBY_2_TIRED_1 = 0xdd1a, KIRBY_2_TIRED_2 = 0xdd23, KIRBY_2_TIRED_3 = 0xdd2c,
    KIRBY_2_NEEDLES = 0xdddf, KIRBY_2_STONE = 0xddf0,
    KIRBY_2_TUMBLES_1 = 0xdee6, KIRBY_2_TUMBLES_2 = 0xdeef, KIRBY_2_TUMBLES_3 = 0xdef8,
    KIRBY_2_ON_STAR = 0xdf01, KIRBY_2_STAR_AND_RIDER = 0xdecd,

    /* The second Kirby as a wheel, by the direction in which it rolls. */
    KIRBY_2_WHEEL_RIGHT_1 = 0xde01, KIRBY_2_WHEEL_RIGHT_2 = 0xde12,
    KIRBY_2_WHEEL_RIGHT_3 = 0xde23, KIRBY_2_WHEEL_BACK_1 = 0xde34, KIRBY_2_WHEEL_BACK_2 = 0xde45,
    KIRBY_2_WHEEL_BACK_3 = 0xde56, KIRBY_2_WHEEL_LEFT_1 = 0xde67, KIRBY_2_WHEEL_LEFT_2 = 0xde78,
    KIRBY_2_WHEEL_LEFT_3 = 0xde89, KIRBY_2_WHEEL_BACK_RIGHT_1 = 0xde9a,
    KIRBY_2_WHEEL_BACK_RIGHT_2 = 0xdeab, KIRBY_2_WHEEL_BACK_RIGHT_3 = 0xdebc,
};

#endif
