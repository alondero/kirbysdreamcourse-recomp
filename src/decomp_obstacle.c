/* Collisions with the obstacles of a course, $82:E6B4-$82:EFCE: the geometry
 * that the special floors share. See decomp_special_floors.c. */
#include "decomp_obstacle.h"

#include "decomp_ball_state.h"
#include "decomp_scene_memory.h"
#include "decomp_shot_state.h"

/* Bodies that this unit calls directly, for JslBody and JmlBody. */
enum {
    AT_VelocityRotate = AT(KdcHleObstacleVelocityRotate),
    AT_VectorRotate = AT(KdcHleObstacleVectorRotate),
};

enum {                                           /* direct page */
    BALL_X = 0x00, BALL_Y = 0x04, BALL_Z = 0x08, BALL_RADIUS = 0x0c, MASS_A = 0x0e, IN_X = 0x10,
    IN_Y = 0x12, IN_Z = 0x14, OUT_X = 0x16, OUT_Y = 0x18, OUT_Z = 0x1a, AXES_NEAR = 0x1c,
    OBSTACLE_X = 0x20, OBSTACLE_Y = 0x24, OBSTACLE_Z = 0x28, OBSTACLE_RADIUS = 0x2c,
    MASS_B = 0x2e, OBJ_X = 0x30, OBJ_Y = 0x32, OBJ_Z = 0x34, OBJ_OUT_X = 0x36, OBJ_OUT_Y = 0x38,
    OBJ_OUT_Z = 0x3a, TERM_A = 0x3c, TERM_B = 0x3e, APART_X = 0x40, APART_Y = 0x44,
    APART_Z = 0x48, DISTANCE_X = 0x4c, M00 = 0x4c, M01 = 0x4e, DISTANCE_Y = 0x50, M02 = 0x50,
    M10 = 0x52, DISTANCE_Z = 0x54, M11 = 0x54, M12 = 0x56, M20 = 0x58, REACH = 0x58,
    AZIMUTH = 0x5a, M21 = 0x5a, M22 = 0x5c, POLAR = 0x5c, COS_AZIMUTH = 0x5e, COS_POLAR = 0x60,
    SIN_AZIMUTH = 0x62, SIN_POLAR = 0x64, COS_COS = 0x66, COS_SIN = 0x68, SIN_COS = 0x6a,
    SIN_SIN = 0x6c, A_ALONG = 0x6e, A_ACROSS = 0x70, A_NORMAL = 0x72, A_NORMAL_NEW = 0x74,
    B_ALONG = 0x76, B_ACROSS = 0x78, B_NORMAL = 0x7a, B_NORMAL_NEW = 0x7c,
};

#define OBSTACLE_MATRICES 0x889390u          /* by direction, twelve bytes for a degree */

static RecompReturn ReflectFromPoint(CpuState *cpu);
static RecompReturn ArrowTurnMinusY(CpuState *cpu);
static RecompReturn ArrowTurnPlusX(CpuState *cpu);
static RecompReturn ArrowTurnPlusY(CpuState *cpu);
static RecompReturn ArrowTurnMinusX(CpuState *cpu);
static RecompReturn ArrowTurnX(CpuState *cpu);
static RecompReturn ArrowTurnY(CpuState *cpu);
static RecompReturn VelocityRotate(CpuState *cpu);
static RecompReturn VectorRotate(CpuState *cpu);

/* A = A * the factor at direct-page address d, both signed, by magnitude; 27 bytes. */
static RecompReturn TimesFactor(CpuState *cpu, uint16_t pc, uint8_t d) {
    Tay(cpu, pc);
    NegateIfMinus(cpu, (uint16_t)(pc + 0x01));
    LdxDp(cpu, (uint16_t)(pc + 0x07), d);
    GUEST_CALL(JslGuest(cpu, (uint16_t)(pc + 0x09), AT(KdcHleMultiplySigned)));
    AslAbs(cpu, (uint16_t)(pc + 0x0d), PRODUCT);
    LdaAbs(cpu, (uint16_t)(pc + 0x10), PRODUCT_HIGH);
    RolA(cpu, (uint16_t)(pc + 0x13));
    Tyx(cpu, (uint16_t)(pc + 0x14));
    NegateIfMinus(cpu, (uint16_t)(pc + 0x15));
    return RECOMP_RETURN_NORMAL;
}

/* $82:E6B4. Reflect the velocity off an upright cylinder in the middle of the cell. */
static RecompReturn ReflectFromCellCenter(CpuState *cpu) {
    LdaAbs(cpu, 0xe6b4, Y_FRACTION);
    EorImm(cpu, 0xe6b7, 0x8000);
    Tax(cpu, 0xe6ba);
    LdaAbs(cpu, 0xe6bb, X_FRACTION);
    EorImm(cpu, 0xe6be, 0x8000);
    return ReflectFromPoint(cpu);
}

/* $82:E6C1. The same around the point whose offset is (A, X), by the rotation matrix for
 * the direction to it. The matrix is in rows; the middle column is zero but for the
 * vertical axis. */
