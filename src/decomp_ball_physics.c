/* Ball physics, $81:801C-$81:9C23: one step of one ball.
 *
 * The marshalled player's state is copied into the live record at $D9EC by
 * decomp_player_state.c; a step works on that record only. Positions are 16.16
 * fixed point, one unit per course cell or height level. Velocities are 16-bit
 * fractions per step. Side numbers are 0 +Y, 1 -X, 2 -Y and 3 +X.
 *
 * A step integrates the velocity, reads the new cell, and then answers with one
 * of three things: a wall bounce, an edge bounce, or the handler of the floor
 * kind underneath. The special floors are bank $82 routines that end in RTL or
 * jump back to the default landing and rolling code here. */
#include "decomp_ball_physics.h"

#include "decomp_65816.h"

enum {
    /* The ball's record. A step first copies $D9EC-$DA0B to $DA0C-$DA2B. */
    LOFT = 0xd9b6, ACTIVE_EFFECT = 0xd9c8,
    SPIN_X = 0xd9cc, SPIN_Y = 0xd9ce, SPINNING = 0xd9d0, FELL_OUT = 0xd9d2,
    VELOCITY_X = 0xd9d4, VELOCITY_Y = 0xd9d6, VELOCITY_Z = 0xd9d8,
    HEADING = 0xd9da, HEADING_HALF_STEP = 0xd9de, HEADING_STEP = 0xd9e0,
    LAST_HEADING = 0xd9e2,
    WALL_SIDE = 0xd9e4, EDGE_SIDE = 0xd9e6,      /* negative: none */
    FENCE_RESPONSE = 0xd9e8,
    AIRBORNE = 0xd9ec, OBJECT_CONTACT = 0xd9ee,
    X_FRACTION = 0xd9f0, X_CELL = 0xd9f2, Y_FRACTION = 0xd9f4, Y_CELL = 0xd9f6,
    Z_FRACTION = 0xd9f8, Z_LEVEL = 0xd9fa,
    CELL = 0xd9fc, SHAPE = 0xd9fe, ELEVATION = 0xda00, ORIENTATION = 0xda02,
    SURFACE = 0xda04, FLOOR_FRACTION = 0xda06, FLOOR_LEVEL = 0xda08, FLOOR_KIND = 0xda0a,
    OLD_X_FRACTION = 0xda10, OLD_X_CELL = 0xda12,
    OLD_Y_FRACTION = 0xda14, OLD_Y_CELL = 0xda16,
    OLD_CELL = 0xda1c, OLD_SHAPE = 0xda1e, OLD_ELEVATION = 0xda20,
    OLD_ORIENTATION = 0xda22, OLD_SURFACE = 0xda24,
    OLD_FLOOR_FRACTION = 0xda26, OLD_FLOOR_LEVEL = 0xda28,
    DEFAULT_BOUNCE_SPEED = 0xda30, DEFAULT_BOUNCE_HEIGHT = 0xda32,
    GRAVITY = 0xda38, FRICTION = 0xda3a,
    BOUNCE_SPEED = 0xda3c, BOUNCE_HEIGHT = 0xda3e,
    WALL_RESTITUTION = 0xda40, WALL_RESTITUTION_Z = 0xda42,
    AIR_STEPS = 0xda48, HEIGHT_CHANGE = 0xda4c,
    LANDED = 0xda4e, HIT_WALL = 0xda50, HIT_EDGE = 0xda52, SPECIAL_FLOOR_EVENT = 0xda54,
    ROLL_MODE = 0xda76, ROLL_MODE_TIME = 0xda7a,
    EFFECT_5_REDUCED = 0xd762,

    CONTACT_SOUND = 0x6a6c,                      /* negative: none */
    LANDING_SOUND_OVERRIDE = 0x68f0,
    STOP_REASON = 0x6a6e, STOP_DISABLED = 0x6a70,
    STOP_HELD = 0x6a7c, STOP_PRESSED = 0x6a7e,
    FRICTION_RECORD = 0x6a72,
    CROSSING_ORDER = 0x6a74, MIDDLE_CELL = 0x6a76,
    CROSSING = 0x6a78,                           /* 0-7; negative: same cell */
    SEAM_STEPS = 0x6a7a,
    SPIN_MARKS = 0x6ac0,
    FLOOR_STATE = 0x69d8,                        /* of the special floors, as are */
    PLAYER_CONTACT_A = 0x6a68, PLAYER_CONTACT_B = 0x6a36, PLAYER_CONTACT_C = 0x6a42,

    PLAYER = 0x180b,                             /* word offset */
    PLAYER_POSE = 0xd7d4, PLAYER_SPIN_A = 0x6b54, PLAYER_SPIN_B = 0x6b58,
    PAD_HELD = 0x0067, PAD_PRESSED = 0x006b,
    TASK_PLAYER = 0x551c, TASK_WORD_A = 0x539c, TASK_WORD_B = 0x531c,
    COURSE_WIDTH = 0x8b92, COURSE_HEIGHT = 0x8b94,
    CELL_SHAPES = 0x6b90, CELL_ELEVATIONS = 0x7390, CELL_FENCES = 0x7b90,
    CELL_FLOOR_KINDS = 0x8390,
    PRODUCT = 0x389e, PRODUCT_MID = 0x389f, PRODUCT_HIGH = 0x38a0,
    WRMPYA = 0x4202, RDMPYL = 0x4216, M7A = 0x211b, M7B = 0x211c, MPYL = 0x2134, MPYM = 0x2135,
    HANDLER_ADDRESS = 0x1ebc,                    /* HANDLER, with D = $1E00 */

    FIRST_WALL_SURFACE = 9, WALL_SOUND = 4,
};
enum {                                           /* direct page */
    HANDLER = 0xbc, SHAPE_INDEX = 0xba, TEMP = 0xb0, FIXED = 0x90, FIXED_HIGH = 0x92,
    SURFACE_INDEX = 0x80, RISE_X = 0x82, RISE_Y = 0x84, RISE_SUM = 0x86,
    DRAG_X = 0x88, DRAG_Y = 0x8a,

    /* VelocityTransform */
    IN_X = 0x40, IN_Y = 0x42, IN_Z = 0x44, OUT_X = 0x46, OUT_Y = 0x48, OUT_Z = 0x4a,
    M00 = 0x4c, M01 = 0x4e, M02 = 0x50, M10 = 0x52, M11 = 0x54, M12 = 0x56,
    M20 = 0x58, M21 = 0x5a, M22 = 0x5c,

    /* CellCrossing */
    TO_SHAPE = 0x44, TO_ELEVATION = 0x46, TO_SIDE = 0x48,
    FROM_SHAPE = 0x4a, FROM_ELEVATION = 0x4c, FROM_SIDE = 0x4e,
    STEP_HEIGHT = 0x50, SECOND_SIDE = 0x52, MIDDLE = 0x54,
    START_X = 0x56, START_Y = 0x58, END_X = 0x5a, END_Y = 0x5c, PRODUCT_LOW = 0x5e,

    /* SeamWalk; a slot is the address of one of the three cells */
    SEAM_CURSOR = 0x00, SEAM_CELL_OLD = 0x02, SEAM_CELL_NEW = 0x04, SEAM_CELL_MIDDLE = 0x08,
    THIS_CORNER = 0x06, THIS_SHAPE = 0x0c, THIS_SLOT = 0x10, THIS_SURFACE = 0x14,
    NEXT_CORNER = 0x0a, NEXT_SHAPE = 0x0e, NEXT_SLOT = 0x12, NEXT_SURFACE = 0x16,
};
#define MULTIPLY_SIGNED 0x80a378u
#define MULTIPLY_UNSIGNED 0x80a3f5u
#define DIRECTION 0x80a4c1u
#define SOUND_EFFECT_PLAY 0x80b542u
#define TASK_CREATE_WORLD 0x80e4f2u
#define BALL_SNAPSHOT_TAKE 0x818751u
#define BALL_SNAPSHOT_RESTORE 0x8187b2u
#define OBJECT_CONTACT_TEST 0x82c85fu

#define SINE_TABLE 0x80a5a2u
#define COSINE_TABLE 0x80a656u
#define SLOPE_ACCELERATIONS 0x80db6du
#define FRICTIONS 0x80dc49u
#define MIN_AIR_STEPS 0x80dcfdu
#define AIRBORNE_HANDLERS 0x818136u
#define GROUND_HANDLERS 0x818451u
#define SURFACE_FRICTION_CLASS 0x818c12u
#define HEADING_STEPS 0x818e98u
#define FENCE_RESPONSES 0x8192d0u
#define SIDE_HEIGHTS 0x819310u
#define SHAPE_OFFSETS 0x819569u              /* by part, from shape 16 on */
#define SURFACE_AXES 0x8195e4u
#define SHAPE_BASES 0x819629u
#define SEAM_PATHS 0x819a0du
#define SHAPE_IS_RIDGE 0x819b45u
#define BORDER_ROWS 0x819c23u
#define BORDER_CORNERS 0x819c35u
#define BORDER_IS_RIDGE 0x819c3du
#define CORNER_SURFACES 0x819d81u
#define SURFACE_RISE_X 0x819e61u
#define SURFACE_RISE_Y 0x819e73u
#define SLOPE_PULL_X 0x819e85u
#define SLOPE_PULL_Y 0x819e97u
#define FENCE_MASKS 0x808815u
#define ELEVATION_FRACTIONS 0x888000u
#define ELEVATION_LEVELS 0x8880c8u
#define SLOPE_HEIGHTS 0x888190u
#define WALL_FACES_X 0x819ea9u
#define WALL_FACES_Y 0x819eb1u
#define MATRIX_OFFSETS 0x819eb9u
#define REFLECTION_MATRICES 0x819ed9u

/* ---- Arithmetic --------------------------------------------------------------- */

/* $81:97A9. A = A * X * 2 >> 16, signed: X is a 1.15 factor. The same method as
 * $80:A378, with the product in the direct page. */
static RecompReturn FixedMultiply(CpuState *cpu) {
    Tay(cpu, 0x97a9);
    Sep(cpu, 0x97aa, 0x20);
    StaLong(cpu, 0x97ac, M7A);
    Xba(cpu, 0x97b0);
    StaLong(cpu, 0x97b1, M7A);
    Txa(cpu, 0x97b5);
    StaLong(cpu, 0x97b6, M7B);
    Rep(cpu, 0x97ba, 0x20);
    LdaLong(cpu, 0x97bc, MPYL);
    StaDp(cpu, 0x97c0, FIXED);
    LdaLong(cpu, 0x97c2, MPYM);
    AndImm(cpu, 0x97c6, 0xff00);
    if (!Bpl(cpu, 0x97c9)) {
        OraImm(cpu, 0x97cb, 0x00ff);
    }
    Xba(cpu, 0x97ce);
    StaDp(cpu, 0x97cf, FIXED_HIGH);
    Txa(cpu, 0x97d1);
    Xba(cpu, 0x97d2);
    Sep(cpu, 0x97d3, 0x20);
    StaLong(cpu, 0x97d5, M7B);
    Rep(cpu, 0x97d9, 0x20);
    LdaLong(cpu, 0x97db, MPYL);
    AndImm(cpu, 0x97df, 0x00ff);
    Xba(cpu, 0x97e2);
    Clc(cpu, 0x97e3);
    AdcDp(cpu, 0x97e4, FIXED);
    StaDp(cpu, 0x97e6, FIXED);
    LdaLong(cpu, 0x97e8, MPYM);
    AdcDp(cpu, 0x97ec, FIXED_HIGH);
    StaDp(cpu, 0x97ee, FIXED_HIGH);
    Txa(cpu, 0x97f0);
    AndImm(cpu, 0x97f1, 0x0080);
    if (!Beq(cpu, 0x97f4)) {
        Tya(cpu, 0x97f6);
        Clc(cpu, 0x97f7);
        AdcDp(cpu, 0x97f8, FIXED + 1);
        StaDp(cpu, 0x97fa, FIXED + 1);
        if (!Bcc(cpu, 0x97fc)) {
            IncDp(cpu, 0x97fe, FIXED_HIGH + 1);
        }
        Tya(cpu, 0x9800);
        if (!Bpl(cpu, 0x9801)) {
            DecDp(cpu, 0x9803, FIXED_HIGH + 1);
        }
    }
    AslDp(cpu, 0x9805, FIXED);
    LdaDp(cpu, 0x9807, FIXED_HIGH);
    RolA(cpu, 0x9809);
    return Rtl(cpu, 0x980a);
}

/* $81:9793. The same, rounding towards zero for a negative A. */
static RecompReturn FixedMultiplyRounded(CpuState *cpu) {
    CmpImm(cpu, 0x9793, 0);
    if (Bpl(cpu, 0x9796)) {
        JmpLong(cpu, 0x97a5, 0x81);
        return FixedMultiply(cpu);
    }
    EorImm(cpu, 0x9798, 0xffff);
    IncA(cpu, 0x979b);
    GUEST_CALL(JslBody(cpu, 0x979c, 0x81, FixedMultiply));
    EorImm(cpu, 0x97a0, 0xffff);
    IncA(cpu, 0x97a3);
    return Rtl(cpu, 0x97a4);
}

/* $81:8E60. The heading of the horizontal velocity, or the last one when the ball
 * does not move sideways, in degrees and in the two coarser animation steps. */
