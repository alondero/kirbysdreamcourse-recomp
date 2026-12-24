/* Marks and effects at a ball outside its flight, $84:BA95-$84:BB37 and $84:C3E1-$84:CD29.
 *
 * The marker on the tee, the flash of the ready sign, the hop into the stance and back, the
 * glow while the power of a shot builds up, the puff and the stars of the shot, and the
 * marks over a ball that has lost its energy.
 *
 * The tasks take place and bucket from the ball's sprite. Work words of a task: TASK_WORD_B
 * is the player's word offset in the two marks and the direction in BallStanceTask;
 * TASK_LOOPS counts repeats.
 *
 * docs/course-actors.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    FRAME_COUNTER = 0x4e, PAD_PRESSED = 0x6b, PALETTES_CHANGED = 0xa0, SPRITE_PALETTE_B2 = 0x0564,
    SPRITE_PALETTE_C4 = 0x0588, BALL_SPRITE_X = 0x091e, BALL_SPRITE_Y = 0x093e,
    TASK_WORD_B = 0x531c, TASK_LAYOUTS = 0x5e1c, TASK_LOOPS = 0x631c, NO_ENERGY_MARK = 0x692e,
    OUT_OF_ACTION = 0x6932, KNOCKED_OUT = 0x6936, BALL_IN_FRONT = 0x6a90, PLAYER_ENERGY = 0xd7f0,
    PLAYER_IN_WATER = 0xd872, PLAYER_FELL_OUT = 0xd876, PLAYER_VELOCITY_X = 0xd87a,
    PLAYER_VELOCITY_Y = 0xd87e, PLAYER_SURFACE = 0xd8d2, PLAYER_SINKING = 0xd956,
    OTHER_PLAYER_SINKING = 0xd958, KNOCKED_OUT_PICTURES = 0x84c8f9, STANCE_PICTURES = 0x84cae3,
    POWER_GLOW_ROWS = 0x84cc26, POWER_PICTURES = 0x84cc36, POWER_PICTURES_PLAYER_2 = 0x84cc56,
    TEE_MARKER_COLORS = 0x98ce1c, READY_SIGN_COLORS = 0x98ce3c,

    /* Values. */
    SPRITE_COLORS = 2, SHOT_FLIES = 2, SOUND_LAND = 3, BALL_PALETTE = 3, BALL_PALETTE_2 = 4,
    STANCE_LEFT = 6, STANCE_RIGHT = 7, FULL_POWER_ROW = 8, SOUND_HOP = 0x27,
    TASK_NO_ENERGY_PART = 0x7d, BUTTON_A = 0x80, BALL_COLORS = 0x82, BALL_COLORS_2 = 0x92,
    LAYOUTS_CHARACTER = 0x9295, LAYOUTS_CHARACTER_2 = 0x92f3, LAYOUTS_ABILITY_STAR = 0x93bf,
    LAYOUTS_FULL_POWER = 0x93cb, LAYOUTS_SHOT_PUFF = 0x93dd, LAYOUTS_KNOCKED_OUT = 0x9435,
    LAYOUTS_KNOCKED_OUT_2 = 0x943d, LAYOUTS_NO_ENERGY = 0x9445, LAYOUTS_NO_ENERGY_2 = 0x945d,
    LAYOUTS_TEE_MARKER = 0xb2fd, GLOW_PALETTES = 0xf552, GLOW_PALETTES_2 = 0xf5ce,
    GLOW_PALETTES_WATER = 0xf64a, PICTURE_NONE = 0xffff,
};

static RecompReturn ReadySignColorsSet(CpuState *cpu);
static RecompReturn BallStanceFacing(CpuState *cpu);

/* $84:BA95: Task $6C: the marker that stays on the tee, created at the end of the sign for
 * the ready player. Three pictures of its appearance, then its last picture stays and one of
 * its colors runs through 16 values. */
static RecompReturn TeeMarkerTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Three pictures of the appearance. */
    SetAbsY(cpu, 0xba95, TASK_LAYOUTS, LAYOUTS_TEE_MARKER);
    SetAbsY(cpu, 0xba9b, TASK_SPRITE_BUCKET, 8);
    SetAbsY(cpu, 0xbaa1, TASK_ANIMATION, 0);
    SLEEP(0xbaa7, 4);
    IncTask(cpu, 0xbaae, TASK_ANIMATION);
    SLEEP(0xbab2, 4);
    IncTask(cpu, 0xbab9, TASK_ANIMATION);
    SLEEP(0xbabd, 4);
    IncTask(cpu, 0xbac4, TASK_ANIMATION);
    /* Then only the color changes, every four frames. */
    StzAbsX(cpu, 0xbac8, TASK_WORD_B);
    for (;;) {
        LdaAbsY(cpu, 0xbacb, TASK_WORD_B);
        IncA(cpu, 0xbace);
        AndImm(cpu, 0xbacf, 0xf);
        StaAbsY(cpu, 0xbad2, TASK_WORD_B);
        LdaWordTable(cpu, 0xbad5, TEE_MARKER_COLORS);
        StaAbs(cpu, 0xbadb, SPRITE_PALETTE_C4);
        LdaImm(cpu, 0xbade, SPRITE_COLORS);
        TsbAbs(cpu, 0xbae1, PALETTES_CHANGED);
        SLEEP(0xbae4, 3);
        Bra(cpu, 0xbaeb);
    }
    }
}

/* $84:BAED: Task $6D, created with the ready sign. Switch three sprite colors between two
 * sets, 14 times, then end. */