static RecompReturn ReflectFromPoint(CpuState *cpu) {
    enum { DEGREES_BY_FOUR = 0x00 };
    GUEST_CALL(JslGuest(cpu, 0xe6c1, AT(KdcHleDirection)));
    AslA(cpu, 0xe6c5);
    AslA(cpu, 0xe6c6);
    StaDp(cpu, 0xe6c7, DEGREES_BY_FOUR);
    AslA(cpu, 0xe6c9);
    Clc(cpu, 0xe6ca);
    AdcDp(cpu, 0xe6cb, DEGREES_BY_FOUR);
    Tax(cpu, 0xe6cd);
    LdaLongX(cpu, 0xe6ce, OBSTACLE_MATRICES);
    StaDp(cpu, 0xe6d2, M00);
    LdaLongX(cpu, 0xe6d4, OBSTACLE_MATRICES + 2);
    StaDp(cpu, 0xe6d8, M01);
    StaDp(cpu, 0xe6da, M10);
    LdaLongX(cpu, 0xe6dc, OBSTACLE_MATRICES + 4);
    StaDp(cpu, 0xe6e0, M02);
    StaDp(cpu, 0xe6e2, M20);
    LdaLongX(cpu, 0xe6e4, OBSTACLE_MATRICES + 6);
    StaDp(cpu, 0xe6e8, M11);
    LdaLongX(cpu, 0xe6ea, OBSTACLE_MATRICES + 8);
    StaDp(cpu, 0xe6ee, M12);
    StaDp(cpu, 0xe6f0, M21);
    LdaLongX(cpu, 0xe6f2, OBSTACLE_MATRICES + 10);
    StaDp(cpu, 0xe6f6, M22);
    GUEST_CALL(JslGuest(cpu, 0xe6f8, AT(KdcHleBallVelocityTransformFar)));
    GUEST_CALL(JslGuest(cpu, 0xe6fc, AT(KdcHleBallHeadingUpdate)));
    return Rtl(cpu, 0xe700);
}

/* $82:E701. Carry set if the two spheres at BALL_X.. and OBSTACLE_X.. are closer than the
 * sum of their radii on every axis; APART_X.. are the offsets and AXES_NEAR counts the axes
 * that passed. */
static RecompReturn SphereTest(CpuState *cpu) {
    StzDp(cpu, 0xe701, AXES_NEAR);
    LdaDp(cpu, 0xe703, BALL_RADIUS);
    Clc(cpu, 0xe705);
    AdcDp(cpu, 0xe706, OBSTACLE_RADIUS);
    StaDp(cpu, 0xe708, REACH);
    LdaDp(cpu, 0xe70a, OBSTACLE_X);
    Sec(cpu, 0xe70c);
    SbcDp(cpu, 0xe70d, BALL_X);
    StaDp(cpu, 0xe70f, APART_X);
    StaDp(cpu, 0xe711, DISTANCE_X);
    LdaDp(cpu, 0xe713, OBSTACLE_X + 2);
    SbcDp(cpu, 0xe715, BALL_X + 2);
    StaDp(cpu, 0xe717, APART_X + 2);
    StaDp(cpu, 0xe719, DISTANCE_X + 2);
    if (!Bpl(cpu, 0xe71b)) {
        NegateLong(cpu, 0xe71d, DISTANCE_X);
    }
    if (!Bne(cpu, 0xe736)) {
        LdaDp(cpu, 0xe738, DISTANCE_X);
        CmpDp(cpu, 0xe73a, REACH);
        if (!Bcs(cpu, 0xe73c)) {
            IncDp(cpu, 0xe73e, AXES_NEAR);
            LdaDp(cpu, 0xe740, OBSTACLE_Y);
            Sec(cpu, 0xe742);
            SbcDp(cpu, 0xe743, BALL_Y);
            StaDp(cpu, 0xe745, APART_Y);
            StaDp(cpu, 0xe747, DISTANCE_Y);
            LdaDp(cpu, 0xe749, OBSTACLE_Y + 2);
            SbcDp(cpu, 0xe74b, BALL_Y + 2);
            StaDp(cpu, 0xe74d, APART_Y + 2);
            StaDp(cpu, 0xe74f, DISTANCE_Y + 2);
            if (!Bpl(cpu, 0xe751)) {
                NegateLong(cpu, 0xe753, DISTANCE_Y);
            }
            if (!Bne(cpu, 0xe76c)) {
                LdaDp(cpu, 0xe76e, DISTANCE_Y);
                CmpDp(cpu, 0xe770, REACH);
                if (!Bcs(cpu, 0xe772)) {
                    IncDp(cpu, 0xe774, AXES_NEAR);
                    LdaDp(cpu, 0xe776, OBSTACLE_Z);
                    Sec(cpu, 0xe778);
                    SbcDp(cpu, 0xe779, BALL_Z);
                    StaDp(cpu, 0xe77b, APART_Z);
                    StaDp(cpu, 0xe77d, DISTANCE_Z);
                    LdaDp(cpu, 0xe77f, OBSTACLE_Z + 2);
                    SbcDp(cpu, 0xe781, BALL_Z + 2);
                    StaDp(cpu, 0xe783, APART_Z + 2);
                    StaDp(cpu, 0xe785, DISTANCE_Z + 2);
                    if (!Bpl(cpu, 0xe787)) {
                        NegateLong(cpu, 0xe789, DISTANCE_Z);
                    }
                    if (!Bne(cpu, 0xe7a2)) {
                        LdaDp(cpu, 0xe7a4, DISTANCE_Z);
                        CmpDp(cpu, 0xe7a6, REACH);
                        if (!Bcs(cpu, 0xe7a8)) {
                            IncDp(cpu, 0xe7aa, AXES_NEAR);
                            Sec(cpu, 0xe7ac);
                            return Rtl(cpu, 0xe7ad);
                        }
                    }
                }
            }
        }
    }
    Clc(cpu, 0xe7ae);
    return Rtl(cpu, 0xe7af);
}

/* $82:E7B0. Exchange momentum along the line between two bodies of velocities IN_X.. and
 * OBJ_X.., with the offsets of SphereTest. Each velocity is turned into axes along and
 * across that line, the components along it are swapped, and both are turned back, to
 * OUT_X.. and OBJ_OUT_X.. The game skips the swap where MASS_A and MASS_B differ. */