static RecompReturn HeadingUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0x8e60, VELOCITY_X);
    OraAbs(cpu, 0x8e63, VELOCITY_Y);
    if (!Bne(cpu, 0x8e66)) {
        LdaAbs(cpu, 0x8e68, LAST_HEADING);
        Bra(cpu, 0x8e6b);
    } else {
        LdxAbs(cpu, 0x8e6d, VELOCITY_Y);
        LdaAbs(cpu, 0x8e70, VELOCITY_X);
        GUEST_CALL(JslGuest(cpu, 0x8e73, DIRECTION));
    }
    StaAbs(cpu, 0x8e77, HEADING);
    Tax(cpu, 0x8e7a);
    LdaLongX(cpu, 0x8e7b, HEADING_STEPS);
    AndImm(cpu, 0x8e7f, 0x00ff);
    StaAbs(cpu, 0x8e82, HEADING_STEP);
    LsrA(cpu, 0x8e85);
    StaAbs(cpu, 0x8e86, HEADING_HALF_STEP);
    LdaAbs(cpu, 0x8e89, VELOCITY_X);
    OraAbs(cpu, 0x8e8c, VELOCITY_Y);
    if (!Beq(cpu, 0x8e8f)) {
        LdaAbs(cpu, 0x8e91, HEADING);
        StaAbs(cpu, 0x8e94, LAST_HEADING);
    }
    return Rtl(cpu, 0x8e97);
}

/* One term of the matrix product: OUT = [OUT +] element * IN. Zero elements are
 * skipped. For a column's first element IN is still in A. */
static RecompReturn AddTerm(CpuState *cpu, uint16_t pc, uint8_t element, uint8_t in,
                            uint8_t out, bool loaded, bool first) {
    LdxDp(cpu, pc, element);
    if (Beq(cpu, (uint16_t)(pc + 2))) return RECOMP_RETURN_NORMAL;
    pc += 4;
    if (!loaded) { LdaDp(cpu, pc, in); pc += 2; }
    GUEST_CALL(JslBody(cpu, pc, 0x81, FixedMultiply));
    pc += 4;
    if (!first) { Clc(cpu, pc); AdcDp(cpu, (uint16_t)(pc + 1), out); pc += 3; }
    StaDp(cpu, pc, out);
    return RECOMP_RETURN_NORMAL;
}

/* $81:8DAF. Multiply the velocity by the matrix M00-M22, whose elements are 1.15
 * factors. On the ground the vertical velocity does not take part. */
static RecompReturn VelocityTransform(CpuState *cpu) {
    StzDp(cpu, 0x8daf, OUT_X);
    StzDp(cpu, 0x8db1, OUT_Y);
    StzDp(cpu, 0x8db3, OUT_Z);
    LdaAbs(cpu, 0x8db5, VELOCITY_Y);
    StaDp(cpu, 0x8db8, IN_Y);
    LdaAbs(cpu, 0x8dba, VELOCITY_Z);
    StaDp(cpu, 0x8dbd, IN_Z);
    LdaAbs(cpu, 0x8dbf, VELOCITY_X);
    StaDp(cpu, 0x8dc2, IN_X);
    if (!Beq(cpu, 0x8dc4)) {
        GUEST_STEP(AddTerm(cpu, 0x8dc6, M00, IN_X, OUT_X, true, true));
        GUEST_STEP(AddTerm(cpu, 0x8dd0, M10, IN_X, OUT_Y, false, true));
        GUEST_STEP(AddTerm(cpu, 0x8ddc, M20, IN_X, OUT_Z, false, true));
    }
    LdaDp(cpu, 0x8de8, IN_Y);
    if (!Beq(cpu, 0x8dea)) {
        GUEST_STEP(AddTerm(cpu, 0x8dec, M01, IN_Y, OUT_X, true, false));
        GUEST_STEP(AddTerm(cpu, 0x8df9, M11, IN_Y, OUT_Y, false, false));
        GUEST_STEP(AddTerm(cpu, 0x8e08, M21, IN_Y, OUT_Z, false, false));
    }
    LdaAbs(cpu, 0x8e17, AIRBORNE);
    if (!Beq(cpu, 0x8e1a)) {
        LdaDp(cpu, 0x8e1c, IN_Z);
        if (!Beq(cpu, 0x8e1e)) {
            GUEST_STEP(AddTerm(cpu, 0x8e20, M02, IN_Z, OUT_X, true, false));
            GUEST_STEP(AddTerm(cpu, 0x8e2d, M12, IN_Z, OUT_Y, false, false));
            GUEST_STEP(AddTerm(cpu, 0x8e3c, M22, IN_Z, OUT_Z, false, false));
        }
    }
    LdaDp(cpu, 0x8e4b, OUT_X);
    StaAbs(cpu, 0x8e4d, VELOCITY_X);
    LdaDp(cpu, 0x8e50, OUT_Y);
    StaAbs(cpu, 0x8e52, VELOCITY_Y);
    LdaDp(cpu, 0x8e55, OUT_Z);
    StaAbs(cpu, 0x8e57, VELOCITY_Z);
    return Rts(cpu, 0x8e5a);
}

/* $81:9444. Reflect the velocity off surface A. Surfaces 0-8 are floors, 9-12
 * the four walls. The matrices are symmetric, so six words describe one. */
static RecompReturn SurfaceReflect(CpuState *cpu) {
    AslA(cpu, 0x9444);
    Tax(cpu, 0x9445);
    LdaLongX(cpu, 0x9446, MATRIX_OFFSETS);
    Tax(cpu, 0x944a);
    LdaLongX(cpu, 0x944b, REFLECTION_MATRICES);
    StaDp(cpu, 0x944f, M00);
    LdaLongX(cpu, 0x9451, REFLECTION_MATRICES + 8);
    StaDp(cpu, 0x9455, M11);
    LdaLongX(cpu, 0x9457, REFLECTION_MATRICES + 16);
    StaDp(cpu, 0x945b, M22);
    LdaLongX(cpu, 0x945d, REFLECTION_MATRICES + 2);
    StaDp(cpu, 0x9461, M01);
    StaDp(cpu, 0x9463, M10);
    LdaLongX(cpu, 0x9465, REFLECTION_MATRICES + 4);
    StaDp(cpu, 0x9469, M02);
    StaDp(cpu, 0x946b, M20);
    LdaLongX(cpu, 0x946d, REFLECTION_MATRICES + 10);
    StaDp(cpu, 0x9471, M12);
    StaDp(cpu, 0x9473, M21);
    GUEST_CALL(JsrBody(cpu, 0x9475, VelocityTransform));
    return Rtl(cpu, 0x9478);
}

/* ---- The cell under the ball ------------------------------------------------------ */

/* $955F: the floor of elevation Y / 2, plus A. */
static RecompReturn StoreFloor(CpuState *cpu) {
    Tyx(cpu, 0x955f);
    Clc(cpu, 0x9560);
    AdcLongX(cpu, 0x9561, ELEVATION_FRACTIONS);
    StaAbs(cpu, 0x9565, FLOOR_FRACTION);
    LdaImm(cpu, 0x9568, 0);
    AdcLongX(cpu, 0x956b, ELEVATION_LEVELS);
    StaAbs(cpu, 0x956f, FLOOR_LEVEL);
    return Rtl(cpu, 0x9572);
}

/* Shapes with bit 4 have corners cut diagonally. Each of their four parts is either
 * flat, with an offset from a table, or descends along a diagonal. */
static RecompReturn DiagonalFloor(CpuState *cpu) {
    LdaLongX(cpu, 0x9573, SHAPE_OFFSETS);
    if (!Bmi(cpu, 0x9577)) {
        Bra(cpu, 0x9579);
        return StoreFloor(cpu);
    }
    LdaAbs(cpu, 0x957b, SURFACE);
    AslA(cpu, 0x957e);
    Tax(cpu, 0x957f);
    const uint16_t target = JmpTableX(cpu, 0x9580, 0x9583);
    switch (target) {
    case 0x9597:                                 /* flat; no part gets here */
        LdaImm(cpu, 0x9597, 0);
        /* fallthrough */
    case 0x959a:                                 /* X + Y */
        LdaAbs(cpu, 0x959a, X_FRACTION);
        Clc(cpu, 0x959d);
        AdcAbs(cpu, 0x959e, Y_FRACTION);
        Bra(cpu, 0x95a1);
        break;
    case 0x95a3:                                 /* Y - X */
        LdaAbs(cpu, 0x95a3, X_FRACTION);
        EorImm(cpu, 0x95a6, 0xffff);
        Clc(cpu, 0x95a9);
        AdcAbs(cpu, 0x95aa, Y_FRACTION);
        Bra(cpu, 0x95ad);
        break;
    case 0x95af:                                 /* X - Y */
        LdaAbs(cpu, 0x95af, Y_FRACTION);
        EorImm(cpu, 0x95b2, 0xffff);
        Clc(cpu, 0x95b5);
        AdcAbs(cpu, 0x95b6, X_FRACTION);
        Bra(cpu, 0x95b9);
        break;
    case 0x95bb:                                 /* -X - Y */
        LdaAbs(cpu, 0x95bb, X_FRACTION);
        EorImm(cpu, 0x95be, 0xffff);
        StaDp(cpu, 0x95c1, TEMP);
        LdaAbs(cpu, 0x95c3, Y_FRACTION);
        EorImm(cpu, 0x95c6, 0xffff);
        Clc(cpu, 0x95c9);
        AdcDp(cpu, 0x95ca, TEMP);
        break;
    default:                                     /* hangs */
        return GuestResumeOriginal(cpu, target);
    }
    RorA(cpu, 0x95cc);
    LsrA(cpu, 0x95cd);
    LsrA(cpu, 0x95ce);
    LsrA(cpu, 0x95cf);
    LsrA(cpu, 0x95d0);
    LsrA(cpu, 0x95d1);
    AndImm(cpu, 0x95d2, 0x07fe);
    Tax(cpu, 0x95d5);
    LdaLongX(cpu, 0x95d6, SLOPE_HEIGHTS);
    LdxDp(cpu, 0x95da, SHAPE_INDEX);
    Sec(cpu, 0x95dc);
    SbcLongX(cpu, 0x95dd, SHAPE_BASES);
    JmpAbs(cpu, 0x95e1);
    return StoreFloor(cpu);
}

/* The others are flat or one slope along X or Y. */
static RecompReturn StraightFloor(CpuState *cpu) {
    LdxAbs(cpu, 0x951b, SURFACE);
    LdaLongX(cpu, 0x951e, SURFACE_AXES);
    AndImm(cpu, 0x9522, 0x00ff);
    AslA(cpu, 0x9525);
    Tax(cpu, 0x9526);
    const uint16_t target = JmpTableX(cpu, 0x9527, 0x952a);
    switch (target) {
    case 0x9534:
        LdaImm(cpu, 0x9534, 0x5a82);
        Bra(cpu, 0x9537);
        return StoreFloor(cpu);
    case 0x9539: case 0x953e:
        LdaAbs(cpu, target, target == 0x9539 ? X_FRACTION : Y_FRACTION);
        Bra(cpu, (uint16_t)(target + 3));
        break;
    case 0x9543:
        LdaAbs(cpu, 0x9543, X_FRACTION);
        EorImm(cpu, 0x9546, 0xffff);
        Bra(cpu, 0x9549);
        break;
    case 0x954b:
        LdaAbs(cpu, 0x954b, Y_FRACTION);
        EorImm(cpu, 0x954e, 0xffff);
        break;
    default:
        return GuestResumeOriginal(cpu, target);
    }
    AndImm(cpu, 0x9551, 0xff80);
    Xba(cpu, 0x9554);
    AslA(cpu, 0x9555);
    AdcImm(cpu, 0x9556, 0);
    AslA(cpu, 0x9559);
    Tax(cpu, 0x955a);
    LdaLongX(cpu, 0x955b, SLOPE_HEIGHTS);
    return StoreFloor(cpu);
}

/* $81:9479. Read the course cell at the ball's position: its index, shape,
 * elevation and floor kind, the triangular part (ORIENTATION) and so the surface
 * under the ball, and the floor's height there. All zero outside the course. */
static RecompReturn CellUpdate(CpuState *cpu) {
    LdxAbs(cpu, 0x9479, X_FRACTION);
    LdaAbs(cpu, 0x947c, Y_FRACTION);
    LdyImm(cpu, 0x947f, 0);
    Clc(cpu, 0x9482);
    AdcAbs(cpu, 0x9483, X_FRACTION);
    if (!Bcc(cpu, 0x9486)) {
        Iny(cpu, 0x9488);
        CpxAbs(cpu, 0x9489, Y_FRACTION);
        if (!Bcs(cpu, 0x948c)) {
            Iny(cpu, 0x948e);
            Bra(cpu, 0x948f);
        }
    } else {
        CpxAbs(cpu, 0x9491, Y_FRACTION);
        if (!Bcs(cpu, 0x9494)) LdyImm(cpu, 0x9496, 3);
    }
    StyAbs(cpu, 0x9499, ORIENTATION);
    LdaAbs(cpu, 0x949c, COURSE_WIDTH);
    Xba(cpu, 0x949f);
    OraAbs(cpu, 0x94a0, Y_CELL);
    StaLong(cpu, 0x94a3, WRMPYA);
    LdaAbs(cpu, 0x94a7, X_CELL);
    Clc(cpu, 0x94aa);
    AdcLong(cpu, 0x94ab, RDMPYL);
    StaAbs(cpu, 0x94af, CELL);
    Tax(cpu, 0x94b2);
    bool inside = false;
    LdaAbs(cpu, 0x94b3, X_CELL);
    if (!Bmi(cpu, 0x94b6)) {
        CmpAbs(cpu, 0x94b8, COURSE_WIDTH);
        if (!Bcs(cpu, 0x94bb)) {
            LdaAbs(cpu, 0x94bd, Y_CELL);
            if (!Bmi(cpu, 0x94c0)) {
                CmpAbs(cpu, 0x94c2, COURSE_HEIGHT);
                if (!Bcs(cpu, 0x94c5)) {
                    LdaLongX(cpu, 0x94c7, 0x7e0000u | CELL_ELEVATIONS);
                    AndImm(cpu, 0x94cb, 0x00ff);
                    StaAbs(cpu, 0x94ce, ELEVATION);
                    LdaLongX(cpu, 0x94d1, 0x7e0000u | CELL_SHAPES);
                    AndImm(cpu, 0x94d5, 0x00ff);
                    inside = Bne(cpu, 0x94d8);
                }
            }
        }
    }
    if (!inside) {
        StzAbs(cpu, 0x94da, SHAPE);
        StzAbs(cpu, 0x94dd, ELEVATION);
        StzAbs(cpu, 0x94e0, FLOOR_KIND);
        StzAbs(cpu, 0x94e3, FLOOR_FRACTION);
        StzAbs(cpu, 0x94e6, FLOOR_LEVEL);
        StzAbs(cpu, 0x94e9, SURFACE);
        return Rtl(cpu, 0x94ec);
    }
    StaAbs(cpu, 0x94ed, SHAPE);
    LdaLongX(cpu, 0x94f0, 0x7e0000u | CELL_FLOOR_KINDS);
    AndImm(cpu, 0x94f4, 0x00ff);
    StaAbs(cpu, 0x94f7, FLOOR_KIND);
    LdaAbs(cpu, 0x94fa, SHAPE);
    AslA(cpu, 0x94fd);
    StaDp(cpu, 0x94fe, SHAPE_INDEX);
    AslA(cpu, 0x9500);
    Clc(cpu, 0x9501);
    AdcAbs(cpu, 0x9502, ORIENTATION);
    AslA(cpu, 0x9505);
    Tax(cpu, 0x9506);
    LdaLongX(cpu, 0x9507, CORNER_SURFACES);
    StaAbs(cpu, 0x950b, SURFACE);
    LdaAbs(cpu, 0x950e, ELEVATION);
    AslA(cpu, 0x9511);
    Tay(cpu, 0x9512);
    LdaAbs(cpu, 0x9513, SHAPE);
    AndImm(cpu, 0x9516, 0x0010);
    return Bne(cpu, 0x9519) ? DiagonalFloor(cpu) : StraightFloor(cpu);
}

