/* The first Kirby in the introductions of two-player courses: $86:DF13-$86:F16C.
 *
 * His scenes for COURSE 16-19 and the helpers that make their Gordos, flames and lightning.
 * Each scene starts the second Kirby (src/decomp_intro_versus_second.c) and says when the
 * introduction is done, except where the second one ends it.
 *
 * docs/course-introduction.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"
#include "decomp_intro_pictures.h"

enum {
    /* Memory and tables. */
    COLORS_BACK_ONE = 0x86e8b6,             /* the six steps of IntroKirby1ColorsFade */

    /* Words of the first Kirby. */
    ABILITY_ENDS = TASK_WORD_C,             /* IntroAbilityUpdate */
    FLAMES_END = TASK_WORD_D, SCREEN_MOTION = TASK_WORD_H,  /* for the scroller */
    KRACKO_SIGNAL = TASK_WORD_D,            /* 1: Kracko strikes, and clears it */
    STRIKE_TIME = TASK_WORD_C,              /* frames to the next strike */
    FADE_STEP = TASK_WORD_A, FADE_TIME = TASK_WORD_C,
    HEIGHT_UP = TASK_WORD_I, HEIGHT_DOWN = TASK_WORD_E, /* while he is stuck and kicks */

    /* Words of the tasks that he makes. */
    KIRBY_TASK = TASK_WORD_B, RIDE_STAR = TASK_WORD_B,
    WHISPY_REACTION = TASK_WORD_A, WHISPY_REACTION_DELAY = TASK_WORD_C,
    GORDO_PATH = TASK_WORD_A, GORDO_FRAMES_LEFT = TASK_WORD_A, GORDO_STEP = TASK_WORD_H,
    GORDO_MAKER = TASK_WORD_B, KRACKO_OWNER = TASK_WORD_B,
    SCROLL_X_FRACTION = TASK_WORD_A, SCROLL_X = TASK_WORD_D, SCROLL_Y_FRACTION = TASK_WORD_C,
    SCROLL_Y = TASK_WORD_H, SCROLL_OWNER = TASK_WORD_B,
    FLAME_DELAY = TASK_WORD_B, FLAME_KIRBY = TASK_WORD_H, FLAME_ON_BALL = TASK_WORD_I,
    FLAME_PLAYER = TASK_WORD_D, COOL_DOWN_PLAYER = TASK_WORD_B,
    PARTICLE_TYPE = TASK_WORD_H, PARTICLE_PAUSE = TASK_WORD_D,

    /* Words of a foe and of the star that it becomes (src/decomp_course_foes.c). */
    FOE_HIT_BY = TASK_WORD_A, FOE_WAS_HIT = TASK_WORD_E, STAR_LEVEL = TASK_WORD_F,
    STAR_LEVEL_TIME = TASK_WORD_J, STAR_PICTURE_TIME = TASK_WORD_G, STAR_SPIN = TASK_CLONE_PARENT,

    /* Values. */
    TASK_COOL_DOWN = 0x1d, TASK_LANDING_PUFF = 0x1e, TASK_IMPACT_STAR = 0x30,
    TASK_STAR_FLICKER = 0x82, TASK_STAR_SPARK = 0x84, TASK_STAR_TRAIL = 0xc0,
    TASK_INTRO_RIDER = 0xc6, TASK_INTRO_SCROLLER = 0xca, TASK_INTRO_KRACKO = 0xcb,
    TASK_INTRO_TURNING_GORDO = 0xcd, TASK_INTRO_WHISPY = 0xce, TASK_INTRO_DIZZY_STARS = 0xcf,
    TASK_INTRO_GORDO = 0xd0, TASK_INTRO_KIRBY_2 = 0xd5, TASK_INTRO_FLAME = 0xd6,
    SCREEN_STOPS = 0, SCREEN_SCROLLS = 2, GORDO_WITHOUT_END = 0xffff, STRIKE_PERIOD = 0xaa,
    FASTER_UP = 0xf000,                     /* a sixteenth of a pixel per frame, with $FFFF */
    SLEEP_LONG = 0x7fff, BALL_ONE_COLOR = 0x82,
    HOTTEST_COLORS_ONE = 0xc7be,            /* dark red, the first step of the fade back */
    FIREBALL_COLORS = 0xc7b2,
    KRACKO_PALETTE_VERSUS = 0xb4f9,         /* list for CopyCoursePalette */
    KRACKO_TILES_VERSUS = 0xb4bf,           /* upload list in bank $86 */
    LAYOUTS_CHARACTER = 0x9295, STARS = 0xb2c3, STARS_SMALL = 0xb2dd, STAR_RISING = 0xb305,
    LAYOUTS_LAST_BREATH = 0xb327, LAYOUTS_WHISPY = 0xcc1d, LAYOUTS_TURNING_GORDO_LEFT = 0xcc47,
    LAYOUTS_TURNING_GORDO_RIGHT = 0xcc5f,
};

static RecompReturn IntroGordosCreate(CpuState *cpu);
static RecompReturn IntroFlamesCreate(CpuState *cpu);

/* $86:DF13: Y = Kirby. Two-player course 3, with Kracko: Kirby spins on the spot, runs, is
 * hit by lightning, bounces into the cup and comes back on the star of the winner. The
 * second Kirby ends this scene. */
