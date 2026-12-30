/* The ball's star effects at warps and boosters, $85:CE17-$85:E058.
 *
 * A ball that enters a warp turns into a burst of stars (task $3F) and comes out of the
 * other one in the reverse order (task $40). WARP_READY tells the warp code when each is
 * over.
 *
 * Over a booster task $3D lives as long as the ball does not leave the floor: every eight
 * frames it throws four small stars (task $3E) off the ball. STAR_HEADING is the heading of
 * the ball in sixteen steps and STAR_NUMBER the number of the star in the group, so there are
 * 64 short scripts: each has its own direction, pull and timing, always with the same
 * pictures: three stars, then two glints.
 *
 * docs/warp-and-booster-effects.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BOOSTER_STARS_LEFT = 0x6996, BOOSTER_EFFECT_PLAYER = 0x6998,
    BOOSTER_ROUTINES = 0xcf6c,              /* by floor, from FLOOR_FIRST_BOOSTER on */
    STARS_BY_HEADING = 0xcff2,              /* routines, by the heading in sixteen steps */

    /* Values. */
    FLOOR_FIRST_BOOSTER = 0x18, FLOOR_AFTER_BOOSTERS = 0x1c, TASK_BOOSTER_STAR = 0x3e,
    LAYOUTS_BALL_FLASH = 0x9295, LAYOUTS_BALL_FLASH_TWO = 0x92f3, LAYOUTS_BOOSTER_STARS = 0x9485,
    LAYOUTS_WARP_STARS = 0x94f5,

    /* Work words of a small star. */
    STAR_NUMBER = TASK_WORD_B,              /* 0-3 in its group */
    STAR_HEADING = TASK_CLONE_NUMBER,       /* the ball's, in sixteen steps */
};

static RecompReturn BoosterStarsNone(CpuState *cpu);
static RecompReturn BoosterStarsCreate(CpuState *cpu);

/* $85:CE17: Task $3F, TASK_PLAYER = player word. The ball at its place on the screen: one
 * flash of the ball, a white star, then stars that scatter. Clears WARP_READY at the start
 * and sets it at the end, about 37 frames later. */
static RecompReturn WarpVanishTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The warp waits for this. */
    StzAbs(cpu, 0xce17, WARP_READY);
    /* At the ball, in its sprite bucket. */
    LdxAbsY(cpu, 0xce1a, TASK_PLAYER);
    LdaAbsX(cpu, 0xce1d, BALL_BUCKET);
    StaAbsY(cpu, 0xce20, TASK_SPRITE_BUCKET);
    LdaAbsX(cpu, 0xce23, BALL_SPRITE_X);
    StaAbsY(cpu, 0xce26, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xce29, BALL_SPRITE_Y);
    StaAbsY(cpu, 0xce2c, TASK_SCREEN_Y);
    SetAbsY(cpu, 0xce2f, TASK_ANIMATION, 0xffff);
    SLEEP(0xce35, 1);
    /* The ball itself lights up for two frames, in the picture for its layer. */
    SetAbsY(cpu, 0xce3c, TASK_LAYOUTS, LAYOUTS_BALL_FLASH);
    LdaAbsY(cpu, 0xce42, TASK_PLAYER);
    if (!Beq(cpu, 0xce45)) SetAbsY(cpu, 0xce47, TASK_LAYOUTS, LAYOUTS_BALL_FLASH_TWO);
    LdxAbsY(cpu, 0xce4d, TASK_PLAYER);
    LdaAbsX(cpu, 0xce50, PLAYER_LAYER);
    StaAbsY(cpu, 0xce53, TASK_ANIMATION);
    SLEEP(0xce56, 1);
    /* The white star, then seven pictures of scattering stars. */
    SetAbsY(cpu, 0xce5d, TASK_LAYOUTS, LAYOUTS_WARP_STARS);
    SetAbsY(cpu, 0xce63, TASK_ANIMATION, 0);
    SLEEP(0xce69, 3);
    SetAbsY(cpu, 0xce70, TASK_LOOPS, 7);
    for (;;) {
        IncTask(cpu, 0xce76, TASK_ANIMATION);
        SLEEP(0xce7a, 1);
        DecTask(cpu, 0xce81, TASK_LOOPS);
        if (Beq(cpu, 0xce85)) break;
        JmpAbs(cpu, 0xce87);
    }
    /* The last three pictures stay longer. */
    IncTask(cpu, 0xce8a, TASK_ANIMATION);
    SLEEP(0xce8e, 3);
    IncTask(cpu, 0xce95, TASK_ANIMATION);
    SLEEP(0xce99, 5);
    IncTask(cpu, 0xcea0, TASK_ANIMATION);
    SLEEP(0xcea4, 4);
    /* Now the ball may move to the other warp. */
    IncAbs(cpu, 0xceab, WARP_READY);
    LdyDp(cpu, 0xceae, DP_TASK);
    return JmlBody(cpu, 0xceb0, KdcHleTaskFree);
    }
}

/* $85:CEB4: Task $40, TASK_PLAYER = player word. The stars gather, the white star flashes,
 * and WARP_READY is cleared: the ball may be shown. */
static RecompReturn WarpAppearTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* At the ball, in its sprite bucket. */
    LdxAbsY(cpu, 0xceb4, TASK_PLAYER);
    LdaAbsX(cpu, 0xceb7, BALL_SPRITE_X);
    StaAbsY(cpu, 0xceba, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xcebd, BALL_SPRITE_Y);
    StaAbsY(cpu, 0xcec0, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xcec3, BALL_BUCKET);
    StaAbsY(cpu, 0xcec6, TASK_SPRITE_BUCKET);
    /* The same pictures: the first three are the slow ones. */
    SetAbsY(cpu, 0xcec9, TASK_LAYOUTS, LAYOUTS_WARP_STARS);
    IncTask(cpu, 0xcecf, TASK_ANIMATION);
    SLEEP(0xced3, 1);
    IncTask(cpu, 0xceda, TASK_ANIMATION);
    SLEEP(0xcede, 3);
    IncTask(cpu, 0xcee5, TASK_ANIMATION);
    SLEEP(0xcee9, 5);
    /* The stars gather. */
    SetAbsY(cpu, 0xcef0, TASK_LOOPS, 5);
    for (;;) {
        IncTask(cpu, 0xcef6, TASK_ANIMATION);
        SLEEP(0xcefa, 1);
        DecTask(cpu, 0xcf01, TASK_LOOPS);
        if (Beq(cpu, 0xcf05)) break;
        JmpAbs(cpu, 0xcf07);
    }
    /* Two last pictures: the star in the middle, then the white one. */
    SetAbsY(cpu, 0xcf0a, TASK_ANIMATION, 0x14);
    SLEEP(0xcf10, 1);
    SetAbsY(cpu, 0xcf17, TASK_ANIMATION, 0);
    SLEEP(0xcf1d, 1);
    /* The ball may be shown. */
    StzAbs(cpu, 0xcf24, WARP_READY);
    LdyDp(cpu, 0xcf27, DP_TASK);
    return JmlBody(cpu, 0xcf29, KdcHleTaskFree);
    }
}

/* $85:CF2D: Task $3D, TASK_PLAYER = player word, made when a ball gets a boost. Every
 * eight frames four stars; ends when the booster has not cleared BOOST_TIMER in that time. */
static RecompReturn BoosterEffectTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        /* The booster clears this word in every step it pushes the ball. */
        SetAbs(cpu, 0xcf2d, BOOST_TIMER, 0xffff);
        LdaAbsY(cpu, 0xcf33, TASK_PLAYER);
        StaAbs(cpu, 0xcf36, BOOSTER_EFFECT_PLAYER);
        JSR_AWAY(0xcf39, AT(BoosterStarsThrow));
        SLEEP(0xcf3c, 7);
        /* Nobody cleared it: the ball has left the booster. */
        LdaAbs(cpu, 0xcf43, BOOST_TIMER);
    } while (Beq(cpu, 0xcf46));
    LdyDp(cpu, 0xcf48, DP_TASK);
    return JmlBody(cpu, 0xcf4a, KdcHleTaskFree);
    }
}

/* $85:CF4E: Throw stars for BOOSTER_EFFECT_PLAYER, but only on a booster floor ($18-$1B) that
 * the ball crosses in the booster's own direction. */
static RecompReturn BoosterStarsThrow(CpuState *cpu) {
    LdyAbs(cpu, 0xcf4e, BOOSTER_EFFECT_PLAYER);
    /* Anything but a booster under the ball has no stars. */
    LdaAbs(cpu, 0xcf51, FLOOR_KIND);
    CmpImm(cpu, 0xcf54, FLOOR_FIRST_BOOSTER);
    if (Bmi(cpu, 0xcf57)) return BoosterStarsNone(cpu);
    CmpImm(cpu, 0xcf59, FLOOR_AFTER_BOOSTERS);
    if (Bpl(cpu, 0xcf5c)) return BoosterStarsNone(cpu);
    SubImm(cpu, 0xcf5e, FLOOR_FIRST_BOOSTER);
    CmpImm(cpu, 0xcf62, 4);
    while (Bcs(cpu, 0xcf65)) {}
    AslA(cpu, 0xcf67);
    Tax(cpu, 0xcf68);
    return JmpTableAway(cpu, 0xcf69, BOOSTER_ROUTINES);
}

/* $85:CF74: Floor $18: only while the ball's Y velocity is negative. */
static RecompReturn BoosterStarsIfNegativeY(CpuState *cpu) {
    LdaAbsY(cpu, 0xcf74, PLAYER_VELOCITY_Y);
    if (Bpl(cpu, 0xcf77)) return BoosterStarsNone(cpu);
    Bra(cpu, 0xcf79);
    return BoosterStarsCreate(cpu);
}

/* $85:CF7B: Floor $19: only while the ball's X velocity is not negative. */
static RecompReturn BoosterStarsIfPositiveX(CpuState *cpu) {
    LdaAbsY(cpu, 0xcf7b, PLAYER_VELOCITY_X);
    if (Bmi(cpu, 0xcf7e)) return BoosterStarsNone(cpu);
    Bra(cpu, 0xcf80);
    return BoosterStarsCreate(cpu);
}

/* $85:CF82: Floor $1A: only while the ball's Y velocity is not negative. */
static RecompReturn BoosterStarsIfPositiveY(CpuState *cpu) {
    LdaAbsY(cpu, 0xcf82, PLAYER_VELOCITY_Y);
    if (Bmi(cpu, 0xcf85)) return BoosterStarsNone(cpu);
    Bra(cpu, 0xcf87);
    return BoosterStarsCreate(cpu);
}

/* $85:CF89: Floor $1B: only while the ball's X velocity is negative. */
static RecompReturn BoosterStarsIfNegativeX(CpuState *cpu) {
    LdaAbsY(cpu, 0xcf89, PLAYER_VELOCITY_X);
    if (Bmi(cpu, 0xcf8c)) return BoosterStarsCreate(cpu);
    return BoosterStarsNone(cpu);
}

