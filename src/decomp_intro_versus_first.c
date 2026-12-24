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

enum {
    /* Memory and tables. */
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c,
    TASK_WORD_H = 0x551c, TASK_WORD_E = 0x561c, TASK_WORD_F = 0x569c, TASK_WORD_G = 0x579c,
    TASK_LAYOUTS = 0x5e1c, TASK_LOOPS = 0x631c, TASK_LOOPS_A = 0x639c, ROLL_DUST_COUNT = 0x6940,
    FOE_OBJECTS = 0x69de, CUP_OPEN = 0x6a02, HOLE_WINNER = 0x6b84, INTRO_DONE = 0xeced,

    /* Values. */
    TASK_COOL_DOWN = 0x1d, TASK_LANDING_PUFF = 0x1e, TASK_ROLL_DUST = 0x30,
    TASK_STAR_FLICKER = 0x82, TASK_STAR_TRAIL = 0xc0, TASK_INTRO_RIDER = 0xc6,
    TASK_INTRO_SCROLLER = 0xca, TASK_INTRO_KRACKO = 0xcb, TASK_INTRO_TURNING_GORDO = 0xcd,
    TASK_INTRO_WHISPY = 0xce, TASK_INTRO_DIZZY_STARS = 0xcf, TASK_INTRO_GORDO = 0xd0,
    TASK_INTRO_KIRBY_2 = 0xd5, TASK_INTRO_FLAME = 0xd6,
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
    GUEST_CALL(JslGuest(cpu, 0xdf16, 0x80e526));   /* KdcHleTaskCreateScreen */
    /* The tiles and colors of Kracko. */
    GUEST_CALL(QueueUpload(cpu, 0xdf1a, 0xb4bf));
    LdaImm(cpu, 0xdf21, 0xb4f9);
    GUEST_CALL(JslBody(cpu, 0xdf24, 0x80, CopyCoursePalette));
    /* Kracko, and the counter that makes him strike. */
    LdxImm(cpu, 0xdf28, 0xb8);
    LdyImm(cpu, 0xdf2b, 0x67);
    LdaImm(cpu, 0xdf2e, TASK_INTRO_KRACKO);
    GUEST_CALL(JslGuest(cpu, 0xdf31, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdaDp(cpu, 0xdf35, DP_TASK);
    StaAbsY(cpu, 0xdf37, TASK_WORD_B);
    Tay(cpu, 0xdf3a);
    SetAbsY(cpu, 0xdf3b, TASK_WORD_C, 0xaa);
    SetTaskUpdate(cpu, 0xdf41, 0x86e4d4);   /* IntroKrackoSignal */
    /* Kirby stands and looks around. */
    TASK_PLACE(0xdf4d, 0x78, 0x90);
    SetAbsY(cpu, 0xdf54, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xdf5a, 0xbf74));
    LdyDp(cpu, 0xdf61, DP_TASK);
    SLEEP(0xdf63, 15);
    GUEST_CALL(QueueUpload(cpu, 0xdf6a, 0xbf86));
    SLEEP(0xdf71, 7);
    SetAbsY(cpu, 0xdf78, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xdf7e, 0xbf74));
    LdyDp(cpu, 0xdf85, DP_TASK);
    SLEEP(0xdf87, 15);
    SetAbsY(cpu, 0xdf8e, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xdf94, 0xbf86));
    LdyDp(cpu, 0xdf9b, DP_TASK);
    SLEEP(0xdf9d, 15);
    /* One step up. */
    TASK_MOVE(0xdfa4, 0x40, 0, 1, 0);
    GUEST_CALL(QueueUpload(cpu, 0xdfad, 0xbf37));
    SLEEP(0xdfb4, 11);
    TASK_MOVE(0xdfbb, 0, 0, 0, 0);
    for (;;) {
        /* He turns on the spot: eight pictures, four times. */
        SetAbsY(cpu, 0xdfc4, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xdfca, 0xc1f7));
        SLEEP(0xdfd1, 1);
        GUEST_CALL(QueueUpload(cpu, 0xdfd8, 0xc1e6));
        SLEEP(0xdfdf, 1);
        GUEST_CALL(QueueUpload(cpu, 0xdfe6, 0xc1d5));
        SLEEP(0xdfed, 1);
        GUEST_CALL(QueueUpload(cpu, 0xdff4, 0xc1c4));
        SLEEP(0xdffb, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe002, 0xc1b3));
        SLEEP(0xe009, 1);
        SetAbsY(cpu, 0xe010, TASK_ANIMATION, 7);
        GUEST_CALL(QueueUpload(cpu, 0xe016, 0xc1c4));
        SLEEP(0xe01d, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe024, 0xc1d5));
        SLEEP(0xe02b, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe032, 0xc1e6));
        SLEEP(0xe039, 1);
        LdaAbsY(cpu, 0xe040, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe043)) SetAbsY(cpu, 0xe045, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xe04b, TASK_LOOPS_A);
        if (Beq(cpu, 0xe04f)) break;
        JmpAbs(cpu, 0xe051);
    }
    /* He stops. */
    SetAbsY(cpu, 0xe054, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe05a, 0xbf74));
    LdyDp(cpu, 0xe061, DP_TASK);
    SLEEP(0xe063, 45);
    /* He runs to the upper right. */
    TASK_DRIFT(0xe06a, 0x100, -0xc0);
    GUEST_CALL(QueueUpload(cpu, 0xe071, 0xc262));
    SLEEP(0xe078, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe07f, 0xc26b));
    SLEEP(0xe086, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe08d, 0xc274));
    SLEEP(0xe094, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe09b, 0xc27d));
    SLEEP(0xe0a2, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0a9, 0xc286));
    SLEEP(0xe0b0, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0b7, 0xc28f));
    SLEEP(0xe0be, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0c5, 0xc262));
    SLEEP(0xe0cc, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0d3, 0xc26b));
    SLEEP(0xe0da, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe0e1, 0xc274));
    SLEEP(0xe0e8, 3);
    /* He stops, turns and looks around. */
    TASK_DRIFT(0xe0ef, 0, 0);
    SetAbsY(cpu, 0xe0f6, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe0fc, 0xbf74));
    SLEEP(0xe103, 3);
    SetAbsY(cpu, 0xe10a, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe110, 0xbf7d));
    SLEEP(0xe117, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe11e, 0xbf8f));
    LdyDp(cpu, 0xe125, DP_TASK);
    SLEEP(0xe127, 15);
    GUEST_CALL(QueueUpload(cpu, 0xe12e, 0xbf6b));
    SLEEP(0xe135, 3);
    SetAbsY(cpu, 0xe13c, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe142, 0xbf8f));
    SLEEP(0xe149, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe150, 0xbf7d));
    SLEEP(0xe157, 5);
    SetAbsY(cpu, 0xe15e, TASK_ANIMATION, 0);
    /* He rolls back to the left. */
    TASK_MOVE(0xe164, 0x86, 0, 2, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe16d, 0xbf37));
    LdyDp(cpu, 0xe174, DP_TASK);
    SLEEP(0xe176, 15);
    /* He is hit and thrown up, with a cloud of dust. */
    TASK_MOVE_PULLED(0xe17d, 0x48, 0, 2, 0, 0xc0, 0x13);
    LdaImm(cpu, 0xe189, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xe18c, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xe190, TASK_WORD_H, 0);
    StzAbs(cpu, 0xe196, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xe199, DP_TASK);
    LdaAbsX(cpu, 0xe19b, TASK_Y);
    SubImm(cpu, 0xe19e, 8);
    StaAbsY(cpu, 0xe1a2, TASK_Y);
    LdaAbsX(cpu, 0xe1a5, TASK_X);
    StaAbsY(cpu, 0xe1a8, TASK_X);
    Txy(cpu, 0xe1ab);
    /* In front of the others while he rolls. */
    LdaAbsY(cpu, 0xe1ac, TASK_SPRITE_BUCKET);
    IncA(cpu, 0xe1af);
    StaAbsY(cpu, 0xe1b0, TASK_SPRITE_BUCKET);
    GUEST_CALL(QueueUpload(cpu, 0xe1b3, 0xbf98));
    LdyDp(cpu, 0xe1ba, DP_TASK);
    SLEEP(0xe1bc, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xe1c3, 0xbfa1));
        SLEEP(0xe1ca, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe1d1, 0xbfaa));
        SLEEP(0xe1d8, 1);
        LdaAbsY(cpu, 0xe1df, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe1e2)) SetAbsY(cpu, 0xe1e4, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xe1ea, TASK_LOOPS_A);
        if (Beq(cpu, 0xe1ee)) break;
        JmpAbs(cpu, 0xe1f0);
    }
    /* Two bounces. */
    TASK_HALT(0xe1f3);
    GUEST_CALL(QueueUpload(cpu, 0xe1f6, 0xbf40));
    SLEEP(0xe1fd, 4);
    GUEST_CALL(QueueUpload(cpu, 0xe204, 0xbf37));
    SLEEP(0xe20b, 0);
    TASK_MOVE_PULLED(0xe212, 0x46, 0, 2, 0, 0xc0, 0x18);
    SLEEP(0xe21e, 47);
    TASK_HALT(0xe225);
    GUEST_CALL(QueueUpload(cpu, 0xe228, 0xbf40));
    SLEEP(0xe22f, 5);
    GUEST_CALL(QueueUpload(cpu, 0xe236, 0xbf86));
    SLEEP(0xe23d, 5);
    /* He gasps. */
    LdaAbsY(cpu, 0xe244, TASK_Y);
    SubImm(cpu, 0xe247, 6);
    StaAbsY(cpu, 0xe24b, TASK_Y);
    SetAbsY(cpu, 0xe24e, TASK_LAYOUTS, 0xb327);
    SetAbsY(cpu, 0xe254, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe25a, 0xbf03));
    LdyDp(cpu, 0xe261, DP_TASK);
    SLEEP(0xe263, 15);
    /* He runs to the left. */
    TASK_MOVE(0xe26a, 0x70, 0, 2, 0);
    LdaAbsY(cpu, 0xe273, TASK_Y);
    AddImm(cpu, 0xe276, 6);
    StaAbsY(cpu, 0xe27a, TASK_Y);
    SetAbsY(cpu, 0xe27d, TASK_LAYOUTS, 0x9295);
    GUEST_CALL(QueueUpload(cpu, 0xe283, 0xc262));
    SLEEP(0xe28a, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe291, 0xc26b));
    SLEEP(0xe298, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe29f, 0xc274));
    SLEEP(0xe2a6, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe2ad, 0xc27d));
    SLEEP(0xe2b4, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe2bb, 0xc286));
    SLEEP(0xe2c2, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe2c9, 0xc28f));
    SLEEP(0xe2d0, 1);
    /* The jump into the cup. */
    TASK_MOVE_PULLED(0xe2d7, 0x44, 0, 2, 0, 0xc0, 0x15);
    GUEST_CALL(QueueUpload(cpu, 0xe2e3, 0xbf37));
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
    LdaAbsX(cpu, 0xe310, TASK_X);
    AddImm(cpu, 0xe313, 0x20);
    StaAbsY(cpu, 0xe317, TASK_X);
    SetAbsY(cpu, 0xe31a, TASK_ANIMATION, 0xffff);
    SetAbsY(cpu, 0xe320, TASK_Y, 0x60);
    Tyx(cpu, 0xe326);
    StzAbsX(cpu, 0xe327, TASK_Y_FRACTION);
    SLEEP(0xe32a, 43);
    /* From here this task draws the star that comes out of the cup. */
    SetTaskDraw(cpu, 0xe331, 0x80e55a);   /* KdcHleSpriteDrawWorld */
    SetAbsY(cpu, 0xe33d, TASK_SPRITE_BUCKET, 2);
    GUEST_CALL(QueueUpload(cpu, 0xe343, 0xbf1e));
    LdyDp(cpu, 0xe34a, DP_TASK);
    SetAbsY(cpu, 0xe34c, TASK_LAYOUTS, 0xb305);
    SetAbsY(cpu, 0xe352, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xe358, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xe35b, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xe35e, TASK_VELOCITY_Y_FRACTION);
    /* Its place is at the cup, the first foe's place. */
    LdxAbs(cpu, 0xe361, FOE_OBJECTS);
    LdaAbsX(cpu, 0xe364, TASK_Y);
    AddImm(cpu, 0xe367, 0xfffc);
    StaAbsY(cpu, 0xe36b, TASK_Y);
    LdaAbsX(cpu, 0xe36e, TASK_X);
    AddImm(cpu, 0xe371, 0x20);
    StaAbsY(cpu, 0xe375, TASK_X);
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
    SetAbsY(cpu, 0xe3ee, TASK_LAYOUTS, 0xb2dd);
    SetAbsY(cpu, 0xe3f4, TASK_ANIMATION, 0);
    SLEEP(0xe3fa, 1);
    /* Kirby tumbles out onto the star. */
    LdaAbsY(cpu, 0xe401, TASK_X);
    AddImm(cpu, 0xe404, 5);
    Tax(cpu, 0xe408);
    LdaAbsY(cpu, 0xe409, TASK_Y);
    Tay(cpu, 0xe40c);
    LdaImm(cpu, 0xe40d, TASK_INTRO_RIDER);
    GUEST_CALL(JslGuest(cpu, 0xe410, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaDp(cpu, 0xe414, DP_TASK);
    StaAbsY(cpu, 0xe416, TASK_WORD_B);
    /* The star flickers. */
    GUEST_CALL(CreateTask(cpu, 0xe419, TASK_STAR_FLICKER));
    LdyDp(cpu, 0xe420, DP_TASK);
    /* Small and large star in turn. */
    SetAbsY(cpu, 0xe422, TASK_LAYOUTS, 0xb305);
    SetAbsY(cpu, 0xe428, TASK_ANIMATION, 7);
    SLEEP(0xe42e, 1);
    SetAbsY(cpu, 0xe435, TASK_LAYOUTS, 0xb2c3);
    SetAbsY(cpu, 0xe43b, TASK_ANIMATION, 0);
    SLEEP(0xe441, 1);
    SetAbsY(cpu, 0xe448, TASK_LAYOUTS, 0xb305);
    SetAbsY(cpu, 0xe44e, TASK_ANIMATION, 7);
    SLEEP(0xe454, 1);
    SetAbsY(cpu, 0xe45b, TASK_LAYOUTS, 0xb2c3);
    SetAbsY(cpu, 0xe461, TASK_ANIMATION, 0);
    SetAbsY(cpu, 0xe467, TASK_SPRITE_BUCKET, 3);
    SLEEP(0xe46d, 9);
    /* Player 0 has won; the trail of stars behind it. */
    StzAbs(cpu, 0xe474, HOLE_WINNER);
    LdaImm(cpu, 0xe477, TASK_STAR_TRAIL);
    GUEST_CALL(JslGuest(cpu, 0xe47a, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xe47e, TASK_WORD_H, 0x84);
    SetAbsY(cpu, 0xe484, TASK_WORD_D, 4);
    LdaDp(cpu, 0xe48a, DP_TASK);
    StaAbsY(cpu, 0xe48c, TASK_WORD_B);
    Tay(cpu, 0xe48f);
    /* It rises, faster and faster, for 120 frames. */
    IncAbs(cpu, 0xe490, 0xd956);
    SetAbsY(cpu, 0xe493, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xe499, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xe49f, TASK_LOOPS, 0x78);
    for (;;) {
        SLEEP(0xe4a5, 0);
        LdaImm(cpu, 0xe4ac, 0xf000);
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
    SetAbs(cpu, 0xe4c8, 0xeccb, 1);
    LdyDp(cpu, 0xe4ce, DP_TASK);
    JmpLong(cpu, 0xe4d0, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $86:E4D4: Y = Kirby, an update routine. Tells Kracko to strike every 171 frames by setting
 * TASK_WORD_D; TASK_WORD_C counts. */
static RecompReturn IntroKrackoSignal(CpuState *cpu) {
    LdaAbsY(cpu, 0xe4d4, TASK_WORD_C);
    DecA(cpu, 0xe4d7);
    if (!Bpl(cpu, 0xe4d8)) {
        /* Now. */
        SetAbsY(cpu, 0xe4da, TASK_WORD_D, 1);
        LdaImm(cpu, 0xe4e0, 0xaa);
    }
    StaAbsY(cpu, 0xe4e3, TASK_WORD_C);
    return Rtl(cpu, 0xe4e6);
}

/* $86:E4E7: Y = Kirby. Two-player course 4: he rolls in a circle, falls flat, recovers, hops
 * to the edge, and the screen scrolls down to a group of Gordos. */
static RecompReturn IntroVersus4Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* This scene scrolls: he has a place on the course. */
    SetTaskDraw(cpu, 0xe4e7, 0x80e96c);   /* TaskMotionDrawWorld */
    /* The second Kirby, and Whispy Woods. */
    LdaImm(cpu, 0xe4f3, TASK_INTRO_KIRBY_2);
    GUEST_CALL(JslGuest(cpu, 0xe4f6, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaImm(cpu, 0xe4fa, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0xe4fd, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xe501, TASK_X, 0x40);
    SetAbsY(cpu, 0xe507, TASK_Y, 0x68);
    SetAbsY(cpu, 0xe50d, TASK_WORD_A, 1);
    StaAbsY(cpu, 0xe513, TASK_WORD_C);
    SetAbsY(cpu, 0xe516, TASK_LAYOUTS, 0xcc1d);
    LdyDp(cpu, 0xe51c, DP_TASK);
    /* The scroller will move, once there is one. */
    SetAbsY(cpu, 0xe51e, TASK_WORD_H, 2);
    /* He stands and looks around. */
    TASK_PLACE(0xe524, 0x50, 0x70);
    SetAbsY(cpu, 0xe52b, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe531, 0xbf6b));
    LdyDp(cpu, 0xe538, DP_TASK);
    SLEEP(0xe53a, 15);
    GUEST_CALL(QueueUpload(cpu, 0xe541, 0xbf8f));
    SLEEP(0xe548, 7);
    GUEST_CALL(QueueUpload(cpu, 0xe54f, 0xbf7d));
    SLEEP(0xe556, 7);
    SetAbsY(cpu, 0xe55d, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe563, 0xbf74));
    LdyDp(cpu, 0xe56a, DP_TASK);
    SLEEP(0xe56c, 15);
    /* He rolls in a circle, slower and slower. */
    TASK_MOVE(0xe573, 0x30, -0x180, 2, -3);
    SetAbsY(cpu, 0xe57c, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe582, 0xbf37));
    LdyDp(cpu, 0xe589, DP_TASK);
    SLEEP(0xe58b, 135);
    /* He stops and looks around. */
    TASK_MOVE(0xe592, 0, 0, 0, 0);
    SLEEP(0xe59b, 11);
    SetAbsY(cpu, 0xe5a2, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe5a8, 0xbf8f));
    LdyDp(cpu, 0xe5af, DP_TASK);
    SLEEP(0xe5b1, 31);
    GUEST_CALL(QueueUpload(cpu, 0xe5b8, 0xbf7d));
    SLEEP(0xe5bf, 5);
    SetAbsY(cpu, 0xe5c6, TASK_ANIMATION, 0);
    /* In front of the others. */
    LdaAbsY(cpu, 0xe5cc, TASK_SPRITE_BUCKET);
    IncA(cpu, 0xe5cf);
    StaAbsY(cpu, 0xe5d0, TASK_SPRITE_BUCKET);
    /* He watches the second Kirby. */
    GUEST_CALL(QueueUpload(cpu, 0xe5d3, 0xbf74));
    LdyDp(cpu, 0xe5da, DP_TASK);
    SLEEP(0xe5dc, 199);
    /* He lies flat on the ground. */
    SetAbsY(cpu, 0xe5e3, TASK_ANIMATION, 0x14);
    GUEST_CALL(QueueUpload(cpu, 0xe5e9, 0xbfe6));
    LdyDp(cpu, 0xe5f0, DP_TASK);
    SLEEP(0xe5f2, 41);
    /* Other colors for two pictures; the reason is unknown. */
    LdyImm(cpu, 0xe5f9, 0x82);
    LdxImm(cpu, 0xe5fc, 0xc7be);
    LdaImm(cpu, 0xe5ff, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xe602, 0x8090c8));   /* KdcHlePaletteCopy */
    LdyDp(cpu, 0xe606, DP_TASK);
    SetAbsY(cpu, 0xe608, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xe60e, 0xbfc4));
    LdyDp(cpu, 0xe615, DP_TASK);
    SLEEP(0xe617, 15);
    GUEST_CALL(QueueUpload(cpu, 0xe61e, 0xbfd5));
    LdyDp(cpu, 0xe625, DP_TASK);
    SLEEP(0xe627, 15);
    SetAbsY(cpu, 0xe62e, TASK_ANIMATION, 0xd);
    GUEST_CALL(QueueUpload(cpu, 0xe634, 0xc343));
    SLEEP(0xe63b, 5);
    /* The colors fade back. */
    SetAbsY(cpu, 0xe642, TASK_WORD_A, 5);
    SetAbsY(cpu, 0xe648, TASK_WORD_C, 4);
    SetTaskUpdate(cpu, 0xe64e, 0x86e888);   /* IntroKirby1ColorsFade */
    /* He gets up. */
    SetAbsY(cpu, 0xe65a, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xe660, 0xbff7));
    LdyDp(cpu, 0xe667, DP_TASK);
    SLEEP(0xe669, 15);
    /* Back to the normal draw order. */
    LdaAbsY(cpu, 0xe670, TASK_SPRITE_BUCKET);
    DecA(cpu, 0xe673);
    StaAbsY(cpu, 0xe674, TASK_SPRITE_BUCKET);
    SetAbsY(cpu, 0xe677, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe67d, 0xbf8f));
    LdyDp(cpu, 0xe684, DP_TASK);
    SLEEP(0xe686, 95);
    GUEST_CALL(QueueUpload(cpu, 0xe68d, 0xbf7d));
    LdyDp(cpu, 0xe694, DP_TASK);
    SLEEP(0xe696, 61);
    SetAbsY(cpu, 0xe69d, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe6a3, 0xbf74));
    SLEEP(0xe6aa, 7);
    /* He looks around for a long time. */
    SetAbsY(cpu, 0xe6b1, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe6b7, 0xbf86));
    SLEEP(0xe6be, 7);
    GUEST_CALL(QueueUpload(cpu, 0xe6c5, 0xbf74));
    LdyDp(cpu, 0xe6cc, DP_TASK);
    SLEEP(0xe6ce, 74);
    SetAbsY(cpu, 0xe6d5, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe6db, 0xbf7d));
    SLEEP(0xe6e2, 5);
    GUEST_CALL(QueueUpload(cpu, 0xe6e9, 0xbf8f));
    SLEEP(0xe6f0, 5);
    SetAbsY(cpu, 0xe6f7, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe6fd, 0xbf6b));
    LdyDp(cpu, 0xe704, DP_TASK);
    SLEEP(0xe706, 15);
    /* A hop to the edge. */
    TASK_MOVE_PULLED(0xe70d, 0x41, 0, 2, 0, 0xc0, 0x10);
    GUEST_CALL(QueueUpload(cpu, 0xe719, 0xbf37));
    LdyDp(cpu, 0xe720, DP_TASK);
    SLEEP(0xe722, 72);
    TASK_HALT(0xe729);
    SetAbsY(cpu, 0xe72c, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xe732, 0xbf49));
    SLEEP(0xe739, 5);
    SetAbsY(cpu, 0xe740, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe746, 0xbf6b));
    LdyDp(cpu, 0xe74d, DP_TASK);
    SLEEP(0xe74f, 15);
    /* The Gordos wait below the screen. */
    GUEST_CALL(JsrBody(cpu, 0xe756, IntroGordosCreate));
    /* Scroll down by four pixels per frame. */
    GUEST_CALL(CreateTask(cpu, 0xe759, TASK_INTRO_SCROLLER));
    SetAbsY(cpu, 0xe760, TASK_WORD_A, 0);
    StaAbsY(cpu, 0xe766, TASK_WORD_C);
    SetAbsY(cpu, 0xe769, TASK_WORD_D, 0);
    SetAbsY(cpu, 0xe76f, TASK_WORD_H, 0xfffc);
    LdaDp(cpu, 0xe775, DP_TASK);
    StaAbsY(cpu, 0xe777, TASK_WORD_B);
    Tay(cpu, 0xe77a);
    /* He shivers at the sight. */
    LdaAbsY(cpu, 0xe77b, TASK_X);
    SubImm(cpu, 0xe77e, 2);
    StaAbsY(cpu, 0xe782, TASK_X);
    SetAbsY(cpu, 0xe785, TASK_ANIMATION, 0xd);
    GUEST_CALL(QueueUpload(cpu, 0xe78b, 0xc343));
    LdyDp(cpu, 0xe792, DP_TASK);
    SLEEP(0xe794, 25);
    /* Stop the screen. */
    SetAbsY(cpu, 0xe79b, TASK_WORD_H, 0);
    /* He gasps. */
    LdaAbsY(cpu, 0xe7a1, TASK_Y);
    SubImm(cpu, 0xe7a4, 6);
    StaAbsY(cpu, 0xe7a8, TASK_Y);
    SetAbsY(cpu, 0xe7ab, TASK_LAYOUTS, 0xb327);
    SetAbsY(cpu, 0xe7b1, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe7b7, 0xbf03));
    LdyDp(cpu, 0xe7be, DP_TASK);
    SLEEP(0xe7c0, 127);
    /* Done; rest for ever. */
    IncAbs(cpu, 0xe7c7, INTRO_DONE);
    LdyDp(cpu, 0xe7ca, DP_TASK);
    SetAbsY(cpu, 0xe7cc, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0xe7d2, 0x86e7ca);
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
    GUEST_CALL(JslGuest(cpu, 0xe7e8, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xe7ec, TASK_WORD_A, 0xffff);
    SetAbsY(cpu, 0xe7f2, TASK_WORD_H, 0xa);
    SetAbsY(cpu, 0xe7f8, TASK_LAYOUTS, 0xcc5f);
    LdaDp(cpu, 0xe7fe, DP_TASK);
    StaAbsY(cpu, 0xe800, TASK_WORD_B);
    LdxImm(cpu, 0xe803, 0xc0);
    LdyImm(cpu, 0xe806, 0x108);
    LdaImm(cpu, 0xe809, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe80c, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xe810, TASK_WORD_A, 0xffff);
    SetAbsY(cpu, 0xe816, TASK_WORD_H, 0);
    SetAbsY(cpu, 0xe81c, TASK_LAYOUTS, 0xcc47);
    LdaDp(cpu, 0xe822, DP_TASK);
    StaAbsY(cpu, 0xe824, TASK_WORD_B);
    /* One flies level, one on a slope, one bobs. */
    LdxImm(cpu, 0xe827, 0x20);
    LdyImm(cpu, 0xe82a, 0xe8);
    LdaImm(cpu, 0xe82d, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe830, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xe834, TASK_WORD_A, 3);
    LdyDp(cpu, 0xe83a, DP_TASK);
    LdxImm(cpu, 0xe83c, 8);
    LdyImm(cpu, 0xe83f, 0xa8);
    LdaImm(cpu, 0xe842, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe845, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xe849, TASK_WORD_A, 5);
    LdxImm(cpu, 0xe84f, 0xe0);
    LdyImm(cpu, 0xe852, 0xd8);
    LdaImm(cpu, 0xe855, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe858, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xe85c, TASK_WORD_A, 4);
    LdxImm(cpu, 0xe862, 0xa0);
    LdyImm(cpu, 0xe865, 0xd8);
    LdaImm(cpu, 0xe868, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe86b, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xe86f, TASK_WORD_A, 0xffff);
    SetAbsY(cpu, 0xe875, TASK_WORD_H, 0xa);
    SetAbsY(cpu, 0xe87b, TASK_LAYOUTS, 0xcc47);
    LdaDp(cpu, 0xe881, DP_TASK);
    StaAbsY(cpu, 0xe883, TASK_WORD_B);
    Tay(cpu, 0xe886);
    return Rts(cpu, 0xe887);
}

