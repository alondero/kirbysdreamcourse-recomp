/* Effects at a ball that uses an ability or has just been hurt, $85:8000-$85:8CC6.
 *
 * Small animated tasks: dust, smoke, flames, a tornado, freeze rays, stars, sparks, sand,
 * and the ball that pops up again after it was run flat. The shot code creates them with a
 * position and one or two arguments. TASK_PLAYER is the player word (0 or 2) of the ball
 * they belong to; tasks that only exist during a shot use PLAYER_WORD, the player whose turn
 * it is.
 *
 * Most of them copy the ball's place on the screen (BALL_SPRITE_X and BALL_SPRITE_Y) and its
 * drawing order (BALL_BUCKET) every frame, and end by themselves: PLAYER_EFFECT no longer
 * names their ability, the ball stopped (PLAYER_STOPPED), or the shot is over because the
 * ball was lost (PLAYER_MISSES). While the ball is hidden or warping they pause. Random
 * places come from tables of 16 offsets for x and y.
 *
 * docs/shot-effects.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BALL_SPRITE_X = 0x091e, BALL_SPRITE_Y = 0x093e, TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c,
    TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c, TASK_PLAYER = 0x551c, TASK_LAYOUTS = 0x5e1c,
    TASK_LOOPS = 0x631c, SAND_CLOUD_ENDS = 0x693e, PLAYER_HIDDEN = 0x6a3e, WARPING = 0x6a48,
    PLAYER_IMAGE = 0xd75e, PLAYER_MISSES = 0xd76c, FLAT_STEP = 0xd77e, PLAYER_STOPPED = 0xd842,
    PLAYER_2_STOPPED = 0xd844, PLAYER_EFFECT = 0xd85a, PLAYER_FELL_OUT = 0xd876,
    PLAYER_AIRBORNE = 0xd8a6, PLAYER_FLOOR = 0xd8de, PLAYER_SINKING = 0xd956,
    PLAYER_LAYER = 0xd95e, PLAYER_PRIORITY = 0xd962, HIT_WALL = 0xda50, HIT_EDGE = 0xda52,
    LANDING_DUST_Y = 0x858085, LANDING_DUST_X = 0x8580a5, COOL_DOWN_COLORS = 0x858183,
    BALL_SMOKE_Y = 0x8582e7, BALL_SMOKE_X = 0x858307, TORNADO_LAYOUTS = 0x858437,
    JUMP_STAR_Y = 0x858651, JUMP_STAR_X = 0x858671, JUMP_STAR_VELOCITY = 0x858691,
    SPARK_RING_LAYOUTS = 0x85880a, SPARK_SCATTER_Y = 0x8588ac, SPARK_SCATTER_X = 0x8588cc,
    SPARK_BIT_LAYOUTS = 0x858946, SAND_SPLASH_X = 0x858b8e, SAND_SPLASH_Y = 0x858bae,
    FLAT_BALL_UPLOADS = 0x858ccb, ROUND_BALL_UPLOADS = 0x858ccf,

    /* Values. */
    EFFECT_FIREBALL = 3, PALETTE_BALL = 3, FLOOR_SAND = 4, PALETTE_BALL_SECOND = 4,
    EFFECT_TORNADO = 5, POSE_FLAT = 6, TASK_SMOKE_PUFF = 0x1f, TASK_SPARK_BIT = 0x27,
    TASK_SAND_PUFF = 0x2d, SOUND_POP_UP_LANDS = 0x3b, SOUND_POP_UP = 0x44,
    LAYOUTS_FREEZE_RAY = 0x93ab, LAYOUTS_FLAME = 0x93e9, LAYOUTS_FLAME_SECOND = 0x9411,
    LAYOUTS_SMOKE = 0x942d, LAYOUTS_LANDING_DUST = 0x9475, LAYOUTS_JUMP_STAR = 0x9485,
    LAYOUTS_SAND = 0x94b7, SPARK_SETS = 0xc86e, SPARK_END_SETS = 0xc8a6,
    SPARK_END_SETS_SECOND = 0xc8de, NO_PICTURE = 0xffff,
};

static RecompReturn LandingDustPlace(CpuState *cpu);
static RecompReturn BallCoolDownStep(CpuState *cpu);
static RecompReturn BallSmokePlace(CpuState *cpu);
static RecompReturn FireballFlameBucket(CpuState *cpu);
static RecompReturn JumpStarPlace(CpuState *cpu);
static RecompReturn SparkColorsStep(CpuState *cpu);
static RecompReturn SandPuffUpdate(CpuState *cpu);
static RecompReturn SandCloudEnd(CpuState *cpu);
static RecompReturn SandPuffRun(CpuState *cpu);
static RecompReturn SandSplashPlace(CpuState *cpu);

/* $85:8000: Task $1C, a stone ball lands: four rounds of two dust clouds at random places
 * near the ball of TASK_PLAYER. One task draws both clouds in turn. TASK_WORD_B and
 * TASK_WORD_A keep the place of the first, TASK_WORD_C and TASK_WORD_D that of the second. */
static RecompReturn LandingDustTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8000, TASK_LAYOUTS, LAYOUTS_LANDING_DUST);
    SetAbsY(cpu, 0x8006, TASK_LOOPS, 4);
    for (;;) {
        /* The first cloud starts, 3 frames. */
        GUEST_CALL(JsrBody(cpu, 0x800c, LandingDustPlace));
        StaAbsY(cpu, 0x800f, TASK_WORD_B);
        StaAbsY(cpu, 0x8012, TASK_X);
        LdaAbsY(cpu, 0x8015, TASK_Y);
        StaAbsY(cpu, 0x8018, TASK_WORD_A);
        SetAbsY(cpu, 0x801b, TASK_ANIMATION, 0);
        SLEEP(0x8021, 2);
        /* The second cloud starts somewhere else. */
        GUEST_CALL(JsrBody(cpu, 0x8028, LandingDustPlace));
        StaAbsY(cpu, 0x802b, TASK_WORD_C);
        StaAbsY(cpu, 0x802e, TASK_X);
        LdaAbsY(cpu, 0x8031, TASK_Y);
        StaAbsY(cpu, 0x8034, TASK_WORD_D);
        SetAbsY(cpu, 0x8037, TASK_ANIMATION, 0);
        SLEEP(0x803d, 2);
        /* The first cloud again, at its own place, with its last picture. */
        LdaAbsY(cpu, 0x8044, TASK_WORD_B);
        StaAbsY(cpu, 0x8047, TASK_X);
        LdaAbsY(cpu, 0x804a, TASK_WORD_A);
        StaAbsY(cpu, 0x804d, TASK_Y);
        SetAbsY(cpu, 0x8050, TASK_ANIMATION, 2);
        SLEEP(0x8056, 2);
        /* The second cloud, likewise. */
        LdaAbsY(cpu, 0x805d, TASK_WORD_C);
        StaAbsY(cpu, 0x8060, TASK_X);
        LdaAbsY(cpu, 0x8063, TASK_WORD_D);
        StaAbsY(cpu, 0x8066, TASK_Y);
        SetAbsY(cpu, 0x8069, TASK_ANIMATION, 1);
        SLEEP(0x806f, 2);
        DecTask(cpu, 0x8076, TASK_LOOPS);
        if (Beq(cpu, 0x807a)) break;
        JmpAbs(cpu, 0x807c);
    }
    LdyDp(cpu, 0x807f, DP_TASK);
    JmpLong(cpu, 0x8081, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:80C5: Y = the task. Take the drawing order of its ball and choose one of 16 places
 * near it. Sets TASK_Y; returns A = x, which the caller stores. */
static RecompReturn LandingDustPlace(CpuState *cpu) {
    LdaAbsY(cpu, 0x80c5, TASK_PLAYER);
    Tax(cpu, 0x80c8);
    LdaAbsX(cpu, 0x80c9, BALL_BUCKET);
    StaAbsY(cpu, 0x80cc, TASK_SPRITE_BUCKET);
    LdaAbsX(cpu, 0x80cf, BALL_SPRITE_X);
    StaDp(cpu, 0x80d2, 0x02);
    LdaAbsX(cpu, 0x80d4, BALL_SPRITE_Y);
    StaDp(cpu, 0x80d7, 0x00);
    GUEST_CALL(JslGuest(cpu, 0x80d9, 0x8087dd));   /* KdcHleRandom */
    AndImm(cpu, 0x80dd, 0xf);
    LdaWordTable(cpu, 0x80e0, LANDING_DUST_Y);
    AddDp(cpu, 0x80e6, 0x00);
    StaAbsY(cpu, 0x80e9, TASK_Y);
    LdaLongX(cpu, 0x80ec, LANDING_DUST_X);
    AddDp(cpu, 0x80f0, 0x02);
    return Rts(cpu, 0x80f3);
}

/* $85:80F4: Task $1D, after a fireball or a landing in lava or on a shock floor: the ball's
 * colors go back to normal in six steps, the first 30 frames long and the others 4.
 * TASK_WORD_B = player word. Draws nothing. */
static RecompReturn BallCoolDownTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x80f4, 0x85815f);   /* BallCoolDownUpdate */
    SetAbsY(cpu, 0x8100, TASK_WORD_A, 0);
    LdaAbsY(cpu, 0x8106, TASK_WORD_B);
    AslA(cpu, 0x8109);
    AslA(cpu, 0x810a);
    AslA(cpu, 0x810b);
    StaAbsY(cpu, 0x810c, TASK_WORD_C);
    /* The hottest colors stay for 30 frames. */
    GUEST_CALL(JsrBody(cpu, 0x810f, BallCoolDownStep));
    IncAbsX(cpu, 0x8112, TASK_WORD_A);
    SLEEP(0x8115, 29);
    /* Then five steps of 4 frames. */
    SetAbsY(cpu, 0x811c, TASK_LOOPS, 5);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0x8122, BallCoolDownStep));
        IncAbsX(cpu, 0x8125, TASK_WORD_A);
        SLEEP(0x8128, 3);
        DecTask(cpu, 0x812f, TASK_LOOPS);
        if (Beq(cpu, 0x8133)) break;
        JmpAbs(cpu, 0x8135);
    }
    LdyDp(cpu, 0x8138, DP_TASK);
    JmpLong(cpu, 0x813a, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:813E: Y = the task. Copy six colors for step TASK_WORD_A into the palette of the
 * player TASK_WORD_B. The colors start at $82 for the first player and $92 for the second;
 * TASK_WORD_C is 0 or 16. Returns X = Y = the task. */
static RecompReturn BallCoolDownStep(CpuState *cpu) {
    LdaAbsY(cpu, 0x813e, TASK_WORD_A);
    AslA(cpu, 0x8141);
    AslA(cpu, 0x8142);
    AddAbsY(cpu, 0x8143, TASK_WORD_B);
    Tax(cpu, 0x8147);
    LdaLongX(cpu, 0x8148, COOL_DOWN_COLORS);
    Tax(cpu, 0x814c);
    LdaAbsY(cpu, 0x814d, TASK_WORD_C);
    OraImm(cpu, 0x8150, 0x82);
    Tay(cpu, 0x8153);
    LdaImm(cpu, 0x8154, 0xc);
    GUEST_CALL(JslGuest(cpu, 0x8157, 0x8090c8));   /* KdcHlePaletteCopy */
    LdyDp(cpu, 0x815b, DP_TASK);
    Tyx(cpu, 0x815d);
    return Rts(cpu, 0x815e);
}

/* $85:815F: Update of the cooling ball: when the shot is over, load the ball's palette at
 * once and end. Pause while the ball warps. */
static RecompReturn BallCoolDownUpdate(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbsY(cpu, 0x815f, TASK_WORD_B);
    LdaAbsX(cpu, 0x8162, PLAYER_MISSES);
    if (!Beq(cpu, 0x8165)) {
        /* Player word to palette number: 3 or 4. */
        Txa(cpu, 0x8167);
        LsrA(cpu, 0x8168);
        AddImm(cpu, 0x8169, 3);
        JSL_AWAY(0x816d, 0x80d2fe);   /* PaletteLoad */
        LdyDp(cpu, 0x8171, DP_TASK);
        JmpLong(cpu, 0x8173, 0x80);
        return KdcHleTaskFree(cpu);
    }
    LdaAbs(cpu, 0x8177, WARPING);
    if (!Beq(cpu, 0x817a)) {
        LdyDp(cpu, 0x817c, DP_TASK);
        GUEST_CALL(JslBody(cpu, 0x817e, 0x82, PausedTaskPush));
    }
    return Rtl(cpu, 0x8182);
    }
}

