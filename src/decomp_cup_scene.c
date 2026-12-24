/* The cup appears where the last enemy was, the star over it, and small effects of enemies,
 * $84:D2C3-$84:DB69 and $84:EF28-$84:F0B8.
 *
 * $82:8B5C creates these tasks when only one enemy is left, at that enemy's place. They wait
 * for each other through four counters: CUP_SCENE_C lets the figure start, CUP_SCENE_B opens
 * the cup, CUP_SCENE_D says that the figure is gone, CUP_SCENE_A tells the course that the
 * scene is over.
 *
 * docs/course-actors.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c,
    TASK_WORD_H = 0x551c, TASK_WORD_I = 0x559c, TASK_WORD_E = 0x561c, TASK_LAYOUTS = 0x5e1c,
    TASK_LOOPS = 0x631c, TASK_LOOPS_A = 0x639c, TASK_RETURN_PC = 0x641c,
    TASK_RETURN_BANK = 0x649c, RESULT_CARDS = 0x6974, LAST_FOE_TASK = 0x69fe, CUP_OPEN = 0x6a02,
    GOAL_STARS = 0x6a14, OTHER_GOAL_STARS = 0x6a16, CUP_SHAPE = 0x6b86, CUP_SCENE_A = 0x6b88,
    CUP_SCENE_B = 0x6b8a, CUP_SCENE_C = 0x6b8c, CUP_SCENE_D = 0x6b8e, PLAYER_STOPPED = 0xd842,
    PLAYER_2_STOPPED = 0xd844, PLAYER_VELOCITY_X = 0xd87a, PLAYER_VELOCITY_Y = 0xd87e,
    PLAYER_SINKING = 0xd956, OTHER_PLAYER_SINKING = 0xd958, CUP_RIM_LAYOUTS = 0x84d38d,
    CUP_RIM_UPLOADS = 0x84d393, CUP_PART_LAYOUTS = 0x84d45a, CUP_MAKER_OFFSET_X = 0x84d676,
    CUP_MAKER_OFFSET_Y = 0x84d67c, GOAL_STAR_OFFSET_Y = 0x84d90f, GOAL_STAR_LAYOUTS = 0x84d915,
    GOAL_STAR_OWNER_LAYOUTS = 0x84dadf, GOAL_STAR_TWIN_LAYOUTS = 0x84db64,
    STAR_LEVEL_TIMES = 0x859931, STAR_PICTURE_TIMES = 0x85993f,

    /* Values. */
    STAR_WORTH = 2, BOTH_SINK = 2, OWNER_NONE = 4, SLOWEST_LEVEL = 6, SOUND_STAR_TURNS = 0x28,
    TASK_CUP_SWIRL = 0x50, TASK_GOAL_STAR_TWIN = 0x62, COLOR_CUP = 0xf1, SLEEP_LONG = 0x7fff,
    LAYOUT_REWARD_MARK = 0xbea2, LAYOUTS_GOAL_STAR = 0xc885, LAYOUTS_CUP_MAKER = 0xcbf5,
    LAYOUTS_CUP_SWIRL = 0xcc05, LAYOUTS_CUP_COVER = 0xcc17, LAYOUTS_ENEMY_PUFF = 0xcc3d,
    COLORS_CUP = 0xcd76, PICTURE_NONE = 0xffff,
};

static RecompReturn GoalStarTwinCreate(CpuState *cpu);
static RecompReturn GoalStarLeapOut(CpuState *cpu);
static RecompReturn GoalStarLeapAway(CpuState *cpu);

/* $84:D2C3: Task $4A, part of the cup that takes the last enemy's place. Hidden until
 * CUP_SCENE_B, then the cup opens in four steps of tile uploads. It stays until the scene
 * ends. CUP_SHAPE picks layouts and uploads. */
static RecompReturn CupRimTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xd2c3, CUP_SHAPE);
    LdaWordTable(cpu, 0xd2c6, CUP_RIM_LAYOUTS);
    StaAbsY(cpu, 0xd2cc, TASK_LAYOUTS);
    /* Colors of the cup. */
    GUEST_CALL(CopyPalette(cpu, 0xd2cf, 0x1e, COLORS_CUP, COLOR_CUP));
    LdyDp(cpu, 0xd2dc, DP_TASK);
    SetAbsY(cpu, 0xd2de, TASK_SPRITE_BUCKET, 7);
    SetAbsY(cpu, 0xd2e4, TASK_ANIMATION, PICTURE_NONE);
    do {
        /* Hidden until the figure has made the cup. */
        SLEEP(0xd2ea, 0);
        LdaAbs(cpu, 0xd2f1, CUP_SCENE_B);
    } while (Beq(cpu, 0xd2f4));
    SetAbsY(cpu, 0xd2f6, TASK_ANIMATION, 1);
    /* The cup opens in four steps. Shape 0 has its own uploads, the others share theirs. */
    LdaAbs(cpu, 0xd2fc, CUP_SHAPE);
    if (!Beq(cpu, 0xd2ff)) LdaImm(cpu, 0xd301, 1);
    AslA(cpu, 0xd304);
    AddImm(cpu, 0xd305, 0);
    Tax(cpu, 0xd309);
    LdaLongX(cpu, 0xd30a, CUP_RIM_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xd30e, 0x808696));   /* KdcHleUploadListQueue */
    LdyDp(cpu, 0xd312, DP_TASK);
    SLEEP(0xd314, 7);
    /* Second step. */
    LdaAbs(cpu, 0xd31b, CUP_SHAPE);
    if (!Beq(cpu, 0xd31e)) LdaImm(cpu, 0xd320, 1);
    AslA(cpu, 0xd323);
    AddImm(cpu, 0xd324, 4);
    Tax(cpu, 0xd328);
    LdaLongX(cpu, 0xd329, CUP_RIM_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xd32d, 0x808696));   /* KdcHleUploadListQueue */
    LdyDp(cpu, 0xd331, DP_TASK);
    SLEEP(0xd333, 7);
    /* Third step. */
    LdaAbs(cpu, 0xd33a, CUP_SHAPE);
    if (!Beq(cpu, 0xd33d)) LdaImm(cpu, 0xd33f, 1);
    AslA(cpu, 0xd342);
    AddImm(cpu, 0xd343, 8);
    Tax(cpu, 0xd347);
    LdaLongX(cpu, 0xd348, CUP_RIM_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xd34c, 0x808696));   /* KdcHleUploadListQueue */
    LdyDp(cpu, 0xd350, DP_TASK);
    SLEEP(0xd352, 7);
    /* Fourth step. */
    LdaAbs(cpu, 0xd359, CUP_SHAPE);
    if (!Beq(cpu, 0xd35c)) LdaImm(cpu, 0xd35e, 1);
    AslA(cpu, 0xd361);
    AddImm(cpu, 0xd362, 0xc);
    Tax(cpu, 0xd366);
    LdaLongX(cpu, 0xd367, CUP_RIM_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xd36b, 0x808696));   /* KdcHleUploadListQueue */
    LdyDp(cpu, 0xd36f, DP_TASK);
    SLEEP(0xd371, 6);
    /* Nothing more to do. */
    LdyDp(cpu, 0xd378, DP_TASK);
    SetAbsY(cpu, 0xd37a, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xd380, 0x84d378);
    return Rtl(cpu, 0xd38c);
    }
}

