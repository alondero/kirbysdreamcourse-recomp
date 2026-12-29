/* The scene of a hole in one, $84:BB38-$84:C3E0: nine letters, three fireworks and the 1UP
 * sign.
 *
 * $83:D2AB runs it when the ball sank with a player's first shot. It sets HOLE_IN_ONE_STEPS
 * to 3, creates a letter for each character of HOLE IN ONE (task $63) and three fireworks
 * (task $64), and waits until the counter is negative. Each firework takes one off when it
 * bursts. At 0 the letters fly off, and each takes one off in turn.
 *
 * A firework is a core with sixteen rays, made with the clone service. Every ray adds the
 * core's velocity to its own.
 *
 * docs/course-actors.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Task words. */
    LETTER_DELAY = TASK_WORD_A, LETTER_NUMBER = TASK_WORD_B, BOB_FRAMES = TASK_WORD_D,
    BOB_PLACE = TASK_WORD_H, FIREWORK_DELAY = TASK_WORD_B,

    /* Tables. */
    FIREWORK_PART_ROUTINES = 0xbcb1,
    LETTER_VELOCITY_X = 0x84bc12, LETTER_VELOCITY_Y = 0x84bc24, HOLE_IN_ONE_BOB = 0x84bc60,
    ONE_UP_LAYOUTS = 0x84c305, ONE_UP_TIMES = 0x84c335, ONE_UP_PLACES = 0x84c3b1,
    ONE_UP_PLACES_Y = 0x84c3b2,

    /* Values. */
    PICTURE_LETTER_APPEARS = 9, FIREWORK_PARTS = 0x14, ONE_UP_LAST_PLACE = 0x17,
    SOUND_ONE_UP = 0x2d, SOUND_FIREWORK = 0x3e, BOB_END = 0x63, FALL_ACCELERATION = 0x2000,
    LAYOUTS_LETTERS = 0xb269, LAYOUTS_FIREWORK = 0xb27f, PICTURE_NONE = 0xffff,
};

static RecompReturn FireworkCoreRise(CpuState *cpu);
static RecompReturn FireworkCoreBurst(CpuState *cpu);
static RecompReturn FireworkCoreFade(CpuState *cpu);
static RecompReturn FireworkRayToCore(CpuState *cpu);

/* $84:BB38: Task $63, one of the nine letters of HOLE IN ONE. LETTER_NUMBER is also
 * its picture. It bobs in place until the three
 * fireworks have burst, then falls off the screen in a direction of its own and counts
 * HOLE_IN_ONE_STEPS down. */
static RecompReturn HoleInOneLetterTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xbb38, TASK_LAYOUTS, LAYOUTS_LETTERS);
    SetAbsY(cpu, 0xbb3e, TASK_SPRITE_BUCKET, 1);
    SetAbsY(cpu, 0xbb44, TASK_ANIMATION, PICTURE_NONE);
    /* Wait for its turn. */
    LdaAbsY(cpu, 0xbb4a, LETTER_DELAY);
    JSL_AWAY(0xbb4d, AT(TaskSleep));
    SetAbsY(cpu, 0xbb51, BOB_FRAMES, 0);
    StaAbsY(cpu, 0xbb57, BOB_PLACE);
    SetTaskUpdate(cpu, 0xbb5a, AT(HoleInOneLetterBob));
    /* Two pictures of its appearance, then the letter. */
    SetAbsY(cpu, 0xbb66, TASK_ANIMATION, PICTURE_LETTER_APPEARS);
    SLEEP(0xbb6c, 3);
    IncTask(cpu, 0xbb73, TASK_ANIMATION);
    SLEEP(0xbb77, 3);
    LdaAbsY(cpu, 0xbb7e, LETTER_NUMBER);
    StaAbsY(cpu, 0xbb81, TASK_ANIMATION);
    do {
        /* Until all fireworks have burst. */
        SLEEP(0xbb84, 0);
        LdaAbs(cpu, 0xbb8b, HOLE_IN_ONE_STEPS);
    } while (Bne(cpu, 0xbb8e));
    /* Fly off: the velocity by letter, as 8.8 fixed point, first X and then Y. */
    SetAbsY(cpu, 0xbb90, TASK_CALLBACK_PC, 0);
    LdaAbsY(cpu, 0xbb96, LETTER_NUMBER);
    LdaWordTable(cpu, 0xbb99, LETTER_VELOCITY_X);
    Pha(cpu, 0xbb9f);
    AndImm(cpu, 0xbba0, 0xff);
    Xba(cpu, 0xbba3);
    StaAbsY(cpu, 0xbba4, TASK_VELOCITY_X_FRACTION);
    Pla(cpu, 0xbba7);
    if (!Bmi(cpu, 0xbba8)) {
        AndImm(cpu, 0xbbaa, 0xff00);
        Xba(cpu, 0xbbad);
        StaAbsY(cpu, 0xbbae, TASK_VELOCITY_X);
        Bra(cpu, 0xbbb1);
    } else {
        Xba(cpu, 0xbbb3);
        OraImm(cpu, 0xbbb4, 0xff00);
        StaAbsY(cpu, 0xbbb7, TASK_VELOCITY_X);
    }
    /* The same for Y. */
    LdaLongX(cpu, 0xbbba, LETTER_VELOCITY_Y);
    Pha(cpu, 0xbbbe);
    AndImm(cpu, 0xbbbf, 0xff);
    Xba(cpu, 0xbbc2);
    StaAbsY(cpu, 0xbbc3, TASK_VELOCITY_Y_FRACTION);
    Pla(cpu, 0xbbc6);
    if (!Bmi(cpu, 0xbbc7)) {
        AndImm(cpu, 0xbbc9, 0xff00);
        Xba(cpu, 0xbbcc);
        StaAbsY(cpu, 0xbbcd, TASK_VELOCITY_Y);
        Bra(cpu, 0xbbd0);
    } else {
        Xba(cpu, 0xbbd2);
        OraImm(cpu, 0xbbd3, 0xff00);
        StaAbsY(cpu, 0xbbd6, TASK_VELOCITY_Y);
    }
    /* 81 frames, falling faster and faster. */
    SetAbsY(cpu, 0xbbd9, TASK_LOOPS, 0x50);
    for (;;) {
        SLEEP(0xbbdf, 0);
        LdaImm(cpu, 0xbbe6, FALL_ACCELERATION);
        AddAbsY(cpu, 0xbbe9, TASK_VELOCITY_Y_FRACTION);
        StaAbsY(cpu, 0xbbed, TASK_VELOCITY_Y_FRACTION);
        LdaImm(cpu, 0xbbf0, 0);
        AdcAbsY(cpu, 0xbbf3, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xbbf6, TASK_VELOCITY_Y);
        DecTask(cpu, 0xbbf9, TASK_LOOPS);
        if (Beq(cpu, 0xbbfd)) break;
        JmpAbs(cpu, 0xbbff);
    }
    SLEEP(0xbc02, 15);
    DecAbs(cpu, 0xbc09, HOLE_IN_ONE_STEPS);
    LdyDp(cpu, 0xbc0c, DP_TASK);
    return JmlBody(cpu, 0xbc0e, KdcHleTaskFree);
    }
}

