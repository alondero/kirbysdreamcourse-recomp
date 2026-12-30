/* The second Kirby in the introductions of two-player courses: $86:C444-$86:DA20.
 *
 * His task, his four scenes (COURSE 16-19) and his ride on the star. The first Kirby of the
 * same scenes is in src/decomp_intro_versus_first.c; both run by their own waits and only
 * meet by timing.
 *
 * docs/course-introduction.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"
#include "decomp_intro_pictures.h"

enum {
    /* Memory and tables. */
    SECOND_KIRBY_SCENES = 0xc499,           /* by COURSE */
    COLORS_BACK_TWO = 0x86da15,             /* the six steps of IntroKirby2ColorsFade */

    /* Words of the second Kirby and of his rider. */
    SHADOW_ENDS = TASK_WORD_A, FADE_STEP = TASK_WORD_A, FADE_TIME = TASK_WORD_C,
    HEIGHT_UP = TASK_WORD_I, HEIGHT_DOWN = TASK_WORD_E, /* while he is stuck and kicks */
    FROM_STAR_X = TASK_WORD_C, FROM_STAR_Y = TASK_WORD_D,

    /* Words of the tasks that he makes. */
    WHICH_KIRBY = TASK_WORD_A, KIRBY_TASK = TASK_WORD_B, RIDE_STAR = TASK_WORD_B,
    GORDO_PATH = TASK_WORD_A,
    PARTICLE_TYPE = TASK_WORD_H, PARTICLE_PAUSE = TASK_WORD_D,

    /* Words of a foe and of the star that it becomes (src/decomp_course_foes.c). */
    FOE_HIT_BY = TASK_WORD_A, FOE_WAS_HIT = TASK_WORD_E, STAR_LEVEL = TASK_WORD_F,
    STAR_LEVEL_TIME = TASK_WORD_J, STAR_PICTURE_TIME = TASK_WORD_G, STAR_SPIN = TASK_CLONE_PARENT,

    /* Values. */
    TASK_STONE_LANDS = 0x1c, TASK_IMPACT_STAR = 0x30, TASK_STAR_FLICKER = 0x82,
    TASK_STAR_SPARK = 0x84, TASK_STAR_TRAIL = 0xc0, TASK_INTRO_SHADOW = 0xc7,
    TASK_INTRO_DIZZY_STARS = 0xcf, TASK_INTRO_GORDO = 0xd0, TASK_INTRO_RIDER_2 = 0xd7,
    TASK_INTRO_STONE_SPARK = 0xd8, SLEEP_LONG = 0x7fff,
    FASTER_UP = 0xf000,                     /* a sixteenth of a pixel per frame, with $FFFF */
    THIRD_TO_THE_LEFT = 0xab00,             /* a third of a pixel to the left, with $FFFF */
    BALL_TWO_COLOR = 0x92, BALL_COLOR_BYTES = 0xe, BALL_TWO_COLORS = 0xc788,
    BLACK_COLORS = 0xcc26,                  /* all black but for the outline */
    HOTTEST_COLORS_TWO = 0xc806,            /* dark red, the first step of the fade back */
    LAYOUTS_CHARACTER_2 = 0x92f3, FIGURE_2 = 0xb2b3, STARS = 0xb2c3, STARS_SMALL = 0xb2dd,
    STAR_RISING = 0xb305,
};

static RecompReturn IntroStoneSparkCreate(CpuState *cpu);

/* $86:C444: Task type $D5: the second Kirby, made by the first one's scene. Clears his
 * state, starts his shadow and jumps to the scene of COURSE. Only entries 16-19 are used;
 * 0-15 of the table jump back here. */