/* $85:CF8E: No stars; Y = task on return. */
static RecompReturn BoosterStarsNone(CpuState *cpu) {
    LdyDp(cpu, 0xcf8e, DP_TASK);
    return Rts(cpu, 0xcf90);
}

/* $85:CF91: Make four stars at the ball of BOOSTER_EFFECT_PLAYER, numbers 3 to 0, one bucket
 * behind it unless the ball's heading step is 3 to 10. */
static RecompReturn BoosterStarsCreate(CpuState *cpu) {
    SetAbs(cpu, 0xcf91, BOOSTER_STARS_LEFT, 3);
    do {
        /* One star at the ball. */
        LdaImm(cpu, 0xcf97, TASK_BOOSTER_STAR);
        GUEST_CALL(JslGuest(cpu, 0xcf9a, AT(KdcHleTaskCreateWorld)));
        LdaAbs(cpu, 0xcf9e, HEADING_HALF_STEP);
        StaAbsY(cpu, 0xcfa1, STAR_HEADING);
        LdxAbs(cpu, 0xcfa4, BOOSTER_EFFECT_PLAYER);
        LdaAbsX(cpu, 0xcfa7, BALL_SPRITE_X);
        StaAbsY(cpu, 0xcfaa, TASK_SCREEN_X);
        LdaAbsX(cpu, 0xcfad, BALL_SPRITE_Y);
        StaAbsY(cpu, 0xcfb0, TASK_SCREEN_Y);
        /* In front of the ball or behind it, by the way it rolls. */
        LdaAbsX(cpu, 0xcfb3, BALL_BUCKET);
        LdxAbs(cpu, 0xcfb6, HEADING_HALF_STEP);
        CpxImm(cpu, 0xcfb9, 3);
        if (!Bmi(cpu, 0xcfbc)) {
            CpxImm(cpu, 0xcfbe, 0xb);
            if (Bmi(cpu, 0xcfc1)) goto bucket_chosen;
        }
        IncA(cpu, 0xcfc3);
    bucket_chosen:
        StaAbsY(cpu, 0xcfc4, TASK_SPRITE_BUCKET);
        SetTaskDraw(cpu, 0xcfc7, AT(TaskMotionDrawWorld));
        /* The star's number in the group picks its script. */
        LdaAbs(cpu, 0xcfd3, BOOSTER_STARS_LEFT);
        StaAbsY(cpu, 0xcfd6, STAR_NUMBER);
        LdyDp(cpu, 0xcfd9, DP_TASK);
        DecAbs(cpu, 0xcfdb, BOOSTER_STARS_LEFT);
    } while (Bpl(cpu, 0xcfde));
    return Rts(cpu, 0xcfe0);
}

/* $85:CFE1: Task $3E, with STAR_NUMBER and STAR_HEADING set. Jumps to the four stars of
 * that heading. */
static RecompReturn BoosterStarTask(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xcfe1, TaskMotionClear));
    LdaAbsY(cpu, 0xcfe5, STAR_HEADING);
    CmpImm(cpu, 0xcfe8, 0x10);
    while (Bcs(cpu, 0xcfeb)) {}
    AslA(cpu, 0xcfed);
    Tax(cpu, 0xcfee);
    return JmpTableAway(cpu, 0xcfef, STARS_BY_HEADING);
}

/* $85:D012: The four stars of a ball with heading step 0: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep0(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd01f };
    LdaAbsY(cpu, 0xd012, STAR_NUMBER);
    CmpImm(cpu, 0xd015, 4);
    while (Bcs(cpu, 0xd018)) {}
    AslA(cpu, 0xd01a);
    Tax(cpu, 0xd01b);
    return JmpTableAway(cpu, 0xd01c, STARS_OF_THIS_HEADING);
}

/* $85:D027: Star 0 of heading step 0: flies up and, slower, on the same way, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep0First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd027, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd02d, 0x40, 0, 6, 0, 0xb9, 0xec);
    SHOW_FRAME(0xd039, 0, 3);
    SHOW_FRAME(0xd03e, 1, 3);
    SHOW_FRAME(0xd043, 2, 3);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd048, 0x3f, 0, 2, 0, 0xb0, 0xa0);
    SHOW_FRAME(0xd054, 2, 1);
    SHOW_FRAME(0xd059, 3, 1);
    SHOW_FRAME(0xd05e, 4, 1);
    SHOW_FRAME(0xd063, 4, 1);
    LdyDp(cpu, 0xd068, DP_TASK);
    return JmlBody(cpu, 0xd06a, KdcHleTaskFree);
    }
}

/* $85:D06E: Star 1 of heading step 0: flies up and, slower, on the same way, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep0Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd06e, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd074, 0x44, 0, 5, 0, 0xc0, 0xcc);
    SHOW_FRAME(0xd080, 0, 3);
    SHOW_FRAME(0xd085, 1, 2);
    SHOW_FRAME(0xd08a, 2, 1);
    SHOW_FRAME(0xd08f, 3, 1);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd094, 0x40, 0, 3, 0, 0xc0, 0xa0);
    SHOW_FRAME(0xd0a0, 4, 2);
    SHOW_FRAME(0xd0a5, 4, 2);
    SHOW_FRAME(0xd0aa, 4, 2);
    LdyDp(cpu, 0xd0af, DP_TASK);
    return JmlBody(cpu, 0xd0b1, KdcHleTaskFree);
    }
}

/* $85:D0B5: Star 2 of heading step 0: waits 7 frames, then flies up, pulled down; 13 frames. */
static RecompReturn BoosterStarStep0Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd0b5, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd0bb, 0xff, 6);
    TASK_MOVE_PULLED(0xd0c0, 0x48, 0, 3, 0, 0xc0, 0x68);
    SHOW_FRAME(0xd0cc, 0, 2);
    SHOW_FRAME(0xd0d1, 1, 2);
    SHOW_FRAME(0xd0d6, 2, 2);
    SHOW_FRAME(0xd0db, 3, 1);
    SHOW_FRAME(0xd0e0, 4, 1);
    LdyDp(cpu, 0xd0e5, DP_TASK);
    return JmlBody(cpu, 0xd0e7, KdcHleTaskFree);
    }
}

/* $85:D0EB: Star 3 of heading step 0: waits 10 frames, then flies up, pulled down; 10
 * frames. */
static RecompReturn BoosterStarStep0Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd0eb, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd0f1, 0xff, 9);
    TASK_MOVE_PULLED(0xd0f6, 0x48, 0, 4, 0, 0xc0, 0xc0);
    SHOW_FRAME(0xd102, 0, 1);
    SHOW_FRAME(0xd107, 1, 1);
    SHOW_FRAME(0xd10c, 2, 1);
    SHOW_FRAME(0xd111, 4, 1);
    SHOW_FRAME(0xd116, 4, 1);
    LdyDp(cpu, 0xd11b, DP_TASK);
    return JmlBody(cpu, 0xd11d, KdcHleTaskFree);
    }
}

/* $85:D121: The four stars of a ball with heading step 1: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep1(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd12e };
    LdaAbsY(cpu, 0xd121, STAR_NUMBER);
    CmpImm(cpu, 0xd124, 4);
    while (Bcs(cpu, 0xd127)) {}
    AslA(cpu, 0xd129);
    Tax(cpu, 0xd12a);
    return JmpTableAway(cpu, 0xd12b, STARS_OF_THIS_HEADING);
}

/* $85:D136: Star 0 of heading step 1: flies up and left and, slower, on the same way, pulled
 * down; 20 frames. */
static RecompReturn BoosterStarStep1First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd136, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd13c, 0x50, 0, 4, 0, 0xc4, 0xa0);
    SHOW_FRAME(0xd148, 0, 2);
    SHOW_FRAME(0xd14d, 1, 2);
    SHOW_FRAME(0xd152, 2, 3);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd157, 0x50, 0, 3, 0, 0xc0, 0xa0);
    SHOW_FRAME(0xd163, 0, 2);
    SHOW_FRAME(0xd168, 3, 2);
    SHOW_FRAME(0xd16d, 4, 2);
    SHOW_FRAME(0xd172, 4, 0);
    LdyDp(cpu, 0xd177, DP_TASK);
    return JmlBody(cpu, 0xd179, KdcHleTaskFree);
    }
}

/* $85:D17D: Star 1 of heading step 1: flies up and, slower, on the same way, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep1Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd17d, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd183, 0x4c, 0, 4, 0, 0xc1, 0x90);
    SHOW_FRAME(0xd18f, 0, 2);
    SHOW_FRAME(0xd194, 1, 2);
    SHOW_FRAME(0xd199, 2, 2);
    SHOW_FRAME(0xd19e, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd1a3, 0x48, 0, 3, 0, 0xc0, 0x60);
    SHOW_FRAME(0xd1af, 0, 2);
    SHOW_FRAME(0xd1b4, 2, 2);
    SHOW_FRAME(0xd1b9, 4, 1);
    LdyDp(cpu, 0xd1be, DP_TASK);
    return JmlBody(cpu, 0xd1c0, KdcHleTaskFree);
    }
}

/* $85:D1C4: Star 2 of heading step 1: waits 5 frames, then flies up and left and, slower, on
 * the same way, pulled down; 15 frames. */
static RecompReturn BoosterStarStep1Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd1c4, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd1ca, 0xff, 4);
    TASK_MOVE_PULLED(0xd1cf, 0x58, 0, 4, 0, 0xd0, 0xd0);
    SHOW_FRAME(0xd1db, 1, 2);
    SHOW_FRAME(0xd1e0, 2, 2);
    SHOW_FRAME(0xd1e5, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd1ea, 0x58, 0, 2, 0, 0xd0, 0x80);
    SHOW_FRAME(0xd1f6, 0, 2);
    SHOW_FRAME(0xd1fb, 4, 2);
    LdyDp(cpu, 0xd200, DP_TASK);
    return JmlBody(cpu, 0xd202, KdcHleTaskFree);
    }
}

/* $85:D206: Star 3 of heading step 1: waits 6 frames, then flies up, pulled down; 15 frames. */
static RecompReturn BoosterStarStep1Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd206, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd20c, 0xff, 5);
    TASK_MOVE_PULLED(0xd211, 0x46, 0, 4, 0, 0xc0, 0x80);
    SHOW_FRAME(0xd21d, 0, 2);
    SHOW_FRAME(0xd222, 1, 2);
    SHOW_FRAME(0xd227, 2, 2);
    SHOW_FRAME(0xd22c, 3, 2);
    SHOW_FRAME(0xd231, 4, 2);
    LdyDp(cpu, 0xd236, DP_TASK);
    return JmlBody(cpu, 0xd238, KdcHleTaskFree);
    }
}

/* $85:D23C: The four stars of a ball with heading step 2: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep2(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd249 };
    LdaAbsY(cpu, 0xd23c, STAR_NUMBER);
    CmpImm(cpu, 0xd23f, 4);
    while (Bcs(cpu, 0xd242)) {}
    AslA(cpu, 0xd244);
    Tax(cpu, 0xd245);
    return JmpTableAway(cpu, 0xd246, STARS_OF_THIS_HEADING);
}

/* $85:D251: Star 0 of heading step 2: flies up and left and, slower, on the same way, pulled
 * down; 20 frames. */