static RecompReturn ReadySignColorsTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xbaed, TASK_LOOPS, 0xe);
    for (;;) {
        LdxImm(cpu, 0xbaf3, 0);
        GUEST_CALL(JsrBody(cpu, 0xbaf6, ReadySignColorsSet));
        SLEEP(0xbaf9, 1);
        LdxImm(cpu, 0xbb00, 6);
        GUEST_CALL(JsrBody(cpu, 0xbb03, ReadySignColorsSet));
        SLEEP(0xbb06, 1);
        /* 14 rounds. */
        DecTask(cpu, 0xbb0d, TASK_LOOPS);
        if (Beq(cpu, 0xbb11)) break;
        JmpAbs(cpu, 0xbb13);
    }
    LdyDp(cpu, 0xbb16, DP_TASK);
    JmpLong(cpu, 0xbb18, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:BB1C: X = 0 or 6, the set in READY_SIGN_COLORS. Copy its three colors to the palette. */
static RecompReturn ReadySignColorsSet(CpuState *cpu) {
    for (unsigned i = 0; i < 3; ++i) {
        LdaLongX(cpu, (uint16_t)(0xbb1c + 7 * i), (uint32_t)(READY_SIGN_COLORS + 2 * i));
        StaAbs(cpu, (uint16_t)(0xbb20 + 7 * i), (uint16_t)(SPRITE_PALETTE_B2 + 2 * i));
    }
    LdaImm(cpu, 0xbb31, SPRITE_COLORS);
    TsbAbs(cpu, 0xbb34, PALETTES_CHANGED);
    return Rts(cpu, 0xbb37);
}

/* $84:C3E1: Task $16: eight stars fly apart from the ball after a shot at full power. Clone
 * 0 makes the others; the clone number picks the direction. Halts at a number above 8. */
static RecompReturn FullPowerStarsTask(CpuState *cpu) {
    LdaAbsY(cpu, 0xc3e1, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0xc3e4, 9);
    while (Bcs(cpu, 0xc3e7)) {}
    AslA(cpu, 0xc3e9);
    Tax(cpu, 0xc3ea);
    return JmpTableAway(cpu, 0xc3eb, 0xc3ee);
}

/* $84:C400: Clone 0: go to the ball of the player on turn, make the clones 8 to 1 there,
 * each with the mover as its draw callback, and end. */
static RecompReturn FullPowerStarsStart(CpuState *cpu) {
    /* At the ball, in its bucket. */
    LdxAbs(cpu, 0xc400, PLAYER_WORD);
    LdaAbsX(cpu, 0xc403, BALL_SPRITE_X);
    StaAbsY(cpu, 0xc406, TASK_X);
    LdaAbsX(cpu, 0xc409, BALL_SPRITE_Y);
    StaAbsY(cpu, 0xc40c, TASK_Y);
    LdaAbsX(cpu, 0xc40f, BALL_BUCKET);
    StaAbsY(cpu, 0xc412, TASK_SPRITE_BUCKET);
    LdaImm(cpu, 0xc415, 8);
    do {
        /* One clone for each direction. */
        Pha(cpu, 0xc418);
        GUEST_CALL(JslGuest(cpu, 0xc419, 0x80e74a));   /* KdcHleTaskClone */
        LdaAbsY(cpu, 0xc41d, TASK_SPRITE_BUCKET);
        StaAbsX(cpu, 0xc420, TASK_SPRITE_BUCKET);
        Txy(cpu, 0xc423);
        SetTaskDraw(cpu, 0xc424, 0x80e96c);   /* TaskMotionDrawWorld */
        SetAbsY(cpu, 0xc430, TASK_LAYOUTS, LAYOUTS_FULL_POWER);
        GUEST_CALL(JslBody(cpu, 0xc436, 0x80, TaskMotionClear));
        Pla(cpu, 0xc43a);
        DecA(cpu, 0xc43b);
    } while (Bne(cpu, 0xc43c));
    LdyDp(cpu, 0xc43e, DP_TASK);
    JmpLong(cpu, 0xc440, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $84:C444: Clone 1: fly down, braked hard at first, then drift on slowly while the star
 * turns; stop, fade and end. */
static RecompReturn FullPowerStarDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xc444, 0, 0x900);
    TASK_PULLED(0xc44b, 0x40, 0xc0);
    SHOW_FRAME(0xc451, 1, 1);
    SHOW_FRAME(0xc456, 2, 1);
    SHOW_FRAME(0xc45b, 3, 1);
    SHOW_FRAME(0xc460, 1, 1);
    SHOW_FRAME(0xc465, 2, 1);
    SHOW_FRAME(0xc46a, 3, 1);
    /* Slowly on. */
    TASK_DRIFT(0xc46f, 0, 0x100);
    TASK_PULLED(0xc476, 0, 0);
    SHOW_FRAME(0xc47c, 1, 1);
    SHOW_FRAME(0xc481, 2, 1);
    SHOW_FRAME(0xc486, 3, 1);
    SHOW_FRAME(0xc48b, 1, 1);
    SHOW_FRAME(0xc490, 2, 1);
    SHOW_FRAME(0xc495, 3, 1);
    /* Stand still and fade. */
    TASK_DRIFT(0xc49a, 0, 0);
    SHOW_FRAME(0xc4a1, 4, 1);
    SHOW_FRAME(0xc4a6, 5, 1);
    SHOW_FRAME(0xc4ab, 6, 1);
    SHOW_FRAME(0xc4b0, 7, 2);
    SHOW_FRAME(0xc4b5, 8, 5);
    LdyDp(cpu, 0xc4ba, DP_TASK);
    JmpLong(cpu, 0xc4bc, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:C4C0: Clone 2: fly down and right, braked hard at first, then drift on slowly while
 * the star turns; stop, fade and end. */
static RecompReturn FullPowerStarDownRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xc4c0, 0x600, 0x600);
    TASK_PULLED(0xc4c7, 0x60, 0xc0);
    SHOW_FRAME(0xc4cd, 1, 1);
    SHOW_FRAME(0xc4d2, 2, 1);
    SHOW_FRAME(0xc4d7, 3, 1);
    /* Slowly on. */
    TASK_DRIFT(0xc4dc, 0xd0, 0xd0);
    TASK_PULLED(0xc4e3, 0, 0);
    SHOW_FRAME(0xc4e9, 1, 1);
    SHOW_FRAME(0xc4ee, 2, 1);
    SHOW_FRAME(0xc4f3, 3, 1);
    SHOW_FRAME(0xc4f8, 1, 1);
    SHOW_FRAME(0xc4fd, 2, 1);
    SHOW_FRAME(0xc502, 3, 1);
    SHOW_FRAME(0xc507, 1, 1);
    SHOW_FRAME(0xc50c, 2, 1);
    SHOW_FRAME(0xc511, 3, 1);
    /* Stand still and fade. */
    TASK_DRIFT(0xc516, 0, 0);
    SHOW_FRAME(0xc51d, 4, 2);
    SHOW_FRAME(0xc522, 7, 2);
    SHOW_FRAME(0xc527, 8, 5);
    LdyDp(cpu, 0xc52c, DP_TASK);
    JmpLong(cpu, 0xc52e, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:C532: Clone 3: fly to the right, braked hard at first, then drift on slowly while the
 * star turns; stop, fade and end. */
static RecompReturn FullPowerStarRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xc532, 0x7c0, 0);
    TASK_PULLED(0xc539, 0x80, 0xc0);
    SHOW_FRAME(0xc53f, 1, 1);
    SHOW_FRAME(0xc544, 2, 1);
    SHOW_FRAME(0xc549, 3, 1);
    SHOW_FRAME(0xc54e, 1, 1);
    SHOW_FRAME(0xc553, 2, 1);
    SHOW_FRAME(0xc558, 3, 1);
    /* Slowly on. */
    TASK_DRIFT(0xc55d, 0xf0, 0);
    TASK_PULLED(0xc564, 0, 0);
    SHOW_FRAME(0xc56a, 1, 1);
    SHOW_FRAME(0xc56f, 2, 1);
    SHOW_FRAME(0xc574, 3, 1);
    SHOW_FRAME(0xc579, 1, 1);
    SHOW_FRAME(0xc57e, 2, 1);
    SHOW_FRAME(0xc583, 3, 1);
    /* Stand still and fade. */
    TASK_DRIFT(0xc588, 0, 0);
    SHOW_FRAME(0xc58f, 4, 2);
    SHOW_FRAME(0xc594, 5, 2);
    SHOW_FRAME(0xc599, 7, 2);
    SHOW_FRAME(0xc59e, 8, 5);
    LdyDp(cpu, 0xc5a3, DP_TASK);
    JmpLong(cpu, 0xc5a5, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:C5A9: Clone 4: fly up and right, braked hard at first, then drift on slowly while the
 * star turns; stop, fade and end. */
static RecompReturn FullPowerStarUpRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xc5a9, 0x600, -0x600);
    TASK_PULLED(0xc5b0, 0xa0, 0xc0);
    SHOW_FRAME(0xc5b6, 1, 1);
    SHOW_FRAME(0xc5bb, 2, 1);
    SHOW_FRAME(0xc5c0, 3, 1);
    /* Slowly on. */
    TASK_DRIFT(0xc5c5, 0xd0, -0xd0);
    TASK_PULLED(0xc5cc, 0, 0);
    SHOW_FRAME(0xc5d2, 1, 1);
    SHOW_FRAME(0xc5d7, 2, 1);
    SHOW_FRAME(0xc5dc, 3, 1);
    SHOW_FRAME(0xc5e1, 1, 1);
    SHOW_FRAME(0xc5e6, 2, 1);
    SHOW_FRAME(0xc5eb, 3, 1);
    SHOW_FRAME(0xc5f0, 1, 1);
    SHOW_FRAME(0xc5f5, 2, 1);
    SHOW_FRAME(0xc5fa, 3, 1);
    /* Stand still and fade. */
    TASK_DRIFT(0xc5ff, 0, 0);
    SHOW_FRAME(0xc606, 4, 2);
    SHOW_FRAME(0xc60b, 7, 2);
    SHOW_FRAME(0xc610, 8, 5);
    LdyDp(cpu, 0xc615, DP_TASK);
    JmpLong(cpu, 0xc617, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:C61B: Clone 5: fly up, braked hard at first, then drift on slowly while the star
 * turns; stop, fade and end. */
static RecompReturn FullPowerStarUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xc61b, 0, -0x900);
    TASK_PULLED(0xc622, 0xc0, 0xc0);
    SHOW_FRAME(0xc628, 1, 1);
    SHOW_FRAME(0xc62d, 2, 1);
    SHOW_FRAME(0xc632, 3, 1);
    SHOW_FRAME(0xc637, 1, 1);
    SHOW_FRAME(0xc63c, 2, 1);
    SHOW_FRAME(0xc641, 3, 1);
    /* Slowly on. */
    TASK_DRIFT(0xc646, 0, -0x100);
    TASK_PULLED(0xc64d, 0, 0);
    SHOW_FRAME(0xc653, 1, 1);
    SHOW_FRAME(0xc658, 2, 1);
    SHOW_FRAME(0xc65d, 3, 1);
    SHOW_FRAME(0xc662, 1, 1);
    SHOW_FRAME(0xc667, 2, 1);
    SHOW_FRAME(0xc66c, 3, 1);
    /* Stand still and fade. */
    TASK_DRIFT(0xc671, 0, 0);
    SHOW_FRAME(0xc678, 4, 1);
    SHOW_FRAME(0xc67d, 5, 1);
    SHOW_FRAME(0xc682, 6, 1);
    SHOW_FRAME(0xc687, 7, 2);
    SHOW_FRAME(0xc68c, 8, 5);
    LdyDp(cpu, 0xc691, DP_TASK);
    JmpLong(cpu, 0xc693, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:C697: Clone 6: fly up and left, braked hard at first, then drift on slowly while the
 * star turns; stop, fade and end. */
static RecompReturn FullPowerStarUpLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xc697, -0x600, -0x600);
    TASK_PULLED(0xc69e, 0xe0, 0xc0);
    SHOW_FRAME(0xc6a4, 1, 1);
    SHOW_FRAME(0xc6a9, 2, 1);
    SHOW_FRAME(0xc6ae, 3, 1);
    /* Slowly on. */
    TASK_DRIFT(0xc6b3, -0xd0, -0xd0);
    TASK_PULLED(0xc6ba, 0, 0);
    SHOW_FRAME(0xc6c0, 1, 1);
    SHOW_FRAME(0xc6c5, 2, 1);
    SHOW_FRAME(0xc6ca, 3, 1);
    SHOW_FRAME(0xc6cf, 1, 1);
    SHOW_FRAME(0xc6d4, 2, 1);
    SHOW_FRAME(0xc6d9, 3, 1);
    SHOW_FRAME(0xc6de, 1, 1);
    SHOW_FRAME(0xc6e3, 2, 1);
    SHOW_FRAME(0xc6e8, 3, 1);
    /* Stand still and fade. */
    TASK_DRIFT(0xc6ed, 0, 0);
    SHOW_FRAME(0xc6f4, 4, 2);
    SHOW_FRAME(0xc6f9, 7, 2);
    SHOW_FRAME(0xc6fe, 8, 5);
    LdyDp(cpu, 0xc703, DP_TASK);
    JmpLong(cpu, 0xc705, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:C709: Clone 7: fly to the left, braked hard at first, then drift on slowly while the
 * star turns; stop, fade and end. */
static RecompReturn FullPowerStarLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xc709, -0x7c0, 0);
    TASK_PULLED(0xc710, 0, 0xc0);
    SHOW_FRAME(0xc716, 1, 1);
    SHOW_FRAME(0xc71b, 2, 1);
    SHOW_FRAME(0xc720, 3, 1);
    SHOW_FRAME(0xc725, 1, 1);
    SHOW_FRAME(0xc72a, 2, 1);
    SHOW_FRAME(0xc72f, 3, 1);
    /* Slowly on. */
    TASK_DRIFT(0xc734, -0xf0, 0);
    TASK_PULLED(0xc73b, 0, 0);
    SHOW_FRAME(0xc741, 1, 1);
    SHOW_FRAME(0xc746, 2, 1);
    SHOW_FRAME(0xc74b, 3, 1);
    SHOW_FRAME(0xc750, 1, 1);
    SHOW_FRAME(0xc755, 2, 1);
    SHOW_FRAME(0xc75a, 3, 1);
    /* Stand still and fade. */
    TASK_DRIFT(0xc75f, 0, 0);
    SHOW_FRAME(0xc766, 4, 2);
    SHOW_FRAME(0xc76b, 5, 2);
    SHOW_FRAME(0xc770, 7, 2);
    SHOW_FRAME(0xc775, 8, 5);
    LdyDp(cpu, 0xc77a, DP_TASK);
    JmpLong(cpu, 0xc77c, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:C780: Clone 8: fly down and left, braked hard at first, then drift on slowly while the
 * star turns; stop, fade and end. */
static RecompReturn FullPowerStarDownLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xc780, -0x600, 0x600);
    TASK_PULLED(0xc787, 0x20, 0xc0);
    SHOW_FRAME(0xc78d, 1, 1);
    SHOW_FRAME(0xc792, 2, 1);
    SHOW_FRAME(0xc797, 3, 1);
    /* Slowly on. */
    TASK_DRIFT(0xc79c, -0xd0, 0xd0);
    TASK_PULLED(0xc7a3, 0, 0);
    SHOW_FRAME(0xc7a9, 1, 1);
    SHOW_FRAME(0xc7ae, 2, 1);
    SHOW_FRAME(0xc7b3, 3, 1);
    SHOW_FRAME(0xc7b8, 1, 1);
    SHOW_FRAME(0xc7bd, 2, 1);
    SHOW_FRAME(0xc7c2, 3, 1);
    SHOW_FRAME(0xc7c7, 1, 1);
    SHOW_FRAME(0xc7cc, 2, 1);
    SHOW_FRAME(0xc7d1, 3, 1);
    /* Stand still and fade. */
    TASK_DRIFT(0xc7d6, 0, 0);
    SHOW_FRAME(0xc7dd, 4, 2);
    SHOW_FRAME(0xc7e2, 7, 2);
    SHOW_FRAME(0xc7e7, 8, 5);
    LdyDp(cpu, 0xc7ec, DP_TASK);
    JmpLong(cpu, 0xc7ee, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:C7F2: Task $13: a mark that turns above a ball without energy. TASK_WORD_B = the
 * player's word offset. After 30 frames it starts task $7D, which draws a second part, and
 * repeats its 12 pictures. */
static RecompReturn NoEnergyMarkTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xc7f2, 29);
    LdaImm(cpu, 0xc7f9, LAYOUTS_NO_ENERGY);
    LdxAbsY(cpu, 0xc7fc, TASK_WORD_B);
    if (!Beq(cpu, 0xc7ff)) {
        /* Player 2 has other colors. */
        LdaImm(cpu, 0xc801, LAYOUTS_NO_ENERGY_2);
    }
    StaAbsY(cpu, 0xc804, TASK_LAYOUTS);
    SetTaskUpdate(cpu, 0xc807, 0x84c84c);   /* NoEnergyMarkFollow */
    /* The second part belongs to the same player. */
    GUEST_CALL(CreateTask(cpu, 0xc813, TASK_NO_ENERGY_PART));
    LdxDp(cpu, 0xc81a, DP_TASK);
    LdaAbsX(cpu, 0xc81c, TASK_WORD_B);
    StaAbsY(cpu, 0xc81f, TASK_WORD_B);
    Txy(cpu, 0xc822);
    for (;;) {
        SetAbsY(cpu, 0xc823, TASK_ANIMATION, 0);
        SLEEP(0xc829, 3);
        /* Twelve pictures and again. */
        SetAbsY(cpu, 0xc830, TASK_LOOPS, 0xb);
        for (;;) {
            IncTask(cpu, 0xc836, TASK_ANIMATION);
            SLEEP(0xc83a, 3);
            DecTask(cpu, 0xc841, TASK_LOOPS);
            if (Beq(cpu, 0xc845)) break;
            JmpAbs(cpu, 0xc847);
        }
        Bra(cpu, 0xc84a);
    }
    }
}