static RecompReturn IntroVersus3Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The second Kirby. */
    LdaImm(cpu, 0xdf13, TASK_INTRO_KIRBY_2);
    GUEST_CALL(JslGuest(cpu, 0xdf16, AT(KdcHleTaskCreateScreen)));
    /* The tiles and colors of Kracko. */
    GUEST_CALL(QueueUpload(cpu, 0xdf1a, KRACKO_TILES_VERSUS));
    LdaImm(cpu, 0xdf21, KRACKO_PALETTE_VERSUS);
    GUEST_CALL(JslBody(cpu, 0xdf24, CopyCoursePalette));
    /* Kracko, and the counter that makes him strike. */
    LdxImm(cpu, 0xdf28, 0xb8);
    LdyImm(cpu, 0xdf2b, 0x67);
    LdaImm(cpu, 0xdf2e, TASK_INTRO_KRACKO);
    GUEST_CALL(JslGuest(cpu, 0xdf31, AT(KdcHleTaskCreateWorld)));
    LdaDp(cpu, 0xdf35, DP_TASK);
    StaAbsY(cpu, 0xdf37, KRACKO_OWNER);
    Tay(cpu, 0xdf3a);
    SetAbsY(cpu, 0xdf3b, STRIKE_TIME, STRIKE_PERIOD);
    SetTaskUpdate(cpu, 0xdf41, AT(IntroKrackoSignal));
    /* Kirby stands and looks around. */
    TASK_PLACE(0xdf4d, 0x78, 0x90);
    SetAbsY(cpu, 0xdf54, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xdf5a, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xdf61, DP_TASK);
    SLEEP(0xdf63, 15);
    GUEST_CALL(QueueUpload(cpu, 0xdf6a, KIRBY_STANDS_BACK));
    SLEEP(0xdf71, 7);
    SetAbsY(cpu, 0xdf78, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xdf7e, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xdf85, DP_TASK);
    SLEEP(0xdf87, 15);
    SetAbsY(cpu, 0xdf8e, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xdf94, KIRBY_STANDS_BACK));
    LdyDp(cpu, 0xdf9b, DP_TASK);
    SLEEP(0xdf9d, 15);
    /* One step up. */
    TASK_MOVE(0xdfa4, 0x40, 0, 1, 0);
    GUEST_CALL(QueueUpload(cpu, 0xdfad, KIRBY_BALL));
    SLEEP(0xdfb4, 11);
    TASK_MOVE(0xdfbb, 0, 0, 0, 0);
    for (;;) {
        /* He turns on the spot: eight pictures, four times. */
        SetAbsY(cpu, 0xdfc4, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xdfca, KIRBY_SPINS_5));
        SLEEP(0xdfd1, 1);
        GUEST_CALL(QueueUpload(cpu, 0xdfd8, KIRBY_SPINS_4));
        SLEEP(0xdfdf, 1);
        GUEST_CALL(QueueUpload(cpu, 0xdfe6, KIRBY_SPINS_3));
        SLEEP(0xdfed, 1);
        GUEST_CALL(QueueUpload(cpu, 0xdff4, KIRBY_SPINS_2));
        SLEEP(0xdffb, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe002, KIRBY_SPINS_1));
        SLEEP(0xe009, 1);
        SetAbsY(cpu, 0xe010, TASK_ANIMATION, 7);
        GUEST_CALL(QueueUpload(cpu, 0xe016, KIRBY_SPINS_2));
        SLEEP(0xe01d, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe024, KIRBY_SPINS_3));
        SLEEP(0xe02b, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe032, KIRBY_SPINS_4));
        SLEEP(0xe039, 1);
        LdaAbsY(cpu, 0xe040, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe043)) SetAbsY(cpu, 0xe045, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xe04b, TASK_LOOPS_A);
        if (Beq(cpu, 0xe04f)) break;
        JmpAbs(cpu, 0xe051);
    }
    /* He stops. */
    SetAbsY(cpu, 0xe054, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe05a, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xe061, DP_TASK);
    SLEEP(0xe063, 45);
    /* He runs to the upper right. */
    TASK_DRIFT(0xe06a, 0x100, -0xc0);
    GUEST_CALL(QueueUpload(cpu, 0xe071, KIRBY_WALKS_AWAY_2));
    SLEEP(0xe078, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe07f, KIRBY_WALKS_AWAY_3));
    SLEEP(0xe086, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe08d, KIRBY_WALKS_AWAY_4));
    SLEEP(0xe094, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe09b, KIRBY_WALKS_AWAY_5));
    SLEEP(0xe0a2, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0a9, KIRBY_WALKS_AWAY_6));
    SLEEP(0xe0b0, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0b7, KIRBY_WALKS_AWAY_7));
    SLEEP(0xe0be, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0c5, KIRBY_WALKS_AWAY_2));
    SLEEP(0xe0cc, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0d3, KIRBY_WALKS_AWAY_3));
    SLEEP(0xe0da, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0e1, KIRBY_WALKS_AWAY_4));
    SLEEP(0xe0e8, 3);
    /* He stops, turns and looks around. */
    TASK_DRIFT(0xe0ef, 0, 0);
    SetAbsY(cpu, 0xe0f6, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe0fc, KIRBY_STANDS_BACK_RIGHT));
    SLEEP(0xe103, 3);
    SetAbsY(cpu, 0xe10a, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe110, KIRBY_STANDS_RIGHT));
    SLEEP(0xe117, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe11e, KIRBY_STANDS_FRONT_RIGHT));
    LdyDp(cpu, 0xe125, DP_TASK);
    SLEEP(0xe127, 15);
    GUEST_CALL(QueueUpload(cpu, 0xe12e, KIRBY_STANDS_FRONT));
    SLEEP(0xe135, 3);
    SetAbsY(cpu, 0xe13c, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe142, KIRBY_STANDS_FRONT_RIGHT));
    SLEEP(0xe149, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe150, KIRBY_STANDS_RIGHT));
    SLEEP(0xe157, 5);
    SetAbsY(cpu, 0xe15e, TASK_ANIMATION, 0);
    /* He rolls back to the left. */
    TASK_MOVE(0xe164, 0x86, 0, 2, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe16d, KIRBY_BALL));
    LdyDp(cpu, 0xe174, DP_TASK);
    SLEEP(0xe176, 15);
    /* He is hit and thrown up, with the star of a hit. */
    TASK_MOVE_PULLED(0xe17d, 0x48, 0, 2, 0, 0xc0, 0x13);
    LdaImm(cpu, 0xe189, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xe18c, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xe190, TASK_PLAYER, 0);
    StzAbs(cpu, 0xe196, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xe199, DP_TASK);
    LdaAbsX(cpu, 0xe19b, TASK_SCREEN_Y);
    SubImm(cpu, 0xe19e, 8);
    StaAbsY(cpu, 0xe1a2, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xe1a5, TASK_SCREEN_X);
    StaAbsY(cpu, 0xe1a8, TASK_SCREEN_X);
    Txy(cpu, 0xe1ab);
    /* In front of the others while he rolls. */
    LdaAbsY(cpu, 0xe1ac, TASK_SPRITE_BUCKET);
    IncA(cpu, 0xe1af);
    StaAbsY(cpu, 0xe1b0, TASK_SPRITE_BUCKET);
    GUEST_CALL(QueueUpload(cpu, 0xe1b3, KIRBY_HURT_BALL_1));
    LdyDp(cpu, 0xe1ba, DP_TASK);
    SLEEP(0xe1bc, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xe1c3, KIRBY_HURT_BALL_2));
        SLEEP(0xe1ca, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe1d1, KIRBY_HURT_BALL_3));
        SLEEP(0xe1d8, 1);
        LdaAbsY(cpu, 0xe1df, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe1e2)) SetAbsY(cpu, 0xe1e4, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xe1ea, TASK_LOOPS_A);
        if (Beq(cpu, 0xe1ee)) break;
        JmpAbs(cpu, 0xe1f0);
    }
    /* Two bounces. */
    TASK_HALT(0xe1f3);
    GUEST_CALL(QueueUpload(cpu, 0xe1f6, KIRBY_BALL_SQUASHED));
    SLEEP(0xe1fd, 4);
    GUEST_CALL(QueueUpload(cpu, 0xe204, KIRBY_BALL));
    SLEEP(0xe20b, 0);
    TASK_MOVE_PULLED(0xe212, 0x46, 0, 2, 0, 0xc0, 0x18);
    SLEEP(0xe21e, 47);
    TASK_HALT(0xe225);
    GUEST_CALL(QueueUpload(cpu, 0xe228, KIRBY_BALL_SQUASHED));
    SLEEP(0xe22f, 5);
    GUEST_CALL(QueueUpload(cpu, 0xe236, KIRBY_STANDS_BACK));
    SLEEP(0xe23d, 5);
    /* He gasps. */
    LdaAbsY(cpu, 0xe244, TASK_SCREEN_Y);
    SubImm(cpu, 0xe247, 6);
    StaAbsY(cpu, 0xe24b, TASK_SCREEN_Y);
    SetAbsY(cpu, 0xe24e, TASK_LAYOUTS, LAYOUTS_LAST_BREATH);
    SetAbsY(cpu, 0xe254, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe25a, KIRBY_WIDE_EYES));
    LdyDp(cpu, 0xe261, DP_TASK);
    SLEEP(0xe263, 15);
    /* He runs to the left. */
    TASK_MOVE(0xe26a, 0x70, 0, 2, 0);
    LdaAbsY(cpu, 0xe273, TASK_SCREEN_Y);
    AddImm(cpu, 0xe276, 6);
    StaAbsY(cpu, 0xe27a, TASK_SCREEN_Y);
    SetAbsY(cpu, 0xe27d, TASK_LAYOUTS, LAYOUTS_CHARACTER);
    GUEST_CALL(QueueUpload(cpu, 0xe283, KIRBY_WALKS_AWAY_2));
    SLEEP(0xe28a, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe291, KIRBY_WALKS_AWAY_3));
    SLEEP(0xe298, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe29f, KIRBY_WALKS_AWAY_4));
    SLEEP(0xe2a6, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe2ad, KIRBY_WALKS_AWAY_5));
    SLEEP(0xe2b4, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe2bb, KIRBY_WALKS_AWAY_6));
    SLEEP(0xe2c2, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe2c9, KIRBY_WALKS_AWAY_7));
    SLEEP(0xe2d0, 1);
    /* The jump into the cup. */
    TASK_MOVE_PULLED(0xe2d7, 0x44, 0, 2, 0, 0xc0, 0x15);
    GUEST_CALL(QueueUpload(cpu, 0xe2e3, KIRBY_BALL));
    LdyDp(cpu, 0xe2ea, DP_TASK);
    SLEEP(0xe2ec, 51);
    /* Behind the rim; the cup closes. */
    SetAbsY(cpu, 0xe2f3, TASK_SPRITE_BUCKET, 8);
    SLEEP(0xe2f9, 7);
    StzAbs(cpu, 0xe300, CUP_OPEN);
    TASK_HALT(0xe303);
    SLEEP(0xe306, 11);
    /* Hidden, above the place of the cup. */
    LdxAbs(cpu, 0xe30d, FOE_OBJECTS);
    LdaAbsX(cpu, 0xe310, TASK_SCREEN_X);
    AddImm(cpu, 0xe313, 0x20);
    StaAbsY(cpu, 0xe317, TASK_SCREEN_X);
    SetAbsY(cpu, 0xe31a, TASK_ANIMATION, 0xffff);
    SetAbsY(cpu, 0xe320, TASK_SCREEN_Y, 0x60);
    Tyx(cpu, 0xe326);
    StzAbsX(cpu, 0xe327, TASK_SCREEN_Y_FRACTION);
    SLEEP(0xe32a, 43);
    /* From here this task draws the star that comes out of the cup. */
    SetTaskDraw(cpu, 0xe331, AT(KdcHleSpriteDrawWorld));
    SetAbsY(cpu, 0xe33d, TASK_SPRITE_BUCKET, 2);
    GUEST_CALL(QueueUpload(cpu, 0xe343, KIRBY_STAR_AND_RIDER));
    LdyDp(cpu, 0xe34a, DP_TASK);
    SetAbsY(cpu, 0xe34c, TASK_LAYOUTS, STAR_RISING);
    SetAbsY(cpu, 0xe352, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xe358, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xe35b, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xe35e, TASK_VELOCITY_Y_FRACTION);
    /* Its place is at the cup, the first foe's place. */
    LdxAbs(cpu, 0xe361, FOE_OBJECTS);
    LdaAbsX(cpu, 0xe364, TASK_SCREEN_Y);
    AddImm(cpu, 0xe367, 0xfffc);
    StaAbsY(cpu, 0xe36b, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xe36e, TASK_SCREEN_X);
    AddImm(cpu, 0xe371, 0x20);
    StaAbsY(cpu, 0xe375, TASK_SCREEN_X);
    SetAbsY(cpu, 0xe378, TASK_ANIMATION, 0);
    SLEEP(0xe37e, 1);
    /* It shoots up. */
    SetAbsY(cpu, 0xe385, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xe38b, TASK_VELOCITY_Y, 0xfffc);
    SetAbsY(cpu, 0xe391, TASK_ANIMATION, 1);
    SLEEP(0xe397, 5);
    /* It stops and turns into a star, six pictures. */
    SetAbsY(cpu, 0xe39e, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xe3a4, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xe3a7, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xe3aa, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xe3ad, TASK_ANIMATION, 2);
    SLEEP(0xe3b3, 1);
    SetAbsY(cpu, 0xe3ba, TASK_ANIMATION, 3);
    SLEEP(0xe3c0, 1);
    SetAbsY(cpu, 0xe3c7, TASK_ANIMATION, 4);
    SLEEP(0xe3cd, 11);
    SetAbsY(cpu, 0xe3d4, TASK_ANIMATION, 5);
    SLEEP(0xe3da, 1);
    SetAbsY(cpu, 0xe3e1, TASK_ANIMATION, 6);
    SLEEP(0xe3e7, 1);
    SetAbsY(cpu, 0xe3ee, TASK_LAYOUTS, STARS_SMALL);
    SetAbsY(cpu, 0xe3f4, TASK_ANIMATION, 0);
    SLEEP(0xe3fa, 1);
    /* Kirby tumbles out onto the star. */
    LdaAbsY(cpu, 0xe401, TASK_SCREEN_X);
    AddImm(cpu, 0xe404, 5);
    Tax(cpu, 0xe408);
    LdaAbsY(cpu, 0xe409, TASK_SCREEN_Y);
    Tay(cpu, 0xe40c);
    LdaImm(cpu, 0xe40d, TASK_INTRO_RIDER);
    GUEST_CALL(JslGuest(cpu, 0xe410, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0xe414, DP_TASK);
    StaAbsY(cpu, 0xe416, RIDE_STAR);
    /* The star flickers. */
    GUEST_CALL(CreateTask(cpu, 0xe419, TASK_STAR_FLICKER));
    LdyDp(cpu, 0xe420, DP_TASK);
    /* Small and large star in turn. */
    SetAbsY(cpu, 0xe422, TASK_LAYOUTS, STAR_RISING);
    SetAbsY(cpu, 0xe428, TASK_ANIMATION, 7);
    SLEEP(0xe42e, 1);
    SetAbsY(cpu, 0xe435, TASK_LAYOUTS, STARS);
    SetAbsY(cpu, 0xe43b, TASK_ANIMATION, 0);
    SLEEP(0xe441, 1);
    SetAbsY(cpu, 0xe448, TASK_LAYOUTS, STAR_RISING);
    SetAbsY(cpu, 0xe44e, TASK_ANIMATION, 7);
    SLEEP(0xe454, 1);
    SetAbsY(cpu, 0xe45b, TASK_LAYOUTS, STARS);
    SetAbsY(cpu, 0xe461, TASK_ANIMATION, 0);
    SetAbsY(cpu, 0xe467, TASK_SPRITE_BUCKET, 3);
    SLEEP(0xe46d, 9);
    /* Player 0 has won; the trail of stars behind it. */
    StzAbs(cpu, 0xe474, HOLE_WINNER);
    LdaImm(cpu, 0xe477, TASK_STAR_TRAIL);
    GUEST_CALL(JslGuest(cpu, 0xe47a, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xe47e, PARTICLE_TYPE, TASK_STAR_SPARK);
    SetAbsY(cpu, 0xe484, PARTICLE_PAUSE, 4);
    LdaDp(cpu, 0xe48a, DP_TASK);
    StaAbsY(cpu, 0xe48c, RIDE_STAR);
    Tay(cpu, 0xe48f);
    /* It rises, faster and faster, for 120 frames. */
    IncAbs(cpu, 0xe490, PLAYER_SINKING);
    SetAbsY(cpu, 0xe493, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xe499, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xe49f, TASK_LOOPS, 0x78);
    for (;;) {
        SLEEP(0xe4a5, 0);
        LdaImm(cpu, 0xe4ac, FASTER_UP);
        AddAbsY(cpu, 0xe4af, TASK_VELOCITY_Y_FRACTION);
        StaAbsY(cpu, 0xe4b3, TASK_VELOCITY_Y_FRACTION);
        LdaImm(cpu, 0xe4b6, 0xffff);
        AdcAbsY(cpu, 0xe4b9, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xe4bc, TASK_VELOCITY_Y);
        DecTask(cpu, 0xe4bf, TASK_LOOPS);
        if (Beq(cpu, 0xe4c3)) break;
        JmpAbs(cpu, 0xe4c5);
    }
    /* It is gone: end the trail. */
    SetAbs(cpu, 0xe4c8, STAR_GONE, 1);
    LdyDp(cpu, 0xe4ce, DP_TASK);
    return JmlBody(cpu, 0xe4d0, KdcHleTaskFree);
    }
}

