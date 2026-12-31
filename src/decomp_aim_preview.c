/* The aiming preview, $81:A956-$81:AE35 and $81:AF82-$81:B454: the dotted path that
 * shows where a shot will go.
 *
 * While the player aims, the path is worked out again whenever the aim, loft or spin
 * has changed. The original runs a second, shorter copy of the ball physics on the live
 * ball record: it calls the same cell, wall and bounce routines as decomp_ball_physics.c
 * but knows only two kinds of special floor, bumpers and water. The guide ignores ice,
 * belts, vents, sand, boosters and the rest.
 *
 * PREVIEW_KIND chooses among three paths: 0 rolls, 1 flies to the first bounce, and 2
 * follows a lofted shot from bounce to bounce. Every third step (fifth for kind 2)
 * leaves a point, and each leg ends in a marker. A long path takes several frames; a
 * deadline then returns to the interpreter, which re-enters the routines registered
 * for these addresses. */
#include "character_archetypes.h"
#include "decomp_aim_preview.h"

#include "decomp_ball_state.h"
#include "decomp_course_flow.h"
#include "decomp_scene_memory.h"

/* Bodies that this unit calls directly, for JslBody and JmlBody. */
enum {
    AT_ObjectOrder = AT(KdcHleAimObjectOrder),
    AT_ShotSpeed = AT(KdcHleAimShotSpeed),
    AT_LaunchVelocity = AT(KdcHleAimLaunch),
    AT_BallToFloor = AT(KdcHleAimBallToFloor),
    AT_PreviewPath = AT(KdcHleAimPath),
    AT_ViewAngle = AT(KdcHleAimViewAngle),
};

enum {                                           /* direct page */
    /* The course position to project. */
    PLACE_X_FRACTION = 0x40, PLACE_X_CELL = 0x42, PLACE_Y_FRACTION = 0x44,
    PLACE_Y_CELL = 0x46, PLACE_Z_FRACTION = 0x48, PLACE_Z_LEVEL = 0x4a,
    OBJECT = 0x4c, WIDTH = 0x4e, DEPTH = 0x50, RISE = 0x52, ORDER = 0x54,
    ORDER_SHIFT = 0x56, POINT_ACROSS = 0x5a, POINT_UP = 0x5c, OBJECT_ACROSS = 0x5e,
    OBJECT_UP = 0x60, OBJECT_ORDER = 0x58,       /* of what lies in front of the object */
    SURFACE_INDEX = 0x80, DRAG_X = 0x88, DRAG_Y = 0x8a, TEMP = 0xb0,
    LAUNCH_LOFT = 0x00, GROUND_SPEED = 0x02, STRENGTH = 0x04,
    BALL_Y_FRACTION = 0xb0,
    /* Points and markers: the word offset in their arrays, and the sprite list. */
    ART = 0x10, POINT_INDEX = 0x14, MARKER_INDEX = 0x14,
};
enum {
    POINT_X = 0xbb46, POINT_Y = 0xc346, POINT_Z = 0xcb46,

    /* Sprite lists of the points and markers. */
    ART_POINT_AIR_WET = 0x8f39, ART_POINT_GROUND_WET = 0x8f52, ART_BALL = 0x8f57,
    ART_BALL_ALTERNATE = 0x8f61, ART_IN_WATER = 0x8f6b, ART_EDGE = 0x8f75,

    MAX_STEP_UP = 0x2d41,            /* the ball climbs an edge lower than this */

    /* STEP_EVENT: what happened in a step. */
    EVENT_BOUNCE = 1, EVENT_WALL = 2, EVENT_EDGE = 3, EVENT_DROP = 4,

    /* PREVIEW_KIND */
    PATH_ROLLS = 0, PATH_FLIES = 1, PATH_BOUNCES = 2,
};

#define SLOPE_PULL_X 0x819e85u
#define SLOPE_PULL_Y 0x819e97u

static RecompReturn LaunchVelocityAt(CpuState *cpu);
static RecompReturn ObjectOrderFound(CpuState *cpu);
static RecompReturn RollPathOffCourse(CpuState *cpu);
static RecompReturn FlightPathOffCourse(CpuState *cpu);
static RecompReturn PreviewCompute(CpuState *cpu);

/* ---- The shot chosen --------------------------------------------------------- */

