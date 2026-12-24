/* Effects where a ball hits something, water or ice, $85:8D07-$85:90AC.
 *
 * A star flashes where the ball hits a wall or the other ball. Only one star runs at a time:
 * IMPACT_STAR_REPEATS is negative while none does. A second hit asks the running star for
 * another round instead of starting its own. The water effects are chosen by the ball's kind
 * of impact and vertical speed, from a flat skip to a high column. The last two tasks belong
 * to the wheel on ice.
 *
 * TASK_PLAYER is the player word (0 or 2) of a ball that hit something, TASK_WORD_B that of
 * a ball in the water.
 *
 * docs/shot-effects.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BALL_SPRITE_X = 0x091e, BALL_SPRITE_Y = 0x093e, TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c,
    TASK_PLAYER = 0x551c, TASK_LAYOUTS = 0x5e1c, IMPACT_STAR_REPEATS = 0x6940,
    FLOOR_STATE = 0x69d8, PLAYER_EFFECT = 0xd85a, WALL_HIT_STAR_X = 0x858d92,
    WALL_HIT_STAR_Y = 0x858da2, IMPACT_STAR_X = 0x858e1a, IMPACT_STAR_Y = 0x858e3a,

    /* Values. */
    EFFECT_WHEEL = 6, TASK_IMPACT_STAR = 0x30, TASK_WATER_COLUMN = 0x3a,
    LAYOUTS_IMPACT_STAR = 0x94c3, LAYOUTS_WATER = 0x94db, LAYOUTS_ICE = 0x951f,
    LAYOUTS_ICE_SECOND = 0x9525,
};

static RecompReturn ImpactStarPlace(CpuState *cpu);
static RecompReturn WaterSplashTask(CpuState *cpu);

/* $85:8D07: Task $2E, the two balls hit each other at the task's place. Start the impact
 * star there with the drawing order of TASK_PLAYER, or ask a running star for one more
 * round, and end. */