static RecompReturn BoosterStarStep2First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd251, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd257, 0x58, 0, 4, 0, 0xd0, 0x80);
    SHOW_FRAME(0xd263, 0, 3);
    SHOW_FRAME(0xd268, 1, 3);
    SHOW_FRAME(0xd26d, 2, 2);
    SHOW_FRAME(0xd272, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd277, 0x50, 0, 3, 0, 0xc0, 0x40);
    SHOW_FRAME(0xd283, 0, 2);
    SHOW_FRAME(0xd288, 4, 2);
    LdyDp(cpu, 0xd28d, DP_TASK);
    return JmlBody(cpu, 0xd28f, KdcHleTaskFree);
    }
}

/* $85:D293: Star 1 of heading step 2: flies up and, slower, on the same way, pulled down; 18
 * frames. */
static RecompReturn BoosterStarStep2Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd293, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd299, 0x48, 0, 4, 0, 0xc0, 0x8f);
    SHOW_FRAME(0xd2a5, 0, 4);
    SHOW_FRAME(0xd2aa, 1, 4);
    SHOW_FRAME(0xd2af, 2, 1);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd2b4, 0x44, 0, 2, 0, 0xc0, 0x50);
    SHOW_FRAME(0xd2c0, 3, 0);
    SHOW_FRAME(0xd2c5, 0, 1);
    SHOW_FRAME(0xd2ca, 4, 2);
    LdyDp(cpu, 0xd2cf, DP_TASK);
    return JmlBody(cpu, 0xd2d1, KdcHleTaskFree);
    }
}

/* $85:D2D5: Star 2 of heading step 2: waits 6 frames, then flies up and left and, slower,
 * up, pulled down; 13 frames. */
static RecompReturn BoosterStarStep2Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd2d5, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd2db, 0xff, 5);
    TASK_MOVE_PULLED(0xd2e0, 0x54, 0, 3, 0, 0xb8, 0x7c);
    SHOW_FRAME(0xd2ec, 1, 2);
    SHOW_FRAME(0xd2f1, 2, 2);
    SHOW_FRAME(0xd2f6, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd2fb, 0x48, 0, 2, 0, 0x68, 0xa0);
    SHOW_FRAME(0xd307, 4, 1);
    SHOW_FRAME(0xd30c, 4, 1);
    LdyDp(cpu, 0xd311, DP_TASK);
    return JmlBody(cpu, 0xd313, KdcHleTaskFree);
    }
}

/* $85:D317: Star 3 of heading step 2: waits 10 frames, then flies up, pulled down; 16
 * frames. */
static RecompReturn BoosterStarStep2Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd317, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd31d, 0xff, 9);
    TASK_MOVE_PULLED(0xd322, 0x48, 0, 3, 0, 0xc0, 0x50);
    SHOW_FRAME(0xd32e, 0, 3);
    SHOW_FRAME(0xd333, 1, 3);
    SHOW_FRAME(0xd338, 2, 3);
    SHOW_FRAME(0xd33d, 0, 1);
    SHOW_FRAME(0xd342, 4, 1);
    LdyDp(cpu, 0xd347, DP_TASK);
    return JmlBody(cpu, 0xd349, KdcHleTaskFree);
    }
}

/* $85:D34D: The four stars of a ball with heading step 3: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep3(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd35a };
    LdaAbsY(cpu, 0xd34d, STAR_NUMBER);
    CmpImm(cpu, 0xd350, 4);
    while (Bcs(cpu, 0xd353)) {}
    AslA(cpu, 0xd355);
    Tax(cpu, 0xd356);
    return JmpTableAway(cpu, 0xd357, STARS_OF_THIS_HEADING);
}

/* $85:D362: Star 0 of heading step 3: flies up and left and, slower, up, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep3First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd362, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd368, 0x5c, 0, 3, 0, 0xc4, 0x8c);
    SHOW_FRAME(0xd374, 0, 4);
    SHOW_FRAME(0xd379, 1, 2);
    SHOW_FRAME(0xd37e, 2, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd383, 0x48, 0, 2, 0, 0xbc, 0x60);
    SHOW_FRAME(0xd38f, 0, 2);
    SHOW_FRAME(0xd394, 3, 2);
    SHOW_FRAME(0xd399, 4, 2);
    LdyDp(cpu, 0xd39e, DP_TASK);
    return JmlBody(cpu, 0xd3a0, KdcHleTaskFree);
    }
}

/* $85:D3A4: Star 1 of heading step 3: flies up and then on the same way, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep3Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd3a4, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd3aa, 0x48, 0, 3, 0, 0xc0, 0x84);
    SHOW_FRAME(0xd3b6, 0, 3);
    SHOW_FRAME(0xd3bb, 1, 2);
    SHOW_FRAME(0xd3c0, 2, 2);
    SHOW_FRAME(0xd3c5, 3, 3);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd3ca, 0x48, 0, 3, 0, 0xc0, 0x40);
    SHOW_FRAME(0xd3d6, 4, 2);
    SHOW_FRAME(0xd3db, 4, 2);
    LdyDp(cpu, 0xd3e0, DP_TASK);
    return JmlBody(cpu, 0xd3e2, KdcHleTaskFree);
    }
}

/* $85:D3E6: Star 2 of heading step 3: waits 10 frames, then flies up and left, pulled down;
 * 10 frames. */
static RecompReturn BoosterStarStep3Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd3e6, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd3ec, 0xff, 9);
    TASK_MOVE_PULLED(0xd3f1, 0x68, 0, 2, 0, 0xc8, 0x60);
    SHOW_FRAME(0xd3fd, 0, 1);
    SHOW_FRAME(0xd402, 1, 1);
    SHOW_FRAME(0xd407, 2, 1);
    SHOW_FRAME(0xd40c, 3, 1);
    SHOW_FRAME(0xd411, 4, 1);
    LdyDp(cpu, 0xd416, DP_TASK);
    return JmlBody(cpu, 0xd418, KdcHleTaskFree);
    }
}

/* $85:D41C: Star 3 of heading step 3: waits 5 frames, then flies up and left, pulled down;
 * 15 frames. */
static RecompReturn BoosterStarStep3Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd41c, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd422, 0xff, 4);
    TASK_MOVE_PULLED(0xd427, 0x5c, 0, 2, 0, 0xc8, 0x50);
    SHOW_FRAME(0xd433, 0, 2);
    SHOW_FRAME(0xd438, 1, 2);
    SHOW_FRAME(0xd43d, 2, 2);
    SHOW_FRAME(0xd442, 4, 2);
    SHOW_FRAME(0xd447, 4, 2);
    LdyDp(cpu, 0xd44c, DP_TASK);
    return JmlBody(cpu, 0xd44e, KdcHleTaskFree);
    }
}

/* $85:D452: The four stars of a ball with heading step 4: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep4(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd45f };
    LdaAbsY(cpu, 0xd452, STAR_NUMBER);
    CmpImm(cpu, 0xd455, 4);
    while (Bcs(cpu, 0xd458)) {}
    AslA(cpu, 0xd45a);
    Tax(cpu, 0xd45b);
    return JmpTableAway(cpu, 0xd45c, STARS_OF_THIS_HEADING);
}

/* $85:D467: Star 0 of heading step 4: flies left and, slower, up and left, pulled down; 21
 * frames. */
static RecompReturn BoosterStarStep4First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd467, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd46d, 0x80, 0, 4, 0, 0xec, 0x98);
    SHOW_FRAME(0xd479, 0, 2);
    SHOW_FRAME(0xd47e, 1, 2);
    SHOW_FRAME(0xd483, 2, 2);
    SHOW_FRAME(0xd488, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd48d, 0x60, 0, 2, 0, 0xc0, 0xa0);
    SHOW_FRAME(0xd499, 0, 2);
    SHOW_FRAME(0xd49e, 3, 2);
    SHOW_FRAME(0xd4a3, 4, 2);
    LdyDp(cpu, 0xd4a8, DP_TASK);
    return JmlBody(cpu, 0xd4aa, KdcHleTaskFree);
    }
}

/* $85:D4AE: Star 1 of heading step 4: flies left and, slower, up and left, pulled down; 21
 * frames. */
static RecompReturn BoosterStarStep4Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd4ae, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd4b4, 0x78, 0, 3, 0, 0xd8, 0x60);
    SHOW_FRAME(0xd4c0, 0, 4);
    SHOW_FRAME(0xd4c5, 1, 3);
    SHOW_FRAME(0xd4ca, 2, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd4cf, 0x60, 0, 2, 0, 0xd4, 0x50);
    SHOW_FRAME(0xd4db, 0, 2);
    SHOW_FRAME(0xd4e0, 3, 2);
    SHOW_FRAME(0xd4e5, 4, 2);
    LdyDp(cpu, 0xd4ea, DP_TASK);
    return JmlBody(cpu, 0xd4ec, KdcHleTaskFree);
    }
}

/* $85:D4F0: Star 2 of heading step 4: waits 10 frames, then flies left, pulled down; 10
 * frames. */
static RecompReturn BoosterStarStep4Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd4f0, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd4f6, 0xff, 9);
    TASK_MOVE_PULLED(0xd4fb, 0x78, 0, 3, 0, 0xd8, 0x80);
    SHOW_FRAME(0xd507, 0, 1);
    SHOW_FRAME(0xd50c, 1, 1);
    SHOW_FRAME(0xd511, 2, 1);
    SHOW_FRAME(0xd516, 3, 1);
    SHOW_FRAME(0xd51b, 4, 1);
    LdyDp(cpu, 0xd520, DP_TASK);
    return JmlBody(cpu, 0xd522, KdcHleTaskFree);
    }
}

/* $85:D526: Star 3 of heading step 4: waits 8 frames, then flies up and left, pulled down;
 * 12 frames. */
static RecompReturn BoosterStarStep4Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd526, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd52c, 0xff, 7);
    TASK_MOVE_PULLED(0xd531, 0x68, 0, 2, 0, 0xc4, 0x68);
    SHOW_FRAME(0xd53d, 0, 1);
    SHOW_FRAME(0xd542, 1, 1);
    SHOW_FRAME(0xd547, 2, 1);
    SHOW_FRAME(0xd54c, 4, 1);
    SHOW_FRAME(0xd551, 4, 1);
    SHOW_FRAME(0xd556, 4, 1);
    LdyDp(cpu, 0xd55b, DP_TASK);
    return JmlBody(cpu, 0xd55d, KdcHleTaskFree);
    }
}