/* $86:E4D4: Y = Kirby, an update routine. Tells Kracko to strike every 171 frames by setting
 * KRACKO_SIGNAL; STRIKE_TIME counts. */
static RecompReturn IntroKrackoSignal(CpuState *cpu) {
    LdaAbsY(cpu, 0xe4d4, STRIKE_TIME);
    DecA(cpu, 0xe4d7);
    if (!Bpl(cpu, 0xe4d8)) {
        /* Now. */
        SetAbsY(cpu, 0xe4da, KRACKO_SIGNAL, 1);
        LdaImm(cpu, 0xe4e0, STRIKE_PERIOD);
    }
    StaAbsY(cpu, 0xe4e3, STRIKE_TIME);
    return Rtl(cpu, 0xe4e6);
}

/* $86:E4E7: Y = Kirby. Two-player course 4: he rolls in a circle, falls flat, recovers, hops
 * to the edge, and the screen scrolls down to a group of Gordos. */
static RecompReturn IntroVersus4Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* This scene scrolls: he has a place on the course. */
    SetTaskDraw(cpu, 0xe4e7, AT(TaskMotionDrawWorld));
    /* The second Kirby, and Whispy Woods. */
    LdaImm(cpu, 0xe4f3, TASK_INTRO_KIRBY_2);
    GUEST_CALL(JslGuest(cpu, 0xe4f6, AT(KdcHleTaskCreateScreen)));
    LdaImm(cpu, 0xe4fa, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0xe4fd, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xe501, TASK_SCREEN_X, 0x40);
    SetAbsY(cpu, 0xe507, TASK_SCREEN_Y, 0x68);
    SetAbsY(cpu, 0xe50d, WHISPY_REACTION, 1);
    StaAbsY(cpu, 0xe513, WHISPY_REACTION_DELAY);
    SetAbsY(cpu, 0xe516, TASK_LAYOUTS, LAYOUTS_WHISPY);
    LdyDp(cpu, 0xe51c, DP_TASK);
    /* The scroller will move, once there is one. */
    SetAbsY(cpu, 0xe51e, SCREEN_MOTION, SCREEN_SCROLLS);
    /* He stands and looks around. */
    TASK_PLACE(0xe524, 0x50, 0x70);
    SetAbsY(cpu, 0xe52b, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe531, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0xe538, DP_TASK);
    SLEEP(0xe53a, 15);
    GUEST_CALL(QueueUpload(cpu, 0xe541, KIRBY_STANDS_FRONT_RIGHT));
    SLEEP(0xe548, 7);
    GUEST_CALL(QueueUpload(cpu, 0xe54f, KIRBY_STANDS_RIGHT));
    SLEEP(0xe556, 7);
    SetAbsY(cpu, 0xe55d, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe563, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xe56a, DP_TASK);
    SLEEP(0xe56c, 15);
    /* He rolls in a circle, slower and slower. */
    TASK_MOVE(0xe573, 0x30, -0x180, 2, -3);
    SetAbsY(cpu, 0xe57c, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe582, KIRBY_BALL));
    LdyDp(cpu, 0xe589, DP_TASK);
    SLEEP(0xe58b, 135);
    /* He stops and looks around. */
    TASK_MOVE(0xe592, 0, 0, 0, 0);
    SLEEP(0xe59b, 11);
    SetAbsY(cpu, 0xe5a2, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe5a8, KIRBY_STANDS_FRONT_RIGHT));
    LdyDp(cpu, 0xe5af, DP_TASK);
    SLEEP(0xe5b1, 31);
    GUEST_CALL(QueueUpload(cpu, 0xe5b8, KIRBY_STANDS_RIGHT));
    SLEEP(0xe5bf, 5);
    SetAbsY(cpu, 0xe5c6, TASK_ANIMATION, 0);
    /* In front of the others. */
    LdaAbsY(cpu, 0xe5cc, TASK_SPRITE_BUCKET);
    IncA(cpu, 0xe5cf);
    StaAbsY(cpu, 0xe5d0, TASK_SPRITE_BUCKET);
    /* He watches the second Kirby. */
    GUEST_CALL(QueueUpload(cpu, 0xe5d3, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xe5da, DP_TASK);
    SLEEP(0xe5dc, 199);
    /* He lies flat on the ground. */
    SetAbsY(cpu, 0xe5e3, TASK_ANIMATION, 0x14);
    GUEST_CALL(QueueUpload(cpu, 0xe5e9, KIRBY_LIES_FLAT));
    LdyDp(cpu, 0xe5f0, DP_TASK);
    SLEEP(0xe5f2, 41);
    /* The dark red colors from which he fades back below. */
    LdyImm(cpu, 0xe5f9, BALL_ONE_COLOR);
    LdxImm(cpu, 0xe5fc, HOTTEST_COLORS_ONE);
    LdaImm(cpu, 0xe5ff, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xe602, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xe606, DP_TASK);
    SetAbsY(cpu, 0xe608, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xe60e, KIRBY_WAVES_ARMS_DOWN));
    LdyDp(cpu, 0xe615, DP_TASK);
    SLEEP(0xe617, 15);
    GUEST_CALL(QueueUpload(cpu, 0xe61e, KIRBY_WAVES_ARMS_UP));
    LdyDp(cpu, 0xe625, DP_TASK);
    SLEEP(0xe627, 15);
    SetAbsY(cpu, 0xe62e, TASK_ANIMATION, 0xd);
    GUEST_CALL(QueueUpload(cpu, 0xe634, KIRBY_TWIRL_FRONT));
    SLEEP(0xe63b, 5);
    /* The colors fade back. */
    SetAbsY(cpu, 0xe642, FADE_STEP, 5);
    SetAbsY(cpu, 0xe648, FADE_TIME, 4);
    SetTaskUpdate(cpu, 0xe64e, AT(IntroKirby1ColorsFade));
    /* He gets up. */
    SetAbsY(cpu, 0xe65a, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xe660, KIRBY_GETS_UP));
    LdyDp(cpu, 0xe667, DP_TASK);
    SLEEP(0xe669, 15);
    /* Back to the normal draw order. */
    LdaAbsY(cpu, 0xe670, TASK_SPRITE_BUCKET);
    DecA(cpu, 0xe673);
    StaAbsY(cpu, 0xe674, TASK_SPRITE_BUCKET);
    SetAbsY(cpu, 0xe677, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe67d, KIRBY_STANDS_FRONT_RIGHT));
    LdyDp(cpu, 0xe684, DP_TASK);
    SLEEP(0xe686, 95);
    GUEST_CALL(QueueUpload(cpu, 0xe68d, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0xe694, DP_TASK);
    SLEEP(0xe696, 61);
    SetAbsY(cpu, 0xe69d, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe6a3, KIRBY_STANDS_BACK_RIGHT));
    SLEEP(0xe6aa, 7);
    /* He looks around for a long time. */
    SetAbsY(cpu, 0xe6b1, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe6b7, KIRBY_STANDS_BACK));
    SLEEP(0xe6be, 7);
    GUEST_CALL(QueueUpload(cpu, 0xe6c5, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xe6cc, DP_TASK);
    SLEEP(0xe6ce, 74);
    SetAbsY(cpu, 0xe6d5, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe6db, KIRBY_STANDS_RIGHT));
    SLEEP(0xe6e2, 5);
    GUEST_CALL(QueueUpload(cpu, 0xe6e9, KIRBY_STANDS_FRONT_RIGHT));
    SLEEP(0xe6f0, 5);
    SetAbsY(cpu, 0xe6f7, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe6fd, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0xe704, DP_TASK);
    SLEEP(0xe706, 15);
    /* A hop to the edge. */
    TASK_MOVE_PULLED(0xe70d, 0x41, 0, 2, 0, 0xc0, 0x10);
    GUEST_CALL(QueueUpload(cpu, 0xe719, KIRBY_BALL));
    LdyDp(cpu, 0xe720, DP_TASK);
    SLEEP(0xe722, 72);
    TASK_HALT(0xe729);
    SetAbsY(cpu, 0xe72c, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xe732, KIRBY_JUMP_FRONT_7));
    SLEEP(0xe739, 5);
    SetAbsY(cpu, 0xe740, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe746, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0xe74d, DP_TASK);
    SLEEP(0xe74f, 15);
    /* The Gordos wait below the screen. */
    GUEST_CALL(JsrBody(cpu, 0xe756, IntroGordosCreate));
    /* Scroll down by four pixels per frame. */
    GUEST_CALL(CreateTask(cpu, 0xe759, TASK_INTRO_SCROLLER));
    SetAbsY(cpu, 0xe760, SCROLL_X_FRACTION, 0);
    StaAbsY(cpu, 0xe766, SCROLL_Y_FRACTION);
    SetAbsY(cpu, 0xe769, SCROLL_X, 0);
    SetAbsY(cpu, 0xe76f, SCROLL_Y, 0xfffc);
    LdaDp(cpu, 0xe775, DP_TASK);
    StaAbsY(cpu, 0xe777, SCROLL_OWNER);
    Tay(cpu, 0xe77a);
    /* He shivers at the sight. */
    LdaAbsY(cpu, 0xe77b, TASK_SCREEN_X);
    SubImm(cpu, 0xe77e, 2);
    StaAbsY(cpu, 0xe782, TASK_SCREEN_X);
    SetAbsY(cpu, 0xe785, TASK_ANIMATION, 0xd);
    GUEST_CALL(QueueUpload(cpu, 0xe78b, KIRBY_TWIRL_FRONT));
    LdyDp(cpu, 0xe792, DP_TASK);
    SLEEP(0xe794, 25);
    /* Stop the screen. */
    SetAbsY(cpu, 0xe79b, SCREEN_MOTION, SCREEN_STOPS);
    /* He gasps. */
    LdaAbsY(cpu, 0xe7a1, TASK_SCREEN_Y);
    SubImm(cpu, 0xe7a4, 6);
    StaAbsY(cpu, 0xe7a8, TASK_SCREEN_Y);
    SetAbsY(cpu, 0xe7ab, TASK_LAYOUTS, LAYOUTS_LAST_BREATH);
    SetAbsY(cpu, 0xe7b1, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe7b7, KIRBY_WIDE_EYES));
    LdyDp(cpu, 0xe7be, DP_TASK);
    SLEEP(0xe7c0, 127);
    /* Done; rest for ever. */
    IncAbs(cpu, 0xe7c7, INTRO_DONE);
    LdyDp(cpu, 0xe7ca, DP_TASK);
    SetAbsY(cpu, 0xe7cc, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xe7d2, IntroVersus4Scene);
    return Rtl(cpu, 0xe7de);
    }
}