/* $81:92AC. Is there a fence on side X of cell Y? */
static RecompReturn FenceTest(CpuState *cpu) {
    LdaLongX(cpu, 0x92ac, FENCE_MASKS);
    AndAbsY(cpu, 0x92b0, CELL_FENCES);
    AndImm(cpu, 0x92b3, 0x000f);
    if (Beq(cpu, 0x92b6)) return Rts(cpu, 0x92cf);
    LdaDp(cpu, 0x92b8, TO_SIDE);
    StaAbs(cpu, 0x92ba, EDGE_SIDE);
    LdaAbs(cpu, 0x92bd, OLD_SHAPE);
    AslA(cpu, 0x92c0);
    AslA(cpu, 0x92c1);
    AdcDp(cpu, 0x92c2, TO_SIDE);
    Tax(cpu, 0x92c4);
    LdaLongX(cpu, 0x92c5, FENCE_RESPONSES);
    AndImm(cpu, 0x92c9, 0x00ff);
    StaAbs(cpu, 0x92cc, FENCE_RESPONSE);
    return Rts(cpu, 0x92cf);
}

/* ---- Movement ------------------------------------------------------------------- */

/* Position += velocity along one axis, sign-extended; 26 bytes. The cell word
 * follows the fraction. */
static void MoveAxis(CpuState *cpu, uint16_t pc, uint16_t velocity, uint16_t fraction) {
    LdaAbs(cpu, pc, velocity);
    Pha(cpu, (uint16_t)(pc + 0x03));
    Clc(cpu, (uint16_t)(pc + 0x04));
    AdcAbs(cpu, (uint16_t)(pc + 0x05), fraction);
    StaAbs(cpu, (uint16_t)(pc + 0x08), fraction);
    LdaImm(cpu, (uint16_t)(pc + 0x0b), 0);
    AdcAbs(cpu, (uint16_t)(pc + 0x0e), (uint16_t)(fraction + 2));
    StaAbs(cpu, (uint16_t)(pc + 0x11), (uint16_t)(fraction + 2));
    Pla(cpu, (uint16_t)(pc + 0x14));
    if (!Bpl(cpu, (uint16_t)(pc + 0x15)))
        DecAbs(cpu, (uint16_t)(pc + 0x17), (uint16_t)(fraction + 2));
}

/* Take 1/256 off a velocity, rounded; 41 bytes. */
static void AirDrag(CpuState *cpu, uint16_t pc, uint16_t velocity) {
    LdaAbs(cpu, pc, velocity);
    Tay(cpu, (uint16_t)(pc + 0x03));
    if (!Bpl(cpu, (uint16_t)(pc + 0x04))) {
        EorImm(cpu, (uint16_t)(pc + 0x06), 0xffff);
        IncA(cpu, (uint16_t)(pc + 0x09));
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

/* $81:8805. Effect 10 flies without drag. */
static RecompReturn AirMove(CpuState *cpu) {
    MoveAxis(cpu, 0x8805, VELOCITY_X, X_FRACTION);
    MoveAxis(cpu, 0x881f, VELOCITY_Y, Y_FRACTION);
    MoveAxis(cpu, 0x8839, VELOCITY_Z, Z_FRACTION);
    LdaAbs(cpu, 0x8853, ACTIVE_EFFECT);
    CmpImm(cpu, 0x8856, 10);
    if (!Bne(cpu, 0x8859)) return Rtl(cpu, 0x885b);
    AirDrag(cpu, 0x885c, VELOCITY_X);
    AirDrag(cpu, 0x8885, VELOCITY_Y);
    return Rtl(cpu, 0x88ae);
}

/* $81:89C2. The height follows the floor under the ball. */
static RecompReturn GroundMove(CpuState *cpu) {
    MoveAxis(cpu, 0x89c2, VELOCITY_X, X_FRACTION);
    MoveAxis(cpu, 0x89dc, VELOCITY_Y, Y_FRACTION);
    LdaAbs(cpu, 0x89f6, FLOOR_FRACTION);
    StaAbs(cpu, 0x89f9, Z_FRACTION);
    LdaAbs(cpu, 0x89fc, FLOOR_LEVEL);
    StaAbs(cpu, 0x89ff, Z_LEVEL);
    return Rtl(cpu, 0x8a02);
}

/* $81:87FB. Contact with a flying object ends once $82:C85F finds none. */
static RecompReturn ObjectContactMaintain(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0x87fb, OBJECT_CONTACT_TEST));
    if (!Bcs(cpu, 0x87ff)) StzAbs(cpu, 0x8801, OBJECT_CONTACT);
    return Rtl(cpu, 0x8804);
}

/* $81:899F */
static RecompReturn Gravity(CpuState *cpu) {
    LdaAbs(cpu, 0x899f, GRAVITY);
    Clc(cpu, 0x89a2);
    AdcAbs(cpu, 0x89a3, VELOCITY_Z);
    StaAbs(cpu, 0x89a6, VELOCITY_Z);
    return Rtl(cpu, 0x89a9);
}

/* $81:89AA. A = the ball's height level, which is negative: below the course.
 * Beneath level -17 the ball is out; above that it keeps falling. */
static RecompReturn FallOut(CpuState *cpu) {
    CmpImm(cpu, 0x89aa, 0xffef);
    if (!Bcc(cpu, 0x89ad)) {
        JmpAbs(cpu, 0x89af);
        return Gravity(cpu);
    }
    LdaImm(cpu, 0x89b2, 1);
    StaAbs(cpu, 0x89b5, FELL_OUT);
    StzAbs(cpu, 0x89b8, VELOCITY_X);
    StzAbs(cpu, 0x89bb, VELOCITY_Y);
    StzAbs(cpu, 0x89be, VELOCITY_Z);
    return Rtl(cpu, 0x89c1);
}

/* ---- Spin -------------------------------------------------------------------------- */

/* $81:8D21. Curve the rolling ball: turn the horizontal velocity by the small
 * angle SPIN_X. The second product uses the X velocity already changed. */
static RecompReturn SpinCurveTurn(CpuState *cpu) {
    LdaAbs(cpu, 0x8d21, SPIN_X);
    if (!Beq(cpu, 0x8d24)) {
        LdaAbs(cpu, 0x8d26, SPIN_X);
        EorImm(cpu, 0x8d29, 0xffff);
        LdxAbs(cpu, 0x8d2c, VELOCITY_Y);
        GUEST_CALL(JslGuest(cpu, 0x8d2f, MULTIPLY_SIGNED));
        LdaAbs(cpu, 0x8d33, PRODUCT_HIGH);
        Clc(cpu, 0x8d36);
        AdcAbs(cpu, 0x8d37, VELOCITY_X);
        StaAbs(cpu, 0x8d3a, VELOCITY_X);
        LdaAbs(cpu, 0x8d3d, SPIN_X);
        LdxAbs(cpu, 0x8d40, VELOCITY_X);
        GUEST_CALL(JslGuest(cpu, 0x8d43, MULTIPLY_SIGNED));
        LdaAbs(cpu, 0x8d47, PRODUCT_HIGH);
        Clc(cpu, 0x8d4a);
        AdcAbs(cpu, 0x8d4b, VELOCITY_Y);
        StaAbs(cpu, 0x8d4e, VELOCITY_Y);
    }
    return Rtl(cpu, 0x8d51);
}

/* $81:8D17. Ground shots with spin curve while they roll. */
static RecompReturn SpinCurve(CpuState *cpu) {
    LdaAbs(cpu, 0x8d17, LOFT);
    if (Bne(cpu, 0x8d1a)) return Rtl(cpu, 0x8d51);
    LdaAbs(cpu, 0x8d1c, SPINNING);
    if (Beq(cpu, 0x8d1f)) return Rtl(cpu, 0x8d51);
    return SpinCurveTurn(cpu);
}

/* $81:8D52. Called after every ground step, but does nothing. The routine that
 * follows it, a decay of the spin, has no caller. */
static RecompReturn GroundStepEnd(CpuState *cpu) { return Rtl(cpu, 0x8d52); }

/* $81:9BD5. A = 0 if A is 4-8, else $FFFF. */
static RecompReturn SpinTrailKind(CpuState *cpu) {
    LdxImm(cpu, 0x9bd5, 0xffff);
    CmpImm(cpu, 0x9bd8, 4);
    if (!Bcc(cpu, 0x9bdb)) {
        CmpImm(cpu, 0x9bdd, 9);
        if (!Bcs(cpu, 0x9be0)) Inx(cpu, 0x9be2);
    }
    Txa(cpu, 0x9be3);
    return Rts(cpu, 0x9be4);
}

/* Create task type A for the player. */
static RecompReturn SpawnMark(CpuState *cpu, uint16_t pc, uint16_t type) {
    LdaImm(cpu, pc, type);
    GUEST_CALL(JslGuest(cpu, (uint16_t)(pc + 3), TASK_CREATE_WORLD));
    LdaAbs(cpu, (uint16_t)(pc + 7), PLAYER);
    StaAbsY(cpu, (uint16_t)(pc + 10), TASK_PLAYER);
    return RECOMP_RETURN_NORMAL;
}
static void SetMarkWords(CpuState *cpu, uint16_t pc, uint16_t b) {
    LdaImm(cpu, pc, 0xffc0);
    StaAbsY(cpu, (uint16_t)(pc + 3), TASK_WORD_A);
    LdaImm(cpu, (uint16_t)(pc + 6), b);
    StaAbsY(cpu, (uint16_t)(pc + 9), TASK_WORD_B);
}

/* $81:9B61. The marks a spinning ball leaves where it bites: one, or a pair on
 * floor kind 4. */
static RecompReturn SpinMarksSpawn(CpuState *cpu) {
    LdaAbs(cpu, 0x9b61, VELOCITY_Z);
    CmpImm(cpu, 0x9b64, 0x0080);
    if (Bcc(cpu, 0x9b67)) return Rts(cpu, 0x9bd4);
    LdyAbs(cpu, 0x9b69, PLAYER);
    LdaAbsY(cpu, 0x9b6c, PLAYER_SPIN_A);
    GUEST_CALL(JsrBody(cpu, 0x9b6f, SpinTrailKind));
    bool pair;
    bool plain = Bmi(cpu, 0x9b72);
    if (!plain) {
        LdaAbsY(cpu, 0x9b74, PLAYER_SPIN_B);
        GUEST_CALL(JsrBody(cpu, 0x9b77, SpinTrailKind));
        plain = Bmi(cpu, 0x9b7a);
    }
    if (plain) {
        LdaAbs(cpu, 0x9b86, SPINNING);
        if (Beq(cpu, 0x9b89)) return Rts(cpu, 0x9bd4);
        LdaAbs(cpu, 0x9b8b, FLOOR_KIND);
        CmpImm(cpu, 0x9b8e, 4);
        pair = Beq(cpu, 0x9b91);
    } else {
        LdaAbs(cpu, 0x9b7c, FLOOR_KIND);
        CmpImm(cpu, 0x9b7f, 4);
        if (!Beq(cpu, 0x9b82)) {
            Bra(cpu, 0x9b84);
            return Rts(cpu, 0x9bd4);
        }
        pair = false;
    }
    if (!pair) {
        GUEST_STEP(SpawnMark(cpu, 0x9b93, 0x0029));
        Bra(cpu, 0x9ba0);
    } else {
        GUEST_STEP(SpawnMark(cpu, 0x9ba2, 0x002b));
        SetMarkWords(cpu, 0x9baf, 0);
        GUEST_STEP(SpawnMark(cpu, 0x9bbb, 0x002b));
        SetMarkWords(cpu, 0x9bc8, 10);
    }
    return Rts(cpu, 0x9bd4);
}