static RecompReturn SphereCollision(CpuState *cpu) {
    LdxDp(cpu, 0xe7b0, APART_Y);
    LdaDp(cpu, 0xe7b2, APART_Z);
    GUEST_CALL(JslGuest(cpu, 0xe7b4, AT(KdcHleDirection)));
    StaDp(cpu, 0xe7b8, AZIMUTH);
    GUEST_CALL(JslGuest(cpu, 0xe7ba, AT(KdcHleSine)));
    StaDp(cpu, 0xe7be, SIN_AZIMUTH);
    LdaDp(cpu, 0xe7c0, AZIMUTH);
    GUEST_CALL(JslGuest(cpu, 0xe7c2, AT(KdcHleCosine)));
    StaDp(cpu, 0xe7c6, COS_AZIMUTH);
    LdaDp(cpu, 0xe7c8, APART_Y);
    GUEST_CALL(TimesFactor(cpu, 0xe7ca, SIN_AZIMUTH));
    StaDp(cpu, 0xe7e5, TERM_A);
    LdaDp(cpu, 0xe7e7, APART_Z);
    GUEST_CALL(TimesFactor(cpu, 0xe7e9, COS_AZIMUTH));
    Clc(cpu, 0xe804);
    AdcDp(cpu, 0xe805, TERM_A);
    LdxDp(cpu, 0xe807, APART_X);
    GUEST_CALL(JslGuest(cpu, 0xe809, AT(KdcHleDirection)));
    StaDp(cpu, 0xe80d, POLAR);
    GUEST_CALL(JslGuest(cpu, 0xe80f, AT(KdcHleSine)));
    StaDp(cpu, 0xe813, SIN_POLAR);
    LdaDp(cpu, 0xe815, POLAR);
    GUEST_CALL(JslGuest(cpu, 0xe817, AT(KdcHleCosine)));
    StaDp(cpu, 0xe81b, COS_POLAR);
    LdaDp(cpu, 0xe81d, COS_AZIMUTH);
    GUEST_CALL(TimesFactor(cpu, 0xe81f, COS_POLAR));
    StaDp(cpu, 0xe83a, COS_COS);
    LdaDp(cpu, 0xe83c, COS_AZIMUTH);
    GUEST_CALL(TimesFactor(cpu, 0xe83e, SIN_POLAR));
    StaDp(cpu, 0xe859, COS_SIN);
    LdaDp(cpu, 0xe85b, SIN_AZIMUTH);
    GUEST_CALL(TimesFactor(cpu, 0xe85d, COS_POLAR));
    StaDp(cpu, 0xe878, SIN_COS);
    LdaDp(cpu, 0xe87a, SIN_AZIMUTH);
    GUEST_CALL(TimesFactor(cpu, 0xe87c, SIN_POLAR));
    StaDp(cpu, 0xe897, SIN_SIN);
    LdaDp(cpu, 0xe899, IN_Y);
    GUEST_CALL(TimesFactor(cpu, 0xe89b, SIN_SIN));
    StaDp(cpu, 0xe8b6, TERM_A);
    LdaDp(cpu, 0xe8b8, IN_Z);
    GUEST_CALL(TimesFactor(cpu, 0xe8ba, COS_SIN));
    StaDp(cpu, 0xe8d5, TERM_B);
    LdaDp(cpu, 0xe8d7, IN_X);
    GUEST_CALL(TimesFactor(cpu, 0xe8d9, COS_POLAR));
    Sec(cpu, 0xe8f4);
    SbcDp(cpu, 0xe8f5, TERM_A);
    Sec(cpu, 0xe8f7);
    SbcDp(cpu, 0xe8f8, TERM_B);
    StaDp(cpu, 0xe8fa, A_ALONG);
    LdaDp(cpu, 0xe8fc, IN_Z);
    GUEST_CALL(TimesFactor(cpu, 0xe8fe, SIN_AZIMUTH));
    StaDp(cpu, 0xe919, TERM_A);
    LdaDp(cpu, 0xe91b, IN_Y);
    GUEST_CALL(TimesFactor(cpu, 0xe91d, COS_AZIMUTH));
    Sec(cpu, 0xe938);
    SbcDp(cpu, 0xe939, TERM_A);
    StaDp(cpu, 0xe93b, A_ACROSS);
    LdaDp(cpu, 0xe93d, IN_Y);
    GUEST_CALL(TimesFactor(cpu, 0xe93f, SIN_COS));
    StaDp(cpu, 0xe95a, TERM_A);
    LdaDp(cpu, 0xe95c, IN_Z);
    GUEST_CALL(TimesFactor(cpu, 0xe95e, COS_COS));
    StaDp(cpu, 0xe979, TERM_B);
    LdaDp(cpu, 0xe97b, IN_X);
    GUEST_CALL(TimesFactor(cpu, 0xe97d, SIN_POLAR));
    Clc(cpu, 0xe998);
    AdcDp(cpu, 0xe999, TERM_A);
    Clc(cpu, 0xe99b);
    AdcDp(cpu, 0xe99c, TERM_B);
    StaDp(cpu, 0xe99e, A_NORMAL);
    LdaDp(cpu, 0xe9a0, OBJ_Y);
    GUEST_CALL(TimesFactor(cpu, 0xe9a2, SIN_SIN));
    StaDp(cpu, 0xe9bd, TERM_A);
    LdaDp(cpu, 0xe9bf, OBJ_Z);
    GUEST_CALL(TimesFactor(cpu, 0xe9c1, COS_SIN));
    StaDp(cpu, 0xe9dc, TERM_B);
    LdaDp(cpu, 0xe9de, OBJ_X);
    GUEST_CALL(TimesFactor(cpu, 0xe9e0, COS_POLAR));
    Sec(cpu, 0xe9fb);
    SbcDp(cpu, 0xe9fc, TERM_A);
    Sec(cpu, 0xe9fe);
    SbcDp(cpu, 0xe9ff, TERM_B);
    StaDp(cpu, 0xea01, B_ALONG);
    LdaDp(cpu, 0xea03, OBJ_Z);
    GUEST_CALL(TimesFactor(cpu, 0xea05, SIN_AZIMUTH));
    StaDp(cpu, 0xea20, TERM_A);
    LdaDp(cpu, 0xea22, OBJ_Y);
    GUEST_CALL(TimesFactor(cpu, 0xea24, COS_AZIMUTH));
    Sec(cpu, 0xea3f);
    SbcDp(cpu, 0xea40, TERM_A);
    StaDp(cpu, 0xea42, B_ACROSS);
    LdaDp(cpu, 0xea44, OBJ_Y);
    GUEST_CALL(TimesFactor(cpu, 0xea46, SIN_COS));
    StaDp(cpu, 0xea61, TERM_A);
    LdaDp(cpu, 0xea63, OBJ_Z);
    GUEST_CALL(TimesFactor(cpu, 0xea65, COS_COS));
    StaDp(cpu, 0xea80, TERM_B);
    LdaDp(cpu, 0xea82, OBJ_X);
    GUEST_CALL(TimesFactor(cpu, 0xea84, SIN_POLAR));
    Clc(cpu, 0xea9f);
    AdcDp(cpu, 0xeaa0, TERM_A);
    Clc(cpu, 0xeaa2);
    AdcDp(cpu, 0xeaa3, TERM_B);
    StaDp(cpu, 0xeaa5, B_NORMAL);
    LdaDp(cpu, 0xeaa7, MASS_A);
    CmpDp(cpu, 0xeaa9, MASS_B);
    if (!Bne(cpu, 0xeaab)) {
        LdaDp(cpu, 0xeaad, A_NORMAL);
        StaDp(cpu, 0xeaaf, B_NORMAL_NEW);
        LdaDp(cpu, 0xeab1, B_NORMAL);
        StaDp(cpu, 0xeab3, A_NORMAL_NEW);
        JmpAbs(cpu, 0xeab5);
    }
    LdaDp(cpu, 0xeab8, A_NORMAL_NEW);
    GUEST_CALL(TimesFactor(cpu, 0xeaba, SIN_POLAR));
    StaDp(cpu, 0xead5, TERM_A);
    LdaDp(cpu, 0xead7, A_ALONG);
    GUEST_CALL(TimesFactor(cpu, 0xead9, COS_POLAR));
    Clc(cpu, 0xeaf4);
    AdcDp(cpu, 0xeaf5, TERM_A);
    StaDp(cpu, 0xeaf7, OUT_X);
    LdaDp(cpu, 0xeaf9, A_ACROSS);
    GUEST_CALL(TimesFactor(cpu, 0xeafb, COS_AZIMUTH));
    StaDp(cpu, 0xeb16, TERM_A);
    LdaDp(cpu, 0xeb18, A_NORMAL_NEW);
    GUEST_CALL(TimesFactor(cpu, 0xeb1a, SIN_COS));
    StaDp(cpu, 0xeb35, TERM_B);
    LdaDp(cpu, 0xeb37, A_ALONG);
    GUEST_CALL(TimesFactor(cpu, 0xeb39, SIN_SIN));
    NegateA(cpu, 0xeb54);
    Clc(cpu, 0xeb58);
    AdcDp(cpu, 0xeb59, TERM_A);
    Clc(cpu, 0xeb5b);
    AdcDp(cpu, 0xeb5c, TERM_B);
    StaDp(cpu, 0xeb5e, OUT_Y);
    LdaDp(cpu, 0xeb60, A_ACROSS);
    GUEST_CALL(TimesFactor(cpu, 0xeb62, SIN_AZIMUTH));
    StaDp(cpu, 0xeb7d, TERM_A);
    LdaDp(cpu, 0xeb7f, A_NORMAL_NEW);
    GUEST_CALL(TimesFactor(cpu, 0xeb81, COS_COS));
    StaDp(cpu, 0xeb9c, TERM_B);
    LdaDp(cpu, 0xeb9e, A_ALONG);
    GUEST_CALL(TimesFactor(cpu, 0xeba0, COS_SIN));
    NegateA(cpu, 0xebbb);
    Sec(cpu, 0xebbf);
    SbcDp(cpu, 0xebc0, TERM_A);
    Clc(cpu, 0xebc2);
    AdcDp(cpu, 0xebc3, TERM_B);
    StaDp(cpu, 0xebc5, OUT_Z);
    LdaDp(cpu, 0xebc7, B_NORMAL_NEW);
    GUEST_CALL(TimesFactor(cpu, 0xebc9, SIN_POLAR));
    StaDp(cpu, 0xebe4, TERM_A);
    LdaDp(cpu, 0xebe6, B_ALONG);
    GUEST_CALL(TimesFactor(cpu, 0xebe8, COS_POLAR));
    Clc(cpu, 0xec03);
    AdcDp(cpu, 0xec04, TERM_A);
    StaDp(cpu, 0xec06, OBJ_OUT_X);
    LdaDp(cpu, 0xec08, B_ACROSS);
    GUEST_CALL(TimesFactor(cpu, 0xec0a, COS_AZIMUTH));
    StaDp(cpu, 0xec25, TERM_A);
    LdaDp(cpu, 0xec27, B_NORMAL_NEW);
    GUEST_CALL(TimesFactor(cpu, 0xec29, SIN_COS));
    StaDp(cpu, 0xec44, TERM_B);
    LdaDp(cpu, 0xec46, B_ALONG);
    GUEST_CALL(TimesFactor(cpu, 0xec48, SIN_SIN));
    NegateA(cpu, 0xec63);
    Clc(cpu, 0xec67);
    AdcDp(cpu, 0xec68, TERM_A);
    Clc(cpu, 0xec6a);
    AdcDp(cpu, 0xec6b, TERM_B);
    StaDp(cpu, 0xec6d, OBJ_OUT_Y);
    LdaDp(cpu, 0xec6f, B_ACROSS);
    GUEST_CALL(TimesFactor(cpu, 0xec71, SIN_AZIMUTH));
    StaDp(cpu, 0xec8c, TERM_A);
    LdaDp(cpu, 0xec8e, B_NORMAL_NEW);
    GUEST_CALL(TimesFactor(cpu, 0xec90, COS_COS));
    StaDp(cpu, 0xecab, TERM_B);
    LdaDp(cpu, 0xecad, B_ALONG);
    GUEST_CALL(TimesFactor(cpu, 0xecaf, COS_SIN));
    NegateA(cpu, 0xecca);
    Sec(cpu, 0xecce);
    SbcDp(cpu, 0xeccf, TERM_A);
    Clc(cpu, 0xecd1);
    AdcDp(cpu, 0xecd2, TERM_B);
    StaDp(cpu, 0xecd4, OBJ_OUT_Z);
    return Rtl(cpu, 0xecd6);
}