/* $81:C2E9. SHOT_SPEED for power A. */
static RecompReturn ShotSpeed(CpuState *cpu) {
    AslA(cpu, 0xc2e9);
    Tax(cpu, 0xc2ea);
    LdaLongX(cpu, 0xc2eb, SHOT_POWERS);
    LdyAbs(cpu, 0xc2ef, LOFT);
    if (!Beq(cpu, 0xc2f2)) {
        LdaLongX(cpu, 0xc2f4, SHOT_POWERS_LOFTED);
    }
    Tax(cpu, 0xc2f8);
    LdaLong(cpu, 0xc2f9, SHOT_SPEED_UNIT);
    GUEST_CALL(JslGuest(cpu, 0xc2fd, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xc301, PRODUCT_HIGH);
    RolAbs(cpu, 0xc304, PRODUCT);
    RolA(cpu, 0xc307);
    RolAbs(cpu, 0xc308, PRODUCT);
    RolA(cpu, 0xc30b);
    StaAbs(cpu, 0xc30c, SHOT_SPEED);
    KDC_TUNE_POINT(cpu, 0xc30f);
    return Rtl(cpu, 0xc30f);
}

/* $81:C1D5. Spin of the shot from the two spin settings: about the vertical axis for a
 * rolling ball, along and across the aim for a lofted one. */
static RecompReturn SpinFromChoice(CpuState *cpu) {
    /* CURL: a part of the spin; CURL_SPEED: what it is a part of for a lofted ball. */
    enum { CURL = 0x00, CURL_SPEED = 0x02, SIDE_CHOICE = 0x04, AHEAD_CHOICE = 0x06 };
    LdaAbs(cpu, 0xc1d5, SPIN_SIDE);
    StaDp(cpu, 0xc1d8, SIDE_CHOICE);
    LdaAbs(cpu, 0xc1da, SPIN_AHEAD);
    StaDp(cpu, 0xc1dd, AHEAD_CHOICE);
    StopSpin(cpu, 0xc1df);
    LdaAbs(cpu, 0xc1e8, LOFT);
    if (!Bne(cpu, 0xc1eb)) {
        LdxDp(cpu, 0xc1ed, SIDE_CHOICE);
        LdaLongX(cpu, 0xc1ef, ROLL_SPIN_SIDE);
        AndImm(cpu, 0xc1f3, 0x00ff);
        Tax(cpu, 0xc1f6);
        LdaLong(cpu, 0xc1f7, ROLL_SPIN_UNIT);
        GUEST_CALL(JslGuest(cpu, 0xc1fb, AT(KdcHleMultiplySignedByByte)));
        LdaAbs(cpu, 0xc1ff, PRODUCT_MID);
        StaAbs(cpu, 0xc202, SPIN_X);
        LdxDp(cpu, 0xc205, AHEAD_CHOICE);
        LdaLongX(cpu, 0xc207, ROLL_SPIN_AHEAD);
        AndImm(cpu, 0xc20b, 0x00ff);
        Tax(cpu, 0xc20e);
        LdaAbs(cpu, 0xc20f, SHOT_SPEED);
        GUEST_CALL(JslGuest(cpu, 0xc212, AT(KdcHleMultiplySignedByByte)));
        LdaAbs(cpu, 0xc216, PRODUCT_MID);
        StaAbs(cpu, 0xc219, SPIN_Y);
        OraAbs(cpu, 0xc21c, SPIN_X);
        StaAbs(cpu, 0xc21f, SPINNING);
        JmpAbs(cpu, 0xc222);
    } else {
        LdaAbs(cpu, 0xc225, SHOT_SPEED);
        LsrA(cpu, 0xc228);
        StaDp(cpu, 0xc229, CURL_SPEED);
        LsrA(cpu, 0xc22b);
        Clc(cpu, 0xc22c);
        AdcDp(cpu, 0xc22d, CURL_SPEED);
        AdcLong(cpu, 0xc22f, CURL_SPEED_BASE);
        AslA(cpu, 0xc233);
        StaDp(cpu, 0xc234, CURL_SPEED);
        LdaDp(cpu, 0xc236, AHEAD_CHOICE);
        AslA(cpu, 0xc238);
        Tax(cpu, 0xc239);
        LdaLongX(cpu, 0xc23a, CURL_AHEAD);
        if (!Beq(cpu, 0xc23e)) {
            LdxDp(cpu, 0xc240, CURL_SPEED);
            GUEST_CALL(JslGuest(cpu, 0xc242, AT(KdcHleMultiplySigned)));
            LdaAbs(cpu, 0xc246, AIM_ANGLE);
            GUEST_CALL(JslGuest(cpu, 0xc249, AT(KdcHleCosine)));
            Xba(cpu, 0xc24d);
            Tax(cpu, 0xc24e);
            LdaAbs(cpu, 0xc24f, PRODUCT_MID);
            StaDp(cpu, 0xc252, CURL);
            GUEST_CALL(JslGuest(cpu, 0xc254, AT(KdcHleMultiplySignedByByte)));
            LdaAbs(cpu, 0xc258, PRODUCT_MID);
            StaAbs(cpu, 0xc25b, SPIN_X);
            LdaAbs(cpu, 0xc25e, AIM_ANGLE);
            GUEST_CALL(JslGuest(cpu, 0xc261, AT(KdcHleSine)));
            Xba(cpu, 0xc265);
            Tax(cpu, 0xc266);
            LdaDp(cpu, 0xc267, CURL);
            GUEST_CALL(JslGuest(cpu, 0xc269, AT(KdcHleMultiplySignedByByte)));
            LdaAbs(cpu, 0xc26d, PRODUCT_MID);
            StaAbs(cpu, 0xc270, SPIN_Y);
            IncAbs(cpu, 0xc273, SPINNING);
        }
        LdxDp(cpu, 0xc276, SIDE_CHOICE);
        LdaLongX(cpu, 0xc278, CURL_SIDE);
        AndImm(cpu, 0xc27c, 0x00ff);
        if (!Beq(cpu, 0xc27f)) {
            Tax(cpu, 0xc281);
            LdaDp(cpu, 0xc282, CURL_SPEED);
            GUEST_CALL(JslGuest(cpu, 0xc284, AT(KdcHleMultiplySignedByByte)));
            LdaAbs(cpu, 0xc288, AIM_ANGLE);
            GUEST_CALL(JslGuest(cpu, 0xc28b, AT(KdcHleSine)));
            Xba(cpu, 0xc28f);
            Tax(cpu, 0xc290);
            LdaAbs(cpu, 0xc291, PRODUCT_MID);
            StaDp(cpu, 0xc294, CURL);
            GUEST_CALL(JslGuest(cpu, 0xc296, AT(KdcHleMultiplySignedByByte)));
            LdaAbs(cpu, 0xc29a, PRODUCT_MID);
            Clc(cpu, 0xc29d);
            AdcAbs(cpu, 0xc29e, SPIN_X);
            StaAbs(cpu, 0xc2a1, SPIN_X);
            LdaAbs(cpu, 0xc2a4, AIM_ANGLE);
            GUEST_CALL(JslGuest(cpu, 0xc2a7, AT(KdcHleCosine)));
            NegateA(cpu, 0xc2ab);
            Xba(cpu, 0xc2af);
            Tax(cpu, 0xc2b0);
            LdaDp(cpu, 0xc2b1, CURL);
            GUEST_CALL(JslGuest(cpu, 0xc2b3, AT(KdcHleMultiplySignedByByte)));
            LdaAbs(cpu, 0xc2b7, PRODUCT_MID);
            Clc(cpu, 0xc2ba);
            AdcAbs(cpu, 0xc2bb, SPIN_Y);
            StaAbs(cpu, 0xc2be, SPIN_Y);
            IncAbs(cpu, 0xc2c1, SPINNING);
        }
    }
    KDC_TUNE_POINT(cpu, 0xc2c4);
    LdxAbs(cpu, 0xc2c4, TURN_PLAYER);
    LdaAbs(cpu, 0xc2c7, SPIN_Y);
    StaAbsX(cpu, 0xc2ca, PLAYER_SPIN_Y);
    LdaAbs(cpu, 0xc2cd, SPIN_X);
    StaAbsX(cpu, 0xc2d0, PLAYER_SPIN_X);
    LdaAbs(cpu, 0xc2d3, SPINNING);
    StaAbsX(cpu, 0xc2d6, PLAYER_SPINNING);
    LdxAbs(cpu, 0xc2d9, WAITING_PLAYER);
    StzAbsX(cpu, 0xc2dc, PLAYER_SPIN_X);
    StzAbsX(cpu, 0xc2df, PLAYER_SPIN_Y);
    StzAbsX(cpu, 0xc2e2, PLAYER_SPINNING);
    return Rts(cpu, 0xc2e5);
}

/* $81:BA63. A = A times the GROUND_SPEED. */
static RecompReturn HorizontalPart(CpuState *cpu) {
    LdxDp(cpu, 0xba63, GROUND_SPEED);
    GUEST_CALL(JslGuest(cpu, 0xba65, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xba69, PRODUCT_HIGH);
    Php(cpu, 0xba6c);
    if (!Bpl(cpu, 0xba6d)) {
        LdaAbs(cpu, 0xba6f, PRODUCT);
        EorImm(cpu, 0xba72, 0xffff);
        StaAbs(cpu, 0xba75, PRODUCT);
        LdaAbs(cpu, 0xba78, PRODUCT_HIGH);
        EorImm(cpu, 0xba7b, 0xffff);
    }
    AslAbs(cpu, 0xba7e, PRODUCT);
    RolA(cpu, 0xba81);
    Plp(cpu, 0xba82);
    NegateIfMinus(cpu, 0xba83);
    return Rts(cpu, 0xba89);
}

/* $81:BA0B. The velocity of a shot of strength SHOT_SPEED at the chosen loft and angle. */
static RecompReturn LaunchVelocity(CpuState *cpu) {
    LdaAbs(cpu, 0xba0b, SHOT_SPEED);
    return LaunchVelocityAt(cpu);
}

/* $81:BA0E. The same with the strength in A. */
static RecompReturn LaunchVelocityAt(CpuState *cpu) {
    StaDp(cpu, 0xba0e, STRENGTH);
    LdaAbs(cpu, 0xba10, LOFT);
    LdxAbs(cpu, 0xba13, SHOT_ROLLS);
    if (!Beq(cpu, 0xba16)) {
        LdaImm(cpu, 0xba18, 0);
    }
    StaDp(cpu, 0xba1b, LAUNCH_LOFT);
    GUEST_CALL(JslGuest(cpu, 0xba1d, AT(KdcHleSine)));
    Tax(cpu, 0xba21);
    LdaDp(cpu, 0xba22, STRENGTH);
    GUEST_CALL(JslGuest(cpu, 0xba24, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xba28, PRODUCT_HIGH);
    AslAbs(cpu, 0xba2b, PRODUCT);
    RolA(cpu, 0xba2e);
    StaAbs(cpu, 0xba2f, VELOCITY_Z);
    LdaDp(cpu, 0xba32, LAUNCH_LOFT);
    GUEST_CALL(JslGuest(cpu, 0xba34, AT(KdcHleCosine)));
    Tax(cpu, 0xba38);
    LdaDp(cpu, 0xba39, STRENGTH);
    GUEST_CALL(JslGuest(cpu, 0xba3b, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xba3f, PRODUCT_HIGH);
    AslAbs(cpu, 0xba42, PRODUCT);
    RolA(cpu, 0xba45);
    StaDp(cpu, 0xba46, GROUND_SPEED);
    LdaAbs(cpu, 0xba48, AIM_ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xba4b, AT(KdcHleCosine)));
    GUEST_CALL(JsrBody(cpu, 0xba4f, HorizontalPart));
    StaAbs(cpu, 0xba52, VELOCITY_X);
    LdaAbs(cpu, 0xba55, AIM_ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xba58, AT(KdcHleSine)));
    GUEST_CALL(JsrBody(cpu, 0xba5c, HorizontalPart));
    StaAbs(cpu, 0xba5f, VELOCITY_Y);
    KDC_TUNE_POINT(cpu, 0xba62);
    return Rtl(cpu, 0xba62);
}

/* $81:BB18 */
static RecompReturn BallToStart(CpuState *cpu) {
    LdaAbs(cpu, 0xbb18, START_X_FRACTION);
    StaAbs(cpu, 0xbb1b, X_FRACTION);
    LdaAbs(cpu, 0xbb1e, START_X);
    StaAbs(cpu, 0xbb21, X_CELL);
    LdaAbs(cpu, 0xbb24, START_Y_FRACTION);
    StaAbs(cpu, 0xbb27, Y_FRACTION);
    LdaAbs(cpu, 0xbb2a, START_Y);
    StaAbs(cpu, 0xbb2d, Y_CELL);
    LdaAbs(cpu, 0xbb30, START_Z_FRACTION);
    StaAbs(cpu, 0xbb33, Z_FRACTION);
    LdaAbs(cpu, 0xbb36, START_Z);
    StaAbs(cpu, 0xbb39, Z_LEVEL);
    return Rts(cpu, 0xbb3c);
}

/* $81:BB3D */
static RecompReturn BallToFloor(CpuState *cpu) {
    LdaAbs(cpu, 0xbb3d, FLOOR_FRACTION);
    StaAbs(cpu, 0xbb40, Z_FRACTION);
    LdaAbs(cpu, 0xbb43, FLOOR_LEVEL);
    StaAbs(cpu, 0xbb46, Z_LEVEL);
    return Rtl(cpu, 0xbb49);
}

/* $81:BB4A */
static RecompReturn ViewAngle(CpuState *cpu) {
    LdaImm(cpu, 0xbb4a, 0x0168);
    Sec(cpu, 0xbb4d);
    SbcAbs(cpu, 0xbb4e, AIM_ANGLE);
    Clc(cpu, 0xbb51);
    AdcImm(cpu, 0xbb52, 0x0070);
    CmpImm(cpu, 0xbb55, 0x0168);
    if (!Bcc(cpu, 0xbb58)) {
        Sec(cpu, 0xbb5a);
        SbcImm(cpu, 0xbb5b, 0x0168);
    }
    StaAbs(cpu, 0xbb5e, VIEW_ANGLE);
    return Rtl(cpu, 0xbb61);
}

/* ---- One step ---------------------------------------------------------------- */

/* position += velocity, sign-extended; 24 bytes. */
static void MoveAxis(CpuState *cpu, uint16_t pc, uint16_t velocity, uint16_t fraction,
                     uint16_t cell) {
    StzDp(cpu, pc, TEMP);
    LdaAbs(cpu, (uint16_t)(pc + 0x02), velocity);
    if (!Bpl(cpu, (uint16_t)(pc + 0x05))) DecDp(cpu, (uint16_t)(pc + 0x07), TEMP);
    Clc(cpu, (uint16_t)(pc + 0x09));
    AdcAbs(cpu, (uint16_t)(pc + 0x0a), fraction);
    StaAbs(cpu, (uint16_t)(pc + 0x0d), fraction);
    LdaAbs(cpu, (uint16_t)(pc + 0x10), cell);
    AdcDp(cpu, (uint16_t)(pc + 0x13), TEMP);
    StaAbs(cpu, (uint16_t)(pc + 0x15), cell);
}

/* The same as the rolling code does it; 26 bytes. */
static void RollAxis(CpuState *cpu, uint16_t pc, uint16_t velocity, uint16_t fraction,
                     uint16_t cell) {
    LdaAbs(cpu, pc, velocity);
    Pha(cpu, (uint16_t)(pc + 0x03));
    Clc(cpu, (uint16_t)(pc + 0x04));
    AdcAbs(cpu, (uint16_t)(pc + 0x05), fraction);
    StaAbs(cpu, (uint16_t)(pc + 0x08), fraction);
    LdaImm(cpu, (uint16_t)(pc + 0x0b), 0);
    AdcAbs(cpu, (uint16_t)(pc + 0x0e), cell);
    StaAbs(cpu, (uint16_t)(pc + 0x11), cell);
    Pla(cpu, (uint16_t)(pc + 0x14));
    if (!Bpl(cpu, (uint16_t)(pc + 0x15))) DecAbs(cpu, (uint16_t)(pc + 0x17), cell);
}

/* Air drag: velocity -= velocity / 256, rounded by magnitude; 41 bytes. */
static void AirDrag(CpuState *cpu, uint16_t pc, uint16_t velocity) {
    LdaAbs(cpu, pc, velocity);
    Tay(cpu, (uint16_t)(pc + 0x03));
    if (!Bpl(cpu, (uint16_t)(pc + 0x04))) {
        NegateA(cpu, (uint16_t)(pc + 0x06));
        Clc(cpu, (uint16_t)(pc + 0x0a));
        AdcImm(cpu, (uint16_t)(pc + 0x0b), 0x0080);
        Xba(cpu, (uint16_t)(pc + 0x0e));
        AndImm(cpu, (uint16_t)(pc + 0x0f), 0x00ff);
        Clc(cpu, (uint16_t)(pc + 0x12));
        AdcAbs(cpu, (uint16_t)(pc + 0x13), velocity);
        Bra(cpu, (uint16_t)(pc + 0x16));
    } else {
        Clc(cpu, (uint16_t)(pc + 0x18));
        AdcImm(cpu, (uint16_t)(pc + 0x19), 0x0080);
        Xba(cpu, (uint16_t)(pc + 0x1c));
        AndImm(cpu, (uint16_t)(pc + 0x1d), 0x00ff);
        StaDp(cpu, (uint16_t)(pc + 0x20), TEMP);
        Tya(cpu, (uint16_t)(pc + 0x22));
        Sec(cpu, (uint16_t)(pc + 0x23));
        SbcDp(cpu, (uint16_t)(pc + 0x24), TEMP);
    }
    StaAbs(cpu, (uint16_t)(pc + 0x26), velocity);
}

/* velocity *= factor; 13 bytes. */
static RecompReturn Damp(CpuState *cpu, uint16_t pc, uint16_t velocity, uint16_t factor) {
    LdaAbs(cpu, pc, velocity);
    LdxAbs(cpu, (uint16_t)(pc + 0x03), factor);
    GUEST_CALL(JslGuest(cpu, (uint16_t)(pc + 0x06), AT(KdcHleBallFixedMultiplyRounded)));
    StaAbs(cpu, (uint16_t)(pc + 0x0a), velocity);
    return RECOMP_RETURN_NORMAL;
}

/* End a step in the air: gravity, and RTS. Four copies of 11 bytes. */
static RecompReturn Fall(CpuState *cpu, uint16_t pc) {
    LdaAbs(cpu, pc, GRAVITY);
    Clc(cpu, (uint16_t)(pc + 0x03));
    AdcAbs(cpu, (uint16_t)(pc + 0x04), VELOCITY_Z);
    StaAbs(cpu, (uint16_t)(pc + 0x07), VELOCITY_Z);
    return Rts(cpu, (uint16_t)(pc + 0x0a));
}

/* Friction along one axis, by the heading's sine or cosine: it stops the ball but does
 * not push it back; 86 bytes. */
static RecompReturn RollDrag(CpuState *cpu, uint16_t pc, uint32_t table, uint8_t drag,
                             uint16_t velocity) {
    LdaAbs(cpu, pc, HEADING);
    AslA(cpu, (uint16_t)(pc + 0x03));
    Tax(cpu, (uint16_t)(pc + 0x04));
    LdaLongX(cpu, (uint16_t)(pc + 0x05), table);
    const bool positive = Bpl(cpu, (uint16_t)(pc + 0x09));
    const uint16_t at = (uint16_t)(pc + (positive ? 0x23 : 0x0b));
    LdxAbs(cpu, at, FRICTION);
    GUEST_CALL(JslGuest(cpu, (uint16_t)(at + 0x03), AT(KdcHleMultiplySigned)));
    AslAbs(cpu, (uint16_t)(at + 0x07), PRODUCT);
    LdaAbs(cpu, (uint16_t)(at + 0x0a), PRODUCT_HIGH);
    RolA(cpu, (uint16_t)(at + 0x0d));
    Clc(cpu, (uint16_t)(at + 0x0e));
    AdcImm(cpu, (uint16_t)(at + 0x0f), positive ? 0x0080 : 0xff80);
    Xba(cpu, (uint16_t)(at + 0x12));
    if (positive) {
        AndImm(cpu, (uint16_t)(at + 0x13), 0x00ff);
    } else {
        OraImm(cpu, (uint16_t)(at + 0x13), 0xff00);
        Bra(cpu, (uint16_t)(at + 0x16));
    }
    StaDp(cpu, (uint16_t)(pc + 0x39), drag);
    if (Beq(cpu, (uint16_t)(pc + 0x3b))) return RECOMP_RETURN_NORMAL;
    LdaAbs(cpu, (uint16_t)(pc + 0x3d), velocity);
    Sec(cpu, (uint16_t)(pc + 0x40));
    if (!Bmi(cpu, (uint16_t)(pc + 0x41))) {
        SbcDp(cpu, (uint16_t)(pc + 0x43), drag);
        if (!Bcs(cpu, (uint16_t)(pc + 0x45))) {
            LdaImm(cpu, (uint16_t)(pc + 0x47), 0);
            Bra(cpu, (uint16_t)(pc + 0x4a));
        }
    } else {
        SbcDp(cpu, (uint16_t)(pc + 0x4c), drag);
        if (!Bcc(cpu, (uint16_t)(pc + 0x4e))) LdaImm(cpu, (uint16_t)(pc + 0x50), 0);
    }
    StaAbs(cpu, (uint16_t)(pc + 0x53), velocity);
    return RECOMP_RETURN_NORMAL;
}

/* A slope accelerates the ball along one axis; X = surface * 2; 26 bytes. */
static RecompReturn SlopePull(CpuState *cpu, uint16_t pc, uint32_t table, uint16_t velocity) {
    LdaLongX(cpu, pc, table);
    if (Beq(cpu, (uint16_t)(pc + 0x04))) return RECOMP_RETURN_NORMAL;
    Tay(cpu, (uint16_t)(pc + 0x06));
    LdxAbs(cpu, (uint16_t)(pc + 0x07), FRICTION_RECORD);
    LdaLongX(cpu, (uint16_t)(pc + 0x0a), SLOPE_ACCELERATIONS);
    Tyx(cpu, (uint16_t)(pc + 0x0e));
    GUEST_CALL(JslGuest(cpu, (uint16_t)(pc + 0x0f), AT(KdcHleBallFixedMultiply)));
    Clc(cpu, (uint16_t)(pc + 0x13));
    AdcAbs(cpu, (uint16_t)(pc + 0x14), velocity);
    StaAbs(cpu, (uint16_t)(pc + 0x17), velocity);
    return RECOMP_RETURN_NORMAL;
}

/* $81:B0A9 */
static RecompReturn StepHitEdge(CpuState *cpu) {
    LdaImm(cpu, 0xb0a9, EVENT_EDGE);
    StaAbs(cpu, 0xb0ac, STEP_EVENT);
    GUEST_CALL(JslGuest(cpu, 0xb0af, AT(KdcHleBallEdgeBounce)));
    return Fall(cpu, 0xb0b3);
}

/* $81:B19C. A = the surface to bounce from. */
static RecompReturn StepBounce(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xb19c, AT(KdcHleBallSurfaceReflect)));
    LdaImm(cpu, 0xb1a0, EVENT_BOUNCE);
    StaAbs(cpu, 0xb1a3, STEP_EVENT);
    GUEST_CALL(JslGuest(cpu, 0xb1a6, AT(KdcHleBallSpinRelease)));
    StzAbs(cpu, 0xb1aa, SPINNING);
    LdaAbs(cpu, 0xb1ad, AIR_STEPS);
    StzAbs(cpu, 0xb1b0, AIR_STEPS);
    CmpLong(cpu, 0xb1b3, MIN_AIR_STEPS);
    if (!Bcs(cpu, 0xb1b7)) {
        StzAbs(cpu, 0xb1b9, AIRBORNE);
        StzAbs(cpu, 0xb1bc, VELOCITY_Z);
        return Rts(cpu, 0xb1bf);
    }
    GUEST_STEP(Damp(cpu, 0xb1c0, VELOCITY_X, BOUNCE_SPEED));
    GUEST_STEP(Damp(cpu, 0xb1cd, VELOCITY_Y, BOUNCE_SPEED));
    GUEST_STEP(Damp(cpu, 0xb1da, VELOCITY_Z, BOUNCE_HEIGHT));
    return Fall(cpu, 0xb1e7);
}