/* $84:C84C: Update of the mark: stay at the ball. End, and clear NO_ENERGY_MARK, when the
 * ball sinks into the cup, has fallen out, is knocked out or has energy again. */
static RecompReturn NoEnergyMarkFollow(CpuState *cpu) {
    LdxAbsY(cpu, 0xc84c, TASK_WORD_B);
    LdaAbsX(cpu, 0xc84f, NO_ENERGY_MARK);
    if (!Beq(cpu, 0xc852)) {
        LdaAbsX(cpu, 0xc854, PLAYER_SINKING);
        if (!Bne(cpu, 0xc857)) {
            LdaAbsX(cpu, 0xc859, PLAYER_FELL_OUT);
            AndImm(cpu, 0xc85c, 1);
            if (!Bne(cpu, 0xc85f)) {
                LdaAbsX(cpu, 0xc861, PLAYER_ENERGY);
                if (!Beq(cpu, 0xc864)) {
                    /* The player has energy again. */
                    StzAbsX(cpu, 0xc866, OUT_OF_ACTION);
                    Bra(cpu, 0xc869);
                } else {
                    LdaAbsX(cpu, 0xc86b, OUT_OF_ACTION);
                    if (!Bne(cpu, 0xc86e)) {
                        /* Stay at the ball. */
                        LdaAbsX(cpu, 0xc870, BALL_SPRITE_X);
                        StaAbsY(cpu, 0xc873, TASK_X);
                        LdaAbsX(cpu, 0xc876, BALL_SPRITE_Y);
                        StaAbsY(cpu, 0xc879, TASK_Y);
                        LdaAbsX(cpu, 0xc87c, BALL_BUCKET);
                        StaAbsY(cpu, 0xc87f, TASK_SPRITE_BUCKET);
                        return Rtl(cpu, 0xc882);
                    }
                }
            }
        }
    }
    /* The mark goes. */
    StzAbsX(cpu, 0xc883, NO_ENERGY_MARK);
    LdyDp(cpu, 0xc886, DP_TASK);
    JmpLong(cpu, 0xc888, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $84:C88C: Task $14: the mark over a ball that a reaction left without energy. TASK_WORD_B
 * = the player's word offset. For ever: 48 frames nothing, then a small picture, one of
 * three large ones, the small one. */
static RecompReturn KnockedOutMarkTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0xc88c, 0x84c901);   /* KnockedOutMarkCheck */
    LdaImm(cpu, 0xc898, LAYOUTS_KNOCKED_OUT);
    LdxAbsY(cpu, 0xc89b, TASK_WORD_B);
    if (!Beq(cpu, 0xc89e)) LdaImm(cpu, 0xc8a0, LAYOUTS_KNOCKED_OUT_2);
    StaAbsY(cpu, 0xc8a3, TASK_LAYOUTS);
    LdaAbsX(cpu, 0xc8a6, BALL_SPRITE_X);
    StaAbsY(cpu, 0xc8a9, TASK_X);
    LdaAbsX(cpu, 0xc8ac, BALL_SPRITE_Y);
    StaAbsY(cpu, 0xc8af, TASK_Y);
    SetAbsY(cpu, 0xc8b2, TASK_SPRITE_BUCKET, 1);
    for (;;) {
        /* A pause. */
        SetAbsY(cpu, 0xc8b8, TASK_ANIMATION, PICTURE_NONE);
        SLEEP(0xc8be, 47);
        SetAbsY(cpu, 0xc8c5, TASK_ANIMATION, 0);
        SLEEP(0xc8cb, 7);
        /* One of three pictures, by the frame counter. */
        LdaAbs(cpu, 0xc8d2, FRAME_COUNTER);
        AndImm(cpu, 0xc8d5, 7);
        Tax(cpu, 0xc8d8);
        LdaLongX(cpu, 0xc8d9, KNOCKED_OUT_PICTURES);
        AndImm(cpu, 0xc8dd, 0xff);
        StaAbsY(cpu, 0xc8e0, TASK_ANIMATION);
        SLEEP(0xc8e3, 63);
        SetAbsY(cpu, 0xc8ea, TASK_ANIMATION, 0);
        SLEEP(0xc8f0, 7);
        Bra(cpu, 0xc8f7);
    }
    }
}

