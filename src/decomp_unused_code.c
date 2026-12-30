/* Routines that nothing in the game is known to call.
 *
 * They were found by reading the gaps between the code that is reached. No call, jump, table
 * or script names them, but a stored address could have been missed. Most are older or
 * alternative forms of routines next to them: parts of the ball physics that the finished
 * game does another way. Unused routines that sit among the code of another scene unit are
 * in that unit. The game does not need them; they are here so that no code of the ROM is
 * left out.
 *
 * docs/unused-code.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PRODUCT = 0x389e, PRODUCT_HIGH = 0x38a0,
    LOFT_LIMITS = 0x81b891, DIGIT_SPRITES = 0x89b247,

    /* Direct page. */
    OBJECT = 0x4c, ORDER_SHIFT = 0x56,

    /* Values. */
    LIMIT_MOST = 0x3c, SLOPE_STEP = 0x1e00, MARK = 0x9999, NO_LIMIT = 0xffff,
};

static RecompReturn WindStepOff(CpuState *cpu);
static RecompReturn BeltKindTest(CpuState *cpu);
static RecompReturn SpinnerKindTest(CpuState *cpu);
static RecompReturn NumberDrawSprites(CpuState *cpu);

/* $81:8BE1: A = signed speed. Returns A = the speed times FRICTION, rounded away from the
 * way the product was cut. A negative speed keeps its sign bits. */
static RecompReturn FrictionScaleRounded(CpuState *cpu) {
    Tay(cpu, 0x8be1);
    if (!Bpl(cpu, 0x8be2)) {
        LdxAbs(cpu, 0x8be4, FRICTION);
        GUEST_CALL(JslGuest(cpu, 0x8be7, AT(KdcHleMultiplySigned)));
        AslAbs(cpu, 0x8beb, PRODUCT);
        LdaAbs(cpu, 0x8bee, PRODUCT_HIGH);
        RolA(cpu, 0x8bf1);
        AddImm(cpu, 0x8bf2, 0xff80);
        Xba(cpu, 0x8bf6);
        OraImm(cpu, 0x8bf7, 0xff00);
        return Rtl(cpu, 0x8bfa);
    }
    LdxAbs(cpu, 0x8bfb, FRICTION);
    GUEST_CALL(JslGuest(cpu, 0x8bfe, AT(KdcHleMultiplySigned)));
    AslAbs(cpu, 0x8c02, PRODUCT);
    LdaAbs(cpu, 0x8c05, PRODUCT_HIGH);
    RolA(cpu, 0x8c08);
    AddImm(cpu, 0x8c09, 0x80);
    Xba(cpu, 0x8c0d);
    AndImm(cpu, 0x8c0e, 0xff);
    return Rtl(cpu, 0x8c11);
}

/* $81:8D53: On the ground with spin: take 1/64 of SPIN_Y and one more off it. Below $40 the
 * spin is over and all of it is cleared. */