/* $85:819B: Task $1E, smoke from the ball of TASK_PLAYER: single puffs (task $1F) at random
 * places in four phases, each with longer gaps than the last. TASK_WORD_B = frames left in
 * the phase, TASK_WORD_A = frames between two puffs. */
static RecompReturn BallSmokeTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x819b, 0x85821d);   /* BallSmokeUpdate */
    /* Dense smoke for 22 frames. The shared loop returns through SetTaskReturn. */
    SetAbsY(cpu, 0x81a7, TASK_WORD_B, 0x16);
    SetAbsY(cpu, 0x81ad, TASK_WORD_A, 2);
    SetTaskReturn(cpu, 0x81b3, 0x8581c3);
    JmpLong(cpu, 0x81bf, 0x85);
    goto at_8237;
    /* A little thinner. */
case 0x81c3:
    SetAbsY(cpu, 0x81c3, TASK_WORD_B, 9);
    SetAbsY(cpu, 0x81c9, TASK_WORD_A, 3);
    SetTaskReturn(cpu, 0x81cf, 0x8581df);
    JmpLong(cpu, 0x81db, 0x85);
    goto at_8237;
    /* Thinner still. */
case 0x81df:
    SetAbsY(cpu, 0x81df, TASK_WORD_B, 4);
    SetAbsY(cpu, 0x81e5, TASK_WORD_A, 4);
    SetTaskReturn(cpu, 0x81eb, 0x8581fb);
    JmpLong(cpu, 0x81f7, 0x85);
    goto at_8237;
    /* The last puffs. */
case 0x81fb:
    SetAbsY(cpu, 0x81fb, TASK_WORD_B, 5);
    SetAbsY(cpu, 0x8201, TASK_WORD_A, 5);
    SetTaskReturn(cpu, 0x8207, 0x858217);
    JmpLong(cpu, 0x8213, 0x85);
    goto at_8237;
case 0x8217:
    LdyDp(cpu, 0x8217, DP_TASK);
    JmpLong(cpu, 0x8219, 0x80);
    return KdcHleTaskFree(cpu);
    do {
    at_8237:
        /* Shared loop: one puff, wait TASK_WORD_A frames, until TASK_WORD_B is used up. */
        LdaAbsY(cpu, 0x8237, TASK_PLAYER);
        Pha(cpu, 0x823a);
        GUEST_CALL(JsrBody(cpu, 0x823b, BallSmokePlace));
        LdaAbsY(cpu, 0x823e, TASK_X);
        Tax(cpu, 0x8241);
        LdaAbsY(cpu, 0x8242, TASK_Y);
        Tay(cpu, 0x8245);
        LdaImm(cpu, 0x8246, TASK_SMOKE_PUFF);
        GUEST_CALL(JslGuest(cpu, 0x8249, 0x80e4f2));   /* KdcHleTaskCreateWorld */
        Pla(cpu, 0x824d);
        StaAbsY(cpu, 0x824e, TASK_PLAYER);
        /* The new task is Y; go back to this one. */
        LdyDp(cpu, 0x8251, DP_TASK);
        LdaAbsY(cpu, 0x8253, TASK_WORD_A);
        JSL_AWAY(0x8256, 0x80e445);   /* TaskSleep */
        LdaAbsY(cpu, 0x825a, TASK_WORD_B);
        SubAbsY(cpu, 0x825d, TASK_WORD_A);
        StaAbsY(cpu, 0x8261, TASK_WORD_B);
    } while (Bpl(cpu, 0x8264));
    /* The phase is over; go on where the task asked to. */
    LdaAbsY(cpu, 0x8266, 0x641c);
    StaDp(cpu, 0x8269, 0xde);
    LdaAbsY(cpu, 0x826b, 0x649c);
    StaDp(cpu, 0x826e, 0xe0);
    return JmlAway(cpu, 0x8270, 0x1ede);
    }
}

/* $85:821D: Update of the smoke: end when the shot of TASK_PLAYER is over, pause while the
 * ball warps. */
static RecompReturn BallSmokeUpdate(CpuState *cpu) {
    LdxAbsY(cpu, 0x821d, TASK_PLAYER);
    LdaAbsX(cpu, 0x8220, PLAYER_MISSES);
    if (!Beq(cpu, 0x8223)) {
        LdyDp(cpu, 0x8225, DP_TASK);
        JmpLong(cpu, 0x8227, 0x80);
        return KdcHleTaskFree(cpu);
    }
    LdaAbs(cpu, 0x822b, WARPING);
    if (!Beq(cpu, 0x822e)) {
        LdyDp(cpu, 0x8230, DP_TASK);
        GUEST_CALL(JslBody(cpu, 0x8232, 0x82, PausedTaskPush));
    }
    return Rtl(cpu, 0x8236);
}

/* $85:8273: Task $1F, one puff of smoke in the drawing order of the ball of TASK_PLAYER.
 * Four pictures of 2 frames, then it ends. */