/* $81:8CE2. A lofted shot's spin acts once, on landing. */
static RecompReturn SpinRelease(CpuState *cpu) {
    LdaAbs(cpu, 0x8ce2, LOFT);
    if (!Beq(cpu, 0x8ce5)) {
        LdaAbs(cpu, 0x8ce7, SPINNING);
        if (!Beq(cpu, 0x8cea)) {
            LdaAbs(cpu, 0x8cec, SPIN_MARKS);
            if (!Beq(cpu, 0x8cef)) {
                GUEST_CALL(JsrBody(cpu, 0x8cf1, SpinMarksSpawn));
            }
            LdaAbs(cpu, 0x8cf4, LOFT);
            if (!Beq(cpu, 0x8cf7)) {
                LdaAbs(cpu, 0x8cf9, SPIN_X);
                Clc(cpu, 0x8cfc);
                AdcAbs(cpu, 0x8cfd, VELOCITY_X);
                StaAbs(cpu, 0x8d00, VELOCITY_X);
                LdaAbs(cpu, 0x8d03, SPIN_Y);
                Clc(cpu, 0x8d06);
                AdcAbs(cpu, 0x8d07, VELOCITY_Y);
                StaAbs(cpu, 0x8d0a, VELOCITY_Y);
                StzAbs(cpu, 0x8d0d, SPINNING);
                StzAbs(cpu, 0x8d10, SPIN_X);
                StzAbs(cpu, 0x8d13, SPIN_Y);
            }
        }
    }
    return Rtl(cpu, 0x8d16);
}

/* ---- Hit stop and contact sound -------------------------------------------------------- */

/* $8C95. Freeze the game for Y frames with the player in pose 12. Buttons used
 * meanwhile are collected and handed to the step after it. $8CAC runs a whole
 * frame, so the interpreter makes that call; $8CB0 continues here. */
static RecompReturn HitStopFrame(CpuState *cpu) {
    Phy(cpu, 0x8cab);
    return GuestResumeOriginal(cpu, 0x8cac);
}
static RecompReturn HitStop(CpuState *cpu) {
    StaAbs(cpu, 0x8c95, STOP_REASON);
    LdxAbs(cpu, 0x8c98, PLAYER);
    LdaAbsX(cpu, 0x8c9b, PLAYER_POSE);
    Pha(cpu, 0x8c9e);
    LdaImm(cpu, 0x8c9f, 12);
    StaAbsX(cpu, 0x8ca2, PLAYER_POSE);
    StzAbs(cpu, 0x8ca5, STOP_HELD);
    StzAbs(cpu, 0x8ca8, STOP_PRESSED);
    return HitStopFrame(cpu);
}
static RecompReturn HitStopFrameDone(CpuState *cpu) {
    LdaAbs(cpu, 0x8cb0, PAD_HELD);
    OraAbs(cpu, 0x8cb3, STOP_HELD);
    StaAbs(cpu, 0x8cb6, STOP_HELD);
    LdaAbs(cpu, 0x8cb9, PAD_PRESSED);
    OraAbs(cpu, 0x8cbc, STOP_PRESSED);
    StaAbs(cpu, 0x8cbf, STOP_PRESSED);
    Ply(cpu, 0x8cc2);
    Dey(cpu, 0x8cc3);
    if (Bne(cpu, 0x8cc4)) return HitStopFrame(cpu);
    Pla(cpu, 0x8cc6);
    CmpImm(cpu, 0x8cc7, 13);
    if (!Beq(cpu, 0x8cca)) LdaImm(cpu, 0x8ccc, 14);
    LdxAbs(cpu, 0x8ccf, PLAYER);
    StaAbsX(cpu, 0x8cd2, PLAYER_POSE);
    LdaAbs(cpu, 0x8cd5, STOP_HELD);
    StaAbs(cpu, 0x8cd8, PAD_HELD);
    LdaAbs(cpu, 0x8cdb, STOP_PRESSED);
    StaAbs(cpu, 0x8cde, PAD_PRESSED);
    return Rts(cpu, 0x8ce1);
}

/* $81:8C48. Two frames against wall 0 or 1, the ones facing the camera, at a
 * speed |VX| + |VY| of $300 or more. */
static RecompReturn WallHitStop(CpuState *cpu) {
    LdaAbs(cpu, 0x8c48, WALL_SIDE);
    CmpImm(cpu, 0x8c4b, 2);
    if (Bcs(cpu, 0x8c4e)) return Rts(cpu, 0x8c78);
    LdaAbs(cpu, 0x8c50, VELOCITY_X);
    if (!Bpl(cpu, 0x8c53)) {
        EorImm(cpu, 0x8c55, 0xffff);
        IncA(cpu, 0x8c58);
    }
    StaDp(cpu, 0x8c59, TEMP);
    LdaAbs(cpu, 0x8c5b, VELOCITY_Y);
    if (!Bpl(cpu, 0x8c5e)) {
        EorImm(cpu, 0x8c60, 0xffff);
        IncA(cpu, 0x8c63);
    }
    Clc(cpu, 0x8c64);
    AdcDp(cpu, 0x8c65, TEMP);
    CmpImm(cpu, 0x8c67, 0x0300);
    if (Bcc(cpu, 0x8c6a)) return Rts(cpu, 0x8c78);
    LdaAbs(cpu, 0x8c6c, WALL_SIDE);
    Clc(cpu, 0x8c6f);
    AdcImm(cpu, 0x8c70, FIRST_WALL_SURFACE);
    LdyImm(cpu, 0x8c73, 2);
    Bra(cpu, 0x8c76);
    return HitStop(cpu);
}

/* $81:8C79. Four frames on a landing at $900 or faster. */
static RecompReturn LandingHitStop(CpuState *cpu) {
    LdaAbs(cpu, 0x8c79, STOP_DISABLED);
    if (Bne(cpu, 0x8c7c)) return Rts(cpu, 0x8c94);
    LdaAbs(cpu, 0x8c7e, VELOCITY_Z);
    if (!Bpl(cpu, 0x8c81)) {
        EorImm(cpu, 0x8c83, 0xffff);
        IncA(cpu, 0x8c86);
    }
    CmpImm(cpu, 0x8c87, 0x0900);
    if (Bcc(cpu, 0x8c8a)) return Rts(cpu, 0x8c94);
    LdaAbs(cpu, 0x8c8c, SURFACE);
    LdyImm(cpu, 0x8c8f, 4);
    Bra(cpu, 0x8c92);
    return HitStop(cpu);
}

/* $81:9BE5. Play the effect a collision asked for in CONTACT_SOUND, or on a
 * landing one of three by the remaining vertical speed. */
static RecompReturn ContactSound(CpuState *cpu) {
    LdaAbs(cpu, 0x9be5, CONTACT_SOUND);
    if (!Bpl(cpu, 0x9be8)) {
        LdaAbs(cpu, 0x9bea, AIRBORNE);
        if (Beq(cpu, 0x9bed)) return Rts(cpu, 0x9c22);
        LdaAbs(cpu, 0x9bef, LANDED);
        if (Beq(cpu, 0x9bf2)) return Rts(cpu, 0x9c22);
        LdaAbs(cpu, 0x9bf4, LANDING_SOUND_OVERRIDE);
        if (!Beq(cpu, 0x9bf7)) {
            DecA(cpu, 0x9bf9);
            Clc(cpu, 0x9bfa);
            AdcImm(cpu, 0x9bfb, 5);
            Bra(cpu, 0x9bfe);
        } else {
            LdxAbs(cpu, 0x9c00, VELOCITY_Z);
            if (Bmi(cpu, 0x9c03)) return Rts(cpu, 0x9c22);
            LdaImm(cpu, 0x9c05, 1);
            CpxImm(cpu, 0x9c08, 0x0500);
            if (!Bcs(cpu, 0x9c0b)) {
                LdaImm(cpu, 0x9c0d, 2);
                CpxImm(cpu, 0x9c10, 0x0200);
                if (!Bcs(cpu, 0x9c13)) LdaImm(cpu, 0x9c15, 3);
            }
        }
    }
    GUEST_CALL(JslGuest(cpu, 0x9c18, SOUND_EFFECT_PLAY));
    LdaImm(cpu, 0x9c1c, 0xffff);
    StaAbs(cpu, 0x9c1f, CONTACT_SOUND);
    return Rts(cpu, 0x9c22);
}

/* ---- Crossing between cells ---------------------------------------------------------------- */

/* $81:925E. A = the height, in levels, of the new cell's side TO_SIDE above the
 * old cell's side FROM_SIDE. Elevations count two levels each. */
static RecompReturn EdgeHeightDifference(CpuState *cpu) {
    LdaDp(cpu, 0x925e, FROM_SHAPE);
    AslA(cpu, 0x9260);
    AslA(cpu, 0x9261);
    AdcDp(cpu, 0x9262, FROM_SIDE);
    Tax(cpu, 0x9264);
    LdaDp(cpu, 0x9265, FROM_ELEVATION);
    AslA(cpu, 0x9267);
    AdcLongX(cpu, 0x9268, SIDE_HEIGHTS);
    AndImm(cpu, 0x926c, 0x00ff);
    StaDp(cpu, 0x926f, PRODUCT_LOW);
    LdaDp(cpu, 0x9271, TO_SHAPE);
    AslA(cpu, 0x9273);
    AslA(cpu, 0x9274);
    AdcDp(cpu, 0x9275, TO_SIDE);
    Tax(cpu, 0x9277);
    LdaDp(cpu, 0x9278, TO_ELEVATION);
    AslA(cpu, 0x927a);
    AdcLongX(cpu, 0x927b, SIDE_HEIGHTS);
    AndImm(cpu, 0x927f, 0x00ff);
    Sec(cpu, 0x9282);
    SbcDp(cpu, 0x9283, PRODUCT_LOW);
    return Rts(cpu, 0x9285);
}

/* $81:9286. Which side a diagonal move leaves by first: C = END_X * START_Y >=
 * START_X * END_Y, with the distances to the corner that lies between. */
static RecompReturn CornerCompare(CpuState *cpu) {
    LdaDp(cpu, 0x9286, START_X);
    LdxDp(cpu, 0x9288, END_Y);
    GUEST_CALL(JslGuest(cpu, 0x928a, MULTIPLY_UNSIGNED));
    LdaAbs(cpu, 0x928e, PRODUCT);
    StaDp(cpu, 0x9291, PRODUCT_LOW);
    LdaAbs(cpu, 0x9293, PRODUCT_HIGH);
    StaDp(cpu, 0x9296, PRODUCT_LOW + 2);
    LdaDp(cpu, 0x9298, END_X);
    LdxDp(cpu, 0x929a, START_Y);
    GUEST_CALL(JslGuest(cpu, 0x929c, MULTIPLY_UNSIGNED));
    Sec(cpu, 0x92a0);
    LdaAbs(cpu, 0x92a1, PRODUCT);
    SbcDp(cpu, 0x92a4, PRODUCT_LOW);
    LdaAbs(cpu, 0x92a6, PRODUCT_HIGH);
    SbcDp(cpu, 0x92a9, PRODUCT_LOW + 2);
    return Rts(cpu, 0x92ab);
}

static uint16_t LoadDistance(CpuState *cpu, uint16_t pc, uint16_t from, uint8_t to,
                             bool negate) {
    LdaAbs(cpu, pc, from);
    pc += 3;
    if (negate) {
        EorImm(cpu, pc, 0xffff);
        IncA(cpu, (uint16_t)(pc + 3));
        pc += 4;
    }
    StaDp(cpu, pc, to);
    return (uint16_t)(pc + 2);
}

/* A diagonal move passes through a middle cell, a neighbor in X or in Y. */
typedef struct Diagonal {
    uint16_t pc;
    uint16_t crossing;
    bool from_x, from_y;             /* negate the old fraction; the new one is */
    struct {                         /*   negated on the other sign */
        uint16_t order, first, second;
        bool next;                   /* the middle cell comes after, not before */
        char jump;                   /* 'J' JMP, 'B' BRA, ' ' falls through */
    } by_y, by_x;                    /* leaving by the Y side, the X side first */
} Diagonal;
static const Diagonal kMinusXMinusY = {
    0x909e, 7, false, false, { 0, 2, 1, true, 'J' }, { 3, 1, 2, false, 'J' } };
static const Diagonal kMinusXPlusY = {
    0x90eb, 6, false, true, { 2, 0, 1, true, 'J' }, { 3, 1, 0, false, 'J' } };
static const Diagonal kPlusXMinusY = {
    0x913b, 4, true, false, { 0, 2, 3, false, 'B' }, { 1, 3, 2, true, 'B' } };
static const Diagonal kPlusXPlusY = {
    0x9186, 5, true, true, { 2, 0, 3, false, 'B' }, { 1, 3, 0, true, ' ' } };

/* A = first side, X = second side, Y = middle cell. */
static RecompReturn ChooseMiddleCell(CpuState *cpu, const Diagonal *d) {
    uint16_t pc = d->pc;
    LdaImm(cpu, pc, d->crossing);
    StaAbs(cpu, (uint16_t)(pc + 3), CROSSING);
    pc = LoadDistance(cpu, (uint16_t)(pc + 6), OLD_X_FRACTION, START_X, d->from_x);
    pc = LoadDistance(cpu, pc, OLD_Y_FRACTION, START_Y, d->from_y);
    pc = LoadDistance(cpu, pc, X_FRACTION, END_X, !d->from_x);
    pc = LoadDistance(cpu, pc, Y_FRACTION, END_Y, !d->from_y);
    GUEST_CALL(JsrBody(cpu, pc, CornerCompare));
    const bool x_first = Bcs(cpu, (uint16_t)(pc + 3));
    pc += 5;
    if (x_first) pc += d->by_y.jump == 'J' ? 19 : 18;
    const uint16_t order = x_first ? d->by_x.order : d->by_y.order;
    const uint16_t first = x_first ? d->by_x.first : d->by_y.first;
    const uint16_t second = x_first ? d->by_x.second : d->by_y.second;
    const bool next = x_first ? d->by_x.next : d->by_y.next;
    const char jump = x_first ? d->by_x.jump : d->by_y.jump;
    LdaImm(cpu, pc, order);
    StaAbs(cpu, (uint16_t)(pc + 3), CROSSING_ORDER);
    LdaImm(cpu, (uint16_t)(pc + 6), first);
    LdxImm(cpu, (uint16_t)(pc + 9), second);
    LdyAbs(cpu, (uint16_t)(pc + 12), x_first ? OLD_CELL : CELL);
    if (next) Iny(cpu, (uint16_t)(pc + 15)); else Dey(cpu, (uint16_t)(pc + 15));
    if (jump == 'J') JmpAbs(cpu, (uint16_t)(pc + 16));
    if (jump == 'B') Bra(cpu, (uint16_t)(pc + 16));
    return RECOMP_RETURN_NORMAL;
}