/* $86:E888: Y = Kirby, an update routine. Six steps of four frames from the flash colors
 * back to his own. TASK_WORD_A = steps left, TASK_WORD_C = frames left; the list of colors
 * is at $86:E8B6. */
static RecompReturn IntroKirby1ColorsFade(CpuState *cpu) {
    /* Put this step's colors in place. */
    LdaAbsY(cpu, 0xe888, TASK_WORD_A);
    LdaWordTable(cpu, 0xe88b, 0x86e8b6);
    Tax(cpu, 0xe891);
    LdyImm(cpu, 0xe892, 0x82);
    LdaImm(cpu, 0xe895, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xe898, 0x8090c8));   /* KdcHlePaletteCopy */
    LdyDp(cpu, 0xe89c, DP_TASK);
    /* Next step after four frames; stay at the last. */
    LdaAbsY(cpu, 0xe89e, TASK_WORD_C);
    DecA(cpu, 0xe8a1);
    Tax(cpu, 0xe8a2);
    if (!Bne(cpu, 0xe8a3)) {
        LdxImm(cpu, 0xe8a5, 4);
        LdaAbsY(cpu, 0xe8a8, TASK_WORD_A);
        DecA(cpu, 0xe8ab);
        if (Bmi(cpu, 0xe8ac)) return Rtl(cpu, 0xe8b5);
        StaAbsY(cpu, 0xe8ae, TASK_WORD_A);
    }
    Txa(cpu, 0xe8b1);
    StaAbsY(cpu, 0xe8b2, TASK_WORD_C);
    return Rtl(cpu, 0xe8b5);
}