/* $84:BC36: Update of a letter that has appeared: every 8 frames, move it a pixel up or down
 * by HOLE_IN_ONE_BOB. */
static RecompReturn HoleInOneLetterBob(CpuState *cpu) {
    DecAbsX(cpu, 0xbc36, BOB_FRAMES);
    if (!Bpl(cpu, 0xbc39)) {
        /* The next step. The entry $63 leads back to the start. */
        SetAbsY(cpu, 0xbc3b, BOB_FRAMES, 7);
        LdaAbsY(cpu, 0xbc41, BOB_PLACE);
        IncA(cpu, 0xbc44);
        IncA(cpu, 0xbc45);
        for (;;) {
            StaAbsY(cpu, 0xbc46, BOB_PLACE);
            Tax(cpu, 0xbc49);
            LdaLongX(cpu, 0xbc4a, HOLE_IN_ONE_BOB);
            CmpImm(cpu, 0xbc4e, BOB_END);
            if (Bne(cpu, 0xbc51)) break;
            LdaImm(cpu, 0xbc53, 0);
            Bra(cpu, 0xbc56);
        }
        AddAbsY(cpu, 0xbc58, TASK_SCREEN_Y);
        StaAbsY(cpu, 0xbc5c, TASK_SCREEN_Y);
    }
    return Rtl(cpu, 0xbc5f);
}

/* $84:BC72: Y = a ray. Give it the layouts of the firework and the two callbacks: follow the
 * core, and move and draw. Put it at the core. */
static RecompReturn FireworkRaySetup(CpuState *cpu) {
    SetAbsY(cpu, 0xbc72, TASK_LAYOUTS, LAYOUTS_FIREWORK);
    SetAbsY(cpu, 0xbc78, TASK_SPRITE_BUCKET, 0);
    SetTaskUpdate(cpu, 0xbc7e, AT(FireworkRayFollow));
    SetTaskDraw(cpu, 0xbc8a, AT(TaskMotionDrawScreen));
    GUEST_CALL(JsrBody(cpu, 0xbc96, FireworkRayToCore));
    SetAbsY(cpu, 0xbc99, TASK_PRIORITY, 8);
    return Rts(cpu, 0xbc9f);
}

/* $84:BCA0: Task $64, a firework over the letters. The creator makes clone 0; it clones the
 * rays, 4 to 19. The clone number picks the routine; the entries for 1 to 3 are parts of the
 * core that nothing starts. */
static RecompReturn FireworkTask(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xbca0, TaskMotionClear));
    /* There are 20 parts. */
    LdaAbsY(cpu, 0xbca4, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0xbca7, FIREWORK_PARTS);
    while (Bcs(cpu, 0xbcaa)) {}
    AslA(cpu, 0xbcac);
    Tax(cpu, 0xbcad);
    return JmpTableAway(cpu, 0xbcae, FIREWORK_PART_ROUTINES);
}

/* $84:BCD9: Clone 0. Wait 80 frames and FIREWORK_DELAY more, start the first eight rays with a
 * bang, count HOLE_IN_ONE_STEPS down, and go on as the core. */
static RecompReturn FireworkCore(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Hidden until its time. */
    SetAbsY(cpu, 0xbcd9, TASK_ANIMATION, PICTURE_NONE);
    SLEEP(0xbcdf, 79);
    LdaAbsY(cpu, 0xbce6, FIREWORK_DELAY);
    JSL_AWAY(0xbce9, AT(TaskSleep));
    /* The bang and the first eight rays. */
    GUEST_CALL(PlaySound(cpu, 0xbced, SOUND_FIREWORK));
    TASK_CLONE(0xbcf4, 4);
    TASK_CLONE(0xbcf8, 6);
    TASK_CLONE(0xbcfc, 8);
    TASK_CLONE(0xbd00, 0xa);
    TASK_CLONE(0xbd04, 0xc);
    TASK_CLONE(0xbd08, 0xe);
    TASK_CLONE(0xbd0c, 0x10);
    TASK_CLONE(0xbd10, 0x12);
    /* One firework less to wait for. */
    DecAbs(cpu, 0xbd14, HOLE_IN_ONE_STEPS);
    return FireworkCoreRise(cpu);
    }
}

/* $84:BD17: The core shoots up, slows down and starts to fall while its pictures change.
 * Goes on with the second burst. */
static RecompReturn FireworkCoreRise(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xbd17, TASK_LAYOUTS, LAYOUTS_FIREWORK);
    SetAbsY(cpu, 0xbd1d, TASK_SPRITE_BUCKET, 0);
    SetTaskUpdate(cpu, 0xbd23, AT(TaskMotionDrawScreen));
    TASK_DRIFT(0xbd2f, 0, -0x600);
    SHOW_FRAME(0xbd36, 0, 1);
    SHOW_FRAME(0xbd3b, 1, 1);
    TASK_DRIFT(0xbd40, 0, -0xf4);
    TASK_PULLED(0xbd47, 0xc0, 0x10);
    SHOW_FRAME(0xbd4d, 2, 3);
    SHOW_FRAME(0xbd52, 1, 3);
    SHOW_FRAME(0xbd57, 3, 3);
    SHOW_FRAME(0xbd5c, 4, 3);
    SHOW_FRAME(0xbd61, 5, 5);
    return FireworkCoreBurst(cpu);
    }
}