static RecompReturn SmokePuffTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8273, TASK_LAYOUTS, LAYOUTS_SMOKE);
    LdaAbsY(cpu, 0x8279, TASK_PLAYER);
    Tax(cpu, 0x827c);
    LdaAbsX(cpu, 0x827d, BALL_BUCKET);
    StaAbsY(cpu, 0x8280, TASK_SPRITE_BUCKET);
    SetAbsY(cpu, 0x8283, TASK_ANIMATION, 0);
    SLEEP(0x8289, 1);
    IncTask(cpu, 0x8290, TASK_ANIMATION);
    SLEEP(0x8294, 1);
    IncTask(cpu, 0x829b, TASK_ANIMATION);
    SLEEP(0x829f, 1);
    IncTask(cpu, 0x82a6, TASK_ANIMATION);
    SLEEP(0x82aa, 1);
    LdyDp(cpu, 0x82b1, DP_TASK);
    JmpLong(cpu, 0x82b3, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:82B7: Y = the smoke task. Put TASK_X and TASK_Y at one of 16 random places over the
 * ball of TASK_PLAYER. */
static RecompReturn BallSmokePlace(CpuState *cpu) {
    LdaAbsY(cpu, 0x82b7, TASK_PLAYER);
    Tax(cpu, 0x82ba);
    LdaAbsX(cpu, 0x82bb, BALL_SPRITE_X);
    StaDp(cpu, 0x82be, 0x02);
    LdaAbsX(cpu, 0x82c0, BALL_SPRITE_Y);
    SubImm(cpu, 0x82c3, 6);
    StaDp(cpu, 0x82c7, 0x00);
    GUEST_CALL(JslGuest(cpu, 0x82c9, 0x8087dd));   /* KdcHleRandom */
    AndImm(cpu, 0x82cd, 0xf);
    LdaWordTable(cpu, 0x82d0, BALL_SMOKE_Y);
    AddDp(cpu, 0x82d6, 0x00);
    StaAbsY(cpu, 0x82d9, TASK_Y);
    LdaLongX(cpu, 0x82dc, BALL_SMOKE_X);
    AddDp(cpu, 0x82e0, 0x02);
    StaAbsY(cpu, 0x82e3, TASK_X);
    return Rts(cpu, 0x82e6);
}

/* $85:8327: Task $20, one of the flames that trail a fireball. TASK_WORD_B = frames before
 * it starts, so that the flames alternate. Shows four pictures where the ball was when the
 * round began, is gone for 2 frames, and starts again. */
static RecompReturn FireballFlameTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8327, TASK_ANIMATION, NO_PICTURE);
    GUEST_CALL(JsrBody(cpu, 0x832d, FireballFlameBucket));
    LdaAbsY(cpu, 0x8330, TASK_WORD_B);
    JSL_AWAY(0x8333, 0x80e445);   /* TaskSleep */
    /* The delay is over: end and hide with the ball from now on. */
    SetTaskUpdate(cpu, 0x8337, 0x8583cc);   /* FireballFlameUpdate */
    SetTaskDraw(cpu, 0x8343, 0x8583e3);   /* FireballFlameDraw */
    LdaImm(cpu, 0x834f, LAYOUTS_FLAME);
    LdxAbs(cpu, 0x8352, TURN);
    if (!Beq(cpu, 0x8355)) LdaImm(cpu, 0x8357, LAYOUTS_FLAME_SECOND);
    StaAbsY(cpu, 0x835a, TASK_LAYOUTS);
    for (;;) {
        /* A new round starts at the place the ball has now. */
        LdxAbs(cpu, 0x835d, PLAYER_WORD);
        LdaAbsX(cpu, 0x8360, BALL_SPRITE_X);
        StaAbsY(cpu, 0x8363, TASK_X);
        LdaAbsX(cpu, 0x8366, BALL_SPRITE_Y);
        StaAbsY(cpu, 0x8369, TASK_Y);
        SetAbsY(cpu, 0x836c, TASK_ANIMATION, 0);
        SLEEP(0x8372, 1);
        IncTask(cpu, 0x8379, TASK_ANIMATION);
        SLEEP(0x837d, 1);
        IncTask(cpu, 0x8384, TASK_ANIMATION);
        SLEEP(0x8388, 1);
        IncTask(cpu, 0x838f, TASK_ANIMATION);
        SLEEP(0x8393, 1);
        /* A gap before the next round. */
        SetAbsY(cpu, 0x839a, TASK_ANIMATION, NO_PICTURE);
        SLEEP(0x83a0, 1);
        Bra(cpu, 0x83a7);
    }
    }
}

/* $85:83A9: Y = the flame. Draw it just behind the ball, or in the same bucket when the
 * shot's heading is 90 to 179 degrees. Bucket 9 is not raised. */
static RecompReturn FireballFlameBucket(CpuState *cpu) {
    LdxAbs(cpu, 0x83a9, PLAYER_WORD);
    LdaAbsX(cpu, 0x83ac, BALL_BUCKET);
    StaAbsY(cpu, 0x83af, TASK_SPRITE_BUCKET);
    /* Between 90 and 179 degrees, keep the ball's own bucket. */
    LdaAbs(cpu, 0x83b2, STORED_REST_SOURCE);
    CmpImm(cpu, 0x83b5, 0x5a);
    if (!Bmi(cpu, 0x83b8)) {
        CmpImm(cpu, 0x83ba, 0xb4);
        if (Bmi(cpu, 0x83bd)) return Rts(cpu, 0x83cb);
    }
    LdaAbsY(cpu, 0x83bf, TASK_SPRITE_BUCKET);
    CmpImm(cpu, 0x83c2, 9);
    if (!Beq(cpu, 0x83c5)) {
        IncA(cpu, 0x83c7);
        StaAbsY(cpu, 0x83c8, TASK_SPRITE_BUCKET);
    }
    return Rts(cpu, 0x83cb);
}

/* $85:83CC: Update of a flame: end when the ball is no longer a fireball or the shot is
 * over. */
static RecompReturn FireballFlameUpdate(CpuState *cpu) {
    LdxAbs(cpu, 0x83cc, PLAYER_WORD);
    LdaAbsX(cpu, 0x83cf, PLAYER_EFFECT);
    CmpImm(cpu, 0x83d2, EFFECT_FIREBALL);
    if (!Bne(cpu, 0x83d5)) {
        LdaAbsX(cpu, 0x83d7, PLAYER_MISSES);
        if (Beq(cpu, 0x83da)) return Rtl(cpu, 0x83e2);
    }
    LdyDp(cpu, 0x83dc, DP_TASK);
    JmpLong(cpu, 0x83de, 0x80);
    return KdcHleTaskFree(cpu);
    return Rtl(cpu, 0x83e2);
}

/* $85:83E3: Draw callback of a flame: nothing while the ball is hidden. */
static RecompReturn FireballFlameDraw(CpuState *cpu) {
    LdxAbs(cpu, 0x83e3, PLAYER_WORD);
    LdaAbsX(cpu, 0x83e6, PLAYER_HIDDEN);
    if (!Bne(cpu, 0x83e9)) {
        GUEST_CALL(JslGuest(cpu, 0x83eb, 0x80e55a));   /* KdcHleSpriteDrawWorld */
    }
    return Rtl(cpu, 0x83ef);
}

/* $85:83F0: Task $21, the tornado around the ball. TASK_WORD_B = player word, which also
 * picks the layouts. Repeats four pictures until the update ends it. */
static RecompReturn TornadoTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0x83f0, TASK_WORD_B);
    Tax(cpu, 0x83f3);
    LdaLongX(cpu, 0x83f4, TORNADO_LAYOUTS);
    StaAbsY(cpu, 0x83f8, TASK_LAYOUTS);
    SetTaskUpdate(cpu, 0x83fb, 0x85843b);   /* TornadoUpdate */
    for (;;) {
        SetAbsY(cpu, 0x8407, TASK_ANIMATION, 0);
        SLEEP(0x840d, 3);
        IncTask(cpu, 0x8414, TASK_ANIMATION);
        SLEEP(0x8418, 3);
        IncTask(cpu, 0x841f, TASK_ANIMATION);
        SLEEP(0x8423, 3);
        IncTask(cpu, 0x842a, TASK_ANIMATION);
        SLEEP(0x842e, 3);
        Bra(cpu, 0x8435);
    }
    }
}

/* $85:843B: Update of the tornado: stay on the ball, pause while it is hidden, and end when
 * the tornado is over, the ball stopped or the shot is over. */
static RecompReturn TornadoUpdate(CpuState *cpu) {
    LdxAbsY(cpu, 0x843b, TASK_WORD_B);
    LdaAbsX(cpu, 0x843e, PLAYER_HIDDEN);
    if (!Beq(cpu, 0x8441)) {
        JmpLong(cpu, 0x8443, 0x82);
        return PausedTaskPush(cpu);
    }
    /* Follow the ball. */
    LdaAbsX(cpu, 0x8447, BALL_SPRITE_X);
    StaAbsY(cpu, 0x844a, TASK_X);
    LdaAbsX(cpu, 0x844d, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8450, TASK_Y);
    LdaAbsX(cpu, 0x8453, BALL_BUCKET);
    StaAbsY(cpu, 0x8456, TASK_SPRITE_BUCKET);
    /* Go on as long as this is still a tornado in motion. */
    LdaAbsX(cpu, 0x8459, PLAYER_EFFECT);
    CmpImm(cpu, 0x845c, EFFECT_TORNADO);
    if (!Bne(cpu, 0x845f)) {
        LdaAbsX(cpu, 0x8461, PLAYER_STOPPED);
        OraAbsX(cpu, 0x8464, PLAYER_MISSES);
        if (Beq(cpu, 0x8467)) return Rtl(cpu, 0x846f);
    }
    LdyDp(cpu, 0x8469, DP_TASK);
    JmpLong(cpu, 0x846b, 0x80);
    return KdcHleTaskFree(cpu);
    return Rtl(cpu, 0x846f);
}

/* $85:8470: Task $22, the sand that a tornado whirls up. TASK_WORD_B = player word. Waits
 * without a picture until the ball rolls on sand, then runs TornadoSandUpdate until the ball
 * leaves the sand. */