static RecompReturn IntroKirby2Task(CpuState *cpu) {
    /* His own pictures. */
    SetAbsY(cpu, 0xc444, TASK_LAYOUTS, LAYOUTS_CHARACTER_2);
    GUEST_CALL(JslBody(cpu, 0xc44a, TaskMotionClear));
    SetAbsY(cpu, 0xc44e, TASK_SPRITE_BUCKET, 2);
    SetTaskDraw(cpu, 0xc454, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0xc460, SHADOW_ENDS, 0);
    /* Clear the words of the task. */
    for (unsigned i = 0; i < 4; ++i)
        StaAbsY(cpu, (uint16_t)(0xc466 + 3 * i), (uint16_t)(TASK_WORD_D + 128 * i));
    /* The effects of player 1 are drawn behind him. */
    LdaAbsY(cpu, 0xc472, TASK_SPRITE_BUCKET);
    DecA(cpu, 0xc475);
    StaAbs(cpu, 0xc476, BALL_BUCKET_TWO);
    /* His shadow, of the second kind. */
    LdaImm(cpu, 0xc479, TASK_INTRO_SHADOW);
    GUEST_CALL(JslGuest(cpu, 0xc47c, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xc480, WHICH_KIRBY, 1);
    LdaDp(cpu, 0xc486, DP_TASK);
    StaAbsY(cpu, 0xc488, KIRBY_TASK);
    Tay(cpu, 0xc48b);
    /* One scene per course. */
    LdaAbs(cpu, 0xc48c, COURSE);
    CmpImm(cpu, 0xc48f, 0x20);
    while (Bcs(cpu, 0xc492)) {}
    AslA(cpu, 0xc494);
    Tax(cpu, 0xc495);
    return JmpTableAway(cpu, 0xc496, SECOND_KIRBY_SCENES);
}

/* $86:C4D9: Y = second Kirby. Two-player course 3: he knocks away one foe and hits the last
 * one, takes the wheel, rides through the scene four times, is thrown back and gets stuck in
 * the ground with his head. */
static RecompReturn IntroVersus3Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* He stands at the lower left. */
    TASK_PLACE(0xc4d9, 0x38, 0xb6);
    SetAbsY(cpu, 0xc4e0, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xc4e6, KIRBY_2_STANDS_BACK));
    LdyDp(cpu, 0xc4ed, DP_TASK);
    SLEEP(0xc4ef, 31);
    /* The jump to the upper right. */
    TASK_MOVE(0xc4f6, 0x20, 0, 2, 0);
    GUEST_CALL(QueueUpload(cpu, 0xc4ff, KIRBY_2_BALL));
    LdyDp(cpu, 0xc506, DP_TASK);
    SLEEP(0xc508, 41);
    /* He knocks the second foe away. */
    LdxAbs(cpu, 0xc50f, FOE_OBJECTS + 2);
    SetAbsX(cpu, 0xc512, FOE_HIT_BY, 1);
    SetAbsX(cpu, 0xc518, STAR_LEVEL, 0);
    IncA(cpu, 0xc51e);
    StaAbsX(cpu, 0xc51f, STAR_LEVEL_TIME);
    StaAbsX(cpu, 0xc522, STAR_PICTURE_TIME);
    StaAbsX(cpu, 0xc525, STAR_SPIN);
    /* He hits the first foe, which becomes the cup. */
    LdxAbs(cpu, 0xc528, FOE_OBJECTS);
    SetAbsX(cpu, 0xc52b, FOE_WAS_HIT, 1);
    StaAbs(cpu, 0xc531, CUP_OPEN);
    SLEEP(0xc534, 5);
    /* Thrown up, with a somersault. */
    TASK_MOVE_PULLED(0xc53b, 0x32, 0, 3, 0, 0xc0, 0x2a);
    SetAbsY(cpu, 0xc547, TASK_ANIMATION, 7);
    GUEST_CALL(QueueUpload(cpu, 0xc54d, KIRBY_2_JUMP_FRONT_RIGHT_1));
    LdyDp(cpu, 0xc554, DP_TASK);
    SLEEP(0xc556, 15);
    GUEST_CALL(QueueUpload(cpu, 0xc55d, KIRBY_2_JUMP_FRONT_RIGHT_6));
    LdyDp(cpu, 0xc564, DP_TASK);
    SLEEP(0xc566, 15);
    /* He lands, stands and looks back. */
    TASK_HALT(0xc56d);
    GUEST_CALL(QueueUpload(cpu, 0xc570, KIRBY_2_JUMP_FRONT_RIGHT_7));
    SLEEP(0xc577, 5);
    SetAbsY(cpu, 0xc57e, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xc584, KIRBY_2_STANDS_BACK));
    LdyDp(cpu, 0xc58b, DP_TASK);
    SLEEP(0xc58d, 23);
    SetAbsY(cpu, 0xc594, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xc59a, KIRBY_2_STANDS_BACK));
    SLEEP(0xc5a1, 3);
    GUEST_CALL(QueueUpload(cpu, 0xc5a8, KIRBY_2_STANDS_FRONT_RIGHT));
    SLEEP(0xc5af, 3);
    GUEST_CALL(QueueUpload(cpu, 0xc5b6, KIRBY_2_STANDS_RIGHT));
    SLEEP(0xc5bd, 3);
    /* A star: he takes an ability. His colors flash black. */
    LdaImm(cpu, 0xc5c4, 1);
    GUEST_CALL(JslBody(cpu, 0xc5c7, IntroAbilityStartFar));
    SLEEP(0xc5cb, 3);
    GUEST_CALL(CopyPalette(cpu, 0xc5d2, BALL_COLOR_BYTES, BLACK_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xc5df, DP_TASK);
    SLEEP(0xc5e1, 3);
    GUEST_CALL(CopyPalette(cpu, 0xc5e8, BALL_COLOR_BYTES, BALL_TWO_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xc5f5, DP_TASK);
    SLEEP(0xc5f7, 3);
    GUEST_CALL(CopyPalette(cpu, 0xc5fe, BALL_COLOR_BYTES, BLACK_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xc60b, DP_TASK);
    SLEEP(0xc60d, 3);
    /* The wheel and the round Kirby in turn. */
    SetAbsY(cpu, 0xc614, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xc61a, KIRBY_2_WHEEL_RIGHT_1));
    SLEEP(0xc621, 3);
    SetAbsY(cpu, 0xc628, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xc62e, KIRBY_2_BALL));
    SLEEP(0xc635, 3);
    SetAbsY(cpu, 0xc63c, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xc642, KIRBY_2_WHEEL_RIGHT_1));
    SLEEP(0xc649, 3);
    SetAbsY(cpu, 0xc650, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xc656, KIRBY_2_BALL));
    SLEEP(0xc65d, 3);
    SetAbsY(cpu, 0xc664, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xc66a, KIRBY_2_WHEEL_RIGHT_1));
    SLEEP(0xc671, 3);
    /* More flashes until the colors are back. */
    GUEST_CALL(CopyPalette(cpu, 0xc678, BALL_COLOR_BYTES, BALL_TWO_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xc685, DP_TASK);
    SLEEP(0xc687, 3);
    GUEST_CALL(CopyPalette(cpu, 0xc68e, BALL_COLOR_BYTES, BLACK_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xc69b, DP_TASK);
    SLEEP(0xc69d, 3);
    GUEST_CALL(CopyPalette(cpu, 0xc6a4, BALL_COLOR_BYTES, BALL_TWO_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xc6b1, DP_TASK);
    SLEEP(0xc6b3, 3);
    /* As a wheel he leaves at the right. */
    TASK_DRIFT(0xc6ba, 0x300, 0);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xc6c1, KIRBY_2_WHEEL_RIGHT_1));
        SLEEP(0xc6c8, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc6cf, KIRBY_2_WHEEL_RIGHT_2));
        SLEEP(0xc6d6, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc6dd, KIRBY_2_WHEEL_RIGHT_3));
        SLEEP(0xc6e4, 0);
        GUEST_CALL(QueueUpload(cpu, 0xc6eb, KIRBY_2_WHEEL_RIGHT_2));
        SLEEP(0xc6f2, 1);
        LdaAbsY(cpu, 0xc6f9, TASK_LOOPS_A);
        if (!Bne(cpu, 0xc6fc)) SetAbsY(cpu, 0xc6fe, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xc704, TASK_LOOPS_A);
        if (Beq(cpu, 0xc708)) break;
        JmpAbs(cpu, 0xc70a);
    }
    /* Off the screen for a moment. */
    TASK_DRIFT(0xc70d, 0, 0);
    SetAbsY(cpu, 0xc714, TASK_ANIMATION, 0xffff);
    SLEEP(0xc71a, 5);
    /* He comes back up the slope. */
    TASK_PLACE(0xc721, 0x50, 0xb0);
    TASK_MOVE(0xc728, 0x28, 0, 3, 0);
    SetAbsY(cpu, 0xc731, TASK_ANIMATION, 6);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xc737, KIRBY_2_WHEEL_BACK_RIGHT_1));
        SLEEP(0xc73e, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc745, KIRBY_2_WHEEL_BACK_RIGHT_2));
        SLEEP(0xc74c, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc753, KIRBY_2_WHEEL_BACK_RIGHT_3));
        SLEEP(0xc75a, 0);
        GUEST_CALL(QueueUpload(cpu, 0xc761, KIRBY_2_WHEEL_BACK_RIGHT_2));
        SLEEP(0xc768, 1);
        LdaAbsY(cpu, 0xc76f, TASK_LOOPS_A);
        if (!Bne(cpu, 0xc772)) SetAbsY(cpu, 0xc774, TASK_LOOPS_A, 0xb);
        DecTask(cpu, 0xc77a, TASK_LOOPS_A);
        if (Beq(cpu, 0xc77e)) break;
        JmpAbs(cpu, 0xc780);
    }
    TASK_MOVE(0xc783, 0, 0, 0, 0);
    SetAbsY(cpu, 0xc78c, TASK_ANIMATION, 0xffff);
    SLEEP(0xc792, 71);
    /* And straight up. */
    TASK_PLACE(0xc799, 0x58, 0xb0);
    TASK_DRIFT(0xc7a0, 0, -0x300);
    SetAbsY(cpu, 0xc7a7, TASK_ANIMATION, 6);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xc7ad, KIRBY_2_WHEEL_BACK_1));
        SLEEP(0xc7b4, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc7bb, KIRBY_2_WHEEL_BACK_2));
        SLEEP(0xc7c2, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc7c9, KIRBY_2_WHEEL_BACK_3));
        SLEEP(0xc7d0, 0);
        GUEST_CALL(QueueUpload(cpu, 0xc7d7, KIRBY_2_WHEEL_BACK_2));
        SLEEP(0xc7de, 1);
        LdaAbsY(cpu, 0xc7e5, TASK_LOOPS_A);
        if (!Bne(cpu, 0xc7e8)) SetAbsY(cpu, 0xc7ea, TASK_LOOPS_A, 9);
        DecTask(cpu, 0xc7f0, TASK_LOOPS_A);
        if (Beq(cpu, 0xc7f4)) break;
        JmpAbs(cpu, 0xc7f6);
    }
    TASK_DRIFT(0xc7f9, 0, 0);
    SetAbsY(cpu, 0xc800, TASK_ANIMATION, 0xffff);
    SLEEP(0xc806, 23);
    /* And from the right to the left. */
    TASK_PLACE(0xc80d, 0xea, 0x66);
    TASK_DRIFT(0xc814, -0x300, 0);
    SetAbsY(cpu, 0xc81b, TASK_ANIMATION, 7);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xc821, KIRBY_2_WHEEL_LEFT_1));
        SLEEP(0xc828, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc82f, KIRBY_2_WHEEL_LEFT_2));
        SLEEP(0xc836, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc83d, KIRBY_2_WHEEL_LEFT_3));
        SLEEP(0xc844, 0);
        GUEST_CALL(QueueUpload(cpu, 0xc84b, KIRBY_2_WHEEL_LEFT_2));
        SLEEP(0xc852, 1);
        LdaAbsY(cpu, 0xc859, TASK_LOOPS_A);
        if (!Bne(cpu, 0xc85c)) SetAbsY(cpu, 0xc85e, TASK_LOOPS_A, 8);
        DecTask(cpu, 0xc864, TASK_LOOPS_A);
        if (Beq(cpu, 0xc868)) break;
        JmpAbs(cpu, 0xc86a);
    }
    /* He is thrown back, with the star of a hit. */
    TASK_DRIFT(0xc86d, 0, 0);
    TASK_MOVE_PULLED(0xc874, 0x24, 0, 3, 0, 0xc0, 0x1c);
    LdaImm(cpu, 0xc880, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xc883, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xc887, TASK_PLAYER, 0);
    StzAbs(cpu, 0xc88d, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xc890, DP_TASK);
    LdaAbsX(cpu, 0xc892, TASK_SCREEN_Y);
    SubImm(cpu, 0xc895, 6);
    StaAbsY(cpu, 0xc899, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xc89c, TASK_SCREEN_X);
    SubImm(cpu, 0xc89f, 8);
    StaAbsY(cpu, 0xc8a3, TASK_SCREEN_X);
    Txy(cpu, 0xc8a6);
    SetAbsY(cpu, 0xc8a7, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xc8ad, KIRBY_2_HURT_BALL_1));
    LdyDp(cpu, 0xc8b4, DP_TASK);
    SLEEP(0xc8b6, 15);
    for (;;) {
        /* He rolls with his eyes shut. */
        GUEST_CALL(QueueUpload(cpu, 0xc8bd, KIRBY_2_HURT_BALL_2));
        SLEEP(0xc8c4, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc8cb, KIRBY_2_HURT_BALL_3));
        SLEEP(0xc8d2, 1);
        LdaAbsY(cpu, 0xc8d9, TASK_LOOPS_A);
        if (!Bne(cpu, 0xc8dc)) SetAbsY(cpu, 0xc8de, TASK_LOOPS_A, 8);
        DecTask(cpu, 0xc8e4, TASK_LOOPS_A);
        if (Beq(cpu, 0xc8e8)) break;
        JmpAbs(cpu, 0xc8ea);
    }
    /* He bounces twice. */
    TASK_HALT(0xc8ed);
    GUEST_CALL(QueueUpload(cpu, 0xc8f0, KIRBY_2_BALL_SQUASHED));
    SLEEP(0xc8f7, 4);
    GUEST_CALL(QueueUpload(cpu, 0xc8fe, KIRBY_2_BALL));
    SLEEP(0xc905, 0);
    TASK_MOVE_PULLED(0xc90c, 0x24, 0, 1, 0, 0xc0, 0xc);
    SLEEP(0xc918, 27);
    /* In the last arc he flickers with a frizzy outline. */
    TASK_MOVE_PULLED(0xc91f, 0x4c, 0, 2, 0, 0xc0, 0x15);
    for (;;) {
        SetAbsY(cpu, 0xc92b, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xc931, KIRBY_2_SHOCKED_1));
        SLEEP(0xc938, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc93f, KIRBY_2_SHOCKED_2));
        SLEEP(0xc946, 1);
        SetAbsY(cpu, 0xc94d, TASK_ANIMATION, 7);
        GUEST_CALL(QueueUpload(cpu, 0xc953, KIRBY_2_SHOCKED_1));
        SLEEP(0xc95a, 1);
        GUEST_CALL(QueueUpload(cpu, 0xc961, KIRBY_2_SHOCKED_2));
        SLEEP(0xc968, 1);
        LdaAbsY(cpu, 0xc96f, TASK_LOOPS_A);
        if (!Bne(cpu, 0xc972)) SetAbsY(cpu, 0xc974, TASK_LOOPS_A, 7);
        DecTask(cpu, 0xc97a, TASK_LOOPS_A);
        if (Beq(cpu, 0xc97e)) break;
        JmpAbs(cpu, 0xc980);
    }
    /* His head is stuck in the ground; stars turn above him. */
    TASK_HALT(0xc983);
    LdxAbsY(cpu, 0xc986, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xc989, TASK_SCREEN_Y);
    Tay(cpu, 0xc98c);
    LdaImm(cpu, 0xc98d, TASK_INTRO_DIZZY_STARS);
    GUEST_CALL(JslGuest(cpu, 0xc990, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0xc994, DP_TASK);
    StaAbsY(cpu, 0xc996, KIRBY_TASK);
    Tay(cpu, 0xc999);
    /* He kicks, up and down by two pixels. */
    LdaAbsY(cpu, 0xc99a, TASK_SCREEN_X);
    SubImm(cpu, 0xc99d, 2);
    StaAbsY(cpu, 0xc9a1, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xc9a4, TASK_SCREEN_Y);
    SubImm(cpu, 0xc9a7, 4);
    StaAbsY(cpu, 0xc9ab, HEIGHT_UP);
    AddImm(cpu, 0xc9ae, 2);
    StaAbsY(cpu, 0xc9b2, HEIGHT_DOWN);
    for (;;) {
        LdaAbsY(cpu, 0xc9b5, HEIGHT_UP);
        StaAbsY(cpu, 0xc9b8, TASK_SCREEN_Y);
        SetAbsY(cpu, 0xc9bb, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xc9c1, KIRBY_2_JUMP_FRONT_RIGHT_3));
        SLEEP(0xc9c8, 3);
        LdaAbsY(cpu, 0xc9cf, HEIGHT_DOWN);
        StaAbsY(cpu, 0xc9d2, TASK_SCREEN_Y);
        SetAbsY(cpu, 0xc9d5, TASK_ANIMATION, 0);
        GUEST_CALL(QueueUpload(cpu, 0xc9db, KIRBY_2_KICKS));
        SLEEP(0xc9e2, 3);
        LdaAbsY(cpu, 0xc9e9, TASK_LOOPS_A);
        if (!Bne(cpu, 0xc9ec)) SetAbsY(cpu, 0xc9ee, TASK_LOOPS_A, 9);
        DecTask(cpu, 0xc9f4, TASK_LOOPS_A);
        if (!Beq(cpu, 0xc9f8)) {
            JmpAbs(cpu, 0xc9fa);
            continue;
        }
        /* Done, but he goes on kicking. */
        IncAbs(cpu, 0xc9fd, INTRO_DONE);
        Bra(cpu, 0xca00);
    }
    }
}