static RecompReturn SpinSlow(CpuState *cpu) {
    enum { LOST_SPIN = 0x00 };
    LdaAbs(cpu, 0x8d53, LOFT);
    if (Bne(cpu, 0x8d56)) return Rtl(cpu, 0x8d68);
    LdaAbs(cpu, 0x8d58, SPINNING);
    if (Beq(cpu, 0x8d5b)) return Rtl(cpu, 0x8d68);
    Bra(cpu, 0x8d5d);
    goto slow_down;
    for (;;) {
        StzAbs(cpu, 0x8d5f, SPINNING);
        StzAbs(cpu, 0x8d62, SPIN_X);
        StzAbs(cpu, 0x8d65, SPIN_Y);
        for (;;) {
            return Rtl(cpu, 0x8d68);
        slow_down:
            LdaAbs(cpu, 0x8d69, SPIN_Y);
            if (Bmi(cpu, 0x8d6c)) break;
            for (unsigned i = 0; i < 6; ++i)
                LsrA(cpu, (uint16_t)(0x8d6e + i));
            IncA(cpu, 0x8d74);
            StaDp(cpu, 0x8d75, LOST_SPIN);
            LdaAbs(cpu, 0x8d77, SPIN_Y);
            SubDp(cpu, 0x8d7a, LOST_SPIN);
            StaAbs(cpu, 0x8d7d, SPIN_Y);
            if (Bmi(cpu, 0x8d80)) {
                StzAbs(cpu, 0x8d5f, SPINNING);
                StzAbs(cpu, 0x8d62, SPIN_X);
                StzAbs(cpu, 0x8d65, SPIN_Y);
                return Rtl(cpu, 0x8d68);
            }
            CmpImm(cpu, 0x8d82, 0x40);
            if (Bcc(cpu, 0x8d85)) {
                StzAbs(cpu, 0x8d5f, SPINNING);
                StzAbs(cpu, 0x8d62, SPIN_X);
                StzAbs(cpu, 0x8d65, SPIN_Y);
                return Rtl(cpu, 0x8d68);
            }
            Bra(cpu, 0x8d87);
        }
        EorImm(cpu, 0x8d89, 0xffff);
        IncA(cpu, 0x8d8c);
        for (unsigned i = 0; i < 6; ++i)
            LsrA(cpu, (uint16_t)(0x8d8d + i));
        IncA(cpu, 0x8d93);
        StaDp(cpu, 0x8d94, LOST_SPIN);
        LdaAbs(cpu, 0x8d96, SPIN_Y);
        AddDp(cpu, 0x8d99, LOST_SPIN);
        StaAbs(cpu, 0x8d9c, SPIN_Y);
        if (!Bpl(cpu, 0x8d9f)) {
            EorImm(cpu, 0x8da1, 0xffff);
            CmpImm(cpu, 0x8da4, 0x40);
            if (!Bcc(cpu, 0x8da7)) break;
        }
    }
    Bra(cpu, 0x8da9);
    return Rtl(cpu, 0x8d68);
}

/* $81:8E5B: Update the ball's heading as $81:8E60 does, but only if there is none yet. */
static RecompReturn HeadingUpdateOnce(CpuState *cpu) {
    enum { OLD_HEADING_KEEP = 0x8e89 };
    LdaAbs(cpu, 0x8e5b, HEADING);
    if (Bpl(cpu, 0x8e5e)) return JumpAway(cpu, WITHIN(KdcHleBallHeadingUpdate, OLD_HEADING_KEEP));
    return KdcHleBallHeadingUpdate(cpu);
}

/* $81:93A0: Calls the routine that follows it, which is only an RTS. */
static RecompReturn WindStepFar(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x93a0, WindStepOff));
    return Rtl(cpu, 0x93a3);
}

/* $81:93A4: An RTS in front of $81:93A5, which switches that code off. */
static RecompReturn WindStepOff(CpuState *cpu) {
    return Rts(cpu, 0x93a4);
}

/* $81:93A5: After 16 calls, change the velocity in X and Y by a random amount of about half
 * a pixel per frame at most, in every frame. Its purpose is a guess: a gust of wind. */
static RecompReturn WindStep(CpuState *cpu) {
    IncAbs(cpu, 0x93a5, WIND_TIME);
    LdaAbs(cpu, 0x93a8, WIND_TIME);
    CmpImm(cpu, 0x93ab, 0x10);
    if (!Bcc(cpu, 0x93ae)) {
        GUEST_CALL(JslGuest(cpu, 0x93b0, AT(KdcHleRandom)));
        AndImm(cpu, 0x93b4, 0xff);
        SbcImm(cpu, 0x93b7, 0x7f);
        AdcAbs(cpu, 0x93ba, VELOCITY_X);
        StaAbs(cpu, 0x93bd, VELOCITY_X);
        GUEST_CALL(JslGuest(cpu, 0x93c0, AT(KdcHleRandom)));
        AndImm(cpu, 0x93c4, 0xff);
        SbcImm(cpu, 0x93c7, 0x7f);
        AdcAbs(cpu, 0x93ca, VELOCITY_Y);
        StaAbs(cpu, 0x93cd, VELOCITY_Y);
    }
    return Rts(cpu, 0x93d0);
}