static RecompReturn TornadoSandTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0x8470, TASK_WORD_B);
    Tax(cpu, 0x8473);
    LdaLongX(cpu, 0x8474, TORNADO_LAYOUTS);
    StaAbsY(cpu, 0x8478, TASK_LAYOUTS);
    for (;;) {
        SetAbsY(cpu, 0x847b, TASK_ANIMATION, NO_PICTURE);
        for (;;) {
            /* Wait, invisible, until the ball is on the ground and the ground is sand. */
            SLEEP(0x8481, 0);
            LdxAbsY(cpu, 0x8488, TASK_WORD_B);
            LdaAbsX(cpu, 0x848b, PLAYER_STOPPED);
            OraAbsX(cpu, 0x848e, PLAYER_MISSES);
            if (Bne(cpu, 0x8491)) {
                LdyDp(cpu, 0x84d7, DP_TASK);
                JmpLong(cpu, 0x84d9, 0x80);
                return KdcHleTaskFree(cpu);
            }
            LdaAbsX(cpu, 0x8493, PLAYER_AIRBORNE);
            if (!Bne(cpu, 0x8496)) {
                LdaAbsX(cpu, 0x8498, PLAYER_FLOOR);
                CmpImm(cpu, 0x849b, FLOOR_SAND);
                if (!Bne(cpu, 0x849e)) break;
            }
        }
        /* On sand: start the whirl with its first picture. */
        SetAbsY(cpu, 0x84a0, TASK_WORD_A, 1);
        SetAbsY(cpu, 0x84a6, TASK_WORD_C, 0xffff);
        SetTaskUpdate(cpu, 0x84ac, 0x8584dd);   /* TornadoSandUpdate */
        do {
            SLEEP(0x84b8, 0);
            LdxAbsY(cpu, 0x84bf, TASK_WORD_B);
            LdaAbsX(cpu, 0x84c2, PLAYER_MISSES);
            if (Bne(cpu, 0x84c5)) {
                LdyDp(cpu, 0x84d7, DP_TASK);
                JmpLong(cpu, 0x84d9, 0x80);
                return KdcHleTaskFree(cpu);
            }
            LdaAbsX(cpu, 0x84c7, PLAYER_FLOOR);
            CmpImm(cpu, 0x84ca, FLOOR_SAND);
        } while (Beq(cpu, 0x84cd));
        /* Off the sand: stop the update and wait again. */
        SetAbsY(cpu, 0x84cf, TASK_CALLBACK_PC, 0);
        Bra(cpu, 0x84d5);
    }
    LdyDp(cpu, 0x84d7, DP_TASK);
    JmpLong(cpu, 0x84d9, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:84DD: Update while the tornado is on sand: pictures 4 to 7 in turn, 4 frames each, on
 * the ball and one bucket behind it. Ends the task when the ball stops. TASK_WORD_A counts
 * the frames, TASK_WORD_C the pictures. */
static RecompReturn TornadoSandUpdate(CpuState *cpu) {
    DecTask(cpu, 0x84dd, TASK_WORD_A);
    if (!Bne(cpu, 0x84e1)) {
        LdaAbsY(cpu, 0x84e3, TASK_WORD_C);
        IncA(cpu, 0x84e6);
        AndImm(cpu, 0x84e7, 3);
        StaAbsY(cpu, 0x84ea, TASK_WORD_C);
        AddImm(cpu, 0x84ed, 4);
        StaAbsY(cpu, 0x84f1, TASK_ANIMATION);
        SetAbsY(cpu, 0x84f4, TASK_WORD_A, 4);
    }
    /* Follow the ball, one bucket behind it. */
    LdaAbsY(cpu, 0x84fa, TASK_WORD_B);
    Tax(cpu, 0x84fd);
    LdaAbsX(cpu, 0x84fe, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8501, TASK_X);
    LdaAbsX(cpu, 0x8504, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8507, TASK_Y);
    LdaAbsX(cpu, 0x850a, BALL_BUCKET);
    IncA(cpu, 0x850d);
    StaAbsY(cpu, 0x850e, TASK_SPRITE_BUCKET);
    LdaAbsX(cpu, 0x8511, PLAYER_STOPPED);
    if (!Beq(cpu, 0x8514)) {
        LdyDp(cpu, 0x8516, DP_TASK);
        JmpLong(cpu, 0x8518, 0x80);
        return KdcHleTaskFree(cpu);
    }
    return Rtl(cpu, 0x851c);
}

/* $85:851D: Task $1B, the cold rays around a freezing ball. Repeats five pictures; the
 * second player's are 5 to 9. */
static RecompReturn FreezeRayTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x851d, TASK_LAYOUTS, LAYOUTS_FREEZE_RAY);
    SetTaskUpdate(cpu, 0x8523, 0x85857c);   /* FreezeRayUpdate */
    LdaImm(cpu, 0x852f, 0);
    LdxAbs(cpu, 0x8532, TURN);
    if (!Beq(cpu, 0x8535)) LdaImm(cpu, 0x8537, 5);
    StaAbsY(cpu, 0x853a, TASK_ANIMATION);
    for (;;) {
        SLEEP(0x853d, 1);
        IncTask(cpu, 0x8544, TASK_ANIMATION);
        SLEEP(0x8548, 1);
        IncTask(cpu, 0x854f, TASK_ANIMATION);
        SLEEP(0x8553, 1);
        IncTask(cpu, 0x855a, TASK_ANIMATION);
        SLEEP(0x855e, 1);
        IncTask(cpu, 0x8565, TASK_ANIMATION);
        SLEEP(0x8569, 1);
        /* Back to the first of the five pictures. */
        LdaAbsY(cpu, 0x8570, TASK_ANIMATION);
        SubImm(cpu, 0x8573, 4);
        StaAbsY(cpu, 0x8577, TASK_ANIMATION);
        Bra(cpu, 0x857a);
    }
    }
}

/* $85:857C: Update of the rays: stay on the ball and pause while it is hidden. Ends when the
 * ball sinks into the cup, or when the shot is over; then the ball's palette is loaded
 * again. */
static RecompReturn FreezeRayUpdate(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0x857c, PLAYER_WORD);
    LdaAbsX(cpu, 0x857f, PLAYER_HIDDEN);
    if (!Beq(cpu, 0x8582)) {
        JmpLong(cpu, 0x8584, 0x82);
        return JumpAway(cpu, 0x82ac94);
    }
    /* Follow the ball. */
    LdaAbsX(cpu, 0x8588, BALL_BUCKET);
    StaAbsY(cpu, 0x858b, TASK_SPRITE_BUCKET);
    LdaAbsX(cpu, 0x858e, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8591, TASK_X);
    LdaAbsX(cpu, 0x8594, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8597, TASK_Y);
    /* In the cup the rays just end; for a lost ball the palette is restored too. */
    LdaAbsX(cpu, 0x859a, PLAYER_SINKING);
    if (!Bne(cpu, 0x859d)) {
        LdaAbsX(cpu, 0x859f, PLAYER_MISSES);
        if (Beq(cpu, 0x85a2)) return Rtl(cpu, 0x85ae);
        JSL_AWAY(0x85a4, 0x80c958);   /* TurnBallPaletteLoad */
    }
    LdyDp(cpu, 0x85a8, DP_TASK);
    JmpLong(cpu, 0x85aa, 0x80);
    return KdcHleTaskFree(cpu);
    return Rtl(cpu, 0x85ae);
    }
}

/* $85:85AF: Task $23, a star left behind by a high jump. TASK_WORD_B = frames before it
 * appears, TASK_PLAYER = the ball. It falls one pixel a frame through three pictures and
 * ends. */