/* $81:B18D */
static RecompReturn StepLand(CpuState *cpu) {
    LdaAbs(cpu, 0xb18d, FLOOR_LEVEL);
    StaAbs(cpu, 0xb190, Z_LEVEL);
    LdaAbs(cpu, 0xb193, FLOOR_FRACTION);
    StaAbs(cpu, 0xb196, Z_FRACTION);
    LdaAbs(cpu, 0xb199, SURFACE);
    return StepBounce(cpu);
}

/* $81:B172 */
static RecompReturn StepReachFloor(CpuState *cpu) {
    CompareLong(cpu, 0xb172, Z_LEVEL, FLOOR_LEVEL, Z_FRACTION, FLOOR_FRACTION);
    if (Bcc(cpu, 0xb180)) return StepLand(cpu);
    return Fall(cpu, 0xb182);
}

/* $81:B12E. In the air over the cell: land on the floor, or on the water, or fall on. */
static RecompReturn StepFall(CpuState *cpu) {
    LdaAbs(cpu, 0xb12e, SEAM_STEPS);
    if (!Beq(cpu, 0xb131)) {
        IncAbs(cpu, 0xb133, SEAM_STEPS);
        LdaAbs(cpu, 0xb136, SEAM_STEPS);
        CmpImm(cpu, 0xb139, 3);
        if (!Bcc(cpu, 0xb13c)) {
            StzAbs(cpu, 0xb13e, SEAM_STEPS);
        }
        JmpAbs(cpu, 0xb141);
        return Fall(cpu, 0xb1e7);
    }
    LdaAbs(cpu, 0xb144, WATER_LEVEL);
    OraAbs(cpu, 0xb147, WATER_FRACTION);
    if (Beq(cpu, 0xb14a)) return StepReachFloor(cpu);
    LdaAbs(cpu, 0xb14c, IN_WATER);
    if (Bne(cpu, 0xb14f)) return StepReachFloor(cpu);
    CompareLong(cpu, 0xb151, Z_LEVEL, WATER_LEVEL, Z_FRACTION, WATER_FRACTION);
    if (Bcs(cpu, 0xb15f)) return Fall(cpu, 0xb182);
    LdaAbs(cpu, 0xb161, WATER_LEVEL);
    StaAbs(cpu, 0xb164, Z_LEVEL);
    LdaAbs(cpu, 0xb167, WATER_FRACTION);
    StaAbs(cpu, 0xb16a, Z_FRACTION);
    LdaImm(cpu, 0xb16d, 0);
    Bra(cpu, 0xb170);
    return StepBounce(cpu);
}

/* $81:B409. Leave the ground at a drop, with the vertical speed of the slope A. */
static RecompReturn StepTakeOff(CpuState *cpu) {
    enum { RISE_X = 0x82, RISE_Y = 0x84, CLIMB_X = 0x86 };
    AslA(cpu, 0xb409);
    Tax(cpu, 0xb40a);
    LdaLongX(cpu, 0xb40b, SURFACE_RISE_X);
    StaDp(cpu, 0xb40f, RISE_X);
    LdaLongX(cpu, 0xb411, SURFACE_RISE_Y);
    StaDp(cpu, 0xb415, RISE_Y);
    LdaAbs(cpu, 0xb417, VELOCITY_X);
    LdxDp(cpu, 0xb41a, RISE_X);
    GUEST_CALL(JslGuest(cpu, 0xb41c, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xb420, PRODUCT_HIGH);
    StaDp(cpu, 0xb423, CLIMB_X);
    LdaAbs(cpu, 0xb425, VELOCITY_Y);
    LdxDp(cpu, 0xb428, RISE_Y);
    GUEST_CALL(JslGuest(cpu, 0xb42a, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xb42e, PRODUCT_HIGH);
    Clc(cpu, 0xb431);
    AdcDp(cpu, 0xb432, CLIMB_X);
    StaAbs(cpu, 0xb434, VELOCITY_Z);
    LdaAbs(cpu, 0xb437, SURFACE);
    if (!Beq(cpu, 0xb43a)) {
        LdaAbs(cpu, 0xb43c, OLD_SHAPE);
        AndImm(cpu, 0xb43f, 0x0010);
        if (!Bne(cpu, 0xb442)) {
            LdaAbs(cpu, 0xb444, VELOCITY_Z);
            Pha(cpu, 0xb447);
            RolA(cpu, 0xb448);
            Pla(cpu, 0xb449);
            RorA(cpu, 0xb44a);
            StaAbs(cpu, 0xb44b, VELOCITY_Z);
        }
    }
    LdaImm(cpu, 0xb44e, 1);
    StaAbs(cpu, 0xb451, AIRBORNE);
    return Rts(cpu, 0xb454);
}

/* $81:B2DE. Friction, slope and spin. */
static RecompReturn StepRollOn(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xb2de, AT(KdcHleBallSeamTest)));
    if (!Bcc(cpu, 0xb2e2)) {
        JmpAbs(cpu, 0xb2e4);
        return StepTakeOff(cpu);
    }
    GUEST_STEP(RollDrag(cpu, 0xb2e7, COSINE_TABLE, DRAG_X, VELOCITY_X));
    LdaAbs(cpu, 0xb33d, SURFACE);
    AslA(cpu, 0xb340);
    Tax(cpu, 0xb341);
    StaDp(cpu, 0xb342, SURFACE_INDEX);
    GUEST_STEP(SlopePull(cpu, 0xb344, SLOPE_PULL_X, VELOCITY_X));
    GUEST_STEP(RollDrag(cpu, 0xb35e, SINE_TABLE, DRAG_Y, VELOCITY_Y));
    LdxDp(cpu, 0xb3b4, SURFACE_INDEX);
    GUEST_STEP(SlopePull(cpu, 0xb3b6, SLOPE_PULL_Y, VELOCITY_Y));
    LdaAbs(cpu, 0xb3d0, SPINNING);
    if (!Beq(cpu, 0xb3d3)) {
        LdaAbs(cpu, 0xb3d5, SPIN_X);
        if (!Beq(cpu, 0xb3d8)) {
            LdaAbs(cpu, 0xb3da, SPIN_X);
            EorImm(cpu, 0xb3dd, 0xffff);
            LdxAbs(cpu, 0xb3e0, VELOCITY_Y);
            GUEST_CALL(JslGuest(cpu, 0xb3e3, AT(KdcHleMultiplySigned)));
            LdaAbs(cpu, 0xb3e7, PRODUCT_HIGH);
            Clc(cpu, 0xb3ea);
            AdcAbs(cpu, 0xb3eb, VELOCITY_X);
            StaAbs(cpu, 0xb3ee, VELOCITY_X);
            LdaAbs(cpu, 0xb3f1, SPIN_X);
            LdxAbs(cpu, 0xb3f4, VELOCITY_X);
            GUEST_CALL(JslGuest(cpu, 0xb3f7, AT(KdcHleMultiplySigned)));
            LdaAbs(cpu, 0xb3fb, PRODUCT_HIGH);
            Clc(cpu, 0xb3fe);
            AdcAbs(cpu, 0xb3ff, VELOCITY_Y);
            StaAbs(cpu, 0xb402, VELOCITY_Y);
        }
    }
    return Rts(cpu, 0xb405);
}

/* $81:B2C6 */
static RecompReturn StepRollDry(CpuState *cpu) {
    StzAbs(cpu, 0xb2c6, IN_WATER);
    Bra(cpu, 0xb2c9);
    return StepRollOn(cpu);
}