/* $81:B0BE: Report EVENT_DROP of the ball step, then go on with the floor kind. */
static RecompReturn StepEventBelowFloor(CpuState *cpu) {
    enum { EVENT_DROP = 4, STEP_FLOOR_KIND = 0xb0c4 /* in the ball step of the aim preview */ };
    SetAbs(cpu, 0xb0be, STEP_EVENT, EVENT_DROP);
    return JumpAway(cpu, SAME_BANK(AT(StepEventBelowFloor), STEP_FLOOR_KIND));
}

/* $81:B6EC: A = sign of a slope. Returns A = 30 times a number from a table by loft, one
 * nibble for each sign, at most 60; $FFFF if the number is 15: no limit. X = 0. */
static RecompReturn LoftDistanceLimit(CpuState *cpu) {
    enum { SLOPE_SIGN = 0xb0 };
    StaDp(cpu, 0xb6ec, SLOPE_SIGN);
    LdxAbs(cpu, 0xb6ee, LOFT);
    LdaLongX(cpu, 0xb6f1, LOFT_LIMITS);
    /* A minus takes the high nibble, a plus the low one. */
    LdxDp(cpu, 0xb6f5, SLOPE_SIGN);
    if (!Bmi(cpu, 0xb6f7)) {
        AndImm(cpu, 0xb6f9, 0xf);
        Bra(cpu, 0xb6fc);
    } else {
        AndImm(cpu, 0xb6fe, 0xf0);
        for (unsigned i = 0; i < 4; ++i)
            LsrA(cpu, (uint16_t)(0xb701 + i));
    }
    CmpImm(cpu, 0xb705, 0xf);
    if (!Bne(cpu, 0xb708)) {
        LdaImm(cpu, 0xb70a, NO_LIMIT);
        return Rts(cpu, 0xb70d);
    }
    /* The multiplier takes both factors in one word: the number and 30. */
    OraImm(cpu, 0xb70e, SLOPE_STEP);
    StaLong(cpu, 0xb711, WRMPYA);
    for (unsigned i = 0; i < 4; ++i)
        Nop(cpu, (uint16_t)(0xb715 + i));
    LdaLong(cpu, 0xb719, RDMPYL);
    CmpImm(cpu, 0xb71d, 0x3d);
    if (!Bcc(cpu, 0xb720)) LdaImm(cpu, 0xb722, LIMIT_MOST);
    LdxImm(cpu, 0xb725, 0);
    return Rts(cpu, 0xb728);
}

/* $82:C852: OverWater ($82:C85F) for the floor that the player's ball rested on last. Carry
 * set: water. */
static RecompReturn WasOverWater(CpuState *cpu) {
    enum { TEST_KIND = 0xc867, NO_WATER = 0xc873 };
    LdaAbs(cpu, 0xc852, WATER_OFF);
    if (Bne(cpu, 0xc855)) return JumpAway(cpu, WITHIN(KdcHleFloorOverWater, NO_WATER));
    LdxAbs(cpu, 0xc857, OTHER_PLAYER);
    LdaAbsX(cpu, 0xc85a, PLAYER_FLOOR_KIND);
    Bra(cpu, 0xc85d);
    return JumpAway(cpu, WITHIN(KdcHleFloorOverWater, TEST_KIND));
}

/* $82:D965: IsCarriedByBelt ($82:D96A) for the floor before this one. */
static RecompReturn WasCarriedByBelt(CpuState *cpu) {
    LdaAbs(cpu, 0xd965, OLD_FLOOR_KIND);
    Bra(cpu, 0xd968);
    return BeltKindTest(cpu);
}