static RecompReturn JumpStarTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x85af, TASK_ANIMATION, NO_PICTURE);
    LdaAbsY(cpu, 0x85b5, TASK_WORD_B);
    JSL_AWAY(0x85b8, 0x80e445);   /* TaskSleep */
    GUEST_CALL(JsrBody(cpu, 0x85bc, JumpStarPlace));
    /* Fall one pixel a frame. */
    SetAbsY(cpu, 0x85bf, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x85c5, TASK_VELOCITY_Y, 1);
    SetAbsY(cpu, 0x85cb, TASK_LAYOUTS, LAYOUTS_JUMP_STAR);
    SetAbsY(cpu, 0x85d1, TASK_ANIMATION, 2);
    SLEEP(0x85d7, 3);
    DecTask(cpu, 0x85de, TASK_ANIMATION);
    SLEEP(0x85e2, 3);
    DecTask(cpu, 0x85e9, TASK_ANIMATION);
    SLEEP(0x85ed, 3);
    LdyDp(cpu, 0x85f4, DP_TASK);
    JmpLong(cpu, 0x85f6, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:85FA: Y = the star. Put it at one of 16 random places by the ball, and give it a
 * velocity in x that depends on the direction the ball faces. */
static RecompReturn JumpStarPlace(CpuState *cpu) {
    LdaAbsY(cpu, 0x85fa, TASK_PLAYER);
    Pha(cpu, 0x85fd);
    Tax(cpu, 0x85fe);
    LdaAbsX(cpu, 0x85ff, BALL_BUCKET);
    StaAbsY(cpu, 0x8602, TASK_SPRITE_BUCKET);
    /* The low byte of the table value is the fraction and the high byte, with its sign, the
     * whole pixels. */
    LdaAbsX(cpu, 0x8605, PLAYER_IMAGE);
    LdaWordTable(cpu, 0x8608, JUMP_STAR_VELOCITY);
    Tax(cpu, 0x860e);
    AndImm(cpu, 0x860f, 0xff);
    Xba(cpu, 0x8612);
    StaAbsY(cpu, 0x8613, TASK_VELOCITY_X_FRACTION);
    Txa(cpu, 0x8616);
    AndImm(cpu, 0x8617, 0xff00);
    if (!Bpl(cpu, 0x861a)) OraImm(cpu, 0x861c, 0xff);
    Xba(cpu, 0x861f);
    StaAbsY(cpu, 0x8620, TASK_VELOCITY_X);
    /* A random place a little below the ball's middle. */
    Pla(cpu, 0x8623);
    Tax(cpu, 0x8624);
    LdaAbsX(cpu, 0x8625, BALL_SPRITE_X);
    StaDp(cpu, 0x8628, 0x02);
    LdaAbsX(cpu, 0x862a, BALL_SPRITE_Y);
    AddImm(cpu, 0x862d, 3);
    StaDp(cpu, 0x8631, 0x00);
    GUEST_CALL(JslGuest(cpu, 0x8633, 0x8087dd));   /* KdcHleRandom */
    AndImm(cpu, 0x8637, 0xf);
    LdaWordTable(cpu, 0x863a, JUMP_STAR_Y);
    AddDp(cpu, 0x8640, 0x00);
    StaAbsY(cpu, 0x8643, TASK_Y);
    LdaLongX(cpu, 0x8646, JUMP_STAR_X);
    AddDp(cpu, 0x864a, 0x02);
    StaAbsY(cpu, 0x864d, TASK_X);
    return Rts(cpu, 0x8650);
}

/* $85:86B1: Task $24, the colors of a ball that uses the spark ability. Seven colors of the
 * ball cycle through four sets. When both balls have stopped, eight steps through a second
 * group of sets follow, then the normal palette is loaded. TASK_WORD_A = set, TASK_WORD_C =
 * first color, TASK_WORD_D = address of the sets, TASK_PLAYER = frames left of the set. */
static RecompReturn SparkColorsTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x86b1, TASK_WORD_A, 0);
    IncA(cpu, 0x86b7);
    StaAbsY(cpu, 0x86b8, TASK_PLAYER);
    /* First color: $82 for the first player, $92 for the second. */
    LdxImm(cpu, 0x86bb, 0x82);
    LdaAbs(cpu, 0x86be, TURN);
    if (!Beq(cpu, 0x86c1)) LdxImm(cpu, 0x86c3, 0x92);
    Txa(cpu, 0x86c6);
    StaAbsY(cpu, 0x86c7, TASK_WORD_C);
    SetAbsY(cpu, 0x86ca, TASK_WORD_D, SPARK_SETS);
    SetTaskUpdate(cpu, 0x86d0, 0x858739);   /* SparkColorsUpdate */
    do {
        /* The update does the colors until both balls have stopped. */
        SLEEP(0x86dc, 0);
        LdxAbs(cpu, 0x86e3, PLAYER_WORD);
        LdaAbsX(cpu, 0x86e6, PLAYER_MISSES);
        if (Bne(cpu, 0x86e9)) goto at_8724;
        LdaAbs(cpu, 0x86eb, PLAYER_STOPPED);
        AndAbs(cpu, 0x86ee, PLAYER_2_STOPPED);
    } while (Beq(cpu, 0x86f1));
    /* Now the task does it itself: eight steps through the sets that lead back. */
    SetAbsY(cpu, 0x86f3, TASK_CALLBACK_PC, 0);
    SetAbsY(cpu, 0x86f9, TASK_WORD_A, 0);
    IncA(cpu, 0x86ff);
    StaAbsY(cpu, 0x8700, TASK_PLAYER);
    LdxImm(cpu, 0x8703, SPARK_END_SETS);
    LdaAbs(cpu, 0x8706, TURN);
    if (!Beq(cpu, 0x8709)) LdxImm(cpu, 0x870b, SPARK_END_SETS_SECOND);
    Txa(cpu, 0x870e);
    StaAbsY(cpu, 0x870f, TASK_WORD_D);
    SetAbsY(cpu, 0x8712, TASK_LOOPS, 8);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0x8718, SparkColorsStep));
        DecTask(cpu, 0x871b, TASK_LOOPS);
        if (Beq(cpu, 0x871f)) break;
        JmpAbs(cpu, 0x8721);
    }
at_8724:
    /* The normal colors of the ball. */
    LdaImm(cpu, 0x8724, PALETTE_BALL);
    LdxAbs(cpu, 0x8727, TURN);
    if (!Beq(cpu, 0x872a)) LdaImm(cpu, 0x872c, PALETTE_BALL_SECOND);
    JSL_AWAY(0x872f, 0x80d2fe);   /* PaletteLoad */
    LdyDp(cpu, 0x8733, DP_TASK);
    JmpLong(cpu, 0x8735, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8739: Update of the spark colors: one step, or the normal palette and the end when the
 * shot is over. */
static RecompReturn SparkColorsUpdate(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0x8739, PLAYER_WORD);
    LdaAbsX(cpu, 0x873c, PLAYER_MISSES);
    if (!Beq(cpu, 0x873f)) {
        JSL_AWAY(0x8741, 0x80c958);   /* TurnBallPaletteLoad */
        LdyDp(cpu, 0x8745, DP_TASK);
        LdyDp(cpu, 0x8747, DP_TASK);
        JmpLong(cpu, 0x8749, 0x80);
        return KdcHleTaskFree(cpu);
    }
    GUEST_CALL(JsrBody(cpu, 0x874d, SparkColorsStep));
    return Rtl(cpu, 0x8750);
    }
}

/* $85:8751: Y = the task. Every other frame, copy the next set of seven colors to the ball's
 * palette. A set is 14 bytes long. */
static RecompReturn SparkColorsStep(CpuState *cpu) {
    DecTask(cpu, 0x8751, TASK_PLAYER);
    if (!Bne(cpu, 0x8755)) {
        /* The next set stays for 2 frames. */
        SetAbsY(cpu, 0x8757, TASK_PLAYER, 2);
        LdaAbsY(cpu, 0x875d, TASK_WORD_A);
        OraImm(cpu, 0x8760, 0xe00);
        StaLong(cpu, 0x8763, WRMPYA);
        LdaAbsY(cpu, 0x8767, TASK_WORD_D);
        Tax(cpu, 0x876a);
        LdaAbsY(cpu, 0x876b, TASK_WORD_C);
        Tay(cpu, 0x876e);
        Txa(cpu, 0x876f);
        AddLong(cpu, 0x8770, RDMPYL);
        Tax(cpu, 0x8775);
        /* Seven colors from the set that the multiplier found. */
        LdaImm(cpu, 0x8776, 0xe);
        GUEST_CALL(JslGuest(cpu, 0x8779, 0x8090c8));   /* KdcHlePaletteCopy */
        LdyDp(cpu, 0x877d, DP_TASK);
        LdaAbsY(cpu, 0x877f, TASK_WORD_A);
        IncA(cpu, 0x8782);
        AndImm(cpu, 0x8783, 3);
        StaAbsY(cpu, 0x8786, TASK_WORD_A);
    }
    return Rts(cpu, 0x8789);
}

/* $85:878A: Task $25, the sparks around the ball. Repeats eight pictures of 2 frames; the
 * layouts depend on the player. */
static RecompReturn SparkRingTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x878a, 0x85880e);   /* SparkRingUpdate */
    SetTaskDraw(cpu, 0x8796, 0x85883f);   /* SparkRingDraw */
    LdxAbs(cpu, 0x87a2, PLAYER_WORD);
    LdaLongX(cpu, 0x87a5, SPARK_RING_LAYOUTS);
    StaAbsY(cpu, 0x87a9, TASK_LAYOUTS);
    for (;;) {
        /* Pictures 1 to 7, then 0. */
        SetAbsY(cpu, 0x87ac, TASK_ANIMATION, 1);
        SLEEP(0x87b2, 1);
        IncTask(cpu, 0x87b9, TASK_ANIMATION);
        SLEEP(0x87bd, 1);
        IncTask(cpu, 0x87c4, TASK_ANIMATION);
        SLEEP(0x87c8, 1);
        IncTask(cpu, 0x87cf, TASK_ANIMATION);
        SLEEP(0x87d3, 1);
        IncTask(cpu, 0x87da, TASK_ANIMATION);
        SLEEP(0x87de, 1);
        IncTask(cpu, 0x87e5, TASK_ANIMATION);
        SLEEP(0x87e9, 1);
        IncTask(cpu, 0x87f0, TASK_ANIMATION);
        SLEEP(0x87f4, 1);
        SetAbsY(cpu, 0x87fb, TASK_ANIMATION, 0);
        SLEEP(0x8801, 1);
        Bra(cpu, 0x8808);
    }
    }
}

/* $85:880E: Update of the sparks: stay 6 pixels above the ball's place. Ends when both balls
 * stopped, the ball sinks into the cup or the shot is over. */