/* $85:D561: The four stars of a ball with heading step 5: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep5(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd56e };
    LdaAbsY(cpu, 0xd561, STAR_NUMBER);
    CmpImm(cpu, 0xd564, 4);
    while (Bcs(cpu, 0xd567)) {}
    AslA(cpu, 0xd569);
    Tax(cpu, 0xd56a);
    return JmpTableAway(cpu, 0xd56b, STARS_OF_THIS_HEADING);
}

/* $85:D576: Star 0 of heading step 5: flies up and left and, slower, on the same way, pulled
 * down; 20 frames. */
static RecompReturn BoosterStarStep5First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd576, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd57c, 0x68, 0, 3, 0, 0xdc, 0x70);
    SHOW_FRAME(0xd588, 0, 1);
    SHOW_FRAME(0xd58d, 1, 3);
    SHOW_FRAME(0xd592, 2, 3);
    SHOW_FRAME(0xd597, 2, 3);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd59c, 0x68, 0, 2, 0, 0xd5, 0x50);
    SHOW_FRAME(0xd5a8, 3, 1);
    SHOW_FRAME(0xd5ad, 4, 1);
    SHOW_FRAME(0xd5b2, 4, 1);
    LdyDp(cpu, 0xd5b7, DP_TASK);
    return JmlBody(cpu, 0xd5b9, KdcHleTaskFree);
    }
}

/* $85:D5BD: Star 1 of heading step 5: flies left and, slower, on the same way, pulled down;
 * 20 frames. */
static RecompReturn BoosterStarStep5Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd5bd, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd5c3, 0x70, 0, 3, 0, 0xd8, 0x90);
    SHOW_FRAME(0xd5cf, 0, 4);
    SHOW_FRAME(0xd5d4, 1, 3);
    SHOW_FRAME(0xd5d9, 2, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd5de, 0x70, 0, 2, 0, 0xc7, 0x50);
    SHOW_FRAME(0xd5ea, 3, 3);
    SHOW_FRAME(0xd5ef, 4, 3);
    LdyDp(cpu, 0xd5f4, DP_TASK);
    return JmlBody(cpu, 0xd5f6, KdcHleTaskFree);
    }
}

/* $85:D5FA: Star 2 of heading step 5: waits 10 frames, then flies up and left, pulled down;
 * 10 frames. */
static RecompReturn BoosterStarStep5Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd5fa, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd600, 0xff, 9);
    TASK_MOVE_PULLED(0xd605, 0x60, 0, 2, 0, 0xc4, 0xc8);
    SHOW_FRAME(0xd611, 0, 1);
    SHOW_FRAME(0xd616, 1, 1);
    SHOW_FRAME(0xd61b, 2, 1);
    SHOW_FRAME(0xd620, 3, 1);
    SHOW_FRAME(0xd625, 4, 1);
    LdyDp(cpu, 0xd62a, DP_TASK);
    return JmlBody(cpu, 0xd62c, KdcHleTaskFree);
    }
}

/* $85:D630: Star 3 of heading step 5: waits 8 frames, then flies left, pulled down; 12
 * frames. */
static RecompReturn BoosterStarStep5Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd630, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd636, 0xff, 7);
    TASK_MOVE_PULLED(0xd63b, 0x78, 0, 2, 0, 0xd8, 0x3d);
    SHOW_FRAME(0xd647, 0, 1);
    SHOW_FRAME(0xd64c, 0, 1);
    SHOW_FRAME(0xd651, 1, 1);
    SHOW_FRAME(0xd656, 2, 1);
    SHOW_FRAME(0xd65b, 3, 1);
    SHOW_FRAME(0xd660, 4, 1);
    LdyDp(cpu, 0xd665, DP_TASK);
    return JmlBody(cpu, 0xd667, KdcHleTaskFree);
    }
}

/* $85:D66B: The four stars of a ball with heading step 6: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep6(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd678 };
    LdaAbsY(cpu, 0xd66b, STAR_NUMBER);
    CmpImm(cpu, 0xd66e, 4);
    while (Bcs(cpu, 0xd671)) {}
    AslA(cpu, 0xd673);
    Tax(cpu, 0xd674);
    return JmpTableAway(cpu, 0xd675, STARS_OF_THIS_HEADING);
}

/* $85:D680: Star 0 of heading step 6: flies left and, slower, on the same way, pulled down;
 * 20 frames. */
static RecompReturn BoosterStarStep6First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd680, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd686, 0x78, 0, 3, 0, 0xda, 0xbc);
    SHOW_FRAME(0xd692, 0, 2);
    SHOW_FRAME(0xd697, 1, 3);
    SHOW_FRAME(0xd69c, 2, 3);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd6a1, 0x70, 0, 2, 0, 0xd8, 0xa0);
    SHOW_FRAME(0xd6ad, 3, 2);
    SHOW_FRAME(0xd6b2, 0, 2);
    SHOW_FRAME(0xd6b7, 4, 2);
    LdyDp(cpu, 0xd6bc, DP_TASK);
    return JmlBody(cpu, 0xd6be, KdcHleTaskFree);
    }
}

/* $85:D6C2: Star 1 of heading step 6: flies up and then on the same way, pulled down; 21
 * frames. */
static RecompReturn BoosterStarStep6Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd6c2, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd6c8, 0x44, 0, 2, 0, 0xbc, 0xc0);
    SHOW_FRAME(0xd6d4, 0, 3);
    SHOW_FRAME(0xd6d9, 1, 3);
    SHOW_FRAME(0xd6de, 2, 3);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd6e3, 0x44, 0, 3, 0, 0xb0, 0x80);
    SHOW_FRAME(0xd6ef, 3, 2);
    SHOW_FRAME(0xd6f4, 4, 2);
    SHOW_FRAME(0xd6f9, 4, 2);
    LdyDp(cpu, 0xd6fe, DP_TASK);
    return JmlBody(cpu, 0xd700, KdcHleTaskFree);
    }
}

/* $85:D704: Star 2 of heading step 6: waits 12 frames, then flies left, pulled down; 8
 * frames. */
static RecompReturn BoosterStarStep6Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd704, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd70a, 0xff, 11);
    TASK_MOVE_PULLED(0xd70f, 0x74, 0, 2, 0, 0xd8, 0x50);
    SHOW_FRAME(0xd71b, 1, 1);
    SHOW_FRAME(0xd720, 2, 1);
    SHOW_FRAME(0xd725, 3, 1);
    SHOW_FRAME(0xd72a, 4, 1);
    LdyDp(cpu, 0xd72f, DP_TASK);
    return JmlBody(cpu, 0xd731, KdcHleTaskFree);
    }
}

/* $85:D735: Star 3 of heading step 6: waits 10 frames, then flies down and left, pulled
 * down; 10 frames. */
static RecompReturn BoosterStarStep6Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd735, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd73b, 0xff, 9);
    TASK_MOVE_PULLED(0xd740, 0x94, 0, 3, 0, 0xdc, 0x80);
    SHOW_FRAME(0xd74c, 0, 1);
    SHOW_FRAME(0xd751, 1, 1);
    SHOW_FRAME(0xd756, 2, 1);
    SHOW_FRAME(0xd75b, 4, 1);
    SHOW_FRAME(0xd760, 4, 1);
    LdyDp(cpu, 0xd765, DP_TASK);
    return JmlBody(cpu, 0xd767, KdcHleTaskFree);
    }
}

/* $85:D76B: The four stars of a ball with heading step 7: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep7(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd778 };
    LdaAbsY(cpu, 0xd76b, STAR_NUMBER);
    CmpImm(cpu, 0xd76e, 4);
    while (Bcs(cpu, 0xd771)) {}
    AslA(cpu, 0xd773);
    Tax(cpu, 0xd774);
    return JmpTableAway(cpu, 0xd775, STARS_OF_THIS_HEADING);
}

/* $85:D780: Star 0 of heading step 7: flies right and then up and right, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep7First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd780, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd786, 0xf0, 0, 2, 0, 0xa8, 0x58);
    SHOW_FRAME(0xd792, 0, 4);
    SHOW_FRAME(0xd797, 1, 2);
    SHOW_FRAME(0xd79c, 2, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd7a1, 0x20, 0, 2, 0, 0xb0, 0x60);
    SHOW_FRAME(0xd7ad, 0, 2);
    SHOW_FRAME(0xd7b2, 3, 2);
    SHOW_FRAME(0xd7b7, 4, 2);
    LdyDp(cpu, 0xd7bc, DP_TASK);
    return JmlBody(cpu, 0xd7be, KdcHleTaskFree);
    }
}

/* $85:D7C2: Star 1 of heading step 7: flies up and right and, slower, up, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep7Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd7c2, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd7c8, 0x28, 0, 3, 0, 0xb6, 0x98);
    SHOW_FRAME(0xd7d4, 0, 4);
    SHOW_FRAME(0xd7d9, 1, 2);
    SHOW_FRAME(0xd7de, 2, 2);
    SHOW_FRAME(0xd7e3, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd7e8, 0x30, 0, 2, 0, 0xc0, 0x50);
    SHOW_FRAME(0xd7f4, 4, 2);
    SHOW_FRAME(0xd7f9, 4, 2);
    LdyDp(cpu, 0xd7fe, DP_TASK);
    return JmlBody(cpu, 0xd800, KdcHleTaskFree);
    }
}

/* $85:D804: Star 2 of heading step 7: waits 8 frames, then flies up and right, pulled down;
 * 12 frames. */
static RecompReturn BoosterStarStep7Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd804, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd80a, 0xff, 7);
    TASK_MOVE_PULLED(0xd80f, 0x28, 0, 2, 0, 0xb8, 0x88);
    SHOW_FRAME(0xd81b, 0, 3);
    SHOW_FRAME(0xd820, 1, 1);
    SHOW_FRAME(0xd825, 2, 1);
    SHOW_FRAME(0xd82a, 3, 1);
    SHOW_FRAME(0xd82f, 4, 1);
    LdyDp(cpu, 0xd834, DP_TASK);
    return JmlBody(cpu, 0xd836, KdcHleTaskFree);
    }
}

/* $85:D83A: Star 3 of heading step 7: waits 6 frames, then flies up and right, pulled down;
 * 14 frames. */
static RecompReturn BoosterStarStep7Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd83a, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd840, 0xff, 5);
    TASK_MOVE_PULLED(0xd845, 0x20, 0, 2, 0, 0xb0, 0x40);
    SHOW_FRAME(0xd851, 0, 4);
    SHOW_FRAME(0xd856, 1, 2);
    SHOW_FRAME(0xd85b, 2, 2);
    SHOW_FRAME(0xd860, 4, 2);
    LdyDp(cpu, 0xd865, DP_TASK);
    return JmlBody(cpu, 0xd867, KdcHleTaskFree);
    }
}