/* $84:D42B: Task $4B, another part of the cup, by CUP_SHAPE. It goes when RESULT_CARDS is
 * neither 0 nor 2. */
static RecompReturn CupPartTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xd42b, CUP_SHAPE);
    LdaWordTable(cpu, 0xd42e, CUP_PART_LAYOUTS);
    StaAbsY(cpu, 0xd434, TASK_LAYOUTS);
    SetAbsY(cpu, 0xd437, TASK_SPRITE_BUCKET, 7);
    SetAbsY(cpu, 0xd43d, TASK_ANIMATION, 0);
    for (;;) {
        SLEEP(0xd443, 0);
        /* Stay while it is 0 or 2. */
        LdaAbs(cpu, 0xd44a, RESULT_CARDS);
        if (!Beq(cpu, 0xd44d)) {
            CmpImm(cpu, 0xd44f, 2);
            if (!Beq(cpu, 0xd452)) break;
        }
    }
    LdyDp(cpu, 0xd454, DP_TASK);
    JmpLong(cpu, 0xd456, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:D460: Task $4E, the figure that makes the cup at the last enemy's place. It flickers
 * until CUP_SCENE_C, plays its pictures, counts CUP_SCENE_B up so that the cup opens, and
 * sinks into it together with task $50. */
static RecompReturn CupMakerTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The place in the cell depends on the shape. */
    LdaAbs(cpu, 0xd460, CUP_SHAPE);
    AslA(cpu, 0xd463);
    Tax(cpu, 0xd464);
    LdaAbsY(cpu, 0xd465, TASK_X);
    AddLongX(cpu, 0xd468, CUP_MAKER_OFFSET_X);
    StaAbsY(cpu, 0xd46d, TASK_X);
    LdaAbsY(cpu, 0xd470, TASK_Y);
    AddLongX(cpu, 0xd473, CUP_MAKER_OFFSET_Y);
    StaAbsY(cpu, 0xd478, TASK_Y);
    SetAbsY(cpu, 0xd47b, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xd481, TASK_LAYOUTS, LAYOUTS_CUP_MAKER);
    do {
        /* Flicker between two pictures until the camera is here. */
        SetAbsY(cpu, 0xd487, TASK_ANIMATION, 0);
        SLEEP(0xd48d, 1);
        IncTask(cpu, 0xd494, TASK_ANIMATION);
        SLEEP(0xd498, 1);
        LdaAbs(cpu, 0xd49f, CUP_SCENE_C);
    } while (Beq(cpu, 0xd4a2));
    /* The dance, picture by picture. */
    SetAbsY(cpu, 0xd4a4, TASK_ANIMATION, 0);
    SLEEP(0xd4aa, 1);
    IncTask(cpu, 0xd4b1, TASK_ANIMATION);
    SLEEP(0xd4b5, 3);
    DecTask(cpu, 0xd4bc, TASK_ANIMATION);
    SLEEP(0xd4c0, 1);
    LdaAbsY(cpu, 0xd4c7, TASK_ANIMATION);
    AddImm(cpu, 0xd4ca, 2);
    StaAbsY(cpu, 0xd4ce, TASK_ANIMATION);
    SLEEP(0xd4d1, 1);
    IncTask(cpu, 0xd4d8, TASK_ANIMATION);
    SLEEP(0xd4dc, 0);
    IncTask(cpu, 0xd4e3, TASK_ANIMATION);
    SLEEP(0xd4e7, 0);
    SetAbsY(cpu, 0xd4ee, TASK_ANIMATION, 1);
    SLEEP(0xd4f4, 1);
    LdaAbsY(cpu, 0xd4fb, TASK_ANIMATION);
    AddImm(cpu, 0xd4fe, 2);
    StaAbsY(cpu, 0xd502, TASK_ANIMATION);
    SLEEP(0xd505, 0);
    IncTask(cpu, 0xd50c, TASK_ANIMATION);
    SLEEP(0xd510, 0);
    /* Its second half. */
    SetAbsY(cpu, 0xd517, TASK_ANIMATION, 2);
    SLEEP(0xd51d, 1);
    LdaAbsY(cpu, 0xd524, TASK_ANIMATION);
    AddImm(cpu, 0xd527, 3);
    StaAbsY(cpu, 0xd52b, TASK_ANIMATION);
    SLEEP(0xd52e, 0);
    IncTask(cpu, 0xd535, TASK_ANIMATION);
    SLEEP(0xd539, 0);
    IncTask(cpu, 0xd540, TASK_ANIMATION);
    SLEEP(0xd544, 1);
    SetAbsY(cpu, 0xd54b, TASK_ANIMATION, 5);
    SLEEP(0xd551, 0);
    IncTask(cpu, 0xd558, TASK_ANIMATION);
    SLEEP(0xd55c, 0);
    SetAbsY(cpu, 0xd563, TASK_ANIMATION, 2);
    SLEEP(0xd569, 1);
    /* And its last part. */
    SetAbsY(cpu, 0xd570, TASK_ANIMATION, 2);
    SLEEP(0xd576, 1);
    LdaAbsY(cpu, 0xd57d, TASK_ANIMATION);
    AddImm(cpu, 0xd580, 3);
    StaAbsY(cpu, 0xd584, TASK_ANIMATION);
    SLEEP(0xd587, 0);
    IncTask(cpu, 0xd58e, TASK_ANIMATION);
    SLEEP(0xd592, 0);
    IncTask(cpu, 0xd599, TASK_ANIMATION);
    SLEEP(0xd59d, 1);
    /* The cup opens. */
    IncAbs(cpu, 0xd5a4, CUP_SCENE_B);
    SetAbsY(cpu, 0xd5a7, TASK_ANIMATION, 5);
    SLEEP(0xd5ad, 0);
    IncTask(cpu, 0xd5b4, TASK_ANIMATION);
    SLEEP(0xd5b8, 0);
    SetAbsY(cpu, 0xd5bf, TASK_ANIMATION, 2);
    SLEEP(0xd5c5, 1);
    /* Sink, a pixel in each frame. */
    SetAbsY(cpu, 0xd5cc, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xd5d2, TASK_VELOCITY_Y, 1);
    SetAbsY(cpu, 0xd5d8, TASK_WORD_B, 0x14);
    SetTaskUpdate(cpu, 0xd5de, 0x84d682);   /* CupMakerSink */
    /* The swirl belongs to it. */
    Tya(cpu, 0xd5ea);
    Pha(cpu, 0xd5eb);
    LdxAbsY(cpu, 0xd5ec, TASK_X);
    LdaAbsY(cpu, 0xd5ef, TASK_Y);
    Tay(cpu, 0xd5f2);
    LdaImm(cpu, 0xd5f3, TASK_CUP_SWIRL);
    GUEST_CALL(JslGuest(cpu, 0xd5f6, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    Pla(cpu, 0xd5fa);
    StaAbsY(cpu, 0xd5fb, TASK_WORD_B);
    Tay(cpu, 0xd5fe);
    for (;;) {
        /* Turn until the update ends the task. */
        SetAbsY(cpu, 0xd5ff, TASK_ANIMATION, 3);
        SLEEP(0xd605, 0);
        IncTask(cpu, 0xd60c, TASK_ANIMATION);
        SLEEP(0xd610, 0);
        SetAbsY(cpu, 0xd617, TASK_ANIMATION, 0);
        SLEEP(0xd61d, 1);
        SetAbsY(cpu, 0xd624, TASK_SPRITE_BUCKET, 7);
        SetAbsY(cpu, 0xd62a, TASK_ANIMATION, 3);
        SLEEP(0xd630, 0);
        IncTask(cpu, 0xd637, TASK_ANIMATION);
        SLEEP(0xd63b, 0);
        SetAbsY(cpu, 0xd642, TASK_ANIMATION, 0);
        SLEEP(0xd648, 1);
        SetAbsY(cpu, 0xd64f, TASK_ANIMATION, 3);
        SLEEP(0xd655, 0);
        IncTask(cpu, 0xd65c, TASK_ANIMATION);
        SLEEP(0xd660, 0);
        SetAbsY(cpu, 0xd667, TASK_ANIMATION, 2);
        SLEEP(0xd66d, 1);
        Bra(cpu, 0xd674);
    }
    }
}

/* $84:D682: Update of the figure while it sinks: after 21 frames count CUP_SCENE_D up and
 * end. */
static RecompReturn CupMakerSink(CpuState *cpu) {
    LdaAbsY(cpu, 0xd682, TASK_WORD_B);
    DecA(cpu, 0xd685);
    StaAbsY(cpu, 0xd686, TASK_WORD_B);
    if (!Bmi(cpu, 0xd689)) return Rtl(cpu, 0xd68b);
    IncAbs(cpu, 0xd68c, CUP_SCENE_D);
    LdyDp(cpu, 0xd68f, DP_TASK);
    JmpLong(cpu, 0xd691, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $84:D695: Task $4F, one picture by CUP_SHAPE at the cup until the figure is gone
 * (CUP_SCENE_D). */
static RecompReturn CupCoverTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd695, TASK_SPRITE_BUCKET, 7);
    SetAbsY(cpu, 0xd69b, TASK_LAYOUTS, LAYOUTS_CUP_COVER);
    SetAbsY(cpu, 0xd6a1, TASK_ANIMATION, 0);
    /* One picture for each shape. */
    LdaAbsY(cpu, 0xd6a7, TASK_ANIMATION);
    AddAbs(cpu, 0xd6aa, CUP_SHAPE);
    StaAbsY(cpu, 0xd6ae, TASK_ANIMATION);
    do {
        SLEEP(0xd6b1, 0);
        LdaAbs(cpu, 0xd6b8, CUP_SCENE_D);
    } while (Beq(cpu, 0xd6bb));
    LdyDp(cpu, 0xd6bd, DP_TASK);
    JmpLong(cpu, 0xd6bf, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:D6C3: Task $50, created with the sinking figure: a loop of nine pictures that ends
 * with CUP_SCENE_D. */
static RecompReturn CupSwirlTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd6c3, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xd6c9, TASK_LAYOUTS, LAYOUTS_CUP_SWIRL);
    SetTaskUpdate(cpu, 0xd6cf, 0x84d70b);   /* CupSwirlCheck */
    for (;;) {
        SetAbsY(cpu, 0xd6db, TASK_ANIMATION, 0);
        SLEEP(0xd6e1, 1);
        SetAbsY(cpu, 0xd6e8, TASK_LOOPS, 8);
        for (;;) {
            IncTask(cpu, 0xd6ee, TASK_ANIMATION);
            SLEEP(0xd6f2, 1);
            SLEEP(0xd6f9, 1);
            DecTask(cpu, 0xd700, TASK_LOOPS);
            if (Beq(cpu, 0xd704)) break;
            JmpAbs(cpu, 0xd706);
        }
        Bra(cpu, 0xd709);
    }
    }
}