/* $82:ECD7. Put the ball back where the step started. */
static RecompReturn PositionRestore(CpuState *cpu) {
    LdaAbs(cpu, 0xecd7, OLD_X_CELL);
    StaAbs(cpu, 0xecda, X_CELL);
    LdaAbs(cpu, 0xecdd, OLD_X_FRACTION);
    StaAbs(cpu, 0xece0, X_FRACTION);
    LdaAbs(cpu, 0xece3, OLD_Y_CELL);
    StaAbs(cpu, 0xece6, Y_CELL);
    LdaAbs(cpu, 0xece9, OLD_Y_FRACTION);
    StaAbs(cpu, 0xecec, Y_FRACTION);
    LdaAbs(cpu, 0xecef, OLD_Z_FRACTION);
    StaAbs(cpu, 0xecf2, Z_FRACTION);
    LdaAbs(cpu, 0xecf5, OLD_Z_LEVEL);
    StaAbs(cpu, 0xecf8, Z_LEVEL);
    return Rtl(cpu, 0xecfb);
}

/* $82:ECFC. Turn the velocity to face side A, by rotating it from the current heading and
 * clearing the axis across. */
static RecompReturn ArrowTurn(CpuState *cpu) {
    enum { TURN_BY_SIDE = 0xed06 };
    CmpImm(cpu, 0xecfc, 4);
    if (Bcs(cpu, 0xecff)) return GuestResumeOriginal(cpu, 0xecff);  /* hangs */
    AslA(cpu, 0xed01);
    Tax(cpu, 0xed02);
    switch (JmpTableX(cpu, 0xed03, TURN_BY_SIDE)) {
    case 0xed0e: return ArrowTurnMinusY(cpu);
    case 0xed23: return ArrowTurnPlusX(cpu);
    case 0xed13: return ArrowTurnPlusY(cpu);
    default: return ArrowTurnMinusX(cpu);
    }
}