/* $85:D86B: The four stars of a ball with heading step 8: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep8(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd878 };
    LdaAbsY(cpu, 0xd86b, STAR_NUMBER);
    CmpImm(cpu, 0xd86e, 4);
    while (Bcs(cpu, 0xd871)) {}
    AslA(cpu, 0xd873);
    Tax(cpu, 0xd874);
    return JmpTableAway(cpu, 0xd875, STARS_OF_THIS_HEADING);
}

/* $85:D880: Star 0 of heading step 8: flies right and then up, pulled down; 20 frames. */
static RecompReturn BoosterStarStep8First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd880, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd886, 0, 0, 2, 0, 0xba, 0x48);
    SHOW_FRAME(0xd892, 0, 4);
    SHOW_FRAME(0xd897, 1, 3);
    SHOW_FRAME(0xd89c, 2, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd8a1, 0x38, 0, 3, 0, 0xc0, 0xe0);
    SHOW_FRAME(0xd8ad, 0, 2);
    SHOW_FRAME(0xd8b2, 3, 2);
    SHOW_FRAME(0xd8b7, 4, 1);
    LdyDp(cpu, 0xd8bc, DP_TASK);
    return JmlBody(cpu, 0xd8be, KdcHleTaskFree);
    }
}

/* $85:D8C2: Star 1 of heading step 8: flies up and right and then up, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep8Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd8c2, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd8c8, 0x28, 0, 2, 0, 0xb8, 0x58);
    SHOW_FRAME(0xd8d4, 0, 3);
    SHOW_FRAME(0xd8d9, 0, 3);
    SHOW_FRAME(0xd8de, 1, 3);
    SHOW_FRAME(0xd8e3, 2, 1);
    SHOW_FRAME(0xd8e8, 3, 1);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd8ed, 0x30, 0, 2, 0, 0xc0, 0x50);
    SHOW_FRAME(0xd8f9, 3, 1);
    SHOW_FRAME(0xd8fe, 4, 1);
    LdyDp(cpu, 0xd903, DP_TASK);
    return JmlBody(cpu, 0xd905, KdcHleTaskFree);
    }
}

/* $85:D909: Star 2 of heading step 8: waits 3 frames, then flies up and right, pulled down;
 * 18 frames. */
static RecompReturn BoosterStarStep8Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd909, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd90f, 0xff, 2);
    TASK_MOVE_PULLED(0xd914, 0x2c, 0, 2, 0, 0xbc, 0x50);
    SHOW_FRAME(0xd920, 0, 3);
    SHOW_FRAME(0xd925, 1, 3);
    SHOW_FRAME(0xd92a, 2, 3);
    SHOW_FRAME(0xd92f, 3, 2);
    SHOW_FRAME(0xd934, 4, 2);
    LdyDp(cpu, 0xd939, DP_TASK);
    return JmlBody(cpu, 0xd93b, KdcHleTaskFree);
    }
}

/* $85:D93F: Star 3 of heading step 8: waits 8 frames, then flies up, pulled down; 12 frames. */
static RecompReturn BoosterStarStep8Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd93f, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xd945, 0xff, 7);
    TASK_MOVE_PULLED(0xd94a, 0x38, 0, 3, 0, 0xc4, 0x68);
    SHOW_FRAME(0xd956, 0, 1);
    SHOW_FRAME(0xd95b, 1, 1);
    SHOW_FRAME(0xd960, 2, 1);
    SHOW_FRAME(0xd965, 4, 1);
    SHOW_FRAME(0xd96a, 4, 1);
    SHOW_FRAME(0xd96f, 4, 1);
    LdyDp(cpu, 0xd974, DP_TASK);
    return JmlBody(cpu, 0xd976, KdcHleTaskFree);
    }
}

/* $85:D97A: The four stars of a ball with heading step 9: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep9(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xd987 };
    LdaAbsY(cpu, 0xd97a, STAR_NUMBER);
    CmpImm(cpu, 0xd97d, 4);
    while (Bcs(cpu, 0xd980)) {}
    AslA(cpu, 0xd982);
    Tax(cpu, 0xd983);
    return JmpTableAway(cpu, 0xd984, STARS_OF_THIS_HEADING);
}

/* $85:D98F: Star 0 of heading step 9: flies up and right and then up, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep9First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd98f, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd995, 0x10, 0, 2, 0, 0xbc, 0x4a);
    SHOW_FRAME(0xd9a1, 0, 4);
    SHOW_FRAME(0xd9a6, 1, 2);
    SHOW_FRAME(0xd9ab, 2, 2);
    SHOW_FRAME(0xd9b0, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd9b5, 0x38, 0, 2, 0, 0xc0, 0x60);
    SHOW_FRAME(0xd9c1, 3, 2);
    SHOW_FRAME(0xd9c6, 4, 2);
    LdyDp(cpu, 0xd9cb, DP_TASK);
    return JmlBody(cpu, 0xd9cd, KdcHleTaskFree);
    }
}

/* $85:D9D1: Star 1 of heading step 9: flies up and then on the same way, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep9Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd9d1, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xd9d7, 0x30, 0, 2, 0, 0xc8, 0x66);
    SHOW_FRAME(0xd9e3, 0, 3);
    SHOW_FRAME(0xd9e8, 1, 3);
    SHOW_FRAME(0xd9ed, 2, 2);
    SHOW_FRAME(0xd9f2, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xd9f7, 0x38, 0, 2, 0, 0xc8, 0x50);
    SHOW_FRAME(0xda03, 3, 2);
    SHOW_FRAME(0xda08, 4, 2);
    LdyDp(cpu, 0xda0d, DP_TASK);
    return JmlBody(cpu, 0xda0f, KdcHleTaskFree);
    }
}

/* $85:DA13: Star 2 of heading step 9: waits 10 frames, then flies up and right, pulled down;
 * 10 frames. */
static RecompReturn BoosterStarStep9Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xda13, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xda19, 0xff, 9);
    TASK_MOVE_PULLED(0xda1e, 0x24, 0, 3, 0, 0xc8, 0xe0);
    SHOW_FRAME(0xda2a, 0, 1);
    SHOW_FRAME(0xda2f, 1, 1);
    SHOW_FRAME(0xda34, 2, 1);
    SHOW_FRAME(0xda39, 3, 1);
    SHOW_FRAME(0xda3e, 4, 1);
    LdyDp(cpu, 0xda43, DP_TASK);
    return JmlBody(cpu, 0xda45, KdcHleTaskFree);
    }
}

/* $85:DA49: Star 3 of heading step 9: waits 4 frames, then flies up and right, pulled down;
 * 16 frames. */
static RecompReturn BoosterStarStep9Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xda49, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xda4f, 0xff, 3);
    TASK_MOVE_PULLED(0xda54, 0x20, 0, 1, 0, 0xc0, 0x30);
    SHOW_FRAME(0xda60, 0, 3);
    SHOW_FRAME(0xda65, 1, 3);
    SHOW_FRAME(0xda6a, 2, 2);
    SHOW_FRAME(0xda6f, 3, 2);
    SHOW_FRAME(0xda74, 4, 1);
    LdyDp(cpu, 0xda79, DP_TASK);
    return JmlBody(cpu, 0xda7b, KdcHleTaskFree);
    }
}

/* $85:DA7F: The four stars of a ball with heading step 10: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep10(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xda8c };
    LdaAbsY(cpu, 0xda7f, STAR_NUMBER);
    CmpImm(cpu, 0xda82, 4);
    while (Bcs(cpu, 0xda85)) {}
    AslA(cpu, 0xda87);
    Tax(cpu, 0xda88);
    return JmpTableAway(cpu, 0xda89, STARS_OF_THIS_HEADING);
}

/* $85:DA94: Star 0 of heading step 10: flies up and right and, slower, on the same way,
 * pulled down; 20 frames. */
static RecompReturn BoosterStarStep10First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xda94, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xda9a, 0x24, 0, 3, 0, 0xc0, 0x88);
    SHOW_FRAME(0xdaa6, 0, 4);
    SHOW_FRAME(0xdaab, 1, 2);
    SHOW_FRAME(0xdab0, 2, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xdab5, 0x28, 0, 2, 0, 0xc0, 0x50);
    SHOW_FRAME(0xdac1, 0, 2);
    SHOW_FRAME(0xdac6, 3, 2);
    SHOW_FRAME(0xdacb, 4, 2);
    LdyDp(cpu, 0xdad0, DP_TASK);
    return JmlBody(cpu, 0xdad2, KdcHleTaskFree);
    }
}

/* $85:DAD6: Star 1 of heading step 10: flies up and then up and right, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep10Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdad6, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdadc, 0x30, 0, 3, 0, 0xbc, 0x90);
    SHOW_FRAME(0xdae8, 0, 4);
    SHOW_FRAME(0xdaed, 1, 2);
    SHOW_FRAME(0xdaf2, 2, 2);
    SHOW_FRAME(0xdaf7, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xdafc, 0x28, 0, 3, 0, 0xc8, 0x70);
    SHOW_FRAME(0xdb08, 0, 2);
    SHOW_FRAME(0xdb0d, 3, 2);
    LdyDp(cpu, 0xdb12, DP_TASK);
    return JmlBody(cpu, 0xdb14, KdcHleTaskFree);
    }
}

/* $85:DB18: Star 2 of heading step 10: waits 10 frames, then flies up and right, pulled
 * down; 10 frames. */
static RecompReturn BoosterStarStep10Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdb18, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xdb1e, 0xff, 9);
    TASK_MOVE_PULLED(0xdb23, 0x28, 0, 2, 0, 0xc0, 0x80);
    SHOW_FRAME(0xdb2f, 1, 1);
    SHOW_FRAME(0xdb34, 1, 1);
    SHOW_FRAME(0xdb39, 2, 1);
    SHOW_FRAME(0xdb3e, 3, 1);
    SHOW_FRAME(0xdb43, 4, 1);
    LdyDp(cpu, 0xdb48, DP_TASK);
    return JmlBody(cpu, 0xdb4a, KdcHleTaskFree);
    }
}

/* $85:DB4E: Star 3 of heading step 10: waits 2 frames, then flies up, pulled down; 18
 * frames. */
static RecompReturn BoosterStarStep10Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdb4e, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xdb54, 0xff, 1);
    TASK_MOVE_PULLED(0xdb59, 0x3c, 0, 3, 0, 0xc4, 0x68);
    SHOW_FRAME(0xdb65, 0, 3);
    SHOW_FRAME(0xdb6a, 1, 3);
    SHOW_FRAME(0xdb6f, 2, 3);
    SHOW_FRAME(0xdb74, 3, 2);
    SHOW_FRAME(0xdb79, 4, 2);
    LdyDp(cpu, 0xdb7e, DP_TASK);
    return JmlBody(cpu, 0xdb80, KdcHleTaskFree);
    }
}