/* $86:E8C2: Y = Kirby. Two-player course 2: he rolls between two Gordos, is hit, makes the
 * first foe the cup, bounces along, does two somersaults and waves until the end. */
static RecompReturn IntroVersus2Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The second Kirby. */
    LdaImm(cpu, 0xe8c2, TASK_INTRO_KIRBY_2);
    GUEST_CALL(JslGuest(cpu, 0xe8c5, 0x80e526));   /* KdcHleTaskCreateScreen */
    /* Two turning Gordos that face each other. */
    LdxImm(cpu, 0xe8c9, 0x38);
    LdyImm(cpu, 0xe8cc, 0x78);
    LdaImm(cpu, 0xe8cf, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe8d2, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xe8d6, TASK_WORD_A, 0xffff);
    SetAbsY(cpu, 0xe8dc, TASK_WORD_H, 0xa);
    SetAbsY(cpu, 0xe8e2, TASK_LAYOUTS, 0xcc5f);
    LdaDp(cpu, 0xe8e8, DP_TASK);
    StaAbsY(cpu, 0xe8ea, TASK_WORD_B);
    LdxImm(cpu, 0xe8ed, 0xb8);
    LdyImm(cpu, 0xe8f0, 0x78);
    LdaImm(cpu, 0xe8f3, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xe8f6, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xe8fa, TASK_WORD_A, 0xffff);
    SetAbsY(cpu, 0xe900, TASK_WORD_H, 0xa);
    SetAbsY(cpu, 0xe906, TASK_LAYOUTS, 0xcc47);
    LdaDp(cpu, 0xe90c, DP_TASK);
    StaAbsY(cpu, 0xe90e, TASK_WORD_B);
    Tay(cpu, 0xe911);
    /* Kirby stands and waits for a moment. */
    TASK_PLACE(0xe912, 0x58, 0x88);
    SetAbsY(cpu, 0xe919, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xe91f, 0xbf6b));
    LdyDp(cpu, 0xe926, DP_TASK);
    SLEEP(0xe928, 15);
    /* He rolls in a half circle. */
    TASK_MOVE(0xe92f, 0xe0, 0x180, 2, -3);
    GUEST_CALL(QueueUpload(cpu, 0xe938, 0xbf37));
    LdyDp(cpu, 0xe93f, DP_TASK);
    SLEEP(0xe941, 115);
    LdaAbsY(cpu, 0xe948, TASK_SPRITE_BUCKET);
    IncA(cpu, 0xe94b);
    StaAbsY(cpu, 0xe94c, TASK_SPRITE_BUCKET);
    /* He stops and is hit. */
    TASK_HALT(0xe94f);
    SetAbsY(cpu, 0xe952, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xe958, 0xbf7d));
    SLEEP(0xe95f, 7);
    SetAbsY(cpu, 0xe966, TASK_ANIMATION, 0);
    /* Back to the upper left, with a cloud of dust. */
    TASK_MOVE(0xe96c, 0x7c, 0x90, 1, 0);
    LdaImm(cpu, 0xe975, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xe978, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xe97c, TASK_WORD_H, 0);
    StzAbs(cpu, 0xe982, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xe985, DP_TASK);
    LdaAbsX(cpu, 0xe987, TASK_Y);
    StaAbsY(cpu, 0xe98a, TASK_Y);
    LdaAbsX(cpu, 0xe98d, TASK_X);
    AddImm(cpu, 0xe990, 8);
    StaAbsY(cpu, 0xe994, TASK_X);
    Txy(cpu, 0xe997);
    GUEST_CALL(QueueUpload(cpu, 0xe998, 0xbf98));
    LdyDp(cpu, 0xe99f, DP_TASK);
    SLEEP(0xe9a1, 15);
    TASK_MOVE(0xe9a8, 0x88, 0x90, 1, -1);
    for (;;) {
        /* He rolls with his eyes shut. */
        GUEST_CALL(QueueUpload(cpu, 0xe9b1, 0xbfa1));
        SLEEP(0xe9b8, 1);
        GUEST_CALL(QueueUpload(cpu, 0xe9bf, 0xbfaa));
        SLEEP(0xe9c6, 1);
        LdaAbsY(cpu, 0xe9cd, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe9d0)) SetAbsY(cpu, 0xe9d2, TASK_LOOPS_A, 0xc);
        DecTask(cpu, 0xe9d8, TASK_LOOPS_A);
        if (Beq(cpu, 0xe9dc)) break;
        JmpAbs(cpu, 0xe9de);
    }
    /* He hits the first foe, which becomes the cup. */
    LdxAbs(cpu, 0xe9e1, FOE_OBJECTS);
    SetAbsX(cpu, 0xe9e4, TASK_WORD_E, 1);
    StaAbs(cpu, 0xe9ea, CUP_OPEN);
    GUEST_CALL(QueueUpload(cpu, 0xe9ed, 0xbf37));
    LdyDp(cpu, 0xe9f4, DP_TASK);
    LdaAbsY(cpu, 0xe9f6, TASK_SPRITE_BUCKET);
    DecA(cpu, 0xe9f9);
    StaAbsY(cpu, 0xe9fa, TASK_SPRITE_BUCKET);
    SLEEP(0xe9fd, 11);
    /* He stops and looks around. */
    TASK_HALT(0xea04);
    GUEST_CALL(QueueUpload(cpu, 0xea07, 0xbf7d));
    LdyDp(cpu, 0xea0e, DP_TASK);
    SLEEP(0xea10, 39);
    SetAbsY(cpu, 0xea17, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xea1d, 0xbf74));
    LdyDp(cpu, 0xea24, DP_TASK);
    SLEEP(0xea26, 23);
    SetAbsY(cpu, 0xea2d, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xea33, 0xbf86));
    LdyDp(cpu, 0xea3a, DP_TASK);
    SLEEP(0xea3c, 15);
    /* He is hit again and thrown up. */
    TASK_MOVE_PULLED(0xea43, 0x48, 0, 2, 0, 0xc0, 0x1a);
    LdaImm(cpu, 0xea4f, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xea52, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xea56, TASK_WORD_H, 0);
    StzAbs(cpu, 0xea5c, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xea5f, DP_TASK);
    LdaAbsX(cpu, 0xea61, TASK_Y);
    SubImm(cpu, 0xea64, 8);
    StaAbsY(cpu, 0xea68, TASK_Y);
    LdaAbsX(cpu, 0xea6b, TASK_X);
    StaAbsY(cpu, 0xea6e, TASK_X);
    Txy(cpu, 0xea71);
    GUEST_CALL(QueueUpload(cpu, 0xea72, 0xbf98));
    LdyDp(cpu, 0xea79, DP_TASK);
    SLEEP(0xea7b, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xea82, 0xbfa1));
        SLEEP(0xea89, 1);
        GUEST_CALL(QueueUpload(cpu, 0xea90, 0xbfaa));
        SLEEP(0xea97, 1);
        LdaAbsY(cpu, 0xea9e, TASK_LOOPS_A);
        if (!Bne(cpu, 0xeaa1)) SetAbsY(cpu, 0xeaa3, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xeaa9, TASK_LOOPS_A);
        if (Beq(cpu, 0xeaad)) break;
        JmpAbs(cpu, 0xeaaf);
    }
    /* A bounce straight up. */
    TASK_MOVE_PULLED(0xeab2, 0x3f, 0, 2, 0, 0xc0, 0x19);
    LdaImm(cpu, 0xeabe, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xeac1, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xeac5, TASK_WORD_H, 0);
    StzAbs(cpu, 0xeacb, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xeace, DP_TASK);
    LdaAbsX(cpu, 0xead0, TASK_Y);
    SubImm(cpu, 0xead3, 8);
    StaAbsY(cpu, 0xead7, TASK_Y);
    LdaAbsX(cpu, 0xeada, TASK_X);
    SubImm(cpu, 0xeadd, 8);
    StaAbsY(cpu, 0xeae1, TASK_X);
    Txy(cpu, 0xeae4);
    GUEST_CALL(QueueUpload(cpu, 0xeae5, 0xbf98));
    LdyDp(cpu, 0xeaec, DP_TASK);
    SLEEP(0xeaee, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xeaf5, 0xbfa1));
        SLEEP(0xeafc, 1);
        GUEST_CALL(QueueUpload(cpu, 0xeb03, 0xbfaa));
        SLEEP(0xeb0a, 1);
        LdaAbsY(cpu, 0xeb11, TASK_LOOPS_A);
        if (!Bne(cpu, 0xeb14)) SetAbsY(cpu, 0xeb16, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xeb1c, TASK_LOOPS_A);
        if (Beq(cpu, 0xeb20)) break;
        JmpAbs(cpu, 0xeb22);
    }
    /* A last low bounce. */
    TASK_MOVE_PULLED(0xeb25, 0x42, 0, 1, 0, 0xc0, 0xb);
    GUEST_CALL(QueueUpload(cpu, 0xeb31, 0xbf98));
    LdyDp(cpu, 0xeb38, DP_TASK);
    SLEEP(0xeb3a, 15);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xeb41, 0xbfa1));
        SLEEP(0xeb48, 1);
        GUEST_CALL(QueueUpload(cpu, 0xeb4f, 0xbfaa));
        SLEEP(0xeb56, 1);
        LdaAbsY(cpu, 0xeb5d, TASK_LOOPS_A);
        if (!Bne(cpu, 0xeb60)) SetAbsY(cpu, 0xeb62, TASK_LOOPS_A, 0xb);
        DecTask(cpu, 0xeb68, TASK_LOOPS_A);
        if (Beq(cpu, 0xeb6c)) break;
        JmpAbs(cpu, 0xeb6e);
    }
    /* He stands. */
    TASK_HALT(0xeb71);
    GUEST_CALL(QueueUpload(cpu, 0xeb74, 0xbf6b));
    LdyDp(cpu, 0xeb7b, DP_TASK);
    SLEEP(0xeb7d, 15);
    GUEST_CALL(QueueUpload(cpu, 0xeb84, 0xbf8f));
    SLEEP(0xeb8b, 5);
    GUEST_CALL(QueueUpload(cpu, 0xeb92, 0xbf7d));
    LdyDp(cpu, 0xeb99, DP_TASK);
    SLEEP(0xeb9b, 15);
    /* A somersault to the upper right. */
    TASK_MOVE_PULLED(0xeba2, 0x2c, 0, 2, 0, 0xc0, 0x14);
    SetAbsY(cpu, 0xebae, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xebb4, 0xc06e));
    LdyDp(cpu, 0xebbb, DP_TASK);
    SLEEP(0xebbd, 15);
    GUEST_CALL(QueueUpload(cpu, 0xebc4, 0xc07f));
    SLEEP(0xebcb, 3);
    GUEST_CALL(QueueUpload(cpu, 0xebd2, 0xc090));
    SLEEP(0xebd9, 3);
    GUEST_CALL(QueueUpload(cpu, 0xebe0, 0xc0a1));
    SLEEP(0xebe7, 3);
    GUEST_CALL(QueueUpload(cpu, 0xebee, 0xc0b2));
    SLEEP(0xebf5, 3);
    GUEST_CALL(QueueUpload(cpu, 0xebfc, 0xc0c3));
    LdyDp(cpu, 0xec03, DP_TASK);
    SLEEP(0xec05, 15);
    /* He lands, stands and looks around. */
    TASK_HALT(0xec0c);
    GUEST_CALL(QueueUpload(cpu, 0xec0f, 0xc0d4));
    SLEEP(0xec16, 5);
    SetAbsY(cpu, 0xec1d, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xec23, 0xbf7d));
    LdyDp(cpu, 0xec2a, DP_TASK);
    SLEEP(0xec2c, 15);
    GUEST_CALL(QueueUpload(cpu, 0xec33, 0xc211));
    LdyDp(cpu, 0xec3a, DP_TASK);
    SLEEP(0xec3c, 15);
    GUEST_CALL(QueueUpload(cpu, 0xec43, 0xbf7d));
    SLEEP(0xec4a, 5);
    /* A somersault back to the left. */
    TASK_MOVE_PULLED(0xec51, 0x50, 0, 2, 0, 0xc0, 0x1f);
    SetAbsY(cpu, 0xec5d, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xec63, 0xc06e));
    LdyDp(cpu, 0xec6a, DP_TASK);
    SLEEP(0xec6c, 15);
    GUEST_CALL(QueueUpload(cpu, 0xec73, 0xc0c3));
    LdyDp(cpu, 0xec7a, DP_TASK);
    SLEEP(0xec7c, 15);
    /* He lands on the ledge. */
    TASK_MOVE_PULLED(0xec83, 0, 0, 0, 0, 0x10, 0);
    GUEST_CALL(QueueUpload(cpu, 0xec8f, 0xc0d4));
    SLEEP(0xec96, 5);
    SetAbsY(cpu, 0xec9d, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xeca3, 0xbf7d));
    LdyDp(cpu, 0xecaa, DP_TASK);
    SLEEP(0xecac, 79);
    /* He turns to the player. */
    GUEST_CALL(QueueUpload(cpu, 0xecb3, 0xbf8f));
    SLEEP(0xecba, 5);
    GUEST_CALL(QueueUpload(cpu, 0xecc1, 0xbf6b));
    LdyDp(cpu, 0xecc8, DP_TASK);
    SLEEP(0xecca, 15);
    for (;;) {
        /* He waves; the scene is done after five times. */
        SetAbsY(cpu, 0xecd1, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xecd7, 0xbfc4));
        SLEEP(0xecde, 9);
        GUEST_CALL(QueueUpload(cpu, 0xece5, 0xbfd5));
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
    SetAbsY(cpu, 0xed10, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0xed16, 0x86ed0e);   /* IntroSleepForever */
    return Rtl(cpu, 0xed22);
}