/* $84:C901: Update of the mark: end and clear KNOCKED_OUT when a ball sinks, the player
 * recovers or the ball moves. */
static RecompReturn KnockedOutMarkCheck(CpuState *cpu) {
    LdxAbsY(cpu, 0xc901, TASK_WORD_B);
    LdaAbs(cpu, 0xc904, PLAYER_SINKING);
    OraAbs(cpu, 0xc907, OTHER_PLAYER_SINKING);
    if (!Bne(cpu, 0xc90a)) {
        LdaAbsX(cpu, 0xc90c, KNOCKED_OUT);
        if (!Beq(cpu, 0xc90f)) {
            LdaAbsX(cpu, 0xc911, OUT_OF_ACTION);
            if (!Beq(cpu, 0xc914)) {
                LdaAbsX(cpu, 0xc916, PLAYER_VELOCITY_X);
                OraAbsX(cpu, 0xc919, PLAYER_VELOCITY_Y);
                if (!Bne(cpu, 0xc91c)) return Rtl(cpu, 0xc91e);
            }
        }
    }
    /* The mark goes. */
    StzAbsX(cpu, 0xc91f, KNOCKED_OUT);
    LdyDp(cpu, 0xc922, DP_TASK);
    JmpLong(cpu, 0xc924, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $84:C928: Task $15: the star that shows where a ball gets its ability. Play its pictures
 * once: two of its appearance, then 0 to 3 and 0 to 5. */
static RecompReturn AbilityStarTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xc928, PLAYER_WORD);
    LdaAbsX(cpu, 0xc92b, BALL_BUCKET);
    StaAbsY(cpu, 0xc92e, TASK_SPRITE_BUCKET);
    SetAbsY(cpu, 0xc931, TASK_LAYOUTS, LAYOUTS_ABILITY_STAR);
    /* Appear. */
    SetAbsY(cpu, 0xc937, TASK_ANIMATION, 5);
    SLEEP(0xc93d, 3);
    DecTask(cpu, 0xc944, TASK_ANIMATION);
    SLEEP(0xc948, 3);
    /* Pictures 0 to 3. */
    SetAbsY(cpu, 0xc94f, TASK_ANIMATION, 0);
    SLEEP(0xc955, 3);
    IncTask(cpu, 0xc95c, TASK_ANIMATION);
    SLEEP(0xc960, 3);
    IncTask(cpu, 0xc967, TASK_ANIMATION);
    SLEEP(0xc96b, 3);
    IncTask(cpu, 0xc972, TASK_ANIMATION);
    SLEEP(0xc976, 3);
    /* And 0 to 5. */
    SetAbsY(cpu, 0xc97d, TASK_ANIMATION, 0);
    SLEEP(0xc983, 3);
    IncTask(cpu, 0xc98a, TASK_ANIMATION);
    SLEEP(0xc98e, 3);
    IncTask(cpu, 0xc995, TASK_ANIMATION);
    SLEEP(0xc999, 3);
    IncTask(cpu, 0xc9a0, TASK_ANIMATION);
    SLEEP(0xc9a4, 3);
    IncTask(cpu, 0xc9ab, TASK_ANIMATION);
    SLEEP(0xc9af, 3);
    IncTask(cpu, 0xc9b6, TASK_ANIMATION);
    SLEEP(0xc9ba, 3);
    LdyDp(cpu, 0xc9c1, DP_TASK);
    JmpLong(cpu, 0xc9c3, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:C9C7: Task $1A, before and after aiming a shot; METER_TASK holds it. It draws the
 * character of the player on turn in place of the ball. TASK_WORD_B = 0: hop from standing
 * to lying on the ground, ready for the shot. 1: hop back, when the shot is called off.
 * METER_TASK is $FFFF at the end. */
static RecompReturn BallStanceTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xc9c7, 0x80, TaskMotionClear));
    SetTaskDraw(cpu, 0xc9cb, 0x80e96c);   /* TaskMotionDrawWorld */
    /* The pictures of the player on turn. */
    LdaImm(cpu, 0xc9d7, LAYOUTS_CHARACTER);
    LdxAbs(cpu, 0xc9da, TURN);
    if (!Beq(cpu, 0xc9dd)) LdaImm(cpu, 0xc9df, LAYOUTS_CHARACTER_2);
    StaAbsY(cpu, 0xc9e2, TASK_LAYOUTS);
    /* At the ball, in front of it if the other ball is behind. */
    LdxAbs(cpu, 0xc9e5, PLAYER_WORD);
    LdaAbsX(cpu, 0xc9e8, BALL_SPRITE_X);
    StaAbsY(cpu, 0xc9eb, TASK_X);
    LdaAbsX(cpu, 0xc9ee, BALL_SPRITE_Y);
    StaAbsY(cpu, 0xc9f1, TASK_Y);
    LdaAbsX(cpu, 0xc9f4, BALL_BUCKET);
    AddAbsX(cpu, 0xc9f7, BALL_IN_FRONT);
    StaAbsY(cpu, 0xc9fb, TASK_SPRITE_BUCKET);
    LdaAbsY(cpu, 0xc9fe, TASK_WORD_B);
    if (!Bne(cpu, 0xca01)) {
        /* Take the stance: hide the ball, hop up from the standing picture. */
        GUEST_CALL(JsrBody(cpu, 0xca03, BallStanceFacing));
        LdxAbs(cpu, 0xca06, PLAYER_WORD);
        SetAbsX(cpu, 0xca09, ACTOR_POSE, PICTURE_NONE);
        GUEST_CALL(PlaySound(cpu, 0xca0f, SOUND_HOP));
        LdyDp(cpu, 0xca16, DP_TASK);
        TASK_MOVE(0xca18, 0x40, 0, 2, 0);
        TASK_PULLED(0xca21, 0xc0, 0x34);
        SLEEP(0xca27, 17);
        SHOW_FRAME(0xca2e, 0, 3);
        TASK_HALT(0xca33);
        /* Land, on the picture that suits the floor under the ball. */
        GUEST_CALL(PlaySound(cpu, 0xca36, SOUND_LAND));
        LdyAbs(cpu, 0xca3d, PLAYER_WORD);
        LdxAbsY(cpu, 0xca40, PLAYER_SURFACE);
        LdaLongX(cpu, 0xca43, STANCE_PICTURES);
        AndImm(cpu, 0xca47, 0xff);
        LdyDp(cpu, 0xca4a, DP_TASK);
        StaAbsY(cpu, 0xca4c, TASK_ANIMATION);
        SLEEP(0xca4f, 7);
        Bra(cpu, 0xca56);
    } else {
        /* Back: from the lying picture, hop up and stand. */
        LdxAbs(cpu, 0xca58, PLAYER_WORD);
        SetAbsX(cpu, 0xca5b, ACTOR_POSE, PICTURE_NONE);
        GUEST_CALL(PlaySound(cpu, 0xca61, SOUND_HOP));
        LdyAbs(cpu, 0xca68, PLAYER_WORD);
        LdxAbsY(cpu, 0xca6b, PLAYER_SURFACE);
        LdaLongX(cpu, 0xca6e, STANCE_PICTURES);
        AndImm(cpu, 0xca72, 0xff);
        LdyDp(cpu, 0xca75, DP_TASK);
        StaAbsY(cpu, 0xca77, TASK_ANIMATION);
        SLEEP(0xca7a, 5);
        TASK_MOVE(0xca81, 0x40, 0, 2, 0);
        TASK_PULLED(0xca8a, 0xc0, 0x34);
        SHOW_FRAME(0xca90, 0, 5);
        GUEST_CALL(JsrBody(cpu, 0xca95, BallStanceFacing));
        SLEEP(0xca98, 15);
        TASK_HALT(0xca9f);
        GUEST_CALL(PlaySound(cpu, 0xcaa2, SOUND_LAND));
        LdyDp(cpu, 0xcaa9, DP_TASK);
        SLEEP(0xcaab, 7);
    }
    /* Show the ball again and tell the aiming task. */
    LdxAbs(cpu, 0xcab2, PLAYER_WORD);
    SetAbsX(cpu, 0xcab5, ACTOR_POSE, 0);
    SetAbs(cpu, 0xcabb, METER_TASK, 0xffff);
    LdyDp(cpu, 0xcac1, DP_TASK);
    JmpLong(cpu, 0xcac3, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:CAC7: Y = the task. Its standing picture: 7 if the player's ball faces directions 7 to
 * 14, else 6. */
static RecompReturn BallStanceFacing(CpuState *cpu) {
    LdaImm(cpu, 0xcac7, STANCE_LEFT);
    Phy(cpu, 0xcaca);
    LdyAbs(cpu, 0xcacb, PLAYER_WORD);
    LdxAbsY(cpu, 0xcace, PLAYER_FACING_FINE);
    Ply(cpu, 0xcad1);
    CpxImm(cpu, 0xcad2, 7);
    if (!Bcc(cpu, 0xcad5)) {
        CpxImm(cpu, 0xcad7, 0xf);
        if (!Bcs(cpu, 0xcada)) LdaImm(cpu, 0xcadc, STANCE_RIGHT);
    }
    StaAbsY(cpu, 0xcadf, TASK_ANIMATION);
    return Rts(cpu, 0xcae2);
}

/* $84:CAEE: Task $19: the puff of a shot, at the ball of the player on turn. Six pictures,
 * then end. */
static RecompReturn ShotPuffTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xcaee, PLAYER_WORD);
    LdaAbsX(cpu, 0xcaf1, BALL_SPRITE_X);
    StaAbsY(cpu, 0xcaf4, TASK_X);
    LdaAbsX(cpu, 0xcaf7, BALL_SPRITE_Y);
    StaAbsY(cpu, 0xcafa, TASK_Y);
    LdaAbsX(cpu, 0xcafd, BALL_BUCKET);
    StaAbsY(cpu, 0xcb00, TASK_SPRITE_BUCKET);
    SetAbsY(cpu, 0xcb03, TASK_LAYOUTS, LAYOUTS_SHOT_PUFF);
    SetAbsY(cpu, 0xcb09, TASK_ANIMATION, 0);
    SLEEP(0xcb0f, 1);
    IncTask(cpu, 0xcb16, TASK_ANIMATION);
    SLEEP(0xcb1a, 1);
    IncTask(cpu, 0xcb21, TASK_ANIMATION);
    SLEEP(0xcb25, 3);
    IncTask(cpu, 0xcb2c, TASK_ANIMATION);
    SLEEP(0xcb30, 2);
    IncTask(cpu, 0xcb37, TASK_ANIMATION);
    SLEEP(0xcb3b, 1);
    IncTask(cpu, 0xcb42, TASK_ANIMATION);
    SLEEP(0xcb46, 1);
    LdyDp(cpu, 0xcb4d, DP_TASK);
    JmpLong(cpu, 0xcb4f, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:CB53: Task $18, while the power of a shot builds up: the ball glows. METER_TASK holds
 * it. It ends 20 frames after button A or the shot, restores palette and picture of the ball
 * and sets METER_TASK to $FFFF. */
static RecompReturn PowerGlowTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0xcb53, 0x84cbcf);   /* PowerGlowUpdate */
    /* The palette by player, and one of its own under water. */
    LdyAbs(cpu, 0xcb5f, PLAYER_WORD);
    if (!Bne(cpu, 0xcb62)) {
        LdxImm(cpu, 0xcb64, GLOW_PALETTES);
        LdaAbsY(cpu, 0xcb67, PLAYER_IN_WATER);
        if (!Beq(cpu, 0xcb6a)) {
            LdxImm(cpu, 0xcb6c, GLOW_PALETTES_WATER);
            Bra(cpu, 0xcb6f);
        }
    } else {
        LdxImm(cpu, 0xcb71, GLOW_PALETTES_2);
        LdaAbsY(cpu, 0xcb74, PLAYER_IN_WATER);
        if (!Beq(cpu, 0xcb77)) LdxImm(cpu, 0xcb79, GLOW_PALETTES_WATER);
    }
    LdyDp(cpu, 0xcb7c, DP_TASK);
    Txa(cpu, 0xcb7e);
    StaAbsY(cpu, 0xcb7f, TASK_WORD_B);
    for (;;) {
        /* Until button A is pressed or the shot has started. */
        LdaAbs(cpu, 0xcb82, PAD_PRESSED);
        AndImm(cpu, 0xcb85, BUTTON_A);
        if (Bne(cpu, 0xcb88)) break;
        LdaAbs(cpu, 0xcb8a, SHOT_STARTED);
        CmpImm(cpu, 0xcb8d, SHOT_FLIES);
        if (Beq(cpu, 0xcb90)) break;
        SLEEP(0xcb92, 0);
        Bra(cpu, 0xcb99);
    }
    /* Stop the glow; it stays for 20 more frames. */
    SetAbsY(cpu, 0xcb9b, TASK_CALLBACK_PC, 0);
    SLEEP(0xcba1, 19);
    /* The ordinary palette and picture of the ball. */
    LdaImm(cpu, 0xcba8, BALL_PALETTE);
    LdxImm(cpu, 0xcbab, 0xccc7);
    LdyAbs(cpu, 0xcbae, TURN);
    if (!Beq(cpu, 0xcbb1)) {
        LdaImm(cpu, 0xcbb3, BALL_PALETTE_2);
        LdxImm(cpu, 0xcbb6, 0xcd21);
    }
    Phx(cpu, 0xcbb9);
    JSL_AWAY(0xcbba, 0x80d2fe);   /* PaletteLoad */
    Pla(cpu, 0xcbbe);
    GUEST_CALL(JslGuest(cpu, 0xcbbf, 0x808696));   /* KdcHleUploadListQueue */
    SetAbs(cpu, 0xcbc3, METER_TASK, 0xffff);
    LdyDp(cpu, 0xcbc9, DP_TASK);
    JmpLong(cpu, 0xcbcb, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:CBCF: Update while the power changes: give the ball the colors of row POWER / 4 of the
 * glow palette, and upload the picture that belongs to it. */
static RecompReturn PowerGlowUpdate(CpuState *cpu) {
    /* Row 8 is for full power. */
    LdaAbs(cpu, 0xcbcf, POWER);
    CmpAbs(cpu, 0xcbd2, POWER_MAX);
    if (!Bcc(cpu, 0xcbd5)) {
        LdaImm(cpu, 0xcbd7, FULL_POWER_ROW);
        Bra(cpu, 0xcbda);
    } else {
        LsrA(cpu, 0xcbdc);
        LsrA(cpu, 0xcbdd);
        Tax(cpu, 0xcbde);
        LdaLongX(cpu, 0xcbdf, POWER_GLOW_ROWS);
        AndImm(cpu, 0xcbe3, 0xff);
    }
    /* A row has seven colors. */
    OraImm(cpu, 0xcbe6, 0xe00);
    StaLong(cpu, 0xcbe9, WRMPYA);
    LdaAbsY(cpu, 0xcbed, TASK_WORD_B);
    AddLong(cpu, 0xcbf0, RDMPYL);
    Tax(cpu, 0xcbf5);
    /* Copy it over the ball's colors. */
    LdyImm(cpu, 0xcbf6, BALL_COLORS);
    LdaAbs(cpu, 0xcbf9, TURN);
    if (!Beq(cpu, 0xcbfc)) LdyImm(cpu, 0xcbfe, BALL_COLORS_2);
    LdaImm(cpu, 0xcc01, 0xe);
    GUEST_CALL(JslGuest(cpu, 0xcc04, 0x8090c8));   /* KdcHlePaletteCopy */
    /* The picture, from the player's list of uploads. */
    LdaAbs(cpu, 0xcc08, POWER);
    LsrA(cpu, 0xcc0b);
    LsrA(cpu, 0xcc0c);
    AslA(cpu, 0xcc0d);
    Tax(cpu, 0xcc0e);
    LdaAbs(cpu, 0xcc0f, TURN);
    if (!Bne(cpu, 0xcc12)) {
        LdaLongX(cpu, 0xcc14, POWER_PICTURES);
        GUEST_CALL(JslGuest(cpu, 0xcc18, 0x808696));   /* KdcHleUploadListQueue */
        return Rtl(cpu, 0xcc1c);
    }
    LdaLongX(cpu, 0xcc1d, POWER_PICTURES_PLAYER_2);
    GUEST_CALL(JslGuest(cpu, 0xcc21, 0x808696));   /* KdcHleUploadListQueue */
    return Rtl(cpu, 0xcc25);
}

const KdcRoutine kdc_ball_marks_routines[] = {
    { 0x84ba95, 0, 0, TeeMarkerTask, RESUMES(0xbaae, 0xbab9, 0xbac4, 0xbaeb) },
    { 0x84baed, 3, 0, ReadySignColorsTask, RESUMES(0xbb00, 0xbb0d) },
    { 0x84bb1c, 2, 0, ReadySignColorsSet, NULL },
    { 0x84c3e1, 0, 0, FullPowerStarsTask, NULL },
    { 0x84c400, 3, 0, FullPowerStarsStart, NULL },
    { 0x84c444, 3, 0, FullPowerStarDown, RESUMES(0xc456, 0xc45b, 0xc460, 0xc465, 0xc46a, 0xc46f,
        0xc481, 0xc486, 0xc48b, 0xc490, 0xc495, 0xc49a, 0xc4a6, 0xc4ab, 0xc4b0, 0xc4b5, 0xc4ba) },
    { 0x84c4c0, 3, 0, FullPowerStarDownRight, RESUMES(0xc4d2, 0xc4d7, 0xc4dc, 0xc4ee, 0xc4f3,
        0xc4f8, 0xc4fd, 0xc502, 0xc507, 0xc50c, 0xc511, 0xc516, 0xc522, 0xc527, 0xc52c) },
    { 0x84c532, 3, 0, FullPowerStarRight, RESUMES(0xc544, 0xc549, 0xc54e, 0xc553, 0xc558, 0xc55d,
        0xc56f, 0xc574, 0xc579, 0xc57e, 0xc583, 0xc588, 0xc594, 0xc599, 0xc59e, 0xc5a3) },
    { 0x84c5a9, 3, 0, FullPowerStarUpRight, RESUMES(0xc5bb, 0xc5c0, 0xc5c5, 0xc5d7, 0xc5dc, 0xc5e1,
        0xc5e6, 0xc5eb, 0xc5f0, 0xc5f5, 0xc5fa, 0xc5ff, 0xc60b, 0xc610, 0xc615) },
    { 0x84c61b, 3, 0, FullPowerStarUp, RESUMES(0xc62d, 0xc632, 0xc637, 0xc63c, 0xc641, 0xc646,
        0xc658, 0xc65d, 0xc662, 0xc667, 0xc66c, 0xc671, 0xc67d, 0xc682, 0xc687, 0xc68c, 0xc691) },
    { 0x84c697, 3, 0, FullPowerStarUpLeft, RESUMES(0xc6a9, 0xc6ae, 0xc6b3, 0xc6c5, 0xc6ca, 0xc6cf,
        0xc6d4, 0xc6d9, 0xc6de, 0xc6e3, 0xc6e8, 0xc6ed, 0xc6f9, 0xc6fe, 0xc703) },
    { 0x84c709, 3, 0, FullPowerStarLeft, RESUMES(0xc71b, 0xc720, 0xc725, 0xc72a, 0xc72f, 0xc734,
        0xc746, 0xc74b, 0xc750, 0xc755, 0xc75a, 0xc75f, 0xc76b, 0xc770, 0xc775, 0xc77a) },
    { 0x84c780, 3, 0, FullPowerStarDownLeft, RESUMES(0xc792, 0xc797, 0xc79c, 0xc7ae, 0xc7b3,
        0xc7b8, 0xc7bd, 0xc7c2, 0xc7c7, 0xc7cc, 0xc7d1, 0xc7d6, 0xc7e2, 0xc7e7, 0xc7ec) },
    { 0x84c7f2, 0, 0, NoEnergyMarkTask, RESUMES(0xc7f9, 0xc830, 0xc841) },
    { 0x84c84c, 3, 0, NoEnergyMarkFollow, NULL },
    { 0x84c88c, 0, 0, KnockedOutMarkTask, RESUMES(0xc8c5, 0xc8d2, 0xc8ea, 0xc8f7) },
    { 0x84c901, 3, 0, KnockedOutMarkCheck, NULL },
    { 0x84c928, 3, 0, AbilityStarTask, RESUMES(0xc944, 0xc94f, 0xc95c, 0xc967, 0xc972, 0xc97d,
        0xc98a, 0xc995, 0xc9a0, 0xc9ab, 0xc9b6, 0xc9c1) },
    { 0x84c9c7, 3, 0, BallStanceTask, RESUMES(0xca2e, 0xca33, 0xca56, 0xca81, 0xca95, 0xca9f,
        0xcab2) },
    { 0x84cac7, 2, 0, BallStanceFacing, NULL },
    { 0x84caee, 3, 0, ShotPuffTask, RESUMES(0xcb16, 0xcb21, 0xcb2c, 0xcb37, 0xcb42, 0xcb4d) },
    { 0x84cb53, 3, 0, PowerGlowTask, RESUMES(0xcb99, 0xcba8, 0xcbbe) },
    { 0x84cbcf, 3, 0, PowerGlowUpdate, NULL },
};
const unsigned kdc_ball_marks_routine_count =
    sizeof(kdc_ball_marks_routines) / sizeof(kdc_ball_marks_routines[0]);