/* $84:D70B: Update of CupSwirlTask: end when the figure is gone. */
static RecompReturn CupSwirlCheck(CpuState *cpu) {
    LdaAbs(cpu, 0xd70b, CUP_SCENE_D);
    if (!Beq(cpu, 0xd70e)) {
        LdyDp(cpu, 0xd710, DP_TASK);
        JmpLong(cpu, 0xd712, 0x80);
        return KdcHleTaskFree(cpu);
    }
    return Rtl(cpu, 0xd716);
}

/* $84:D717: Task $61. Alone: wait 90 frames and count CUP_SCENE_A up. With two players it is
 * the star over the cup, worth two stars to its owner: it leaps out of the cup, turns there,
 * takes the side of a ball that touches it, and at the end of the hole leaps away and starts
 * the reward marks. TASK_WORD_B = touched, by the player in TASK_WORD_A; TASK_WORD_C =
 * owner, 0 or 2, 4 for nobody. */
static RecompReturn GoalStarTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Alone there is no star, only its time. */
    LdaAbs(cpu, 0xd717, TWO_PLAYER);
    if (!Bne(cpu, 0xd71a)) {
        SLEEP(0xd71c, 89);
        IncAbs(cpu, 0xd723, CUP_SCENE_A);
        LdyDp(cpu, 0xd726, DP_TASK);
        JmpLong(cpu, 0xd728, 0x80);
        return KdcHleTaskFree(cpu);
    }
    /* Over the cup, not to be seen yet. */
    GUEST_CALL(JslBody(cpu, 0xd72c, 0x80, TaskMotionClear));
    SetAbsY(cpu, 0xd730, TASK_ANIMATION, PICTURE_NONE);
    SetAbsY(cpu, 0xd736, TASK_LAYOUTS, LAYOUTS_GOAL_STAR);
    SetTaskDraw(cpu, 0xd73c, 0x80e96c);   /* TaskMotionDrawWorld */
    SetAbsY(cpu, 0xd748, TASK_SPRITE_BUCKET, 8);
    LdxAbs(cpu, 0xd74e, LAST_FOE_TASK);
    LdaAbsX(cpu, 0xd751, TASK_X);
    AddImm(cpu, 0xd754, 0xfffd);
    StaAbsY(cpu, 0xd758, TASK_X);
    LdaAbsX(cpu, 0xd75b, TASK_Y);
    AddImm(cpu, 0xd75e, 0x18);
    StaDp(cpu, 0xd762, 0xb0);
    LdaAbs(cpu, 0xd764, CUP_SHAPE);
    LdaWordTable(cpu, 0xd767, GOAL_STAR_OFFSET_Y);
    AddDp(cpu, 0xd76d, 0xb0);
    StaAbsY(cpu, 0xd770, TASK_Y);
    /* Nobody has touched it and nobody owns it. */
    SetAbsY(cpu, 0xd773, TASK_WORD_B, 0);
    StaAbsY(cpu, 0xd779, TASK_WORD_A);
    IncA(cpu, 0xd77c);
    StaAbsY(cpu, 0xd77d, TASK_WORD_H);
    StaAbsY(cpu, 0xd780, TASK_WORD_E);
    SetAbsY(cpu, 0xd783, TASK_WORD_C, OWNER_NONE);
    SetAbsY(cpu, 0xd789, TASK_WORD_D, 5);
    do {
        /* Wait until the cup is open. */
        SLEEP(0xd78f, 0);
        LdaAbs(cpu, 0xd796, CUP_SCENE_B);
    } while (Beq(cpu, 0xd799));
    SLEEP(0xd79b, 19);
    /* Leap out together with the twin. */
    GUEST_CALL(JsrBody(cpu, 0xd7a2, GoalStarTwinCreate));
    StzAbsX(cpu, 0xd7a5, TASK_WORD_A);
    SetAbsY(cpu, 0xd7a8, TASK_ANIMATION, 2);
    TASK_MOVE_PULLED(0xd7ae, 0x41, 0x20, 5, 0, 0xc0, 0x40);
    SetTaskReturn(cpu, 0xd7ba, 0x84d7ca);
    JmpLong(cpu, 0xd7c6, 0x84);
    return GoalStarLeapOut(cpu);
    /* Now it is one star again. */