static RecompReturn SparkRingUpdate(CpuState *cpu) {
    LdxAbs(cpu, 0x880e, PLAYER_WORD);
    LdaAbs(cpu, 0x8811, PLAYER_STOPPED);
    AndAbs(cpu, 0x8814, PLAYER_2_STOPPED);
    OraAbsX(cpu, 0x8817, PLAYER_SINKING);
    OraAbsX(cpu, 0x881a, PLAYER_MISSES);
    if (!Bne(cpu, 0x881d)) {
        LdxAbs(cpu, 0x881f, PLAYER_WORD);
        LdaAbsX(cpu, 0x8822, BALL_BUCKET);
        StaAbsY(cpu, 0x8825, TASK_SPRITE_BUCKET);
        LdaAbsX(cpu, 0x8828, BALL_SPRITE_X);
        StaAbsY(cpu, 0x882b, TASK_X);
        LdaAbsX(cpu, 0x882e, BALL_SPRITE_Y);
        SubImm(cpu, 0x8831, 6);
        StaAbsY(cpu, 0x8835, TASK_Y);
        return Rtl(cpu, 0x8838);
    }
    LdyDp(cpu, 0x8839, DP_TASK);
    JmpLong(cpu, 0x883b, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:883F: Draw callback of the sparks: nothing while the ball is hidden. While $ECE9 is
 * set (the intro runs) the place counts as a screen position, otherwise as one on the
 * course. */
static RecompReturn SparkRingDraw(CpuState *cpu) {
    LdxAbs(cpu, 0x883f, PLAYER_WORD);
    LdaAbsX(cpu, 0x8842, PLAYER_HIDDEN);
    if (!Bne(cpu, 0x8845)) {
        LdaAbs(cpu, 0x8847, 0xece9);
        if (!Beq(cpu, 0x884a)) {
            JmpLong(cpu, 0x884c, 0x80);
            return KdcHleSpriteDrawScreenCull(cpu);
        }
        GUEST_CALL(JslGuest(cpu, 0x8850, 0x80e55a));   /* KdcHleSpriteDrawWorld */
    }
    return Rtl(cpu, 0x8854);
}

/* $85:8855: Task $26: every 8 frames, throw four little sparks (task $27) at random places
 * around the ball. */
static RecompReturn SparkScatterTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x8855, 0x8588ec);   /* SparkScatterUpdate */
    for (;;) {
        SetAbsY(cpu, 0x8861, TASK_LOOPS, 4);
        for (;;) {
            /* One of 16 offsets from the ball. */
            GUEST_CALL(JslGuest(cpu, 0x8867, 0x8087dd));   /* KdcHleRandom */
            AndImm(cpu, 0x886b, 0xf);
            LdaWordTable(cpu, 0x886e, SPARK_SCATTER_Y);
            StaDp(cpu, 0x8874, 0xbe);
            LdaLongX(cpu, 0x8876, SPARK_SCATTER_X);
            StaDp(cpu, 0x887a, 0xbc);
            /* Place of the ball plus the offset. */
            LdxAbs(cpu, 0x887c, PLAYER_WORD);
            LdaAbsX(cpu, 0x887f, BALL_SPRITE_Y);
            SubImm(cpu, 0x8882, 6);
            AddDp(cpu, 0x8886, 0xbe);
            Tay(cpu, 0x8889);
            LdaAbsX(cpu, 0x888a, BALL_SPRITE_X);
            AddDp(cpu, 0x888d, 0xbc);
            Tax(cpu, 0x8890);
            LdaImm(cpu, 0x8891, TASK_SPARK_BIT);
            GUEST_CALL(JslGuest(cpu, 0x8894, 0x80e4f2));   /* KdcHleTaskCreateWorld */
            LdyDp(cpu, 0x8898, DP_TASK);
            DecTask(cpu, 0x889a, TASK_LOOPS);
            if (Beq(cpu, 0x889e)) break;
            JmpAbs(cpu, 0x88a0);
        }
        /* Eight frames to the next four. */
        SLEEP(0x88a3, 7);
        Bra(cpu, 0x88aa);
    }
    }
}

/* $85:88EC: Update of the scattered sparks, shared with a task in bank $86: pause while the
 * ball is hidden. Ends when both balls stopped, the ball sinks into the cup or the shot is
 * over. */
static RecompReturn SparkScatterUpdate(CpuState *cpu) {
    LdxAbs(cpu, 0x88ec, PLAYER_WORD);
    LdaAbsX(cpu, 0x88ef, PLAYER_HIDDEN);
    if (!Beq(cpu, 0x88f2)) {
        JmpLong(cpu, 0x88f4, 0x82);
        return PausedTaskPush(cpu);
    }
    LdaAbs(cpu, 0x88f8, PLAYER_STOPPED);
    AndAbs(cpu, 0x88fb, PLAYER_2_STOPPED);
    OraAbsX(cpu, 0x88fe, PLAYER_SINKING);
    OraAbsX(cpu, 0x8901, PLAYER_MISSES);
    if (!Beq(cpu, 0x8904)) {
        LdyDp(cpu, 0x8906, DP_TASK);
        JmpLong(cpu, 0x8908, 0x80);
        return KdcHleTaskFree(cpu);
    }
    return Rtl(cpu, 0x890c);
}

/* $85:890D: Task $27, one little spark in the drawing order of the ball. Three steps in 7
 * frames, then it ends. */
static RecompReturn SparkBitTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0x890d, PLAYER_WORD);
    LdaAbsX(cpu, 0x8910, BALL_BUCKET);
    StaAbsY(cpu, 0x8913, TASK_SPRITE_BUCKET);
    LdaLongX(cpu, 0x8916, SPARK_BIT_LAYOUTS);
    StaAbsY(cpu, 0x891a, TASK_LAYOUTS);
    SetAbsY(cpu, 0x891d, TASK_ANIMATION, 0);
    SLEEP(0x8923, 1);
    IncTask(cpu, 0x892a, TASK_ANIMATION);
    SLEEP(0x892e, 2);
    DecTask(cpu, 0x8935, TASK_ANIMATION);
    SLEEP(0x8939, 1);
    LdyDp(cpu, 0x8940, DP_TASK);
    JmpLong(cpu, 0x8942, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:894A: Task $28, dust at the ball when it takes off with full power. TASK_WORD_B =
 * frames before it appears, TASK_PLAYER = the ball. Two pictures, then it ends. */
static RecompReturn TakeOffPuffTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x894a, TASK_ANIMATION, NO_PICTURE);
    LdaAbsY(cpu, 0x8950, TASK_WORD_B);
    JSL_AWAY(0x8953, 0x80e445);   /* TaskSleep */
    /* Take the ball's place only now, after the delay. */
    LdaAbsY(cpu, 0x8957, TASK_PLAYER);
    Tax(cpu, 0x895a);
    LdaAbsX(cpu, 0x895b, BALL_BUCKET);
    StaAbsY(cpu, 0x895e, TASK_SPRITE_BUCKET);
    LdaAbsX(cpu, 0x8961, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8964, TASK_X);
    LdaAbsX(cpu, 0x8967, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x896a, TASK_Y);
    /* Two of the sand pictures serve as dust. */
    SetAbsY(cpu, 0x896d, TASK_LAYOUTS, LAYOUTS_SAND);
    SetAbsY(cpu, 0x8973, TASK_ANIMATION, 1);
    SLEEP(0x8979, 3);
    SetAbsY(cpu, 0x8980, TASK_ANIMATION, 3);
    SLEEP(0x8986, 3);
    LdyDp(cpu, 0x898d, DP_TASK);
    JmpLong(cpu, 0x898f, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8993: Task $29, a puff of smoke that rises a quarter of a pixel a frame from the ball
 * of TASK_PLAYER. Nothing was found that creates it. */
static RecompReturn RisingPuffTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8993, TASK_LAYOUTS, LAYOUTS_SMOKE);
    LdaAbsY(cpu, 0x8999, TASK_PLAYER);
    Tax(cpu, 0x899c);
    LdaAbsX(cpu, 0x899d, BALL_BUCKET);
    StaAbsY(cpu, 0x89a0, TASK_SPRITE_BUCKET);
    LdaAbsX(cpu, 0x89a3, BALL_SPRITE_X);
    StaAbsY(cpu, 0x89a6, TASK_X);
    LdaAbsX(cpu, 0x89a9, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x89ac, TASK_Y);
    /* Rise a quarter of a pixel a frame. */
    SetAbsY(cpu, 0x89af, TASK_VELOCITY_Y_FRACTION, 0xc000);
    SetAbsY(cpu, 0x89b5, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0x89bb, TASK_ANIMATION, 0);
    SLEEP(0x89c1, 1);
    IncTask(cpu, 0x89c8, TASK_ANIMATION);
    SLEEP(0x89cc, 1);
    IncTask(cpu, 0x89d3, TASK_ANIMATION);
    SLEEP(0x89d7, 1);
    IncTask(cpu, 0x89de, TASK_ANIMATION);
    SLEEP(0x89e2, 1);
    LdyDp(cpu, 0x89e9, DP_TASK);
    JmpLong(cpu, 0x89eb, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:89EF: Task $2A, the ball of TASK_PLAYER plows through sand: every 4 frames, start a
 * cloud (task $2D) that rises half a pixel a frame. */
static RecompReturn SandCloudTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x89ef, 0x858a25);   /* SandCloudUpdate */
    for (;;) {
        LdaAbsY(cpu, 0x89fb, TASK_PLAYER);
        Pha(cpu, 0x89fe);
        /* The cloud finds its place itself. */
        LdxImm(cpu, 0x89ff, 0xffff);
        Txy(cpu, 0x8a02);
        LdaImm(cpu, 0x8a03, TASK_SAND_PUFF);
        GUEST_CALL(JslGuest(cpu, 0x8a06, 0x80e4f2));   /* KdcHleTaskCreateWorld */
        Pla(cpu, 0x8a0a);
        StaAbsY(cpu, 0x8a0b, TASK_PLAYER);
        /* Half a pixel a frame upwards, and no delay. */
        SetAbsY(cpu, 0x8a0e, TASK_WORD_A, 0xff80);
        SetAbsY(cpu, 0x8a14, TASK_WORD_B, 0);
        LdyDp(cpu, 0x8a1a, DP_TASK);
        SLEEP(0x8a1c, 3);
        Bra(cpu, 0x8a23);
    }
    }
}