/* $86:CA02: Y = second Kirby. Two-player course 4: he is hit and rolls, jumps, turns to
 * stone, slides, climbs back up and runs past the last foe, which he knocks away. */
static RecompReturn IntroVersus4Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* This scene scrolls: he has a place on the course. */
    SetTaskDraw(cpu, 0xca02, AT(TaskMotionDrawWorld));
    /* He looks around for a while. */
    TASK_PLACE(0xca0e, 0x80, 0x88);
    SetAbsY(cpu, 0xca15, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xca1b, KIRBY_2_STANDS_FRONT));
    LdyDp(cpu, 0xca22, DP_TASK);
    SLEEP(0xca24, 15);
    SetAbsY(cpu, 0xca2b, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xca31, KIRBY_2_STANDS_FRONT_RIGHT));
    LdyDp(cpu, 0xca38, DP_TASK);
    SLEEP(0xca3a, 15);
    GUEST_CALL(QueueUpload(cpu, 0xca41, KIRBY_2_STANDS_RIGHT));
    LdyDp(cpu, 0xca48, DP_TASK);
    SLEEP(0xca4a, 15);
    SetAbsY(cpu, 0xca51, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xca57, KIRBY_2_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xca5e, DP_TASK);
    SLEEP(0xca60, 15);
    GUEST_CALL(QueueUpload(cpu, 0xca67, KIRBY_2_STANDS_BACK));
    LdyDp(cpu, 0xca6e, DP_TASK);
    SLEEP(0xca70, 15);
    SetAbsY(cpu, 0xca77, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xca7d, KIRBY_2_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xca84, DP_TASK);
    SLEEP(0xca86, 79);
    SetAbsY(cpu, 0xca8d, TASK_ANIMATION, 0);
    /* He is hit and rolls to the upper left, slower and slower, with the star of a hit. */
    TASK_MOVE(0xca93, 0x76, 0, 1, -2);
    LdaImm(cpu, 0xca9c, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xca9f, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xcaa3, TASK_PLAYER, 0);
    StzAbs(cpu, 0xcaa9, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xcaac, DP_TASK);
    LdaAbsX(cpu, 0xcaae, TASK_SCREEN_Y);
    SubImm(cpu, 0xcab1, 0x10);
    StaAbsY(cpu, 0xcab5, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xcab8, TASK_SCREEN_X);
    AddImm(cpu, 0xcabb, 6);
    StaAbsY(cpu, 0xcabf, TASK_SCREEN_X);
    Txy(cpu, 0xcac2);
    GUEST_CALL(QueueUpload(cpu, 0xcac3, KIRBY_2_HURT_BALL_1));
    LdyDp(cpu, 0xcaca, DP_TASK);
    SLEEP(0xcacc, 15);
    for (;;) {
        /* He rolls with his eyes shut. */
        GUEST_CALL(QueueUpload(cpu, 0xcad3, KIRBY_2_HURT_BALL_2));
        SLEEP(0xcada, 1);
        GUEST_CALL(QueueUpload(cpu, 0xcae1, KIRBY_2_HURT_BALL_3));
        SLEEP(0xcae8, 1);
        LdaAbsY(cpu, 0xcaef, TASK_LOOPS_A);
        if (!Bne(cpu, 0xcaf2)) SetAbsY(cpu, 0xcaf4, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xcafa, TASK_LOOPS_A);
        if (Beq(cpu, 0xcafe)) break;
        JmpAbs(cpu, 0xcb00);
    }
    /* A Gordo flies past. */
    LdxImm(cpu, 0xcb03, 0xa0);
    LdyImm(cpu, 0xcb06, 0xd0);
    LdaImm(cpu, 0xcb09, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xcb0c, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xcb10, GORDO_PATH, 6);
    LdyDp(cpu, 0xcb16, DP_TASK);
    /* He stops, gets up and looks around. */
    TASK_HALT(0xcb18);
    GUEST_CALL(QueueUpload(cpu, 0xcb1b, KIRBY_2_BALL));
    SLEEP(0xcb22, 11);
    GUEST_CALL(QueueUpload(cpu, 0xcb29, KIRBY_2_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xcb30, DP_TASK);
    SLEEP(0xcb32, 15);
    SetAbsY(cpu, 0xcb39, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xcb3f, KIRBY_2_STANDS_RIGHT));
    SLEEP(0xcb46, 5);
    GUEST_CALL(QueueUpload(cpu, 0xcb4d, KIRBY_2_STANDS_FRONT_RIGHT));
    SLEEP(0xcb54, 5);
    SetAbsY(cpu, 0xcb5b, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xcb61, KIRBY_2_STANDS_FRONT));
    SLEEP(0xcb68, 5);
    GUEST_CALL(QueueUpload(cpu, 0xcb6f, KIRBY_2_STANDS_FRONT_RIGHT));
    LdyDp(cpu, 0xcb76, DP_TASK);
    SLEEP(0xcb78, 37);
    /* A jump to the right. */
    TASK_MOVE_PULLED(0xcb7f, 0x30, 0, 2, 0, 0xc0, 0xe);
    GUEST_CALL(QueueUpload(cpu, 0xcb8b, KIRBY_2_BALL));
    LdyDp(cpu, 0xcb92, DP_TASK);
    SLEEP(0xcb94, 51);
    TASK_HALT(0xcb9b);
    /* A star: he takes an ability in the air. His colors flash black. */
    LdaImm(cpu, 0xcb9e, 1);
    GUEST_CALL(JslBody(cpu, 0xcba1, IntroAbilityStartFar));
    SLEEP(0xcba5, 3);
    GUEST_CALL(CopyPalette(cpu, 0xcbac, BALL_COLOR_BYTES, BLACK_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xcbb9, DP_TASK);
    SLEEP(0xcbbb, 3);
    GUEST_CALL(CopyPalette(cpu, 0xcbc2, BALL_COLOR_BYTES, BALL_TWO_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xcbcf, DP_TASK);
    SLEEP(0xcbd1, 3);
    GUEST_CALL(CopyPalette(cpu, 0xcbd8, BALL_COLOR_BYTES, BLACK_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xcbe5, DP_TASK);
    SLEEP(0xcbe7, 3);
    /* The stone and the round Kirby in turn. */
    SetAbsY(cpu, 0xcbee, TASK_ANIMATION, 2);
    GUEST_CALL(QueueUpload(cpu, 0xcbf4, KIRBY_2_STONE));
    SLEEP(0xcbfb, 3);
    SetAbsY(cpu, 0xcc02, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xcc08, KIRBY_2_BALL));
    SLEEP(0xcc0f, 3);
    SetAbsY(cpu, 0xcc16, TASK_ANIMATION, 2);
    GUEST_CALL(QueueUpload(cpu, 0xcc1c, KIRBY_2_STONE));
    SLEEP(0xcc23, 3);
    SetAbsY(cpu, 0xcc2a, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xcc30, KIRBY_2_BALL));
    SLEEP(0xcc37, 3);
    SetAbsY(cpu, 0xcc3e, TASK_ANIMATION, 2);
    GUEST_CALL(QueueUpload(cpu, 0xcc44, KIRBY_2_STONE));
    SLEEP(0xcc4b, 3);
    /* More flashes until the colors are back. */
    GUEST_CALL(CopyPalette(cpu, 0xcc52, BALL_COLOR_BYTES, BALL_TWO_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xcc5f, DP_TASK);
    SLEEP(0xcc61, 3);
    GUEST_CALL(CopyPalette(cpu, 0xcc68, BALL_COLOR_BYTES, BLACK_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xcc75, DP_TASK);
    SLEEP(0xcc77, 3);
    GUEST_CALL(CopyPalette(cpu, 0xcc7e, BALL_COLOR_BYTES, BALL_TWO_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xcc8b, DP_TASK);
    SLEEP(0xcc8d, 3);
    /* The stone falls and hits the ground with stars. */
    TASK_PULLED(0xcc94, 0xc0, 0x10);
    SLEEP(0xcc9a, 35);
    LdaAbsY(cpu, 0xcca1, TASK_SCREEN_X);
    StaAbs(cpu, 0xcca4, BALL_SPRITE_X_TWO);
    LdaAbsY(cpu, 0xcca7, TASK_SCREEN_Y);
    StaAbs(cpu, 0xccaa, BALL_SPRITE_Y_TWO);
    LdaImm(cpu, 0xccad, TASK_STONE_LANDS);
    GUEST_CALL(JslGuest(cpu, 0xccb0, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xccb4, TASK_PLAYER, 2);
    LdyDp(cpu, 0xccba, DP_TASK);
    TASK_PULLED(0xccbc, 0, 0);
    SLEEP(0xccc2, 41);
    /* The stone rises again for 16 frames. */
    TASK_DRIFT(0xccc9, 0, -0xc0);
    SLEEP(0xccd0, 15);
    TASK_DRIFT(0xccd7, 0, 0);
    SLEEP(0xccde, 21);
    /* He is thrown to the right and falls over the edge. */
    TASK_MOVE_PULLED(0xcce5, 0x1c, 0, 2, 0, 0xc0, 0x1e);
    SLEEP(0xccf1, 49);
    TASK_HALT(0xccf8);
    SLEEP(0xccfb, 29);
    /* The jump back up onto the edge. */
    TASK_MOVE_PULLED(0xcd02, 0x48, 0, 3, 0, 0xc0, 0x10);
    SetAbsY(cpu, 0xcd0e, TASK_ANIMATION, 7);
    GUEST_CALL(QueueUpload(cpu, 0xcd14, KIRBY_2_JUMP_BACK_RIGHT_1));
    LdyDp(cpu, 0xcd1b, DP_TASK);
    SLEEP(0xcd1d, 31);
    /* A somersault, then he lands. */
    GUEST_CALL(QueueUpload(cpu, 0xcd24, KIRBY_2_JUMP_BACK_RIGHT_2));
    SLEEP(0xcd2b, 3);
    GUEST_CALL(QueueUpload(cpu, 0xcd32, KIRBY_2_JUMP_BACK_RIGHT_3));
    SLEEP(0xcd39, 3);
    GUEST_CALL(QueueUpload(cpu, 0xcd40, KIRBY_2_JUMP_BACK_RIGHT_4));
    SLEEP(0xcd47, 3);
    GUEST_CALL(QueueUpload(cpu, 0xcd4e, KIRBY_2_JUMP_BACK_RIGHT_5));
    SLEEP(0xcd55, 3);
    GUEST_CALL(QueueUpload(cpu, 0xcd5c, KIRBY_2_JUMP_BACK_RIGHT_6));
    LdyDp(cpu, 0xcd63, DP_TASK);
    SLEEP(0xcd65, 15);
    TASK_HALT(0xcd6c);
    GUEST_CALL(QueueUpload(cpu, 0xcd6f, KIRBY_2_JUMP_BACK_RIGHT_7));
    SLEEP(0xcd76, 5);
    /* He runs to the upper left; six pictures, three times. */
    TASK_DRIFT(0xcd7d, -0x200, -0xc0);
    LdaAbsY(cpu, 0xcd84, TASK_SPRITE_BUCKET);
    IncA(cpu, 0xcd87);
    StaAbsY(cpu, 0xcd88, TASK_SPRITE_BUCKET);
    SetAbsY(cpu, 0xcd8b, TASK_ANIMATION, 0);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xcd91, KIRBY_2_WALKS_AWAY_2));
        SLEEP(0xcd98, 1);
        GUEST_CALL(JsrBody(cpu, 0xcd9f, IntroStoneSparkCreate));
        GUEST_CALL(QueueUpload(cpu, 0xcda2, KIRBY_2_WALKS_AWAY_3));
        SLEEP(0xcda9, 1);
        GUEST_CALL(QueueUpload(cpu, 0xcdb0, KIRBY_2_WALKS_AWAY_4));
        SLEEP(0xcdb7, 1);
        GUEST_CALL(QueueUpload(cpu, 0xcdbe, KIRBY_2_WALKS_AWAY_5));
        SLEEP(0xcdc5, 1);
        GUEST_CALL(QueueUpload(cpu, 0xcdcc, KIRBY_2_WALKS_AWAY_6));
        SLEEP(0xcdd3, 1);
        GUEST_CALL(QueueUpload(cpu, 0xcdda, KIRBY_2_WALKS_AWAY_7));
        SLEEP(0xcde1, 1);
        LdaAbsY(cpu, 0xcde8, TASK_LOOPS_A);
        if (!Bne(cpu, 0xcdeb)) SetAbsY(cpu, 0xcded, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xcdf3, TASK_LOOPS_A);
        if (Beq(cpu, 0xcdf7)) break;
        JmpAbs(cpu, 0xcdf9);
    }
    /* He knocks the first foe away and leaves a spark. */
    LdxAbs(cpu, 0xcdfc, FOE_OBJECTS);
    SetAbsX(cpu, 0xcdff, FOE_HIT_BY, 1);
    SetAbsX(cpu, 0xce05, STAR_LEVEL, 0);
    IncA(cpu, 0xce0b);
    StaAbsX(cpu, 0xce0c, STAR_LEVEL_TIME);
    StaAbsX(cpu, 0xce0f, STAR_PICTURE_TIME);
    StaAbsX(cpu, 0xce12, STAR_SPIN);
    GUEST_CALL(JsrBody(cpu, 0xce15, IntroStoneSparkCreate));
    /* A somersault behind the others. */
    SetAbsY(cpu, 0xce18, TASK_ANIMATION, 7);
    GUEST_CALL(QueueUpload(cpu, 0xce1e, KIRBY_2_JUMP_BACK_RIGHT_1));
    SLEEP(0xce25, 3);
    GUEST_CALL(QueueUpload(cpu, 0xce2c, KIRBY_2_JUMP_BACK_RIGHT_2));
    SLEEP(0xce33, 1);
    SetAbsY(cpu, 0xce3a, TASK_SPRITE_BUCKET, 5);
    SLEEP(0xce40, 1);
    GUEST_CALL(QueueUpload(cpu, 0xce47, KIRBY_2_JUMP_BACK_RIGHT_3));
    SLEEP(0xce4e, 3);
    TASK_DRIFT(0xce55, 0, 0);
    /* He stands; the first Kirby ends the scene. */
    SLEEP(0xce5c, 19);
    SetAbsY(cpu, 0xce63, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xce69, KIRBY_2_STANDS_FRONT));
    LdyDp(cpu, 0xce70, DP_TASK);
    /* Rest for ever. */
    LdyDp(cpu, 0xce72, DP_TASK);
    SetAbsY(cpu, 0xce74, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xce7a, IntroVersus4Second);
    return Rtl(cpu, 0xce86);
    }
}