/* $84:BD66: The second burst: start the eight quick rays, 5 to 19. */
static RecompReturn FireworkCoreBurst(CpuState *cpu) {
    TASK_CLONE(0xbd66, 5);
    TASK_CLONE(0xbd6a, 7);
    TASK_CLONE(0xbd6e, 9);
    TASK_CLONE(0xbd72, 0xb);
    TASK_CLONE(0xbd76, 0xd);
    TASK_CLONE(0xbd7a, 0xf);
    TASK_CLONE(0xbd7e, 0x11);
    TASK_CLONE(0xbd82, 0x13);
    return FireworkCoreFade(cpu);
}

/* $84:BD86: Flicker through the last pictures of the core and end the task. */
static RecompReturn FireworkCoreFade(CpuState *cpu) {
    GUEST_RESUMABLE {
    SHOW_FRAME(0xbd86, 0xff, 3);
    SHOW_FRAME(0xbd8b, 3, 3);
    SHOW_FRAME(0xbd90, 4, 3);
    SHOW_FRAME(0xbd95, 5, 3);
    SHOW_FRAME(0xbd9a, 0xff, 3);
    LdyDp(cpu, 0xbd9f, DP_TASK);
    return JmlBody(cpu, 0xbda1, KdcHleTaskFree);
    }
}

/* $84:BDA5: Clone 4, first burst. After 8 frames, a ray goes up from the core and slows
 * down; a second one follows it from farther out. */
static RecompReturn FireworkRaysUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    SHOW_FRAME(0xbda5, 0xff, 7);
    GUEST_CALL(JsrBody(cpu, 0xbdaa, FireworkRaySetup));
    LdaAbsY(cpu, 0xbdad, TASK_SCREEN_Y);
    AddImm(cpu, 0xbdb0, 0xffe7);
    StaAbsY(cpu, 0xbdb4, TASK_SCREEN_Y);
    Tyx(cpu, 0xbdb7);
    StzAbsX(cpu, 0xbdb8, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbdbb, 0x40, 0, 3, -0x2a);
    SHOW_FRAME(0xbdc4, 6, 11);
    SHOW_FRAME(0xbdc9, 0xe, 9);
    /* The second ray starts at the core again. */
    GUEST_CALL(JsrBody(cpu, 0xbdce, FireworkRayToCore));
    LdaAbsY(cpu, 0xbdd1, TASK_SCREEN_Y);
    AddImm(cpu, 0xbdd4, 0xffe1);
    StaAbsY(cpu, 0xbdd8, TASK_SCREEN_Y);
    Tyx(cpu, 0xbddb);
    StzAbsX(cpu, 0xbddc, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbddf, 0x40, 0, 3, -0x30);
    SHOW_FRAME(0xbde8, 6, 3);
    SHOW_FRAME(0xbded, 0xe, 11);
    LdyDp(cpu, 0xbdf2, DP_TASK);
    return JmlBody(cpu, 0xbdf4, KdcHleTaskFree);
    }
}

/* $84:BDF8: Clone 5, second burst: one faster ray up, for a moment. */
static RecompReturn FireworkQuickRayUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xbdf8, FireworkRaySetup));
    LdaAbsY(cpu, 0xbdfb, TASK_SCREEN_Y);
    AddImm(cpu, 0xbdfe, 0xffe7);
    StaAbsY(cpu, 0xbe02, TASK_SCREEN_Y);
    Tyx(cpu, 0xbe05);
    StzAbsX(cpu, 0xbe06, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbe09, 0x40, 0, 4, -0x51);
    SHOW_FRAME(0xbe12, 6, 3);
    LdyDp(cpu, 0xbe17, DP_TASK);
    return JmlBody(cpu, 0xbe19, KdcHleTaskFree);
    }
}

/* $84:BE1D: Clone 6, first burst. After 8 frames, a ray goes up and left from the core and
 * slows down; a second one follows it from farther out. */
static RecompReturn FireworkRaysUpLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    SHOW_FRAME(0xbe1d, 0xff, 7);
    GUEST_CALL(JsrBody(cpu, 0xbe22, FireworkRaySetup));
    LdaAbsY(cpu, 0xbe25, TASK_SCREEN_X);
    AddImm(cpu, 0xbe28, 0xfff0);
    StaAbsY(cpu, 0xbe2c, TASK_SCREEN_X);
    Tyx(cpu, 0xbe2f);
    StzAbsX(cpu, 0xbe30, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xbe33, TASK_SCREEN_Y);
    AddImm(cpu, 0xbe36, 0xffef);
    StaAbsY(cpu, 0xbe3a, TASK_SCREEN_Y);
    Tyx(cpu, 0xbe3d);
    StzAbsX(cpu, 0xbe3e, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbe41, 0x60, 0, 3, -0x32);
    SHOW_FRAME(0xbe4a, 7, 11);
    SHOW_FRAME(0xbe4f, 0xf, 9);
    /* The second ray starts at the core again. */
    GUEST_CALL(JsrBody(cpu, 0xbe54, FireworkRayToCore));
    LdaAbsY(cpu, 0xbe57, TASK_SCREEN_X);
    AddImm(cpu, 0xbe5a, 0xffea);
    StaAbsY(cpu, 0xbe5e, TASK_SCREEN_X);
    Tyx(cpu, 0xbe61);
    StzAbsX(cpu, 0xbe62, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xbe65, TASK_SCREEN_Y);
    AddImm(cpu, 0xbe68, 0xffe7);
    StaAbsY(cpu, 0xbe6c, TASK_SCREEN_Y);
    Tyx(cpu, 0xbe6f);
    StzAbsX(cpu, 0xbe70, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbe73, 0x60, 0, 3, -0x39);
    SHOW_FRAME(0xbe7c, 7, 3);
    SHOW_FRAME(0xbe81, 0xf, 11);
    LdyDp(cpu, 0xbe86, DP_TASK);
    return JmlBody(cpu, 0xbe88, KdcHleTaskFree);
    }
}