/* $85:8A25: Update of the sand clouds: end when the ball fell out of the course, otherwise
 * test the same things as a single cloud. */
static RecompReturn SandCloudUpdate(CpuState *cpu) {
    LdxAbsY(cpu, 0x8a25, TASK_PLAYER);
    LdaAbsX(cpu, 0x8a28, PLAYER_FELL_OUT);
    AndImm(cpu, 0x8a2b, 1);
    if (Bne(cpu, 0x8a2e)) return SandCloudEnd(cpu);
    return SandPuffUpdate(cpu);
}

/* $85:8A30: Update of one cloud, and the rest of SandCloudUpdate: end when the ball's
 * ability is over, it hit a wall or an edge, or SAND_CLOUD_ENDS is set. */
static RecompReturn SandPuffUpdate(CpuState *cpu) {
    LdxAbsY(cpu, 0x8a30, TASK_PLAYER);
    LdaAbsX(cpu, 0x8a33, PLAYER_EFFECT);
    if (Beq(cpu, 0x8a36)) return SandCloudEnd(cpu);
    LdaAbs(cpu, 0x8a38, HIT_WALL);
    OraAbs(cpu, 0x8a3b, HIT_EDGE);
    OraAbs(cpu, 0x8a3e, SAND_CLOUD_ENDS);
    if (Beq(cpu, 0x8a41)) return Rtl(cpu, 0x8a49);
    return SandCloudEnd(cpu);
    return Rtl(cpu, 0x8a49);
}