/* $82:D96D: A = floor kind. Carry set: a conveyor belt, and the ball is past its middle. */
static RecompReturn BeltKindTest(CpuState *cpu) {
    CmpImm(cpu, 0xd96d, 0x30);
    if (!Bcc(cpu, 0xd970)) {
        CmpImm(cpu, 0xd972, 0x3c);
        if (!Bcs(cpu, 0xd975)) {
            GUEST_CALL(JslGuest(cpu, 0xd977, AT(KdcHleFloorBeltHalfFar)));
            if (!Bmi(cpu, 0xd97b)) {
                Sec(cpu, 0xd97d);
                return Rts(cpu, 0xd97e);
            }
        }
    }
    Clc(cpu, 0xd97f);
    return Rts(cpu, 0xd980);
}

/* $82:D981: SpinnerKindTest for the floor before this one. */
static RecompReturn WasOnSpinner(CpuState *cpu) {
    LdaAbs(cpu, 0xd981, OLD_FLOOR_KIND);
    Bra(cpu, 0xd984);
    return SpinnerKindTest(cpu);
}

/* $82:D989: A = floor kind. Carry set: a floor that spins. */
static RecompReturn SpinnerKindTest(CpuState *cpu) {
    CmpImm(cpu, 0xd989, 0x70);
    if (!Bcc(cpu, 0xd98c)) {
        CmpImm(cpu, 0xd98e, 0x7c);
        if (!Bcs(cpu, 0xd991)) {
            Sec(cpu, 0xd993);
            return Rts(cpu, 0xd994);
        }
    }
    Clc(cpu, 0xd995);
    return Rts(cpu, 0xd996);
}

/* $82:E5B1: A step of the search for the drawing order in KdcHleAimObjectOrder: where the
 * point is not covered by the object, compare Y less X of both and change ORDER_SHIFT by
 * one: up if the object has more, else down. */
static RecompReturn OrderStepByDiagonal(CpuState *cpu) {
    enum {
        PLACE_X_FRACTION = 0x40, PLACE_X_CELL = 0x42, PLACE_Y_FRACTION = 0x44,
        PLACE_Y_CELL = 0x46, POINT_DEPTH = 0x62,
        /* Places in the search. IS_OVER_OBJECT is a routine: carry clear if the point is over
         * the picture of the object. */
        NEXT_OBJECT = 0xe4b9, ORDER_FOUND = 0xe4c8, IS_OVER_OBJECT = 0xe5e5,
    };
    GUEST_RESUMABLE {
    JSR_AWAY(0xe5b1, WITHIN(OrderStepByDiagonal, IS_OVER_OBJECT));
    if (!Bcs(cpu, 0xe5b4)) {
        /* Y less X of the point; $4000 more keeps the comparison free of signs. */
        LdaDp(cpu, 0xe5b6, PLACE_Y_FRACTION);
        SubDp(cpu, 0xe5b8, PLACE_X_FRACTION);
        LdaDp(cpu, 0xe5bb, PLACE_Y_CELL);
        SbcDp(cpu, 0xe5bd, PLACE_X_CELL);
        AddImm(cpu, 0xe5bf, 0x4000);
        StaDp(cpu, 0xe5c3, POINT_DEPTH);
        LdxDp(cpu, 0xe5c5, OBJECT);
        LdaAbsX(cpu, 0xe5c7, OBJECT_Y);
        SubAbsX(cpu, 0xe5ca, OBJECT_X);
        AddImm(cpu, 0xe5ce, 0x4000);
        CmpDp(cpu, 0xe5d2, POINT_DEPTH);
        if (!Beq(cpu, 0xe5d4)) {
            if (Bcs(cpu, 0xe5d6)) {
                IncDp(cpu, 0xe5dd, ORDER_SHIFT);
                JmpAbs(cpu, 0xe5df);
                return JumpAway(cpu, WITHIN(KdcHleAimObjectOrder, ORDER_FOUND));
            }
        }
        DecDp(cpu, 0xe5d8, ORDER_SHIFT);
        JmpAbs(cpu, 0xe5da);
        return JumpAway(cpu, WITHIN(KdcHleAimObjectOrder, ORDER_FOUND));
    }
    JmpAbs(cpu, 0xe5e2);
    return JumpAway(cpu, WITHIN(KdcHleAimObjectOrder, NEXT_OBJECT));
    }
}