/* $91CF: test the two sides of a diagonal move in turn. A = the height change. */
static RecompReturn CrossDiagonally(CpuState *cpu) {
    StaDp(cpu, 0x91cf, TO_SIDE);
    EorImm(cpu, 0x91d1, 2);
    StaDp(cpu, 0x91d4, FROM_SIDE);
    StxDp(cpu, 0x91d6, SECOND_SIDE);
    StyDp(cpu, 0x91d8, MIDDLE);
    StyAbs(cpu, 0x91da, MIDDLE_CELL);
    LdaAbs(cpu, 0x91dd, OLD_SHAPE);
    StaDp(cpu, 0x91e0, FROM_SHAPE);
    LdaAbs(cpu, 0x91e2, OLD_ELEVATION);
    StaDp(cpu, 0x91e5, FROM_ELEVATION);
    LdaAbsY(cpu, 0x91e7, CELL_SHAPES);
    AndImm(cpu, 0x91ea, 0x00ff);
    if (!Beq(cpu, 0x91ed)) {
        StaDp(cpu, 0x91ef, TO_SHAPE);
        LdaAbsY(cpu, 0x91f1, CELL_ELEVATIONS);
        AndImm(cpu, 0x91f4, 0x00ff);
        StaDp(cpu, 0x91f7, TO_ELEVATION);
        Bra(cpu, 0x91f9);
    } else {
        StzDp(cpu, 0x91fb, TO_SHAPE);
        StzDp(cpu, 0x91fd, TO_ELEVATION);
    }
    GUEST_CALL(JsrBody(cpu, 0x91ff, EdgeHeightDifference));
    StaDp(cpu, 0x9202, STEP_HEIGHT);
    if (!Beq(cpu, 0x9204)) {
        if (!Bpl(cpu, 0x9206)) {
            LdxDp(cpu, 0x9208, FROM_SIDE);
            LdyAbs(cpu, 0x920a, OLD_CELL);
            GUEST_CALL(JsrBody(cpu, 0x920d, FenceTest));
            LdaDp(cpu, 0x9210, STEP_HEIGHT);
        }
        LdxDp(cpu, 0x9212, TO_SIDE);
        StxAbs(cpu, 0x9214, WALL_SIDE);
        Bra(cpu, 0x9217);
        return RECOMP_RETURN_NORMAL;
    }
    LdxDp(cpu, 0x9219, FROM_SIDE);
    LdyAbs(cpu, 0x921b, OLD_CELL);
    GUEST_CALL(JsrBody(cpu, 0x921e, FenceTest));
    LdaDp(cpu, 0x9221, TO_SHAPE);
    StaDp(cpu, 0x9223, FROM_SHAPE);
    LdaDp(cpu, 0x9225, TO_ELEVATION);
    StaDp(cpu, 0x9227, FROM_ELEVATION);
    LdaDp(cpu, 0x9229, SECOND_SIDE);
    StaDp(cpu, 0x922b, TO_SIDE);
    EorImm(cpu, 0x922d, 2);
    StaDp(cpu, 0x9230, FROM_SIDE);
    LdaAbs(cpu, 0x9232, SHAPE);
    StaDp(cpu, 0x9235, TO_SHAPE);
    LdaAbs(cpu, 0x9237, ELEVATION);
    StaDp(cpu, 0x923a, TO_ELEVATION);
    GUEST_CALL(JsrBody(cpu, 0x923c, EdgeHeightDifference));
    StaDp(cpu, 0x923f, STEP_HEIGHT);
    if (!Beq(cpu, 0x9241)) {
        LdxDp(cpu, 0x9243, TO_SIDE);
        StxAbs(cpu, 0x9245, WALL_SIDE);
    }
    LdxAbs(cpu, 0x9248, EDGE_SIDE);
    if (Bpl(cpu, 0x924b)) return RECOMP_RETURN_NORMAL;
    LdaDp(cpu, 0x924d, TO_SIDE);
    EorImm(cpu, 0x924f, 2);
    Tax(cpu, 0x9252);
    LdyDp(cpu, 0x9253, MIDDLE);
    GUEST_CALL(JsrBody(cpu, 0x9255, FenceTest));
    LdaDp(cpu, 0x9258, STEP_HEIGHT);
    return RECOMP_RETURN_NORMAL;
}

/* $9037: a move through one side, in X (A = old - new cell, not zero) or in Y
 * (Y = old - new cell). */
static RecompReturn CrossStraight(CpuState *cpu) {
    LdxImm(cpu, 0x9037, 2);
    StxAbs(cpu, 0x903a, CROSSING);
    LdxAbs(cpu, 0x903d, SHAPE);
    StxDp(cpu, 0x9040, TO_SHAPE);
    LdxAbs(cpu, 0x9042, ELEVATION);
    StxDp(cpu, 0x9045, TO_ELEVATION);
    LdxAbs(cpu, 0x9047, OLD_SHAPE);
    StxDp(cpu, 0x904a, FROM_SHAPE);
    LdxAbs(cpu, 0x904c, OLD_ELEVATION);
    StxDp(cpu, 0x904f, FROM_ELEVATION);
    Tax(cpu, 0x9051);
    if (Bmi(cpu, 0x9052)) {
        LdxImm(cpu, 0x9061, 1);
        StxAbs(cpu, 0x9064, CROSSING);
        LdxImm(cpu, 0x9067, 3);
        Bra(cpu, 0x906a);
    } else if (Beq(cpu, 0x9054)) {
        Tya(cpu, 0x906c);
        if (!Bmi(cpu, 0x906d)) {                 /* else X is 0 from TAX */
            StzAbs(cpu, 0x906f, CROSSING);
            LdxImm(cpu, 0x9072, 2);
        }
    } else {
        LdxImm(cpu, 0x9056, 3);
        StxAbs(cpu, 0x9059, CROSSING);
        LdxImm(cpu, 0x905c, 1);
        Bra(cpu, 0x905f);
    }
    Txa(cpu, 0x9075);
    StaDp(cpu, 0x9076, TO_SIDE);
    EorImm(cpu, 0x9078, 2);
    StaDp(cpu, 0x907b, FROM_SIDE);
    GUEST_CALL(JsrBody(cpu, 0x907d, EdgeHeightDifference));
    StaDp(cpu, 0x9080, STEP_HEIGHT);
    if (!Beq(cpu, 0x9082)) {
        LdaDp(cpu, 0x9084, TO_SIDE);
        StaAbs(cpu, 0x9086, WALL_SIDE);
    }
    LdxDp(cpu, 0x9089, FROM_SIDE);
    LdyAbs(cpu, 0x908b, OLD_CELL);
    GUEST_CALL(JsrBody(cpu, 0x908e, FenceTest));
    LdaDp(cpu, 0x9091, STEP_HEIGHT);
    JmpAbs(cpu, 0x9093);
    return RECOMP_RETURN_NORMAL;
}

/* $81:9001. Compare the ball's cell with the one it left. Sets HEIGHT_CHANGE to
 * the step between them, WALL_SIDE if there is one, EDGE_SIDE if a fence stands
 * on the border, and CROSSING to the direction of the move. */
static RecompReturn CellCrossing(CpuState *cpu) {
    LdaImm(cpu, 0x9001, 0xffff);
    StaAbs(cpu, 0x9004, WALL_SIDE);
    StaAbs(cpu, 0x9007, EDGE_SIDE);
    StaAbs(cpu, 0x900a, CROSSING);
    LdaAbs(cpu, 0x900d, SHAPE);
    OraAbs(cpu, 0x9010, OLD_SHAPE);
    if (!Bne(cpu, 0x9013)) {                     /* outside the course */
        LdaImm(cpu, 0x9015, 0);
        return Rtl(cpu, 0x9018);
    }
    LdaAbs(cpu, 0x9019, OLD_Y_CELL);
    Sec(cpu, 0x901c);
    SbcAbs(cpu, 0x901d, Y_CELL);
    Tay(cpu, 0x9020);
    LdaAbs(cpu, 0x9021, OLD_X_CELL);
    Sec(cpu, 0x9024);
    SbcAbs(cpu, 0x9025, X_CELL);
    bool moved = Bne(cpu, 0x9028);
    if (!moved) {
        Tyx(cpu, 0x902a);
        moved = Bne(cpu, 0x902b);
    }
    if (!moved) {
        Tya(cpu, 0x902d);
        JmpAbs(cpu, 0x902e);
    } else {
        Tyx(cpu, 0x9031);
        bool diagonal = !Beq(cpu, 0x9032);
        if (diagonal) {
            Tax(cpu, 0x9034);
            diagonal = Bne(cpu, 0x9035);
        }
        if (!diagonal) {
            GUEST_STEP(CrossStraight(cpu));
        } else {
            const Diagonal *d;
            if (Bpl(cpu, 0x9096)) {
                Tyx(cpu, 0x909b);
                d = Bmi(cpu, 0x909c) ? &kMinusXPlusY : &kMinusXMinusY;
            } else {
                JmpAbs(cpu, 0x9098);
                Tyx(cpu, 0x9138);
                d = Bmi(cpu, 0x9139) ? &kPlusXPlusY : &kPlusXMinusY;
            }
            GUEST_STEP(ChooseMiddleCell(cpu, d));
            GUEST_STEP(CrossDiagonally(cpu));
        }
    }
    StaAbs(cpu, 0x925a, HEIGHT_CHANGE);
    return Rtl(cpu, 0x925d);
}

/* ---- Collisions ------------------------------------------------------------------------------ */

/* $81:9390. Back to where the step began, reflected as by a wall on that side. */
static RecompReturn EdgeBounce(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0x9390, BALL_SNAPSHOT_RESTORE));
    LdaAbs(cpu, 0x9394, EDGE_SIDE);
    Clc(cpu, 0x9397);
    AdcImm(cpu, 0x9398, FIRST_WALL_SURFACE);
    GUEST_CALL(JslBody(cpu, 0x939b, 0x81, SurfaceReflect));
    return Rtl(cpu, 0x939f);
}

/* Scale one velocity component by the wall's restitution, 24 bytes, if the wall
 * faces along that axis. */
static RecompReturn RestituteAxis(CpuState *cpu, uint16_t pc, uint32_t walls,
                                  uint16_t velocity) {
    LdaAbs(cpu, pc, WALL_SIDE);
    AslA(cpu, (uint16_t)(pc + 3));
    Tax(cpu, (uint16_t)(pc + 4));
    LdaLongX(cpu, (uint16_t)(pc + 5), walls);
    if (Beq(cpu, (uint16_t)(pc + 9))) return RECOMP_RETURN_NORMAL;
    LdaAbs(cpu, (uint16_t)(pc + 11), WALL_RESTITUTION);
    LdxAbs(cpu, (uint16_t)(pc + 14), velocity);
    GUEST_CALL(JslBody(cpu, (uint16_t)(pc + 17), 0x81, FixedMultiply));
    StaAbs(cpu, (uint16_t)(pc + 21), velocity);
    return RECOMP_RETURN_NORMAL;
}
/* $9408 */
static RecompReturn WallReflect(CpuState *cpu) {
    LdaAbs(cpu, 0x9408, WALL_SIDE);
    Clc(cpu, 0x940b);
    AdcImm(cpu, 0x940c, FIRST_WALL_SURFACE);
    GUEST_CALL(JslBody(cpu, 0x940f, 0x81, SurfaceReflect));
    GUEST_STEP(RestituteAxis(cpu, 0x9413, WALL_FACES_X, VELOCITY_X));
    GUEST_STEP(RestituteAxis(cpu, 0x942b, WALL_FACES_Y, VELOCITY_Y));
    return Rtl(cpu, 0x9443);
}
/* $81:93D1. As EdgeBounce, but against the wall itself: the ball ends on the
 * border of the cell it could not leave. */
static RecompReturn WallBounce(CpuState *cpu) {
    static const struct { uint16_t pc, axis, border; } kSides[] = {
        { 0x93fa, Y_FRACTION, 0xffff }, { 0x9402, X_FRACTION, 0x0000 },
        { 0x93ea, Y_FRACTION, 0x0000 }, { 0x93f2, X_FRACTION, 0xffff },
    };
    GUEST_CALL(JslGuest(cpu, 0x93d1, BALL_SNAPSHOT_RESTORE));
    LdaAbs(cpu, 0x93d5, WALL_SIDE);
    CmpImm(cpu, 0x93d8, 4);
    if (Bcs(cpu, 0x93db)) return GuestResumeOriginal(cpu, 0x93db);      /* hangs */
    AslA(cpu, 0x93dd);
    Tax(cpu, 0x93de);
    const unsigned side = cpu->X >> 1;
    (void)JmpTableX(cpu, 0x93df, 0x93e2);
    LdaImm(cpu, kSides[side].pc, kSides[side].border);
    StaAbs(cpu, (uint16_t)(kSides[side].pc + 3), kSides[side].axis);
    if (side != 1) Bra(cpu, (uint16_t)(kSides[side].pc + 6));
    return WallReflect(cpu);
}

static void SpinCancel(CpuState *cpu, uint16_t pc) {
    StzAbs(cpu, pc, SPIN_X);
    StzAbs(cpu, (uint16_t)(pc + 3), SPIN_Y);
    StzAbs(cpu, (uint16_t)(pc + 6), SPINNING);
}
/* Only a ball without an ability, or with ability 7, gets a hit stop. 9 bytes. */
static bool TakesHitStop(CpuState *cpu, uint16_t pc) {
    LdaAbs(cpu, pc, ACTIVE_EFFECT);
    if (Beq(cpu, (uint16_t)(pc + 3))) return true;
    CmpImm(cpu, (uint16_t)(pc + 5), 7);
    if (Beq(cpu, (uint16_t)(pc + 8))) return true;
    Bra(cpu, (uint16_t)(pc + 10));
    return false;
}