/* $81:B285. Bumpers and water act on the preview; no other special floor does. */
static RecompReturn StepRollFloor(CpuState *cpu) {
    LdxAbs(cpu, 0xb285, FLOOR_KIND);
    LdaLongX(cpu, 0xb288, PREVIEW_FLOORS);
    AndImm(cpu, 0xb28c, 0x00ff);
    if (Beq(cpu, 0xb28f)) return StepRollOn(cpu);
    DecA(cpu, 0xb291);
    if (!Beq(cpu, 0xb292)) {
        LdaAbs(cpu, 0xb294, WATER_OFF);
        if (Bne(cpu, 0xb297)) return StepRollOn(cpu);
        GUEST_CALL(JslGuest(cpu, 0xb299, AT(KdcHleFloorWaterHeight)));
        LdxAbs(cpu, 0xb29d, TURN_PLAYER);
        LdaAbsX(cpu, 0xb2a0, PLAYER_IN_WATER);
        if (!Beq(cpu, 0xb2a3)) {
            GUEST_CALL(JslGuest(cpu, 0xb2a5, AT(KdcHleFloorWaterDepth)));
            if (Beq(cpu, 0xb2a9)) return StepRollDry(cpu);
            GUEST_CALL(JslGuest(cpu, 0xb2ab, AT(KdcHleFloorWaterDragUnder)));
            LdaImm(cpu, 0xb2af, 1);
            StaAbs(cpu, 0xb2b2, IN_WATER);
            Bra(cpu, 0xb2b5);
            return StepRollOn(cpu);
        }
        LdaAbs(cpu, 0xb2b7, WATER_LEVEL);
        StaAbs(cpu, 0xb2ba, FLOOR_LEVEL);
        LdaAbs(cpu, 0xb2bd, WATER_FRACTION);
        StaAbs(cpu, 0xb2c0, FLOOR_FRACTION);
        StzAbs(cpu, 0xb2c3, SURFACE);
        return StepRollDry(cpu);
    }
    StzAbs(cpu, 0xb2cb, HIT_EDGE);
    GUEST_CALL(JslGuest(cpu, 0xb2ce, AT(KdcHleFloorBumperTest)));
    LdaAbs(cpu, 0xb2d2, HIT_EDGE);
    if (Beq(cpu, 0xb2d5)) return StepRollOn(cpu);
    LdaImm(cpu, 0xb2d7, EVENT_EDGE);
    StaAbs(cpu, 0xb2da, STEP_EVENT);
    return Rts(cpu, 0xb2dd);
}

/* $81:B1F2 */
static RecompReturn StepRoll(CpuState *cpu) {
    RollAxis(cpu, 0xb1f2, VELOCITY_X, X_FRACTION, X_CELL);
    RollAxis(cpu, 0xb20c, VELOCITY_Y, Y_FRACTION, Y_CELL);
    LdaAbs(cpu, 0xb226, FLOOR_FRACTION);
    StaAbs(cpu, 0xb229, Z_FRACTION);
    LdaAbs(cpu, 0xb22c, FLOOR_LEVEL);
    StaAbs(cpu, 0xb22f, Z_LEVEL);
    GUEST_CALL(JslGuest(cpu, 0xb232, AT(KdcHleBallHeadingUpdate)));
    GUEST_CALL(JslGuest(cpu, 0xb236, AT(KdcHleBallCellUpdate)));
    LdxImm(cpu, 0xb23a, 0);
    LdyAbs(cpu, 0xb23d, SURFACE);
    if (!Beq(cpu, 0xb240)) {
        LdxImm(cpu, 0xb242, 2);
    }
    StxAbs(cpu, 0xb245, FRICTION_RECORD);
    LdaLongX(cpu, 0xb248, FRICTIONS);
    StaAbs(cpu, 0xb24c, FRICTION);
    KDC_TUNE_POINT(cpu, 0xb24f);
    GUEST_CALL(JslGuest(cpu, 0xb24f, AT(KdcHleBallCellCrossing)));
    LdxAbs(cpu, 0xb253, EDGE_SIDE);
    if (!Bpl(cpu, 0xb256)) {
        Tax(cpu, 0xb258);
        if (Beq(cpu, 0xb259)) return StepRollFloor(cpu);
        if (!Bmi(cpu, 0xb25b)) {
            LdaImm(cpu, 0xb25d, EVENT_WALL);
            StaAbs(cpu, 0xb260, STEP_EVENT);
            GUEST_CALL(JslGuest(cpu, 0xb263, AT(KdcHleBallWallBounce)));
            StopSpin(cpu, 0xb267);
            return Rts(cpu, 0xb270);
        }
        LdaImm(cpu, 0xb271, EVENT_DROP);
        StaAbs(cpu, 0xb274, STEP_EVENT);
        JmpAbs(cpu, 0xb277);
    } else {
        LdaImm(cpu, 0xb27a, EVENT_EDGE);
        StaAbs(cpu, 0xb27d, STEP_EVENT);
        GUEST_CALL(JslGuest(cpu, 0xb280, AT(KdcHleBallEdgeBounce)));
        return Rts(cpu, 0xb284);
    }
    LdaAbs(cpu, 0xb406, OLD_SURFACE);
    return StepTakeOff(cpu);
}

/* $81:AF82. One step of the ball in the air or on the ground, from the same leaves as the
 * real one (decomp_ball_physics.c) but without its effects. STEP_EVENT tells what
 * happened. */
static RecompReturn PreviewStep(CpuState *cpu) {
    StzAbs(cpu, 0xaf82, WATER_LEVEL);
    StzAbs(cpu, 0xaf85, WATER_FRACTION);
    StzAbs(cpu, 0xaf88, STEP_EVENT);
    GUEST_CALL(JslGuest(cpu, 0xaf8b, AT(KdcHleBallStateSnapshot)));
    LdaAbs(cpu, 0xaf8f, AIRBORNE);
    if (!Bne(cpu, 0xaf92)) {
        JmpAbs(cpu, 0xaf94);
        return StepRoll(cpu);
    }
    MoveAxis(cpu, 0xaf97, VELOCITY_X, X_FRACTION, X_CELL);
    MoveAxis(cpu, 0xafaf, VELOCITY_Y, Y_FRACTION, Y_CELL);
    MoveAxis(cpu, 0xafc7, VELOCITY_Z, Z_FRACTION, Z_LEVEL);
    AirDrag(cpu, 0xafdf, VELOCITY_X);
    AirDrag(cpu, 0xb008, VELOCITY_Y);
    IncAbs(cpu, 0xb031, AIR_STEPS);
    GUEST_CALL(JslGuest(cpu, 0xb034, AT(KdcHleBallCellUpdate)));
    GUEST_CALL(JslGuest(cpu, 0xb038, AT(KdcHleBallWaterMaintain)));
    LdaAbs(cpu, 0xb03c, DEFAULT_BOUNCE_SPEED);
    StaAbs(cpu, 0xb03f, BOUNCE_SPEED);
    LdaAbs(cpu, 0xb042, DEFAULT_BOUNCE_HEIGHT);
    StaAbs(cpu, 0xb045, BOUNCE_HEIGHT);
    KDC_TUNE_POINT(cpu, 0xb048);
    LdaAbs(cpu, 0xb048, Z_LEVEL);
    if (!Bpl(cpu, 0xb04b)) {
        return Rts(cpu, 0xb04d);
    }
    GUEST_CALL(JslGuest(cpu, 0xb04e, AT(KdcHleBallCellCrossing)));
    Tax(cpu, 0xb052);
    LdaAbs(cpu, 0xb053, EDGE_SIDE);
    if (!Bmi(cpu, 0xb056)) {
        LdaAbs(cpu, 0xb058, Z_FRACTION);
        Sec(cpu, 0xb05b);
        SbcAbs(cpu, 0xb05c, OLD_FLOOR_FRACTION);
        Tay(cpu, 0xb05f);
        LdaAbs(cpu, 0xb060, Z_LEVEL);
        SbcAbs(cpu, 0xb063, OLD_FLOOR_LEVEL);
        if (Bcc(cpu, 0xb066)) return StepHitEdge(cpu);
        if (!Bne(cpu, 0xb068)) {
            CpyImm(cpu, 0xb06a, MAX_STEP_UP);
            if (Bcc(cpu, 0xb06d)) return StepHitEdge(cpu);
        }
    }
    Txa(cpu, 0xb06f);
    if (!Beq(cpu, 0xb070)) {
        if (!Bmi(cpu, 0xb072)) {
            CompareLong(cpu, 0xb074, Z_LEVEL, FLOOR_LEVEL, Z_FRACTION, FLOOR_FRACTION);
            if (!Bcs(cpu, 0xb082)) {
                LdaImm(cpu, 0xb084, EVENT_WALL);
                StaAbs(cpu, 0xb087, STEP_EVENT);
                GUEST_CALL(JslGuest(cpu, 0xb08a, AT(KdcHleBallWallBounce)));
                StopSpin(cpu, 0xb08e);
                LdaAbs(cpu, 0xb097, VELOCITY_Z);
                LdxAbs(cpu, 0xb09a, WALL_RESTITUTION_Z);
                GUEST_CALL(JslGuest(cpu, 0xb09d, AT(KdcHleBallFixedMultiplyRounded)));
                Clc(cpu, 0xb0a1);
                AdcAbs(cpu, 0xb0a2, GRAVITY);
                StaAbs(cpu, 0xb0a5, VELOCITY_Z);
                return Rts(cpu, 0xb0a8);
            }
        }
    }
    LdxAbs(cpu, 0xb0c4, FLOOR_KIND);
    LdaLongX(cpu, 0xb0c7, PREVIEW_FLOORS);
    AndImm(cpu, 0xb0cb, 0x00ff);
    if (Beq(cpu, 0xb0ce)) return StepFall(cpu);
    DecA(cpu, 0xb0d0);
    if (!Beq(cpu, 0xb0d1)) {
        LdaAbs(cpu, 0xb0d3, WATER_OFF);
        if (Bne(cpu, 0xb0d6)) return StepFall(cpu);
        GUEST_CALL(JslGuest(cpu, 0xb0d8, AT(KdcHleFloorWaterDepth)));
        if (Beq(cpu, 0xb0dc)) return StepFall(cpu);
        GUEST_CALL(JslGuest(cpu, 0xb0de, AT(KdcHleFloorWaterHeight)));
        LdaAbs(cpu, 0xb0e2, IN_WATER);
        if (Beq(cpu, 0xb0e5)) return StepFall(cpu);
        CompareLong(cpu, 0xb0e7, Z_LEVEL, WATER_LEVEL, Z_FRACTION, WATER_FRACTION);
        if (!Bcs(cpu, 0xb0f5)) {
            GUEST_CALL(JslGuest(cpu, 0xb0f7, AT(KdcHleFloorWaterDragSinking)));
            Bra(cpu, 0xb0fb);
            return StepFall(cpu);
        }
        StzAbs(cpu, 0xb0fd, IN_WATER);
        Bra(cpu, 0xb100);
        return StepFall(cpu);
    }
    LdaAbs(cpu, 0xb102, Z_FRACTION);
    Sec(cpu, 0xb105);
    SbcAbs(cpu, 0xb106, FLOOR_FRACTION);
    Tax(cpu, 0xb109);
    LdaAbs(cpu, 0xb10a, Z_LEVEL);
    SbcAbs(cpu, 0xb10d, FLOOR_LEVEL);
    if (!Bcc(cpu, 0xb110)) {
        if (Bne(cpu, 0xb112)) return StepFall(cpu);
        CpxImm(cpu, 0xb114, MAX_STEP_UP);
        if (Bcs(cpu, 0xb117)) return StepFall(cpu);
    }
    StzAbs(cpu, 0xb119, HIT_EDGE);
    GUEST_CALL(JslGuest(cpu, 0xb11c, AT(KdcHleFloorBumperTest)));
    LdaAbs(cpu, 0xb120, HIT_EDGE);
    if (Beq(cpu, 0xb123)) return StepFall(cpu);
    LdaImm(cpu, 0xb125, EVENT_EDGE);
    StaAbs(cpu, 0xb128, STEP_EVENT);
    JmpAbs(cpu, 0xb12b);
    return Fall(cpu, 0xb1e7);
}

/* ---- Objects that hide a point ----------------------------------------------- */

/* Out of a dispatch table the original stops the game with a branch to itself. */
#define BELOW(pc, limit) do { \
        CmpImm(cpu, pc, limit); \
        if (Bcs(cpu, (uint16_t)((pc) + 3))) \
            return GuestResumeOriginal(cpu, (uint16_t)((pc) + 3)); \
    } while (0)

/* $82:E5E5. Carry clear: the screen point (POINT_ACROSS, POINT_UP) is over the picture
 * of the object, WIDTH wide, from RISE above its position to DEPTH below. */
static RecompReturn IsOverObject(CpuState *cpu) {
    LdaDp(cpu, 0xe5e5, OBJECT_ACROSS);
    CmpDp(cpu, 0xe5e7, POINT_ACROSS);
    if (!Bcs(cpu, 0xe5e9)) {
        Clc(cpu, 0xe5eb);
        AdcDp(cpu, 0xe5ec, WIDTH);
        CmpDp(cpu, 0xe5ee, POINT_ACROSS);
        if (!Bcc(cpu, 0xe5f0)) {
            LdaDp(cpu, 0xe5f2, OBJECT_UP);
            Clc(cpu, 0xe5f4);
            AdcDp(cpu, 0xe5f5, RISE);
            CmpDp(cpu, 0xe5f7, POINT_UP);
            if (!Bcc(cpu, 0xe5f9)) {
                Sec(cpu, 0xe5fb);
                SbcDp(cpu, 0xe5fc, DEPTH);
                bool over = Bmi(cpu, 0xe5fe);
                if (!over) {
                    CmpDp(cpu, 0xe600, POINT_UP);
                    over = !Bcs(cpu, 0xe602);
                }
                if (over) {
                    Clc(cpu, 0xe604);
                    return Rts(cpu, 0xe605);
                }
            }
        }
    }
    Sec(cpu, 0xe606);
    return Rts(cpu, 0xe607);
}