/* $82:E6A0: Reads whether terrain has its own drawing buckets, and returns either way. */
static RecompReturn TerrainBucketsTest(CpuState *cpu) {
    LdaAbs(cpu, 0xe6a0, FINAL_BATTLE);
    if (!Bne(cpu, 0xe6a3)) return Rtl(cpu, 0xe6a5);
    return Rtl(cpu, 0xe6a6);
}

/* $82:E6A7: Reflect the ball from the middle of its cell and keep the vertical velocity. */
static RecompReturn ReflectKeepHeight(CpuState *cpu) {
    LdaAbs(cpu, 0xe6a7, VELOCITY_Z);
    Pha(cpu, 0xe6aa);
    GUEST_CALL(JslGuest(cpu, 0xe6ab, AT(KdcHleObstacleReflectFromCellCenter)));
    Pla(cpu, 0xe6af);
    StaAbs(cpu, 0xe6b0, VELOCITY_Z);
    return Rtl(cpu, 0xe6b3);
}

/* $82:EDC7: Returns A = the quarter of its cell that the ball is in: bit 0 the far half in
 * X, bit 1 the far half in Y. */
static RecompReturn CellQuarter(CpuState *cpu) {
    enum { QUARTER = 0xb0 };
    StzDp(cpu, 0xedc7, QUARTER);
    LdaAbs(cpu, 0xedc9, Y_FRACTION);
    AslA(cpu, 0xedcc);
    RolDp(cpu, 0xedcd, QUARTER);
    LdaAbs(cpu, 0xedcf, X_FRACTION);
    AslA(cpu, 0xedd2);
    RolDp(cpu, 0xedd3, QUARTER);
    LdaDp(cpu, 0xedd5, QUARTER);
    return Rtl(cpu, 0xedd7);
}

/* $82:F302: Fill the live ball's state with $9999. Looks like a test aid: whatever is used
 * before it is set shows up. */
static RecompReturn BallStateMark(CpuState *cpu) {
    LdxAbs(cpu, 0xf302, LIVE_PLAYER);
    SetAbs(cpu, 0xf305, AIM_ANGLE, MARK);
    StaAbs(cpu, 0xf30b, LOFT);
    StaAbs(cpu, 0xf30e, CUP_DEPTH);
    StaAbs(cpu, 0xf311, ABILITY);
    for (unsigned i = 0; i < 4; ++i)
        StaAbs(cpu, (uint16_t)(0xf314 + 3 * i), (uint16_t)(SPIN_X + 2 * i));
    StaAbs(cpu, 0xf320, AIRBORNE);
    for (unsigned i = 0; i < 6; ++i)
        StaAbs(cpu, (uint16_t)(0xf323 + 3 * i), (uint16_t)(X_FRACTION + 2 * i));
    StaAbs(cpu, 0xf335, VELOCITY_X);
    StaAbs(cpu, 0xf338, VELOCITY_Y);
    StaAbs(cpu, 0xf33b, VELOCITY_Z);
    for (unsigned i = 0; i < 8; ++i)
        StaAbs(cpu, (uint16_t)(0xf33e + 3 * i), (uint16_t)(CELL + 2 * i));
    for (unsigned i = 0; i < 11; ++i)
        StaAbs(cpu, (uint16_t)(0xf356 + 3 * i), (uint16_t)(DEFAULT_FRICTION + 2 * i));
    StaAbs(cpu, 0xf377, STOP_SPEED);
    StaAbs(cpu, 0xf37a, AIR_STEPS);
    StaAbs(cpu, 0xf37d, SINKING);
    for (unsigned i = 0; i < 8; ++i)
        StaAbs(cpu, (uint16_t)(0xf380 + 3 * i), (uint16_t)(BALL_PICTURE_X_FRACTION + 2 * i));
    return Rtl(cpu, 0xf398);
}

