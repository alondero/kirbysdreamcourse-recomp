/* Whispy Woods, spinners and Gordos, $84:D161-$84:D2C2 and $84:DB6A-$84:E165.
 *
 * The tasks behind three groups of special floors. src/decomp_special_floors.c tests the
 * ball against them and gives orders through task words; src/decomp_course_objects.c creates
 * them.
 *
 * A Gordo on a path has its place in course cells, in six words that other tasks use for
 * clones and motion: TASK_CLONE_PARENT is the fraction of X and TASK_CLONE_NUMBER its cell,
 * then GORDO_Y_FRACTION and so on. TASK_WORD_A is its object, TASK_WORD_B its kind,
 * TASK_WORD_C the kind counted from $80, TASK_WORD_D its direction: 0 up, 1 right, 2 down, 3
 * left. For a bobbing Gordo TASK_WORD_D tells whether it sinks.
 *
 * docs/course-actors.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    LAYOUT_BANK = 0x9e, TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c,
    TASK_WORD_D = 0x549c, TASK_WORD_H = 0x551c, TASK_WORD_I = 0x559c, TASK_WORD_E = 0x561c,
    TASK_WORD_F = 0x569c, TASK_WORD_J = 0x571c, TASK_WORD_G = 0x579c, GORDO_Y_FRACTION = 0x591c,
    GORDO_Y_CELL = 0x599c, GORDO_Z_FRACTION = 0x5a1c, GORDO_Z_LEVEL = 0x5a9c,
    TASK_LAYOUTS = 0x5e1c, TASK_LOOPS = 0x631c, WHISPY_COUNT = 0x693a, GORDOS_STOPPED = 0x6a26,
    SPINNERS_ON = 0x6a2a, WORLD_X = 0x6a82, WORLD_Y = 0x6a86, SCENE_HOLD_A = 0x6a8c,
    CELL_FLOOR_KINDS = 0x8390, COURSE_WIDTH = 0x8b92, OBJECT_SCREEN_X = 0xb638,
    OBJECT_SCREEN_Y = 0xb678, WHISPY_UPDATES = 0x84d20e, WHISPY_FIRST_TIMES = 0x84d214,
    WHISPY_BLINK_TIMES = 0x84d26c, WHISPY_BLINK_LAYOUTS = 0x84d27c, SPINNER_SLOW_TIMES = 0x84dc42,
    SPINNER_FAST_TIMES = 0x84dc4d, SPINNER_UPLOADS = 0x84dc58, GORDO_LAYOUTS = 0x84dd55,
    GORDO_DIRECTIONS = 0x84dd85, GORDO_BOB_STEPS = 0x84de0f, GORDO_BOB_SHADOWS = 0x84de10,
    GORDO_BOB_TIMES = 0x84de11, GORDO_BOB_WAYS = 0x84de12, GORDO_SPEED = 0x84e04f,
    GORDO_TURNS = 0x84e051,

    /* Values. */
    GORDO_SHADOW_PATH = 2, FACE_FRAMES = 0x3b, KIND_GORDO = 0x80, KIND_GORDO_BOBS_LATE = 0x94,
    KIND_GORDO_STAYS = 0xa2, TIMES_END = 0xff, SLEEP_LONG = 0x7fff, CELL_MIDDLE = 0x8000,
    LAYOUTS_WHISPY_BURST = 0xcc27, LAYOUTS_GORDO_SHADOW = 0xccb7, LAYOUTS_GORDO_BURST = 0xccbd,
    LAYOUT_WHISPY = 0xcd0f, LAYOUT_WHISPY_STRUCK = 0xcd17, LAYOUT_WHISPY_SHOWN = 0xcd1f,
    LAYOUT_WHISPY_BASE = 0xcd2c,
};

static RecompReturn WhispyFaceDraw(CpuState *cpu);
static RecompReturn SpinnerSlow(CpuState *cpu);
static RecompReturn SpinnerSlowDone(CpuState *cpu);
static RecompReturn SpinnerFast(CpuState *cpu);
static RecompReturn SpinnerFastDone(CpuState *cpu);
static RecompReturn GordoPathHeight(CpuState *cpu);

/* $84:D161: Task $48, a Whispy Woods. TASK_WORD_B is its order from the ball: 1 or 2 picks
 * one of the two faces for 60 frames, a negative value destroys the tree. TASK_WORD_D is set
 * while a face shows. Every tree starts to blink at another time, by WHISPY_COUNT. */