/* $86:CE87: Y = second Kirby. Makes one spark (task $D8) at his place. */
static RecompReturn IntroStoneSparkCreate(CpuState *cpu) {
    LdxAbsY(cpu, 0xce87, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xce8a, TASK_SCREEN_Y);
    Tay(cpu, 0xce8d);
    /* Draw order of player 1. */
    LdaImm(cpu, 0xce8e, TASK_INTRO_STONE_SPARK);
    GUEST_CALL(JslGuest(cpu, 0xce91, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xce95, TASK_PLAYER, 2);
    LdyDp(cpu, 0xce9b, DP_TASK);
    return Rts(cpu, 0xce9d);
}

/* $86:CE9E: Y = second Kirby. Two-player course 2: he is knocked about, curves through two
 * foes, falls into the cup and comes back as the winner's star. */
static RecompReturn IntroVersus2Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* He stands and looks around. */
    TASK_PLACE(0xce9e, 0x98, 0x88);
    SetAbsY(cpu, 0xcea5, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xceab, KIRBY_2_STANDS_RIGHT));
    LdyDp(cpu, 0xceb2, DP_TASK);
    SLEEP(0xceb4, 15);
    GUEST_CALL(QueueUpload(cpu, 0xcebb, KIRBY_2_STANDS_FRONT_RIGHT));
    LdyDp(cpu, 0xcec2, DP_TASK);
    SLEEP(0xcec4, 15);
    SetAbsY(cpu, 0xcecb, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xced1, KIRBY_2_STANDS_FRONT));
    LdyDp(cpu, 0xced8, DP_TASK);
    SLEEP(0xceda, 23);
    /* He is hit, with a star, and rolls to the right. */
    TASK_MOVE_PULLED(0xcee1, 0x36, 0, 2, 0, 0xc0, 0xc);
    LdaImm(cpu, 0xceed, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xcef0, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xcef4, TASK_PLAYER, 0);
    StzAbs(cpu, 0xcefa, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xcefd, DP_TASK);
    LdaAbsX(cpu, 0xceff, TASK_SCREEN_Y);
    SubImm(cpu, 0xcf02, 8);
    StaAbsY(cpu, 0xcf06, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xcf09, TASK_SCREEN_X);
    StaAbsY(cpu, 0xcf0c, TASK_SCREEN_X);
    Txy(cpu, 0xcf0f);
    GUEST_CALL(QueueUpload(cpu, 0xcf10, KIRBY_2_HURT_BALL_1));
    LdyDp(cpu, 0xcf17, DP_TASK);
    SLEEP(0xcf19, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xcf20, KIRBY_2_HURT_BALL_2));
        SLEEP(0xcf27, 1);
        GUEST_CALL(QueueUpload(cpu, 0xcf2e, KIRBY_2_HURT_BALL_3));
        SLEEP(0xcf35, 1);
        LdaAbsY(cpu, 0xcf3c, TASK_LOOPS_A);
        if (!Bne(cpu, 0xcf3f)) SetAbsY(cpu, 0xcf41, TASK_LOOPS_A, 0xb);
        DecTask(cpu, 0xcf47, TASK_LOOPS_A);
        if (Beq(cpu, 0xcf4b)) break;
        JmpAbs(cpu, 0xcf4d);
    }
    /* Back to the left in a bounce. */
    TASK_MOVE_PULLED(0xcf50, 0x60, 0, 2, 0, 0xc0, 0x1b);
    LdaImm(cpu, 0xcf5c, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xcf5f, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xcf63, TASK_PLAYER, 0);
    StzAbs(cpu, 0xcf69, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xcf6c, DP_TASK);
    LdaAbsX(cpu, 0xcf6e, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xcf71, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xcf74, TASK_SCREEN_X);
    AddImm(cpu, 0xcf77, 6);
    StaAbsY(cpu, 0xcf7b, TASK_SCREEN_X);
    Txy(cpu, 0xcf7e);
    GUEST_CALL(QueueUpload(cpu, 0xcf7f, KIRBY_2_HURT_BALL_1));
    LdyDp(cpu, 0xcf86, DP_TASK);
    SLEEP(0xcf88, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xcf8f, KIRBY_2_HURT_BALL_2));
        SLEEP(0xcf96, 1);
        GUEST_CALL(QueueUpload(cpu, 0xcf9d, KIRBY_2_HURT_BALL_3));
        SLEEP(0xcfa4, 1);
        LdaAbsY(cpu, 0xcfab, TASK_LOOPS_A);
        if (!Bne(cpu, 0xcfae)) SetAbsY(cpu, 0xcfb0, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xcfb6, TASK_LOOPS_A);
        if (Beq(cpu, 0xcfba)) break;
        JmpAbs(cpu, 0xcfbc);
    }
    /* And to the right again. */
    TASK_MOVE_PULLED(0xcfbf, 0x36, 0, 2, 0, 0xc0, 0x1e);
    GUEST_CALL(QueueUpload(cpu, 0xcfcb, KIRBY_2_HURT_BALL_1));
    LdyDp(cpu, 0xcfd2, DP_TASK);
    SLEEP(0xcfd4, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xcfdb, KIRBY_2_HURT_BALL_2));
        SLEEP(0xcfe2, 1);
        GUEST_CALL(QueueUpload(cpu, 0xcfe9, KIRBY_2_HURT_BALL_3));
        SLEEP(0xcff0, 1);
        LdaAbsY(cpu, 0xcff7, TASK_LOOPS_A);
        if (!Bne(cpu, 0xcffa)) SetAbsY(cpu, 0xcffc, TASK_LOOPS_A, 7);
        DecTask(cpu, 0xd002, TASK_LOOPS_A);
        if (Beq(cpu, 0xd006)) break;
        JmpAbs(cpu, 0xd008);
    }
    /* He stops, gets up and looks around. */
    TASK_HALT(0xd00b);
    GUEST_CALL(QueueUpload(cpu, 0xd00e, KIRBY_2_BALL));
    SLEEP(0xd015, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd01c, KIRBY_2_STANDS_FRONT));
    LdyDp(cpu, 0xd023, DP_TASK);
    SLEEP(0xd025, 15);
    SetAbsY(cpu, 0xd02c, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xd032, KIRBY_2_STANDS_FRONT_RIGHT));
    SLEEP(0xd039, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd040, KIRBY_2_STANDS_RIGHT));
    SLEEP(0xd047, 7);
    SetAbsY(cpu, 0xd04e, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd054, KIRBY_2_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xd05b, DP_TASK);
    SLEEP(0xd05d, 15);
    /* A roll in a wide curve. */
    TASK_MOVE(0xd064, 0x58, 0x190, 2, -2);
    GUEST_CALL(QueueUpload(cpu, 0xd06d, KIRBY_2_BALL));
    LdyDp(cpu, 0xd074, DP_TASK);
    SLEEP(0xd076, 5);
    /* He knocks the second foe away. */
    LdxAbs(cpu, 0xd07d, FOE_OBJECTS + 2);
    SetAbsX(cpu, 0xd080, FOE_HIT_BY, 1);
    SetAbsX(cpu, 0xd086, STAR_LEVEL, 0);
    IncA(cpu, 0xd08c);
    StaAbsX(cpu, 0xd08d, STAR_LEVEL_TIME);
    StaAbsX(cpu, 0xd090, STAR_PICTURE_TIME);
    StaAbsX(cpu, 0xd093, STAR_SPIN);
    SLEEP(0xd096, 33);
    /* And the third. */
    LdxAbs(cpu, 0xd09d, FOE_OBJECTS + 4);
    SetAbsX(cpu, 0xd0a0, FOE_HIT_BY, 1);
    SetAbsX(cpu, 0xd0a6, STAR_LEVEL, 0);
    IncA(cpu, 0xd0ac);
    StaAbsX(cpu, 0xd0ad, STAR_LEVEL_TIME);
    StaAbsX(cpu, 0xd0b0, STAR_PICTURE_TIME);
    StaAbsX(cpu, 0xd0b3, STAR_SPIN);
    SLEEP(0xd0b6, 27);
    /* He stops and looks for the cup. */
    TASK_HALT(0xd0bd);
    GUEST_CALL(QueueUpload(cpu, 0xd0c0, KIRBY_2_STANDS_FRONT));
    LdyDp(cpu, 0xd0c7, DP_TASK);
    SLEEP(0xd0c9, 15);
    SetAbsY(cpu, 0xd0d0, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xd0d6, KIRBY_2_STANDS_FRONT_RIGHT));
    SLEEP(0xd0dd, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd0e4, KIRBY_2_STANDS_RIGHT));
    SLEEP(0xd0eb, 7);
    SetAbsY(cpu, 0xd0f2, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd0f8, KIRBY_2_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xd0ff, DP_TASK);
    SLEEP(0xd101, 15);
    SetAbsY(cpu, 0xd108, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xd10e, KIRBY_2_STANDS_RIGHT));
    LdyDp(cpu, 0xd115, DP_TASK);
    SLEEP(0xd117, 23);
    SetAbsY(cpu, 0xd11e, TASK_ANIMATION, 0);
    /* A roll into the cup, with the star of a hit. */
    TASK_MOVE(0xd124, 0xfa, 0, 2, -9);
    LdaImm(cpu, 0xd12d, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xd130, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xd134, TASK_PLAYER, 0);
    StzAbs(cpu, 0xd13a, IMPACT_STAR_REPEATS);
    LdxDp(cpu, 0xd13d, DP_TASK);
    LdaAbsX(cpu, 0xd13f, TASK_SCREEN_Y);
    SubImm(cpu, 0xd142, 8);
    StaAbsY(cpu, 0xd146, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xd149, TASK_SCREEN_X);
    SubImm(cpu, 0xd14c, 8);
    StaAbsY(cpu, 0xd150, TASK_SCREEN_X);
    Txy(cpu, 0xd153);
    GUEST_CALL(QueueUpload(cpu, 0xd154, KIRBY_2_HURT_BALL_1));
    LdyDp(cpu, 0xd15b, DP_TASK);
    SLEEP(0xd15d, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xd164, KIRBY_2_HURT_BALL_2));
        SLEEP(0xd16b, 1);
        GUEST_CALL(QueueUpload(cpu, 0xd172, KIRBY_2_HURT_BALL_3));
        SLEEP(0xd179, 1);
        LdaAbsY(cpu, 0xd180, TASK_LOOPS_A);
        if (!Bne(cpu, 0xd183)) SetAbsY(cpu, 0xd185, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xd18b, TASK_LOOPS_A);
        if (Beq(cpu, 0xd18f)) break;
        JmpAbs(cpu, 0xd191);
    }
    /* He falls in: behind the rim, and the cup closes. */
    TASK_MOVE_PULLED(0xd194, 0xfa, 0, 1, -1, 0xc0, 0x40);
    SetAbsY(cpu, 0xd1a0, TASK_SPRITE_BUCKET, 8);
    GUEST_CALL(QueueUpload(cpu, 0xd1a6, KIRBY_2_BALL));
    SLEEP(0xd1ad, 11);
    StzAbs(cpu, 0xd1b4, CUP_OPEN);
    /* An empty cup for a while. */
    TASK_HALT(0xd1b7);
    SLEEP(0xd1ba, 143);
    TASK_MOVE(0xd1c1, 0x40, 0, 0, 0x40);
    /* From here this task draws the star that comes out of the cup. */
    SetTaskDraw(cpu, 0xd1ca, AT(KdcHleSpriteDrawWorld));
    SetAbsY(cpu, 0xd1d6, TASK_SPRITE_BUCKET, 2);
    GUEST_CALL(QueueUpload(cpu, 0xd1dc, KIRBY_2_STAR_AND_RIDER));
    LdyDp(cpu, 0xd1e3, DP_TASK);
    SetAbsY(cpu, 0xd1e5, TASK_LAYOUTS, STAR_RISING);
    SetAbsY(cpu, 0xd1eb, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xd1f1, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xd1f4, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xd1f7, TASK_VELOCITY_Y_FRACTION);
    /* Its place is at the cup, the first foe's place. */
    LdxAbs(cpu, 0xd1fa, FOE_OBJECTS);
    LdaAbsX(cpu, 0xd1fd, TASK_SCREEN_Y);
    AddImm(cpu, 0xd200, 0xfffc);
    StaAbsY(cpu, 0xd204, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xd207, TASK_SCREEN_X);
    AddImm(cpu, 0xd20a, 0x20);
    StaAbsY(cpu, 0xd20e, TASK_SCREEN_X);
    SetAbsY(cpu, 0xd211, TASK_ANIMATION, 0);
    SLEEP(0xd217, 1);
    /* It shoots up. */
    SetAbsY(cpu, 0xd21e, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xd224, TASK_VELOCITY_Y, 0xfffc);
    SetAbsY(cpu, 0xd22a, TASK_ANIMATION, 1);
    SLEEP(0xd230, 5);
    /* It stops and turns into a star, six pictures. */
    SetAbsY(cpu, 0xd237, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xd23d, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xd240, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xd243, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xd246, TASK_ANIMATION, 2);
    SLEEP(0xd24c, 1);
    SetAbsY(cpu, 0xd253, TASK_ANIMATION, 3);
    SLEEP(0xd259, 1);
    SetAbsY(cpu, 0xd260, TASK_ANIMATION, 4);
    SLEEP(0xd266, 11);
    SetAbsY(cpu, 0xd26d, TASK_ANIMATION, 5);
    SLEEP(0xd273, 1);
    SetAbsY(cpu, 0xd27a, TASK_ANIMATION, 6);
    SLEEP(0xd280, 1);
    SetAbsY(cpu, 0xd287, TASK_LAYOUTS, STARS_SMALL);
    SetAbsY(cpu, 0xd28d, TASK_ANIMATION, 1);
    SLEEP(0xd293, 1);
    /* The second Kirby tumbles out onto the star. */
    LdaAbsY(cpu, 0xd29a, TASK_SCREEN_X);
    AddImm(cpu, 0xd29d, 5);
    Tax(cpu, 0xd2a1);
    LdaAbsY(cpu, 0xd2a2, TASK_SCREEN_Y);
    Tay(cpu, 0xd2a5);
    LdaImm(cpu, 0xd2a6, TASK_INTRO_RIDER_2);
    GUEST_CALL(JslGuest(cpu, 0xd2a9, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0xd2ad, DP_TASK);
    StaAbsY(cpu, 0xd2af, RIDE_STAR);
    /* The star flickers. */
    GUEST_CALL(CreateTask(cpu, 0xd2b2, TASK_STAR_FLICKER));
    LdyDp(cpu, 0xd2b9, DP_TASK);
    /* Small and large star in turn. */
    SetAbsY(cpu, 0xd2bb, TASK_LAYOUTS, STAR_RISING);
    SetAbsY(cpu, 0xd2c1, TASK_ANIMATION, 7);
    SLEEP(0xd2c7, 1);
    SetAbsY(cpu, 0xd2ce, TASK_LAYOUTS, STARS);
    SetAbsY(cpu, 0xd2d4, TASK_ANIMATION, 1);
    SLEEP(0xd2da, 1);
    SetAbsY(cpu, 0xd2e1, TASK_LAYOUTS, STAR_RISING);
    SetAbsY(cpu, 0xd2e7, TASK_ANIMATION, 7);
    SLEEP(0xd2ed, 1);
    SetAbsY(cpu, 0xd2f4, TASK_LAYOUTS, STARS);
    SetAbsY(cpu, 0xd2fa, TASK_ANIMATION, 1);
    SetAbsY(cpu, 0xd300, TASK_SPRITE_BUCKET, 3);
    SLEEP(0xd306, 9);
    /* Player 1 has won; the trail of stars behind it. */
    SetAbs(cpu, 0xd30d, HOLE_WINNER, 1);
    LdaImm(cpu, 0xd313, TASK_STAR_TRAIL);
    GUEST_CALL(JslGuest(cpu, 0xd316, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xd31a, PARTICLE_TYPE, TASK_STAR_SPARK);
    SetAbsY(cpu, 0xd320, PARTICLE_PAUSE, 4);
    LdaDp(cpu, 0xd326, DP_TASK);
    StaAbsY(cpu, 0xd328, RIDE_STAR);
    Tay(cpu, 0xd32b);
    /* It rises, faster and faster, for 120 frames. */
    IncAbs(cpu, 0xd32c, PLAYER_SINKING);
    SetAbsY(cpu, 0xd32f, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xd335, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xd33b, TASK_LOOPS, 0x78);
    for (;;) {
        SLEEP(0xd341, 0);
        LdaImm(cpu, 0xd348, FASTER_UP);
        AddAbsY(cpu, 0xd34b, TASK_VELOCITY_Y_FRACTION);
        StaAbsY(cpu, 0xd34f, TASK_VELOCITY_Y_FRACTION);
        LdaImm(cpu, 0xd352, 0xffff);
        AdcAbsY(cpu, 0xd355, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xd358, TASK_VELOCITY_Y);
        DecTask(cpu, 0xd35b, TASK_LOOPS);
        if (Beq(cpu, 0xd35f)) break;
        JmpAbs(cpu, 0xd361);
    }
    /* It is gone: end the trail. */
    SetAbs(cpu, 0xd364, STAR_GONE, 1);
    LdyDp(cpu, 0xd36a, DP_TASK);
    return JmlBody(cpu, 0xd36c, KdcHleTaskFree);
    }
}