/* The size of an object's picture, by the PC its kind dispatches to; false: a kind that
 * hides nothing. The stores come in two orders. */
static bool ObjectSize(CpuState *cpu, uint16_t pc) {
    switch (pc) {
    case 0xe4d0: case 0xe4e2: case 0xe4f4:
        LdaImm(cpu, pc, pc == 0xe4e2 ? 0x0038 : 0x0040);
        StaDp(cpu, (uint16_t)(pc + 0x03), WIDTH);
        LdaImm(cpu, (uint16_t)(pc + 0x05), pc == 0xe4d0 ? 6 : 4);
        StaDp(cpu, (uint16_t)(pc + 0x08), RISE);
        LdaImm(cpu, (uint16_t)(pc + 0x0a), pc == 0xe4f4 ? 0x0038 : 0x0040);
        StaDp(cpu, (uint16_t)(pc + 0x0d), DEPTH);
        JmpAbs(cpu, (uint16_t)(pc + 0x0f));
        return true;
    case 0xe506: case 0xe50b:
        LdaImm(cpu, pc, pc == 0xe506 ? 0x003a : 0x0030);
        if (pc == 0xe506) Bra(cpu, 0xe509);
        StaDp(cpu, 0xe50e, WIDTH);
        LdaImm(cpu, 0xe510, 8);
        StaDp(cpu, 0xe513, RISE);
        LdaImm(cpu, 0xe515, 0x0024);
        StaDp(cpu, 0xe518, DEPTH);
        JmpAbs(cpu, 0xe51a);
        return true;
    case 0xe51d: case 0xe522: case 0xe534: case 0xe539: case 0xe54b: case 0xe550: {
        /* Three copies, each with a short and a tall entry. */
        const uint16_t copy = pc < 0xe534 ? 0xe51d : pc < 0xe54b ? 0xe534 : 0xe54b;
        const uint16_t base = copy == 0xe534 ? 0x002c : 0x004c;
        LdaImm(cpu, pc, pc == copy ? base : (uint16_t)(base + 0x10));
        if (pc == copy) Bra(cpu, (uint16_t)(copy + 0x03));
        StaDp(cpu, (uint16_t)(copy + 0x08), DEPTH);
        LdaImm(cpu, (uint16_t)(copy + 0x0a), 0x0030);
        StaDp(cpu, (uint16_t)(copy + 0x0d), WIDTH);
        LdaImm(cpu, (uint16_t)(copy + 0x0f), 8);
        StaDp(cpu, (uint16_t)(copy + 0x12), RISE);
        JmpAbs(cpu, (uint16_t)(copy + 0x14));
        return true;
    }
    default:
        return false;
    }
}

/* On the screen, with a margin. The object's X or Y is stored for the test. */
static bool IsNearScreen(CpuState *cpu, uint16_t pc, uint16_t position, uint8_t keep,
                         uint16_t camera, uint16_t low, uint16_t high) {
    LdaAbsX(cpu, pc, position);
    StaDp(cpu, (uint16_t)(pc + 0x03), keep);
    Sec(cpu, (uint16_t)(pc + 0x05));
    SbcAbs(cpu, (uint16_t)(pc + 0x06), camera);
    CmpImm(cpu, (uint16_t)(pc + 0x09), low);
    if (Bcs(cpu, (uint16_t)(pc + 0x0c))) return true;
    CmpImm(cpu, (uint16_t)(pc + 0x0e), high);
    if (Bcc(cpu, (uint16_t)(pc + 0x11))) return true;
    JmpAbs(cpu, (uint16_t)(pc + 0x13));
    return false;
}

/* $82:E26B. For the point with screen position X, Y and course position PLACE: find the
 * first object whose picture covers it. A = its sprite order, 1 in front of everything
 * and 5 behind the object; Y = whether there is one. */
static RecompReturn ObjectOrder(CpuState *cpu) {
    enum { OBJECT_SIZES = 0xe2b9 };              /* code by OBJECT_KIND */
    StxDp(cpu, 0xe26b, POINT_ACROSS);
    StyDp(cpu, 0xe26d, POINT_UP);
    StzDp(cpu, 0xe26f, OBJECT);
    LdaImm(cpu, 0xe271, 1);
    StaDp(cpu, 0xe274, ORDER);
    StzDp(cpu, 0xe276, ORDER_SHIFT);
    for (;;) {
        LdxDp(cpu, 0xe278, OBJECT);
        LdyAbsX(cpu, 0xe27a, OBJECT_KIND);
        if (!Bpl(cpu, 0xe27d)) {
            JmpAbs(cpu, 0xe27f);
            LdaDp(cpu, 0xe4c0, ORDER);
            LdxDp(cpu, 0xe4c2, ORDER_SHIFT);
            LdyImm(cpu, 0xe4c4, 0);
            return Rtl(cpu, 0xe4c7);
        }
        if (IsNearScreen(cpu, 0xe282, OBJECT_SCREEN_Y, OBJECT_UP, ACTOR_BACKGROUND_Y,
                         0xffe0, 0x0118) &&
            IsNearScreen(cpu, 0xe298, OBJECT_SCREEN_X, OBJECT_ACROSS, ACTOR_BACKGROUND_X,
                         0xffd0, 0x0128)) {
            Tya(cpu, 0xe2ae);
            BELOW(0xe2af, 0x0100);
            AslA(cpu, 0xe2b4);
            Tax(cpu, 0xe2b5);
            uint16_t size = JmpTableX(cpu, 0xe2b6, OBJECT_SIZES);
            if (ObjectSize(cpu, size)) {
                LdaImm(cpu, 0xe562, 0x0010);
                Clc(cpu, 0xe565);
                AdcDp(cpu, 0xe566, RISE);
                StaDp(cpu, 0xe568, RISE);
                LdaImm(cpu, 0xe56a, 0x0010);
                Clc(cpu, 0xe56d);
                AdcDp(cpu, 0xe56e, DEPTH);
                StaDp(cpu, 0xe570, DEPTH);
                LdaImm(cpu, 0xe572, 4);
                StaDp(cpu, 0xe575, OBJECT_ORDER);
                GUEST_CALL(JsrBody(cpu, 0xe577, IsOverObject));
                if (!Bcs(cpu, 0xe57a)) return ObjectOrderFound(cpu);
                JmpAbs(cpu, 0xe5ae);
            }
        }
        IncDp(cpu, 0xe4b9, OBJECT);
        IncDp(cpu, 0xe4bb, OBJECT);
        JmpAbs(cpu, 0xe4bd);
    }
}

/* $82:E57C. Compare the diagonal Y - X of the point with the object's: greater or equal
 * is behind it. */
static RecompReturn ObjectOrderFound(CpuState *cpu) {
    enum { POINT_DEPTH = 0x62 };
    LdaDp(cpu, 0xe57c, PLACE_Y_FRACTION);
    Sec(cpu, 0xe57e);
    SbcDp(cpu, 0xe57f, PLACE_X_FRACTION);
    LdaDp(cpu, 0xe581, PLACE_Y_CELL);
    SbcDp(cpu, 0xe583, PLACE_X_CELL);
    Clc(cpu, 0xe585);
    AdcImm(cpu, 0xe586, 0x4000);
    StaDp(cpu, 0xe589, POINT_DEPTH);
    LdxDp(cpu, 0xe58b, OBJECT);
    LdaAbsX(cpu, 0xe58d, OBJECT_Y);
    Sec(cpu, 0xe590);
    SbcAbsX(cpu, 0xe591, OBJECT_X);
    Clc(cpu, 0xe594);
    AdcImm(cpu, 0xe595, 0x4000);
    CmpDp(cpu, 0xe598, POINT_DEPTH);
    bool behind = Beq(cpu, 0xe59a);
    if (!behind) behind = !Bcs(cpu, 0xe59c);
    if (behind) {
        LdaDp(cpu, 0xe59e, OBJECT_ORDER);
        IncA(cpu, 0xe5a0);
        StaDp(cpu, 0xe5a1, ORDER);
        JmpAbs(cpu, 0xe5a3);
    } else {
        LdaImm(cpu, 0xe5a6, 1);
        StaDp(cpu, 0xe5a9, ORDER);
        JmpAbs(cpu, 0xe5ab);
    }
    LdaDp(cpu, 0xe4c8, ORDER);
    LdxDp(cpu, 0xe4ca, ORDER_SHIFT);
    LdyImm(cpu, 0xe4cc, 1);
    return Rtl(cpu, 0xe4cf);
}

/* ---- Points and markers ------------------------------------------------------ */

/* Compare the point at PLACE with the player's ball, Y first and then X. The player
 * index is lost by then, so X is always the first player's. */
static bool InFrontOfBall(CpuState *cpu) {
    Tax(cpu, 0xbba3);
    CpxDp(cpu, 0xbba4, PLACE_Y_CELL);
    if (!Bne(cpu, 0xbba6)) {
        LdxDp(cpu, 0xbba8, BALL_Y_FRACTION);
        CpxDp(cpu, 0xbbaa, PLACE_Y_FRACTION);
    }
    if (!Beq(cpu, 0xbbac)) {
        if (Bcc(cpu, 0xbbae)) return true;
        Bra(cpu, 0xbbb0);
        return false;
    }
    LdxAbs(cpu, 0xbbb2, PLAYER_X_CELL);
    CpxDp(cpu, 0xbbb5, PLACE_X_CELL);
    if (!Bne(cpu, 0xbbb7)) {
        LdxAbs(cpu, 0xbbb9, PLAYER_X_FRACTION);
        CpxDp(cpu, 0xbbbc, PLACE_X_FRACTION);
    }
    return !Bcc(cpu, 0xbbbe);
}

/* $81:BB62. A = the sprite order of the point on the screen: behind the terrain, and in
 * front of or behind the ball. */
static RecompReturn PointPriority(CpuState *cpu) {
    enum { POINT_ORDER = 0xb6 };
    LdxAbs(cpu, 0xbb62, WORLD_X);
    LdaAbs(cpu, 0xbb65, COURSE_PIXEL_HEIGHT);
    Sec(cpu, 0xbb68);
    SbcAbs(cpu, 0xbb69, WORLD_Y);
    Tay(cpu, 0xbb6c);
    GUEST_CALL(JslBody(cpu, 0xbb6d, ObjectOrder));
    StaDp(cpu, 0xbb71, POINT_ORDER);
    LdxAbs(cpu, 0xbb73, TURN_PLAYER);
    LdyAbs(cpu, 0xbb76, VIEW_ANGLE);
    CpyImm(cpu, 0xbb79, 0x0016);
    bool far = Bcc(cpu, 0xbb7c);
    if (!far) {
        CpyImm(cpu, 0xbb7e, 0x00f8);
        far = Bcc(cpu, 0xbb81);
    }
    if (!far) {                      /* both ways use an offset of zero */
        LdaAbsX(cpu, 0xbb83, PLAYER_Y_FRACTION);
        Sec(cpu, 0xbb86);
        SbcImm(cpu, 0xbb87, 0);
        StaDp(cpu, 0xbb8a, BALL_Y_FRACTION);
        LdaAbsX(cpu, 0xbb8c, PLAYER_Y_CELL);
        SbcImm(cpu, 0xbb8f, 0);
        Bra(cpu, 0xbb92);
    } else {
        LdaAbsX(cpu, 0xbb94, PLAYER_Y_FRACTION);
        Clc(cpu, 0xbb97);
        AdcImm(cpu, 0xbb98, 0);
        StaDp(cpu, 0xbb9b, BALL_Y_FRACTION);
        LdaAbsX(cpu, 0xbb9d, PLAYER_Y_CELL);
        AdcImm(cpu, 0xbba0, 0);
    }
    if (InFrontOfBall(cpu)) IncDp(cpu, 0xbbc0, POINT_ORDER);
    LdaDp(cpu, 0xbbc2, POINT_ORDER);
    return Rts(cpu, 0xbbc4);
}