/* $82:ED0E */
static RecompReturn ArrowTurnMinusY(CpuState *cpu) {
    LdaImm(cpu, 0xed0e, 0x010e);
    Bra(cpu, 0xed11);
    return ArrowTurnY(cpu);
}

/* $82:ED13 */
static RecompReturn ArrowTurnPlusY(CpuState *cpu) {
    LdaImm(cpu, 0xed13, 0x005a);
    return ArrowTurnY(cpu);
}

/* $82:ED16 */
static RecompReturn ArrowTurnY(CpuState *cpu) {
    Sec(cpu, 0xed16);
    SbcAbs(cpu, 0xed17, HEADING);
    GUEST_CALL(JslBody(cpu, 0xed1a, VelocityRotate));
    StzAbs(cpu, 0xed1e, VELOCITY_X);
    Bra(cpu, 0xed21);
    GUEST_CALL(JslGuest(cpu, 0xed36, AT(KdcHleBallHeadingUpdate)));
    return Rtl(cpu, 0xed3a);
}

/* $82:ED23 */
static RecompReturn ArrowTurnPlusX(CpuState *cpu) {
    LdaImm(cpu, 0xed23, 0);
    Bra(cpu, 0xed26);
    return ArrowTurnX(cpu);
}

/* $82:ED28 */
static RecompReturn ArrowTurnMinusX(CpuState *cpu) {
    LdaImm(cpu, 0xed28, 0x00b4);
    return ArrowTurnX(cpu);
}

/* $82:ED2B */
static RecompReturn ArrowTurnX(CpuState *cpu) {
    Sec(cpu, 0xed2b);
    SbcAbs(cpu, 0xed2c, HEADING);
    GUEST_CALL(JslBody(cpu, 0xed2f, VelocityRotate));
    StzAbs(cpu, 0xed33, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0xed36, AT(KdcHleBallHeadingUpdate)));
    return Rtl(cpu, 0xed3a);
}

/* $82:ED3B */
static RecompReturn VelocityRotate(CpuState *cpu) {
    LdxAbs(cpu, 0xed3b, VELOCITY_X);
    LdyAbs(cpu, 0xed3e, VELOCITY_Y);
    GUEST_CALL(JslBody(cpu, 0xed41, VectorRotate));
    StxAbs(cpu, 0xed45, VELOCITY_X);
    StyAbs(cpu, 0xed48, VELOCITY_Y);
    return Rtl(cpu, 0xed4b);
}