/* $86:D370: Task type $D7: the second Kirby on the star that $86:CE9E draws. RIDE_STAR =
 * that task. He tumbles out of the cup in three pictures, lands on the star and stays on it. */
static RecompReturn IntroRiderSecondTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* His offset from the star is zero. */
    SetAbsY(cpu, 0xd370, FROM_STAR_X, 0);
    StaAbsY(cpu, 0xd376, FROM_STAR_Y);
    SetAbsY(cpu, 0xd379, TASK_SPRITE_BUCKET, 3);
    SetAbsY(cpu, 0xd37f, TASK_LAYOUTS, FIGURE_2);
    SetAbsY(cpu, 0xd385, TASK_ANIMATION, 3);
    /* Up and out of the cup. */
    GUEST_CALL(QueueUpload(cpu, 0xd38b, KIRBY_2_TUMBLES_1));
    LdyDp(cpu, 0xd392, DP_TASK);
    SetAbsY(cpu, 0xd394, TASK_VELOCITY_X_FRACTION, 0xc000);
    SetAbsY(cpu, 0xd39a, TASK_VELOCITY_X, 0xffff);
    SetAbsY(cpu, 0xd3a0, TASK_VELOCITY_Y_FRACTION, 0x8000);
    SetAbsY(cpu, 0xd3a6, TASK_VELOCITY_Y, 0xfffe);
    SLEEP(0xd3ac, 3);
    GUEST_CALL(QueueUpload(cpu, 0xd3b3, KIRBY_2_TUMBLES_2));
    LdyDp(cpu, 0xd3ba, DP_TASK);
    /* At the top. */
    SetAbsY(cpu, 0xd3bc, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xd3c2, TASK_VELOCITY_Y, 0);
    SLEEP(0xd3c8, 5);
    GUEST_CALL(QueueUpload(cpu, 0xd3cf, KIRBY_2_TUMBLES_3));
    LdyDp(cpu, 0xd3d6, DP_TASK);
    /* Down onto the star. */
    SetAbsY(cpu, 0xd3d8, TASK_VELOCITY_Y_FRACTION, 0x5500);
    SetAbsY(cpu, 0xd3de, TASK_VELOCITY_Y, 1);
    SetAbsY(cpu, 0xd3e4, TASK_VELOCITY_X_FRACTION, THIRD_TO_THE_LEFT);
    SetAbsY(cpu, 0xd3ea, TASK_VELOCITY_X, 0xffff);
    SLEEP(0xd3f0, 5);
    /* He sits on it and follows it. */
    GUEST_CALL(QueueUpload(cpu, 0xd3f7, KIRBY_2_ON_STAR));
    LdyDp(cpu, 0xd3fe, DP_TASK);
    SetAbsY(cpu, 0xd400, TASK_ANIMATION, 1);
    SetAbsY(cpu, 0xd406, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xd40c, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xd40f, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xd412, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xd415, TASK_SPRITE_BUCKET, 2);
    SetTaskUpdate(cpu, 0xd41b, AT(StarRideFollow));
    LdyDp(cpu, 0xd427, DP_TASK);
    /* Rest; the update routine keeps him on the star. */
    SetAbsY(cpu, 0xd429, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xd42f, IntroRiderSecondTask);
    return Rtl(cpu, 0xd43b);
    }
}