#ifndef KDC_OFFSCREEN
/* A = the picture of a point, by the leg of the path it is on; true: the ball is in
 * the water there, where all legs look the same. */
static bool PointArt(CpuState *cpu, uint16_t pc, uint16_t wet, uint32_t table) {
    LdaImm(cpu, pc, wet);
    LdxAbs(cpu, (uint16_t)(pc + 0x03), IN_WATER);
    if (Bne(cpu, (uint16_t)(pc + 0x06))) return true;
    LdaAbs(cpu, (uint16_t)(pc + 0x08), LEG);
    CmpImm(cpu, (uint16_t)(pc + 0x0b), 4);
    if (!Bcc(cpu, (uint16_t)(pc + 0x0e))) LdaImm(cpu, (uint16_t)(pc + 0x10), 3);
    AslA(cpu, (uint16_t)(pc + 0x13));
    Tax(cpu, (uint16_t)(pc + 0x14));
    LdaLongX(cpu, (uint16_t)(pc + 0x15), table);
    return false;
}
#endif

/* $81:AC93. Record a point of the path, its place on the screen and its shadow on the
 * floor. */
static RecompReturn AddPoint(CpuState *cpu) {
    LdaAbs(cpu, 0xac93, POINT_COUNT);
    AslA(cpu, 0xac96);
    Tax(cpu, 0xac97);
    StxDp(cpu, 0xac98, POINT_INDEX);
    LdaAbs(cpu, 0xac9a, X_FRACTION);
    StaDp(cpu, 0xac9d, PLACE_X_FRACTION);
    StaAbsX(cpu, 0xac9f, POINT_X_FRACTION);
    LdaAbs(cpu, 0xaca2, X_CELL);
    StaDp(cpu, 0xaca5, PLACE_X_CELL);
    StaAbsX(cpu, 0xaca7, POINT_X);
    LdaAbs(cpu, 0xacaa, Y_FRACTION);
    StaDp(cpu, 0xacad, PLACE_Y_FRACTION);
    StaAbsX(cpu, 0xacaf, POINT_Y_FRACTION);
    LdaAbs(cpu, 0xacb2, Y_CELL);
    StaDp(cpu, 0xacb5, PLACE_Y_CELL);
    StaAbsX(cpu, 0xacb7, POINT_Y);
    LdaAbs(cpu, 0xacba, Z_FRACTION);
    StaDp(cpu, 0xacbd, PLACE_Z_FRACTION);
    StaAbsX(cpu, 0xacbf, POINT_Z_FRACTION);
    LdaAbs(cpu, 0xacc2, Z_LEVEL);
    StaDp(cpu, 0xacc5, PLACE_Z_LEVEL);
    StaAbsX(cpu, 0xacc7, POINT_Z);
    LdaAbs(cpu, 0xacca, FLOOR_FRACTION);
    StaAbsX(cpu, 0xaccd, POINT_FLOOR_FRACTION);
    LdaAbs(cpu, 0xacd0, FLOOR_LEVEL);
    StaAbsX(cpu, 0xacd3, POINT_FLOOR);
#ifdef KDC_OFFSCREEN                     /* the rest is how the point looks */
    IncAbs(cpu, 0xad71, POINT_COUNT);
    return Rts(cpu, 0xad74);
#else
    LdaAbs(cpu, 0xacd6, AIRBORNE);
    if (!Beq(cpu, 0xacd9)) {
        if (!PointArt(cpu, 0xacdb, ART_POINT_AIR_WET, POINT_ART_AIR)) Bra(cpu, 0xacf4);
    } else {
        (void)PointArt(cpu, 0xacf6, ART_POINT_GROUND_WET, POINT_ART_GROUND);
    }
    StaDp(cpu, 0xad0f, ART);
    GUEST_CALL(JslGuest(cpu, 0xad11, AT(KdcHleProjectPosition)));
    GUEST_CALL(JsrBody(cpu, 0xad15, PointPriority));
    LdxDp(cpu, 0xad18, POINT_INDEX);
    StaAbsX(cpu, 0xad1a, POINT_PRIORITY);
    LdaAbs(cpu, 0xad1d, WORLD_X);
    StaAbsX(cpu, 0xad20, POINT_SCREEN_X);
    LdaAbs(cpu, 0xad23, WORLD_Y);
    StaAbsX(cpu, 0xad26, POINT_SCREEN_Y);
    LdaDp(cpu, 0xad29, ART);
    StaAbsX(cpu, 0xad2b, POINT_ART);
    LdaAbs(cpu, 0xad2e, AIRBORNE);
    if (!Bne(cpu, 0xad31)) {
        LdxDp(cpu, 0xad33, POINT_INDEX);
        StzAbsX(cpu, 0xad35, SHADOW_ART);
        Bra(cpu, 0xad38);
    } else {
        LdaAbs(cpu, 0xad3a, FLOOR_FRACTION);
        OraAbs(cpu, 0xad3d, FLOOR_LEVEL);
        if (!Bne(cpu, 0xad40)) {
            LdxDp(cpu, 0xad42, POINT_INDEX);
            StzAbsX(cpu, 0xad44, SHADOW_ART);
            Bra(cpu, 0xad47);
        } else {
            LdaAbs(cpu, 0xad49, FLOOR_FRACTION);
            StaDp(cpu, 0xad4c, PLACE_Z_FRACTION);
            LdaAbs(cpu, 0xad4e, FLOOR_LEVEL);
            StaDp(cpu, 0xad51, PLACE_Z_LEVEL);
            GUEST_CALL(JslGuest(cpu, 0xad53, AT(KdcHleProjectPosition)));
            LdyDp(cpu, 0xad57, POINT_INDEX);
            LdaAbs(cpu, 0xad59, WORLD_X);
            StaAbsY(cpu, 0xad5c, SHADOW_SCREEN_X);
            LdaAbs(cpu, 0xad5f, WORLD_Y);
            StaAbsY(cpu, 0xad62, SHADOW_SCREEN_Y);
            LdaAbs(cpu, 0xad65, SURFACE);
            AslA(cpu, 0xad68);
            Tax(cpu, 0xad69);
            LdaLongX(cpu, 0xad6a, SHADOW_ARTS);
            StaAbsY(cpu, 0xad6e, SHADOW_ART);
        }
    }
    IncAbs(cpu, 0xad71, POINT_COUNT);
    return Rts(cpu, 0xad74);
#endif
}

/* $81:AD97. End a leg of the path with a marker: where the ball is, or where it left the
 * course. */
static RecompReturn AddMarker(CpuState *cpu) {
    LdaAbs(cpu, 0xad97, MARKER_COUNT);
    AslA(cpu, 0xad9a);
    Tax(cpu, 0xad9b);
    StxDp(cpu, 0xad9c, MARKER_INDEX);
    LdaAbs(cpu, 0xad9e, PAST_EDGE);
    if (!Beq(cpu, 0xada1)) {
        LdaAbs(cpu, 0xada3, POINTS_BEFORE_EDGE);
        StaAbs(cpu, 0xada6, POINT_COUNT);
        LdaAbsX(cpu, 0xada9, MARKER_X_FRACTION);
        StaDp(cpu, 0xadac, PLACE_X_FRACTION);
        LdaAbsX(cpu, 0xadae, MARKER_X);
        StaDp(cpu, 0xadb1, PLACE_X_CELL);
        LdaAbsX(cpu, 0xadb3, MARKER_Y_FRACTION);
        StaDp(cpu, 0xadb6, PLACE_Y_FRACTION);
        LdaAbsX(cpu, 0xadb8, MARKER_Y);
        StaDp(cpu, 0xadbb, PLACE_Y_CELL);
        LdaAbsX(cpu, 0xadbd, MARKER_Z_FRACTION);
        StaDp(cpu, 0xadc0, PLACE_Z_FRACTION);
        LdaAbsX(cpu, 0xadc2, MARKER_Z);
        StaDp(cpu, 0xadc5, PLACE_Z_LEVEL);
        LdaAbsX(cpu, 0xadc7, MARKER_ART);
        Bra(cpu, 0xadca);
    } else {
        LdaAbs(cpu, 0xadcc, X_FRACTION);
        StaDp(cpu, 0xadcf, PLACE_X_FRACTION);
        StaAbsX(cpu, 0xadd1, MARKER_X_FRACTION);
        LdaAbs(cpu, 0xadd4, X_CELL);
        StaDp(cpu, 0xadd7, PLACE_X_CELL);
        StaAbsX(cpu, 0xadd9, MARKER_X);
        LdaAbs(cpu, 0xaddc, Y_FRACTION);
        StaDp(cpu, 0xaddf, PLACE_Y_FRACTION);
        StaAbsX(cpu, 0xade1, MARKER_Y_FRACTION);
        LdaAbs(cpu, 0xade4, Y_CELL);
        StaDp(cpu, 0xade7, PLACE_Y_CELL);
        StaAbsX(cpu, 0xade9, MARKER_Y);
        LdaAbs(cpu, 0xadec, Z_FRACTION);
        StaDp(cpu, 0xadef, PLACE_Z_FRACTION);
        LdaAbs(cpu, 0xadf1, Z_LEVEL);
        StaDp(cpu, 0xadf4, PLACE_Z_LEVEL);
        LdaImm(cpu, 0xadf6, ART_IN_WATER);
        LdyAbs(cpu, 0xadf9, IN_WATER);
        if (!Bne(cpu, 0xadfc)) {
            LdaImm(cpu, 0xadfe, ART_BALL);
            LdyAbs(cpu, 0xae01, TURN);
            if (!Beq(cpu, 0xae04)) {
                LdaImm(cpu, 0xae06, ART_BALL_ALTERNATE);
            }
        }
    }
    StaAbsX(cpu, 0xae09, MARKER_ART);
    GUEST_CALL(JslGuest(cpu, 0xae0c, AT(KdcHleProjectPosition)));
    LdxDp(cpu, 0xae10, MARKER_INDEX);
    LdaAbs(cpu, 0xae12, WORLD_X);
    StaAbsX(cpu, 0xae15, MARKER_SCREEN_X);
    LdaAbs(cpu, 0xae18, WORLD_Y);
    StaAbsX(cpu, 0xae1b, MARKER_SCREEN_Y);
    GUEST_CALL(JsrBody(cpu, 0xae1e, PointPriority));
    LdxDp(cpu, 0xae21, MARKER_INDEX);
    StaAbsX(cpu, 0xae23, MARKER_PRIORITY);
    LdaAbs(cpu, 0xae26, MARKER_SCREEN_X);
    StaAbs(cpu, 0xae29, FIRST_MARKER_SCREEN_X);
    LdaAbs(cpu, 0xae2c, MARKER_SCREEN_Y);
    StaAbs(cpu, 0xae2f, FIRST_MARKER_SCREEN_Y);
    IncAbs(cpu, 0xae32, MARKER_COUNT);
    return Rts(cpu, 0xae35);
}

/* $81:AC3D. Carry set: the ball has fallen below the course. The first step off it is
 * marked and remembered. */
static RecompReturn LeaveCourse(CpuState *cpu) {
    LdaAbs(cpu, 0xac3d, SHAPE);
    if (!Beq(cpu, 0xac40)) {
        LdaAbs(cpu, 0xac42, Z_LEVEL);
        if (!Bmi(cpu, 0xac45)) {
            StzAbs(cpu, 0xac47, PAST_EDGE);
            Clc(cpu, 0xac4a);
            return Rts(cpu, 0xac4b);
        }
    }
    LdaAbs(cpu, 0xac4c, PAST_EDGE);
    if (!Bne(cpu, 0xac4f)) {
        IncAbs(cpu, 0xac51, PAST_EDGE);
        LdaAbs(cpu, 0xac54, POINT_COUNT);
        StaAbs(cpu, 0xac57, POINTS_BEFORE_EDGE);
        LdaAbs(cpu, 0xac5a, MARKER_COUNT);
        AslA(cpu, 0xac5d);
        Tax(cpu, 0xac5e);
        LdaAbs(cpu, 0xac5f, OLD_X_FRACTION);
        StaAbsX(cpu, 0xac62, MARKER_X_FRACTION);
        LdaAbs(cpu, 0xac65, OLD_X_CELL);
        StaAbsX(cpu, 0xac68, MARKER_X);
        LdaAbs(cpu, 0xac6b, OLD_Y_FRACTION);
        StaAbsX(cpu, 0xac6e, MARKER_Y_FRACTION);
        LdaAbs(cpu, 0xac71, OLD_Y_CELL);
        StaAbsX(cpu, 0xac74, MARKER_Y);
        LdaAbs(cpu, 0xac77, OLD_FLOOR_FRACTION);
        StaAbsX(cpu, 0xac7a, MARKER_Z_FRACTION);
        LdaAbs(cpu, 0xac7d, OLD_FLOOR_LEVEL);
        StaAbsX(cpu, 0xac80, MARKER_Z);
        LdaImm(cpu, 0xac83, ART_EDGE);
        StaAbsX(cpu, 0xac86, MARKER_ART);
        Clc(cpu, 0xac89);
        return Rts(cpu, 0xac8a);
    }
    LdaAbs(cpu, 0xac8b, Z_LEVEL);
    Sec(cpu, 0xac8e);
    if (!Bmi(cpu, 0xac8f)) {
        Clc(cpu, 0xac91);
    }
    return Rts(cpu, 0xac92);
}