/* $85:DB84: The four stars of a ball with heading step 11: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep11(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xdb91 };
    LdaAbsY(cpu, 0xdb84, STAR_NUMBER);
    CmpImm(cpu, 0xdb87, 4);
    while (Bcs(cpu, 0xdb8a)) {}
    AslA(cpu, 0xdb8c);
    Tax(cpu, 0xdb8d);
    return JmpTableAway(cpu, 0xdb8e, STARS_OF_THIS_HEADING);
}

/* $85:DB99: Star 0 of heading step 11: flies up and right and, slower, up, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep11First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdb99, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdb9f, 0x20, 0, 3, 0, 0xba, 0x50);
    SHOW_FRAME(0xdbab, 0, 4);
    SHOW_FRAME(0xdbb0, 1, 2);
    SHOW_FRAME(0xdbb5, 2, 2);
    SHOW_FRAME(0xdbba, 2, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xdbbf, 0x38, 0, 2, 0, 0xc0, 0x10);
    SHOW_FRAME(0xdbcb, 3, 2);
    SHOW_FRAME(0xdbd0, 4, 2);
    LdyDp(cpu, 0xdbd5, DP_TASK);
    return JmlBody(cpu, 0xdbd7, KdcHleTaskFree);
    }
}

/* $85:DBDB: Star 1 of heading step 11: flies up and right and, slower, up, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep11Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdbdb, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdbe1, 0x2c, 0, 3, 0, 0xbc, 0x58);
    SHOW_FRAME(0xdbed, 0, 5);
    SHOW_FRAME(0xdbf2, 1, 3);
    SHOW_FRAME(0xdbf7, 2, 2);
    SHOW_FRAME(0xdbfc, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xdc01, 0x38, 0, 2, 0, 0xc0, 0x50);
    SHOW_FRAME(0xdc0d, 4, 1);
    SHOW_FRAME(0xdc12, 4, 1);
    LdyDp(cpu, 0xdc17, DP_TASK);
    return JmlBody(cpu, 0xdc19, KdcHleTaskFree);
    }
}

/* $85:DC1D: Star 2 of heading step 11: waits 4 frames, then flies up, pulled down; 16
 * frames. */
static RecompReturn BoosterStarStep11Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdc1d, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xdc23, 0xff, 3);
    TASK_MOVE_PULLED(0xdc28, 0x38, 0, 4, 0, 0xc4, 0x70);
    SHOW_FRAME(0xdc34, 1, 4);
    SHOW_FRAME(0xdc39, 2, 2);
    SHOW_FRAME(0xdc3e, 3, 2);
    SHOW_FRAME(0xdc43, 4, 2);
    SHOW_FRAME(0xdc48, 4, 1);
    LdyDp(cpu, 0xdc4d, DP_TASK);
    return JmlBody(cpu, 0xdc4f, KdcHleTaskFree);
    }
}

/* $85:DC53: Star 3 of heading step 11: waits 6 frames, then flies up and right, pulled down;
 * 14 frames. */
static RecompReturn BoosterStarStep11Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdc53, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xdc59, 0xff, 5);
    TASK_MOVE_PULLED(0xdc5e, 0x28, 0, 3, 0, 0xbc, 0x50);
    SHOW_FRAME(0xdc6a, 0, 3);
    SHOW_FRAME(0xdc6f, 1, 3);
    SHOW_FRAME(0xdc74, 2, 2);
    SHOW_FRAME(0xdc79, 4, 2);
    LdyDp(cpu, 0xdc7e, DP_TASK);
    return JmlBody(cpu, 0xdc80, KdcHleTaskFree);
    }
}

/* $85:DC84: The four stars of a ball with heading step 12: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep12(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xdc91 };
    LdaAbsY(cpu, 0xdc84, STAR_NUMBER);
    CmpImm(cpu, 0xdc87, 4);
    while (Bcs(cpu, 0xdc8a)) {}
    AslA(cpu, 0xdc8c);
    Tax(cpu, 0xdc8d);
    return JmpTableAway(cpu, 0xdc8e, STARS_OF_THIS_HEADING);
}

/* $85:DC99: Star 0 of heading step 12: flies up and then on the same way, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep12First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdc99, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdc9f, 0x38, 0, 3, 0, 0xca, 0x5e);
    SHOW_FRAME(0xdcab, 0, 4);
    SHOW_FRAME(0xdcb0, 1, 3);
    SHOW_FRAME(0xdcb5, 2, 3);
    SHOW_FRAME(0xdcba, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xdcbf, 0x38, 0, 3, 0, 0xc8, 0x40);
    SHOW_FRAME(0xdccb, 3, 1);
    SHOW_FRAME(0xdcd0, 4, 1);
    LdyDp(cpu, 0xdcd5, DP_TASK);
    return JmlBody(cpu, 0xdcd7, KdcHleTaskFree);
    }
}

/* $85:DCDB: Star 1 of heading step 12: flies up and then on the same way, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep12Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdcdb, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdce1, 0x40, 0, 3, 0, 0xc8, 0x60);
    SHOW_FRAME(0xdced, 0, 4);
    SHOW_FRAME(0xdcf2, 1, 4);
    SHOW_FRAME(0xdcf7, 2, 3);
    SHOW_FRAME(0xdcfc, 3, 1);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xdd01, 0x3c, 0, 3, 0, 0xc4, 0x50);
    SHOW_FRAME(0xdd0d, 4, 1);
    SHOW_FRAME(0xdd12, 4, 1);
    LdyDp(cpu, 0xdd17, DP_TASK);
    return JmlBody(cpu, 0xdd19, KdcHleTaskFree);
    }
}

/* $85:DD1D: Star 2 of heading step 12: waits 5 frames, then flies up, pulled down; 15
 * frames. */
static RecompReturn BoosterStarStep12Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdd1d, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xdd23, 0xff, 4);
    TASK_MOVE_PULLED(0xdd28, 0x40, 0, 3, 0, 0xc8, 0x60);
    SHOW_FRAME(0xdd34, 0, 2);
    SHOW_FRAME(0xdd39, 1, 2);
    SHOW_FRAME(0xdd3e, 2, 2);
    SHOW_FRAME(0xdd43, 3, 2);
    SHOW_FRAME(0xdd48, 4, 2);
    LdyDp(cpu, 0xdd4d, DP_TASK);
    return JmlBody(cpu, 0xdd4f, KdcHleTaskFree);
    }
}

/* $85:DD53: Star 3 of heading step 12: waits 5 frames, then flies up, pulled down; 15
 * frames. */
static RecompReturn BoosterStarStep12Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdd53, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xdd59, 0xff, 4);
    TASK_MOVE_PULLED(0xdd5e, 0x34, 0, 3, 0, 0xc0, 0x50);
    SHOW_FRAME(0xdd6a, 0, 2);
    SHOW_FRAME(0xdd6f, 1, 2);
    SHOW_FRAME(0xdd74, 2, 2);
    SHOW_FRAME(0xdd79, 4, 2);
    SHOW_FRAME(0xdd7e, 4, 2);
    LdyDp(cpu, 0xdd83, DP_TASK);
    return JmlBody(cpu, 0xdd85, KdcHleTaskFree);
    }
}

/* $85:DD89: The four stars of a ball with heading step 13: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep13(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xdd96 };
    LdaAbsY(cpu, 0xdd89, STAR_NUMBER);
    CmpImm(cpu, 0xdd8c, 4);
    while (Bcs(cpu, 0xdd8f)) {}
    AslA(cpu, 0xdd91);
    Tax(cpu, 0xdd92);
    return JmpTableAway(cpu, 0xdd93, STARS_OF_THIS_HEADING);
}

/* $85:DD9E: Star 0 of heading step 13: flies up and, slower, on the same way, pulled down;
 * 20 frames. */
static RecompReturn BoosterStarStep13First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdd9e, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdda4, 0x3c, 0, 3, 0, 0xc8, 0x68);
    SHOW_FRAME(0xddb0, 0, 4);
    SHOW_FRAME(0xddb5, 1, 2);
    SHOW_FRAME(0xddba, 2, 2);
    SHOW_FRAME(0xddbf, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xddc4, 0x3c, 0, 2, 0, 0xc0, 0x40);
    SHOW_FRAME(0xddd0, 3, 2);
    SHOW_FRAME(0xddd5, 4, 2);
    LdyDp(cpu, 0xddda, DP_TASK);
    return JmlBody(cpu, 0xdddc, KdcHleTaskFree);
    }
}

/* $85:DDE0: Star 1 of heading step 13: flies up and, slower, on the same way, pulled down;
 * 20 frames. */
static RecompReturn BoosterStarStep13Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdde0, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdde6, 0x3c, 0, 4, 0, 0xc8, 0x80);
    SHOW_FRAME(0xddf2, 0, 4);
    SHOW_FRAME(0xddf7, 1, 4);
    SHOW_FRAME(0xddfc, 2, 3);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xde01, 0x38, 0, 3, 0, 0xc0, 0x50);
    SHOW_FRAME(0xde0d, 0, 1);
    SHOW_FRAME(0xde12, 3, 1);
    SHOW_FRAME(0xde17, 4, 1);
    LdyDp(cpu, 0xde1c, DP_TASK);
    return JmlBody(cpu, 0xde1e, KdcHleTaskFree);
    }
}

/* $85:DE22: Star 2 of heading step 13: waits 6 frames, then flies up, pulled down; 14
 * frames. */
static RecompReturn BoosterStarStep13Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xde22, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xde28, 0xff, 5);
    TASK_MOVE_PULLED(0xde2d, 0x3c, 0, 3, 0, 0xc4, 0x76);
    SHOW_FRAME(0xde39, 1, 2);
    SHOW_FRAME(0xde3e, 2, 2);
    SHOW_FRAME(0xde43, 3, 2);
    SHOW_FRAME(0xde48, 4, 2);
    SHOW_FRAME(0xde4d, 4, 1);
    LdyDp(cpu, 0xde52, DP_TASK);
    return JmlBody(cpu, 0xde54, KdcHleTaskFree);
    }
}

/* $85:DE58: Star 3 of heading step 13: waits 10 frames, then flies up, pulled down; 10
 * frames. */
static RecompReturn BoosterStarStep13Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xde58, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xde5e, 0xff, 9);
    TASK_MOVE_PULLED(0xde63, 0x38, 0, 3, 0, 0xc0, 0x80);
    SHOW_FRAME(0xde6f, 0, 1);
    SHOW_FRAME(0xde74, 1, 1);
    SHOW_FRAME(0xde79, 2, 1);
    SHOW_FRAME(0xde7e, 3, 1);
    SHOW_FRAME(0xde83, 4, 1);
    LdyDp(cpu, 0xde88, DP_TASK);
    return JmlBody(cpu, 0xde8a, KdcHleTaskFree);
    }
}

/* $85:DE8E: The four stars of a ball with heading step 14: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep14(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xde9b };
    LdaAbsY(cpu, 0xde8e, STAR_NUMBER);
    CmpImm(cpu, 0xde91, 4);
    while (Bcs(cpu, 0xde94)) {}
    AslA(cpu, 0xde96);
    Tax(cpu, 0xde97);
    return JmpTableAway(cpu, 0xde98, STARS_OF_THIS_HEADING);
}

/* $85:DEA3: Star 0 of heading step 14: flies up and then on the same way, pulled down; 20
 * frames. */