case 0xd7ca:
    LdaAbs(cpu, 0xd7ca, CUP_SHAPE);
    LdaWordTable(cpu, 0xd7cd, GOAL_STAR_LAYOUTS);
    StaAbsY(cpu, 0xd7d3, TASK_LAYOUTS);
    TASK_HEAD(0xd7d6, 0x40, 0xd);
    SHOW_FRAME(0xd7dc, 0, 1);
    /* Ten more pictures of the turn on the way down. */
    SetAbsY(cpu, 0xd7e1, TASK_LOOPS, 9);
    for (;;) {
        LdaAbsY(cpu, 0xd7e7, TASK_ANIMATION);
        IncA(cpu, 0xd7ea);
        AndImm(cpu, 0xd7eb, 7);
        StaAbsY(cpu, 0xd7ee, TASK_ANIMATION);
        SLEEP(0xd7f1, 1);
        DecTask(cpu, 0xd7f8, TASK_LOOPS);
        if (Beq(cpu, 0xd7fc)) break;
        JmpAbs(cpu, 0xd7fe);
    }
    /* It has landed: spring a little. */
    TASK_HALT(0xd801);
    SHOW_FRAME(0xd804, 2, 1);
    IncTask(cpu, 0xd809, TASK_ANIMATION);
    SLEEP(0xd80d, 1);
    IncTask(cpu, 0xd814, TASK_ANIMATION);
    SLEEP(0xd818, 1);
    IncTask(cpu, 0xd81f, TASK_ANIMATION);
    SLEEP(0xd823, 3);
    IncTask(cpu, 0xd82a, TASK_ANIMATION);
    SLEEP(0xd82e, 3);
    IncTask(cpu, 0xd835, TASK_ANIMATION);
    SLEEP(0xd839, 3);
    /* Ready. From here on the update turns it. */
    SetTaskUpdate(cpu, 0xd840, 0x84da04);   /* GoalStarTurn */
    IncAbs(cpu, 0xd84c, CUP_SCENE_A);
    for (;;) {
        /* Until both balls are in the cup and stand still. */
        SLEEP(0xd84f, 0);
        LdaAbs(cpu, 0xd856, PLAYER_SINKING);
        OraAbs(cpu, 0xd859, OTHER_PLAYER_SINKING);
        CmpImm(cpu, 0xd85c, BOTH_SINK);
        if (!Bne(cpu, 0xd85f)) {
            LdaAbs(cpu, 0xd861, PLAYER_STOPPED);
            AndAbs(cpu, 0xd864, PLAYER_2_STOPPED);
            if (Bne(cpu, 0xd867)) break;
        }
        /* A ball has touched it. */
        LdaAbsY(cpu, 0xd869, TASK_WORD_B);
        if (!Beq(cpu, 0xd86c)) {
            JSR_AWAY(0xd86e, 0x84da48);   /* GoalStarTouched */
            LdxDp(cpu, 0xd871, DP_TASK);
            StzAbsX(cpu, 0xd873, TASK_WORD_B);
            Txy(cpu, 0xd876);
            Bra(cpu, 0xd877);
        }
    }
    do {
        /* Until the hole is left and the cup is closed. */
        SLEEP(0xd879, 0);
        LdaAbs(cpu, 0xd880, CUP_OPEN);
    } while (Bne(cpu, 0xd883));
    SetAbsY(cpu, 0xd885, TASK_CALLBACK_PC, 0);
    do {
        /* Turn until picture 0. */
        SLEEP(0xd88b, 0);
        Tyx(cpu, 0xd892);
        LdaAbsY(cpu, 0xd893, TASK_ANIMATION);
        AddAbsX(cpu, 0xd896, TASK_WORD_E);
        AndImm(cpu, 0xd89a, 7);
        StaAbsY(cpu, 0xd89d, TASK_ANIMATION);
    } while (Bne(cpu, 0xd8a0));
    /* Leap away with the twin, in the owner's colors. */
    LdaAbsY(cpu, 0xd8a2, TASK_X);
    AddImm(cpu, 0xd8a5, 4);
    StaAbsY(cpu, 0xd8a9, TASK_X);
    GUEST_CALL(JsrBody(cpu, 0xd8ac, GoalStarTwinCreate));
    SetAbsX(cpu, 0xd8af, TASK_WORD_A, 1);
    LdxAbsY(cpu, 0xd8b5, TASK_WORD_C);
    LdaLongX(cpu, 0xd8b8, GOAL_STAR_TWIN_LAYOUTS);
    StaAbsY(cpu, 0xd8bc, TASK_LAYOUTS);
    SetAbsY(cpu, 0xd8bf, TASK_ANIMATION, 0);
    LdaAbsY(cpu, 0xd8c5, TASK_X);
    AddImm(cpu, 0xd8c8, 4);
    StaAbsY(cpu, 0xd8cc, TASK_X);
    TASK_MOVE_PULLED(0xd8cf, 0x43, 0, 2, 0, 0xc0, 0x34);
    SetTaskReturn(cpu, 0xd8db, 0x84d8eb);
    JmpLong(cpu, 0xd8e7, 0x84);
    return GoalStarLeapAway(cpu);
    /* Gone. The reward marks follow. */