/* $86:E7DF: Makes three turning Gordos and three that float (paths 3, 5 and 4) below the
 * screen of two-player course 4. */
static RecompReturn IntroGordosCreate(CpuState *cpu) {
    /* Three that turn, one of them the other way. */
    LdxImm(cpu, 0xe7df, 0x40);
    LdyImm(cpu, 0xe7e2, 0xf8);
    LdaImm(cpu, 0xe7e5, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe7e8, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xe7ec, GORDO_FRAMES_LEFT, GORDO_WITHOUT_END);
    SetAbsY(cpu, 0xe7f2, GORDO_STEP, 0xa);
    SetAbsY(cpu, 0xe7f8, TASK_LAYOUTS, LAYOUTS_TURNING_GORDO_RIGHT);
    LdaDp(cpu, 0xe7fe, DP_TASK);
    StaAbsY(cpu, 0xe800, GORDO_MAKER);
    LdxImm(cpu, 0xe803, 0xc0);
    LdyImm(cpu, 0xe806, 0x108);
    LdaImm(cpu, 0xe809, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe80c, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xe810, GORDO_FRAMES_LEFT, GORDO_WITHOUT_END);
    SetAbsY(cpu, 0xe816, GORDO_STEP, 0);
    SetAbsY(cpu, 0xe81c, TASK_LAYOUTS, LAYOUTS_TURNING_GORDO_LEFT);
    LdaDp(cpu, 0xe822, DP_TASK);
    StaAbsY(cpu, 0xe824, GORDO_MAKER);
    /* One flies level, one on a slope, one bobs. */
    LdxImm(cpu, 0xe827, 0x20);
    LdyImm(cpu, 0xe82a, 0xe8);
    LdaImm(cpu, 0xe82d, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe830, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xe834, GORDO_PATH, 3);
    LdyDp(cpu, 0xe83a, DP_TASK);
    LdxImm(cpu, 0xe83c, 8);
    LdyImm(cpu, 0xe83f, 0xa8);
    LdaImm(cpu, 0xe842, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe845, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xe849, GORDO_PATH, 5);
    LdxImm(cpu, 0xe84f, 0xe0);
    LdyImm(cpu, 0xe852, 0xd8);
    LdaImm(cpu, 0xe855, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe858, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xe85c, GORDO_PATH, 4);
    LdxImm(cpu, 0xe862, 0xa0);
    LdyImm(cpu, 0xe865, 0xd8);
    LdaImm(cpu, 0xe868, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe86b, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xe86f, GORDO_FRAMES_LEFT, GORDO_WITHOUT_END);
    SetAbsY(cpu, 0xe875, GORDO_STEP, 0xa);
    SetAbsY(cpu, 0xe87b, TASK_LAYOUTS, LAYOUTS_TURNING_GORDO_LEFT);
    LdaDp(cpu, 0xe881, DP_TASK);
    StaAbsY(cpu, 0xe883, GORDO_MAKER);
    Tay(cpu, 0xe886);
    return Rts(cpu, 0xe887);
}