/* $82:ED4C. (X, Y) turned by A degrees, which may be negative. */
static RecompReturn VectorRotate(CpuState *cpu) {
    enum {
        ANGLE = 0x40, X_COS = 0x42, Y_SIN = 0x44, X_SIN = 0x46, Y_COS = 0x48,
        VECTOR_X = 0x4a, VECTOR_Y = 0x4c,
    };
    StxDp(cpu, 0xed4c, VECTOR_X);
    StyDp(cpu, 0xed4e, VECTOR_Y);
    Tax(cpu, 0xed50);
    Php(cpu, 0xed51);
    NegateIfMinus(cpu, 0xed52);
    StaDp(cpu, 0xed58, ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xed5a, AT(KdcHleCosine)));
    LdxDp(cpu, 0xed5e, VECTOR_X);
    GUEST_CALL(JslGuest(cpu, 0xed60, AT(KdcHleBallFixedMultiply)));
    StaDp(cpu, 0xed64, X_COS);
    LdaDp(cpu, 0xed66, ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xed68, AT(KdcHleSine)));
    LdxDp(cpu, 0xed6c, VECTOR_Y);
    GUEST_CALL(JslGuest(cpu, 0xed6e, AT(KdcHleBallFixedMultiply)));
    StaDp(cpu, 0xed72, Y_SIN);
    LdaDp(cpu, 0xed74, ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xed76, AT(KdcHleSine)));
    LdxDp(cpu, 0xed7a, VECTOR_X);
    GUEST_CALL(JslGuest(cpu, 0xed7c, AT(KdcHleBallFixedMultiply)));
    StaDp(cpu, 0xed80, X_SIN);
    LdaDp(cpu, 0xed82, ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xed84, AT(KdcHleCosine)));
    LdxDp(cpu, 0xed88, VECTOR_Y);
    GUEST_CALL(JslGuest(cpu, 0xed8a, AT(KdcHleBallFixedMultiply)));
    StaDp(cpu, 0xed8e, Y_COS);
    Plp(cpu, 0xed90);
    if (!Bmi(cpu, 0xed91)) {
        LdaDp(cpu, 0xed93, Y_SIN);
        NegateA(cpu, 0xed95);
        Clc(cpu, 0xed99);
        AdcDp(cpu, 0xed9a, X_COS);
        Tax(cpu, 0xed9c);
        LdaDp(cpu, 0xed9d, X_SIN);
        Clc(cpu, 0xed9f);
        AdcDp(cpu, 0xeda0, Y_COS);
        Tay(cpu, 0xeda2);
        return Rtl(cpu, 0xeda3);
    }
    LdaDp(cpu, 0xeda4, X_COS);
    Clc(cpu, 0xeda6);
    AdcDp(cpu, 0xeda7, Y_SIN);
    Tax(cpu, 0xeda9);
    LdaDp(cpu, 0xedaa, X_SIN);
    NegateA(cpu, 0xedac);
    Clc(cpu, 0xedb0);
    AdcDp(cpu, 0xedb1, Y_COS);
    Tay(cpu, 0xedb3);
    return Rtl(cpu, 0xedb4);
}

/* $82:EDD8. Carry set if the fractions A and X both lie in the middle half of the cell. */
static RecompReturn QuarterBoxTest(CpuState *cpu) {
    Sec(cpu, 0xedd8);
    SbcImm(cpu, 0xedd9, 0x4000);
    if (!Bmi(cpu, 0xeddc)) {
        Txa(cpu, 0xedde);
        Sec(cpu, 0xeddf);
        SbcImm(cpu, 0xede0, 0x4000);
        if (!Bmi(cpu, 0xede3)) {
            Sec(cpu, 0xede5);
            return Rtl(cpu, 0xede6);
        }
    }
    Clc(cpu, 0xede7);
    return Rtl(cpu, 0xede8);
}

/* $82:EDE9. (X, Y) mirrored in a line at angle A: turned by -A, one component negated,
 * turned back. */