case 0xd8eb:
    SetAbsY(cpu, 0xd8eb, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xd8f1, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xd8f4, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xd8f7, TASK_VELOCITY_Y_FRACTION);
    GUEST_CALL(JslBody(cpu, 0xd8fa, 0x80, TaskMotionClear));
    SLEEP(0xd8fe, 4);
    GUEST_CALL(JslGuest(cpu, 0xd905, 0x82af90));   /* KdcHleFloorTasks5E */
    LdyDp(cpu, 0xd909, DP_TASK);
    JmpLong(cpu, 0xd90b, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:D91B: Create task $62, the second half of the star's leap, five pixels to the right
 * with the same owner. X = the goal star, Y = the twin on return; the caller sets its
 * TASK_WORD_A. */
static RecompReturn GoalStarTwinCreate(CpuState *cpu) {
    LdaImm(cpu, 0xd91b, TASK_GOAL_STAR_TWIN);
    GUEST_CALL(JslGuest(cpu, 0xd91e, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    Tyx(cpu, 0xd922);
    LdyDp(cpu, 0xd923, DP_TASK);
    LdaAbsY(cpu, 0xd925, TASK_X);
    AddImm(cpu, 0xd928, 5);
    StaAbsX(cpu, 0xd92c, TASK_X);
    LdaAbsY(cpu, 0xd92f, TASK_Y);
    StaAbsX(cpu, 0xd932, TASK_Y);
    LdaAbsY(cpu, 0xd935, TASK_WORD_C);
    StaAbsX(cpu, 0xd938, TASK_WORD_B);
    return Rts(cpu, 0xd93b);
}

/* $84:D93C: A part of a task that sleeps and returns through SetTaskReturn: come up from
 * behind the cup, then to the front, turning backwards through seven pictures. */
static RecompReturn GoalStarLeapOut(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Behind the cup. */
    SetAbsY(cpu, 0xd93c, TASK_SPRITE_BUCKET, 8);
    SLEEP(0xd942, 2);
    /* In front of it. */
    SetAbsY(cpu, 0xd949, TASK_SPRITE_BUCKET, 4);
    SLEEP(0xd94f, 0);
    SetAbsY(cpu, 0xd956, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xd95c, TASK_ANIMATION);
        DecA(cpu, 0xd95f);
        AndImm(cpu, 0xd960, 7);
        StaAbsY(cpu, 0xd963, TASK_ANIMATION);
        SLEEP(0xd966, 1);
        DecTask(cpu, 0xd96d, TASK_LOOPS);
        if (Beq(cpu, 0xd971)) break;
        JmpAbs(cpu, 0xd973);
    }
    /* Return to the task. */
    LdaAbsY(cpu, 0xd976, TASK_RETURN_PC);
    StaDp(cpu, 0xd979, 0xde);
    LdaAbsY(cpu, 0xd97b, TASK_RETURN_BANK);
    StaDp(cpu, 0xd97e, 0xe0);
    return JmlAway(cpu, 0xd980, 0x1ede);
    }
}

/* $84:D983: A part of a task that sleeps and returns through SetTaskReturn: three quick
 * turns in front, then behind the course's sprites, one more turn. */
static RecompReturn GoalStarLeapAway(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        /* Three turns. */
        SetAbsY(cpu, 0xd983, TASK_SPRITE_BUCKET, 4);
        SetAbsY(cpu, 0xd989, TASK_ANIMATION, 0);
        SLEEP(0xd98f, 0);
        SetAbsY(cpu, 0xd996, TASK_LOOPS, 7);
        for (;;) {
            LdaAbsY(cpu, 0xd99c, TASK_ANIMATION);
            DecA(cpu, 0xd99f);
            AndImm(cpu, 0xd9a0, 7);
            StaAbsY(cpu, 0xd9a3, TASK_ANIMATION);
            SLEEP(0xd9a6, 0);
            DecTask(cpu, 0xd9ad, TASK_LOOPS);
            if (Beq(cpu, 0xd9b1)) break;
            JmpAbs(cpu, 0xd9b3);
        }
        LdaAbsY(cpu, 0xd9b6, TASK_LOOPS_A);
        if (!Bne(cpu, 0xd9b9)) SetAbsY(cpu, 0xd9bb, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xd9c1, TASK_LOOPS_A);
        if (Beq(cpu, 0xd9c5)) break;
        JmpAbs(cpu, 0xd9c7);
    }
    SLEEP(0xd9ca, 0);
    /* Farther back. */
    SetAbsY(cpu, 0xd9d1, TASK_SPRITE_BUCKET, 7);
    SetAbsY(cpu, 0xd9d7, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xd9dd, TASK_ANIMATION);
        DecA(cpu, 0xd9e0);
        AndImm(cpu, 0xd9e1, 7);
        StaAbsY(cpu, 0xd9e4, TASK_ANIMATION);
        SLEEP(0xd9e7, 0);
        DecTask(cpu, 0xd9ee, TASK_LOOPS);
        if (Beq(cpu, 0xd9f2)) break;
        JmpAbs(cpu, 0xd9f4);
    }
    /* Return to the task. */
    LdaAbsY(cpu, 0xd9f7, TASK_RETURN_PC);
    StaDp(cpu, 0xd9fa, 0xde);
    LdaAbsY(cpu, 0xd9fc, TASK_RETURN_BANK);
    StaDp(cpu, 0xd9ff, 0xe0);
    return JmlAway(cpu, 0xda01, 0x1ede);
    }
}