static RecompReturn WhispyTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Another first delay for each tree on the course. */
    LdaAbs(cpu, 0xd161, WHISPY_COUNT);
    Tax(cpu, 0xd164);
    IncA(cpu, 0xd165);
    AndImm(cpu, 0xd166, 7);
    StaAbs(cpu, 0xd169, WHISPY_COUNT);
    LdaLongX(cpu, 0xd16c, WHISPY_FIRST_TIMES);
    AndImm(cpu, 0xd170, 0xff);
    StaAbsY(cpu, 0xd173, TASK_WORD_C);
    SetAbsY(cpu, 0xd176, TASK_WORD_B, 0);
    SetAbsY(cpu, 0xd17c, TASK_WORD_D, 0);
    DecA(cpu, 0xd182);
    StaAbsY(cpu, 0xd183, TASK_WORD_A);
    /* The idle tree draws itself from its update. */
    SetAbsY(cpu, 0xd186, TASK_ANIMATION, LAYOUT_WHISPY);
    SetTaskUpdate(cpu, 0xd18c, 0x84d21c);   /* WhispyIdleDraw */
    SetAbsY(cpu, 0xd198, TASK_DRAW_PC, 0);
    for (;;) {
        /* Wait for an order. */
        LdaAbsY(cpu, 0xd19e, TASK_WORD_B);
        if (Bmi(cpu, 0xd1a1)) goto at_d1c9;
        if (Bne(cpu, 0xd1a3)) break;
    at_d1a5:
        SLEEP(0xd1a5, 0);
        Bra(cpu, 0xd1ac);
    }
    /* Show the face that was asked for, for 60 frames. */
    LdaWordTable(cpu, 0xd1ae, WHISPY_UPDATES);
    StaAbsY(cpu, 0xd1b4, TASK_CALLBACK_PC);
    SetAbsY(cpu, 0xd1b7, TASK_WORD_H, FACE_FRAMES);
    SetAbsY(cpu, 0xd1bd, TASK_WORD_B, 0);
    IncTask(cpu, 0xd1c3, TASK_WORD_D);
    Bra(cpu, 0xd1c7);
    goto at_d1a5;