/* $81:88AF. A ball in the air has met a fence or a wall. */
static RecompReturn AirCollide(CpuState *cpu) {
    LdxAbs(cpu, 0x88af, PLAYER);
    StzAbsX(cpu, 0x88b2, PLAYER_CONTACT_A);
    LdaAbs(cpu, 0x88b5, EDGE_SIDE);
    if (!Bmi(cpu, 0x88b8)) {
        GUEST_CALL(JslBody(cpu, 0x88ba, 0x81, EdgeBounce));
        IncAbs(cpu, 0x88be, HIT_EDGE);
        JmpAbs(cpu, 0x88c1);
        return Gravity(cpu);
    }
    GUEST_CALL(JslBody(cpu, 0x88c4, 0x81, WallBounce));
    IncAbs(cpu, 0x88c8, HIT_WALL);
    SpinCancel(cpu, 0x88cb);
    LdaImm(cpu, 0x88d4, WALL_SOUND);
    StaAbs(cpu, 0x88d7, CONTACT_SOUND);
    LdaAbs(cpu, 0x88da, VELOCITY_Z);
    LdxAbs(cpu, 0x88dd, WALL_RESTITUTION_Z);
    GUEST_CALL(JslBody(cpu, 0x88e0, 0x81, FixedMultiplyRounded));
    StaAbs(cpu, 0x88e4, VELOCITY_Z);
    if (TakesHitStop(cpu, 0x88e7)) GUEST_CALL(JsrBody(cpu, 0x88f3, WallHitStop));
    JmpAbs(cpu, 0x88f6);
    return Gravity(cpu);
}

/* ---- Default floor: landing ------------------------------------------------------------------- */

/* $81:8905. The handler of most floors for a ball in the air. Above the floor
 * the ball only falls. Below it, it is put on the floor and reflected; it either
 * bounces, or after a flight shorter than MIN_AIR_STEPS starts to roll. For two
 * steps after leaving the ground over a seam the floor is ignored. */
static RecompReturn Landing(CpuState *cpu) {
    LdaAbs(cpu, 0x8905, SEAM_STEPS);
    if (!Beq(cpu, 0x8908)) {
        IncAbs(cpu, 0x890a, SEAM_STEPS);
        LdaAbs(cpu, 0x890d, SEAM_STEPS);
        CmpImm(cpu, 0x8910, 3);
        if (!Bcc(cpu, 0x8913)) StzAbs(cpu, 0x8915, SEAM_STEPS);
        JmpAbs(cpu, 0x8918);
        return Gravity(cpu);
    }
    LdaAbs(cpu, 0x891b, Z_LEVEL);
    CmpAbs(cpu, 0x891e, FLOOR_LEVEL);
    if (!Bne(cpu, 0x8921)) {
        LdaAbs(cpu, 0x8923, Z_FRACTION);
        CmpAbs(cpu, 0x8926, FLOOR_FRACTION);
    }
    if (Bcs(cpu, 0x8929)) return Gravity(cpu);
    LdaAbs(cpu, 0x892b, FLOOR_LEVEL);
    StaAbs(cpu, 0x892e, Z_LEVEL);
    LdaAbs(cpu, 0x8931, FLOOR_FRACTION);
    StaAbs(cpu, 0x8934, Z_FRACTION);
    LdaAbs(cpu, 0x8937, ACTIVE_EFFECT);
    CmpImm(cpu, 0x893a, 10);
    if (!Beq(cpu, 0x893d)) {
        LdaAbs(cpu, 0x893f, SURFACE);
        GUEST_CALL(JslBody(cpu, 0x8942, 0x81, SurfaceReflect));
    }
    LdaImm(cpu, 0x8946, 1);
    StaAbs(cpu, 0x8949, LANDED);
    if (TakesHitStop(cpu, 0x894c)) {
        GUEST_CALL(JsrBody(cpu, 0x8958, LandingHitStop));
        GUEST_CALL(JslBody(cpu, 0x895b, 0x81, SpinRelease));
    }
    StzAbs(cpu, 0x895f, SPINNING);
    LdaAbs(cpu, 0x8962, AIR_STEPS);
    CmpLong(cpu, 0x8965, MIN_AIR_STEPS);
    if (!Bcs(cpu, 0x8969)) {
        StzAbs(cpu, 0x896b, AIRBORNE);
        StzAbs(cpu, 0x896e, VELOCITY_Z);
        StzAbs(cpu, 0x8971, AIR_STEPS);
        return Rtl(cpu, 0x8974);
    }
    LdaAbs(cpu, 0x8975, VELOCITY_X);
    LdxAbs(cpu, 0x8978, BOUNCE_SPEED);
    GUEST_CALL(JslBody(cpu, 0x897b, 0x81, FixedMultiplyRounded));
    StaAbs(cpu, 0x897f, VELOCITY_X);
    LdaAbs(cpu, 0x8982, VELOCITY_Y);
    LdxAbs(cpu, 0x8985, BOUNCE_SPEED);
    GUEST_CALL(JslBody(cpu, 0x8988, 0x81, FixedMultiplyRounded));
    StaAbs(cpu, 0x898c, VELOCITY_Y);
    LdaAbs(cpu, 0x898f, VELOCITY_Z);
    LdxAbs(cpu, 0x8992, BOUNCE_HEIGHT);
    GUEST_CALL(JslBody(cpu, 0x8995, 0x81, FixedMultiplyRounded));
    StaAbs(cpu, 0x8999, VELOCITY_Z);
    StzAbs(cpu, 0x899c, AIR_STEPS);
    return Gravity(cpu);
}
/* $81:88F9. Floor kind 0 also ends the special floors' per-player states. */
static RecompReturn LandingPlain(CpuState *cpu) {
    LdxAbs(cpu, 0x88f9, PLAYER);
    StzAbsX(cpu, 0x88fc, PLAYER_CONTACT_A);
    StzAbsX(cpu, 0x88ff, PLAYER_CONTACT_C);
    StzAbs(cpu, 0x8902, FLOOR_STATE);
    return Landing(cpu);
}

/* ---- Default floor: rolling --------------------------------------------------------------------- */

/* $81:8B7B. A = the surface left. The ball becomes airborne with the vertical
 * speed its horizontal velocity had along that surface. */
static RecompReturn LeaveSurface(CpuState *cpu) {
    AslA(cpu, 0x8b7b);
    Tax(cpu, 0x8b7c);
    LdaLongX(cpu, 0x8b7d, SURFACE_RISE_X);
    StaDp(cpu, 0x8b81, RISE_X);
    LdaLongX(cpu, 0x8b83, SURFACE_RISE_Y);
    StaDp(cpu, 0x8b87, RISE_Y);
    LdaAbs(cpu, 0x8b89, VELOCITY_X);
    LdxDp(cpu, 0x8b8c, RISE_X);
    GUEST_CALL(JslGuest(cpu, 0x8b8e, MULTIPLY_SIGNED));
    LdaAbs(cpu, 0x8b92, PRODUCT_HIGH);
    StaDp(cpu, 0x8b95, RISE_SUM);
    LdaAbs(cpu, 0x8b97, VELOCITY_Y);
    LdxDp(cpu, 0x8b9a, RISE_Y);
    GUEST_CALL(JslGuest(cpu, 0x8b9c, MULTIPLY_SIGNED));
    LdaAbs(cpu, 0x8ba0, PRODUCT_HIGH);
    Clc(cpu, 0x8ba3);
    AdcDp(cpu, 0x8ba4, RISE_SUM);
    StaAbs(cpu, 0x8ba6, VELOCITY_Z);
    LdxAbs(cpu, 0x8ba9, ACTIVE_EFFECT);
    CpxImm(cpu, 0x8bac, 5);
    if (!Bne(cpu, 0x8baf)) {
        LdxAbs(cpu, 0x8bb1, EFFECT_5_REDUCED);
        if (!Beq(cpu, 0x8bb4)) {
            LdxImm(cpu, 0x8bb6, 180);            /* times 180 / 256 */
            GUEST_CALL(JslGuest(cpu, 0x8bb9, MULTIPLY_SIGNED));
            LdaAbs(cpu, 0x8bbd, PRODUCT_MID);
            StaAbs(cpu, 0x8bc0, VELOCITY_Z);
        }
    }
    LdaAbs(cpu, 0x8bc3, SURFACE);
    if (!Beq(cpu, 0x8bc6)) {                     /* half, from slope to slope */
        LdaAbs(cpu, 0x8bc8, OLD_SHAPE);
        AndImm(cpu, 0x8bcb, 0x0010);
        if (!Bne(cpu, 0x8bce)) {
            LdaAbs(cpu, 0x8bd0, VELOCITY_Z);
            Pha(cpu, 0x8bd3);
            RolA(cpu, 0x8bd4);
            Pla(cpu, 0x8bd5);
            RorA(cpu, 0x8bd6);
            StaAbs(cpu, 0x8bd7, VELOCITY_Z);
        }
    }
    LdaImm(cpu, 0x8bda, 1);
    StaAbs(cpu, 0x8bdd, AIRBORNE);
    return Rtl(cpu, 0x8be0);
}
/* $81:8B78 */
static RecompReturn LeaveGround(CpuState *cpu) {
    LdaAbs(cpu, 0x8b78, OLD_SURFACE);
    return LeaveSurface(cpu);
}

/* FRICTION along one axis, by the heading's sine or cosine, taken off that
 * velocity without letting it change sign; 86 bytes. */