/* $86:E888: Y = Kirby, an update routine. Six steps of four frames from the dark red
 * colors back to his own. FADE_STEP = steps left, FADE_TIME = frames left. */
static RecompReturn IntroKirby1ColorsFade(CpuState *cpu) {
    /* Put this step's colors in place. */
    LdaAbsY(cpu, 0xe888, FADE_STEP);
    LdaWordTable(cpu, 0xe88b, COLORS_BACK_ONE);
    Tax(cpu, 0xe891);
    LdyImm(cpu, 0xe892, BALL_ONE_COLOR);
    LdaImm(cpu, 0xe895, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xe898, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xe89c, DP_TASK);
    /* Next step after four frames; stay at the last. */
    LdaAbsY(cpu, 0xe89e, FADE_TIME);
    DecA(cpu, 0xe8a1);
    Tax(cpu, 0xe8a2);
    if (!Bne(cpu, 0xe8a3)) {
        LdxImm(cpu, 0xe8a5, 4);
        LdaAbsY(cpu, 0xe8a8, FADE_STEP);
        DecA(cpu, 0xe8ab);
        if (Bmi(cpu, 0xe8ac)) return Rtl(cpu, 0xe8b5);
        StaAbsY(cpu, 0xe8ae, FADE_STEP);
    }
    Txa(cpu, 0xe8b1);
    StaAbsY(cpu, 0xe8b2, FADE_TIME);
    return Rtl(cpu, 0xe8b5);
}

/* $86:E8C2: Y = Kirby. Two-player course 2: he rolls between two Gordos, is hit, makes the
 * first foe the cup, bounces along, does two somersaults and waves until the end. */
static RecompReturn IntroVersus2Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The second Kirby. */
    LdaImm(cpu, 0xe8c2, TASK_INTRO_KIRBY_2);
    GUEST_CALL(JslGuest(cpu, 0xe8c5, AT(KdcHleTaskCreateScreen)));
    /* Two turning Gordos that face each other. */
    LdxImm(cpu, 0xe8c9, 0x38);
    LdyImm(cpu, 0xe8cc, 0x78);
    LdaImm(cpu, 0xe8cf, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe8d2, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xe8d6, GORDO_FRAMES_LEFT, GORDO_WITHOUT_END);
    SetAbsY(cpu, 0xe8dc, GORDO_STEP, 0xa);
    SetAbsY(cpu, 0xe8e2, TASK_LAYOUTS, LAYOUTS_TURNING_GORDO_RIGHT);
    LdaDp(cpu, 0xe8e8, DP_TASK);
    StaAbsY(cpu, 0xe8ea, GORDO_MAKER);
    LdxImm(cpu, 0xe8ed, 0xb8);
    LdyImm(cpu, 0xe8f0, 0x78);
    LdaImm(cpu, 0xe8f3, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe8f6, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xe8fa, GORDO_FRAMES_LEFT, GORDO_WITHOUT_END);
    SetAbsY(cpu, 0xe900, GORDO_STEP, 0xa);
    SetAbsY(cpu, 0xe906, TASK_LAYOUTS, LAYOUTS_TURNING_GORDO_LEFT);
    LdaDp(cpu, 0xe90c, DP_TASK);
    StaAbsY(cpu, 0xe90e, GORDO_MAKER);
    Tay(cpu, 0xe911);
    /* Kirby stands and waits for a moment. */
    TASK_PLACE(0xe912, 0x58, 0x88);
    SetAbsY(cpu, 0xe919, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe91f, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0xe926, DP_TASK);
    SLEEP(0xe928, 15);
    /* He rolls in a half circle. */
    TASK_MOVE(0xe92f, 0xe0, 0x180, 2, -3);
    GUEST_CALL(QueueUpload(cpu, 0xe938, KIRBY_BALL));
    LdyDp(cpu, 0xe93f, DP_TASK);
    SLEEP(0xe941, 115);
    LdaAbsY(cpu, 0xe948, TASK_SPRITE_BUCKET);
    IncA(cpu, 0xe94b);
    StaAbsY(cpu, 0xe94c, TASK_SPRITE_BUCKET);
    /* He stops and is hit. */
    TASK_HALT(0xe94f);
    SetAbsY(cpu, 0xe952, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe958, KIRBY_STANDS_RIGHT));
    SLEEP(0xe95f, 7);
    SetAbsY(cpu, 0xe966, TASK_ANIMATION, 0);
    /* Back to the upper left, with the star of a hit. */
    TASK_MOVE(0xe96c, 0x7c, 0x90, 1, 0);
    LdaImm(cpu, 0xe975, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xe978, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xe97c, TASK_PLAYER, 0);
    StzAbs(cpu, 0xe982, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xe985, DP_TASK);
    LdaAbsX(cpu, 0xe987, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xe98a, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xe98d, TASK_SCREEN_X);
    AddImm(cpu, 0xe990, 8);
    StaAbsY(cpu, 0xe994, TASK_SCREEN_X);
    Txy(cpu, 0xe997);
    GUEST_CALL(QueueUpload(cpu, 0xe998, KIRBY_HURT_BALL_1));
    LdyDp(cpu, 0xe99f, DP_TASK);
    SLEEP(0xe9a1, 15);
    TASK_MOVE(0xe9a8, 0x88, 0x90, 1, -1);
    for (;;) {
        /* He rolls with his eyes shut. */
        GUEST_CALL(QueueUpload(cpu, 0xe9b1, KIRBY_HURT_BALL_2));
        SLEEP(0xe9b8, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe9bf, KIRBY_HURT_BALL_3));
        SLEEP(0xe9c6, 1);
        LdaAbsY(cpu, 0xe9cd, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe9d0)) SetAbsY(cpu, 0xe9d2, TASK_LOOPS_A, 0xc);
        DecTask(cpu, 0xe9d8, TASK_LOOPS_A);
        if (Beq(cpu, 0xe9dc)) break;
        JmpAbs(cpu, 0xe9de);
    }
    /* He hits the first foe, which becomes the cup. */
    LdxAbs(cpu, 0xe9e1, FOE_OBJECTS);
    SetAbsX(cpu, 0xe9e4, FOE_WAS_HIT, 1);
    StaAbs(cpu, 0xe9ea, CUP_OPEN);
    GUEST_CALL(QueueUpload(cpu, 0xe9ed, KIRBY_BALL));
    LdyDp(cpu, 0xe9f4, DP_TASK);
    LdaAbsY(cpu, 0xe9f6, TASK_SPRITE_BUCKET);
    DecA(cpu, 0xe9f9);
    StaAbsY(cpu, 0xe9fa, TASK_SPRITE_BUCKET);
    SLEEP(0xe9fd, 11);
    /* He stops and looks around. */
    TASK_HALT(0xea04);
    GUEST_CALL(QueueUpload(cpu, 0xea07, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0xea0e, DP_TASK);
    SLEEP(0xea10, 39);
    SetAbsY(cpu, 0xea17, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xea1d, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xea24, DP_TASK);
    SLEEP(0xea26, 23);
    SetAbsY(cpu, 0xea2d, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xea33, KIRBY_STANDS_BACK));
    LdyDp(cpu, 0xea3a, DP_TASK);
    SLEEP(0xea3c, 15);
    /* He is hit again and thrown up. */
    TASK_MOVE_PULLED(0xea43, 0x48, 0, 2, 0, 0xc0, 0x1a);
    LdaImm(cpu, 0xea4f, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xea52, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xea56, TASK_PLAYER, 0);
    StzAbs(cpu, 0xea5c, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xea5f, DP_TASK);
    LdaAbsX(cpu, 0xea61, TASK_SCREEN_Y);
    SubImm(cpu, 0xea64, 8);
    StaAbsY(cpu, 0xea68, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xea6b, TASK_SCREEN_X);
    StaAbsY(cpu, 0xea6e, TASK_SCREEN_X);
    Txy(cpu, 0xea71);
    GUEST_CALL(QueueUpload(cpu, 0xea72, KIRBY_HURT_BALL_1));
    LdyDp(cpu, 0xea79, DP_TASK);
    SLEEP(0xea7b, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xea82, KIRBY_HURT_BALL_2));
        SLEEP(0xea89, 1);
        GUEST_CALL(QueueUpload(cpu, 0xea90, KIRBY_HURT_BALL_3));
        SLEEP(0xea97, 1);
        LdaAbsY(cpu, 0xea9e, TASK_LOOPS_A);
        if (!Bne(cpu, 0xeaa1)) SetAbsY(cpu, 0xeaa3, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xeaa9, TASK_LOOPS_A);
        if (Beq(cpu, 0xeaad)) break;
        JmpAbs(cpu, 0xeaaf);
    }
    /* A bounce straight up. */
    TASK_MOVE_PULLED(0xeab2, 0x3f, 0, 2, 0, 0xc0, 0x19);
    LdaImm(cpu, 0xeabe, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xeac1, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xeac5, TASK_PLAYER, 0);
    StzAbs(cpu, 0xeacb, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xeace, DP_TASK);
    LdaAbsX(cpu, 0xead0, TASK_SCREEN_Y);
    SubImm(cpu, 0xead3, 8);
    StaAbsY(cpu, 0xead7, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xeada, TASK_SCREEN_X);
    SubImm(cpu, 0xeadd, 8);
    StaAbsY(cpu, 0xeae1, TASK_SCREEN_X);
    Txy(cpu, 0xeae4);
    GUEST_CALL(QueueUpload(cpu, 0xeae5, KIRBY_HURT_BALL_1));
    LdyDp(cpu, 0xeaec, DP_TASK);
    SLEEP(0xeaee, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xeaf5, KIRBY_HURT_BALL_2));
        SLEEP(0xeafc, 1);
        GUEST_CALL(QueueUpload(cpu, 0xeb03, KIRBY_HURT_BALL_3));
        SLEEP(0xeb0a, 1);
        LdaAbsY(cpu, 0xeb11, TASK_LOOPS_A);
        if (!Bne(cpu, 0xeb14)) SetAbsY(cpu, 0xeb16, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xeb1c, TASK_LOOPS_A);
        if (Beq(cpu, 0xeb20)) break;
        JmpAbs(cpu, 0xeb22);
    }
    /* A last low bounce. */
    TASK_MOVE_PULLED(0xeb25, 0x42, 0, 1, 0, 0xc0, 0xb);
    GUEST_CALL(QueueUpload(cpu, 0xeb31, KIRBY_HURT_BALL_1));
    LdyDp(cpu, 0xeb38, DP_TASK);
    SLEEP(0xeb3a, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xeb41, KIRBY_HURT_BALL_2));
        SLEEP(0xeb48, 1);
        GUEST_CALL(QueueUpload(cpu, 0xeb4f, KIRBY_HURT_BALL_3));
        SLEEP(0xeb56, 1);
        LdaAbsY(cpu, 0xeb5d, TASK_LOOPS_A);
        if (!Bne(cpu, 0xeb60)) SetAbsY(cpu, 0xeb62, TASK_LOOPS_A, 0xb);
        DecTask(cpu, 0xeb68, TASK_LOOPS_A);
        if (Beq(cpu, 0xeb6c)) break;
        JmpAbs(cpu, 0xeb6e);
    }
    /* He stands. */
    TASK_HALT(0xeb71);
    GUEST_CALL(QueueUpload(cpu, 0xeb74, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0xeb7b, DP_TASK);
    SLEEP(0xeb7d, 15);
    GUEST_CALL(QueueUpload(cpu, 0xeb84, KIRBY_STANDS_FRONT_RIGHT));
    SLEEP(0xeb8b, 5);
    GUEST_CALL(QueueUpload(cpu, 0xeb92, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0xeb99, DP_TASK);
    SLEEP(0xeb9b, 15);
    /* A somersault to the upper right. */
    TASK_MOVE_PULLED(0xeba2, 0x2c, 0, 2, 0, 0xc0, 0x14);
    SetAbsY(cpu, 0xebae, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xebb4, KIRBY_JUMP_RIGHT_1));
    LdyDp(cpu, 0xebbb, DP_TASK);
    SLEEP(0xebbd, 15);
    GUEST_CALL(QueueUpload(cpu, 0xebc4, KIRBY_JUMP_RIGHT_2));
    SLEEP(0xebcb, 3);
    GUEST_CALL(QueueUpload(cpu, 0xebd2, KIRBY_JUMP_RIGHT_3));
    SLEEP(0xebd9, 3);
    GUEST_CALL(QueueUpload(cpu, 0xebe0, KIRBY_JUMP_RIGHT_4));
    SLEEP(0xebe7, 3);
    GUEST_CALL(QueueUpload(cpu, 0xebee, KIRBY_JUMP_RIGHT_5));
    SLEEP(0xebf5, 3);
    GUEST_CALL(QueueUpload(cpu, 0xebfc, KIRBY_JUMP_RIGHT_6));
    LdyDp(cpu, 0xec03, DP_TASK);
    SLEEP(0xec05, 15);
    /* He lands, stands and looks around. */
    TASK_HALT(0xec0c);
    GUEST_CALL(QueueUpload(cpu, 0xec0f, KIRBY_JUMP_RIGHT_7));
    SLEEP(0xec16, 5);
    SetAbsY(cpu, 0xec1d, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xec23, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0xec2a, DP_TASK);
    SLEEP(0xec2c, 15);
    GUEST_CALL(QueueUpload(cpu, 0xec33, KIRBY_ARMS_FORWARD));
    LdyDp(cpu, 0xec3a, DP_TASK);
    SLEEP(0xec3c, 15);
    GUEST_CALL(QueueUpload(cpu, 0xec43, KIRBY_STANDS_RIGHT));
    SLEEP(0xec4a, 5);
    /* A somersault back to the left. */
    TASK_MOVE_PULLED(0xec51, 0x50, 0, 2, 0, 0xc0, 0x1f);
    SetAbsY(cpu, 0xec5d, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xec63, KIRBY_JUMP_RIGHT_1));
    LdyDp(cpu, 0xec6a, DP_TASK);
    SLEEP(0xec6c, 15);
    GUEST_CALL(QueueUpload(cpu, 0xec73, KIRBY_JUMP_RIGHT_6));
    LdyDp(cpu, 0xec7a, DP_TASK);
    SLEEP(0xec7c, 15);
    /* He lands on the ledge. */
    TASK_MOVE_PULLED(0xec83, 0, 0, 0, 0, 0x10, 0);
    GUEST_CALL(QueueUpload(cpu, 0xec8f, KIRBY_JUMP_RIGHT_7));
    SLEEP(0xec96, 5);
    SetAbsY(cpu, 0xec9d, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xeca3, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0xecaa, DP_TASK);
    SLEEP(0xecac, 79);
    /* He turns to the player. */
    GUEST_CALL(QueueUpload(cpu, 0xecb3, KIRBY_STANDS_FRONT_RIGHT));
    SLEEP(0xecba, 5);
    GUEST_CALL(QueueUpload(cpu, 0xecc1, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0xecc8, DP_TASK);
    SLEEP(0xecca, 15);
    for (;;) {
        /* He waves; the scene is done after five times. */
        SetAbsY(cpu, 0xecd1, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xecd7, KIRBY_WAVES_ARMS_DOWN));
        SLEEP(0xecde, 9);
        GUEST_CALL(QueueUpload(cpu, 0xece5, KIRBY_WAVES_ARMS_UP));
        LdyDp(cpu, 0xecec, DP_TASK);
        SLEEP(0xecee, 19);
        LdaAbsY(cpu, 0xecf5, TASK_LOOPS_A);
        if (!Bne(cpu, 0xecf8)) SetAbsY(cpu, 0xecfa, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xed00, TASK_LOOPS_A);
        if (!Beq(cpu, 0xed04)) {
            JmpAbs(cpu, 0xed06);
            continue;
        }
        IncAbs(cpu, 0xed09, INTRO_DONE);
        Bra(cpu, 0xed0c);
    }
    }
}