/* $86:D43C: Y = second Kirby. Two-player course 1: he rolls in, twice leaps in a flaming
 * shape and bounces back, then takes the needles, and hops happily for ever. */
static RecompReturn IntroVersus1Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* He rolls in from the left and slows down. */
    TASK_PLACE(0xd43c, 0, 0x8a);
    TASK_MOVE(0xd443, 0, 0, 3, -7);
    SetAbsY(cpu, 0xd44c, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd452, KIRBY_2_BALL));
    LdyDp(cpu, 0xd459, DP_TASK);
    SLEEP(0xd45b, 111);
    /* He stands up and crouches. */
    TASK_HALT(0xd462);
    GUEST_CALL(QueueUpload(cpu, 0xd465, KIRBY_2_STANDS_FRONT_RIGHT));
    SLEEP(0xd46c, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd473, KIRBY_2_STANDS_FRONT));
    SLEEP(0xd47a, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd481, KIRBY_2_TIRED_1));
    SLEEP(0xd488, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd48f, KIRBY_2_TIRED_2));
    SLEEP(0xd496, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd49d, KIRBY_2_TIRED_3));
    LdyDp(cpu, 0xd4a4, DP_TASK);
    SLEEP(0xd4a6, 23);
    GUEST_CALL(QueueUpload(cpu, 0xd4ad, KIRBY_2_TIRED_2));
    SLEEP(0xd4b4, 7);
    /* First leap, up to the left. */
    TASK_MOVE_PULLED(0xd4bb, 0x48, 0, 2, 0, 0xc0, 0x11);
    for (;;) {
        /* Two flickering pictures of a flaming shape. */
        SetAbsY(cpu, 0xd4c7, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xd4cd, KIRBY_2_BURNS_1));
        SLEEP(0xd4d4, 1);
        GUEST_CALL(QueueUpload(cpu, 0xd4db, KIRBY_2_BURNS_2));
        SLEEP(0xd4e2, 1);
        SetAbsY(cpu, 0xd4e9, TASK_ANIMATION, 7);
        GUEST_CALL(QueueUpload(cpu, 0xd4ef, KIRBY_2_BURNS_1));
        SLEEP(0xd4f6, 1);
        GUEST_CALL(QueueUpload(cpu, 0xd4fd, KIRBY_2_BURNS_2));
        SLEEP(0xd504, 1);
        LdaAbsY(cpu, 0xd50b, TASK_LOOPS_A);
        if (!Bne(cpu, 0xd50e)) SetAbsY(cpu, 0xd510, TASK_LOOPS_A, 7);
        DecTask(cpu, 0xd516, TASK_LOOPS_A);
        if (Beq(cpu, 0xd51a)) break;
        JmpAbs(cpu, 0xd51c);
    }
    /* He lands in the colors of the flame. */
    LdyImm(cpu, 0xd51f, BALL_TWO_COLOR);
    LdxImm(cpu, 0xd522, HOTTEST_COLORS_TWO);
    LdaImm(cpu, 0xd525, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xd528, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xd52c, DP_TASK);
    TASK_HALT(0xd52e);
    SetAbsY(cpu, 0xd531, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd537, KIRBY_2_BALL_SQUASHED));
    SLEEP(0xd53e, 4);
    GUEST_CALL(QueueUpload(cpu, 0xd545, KIRBY_2_BALL));
    SLEEP(0xd54c, 0);
    /* A bounce, while his colors fade back. */
    TASK_MOVE_PULLED(0xd553, 0x48, 0, 2, 0, 0xc0, 0x25);
    SLEEP(0xd55f, 9);
    SetAbsY(cpu, 0xd566, FADE_STEP, 5);
    SetAbsY(cpu, 0xd56c, FADE_TIME, 4);
    SetTaskUpdate(cpu, 0xd572, AT(IntroKirby2ColorsFade));
    SLEEP(0xd57e, 17);
    /* Squashed; a lower bounce. */
    TASK_HALT(0xd585);
    GUEST_CALL(QueueUpload(cpu, 0xd588, KIRBY_2_BALL_SQUASHED));
    SLEEP(0xd58f, 4);
    GUEST_CALL(QueueUpload(cpu, 0xd596, KIRBY_2_BALL));
    SLEEP(0xd59d, 0);
    SetAbsY(cpu, 0xd5a4, TASK_CALLBACK_PC, 0);
    TASK_MOVE_PULLED(0xd5aa, 0x50, 0, 1, 0, 0xc0, 0x2e);
    GUEST_CALL(QueueUpload(cpu, 0xd5b6, KIRBY_2_BALL));
    LdyDp(cpu, 0xd5bd, DP_TASK);
    SLEEP(0xd5bf, 11);
    TASK_HALT(0xd5c6);
    GUEST_CALL(QueueUpload(cpu, 0xd5c9, KIRBY_2_BALL_SQUASHED));
    SLEEP(0xd5d0, 1);
    /* A short roll. */
    TASK_MOVE(0xd5d7, 0x6c, 0, 1, -0xc);
    GUEST_CALL(QueueUpload(cpu, 0xd5e0, KIRBY_2_BALL));
    LdyDp(cpu, 0xd5e7, DP_TASK);
    SLEEP(0xd5e9, 23);
    TASK_HALT(0xd5f0);
    /* The star of the first foe is to have the color of the second player. */
    LdxAbs(cpu, 0xd5f3, FOE_OBJECTS);
    SetAbsX(cpu, 0xd5f6, FOE_HIT_BY, 1);
    SLEEP(0xd5fc, 11);
    /* He looks and rolls back. */
    SetAbsY(cpu, 0xd603, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xd609, KIRBY_2_STANDS_RIGHT));
    LdyDp(cpu, 0xd610, DP_TASK);
    SLEEP(0xd612, 15);
    SetAbsY(cpu, 0xd619, TASK_ANIMATION, 0);
    TASK_MOVE(0xd61f, 0x80, 0, 2, -8);
    GUEST_CALL(QueueUpload(cpu, 0xd628, KIRBY_2_BALL));
    LdyDp(cpu, 0xd62f, DP_TASK);
    SLEEP(0xd631, 23);
    /* He turns and crouches again. */
    TASK_HALT(0xd638);
    SLEEP(0xd63b, 11);
    SetAbsY(cpu, 0xd642, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xd648, KIRBY_2_STANDS_FRONT_RIGHT));
    SLEEP(0xd64f, 7);
    SetAbsY(cpu, 0xd656, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd65c, KIRBY_2_STANDS_FRONT));
    SLEEP(0xd663, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd66a, KIRBY_2_TIRED_1));
    SLEEP(0xd671, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd678, KIRBY_2_TIRED_2));
    SLEEP(0xd67f, 7);
    GUEST_CALL(QueueUpload(cpu, 0xd686, KIRBY_2_TIRED_3));
    LdyDp(cpu, 0xd68d, DP_TASK);
    SLEEP(0xd68f, 23);
    GUEST_CALL(QueueUpload(cpu, 0xd696, KIRBY_2_TIRED_2));
    SLEEP(0xd69d, 7);
    /* Second leap, up to the right. */
    TASK_MOVE_PULLED(0xd6a4, 0x30, 0, 2, 0, 0xc0, 0x13);
    for (;;) {
        /* The same flaming shape. */
        SetAbsY(cpu, 0xd6b0, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xd6b6, KIRBY_2_BURNS_1));
        SLEEP(0xd6bd, 1);
        GUEST_CALL(QueueUpload(cpu, 0xd6c4, KIRBY_2_BURNS_2));
        SLEEP(0xd6cb, 1);
        SetAbsY(cpu, 0xd6d2, TASK_ANIMATION, 7);
        GUEST_CALL(QueueUpload(cpu, 0xd6d8, KIRBY_2_BURNS_1));
        SLEEP(0xd6df, 1);
        GUEST_CALL(QueueUpload(cpu, 0xd6e6, KIRBY_2_BURNS_2));
        SLEEP(0xd6ed, 1);
        LdaAbsY(cpu, 0xd6f4, TASK_LOOPS_A);
        if (!Bne(cpu, 0xd6f7)) SetAbsY(cpu, 0xd6f9, TASK_LOOPS_A, 7);
        DecTask(cpu, 0xd6ff, TASK_LOOPS_A);
        if (Beq(cpu, 0xd703)) break;
        JmpAbs(cpu, 0xd705);
    }
    /* He lands in the colors of the flame. */
    LdyImm(cpu, 0xd708, BALL_TWO_COLOR);
    LdxImm(cpu, 0xd70b, HOTTEST_COLORS_TWO);
    LdaImm(cpu, 0xd70e, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xd711, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xd715, DP_TASK);
    TASK_HALT(0xd717);
    SetAbsY(cpu, 0xd71a, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd720, KIRBY_2_BALL_SQUASHED));
    SLEEP(0xd727, 4);
    GUEST_CALL(QueueUpload(cpu, 0xd72e, KIRBY_2_BALL));
    SLEEP(0xd735, 0);
    /* A bounce, while his colors fade back. */
    TASK_MOVE_PULLED(0xd73c, 0x38, 0, 2, 0, 0xc0, 0x27);
    SLEEP(0xd748, 9);
    SetAbsY(cpu, 0xd74f, FADE_STEP, 5);
    SetAbsY(cpu, 0xd755, FADE_TIME, 4);
    SetTaskUpdate(cpu, 0xd75b, AT(IntroKirby2ColorsFade));
    SLEEP(0xd767, 17);
    /* Squashed; a lower bounce. */
    TASK_HALT(0xd76e);
    GUEST_CALL(QueueUpload(cpu, 0xd771, KIRBY_2_BALL_SQUASHED));
    SLEEP(0xd778, 4);
    GUEST_CALL(QueueUpload(cpu, 0xd77f, KIRBY_2_BALL));
    SLEEP(0xd786, 0);
    SetAbsY(cpu, 0xd78d, TASK_CALLBACK_PC, 0);
    TASK_MOVE_PULLED(0xd793, 0x30, 0, 1, 0, 0xc0, 0x2e);
    SLEEP(0xd79f, 11);
    TASK_HALT(0xd7a6);
    GUEST_CALL(QueueUpload(cpu, 0xd7a9, KIRBY_2_BALL_SQUASHED));
    SLEEP(0xd7b0, 1);
    /* A short roll. */
    TASK_MOVE(0xd7b7, 0, 0, 1, -0xc);
    GUEST_CALL(QueueUpload(cpu, 0xd7c0, KIRBY_2_BALL));
    LdyDp(cpu, 0xd7c7, DP_TASK);
    SLEEP(0xd7c9, 23);
    TASK_HALT(0xd7d0);
    SLEEP(0xd7d3, 23);
    GUEST_CALL(QueueUpload(cpu, 0xd7da, KIRBY_2_STANDS_RIGHT));
    LdyDp(cpu, 0xd7e1, DP_TASK);
    SLEEP(0xd7e3, 31);
    /* A jump to the right. */
    TASK_MOVE_PULLED(0xd7ea, 0x38, 0, 2, 0, 0xc0, 0x11);
    GUEST_CALL(QueueUpload(cpu, 0xd7f6, KIRBY_2_BALL));
    LdyDp(cpu, 0xd7fd, DP_TASK);
    SLEEP(0xd7ff, 31);
    TASK_HALT(0xd806);
    /* A star: he takes an ability. His colors flash black. */
    LdaImm(cpu, 0xd809, 1);
    GUEST_CALL(JslBody(cpu, 0xd80c, IntroAbilityStartFar));
    SLEEP(0xd810, 3);
    GUEST_CALL(CopyPalette(cpu, 0xd817, BALL_COLOR_BYTES, BLACK_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xd824, DP_TASK);
    SLEEP(0xd826, 3);
    GUEST_CALL(CopyPalette(cpu, 0xd82d, BALL_COLOR_BYTES, BALL_TWO_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xd83a, DP_TASK);
    SLEEP(0xd83c, 3);
    GUEST_CALL(CopyPalette(cpu, 0xd843, BALL_COLOR_BYTES, BLACK_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xd850, DP_TASK);
    SLEEP(0xd852, 3);
    /* The needles and the round Kirby in turn. */
    SetAbsY(cpu, 0xd859, TASK_ANIMATION, 4);
    GUEST_CALL(QueueUpload(cpu, 0xd85f, KIRBY_2_NEEDLES));
    SLEEP(0xd866, 3);
    SetAbsY(cpu, 0xd86d, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd873, KIRBY_2_BALL));
    SLEEP(0xd87a, 3);
    SetAbsY(cpu, 0xd881, TASK_ANIMATION, 4);
    GUEST_CALL(QueueUpload(cpu, 0xd887, KIRBY_2_NEEDLES));
    SLEEP(0xd88e, 3);
    SetAbsY(cpu, 0xd895, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd89b, KIRBY_2_BALL));
    SLEEP(0xd8a2, 3);
    SetAbsY(cpu, 0xd8a9, TASK_ANIMATION, 4);
    GUEST_CALL(QueueUpload(cpu, 0xd8af, KIRBY_2_NEEDLES));
    SLEEP(0xd8b6, 3);
    /* More flashes until the colors are back. */
    GUEST_CALL(CopyPalette(cpu, 0xd8bd, BALL_COLOR_BYTES, BALL_TWO_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xd8ca, DP_TASK);
    SLEEP(0xd8cc, 3);
    GUEST_CALL(CopyPalette(cpu, 0xd8d3, BALL_COLOR_BYTES, BLACK_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xd8e0, DP_TASK);
    SLEEP(0xd8e2, 3);
    GUEST_CALL(CopyPalette(cpu, 0xd8e9, BALL_COLOR_BYTES, BALL_TWO_COLORS, BALL_TWO_COLOR));
    LdyDp(cpu, 0xd8f6, DP_TASK);
    SLEEP(0xd8f8, 3);
    /* He falls down the slope as a needle ball. */
    TASK_MOVE_PULLED(0xd8ff, 0xc8, -0x100, 0, 0, 0xc8, 0x12);
    SLEEP(0xd90b, 32);
    /* He stops and turns around. */
    TASK_HALT(0xd912);
    SLEEP(0xd915, 31);
    SetAbsY(cpu, 0xd91c, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xd922, KIRBY_2_STANDS_BACK_RIGHT));
    SLEEP(0xd929, 3);
    SetAbsY(cpu, 0xd930, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd936, KIRBY_2_STANDS_BACK));
    LdyDp(cpu, 0xd93d, DP_TASK);
    SLEEP(0xd93f, 15);
    GUEST_CALL(QueueUpload(cpu, 0xd946, KIRBY_2_STANDS_BACK_RIGHT));
    SLEEP(0xd94d, 3);
    SetAbsY(cpu, 0xd954, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xd95a, KIRBY_2_STANDS_RIGHT));
    SLEEP(0xd961, 3);
    GUEST_CALL(QueueUpload(cpu, 0xd968, KIRBY_2_STANDS_FRONT_RIGHT));
    SLEEP(0xd96f, 3);
    SetAbsY(cpu, 0xd976, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xd97c, KIRBY_2_STANDS_FRONT));
    LdyDp(cpu, 0xd983, DP_TASK);
    SLEEP(0xd985, 31);
    for (;;) {
        /* He hops for joy until the scene ends. */
        TASK_MOVE_PULLED(0xd98c, 0x40, 0, 2, 0, 0xc0, 0x23);
        SetAbsY(cpu, 0xd998, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xd99e, KIRBY_2_JUMP_FRONT_1));
        LdyDp(cpu, 0xd9a5, DP_TASK);
        SLEEP(0xd9a7, 15);
        GUEST_CALL(QueueUpload(cpu, 0xd9ae, KIRBY_2_JUMP_FRONT_6));
        LdyDp(cpu, 0xd9b5, DP_TASK);
        SLEEP(0xd9b7, 15);
        TASK_HALT(0xd9be);
        GUEST_CALL(QueueUpload(cpu, 0xd9c1, KIRBY_2_JUMP_FRONT_7));
        SLEEP(0xd9c8, 7);
        SetAbsY(cpu, 0xd9cf, TASK_ANIMATION, 0);
        GUEST_CALL(QueueUpload(cpu, 0xd9d5, KIRBY_2_STANDS_FRONT));
        LdyDp(cpu, 0xd9dc, DP_TASK);
        SLEEP(0xd9de, 15);
        Bra(cpu, 0xd9e5);
    }
    }
}