/* $84:DA04: Update of the goal star: turn at the rate of level TASK_WORD_D, and go to a
 * slower level when that one's time is over, down to level 6. TASK_WORD_E = 1 or -1, the
 * direction. */
static RecompReturn GoalStarTurn(CpuState *cpu) {
    DecTask(cpu, 0xda04, TASK_WORD_H);
    if (!Bne(cpu, 0xda08)) {
        /* The next slower level and its time. */
        LdaAbsY(cpu, 0xda0a, TASK_WORD_D);
        CmpImm(cpu, 0xda0d, SLOWEST_LEVEL);
        if (!Beq(cpu, 0xda10)) IncAbsX(cpu, 0xda12, TASK_WORD_D);
        LdaWordTable(cpu, 0xda15, STAR_LEVEL_TIMES);
        StaAbsY(cpu, 0xda1b, TASK_WORD_H);
        SetAbsY(cpu, 0xda1e, TASK_WORD_I, 1);
    }
    DecTask(cpu, 0xda24, TASK_WORD_I);
    if (!Bne(cpu, 0xda28)) {
        /* The next picture, after the frames of this level. */
        LdaAbsY(cpu, 0xda2a, TASK_WORD_D);
        DecA(cpu, 0xda2d);
        Tax(cpu, 0xda2e);
        LdaLongX(cpu, 0xda2f, STAR_PICTURE_TIMES);
        AndImm(cpu, 0xda33, 0xff);
        StaAbsY(cpu, 0xda36, TASK_WORD_I);
        Tyx(cpu, 0xda39);
        LdaAbsY(cpu, 0xda3a, TASK_ANIMATION);
        AddAbsX(cpu, 0xda3d, TASK_WORD_E);
        AndImm(cpu, 0xda41, 7);
        StaAbsY(cpu, 0xda44, TASK_ANIMATION);
    }
    return Rtl(cpu, 0xda47);
}

/* $84:DA48: Y = the goal star. The player in TASK_WORD_A takes it: the faster the ball, the
 * faster it turns and the brighter the sound. It gets the owner's colors and counts for two
 * in GOAL_STARS. */