static RecompReturn BoosterStarStep14First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdea3, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdea9, 0x3c, 0, 3, 0, 0xc2, 0x6c);
    SHOW_FRAME(0xdeb5, 0, 4);
    SHOW_FRAME(0xdeba, 1, 2);
    SHOW_FRAME(0xdebf, 2, 2);
    SHOW_FRAME(0xdec4, 3, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xdec9, 0x40, 0, 3, 0, 0xc4, 0x50);
    SHOW_FRAME(0xded5, 3, 2);
    SHOW_FRAME(0xdeda, 4, 2);
    LdyDp(cpu, 0xdedf, DP_TASK);
    return JmlBody(cpu, 0xdee1, KdcHleTaskFree);
    }
}

/* $85:DEE5: Star 1 of heading step 14: flies up and, slower, on the same way, pulled down;
 * 20 frames. */
static RecompReturn BoosterStarStep14Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdee5, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdeeb, 0x40, 0, 3, 0, 0xc8, 0x68);
    SHOW_FRAME(0xdef7, 0, 3);
    SHOW_FRAME(0xdefc, 1, 3);
    SHOW_FRAME(0xdf01, 2, 2);
    SHOW_FRAME(0xdf06, 0, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xdf0b, 0x38, 0, 2, 0, 0xc8, 0x40);
    SHOW_FRAME(0xdf17, 3, 2);
    SHOW_FRAME(0xdf1c, 4, 2);
    LdyDp(cpu, 0xdf21, DP_TASK);
    return JmlBody(cpu, 0xdf23, KdcHleTaskFree);
    }
}

/* $85:DF27: Star 2 of heading step 14: waits 6 frames, then flies up, pulled down; 14
 * frames. */
static RecompReturn BoosterStarStep14Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdf27, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xdf2d, 0xff, 5);
    TASK_MOVE_PULLED(0xdf32, 0x38, 0, 3, 0, 0xc0, 0x68);
    SHOW_FRAME(0xdf3e, 1, 3);
    SHOW_FRAME(0xdf43, 2, 3);
    SHOW_FRAME(0xdf48, 3, 1);
    SHOW_FRAME(0xdf4d, 3, 1);
    SHOW_FRAME(0xdf52, 4, 1);
    LdyDp(cpu, 0xdf57, DP_TASK);
    return JmlBody(cpu, 0xdf59, KdcHleTaskFree);
    }
}

/* $85:DF5D: Star 3 of heading step 14: waits 8 frames, then flies up, pulled down; 17
 * frames. */
static RecompReturn BoosterStarStep14Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdf5d, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xdf63, 0xff, 7);
    TASK_MOVE_PULLED(0xdf68, 0x3c, 0, 3, 0, 0xc0, 0x54);
    SHOW_FRAME(0xdf74, 0, 3);
    SHOW_FRAME(0xdf79, 1, 3);
    SHOW_FRAME(0xdf7e, 2, 2);
    SHOW_FRAME(0xdf83, 4, 2);
    SHOW_FRAME(0xdf88, 4, 2);
    LdyDp(cpu, 0xdf8d, DP_TASK);
    return JmlBody(cpu, 0xdf8f, KdcHleTaskFree);
    }
}

/* $85:DF93: The four stars of a ball with heading step 15: jump by STAR_NUMBER. */
static RecompReturn BoosterStarsStep15(CpuState *cpu) {
    enum { STARS_OF_THIS_HEADING = 0xdfa0 };
    LdaAbsY(cpu, 0xdf93, STAR_NUMBER);
    CmpImm(cpu, 0xdf96, 4);
    while (Bcs(cpu, 0xdf99)) {}
    AslA(cpu, 0xdf9b);
    Tax(cpu, 0xdf9c);
    return JmpTableAway(cpu, 0xdf9d, STARS_OF_THIS_HEADING);
}

/* $85:DFA8: Star 0 of heading step 15: flies up and, slower, on the same way, pulled down;
 * 20 frames. */
static RecompReturn BoosterStarStep15First(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdfa8, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdfae, 0x44, 0, 3, 0, 0xc0, 0x6a);
    SHOW_FRAME(0xdfba, 0, 4);
    SHOW_FRAME(0xdfbf, 1, 2);
    SHOW_FRAME(0xdfc4, 2, 2);
    SHOW_FRAME(0xdfc9, 0, 2);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xdfce, 0x48, 0, 2, 0, 0xc0, 0x40);
    SHOW_FRAME(0xdfda, 3, 2);
    SHOW_FRAME(0xdfdf, 4, 2);
    LdyDp(cpu, 0xdfe4, DP_TASK);
    return JmlBody(cpu, 0xdfe6, KdcHleTaskFree);
    }
}

/* $85:DFEA: Star 1 of heading step 15: flies up and, slower, on the same way, pulled down;
 * 20 frames. */
static RecompReturn BoosterStarStep15Second(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xdfea, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    TASK_MOVE_PULLED(0xdff0, 0x40, 0, 4, 0, 0xbc, 0x80);
    SHOW_FRAME(0xdffc, 0, 4);
    SHOW_FRAME(0xe001, 0, 4);
    SHOW_FRAME(0xe006, 0, 4);
    /* The second half of its way, slower. */
    TASK_MOVE_PULLED(0xe00b, 0x48, 0, 2, 0, 0xc0, 0x50);
    SHOW_FRAME(0xe017, 2, 2);
    SHOW_FRAME(0xe01c, 4, 1);
    LdyDp(cpu, 0xe021, DP_TASK);
    return JmlBody(cpu, 0xe023, KdcHleTaskFree);
    }
}

/* $85:E027: Star 2 of heading step 15: waits 4 frames, then flies up, pulled down; 16
 * frames. */
static RecompReturn BoosterStarStep15Third(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xe027, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xe02d, 0xff, 3);
    TASK_MOVE_PULLED(0xe032, 0x40, 0, 3, 0, 0xbc, 0x50);
    SHOW_FRAME(0xe03e, 0, 3);
    SHOW_FRAME(0xe043, 1, 3);
    SHOW_FRAME(0xe048, 1, 3);
    SHOW_FRAME(0xe04d, 2, 3);
    LdyDp(cpu, 0xe052, DP_TASK);
    return JmlBody(cpu, 0xe054, KdcHleTaskFree);
    }
}

/* $85:E058: Star 3 of heading step 15: waits 10 frames, then flies up, pulled down; 10
 * frames. */
static RecompReturn BoosterStarStep15Fourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xe058, TASK_LAYOUTS, LAYOUTS_BOOSTER_STARS);
    SHOW_FRAME(0xe05e, 0xff, 9);
    TASK_MOVE_PULLED(0xe063, 0x44, 0, 3, 0, 0xb8, 0x90);
    SHOW_FRAME(0xe06f, 0, 1);
    SHOW_FRAME(0xe074, 1, 1);
    SHOW_FRAME(0xe079, 2, 1);
    SHOW_FRAME(0xe07e, 4, 1);
    SHOW_FRAME(0xe083, 4, 1);
    LdyDp(cpu, 0xe088, DP_TASK);
    return JmlBody(cpu, 0xe08a, KdcHleTaskFree);
    }
}