/* $84:BE8C: Clone 7, second burst: one faster ray up and left, for a moment. */
static RecompReturn FireworkQuickRayUpLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xbe8c, FireworkRaySetup));
    LdaAbsY(cpu, 0xbe8f, TASK_SCREEN_X);
    AddImm(cpu, 0xbe92, 0xfff0);
    StaAbsY(cpu, 0xbe96, TASK_SCREEN_X);
    Tyx(cpu, 0xbe99);
    StzAbsX(cpu, 0xbe9a, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xbe9d, TASK_SCREEN_Y);
    AddImm(cpu, 0xbea0, 0xffef);
    StaAbsY(cpu, 0xbea4, TASK_SCREEN_Y);
    Tyx(cpu, 0xbea7);
    StzAbsX(cpu, 0xbea8, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbeab, 0x60, 0, 4, -0x46);
    SHOW_FRAME(0xbeb4, 7, 3);
    LdyDp(cpu, 0xbeb9, DP_TASK);
    return JmlBody(cpu, 0xbebb, KdcHleTaskFree);
    }
}

/* $84:BEBF: Clone 8, first burst. After 8 frames, a ray goes to the left from the core and
 * slows down; a second one follows it from farther out. */
static RecompReturn FireworkRaysLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    SHOW_FRAME(0xbebf, 0xff, 7);
    GUEST_CALL(JsrBody(cpu, 0xbec4, FireworkRaySetup));
    LdaAbsY(cpu, 0xbec7, TASK_SCREEN_X);
    AddImm(cpu, 0xbeca, 0xffe8);
    StaAbsY(cpu, 0xbece, TASK_SCREEN_X);
    Tyx(cpu, 0xbed1);
    StzAbsX(cpu, 0xbed2, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xbed5, TASK_SCREEN_Y);
    AddImm(cpu, 0xbed8, 0xffff);
    StaAbsY(cpu, 0xbedc, TASK_SCREEN_Y);
    Tyx(cpu, 0xbedf);
    StzAbsX(cpu, 0xbee0, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbee3, 0x80, 0, 3, -0x35);
    SHOW_FRAME(0xbeec, 8, 11);
    SHOW_FRAME(0xbef1, 0x10, 9);
    /* The second ray starts at the core again. */
    GUEST_CALL(JsrBody(cpu, 0xbef6, FireworkRayToCore));
    LdaAbsY(cpu, 0xbef9, TASK_SCREEN_X);
    AddImm(cpu, 0xbefc, 0xffe2);
    StaAbsY(cpu, 0xbf00, TASK_SCREEN_X);
    Tyx(cpu, 0xbf03);
    StzAbsX(cpu, 0xbf04, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xbf07, TASK_SCREEN_Y);
    AddImm(cpu, 0xbf0a, 0xffff);
    StaAbsY(cpu, 0xbf0e, TASK_SCREEN_Y);
    Tyx(cpu, 0xbf11);
    StzAbsX(cpu, 0xbf12, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbf15, 0x80, 0, 3, -0x3c);
    SHOW_FRAME(0xbf1e, 8, 3);
    SHOW_FRAME(0xbf23, 0x10, 11);
    LdyDp(cpu, 0xbf28, DP_TASK);
    return JmlBody(cpu, 0xbf2a, KdcHleTaskFree);
    }
}

/* $84:BF2E: Clone 9, second burst: one faster ray to the left, for a moment. */
static RecompReturn FireworkQuickRayLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xbf2e, FireworkRaySetup));
    LdaAbsY(cpu, 0xbf31, TASK_SCREEN_X);
    AddImm(cpu, 0xbf34, 0xffe8);
    StaAbsY(cpu, 0xbf38, TASK_SCREEN_X);
    Tyx(cpu, 0xbf3b);
    StzAbsX(cpu, 0xbf3c, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xbf3f, TASK_SCREEN_Y);
    AddImm(cpu, 0xbf42, 0xffff);
    StaAbsY(cpu, 0xbf46, TASK_SCREEN_Y);
    Tyx(cpu, 0xbf49);
    StzAbsX(cpu, 0xbf4a, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbf4d, 0x80, 0, 4, -0x48);
    SHOW_FRAME(0xbf56, 8, 3);
    LdyDp(cpu, 0xbf5b, DP_TASK);
    return JmlBody(cpu, 0xbf5d, KdcHleTaskFree);
    }
}

/* $84:BF61: Clone 10, first burst. After 8 frames, a ray goes down and left from the core
 * and slows down; a second one follows it from farther out. */
static RecompReturn FireworkRaysDownLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    SHOW_FRAME(0xbf61, 0xff, 7);
    GUEST_CALL(JsrBody(cpu, 0xbf66, FireworkRaySetup));
    LdaAbsY(cpu, 0xbf69, TASK_SCREEN_X);
    AddImm(cpu, 0xbf6c, 0xfff0);
    StaAbsY(cpu, 0xbf70, TASK_SCREEN_X);
    Tyx(cpu, 0xbf73);
    StzAbsX(cpu, 0xbf74, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xbf77, TASK_SCREEN_Y);
    AddImm(cpu, 0xbf7a, 0xf);
    StaAbsY(cpu, 0xbf7e, TASK_SCREEN_Y);
    Tyx(cpu, 0xbf81);
    StzAbsX(cpu, 0xbf82, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbf85, 0xa0, 0, 3, -0x32);
    SHOW_FRAME(0xbf8e, 9, 11);
    SHOW_FRAME(0xbf93, 0x11, 9);
    /* The second ray starts at the core again. */
    GUEST_CALL(JsrBody(cpu, 0xbf98, FireworkRayToCore));
    LdaAbsY(cpu, 0xbf9b, TASK_SCREEN_X);
    AddImm(cpu, 0xbf9e, 0xffea);
    StaAbsY(cpu, 0xbfa2, TASK_SCREEN_X);
    Tyx(cpu, 0xbfa5);
    StzAbsX(cpu, 0xbfa6, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xbfa9, TASK_SCREEN_Y);
    AddImm(cpu, 0xbfac, 0x17);
    StaAbsY(cpu, 0xbfb0, TASK_SCREEN_Y);
    Tyx(cpu, 0xbfb3);
    StzAbsX(cpu, 0xbfb4, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbfb7, 0xa0, 0, 3, -0x39);
    SHOW_FRAME(0xbfc0, 9, 3);
    SHOW_FRAME(0xbfc5, 0x11, 11);
    LdyDp(cpu, 0xbfca, DP_TASK);
    return JmlBody(cpu, 0xbfcc, KdcHleTaskFree);
    }
}