static RecompReturn GoalStarTouched(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xda48, TASK_WORD_D, 1);
    StaAbsY(cpu, 0xda4e, TASK_WORD_H);
    LdxAbsY(cpu, 0xda51, TASK_WORD_A);
    StzDp(cpu, 0xda54, 0xb6);
    /* The larger of the two speeds. */
    LdaAbsX(cpu, 0xda56, PLAYER_VELOCITY_X);
    if (!Bpl(cpu, 0xda59)) {
        EorImm(cpu, 0xda5b, 0xffff);
        IncA(cpu, 0xda5e);
    }
    StaDp(cpu, 0xda5f, 0xb0);
    LdaAbsX(cpu, 0xda61, PLAYER_VELOCITY_Y);
    if (!Bpl(cpu, 0xda64)) {
        EorImm(cpu, 0xda66, 0xffff);
        IncA(cpu, 0xda69);
    }
    CmpDp(cpu, 0xda6a, 0xb0);
    if (!Bcs(cpu, 0xda6c)) {
        LdaDp(cpu, 0xda6e, 0xb0);
        IncDp(cpu, 0xda70, 0xb6);
    }
    /* Level 0 to 4, from the fastest ball to the slowest. */
    Tax(cpu, 0xda72);
    LdaImm(cpu, 0xda73, 0);
    CpxImm(cpu, 0xda76, 0xa00);
    if (!Bcs(cpu, 0xda79)) {
        IncA(cpu, 0xda7b);
        CpxImm(cpu, 0xda7c, 0x400);
        if (!Bcs(cpu, 0xda7f)) {
            IncA(cpu, 0xda81);
            CpxImm(cpu, 0xda82, 0x200);
            if (!Bcs(cpu, 0xda85)) {
                IncA(cpu, 0xda87);
                CpxImm(cpu, 0xda88, 0xa0);
                if (!Bcs(cpu, 0xda8b)) IncA(cpu, 0xda8d);
            }
        }
    }
    StaAbsY(cpu, 0xda8e, TASK_WORD_D);
    AddImm(cpu, 0xda91, SOUND_STAR_TURNS);
    GUEST_CALL(JslGuest(cpu, 0xda95, 0x80b542));   /* KdcHleSoundEffectPlay */
    /* The direction, from the ball's way. */
    LdxAbsY(cpu, 0xda99, TASK_WORD_A);
    JSL_AWAY(0xda9c, 0x859951);   /* FoeStarSpinDirection */
    LdyDp(cpu, 0xdaa0, DP_TASK);
    StaAbsY(cpu, 0xdaa2, TASK_WORD_E);
    Tyx(cpu, 0xdaa5);
    StzAbsX(cpu, 0xdaa6, TASK_WORD_B);
    /* The new owner and its colors. */
    LdaAbsY(cpu, 0xdaa9, TASK_WORD_A);
    Tax(cpu, 0xdaac);
    StaAbsY(cpu, 0xdaad, TASK_WORD_C);
    StaDp(cpu, 0xdab0, 0xb0);
    LdaAbs(cpu, 0xdab2, CUP_SHAPE);
    AslA(cpu, 0xdab5);
    AslA(cpu, 0xdab6);
    AddDp(cpu, 0xdab7, 0xb0);
    Tax(cpu, 0xdaba);
    LdaLongX(cpu, 0xdabb, GOAL_STAR_OWNER_LAYOUTS);
    StaAbsY(cpu, 0xdabf, TASK_LAYOUTS);
    /* Two stars for this player, none for the other. */
    LdaAbs(cpu, 0xdac2, TWO_PLAYER);
    if (!Beq(cpu, 0xdac5)) {
        StzAbs(cpu, 0xdac7, GOAL_STARS);
        StzAbs(cpu, 0xdaca, OTHER_GOAL_STARS);
        LdxAbsY(cpu, 0xdacd, TASK_WORD_A);
        SetAbsX(cpu, 0xdad0, GOAL_STARS, STAR_WORTH);
        GUEST_CALL(JslBody(cpu, 0xdad6, 0x83, BuildTwoPlayerStarColumns));
        GUEST_CALL(JslBody(cpu, 0xdada, 0x83, UploadTwoPlayerStarColumns));
    }
    return Rts(cpu, 0xdade);
    }
}

/* $84:DAEB: Task $62, the second half of the star's leap. TASK_WORD_B = the owner's layouts,
 * TASK_WORD_A = 0 for the leap out of the cup, 1 for the leap away. Ends with the leap. */
static RecompReturn GoalStarTwinTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xdaeb, 0x80, TaskMotionClear));
    LdxAbsY(cpu, 0xdaef, TASK_WORD_B);
    LdaLongX(cpu, 0xdaf2, GOAL_STAR_TWIN_LAYOUTS);
    StaAbsY(cpu, 0xdaf6, TASK_LAYOUTS);
    SetTaskDraw(cpu, 0xdaf9, 0x80e96c);   /* TaskMotionDrawWorld */
    /* Which leap? */
    LdaAbsY(cpu, 0xdb05, TASK_WORD_A);
    if (!Bne(cpu, 0xdb08)) {
        SetAbsY(cpu, 0xdb0a, TASK_ANIMATION, 2);
        TASK_MOVE_PULLED(0xdb10, 0x3e, 0xd, 5, 0, 0xc0, 0x40);
        SetTaskReturn(cpu, 0xdb1c, 0x84db2c);
        JmpLong(cpu, 0xdb28, 0x84);
        return GoalStarLeapOut(cpu);
    case 0xdb2c:
        LdyDp(cpu, 0xdb2c, DP_TASK);
        JmpLong(cpu, 0xdb2e, 0x80);
        return KdcHleTaskFree(cpu);
    }
    /* The leap away. */
    SetAbsY(cpu, 0xdb32, TASK_ANIMATION, 0);
    LdaAbsY(cpu, 0xdb38, TASK_X);
    AddImm(cpu, 0xdb3b, 0xfffc);
    StaAbsY(cpu, 0xdb3f, TASK_X);
    TASK_MOVE_PULLED(0xdb42, 0x3c, 0, 2, 0, 0xc0, 0x34);
    SetTaskReturn(cpu, 0xdb4e, 0x84db5e);
    JmpLong(cpu, 0xdb5a, 0x84);
    return GoalStarLeapAway(cpu);