at_d1c9:
    /* Destroyed: eleven pictures of a burst. */
    SetAbsY(cpu, 0xd1c9, TASK_CALLBACK_PC, 0);
    SetTaskDraw(cpu, 0xd1cf, 0x80e55a);   /* KdcHleSpriteDrawWorld */
    SetAbsY(cpu, 0xd1db, TASK_LAYOUTS, LAYOUTS_WHISPY_BURST);
    SetAbsY(cpu, 0xd1e1, TASK_ANIMATION, 0);
    SLEEP(0xd1e7, 3);
    SetAbsY(cpu, 0xd1ee, TASK_LOOPS, 0xa);
    for (;;) {
        IncTask(cpu, 0xd1f4, TASK_ANIMATION);
        SLEEP(0xd1f8, 3);
        DecTask(cpu, 0xd1ff, TASK_LOOPS);
        if (Beq(cpu, 0xd203)) break;
        JmpAbs(cpu, 0xd205);
    }
    LdyDp(cpu, 0xd208, DP_TASK);
    JmpLong(cpu, 0xd20a, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:D21C: Update of an idle tree: blink in a cycle of eight steps with their own times,
 * and draw the face and the part below it. */
static RecompReturn WhispyIdleDraw(CpuState *cpu) {
    /* Time for the next step of the blink. */
    DecTask(cpu, 0xd21c, TASK_WORD_C);
    if (!Bne(cpu, 0xd220)) {
        LdaAbsY(cpu, 0xd222, TASK_WORD_A);
        IncA(cpu, 0xd225);
        AndImm(cpu, 0xd226, 7);
        StaAbsY(cpu, 0xd229, TASK_WORD_A);
        LdaWordTable(cpu, 0xd22c, WHISPY_BLINK_TIMES);
        StaAbsY(cpu, 0xd232, TASK_WORD_C);
        LdaAbsY(cpu, 0xd235, TASK_WORD_A);
        AndImm(cpu, 0xd238, 3);
        LdaWordTable(cpu, 0xd23b, WHISPY_BLINK_LAYOUTS);
        StaAbsY(cpu, 0xd241, TASK_ANIMATION);
    }
    /* The face. */
    LdaAbsY(cpu, 0xd244, TASK_ANIMATION);
    StaDp(cpu, 0xd247, 0xc0);
    LdxAbsY(cpu, 0xd249, TASK_X);
    LdaAbsY(cpu, 0xd24c, TASK_Y);
    Tay(cpu, 0xd24f);
    LdaImm(cpu, 0xd250, 4);
    GUEST_CALL(JslGuest(cpu, 0xd253, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    LdyDp(cpu, 0xd257, DP_TASK);
    /* The part that never changes. */
    SetDp(cpu, 0xd259, 0xc0, LAYOUT_WHISPY_BASE);
    LdxAbsY(cpu, 0xd25e, TASK_X);
    LdaAbsY(cpu, 0xd261, TASK_Y);
    Tay(cpu, 0xd264);
    LdaImm(cpu, 0xd265, 4);
    JmpLong(cpu, 0xd268, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $84:D284: Draw the tree with the face of order 1. */
static RecompReturn WhispyFaceShown(CpuState *cpu) {
    LdaImm(cpu, 0xd284, LAYOUT_WHISPY_SHOWN);
    Bra(cpu, 0xd287);
    return WhispyFaceDraw(cpu);
}

/* $84:D289: Draw the tree with the face of order 2. */
static RecompReturn WhispyFaceStruck(CpuState *cpu) {
    LdaImm(cpu, 0xd289, LAYOUT_WHISPY_STRUCK);
    return WhispyFaceDraw(cpu);
}

/* $84:D28C: The rest of the two face updates. A = layout. Draw the tree; when TASK_WORD_H
 * has run out, go back to WhispyIdleDraw. */
static RecompReturn WhispyFaceDraw(CpuState *cpu) {
    /* The face. */
    StaDp(cpu, 0xd28c, 0xc0);
    LdxAbsY(cpu, 0xd28e, TASK_X);
    LdaAbsY(cpu, 0xd291, TASK_Y);
    Tay(cpu, 0xd294);
    LdaImm(cpu, 0xd295, 4);
    GUEST_CALL(JslGuest(cpu, 0xd298, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    /* The part that never changes. */
    SetDp(cpu, 0xd29c, 0xc0, LAYOUT_WHISPY_BASE);
    LdyDp(cpu, 0xd2a1, DP_TASK);
    LdxAbsY(cpu, 0xd2a3, TASK_X);
    LdaAbsY(cpu, 0xd2a6, TASK_Y);
    Tay(cpu, 0xd2a9);
    LdaImm(cpu, 0xd2aa, 4);
    GUEST_CALL(JslGuest(cpu, 0xd2ad, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    /* Back to the idle tree. */
    LdxDp(cpu, 0xd2b1, DP_TASK);
    DecAbsX(cpu, 0xd2b3, TASK_WORD_H);
    if (!Bne(cpu, 0xd2b6)) {
        LdaLong(cpu, 0xd2b8, WHISPY_UPDATES);
        StaAbsX(cpu, 0xd2bc, TASK_CALLBACK_PC);
        StzAbsX(cpu, 0xd2bf, TASK_WORD_D);
    }
    return Rtl(cpu, 0xd2c2);
}

/* $84:DB6A: Task $7F, one for each pair of spinner kinds on the course: animate the tiles of
 * the spinners. TASK_WORD_B = the pair's word offset, TASK_WORD_A = offset of its uploads.
 * The task itself sleeps; its update works. */
static RecompReturn SpinnerTask(CpuState *cpu) {
    SetTaskUpdate(cpu, 0xdb6a, 0x84db97);   /* SpinnerUpdate */
    SetAbsY(cpu, 0xdb76, TASK_WORD_C, 0xffff);
    SetAbsY(cpu, 0xdb7c, TASK_WORD_D, 1);
    LdyDp(cpu, 0xdb82, DP_TASK);
    SetAbsY(cpu, 0xdb84, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xdb8a, 0x84db82);
    return Rtl(cpu, 0xdb96);
}

/* $84:DB97: Jump to the update of the pair TASK_WORD_B. */
static RecompReturn SpinnerUpdate(CpuState *cpu) {
    LdaAbsY(cpu, 0xdb97, TASK_WORD_B);
    Tax(cpu, 0xdb9a);
    return JmpTableAway(cpu, 0xdb9b, 0xdb9e);
}

/* $84:DBAA: A slow spinner that turns only while SPINNERS_ON is set. */
static RecompReturn SpinnerSlowWhenOn(CpuState *cpu) {
    LdaAbs(cpu, 0xdbaa, SPINNERS_ON);
    if (Beq(cpu, 0xdbad)) return SpinnerSlowDone(cpu);
    Bra(cpu, 0xdbaf);
    return SpinnerSlow(cpu);
}

/* $84:DBB1: A slow spinner that turns only while SPINNERS_ON is clear. */
static RecompReturn SpinnerSlowWhenOff(CpuState *cpu) {
    LdaAbs(cpu, 0xdbb1, SPINNERS_ON);
    if (Bne(cpu, 0xdbb4)) return SpinnerSlowDone(cpu);
    return SpinnerSlow(cpu);
}

/* $84:DBB6: A slow spinner: when its time is over, upload the next of its pictures. The time
 * list ends with $FF. */
static RecompReturn SpinnerSlow(CpuState *cpu) {
    DecTask(cpu, 0xdbb6, TASK_WORD_D);
    if (Bne(cpu, 0xdbba)) return SpinnerSlowDone(cpu);
    /* The next step and its time. */
    LdaAbsY(cpu, 0xdbbc, TASK_WORD_C);
    IncA(cpu, 0xdbbf);
    StaAbsY(cpu, 0xdbc0, TASK_WORD_C);
    Tax(cpu, 0xdbc3);
    LdaLongX(cpu, 0xdbc4, SPINNER_SLOW_TIMES);
    AndImm(cpu, 0xdbc8, 0xff);
    StaAbsY(cpu, 0xdbcb, TASK_WORD_D);
    CmpImm(cpu, 0xdbce, TIMES_END);
    if (!Bne(cpu, 0xdbd1)) {
        /* The list starts again. */
        SetAbsY(cpu, 0xdbd3, TASK_WORD_C, 0);
        LdaLong(cpu, 0xdbd9, SPINNER_SLOW_TIMES);
        AndImm(cpu, 0xdbdd, 0xff);
        StaAbsY(cpu, 0xdbe0, TASK_WORD_D);
    }
    Tyx(cpu, 0xdbe3);
    /* Its picture. */
    LdaAbsX(cpu, 0xdbe4, TASK_WORD_C);
    AslA(cpu, 0xdbe7);
    AddAbsX(cpu, 0xdbe8, TASK_WORD_A);
    Tax(cpu, 0xdbec);
    LdaLongX(cpu, 0xdbed, SPINNER_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xdbf1, 0x808696));   /* KdcHleUploadListQueue */
    return SpinnerSlowDone(cpu);
}

/* $84:DBF5: End of the slow updates. */
static RecompReturn SpinnerSlowDone(CpuState *cpu) {
    return Rtl(cpu, 0xdbf5);
}

/* $84:DBF6: A quick spinner that turns only while SPINNERS_ON is set. */
static RecompReturn SpinnerFastWhenOn(CpuState *cpu) {
    LdaAbs(cpu, 0xdbf6, SPINNERS_ON);
    if (Beq(cpu, 0xdbf9)) return SpinnerFastDone(cpu);
    Bra(cpu, 0xdbfb);
    return SpinnerFast(cpu);
}

/* $84:DBFD: A quick spinner that turns only while SPINNERS_ON is clear. */
static RecompReturn SpinnerFastWhenOff(CpuState *cpu) {
    LdaAbs(cpu, 0xdbfd, SPINNERS_ON);
    if (Bne(cpu, 0xdc00)) return SpinnerFastDone(cpu);
    return SpinnerFast(cpu);
}

/* $84:DC02: A quick spinner: like SpinnerSlow, with a time list of its own. */
static RecompReturn SpinnerFast(CpuState *cpu) {
    DecTask(cpu, 0xdc02, TASK_WORD_D);
    if (Bne(cpu, 0xdc06)) return SpinnerFastDone(cpu);
    /* The next step and its time. */
    LdaAbsY(cpu, 0xdc08, TASK_WORD_C);
    IncA(cpu, 0xdc0b);
    StaAbsY(cpu, 0xdc0c, TASK_WORD_C);
    Tax(cpu, 0xdc0f);
    LdaLongX(cpu, 0xdc10, SPINNER_FAST_TIMES);
    AndImm(cpu, 0xdc14, 0xff);
    StaAbsY(cpu, 0xdc17, TASK_WORD_D);
    CmpImm(cpu, 0xdc1a, TIMES_END);
    if (!Bne(cpu, 0xdc1d)) {
        /* The list starts again. */
        SetAbsY(cpu, 0xdc1f, TASK_WORD_C, 0);
        LdaLong(cpu, 0xdc25, SPINNER_FAST_TIMES);
        AndImm(cpu, 0xdc29, 0xff);
        StaAbsY(cpu, 0xdc2c, TASK_WORD_D);
    }
    Tyx(cpu, 0xdc2f);
    /* Its picture. */
    LdaAbsX(cpu, 0xdc30, TASK_WORD_C);
    AslA(cpu, 0xdc33);
    AddAbsX(cpu, 0xdc34, TASK_WORD_A);
    Tax(cpu, 0xdc38);
    LdaLongX(cpu, 0xdc39, SPINNER_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xdc3d, 0x808696));   /* KdcHleUploadListQueue */
    return SpinnerFastDone(cpu);
}

/* $84:DC41: End of the quick updates. */
static RecompReturn SpinnerFastDone(CpuState *cpu) {
    return Rtl(cpu, 0xdc41);
}

/* $84:DD34: Y = the task of a Gordo, its kind in TASK_WORD_B. Set the kind's number from
 * $80, its layouts and its first direction. */
RecompReturn GordoSetup(CpuState *cpu) {
    LdaAbsY(cpu, 0xdd34, TASK_WORD_B);
    SubImm(cpu, 0xdd37, KIND_GORDO);
    StaAbsY(cpu, 0xdd3b, TASK_WORD_C);
    LdaWordTable(cpu, 0xdd3e, GORDO_LAYOUTS);
    StaAbsY(cpu, 0xdd44, TASK_LAYOUTS);
    LdxAbsY(cpu, 0xdd47, TASK_WORD_C);
    LdaLongX(cpu, 0xdd4a, GORDO_DIRECTIONS);
    AndImm(cpu, 0xdd4e, 0xff);
    StaAbsY(cpu, 0xdd51, TASK_WORD_D);
    return Rtl(cpu, 0xdd54);
}

/* $84:DD9D: Task $4D, a Gordo that moves up and down in its cell, kinds $90 to $97. The
 * pictures already contain the height. Kinds from $94 start half a cycle later. The step in
 * TASK_WORD_H is also what the ball test reads as the height. */
static RecompReturn GordoBobTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xdd9d, 0x84, GordoSetup));
    SetTaskDraw(cpu, 0xdda1, 0x84de68);   /* GordoDraw */
    SetAbsY(cpu, 0xddad, TASK_WORD_J, 0);
    /* The first step: 0, or 11 for the kinds that start later. */
    SetAbsY(cpu, 0xddb3, TASK_WORD_H, 0xa);
    LdaAbsY(cpu, 0xddb9, TASK_WORD_B);
    CmpImm(cpu, 0xddbc, KIND_GORDO_BOBS_LATE);
    if (!Bcs(cpu, 0xddbf)) SetAbsY(cpu, 0xddc1, TASK_WORD_H, 0xffff);
    do {
        /* The next step; a negative entry leads back to the first. */
        LdaAbsY(cpu, 0xddc7, TASK_WORD_H);
        IncA(cpu, 0xddca);
        for (;;) {
            StaAbsY(cpu, 0xddcb, TASK_WORD_H);
            AslA(cpu, 0xddce);
            LdaWordTable(cpu, 0xddcf, GORDO_BOB_STEPS);
            if (Bpl(cpu, 0xddd5)) break;
            LdaImm(cpu, 0xddd7, 0);
            Bra(cpu, 0xddda);
        }
        /* Of its four bytes: the picture, the shadow, the way it moves and the time. */
        AndImm(cpu, 0xdddc, 0xff);
        StaAbsY(cpu, 0xdddf, TASK_ANIMATION);
        LdaLongX(cpu, 0xdde2, GORDO_BOB_SHADOWS);
        AndImm(cpu, 0xdde6, 0xff);
        StaAbsY(cpu, 0xdde9, TASK_WORD_I);
        LdaLongX(cpu, 0xddec, GORDO_BOB_WAYS);
        AndImm(cpu, 0xddf0, 0xff);
        StaAbsY(cpu, 0xddf3, TASK_WORD_D);
        LdaLongX(cpu, 0xddf6, GORDO_BOB_TIMES);
        AndImm(cpu, 0xddfa, 0xff);
        JSL_AWAY(0xddfd, 0x80e445);   /* TaskSleep */
    at_de01:
        /* Something else holds the Gordos. */
        LdaAbs(cpu, 0xde01, GORDOS_STOPPED);
    } while (Beq(cpu, 0xde04));
    SLEEP(0xde06, 1);
    Bra(cpu, 0xde0d);
    goto at_de01;
    }
}

/* $84:DE68: Draw callback of a Gordo: the body, and the shadow at TASK_WORD_E, TASK_WORD_F.
 * While SCENE_HOLD_A is set, the animation stands: its delay is kept in TASK_WORD_G. */
static RecompReturn GordoDraw(CpuState *cpu) {
    Tyx(cpu, 0xde68);
    /* Hold the animation, once. */
    LdaAbs(cpu, 0xde69, SCENE_HOLD_A);
    if (!Beq(cpu, 0xde6c)) {
        LdaAbsX(cpu, 0xde6e, TASK_WORD_J);
        if (!Bne(cpu, 0xde71)) {
            LdaAbsX(cpu, 0xde73, TASK_DELAY);
            StaAbsX(cpu, 0xde76, TASK_WORD_G);
            SetAbsX(cpu, 0xde79, TASK_DELAY, SLEEP_LONG);
            IncAbsX(cpu, 0xde7f, TASK_WORD_J);
            Bra(cpu, 0xde82);
        }
    } else {
        /* Let it go on. */
        LdaAbsY(cpu, 0xde84, TASK_WORD_J);
        if (!Beq(cpu, 0xde87)) {
            LdaAbsX(cpu, 0xde89, TASK_WORD_G);
            StaAbsX(cpu, 0xde8c, TASK_DELAY);
            StzAbsX(cpu, 0xde8f, TASK_WORD_J);
        }
    }
    /* The body. */
    LdaAbsY(cpu, 0xde92, TASK_ANIMATION);
    AslA(cpu, 0xde95);
    AddAbsY(cpu, 0xde96, TASK_LAYOUTS);
    StaDp(cpu, 0xde9a, 0xde);
    LdaAbs(cpu, 0xde9c, LAYOUT_BANK);
    StaDp(cpu, 0xde9f, 0xe0);
    LdaDpLong(cpu, 0xdea1, 0xde);
    StaDp(cpu, 0xdea3, 0xc0);
    LdxAbsY(cpu, 0xdea5, TASK_X);
    LdaAbsY(cpu, 0xdea8, TASK_Y);
    Tay(cpu, 0xdeab);
    LdaImm(cpu, 0xdeac, 4);
    GUEST_CALL(JslGuest(cpu, 0xdeaf, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    LdyDp(cpu, 0xdeb3, DP_TASK);
    /* The shadow, below other sprites. */
    LdaAbsY(cpu, 0xdeb5, TASK_WORD_I);
    AslA(cpu, 0xdeb8);
    AddImm(cpu, 0xdeb9, LAYOUTS_GORDO_SHADOW);
    StaDp(cpu, 0xdebd, 0xde);
    LdaAbs(cpu, 0xdebf, LAYOUT_BANK);
    StaDp(cpu, 0xdec2, 0xe0);
    LdaDpLong(cpu, 0xdec4, 0xde);
    StaDp(cpu, 0xdec6, 0xc0);
    LdxAbsY(cpu, 0xdec8, TASK_WORD_E);
    LdaAbsY(cpu, 0xdecb, TASK_WORD_F);
    Tay(cpu, 0xdece);
    LdaImm(cpu, 0xdecf, 8);
    JmpLong(cpu, 0xded2, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $84:DED6: Task $4C, a Gordo that flies along a path of course cells, kinds $80 to $8F. On
 * a cell of kind $A2 it stays where it is. Two pictures, 9 frames each. */
static RecompReturn GordoPathTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The kind of the floor cell it starts on. */
    LdaAbsY(cpu, 0xded6, GORDO_Y_CELL);
    Xba(cpu, 0xded9);
    OraAbs(cpu, 0xdeda, COURSE_WIDTH);
    StaLong(cpu, 0xdedd, WRMPYA);
    LdaAbsY(cpu, 0xdee1, TASK_CLONE_NUMBER);
    AddLong(cpu, 0xdee4, RDMPYL);
    Tax(cpu, 0xdee9);
    LdaAbsX(cpu, 0xdeea, CELL_FLOOR_KINDS);
    AndImm(cpu, 0xdeed, 0xff);
    CmpImm(cpu, 0xdef0, KIND_GORDO_STAYS);
    if (!Beq(cpu, 0xdef3)) {
        SetTaskUpdate(cpu, 0xdef5, 0x84df75);   /* GordoPathStep */
    }
    SetTaskDraw(cpu, 0xdf01, 0x84df2f);   /* DrawGordo */
    SetAbsY(cpu, 0xdf0d, TASK_WORD_I, GORDO_SHADOW_PATH);
    for (;;) {
        SetAbsY(cpu, 0xdf13, TASK_ANIMATION, 0);
        SLEEP(0xdf19, 8);
        SetAbsY(cpu, 0xdf20, TASK_ANIMATION, 1);
        SLEEP(0xdf26, 8);
        Bra(cpu, 0xdf2d);
    }
    }
}

/* $84:DF2F: Draw callback of a Gordo on a path: project its place on the course to the
 * screen, store it in the task and in the object table, and draw it. */
static RecompReturn DrawGordo(CpuState *cpu) {
    /* X, Y and height, each with its fraction. */
    for (unsigned i = 0; i < 6; ++i) {
        LdaAbsY(cpu, (uint16_t)(0xdf2f + 5 * i), (uint16_t)(TASK_CLONE_PARENT + 128 * i));
        StaDp(cpu, (uint16_t)(0xdf32 + 5 * i), (uint16_t)(0x40 + 2 * i));
    }
    GUEST_CALL(JslGuest(cpu, 0xdf4d, 0x81a4c6));   /* KdcHleProjectPosition */
    LdyDp(cpu, 0xdf51, DP_TASK);
    /* The ball test and the camera read the place from the object table. */
    LdxAbsY(cpu, 0xdf53, TASK_WORD_A);
    LdaAbs(cpu, 0xdf56, WORLD_X);
    StaAbsY(cpu, 0xdf59, TASK_X);
    StaAbsY(cpu, 0xdf5c, TASK_WORD_E);
    StaAbsX(cpu, 0xdf5f, OBJECT_SCREEN_X);
    LdaAbs(cpu, 0xdf62, SCREEN_FLIP_HEIGHT);
    SubAbs(cpu, 0xdf65, WORLD_Y);
    StaAbsY(cpu, 0xdf69, TASK_Y);
    StaAbsY(cpu, 0xdf6c, TASK_WORD_F);
    StaAbsX(cpu, 0xdf6f, OBJECT_SCREEN_Y);
    JmpAbs(cpu, 0xdf72);
    return GordoDraw(cpu);
}

/* $84:DF75: Update of a Gordo on a path: a step in its direction. In the middle of a cell it
 * takes the next direction from GORDO_TURNS, by the kind of the cell and the direction it
 * came with. It stands while SCENE_HOLD_A is set. */
static RecompReturn GordoPathStep(CpuState *cpu) {
    LdaAbs(cpu, 0xdf75, SCENE_HOLD_A);
    if (!Beq(cpu, 0xdf78)) return Rtl(cpu, 0xdf7a);
    /* In the middle of a cell in both directions? */
    LdaAbsY(cpu, 0xdf7b, TASK_CLONE_PARENT);
    CmpImm(cpu, 0xdf7e, CELL_MIDDLE);
    if (!Bne(cpu, 0xdf81)) {
        LdaAbsY(cpu, 0xdf83, GORDO_Y_FRACTION);
        CmpImm(cpu, 0xdf86, CELL_MIDDLE);
        if (!Bne(cpu, 0xdf89)) {
            JmpAbs(cpu, 0xdf8b);
            goto at_e019;
        }
    }
    for (;;) {
        /* A step in the direction. */
        LdaAbsY(cpu, 0xdf8e, TASK_WORD_D);
        AslA(cpu, 0xdf91);
        Tax(cpu, 0xdf92);
        return JmpTableAway(cpu, 0xdf93, 0xdf96);
    at_e019:
        /* The kind of this cell and the direction give the next direction. */
        LdaAbsY(cpu, 0xe019, GORDO_Y_CELL);
        Xba(cpu, 0xe01c);
        OraAbs(cpu, 0xe01d, COURSE_WIDTH);
        StaLong(cpu, 0xe020, WRMPYA);
        LdaAbsY(cpu, 0xe024, TASK_CLONE_NUMBER);
        AddLong(cpu, 0xe027, RDMPYL);
        StaDp(cpu, 0xe02c, 0x00);
        Tax(cpu, 0xe02e);
        LdaAbsX(cpu, 0xe02f, CELL_FLOOR_KINDS);
        AndImm(cpu, 0xe032, 0xff);
        SubImm(cpu, 0xe035, KIND_GORDO);
        AslA(cpu, 0xe039);
        AslA(cpu, 0xe03a);
        StaDp(cpu, 0xe03b, 0xba);
        AddAbsY(cpu, 0xe03d, TASK_WORD_D);
        Tax(cpu, 0xe041);
        LdaLongX(cpu, 0xe042, GORDO_TURNS);
        AndImm(cpu, 0xe046, 0xff);
        StaAbsY(cpu, 0xe049, TASK_WORD_D);
        JmpAbs(cpu, 0xe04c);
    }
}

/* $84:DF9E: Direction 0: 1/64 cell towards smaller Y. */
static RecompReturn GordoPathUp(CpuState *cpu) {
    LdaAbsY(cpu, 0xdf9e, GORDO_Y_FRACTION);
    SubLong(cpu, 0xdfa1, GORDO_SPEED);
    StaAbsY(cpu, 0xdfa6, GORDO_Y_FRACTION);
    LdaAbsY(cpu, 0xdfa9, GORDO_Y_CELL);
    SbcImm(cpu, 0xdfac, 0);
    StaAbsY(cpu, 0xdfaf, GORDO_Y_CELL);
    Bra(cpu, 0xdfb2);
    return GordoPathHeight(cpu);
}

/* $84:DFB4: Direction 1: 1/64 cell towards larger X. */
static RecompReturn GordoPathRight(CpuState *cpu) {
    LdaAbsY(cpu, 0xdfb4, TASK_CLONE_PARENT);
    AddLong(cpu, 0xdfb7, GORDO_SPEED);
    StaAbsY(cpu, 0xdfbc, TASK_CLONE_PARENT);
    LdaAbsY(cpu, 0xdfbf, TASK_CLONE_NUMBER);
    AdcImm(cpu, 0xdfc2, 0);
    StaAbsY(cpu, 0xdfc5, TASK_CLONE_NUMBER);
    Bra(cpu, 0xdfc8);
    return GordoPathHeight(cpu);
}

/* $84:DFCA: Direction 2: 1/64 cell towards larger Y. */
static RecompReturn GordoPathDown(CpuState *cpu) {
    LdaAbsY(cpu, 0xdfca, GORDO_Y_FRACTION);
    AddLong(cpu, 0xdfcd, GORDO_SPEED);
    StaAbsY(cpu, 0xdfd2, GORDO_Y_FRACTION);
    LdaAbsY(cpu, 0xdfd5, GORDO_Y_CELL);
    AdcImm(cpu, 0xdfd8, 0);
    StaAbsY(cpu, 0xdfdb, GORDO_Y_CELL);
    Bra(cpu, 0xdfde);
    return GordoPathHeight(cpu);
}

/* $84:DFE0: Direction 3: 1/64 cell towards smaller X. */
static RecompReturn GordoPathLeft(CpuState *cpu) {
    LdaAbsY(cpu, 0xdfe0, TASK_CLONE_PARENT);
    SubLong(cpu, 0xdfe3, GORDO_SPEED);
    StaAbsY(cpu, 0xdfe8, TASK_CLONE_PARENT);
    LdaAbsY(cpu, 0xdfeb, TASK_CLONE_NUMBER);
    SbcImm(cpu, 0xdfee, 0);
    StaAbsY(cpu, 0xdff1, TASK_CLONE_NUMBER);
    return GordoPathHeight(cpu);
}

/* $84:DFF4: The end of a step: set the height to that of the floor below. */
static RecompReturn GordoPathHeight(CpuState *cpu) {
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsY(cpu, (uint16_t)(0xdff4 + 5 * i), (uint16_t)(TASK_CLONE_PARENT + 128 * i));
        StaDp(cpu, (uint16_t)(0xdff7 + 5 * i), (uint16_t)(0x00 + 2 * i));
    }
    GUEST_CALL(JslGuest(cpu, 0xe008, 0x819661));   /* KdcHleCourseSurfaceSampler */
    LdyDp(cpu, 0xe00c, DP_TASK);
    LdaDp(cpu, 0xe00e, 0x08);
    StaAbsY(cpu, 0xe010, GORDO_Z_FRACTION);
    LdaDp(cpu, 0xe013, 0x0a);
    StaAbsY(cpu, 0xe015, GORDO_Z_LEVEL);
    return Rtl(cpu, 0xe018);
}

/* $84:E0D9: Task $3B: the burst of a destroyed Gordo. Eleven pictures, then end. */
static RecompReturn GordoBurstTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xe0d9, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xe0df, TASK_LAYOUTS, LAYOUTS_GORDO_BURST);
    SetAbsY(cpu, 0xe0e5, TASK_ANIMATION, 0);
    SLEEP(0xe0eb, 1);
    IncTask(cpu, 0xe0f2, TASK_ANIMATION);
    SLEEP(0xe0f6, 1);
    IncTask(cpu, 0xe0fd, TASK_ANIMATION);
    SLEEP(0xe101, 1);
    IncTask(cpu, 0xe108, TASK_ANIMATION);
    SLEEP(0xe10c, 1);
    IncTask(cpu, 0xe113, TASK_ANIMATION);
    SLEEP(0xe117, 3);
    IncTask(cpu, 0xe11e, TASK_ANIMATION);
    SLEEP(0xe122, 3);
    IncTask(cpu, 0xe129, TASK_ANIMATION);
    SLEEP(0xe12d, 3);
    IncTask(cpu, 0xe134, TASK_ANIMATION);
    SLEEP(0xe138, 3);
    IncTask(cpu, 0xe13f, TASK_ANIMATION);
    SLEEP(0xe143, 3);
    IncTask(cpu, 0xe14a, TASK_ANIMATION);
    SLEEP(0xe14e, 3);
    IncTask(cpu, 0xe155, TASK_ANIMATION);
    SLEEP(0xe159, 3);
    LdyDp(cpu, 0xe160, DP_TASK);
    JmpLong(cpu, 0xe162, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

const KdcRoutine kdc_gordos_routines[] = {
    { 0x84d161, 3, 0, WhispyTask, RESUMES(0xd1ac, 0xd1ee, 0xd1ff) },
    { 0x84d21c, 3, 0, WhispyIdleDraw, NULL },
    { 0x84d284, 3, 0, WhispyFaceShown, NULL },
    { 0x84d289, 3, 0, WhispyFaceStruck, NULL },
    { 0x84d28c, 3, 0, WhispyFaceDraw, NULL },
    { 0x84db6a, 3, 0, SpinnerTask, NULL },
    { 0x84db97, 0, 0, SpinnerUpdate, NULL },
    { 0x84dbaa, 3, 0, SpinnerSlowWhenOn, NULL },
    { 0x84dbb1, 3, 0, SpinnerSlowWhenOff, NULL },
    { 0x84dbb6, 3, 0, SpinnerSlow, NULL },
    { 0x84dbf5, 3, 0, SpinnerSlowDone, NULL },
    { 0x84dbf6, 3, 0, SpinnerFastWhenOn, NULL },
    { 0x84dbfd, 3, 0, SpinnerFastWhenOff, NULL },
    { 0x84dc02, 3, 0, SpinnerFast, NULL },
    { 0x84dc41, 3, 0, SpinnerFastDone, NULL },
    { 0x84dd34, 3, 0, GordoSetup, NULL },
    { 0x84dd9d, 0, 0, GordoBobTask, RESUMES(0xde01, 0xde0d) },
    { 0x84de68, 3, 0, GordoDraw, NULL },
    { 0x84ded6, 0, 0, GordoPathTask, RESUMES(0xdf20, 0xdf2d) },
    { 0x84df2f, 3, 0, DrawGordo, NULL },
    { 0x84df75, 3, 0, GordoPathStep, NULL },
    { 0x84df9e, 3, 0, GordoPathUp, NULL },
    { 0x84dfb4, 3, 0, GordoPathRight, NULL },
    { 0x84dfca, 3, 0, GordoPathDown, NULL },
    { 0x84dfe0, 3, 0, GordoPathLeft, NULL },
    { 0x84dff4, 3, 0, GordoPathHeight, NULL },
    { 0x84e0d9, 3, 0, GordoBurstTask, RESUMES(0xe0f2, 0xe0fd, 0xe108, 0xe113, 0xe11e, 0xe129,
        0xe134, 0xe13f, 0xe14a, 0xe155, 0xe160) },
};
const unsigned kdc_gordos_routine_count =
    sizeof(kdc_gordos_routines) / sizeof(kdc_gordos_routines[0]);