/* $83:B190: A = number. Draw its last three digits as sprites at the top left. Keeps A, X
 * and Y. */
static RecompReturn CourseNumberDrawLeft(CpuState *cpu) {
    Pha(cpu, 0xb190);
    Phx(cpu, 0xb191);
    Phy(cpu, 0xb192);
    LdxImm(cpu, 0xb193, 0x18);
    LdyImm(cpu, 0xb196, 0x20);
    GUEST_CALL(JslBody(cpu, 0xb199, NumberDrawSprites));
    Ply(cpu, 0xb19d);
    Plx(cpu, 0xb19e);
    Pla(cpu, 0xb19f);
    return Rtl(cpu, 0xb1a0);
}

/* $83:B1A1: The same at the top right. */
static RecompReturn CourseNumberDrawRight(CpuState *cpu) {
    Pha(cpu, 0xb1a1);
    Phx(cpu, 0xb1a2);
    Phy(cpu, 0xb1a3);
    LdxImm(cpu, 0xb1a4, 0xd0);
    LdyImm(cpu, 0xb1a7, 0x20);
    GUEST_CALL(JslBody(cpu, 0xb1aa, NumberDrawSprites));
    Ply(cpu, 0xb1ae);
    Plx(cpu, 0xb1af);
    Pla(cpu, 0xb1b0);
    return Rtl(cpu, 0xb1b1);
}

/* $83:B1B2: A = number, X and Y = place. Draw its last three digits as sprites, 8 pixels
 * apart. */
static RecompReturn NumberDrawSprites(CpuState *cpu) {
    enum {
        HUNDREDS = 0x42, TENS = 0x43, ONES = 0x44,  /* from NumberToDigits */
        DIGIT_X = 0xb2, DIGIT_Y = 0xb4,
        NEW_LAYOUT = 0xc0, NEW_X = 0xc2,            /* for KdcSpriteQueueEnqueue */
    };
    StxDp(cpu, 0xb1b2, DIGIT_X);
    StyDp(cpu, 0xb1b4, DIGIT_Y);
    GUEST_CALL(JslBody(cpu, 0xb1b6, NumberToDigits));
    LdaDp(cpu, 0xb1ba, HUNDREDS);
    AndImm(cpu, 0xb1bc, 0xff);
    LdaWordTable(cpu, 0xb1bf, DIGIT_SPRITES);
    StaDp(cpu, 0xb1c5, NEW_LAYOUT);
    LdaDp(cpu, 0xb1c7, DIGIT_X);
    StaDp(cpu, 0xb1c9, NEW_X);
    LdyDp(cpu, 0xb1cb, DIGIT_Y);
    LdaImm(cpu, 0xb1cd, 0);
    GUEST_CALL(JslGuest(cpu, 0xb1d0, AT(KdcSpriteQueueEnqueue)));
    LdaImm(cpu, 0xb1d4, 8);
    AddDp(cpu, 0xb1d7, DIGIT_X);
    StaDp(cpu, 0xb1da, DIGIT_X);
    StaDp(cpu, 0xb1dc, NEW_X);
    LdaDp(cpu, 0xb1de, TENS);
    AndImm(cpu, 0xb1e0, 0xff);
    LdaWordTable(cpu, 0xb1e3, DIGIT_SPRITES);
    StaDp(cpu, 0xb1e9, NEW_LAYOUT);
    LdyDp(cpu, 0xb1eb, DIGIT_Y);
    LdaImm(cpu, 0xb1ed, 0);
    GUEST_CALL(JslGuest(cpu, 0xb1f0, AT(KdcSpriteQueueEnqueue)));
    LdaImm(cpu, 0xb1f4, 8);
    AddDp(cpu, 0xb1f7, DIGIT_X);
    StaDp(cpu, 0xb1fa, DIGIT_X);
    StaDp(cpu, 0xb1fc, NEW_X);
    LdaDp(cpu, 0xb1fe, ONES);
    AndImm(cpu, 0xb200, 0xff);
    LdaWordTable(cpu, 0xb203, DIGIT_SPRITES);
    StaDp(cpu, 0xb209, NEW_LAYOUT);
    LdyDp(cpu, 0xb20b, DIGIT_Y);
    LdaImm(cpu, 0xb20d, 0);
    return JmlBody(cpu, 0xb210, KdcSpriteQueueEnqueue);
}