/* $86:ED0E: Sleep for as long as a task can and start here again: a task that has nothing
 * left to do. Nothing is known to call it. */
static RecompReturn IntroSleepForever(CpuState *cpu) {
    LdyDp(cpu, 0xed0e, DP_TASK);
    SetAbsY(cpu, 0xed10, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xed16, IntroSleepForever);
    return Rtl(cpu, 0xed22);
}

/* $86:ED23: Y = Kirby. Two-player course 1: he crosses as a fireball, comes back and stops
 * at the foe, is knocked away and gets stuck in the ground with his head. */
static RecompReturn IntroVersus1Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The second Kirby, and Whispy Woods. */
    LdaImm(cpu, 0xed23, TASK_INTRO_KIRBY_2);
    GUEST_CALL(JslGuest(cpu, 0xed26, AT(KdcHleTaskCreateScreen)));
    LdaImm(cpu, 0xed2a, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0xed2d, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xed31, TASK_SCREEN_X, 0x78);
    SetAbsY(cpu, 0xed37, TASK_SCREEN_Y, 0x57);
    SetAbsY(cpu, 0xed3d, WHISPY_REACTION, 1);
    StaAbsY(cpu, 0xed43, WHISPY_REACTION_DELAY);
    SetAbsY(cpu, 0xed46, TASK_LAYOUTS, LAYOUTS_WHISPY);
    /* A Gordo flies behind and in front. */
    LdaImm(cpu, 0xed4c, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xed4f, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xed53, GORDO_PATH, 2);
    LdyDp(cpu, 0xed59, DP_TASK);
    /* The flames; the update routine tells them where he is. */
    SetAbsY(cpu, 0xed5b, ABILITY_ENDS, 0);
    GUEST_CALL(JsrBody(cpu, 0xed61, IntroFlamesCreate));
    SetTaskUpdate(cpu, 0xed64, AT(IntroAbilityUpdate));
    /* Outside the right edge for a while. */
    TASK_PLACE(0xed70, 0xf8, 0x82);
    SHOW_FRAME(0xed77, 0xff, 133);
    TASK_DRIFT(0xed7c, -0x200, 0);
    for (;;) {
        /* The fireball crosses to the left: six pictures, eleven times. */
        SetAbsY(cpu, 0xed83, TASK_ANIMATION, 0xb);
        GUEST_CALL(QueueUpload(cpu, 0xed89, FIREBALL_TRAIL_TILES));
        LdyDp(cpu, 0xed90, DP_TASK);
        GUEST_CALL(QueueUpload(cpu, 0xed92, FIREBALL_LEVEL_LIGHT));
        SLEEP(0xed99, 1);
        GUEST_CALL(QueueUpload(cpu, 0xeda0, FIREBALL_LEVEL_DARK));
        SLEEP(0xeda7, 1);
        GUEST_CALL(QueueUpload(cpu, 0xedae, FIREBALL_ROUND));
        SLEEP(0xedb5, 1);
        SetAbsY(cpu, 0xedbc, TASK_ANIMATION, 0xc);
        GUEST_CALL(QueueUpload(cpu, 0xedc2, FIREBALL_LEVEL_LIGHT));
        SLEEP(0xedc9, 1);
        GUEST_CALL(QueueUpload(cpu, 0xedd0, FIREBALL_LEVEL_DARK));
        SLEEP(0xedd7, 1);
        GUEST_CALL(QueueUpload(cpu, 0xedde, FIREBALL_ROUND));
        SLEEP(0xede5, 1);
        LdaAbsY(cpu, 0xedec, TASK_LOOPS_A);
        if (!Bne(cpu, 0xedef)) SetAbsY(cpu, 0xedf1, TASK_LOOPS_A, 0xb);
        DecTask(cpu, 0xedf7, TASK_LOOPS_A);
        if (Beq(cpu, 0xedfb)) break;
        JmpAbs(cpu, 0xedfd);
    }
    /* Outside the left edge. */
    TASK_DRIFT(0xee00, 0, 0);
    SHOW_FRAME(0xee07, 0xff, 143);
    TASK_PLACE(0xee0c, 0xfff8, 0x6e);
    TASK_DRIFT(0xee13, 0x200, 0);
    for (;;) {
        /* He comes back. */
        SetAbsY(cpu, 0xee1a, TASK_ANIMATION, 9);
        GUEST_CALL(QueueUpload(cpu, 0xee20, FIREBALL_LEVEL_LIGHT));
        SLEEP(0xee27, 1);
        GUEST_CALL(QueueUpload(cpu, 0xee2e, FIREBALL_LEVEL_DARK));
        SLEEP(0xee35, 1);
        GUEST_CALL(QueueUpload(cpu, 0xee3c, FIREBALL_ROUND));
        SLEEP(0xee43, 1);
        SetAbsY(cpu, 0xee4a, TASK_ANIMATION, 0xa);
        GUEST_CALL(QueueUpload(cpu, 0xee50, FIREBALL_LEVEL_LIGHT));
        SLEEP(0xee57, 1);
        GUEST_CALL(QueueUpload(cpu, 0xee5e, FIREBALL_LEVEL_DARK));
        SLEEP(0xee65, 1);
        GUEST_CALL(QueueUpload(cpu, 0xee6c, FIREBALL_ROUND));
        SLEEP(0xee73, 1);
        LdaAbsY(cpu, 0xee7a, TASK_LOOPS_A);
        if (!Bne(cpu, 0xee7d)) SetAbsY(cpu, 0xee7f, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xee85, TASK_LOOPS_A);
        if (Beq(cpu, 0xee89)) break;
        JmpAbs(cpu, 0xee8b);
    }
    /* He knocks the first foe. */
    LdxAbs(cpu, 0xee8e, FOE_OBJECTS);
    SetAbsX(cpu, 0xee91, FOE_HIT_BY, 0);
    SetAbsX(cpu, 0xee97, STAR_LEVEL, 0);
    IncA(cpu, 0xee9d);
    StaAbsX(cpu, 0xee9e, STAR_LEVEL_TIME);
    StaAbsX(cpu, 0xeea1, STAR_PICTURE_TIME);
    StaAbsX(cpu, 0xeea4, STAR_SPIN);
    /* The last pictures of the fireball. */
    SetAbsY(cpu, 0xeea7, TASK_ANIMATION, 9);
    GUEST_CALL(QueueUpload(cpu, 0xeead, FIREBALL_LEVEL_LIGHT));
    SLEEP(0xeeb4, 1);
    GUEST_CALL(QueueUpload(cpu, 0xeebb, FIREBALL_LEVEL_DARK));
    SLEEP(0xeec2, 1);
    GUEST_CALL(QueueUpload(cpu, 0xeec9, FIREBALL_ROUND));
    SLEEP(0xeed0, 1);
    SetAbsY(cpu, 0xeed7, TASK_ANIMATION, 0xa);
    GUEST_CALL(QueueUpload(cpu, 0xeedd, FIREBALL_LEVEL_LIGHT));
    SLEEP(0xeee4, 1);
    GUEST_CALL(QueueUpload(cpu, 0xeeeb, FIREBALL_LEVEL_DARK));
    SLEEP(0xeef2, 1);
    GUEST_CALL(QueueUpload(cpu, 0xeef9, FIREBALL_ROUND));
    SLEEP(0xef00, 1);
    /* The ability ends: he slows down as a ball, with stars and a puff. */
    LdaAbsY(cpu, 0xef07, TASK_SCREEN_Y);
    AddImm(cpu, 0xef0a, 8);
    StaAbsY(cpu, 0xef0e, TASK_SCREEN_Y);
    SetAbsY(cpu, 0xef11, FLAMES_END, 1);
    TASK_DRIFT(0xef17, 0, 0);
    TASK_MOVE(0xef1e, 0, 0, 2, -8);
    SetAbsY(cpu, 0xef27, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xef2d, KIRBY_BALL));
    LdyDp(cpu, 0xef34, DP_TASK);
    GUEST_CALL(CreateTask(cpu, 0xef36, TASK_COOL_DOWN));
    SetAbsY(cpu, 0xef3d, COOL_DOWN_PLAYER, 0);
    LdaImm(cpu, 0xef43, TASK_LANDING_PUFF);
    GUEST_CALL(JslGuest(cpu, 0xef46, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xef4a, TASK_PLAYER, 0);
    LdyDp(cpu, 0xef50, DP_TASK);
    SLEEP(0xef52, 27);
    SetAbs(cpu, 0xef59, PLAYER_MISSES, 1);
    SetAbsY(cpu, 0xef5f, TASK_CALLBACK_PC, 0);
    /* He stops and stands for a long time. */
    TASK_HALT(0xef65);
    LdaAbsY(cpu, 0xef68, TASK_SPRITE_BUCKET);
    IncA(cpu, 0xef6b);
    StaAbsY(cpu, 0xef6c, TASK_SPRITE_BUCKET);
    SLEEP(0xef6f, 23);
    SetAbsY(cpu, 0xef76, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xef7c, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0xef83, DP_TASK);
    SLEEP(0xef85, 207);
    /* He is hit and thrown up, with the star of a hit. */
    SetAbsY(cpu, 0xef8c, TASK_ANIMATION, 0);
    TASK_MOVE_PULLED(0xef92, 0x40, 0, 2, 0, 0xc0, 0x10);
    LdaImm(cpu, 0xef9e, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xefa1, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xefa5, TASK_PLAYER, 0);
    StzAbs(cpu, 0xefab, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xefae, DP_TASK);
    LdaAbsX(cpu, 0xefb0, TASK_SCREEN_Y);
    SubImm(cpu, 0xefb3, 0xe);
    StaAbsY(cpu, 0xefb7, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xefba, TASK_SCREEN_X);
    SubImm(cpu, 0xefbd, 6);
    StaAbsY(cpu, 0xefc1, TASK_SCREEN_X);
    Txy(cpu, 0xefc4);
    GUEST_CALL(QueueUpload(cpu, 0xefc5, KIRBY_HURT_BALL_1));
    SLEEP(0xefcc, 7);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xefd3, KIRBY_HURT_BALL_2));
        SLEEP(0xefda, 1);
        GUEST_CALL(QueueUpload(cpu, 0xefe1, KIRBY_HURT_BALL_3));
        SLEEP(0xefe8, 1);
        LdaAbsY(cpu, 0xefef, TASK_LOOPS_A);
        if (!Bne(cpu, 0xeff2)) SetAbsY(cpu, 0xeff4, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xeffa, TASK_LOOPS_A);
        if (Beq(cpu, 0xeffe)) break;
        JmpAbs(cpu, 0xf000);
    }
    /* A second bounce to the upper left. */
    TASK_MOVE_PULLED(0xf003, 0x60, 0, 2, 0, 0xc0, 0x1d);
    LdaImm(cpu, 0xf00f, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xf012, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xf016, TASK_PLAYER, 0);
    StzAbs(cpu, 0xf01c, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xf01f, DP_TASK);
    LdaAbsX(cpu, 0xf021, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xf024, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xf027, TASK_SCREEN_X);
    AddImm(cpu, 0xf02a, 6);
    StaAbsY(cpu, 0xf02e, TASK_SCREEN_X);
    Txy(cpu, 0xf031);
    GUEST_CALL(QueueUpload(cpu, 0xf032, KIRBY_HURT_BALL_1));
    SLEEP(0xf039, 7);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xf040, KIRBY_HURT_BALL_2));
        SLEEP(0xf047, 1);
        GUEST_CALL(QueueUpload(cpu, 0xf04e, KIRBY_HURT_BALL_3));
        SLEEP(0xf055, 1);
        LdaAbsY(cpu, 0xf05c, TASK_LOOPS_A);
        if (!Bne(cpu, 0xf05f)) SetAbsY(cpu, 0xf061, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xf067, TASK_LOOPS_A);
        if (Beq(cpu, 0xf06b)) break;
        JmpAbs(cpu, 0xf06d);
    }
    /* His head is stuck in the ground; stars turn above him. */
    TASK_HALT(0xf070);
    LdxAbsY(cpu, 0xf073, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xf076, TASK_SCREEN_Y);
    Tay(cpu, 0xf079);
    LdaImm(cpu, 0xf07a, TASK_INTRO_DIZZY_STARS);
    GUEST_CALL(JslGuest(cpu, 0xf07d, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0xf081, DP_TASK);
    StaAbsY(cpu, 0xf083, KIRBY_TASK);
    Tay(cpu, 0xf086);
    LdaAbsY(cpu, 0xf087, TASK_SCREEN_Y);
    SubImm(cpu, 0xf08a, 6);
    StaAbsY(cpu, 0xf08e, HEIGHT_UP);
    AddImm(cpu, 0xf091, 2);
    StaAbsY(cpu, 0xf095, HEIGHT_DOWN);
    for (;;) {
        /* He kicks with his feet, up and down by two pixels. */
        LdaAbsY(cpu, 0xf098, HEIGHT_UP);
        StaAbsY(cpu, 0xf09b, TASK_SCREEN_Y);
        SetAbsY(cpu, 0xf09e, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xf0a4, KIRBY_JUMP_FRONT_RIGHT_3));
        SLEEP(0xf0ab, 5);
        LdaAbsY(cpu, 0xf0b2, HEIGHT_DOWN);
        StaAbsY(cpu, 0xf0b5, TASK_SCREEN_Y);
        SetAbsY(cpu, 0xf0b8, TASK_ANIMATION, 0);
        GUEST_CALL(QueueUpload(cpu, 0xf0be, KIRBY_KICKS_STUCK));
        SLEEP(0xf0c5, 3);
        LdaAbsY(cpu, 0xf0cc, TASK_LOOPS_A);
        if (!Bne(cpu, 0xf0cf)) SetAbsY(cpu, 0xf0d1, TASK_LOOPS_A, 0x14);
        DecTask(cpu, 0xf0d7, TASK_LOOPS_A);
        if (!Beq(cpu, 0xf0db)) {
            JmpAbs(cpu, 0xf0dd);
            continue;
        }
        /* Done, but he goes on kicking. */
        IncAbs(cpu, 0xf0e0, INTRO_DONE);
        Bra(cpu, 0xf0e3);
    }
    }
}