/* $84:BFD0: Clone 11, second burst: one faster ray down and left, for a moment. */
static RecompReturn FireworkQuickRayDownLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xbfd0, FireworkRaySetup));
    LdaAbsY(cpu, 0xbfd3, TASK_SCREEN_X);
    AddImm(cpu, 0xbfd6, 0xfff0);
    StaAbsY(cpu, 0xbfda, TASK_SCREEN_X);
    Tyx(cpu, 0xbfdd);
    StzAbsX(cpu, 0xbfde, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xbfe1, TASK_SCREEN_Y);
    AddImm(cpu, 0xbfe4, 0xf);
    StaAbsY(cpu, 0xbfe8, TASK_SCREEN_Y);
    Tyx(cpu, 0xbfeb);
    StzAbsX(cpu, 0xbfec, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xbfef, 0xa0, 0, 4, -0x46);
    SHOW_FRAME(0xbff8, 9, 3);
    LdyDp(cpu, 0xbffd, DP_TASK);
    return JmlBody(cpu, 0xbfff, KdcHleTaskFree);
    }
}

/* $84:C003: Clone 12, first burst. After 8 frames, a ray goes down from the core and slows
 * down; a second one follows it from farther out. */
static RecompReturn FireworkRaysDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    SHOW_FRAME(0xc003, 0xff, 7);
    GUEST_CALL(JsrBody(cpu, 0xc008, FireworkRaySetup));
    LdaAbsY(cpu, 0xc00b, TASK_SCREEN_Y);
    AddImm(cpu, 0xc00e, 0x17);
    StaAbsY(cpu, 0xc012, TASK_SCREEN_Y);
    Tyx(cpu, 0xc015);
    StzAbsX(cpu, 0xc016, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc019, 0xc0, 0, 3, -0x2a);
    SHOW_FRAME(0xc022, 0xa, 11);
    SHOW_FRAME(0xc027, 0x12, 9);
    /* The second ray starts at the core again. */
    GUEST_CALL(JsrBody(cpu, 0xc02c, FireworkRayToCore));
    LdaAbsY(cpu, 0xc02f, TASK_SCREEN_Y);
    AddImm(cpu, 0xc032, 0x1d);
    StaAbsY(cpu, 0xc036, TASK_SCREEN_Y);
    Tyx(cpu, 0xc039);
    StzAbsX(cpu, 0xc03a, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc03d, 0xc0, 0, 3, -0x30);
    SHOW_FRAME(0xc046, 0xa, 3);
    SHOW_FRAME(0xc04b, 0x12, 11);
    LdyDp(cpu, 0xc050, DP_TASK);
    return JmlBody(cpu, 0xc052, KdcHleTaskFree);
    }
}

/* $84:C056: Clone 13, second burst: one faster ray down, for a moment. */
static RecompReturn FireworkQuickRayDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xc056, FireworkRaySetup));
    LdaAbsY(cpu, 0xc059, TASK_SCREEN_Y);
    AddImm(cpu, 0xc05c, 0x17);
    StaAbsY(cpu, 0xc060, TASK_SCREEN_Y);
    Tyx(cpu, 0xc063);
    StzAbsX(cpu, 0xc064, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc067, 0xc0, 0, 4, -0x41);
    SHOW_FRAME(0xc070, 0xa, 3);
    LdyDp(cpu, 0xc075, DP_TASK);
    return JmlBody(cpu, 0xc077, KdcHleTaskFree);
    }
}

/* $84:C07B: Clone 14, first burst. After 8 frames, a ray goes down and right from the core
 * and slows down; a second one follows it from farther out. */
static RecompReturn FireworkRaysDownRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    SHOW_FRAME(0xc07b, 0xff, 7);
    GUEST_CALL(JsrBody(cpu, 0xc080, FireworkRaySetup));
    LdaAbsY(cpu, 0xc083, TASK_SCREEN_X);
    AddImm(cpu, 0xc086, 0x10);
    StaAbsY(cpu, 0xc08a, TASK_SCREEN_X);
    Tyx(cpu, 0xc08d);
    StzAbsX(cpu, 0xc08e, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xc091, TASK_SCREEN_Y);
    AddImm(cpu, 0xc094, 0xf);
    StaAbsY(cpu, 0xc098, TASK_SCREEN_Y);
    Tyx(cpu, 0xc09b);
    StzAbsX(cpu, 0xc09c, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc09f, 0xe0, 0, 3, -0x32);
    SHOW_FRAME(0xc0a8, 0xb, 11);
    SHOW_FRAME(0xc0ad, 0x13, 9);
    /* The second ray starts at the core again. */
    GUEST_CALL(JsrBody(cpu, 0xc0b2, FireworkRayToCore));
    LdaAbsY(cpu, 0xc0b5, TASK_SCREEN_X);
    AddImm(cpu, 0xc0b8, 0x16);
    StaAbsY(cpu, 0xc0bc, TASK_SCREEN_X);
    Tyx(cpu, 0xc0bf);
    StzAbsX(cpu, 0xc0c0, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xc0c3, TASK_SCREEN_Y);
    AddImm(cpu, 0xc0c6, 0x17);
    StaAbsY(cpu, 0xc0ca, TASK_SCREEN_Y);
    Tyx(cpu, 0xc0cd);
    StzAbsX(cpu, 0xc0ce, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc0d1, 0xe0, 0, 3, -0x39);
    SHOW_FRAME(0xc0da, 0xb, 3);
    SHOW_FRAME(0xc0df, 0x13, 11);
    LdyDp(cpu, 0xc0e4, DP_TASK);
    return JmlBody(cpu, 0xc0e6, KdcHleTaskFree);
    }
}