/* ---- The path ---------------------------------------------------------------- */

/* Record a point every few steps; 14 bytes. */
static RecompReturn PointEvery(CpuState *cpu, uint16_t pc, uint16_t steps) {
    DecAbs(cpu, pc, STEPS_TO_POINT);
    if (Bne(cpu, (uint16_t)(pc + 0x03))) return RECOMP_RETURN_NORMAL;
    LdaImm(cpu, (uint16_t)(pc + 0x05), steps);
    StaAbs(cpu, (uint16_t)(pc + 0x08), STEPS_TO_POINT);
    GUEST_CALL(JsrBody(cpu, (uint16_t)(pc + 0x0b), AddPoint));
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn EndWithMarker(CpuState *cpu, uint16_t pc) {
    JmpAbs(cpu, pc);
    return AddMarker(cpu);
}

/* $81:AA44. A ball on the ground, until it stops at the limit, leaves the ground or hits
 * a wall. */
static RecompReturn RollPath(CpuState *cpu) {
    enum { EVENT_CASES = 0xaabd, ENDS_PATH = 0xaac7, STARTS_LEG = 0xaaca };
    Nop(cpu, 0xaa44);
    Nop(cpu, 0xaa45);
    for (;;) {
        IncAbs(cpu, 0xaa46, PREVIEW_STEPS);
        GUEST_CALL(JsrBody(cpu, 0xaa49, PreviewStep));
        LdaAbs(cpu, 0xaa4c, AIRBORNE);
        CmpAbs(cpu, 0xaa4f, OLD_AIRBORNE);
        if (Bne(cpu, 0xaa52)) {
            IncAbs(cpu, 0xaa59, LEG);
            LdaAbs(cpu, 0xaa5c, SHAPE);
            if (!Bne(cpu, 0xaa5f)) return RollPathOffCourse(cpu);
            return EndWithMarker(cpu, 0xaaab);
        }
        Tax(cpu, 0xaa54);
        if (Bne(cpu, 0xaa55)) return EndWithMarker(cpu, 0xaaab);
        Bra(cpu, 0xaa57);

        LdaAbs(cpu, 0xaaae, STEP_EVENT);
        if (!Beq(cpu, 0xaab1)) {
            BELOW(0xaab3, 5);
            AslA(cpu, 0xaab8);
            Tax(cpu, 0xaab9);
            uint16_t event = JmpTableX(cpu, 0xaaba, EVENT_CASES);
            if (event == ENDS_PATH) return EndWithMarker(cpu, 0xaac7);
            if (event == STARTS_LEG) IncAbs(cpu, 0xaaca, LEG);
        }
        GUEST_STEP(PointEvery(cpu, 0xaacd, 3));
        LdaAbs(cpu, 0xaadb, AIRBORNE);
        if (!Beq(cpu, 0xaade)) {
            JmpAbs(cpu, 0xaae0);
            continue;
        }
        LdaAbs(cpu, 0xaae3, PREVIEW_STEPS);
        CmpAbs(cpu, 0xaae6, STEP_LIMIT);
        if (Bcs(cpu, 0xaae9)) return EndWithMarker(cpu, 0xaaee);
        JmpAbs(cpu, 0xaaeb);
    }
}

/* $81:AA61. The ball rolled off the course: end the path on the border it crossed, on the
 * floor of the last cell. */
static RecompReturn RollPathOffCourse(CpuState *cpu) {
    enum { BORDER_CASES = 0xaa92 };              /* by WALL_SIDE */
    LdaAbs(cpu, 0xaa61, OLD_Z_FRACTION);
    StaAbs(cpu, 0xaa64, Z_FRACTION);
    LdaAbs(cpu, 0xaa67, OLD_Z_LEVEL);
    StaAbs(cpu, 0xaa6a, Z_LEVEL);
    LdaAbs(cpu, 0xaa6d, OLD_FLOOR_FRACTION);
    StaAbs(cpu, 0xaa70, FLOOR_FRACTION);
    LdaAbs(cpu, 0xaa73, OLD_FLOOR_LEVEL);
    StaAbs(cpu, 0xaa76, FLOOR_LEVEL);
    LdaAbs(cpu, 0xaa79, OLD_SURFACE);
    StaAbs(cpu, 0xaa7c, SURFACE);
    LdaAbs(cpu, 0xaa7f, OLD_SHAPE);
    StaAbs(cpu, 0xaa82, SHAPE);
    LdaAbs(cpu, 0xaa85, WALL_SIDE);
    BELOW(0xaa88, 4);
    AslA(cpu, 0xaa8d);
    Tax(cpu, 0xaa8e);
    uint16_t side = JmpTableX(cpu, 0xaa8f, BORDER_CASES);
    switch (side) {
    case 0xaa9a:
        IncAbs(cpu, 0xaa9a, Y_CELL);
        /* fall through */
    case 0xaa9d:
        StzAbs(cpu, 0xaa9d, Y_FRACTION);
        Bra(cpu, 0xaaa0);
        break;
    case 0xaaa2:
        IncAbs(cpu, 0xaaa2, X_CELL);
        /* fall through */
    default:
        StzAbs(cpu, 0xaaa5, X_FRACTION);
        break;
    }
    return EndWithMarker(cpu, 0xaaa8);
}

/* $81:AAF1. A ball in the air, to its first bounce or the limit. */
static RecompReturn FlightPath(CpuState *cpu) {
    enum { EVENT_CASES = 0xab97, ENDS_PATH = 0xaba1, STARTS_LEG = 0xaba4 };
    Nop(cpu, 0xaaf1);
    Nop(cpu, 0xaaf2);
    for (;;) {
        IncAbs(cpu, 0xaaf3, PREVIEW_STEPS);
        GUEST_CALL(JsrBody(cpu, 0xaaf6, PreviewStep));
        LdaAbs(cpu, 0xaaf9, AIRBORNE);
        CmpAbs(cpu, 0xaafc, OLD_AIRBORNE);
        bool over_course = true;
        if (Bne(cpu, 0xaaff)) {
            IncAbs(cpu, 0xab07, LEG);
            LdaAbs(cpu, 0xab0a, SHAPE);
            if (!Bne(cpu, 0xab0d)) {
                GUEST_STEP(FlightPathOffCourse(cpu));
                over_course = false;
            }
        } else {
            Tax(cpu, 0xab01);
            if (!Bne(cpu, 0xab02)) {
                JmpAbs(cpu, 0xab04);
                over_course = false;
            }
        }
        if (over_course) {
            GUEST_CALL(JsrBody(cpu, 0xab80, LeaveCourse));
            if (!Bcc(cpu, 0xab83)) return EndWithMarker(cpu, 0xab85);
        }

        LdaAbs(cpu, 0xab88, STEP_EVENT);
        if (!Beq(cpu, 0xab8b)) {
            BELOW(0xab8d, 5);
            AslA(cpu, 0xab92);
            Tax(cpu, 0xab93);
            uint16_t event = JmpTableX(cpu, 0xab94, EVENT_CASES);
            if (event == ENDS_PATH) return EndWithMarker(cpu, 0xaba1);
            if (event == STARTS_LEG) IncAbs(cpu, 0xaba4, LEG);
        }
        GUEST_STEP(PointEvery(cpu, 0xaba7, 3));
        LdaAbs(cpu, 0xabb5, AIRBORNE);
        if (!Beq(cpu, 0xabb8)) {
            JmpAbs(cpu, 0xabba);
            continue;
        }
        LdaAbs(cpu, 0xabbd, PREVIEW_STEPS);
        CmpAbs(cpu, 0xabc0, STEP_LIMIT);
        if (Bcs(cpu, 0xabc3)) return EndWithMarker(cpu, 0xabc8);
        JmpAbs(cpu, 0xabc5);
    }
}

/* $81:AB0F. A rolling ball fell off the course: remember the border it crossed as a
 * marker, in case nothing is below. The path goes on. */
static RecompReturn FlightPathOffCourse(CpuState *cpu) {
    enum {
        BORDER_X_FRACTION = 0xb0, BORDER_X_CELL = 0xb2, BORDER_Y_FRACTION = 0xb4,
        BORDER_Y_CELL = 0xb6,
        BORDER_CASES = 0xab39,                   /* by WALL_SIDE */
    };
    IncAbs(cpu, 0xab0f, PAST_EDGE);
    LdaAbs(cpu, 0xab12, POINT_COUNT);
    StaAbs(cpu, 0xab15, POINTS_BEFORE_EDGE);
    LdaAbs(cpu, 0xab18, X_FRACTION);
    StaDp(cpu, 0xab1b, BORDER_X_FRACTION);
    LdaAbs(cpu, 0xab1d, X_CELL);
    StaDp(cpu, 0xab20, BORDER_X_CELL);
    LdaAbs(cpu, 0xab22, Y_FRACTION);
    StaDp(cpu, 0xab25, BORDER_Y_FRACTION);
    LdaAbs(cpu, 0xab27, Y_CELL);
    StaDp(cpu, 0xab2a, BORDER_Y_CELL);
    LdaAbs(cpu, 0xab2c, WALL_SIDE);
    BELOW(0xab2f, 4);
    AslA(cpu, 0xab34);
    Tax(cpu, 0xab35);
    uint16_t side = JmpTableX(cpu, 0xab36, BORDER_CASES);
    switch (side) {
    case 0xab41:
        IncDp(cpu, 0xab41, BORDER_Y_CELL);
        /* fall through */
    case 0xab43:
        StzDp(cpu, 0xab43, BORDER_Y_FRACTION);
        Bra(cpu, 0xab45);
        break;
    case 0xab47:
        IncDp(cpu, 0xab47, BORDER_X_CELL);
        /* fall through */
    default:
        StzDp(cpu, 0xab49, BORDER_X_FRACTION);
        break;
    }
    LdaAbs(cpu, 0xab4b, MARKER_COUNT);
    AslA(cpu, 0xab4e);
    Tax(cpu, 0xab4f);
    LdaDp(cpu, 0xab50, BORDER_X_FRACTION);
    StaAbsX(cpu, 0xab52, MARKER_X_FRACTION);
    LdaDp(cpu, 0xab55, BORDER_X_CELL);
    StaAbsX(cpu, 0xab57, MARKER_X);
    LdaDp(cpu, 0xab5a, BORDER_Y_FRACTION);
    StaAbsX(cpu, 0xab5c, MARKER_Y_FRACTION);
    LdaDp(cpu, 0xab5f, BORDER_Y_CELL);
    StaAbsX(cpu, 0xab61, MARKER_Y);
    LdaAbs(cpu, 0xab64, OLD_FLOOR_FRACTION);
    StaAbsX(cpu, 0xab67, MARKER_Z_FRACTION);
    LdaAbs(cpu, 0xab6a, OLD_FLOOR_LEVEL);
    StaAbsX(cpu, 0xab6d, MARKER_Z);
    LdaImm(cpu, 0xab70, ART_BALL);
    LdyAbs(cpu, 0xab73, TURN);
    if (!Beq(cpu, 0xab76)) LdaImm(cpu, 0xab78, ART_BALL_ALTERNATE);
    StaAbsX(cpu, 0xab7b, MARKER_ART);
    Bra(cpu, 0xab7e);
    return RECOMP_RETURN_NORMAL;
}

/* $81:ABCB. A lofted ball, with a marker at each bounce until there are MARKER_LIMIT of
 * them; when it stays on the ground it rolls for as long as a rolling shot. */
static RecompReturn BouncePath(CpuState *cpu) {
    enum { EVENT_CASES = 0xac05, ADDS_MARKER = 0xac0f, STARTS_LEG = 0xac1e };
    Nop(cpu, 0xabcb);
    Nop(cpu, 0xabcc);
    for (;;) {
        IncAbs(cpu, 0xabcd, PREVIEW_STEPS);
        GUEST_CALL(JsrBody(cpu, 0xabd0, PreviewStep));
        LdaAbs(cpu, 0xabd3, AIRBORNE);
        CmpAbs(cpu, 0xabd6, OLD_AIRBORNE);
        if (Bne(cpu, 0xabd9)) {
            LdaLong(cpu, 0xabdd, STEP_LIMITS);
            Clc(cpu, 0xabe1);
            AdcAbs(cpu, 0xabe2, PREVIEW_STEPS);
            StaAbs(cpu, 0xabe5, STEP_LIMIT);
            IncAbs(cpu, 0xabe8, LEG);
            JmpAbs(cpu, 0xabeb);
            return RollPath(cpu);
        }
        Bra(cpu, 0xabdb);
        GUEST_CALL(JsrBody(cpu, 0xabee, LeaveCourse));
        if (!Bcc(cpu, 0xabf1)) return EndWithMarker(cpu, 0xabf3);

        LdaAbs(cpu, 0xabf6, STEP_EVENT);
        if (!Beq(cpu, 0xabf9)) {
            BELOW(0xabfb, 5);
            AslA(cpu, 0xac00);
            Tax(cpu, 0xac01);
            uint16_t event = JmpTableX(cpu, 0xac02, EVENT_CASES);
            if (event == ADDS_MARKER) {
                GUEST_CALL(JsrBody(cpu, 0xac0f, AddMarker));
                IncAbs(cpu, 0xac12, LEG);
                LdaAbs(cpu, 0xac15, MARKER_COUNT);
                CmpAbs(cpu, 0xac18, MARKER_LIMIT);
                if (!Bcc(cpu, 0xac1b)) return Rts(cpu, 0xac1d);
            } else if (event == STARTS_LEG) {
                IncAbs(cpu, 0xac1e, LEG);
            }
        }
        GUEST_STEP(PointEvery(cpu, 0xac21, 5));
        LdaAbs(cpu, 0xac2f, PREVIEW_STEPS);
        CmpAbs(cpu, 0xac32, STEP_LIMIT);
        if (Bcs(cpu, 0xac35)) return EndWithMarker(cpu, 0xac3a);
        JmpAbs(cpu, 0xac37);
    }
}

/* $81:A9B8. Work out the path of the shot: the ball starts at START_X with the velocity
 * of LaunchVelocity and moves in the live ball record. */
static RecompReturn PreviewPath(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa9b8, BallToStart));
    StzAbs(cpu, 0xa9bb, SHOT_STARTED);
    StzAbs(cpu, 0xa9be, PREVIEW_STEPS);
    StzAbs(cpu, 0xa9c1, MARKER_COUNT);
    StzAbs(cpu, 0xa9c4, LEG);
    StzAbs(cpu, 0xa9c7, PAST_EDGE);
    LdaImm(cpu, 0xa9ca, 1);
    StaAbs(cpu, 0xa9cd, STEPS_TO_POINT);
    StzAbs(cpu, 0xa9d0, POINT_COUNT);
    StzAbs(cpu, 0xa9d3, AIR_STEPS);
    LdxAbs(cpu, 0xa9d6, TURN_PLAYER);
    LdaAbsX(cpu, 0xa9d9, PLAYER_IN_WATER);
    StaAbs(cpu, 0xa9dc, IN_WATER);
    StzAbs(cpu, 0xa9df, SEAM_STEPS);
    StzAbs(cpu, 0xa9e2, WATER_LEVEL);
    StzAbs(cpu, 0xa9e5, WATER_FRACTION);
    LdaAbs(cpu, 0xa9e8, POWER_MAX);
    GUEST_CALL(JslBody(cpu, 0xa9eb, ShotSpeed));
    LdaAbs(cpu, 0xa9ef, CHOSEN_SPIN_SIDE);
    StaAbs(cpu, 0xa9f2, SPIN_SIDE);
    LdaAbs(cpu, 0xa9f5, CHOSEN_SPIN_AHEAD);
    StaAbs(cpu, 0xa9f8, SPIN_AHEAD);
    GUEST_CALL(JsrBody(cpu, 0xa9fb, SpinFromChoice));
    GUEST_CALL(JslBody(cpu, 0xa9fe, LaunchVelocity));
    LdaAbs(cpu, 0xaa02, PREVIEW_KIND);
    AslA(cpu, 0xaa05);
    Tax(cpu, 0xaa06);
    LdaLongX(cpu, 0xaa07, STEP_LIMITS);
    StaAbs(cpu, 0xaa0b, STEP_LIMIT);
    return KdcFlowPredictionLength(cpu);
}