const KdcRoutine kdc_warp_and_booster_effects_routines[] = {
    { 0x85ce17, 3, 0, WarpVanishTask, RESUMES(0xce3c, 0xce5d, 0xce70, 0xce81, 0xce95, 0xcea0,
        0xceab) },
    { 0x85ceb4, 3, 0, WarpAppearTask, RESUMES(0xceda, 0xcee5, 0xcef0, 0xcf01, 0xcf17, 0xcf24) },
    { 0x85cf2d, 3, 0, BoosterEffectTask, RESUMES(0xcf3c, 0xcf43) },
    { 0x85cf4e, 2, 0, BoosterStarsThrow, NULL },
    { 0x85cf74, 2, 0, BoosterStarsIfNegativeY, NULL },
    { 0x85cf7b, 2, 0, BoosterStarsIfPositiveX, NULL },
    { 0x85cf82, 2, 0, BoosterStarsIfPositiveY, NULL },
    { 0x85cf89, 2, 0, BoosterStarsIfNegativeX, NULL },
    { 0x85cf8e, 2, 0, BoosterStarsNone, NULL },
    { 0x85cf91, 2, 0, BoosterStarsCreate, NULL },
    { 0x85cfe1, 0, 0, BoosterStarTask, NULL },
    { 0x85d012, 0, 0, BoosterStarsStep0, NULL },
    { 0x85d027, 3, 0, BoosterStarStep0First, RESUMES(0xd03e, 0xd043, 0xd048, 0xd059, 0xd05e,
        0xd063, 0xd068) },
    { 0x85d06e, 3, 0, BoosterStarStep0Second, RESUMES(0xd085, 0xd08a, 0xd08f, 0xd094, 0xd0a5,
        0xd0aa, 0xd0af) },
    { 0x85d0b5, 3, 0, BoosterStarStep0Third, RESUMES(0xd0c0, 0xd0d1, 0xd0d6, 0xd0db, 0xd0e0,
        0xd0e5) },
    { 0x85d0eb, 3, 0, BoosterStarStep0Fourth, RESUMES(0xd0f6, 0xd107, 0xd10c, 0xd111, 0xd116,
        0xd11b) },
    { 0x85d121, 0, 0, BoosterStarsStep1, NULL },
    { 0x85d136, 3, 0, BoosterStarStep1First, RESUMES(0xd14d, 0xd152, 0xd157, 0xd168, 0xd16d,
        0xd172, 0xd177) },
    { 0x85d17d, 3, 0, BoosterStarStep1Second, RESUMES(0xd194, 0xd199, 0xd19e, 0xd1a3, 0xd1b4,
        0xd1b9, 0xd1be) },
    { 0x85d1c4, 3, 0, BoosterStarStep1Third, RESUMES(0xd1cf, 0xd1e0, 0xd1e5, 0xd1ea, 0xd1fb,
        0xd200) },
    { 0x85d206, 3, 0, BoosterStarStep1Fourth, RESUMES(0xd211, 0xd222, 0xd227, 0xd22c, 0xd231,
        0xd236) },
    { 0x85d23c, 0, 0, BoosterStarsStep2, NULL },
    { 0x85d251, 3, 0, BoosterStarStep2First, RESUMES(0xd268, 0xd26d, 0xd272, 0xd277, 0xd288,
        0xd28d) },
    { 0x85d293, 3, 0, BoosterStarStep2Second, RESUMES(0xd2aa, 0xd2af, 0xd2b4, 0xd2c5, 0xd2ca,
        0xd2cf) },
    { 0x85d2d5, 3, 0, BoosterStarStep2Third, RESUMES(0xd2e0, 0xd2f1, 0xd2f6, 0xd2fb, 0xd30c,
        0xd311) },
    { 0x85d317, 3, 0, BoosterStarStep2Fourth, RESUMES(0xd322, 0xd333, 0xd338, 0xd33d, 0xd342,
        0xd347) },
    { 0x85d34d, 0, 0, BoosterStarsStep3, NULL },
    { 0x85d362, 3, 0, BoosterStarStep3First, RESUMES(0xd379, 0xd37e, 0xd383, 0xd394, 0xd399,
        0xd39e) },
    { 0x85d3a4, 3, 0, BoosterStarStep3Second, RESUMES(0xd3bb, 0xd3c0, 0xd3c5, 0xd3ca, 0xd3db,
        0xd3e0) },
    { 0x85d3e6, 3, 0, BoosterStarStep3Third, RESUMES(0xd3f1, 0xd402, 0xd407, 0xd40c, 0xd411,
        0xd416) },
    { 0x85d41c, 3, 0, BoosterStarStep3Fourth, RESUMES(0xd427, 0xd438, 0xd43d, 0xd442, 0xd447,
        0xd44c) },
    { 0x85d452, 0, 0, BoosterStarsStep4, NULL },
    { 0x85d467, 3, 0, BoosterStarStep4First, RESUMES(0xd47e, 0xd483, 0xd488, 0xd48d, 0xd49e,
        0xd4a3, 0xd4a8) },
    { 0x85d4ae, 3, 0, BoosterStarStep4Second, RESUMES(0xd4c5, 0xd4ca, 0xd4cf, 0xd4e0, 0xd4e5,
        0xd4ea) },
    { 0x85d4f0, 3, 0, BoosterStarStep4Third, RESUMES(0xd4fb, 0xd50c, 0xd511, 0xd516, 0xd51b,
        0xd520) },
    { 0x85d526, 3, 0, BoosterStarStep4Fourth, RESUMES(0xd531, 0xd542, 0xd547, 0xd54c, 0xd551,
        0xd556, 0xd55b) },
    { 0x85d561, 0, 0, BoosterStarsStep5, NULL },
    { 0x85d576, 3, 0, BoosterStarStep5First, RESUMES(0xd58d, 0xd592, 0xd597, 0xd59c, 0xd5ad,
        0xd5b2, 0xd5b7) },
    { 0x85d5bd, 3, 0, BoosterStarStep5Second, RESUMES(0xd5d4, 0xd5d9, 0xd5de, 0xd5ef, 0xd5f4) },
    { 0x85d5fa, 3, 0, BoosterStarStep5Third, RESUMES(0xd605, 0xd616, 0xd61b, 0xd620, 0xd625,
        0xd62a) },
    { 0x85d630, 3, 0, BoosterStarStep5Fourth, RESUMES(0xd63b, 0xd64c, 0xd651, 0xd656, 0xd65b,
        0xd660, 0xd665) },
    { 0x85d66b, 0, 0, BoosterStarsStep6, NULL },
    { 0x85d680, 3, 0, BoosterStarStep6First, RESUMES(0xd697, 0xd69c, 0xd6a1, 0xd6b2, 0xd6b7,
        0xd6bc) },
    { 0x85d6c2, 3, 0, BoosterStarStep6Second, RESUMES(0xd6d9, 0xd6de, 0xd6e3, 0xd6f4, 0xd6f9,
        0xd6fe) },
    { 0x85d704, 3, 0, BoosterStarStep6Third, RESUMES(0xd70f, 0xd720, 0xd725, 0xd72a, 0xd72f) },
    { 0x85d735, 3, 0, BoosterStarStep6Fourth, RESUMES(0xd740, 0xd751, 0xd756, 0xd75b, 0xd760,
        0xd765) },
    { 0x85d76b, 0, 0, BoosterStarsStep7, NULL },
    { 0x85d780, 3, 0, BoosterStarStep7First, RESUMES(0xd797, 0xd79c, 0xd7a1, 0xd7b2, 0xd7b7,
        0xd7bc) },
    { 0x85d7c2, 3, 0, BoosterStarStep7Second, RESUMES(0xd7d9, 0xd7de, 0xd7e3, 0xd7e8, 0xd7f9,
        0xd7fe) },
    { 0x85d804, 3, 0, BoosterStarStep7Third, RESUMES(0xd80f, 0xd820, 0xd825, 0xd82a, 0xd82f,
        0xd834) },
    { 0x85d83a, 3, 0, BoosterStarStep7Fourth, RESUMES(0xd845, 0xd856, 0xd85b, 0xd860, 0xd865) },
    { 0x85d86b, 0, 0, BoosterStarsStep8, NULL },
    { 0x85d880, 3, 0, BoosterStarStep8First, RESUMES(0xd897, 0xd89c, 0xd8a1, 0xd8b2, 0xd8b7,
        0xd8bc) },
    { 0x85d8c2, 3, 0, BoosterStarStep8Second, RESUMES(0xd8d9, 0xd8de, 0xd8e3, 0xd8e8, 0xd8ed,
        0xd8fe, 0xd903) },
    { 0x85d909, 3, 0, BoosterStarStep8Third, RESUMES(0xd914, 0xd925, 0xd92a, 0xd92f, 0xd934,
        0xd939) },
    { 0x85d93f, 3, 0, BoosterStarStep8Fourth, RESUMES(0xd94a, 0xd95b, 0xd960, 0xd965, 0xd96a,
        0xd96f, 0xd974) },
    { 0x85d97a, 0, 0, BoosterStarsStep9, NULL },
    { 0x85d98f, 3, 0, BoosterStarStep9First, RESUMES(0xd9a6, 0xd9ab, 0xd9b0, 0xd9b5, 0xd9c6,
        0xd9cb) },
    { 0x85d9d1, 3, 0, BoosterStarStep9Second, RESUMES(0xd9e8, 0xd9ed, 0xd9f2, 0xd9f7, 0xda08,
        0xda0d) },
    { 0x85da13, 3, 0, BoosterStarStep9Third, RESUMES(0xda1e, 0xda2f, 0xda34, 0xda39, 0xda3e,
        0xda43) },
    { 0x85da49, 3, 0, BoosterStarStep9Fourth, RESUMES(0xda54, 0xda65, 0xda6a, 0xda6f, 0xda74,
        0xda79) },
    { 0x85da7f, 0, 0, BoosterStarsStep10, NULL },
    { 0x85da94, 3, 0, BoosterStarStep10First, RESUMES(0xdaab, 0xdab0, 0xdab5, 0xdac6, 0xdacb,
        0xdad0) },
    { 0x85dad6, 3, 0, BoosterStarStep10Second, RESUMES(0xdaed, 0xdaf2, 0xdaf7, 0xdafc, 0xdb0d,
        0xdb12) },
    { 0x85db18, 3, 0, BoosterStarStep10Third, RESUMES(0xdb23, 0xdb34, 0xdb39, 0xdb3e, 0xdb43,
        0xdb48) },
    { 0x85db4e, 3, 0, BoosterStarStep10Fourth, RESUMES(0xdb59, 0xdb6a, 0xdb6f, 0xdb74, 0xdb79,
        0xdb7e) },
    { 0x85db84, 0, 0, BoosterStarsStep11, NULL },
    { 0x85db99, 3, 0, BoosterStarStep11First, RESUMES(0xdbb0, 0xdbb5, 0xdbba, 0xdbbf, 0xdbd0,
        0xdbd5) },
    { 0x85dbdb, 3, 0, BoosterStarStep11Second, RESUMES(0xdbf2, 0xdbf7, 0xdbfc, 0xdc01, 0xdc12,
        0xdc17) },
    { 0x85dc1d, 3, 0, BoosterStarStep11Third, RESUMES(0xdc28, 0xdc39, 0xdc3e, 0xdc43, 0xdc48,
        0xdc4d) },
    { 0x85dc53, 3, 0, BoosterStarStep11Fourth, RESUMES(0xdc5e, 0xdc6f, 0xdc74, 0xdc79, 0xdc7e) },
    { 0x85dc84, 0, 0, BoosterStarsStep12, NULL },
    { 0x85dc99, 3, 0, BoosterStarStep12First, RESUMES(0xdcb0, 0xdcb5, 0xdcba, 0xdcbf, 0xdcd0,
        0xdcd5) },
    { 0x85dcdb, 3, 0, BoosterStarStep12Second, RESUMES(0xdcf2, 0xdcf7, 0xdcfc, 0xdd01, 0xdd12,
        0xdd17) },
    { 0x85dd1d, 3, 0, BoosterStarStep12Third, RESUMES(0xdd28, 0xdd39, 0xdd3e, 0xdd43, 0xdd48,
        0xdd4d) },
    { 0x85dd53, 3, 0, BoosterStarStep12Fourth, RESUMES(0xdd5e, 0xdd6f, 0xdd74, 0xdd79, 0xdd7e,
        0xdd83) },
    { 0x85dd89, 0, 0, BoosterStarsStep13, NULL },
    { 0x85dd9e, 3, 0, BoosterStarStep13First, RESUMES(0xddb5, 0xddba, 0xddbf, 0xddc4, 0xddd5,
        0xddda) },
    { 0x85dde0, 3, 0, BoosterStarStep13Second, RESUMES(0xddf7, 0xddfc, 0xde01, 0xde12, 0xde17,
        0xde1c) },
    { 0x85de22, 3, 0, BoosterStarStep13Third, RESUMES(0xde2d, 0xde3e, 0xde43, 0xde48, 0xde4d,
        0xde52) },
    { 0x85de58, 3, 0, BoosterStarStep13Fourth, RESUMES(0xde63, 0xde74, 0xde79, 0xde7e, 0xde83,
        0xde88) },
    { 0x85de8e, 0, 0, BoosterStarsStep14, NULL },
    { 0x85dea3, 3, 0, BoosterStarStep14First, RESUMES(0xdeba, 0xdebf, 0xdec4, 0xdec9, 0xdeda,
        0xdedf) },
    { 0x85dee5, 3, 0, BoosterStarStep14Second, RESUMES(0xdefc, 0xdf01, 0xdf06, 0xdf0b, 0xdf1c,
        0xdf21) },
    { 0x85df27, 3, 0, BoosterStarStep14Third, RESUMES(0xdf32, 0xdf43, 0xdf48, 0xdf4d, 0xdf52,
        0xdf57) },
    { 0x85df5d, 3, 0, BoosterStarStep14Fourth, RESUMES(0xdf68, 0xdf79, 0xdf7e, 0xdf83, 0xdf88,
        0xdf8d) },
    { 0x85df93, 0, 0, BoosterStarsStep15, NULL },
    { 0x85dfa8, 3, 0, BoosterStarStep15First, RESUMES(0xdfbf, 0xdfc4, 0xdfc9, 0xdfce, 0xdfdf,
        0xdfe4) },
    { 0x85dfea, 3, 0, BoosterStarStep15Second, RESUMES(0xe001, 0xe006, 0xe00b, 0xe01c, 0xe021) },
    { 0x85e027, 3, 0, BoosterStarStep15Third, RESUMES(0xe032, 0xe043, 0xe048, 0xe04d, 0xe052) },
    { 0x85e058, 3, 0, BoosterStarStep15Fourth, RESUMES(0xe063, 0xe074, 0xe079, 0xe07e, 0xe083,
        0xe088) },
};
const unsigned kdc_warp_and_booster_effects_routine_count =
    sizeof(kdc_warp_and_booster_effects_routines) /
    sizeof(kdc_warp_and_booster_effects_routines[0]);