/* $86:D9E7: Y = second Kirby, an update routine. Six steps of four frames from the dark red
 * colors back to his own. FADE_STEP = steps left, FADE_TIME = frames left. */
static RecompReturn IntroKirby2ColorsFade(CpuState *cpu) {
    /* Put this step's colors in place. */
    LdaAbsY(cpu, 0xd9e7, FADE_STEP);
    LdaWordTable(cpu, 0xd9ea, COLORS_BACK_TWO);
    Tax(cpu, 0xd9f0);
    LdyImm(cpu, 0xd9f1, BALL_TWO_COLOR);
    LdaImm(cpu, 0xd9f4, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xd9f7, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xd9fb, DP_TASK);
    /* Next step after four frames; stay at the last. */
    LdaAbsY(cpu, 0xd9fd, FADE_TIME);
    DecA(cpu, 0xda00);
    Tax(cpu, 0xda01);
    if (!Bne(cpu, 0xda02)) {
        LdxImm(cpu, 0xda04, 4);
        LdaAbsY(cpu, 0xda07, FADE_STEP);
        DecA(cpu, 0xda0a);
        if (Bmi(cpu, 0xda0b)) return Rtl(cpu, 0xda14);
        StaAbsY(cpu, 0xda0d, FADE_STEP);
    }
    Txa(cpu, 0xda10);
    StaAbsY(cpu, 0xda11, FADE_TIME);
    return Rtl(cpu, 0xda14);
}