static RecompReturn MirrorInLine(CpuState *cpu) {
    enum {
        ANGLE = 0x40, BACK_ANGLE = 0x42, VECTOR_X = 0x44, VECTOR_Y = 0x46,
        X_COS = 0x48, X_SIN = 0x4a, Y_COS = 0x4c, Y_SIN = 0x4e,  /* first of VECTOR, then TURNED */
        COSINE = 0x50, SINE = 0x52, TURNED_X = 0x54, TURNED_Y = 0x56,
    };
    StaDp(cpu, 0xede9, ANGLE);
    StxDp(cpu, 0xedeb, VECTOR_X);
    StyDp(cpu, 0xeded, VECTOR_Y);
    LdaImm(cpu, 0xedef, 0x0168);
    Sec(cpu, 0xedf2);
    SbcDp(cpu, 0xedf3, ANGLE);
    StaDp(cpu, 0xedf5, BACK_ANGLE);
    LdaDp(cpu, 0xedf7, BACK_ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xedf9, AT(KdcHleCosine)));
    StaDp(cpu, 0xedfd, COSINE);
    LdxDp(cpu, 0xedff, VECTOR_X);
    GUEST_CALL(JslGuest(cpu, 0xee01, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xee05, PRODUCT_HIGH);
    AslA(cpu, 0xee08);
    StaDp(cpu, 0xee09, X_COS);
    LdaDp(cpu, 0xee0b, BACK_ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xee0d, AT(KdcHleSine)));
    StaDp(cpu, 0xee11, SINE);
    LdxDp(cpu, 0xee13, VECTOR_X);
    GUEST_CALL(JslGuest(cpu, 0xee15, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xee19, PRODUCT_HIGH);
    AslA(cpu, 0xee1c);
    StaDp(cpu, 0xee1d, X_SIN);
    LdaDp(cpu, 0xee1f, SINE);
    LdxDp(cpu, 0xee21, VECTOR_Y);
    GUEST_CALL(JslGuest(cpu, 0xee23, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xee27, PRODUCT_HIGH);
    AslA(cpu, 0xee2a);
    StaDp(cpu, 0xee2b, Y_SIN);
    LdaDp(cpu, 0xee2d, COSINE);
    LdxDp(cpu, 0xee2f, VECTOR_Y);
    GUEST_CALL(JslGuest(cpu, 0xee31, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xee35, PRODUCT_HIGH);
    AslA(cpu, 0xee38);
    StaDp(cpu, 0xee39, Y_COS);
    LdaDp(cpu, 0xee3b, X_COS);
    Sec(cpu, 0xee3d);
    SbcDp(cpu, 0xee3e, Y_SIN);
    StaDp(cpu, 0xee40, TURNED_X);
    LdaDp(cpu, 0xee42, X_SIN);
    Clc(cpu, 0xee44);
    AdcDp(cpu, 0xee45, Y_COS);
    StaDp(cpu, 0xee47, TURNED_Y);
    LdaDp(cpu, 0xee49, ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xee4b, AT(KdcHleCosine)));
    StaDp(cpu, 0xee4f, COSINE);
    LdxDp(cpu, 0xee51, TURNED_X);
    GUEST_CALL(JslGuest(cpu, 0xee53, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xee57, PRODUCT_HIGH);
    AslA(cpu, 0xee5a);
    StaDp(cpu, 0xee5b, X_COS);
    LdaDp(cpu, 0xee5d, ANGLE);
    GUEST_CALL(JslGuest(cpu, 0xee5f, AT(KdcHleSine)));
    StaDp(cpu, 0xee63, SINE);
    LdxDp(cpu, 0xee65, TURNED_X);
    GUEST_CALL(JslGuest(cpu, 0xee67, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xee6b, PRODUCT_HIGH);
    AslA(cpu, 0xee6e);
    StaDp(cpu, 0xee6f, X_SIN);
    LdaDp(cpu, 0xee71, SINE);
    LdxDp(cpu, 0xee73, TURNED_Y);
    GUEST_CALL(JslGuest(cpu, 0xee75, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xee79, PRODUCT_HIGH);
    AslA(cpu, 0xee7c);
    StaDp(cpu, 0xee7d, Y_SIN);
    LdaDp(cpu, 0xee7f, COSINE);
    LdxDp(cpu, 0xee81, TURNED_Y);
    GUEST_CALL(JslGuest(cpu, 0xee83, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xee87, PRODUCT_HIGH);
    AslA(cpu, 0xee8a);
    StaDp(cpu, 0xee8b, Y_COS);
    LdaDp(cpu, 0xee8d, X_COS);
    Clc(cpu, 0xee8f);
    AdcDp(cpu, 0xee90, Y_SIN);
    Tax(cpu, 0xee92);
    LdaDp(cpu, 0xee93, X_SIN);
    Sec(cpu, 0xee95);
    SbcDp(cpu, 0xee96, Y_COS);
    Tay(cpu, 0xee98);
    return Rtl(cpu, 0xee99);
}

/* $82:EE9A. With Spark, remove the object from the cell. Carry set, its task in Y. */
static RecompReturn SparkDestroyObject(CpuState *cpu) {
    LdaAbs(cpu, 0xee9a, ACTIVE_EFFECT);
    CmpImm(cpu, 0xee9d, SPARK);
    if (!Bne(cpu, 0xeea0)) {
        LoadCellObject(cpu, 0xeea2);
        LdaAbsX(cpu, 0xeeac, OBJECT_TASK);
        Pha(cpu, 0xeeaf);
        LdaImm(cpu, 0xeeb0, 0xffff);
        StaAbsX(cpu, 0xeeb3, OBJECT_TASK);
        LdaAbsX(cpu, 0xeeb6, OBJECT_Y);
        Xba(cpu, 0xeeb9);
        OraAbs(cpu, 0xeeba, COURSE_WIDTH);
        StaLong(cpu, 0xeebd, WRMPYA);
        LdaAbsX(cpu, 0xeec1, OBJECT_X);
        Clc(cpu, 0xeec4);
        AdcLong(cpu, 0xeec5, RDMPYL);
        Tax(cpu, 0xeec9);
        Sep(cpu, 0xeeca, 0x20);
        LdaImm(cpu, 0xeecc, 0);
        StaAbsX(cpu, 0xeece, CELL_FLOOR_KINDS);
        Rep(cpu, 0xeed1, 0x20);
        Ply(cpu, 0xeed3);
        Sec(cpu, 0xeed4);
        return Rtl(cpu, 0xeed5);
    }
    Clc(cpu, 0xeed6);
    return Rtl(cpu, 0xeed7);
}

/* $82:EED8 */
static RecompReturn ImpactEffect(CpuState *cpu) {
    enum { TASK_WALL_HIT_STAR = 0x2f, IMPACT_HEADING = TASK_WORD_B };
    LdaImm(cpu, 0xeed8, TASK_WALL_HIT_STAR);
    GUEST_CALL(JslGuest(cpu, 0xeedb, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0xeedf, LIVE_PLAYER);
    StaAbsY(cpu, 0xeee2, TASK_PLAYER);
    LdaAbs(cpu, 0xeee5, HEADING_HALF_STEP);
    LsrA(cpu, 0xeee8);
    StaAbsY(cpu, 0xeee9, IMPACT_HEADING);
    return Rtl(cpu, 0xeeec);
}

/* $82:EF23. Scale (X, Y) up until |X| + |Y| reaches A; at rest, take the last heading. */
static RecompReturn MinimumSpeed(CpuState *cpu) {
    enum {
        VECTOR_X = 0xb2, VECTOR_Y = 0xb4, SIZE_X = 0xb6, SIZE_Y = 0xb8, SUM_X = 0xba,
        SUM_Y = 0xbc, LEAST_SUM = 0xbe,
    };
    StxDp(cpu, 0xef23, VECTOR_X);
    StyDp(cpu, 0xef25, VECTOR_Y);
    StaDp(cpu, 0xef27, LEAST_SUM);
    LdaDp(cpu, 0xef29, VECTOR_X);
    NegateIfMinus(cpu, 0xef2b);
    StaDp(cpu, 0xef31, SIZE_X);
    LdaDp(cpu, 0xef33, VECTOR_Y);
    NegateIfMinus(cpu, 0xef35);
    StaDp(cpu, 0xef3b, SIZE_Y);
    Clc(cpu, 0xef3d);
    AdcDp(cpu, 0xef3e, SIZE_X);
    CmpDp(cpu, 0xef40, LEAST_SUM);
    if (!Bcs(cpu, 0xef42)) {
        CmpImm(cpu, 0xef44, 0);
        if (!Bne(cpu, 0xef47)) {
            LdaAbs(cpu, 0xef49, LAST_HEADING);
            GUEST_CALL(JslGuest(cpu, 0xef4c, AT(KdcHleCosine)));
            LdxDp(cpu, 0xef50, LEAST_SUM);
            GUEST_CALL(JslGuest(cpu, 0xef52, AT(KdcHleMultiplySigned)));
            LdxAbs(cpu, 0xef56, PRODUCT_HIGH);
            Phx(cpu, 0xef59);
            LdaAbs(cpu, 0xef5a, LAST_HEADING);
            GUEST_CALL(JslGuest(cpu, 0xef5d, AT(KdcHleSine)));
            LdxDp(cpu, 0xef61, LEAST_SUM);
            GUEST_CALL(JslGuest(cpu, 0xef63, AT(KdcHleMultiplySigned)));
            LdyAbs(cpu, 0xef67, PRODUCT_HIGH);
            Plx(cpu, 0xef6a);
            Bra(cpu, 0xef6b);
        } else {
            StzDp(cpu, 0xef6d, SUM_X);
            StzDp(cpu, 0xef6f, SUM_Y);
            Clc(cpu, 0xef71);
            do {
                LdaDp(cpu, 0xef72, SUM_X);
                AdcDp(cpu, 0xef74, SIZE_X);
                StaDp(cpu, 0xef76, SUM_X);
                LdaDp(cpu, 0xef78, SUM_Y);
                AdcDp(cpu, 0xef7a, SIZE_Y);
                StaDp(cpu, 0xef7c, SUM_Y);
                AdcDp(cpu, 0xef7e, SUM_X);
                CmpDp(cpu, 0xef80, LEAST_SUM);
            } while (Bcc(cpu, 0xef82));
            LdaDp(cpu, 0xef84, SUM_X);
            LdxDp(cpu, 0xef86, VECTOR_X);
            NegateIfMinus(cpu, 0xef88);
            Tax(cpu, 0xef8e);
            LdaDp(cpu, 0xef8f, SUM_Y);
            LdyDp(cpu, 0xef91, VECTOR_Y);
            NegateIfMinus(cpu, 0xef93);
            Tay(cpu, 0xef99);
        }
    }
    return Rtl(cpu, 0xef9a);
}

/* $82:EF9B. X at least as large as |A|, by adding A to itself. */
static RecompReturn PairMinimum(CpuState *cpu) {
    enum { STEP = 0xb0, SIZE = 0xb6, LEAST_SIZE = 0xb8 };
    Pha(cpu, 0xef9b);
    StaDp(cpu, 0xef9c, SIZE);
    Txa(cpu, 0xef9e);
    NegateIfMinus(cpu, 0xef9f);
    StaDp(cpu, 0xefa5, LEAST_SIZE);
    LdaDp(cpu, 0xefa7, SIZE);
    NegateIfMinus(cpu, 0xefa9);
    StaDp(cpu, 0xefaf, SIZE);
    CmpDp(cpu, 0xefb1, LEAST_SIZE);
    if (!Bcs(cpu, 0xefb3)) {
        CmpImm(cpu, 0xefb5, 0);
        if (!Bne(cpu, 0xefb8)) {
            Pla(cpu, 0xefba);
            StxDp(cpu, 0xefbb, SIZE);
            Bra(cpu, 0xefbd);
            return Rtl(cpu, 0xefce);
        }
        StaDp(cpu, 0xefbf, STEP);
        Clc(cpu, 0xefc1);
        do {
            AdcDp(cpu, 0xefc2, STEP);
            CmpDp(cpu, 0xefc4, LEAST_SIZE);
        } while (Bcc(cpu, 0xefc6));
    }
    Plx(cpu, 0xefc8);
    if (!Bpl(cpu, 0xefc9)) {
        EorImm(cpu, 0xefcb, 0xffff);
    }
    return Rtl(cpu, 0xefce);
}

/* ---- Entries ------------------------------------------------------------------ */

RecompReturn KdcHleObstacleReflectFromCellCenter(CpuState *cpu) {
    return GuestEnter(cpu, 0xe6b4, 3, GuestNative16(cpu), ReflectFromCellCenter);
}
RecompReturn KdcHleObstacleReflectFromPoint(CpuState *cpu) {
    return GuestEnter(cpu, 0xe6c1, 3, GuestNative16(cpu), ReflectFromPoint);
}
RecompReturn KdcHleObstacleSphereTest(CpuState *cpu) {
    return GuestEnter(cpu, 0xe701, 3, GuestNative16(cpu), SphereTest);
}
RecompReturn KdcHleObstacleSphereCollision(CpuState *cpu) {
    return GuestEnter(cpu, 0xe7b0, 3, GuestNative16(cpu), SphereCollision);
}
RecompReturn KdcHleObstaclePositionRestore(CpuState *cpu) {
    return GuestEnter(cpu, 0xecd7, 3, GuestNative16(cpu), PositionRestore);
}
RecompReturn KdcHleObstacleArrowTurn(CpuState *cpu) {
    return GuestEnter(cpu, 0xecfc, 3, GuestNative16(cpu), ArrowTurn);
}
RecompReturn KdcHleObstacleVelocityRotate(CpuState *cpu) {
    return GuestEnter(cpu, 0xed3b, 3, GuestNative16(cpu), VelocityRotate);
}
RecompReturn KdcHleObstacleVectorRotate(CpuState *cpu) {
    return GuestEnter(cpu, 0xed4c, 3, GuestNative16(cpu), VectorRotate);
}
RecompReturn KdcHleObstacleQuarterBoxTest(CpuState *cpu) {
    return GuestEnter(cpu, 0xedd8, 3, GuestNative16(cpu), QuarterBoxTest);
}
RecompReturn KdcHleObstacleMirrorInLine(CpuState *cpu) {
    return GuestEnter(cpu, 0xede9, 3, GuestNative16(cpu), MirrorInLine);
}
RecompReturn KdcHleObstacleSparkDestroyObject(CpuState *cpu) {
    return GuestEnter(cpu, 0xee9a, 3, GuestNative16(cpu), SparkDestroyObject);
}
RecompReturn KdcHleObstacleImpactEffect(CpuState *cpu) {
    return GuestEnter(cpu, 0xeed8, 3, GuestNative16(cpu), ImpactEffect);
}
RecompReturn KdcHleObstacleMinimumSpeed(CpuState *cpu) {
    return GuestEnter(cpu, 0xef23, 3, GuestNative16(cpu), MinimumSpeed);
}
RecompReturn KdcHleObstaclePairMinimum(CpuState *cpu) {
    return GuestEnter(cpu, 0xef9b, 3, GuestNative16(cpu), PairMinimum);
}