/* $84:C0EA: Clone 15, second burst: one faster ray down and right, for a moment. */
static RecompReturn FireworkQuickRayDownRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xc0ea, FireworkRaySetup));
    LdaAbsY(cpu, 0xc0ed, TASK_SCREEN_X);
    AddImm(cpu, 0xc0f0, 0x10);
    StaAbsY(cpu, 0xc0f4, TASK_SCREEN_X);
    Tyx(cpu, 0xc0f7);
    StzAbsX(cpu, 0xc0f8, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xc0fb, TASK_SCREEN_Y);
    AddImm(cpu, 0xc0fe, 0xf);
    StaAbsY(cpu, 0xc102, TASK_SCREEN_Y);
    Tyx(cpu, 0xc105);
    StzAbsX(cpu, 0xc106, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc109, 0xe0, 0, 4, -0x46);
    SHOW_FRAME(0xc112, 0xb, 3);
    LdyDp(cpu, 0xc117, DP_TASK);
    return JmlBody(cpu, 0xc119, KdcHleTaskFree);
    }
}

/* $84:C11D: Clone 16, first burst. After 8 frames, a ray goes to the right from the core and
 * slows down; a second one follows it from farther out. */
static RecompReturn FireworkRaysRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    SHOW_FRAME(0xc11d, 0xff, 7);
    GUEST_CALL(JsrBody(cpu, 0xc122, FireworkRaySetup));
    LdaAbsY(cpu, 0xc125, TASK_SCREEN_X);
    AddImm(cpu, 0xc128, 0x18);
    StaAbsY(cpu, 0xc12c, TASK_SCREEN_X);
    Tyx(cpu, 0xc12f);
    StzAbsX(cpu, 0xc130, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xc133, TASK_SCREEN_Y);
    AddImm(cpu, 0xc136, 0xffff);
    StaAbsY(cpu, 0xc13a, TASK_SCREEN_Y);
    Tyx(cpu, 0xc13d);
    StzAbsX(cpu, 0xc13e, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc141, 0, 0, 3, -0x35);
    SHOW_FRAME(0xc14a, 0xc, 11);
    SHOW_FRAME(0xc14f, 0x14, 9);
    /* The second ray starts at the core again. */
    GUEST_CALL(JsrBody(cpu, 0xc154, FireworkRayToCore));
    LdaAbsY(cpu, 0xc157, TASK_SCREEN_X);
    AddImm(cpu, 0xc15a, 0x1e);
    StaAbsY(cpu, 0xc15e, TASK_SCREEN_X);
    Tyx(cpu, 0xc161);
    StzAbsX(cpu, 0xc162, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xc165, TASK_SCREEN_Y);
    AddImm(cpu, 0xc168, 0xffff);
    StaAbsY(cpu, 0xc16c, TASK_SCREEN_Y);
    Tyx(cpu, 0xc16f);
    StzAbsX(cpu, 0xc170, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc173, 0, 0, 3, -0x3c);
    SHOW_FRAME(0xc17c, 0xc, 3);
    SHOW_FRAME(0xc181, 0x14, 11);
    LdyDp(cpu, 0xc186, DP_TASK);
    return JmlBody(cpu, 0xc188, KdcHleTaskFree);
    }
}

/* $84:C18C: Clone 17, second burst: one faster ray to the right, for a moment. */
static RecompReturn FireworkQuickRayRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xc18c, FireworkRaySetup));
    LdaAbsY(cpu, 0xc18f, TASK_SCREEN_X);
    AddImm(cpu, 0xc192, 0x18);
    StaAbsY(cpu, 0xc196, TASK_SCREEN_X);
    Tyx(cpu, 0xc199);
    StzAbsX(cpu, 0xc19a, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xc19d, TASK_SCREEN_Y);
    AddImm(cpu, 0xc1a0, 0xffff);
    StaAbsY(cpu, 0xc1a4, TASK_SCREEN_Y);
    Tyx(cpu, 0xc1a7);
    StzAbsX(cpu, 0xc1a8, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc1ab, 0, 0, 4, -0x48);
    SHOW_FRAME(0xc1b4, 0xc, 3);
    LdyDp(cpu, 0xc1b9, DP_TASK);
    return JmlBody(cpu, 0xc1bb, KdcHleTaskFree);
    }
}

/* $84:C1BF: Clone 18, first burst. After 8 frames, a ray goes up and right from the core and
 * slows down; a second one follows it from farther out. */
static RecompReturn FireworkRaysUpRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    SHOW_FRAME(0xc1bf, 0xff, 7);
    GUEST_CALL(JsrBody(cpu, 0xc1c4, FireworkRaySetup));
    LdaAbsY(cpu, 0xc1c7, TASK_SCREEN_X);
    AddImm(cpu, 0xc1ca, 0x10);
    StaAbsY(cpu, 0xc1ce, TASK_SCREEN_X);
    Tyx(cpu, 0xc1d1);
    StzAbsX(cpu, 0xc1d2, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xc1d5, TASK_SCREEN_Y);
    AddImm(cpu, 0xc1d8, 0xffef);
    StaAbsY(cpu, 0xc1dc, TASK_SCREEN_Y);
    Tyx(cpu, 0xc1df);
    StzAbsX(cpu, 0xc1e0, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc1e3, 0x20, 0, 3, -0x32);
    SHOW_FRAME(0xc1ec, 0xd, 11);
    SHOW_FRAME(0xc1f1, 0x15, 9);
    /* The second ray starts at the core again. */
    GUEST_CALL(JsrBody(cpu, 0xc1f6, FireworkRayToCore));
    LdaAbsY(cpu, 0xc1f9, TASK_SCREEN_X);
    AddImm(cpu, 0xc1fc, 0x16);
    StaAbsY(cpu, 0xc200, TASK_SCREEN_X);
    Tyx(cpu, 0xc203);
    StzAbsX(cpu, 0xc204, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xc207, TASK_SCREEN_Y);
    AddImm(cpu, 0xc20a, 0xffe7);
    StaAbsY(cpu, 0xc20e, TASK_SCREEN_Y);
    Tyx(cpu, 0xc211);
    StzAbsX(cpu, 0xc212, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc215, 0x20, 0, 3, -0x39);
    SHOW_FRAME(0xc21e, 0xd, 3);
    SHOW_FRAME(0xc223, 0x15, 11);
    LdyDp(cpu, 0xc228, DP_TASK);
    return JmlBody(cpu, 0xc22a, KdcHleTaskFree);
    }
}