/* $86:F0E5: Y = Kirby. Makes four flames, two frames apart, that follow the ball sprite of
 * player 0, and loads the fireball's colors. */
static RecompReturn IntroFlamesCreate(CpuState *cpu) {
    /* Each waits two frames longer than the one before. */
    LdaImm(cpu, 0xf0e5, TASK_INTRO_FLAME);
    GUEST_CALL(JslGuest(cpu, 0xf0e8, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xf0ec, FLAME_DELAY, 0);
    SetAbsY(cpu, 0xf0f2, FLAME_PLAYER, 0);
    LdaDp(cpu, 0xf0f8, DP_TASK);
    StaAbsY(cpu, 0xf0fa, FLAME_KIRBY);
    SetAbsY(cpu, 0xf0fd, FLAME_ON_BALL, 1);
    LdaImm(cpu, 0xf103, TASK_INTRO_FLAME);
    GUEST_CALL(JslGuest(cpu, 0xf106, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xf10a, FLAME_DELAY, 2);
    SetAbsY(cpu, 0xf110, FLAME_PLAYER, 0);
    LdaDp(cpu, 0xf116, DP_TASK);
    StaAbsY(cpu, 0xf118, FLAME_KIRBY);
    SetAbsY(cpu, 0xf11b, FLAME_ON_BALL, 1);
    LdaImm(cpu, 0xf121, TASK_INTRO_FLAME);
    GUEST_CALL(JslGuest(cpu, 0xf124, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xf128, FLAME_DELAY, 4);
    SetAbsY(cpu, 0xf12e, FLAME_PLAYER, 0);
    LdaDp(cpu, 0xf134, DP_TASK);
    StaAbsY(cpu, 0xf136, FLAME_KIRBY);
    SetAbsY(cpu, 0xf139, FLAME_ON_BALL, 1);
    LdaImm(cpu, 0xf13f, TASK_INTRO_FLAME);
    GUEST_CALL(JslGuest(cpu, 0xf142, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xf146, FLAME_DELAY, 6);
    SetAbsY(cpu, 0xf14c, FLAME_PLAYER, 0);
    LdaDp(cpu, 0xf152, DP_TASK);
    StaAbsY(cpu, 0xf154, FLAME_KIRBY);
    SetAbsY(cpu, 0xf157, FLAME_ON_BALL, 1);
    /* The colors of the fireball. */
    LdyImm(cpu, 0xf15d, BALL_ONE_COLOR);
    LdxImm(cpu, 0xf160, FIREBALL_COLORS);
    LdaImm(cpu, 0xf163, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xf166, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xf16a, DP_TASK);
    return Rts(cpu, 0xf16c);
}

const KdcRoutine kdc_intro_versus_first_routines[] = {
    { 0x86df13, 3, 0, IntroVersus3Scene, RESUMES(0xdf6a, 0xdf78, 0xdf8e, 0xdfa4, 0xdfbb, 0xdfd8,
        0xdfe6, 0xdff4, 0xe002, 0xe010, 0xe024, 0xe032, 0xe040, 0xe06a, 0xe07f, 0xe08d, 0xe09b,
        0xe0a9, 0xe0b7, 0xe0c5, 0xe0d3, 0xe0e1, 0xe0ef, 0xe10a, 0xe11e, 0xe12e, 0xe13c, 0xe150,
        0xe15e, 0xe17d, 0xe1c3, 0xe1d1, 0xe1df, 0xe204, 0xe212, 0xe225, 0xe236, 0xe244, 0xe26a,
        0xe291, 0xe29f, 0xe2ad, 0xe2bb, 0xe2c9, 0xe2d7, 0xe2f3, 0xe300, 0xe30d, 0xe331, 0xe385,
        0xe39e, 0xe3ba, 0xe3c7, 0xe3d4, 0xe3e1, 0xe3ee, 0xe401, 0xe435, 0xe448, 0xe45b, 0xe474,
        0xe4ac) },
    { 0x86e4d4, 3, 0, IntroKrackoSignal, NULL },
    { 0x86e4e7, 3, 0, IntroVersus4Scene, RESUMES(0xe541, 0xe54f, 0xe55d, 0xe573, 0xe592, 0xe5a2,
        0xe5b8, 0xe5c6, 0xe5e3, 0xe5f9, 0xe61e, 0xe62e, 0xe642, 0xe670, 0xe68d, 0xe69d, 0xe6b1,
        0xe6c5, 0xe6d5, 0xe6e9, 0xe6f7, 0xe70d, 0xe729, 0xe740, 0xe756, 0xe79b, 0xe7c7) },
    { 0x86e7df, 2, 0, IntroGordosCreate, NULL },
    { 0x86e888, 3, 0, IntroKirby1ColorsFade, NULL },
    { 0x86e8c2, 0, 0, IntroVersus2Scene, RESUMES(0xe92f, 0xe948, 0xe966, 0xe9a8, 0xe9bf, 0xe9cd,
        0xea04, 0xea17, 0xea2d, 0xea43, 0xea82, 0xea90, 0xea9e, 0xeaf5, 0xeb03, 0xeb11, 0xeb41,
        0xeb4f, 0xeb5d, 0xeb84, 0xeb92, 0xeba2, 0xebc4, 0xebd2, 0xebe0, 0xebee, 0xebfc, 0xec0c,
        0xec1d, 0xec33, 0xec43, 0xec51, 0xec73, 0xec83, 0xec9d, 0xecb3, 0xecc1, 0xecd1, 0xece5,
        0xecf5) },
    { 0x86ed0e, 3, 0, IntroSleepForever, NULL },
    { 0x86ed23, 0, 0, IntroVersus1Scene, RESUMES(0xed7c, 0xeda0, 0xedae, 0xedbc, 0xedd0, 0xedde,
        0xedec, 0xee0c, 0xee2e, 0xee3c, 0xee4a, 0xee5e, 0xee6c, 0xee7a, 0xeebb, 0xeec9, 0xeed7,
        0xeeeb, 0xeef9, 0xef07, 0xef59, 0xef76, 0xef8c, 0xefd3, 0xefe1, 0xefef, 0xf040, 0xf04e,
        0xf05c, 0xf0b2, 0xf0cc) },
    { 0x86f0e5, 2, 0, IntroFlamesCreate, NULL },
};
const unsigned kdc_intro_versus_first_routine_count =
    sizeof(kdc_intro_versus_first_routines) / sizeof(kdc_intro_versus_first_routines[0]);