static RecompReturn BallsClashStarTask(CpuState *cpu) {
    /* One more than the repeats; 0 means that no star runs. */
    LdaAbs(cpu, 0x8d07, IMPACT_STAR_REPEATS);
    IncA(cpu, 0x8d0a);
    if (!Beq(cpu, 0x8d0b)) {
        /* A star runs: want one repeat, unless one is wanted already. */
        CmpImm(cpu, 0x8d0d, 2);
        if (!Beq(cpu, 0x8d10)) StaAbs(cpu, 0x8d12, IMPACT_STAR_REPEATS);
        LdyDp(cpu, 0x8d15, DP_TASK);
        JmpLong(cpu, 0x8d17, 0x80);
        return KdcHleTaskFree(cpu);
    }
    /* No star runs: start one at this place, without repeats. */
    StaAbs(cpu, 0x8d1b, IMPACT_STAR_REPEATS);
    LdaAbsY(cpu, 0x8d1e, TASK_PLAYER);
    Pha(cpu, 0x8d21);
    LdxAbsY(cpu, 0x8d22, TASK_X);
    LdaAbsY(cpu, 0x8d25, TASK_Y);
    Tay(cpu, 0x8d28);
    LdaImm(cpu, 0x8d29, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0x8d2c, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    Pla(cpu, 0x8d30);
    StaAbsY(cpu, 0x8d31, TASK_PLAYER);
    LdyDp(cpu, 0x8d34, DP_TASK);
    JmpLong(cpu, 0x8d36, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:8D3A: Task $2F, the ball of TASK_PLAYER hits a wall. TASK_WORD_B = the side in eighths
 * of a circle, times two; it picks the offset from the ball. Start the impact star there, or
 * ask a running star for one more round, and end. */
static RecompReturn WallHitStarTask(CpuState *cpu) {
    /* The same choice as for two balls. */
    LdaAbs(cpu, 0x8d3a, IMPACT_STAR_REPEATS);
    IncA(cpu, 0x8d3d);
    if (!Beq(cpu, 0x8d3e)) {
        CmpImm(cpu, 0x8d40, 2);
        if (!Beq(cpu, 0x8d43)) StaAbs(cpu, 0x8d45, IMPACT_STAR_REPEATS);
        LdyDp(cpu, 0x8d48, DP_TASK);
        JmpLong(cpu, 0x8d4a, 0x80);
        return KdcHleTaskFree(cpu);
    }
    StaAbs(cpu, 0x8d4e, IMPACT_STAR_REPEATS);
    /* The place is on the side of the ball that touched the wall. */
    LdxAbsY(cpu, 0x8d51, TASK_PLAYER);
    LdaAbsX(cpu, 0x8d54, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8d57, TASK_X);
    LdaAbsX(cpu, 0x8d5a, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8d5d, TASK_Y);
    LdaAbsY(cpu, 0x8d60, TASK_WORD_B);
    LdaWordTable(cpu, 0x8d63, WALL_HIT_STAR_Y);
    AddAbsY(cpu, 0x8d69, TASK_Y);
    StaAbsY(cpu, 0x8d6d, TASK_Y);
    LdaLongX(cpu, 0x8d70, WALL_HIT_STAR_X);
    AddAbsY(cpu, 0x8d74, TASK_X);
    Tax(cpu, 0x8d78);
    LdaAbsY(cpu, 0x8d79, TASK_PLAYER);
    Pha(cpu, 0x8d7c);
    LdaAbsY(cpu, 0x8d7d, TASK_Y);
    Tay(cpu, 0x8d80);
    LdaImm(cpu, 0x8d81, TASK_IMPACT_STAR);
    GUEST_CALL(JslGuest(cpu, 0x8d84, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    Pla(cpu, 0x8d88);
    StaAbsY(cpu, 0x8d89, TASK_PLAYER);
    LdyDp(cpu, 0x8d8c, DP_TASK);
    JmpLong(cpu, 0x8d8e, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:8DB2: Task $30, the star of a hit: two pictures of 2 frames, once more at a place
 * nearby as long as IMPACT_STAR_REPEATS does not become negative. TASK_WORD_B and
 * TASK_WORD_A keep the place of the hit. */
static RecompReturn ImpactStarTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Remember the place of the hit; repeats are scattered around it. */
    LdxAbsY(cpu, 0x8db2, TASK_PLAYER);
    LdaAbsX(cpu, 0x8db5, BALL_BUCKET);
    StaAbsY(cpu, 0x8db8, TASK_SPRITE_BUCKET);
    LdaAbsY(cpu, 0x8dbb, TASK_X);
    StaAbsY(cpu, 0x8dbe, TASK_WORD_B);
    LdaAbsY(cpu, 0x8dc1, TASK_Y);
    StaAbsY(cpu, 0x8dc4, TASK_WORD_A);
    do {
        GUEST_CALL(JsrBody(cpu, 0x8dc7, ImpactStarPlace));
        /* Two pictures of 2 frames. */
        SetAbsY(cpu, 0x8dca, TASK_LAYOUTS, LAYOUTS_IMPACT_STAR);
        SetAbsY(cpu, 0x8dd0, TASK_ANIMATION, 1);
        SLEEP(0x8dd6, 1);
        SetAbsY(cpu, 0x8ddd, TASK_ANIMATION, 0);
        SLEEP(0x8de3, 1);
        /* Below 0: this star is over, and the next hit may start a new one. */
        DecAbs(cpu, 0x8dea, IMPACT_STAR_REPEATS);
    } while (Bpl(cpu, 0x8ded));
    LdyDp(cpu, 0x8def, DP_TASK);
    JmpLong(cpu, 0x8df1, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8DF5: Y = the star. If another round is still wanted, move the star to one of 16
 * random places around the hit. On the last or only round it stays where it is. */
static RecompReturn ImpactStarPlace(CpuState *cpu) {
    LdaAbs(cpu, 0x8df5, IMPACT_STAR_REPEATS);
    if (!Beq(cpu, 0x8df8)) {
        GUEST_CALL(JslGuest(cpu, 0x8dfa, 0x8087dd));   /* KdcHleRandom */
        AndImm(cpu, 0x8dfe, 0xf);
        LdaWordTable(cpu, 0x8e01, IMPACT_STAR_X);
        AddAbsY(cpu, 0x8e07, TASK_WORD_B);
        StaAbsY(cpu, 0x8e0b, TASK_X);
        LdaLongX(cpu, 0x8e0e, IMPACT_STAR_Y);
        AddAbsY(cpu, 0x8e12, TASK_WORD_A);
        StaAbsY(cpu, 0x8e16, TASK_Y);
    }
    return Rts(cpu, 0x8e19);
}

/* $85:8E5A: Task $35, the ball of TASK_WORD_B skips on the water at a low height: two
 * pictures one bucket behind the ball, 11 frames. */
static RecompReturn WaterSkipLowTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbsY(cpu, 0x8e5a, TASK_WORD_B);
    LdaAbsX(cpu, 0x8e5d, BALL_BUCKET);
    IncA(cpu, 0x8e60);
    StaAbsY(cpu, 0x8e61, TASK_SPRITE_BUCKET);
    /* At the ball; the splash does not follow it. */
    LdaAbsX(cpu, 0x8e64, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8e67, TASK_X);
    LdaAbsX(cpu, 0x8e6a, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8e6d, TASK_Y);
    SetAbsY(cpu, 0x8e70, TASK_LAYOUTS, LAYOUTS_WATER);
    /* The flat splash, then the last ring. */
    SetAbsY(cpu, 0x8e76, TASK_ANIMATION, 5);
    SLEEP(0x8e7c, 5);
    SetAbsY(cpu, 0x8e83, TASK_ANIMATION, 3);
    SLEEP(0x8e89, 4);
    LdyDp(cpu, 0x8e90, DP_TASK);
    JmpLong(cpu, 0x8e92, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8E96: Task $36, the ball of TASK_WORD_B skips on the water at a greater height: three
 * pictures. The splash starts in the ball's bucket and moves behind it after 3 frames. */
static RecompReturn WaterSkipHighTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbsY(cpu, 0x8e96, TASK_WORD_B);
    LdaAbsX(cpu, 0x8e99, BALL_BUCKET);
    StaAbsY(cpu, 0x8e9c, TASK_SPRITE_BUCKET);
    /* At the ball; the splash does not follow it. */
    LdaAbsX(cpu, 0x8e9f, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8ea2, TASK_X);
    LdaAbsX(cpu, 0x8ea5, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8ea8, TASK_Y);
    SetAbsY(cpu, 0x8eab, TASK_LAYOUTS, LAYOUTS_WATER);
    SetAbsY(cpu, 0x8eb1, TASK_ANIMATION, 4);
    SLEEP(0x8eb7, 2);
    /* Behind the ball from now on. */
    IncTask(cpu, 0x8ebe, TASK_SPRITE_BUCKET);
    SLEEP(0x8ec2, 2);
    IncTask(cpu, 0x8ec9, TASK_ANIMATION);
    SLEEP(0x8ecd, 4);
    /* The last ring. */
    SetAbsY(cpu, 0x8ed4, TASK_ANIMATION, 3);
    SLEEP(0x8eda, 4);
    LdyDp(cpu, 0x8ee1, DP_TASK);
    JmpLong(cpu, 0x8ee3, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8EE7: Task $37, the ball of TASK_WORD_B falls into the water slowly: three pictures. */
static RecompReturn WaterSplashSmallTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbsY(cpu, 0x8ee7, TASK_WORD_B);
    LdaAbsX(cpu, 0x8eea, BALL_BUCKET);
    StaAbsY(cpu, 0x8eed, TASK_SPRITE_BUCKET);
    /* At the ball; the splash does not follow it. */
    LdaAbsX(cpu, 0x8ef0, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8ef3, TASK_X);
    LdaAbsX(cpu, 0x8ef6, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8ef9, TASK_Y);
    SetAbsY(cpu, 0x8efc, TASK_LAYOUTS, LAYOUTS_WATER);
    SetAbsY(cpu, 0x8f02, TASK_ANIMATION, 0);
    SLEEP(0x8f08, 5);
    IncTask(cpu, 0x8f0f, TASK_ANIMATION);
    SLEEP(0x8f13, 4);
    /* The last ring, without the tallest picture. */
    SetAbsY(cpu, 0x8f1a, TASK_ANIMATION, 3);
    SLEEP(0x8f20, 4);
    LdyDp(cpu, 0x8f27, DP_TASK);
    JmpLong(cpu, 0x8f29, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8F2D: Task $39, the ball of TASK_WORD_B falls into the water fast: create the column
 * (task $3A) for the same ball and go on as the middle splash. */
static RecompReturn WaterSplashBigTask(CpuState *cpu) {
    LdaImm(cpu, 0x8f2d, TASK_WATER_COLUMN);
    GUEST_CALL(JslGuest(cpu, 0x8f30, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    /* The column belongs to the same player. */
    LdxDp(cpu, 0x8f34, DP_TASK);
    LdaAbsX(cpu, 0x8f36, TASK_WORD_B);
    StaAbsY(cpu, 0x8f39, TASK_WORD_B);
    Txy(cpu, 0x8f3c);
    return WaterSplashTask(cpu);
}

/* $85:8F3D: Task $38, the ball of TASK_WORD_B falls into the water at a middle speed: four
 * pictures. Also the second half of the big splash. */
static RecompReturn WaterSplashTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbsY(cpu, 0x8f3d, TASK_WORD_B);
    LdaAbsX(cpu, 0x8f40, BALL_BUCKET);
    StaAbsY(cpu, 0x8f43, TASK_SPRITE_BUCKET);
    /* At the ball; the splash does not follow it. */
    LdaAbsX(cpu, 0x8f46, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8f49, TASK_X);
    LdaAbsX(cpu, 0x8f4c, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8f4f, TASK_Y);
    SetAbsY(cpu, 0x8f52, TASK_LAYOUTS, LAYOUTS_WATER);
    /* Pictures 0 to 3. */
    SetAbsY(cpu, 0x8f58, TASK_ANIMATION, 0);
    SLEEP(0x8f5e, 5);
    IncTask(cpu, 0x8f65, TASK_ANIMATION);
    SLEEP(0x8f69, 4);
    IncTask(cpu, 0x8f70, TASK_ANIMATION);
    SLEEP(0x8f74, 4);
    IncTask(cpu, 0x8f7b, TASK_ANIMATION);
    SLEEP(0x8f7f, 4);
    LdyDp(cpu, 0x8f86, DP_TASK);
    JmpLong(cpu, 0x8f88, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8F8C: Task $3A, the high column of water of a big splash at the ball of TASK_WORD_B:
 * seven pictures. */
static RecompReturn WaterColumnTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbsY(cpu, 0x8f8c, TASK_WORD_B);
    LdaAbsX(cpu, 0x8f8f, BALL_BUCKET);
    StaAbsY(cpu, 0x8f92, TASK_SPRITE_BUCKET);
    /* At the ball; the column does not follow it. */
    LdaAbsX(cpu, 0x8f95, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8f98, TASK_X);
    LdaAbsX(cpu, 0x8f9b, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8f9e, TASK_Y);
    SetAbsY(cpu, 0x8fa1, TASK_LAYOUTS, LAYOUTS_WATER);
    /* Pictures 6 to 12. */
    SetAbsY(cpu, 0x8fa7, TASK_ANIMATION, 6);
    SLEEP(0x8fad, 2);
    IncTask(cpu, 0x8fb4, TASK_ANIMATION);
    SLEEP(0x8fb8, 4);
    IncTask(cpu, 0x8fbf, TASK_ANIMATION);
    SLEEP(0x8fc3, 4);
    IncTask(cpu, 0x8fca, TASK_ANIMATION);
    SLEEP(0x8fce, 4);
    IncTask(cpu, 0x8fd5, TASK_ANIMATION);
    SLEEP(0x8fd9, 4);
    IncTask(cpu, 0x8fe0, TASK_ANIMATION);
    SLEEP(0x8fe4, 4);
    IncTask(cpu, 0x8feb, TASK_ANIMATION);
    SLEEP(0x8fef, 4);
    LdyDp(cpu, 0x8ff6, DP_TASK);
    JmpLong(cpu, 0x8ff8, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8FFC: Task $41, the wheel lands on ice: three pictures of 2 frames where the ball is.
 * The layouts depend on the player. */
static RecompReturn WheelIceLandingTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x8ffc, LAYOUTS_ICE);
    LdxAbs(cpu, 0x8fff, PLAYER_WORD);
    if (!Beq(cpu, 0x9002)) LdaImm(cpu, 0x9004, LAYOUTS_ICE_SECOND);
    StaAbsY(cpu, 0x9007, TASK_LAYOUTS);
    /* At the ball, in its drawing order. */
    LdaAbsX(cpu, 0x900a, BALL_SPRITE_X);
    StaAbsY(cpu, 0x900d, TASK_X);
    LdaAbsX(cpu, 0x9010, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x9013, TASK_Y);
    LdaAbsX(cpu, 0x9016, BALL_BUCKET);
    StaAbsY(cpu, 0x9019, TASK_SPRITE_BUCKET);
    /* Three pictures of 2 frames. */
    SetAbsY(cpu, 0x901c, TASK_ANIMATION, 0);
    SLEEP(0x9022, 1);
    IncTask(cpu, 0x9029, TASK_ANIMATION);
    SLEEP(0x902d, 1);
    IncTask(cpu, 0x9034, TASK_ANIMATION);
    SLEEP(0x9038, 1);
    LdyDp(cpu, 0x903f, DP_TASK);
    JmpLong(cpu, 0x9041, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:9045: Task $42, the wheel runs on ice: the three pictures of the landing, over and
 * over, until the update ends it. */
static RecompReturn WheelIceTrailTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x9045, LAYOUTS_ICE);
    LdxAbs(cpu, 0x9048, PLAYER_WORD);
    if (!Beq(cpu, 0x904b)) LdaImm(cpu, 0x904d, LAYOUTS_ICE_SECOND);
    StaAbsY(cpu, 0x9050, TASK_LAYOUTS);
    SetTaskUpdate(cpu, 0x9053, 0x859084);   /* WheelIceTrailUpdate */
    for (;;) {
        SetAbsY(cpu, 0x905f, TASK_ANIMATION, 0);
        SLEEP(0x9065, 1);
        IncTask(cpu, 0x906c, TASK_ANIMATION);
        SLEEP(0x9070, 1);
        IncTask(cpu, 0x9077, TASK_ANIMATION);
        SLEEP(0x907b, 1);
        Bra(cpu, 0x9082);
    }
    }
}

/* $85:9084: Update of the trail: follow the ball, and end when it is no longer a wheel or no
 * longer on ice. */
static RecompReturn WheelIceTrailUpdate(CpuState *cpu) {
    LdxAbs(cpu, 0x9084, PLAYER_WORD);
    LdaAbsX(cpu, 0x9087, PLAYER_EFFECT);
    CmpImm(cpu, 0x908a, EFFECT_WHEEL);
    if (!Bne(cpu, 0x908d)) {
        /* Zero: the ball left the ice. */
        LdaAbs(cpu, 0x908f, FLOOR_STATE);
        if (Bne(cpu, 0x9092)) goto at_909a;
    }
    LdyDp(cpu, 0x9094, DP_TASK);
    JmpLong(cpu, 0x9096, 0x80);
    return KdcHleTaskFree(cpu);
at_909a:
    /* Follow the ball. */
    LdaAbsX(cpu, 0x909a, BALL_SPRITE_X);
    StaAbsY(cpu, 0x909d, TASK_X);
    LdaAbsX(cpu, 0x90a0, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x90a3, TASK_Y);
    LdaAbsX(cpu, 0x90a6, BALL_BUCKET);
    StaAbsY(cpu, 0x90a9, TASK_SPRITE_BUCKET);
    return Rtl(cpu, 0x90ac);
}

const KdcRoutine kdc_impact_effects_routines[] = {
    { 0x858d07, 3, 0, BallsClashStarTask, NULL },
    { 0x858d3a, 3, 0, WallHitStarTask, NULL },
    { 0x858db2, 3, 0, ImpactStarTask, RESUMES(0x8ddd, 0x8dea) },
    { 0x858df5, 2, 0, ImpactStarPlace, NULL },
    { 0x858e5a, 3, 0, WaterSkipLowTask, RESUMES(0x8e83, 0x8e90) },
    { 0x858e96, 3, 0, WaterSkipHighTask, RESUMES(0x8ebe, 0x8ec9, 0x8ed4, 0x8ee1) },
    { 0x858ee7, 3, 0, WaterSplashSmallTask, RESUMES(0x8f0f, 0x8f1a, 0x8f27) },
    { 0x858f2d, 3, 0, WaterSplashBigTask, NULL },
    { 0x858f3d, 3, 0, WaterSplashTask, RESUMES(0x8f65, 0x8f70, 0x8f7b, 0x8f86) },
    { 0x858f8c, 3, 0, WaterColumnTask, RESUMES(0x8fb4, 0x8fbf, 0x8fca, 0x8fd5, 0x8fe0, 0x8feb,
        0x8ff6) },
    { 0x858ffc, 3, 0, WheelIceLandingTask, RESUMES(0x9029, 0x9034, 0x903f) },
    { 0x859045, 0, 0, WheelIceTrailTask, RESUMES(0x906c, 0x9077, 0x9082) },
    { 0x859084, 3, 0, WheelIceTrailUpdate, NULL },
};
const unsigned kdc_impact_effects_routine_count =
    sizeof(kdc_impact_effects_routines) / sizeof(kdc_impact_effects_routines[0]);