case 0xdb5e:
    LdyDp(cpu, 0xdb5e, DP_TASK);
    JmpLong(cpu, 0xdb60, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:EF28: Task $5E, a mark that rises from the cup when a hole of a match ends.
 * TASK_WORD_B = frames before it starts. It rises for 12 frames, slower and slower, stands
 * for 24 and ends. */
static RecompReturn CupRewardTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xef28, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xef2e, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xef31, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xef34, TASK_VELOCITY_Y_FRACTION);
    /* The second mark comes later. */
    LdaAbsY(cpu, 0xef37, TASK_WORD_B);
    if (!Beq(cpu, 0xef3a)) {
        JSL_AWAY(0xef3c, 0x80e445);   /* TaskSleep */
    }
    /* Above the cup. */
    LdxAbs(cpu, 0xef40, LAST_FOE_TASK);
    LdaAbsX(cpu, 0xef43, TASK_X);
    AddImm(cpu, 0xef46, 0x20);
    StaAbsY(cpu, 0xef4a, TASK_X);
    LdaAbsX(cpu, 0xef4d, TASK_Y);
    AddImm(cpu, 0xef50, 8);
    StaAbsY(cpu, 0xef54, TASK_Y);
    SetTaskDraw(cpu, 0xef57, 0x84f04b);   /* RewardMarkDraw */
    /* Up from behind it. */
    SetAbsY(cpu, 0xef63, TASK_SPRITE_BUCKET, 8);
    SetAbsY(cpu, 0xef69, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xef6f, TASK_VELOCITY_Y, 0xfffd);
    SLEEP(0xef75, 3);
    /* In front, and slower. */
    SetAbsY(cpu, 0xef7c, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xef82, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xef88, TASK_VELOCITY_Y, 0xfffe);
    SLEEP(0xef8e, 3);
    SetAbsY(cpu, 0xef95, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xef9b, TASK_VELOCITY_Y, 0xffff);
    SLEEP(0xefa1, 3);
    /* Stand. */
    SetAbsY(cpu, 0xefa8, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xefae, TASK_VELOCITY_Y, 0);
    SLEEP(0xefb4, 23);
    LdyDp(cpu, 0xefbb, DP_TASK);
    JmpLong(cpu, 0xefbd, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:F04B: Draw callback of the reward marks, here and in src/decomp_enemy_effects.c:
 * advance the position and draw their one layout. */
static RecompReturn RewardMarkDraw(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xf04b, 0x80e5e2));   /* KdcHleSpritePositionUpdate */
    LdyDp(cpu, 0xf04f, DP_TASK);
    SetDp(cpu, 0xf051, 0xc0, LAYOUT_REWARD_MARK);
    LdxAbsY(cpu, 0xf056, TASK_X);
    LdaAbsY(cpu, 0xf059, TASK_SPRITE_BUCKET);
    Pha(cpu, 0xf05c);
    LdaAbsY(cpu, 0xf05d, TASK_Y);
    Tay(cpu, 0xf060);
    Pla(cpu, 0xf061);
    JmpLong(cpu, 0xf062, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $84:F066: Task $5F: the puff where an enemy disappears. Five pictures of 4 frames, then
 * end. */
static RecompReturn EnemyPuffTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xf066, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xf06c, TASK_LAYOUTS, LAYOUTS_ENEMY_PUFF);
    SetAbsY(cpu, 0xf072, TASK_ANIMATION, 0);
    SLEEP(0xf078, 3);
    SetAbsY(cpu, 0xf07f, TASK_ANIMATION, 1);
    SLEEP(0xf085, 3);
    SetAbsY(cpu, 0xf08c, TASK_ANIMATION, 2);
    SLEEP(0xf092, 3);
    SetAbsY(cpu, 0xf099, TASK_ANIMATION, 3);
    SLEEP(0xf09f, 3);
    SetAbsY(cpu, 0xf0a6, TASK_ANIMATION, 4);
    SLEEP(0xf0ac, 3);
    LdyDp(cpu, 0xf0b3, DP_TASK);
    JmpLong(cpu, 0xf0b5, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

const KdcRoutine kdc_cup_scene_routines[] = {
    { 0x84d2c3, 3, 0, CupRimTask, RESUMES(0xd2f1, 0xd31b, 0xd33a, 0xd359, 0xd378) },
    { 0x84d42b, 3, 0, CupPartTask, RESUMES(0xd44a) },
    { 0x84d460, 0, 0, CupMakerTask, RESUMES(0xd494, 0xd49f, 0xd4b1, 0xd4bc, 0xd4c7, 0xd4d8, 0xd4e3,
        0xd4ee, 0xd4fb, 0xd50c, 0xd517, 0xd524, 0xd535, 0xd540, 0xd54b, 0xd558, 0xd563, 0xd570,
        0xd57d, 0xd58e, 0xd599, 0xd5a4, 0xd5b4, 0xd5bf, 0xd5cc, 0xd60c, 0xd617, 0xd624, 0xd637,
        0xd642, 0xd64f, 0xd65c, 0xd667, 0xd674) },
    { 0x84d682, 3, 0, CupMakerSink, NULL },
    { 0x84d695, 3, 0, CupCoverTask, RESUMES(0xd6b8) },
    { 0x84d6c3, 0, 0, CupSwirlTask, RESUMES(0xd6e8, 0xd6f9, 0xd700) },
    { 0x84d70b, 3, 0, CupSwirlCheck, NULL },
    { 0x84d717, 3, 0, GoalStarTask, RESUMES(0xd723, 0xd796, 0xd7a2, 0xd7ca, 0xd7e1, 0xd7f8, 0xd809,
        0xd814, 0xd81f, 0xd82a, 0xd835, 0xd840, 0xd856, 0xd871, 0xd880, 0xd892, 0xd8eb, 0xd905) },
    { 0x84d91b, 2, 0, GoalStarTwinCreate, NULL },
    { 0x84d93c, 0, 0, GoalStarLeapOut, RESUMES(0xd949, 0xd956, 0xd96d) },
    { 0x84d983, 0, 0, GoalStarLeapAway, RESUMES(0xd996, 0xd9ad, 0xd9d1, 0xd9ee) },
    { 0x84da04, 3, 0, GoalStarTurn, NULL },
    { 0x84da48, 2, 0, GoalStarTouched, RESUMES(0xdaa0) },
    { 0x84daeb, 3, 0, GoalStarTwinTask, RESUMES(0xdb2c, 0xdb5e) },
    { 0x84ef28, 3, 0, CupRewardTask, RESUMES(0xef40, 0xef7c, 0xef95, 0xefa8, 0xefbb) },
    { 0x84f04b, 3, 0, RewardMarkDraw, NULL },
    { 0x84f066, 3, 0, EnemyPuffTask, RESUMES(0xf07f, 0xf08c, 0xf099, 0xf0a6, 0xf0b3) },
};
const unsigned kdc_cup_scene_routine_count =
    sizeof(kdc_cup_scene_routines) / sizeof(kdc_cup_scene_routines[0]);