/* $85:8A43: End the running task. */
static RecompReturn SandCloudEnd(CpuState *cpu) {
    LdyDp(cpu, 0x8a43, DP_TASK);
    JmpLong(cpu, 0x8a45, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:8A4A: Task $2D, a sand cloud one bucket behind the ball of TASK_PLAYER. TASK_WORD_B =
 * frames before it appears, TASK_WORD_A = velocity in y, in 256ths of a pixel. */
static RecompReturn SandPuffBehindTask(CpuState *cpu) {
    LdaAbsY(cpu, 0x8a4a, TASK_PLAYER);
    Tax(cpu, 0x8a4d);
    LdaAbsX(cpu, 0x8a4e, BALL_BUCKET);
    IncA(cpu, 0x8a51);
    StaAbsY(cpu, 0x8a52, TASK_SPRITE_BUCKET);
    Bra(cpu, 0x8a55);
    return SandPuffRun(cpu);
}

/* $85:8A57: Task $2B, the same cloud in the ball's own bucket. Nothing was found that
 * creates it. */
static RecompReturn SandPuffTask(CpuState *cpu) {
    LdaAbsY(cpu, 0x8a57, TASK_PLAYER);
    Tax(cpu, 0x8a5a);
    LdaAbsX(cpu, 0x8a5b, BALL_BUCKET);
    StaAbsY(cpu, 0x8a5e, TASK_SPRITE_BUCKET);
    return SandPuffRun(cpu);
}

/* $85:8A61: The rest of both cloud tasks: wait, take the ball's place and the given
 * velocity, show six pictures of 4 frames and end. */
static RecompReturn SandPuffRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x8a61, 0x858a30);   /* SandPuffUpdate */
    SetAbsY(cpu, 0x8a6d, TASK_ANIMATION, NO_PICTURE);
    LdaAbsY(cpu, 0x8a73, TASK_WORD_B);
    JSL_AWAY(0x8a76, 0x80e445);   /* TaskSleep */
    /* Start where the ball is after the delay. */
    LdaAbsY(cpu, 0x8a7a, TASK_PLAYER);
    Tax(cpu, 0x8a7d);
    LdaAbsX(cpu, 0x8a7e, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8a81, TASK_X);
    LdaAbsX(cpu, 0x8a84, BALL_SPRITE_Y);
    StaAbsY(cpu, 0x8a87, TASK_Y);
    /* Spread the velocity over the fraction and the whole pixels. */
    LdaAbsY(cpu, 0x8a8a, TASK_WORD_A);
    Tax(cpu, 0x8a8d);
    AndImm(cpu, 0x8a8e, 0xff);
    Xba(cpu, 0x8a91);
    StaAbsY(cpu, 0x8a92, TASK_VELOCITY_Y_FRACTION);
    Txa(cpu, 0x8a95);
    AndImm(cpu, 0x8a96, 0xff00);
    if (!Bpl(cpu, 0x8a99)) OraImm(cpu, 0x8a9b, 0xff);
    Xba(cpu, 0x8a9e);
    StaAbsY(cpu, 0x8a9f, TASK_VELOCITY_Y);
    /* Six pictures of 4 frames. */
    SetAbsY(cpu, 0x8aa2, TASK_LAYOUTS, LAYOUTS_SAND);
    SetAbsY(cpu, 0x8aa8, TASK_ANIMATION, 0);
    SLEEP(0x8aae, 3);
    IncTask(cpu, 0x8ab5, TASK_ANIMATION);
    SLEEP(0x8ab9, 3);
    IncTask(cpu, 0x8ac0, TASK_ANIMATION);
    SLEEP(0x8ac4, 3);
    IncTask(cpu, 0x8acb, TASK_ANIMATION);
    SLEEP(0x8acf, 3);
    IncTask(cpu, 0x8ad6, TASK_ANIMATION);
    SLEEP(0x8ada, 3);
    IncTask(cpu, 0x8ae1, TASK_ANIMATION);
    SLEEP(0x8ae5, 3);
    LdyDp(cpu, 0x8aec, DP_TASK);
    JmpLong(cpu, 0x8aee, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8AF2: Task $2C, the ball of TASK_PLAYER lands in sand: four clouds of six pictures,
 * one after the other, at random places. TASK_WORD_B counts them. */
static RecompReturn SandSplashTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x8af2, 4);
    for (;;) {
        StaAbsY(cpu, 0x8af5, TASK_WORD_B);
        GUEST_CALL(JsrBody(cpu, 0x8af8, SandSplashPlace));
        /* Six pictures of 2 frames, then a new place. */
        SetAbsY(cpu, 0x8afb, TASK_LAYOUTS, LAYOUTS_SAND);
        SetAbsY(cpu, 0x8b01, TASK_ANIMATION, 0);
        SLEEP(0x8b07, 1);
        IncTask(cpu, 0x8b0e, TASK_ANIMATION);
        SLEEP(0x8b12, 1);
        IncTask(cpu, 0x8b19, TASK_ANIMATION);
        SLEEP(0x8b1d, 1);
        IncTask(cpu, 0x8b24, TASK_ANIMATION);
        SLEEP(0x8b28, 1);
        IncTask(cpu, 0x8b2f, TASK_ANIMATION);
        SLEEP(0x8b33, 1);
        IncTask(cpu, 0x8b3a, TASK_ANIMATION);
        SLEEP(0x8b3e, 1);
        LdaAbsY(cpu, 0x8b45, TASK_WORD_B);
        DecA(cpu, 0x8b48);
        if (Beq(cpu, 0x8b49)) break;
        JmpAbs(cpu, 0x8b4b);
    }
    LdyDp(cpu, 0x8b4e, DP_TASK);
    JmpLong(cpu, 0x8b50, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8B54: Y = the task. Put it at one of 16 random places by the ball and in the ball's
 * bucket. */
static RecompReturn SandSplashPlace(CpuState *cpu) {
    LdaAbsY(cpu, 0x8b54, TASK_PLAYER);
    Tax(cpu, 0x8b57);
    LdaAbsX(cpu, 0x8b58, BALL_BUCKET);
    StaAbsY(cpu, 0x8b5b, TASK_SPRITE_BUCKET);
    LdaAbsX(cpu, 0x8b5e, BALL_SPRITE_X);
    StaAbsY(cpu, 0x8b61, TASK_X);
    LdaAbsX(cpu, 0x8b64, BALL_SPRITE_Y);
    AddImm(cpu, 0x8b67, 3);
    StaAbsY(cpu, 0x8b6b, TASK_Y);
    /* One of 16 offsets. */
    GUEST_CALL(JslGuest(cpu, 0x8b6e, 0x8087dd));   /* KdcHleRandom */
    AndImm(cpu, 0x8b72, 0xf);
    LdaWordTable(cpu, 0x8b75, SAND_SPLASH_X);
    AddAbsY(cpu, 0x8b7b, TASK_X);
    StaAbsY(cpu, 0x8b7f, TASK_X);
    LdaLongX(cpu, 0x8b82, SAND_SPLASH_Y);
    AddAbsY(cpu, 0x8b86, TASK_Y);
    StaAbsY(cpu, 0x8b8a, TASK_Y);
    return Rts(cpu, 0x8b8d);
}

/* $85:8BCE: Task $17, created after the shot for a ball that was run over: the flat ball
 * pops up. It jumps once as a round ball, lands flat again for 4 frames and is round. Adds 1
 * to FLAT_STEP when it is done; the shot code waits for that. */
static RecompReturn FlatBallPopUpTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0x8bce, 0x858cbd);   /* FlatBallPopUpDraw */
    /* The flat ball for 2 frames, over the ball's usual drawing order. */
    LdxAbs(cpu, 0x8bda, PLAYER_WORD);
    GUEST_CALL(PlaySound(cpu, 0x8bdd, SOUND_POP_UP));
    LdxAbs(cpu, 0x8be4, PLAYER_WORD);
    LdaAbsX(cpu, 0x8be7, PLAYER_PRIORITY);
    StaAbsX(cpu, 0x8bea, BALL_BUCKET);
    LdyDp(cpu, 0x8bed, DP_TASK);
    SetAbsY(cpu, 0x8bef, TASK_ANIMATION, POSE_FLAT);
    LdxAbs(cpu, 0x8bf5, PLAYER_WORD);
    LdaLongX(cpu, 0x8bf8, FLAT_BALL_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0x8bfc, 0x808696));   /* KdcHleUploadListQueue */
    LdyDp(cpu, 0x8c00, DP_TASK);
    SLEEP(0x8c02, 1);
    /* Round again. */
    SetAbsY(cpu, 0x8c09, TASK_ANIMATION, 0);
    LdxAbs(cpu, 0x8c0f, PLAYER_WORD);
    LdaLongX(cpu, 0x8c12, ROUND_BALL_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0x8c16, 0x808696));   /* KdcHleUploadListQueue */
    LdyDp(cpu, 0x8c1a, DP_TASK);
    /* The hop: up 3 pixels a frame, slower, over the top and down again. */
    SetAbsY(cpu, 0x8c1c, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x8c22, TASK_VELOCITY_Y, 0xfffd);
    SLEEP(0x8c28, 1);
    SetAbsY(cpu, 0x8c2f, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x8c35, TASK_VELOCITY_Y, 0xffff);
    SLEEP(0x8c3b, 0);
    SetAbsY(cpu, 0x8c42, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x8c48, TASK_VELOCITY_Y, 1);
    SLEEP(0x8c4e, 0);
    SetAbsY(cpu, 0x8c55, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x8c5b, TASK_VELOCITY_Y, 3);
    SLEEP(0x8c61, 1);
    /* It lands and is flat once more. */
    SetAbsY(cpu, 0x8c68, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x8c6e, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x8c71, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x8c74, TASK_VELOCITY_Y_FRACTION);
    GUEST_CALL(PlaySound(cpu, 0x8c77, SOUND_POP_UP_LANDS));
    LdyDp(cpu, 0x8c7e, DP_TASK);
    SetAbsY(cpu, 0x8c80, TASK_ANIMATION, POSE_FLAT);
    LdxAbs(cpu, 0x8c86, PLAYER_WORD);
    LdaLongX(cpu, 0x8c89, FLAT_BALL_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0x8c8d, 0x808696));   /* KdcHleUploadListQueue */
    LdyDp(cpu, 0x8c91, DP_TASK);
    SLEEP(0x8c93, 3);
    /* Tell the shot code, and leave the ball round in its normal layer. */
    IncAbs(cpu, 0x8c9a, FLAT_STEP);
    LdxAbs(cpu, 0x8c9d, PLAYER_WORD);
    SetAbsY(cpu, 0x8ca0, TASK_ANIMATION, 0);
    StaAbsX(cpu, 0x8ca6, PLAYER_LAYER);
    StaAbsX(cpu, 0x8ca9, ACTOR_POSE);
    LdxAbs(cpu, 0x8cac, PLAYER_WORD);
    LdaLongX(cpu, 0x8caf, ROUND_BALL_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0x8cb3, 0x808696));   /* KdcHleUploadListQueue */
    LdyDp(cpu, 0x8cb7, DP_TASK);
    JmpLong(cpu, 0x8cb9, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:8CBD: Draw callback: hand TASK_ANIMATION to the ball as its pose. The task has no
 * sprite of its own. */
static RecompReturn FlatBallPopUpDraw(CpuState *cpu) {
    LdxAbs(cpu, 0x8cbd, PLAYER_WORD);
    LdaAbsY(cpu, 0x8cc0, TASK_ANIMATION);
    StaAbsX(cpu, 0x8cc3, ACTOR_POSE);
    return Rtl(cpu, 0x8cc6);
}

const KdcRoutine kdc_ability_effects_routines[] = {
    { 0x858000, 3, 0, LandingDustTask, RESUMES(0x8028, 0x8044, 0x805d, 0x8076) },
    { 0x8580c5, 2, 0, LandingDustPlace, NULL },
    { 0x8580f4, 3, 0, BallCoolDownTask, RESUMES(0x811c, 0x812f) },
    { 0x85813e, 2, 0, BallCoolDownStep, NULL },
    { 0x85815f, 3, 0, BallCoolDownUpdate, RESUMES(0x8171) },
    { 0x85819b, 3, 0, BallSmokeTask, RESUMES(0x81c3, 0x81df, 0x81fb, 0x8217, 0x825a) },
    { 0x85821d, 3, 0, BallSmokeUpdate, NULL },
    { 0x858273, 3, 0, SmokePuffTask, RESUMES(0x8290, 0x829b, 0x82a6, 0x82b1) },
    { 0x8582b7, 2, 0, BallSmokePlace, NULL },
    { 0x858327, 0, 0, FireballFlameTask, RESUMES(0x8337, 0x8379, 0x8384, 0x838f, 0x839a, 0x83a7) },
    { 0x8583a9, 2, 0, FireballFlameBucket, NULL },
    { 0x8583cc, 3, 0, FireballFlameUpdate, NULL },
    { 0x8583e3, 3, 0, FireballFlameDraw, NULL },
    { 0x8583f0, 0, 0, TornadoTask, RESUMES(0x8414, 0x841f, 0x842a, 0x8435) },
    { 0x85843b, 3, 0, TornadoUpdate, NULL },
    { 0x858470, 3, 0, TornadoSandTask, RESUMES(0x8488, 0x84bf) },
    { 0x8584dd, 3, 0, TornadoSandUpdate, NULL },
    { 0x85851d, 0, 0, FreezeRayTask, RESUMES(0x8544, 0x854f, 0x855a, 0x8565, 0x8570) },
    { 0x85857c, 3, 0, FreezeRayUpdate, RESUMES(0x85a8) },
    { 0x8585af, 3, 0, JumpStarTask, RESUMES(0x85bc, 0x85de, 0x85e9, 0x85f4) },
    { 0x8585fa, 2, 0, JumpStarPlace, NULL },
    { 0x8586b1, 3, 0, SparkColorsTask, RESUMES(0x86e3, 0x8733) },
    { 0x858739, 3, 0, SparkColorsUpdate, RESUMES(0x8745) },
    { 0x858751, 2, 0, SparkColorsStep, NULL },
    { 0x85878a, 0, 0, SparkRingTask, RESUMES(0x87b9, 0x87c4, 0x87cf, 0x87da, 0x87e5, 0x87f0,
        0x87fb, 0x8808) },
    { 0x85880e, 3, 0, SparkRingUpdate, NULL },
    { 0x85883f, 3, 0, SparkRingDraw, NULL },
    { 0x858855, 0, 0, SparkScatterTask, RESUMES(0x88aa) },
    { 0x8588ec, 3, 0, SparkScatterUpdate, NULL },
    { 0x85890d, 3, 0, SparkBitTask, RESUMES(0x892a, 0x8935, 0x8940) },
    { 0x85894a, 3, 0, TakeOffPuffTask, RESUMES(0x8957, 0x8980, 0x898d) },
    { 0x858993, 3, 0, RisingPuffTask, RESUMES(0x89c8, 0x89d3, 0x89de, 0x89e9) },
    { 0x8589ef, 0, 0, SandCloudTask, RESUMES(0x8a23) },
    { 0x858a25, 3, 0, SandCloudUpdate, NULL },
    { 0x858a30, 3, 0, SandPuffUpdate, NULL },
    { 0x858a43, 3, 0, SandCloudEnd, NULL },
    { 0x858a4a, 3, 0, SandPuffBehindTask, NULL },
    { 0x858a57, 3, 0, SandPuffTask, NULL },
    { 0x858a61, 3, 0, SandPuffRun, RESUMES(0x8a7a, 0x8ab5, 0x8ac0, 0x8acb, 0x8ad6, 0x8ae1,
        0x8aec) },
    { 0x858af2, 3, 0, SandSplashTask, RESUMES(0x8b0e, 0x8b19, 0x8b24, 0x8b2f, 0x8b3a, 0x8b45) },
    { 0x858b54, 2, 0, SandSplashPlace, NULL },
    { 0x858bce, 3, 0, FlatBallPopUpTask, RESUMES(0x8c09, 0x8c2f, 0x8c42, 0x8c55, 0x8c68, 0x8c9a) },
    { 0x858cbd, 3, 0, FlatBallPopUpDraw, NULL },
};
const unsigned kdc_ability_effects_routine_count =
    sizeof(kdc_ability_effects_routines) / sizeof(kdc_ability_effects_routines[0]);