static RecompReturn RollDrag(CpuState *cpu, uint16_t pc, uint32_t table, uint8_t drag,
                             uint16_t velocity) {
    LdaAbs(cpu, pc, HEADING);
    AslA(cpu, (uint16_t)(pc + 0x03));
    Tax(cpu, (uint16_t)(pc + 0x04));
    LdaLongX(cpu, (uint16_t)(pc + 0x05), table);
    const bool positive = Bpl(cpu, (uint16_t)(pc + 0x09));
    const uint16_t at = (uint16_t)(pc + (positive ? 0x23 : 0x0b));
    LdxAbs(cpu, at, FRICTION);
    GUEST_CALL(JslGuest(cpu, (uint16_t)(at + 0x03), MULTIPLY_SIGNED));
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

/* The slope's pull along one axis; 26 bytes. X = surface * 2. */
static RecompReturn SlopePull(CpuState *cpu, uint16_t pc, uint32_t table,
                              uint16_t velocity) {
    LdaLongX(cpu, pc, table);
    if (Beq(cpu, (uint16_t)(pc + 0x04))) return RECOMP_RETURN_NORMAL;
    Tay(cpu, (uint16_t)(pc + 0x06));
    LdxAbs(cpu, (uint16_t)(pc + 0x07), FRICTION_RECORD);
    LdaLongX(cpu, (uint16_t)(pc + 0x0a), SLOPE_ACCELERATIONS);
    Tyx(cpu, (uint16_t)(pc + 0x0e));
    GUEST_CALL(JslBody(cpu, (uint16_t)(pc + 0x0f), 0x81, FixedMultiply));
    Clc(cpu, (uint16_t)(pc + 0x13));
    AdcAbs(cpu, (uint16_t)(pc + 0x14), velocity);
    StaAbs(cpu, (uint16_t)(pc + 0x17), velocity);
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn SeamTest(CpuState *cpu);

/* $81:8A56. The handler of most floors for a ball on the ground. Effect 10
 * ignores the floor. ROLL_MODE and ROLL_MODE_TIME come from bank $82: while the
 * mode is not negative the roll is free of friction and slopes, or, in its later
 * part, has far more friction. */
static RecompReturn Roll(CpuState *cpu) {
    LdaAbs(cpu, 0x8a56, ACTIVE_EFFECT);
    CmpImm(cpu, 0x8a59, 10);
    if (!Bne(cpu, 0x8a5c)) return Rtl(cpu, 0x8a5e);
    GUEST_CALL(JslBody(cpu, 0x8a5f, 0x81, SeamTest));
    if (!Bcc(cpu, 0x8a63)) {
        JmpAbs(cpu, 0x8a65);
        return LeaveSurface(cpu);
    }
    LdaAbs(cpu, 0x8a68, ROLL_MODE);
    if (!Bmi(cpu, 0x8a6b)) {
        if (!Bne(cpu, 0x8a6d)) {
            LdaAbs(cpu, 0x8a6f, ROLL_MODE_TIME);
            if (!Beq(cpu, 0x8a72)) {
                JmpLong(cpu, 0x8a74, 0x81);
                return SpinCurve(cpu);
            }
        } else {
            LdaAbs(cpu, 0x8a78, ROLL_MODE_TIME);
            if (!Bne(cpu, 0x8a7b)) {
                JmpLong(cpu, 0x8a7d, 0x81);
                return SpinCurve(cpu);
            }
            LdaAbs(cpu, 0x8a81, FRICTION);
            Clc(cpu, 0x8a84);
            AdcImm(cpu, 0x8a85, 0x1100);
            StaAbs(cpu, 0x8a88, FRICTION);
        }
    }
    GUEST_STEP(RollDrag(cpu, 0x8a8b, COSINE_TABLE, DRAG_X, VELOCITY_X));
    LdaAbs(cpu, 0x8ae1, SURFACE);
    AslA(cpu, 0x8ae4);
    Tax(cpu, 0x8ae5);
    StaDp(cpu, 0x8ae6, SURFACE_INDEX);
    GUEST_STEP(SlopePull(cpu, 0x8ae8, SLOPE_PULL_X, VELOCITY_X));
    GUEST_STEP(RollDrag(cpu, 0x8b02, SINE_TABLE, DRAG_Y, VELOCITY_Y));
    LdxDp(cpu, 0x8b58, SURFACE_INDEX);
    GUEST_STEP(SlopePull(cpu, 0x8b5a, SLOPE_PULL_Y, VELOCITY_Y));
    JmpLong(cpu, 0x8b74, 0x81);
    return SpinCurve(cpu);
}
/* $81:8A47. Floor kind 0; see LandingPlain. */
static RecompReturn RollPlain(CpuState *cpu) {
    LdxAbs(cpu, 0x8a47, PLAYER);
    StzAbsX(cpu, 0x8a4a, PLAYER_CONTACT_A);
    StzAbsX(cpu, 0x8a4d, PLAYER_CONTACT_B);
    StzAbsX(cpu, 0x8a50, PLAYER_CONTACT_C);
    StzAbs(cpu, 0x8a53, FLOOR_STATE);
    return Roll(cpu);
}

/* $81:8A03. A rolling ball has met a fence or a change of height: up is a wall,
 * down lets it fly off. */
static RecompReturn GroundCollide(CpuState *cpu) {
    LdxAbs(cpu, 0x8a03, PLAYER);
    StzAbsX(cpu, 0x8a06, PLAYER_CONTACT_A);
    StzAbsX(cpu, 0x8a09, PLAYER_CONTACT_B);
    LdaAbs(cpu, 0x8a0c, EDGE_SIDE);
    if (!Bmi(cpu, 0x8a0f)) {
        GUEST_CALL(JslBody(cpu, 0x8a11, 0x81, EdgeBounce));
        IncAbs(cpu, 0x8a15, HIT_EDGE);
        return Rtl(cpu, 0x8a18);
    }
    LdaAbs(cpu, 0x8a19, HEIGHT_CHANGE);
    if (!Bmi(cpu, 0x8a1c)) {
        GUEST_CALL(JslBody(cpu, 0x8a1e, 0x81, WallBounce));
        IncAbs(cpu, 0x8a22, HIT_WALL);
        SpinCancel(cpu, 0x8a25);
        LdaImm(cpu, 0x8a2e, WALL_SOUND);
        StaAbs(cpu, 0x8a31, CONTACT_SOUND);
        if (TakesHitStop(cpu, 0x8a34)) {
            GUEST_CALL(JsrBody(cpu, 0x8a40, WallHitStop));
            return Rtl(cpu, 0x8a43);
        }
    }
    /* A ball with another ability also flies off after hitting a wall. */
    JmpAbs(cpu, 0x8a44);
    return LeaveGround(cpu);
}

/* ---- Seams ------------------------------------------------------------------------------------------ */

/* $994F. A = a path: words of {corner, cell slot} for the old and the new side
 * of each border that meets where the ball crossed. The first pair of surfaces
 * that falls away from the ball throws it off. Returns C and, if set, A = the
 * surface to leave. */
static RecompReturn SeamWalk(CpuState *cpu) {
    Sec(cpu, 0x994f);
    SbcImm(cpu, 0x9950, 0x9a0d);
    StaDp(cpu, 0x9953, SEAM_CURSOR);
    LdaAbs(cpu, 0x9955, OLD_CELL);
    StaDp(cpu, 0x9958, SEAM_CELL_OLD);
    LdaAbs(cpu, 0x995a, CELL);
    StaDp(cpu, 0x995d, SEAM_CELL_NEW);
    LdaAbs(cpu, 0x995f, MIDDLE_CELL);
    StaDp(cpu, 0x9962, SEAM_CELL_MIDDLE);
    for (;;) {
        LdxDp(cpu, 0x9964, SEAM_CURSOR);
        LdaLongX(cpu, 0x9966, SEAM_PATHS + 2);
        if (Bmi(cpu, 0x996a)) {
            Clc(cpu, 0x994d);
            return Rtl(cpu, 0x994e);
        }
        Tay(cpu, 0x996c);
        AndImm(cpu, 0x996d, 0x00ff);
        StaDp(cpu, 0x9970, NEXT_CORNER);
        Tya(cpu, 0x9972);
        Xba(cpu, 0x9973);
        AndImm(cpu, 0x9974, 0x00ff);
        StaDp(cpu, 0x9977, NEXT_SLOT);
        Tay(cpu, 0x9979);
        LdxDpY(cpu, 0x997a, 0x00);
        LdaAbsX(cpu, 0x997c, CELL_SHAPES);
        AndImm(cpu, 0x997f, 0x00ff);
        StaDp(cpu, 0x9982, NEXT_SHAPE);
        AslA(cpu, 0x9984);
        AslA(cpu, 0x9985);
        Clc(cpu, 0x9986);
        AdcDp(cpu, 0x9987, NEXT_CORNER);
        AslA(cpu, 0x9989);
        Tax(cpu, 0x998a);
        LdaLongX(cpu, 0x998b, CORNER_SURFACES);
        StaDp(cpu, 0x998f, NEXT_SURFACE);
        LdxDp(cpu, 0x9991, SEAM_CURSOR);
        LdaLongX(cpu, 0x9993, SEAM_PATHS);
        Tay(cpu, 0x9997);
        AndImm(cpu, 0x9998, 0x00ff);
        StaDp(cpu, 0x999b, THIS_CORNER);
        Tya(cpu, 0x999d);
        Xba(cpu, 0x999e);
        AndImm(cpu, 0x999f, 0x00ff);
        StaDp(cpu, 0x99a2, THIS_SLOT);
        Tay(cpu, 0x99a4);
        LdxDpY(cpu, 0x99a5, 0x00);
        LdaAbsX(cpu, 0x99a7, CELL_SHAPES);
        AndImm(cpu, 0x99aa, 0x00ff);
        StaDp(cpu, 0x99ad, THIS_SHAPE);
        AslA(cpu, 0x99af);
        AslA(cpu, 0x99b0);
        Clc(cpu, 0x99b1);
        AdcDp(cpu, 0x99b2, THIS_CORNER);
        AslA(cpu, 0x99b4);
        Tax(cpu, 0x99b5);
        LdaLongX(cpu, 0x99b6, CORNER_SURFACES);
        StaDp(cpu, 0x99ba, THIS_SURFACE);
        LdaDp(cpu, 0x99bc, THIS_SLOT);
        AndDp(cpu, 0x99be, NEXT_SLOT);
        bool leaves = false;
        if (!Beq(cpu, 0x99c0)) {                 /* a seam inside one cell */
            LdaDp(cpu, 0x99c2, THIS_SURFACE);
            CmpDp(cpu, 0x99c4, NEXT_SURFACE);
            if (!Beq(cpu, 0x99c6)) {
                LdxDp(cpu, 0x99c8, THIS_SHAPE);
                LdaLongX(cpu, 0x99ca, SHAPE_IS_RIDGE);
                AndImm(cpu, 0x99ce, 0x00ff);
                if (!Beq(cpu, 0x99d1)) {
                    LdaDp(cpu, 0x99d3, THIS_SURFACE);
                    JmpAbs(cpu, 0x99d5);
                    leaves = true;
                }
            }
        } else {
            LdaDp(cpu, 0x99d8, THIS_SURFACE);
            AslA(cpu, 0x99da);
            Tax(cpu, 0x99db);
            LdaLongX(cpu, 0x99dc, BORDER_ROWS);
            StaDp(cpu, 0x99e0, TEMP);
            LdaDp(cpu, 0x99e2, THIS_CORNER);
            AslA(cpu, 0x99e4);
            Tax(cpu, 0x99e5);
            LdaLongX(cpu, 0x99e6, BORDER_CORNERS);
            Clc(cpu, 0x99ea);
            AdcDp(cpu, 0x99eb, TEMP);
            Clc(cpu, 0x99ed);
            AdcDp(cpu, 0x99ee, NEXT_SURFACE);
            Tax(cpu, 0x99f0);
            LdaLongX(cpu, 0x99f1, BORDER_IS_RIDGE);
            AndImm(cpu, 0x99f5, 0x00ff);
            if (!Beq(cpu, 0x99f8)) {
                LdaDp(cpu, 0x99fa, THIS_SURFACE);
                JmpAbs(cpu, 0x99fc);
                leaves = true;
            }
        }
        if (leaves) {
            IncAbs(cpu, 0x9a08, SEAM_STEPS);
            Sec(cpu, 0x9a0b);
            return Rtl(cpu, 0x9a0c);
        }
        LdxDp(cpu, 0x99ff, SEAM_CURSOR);
        Inx(cpu, 0x9a01);
        Inx(cpu, 0x9a02);
        StxDp(cpu, 0x9a03, SEAM_CURSOR);
        JmpAbs(cpu, 0x9a05);
    }
}

/* $81:980B. C = the rolling ball leaves the ground at a crest, with A = the
 * surface it came from. */
static RecompReturn SeamTest(CpuState *cpu) {
    StzAbs(cpu, 0x980b, SEAM_STEPS);
    LdaAbs(cpu, 0x980e, CROSSING);
    if (!Bpl(cpu, 0x9811)) {                     /* still in the same cell */
        LdaAbs(cpu, 0x9813, SURFACE);
        CmpAbs(cpu, 0x9816, OLD_SURFACE);
        if (!Beq(cpu, 0x9819)) {
            LdxAbs(cpu, 0x981b, SHAPE);
            LdaLongX(cpu, 0x981e, SHAPE_IS_RIDGE);
            AndImm(cpu, 0x9822, 0x00ff);
            if (!Beq(cpu, 0x9825)) {
                IncAbs(cpu, 0x9827, SEAM_STEPS);
                LdaAbs(cpu, 0x982a, OLD_SURFACE);
                Sec(cpu, 0x982d);
                return Rtl(cpu, 0x982e);
            }
        }
        Clc(cpu, 0x982f);
        return Rtl(cpu, 0x9830);
    }
    CmpImm(cpu, 0x9831, 8);
    if (Bcs(cpu, 0x9834)) return GuestResumeOriginal(cpu, 0x9834);      /* hangs */
    AslA(cpu, 0x9836);
    Tax(cpu, 0x9837);
    const unsigned crossing = cpu->X >> 1;
    const uint16_t pc = JmpTableX(cpu, 0x9838, 0x983b);
    if (crossing < 4) {
        /* Straight: by the parts of the cells the ball left and entered. */
        LdaAbs(cpu, pc, OLD_ORIENTATION);
        AslA(cpu, (uint16_t)(pc + 0x03));
        AslA(cpu, (uint16_t)(pc + 0x04));
        Clc(cpu, (uint16_t)(pc + 0x05));
        AdcAbs(cpu, (uint16_t)(pc + 0x06), ORIENTATION);
        AslA(cpu, (uint16_t)(pc + 0x09));
        Tax(cpu, (uint16_t)(pc + 0x0a));
        LdaLongX(cpu, (uint16_t)(pc + 0x0b), 0x810000u | (uint16_t)(pc + 0x12));
        JmpAbs(cpu, (uint16_t)(pc + 0x0f));
        return SeamWalk(cpu);
    }
    /* Diagonal: by which side was crossed first. */
    static const struct { uint16_t order, path, other; } kDiagonals[] = {
        { 0, 0x9af5, 0x9aff }, { 1, 0x9b09, 0x9b13 },
        { 2, 0x9b1d, 0x9b27 }, { 0, 0x9b31, 0x9b3b },
    };
    const uint16_t order = kDiagonals[crossing - 4].order;
    uint16_t at = pc;
    LdaImm(cpu, at, kDiagonals[crossing - 4].path);
    LdxAbs(cpu, (uint16_t)(at + 3), CROSSING_ORDER);
    at += 6;
    if (order) { CpxImm(cpu, at, order); at += 3; }
    if (!Beq(cpu, at)) {
        LdaImm(cpu, (uint16_t)(at + 2), kDiagonals[crossing - 4].other);
        Bra(cpu, (uint16_t)(at + 5));
    }
    return SeamWalk(cpu);
}

/* ---- The step ---------------------------------------------------------------------------------------- */

/* Jump to the handler of floor kind A in a table of 24-bit addresses, which
 * returns to this routine's caller; 27 bytes. Only the defaults run right here. */
static RecompReturn Dispatch(CpuState *cpu, uint16_t pc, uint32_t table) {
    CmpImm(cpu, pc, 0x0100);
    if (Bcs(cpu, (uint16_t)(pc + 3)))
        return GuestResumeOriginal(cpu, (uint16_t)(pc + 3));                /* hangs */
    StaDp(cpu, (uint16_t)(pc + 0x05), HANDLER);
    AslA(cpu, (uint16_t)(pc + 0x07));
    Clc(cpu, (uint16_t)(pc + 0x08));
    AdcDp(cpu, (uint16_t)(pc + 0x09), HANDLER);
    Tax(cpu, (uint16_t)(pc + 0x0b));
    LdaLongX(cpu, (uint16_t)(pc + 0x0c), table);
    StaDp(cpu, (uint16_t)(pc + 0x10), HANDLER);
    LdaLongX(cpu, (uint16_t)(pc + 0x12), table + 1);
    StaDp(cpu, (uint16_t)(pc + 0x16), HANDLER + 1);
    const uint16_t at = (uint16_t)(pc + 0x18);
    const uint32_t target = JmlInd(cpu, at, HANDLER_ADDRESS);
    static const struct { uint16_t pc; GuestBody body; } kDefaults[] = {
        { 0x88f9, LandingPlain }, { 0x8905, Landing },
        { 0x8a47, RollPlain }, { 0x8a56, Roll },
    };
    for (unsigned i = 0; i < 4; ++i)
        if (target == (0x810000u | kDefaults[i].pc)) {
            cpu->PB = 0x81;
            return kDefaults[i].body(cpu);
        }
    /* A special floor may hold the ball for many frames, running the game from
     * inside its handler. Only the interpreter can wait there. It also finishes
     * this step, except for the routines it calls. */
    cpu->PB = (uint8_t)(target >> 16);
    return GuestResumeOriginal(cpu, (uint16_t)target);
}
/* $81:811B */
static RecompReturn AirborneFloor(CpuState *cpu) {
    return Dispatch(cpu, 0x811b, AIRBORNE_HANDLERS);
}
/* $81:8436 */
static RecompReturn GroundFloor(CpuState *cpu) {
    return Dispatch(cpu, 0x8436, GROUND_HANDLERS);
}

/* $8045: a step in the air. */
static RecompReturn AirStep(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0x803d, 0x81, AirMove));
    GUEST_CALL(JslBody(cpu, 0x8041, 0x81, HeadingUpdate));
    IncAbs(cpu, 0x8045, AIR_STEPS);
    GUEST_CALL(JslBody(cpu, 0x8048, 0x81, CellUpdate));
    GUEST_CALL(JslBody(cpu, 0x804c, 0x81, ObjectContactMaintain));
    LdaAbs(cpu, 0x8050, DEFAULT_BOUNCE_SPEED);
    StaAbs(cpu, 0x8053, BOUNCE_SPEED);
    LdaAbs(cpu, 0x8056, DEFAULT_BOUNCE_HEIGHT);
    StaAbs(cpu, 0x8059, BOUNCE_HEIGHT);
    LdaAbs(cpu, 0x805c, Z_LEVEL);
    if (!Bpl(cpu, 0x805f)) {
        JmpLong(cpu, 0x8061, 0x81);
        return FallOut(cpu);
    }
    GUEST_CALL(JslBody(cpu, 0x8065, 0x81, CellCrossing));
    /* A fence stands $2D41 above its cell's floor. */
    LdxAbs(cpu, 0x8069, EDGE_SIDE);
    bool hit = false;
    if (!Bmi(cpu, 0x806c)) {
        LdaAbs(cpu, 0x806e, Z_FRACTION);
        Sec(cpu, 0x8071);
        SbcAbs(cpu, 0x8072, OLD_FLOOR_FRACTION);
        Tay(cpu, 0x8075);
        LdaAbs(cpu, 0x8076, Z_LEVEL);
        SbcAbs(cpu, 0x8079, OLD_FLOOR_LEVEL);
        hit = Bcc(cpu, 0x807c);
        if (!hit && !Bne(cpu, 0x807e)) {
            CpyImm(cpu, 0x8080, 0x2d41);
            hit = Bcc(cpu, 0x8083);
        }
    }
    /* A step up is a wall only while the ball is below the new floor. */
    if (!hit) {
        LdaImm(cpu, 0x8085, 0xffff);
        StaAbs(cpu, 0x8088, EDGE_SIDE);
        LdaAbs(cpu, 0x808b, HEIGHT_CHANGE);
        if (!Beq(cpu, 0x808e) && !Bmi(cpu, 0x8090)) {
            LdaAbs(cpu, 0x8092, Z_LEVEL);
            CmpAbs(cpu, 0x8095, FLOOR_LEVEL);
            if (!Bne(cpu, 0x8098)) {
                LdaAbs(cpu, 0x809a, Z_FRACTION);
                CmpAbs(cpu, 0x809d, FLOOR_FRACTION);
            }
            hit = Bcc(cpu, 0x80a0);
        }
    }
    if (hit) {
        GUEST_CALL(JslBody(cpu, 0x80ad, 0x81, AirCollide));
        GUEST_CALL(JsrBody(cpu, 0x80b1, ContactSound));
        return Rtl(cpu, 0x80b4);
    }
    LdaAbs(cpu, 0x80a2, FLOOR_KIND);
    GUEST_CALL(JslBody(cpu, 0x80a5, 0x81, AirborneFloor));
    GUEST_CALL(JsrBody(cpu, 0x80a9, ContactSound));
    return Rtl(cpu, 0x80ac);
}