/* $81:AA17. The rest, after the point where features may change the length. Also entered
 * from there when the first part ran in the interpreter. */
RecompReturn KdcAimPreviewFollow(CpuState *cpu) {
    enum {
        PATH_KINDS = 0xaa34, ROLLS = 0xaa44, FLIES = 0xaaf1,     /* code by PREVIEW_KIND */
        PATH_RETURN = 0xaa3a,                                    /* where the path returns to */
    };
    GUEST_CALL(JslGuest(cpu, 0xaa17, AT(KdcHleBallCellUpdate)));
    GUEST_CALL(JslBody(cpu, 0xaa1b, BallToFloor));
    GUEST_CALL(JslGuest(cpu, 0xaa1f, AT(KdcHleBallStateSnapshot)));
    LdaAbs(cpu, 0xaa23, PREVIEW_KIND);
    BELOW(0xaa26, 3);
    AslA(cpu, 0xaa2b);
    Tax(cpu, 0xaa2c);
    LdaImm(cpu, 0xaa2d, PATH_RETURN - 1);
    Pha(cpu, 0xaa30);
    uint16_t kind = JmpTableX(cpu, 0xaa31, PATH_KINDS);
    GUEST_CALL(kind == ROLLS ? RollPath(cpu) : kind == FLIES ? FlightPath(cpu)
                                                              : BouncePath(cpu));
    StzAbs(cpu, 0xaa3a, FELL_OUT);
    return Rtl(cpu, 0xaa3d);
}

/* ---- Every frame of aiming ---------------------------------------------------- */

/* $81:A98F. Nothing has changed. A guide of kind 2 grows to its full number of markers
 * once the aim has been still for a while. */
static RecompReturn PreviewIdle(CpuState *cpu) {
    LdaAbs(cpu, 0xa98f, FINAL_BATTLE);
    if (!Bne(cpu, 0xa992)) {
        LdaAbs(cpu, 0xa994, PREVIEW_KIND);
        CmpImm(cpu, 0xa997, PATH_BOUNCES);
        if (!Bne(cpu, 0xa99a)) {
            LdaAbs(cpu, 0xa99c, EXTEND_DELAY);
            if (!Beq(cpu, 0xa99f)) {
                DecAbs(cpu, 0xa9a1, EXTEND_DELAY);
                if (!Bne(cpu, 0xa9a4)) {
                    LdaAbs(cpu, 0xa9a6, MARKERS_ALLOWED);
                    StaAbs(cpu, 0xa9a9, MARKER_LIMIT);
                    JmpAbs(cpu, 0xa9ac);
                    return PreviewCompute(cpu);
                }
            }
        }
    }
    GUEST_CALL(JslGuest(cpu, 0xa9af, AT(KdcHleCourseMarkersSubmit)));
    GUEST_CALL(JslGuest(cpu, 0xa9b3, AT(KdcHleTrailSubmit)));
    return Rts(cpu, 0xa9b7);
}

/* $81:A970 */
static RecompReturn PreviewCompute(CpuState *cpu) {
    StzAbs(cpu, 0xa970, PREVIEW_STALE);
    GUEST_CALL(JslBody(cpu, 0xa973, LaunchVelocity));
    GUEST_CALL(JslBody(cpu, 0xa977, PreviewPath));
    LdaImm(cpu, 0xa97b, 5);
    StaAbs(cpu, 0xa97e, TRAIL_TIMER);
    StzAbs(cpu, 0xa981, TRAIL_PHASE);
    GUEST_CALL(JslBody(cpu, 0xa984, ViewAngle));
    LdaImm(cpu, 0xa988, 0x0053);
    GUEST_CALL(JslGuest(cpu, 0xa98b, AT(KdcHleSoundEffectPlay)));
    return PreviewIdle(cpu);
}

/* $81:A956. Run by the aiming loop every frame: work the path out again if the aim has
 * changed, then draw it. */
static RecompReturn PreviewRefresh(CpuState *cpu) {
    LdaAbs(cpu, 0xa956, PREVIEW_STALE);
    if (Beq(cpu, 0xa959)) return PreviewIdle(cpu);
    LdaImm(cpu, 0xa95b, 1);
    StaAbs(cpu, 0xa95e, MARKER_LIMIT);
    StzAbs(cpu, 0xa961, EXTEND_DELAY);
    LdxAbs(cpu, 0xa964, MARKERS_ALLOWED);
    Dex(cpu, 0xa967);
    if (Beq(cpu, 0xa968)) return PreviewCompute(cpu);
    LdaImm(cpu, 0xa96a, 0x0010);
    StaAbs(cpu, 0xa96d, EXTEND_DELAY);
    return PreviewCompute(cpu);
}

/* ---- Entries ------------------------------------------------------------------ */

RecompReturn KdcHleAimRefresh(CpuState *cpu) {
    return GuestEnter(cpu, 0xa956, 2, GuestNative16(cpu), PreviewRefresh);
}
RecompReturn KdcHleAimIdle(CpuState *cpu) {
    return GuestEnter(cpu, 0xa98f, 2, GuestNative16(cpu), PreviewIdle);
}
RecompReturn KdcHleAimPath(CpuState *cpu) {
    return GuestEnter(cpu, 0xa9b8, 3, GuestNative16(cpu), PreviewPath);
}
RecompReturn KdcHleAimLeaveCourse(CpuState *cpu) {
    return GuestEnter(cpu, 0xac3d, 2, GuestNative16(cpu), LeaveCourse);
}
RecompReturn KdcHleAimAddPoint(CpuState *cpu) {
    return GuestEnter(cpu, 0xac93, 2, GuestNative16(cpu), AddPoint);
}
RecompReturn KdcHleAimAddMarker(CpuState *cpu) {
    return GuestEnter(cpu, 0xad97, 2, GuestNative16(cpu), AddMarker);
}
RecompReturn KdcHleAimStep(CpuState *cpu) {
    return GuestEnter(cpu, 0xaf82, 2, GuestNative16(cpu), PreviewStep);
}
RecompReturn KdcHleAimLaunch(CpuState *cpu) {
    return GuestEnter(cpu, 0xba0b, 3, GuestNative16(cpu), LaunchVelocity);
}
RecompReturn KdcHleAimLaunchAt(CpuState *cpu) {
    return GuestEnter(cpu, 0xba0e, 3, GuestNative16(cpu), LaunchVelocityAt);
}
RecompReturn KdcHleAimHorizontalPart(CpuState *cpu) {
    return GuestEnter(cpu, 0xba63, 2, GuestNative16(cpu), HorizontalPart);
}
RecompReturn KdcHleAimBallToStart(CpuState *cpu) {
    return GuestEnter(cpu, 0xbb18, 2, GuestNative16(cpu), BallToStart);
}
RecompReturn KdcHleAimBallToFloor(CpuState *cpu) {
    return GuestEnter(cpu, 0xbb3d, 3, GuestNative16(cpu), BallToFloor);
}
RecompReturn KdcHleAimViewAngle(CpuState *cpu) {
    return GuestEnter(cpu, 0xbb4a, 3, GuestNative16(cpu), ViewAngle);
}
RecompReturn KdcHleAimPointPriority(CpuState *cpu) {
    return GuestEnter(cpu, 0xbb62, 2, GuestNative16(cpu), PointPriority);
}
RecompReturn KdcHleAimSpin(CpuState *cpu) {
    return GuestEnter(cpu, 0xc1d5, 2, GuestNative16(cpu), SpinFromChoice);
}
RecompReturn KdcHleAimShotSpeed(CpuState *cpu) {
    return GuestEnter(cpu, 0xc2e9, 3, GuestNative16(cpu), ShotSpeed);
}
RecompReturn KdcHleAimObjectOrder(CpuState *cpu) {
    return GuestEnter(cpu, 0xe26b, 3, GuestNative16(cpu), ObjectOrder);
}