const KdcRoutine kdc_intro_versus_second_routines[] = {
    { 0x86c444, 0, 0, IntroKirby2Task, NULL },
    { 0x86c4d9, 0, 0, IntroVersus3Second, RESUMES(0xc4f6, 0xc50f, 0xc53b, 0xc55d, 0xc56d, 0xc57e,
        0xc594, 0xc5a8, 0xc5b6, 0xc5c4, 0xc5d2, 0xc5e8, 0xc5fe, 0xc614, 0xc628, 0xc63c, 0xc650,
        0xc664, 0xc678, 0xc68e, 0xc6a4, 0xc6ba, 0xc6cf, 0xc6dd, 0xc6eb, 0xc6f9, 0xc721, 0xc745,
        0xc753, 0xc761, 0xc76f, 0xc799, 0xc7bb, 0xc7c9, 0xc7d7, 0xc7e5, 0xc80d, 0xc82f, 0xc83d,
        0xc84b, 0xc859, 0xc8bd, 0xc8cb, 0xc8d9, 0xc8fe, 0xc90c, 0xc91f, 0xc93f, 0xc94d, 0xc961,
        0xc96f, 0xc9cf, 0xc9e9) },
    { 0x86ca02, 3, 0, IntroVersus4Second, RESUMES(0xca2b, 0xca41, 0xca51, 0xca67, 0xca77, 0xca8d,
        0xcad3, 0xcae1, 0xcaef, 0xcb29, 0xcb39, 0xcb4d, 0xcb5b, 0xcb6f, 0xcb7f, 0xcb9b, 0xcbac,
        0xcbc2, 0xcbd8, 0xcbee, 0xcc02, 0xcc16, 0xcc2a, 0xcc3e, 0xcc52, 0xcc68, 0xcc7e, 0xcc94,
        0xcca1, 0xccc9, 0xccd7, 0xcce5, 0xccf8, 0xcd02, 0xcd24, 0xcd32, 0xcd40, 0xcd4e, 0xcd5c,
        0xcd6c, 0xcd7d, 0xcd9f, 0xcdb0, 0xcdbe, 0xcdcc, 0xcdda, 0xcde8, 0xce2c, 0xce3a, 0xce47,
        0xce55, 0xce63) },
    { 0x86ce87, 2, 0, IntroStoneSparkCreate, NULL },
    { 0x86ce9e, 3, 0, IntroVersus2Second, RESUMES(0xcebb, 0xcecb, 0xcee1, 0xcf20, 0xcf2e, 0xcf3c,
        0xcf8f, 0xcf9d, 0xcfab, 0xcfdb, 0xcfe9, 0xcff7, 0xd01c, 0xd02c, 0xd040, 0xd04e, 0xd064,
        0xd07d, 0xd09d, 0xd0bd, 0xd0d0, 0xd0e4, 0xd0f2, 0xd108, 0xd11e, 0xd164, 0xd172, 0xd180,
        0xd1b4, 0xd1c1, 0xd21e, 0xd237, 0xd253, 0xd260, 0xd26d, 0xd27a, 0xd287, 0xd29a, 0xd2ce,
        0xd2e1, 0xd2f4, 0xd30d, 0xd348) },
    { 0x86d370, 3, 0, IntroRiderSecondTask, RESUMES(0xd3b3, 0xd3cf, 0xd3f7) },
    { 0x86d43c, 0, 0, IntroVersus1Second, RESUMES(0xd462, 0xd473, 0xd481, 0xd48f, 0xd49d, 0xd4ad,
        0xd4bb, 0xd4db, 0xd4e9, 0xd4fd, 0xd50b, 0xd545, 0xd553, 0xd566, 0xd585, 0xd596, 0xd5a4,
        0xd5c6, 0xd5d7, 0xd5f0, 0xd603, 0xd619, 0xd638, 0xd642, 0xd656, 0xd66a, 0xd678, 0xd686,
        0xd696, 0xd6a4, 0xd6c4, 0xd6d2, 0xd6e6, 0xd6f4, 0xd72e, 0xd73c, 0xd74f, 0xd76e, 0xd77f,
        0xd78d, 0xd7a6, 0xd7b7, 0xd7d0, 0xd7da, 0xd7ea, 0xd806, 0xd817, 0xd82d, 0xd843, 0xd859,
        0xd86d, 0xd881, 0xd895, 0xd8a9, 0xd8bd, 0xd8d3, 0xd8e9, 0xd8ff, 0xd912, 0xd91c, 0xd930,
        0xd946, 0xd954, 0xd968, 0xd976, 0xd98c, 0xd9ae, 0xd9be, 0xd9cf, 0xd9e5) },
    { 0x86d9e7, 3, 0, IntroKirby2ColorsFade, NULL },
};
const unsigned kdc_intro_versus_second_routine_count =
    sizeof(kdc_intro_versus_second_routines) / sizeof(kdc_intro_versus_second_routines[0]);