/* $84:C22E: Clone 19, second burst: one faster ray up and right, for a moment. */
static RecompReturn FireworkQuickRayUpRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xc22e, FireworkRaySetup));
    LdaAbsY(cpu, 0xc231, TASK_SCREEN_X);
    AddImm(cpu, 0xc234, 0x10);
    StaAbsY(cpu, 0xc238, TASK_SCREEN_X);
    Tyx(cpu, 0xc23b);
    StzAbsX(cpu, 0xc23c, TASK_SCREEN_X_FRACTION);
    LdaAbsY(cpu, 0xc23f, TASK_SCREEN_Y);
    AddImm(cpu, 0xc242, 0xffef);
    StaAbsY(cpu, 0xc246, TASK_SCREEN_Y);
    Tyx(cpu, 0xc249);
    StzAbsX(cpu, 0xc24a, TASK_SCREEN_Y_FRACTION);
    TASK_MOVE(0xc24d, 0x20, 0, 4, -0x46);
    SHOW_FRAME(0xc256, 0xd, 3);
    LdyDp(cpu, 0xc25b, DP_TASK);
    return JmlBody(cpu, 0xc25d, KdcHleTaskFree);
    }
}

/* $84:C261: Update of a ray: add the core's velocity to its place, so that the whole
 * firework moves as one. */
static RecompReturn FireworkRayFollow(CpuState *cpu) {
    LdxAbsY(cpu, 0xc261, TASK_CLONE_PARENT);
    LdaAbsX(cpu, 0xc264, TASK_VELOCITY_X_FRACTION);
    AddAbsY(cpu, 0xc267, TASK_SCREEN_X_FRACTION);
    StaAbsY(cpu, 0xc26b, TASK_SCREEN_X_FRACTION);
    LdaAbsX(cpu, 0xc26e, TASK_VELOCITY_X);
    AdcAbsY(cpu, 0xc271, TASK_SCREEN_X);
    StaAbsY(cpu, 0xc274, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xc277, TASK_VELOCITY_Y_FRACTION);
    AddAbsY(cpu, 0xc27a, TASK_SCREEN_Y_FRACTION);
    StaAbsY(cpu, 0xc27e, TASK_SCREEN_Y_FRACTION);
    LdaAbsX(cpu, 0xc281, TASK_VELOCITY_Y);
    AdcAbsY(cpu, 0xc284, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xc287, TASK_SCREEN_Y);
    return Rtl(cpu, 0xc28a);
}

/* $84:C28B: Y = a ray. Put it at the core, its clone parent. */
static RecompReturn FireworkRayToCore(CpuState *cpu) {
    LdxAbsY(cpu, 0xc28b, TASK_CLONE_PARENT);
    LdaAbsX(cpu, 0xc28e, TASK_SCREEN_X);
    StaAbsY(cpu, 0xc291, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xc294, TASK_SCREEN_X_FRACTION);
    StaAbsY(cpu, 0xc297, TASK_SCREEN_X_FRACTION);
    LdaAbsX(cpu, 0xc29a, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xc29d, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xc2a0, TASK_SCREEN_Y_FRACTION);
    StaAbsY(cpu, 0xc2a3, TASK_SCREEN_Y_FRACTION);
    return Rts(cpu, 0xc2a6);
}

/* $84:C2A7: Task $67, created with the extra life for a hole in one: the word 1UP, drawn
 * with 24 small stars. Step through the pictures of the star, then end. */
static RecompReturn OneUpSignTask(CpuState *cpu) {
    enum { PICTURE_PLACE = TASK_WORD_B };
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xc2a7, TASK_SCREEN_Y, 0);
    SetAbsY(cpu, 0xc2ad, TASK_SCREEN_X, 8);
    SetAbsY(cpu, 0xc2b3, TASK_SPRITE_BUCKET, 0);
    SetTaskDraw(cpu, 0xc2b9, AT(OneUpSignDraw));
    SetAbsY(cpu, 0xc2c5, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xc2cb, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xc2ce, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xc2d1, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xc2d4, PICTURE_PLACE, 0xfffe);
    GUEST_CALL(PlaySound(cpu, 0xc2da, SOUND_ONE_UP));
    /* The next layout and its frames, until the time is negative. */
    LdyDp(cpu, 0xc2e1, DP_TASK);
    for (;;) {
        LdaAbsY(cpu, 0xc2e3, PICTURE_PLACE);
        IncA(cpu, 0xc2e6);
        IncA(cpu, 0xc2e7);
        StaAbsY(cpu, 0xc2e8, PICTURE_PLACE);
        Tax(cpu, 0xc2eb);
        LdaLongX(cpu, 0xc2ec, ONE_UP_LAYOUTS);
        StaAbsY(cpu, 0xc2f0, TASK_ANIMATION);
        LdaLongX(cpu, 0xc2f3, ONE_UP_TIMES);
        if (Bmi(cpu, 0xc2f7)) break;
        JSL_AWAY(0xc2f9, AT(TaskSleep));
        Bra(cpu, 0xc2fd);
    }
    LdyDp(cpu, 0xc2ff, DP_TASK);
    return JmlBody(cpu, 0xc301, KdcHleTaskFree);
    }
}

/* $84:C367: Draw callback: the star layout in TASK_ANIMATION at all 24 places of
 * ONE_UP_PLACES, on the screen. Layout 0 draws nothing. */