/* $80B5: a step on the ground. */
static RecompReturn GroundStep(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0x80b5, 0x81, GroundMove));
    GUEST_CALL(JslBody(cpu, 0x80b9, 0x81, HeadingUpdate));
    GUEST_CALL(JslBody(cpu, 0x80bd, 0x81, CellUpdate));
    GUEST_CALL(JslBody(cpu, 0x80c1, 0x81, ObjectContactMaintain));
    /* Friction depends on the surface and the active effect; shapes 8-11 use
     * one surface entry of their own. */
    LdaAbs(cpu, 0x80c5, SURFACE);
    LdxAbs(cpu, 0x80c8, SHAPE);
    CpxImm(cpu, 0x80cb, 8);
    if (!Bcc(cpu, 0x80ce)) {
        CpxImm(cpu, 0x80d0, 12);
        if (!Bcs(cpu, 0x80d3)) LdaImm(cpu, 0x80d5, 9);
    }
    AslA(cpu, 0x80d8);
    Tax(cpu, 0x80d9);
    LdaAbs(cpu, 0x80da, ACTIVE_EFFECT);
    AslA(cpu, 0x80dd);
    AslA(cpu, 0x80de);
    AslA(cpu, 0x80df);
    Clc(cpu, 0x80e0);
    AdcLongX(cpu, 0x80e1, SURFACE_FRICTION_CLASS);
    Tax(cpu, 0x80e5);
    StaAbs(cpu, 0x80e6, FRICTION_RECORD);
    LdaLongX(cpu, 0x80e9, FRICTIONS);
    StaAbs(cpu, 0x80ed, FRICTION);
    GUEST_CALL(JslBody(cpu, 0x80f0, 0x81, CellCrossing));
    LdxAbs(cpu, 0x80f4, EDGE_SIDE);
    bool collides = Bpl(cpu, 0x80f7);
    if (!collides) {
        CmpImm(cpu, 0x80f9, 0);
        if (!Beq(cpu, 0x80fc)) {
            Bra(cpu, 0x80fe);
            collides = true;
        }
    }
    if (collides) {
        GUEST_CALL(JslBody(cpu, 0x810f, 0x81, GroundCollide));
        GUEST_CALL(JslBody(cpu, 0x8113, 0x81, GroundStepEnd));
        GUEST_CALL(JsrBody(cpu, 0x8117, ContactSound));
        return Rtl(cpu, 0x811a);
    }
    LdaAbs(cpu, 0x8100, FLOOR_KIND);
    GUEST_CALL(JslBody(cpu, 0x8103, 0x81, GroundFloor));
    GUEST_CALL(JslBody(cpu, 0x8107, 0x81, GroundStepEnd));
    GUEST_CALL(JsrBody(cpu, 0x810b, ContactSound));
    return Rtl(cpu, 0x810e);
}

/* $81:801C */
static RecompReturn BallStep(CpuState *cpu) {
    StzAbs(cpu, 0x801c, LANDED);
    StzAbs(cpu, 0x801f, HIT_WALL);
    StzAbs(cpu, 0x8022, HIT_EDGE);
    StzAbs(cpu, 0x8025, SPECIAL_FLOOR_EVENT);
    StzAbs(cpu, 0x8028, STOP_DISABLED);
    GUEST_CALL(JslGuest(cpu, 0x802b, BALL_SNAPSHOT_TAKE));
    LdaImm(cpu, 0x802f, 0xffff);
    StaAbs(cpu, 0x8032, HEADING);
    LdaAbs(cpu, 0x8035, AIRBORNE);
    if (Bne(cpu, 0x8038)) return AirStep(cpu);
    JmpAbs(cpu, 0x803a);
    return GroundStep(cpu);
}

/* ---- Entry points ---------------------------------------------------------------------------------------- */

RecompReturn KdcHleBallStep(CpuState *cpu) {
    return GuestEnter(cpu, 0x801c, 3, GuestNative16(cpu), BallStep);
}
RecompReturn KdcHleBallAirborneFloor(CpuState *cpu) {
    return GuestEnter(cpu, 0x811b, 3, GuestNative16(cpu), AirborneFloor);
}
RecompReturn KdcHleBallGroundFloor(CpuState *cpu) {
    return GuestEnter(cpu, 0x8436, 3, GuestNative16(cpu), GroundFloor);
}
RecompReturn KdcHleBallObjectContactMaintain(CpuState *cpu) {
    return GuestEnter(cpu, 0x87fb, 3, GuestNative16(cpu), ObjectContactMaintain);
}
RecompReturn KdcHleBallAirMove(CpuState *cpu) {
    return GuestEnter(cpu, 0x8805, 3, GuestNative16(cpu), AirMove);
}
RecompReturn KdcHleBallAirCollide(CpuState *cpu) {
    return GuestEnter(cpu, 0x88af, 3, GuestNative16(cpu), AirCollide);
}
RecompReturn KdcHleBallGravity(CpuState *cpu) {
    return GuestEnter(cpu, 0x899f, 3, GuestNative16(cpu), Gravity);
}
RecompReturn KdcHleBallFallOut(CpuState *cpu) {
    return GuestEnter(cpu, 0x89aa, 3, GuestNative16(cpu), FallOut);
}
RecompReturn KdcHleBallGroundMove(CpuState *cpu) {
    return GuestEnter(cpu, 0x89c2, 3, GuestNative16(cpu), GroundMove);
}
RecompReturn KdcHleBallGroundCollide(CpuState *cpu) {
    return GuestEnter(cpu, 0x8a03, 3, GuestNative16(cpu), GroundCollide);
}
RecompReturn KdcHleBallWallHitStop(CpuState *cpu) {
    return GuestEnter(cpu, 0x8c48, 2, GuestNative16(cpu), WallHitStop);
}
RecompReturn KdcHleBallLandingHitStop(CpuState *cpu) {
    return GuestEnter(cpu, 0x8c79, 2, GuestNative16(cpu), LandingHitStop);
}
RecompReturn KdcHleBallSpinRelease(CpuState *cpu) {
    return GuestEnter(cpu, 0x8ce2, 3, GuestNative16(cpu), SpinRelease);
}
RecompReturn KdcHleBallSpinCurveTurn(CpuState *cpu) {
    return GuestEnter(cpu, 0x8d21, 3, GuestNative16(cpu), SpinCurveTurn);
}
RecompReturn KdcHleBallGroundStepEnd(CpuState *cpu) {
    return GuestEnter(cpu, 0x8d52, 3, GuestNative16(cpu), GroundStepEnd);
}
RecompReturn KdcHleBallVelocityTransform(CpuState *cpu) {
    return GuestEnter(cpu, 0x8daf, 2, GuestNative16(cpu), VelocityTransform);
}
RecompReturn KdcHleBallHeadingUpdate(CpuState *cpu) {
    return GuestEnter(cpu, 0x8e60, 3, GuestNative16(cpu), HeadingUpdate);
}
RecompReturn KdcHleBallCellCrossing(CpuState *cpu) {
    return GuestEnter(cpu, 0x9001, 3, GuestNative16(cpu), CellCrossing);
}
RecompReturn KdcHleBallEdgeHeightDifference(CpuState *cpu) {
    return GuestEnter(cpu, 0x925e, 2, GuestNative16(cpu), EdgeHeightDifference);
}
RecompReturn KdcHleBallCornerCompare(CpuState *cpu) {
    return GuestEnter(cpu, 0x9286, 2, GuestNative16(cpu), CornerCompare);
}
RecompReturn KdcHleBallEdgeBounce(CpuState *cpu) {
    return GuestEnter(cpu, 0x9390, 3, GuestNative16(cpu), EdgeBounce);
}
RecompReturn KdcHleBallWallBounce(CpuState *cpu) {
    return GuestEnter(cpu, 0x93d1, 3, GuestNative16(cpu), WallBounce);
}
RecompReturn KdcHleBallSurfaceReflect(CpuState *cpu) {
    return GuestEnter(cpu, 0x9444, 3, GuestNative16(cpu), SurfaceReflect);
}
RecompReturn KdcHleBallFixedMultiplyRounded(CpuState *cpu) {
    return GuestEnter(cpu, 0x9793, 3, GuestNative16(cpu), FixedMultiplyRounded);
}
RecompReturn KdcHleBallFixedMultiply(CpuState *cpu) {
    return GuestEnter(cpu, 0x97a9, 3, GuestNative16(cpu), FixedMultiply);
}
RecompReturn KdcHleBallSeamTest(CpuState *cpu) {
    return GuestEnter(cpu, 0x980b, 3, GuestNative16(cpu), SeamTest);
}
RecompReturn KdcHleBallSpinMarksSpawn(CpuState *cpu) {
    return GuestEnter(cpu, 0x9b61, 2, GuestNative16(cpu), SpinMarksSpawn);
}
RecompReturn KdcHleBallSpinTrailKind(CpuState *cpu) {
    return GuestEnter(cpu, 0x9bd5, 2, GuestNative16(cpu), SpinTrailKind);
}
RecompReturn KdcHleBallContactSound(CpuState *cpu) {
    return GuestEnter(cpu, 0x9be5, 2, GuestNative16(cpu), ContactSound);
}
RecompReturn KdcHleBallCellUpdate(CpuState *cpu) {
    return GuestEnter(cpu, 0x9479, 3, GuestNative16(cpu), CellUpdate);
}
RecompReturn KdcHleBallFenceTest(CpuState *cpu) {
    return GuestEnter(cpu, 0x92ac, 2, GuestNative16(cpu), FenceTest);
}

/* Reached by jumps from the dispatchers and bank $82, or resumed. */
RecompReturn KdcHleBallLandingPlain(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x88f9, LandingPlain)
                              : GuestDecline(cpu, 0x88f9);
}
RecompReturn KdcHleBallLanding(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x8905, Landing)
                              : GuestDecline(cpu, 0x8905);
}
RecompReturn KdcHleBallRollPlain(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x8a47, RollPlain)
                              : GuestDecline(cpu, 0x8a47);
}
RecompReturn KdcHleBallRoll(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x8a56, Roll)
                              : GuestDecline(cpu, 0x8a56);
}
RecompReturn KdcHleBallHitStopFrameDone(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x8cb0, HitStopFrameDone)
                              : GuestDecline(cpu, 0x8cb0);
}
RecompReturn KdcHleBallSpinCurve(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x8d17, SpinCurve)
                              : GuestDecline(cpu, 0x8d17);
}