/* $85:AD9A: Free the running task. An end of a task that no branch leads to. */
static RecompReturn TaskEndHere(CpuState *cpu) {
    LdyDp(cpu, 0xad9a, DP_TASK);
    return JmlBody(cpu, 0xad9c, KdcHleTaskFree);
}

/* $87:E9F2: Queue the uploads of all three parts of the machine that have changed. */
static RecompReturn BattleBossPartsQueue(CpuState *cpu) {
    LdaAbs(cpu, 0xe9f2, BOSS_PART_A);
    GUEST_CALL(JslBody(cpu, 0xe9f5, BattleBossPartQueue));
    StaAbs(cpu, 0xe9f9, BOSS_PART_A);
    LdaAbs(cpu, 0xe9fc, BOSS_PART_B);
    GUEST_CALL(JslBody(cpu, 0xe9ff, BattleBossPartQueue));
    StaAbs(cpu, 0xea03, BOSS_PART_B);
    LdaAbs(cpu, 0xea06, BOSS_PART_C);
    GUEST_CALL(JslBody(cpu, 0xea09, BattleBossPartQueue));
    StaAbs(cpu, 0xea0d, BOSS_PART_C);
    return Rtl(cpu, 0xea10);
}

const KdcRoutine kdc_unused_code_routines[] = {
    { 0x818be1, 3, 0, FrictionScaleRounded, NULL },
    { 0x818d53, 3, 0, SpinSlow, NULL },
    { 0x818e5b, 3, 0, HeadingUpdateOnce, NULL },
    { 0x8193a0, 3, 0, WindStepFar, NULL },
    { 0x8193a4, 2, 0, WindStepOff, NULL },
    { 0x8193a5, 2, 0, WindStep, NULL },
    { 0x81b0be, 0, 0, StepEventBelowFloor, NULL },
    { 0x81b6ec, 2, 0, LoftDistanceLimit, NULL },
    { 0x82c852, 0, 0, WasOverWater, NULL },
    { 0x82d965, 2, 0, WasCarriedByBelt, NULL },
    { 0x82d96d, 2, 0, BeltKindTest, NULL },
    { 0x82d981, 2, 0, WasOnSpinner, NULL },
    { 0x82d989, 2, 0, SpinnerKindTest, NULL },
    { 0x82e5b1, 0, 0, OrderStepByDiagonal, RESUMES(0xe5b4) },
    { 0x82e6a0, 3, 0, TerrainBucketsTest, NULL },
    { 0x82e6a7, 3, 0, ReflectKeepHeight, NULL },
    { 0x82edc7, 3, 0, CellQuarter, NULL },
    { 0x82f302, 3, 0, BallStateMark, NULL },
    { 0x83b190, 3, 0, CourseNumberDrawLeft, NULL },
    { 0x83b1a1, 3, 0, CourseNumberDrawRight, NULL },
    { 0x83b1b2, 3, 0, NumberDrawSprites, NULL },
    { 0x85ad9a, 3, 0, TaskEndHere, NULL },
    { 0x87e9f2, 3, 0, BattleBossPartsQueue, NULL },
};
const unsigned kdc_unused_code_routine_count =
    sizeof(kdc_unused_code_routines) / sizeof(kdc_unused_code_routines[0]);