static RecompReturn OneUpSignDraw(CpuState *cpu) {
    enum { SIGN_X = 0x00, SIGN_Y = 0x02, DP_LAYOUT = 0xc0, PLACES_LEFT = TASK_WORD_A };
    GUEST_CALL(JslGuest(cpu, 0xc367, AT(KdcHleSpritePositionUpdate)));
    LdyDp(cpu, 0xc36b, DP_TASK);
    /* 24 places. */
    SetAbsY(cpu, 0xc36d, PLACES_LEFT, ONE_UP_LAST_PLACE);
    do {
        LdaAbsY(cpu, 0xc373, TASK_ANIMATION);
        if (Beq(cpu, 0xc376)) break;
        StaDp(cpu, 0xc378, DP_LAYOUT);
        LdaAbsY(cpu, 0xc37a, TASK_SCREEN_X);
        StaDp(cpu, 0xc37d, SIGN_X);
        LdaAbsY(cpu, 0xc37f, TASK_SCREEN_Y);
        StaDp(cpu, 0xc382, SIGN_Y);
        LdaAbsY(cpu, 0xc384, TASK_SPRITE_BUCKET);
        Pha(cpu, 0xc387);
        LdaAbsY(cpu, 0xc388, PLACES_LEFT);
        /* The place, as a byte for X and one for Y. */
        LdaWordTable(cpu, 0xc38b, ONE_UP_PLACES_Y);
        AndImm(cpu, 0xc391, 0xff);
        AddDp(cpu, 0xc394, SIGN_Y);
        Tay(cpu, 0xc397);
        LdaLongX(cpu, 0xc398, ONE_UP_PLACES);
        AndImm(cpu, 0xc39c, 0xff);
        AddDp(cpu, 0xc39f, SIGN_X);
        Tax(cpu, 0xc3a2);
        Pla(cpu, 0xc3a3);
        GUEST_CALL(JslGuest(cpu, 0xc3a4, AT(KdcHleSpriteSubmitScreen)));
        LdyDp(cpu, 0xc3a8, DP_TASK);
        DecTask(cpu, 0xc3aa, PLACES_LEFT);
    } while (Bpl(cpu, 0xc3ae));
    return Rtl(cpu, 0xc3b0);
}

const KdcRoutine kdc_hole_in_one_routines[] = {
    { 0x84bb38, 3, 0, HoleInOneLetterTask, RESUMES(0xbb51, 0xbb73, 0xbb7e, 0xbb8b, 0xbbe6,
        0xbc09) },
    { 0x84bc36, 3, 0, HoleInOneLetterBob, NULL },
    { 0x84bc72, 2, 0, FireworkRaySetup, NULL },
    { 0x84bca0, 0, 0, FireworkTask, NULL },
    { 0x84bcd9, 3, 0, FireworkCore, RESUMES(0xbce6, 0xbced) },
    { 0x84bd17, 3, 0, FireworkCoreRise, RESUMES(0xbd3b, 0xbd40, 0xbd52, 0xbd57, 0xbd5c, 0xbd61) },
    { 0x84bd66, 3, 0, FireworkCoreBurst, NULL },
    { 0x84bd86, 3, 0, FireworkCoreFade, RESUMES(0xbd8b, 0xbd90, 0xbd95, 0xbd9a, 0xbd9f) },
    { 0x84bda5, 3, 0, FireworkRaysUp, RESUMES(0xbdaa, 0xbdc9, 0xbdce, 0xbded, 0xbdf2) },
    { 0x84bdf8, 3, 0, FireworkQuickRayUp, RESUMES(0xbe17) },
    { 0x84be1d, 3, 0, FireworkRaysUpLeft, RESUMES(0xbe22, 0xbe4f, 0xbe54, 0xbe81, 0xbe86) },
    { 0x84be8c, 3, 0, FireworkQuickRayUpLeft, RESUMES(0xbeb9) },
    { 0x84bebf, 3, 0, FireworkRaysLeft, RESUMES(0xbec4, 0xbef1, 0xbef6, 0xbf23, 0xbf28) },
    { 0x84bf2e, 3, 0, FireworkQuickRayLeft, RESUMES(0xbf5b) },
    { 0x84bf61, 3, 0, FireworkRaysDownLeft, RESUMES(0xbf66, 0xbf93, 0xbf98, 0xbfc5, 0xbfca) },
    { 0x84bfd0, 3, 0, FireworkQuickRayDownLeft, RESUMES(0xbffd) },
    { 0x84c003, 3, 0, FireworkRaysDown, RESUMES(0xc008, 0xc027, 0xc02c, 0xc04b, 0xc050) },
    { 0x84c056, 3, 0, FireworkQuickRayDown, RESUMES(0xc075) },
    { 0x84c07b, 3, 0, FireworkRaysDownRight, RESUMES(0xc080, 0xc0ad, 0xc0b2, 0xc0df, 0xc0e4) },
    { 0x84c0ea, 3, 0, FireworkQuickRayDownRight, RESUMES(0xc117) },
    { 0x84c11d, 3, 0, FireworkRaysRight, RESUMES(0xc122, 0xc14f, 0xc154, 0xc181, 0xc186) },
    { 0x84c18c, 3, 0, FireworkQuickRayRight, RESUMES(0xc1b9) },
    { 0x84c1bf, 3, 0, FireworkRaysUpRight, RESUMES(0xc1c4, 0xc1f1, 0xc1f6, 0xc223, 0xc228) },
    { 0x84c22e, 3, 0, FireworkQuickRayUpRight, RESUMES(0xc25b) },
    { 0x84c261, 3, 0, FireworkRayFollow, NULL },
    { 0x84c28b, 2, 0, FireworkRayToCore, NULL },
    { 0x84c2a7, 3, 0, OneUpSignTask, RESUMES(0xc2fd) },
    { 0x84c367, 3, 0, OneUpSignDraw, NULL },
};
const unsigned kdc_hole_in_one_routine_count =
    sizeof(kdc_hole_in_one_routines) / sizeof(kdc_hole_in_one_routines[0]);