/* $86:ED23: Y = Kirby. Two-player course 1: he crosses as a fireball, comes back and stops
 * at the foe, is knocked away and gets stuck in the ground with his head. */
static RecompReturn IntroVersus1Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The second Kirby, and Whispy Woods. */
    LdaImm(cpu, 0xed23, TASK_INTRO_KIRBY_2);
    GUEST_CALL(JslGuest(cpu, 0xed26, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaImm(cpu, 0xed2a, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0xed2d, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xed31, TASK_X, 0x78);
    SetAbsY(cpu, 0xed37, TASK_Y, 0x57);
    SetAbsY(cpu, 0xed3d, TASK_WORD_A, 1);
    StaAbsY(cpu, 0xed43, TASK_WORD_C);
    SetAbsY(cpu, 0xed46, TASK_LAYOUTS, 0xcc1d);
    /* A Gordo flies behind and in front. */
    LdaImm(cpu, 0xed4c, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xed4f, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xed53, TASK_WORD_A, 2);
    LdyDp(cpu, 0xed59, DP_TASK);
    /* The flames; the update routine tells them where he is. */
    SetAbsY(cpu, 0xed5b, TASK_WORD_C, 0);
    GUEST_CALL(JsrBody(cpu, 0xed61, IntroFlamesCreate));
    SetTaskUpdate(cpu, 0xed64, 0x86b520);   /* IntroAbilityUpdate */
    /* Outside the right edge for a while. */
    TASK_PLACE(0xed70, 0xf8, 0x82);
    SHOW_FRAME(0xed77, 0xff, 133);
    TASK_DRIFT(0xed7c, -0x200, 0);
    for (;;) {
        /* The fireball crosses to the left: six pictures, eleven times. */
        SetAbsY(cpu, 0xed83, TASK_ANIMATION, 0xb);
        GUEST_CALL(QueueUpload(cpu, 0xed89, 0xc421));
        LdyDp(cpu, 0xed90, DP_TASK);
        GUEST_CALL(QueueUpload(cpu, 0xed92, 0xc366));
        SLEEP(0xed99, 1);
        GUEST_CALL(QueueUpload(cpu, 0xeda0, 0xc377));
        SLEEP(0xeda7, 1);
        GUEST_CALL(QueueUpload(cpu, 0xedae, 0xc410));
        SLEEP(0xedb5, 1);
        SetAbsY(cpu, 0xedbc, TASK_ANIMATION, 0xc);
        GUEST_CALL(QueueUpload(cpu, 0xedc2, 0xc366));
        SLEEP(0xedc9, 1);
        GUEST_CALL(QueueUpload(cpu, 0xedd0, 0xc377));
        SLEEP(0xedd7, 1);
        GUEST_CALL(QueueUpload(cpu, 0xedde, 0xc410));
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
        GUEST_CALL(QueueUpload(cpu, 0xee20, 0xc366));
        SLEEP(0xee27, 1);
        GUEST_CALL(QueueUpload(cpu, 0xee2e, 0xc377));
        SLEEP(0xee35, 1);
        GUEST_CALL(QueueUpload(cpu, 0xee3c, 0xc410));
        SLEEP(0xee43, 1);
        SetAbsY(cpu, 0xee4a, TASK_ANIMATION, 0xa);
        GUEST_CALL(QueueUpload(cpu, 0xee50, 0xc366));
        SLEEP(0xee57, 1);
        GUEST_CALL(QueueUpload(cpu, 0xee5e, 0xc377));
        SLEEP(0xee65, 1);
        GUEST_CALL(QueueUpload(cpu, 0xee6c, 0xc410));
        SLEEP(0xee73, 1);
        LdaAbsY(cpu, 0xee7a, TASK_LOOPS_A);
        if (!Bne(cpu, 0xee7d)) SetAbsY(cpu, 0xee7f, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xee85, TASK_LOOPS_A);
        if (Beq(cpu, 0xee89)) break;
        JmpAbs(cpu, 0xee8b);
    }
    /* He knocks the first foe. */
    LdxAbs(cpu, 0xee8e, FOE_OBJECTS);
    SetAbsX(cpu, 0xee91, TASK_WORD_A, 0);
    SetAbsX(cpu, 0xee97, TASK_WORD_F, 0);
    IncA(cpu, 0xee9d);
    StaAbsX(cpu, 0xee9e, 0x571c);
    StaAbsX(cpu, 0xeea1, TASK_WORD_G);
    StaAbsX(cpu, 0xeea4, TASK_CLONE_PARENT);
    /* The last pictures of the fireball. */
    SetAbsY(cpu, 0xeea7, TASK_ANIMATION, 9);
    GUEST_CALL(QueueUpload(cpu, 0xeead, 0xc366));
    SLEEP(0xeeb4, 1);
    GUEST_CALL(QueueUpload(cpu, 0xeebb, 0xc377));
    SLEEP(0xeec2, 1);
    GUEST_CALL(QueueUpload(cpu, 0xeec9, 0xc410));
    SLEEP(0xeed0, 1);
    SetAbsY(cpu, 0xeed7, TASK_ANIMATION, 0xa);
    GUEST_CALL(QueueUpload(cpu, 0xeedd, 0xc366));
    SLEEP(0xeee4, 1);
    GUEST_CALL(QueueUpload(cpu, 0xeeeb, 0xc377));
    SLEEP(0xeef2, 1);
    GUEST_CALL(QueueUpload(cpu, 0xeef9, 0xc410));
    SLEEP(0xef00, 1);
    /* The ability ends: he slows down as a ball, with stars and a puff. */
    LdaAbsY(cpu, 0xef07, TASK_Y);
    AddImm(cpu, 0xef0a, 8);
    StaAbsY(cpu, 0xef0e, TASK_Y);
    SetAbsY(cpu, 0xef11, TASK_WORD_D, 1);
    TASK_DRIFT(0xef17, 0, 0);
    TASK_MOVE(0xef1e, 0, 0, 2, -8);
    SetAbsY(cpu, 0xef27, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xef2d, 0xbf37));
    LdyDp(cpu, 0xef34, DP_TASK);
    GUEST_CALL(CreateTask(cpu, 0xef36, TASK_COOL_DOWN));
    SetAbsY(cpu, 0xef3d, TASK_WORD_B, 0);
    LdaImm(cpu, 0xef43, TASK_LANDING_PUFF);
    GUEST_CALL(JslGuest(cpu, 0xef46, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xef4a, TASK_WORD_H, 0);
    LdyDp(cpu, 0xef50, DP_TASK);
    SLEEP(0xef52, 27);
    SetAbs(cpu, 0xef59, 0xd76c, 1);
    SetAbsY(cpu, 0xef5f, TASK_CALLBACK_PC, 0);
    /* He stops and stands for a long time. */
    TASK_HALT(0xef65);
    LdaAbsY(cpu, 0xef68, TASK_SPRITE_BUCKET);
    IncA(cpu, 0xef6b);
    StaAbsY(cpu, 0xef6c, TASK_SPRITE_BUCKET);
    SLEEP(0xef6f, 23);
    SetAbsY(cpu, 0xef76, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xef7c, 0xbf7d));
    LdyDp(cpu, 0xef83, DP_TASK);
    SLEEP(0xef85, 207);
    /* He is hit and thrown up, with a cloud of dust. */
    SetAbsY(cpu, 0xef8c, TASK_ANIMATION, 0);
    TASK_MOVE_PULLED(0xef92, 0x40, 0, 2, 0, 0xc0, 0x10);
    LdaImm(cpu, 0xef9e, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xefa1, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xefa5, TASK_WORD_H, 0);
    StzAbs(cpu, 0xefab, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xefae, DP_TASK);
    LdaAbsX(cpu, 0xefb0, TASK_Y);
    SubImm(cpu, 0xefb3, 0xe);
    StaAbsY(cpu, 0xefb7, TASK_Y);
    LdaAbsX(cpu, 0xefba, TASK_X);
    SubImm(cpu, 0xefbd, 6);
    StaAbsY(cpu, 0xefc1, TASK_X);
    Txy(cpu, 0xefc4);
    GUEST_CALL(QueueUpload(cpu, 0xefc5, 0xbf98));
    SLEEP(0xefcc, 7);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xefd3, 0xbfa1));
        SLEEP(0xefda, 1);
        GUEST_CALL(QueueUpload(cpu, 0xefe1, 0xbfaa));
        SLEEP(0xefe8, 1);
        LdaAbsY(cpu, 0xefef, TASK_LOOPS_A);
        if (!Bne(cpu, 0xeff2)) SetAbsY(cpu, 0xeff4, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xeffa, TASK_LOOPS_A);
        if (Beq(cpu, 0xeffe)) break;
        JmpAbs(cpu, 0xf000);
    }
    /* A second bounce to the upper left. */
    TASK_MOVE_PULLED(0xf003, 0x60, 0, 2, 0, 0xc0, 0x1d);
    LdaImm(cpu, 0xf00f, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xf012, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xf016, TASK_WORD_H, 0);
    StzAbs(cpu, 0xf01c, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xf01f, DP_TASK);
    LdaAbsX(cpu, 0xf021, TASK_Y);
    StaAbsY(cpu, 0xf024, TASK_Y);
    LdaAbsX(cpu, 0xf027, TASK_X);
    AddImm(cpu, 0xf02a, 6);
    StaAbsY(cpu, 0xf02e, TASK_X);
    Txy(cpu, 0xf031);
    GUEST_CALL(QueueUpload(cpu, 0xf032, 0xbf98));
    SLEEP(0xf039, 7);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xf040, 0xbfa1));
        SLEEP(0xf047, 1);
        GUEST_CALL(QueueUpload(cpu, 0xf04e, 0xbfaa));
        SLEEP(0xf055, 1);
        LdaAbsY(cpu, 0xf05c, TASK_LOOPS_A);
        if (!Bne(cpu, 0xf05f)) SetAbsY(cpu, 0xf061, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xf067, TASK_LOOPS_A);
        if (Beq(cpu, 0xf06b)) break;
        JmpAbs(cpu, 0xf06d);
    }
    /* His head is stuck in the ground; stars turn above him. */
    TASK_HALT(0xf070);
    LdxAbsY(cpu, 0xf073, TASK_X);
    LdaAbsY(cpu, 0xf076, TASK_Y);
    Tay(cpu, 0xf079);
    LdaImm(cpu, 0xf07a, TASK_INTRO_DIZZY_STARS);
    GUEST_CALL(JslGuest(cpu, 0xf07d, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaDp(cpu, 0xf081, DP_TASK);
    StaAbsY(cpu, 0xf083, TASK_WORD_B);
    Tay(cpu, 0xf086);
    LdaAbsY(cpu, 0xf087, TASK_Y);
    SubImm(cpu, 0xf08a, 6);
    StaAbsY(cpu, 0xf08e, 0x559c);
    AddImm(cpu, 0xf091, 2);
    StaAbsY(cpu, 0xf095, TASK_WORD_E);
    for (;;) {
        /* He kicks with his feet, up and down by two pixels. */
        LdaAbsY(cpu, 0xf098, 0x559c);
        StaAbsY(cpu, 0xf09b, TASK_Y);
        SetAbsY(cpu, 0xf09e, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xf0a4, 0xc05d));
        SLEEP(0xf0ab, 5);
        LdaAbsY(cpu, 0xf0b2, TASK_WORD_E);
        StaAbsY(cpu, 0xf0b5, TASK_Y);
        SetAbsY(cpu, 0xf0b8, TASK_ANIMATION, 0);
        GUEST_CALL(QueueUpload(cpu, 0xf0be, 0xc208));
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
    GUEST_CALL(JslGuest(cpu, 0xf0e8, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xf0ec, TASK_WORD_B, 0);
    SetAbsY(cpu, 0xf0f2, TASK_WORD_D, 0);
    LdaDp(cpu, 0xf0f8, DP_TASK);
    StaAbsY(cpu, 0xf0fa, TASK_WORD_H);
    SetAbsY(cpu, 0xf0fd, 0x559c, 1);
    LdaImm(cpu, 0xf103, TASK_INTRO_FLAME);
    GUEST_CALL(JslGuest(cpu, 0xf106, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xf10a, TASK_WORD_B, 2);
    SetAbsY(cpu, 0xf110, TASK_WORD_D, 0);
    LdaDp(cpu, 0xf116, DP_TASK);
    StaAbsY(cpu, 0xf118, TASK_WORD_H);
    SetAbsY(cpu, 0xf11b, 0x559c, 1);
    LdaImm(cpu, 0xf121, TASK_INTRO_FLAME);
    GUEST_CALL(JslGuest(cpu, 0xf124, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xf128, TASK_WORD_B, 4);
    SetAbsY(cpu, 0xf12e, TASK_WORD_D, 0);
    LdaDp(cpu, 0xf134, DP_TASK);
    StaAbsY(cpu, 0xf136, TASK_WORD_H);
    SetAbsY(cpu, 0xf139, 0x559c, 1);
    LdaImm(cpu, 0xf13f, TASK_INTRO_FLAME);
    GUEST_CALL(JslGuest(cpu, 0xf142, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xf146, TASK_WORD_B, 6);
    SetAbsY(cpu, 0xf14c, TASK_WORD_D, 0);
    LdaDp(cpu, 0xf152, DP_TASK);
    StaAbsY(cpu, 0xf154, TASK_WORD_H);
    SetAbsY(cpu, 0xf157, 0x559c, 1);
    /* The colors of the fireball. */
    LdyImm(cpu, 0xf15d, 0x82);
    LdxImm(cpu, 0xf160, 0xc7b2);
    LdaImm(cpu, 0xf163, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xf166, 0x8090c8));   /* KdcHlePaletteCopy */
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
