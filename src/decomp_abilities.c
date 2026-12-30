/* The ten abilities of a ball, $82:C875-$82:DB74.
 *
 * An ability starts when the player on turn presses B while the ball moves. Its start
 * routine sets the ball up, and from then on every frame runs one of two updates, for a ball
 * in the air or on the ground. Most of them end the ability themselves: ACTIVE_EFFECT goes
 * to 0 at once, LAST_EFFECT may stay so that the same update goes on.
 *
 * The meaning of the work words ABILITY_TIME to ABILITY_MODE changes with the ability; the
 * comment above each routine names them. docs/shot-and-abilities.md. */
#include "decomp_course_scenes.h"
#include "decomp_player_state.h"
#include "decomp_shot_state.h"
#include "decomp_scene_memory.h"
#include "haptic_points.h"

enum {
    ON_ICE = 0x69d8, FOE_IN_REACH = 0x6a0c,

    /* ABILITY_MODE of the UFO; 0: it flies. */
    UFO_LEAVES = 1, UFO_CRASHES = 2,

    FLOOR_WHISPY = 0x02, FLOOR_SAND = 0x04, FLOOR_SPIKES = 0x05, FLOOR_CURRENT = 0x10,
    FLOOR_VENT = 0x1c, FLOOR_PAD = 0x20, FLOOR_BELT = 0x30, FLOOR_TRANSFORMER = 0x57,
    FLOOR_SPINNER = 0x70,

    BUTTON_B = 0x8000, BUTTON_Y = 0x4000, BUTTON_A = 0x80, BUTTON_LEFT = 0x200, BUTTON_RIGHT = 0x100,

    /* Speeds, 8.8 fixed point, and heights as fractions of a cell. */
    FIRE_SPEED = 0x1f40, TORNADO_SPEED = 0xbb8, WHEEL_SPEED = 0x1770, WHEEL_SPEED_CURRENT = 0x1388,
    UFO_SPEED = 0x708, UFO_ENOUGH_SPEED = 0x400, PARASOL_FALL = 0xfe40,
    STONE_FALL = 0xf800, UFO_LEAVES_FALL = 0xfd00, UFO_CRASH_FALL = 0xfc00,
    TORNADO_SPIN_LEFT = 0x600, TORNADO_SPIN_RIGHT = 0xfa00,
    FLOOR_STEP = 0x5a82,                         /* one level of elevation */

    /* Routines by ability, in bank $82: start, update in the air and on the ground, pose. */
    START_ROUTINES = 0xc90a, AIR_ROUTINES = 0xcde8, GROUND_ROUTINES = 0xd572,
    ANNOUNCE_ROUTINES = 0xd9ff,
    SLOPE_AHEAD_ROUTINES = 0xd419,               /* by shape - 4 */
};

#define FIRE_LAYERS 0x82ca95u                    /* sprite layout by heading */
#define UFO_LAYERS 0x82cdb3u
#define SLOPE_EDGES 0x82d3cdu                    /* by shape - 2 and orientation */
#define TORNADO_SPEED_LIMITS 0x82d790u
#define TORNADO_SPEED_POSES 0x82d79cu
#define BOUNCE_CHANGES 0x82db75u                 /* A: +39/256, Y: -25/256 */
#define HEADING_SIDE 0x82edb5u                   /* A = 1 for headings of 136 to 315 degrees, else 0 */

/* In another unit without a header for it. */
RecompReturn KdcHleObstacleVelocityRotate(CpuState *cpu);
RecompReturn KdcHleSoundEffectPlay(CpuState *cpu);

static RecompReturn SpeedHalve(CpuState *cpu);
static RecompReturn FireballVelocity(CpuState *cpu);
static RecompReturn IsOnCurrent(CpuState *cpu);
static RecompReturn WheelVelocity(CpuState *cpu);
static RecompReturn AbilityDrowns(CpuState *cpu);
static RecompReturn BounceControl(CpuState *cpu);
static RecompReturn BounceChange(CpuState *cpu);
static RecompReturn StoneOnGround(CpuState *cpu);
static RecompReturn ParasolOpenOrClose(CpuState *cpu);
static RecompReturn ParasolOnGround(CpuState *cpu);
static RecompReturn FireballRuns(CpuState *cpu);
static RecompReturn NeedleOnGround(CpuState *cpu);
static RecompReturn TornadoOnGround(CpuState *cpu);
static RecompReturn WheelCrashes(CpuState *cpu);
static RecompReturn WheelEnds(CpuState *cpu);
static RecompReturn WheelDrag(CpuState *cpu);
static RecompReturn WheelSetSpeed(CpuState *cpu);
static RecompReturn WasOnCurrent(CpuState *cpu);
static RecompReturn WheelKeepSpeed(CpuState *cpu);
static RecompReturn AbilityEnds(CpuState *cpu);
static RecompReturn UfoOnGround(CpuState *cpu);
static RecompReturn UfoOverEdge(CpuState *cpu);
static RecompReturn UfoEndTest(CpuState *cpu);
static RecompReturn EndUfoFlightOnB(CpuState *cpu);
static RecompReturn UfoEnds(CpuState *cpu);
static RecompReturn UfoOnFloorEvent(CpuState *cpu);
static RecompReturn UfoThrownUp(CpuState *cpu);
static RecompReturn UfoHeightTest(CpuState *cpu);
static RecompReturn IsCarriedByBelt(CpuState *cpu);
static RecompReturn SandFlies(CpuState *cpu);
static RecompReturn IsOnSpinner(CpuState *cpu);
static RecompReturn IsCurrent(CpuState *cpu);
static RecompReturn AnnounceByHeading(CpuState *cpu);
static RecompReturn AnnounceWait(CpuState *cpu);

/* $82:D10B: the picture of the wheel follows its heading. */
static RecompReturn WheelTurnImage(CpuState *cpu) {
    LdxAbs(cpu, 0xd10b, LIVE_PLAYER);
    LdaAbs(cpu, 0xd10e, HEADING_HALF_STEP);
    StaAbsX(cpu, 0xd111, PLAYER_IMAGE);
    return Rtl(cpu, 0xd114);
}

/* $82:D49E: the UFO is high enough. */
static RecompReturn UfoIsHigh(CpuState *cpu) {
    LdaImm(cpu, 0xd49e, 1);
    return Rts(cpu, 0xd4a1);
}

/* $82:D328 */
static RecompReturn UfoTouchesGround(CpuState *cpu) {
    StzAbs(cpu, 0xd328, AIRBORNE);
    return Rtl(cpu, 0xd32b);
}

/* $82:C875: B starts the ability that the player on turn holds, if the ball still moves, is
 * not under water, in the cup or off the course, and the ability is not spent. */
RecompReturn CheckAbilityActivation(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xc875, LIVE_PLAYER_INDEX);
    CmpAbs(cpu, 0xc878, TURN);
    if (!Bne(cpu, 0xc87b)) {
        LdaAbs(cpu, 0xc87d, PAD_PRESSED);
        AndImm(cpu, 0xc880, BUTTON_B);
        if (!Beq(cpu, 0xc883)) {
            /* Not in the cup, not off the course, moving, not under water. */
            LdaAbs(cpu, 0xc885, SINKING);
            if (!Bne(cpu, 0xc888)) {
                LdaAbs(cpu, 0xc88a, FELL_OUT);
                AndImm(cpu, 0xc88d, 1);
                if (!Bne(cpu, 0xc890)) {
                    LdaAbs(cpu, 0xc892, VELOCITY_X);
                    OraAbs(cpu, 0xc895, VELOCITY_Y);
                    OraAbs(cpu, 0xc898, VELOCITY_Z);
                    if (!Beq(cpu, 0xc89b)) {
                        LdaAbs(cpu, 0xc89d, IN_WATER);
                        if (!Bne(cpu, 0xc8a0)) {
                            LdaAbs(cpu, 0xc8a2, ABILITY);
                            if (!Beq(cpu, 0xc8a5)) {
                                LdaAbs(cpu, 0xc8a7, ABILITY_SPENT);
                                if (Bpl(cpu, 0xc8aa)) goto activate;
                            }
                        }
                    }
                }
            }
        }
    }
    return Rtl(cpu, 0xc8ac);
activate:
    KDC_HAPTIC(cpu, KDC_HAPTIC_ABILITY);
    /* Spent. From now on the last heading is the heading. */
    DecAbs(cpu, 0xc8ad, ABILITY_SPENT);
    LdaAbs(cpu, 0xc8b0, LAST_HEADING);
    StaAbs(cpu, 0xc8b3, HEADING);
    LdaAbs(cpu, 0xc8b6, ABILITY);
    StaAbs(cpu, 0xc8b9, LAST_EFFECT);
    StaAbs(cpu, 0xc8bc, ACTIVE_EFFECT);
    LdxAbs(cpu, 0xc8bf, LIVE_PLAYER);
    StaAbsX(cpu, 0xc8c2, PLAYER_LAST_EFFECT);
    StaAbsX(cpu, 0xc8c5, PLAYER_EFFECT);
    StzAbsX(cpu, 0xc8c8, PLAYER_IN_WATER);
    StzAbsX(cpu, 0xc8cb, PLAYER_MISSES);
    JSL_AWAY(0xc8ce, AT(AbilityAnnounce));
    SetAbs(cpu, 0xc8d2, ROLL_MODE, 0xffff);
    StzAbs(cpu, 0xc8d8, ROLL_MODE_WAIT);
    /* Frozen water melts, unless the ability is freeze. */
    LdaAbs(cpu, 0xc8db, WATER_FROZEN);
    if (!Beq(cpu, 0xc8de)) {
        LdaAbs(cpu, 0xc8e0, ACTIVE_EFFECT);
        CmpImm(cpu, 0xc8e3, FREEZE);
        if (!Beq(cpu, 0xc8e6)) {
            GUEST_CALL(JslBody(cpu, 0xc8e8, IceMelts));
        }
    }
    StzAbs(cpu, 0xc8ec, HIT_EFFECT_OBJECT);
    /* Only the spark leaves the spin alone. */
    LdaAbs(cpu, 0xc8ef, LAST_EFFECT);
    CmpImm(cpu, 0xc8f2, SPARK);
    if (!Beq(cpu, 0xc8f5)) {
        StzAbs(cpu, 0xc8f7, SPINNING);
        StzAbs(cpu, 0xc8fa, SPIN_X);
        StzAbs(cpu, 0xc8fd, SPIN_Y);
    }
    CmpImm(cpu, 0xc900, ABILITY_COUNT_ALL);
    while (Bcs(cpu, 0xc903)) {}
    AslA(cpu, 0xc905);
    Tax(cpu, 0xc906);
    return JmpTableAway(cpu, 0xc907, START_ROUTINES);
    }
}

/* $82:C920: no ability. */
static RecompReturn StartNothing(CpuState *cpu) {
    return Rtl(cpu, 0xc920);
}

/* $82:C921: stone: in the air it stops dead and drops. ABILITY_STEP: already stopped on the
 * ground, ABILITY_PUSH_X tumbling down a slope, ABILITY_COUNT bounces left on a pad. */
static RecompReturn StoneStart(CpuState *cpu) {
    LdaAbs(cpu, 0xc921, AIRBORNE);
    if (!Beq(cpu, 0xc924)) {
        StzAbs(cpu, 0xc926, VELOCITY_X);
        StzAbs(cpu, 0xc929, VELOCITY_Y);
        SetAbs(cpu, 0xc92c, VELOCITY_Z, STONE_FALL);
    }
    LdxAbs(cpu, 0xc932, LIVE_PLAYER);
    LdaAbsX(cpu, 0xc935, PLAYER_MIRROR);
    AddImm(cpu, 0xc938, 2);
    StaAbs(cpu, 0xc93c, BALL_LAYER);
    StzAbsX(cpu, 0xc93f, PLAYER_IMAGE);
    LdaLong(cpu, 0xc942, EFFECT_GRAVITY + 2 * STONE);
    StaAbs(cpu, 0xc946, GRAVITY);
    StzAbs(cpu, 0xc949, ABILITY_STEP);
    StzAbs(cpu, 0xc94c, ABILITY_PUSH_X);
    SetAbs(cpu, 0xc94f, ABILITY_COUNT, 1);
    LdxAbs(cpu, 0xc955, LIVE_PLAYER);
    SetAbsX(cpu, 0xc958, PLAYER_POSE, POSE_STONE);
    LdaImm(cpu, 0xc95e, 0x69);
    return JmlBody(cpu, 0xc961, KdcHleSoundEffectPlay);
}

/* $82:C965: parasol: in the air the ball loses half its speed and sinks slowly.
 * ABILITY_STEP: closed because the ground is near, ABILITY_PHASE 0 to 2 for its picture. */
static RecompReturn ParasolStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0xc965, ABILITY_PHASE);
    LdaAbs(cpu, 0xc968, AIRBORNE);
    if (!Beq(cpu, 0xc96b)) {
        GUEST_CALL(JsrBody(cpu, 0xc96d, SpeedHalve));
        SetAbs(cpu, 0xc970, VELOCITY_Z, PARASOL_FALL);
        LdaLong(cpu, 0xc976, EFFECT_GRAVITY + 2 * PARASOL);
        StaAbs(cpu, 0xc97a, GRAVITY);
        StzAbs(cpu, 0xc97d, ABILITY_STEP);
        SetAbs(cpu, 0xc980, ABILITY_TIME, 1);
        IncAbs(cpu, 0xc986, ABILITY_PHASE);
    }
    LdxAbs(cpu, 0xc989, LIVE_PLAYER);
    LdaAbs(cpu, 0xc98c, HEADING_HALF_STEP);
    StaAbsX(cpu, 0xc98f, PLAYER_IMAGE);
    StaAbsX(cpu, 0xc992, PLAYER_MIRROR);
    SetAbs(cpu, 0xc995, BALL_LAYER, 0xffff);
    LdxAbs(cpu, 0xc99b, LIVE_PLAYER);
    SetAbsX(cpu, 0xc99e, PLAYER_POSE, POSE_PARASOL);
    LdaImm(cpu, 0xc9a4, 9);
    JSL_AWAY(0xc9a7, AT(WaitFrames));
    LdaImm(cpu, 0xc9ab, TASK_PARASOL_OPENS);
    GUEST_CALL(JslGuest(cpu, 0xc9ae, AT(KdcHleTaskCreateWorld)));
    return Rtl(cpu, 0xc9b2);
    }
}

/* $82:C9B3: 131/256 of the speed along the ground remains. */
static RecompReturn SpeedHalve(CpuState *cpu) {
    LdaAbs(cpu, 0xc9b3, VELOCITY_X);
    LdxImm(cpu, 0xc9b6, 0x83);
    GUEST_CALL(JslGuest(cpu, 0xc9b9, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xc9bd, PRODUCT_MID);
    StaAbs(cpu, 0xc9c0, VELOCITY_X);
    LdaAbs(cpu, 0xc9c3, VELOCITY_Y);
    LdxImm(cpu, 0xc9c6, 0x83);
    GUEST_CALL(JslGuest(cpu, 0xc9c9, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xc9cd, PRODUCT_MID);
    StaAbs(cpu, 0xc9d0, VELOCITY_Y);
    return Rts(cpu, 0xc9d3);
}

/* $82:C9D4: fireball: full speed along the heading. ABILITY_TIME frames until it slows
 * down, ABILITY_COUNT frames of slowing down, ABILITY_PUSH_X/Y what each takes away. */
static RecompReturn FireballStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0xc9d4, VELOCITY_Z);
    LdxAbs(cpu, 0xc9d7, LIVE_PLAYER);
    LdaAbs(cpu, 0xc9da, HEADING_HALF_STEP);
    StaAbsX(cpu, 0xc9dd, PLAYER_IMAGE);
    GUEST_CALL(JsrBody(cpu, 0xc9e0, FireballVelocity));
    LdaAbs(cpu, 0xc9e3, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xc9e6, AT(KdcHleCosine)));
    LdxImm(cpu, 0xc9ea, 0x100);
    GUEST_CALL(JslGuest(cpu, 0xc9ed, AT(KdcHleBallFixedMultiply)));
    NegateA(cpu, 0xc9f1);
    StaAbs(cpu, 0xc9f5, ABILITY_PUSH_X);
    LdaAbs(cpu, 0xc9f8, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xc9fb, AT(KdcHleSine)));
    LdxImm(cpu, 0xc9ff, 0x100);
    GUEST_CALL(JslGuest(cpu, 0xca02, AT(KdcHleBallFixedMultiply)));
    NegateA(cpu, 0xca06);
    StaAbs(cpu, 0xca0a, ABILITY_PUSH_Y);
    LdaLong(cpu, 0xca0d, EFFECT_GRAVITY + 2 * FIREBALL);
    StaAbs(cpu, 0xca11, GRAVITY);
    LdxAbs(cpu, 0xca14, HEADING_HALF_STEP);
    LdaLongX(cpu, 0xca17, FIRE_LAYERS);
    AndImm(cpu, 0xca1b, 0xff);
    StaAbs(cpu, 0xca1e, BALL_LAYER);
    /* Four sparks. */
    LdaImm(cpu, 0xca21, 6);
    do {
        Pha(cpu, 0xca24);
        LdaImm(cpu, 0xca25, TASK_FIRE_SPARK);
        GUEST_CALL(JslGuest(cpu, 0xca28, AT(KdcHleTaskCreateWorld)));
        Pla(cpu, 0xca2c);
        StaAbsY(cpu, 0xca2d, TASK_WORD_B);
        DecA(cpu, 0xca30);
        DecA(cpu, 0xca31);
    } while (Bpl(cpu, 0xca32));
    SetAbs(cpu, 0xca34, ABILITY_TIME, 0x14);
    SetAbs(cpu, 0xca3a, ABILITY_COUNT, 0xa);
    LdaImm(cpu, 0xca40, 5);
    JSL_AWAY(0xca43, AT(PaletteLoad));
    LdxAbs(cpu, 0xca47, LIVE_PLAYER);
    SetAbsX(cpu, 0xca4a, PLAYER_POSE, POSE_FIREBALL);
    GUEST_CALL(PlaySound(cpu, 0xca50, 0x8));
    LdaAbs(cpu, 0xca57, AIRBORNE);
    if (!Bne(cpu, 0xca5a)) {
        /* From sand it starts with a cloud. */
        LdaAbs(cpu, 0xca5c, FLOOR_KIND);
        CmpImm(cpu, 0xca5f, FLOOR_SAND);
        if (!Bne(cpu, 0xca62)) {
            LdaImm(cpu, 0xca64, TASK_SAND_CLOUD);
            GUEST_CALL(JslGuest(cpu, 0xca67, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xca6b, LIVE_PLAYER);
            StaAbsY(cpu, 0xca6e, TASK_PLAYER);
        }
    }
    return Rtl(cpu, 0xca71);
    }
}

/* $82:CA72: the velocity of a fireball. */
static RecompReturn FireballVelocity(CpuState *cpu) {
    LdaAbs(cpu, 0xca72, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xca75, AT(KdcHleCosine)));
    LdxImm(cpu, 0xca79, FIRE_SPEED);
    GUEST_CALL(JslGuest(cpu, 0xca7c, AT(KdcHleBallFixedMultiply)));
    StaAbs(cpu, 0xca80, VELOCITY_X);
    LdaAbs(cpu, 0xca83, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xca86, AT(KdcHleSine)));
    LdxImm(cpu, 0xca8a, FIRE_SPEED);
    GUEST_CALL(JslGuest(cpu, 0xca8d, AT(KdcHleBallFixedMultiply)));
    StaAbs(cpu, 0xca91, VELOCITY_Y);
    return Rts(cpu, 0xca94);
}

/* $82:CAA5: needle: the ball stops where it touches the ground. */
static RecompReturn NeedleStart(CpuState *cpu) {
    LdxAbs(cpu, 0xcaa5, LIVE_PLAYER);
    LdaAbs(cpu, 0xcaa8, AIRBORNE);
    if (!Beq(cpu, 0xcaab)) {
        StzAbsX(cpu, 0xcaad, PLAYER_IMAGE);
        LdaAbs(cpu, 0xcab0, FLOOR_LEVEL);
        CmpAbs(cpu, 0xcab3, Z_LEVEL);
        if (!Bne(cpu, 0xcab6)) {
            LdaAbs(cpu, 0xcab8, FLOOR_FRACTION);
            CmpAbs(cpu, 0xcabb, Z_FRACTION);
        }
        if (!Bcc(cpu, 0xcabe)) {
            StzAbs(cpu, 0xcac0, VELOCITY_X);
            StzAbs(cpu, 0xcac3, VELOCITY_Y);
            StzAbs(cpu, 0xcac6, VELOCITY_Z);
            LdaAbs(cpu, 0xcac9, FLOOR_FRACTION);
            StaAbs(cpu, 0xcacc, Z_FRACTION);
            /* The original stores the level into the fraction. */
            LdaAbs(cpu, 0xcacf, FLOOR_LEVEL);
            StaAbs(cpu, 0xcad2, Z_FRACTION);
            Bra(cpu, 0xcad5);
        }
    } else {
        LdaAbs(cpu, 0xcad7, SURFACE);
        StaAbsX(cpu, 0xcada, PLAYER_IMAGE);
    }
    LdaAbsX(cpu, 0xcadd, PLAYER_MIRROR);
    AddImm(cpu, 0xcae0, 4);
    StaAbs(cpu, 0xcae4, BALL_LAYER);
    LdaLong(cpu, 0xcae7, EFFECT_GRAVITY + 2 * NEEDLE);
    StaAbs(cpu, 0xcaeb, GRAVITY);
    StzAbs(cpu, 0xcaee, ABILITY_STEP);
    LdxAbs(cpu, 0xcaf1, LIVE_PLAYER);
    SetAbsX(cpu, 0xcaf4, PLAYER_POSE, POSE_NEEDLE);
    LdaImm(cpu, 0xcafa, 0x4e);
    return JmlBody(cpu, 0xcafd, KdcHleSoundEffectPlay);
}

/* $82:CB01: tornado: a hop and an even speed. ABILITY_STEP the direction held, ABILITY_TIME
 * frames that it still bounces off a wall with velocity ABILITY_PUSH_X/Y. */
static RecompReturn TornadoStart(CpuState *cpu) {
    LdaAbs(cpu, 0xcb01, AIRBORNE);
    if (!Bne(cpu, 0xcb04)) {
        SetAbs(cpu, 0xcb06, VELOCITY_Z, 0x280);
        SetAbs(cpu, 0xcb0c, AIRBORNE, 1);
    }
    LdaAbs(cpu, 0xcb12, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xcb15, AT(KdcHleCosine)));
    LdxImm(cpu, 0xcb19, TORNADO_SPEED);
    GUEST_CALL(JslGuest(cpu, 0xcb1c, AT(KdcHleBallFixedMultiply)));
    StaAbs(cpu, 0xcb20, VELOCITY_X);
    LdaAbs(cpu, 0xcb23, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xcb26, AT(KdcHleSine)));
    LdxImm(cpu, 0xcb2a, TORNADO_SPEED);
    GUEST_CALL(JslGuest(cpu, 0xcb2d, AT(KdcHleBallFixedMultiply)));
    StaAbs(cpu, 0xcb31, VELOCITY_Y);
    LdaLong(cpu, 0xcb34, EFFECT_GRAVITY + 2 * TORNADO);
    StaAbs(cpu, 0xcb38, GRAVITY);
    LdxAbs(cpu, 0xcb3b, LIVE_PLAYER);
    StzAbsX(cpu, 0xcb3e, PLAYER_MIRROR);
    StzAbs(cpu, 0xcb41, ABILITY_TIME);
    StzAbs(cpu, 0xcb44, ABILITY_STEP);
    SetAbs(cpu, 0xcb47, BALL_LAYER, 0xd);
    LdaImm(cpu, 0xcb4d, TASK_TORNADO_A);
    GUEST_CALL(JslGuest(cpu, 0xcb50, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0xcb54, LIVE_PLAYER);
    StaAbsY(cpu, 0xcb57, TASK_WORD_B);
    LdaImm(cpu, 0xcb5a, TASK_TORNADO_B);
    GUEST_CALL(JslGuest(cpu, 0xcb5d, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0xcb61, LIVE_PLAYER);
    StaAbsY(cpu, 0xcb64, TASK_WORD_B);
    LdxAbs(cpu, 0xcb67, LIVE_PLAYER);
    SetAbsX(cpu, 0xcb6a, PLAYER_POSE, POSE_TORNADO);
    LdaImm(cpu, 0xcb70, 0x70);
    return JmlBody(cpu, 0xcb73, KdcHleSoundEffectPlay);
}

/* $82:CB77: wheel: an even speed, less on a current. ABILITY_TIME frames of slowing down
 * after it left the ground, negative once it crashed, ABILITY_STEP: that jump has begun,
 * ABILITY_MODE: it has rolled. */
static RecompReturn WheelStart(CpuState *cpu) {
    LdxImm(cpu, 0xcb77, WHEEL_SPEED);
    GUEST_CALL(JsrBody(cpu, 0xcb7a, IsOnCurrent));
    if (!Bcc(cpu, 0xcb7d)) LdxImm(cpu, 0xcb7f, WHEEL_SPEED_CURRENT);
    StxAbs(cpu, 0xcb82, ABILITY_COUNT);
    GUEST_CALL(JsrBody(cpu, 0xcb85, WheelVelocity));
    LdaAbs(cpu, 0xcb88, AIRBORNE);
    if (!Beq(cpu, 0xcb8b)) {
        LdaImm(cpu, 0xcb8d, POSE_WHEEL_AIR);
        Bra(cpu, 0xcb90);
    } else {
        LdaAbs(cpu, 0xcb92, WHEEL_VELOCITY_X);
        StaAbs(cpu, 0xcb95, VELOCITY_X);
        LdaAbs(cpu, 0xcb98, WHEEL_VELOCITY_Y);
        StaAbs(cpu, 0xcb9b, VELOCITY_Y);
        StzAbs(cpu, 0xcb9e, VELOCITY_Z);
        LdaAbs(cpu, 0xcba1, FLOOR_KIND);
        CmpImm(cpu, 0xcba4, FLOOR_SAND);
        if (!Bne(cpu, 0xcba7)) {
            LdaImm(cpu, 0xcba9, TASK_SAND_CLOUD);
            GUEST_CALL(JslGuest(cpu, 0xcbac, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xcbb0, LIVE_PLAYER);
            StaAbsY(cpu, 0xcbb3, TASK_PLAYER);
        }
        LdaImm(cpu, 0xcbb6, POSE_WHEEL);
    }
    LdxAbs(cpu, 0xcbb9, LIVE_PLAYER);
    StaAbsX(cpu, 0xcbbc, PLAYER_POSE);
    StzAbs(cpu, 0xcbbf, ABILITY_MODE);
    StzAbs(cpu, 0xcbc2, ABILITY_PUSH_X);
    StzAbs(cpu, 0xcbc5, ABILITY_PUSH_Y);
    LdxAbs(cpu, 0xcbc8, LIVE_PLAYER);
    SetAbs(cpu, 0xcbcb, ABILITY_TIME, 3);
    LdaAbs(cpu, 0xcbd1, HEADING_HALF_STEP);
    StaAbsX(cpu, 0xcbd4, PLAYER_IMAGE);
    LdaLong(cpu, 0xcbd7, EFFECT_GRAVITY + 2 * WHEEL);
    StaAbs(cpu, 0xcbdb, GRAVITY);
    LdaAbs(cpu, 0xcbde, ON_ICE);
    StaAbs(cpu, 0xcbe1, ABILITY_PHASE);
    LdaImm(cpu, 0xcbe4, 0x78);
    return JmlBody(cpu, 0xcbe7, KdcHleSoundEffectPlay);
}

/* $82:CBEB: the velocity of a wheel at speed ABILITY_COUNT. */
static RecompReturn WheelVelocity(CpuState *cpu) {
    LdaAbs(cpu, 0xcbeb, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xcbee, AT(KdcHleCosine)));
    LdxAbs(cpu, 0xcbf2, ABILITY_COUNT);
    GUEST_CALL(JslGuest(cpu, 0xcbf5, AT(KdcHleBallFixedMultiply)));
    StaAbs(cpu, 0xcbf9, WHEEL_VELOCITY_X);
    LdaAbs(cpu, 0xcbfc, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xcbff, AT(KdcHleSine)));
    LdxAbs(cpu, 0xcc03, ABILITY_COUNT);
    GUEST_CALL(JslGuest(cpu, 0xcc06, AT(KdcHleBallFixedMultiply)));
    StaAbs(cpu, 0xcc0a, WHEEL_VELOCITY_Y);
    return Rts(cpu, 0xcc0d);
}

/* $82:CC0E: spark: only its surroundings change. The ball moves on as before. */
static RecompReturn SparkStart(CpuState *cpu) {
    SetAbs(cpu, 0xcc0e, BALL_LAYER, 0);
    LdaLong(cpu, 0xcc14, EFFECT_GRAVITY + 2 * SPARK);
    StaAbs(cpu, 0xcc18, GRAVITY);
    GUEST_CALL(CreateTask(cpu, 0xcc1b, TASK_SPARK_B));
    GUEST_CALL(CreateTask(cpu, 0xcc22, TASK_SPARK_C));
    GUEST_CALL(CreateTask(cpu, 0xcc29, TASK_SPARK_A));
    LdaAbs(cpu, 0xcc30, SPIN_X);
    OraAbs(cpu, 0xcc33, SPIN_Y);
    if (!Beq(cpu, 0xcc36)) {
        GUEST_CALL(JslBody(cpu, 0xcc38, RollingPose));
    }
    LdaImm(cpu, 0xcc3c, 0x59);
    return JmlBody(cpu, 0xcc3f, KdcHleSoundEffectPlay);
}

/* $82:CC43: hi-jump: launch the ball again at a loft of 65 degrees along its heading.
 * ABILITY_TIME: still going. */
static RecompReturn HiJumpStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0xcc43, SHOT_ROLLS);
    LdaAbs(cpu, 0xcc46, HEADING);
    StaAbs(cpu, 0xcc49, AIM_ANGLE);
    SetAbs(cpu, 0xcc4c, LOFT, 0x41);
    LdaImm(cpu, 0xcc52, 0x11a9);
    GUEST_CALL(JslGuest(cpu, 0xcc55, AT(KdcHleAimLaunchAt)));
    LdxAbs(cpu, 0xcc59, LIVE_PLAYER);
    LdaAbs(cpu, 0xcc5c, HEADING_HALF_STEP);
    StaAbsX(cpu, 0xcc5f, PLAYER_IMAGE);
    JSL_AWAY(0xcc62, HEADING_SIDE);
    LdxAbs(cpu, 0xcc66, LIVE_PLAYER);
    StaAbsX(cpu, 0xcc69, PLAYER_MIRROR);
    AddImm(cpu, 0xcc6c, 6);
    StaAbs(cpu, 0xcc70, BALL_LAYER);
    LdaLong(cpu, 0xcc73, EFFECT_GRAVITY + 2 * HI_JUMP);
    StaAbs(cpu, 0xcc77, GRAVITY);
    LdxAbs(cpu, 0xcc7a, LIVE_PLAYER);
    SetAbsX(cpu, 0xcc7d, PLAYER_POSE, POSE_HI_JUMP);
    SetAbs(cpu, 0xcc83, AIRBORNE, 1);
    StaAbs(cpu, 0xcc89, ABILITY_TIME);
    /* Six stars. */
    LdaImm(cpu, 0xcc8c, 0x14);
    do {
        Pha(cpu, 0xcc8f);
        LdaImm(cpu, 0xcc90, TASK_JUMP_STAR);
        GUEST_CALL(JslGuest(cpu, 0xcc93, AT(KdcHleTaskCreateWorld)));
        LdaAbs(cpu, 0xcc97, LIVE_PLAYER);
        StaAbsY(cpu, 0xcc9a, TASK_PLAYER);
        Pla(cpu, 0xcc9d);
        StaAbsY(cpu, 0xcc9e, TASK_WORD_B);
        SubImm(cpu, 0xcca1, 4);
    } while (Bpl(cpu, 0xcca5));
    LdaImm(cpu, 0xcca7, 0x1b);
    return JmlBody(cpu, 0xccaa, KdcHleSoundEffectPlay);
    }
}

/* $82:CCAE: freeze: the ball slides on, and the water around freezes; docs/special-floors.md. */
static RecompReturn FreezeStart(CpuState *cpu) {
    LdxAbs(cpu, 0xccae, LIVE_PLAYER);
    LdaAbs(cpu, 0xccb1, AIRBORNE);
    if (!Beq(cpu, 0xccb4)) {
        LdaImm(cpu, 0xccb6, 0);
        Bra(cpu, 0xccb9);
    } else {
        LdaAbs(cpu, 0xccbb, SURFACE);
    }
    StaAbsX(cpu, 0xccbe, PLAYER_IMAGE);
    LdaImm(cpu, 0xccc1, TASK_FREEZE_RAY);
    GUEST_CALL(JslGuest(cpu, 0xccc4, AT(KdcHleTaskCreateWorld)));
    SetAbs(cpu, 0xccc8, BALL_LAYER, 0xf);
    LdaLong(cpu, 0xccce, EFFECT_GRAVITY + 2 * FREEZE);
    StaAbs(cpu, 0xccd2, GRAVITY);
    LdxAbs(cpu, 0xccd5, LIVE_PLAYER);
    SetAbsX(cpu, 0xccd8, PLAYER_POSE, POSE_FREEZE);
    LdaImm(cpu, 0xccde, 0x14);
    return JmlBody(cpu, 0xcce1, KdcHleSoundEffectPlay);
}

/* $82:CCE5: UFO: straight flight at the same height, at least at walking pace. ABILITY_TIME
 * frames left, ABILITY_COUNT nearly as many, both counted down. */
static RecompReturn UfoStart(CpuState *cpu) {
    enum { SPEED = 0xb0 };
    GUEST_RESUMABLE {
    LdaLong(cpu, 0xcce5, EFFECT_GRAVITY + 2 * UFO);
    StaAbs(cpu, 0xcce9, GRAVITY);
    StzAbs(cpu, 0xccec, VELOCITY_Z);
    LdyAbs(cpu, 0xccef, LIVE_PLAYER);
    LdaAbs(cpu, 0xccf2, HEADING_HALF_STEP);
    LsrA(cpu, 0xccf5);
    StaAbsY(cpu, 0xccf6, PLAYER_MIRROR);
    Tax(cpu, 0xccf9);
    LdaLongX(cpu, 0xccfa, UFO_LAYERS);
    AndImm(cpu, 0xccfe, 0xff);
    StaAbs(cpu, 0xcd01, BALL_LAYER);
    SetAbsY(cpu, 0xcd04, PLAYER_POSE, POSE_UFO);
    StzAbs(cpu, 0xcd0a, ABILITY_MODE);
    SetAbsY(cpu, 0xcd0d, PLAYER_IMAGE, 0);
    GUEST_CALL(CreateTask(cpu, 0xcd13, TASK_UFO));
    SetAbsY(cpu, 0xcd1a, TASK_WORD_B, 0xffff);
    Phy(cpu, 0xcd20);
    GUEST_CALL(CreateTask(cpu, 0xcd21, TASK_UFO_LIGHT));
    SetAbs(cpu, 0xcd28, ABILITY_TIME, 0x267);
    SetAbs(cpu, 0xcd2e, ABILITY_COUNT, 0x258);
    /* The larger speed of the two axes. */
    LdaAbs(cpu, 0xcd34, VELOCITY_X);
    NegateIfMinus(cpu, 0xcd37);
    StaDp(cpu, 0xcd3d, SPEED);
    LdaAbs(cpu, 0xcd3f, VELOCITY_Y);
    NegateIfMinus(cpu, 0xcd42);
    CmpDp(cpu, 0xcd48, SPEED);
    if (!Bcs(cpu, 0xcd4a)) LdaDp(cpu, 0xcd4c, SPEED);
    CmpImm(cpu, 0xcd4e, UFO_ENOUGH_SPEED);
    if (!Bcs(cpu, 0xcd51)) {
        LdaAbs(cpu, 0xcd53, HEADING);
        GUEST_CALL(JslGuest(cpu, 0xcd56, AT(KdcHleCosine)));
        LdxImm(cpu, 0xcd5a, UFO_SPEED);
        GUEST_CALL(JslGuest(cpu, 0xcd5d, AT(KdcHleBallFixedMultiply)));
        StaAbs(cpu, 0xcd61, VELOCITY_X);
        LdaAbs(cpu, 0xcd64, HEADING);
        GUEST_CALL(JslGuest(cpu, 0xcd67, AT(KdcHleSine)));
        LdxImm(cpu, 0xcd6b, UFO_SPEED);
        GUEST_CALL(JslGuest(cpu, 0xcd6e, AT(KdcHleBallFixedMultiply)));
        StaAbs(cpu, 0xcd72, VELOCITY_Y);
    }
    LdaAbs(cpu, 0xcd75, AIRBORNE);
    if (!Bne(cpu, 0xcd78)) {
        /* From the ground it lifts off in three steps. */
        LdxAbs(cpu, 0xcd7a, LIVE_PLAYER);
        LdaAbs(cpu, 0xcd7d, SURFACE);
        StaAbsX(cpu, 0xcd80, PLAYER_IMAGE);
        LdaAbs(cpu, 0xcd83, BALL_LAYER);
        StaAbsX(cpu, 0xcd86, SPRITE_FRAME_A);
        IncAbsX(cpu, 0xcd89, SPRITE_Y_A);
        IncAbsX(cpu, 0xcd8c, SPRITE_Y_A);
        Phx(cpu, 0xcd8f);
        Phx(cpu, 0xcd90);
        LdaImm(cpu, 0xcd91, 8);
        JSL_AWAY(0xcd94, AT(WaitFrames));
        Plx(cpu, 0xcd98);
        DecAbsX(cpu, 0xcd99, SPRITE_Y_A);
        LdaImm(cpu, 0xcd9c, 8);
        JSL_AWAY(0xcd9f, AT(WaitFrames));
        Plx(cpu, 0xcda3);
        DecAbsX(cpu, 0xcda4, SPRITE_Y_A);
        LdaImm(cpu, 0xcda7, 8);
        JSL_AWAY(0xcdaa, AT(WaitFrames));
    }
    Plx(cpu, 0xcdae);
    StzAbsX(cpu, 0xcdaf, TASK_WORD_B);
    return Rtl(cpu, 0xcdb2);
    }
}

/* $82:CDBB: one frame of the ability in LAST_EFFECT. A ball that has just gone under water
 * loses its ability first. */
static RecompReturn AbilityUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0xcdbb, LAST_EFFECT);
    if (!Beq(cpu, 0xcdbe)) {
        CmpImm(cpu, 0xcdc0, BURNT);
        if (Bpl(cpu, 0xcdc3)) return Rtl(cpu, 0xcddd);
        /* It went under in this step. */
        LdxAbs(cpu, 0xcdc5, IN_WATER);
        if (!Beq(cpu, 0xcdc8)) {
            LdxAbs(cpu, 0xcdca, OLD_IN_WATER);
            if (!Bne(cpu, 0xcdcd)) {
                GUEST_CALL(JsrBody(cpu, 0xcdcf, AbilityDrowns));
                LdaAbs(cpu, 0xcdd2, LAST_EFFECT);
            }
        }
    }
    LdxAbs(cpu, 0xcdd5, AIRBORNE);
    if (!Bne(cpu, 0xcdd8)) {
        JmpAbs(cpu, 0xcdda);
        goto on_ground;
    }
    CmpImm(cpu, 0xcdde, ABILITY_COUNT_ALL);
    while (Bcs(cpu, 0xcde1)) {}
    AslA(cpu, 0xcde3);
    Tax(cpu, 0xcde4);
    return JmpTableAway(cpu, 0xcde5, AIR_ROUTINES);
on_ground:
    CmpImm(cpu, 0xd568, ABILITY_COUNT_ALL);
    while (Bcs(cpu, 0xd56b)) {}
    AslA(cpu, 0xd56d);
    Tax(cpu, 0xd56e);
    return JmpTableAway(cpu, 0xd56f, GROUND_ROUTINES);
}

/* $82:CDFF: no ability in the air: bounce control. A landing shows the ball rolling, unless an
 * ability runs. */
RecompReturn AirbornePlain(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xcdff, BounceControl));
    if (!Beq(cpu, 0xce02)) {
        GUEST_CALL(JsrBody(cpu, 0xce04, BounceChange));
    }
    LdaAbs(cpu, 0xce07, LANDED);
    if (!Beq(cpu, 0xce0a)) {
        LdaAbs(cpu, 0xce0c, ACTIVE_EFFECT);
        CmpImm(cpu, 0xce0f, STONE);
        if (!Bcc(cpu, 0xce12)) {
            CmpImm(cpu, 0xce14, ABILITY_COUNT_ALL);
            if (Bcc(cpu, 0xce17)) return Rtl(cpu, 0xce2a);
        }
        LdxAbs(cpu, 0xce19, LIVE_PLAYER);
        LdaAbsX(cpu, 0xce1c, PLAYER_POSE);
        CmpImm(cpu, 0xce1f, POSE_BOUNCING);
        if (!Beq(cpu, 0xce22)) SetAbsX(cpu, 0xce24, PLAYER_POSE, POSE_ROLLING);
    }
    return Rtl(cpu, 0xce2a);
}

/* $82:CE2B: landed: it stays where it is. A bounce pad throws it up once. */
static RecompReturn StoneFalls(CpuState *cpu) {
    LdaAbs(cpu, 0xce2b, LANDED);
    if (!Bne(cpu, 0xce2e)) return Rtl(cpu, 0xce30);
    LdxAbs(cpu, 0xce31, WAITING_PLAYER);
    StaAbsX(cpu, 0xce34, REACTION_LANDED);
    /* On a bounce pad. */
    LdaAbs(cpu, 0xce37, FLOOR_KIND);
    CmpImm(cpu, 0xce3a, FLOOR_PAD);
    if (!Bcc(cpu, 0xce3d)) {
        CmpImm(cpu, 0xce3f, FLOOR_PAD + 5);
        if (!Bcs(cpu, 0xce42)) {
            DecAbs(cpu, 0xce44, ABILITY_COUNT);
            if (!Bmi(cpu, 0xce47)) {
                SetAbs(cpu, 0xce49, VELOCITY_Z, 0x300);
                GUEST_CALL(PlaySound(cpu, 0xce4f, 0x1a));
                return Rtl(cpu, 0xce56);
            }
        }
    }
    KDC_HAPTIC(cpu, KDC_HAPTIC_ABILITY_STONE_SLAM);
    StzAbs(cpu, 0xce57, AIRBORNE);
    StzAbs(cpu, 0xce5a, VELOCITY_Z);
    LdaAbs(cpu, 0xce5d, FLOOR_LEVEL);
    StaAbs(cpu, 0xce60, Z_LEVEL);
    LdaAbs(cpu, 0xce63, FLOOR_FRACTION);
    StaAbs(cpu, 0xce66, Z_FRACTION);
    LdxAbs(cpu, 0xce69, LIVE_PLAYER);
    SetAbsX(cpu, 0xce6c, PLAYER_POSE, POSE_STONE);
    LdaAbs(cpu, 0xce72, SURFACE);
    StaAbsX(cpu, 0xce75, PLAYER_IMAGE);
    LdaAbs(cpu, 0xce78, FLOOR_KIND);
    CmpImm(cpu, 0xce7b, FLOOR_SPIKES);
    if (!Beq(cpu, 0xce7e)) {
        GUEST_CALL(PlaySound(cpu, 0xce80, 0x9));
        LdaImm(cpu, 0xce87, TASK_STONE_LANDS);
        GUEST_CALL(JslGuest(cpu, 0xce8a, AT(KdcHleTaskCreateWorld)));
        LdaAbs(cpu, 0xce8e, LIVE_PLAYER);
        StaAbsY(cpu, 0xce91, TASK_PLAYER);
    }
    JmpAbs(cpu, 0xce94);
    return StoneOnGround(cpu);
}

/* $82:CE97: sink at an even rate. Left and right steer. */
static RecompReturn ParasolFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xce97, ACTIVE_EFFECT);
    if (!Beq(cpu, 0xce9a)) {
        LdaAbs(cpu, 0xce9c, OLD_AIRBORNE);
        if (Bne(cpu, 0xce9f)) goto was_flying;
        GUEST_CALL(JsrBody(cpu, 0xcea1, ParasolOpenOrClose));
        if (Bcs(cpu, 0xcea4)) {
            JmpAbs(cpu, 0xceb1);
            return ParasolOnGround(cpu);
        }
    }
    return Rtl(cpu, 0xcea6);
was_flying:
    LdaAbs(cpu, 0xcea7, ABILITY_STEP);
    if (!Beq(cpu, 0xceaa)) {
        GUEST_CALL(JsrBody(cpu, 0xceac, ParasolOpenOrClose));
        if (!Bcc(cpu, 0xceaf)) {
            JmpAbs(cpu, 0xceb1);
            return ParasolOnGround(cpu);
        }
    }
    LdxAbs(cpu, 0xceb4, LIVE_PLAYER);
    LdaAbs(cpu, 0xceb7, HEADING_HALF_STEP);
    StaAbsX(cpu, 0xceba, PLAYER_IMAGE);
    StaAbsX(cpu, 0xcebd, PLAYER_MIRROR);
    LdaAbs(cpu, 0xcec0, LANDED);
    if (!Bne(cpu, 0xcec3)) {
        SetAbs(cpu, 0xcec5, ABILITY_PHASE, 1);
        /* Approach the even sinking speed from either side. */
        LdaAbs(cpu, 0xcecb, VELOCITY_Z);
        if (!Bpl(cpu, 0xcece)) {
            CmpImm(cpu, 0xced0, PARASOL_FALL);
            if (!Beq(cpu, 0xced3)) {
                if (Bpl(cpu, 0xced5)) goto slow_fall;
                SetAbs(cpu, 0xced7, VELOCITY_Z, PARASOL_FALL);
                Bra(cpu, 0xcedd);
            }
        } else {
        slow_fall:
            AddImm(cpu, 0xcedf, 0xffe8);
            StaAbs(cpu, 0xcee3, VELOCITY_Z);
        }
        LdaAbs(cpu, 0xcee6, HIT_WALL);
        if (Beq(cpu, 0xcee9)) goto steer;
        StzAbs(cpu, 0xceeb, VELOCITY_X);
        StzAbs(cpu, 0xceee, VELOCITY_Y);
        Bra(cpu, 0xcef1);
        goto steer;
    }
    StzAbs(cpu, 0xcef3, AIRBORNE);
    StzAbs(cpu, 0xcef6, VELOCITY_Z);
    SetAbs(cpu, 0xcef9, ABILITY_PHASE, 2);
    LdaLong(cpu, 0xceff, ROLLING_GRAVITY);
    StaAbs(cpu, 0xcf03, GRAVITY);
    GUEST_CALL(PlaySound(cpu, 0xcf06, 0x3b));
    LdaAbs(cpu, 0xcf0d, FLOOR_KIND);
    CmpImm(cpu, 0xcf10, FLOOR_SAND);
    if (!Bne(cpu, 0xcf13)) {
        LdaImm(cpu, 0xcf15, TASK_SAND_SPLASH);
        GUEST_CALL(JslGuest(cpu, 0xcf18, AT(KdcHleTaskCreateWorld)));
        LdaAbs(cpu, 0xcf1c, LIVE_PLAYER);
        StaAbsY(cpu, 0xcf1f, TASK_PLAYER);
    }
    return Rtl(cpu, 0xcf22);

steer:
    /* Two degrees per frame. */
    LdaAbs(cpu, 0xcf23, PAD_HELD);
    AndImm(cpu, 0xcf26, BUTTON_LEFT | BUTTON_RIGHT);
    if (Beq(cpu, 0xcf29)) return Rtl(cpu, 0xcf22);
    LdxImm(cpu, 0xcf2b, 0xfffe);
    AndImm(cpu, 0xcf2e, BUTTON_RIGHT);
    if (!Bne(cpu, 0xcf31)) LdxImm(cpu, 0xcf33, 2);
    Txa(cpu, 0xcf36);
    return JmlBody(cpu, 0xcf37, KdcHleObstacleVelocityRotate);
}

/* $82:CF3B: carry clear: the ground is far enough below, and the parasol opens. Over an air
 * vent or no floor at all it always does. */
static RecompReturn ParasolOpenOrClose(CpuState *cpu) {
    enum { ABOVE_FLOOR = 0xb0 };
    LdaAbs(cpu, 0xcf3b, FLOOR_LEVEL);
    OraAbs(cpu, 0xcf3e, FLOOR_FRACTION);
    if (!Beq(cpu, 0xcf41)) {
        LdaAbs(cpu, 0xcf43, FLOOR_KIND);
        CmpImm(cpu, 0xcf46, FLOOR_VENT);
        if (!Beq(cpu, 0xcf49)) {
            CmpImm(cpu, 0xcf4b, FLOOR_VENT + 1);
            if (!Beq(cpu, 0xcf4e)) {
                LdaAbs(cpu, 0xcf50, Z_FRACTION);
                SubAbs(cpu, 0xcf53, FLOOR_FRACTION);
                StaDp(cpu, 0xcf57, ABOVE_FLOOR);
                LdaAbs(cpu, 0xcf59, Z_LEVEL);
                SbcAbs(cpu, 0xcf5c, FLOOR_LEVEL);
                if (Bmi(cpu, 0xcf5f)) goto too_low;
                if (!Bne(cpu, 0xcf61)) {
                    LdaDp(cpu, 0xcf63, ABOVE_FLOOR);
                    CmpImm(cpu, 0xcf65, FLOOR_STEP);
                    if (Bcc(cpu, 0xcf68)) goto too_low;
                }
            }
        }
    }
    GUEST_CALL(JsrBody(cpu, 0xcf6a, SpeedHalve));
    StzAbs(cpu, 0xcf6d, VELOCITY_Z);
    LdaLong(cpu, 0xcf70, EFFECT_GRAVITY + 2 * PARASOL);
    StaAbs(cpu, 0xcf74, GRAVITY);
    StzAbs(cpu, 0xcf77, ABILITY_STEP);
    SetAbs(cpu, 0xcf7a, ABILITY_TIME, 1);
    Clc(cpu, 0xcf80);
    return Rts(cpu, 0xcf81);
too_low:
    SetAbs(cpu, 0xcf82, ABILITY_STEP, 1);
    LdaLong(cpu, 0xcf88, EFFECT_GRAVITY);
    StaAbs(cpu, 0xcf8c, GRAVITY);
    Sec(cpu, 0xcf8f);
    return Rts(cpu, 0xcf90);
}

/* $82:CF91: without the effect as an ordinary ball. */
static RecompReturn FireballFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xcf91, ACTIVE_EFFECT);
    if (Bne(cpu, 0xcf94)) return FireballRuns(cpu);
    JmpAbs(cpu, 0xcf96);
    return AirbornePlain(cpu);
}

/* $82:CF99: a wall or special floor stops it with a hop. Otherwise it slows down in the end. */
static RecompReturn FireballRuns(CpuState *cpu) {
    LdaAbs(cpu, 0xcf99, HIT_WALL);
    OraAbs(cpu, 0xcf9c, HIT_EDGE);
    OraAbs(cpu, 0xcf9f, SPECIAL_FLOOR_EVENT);
    if (!Beq(cpu, 0xcfa2)) {
        GUEST_CALL(PlaySound(cpu, 0xcfa4, 0xe));
        SetAbs(cpu, 0xcfab, VELOCITY_Z, 0x100);
        SetAbs(cpu, 0xcfb1, AIRBORNE, 1);
        Bra(cpu, 0xcfb7);
    } else {
        LdaAbs(cpu, 0xcfb9, ABILITY_TIME);
        if (!Beq(cpu, 0xcfbc)) {
            DecAbs(cpu, 0xcfbe, ABILITY_TIME);
            LdxAbs(cpu, 0xcfc1, LIVE_PLAYER);
            LdaAbs(cpu, 0xcfc4, HEADING_HALF_STEP);
            StaAbsX(cpu, 0xcfc7, PLAYER_IMAGE);
            LdaAbs(cpu, 0xcfca, LANDED);
            if (Beq(cpu, 0xcfcd)) return Rtl(cpu, 0xd02f);
            StzAbs(cpu, 0xcfcf, AIRBORNE);
            LdaAbs(cpu, 0xcfd2, FLOOR_FRACTION);
            StaAbs(cpu, 0xcfd5, Z_FRACTION);
            LdaAbs(cpu, 0xcfd8, FLOOR_LEVEL);
            StaAbs(cpu, 0xcfdb, Z_LEVEL);
            Bra(cpu, 0xcfde);
            return Rtl(cpu, 0xd02f);
        }
        /* The end of the run: slow down. */
        LdaAbs(cpu, 0xcfe0, VELOCITY_X);
        AddAbs(cpu, 0xcfe3, ABILITY_PUSH_X);
        StaAbs(cpu, 0xcfe7, VELOCITY_X);
        LdaAbs(cpu, 0xcfea, VELOCITY_Y);
        AddAbs(cpu, 0xcfed, ABILITY_PUSH_Y);
        StaAbs(cpu, 0xcff1, VELOCITY_Y);
        DecAbs(cpu, 0xcff4, ABILITY_COUNT);
        if (Bne(cpu, 0xcff7)) return Rtl(cpu, 0xd02f);
    }
    /* An ordinary ball again. */
    LdaLong(cpu, 0xcff9, ROLLING_GRAVITY);
    StaAbs(cpu, 0xcffd, GRAVITY);
    SetAbs(cpu, 0xd000, ACTIVE_EFFECT, NO_EFFECT);
    SetAbs(cpu, 0xd006, BALL_LAYER, 0);
    LdxAbs(cpu, 0xd00c, LIVE_PLAYER);
    SetAbsX(cpu, 0xd00f, PLAYER_POSE, POSE_ROLLING);
    GUEST_CALL(CreateTask(cpu, 0xd015, TASK_COOL_DOWN));
    LdaAbs(cpu, 0xd01c, LIVE_PLAYER);
    StaAbsY(cpu, 0xd01f, TASK_WORD_B);
    LdaImm(cpu, 0xd022, TASK_LANDING_PUFF);
    GUEST_CALL(JslGuest(cpu, 0xd025, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0xd029, LIVE_PLAYER);
    StaAbsY(cpu, 0xd02c, TASK_PLAYER);
    return Rtl(cpu, 0xd02f);
}

/* $82:D030: landed: it sticks. */
static RecompReturn NeedleFalls(CpuState *cpu) {
    LdaAbs(cpu, 0xd030, LANDED);
    if (!Bne(cpu, 0xd033)) return Rtl(cpu, 0xd035);
    LdxAbs(cpu, 0xd036, LIVE_PLAYER);
    LdaAbs(cpu, 0xd039, SURFACE);
    StaAbsX(cpu, 0xd03c, PLAYER_IMAGE);
    StzAbs(cpu, 0xd03f, AIRBORNE);
    GUEST_CALL(PlaySound(cpu, 0xd042, 0x3c));
    JmpAbs(cpu, 0xd049);
    return NeedleOnGround(cpu);
}

/* $82:D04C: landed: it goes on along the ground. */
static RecompReturn TornadoFlies(CpuState *cpu) {
    KDC_HAPTIC(cpu, KDC_HAPTIC_ABILITY_TORNADO_TICK);
    LdaAbs(cpu, 0xd04c, LANDED);
    if (!Beq(cpu, 0xd04f)) {
        StzAbs(cpu, 0xd051, AIRBORNE);
        StzAbs(cpu, 0xd054, VELOCITY_Z);
    }
    JmpAbs(cpu, 0xd057);
    return TornadoOnGround(cpu);
}

/* $82:D05A: a wheel in the air loses speed at first, and takes it up again where it lands. */
static RecompReturn WheelFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xd05a, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xd05d)) {
        JmpAbs(cpu, 0xd05f);
        return AirbornePlain(cpu);
    }
    LdaAbs(cpu, 0xd062, ABILITY_TIME);
    if (!Bpl(cpu, 0xd065)) {
        LdaAbs(cpu, 0xd067, ABILITY_STEP);
        if (!Bne(cpu, 0xd06a)) {
            JmpAbs(cpu, 0xd06c);
            return WheelCrashes(cpu);
        }
        JmpAbs(cpu, 0xd06f);
        return WheelEnds(cpu);
    }
    /* A special floor, wall or edge: the crash begins. */
    LdaAbs(cpu, 0xd072, SPECIAL_FLOOR_EVENT);
    if (!Bne(cpu, 0xd075)) {
        LdaAbs(cpu, 0xd077, HIT_WALL);
        OraAbs(cpu, 0xd07a, HIT_EDGE);
        if (Beq(cpu, 0xd07d)) goto flies_on;
    }
    SetAbs(cpu, 0xd07f, ABILITY_TIME, 0xffff);
    StzAbs(cpu, 0xd085, ABILITY_STEP);
    StzAbs(cpu, 0xd088, VELOCITY_Y);
    StzAbs(cpu, 0xd08b, VELOCITY_X);
    Bra(cpu, 0xd08e);
    return WheelTurnImage(cpu);
flies_on:
    /* The first step in the air. */
    LdaAbs(cpu, 0xd090, ABILITY_MODE);
    if (!Beq(cpu, 0xd093)) {
        LdxAbs(cpu, 0xd095, LIVE_PLAYER);
        SetAbsX(cpu, 0xd098, PLAYER_POSE, POSE_WHEEL_AIR);
        StzAbs(cpu, 0xd09e, ABILITY_MODE);
        GUEST_CALL(JsrBody(cpu, 0xd0a1, WheelDrag));
    }
    LdaAbs(cpu, 0xd0a4, LANDED);
    if (Beq(cpu, 0xd0a7)) {
        LdaAbs(cpu, 0xd0e8, AIRBORNE);
        if (!Bne(cpu, 0xd0eb)) {
            Bra(cpu, 0xd0ed);
            goto rolls;
        }
        /* It loses speed for the first frames. */
        LdaAbs(cpu, 0xd0ef, ABILITY_TIME);
        if (!Beq(cpu, 0xd0f2)) {
            LdaAbs(cpu, 0xd0f4, ABILITY_PUSH_X);
            AddAbs(cpu, 0xd0f7, VELOCITY_X);
            StaAbs(cpu, 0xd0fb, VELOCITY_X);
            LdaAbs(cpu, 0xd0fe, ABILITY_PUSH_Y);
            AddAbs(cpu, 0xd101, VELOCITY_Y);
            StaAbs(cpu, 0xd105, VELOCITY_Y);
            DecAbs(cpu, 0xd108, ABILITY_TIME);
        }
        return WheelTurnImage(cpu);
    }
    SetAbs(cpu, 0xd0a9, ABILITY_TIME, 3);
rolls:
    LdaAbs(cpu, 0xd0af, WATER_FROZEN);
    if (!Bne(cpu, 0xd0b2)) {
        LdaAbs(cpu, 0xd0b4, ON_ICE);
        if (Beq(cpu, 0xd0b7)) goto off_ice;
        LdaImm(cpu, 0xd0b9, TASK_ICE_LANDING);
        GUEST_CALL(JslGuest(cpu, 0xd0bc, AT(KdcHleTaskCreateWorld)));
        LdaAbs(cpu, 0xd0c0, LIVE_PLAYER);
        StaAbsY(cpu, 0xd0c3, TASK_WORD_B);
        LdxImm(cpu, 0xd0c6, WHEEL_SPEED);
        Bra(cpu, 0xd0c9);
    } else {
    off_ice:
        LdxImm(cpu, 0xd0cb, WHEEL_SPEED);
        GUEST_CALL(JsrBody(cpu, 0xd0ce, IsOnCurrent));
        if (!Bcc(cpu, 0xd0d1)) LdxImm(cpu, 0xd0d3, WHEEL_SPEED_CURRENT);
    }
    Txa(cpu, 0xd0d6);
    GUEST_CALL(JsrBody(cpu, 0xd0d7, WheelSetSpeed));
    LdaAbs(cpu, 0xd0da, WHEEL_VELOCITY_X);
    StaAbs(cpu, 0xd0dd, VELOCITY_X);
    LdaAbs(cpu, 0xd0e0, WHEEL_VELOCITY_Y);
    StaAbs(cpu, 0xd0e3, VELOCITY_Y);
    Bra(cpu, 0xd0e6);
    return WheelTurnImage(cpu);
}

/* $82:D115: thrown up by the obstacle that it hit. */
static RecompReturn WheelCrashes(CpuState *cpu) {
    SetAbs(cpu, 0xd115, VELOCITY_Z, 0xa00);
    SetAbs(cpu, 0xd11b, AIRBORNE, 1);
    LdxAbs(cpu, 0xd121, LIVE_PLAYER);
    SetAbsX(cpu, 0xd124, PLAYER_POSE, POSE_WHEEL_CRASH);
    LdaLong(cpu, 0xd12a, ROLLING_GRAVITY);
    StaAbs(cpu, 0xd12e, GRAVITY);
    IncAbs(cpu, 0xd131, ABILITY_STEP);
    Bra(cpu, 0xd134);
    return WheelTurnImage(cpu);
}

/* $82:D136: landed after the crash: an ordinary ball again. */
static RecompReturn WheelEnds(CpuState *cpu) {
    LdaAbs(cpu, 0xd136, LANDED);
    if (Beq(cpu, 0xd139)) return WheelTurnImage(cpu);
    SetAbs(cpu, 0xd13b, ACTIVE_EFFECT, NO_EFFECT);
    LdxAbs(cpu, 0xd141, LIVE_PLAYER);
    SetAbsX(cpu, 0xd144, PLAYER_POSE, POSE_ROLLING);
    SetAbs(cpu, 0xd14a, BALL_LAYER, 0);
    Bra(cpu, 0xd150);
    return WheelTurnImage(cpu);
}

/* $82:D152: ABILITY_PUSH_X/Y = what the air takes from a wheel each frame, 200/256 along its
 * heading. */
static RecompReturn WheelDrag(CpuState *cpu) {
    LdaAbs(cpu, 0xd152, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xd155, AT(KdcHleCosine)));
    LdxImm(cpu, 0xd159, 0xc8);
    GUEST_CALL(JslGuest(cpu, 0xd15c, AT(KdcHleBallFixedMultiply)));
    NegateA(cpu, 0xd160);
    StaAbs(cpu, 0xd164, ABILITY_PUSH_X);
    LdaAbs(cpu, 0xd167, HEADING);
    GUEST_CALL(JslGuest(cpu, 0xd16a, AT(KdcHleSine)));
    LdxImm(cpu, 0xd16e, 0xc8);
    GUEST_CALL(JslGuest(cpu, 0xd171, AT(KdcHleBallFixedMultiply)));
    NegateA(cpu, 0xd175);
    StaAbs(cpu, 0xd179, ABILITY_PUSH_Y);
    return Rts(cpu, 0xd17c);
}

/* $82:D17D: change the speed when a wheel enters or leaves a current. */
static RecompReturn WheelOnCurrent(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xd17d, IsOnCurrent));
    if (!Bcc(cpu, 0xd180)) {
        GUEST_CALL(JsrBody(cpu, 0xd182, WasOnCurrent));
        if (Bcs(cpu, 0xd185)) return WheelKeepSpeed(cpu);
        LdaImm(cpu, 0xd187, WHEEL_SPEED_CURRENT);
        Bra(cpu, 0xd18a);
        return WheelSetSpeed(cpu);
    }
    GUEST_CALL(JsrBody(cpu, 0xd18c, WasOnCurrent));
    if (Bcc(cpu, 0xd18f)) return WheelKeepSpeed(cpu);
    SetAbs(cpu, 0xd191, ABILITY_COUNT, WHEEL_SPEED);
    return WheelSetSpeed(cpu);
}

/* $82:D197: A = the new speed. */
static RecompReturn WheelSetSpeed(CpuState *cpu) {
    StaAbs(cpu, 0xd197, ABILITY_COUNT);
    GUEST_CALL(JsrBody(cpu, 0xd19a, WheelVelocity));
    LdaAbs(cpu, 0xd19d, WHEEL_VELOCITY_X);
    StaAbs(cpu, 0xd1a0, VELOCITY_X);
    LdaAbs(cpu, 0xd1a3, WHEEL_VELOCITY_Y);
    StaAbs(cpu, 0xd1a6, VELOCITY_Y);
    return WheelKeepSpeed(cpu);
}

/* $82:D1A9: nothing. */
static RecompReturn WheelKeepSpeed(CpuState *cpu) {
    return Rts(cpu, 0xd1a9);
}

/* $82:D1AA: landed: show it rolling. */
static RecompReturn SparkFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xd1aa, LANDED);
    if (!Beq(cpu, 0xd1ad)) {
        LdxAbs(cpu, 0xd1af, LIVE_PLAYER);
        SetAbsX(cpu, 0xd1b2, PLAYER_POSE, POSE_ROLLING);
    }
    return Rtl(cpu, 0xd1b8);
}

/* $82:D1B9: near the top of the jump the picture changes. A wall or special floor ends it. */
static RecompReturn HiJumpFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xd1b9, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xd1bc)) {
        JmpAbs(cpu, 0xd1be);
        return AirbornePlain(cpu);
    }
    LdaAbs(cpu, 0xd1c1, SPECIAL_FLOOR_EVENT);
    OraAbs(cpu, 0xd1c4, HIT_WALL);
    if (!Beq(cpu, 0xd1c7)) StzAbs(cpu, 0xd1c9, ABILITY_TIME);
    LdaAbs(cpu, 0xd1cc, ABILITY_TIME);
    if (!Bne(cpu, 0xd1cf)) {
        SetAbs(cpu, 0xd1d1, ACTIVE_EFFECT, NO_EFFECT);
        SetAbs(cpu, 0xd1d7, BALL_LAYER, 0);
        LdxAbs(cpu, 0xd1dd, LIVE_PLAYER);
        SetAbsX(cpu, 0xd1e0, PLAYER_POSE, POSE_ROLLING);
        Bra(cpu, 0xd1e6);
    } else {
        LdaAbs(cpu, 0xd1e8, VELOCITY_Z);
        if (!Bmi(cpu, 0xd1eb)) {
            CmpImm(cpu, 0xd1ed, 0x200);
            if (!Bcs(cpu, 0xd1f0)) {
                LdxAbs(cpu, 0xd1f2, LIVE_PLAYER);
                SetAbsX(cpu, 0xd1f5, PLAYER_POSE, POSE_HI_JUMP_FALLS);
            }
        }
    }
    return Rtl(cpu, 0xd1fb);
}

/* $82:D1FC: landed: slide on. */
static RecompReturn FreezeFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xd1fc, LANDED);
    if (!Beq(cpu, 0xd1ff)) {
        StzAbs(cpu, 0xd201, VELOCITY_Z);
        StzAbs(cpu, 0xd204, AIRBORNE);
    }
    return Rtl(cpu, 0xd207);
}

/* $82:D208: keep level. The floor may rise to it: then it glides along the ground. Time, B, a
 * wall, a ball or a special floor end the flight. */
static RecompReturn UfoFlies(CpuState *cpu) {
    enum { ABOVE_FLOOR = 0xb0 };
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xd208, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xd20b)) {
        JmpAbs(cpu, 0xd20d);
        return JumpAway(cpu, AT(AirbornePlain));
    }
    LdaAbs(cpu, 0xd210, SINKING);
    CmpImm(cpu, 0xd213, 2);
    if (!Bne(cpu, 0xd216)) {
        JmpAbs(cpu, 0xd218);
        return AbilityEnds(cpu);
    }
    LdxAbs(cpu, 0xd21b, LIVE_PLAYER);
    LdaAbs(cpu, 0xd21e, HEADING_HALF_STEP);
    LsrA(cpu, 0xd221);
    StaAbsX(cpu, 0xd222, PLAYER_MIRROR);
    LdaAbs(cpu, 0xd225, ABILITY_MODE);
    if (!Beq(cpu, 0xd228)) {
        CmpImm(cpu, 0xd22a, 1);
        if (!Beq(cpu, 0xd22d)) {
            JmpAbs(cpu, 0xd22f);
            goto falls;
        }
        JmpAbs(cpu, 0xd232);
        goto leaves;
    }
    StzAbs(cpu, 0xd23b, VELOCITY_Z);
    LdaAbs(cpu, 0xd23e, OLD_AIRBORNE);
    if (Bne(cpu, 0xd241)) goto in_the_air;
    LdaAbs(cpu, 0xd243, FLOOR_LEVEL);
    OraAbs(cpu, 0xd246, FLOOR_FRACTION);
    if (Beq(cpu, 0xd249)) goto in_the_air;
    LdaAbs(cpu, 0xd24b, Z_FRACTION);
    SubAbs(cpu, 0xd24e, FLOOR_FRACTION);
    StaDp(cpu, 0xd252, ABOVE_FLOOR);
    LdaAbs(cpu, 0xd254, Z_LEVEL);
    SbcAbs(cpu, 0xd257, FLOOR_FRACTION);
    if (!Bmi(cpu, 0xd25a)) {
        if (Bne(cpu, 0xd25c)) goto in_the_air;
        LdaDp(cpu, 0xd25e, ABOVE_FLOOR);
        CmpImm(cpu, 0xd260, FLOOR_STEP);
        if (!Bcc(cpu, 0xd263)) goto in_the_air;
    }
    /* Less than a level above the floor: along the ground. */
    StzAbs(cpu, 0xd235, AIRBORNE);
    JmpAbs(cpu, 0xd238);
    return UfoOnGround(cpu);

in_the_air:
    /* The floor under the UFO changed its level. */
    LdaAbs(cpu, 0xd265, ELEVATION);
    CmpAbs(cpu, 0xd268, OLD_ELEVATION);
    if (!Beq(cpu, 0xd26b)) {
        LdaAbs(cpu, 0xd26d, SHAPE);
        CmpImm(cpu, 0xd270, 4);
        if (!Bcc(cpu, 0xd273)) {
            CmpImm(cpu, 0xd275, 0xc);
            if (Bcs(cpu, 0xd278)) goto compare_height;
            JSR_AWAY(0xd27a, AT(SlopeAheadTest));
            if (Bne(cpu, 0xd27d)) goto still_above;
            JmpAbs(cpu, 0xd27f);
        } else {
        compare_height:
            LdaAbs(cpu, 0xd282, Z_LEVEL);
            CmpAbs(cpu, 0xd285, FLOOR_LEVEL);
            if (Bne(cpu, 0xd288)) goto still_above;
            LdaAbs(cpu, 0xd28a, Z_FRACTION);
            CmpAbs(cpu, 0xd28d, FLOOR_FRACTION);
            if (Bne(cpu, 0xd290)) goto still_above;
            JmpAbs(cpu, 0xd292);
        }
    } else {
    still_above:
        LdaAbs(cpu, 0xd295, OLD_AIRBORNE);
        if (!Bne(cpu, 0xd298)) {
            LdaAbs(cpu, 0xd29a, Z_FRACTION);
            SubAbs(cpu, 0xd29d, FLOOR_FRACTION);
            StaDp(cpu, 0xd2a1, ABOVE_FLOOR);
            LdaAbs(cpu, 0xd2a3, Z_LEVEL);
            SbcAbs(cpu, 0xd2a6, FLOOR_LEVEL);
            if (!Bne(cpu, 0xd2a9)) {
                LdaDp(cpu, 0xd2ab, ABOVE_FLOOR);
                CmpImm(cpu, 0xd2ad, FLOOR_STEP / 2);
                if (Bcs(cpu, 0xd2b0)) goto edge_test;
                LdaAbs(cpu, 0xd2b2, HEIGHT_CHANGE);
                if (Beq(cpu, 0xd2b5)) return UfoTouchesGround(cpu);
                Bra(cpu, 0xd2b7);
            } else {
            edge_test:
                /* From a slope onto flat ground. */
                LdaAbs(cpu, 0xd2b9, SHAPE);
                if (!Bne(cpu, 0xd2bc)) {
                    LdaAbs(cpu, 0xd2be, OLD_SHAPE);
                    CmpImm(cpu, 0xd2c1, 2);
                    if (!Bcc(cpu, 0xd2c4)) {
                        CmpImm(cpu, 0xd2c6, 0x10);
                        if (!Bcs(cpu, 0xd2c9)) {
                            GUEST_CALL(JsrBody(cpu, 0xd2cb, UfoOverEdge));
                        }
                    }
                }
            }
        }
        GUEST_CALL(JsrBody(cpu, 0xd2ce, UfoEndTest));
        if (!Bne(cpu, 0xd2d1)) {
            LdaAbs(cpu, 0xd2d3, LANDED);
            if (Bne(cpu, 0xd2d6)) return UfoTouchesGround(cpu);
            LdxAbs(cpu, 0xd2d8, LIVE_PLAYER);
            StzAbsX(cpu, 0xd2db, PLAYER_IMAGE);
            GUEST_CALL(JsrBody(cpu, 0xd2de, EndUfoFlightOnB));
            if (Beq(cpu, 0xd2e1)) return Rtl(cpu, 0xd32b);
            /* B: it leaves the ball behind. */
            SetAbs(cpu, 0xd2e3, ABILITY_MODE, UFO_LEAVES);
            SetAbs(cpu, 0xd2e9, ABILITY_TIME, 0x3c);
            LdyImm(cpu, 0xd2ef, UFO_LEAVES_FALL);
            LdaImm(cpu, 0xd2f2, POSE_UFO_LEAVES);
            Bra(cpu, 0xd2f5);
        } else {
            CmpImm(cpu, 0xd2f7, 2);
            if (!Beq(cpu, 0xd2fa)) {
                LdxAbs(cpu, 0xd2fc, LIVE_PLAYER);
                SetAbsX(cpu, 0xd2ff, PLAYER_IMAGE, 9);
            }
            /* It crashes. An edge does not change the picture. */
            SetAbs(cpu, 0xd305, ABILITY_MODE, UFO_CRASHES);
            SetAbs(cpu, 0xd30b, ABILITY_TIME, 0xc);
            LdyImm(cpu, 0xd311, UFO_CRASH_FALL);
            LdaImm(cpu, 0xd314, POSE_UFO_CRASH);
        }
        LdxAbs(cpu, 0xd317, LIVE_PLAYER);
        StaAbsX(cpu, 0xd31a, PLAYER_POSE);
        StyAbs(cpu, 0xd31d, VELOCITY_Z);
        StzAbs(cpu, 0xd320, VELOCITY_X);
        StzAbs(cpu, 0xd323, VELOCITY_Y);
        Bra(cpu, 0xd326);
        return Rtl(cpu, 0xd32b);
    }
    return UfoTouchesGround(cpu);

leaves:
    /* It has left: over flat ground it still hovers for a moment. */
    LdaAbs(cpu, 0xd32c, SHAPE);
    if (!Bne(cpu, 0xd32f)) {
        LdaAbs(cpu, 0xd331, FELL_OUT);
        AndImm(cpu, 0xd334, 1);
        if (!Bne(cpu, 0xd337)) {
            DecAbs(cpu, 0xd339, ABILITY_TIME);
            if (Bne(cpu, 0xd33c)) goto falls;
        }
        IncAbs(cpu, 0xd33e, ABILITY_MODE);
        SetAbs(cpu, 0xd341, VELOCITY_Z, UFO_CRASH_FALL);
        LdaImm(cpu, 0xd347, POSE_UFO_CRASH);
        LdxAbs(cpu, 0xd34a, LIVE_PLAYER);
        StaAbsX(cpu, 0xd34d, PLAYER_POSE);
        SetAbsX(cpu, 0xd350, PLAYER_IMAGE, 9);
        JmpAbs(cpu, 0xd356);
        return Rtl(cpu, 0xd387);
    }

falls:
    /* Falling. The ball may touch the other one or a special floor. */
    LdaAbs(cpu, 0xd359, OLD_AIRBORNE);
    if (!Bne(cpu, 0xd35c)) {
        LdxAbs(cpu, 0xd35e, TURN_PLAYER);
        SetAbs(cpu, 0xd361, VELOCITY_Z, UFO_LEAVES_FALL);
    }
    LdaAbs(cpu, 0xd367, BALL_CONTACT);
    if (!Beq(cpu, 0xd36a)) {
        GUEST_CALL(JsrBody(cpu, 0xd36c, UfoEnds));
        return Rtl(cpu, 0xd36f);
    }
    LdaAbs(cpu, 0xd370, SPECIAL_FLOOR_EVENT);
    if (!Beq(cpu, 0xd373)) {
        GUEST_CALL(JsrBody(cpu, 0xd375, UfoOnFloorEvent));
        Tay(cpu, 0xd378);
        if (Beq(cpu, 0xd379)) return Rtl(cpu, 0xd387);
        GUEST_CALL(JsrBody(cpu, 0xd37b, UfoThrownUp));
        return Rtl(cpu, 0xd37e);
    }
    LdaAbs(cpu, 0xd37f, LANDED);
    if (!Beq(cpu, 0xd382)) StzAbs(cpu, 0xd384, AIRBORNE);
    return Rtl(cpu, 0xd387);
    }
}

/* $82:D388: over the edge of a slope onto flat ground: rise by a bit, or to the level of the
 * edge. */
static RecompReturn UfoOverEdge(CpuState *cpu) {
    LdaAbs(cpu, 0xd388, OLD_SHAPE);
    SubImm(cpu, 0xd38b, 2);
    AslA(cpu, 0xd38f);
    AslA(cpu, 0xd390);
    AddAbs(cpu, 0xd391, OLD_ORIENTATION);
    Tax(cpu, 0xd395);
    LdaLongX(cpu, 0xd396, SLOPE_EDGES);
    AndImm(cpu, 0xd39a, 0xff);
    if (!Beq(cpu, 0xd39d)) {
        CmpImm(cpu, 0xd39f, 0xff);
        if (Beq(cpu, 0xd3a2)) goto rise_a_bit;
        LdaAbs(cpu, 0xd3a4, OLD_ELEVATION);
        IncA(cpu, 0xd3a7);
        LdaWordTable(cpu, 0xd3a8, ELEVATION_FRACTIONS);
        StaAbs(cpu, 0xd3ae, Z_FRACTION);
        LdaLongX(cpu, 0xd3b1, ELEVATION_LEVELS);
        StaAbs(cpu, 0xd3b5, Z_LEVEL);
    }
    return Rts(cpu, 0xd3b8);
rise_a_bit:
    LdaImm(cpu, 0xd3b9, 0x200);
    AddAbs(cpu, 0xd3bc, Z_FRACTION);
    StaAbs(cpu, 0xd3c0, Z_FRACTION);
    LdaImm(cpu, 0xd3c3, 0);
    AdcAbs(cpu, 0xd3c6, Z_LEVEL);
    StaAbs(cpu, 0xd3c9, Z_LEVEL);
    return Rts(cpu, 0xd3cc);
}

/* $82:D405: A = 0: on a slope of shape 4 to 11 the UFO comes close to the ground, if it flies
 * along the high side. */
static RecompReturn SlopeAheadTest(CpuState *cpu) {
    LdyImm(cpu, 0xd405, 0);
    LdaAbs(cpu, 0xd408, SHAPE);
    SubImm(cpu, 0xd40b, 4);
    CmpImm(cpu, 0xd40f, 8);
    while (Bcs(cpu, 0xd412)) {}
    AslA(cpu, 0xd414);
    Tax(cpu, 0xd415);
    return JmpTableAway(cpu, 0xd416, SLOPE_AHEAD_ROUTINES);
}

/* $82:D429: high at side 2. */
static RecompReturn SlopeHigh2(CpuState *cpu) {
    LdaAbs(cpu, 0xd429, ORIENTATION);
    CmpImm(cpu, 0xd42c, 2);
    if (Beq(cpu, 0xd42f)) return UfoHeightTest(cpu);
    Bra(cpu, 0xd431);
    return UfoIsHigh(cpu);
}

/* $82:D433: high at side 3. */
static RecompReturn SlopeHigh3(CpuState *cpu) {
    LdaAbs(cpu, 0xd433, ORIENTATION);
    CmpImm(cpu, 0xd436, 3);
    if (Beq(cpu, 0xd439)) return UfoHeightTest(cpu);
    Bra(cpu, 0xd43b);
    return UfoIsHigh(cpu);
}

/* $82:D43D: high at side 0. */
static RecompReturn SlopeHigh0(CpuState *cpu) {
    LdaAbs(cpu, 0xd43d, ORIENTATION);
    if (Beq(cpu, 0xd440)) return UfoHeightTest(cpu);
    Bra(cpu, 0xd442);
    return UfoIsHigh(cpu);
}

/* $82:D444: high at side 1. */
static RecompReturn SlopeHigh1(CpuState *cpu) {
    LdaAbs(cpu, 0xd444, ORIENTATION);
    CmpImm(cpu, 0xd447, 1);
    if (Beq(cpu, 0xd44a)) return UfoHeightTest(cpu);
    Bra(cpu, 0xd44c);
    return UfoIsHigh(cpu);
}

/* $82:D44E: high at sides 2 and 3. */
static RecompReturn SlopeHigh23(CpuState *cpu) {
    LdaAbs(cpu, 0xd44e, ORIENTATION);
    CmpImm(cpu, 0xd451, 2);
    if (Beq(cpu, 0xd454)) return UfoHeightTest(cpu);
    CmpImm(cpu, 0xd456, 3);
    if (Beq(cpu, 0xd459)) return UfoHeightTest(cpu);
    Bra(cpu, 0xd45b);
    return UfoIsHigh(cpu);
}

/* $82:D45D: high at sides 3 and 0. */
static RecompReturn SlopeHigh30(CpuState *cpu) {
    LdaAbs(cpu, 0xd45d, ORIENTATION);
    if (Beq(cpu, 0xd460)) return UfoHeightTest(cpu);
    CmpImm(cpu, 0xd462, 3);
    if (Beq(cpu, 0xd465)) return UfoHeightTest(cpu);
    Bra(cpu, 0xd467);
    return UfoIsHigh(cpu);
}

/* $82:D469: high at sides 0 and 1. */
static RecompReturn SlopeHigh01(CpuState *cpu) {
    LdaAbs(cpu, 0xd469, ORIENTATION);
    if (Beq(cpu, 0xd46c)) return UfoHeightTest(cpu);
    CmpImm(cpu, 0xd46e, 1);
    if (Beq(cpu, 0xd471)) return UfoHeightTest(cpu);
    Bra(cpu, 0xd473);
    return UfoIsHigh(cpu);
}

/* $82:D475: high at sides 1 and 2. */
static RecompReturn SlopeHigh12(CpuState *cpu) {
    LdaAbs(cpu, 0xd475, ORIENTATION);
    CmpImm(cpu, 0xd478, 1);
    if (Beq(cpu, 0xd47b)) return UfoHeightTest(cpu);
    CmpImm(cpu, 0xd47d, 2);
    if (Beq(cpu, 0xd480)) return UfoHeightTest(cpu);
    Bra(cpu, 0xd482);
    return UfoIsHigh(cpu);
}

/* $82:D484: A = 1 if the UFO is a quarter level or more above the floor, else 0. */
static RecompReturn UfoHeightTest(CpuState *cpu) {
    enum { ABOVE_FLOOR = 0xb0 };
    LdaAbs(cpu, 0xd484, Z_FRACTION);
    SubAbs(cpu, 0xd487, FLOOR_FRACTION);
    StaDp(cpu, 0xd48b, ABOVE_FLOOR);
    LdaAbs(cpu, 0xd48d, Z_LEVEL);
    SbcAbs(cpu, 0xd490, FLOOR_LEVEL);
    if (Bne(cpu, 0xd493)) return UfoIsHigh(cpu);
    LdaDp(cpu, 0xd495, ABOVE_FLOOR);
    CmpImm(cpu, 0xd497, FLOOR_STEP / 4);
    if (!Bcc(cpu, 0xd49a)) {
        (void)Bcs(cpu, 0xd49c);
        return UfoIsHigh(cpu);
    }
    LdaImm(cpu, 0xd4a2, 0);
    return Rts(cpu, 0xd4a5);
}

/* $82:D4A6: A = 0 fly on, 1 time is up or a wall was hit, 2 an edge was hit. A ball that it
 * touched ends the flight at once. */
static RecompReturn UfoEndTest(CpuState *cpu) {
    LdyImm(cpu, 0xd4a6, 0);
    LdaAbs(cpu, 0xd4a9, HIT_WALL);
    if (!Bne(cpu, 0xd4ac)) {
        LdaAbs(cpu, 0xd4ae, SPECIAL_FLOOR_EVENT);
        if (!Beq(cpu, 0xd4b1)) {
            JmpAbs(cpu, 0xd4b3);
            return UfoOnFloorEvent(cpu);
        }
        DecAbs(cpu, 0xd4b6, ABILITY_COUNT);
        DecAbs(cpu, 0xd4b9, ABILITY_TIME);
        if (!Beq(cpu, 0xd4bc)) {
            LdaAbs(cpu, 0xd4be, HIT_EDGE);
            if (!Bne(cpu, 0xd4c1)) {
                LdaAbs(cpu, 0xd4c3, BALL_CONTACT);
                if (Beq(cpu, 0xd4c6)) {
                    Tya(cpu, 0xd4d1);
                    return Rts(cpu, 0xd4d2);
                }
                GUEST_CALL(JsrBody(cpu, 0xd4c8, UfoThrownUp));
                LdaImm(cpu, 0xd4cb, 0);
                return Rts(cpu, 0xd4ce);
            }
            Iny(cpu, 0xd4cf);
        }
    }
    Iny(cpu, 0xd4d0);
    Tya(cpu, 0xd4d1);
    return Rts(cpu, 0xd4d2);
}

/* $82:D4D3: the flight ends with a leap. */
static RecompReturn UfoThrownUp(CpuState *cpu) {
    SetAbs(cpu, 0xd4d3, VELOCITY_Z, 0x600);
    return UfoEnds(cpu);
}

/* $82:D4D9: an ordinary ball again. */
static RecompReturn UfoEnds(CpuState *cpu) {
    SetAbs(cpu, 0xd4d9, ACTIVE_EFFECT, NO_EFFECT);
    SetAbs(cpu, 0xd4df, BALL_LAYER, 0);
    LdaLong(cpu, 0xd4e5, EFFECT_GRAVITY);
    StaAbs(cpu, 0xd4e9, GRAVITY);
    LdxAbs(cpu, 0xd4ec, LIVE_PLAYER);
    SetAbsX(cpu, 0xd4ef, PLAYER_POSE, POSE_ROLLING);
    LdxAbs(cpu, 0xd4f5, LIVE_PLAYER);
    IncAbsX(cpu, 0xd4f8, PLAYER_MISSES);
    return Rts(cpu, 0xd4fb);
}

/* $82:D4FC: A = 1 over Whispy Woods. Anything else flings the ball: A = 0. */
static RecompReturn UfoOnFloorEvent(CpuState *cpu) {
    LdaAbs(cpu, 0xd4fc, FLOOR_KIND);
    CmpImm(cpu, 0xd4ff, FLOOR_WHISPY);
    if (!Beq(cpu, 0xd502)) {
        LdxAbs(cpu, 0xd504, LIVE_PLAYER);
        SetAbsX(cpu, 0xd507, PLAYER_REACTION, FLUNG);
        LdaImm(cpu, 0xd50d, 0);
        return Rts(cpu, 0xd510);
    }
    LdaImm(cpu, 0xd511, 1);
    return Rts(cpu, 0xd514);
}

/* $82:D515: A = 1: B ends the flight, but not in the step that began it or over a Transformer
 * that waits. Left and right turn it by a right angle. */
static RecompReturn EndUfoFlightOnB(CpuState *cpu) {
    LdaAbs(cpu, 0xd515, PAD_PRESSED);
    if (!Beq(cpu, 0xd518)) {
        AndImm(cpu, 0xd51a, BUTTON_B);
        if (!Beq(cpu, 0xd51d)) {
            LdxAbs(cpu, 0xd51f, LIVE_PLAYER);
            LdaAbsX(cpu, 0xd522, FOE_IN_REACH);
            if (!Beq(cpu, 0xd525)) {
                LdaAbs(cpu, 0xd527, FLOOR_KIND);
                CmpImm(cpu, 0xd52a, FLOOR_TRANSFORMER);
                if (Beq(cpu, 0xd52d)) goto turn_test;
            }
            LdaAbs(cpu, 0xd52f, ABILITY);
            if (!Beq(cpu, 0xd532)) {
                CmpImm(cpu, 0xd534, UFO);
                if (Bne(cpu, 0xd537)) {
                    LdaImm(cpu, 0xd564, 0);
                    return Rts(cpu, 0xd567);
                }
                LdaAbs(cpu, 0xd539, ABILITY_SPENT);
                if (Beq(cpu, 0xd53c)) {
                    LdaImm(cpu, 0xd564, 0);
                    return Rts(cpu, 0xd567);
                }
            }
            LdaImm(cpu, 0xd53e, 1);
            return Rts(cpu, 0xd541);
        }
    turn_test:
        LdaAbs(cpu, 0xd542, PAD_PRESSED);
        AndImm(cpu, 0xd545, BUTTON_LEFT | BUTTON_RIGHT);
        if (!Beq(cpu, 0xd548)) {
            LdxImm(cpu, 0xd54a, 0xffa6);
            LdaAbs(cpu, 0xd54d, PAD_PRESSED);
            AndImm(cpu, 0xd550, BUTTON_RIGHT);
            if (!Bne(cpu, 0xd553)) LdxImm(cpu, 0xd555, 0x5a);
            Txa(cpu, 0xd558);
            GUEST_CALL(JslGuest(cpu, 0xd559, AT(KdcHleObstacleVelocityRotate)));
            GUEST_CALL(PlaySound(cpu, 0xd55d, 0x72));
        }
    }
    LdaImm(cpu, 0xd564, 0);
    return Rts(cpu, 0xd567);
}

/* $82:D588: no ability on the ground: bounce control. */
static RecompReturn RollingPlain(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xd588, BounceControl));
    if (!Beq(cpu, 0xd58b)) {
        GUEST_CALL(JsrBody(cpu, 0xd58d, BounceChange));
    }
    return Rtl(cpu, 0xd590);
}

/* $82:D591: it stops at once. On a slope it slides and tumbles. */
static RecompReturn StoneOnGround(CpuState *cpu) {
    LdaAbs(cpu, 0xd591, ABILITY_STEP);
    if (!Bne(cpu, 0xd594)) {
        StzAbs(cpu, 0xd596, VELOCITY_X);
        StzAbs(cpu, 0xd599, VELOCITY_Y);
        IncAbs(cpu, 0xd59c, ABILITY_STEP);
    }
    LdxAbs(cpu, 0xd59f, LIVE_PLAYER);
    /* Only shapes 8 to 11 make it tumble. */
    LdaAbs(cpu, 0xd5a2, SHAPE);
    CmpImm(cpu, 0xd5a5, 8);
    if (!Bcc(cpu, 0xd5a8)) {
        CmpImm(cpu, 0xd5aa, 0xc);
        if (Bcs(cpu, 0xd5ad)) goto sit_still;
        LdaAbs(cpu, 0xd5af, ABILITY_PUSH_X);
        if (Beq(cpu, 0xd5b2)) goto start_tumbling;
        CmpImm(cpu, 0xd5b4, 6);
        if (Beq(cpu, 0xd5b7)) goto sit_still;
        IncAbs(cpu, 0xd5b9, ABILITY_PUSH_X);
        LdaAbs(cpu, 0xd5bc, SURFACE);
        CmpAbs(cpu, 0xd5bf, OLD_SURFACE);
        if (!Beq(cpu, 0xd5c2)) {
            SetAbs(cpu, 0xd5c4, ABILITY_PUSH_X, 1);
            Bra(cpu, 0xd5ca);
        }
    } else {
    sit_still:
        LdaAbs(cpu, 0xd5cc, SURFACE);
        StaAbsX(cpu, 0xd5cf, PLAYER_IMAGE);
        SetAbsX(cpu, 0xd5d2, PLAYER_POSE, POSE_STONE);
        StzAbs(cpu, 0xd5d8, ABILITY_PUSH_X);
        Bra(cpu, 0xd5db);
        return Rtl(cpu, 0xd5e8);
    start_tumbling:
        LdaAbs(cpu, 0xd5dd, SURFACE);
        CmpAbs(cpu, 0xd5e0, OLD_SURFACE);
        if (!Beq(cpu, 0xd5e3)) IncAbs(cpu, 0xd5e5, ABILITY_PUSH_X);
    }
    return Rtl(cpu, 0xd5e8);
}

/* $82:D5E9: its picture depends on the speed, and on the half of a belt. */
static RecompReturn ParasolOnGround(CpuState *cpu) {
    enum { SPEED = 0xb0 };
    LdaAbs(cpu, 0xd5e9, ACTIVE_EFFECT);
    if (!Beq(cpu, 0xd5ec)) {
        GUEST_CALL(JsrBody(cpu, 0xd5ee, IsCarriedByBelt));
        if (!Bcs(cpu, 0xd5f1)) {
            LdxImm(cpu, 0xd5f3, 0);
            LdaAbs(cpu, 0xd5f6, VELOCITY_X);
            NegateIfMinus(cpu, 0xd5f9);
            StaDp(cpu, 0xd5ff, SPEED);
            LdaAbs(cpu, 0xd601, VELOCITY_Y);
            NegateIfMinus(cpu, 0xd604);
            CmpDp(cpu, 0xd60a, SPEED);
            if (!Bcs(cpu, 0xd60c)) LdaDp(cpu, 0xd60e, SPEED);
            CmpImm(cpu, 0xd610, 0x200);
            if (Bcs(cpu, 0xd613)) goto show;
        }
        LdxImm(cpu, 0xd615, 2);
    show:
        Txa(cpu, 0xd618);
        StaAbs(cpu, 0xd619, ABILITY_PHASE);
        LdxAbs(cpu, 0xd61c, LIVE_PLAYER);
        LdaAbs(cpu, 0xd61f, HEADING_HALF_STEP);
        StaAbsX(cpu, 0xd622, PLAYER_IMAGE);
        StaAbsX(cpu, 0xd625, PLAYER_MIRROR);
    }
    return Rtl(cpu, 0xd628);
}

/* $82:D629: as in the air, with sand flying. */
static RecompReturn FireballOnGround(CpuState *cpu) {
    LdaAbs(cpu, 0xd629, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xd62c)) {
        JmpAbs(cpu, 0xd62e);
        return RollingPlain(cpu);
    }
    GUEST_CALL(JsrBody(cpu, 0xd631, SandFlies));
    LdaAbs(cpu, 0xd634, ABILITY_TIME);
    DecA(cpu, 0xd637);
    if (!Bne(cpu, 0xd638)) SetAbs(cpu, 0xd63a, SAND_CLOUD_ENDS, 0xffff);
    JmpAbs(cpu, 0xd640);
    return FireballRuns(cpu);
}

/* $82:D643: it sticks, but a belt moves it, and a spinner lets it go once. */
static RecompReturn NeedleOnGround(CpuState *cpu) {
    StzAbs(cpu, 0xd643, VELOCITY_Z);
    GUEST_CALL(JsrBody(cpu, 0xd646, IsCarriedByBelt));
    if (!Bcs(cpu, 0xd649)) {
        GUEST_CALL(JsrBody(cpu, 0xd64b, IsOnSpinner));
        if (!Bcc(cpu, 0xd64e)) {
            LdaAbs(cpu, 0xd650, ABILITY_STEP);
            if (Bne(cpu, 0xd653)) return Rtl(cpu, 0xd65e);
            IncAbs(cpu, 0xd655, ABILITY_STEP);
        }
        StzAbs(cpu, 0xd658, VELOCITY_Y);
        StzAbs(cpu, 0xd65b, VELOCITY_X);
    }
    return Rtl(cpu, 0xd65e);
}

/* $82:D65F: left and right curve its path. Pictures follow the speed. A wall sends it back. */
static RecompReturn TornadoOnGround(CpuState *cpu) {
    enum { SPEED = 0xb0 };
    KDC_HAPTIC(cpu, KDC_HAPTIC_ABILITY_TORNADO_TICK);
    LdaAbs(cpu, 0xd65f, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xd662)) {
        JmpAbs(cpu, 0xd664);
        return RollingPlain(cpu);
    }
    LdaAbs(cpu, 0xd667, ABILITY_TIME);
    if (!Beq(cpu, 0xd66a)) {
        JmpAbs(cpu, 0xd66c);
        goto thrown_back;
    }
    LdaAbs(cpu, 0xd66f, AIRBORNE);
    if (!Bne(cpu, 0xd672)) {
        /* Left or right, but only a new press sets the spin. */
        LdaAbs(cpu, 0xd674, PAD_HELD);
        AndImm(cpu, 0xd677, BUTTON_LEFT);
        if (!Beq(cpu, 0xd67a)) {
            CmpAbs(cpu, 0xd67c, ABILITY_STEP);
            if (Beq(cpu, 0xd67f)) goto curve;
            StaAbs(cpu, 0xd681, ABILITY_STEP);
            LdaImm(cpu, 0xd684, TORNADO_SPIN_LEFT);
            Bra(cpu, 0xd687);
        } else {
            LdaAbs(cpu, 0xd689, PAD_HELD);
            AndImm(cpu, 0xd68c, BUTTON_RIGHT);
            if (Beq(cpu, 0xd68f)) goto no_steering;
            CmpAbs(cpu, 0xd691, ABILITY_STEP);
            if (Beq(cpu, 0xd694)) goto curve;
            StaAbs(cpu, 0xd696, ABILITY_STEP);
            LdaImm(cpu, 0xd699, TORNADO_SPIN_RIGHT);
        }
        StaAbs(cpu, 0xd69c, SPIN_X);
    curve:
        GUEST_CALL(JslGuest(cpu, 0xd69f, AT(KdcHleBallSpinCurveTurn)));
        Bra(cpu, 0xd6a3);
        goto obstacles;
    no_steering:
        StzAbs(cpu, 0xd6a5, ABILITY_STEP);
    }
obstacles:
    LdaAbs(cpu, 0xd6a8, HIT_WALL);
    OraAbs(cpu, 0xd6ab, HIT_EDGE);
    OraAbs(cpu, 0xd6ae, SPECIAL_FLOOR_EVENT);
    if (!Beq(cpu, 0xd6b1)) {
        JmpAbs(cpu, 0xd6b3);
        goto bounce_back;
    }
    /* Standing still, it is over. */
    LdaAbs(cpu, 0xd6b6, VELOCITY_X);
    OraAbs(cpu, 0xd6b9, VELOCITY_Y);
    if (!Bne(cpu, 0xd6bc)) {
        LdaAbs(cpu, 0xd6be, SINKING);
        if (Bne(cpu, 0xd6c1)) return Rtl(cpu, 0xd72d);
        SetAbs(cpu, 0xd6c3, ACTIVE_EFFECT, NO_EFFECT);
        StaAbs(cpu, 0xd6c9, LAST_EFFECT);
        GUEST_CALL(JsrBody(cpu, 0xd6cc, IsCarriedByBelt));
        if (!Bcc(cpu, 0xd6cf)) {
            SetAbs(cpu, 0xd6d1, BALL_LAYER, 0);
            LdaLong(cpu, 0xd6d7, ROLLING_GRAVITY);
            StaAbs(cpu, 0xd6db, GRAVITY);
            LdaImm(cpu, 0xd6de, POSE_ROLLING);
            Bra(cpu, 0xd6e1);
        } else {
            LdaImm(cpu, 0xd6e3, POSE_TORNADO_ENDS);
            Bra(cpu, 0xd6e6);
        }
    } else {
        LdaAbs(cpu, 0xd6e8, VELOCITY_X);
        NegateIfMinus(cpu, 0xd6eb);
        Tax(cpu, 0xd6f1);
        StaDp(cpu, 0xd6f2, SPEED);
        LdaAbs(cpu, 0xd6f4, VELOCITY_Y);
        NegateIfMinus(cpu, 0xd6f7);
        CmpDp(cpu, 0xd6fd, SPEED);
        if (!Bcc(cpu, 0xd6ff)) Tax(cpu, 0xd701);
        StxDp(cpu, 0xd702, SPEED);
        LdxImm(cpu, 0xd704, 0);
        for (;;) {
            LdaLongX(cpu, 0xd707, TORNADO_SPEED_LIMITS);
            CmpDp(cpu, 0xd70b, SPEED);
            if (Bcc(cpu, 0xd70d)) break;
            Inx(cpu, 0xd70f);
            Inx(cpu, 0xd710);
            Bra(cpu, 0xd711);
        }
        LdaLongX(cpu, 0xd713, TORNADO_SPEED_POSES);
        Tay(cpu, 0xd717);
        AndImm(cpu, 0xd718, 0xff);
        StaAbs(cpu, 0xd71b, ABILITY_COUNT);
        Tya(cpu, 0xd71e);
        Xba(cpu, 0xd71f);
        AndImm(cpu, 0xd720, 0xff);
        AddImm(cpu, 0xd723, POSE_TORNADO);
    }
    LdxAbs(cpu, 0xd727, LIVE_PLAYER);
    StaAbsX(cpu, 0xd72a, PLAYER_POSE);
    return Rtl(cpu, 0xd72d);

bounce_back:
    /* Thrown back for eight frames at four times its speed; keep the size of the old
     * velocity. */
    LdaAbs(cpu, 0xd72e, VELOCITY_X);
    Php(cpu, 0xd731);
    NegateIfMinus(cpu, 0xd732);
    StaAbs(cpu, 0xd738, ABILITY_PUSH_X);
    AslA(cpu, 0xd73b);
    AslA(cpu, 0xd73c);
    Plp(cpu, 0xd73d);
    NegateIfMinus(cpu, 0xd73e);
    StaAbs(cpu, 0xd744, VELOCITY_X);
    LdaAbs(cpu, 0xd747, VELOCITY_Y);
    Php(cpu, 0xd74a);
    NegateIfMinus(cpu, 0xd74b);
    StaAbs(cpu, 0xd751, ABILITY_PUSH_Y);
    AslA(cpu, 0xd754);
    AslA(cpu, 0xd755);
    Plp(cpu, 0xd756);
    NegateIfMinus(cpu, 0xd757);
    StaAbs(cpu, 0xd75d, VELOCITY_Y);
    SetAbs(cpu, 0xd760, ABILITY_TIME, 8);
    StzAbs(cpu, 0xd766, ABILITY_STEP);
    Bra(cpu, 0xd769);
    return Rtl(cpu, 0xd72d);

thrown_back:
    /* After that, back to the old speed. */
    DecAbs(cpu, 0xd76b, ABILITY_TIME);
    if (!Bne(cpu, 0xd76e)) {
        LdaAbs(cpu, 0xd770, ABILITY_PUSH_X);
        LdxAbs(cpu, 0xd773, VELOCITY_X);
        NegateIfMinus(cpu, 0xd776);
        StaAbs(cpu, 0xd77c, VELOCITY_X);
        LdaAbs(cpu, 0xd77f, ABILITY_PUSH_Y);
        LdxAbs(cpu, 0xd782, VELOCITY_Y);
        NegateIfMinus(cpu, 0xd785);
        StaAbs(cpu, 0xd78b, VELOCITY_Y);
        Bra(cpu, 0xd78e);
    }
    return Rtl(cpu, 0xd72d);
}

/* $82:D7A8: it rolls until something stops it. */
static RecompReturn WheelOnGround(CpuState *cpu) {
    LdaAbs(cpu, 0xd7a8, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xd7ab)) {
        JmpAbs(cpu, 0xd7ad);
        return RollingPlain(cpu);
    }
    LdaAbs(cpu, 0xd7b0, ABILITY_TIME);
    if (!Bpl(cpu, 0xd7b3)) {
        LdaAbs(cpu, 0xd7b5, ABILITY_STEP);
        if (!Bne(cpu, 0xd7b8)) {
            JmpAbs(cpu, 0xd7ba);
            return WheelCrashes(cpu);
        }
        JmpAbs(cpu, 0xd7bd);
        return WheelEnds(cpu);
    }
    LdaAbs(cpu, 0xd7c0, HIT_WALL);
    OraAbs(cpu, 0xd7c3, HIT_EDGE);
    OraAbs(cpu, 0xd7c6, SPECIAL_FLOOR_EVENT);
    if (!Beq(cpu, 0xd7c9)) {
        /* It hits something. */
        SetAbs(cpu, 0xd7cb, ABILITY_TIME, 0xffff);
        StzAbs(cpu, 0xd7d1, ABILITY_STEP);
        IncAbs(cpu, 0xd7d4, AIRBORNE);
        StzAbs(cpu, 0xd7d7, VELOCITY_X);
        StzAbs(cpu, 0xd7da, VELOCITY_Y);
        Bra(cpu, 0xd7dd);
    } else {
        /* On ice it leaves a trail. */
        LdaAbs(cpu, 0xd7df, ON_ICE);
        if (!Beq(cpu, 0xd7e2)) {
            CmpAbs(cpu, 0xd7e4, ABILITY_PHASE);
            if (Beq(cpu, 0xd7e7)) goto rolls_on;
            LdaImm(cpu, 0xd7e9, TASK_ICE_TRAIL);
            GUEST_CALL(JslGuest(cpu, 0xd7ec, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xd7f0, ON_ICE);
        }
        StaAbs(cpu, 0xd7f3, ABILITY_PHASE);
    rolls_on:
        LdxAbs(cpu, 0xd7f6, LIVE_PLAYER);
        SetAbsX(cpu, 0xd7f9, PLAYER_POSE, POSE_WHEEL);
        GUEST_CALL(JsrBody(cpu, 0xd7ff, WheelOnCurrent));
        LdaAbs(cpu, 0xd802, OLD_AIRBORNE);
        if (!Beq(cpu, 0xd805)) {
            LdaAbs(cpu, 0xd807, WHEEL_VELOCITY_X);
            StaAbs(cpu, 0xd80a, VELOCITY_X);
            LdaAbs(cpu, 0xd80d, WHEEL_VELOCITY_Y);
            StaAbs(cpu, 0xd810, VELOCITY_Y);
        }
        SetAbs(cpu, 0xd813, ABILITY_MODE, 0xffff);
    }
    LdxAbs(cpu, 0xd819, LIVE_PLAYER);
    LdaAbs(cpu, 0xd81c, HEADING_HALF_STEP);
    StaAbsX(cpu, 0xd81f, PLAYER_IMAGE);
    GUEST_CALL(JsrBody(cpu, 0xd822, SandFlies));
    return Rtl(cpu, 0xd825);
}

/* $82:D826: nothing. */
static RecompReturn SparkOnGround(CpuState *cpu) {
    return Rtl(cpu, 0xd826);
}

/* $82:D827: an ordinary ball. */
static RecompReturn HiJumpOnGround(CpuState *cpu) {
    JmpAbs(cpu, 0xd827);
    return RollingPlain(cpu);
}

/* $82:D82A: once both balls lie still the ice melts, and a ball on it goes under. */
static RecompReturn FreezeOnGround(CpuState *cpu) {
    /* Its picture lies on the slope. */
    LdxAbs(cpu, 0xd82a, LIVE_PLAYER);
    LdaAbs(cpu, 0xd82d, SURFACE);
    StaAbsX(cpu, 0xd830, PLAYER_IMAGE);
    StzAbs(cpu, 0xd833, VELOCITY_Z);
    LdaAbs(cpu, 0xd836, VELOCITY_X);
    OraAbs(cpu, 0xd839, VELOCITY_Y);
    OraAbs(cpu, 0xd83c, VELOCITY_Z);
    LdyAbs(cpu, 0xd83f, TWO_PLAYER);
    if (!Bne(cpu, 0xd842)) {
        AndImm(cpu, 0xd844, 0xffff);
        Bra(cpu, 0xd847);
    } else {
        OraAbs(cpu, 0xd849, PLAYER_VELOCITY_X + PLAYER_2);
        OraAbs(cpu, 0xd84c, PLAYER_VELOCITY_Y + PLAYER_2);
        OraAbs(cpu, 0xd84f, PLAYER_VELOCITY_Z + PLAYER_2);
    }
    if (!Bne(cpu, 0xd852)) {
        LdaAbs(cpu, 0xd854, WATER_FROZEN);
        if (!Beq(cpu, 0xd857)) {
            GUEST_CALL(JslBody(cpu, 0xd859, IceMelts));
            /* Over deep water it breaks in. */
            LdaAbs(cpu, 0xd85d, ON_ICE);
            if (!Beq(cpu, 0xd860)) {
                LdaAbs(cpu, 0xd862, WATER_OFF);
                if (!Bne(cpu, 0xd865)) {
                    SetAbs(cpu, 0xd867, IN_WATER, 1);
                    LdaLong(cpu, 0xd86d, ROLLING_GRAVITY);
                    StaAbs(cpu, 0xd871, GRAVITY);
                    LdxAbs(cpu, 0xd874, LIVE_PLAYER);
                    IncAbsX(cpu, 0xd877, PLAYER_MISSES);
                    SetAbsX(cpu, 0xd87a, PLAYER_POSE, POSE_IN_WATER);
                    SetAbs(cpu, 0xd880, BALL_LAYER, 0);
                    SetAbs(cpu, 0xd886, ACTIVE_EFFECT, NO_EFFECT);
                    StaAbs(cpu, 0xd88c, LAST_EFFECT);
                    IncAbs(cpu, 0xd88f, AIRBORNE);
                }
            }
        }
    }
    return Rtl(cpu, 0xd892);
}

/* $82:D893: as in the air; it takes off where the ground falls away. */
static RecompReturn UfoOnGround(CpuState *cpu) {
    LdaAbs(cpu, 0xd893, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xd896)) {
        JmpAbs(cpu, 0xd898);
        return RollingPlain(cpu);
    }
    LdxAbs(cpu, 0xd89b, LIVE_PLAYER);
    LdaAbs(cpu, 0xd89e, HEADING_HALF_STEP);
    LsrA(cpu, 0xd8a1);
    StaAbsX(cpu, 0xd8a2, PLAYER_MIRROR);
    LdaAbs(cpu, 0xd8a5, SURFACE);
    StaAbsX(cpu, 0xd8a8, PLAYER_IMAGE);
    LdaAbs(cpu, 0xd8ab, ABILITY_MODE);
    if (!Beq(cpu, 0xd8ae)) {
        CmpImm(cpu, 0xd8b0, UFO_LEAVES);
        if (Bne(cpu, 0xd8b3)) goto crashes;
        Bra(cpu, 0xd8b5);
        return AbilityEnds(cpu);
    }
    GUEST_CALL(JsrBody(cpu, 0xd8b7, UfoEndTest));
    if (!Bne(cpu, 0xd8ba)) {
        GUEST_CALL(JsrBody(cpu, 0xd8bc, EndUfoFlightOnB));
        if (!Bne(cpu, 0xd8bf)) {
            LdaAbs(cpu, 0xd8c1, HEIGHT_CHANGE);
            if (Bpl(cpu, 0xd8c4)) return Rtl(cpu, 0xd8f3);
            SetAbs(cpu, 0xd8c6, AIRBORNE, 1);
            return Rtl(cpu, 0xd8cc);
        }
        SetAbs(cpu, 0xd8cd, ABILITY_MODE, UFO_LEAVES);
        LdaImm(cpu, 0xd8d3, POSE_UFO_LEAVES);
        Bra(cpu, 0xd8d6);
    } else {
        SetAbs(cpu, 0xd8d8, ABILITY_MODE, UFO_CRASHES);
        SetAbs(cpu, 0xd8de, ABILITY_TIME, 0xf);
        LdaImm(cpu, 0xd8e4, POSE_UFO_CRASH);
    }
    LdxAbs(cpu, 0xd8e7, LIVE_PLAYER);
    StaAbsX(cpu, 0xd8ea, PLAYER_POSE);
    StzAbs(cpu, 0xd8ed, VELOCITY_X);
    StzAbs(cpu, 0xd8f0, VELOCITY_Y);
    return Rtl(cpu, 0xd8f3);
crashes:
    DecAbs(cpu, 0xd8f4, ABILITY_COUNT);
    DecAbs(cpu, 0xd8f7, ABILITY_TIME);
    if (Bne(cpu, 0xd8fa)) return Rtl(cpu, 0xd922);
    return AbilityEnds(cpu);
}

/* $82:D8FC: an ordinary ball again, without a sound. */
static RecompReturn AbilityEnds(CpuState *cpu) {
    LdaLong(cpu, 0xd8fc, ROLLING_GRAVITY);
    StaAbs(cpu, 0xd900, GRAVITY);
    LdxAbs(cpu, 0xd903, LIVE_PLAYER);
    IncAbsX(cpu, 0xd906, PLAYER_MISSES);
    SetAbsX(cpu, 0xd909, PLAYER_POSE, POSE_ROLLING);
    SetAbs(cpu, 0xd90f, BALL_LAYER, 0);
    SetAbs(cpu, 0xd915, ACTIVE_EFFECT, NO_EFFECT);
    LdaImm(cpu, 0xd91b, 0);
    return JmlBody(cpu, 0xd91e, KdcHleSoundEffectPlay);
}

/* $82:D923: under water every ability ends. */
static RecompReturn AbilityDrowns(CpuState *cpu) {
    SetAbs(cpu, 0xd923, AIRBORNE, 1);
    LdaLong(cpu, 0xd929, ROLLING_GRAVITY);
    StaAbs(cpu, 0xd92d, GRAVITY);
    LdxAbs(cpu, 0xd930, LIVE_PLAYER);
    IncAbsX(cpu, 0xd933, PLAYER_MISSES);
    SetAbsX(cpu, 0xd936, PLAYER_POSE, POSE_IN_WATER);
    SetAbs(cpu, 0xd93c, BALL_LAYER, 0);
    SetAbs(cpu, 0xd942, ACTIVE_EFFECT, NO_EFFECT);
    StaAbs(cpu, 0xd948, LAST_EFFECT);
    StzAbs(cpu, 0xd94b, HIT_EFFECT_OBJECT);
    return Rts(cpu, 0xd94e);
}

/* $82:D94F: carry: in the last step. */
static RecompReturn WasOnCurrent(CpuState *cpu) {
    LdaAbs(cpu, 0xd94f, OLD_FLOOR_KIND);
    Bra(cpu, 0xd952);
    return IsCurrent(cpu);
}

/* $82:D954: carry: in this step. */
static RecompReturn IsOnCurrent(CpuState *cpu) {
    LdaAbs(cpu, 0xd954, FLOOR_KIND);
    return IsCurrent(cpu);
}

/* $82:D957: carry: floor kind A is a current. */
static RecompReturn IsCurrent(CpuState *cpu) {
    CmpImm(cpu, 0xd957, FLOOR_CURRENT);
    if (!Bcc(cpu, 0xd95a)) {
        CmpImm(cpu, 0xd95c, FLOOR_CURRENT + 4);
        if (!Bcs(cpu, 0xd95f)) {
            Sec(cpu, 0xd961);
            return Rts(cpu, 0xd962);
        }
    }
    Clc(cpu, 0xd963);
    return Rts(cpu, 0xd964);
}

/* $82:D96A: carry: on a conveyor belt, past its middle. */
static RecompReturn IsCarriedByBelt(CpuState *cpu) {
    LdaAbs(cpu, 0xd96a, FLOOR_KIND);
    CmpImm(cpu, 0xd96d, FLOOR_BELT);
    if (!Bcc(cpu, 0xd970)) {
        CmpImm(cpu, 0xd972, FLOOR_BELT + 0xc);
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

/* $82:D986: carry. */
static RecompReturn IsOnSpinner(CpuState *cpu) {
    LdaAbs(cpu, 0xd986, FLOOR_KIND);
    CmpImm(cpu, 0xd989, FLOOR_SPINNER);
    if (!Bcc(cpu, 0xd98c)) {
        CmpImm(cpu, 0xd98e, FLOOR_SPINNER + 0xc);
        if (!Bcs(cpu, 0xd991)) {
            Sec(cpu, 0xd993);
            return Rts(cpu, 0xd994);
        }
    }
    Clc(cpu, 0xd995);
    return Rts(cpu, 0xd996);
}

/* $82:D997: a cloud that begins where the ball enters sand and ends where it leaves. */
static RecompReturn SandFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xd997, FLOOR_KIND);
    CmpImm(cpu, 0xd99a, FLOOR_SAND);
    if (!Beq(cpu, 0xd99d)) {
        LdaAbs(cpu, 0xd99f, OLD_FLOOR_KIND);
        CmpImm(cpu, 0xd9a2, FLOOR_SAND);
        if (!Bne(cpu, 0xd9a5)) {
            SetAbs(cpu, 0xd9a7, SAND_CLOUD_ENDS, 0xffff);
            Bra(cpu, 0xd9ad);
        }
    } else {
        CmpAbs(cpu, 0xd9af, OLD_FLOOR_KIND);
        if (!Beq(cpu, 0xd9b2)) {
            LdaImm(cpu, 0xd9b4, TASK_SAND_CLOUD);
            GUEST_CALL(JslGuest(cpu, 0xd9b7, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xd9bb, LIVE_PLAYER);
            StaAbsY(cpu, 0xd9be, TASK_PLAYER);
        }
    }
    return Rts(cpu, 0xd9c1);
}

/* $82:D9C2: frozen water becomes water again. */
RecompReturn IceMelts(CpuState *cpu) {
    StzAbs(cpu, 0xd9c2, WATER_FROZEN);
    LdaAbs(cpu, 0xd9c5, WATER_OFF);
    if (!Bne(cpu, 0xd9c8)) {
        LdaImm(cpu, 0xd9ca, 0x4d);
        return JmlBody(cpu, 0xd9cd, KdcHleSoundEffectPlay);
    }
    return Rtl(cpu, 0xd9d1);
}

/* $82:D9D2: the game stands still while the ball strikes a pose. Each ability turns the ball
 * in its way. */
static RecompReturn AbilityAnnounce(CpuState *cpu) {
    LdxAbs(cpu, 0xd9d2, TURN_PLAYER);
    LdyAbsX(cpu, 0xd9d5, PLAYER_VIEW_Y);
    LdaAbsX(cpu, 0xd9d8, PLAYER_VIEW_X);
    Tax(cpu, 0xd9db);
    LdaImm(cpu, 0xd9dc, TASK_ABILITY_STAR);
    GUEST_CALL(JslGuest(cpu, 0xd9df, AT(KdcHleTaskCreateWorldFlipped)));
    LdxAbs(cpu, 0xd9e3, LIVE_PLAYER);
    SetAbsX(cpu, 0xd9e6, PLAYER_POSE, POSE_ACTIVATING);
    IncAbsX(cpu, 0xd9ec, PLAYER_MISSES);
    LdxAbs(cpu, 0xd9ef, TURN_PLAYER);
    LdaAbs(cpu, 0xd9f2, LAST_EFFECT);
    CmpImm(cpu, 0xd9f5, ABILITY_COUNT_ALL);
    while (Bcs(cpu, 0xd9f8)) {}
    AslA(cpu, 0xd9fa);
    Tax(cpu, 0xd9fb);
    return JmpTableAway(cpu, 0xd9fc, ANNOUNCE_ROUTINES);
}

/* $82:DA15: with a task of its own. */
static RecompReturn AnnounceParasol(CpuState *cpu) {
    GUEST_CALL(CreateTask(cpu, 0xda15, TASK_PARASOL_LOOSE));
    SetAbsY(cpu, 0xda1c, TASK_WORD_B, 0);
    Bra(cpu, 0xda22);
    return AnnounceByHeading(cpu);
}

/* $82:DA24: facing one of two sides. */
static RecompReturn AnnounceBySide(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xda24, HEADING_SIDE);
    Bra(cpu, 0xda28);
    return AnnounceWait(cpu);
    }
}

/* $82:DA2A: facing its heading. */
static RecompReturn AnnounceByHeading(CpuState *cpu) {
    LdaAbs(cpu, 0xda2a, HEADING_HALF_STEP);
    return AnnounceWait(cpu);
}

/* $82:DA2D: A = direction of the picture. 48 frames. */
static RecompReturn AnnounceWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xda2d, LIVE_PLAYER);
    StaAbsX(cpu, 0xda30, PLAYER_MIRROR);
    StaAbsX(cpu, 0xda33, PLAYER_IMAGE);
    GUEST_CALL(PlaySound(cpu, 0xda36, 0x2e));
    LdaImm(cpu, 0xda3d, 0x30);
    JSL_AWAY(0xda40, AT(WaitFrames));
    LdxAbs(cpu, 0xda44, LIVE_PLAYER);
    StzAbsX(cpu, 0xda47, PLAYER_MISSES);
    SetAbsX(cpu, 0xda4a, PLAYER_POSE, POSE_READY);
    return Rtl(cpu, 0xda50);
    }
}

/* $82:DA51: the buttons that change the next bounce, for the player on turn: A makes it
 * livelier, Y deadens it. A press counts for 15 frames in the air or 3 on the ground, and 22
 * must pass before the next one. Not zero: ROLL_MODE is valid. */
static RecompReturn BounceControl(CpuState *cpu) {
    enum { SPEED = 0xb0 };
    LdaAbs(cpu, 0xda51, LIVE_PLAYER_INDEX);
    CmpAbs(cpu, 0xda54, TURN);
    if (!Beq(cpu, 0xda57)) return Rts(cpu, 0xda59);
    /* Off the course. */
    LdaAbs(cpu, 0xda5a, FELL_OUT);
    AndImm(cpu, 0xda5d, 1);
    if (!Beq(cpu, 0xda60)) {
        LdaImm(cpu, 0xda62, 0);
        return Rts(cpu, 0xda65);
    }
    LdaAbs(cpu, 0xda66, SINKING);
    if (!Beq(cpu, 0xda69)) return Rts(cpu, 0xda6b);
    /* A press is being timed. */
    LdaAbs(cpu, 0xda6c, ROLL_MODE_WAIT);
    if (!Beq(cpu, 0xda6f)) {
        DecAbs(cpu, 0xda71, ROLL_MODE_WAIT);
        DecAbs(cpu, 0xda74, ROLL_MODE_TIME);
        if (!Bpl(cpu, 0xda77)) {
            IncAbs(cpu, 0xda79, ROLL_MODE_TIME);
            SetAbs(cpu, 0xda7c, ROLL_MODE, 0xffff);
            IncA(cpu, 0xda82);
        }
        return Rts(cpu, 0xda83);
    }
    /* A or Y pressed now? */
    LdaAbs(cpu, 0xda84, PAD_PRESSED);
    AndImm(cpu, 0xda87, BUTTON_Y | BUTTON_A);
    if (!Bne(cpu, 0xda8a)) {
        JmpAbs(cpu, 0xda8c);
    } else {
        AndImm(cpu, 0xda8f, BUTTON_A);
        if (!Beq(cpu, 0xda92)) {
            GUEST_CALL(PlaySound(cpu, 0xda94, 0x26));
            LdaAbs(cpu, 0xda9b, AIRBORNE);
            if (!Beq(cpu, 0xda9e)) {
                LdaAbs(cpu, 0xdaa0, SPIN_Y);
                OraAbs(cpu, 0xdaa3, SPIN_X);
                if (Bne(cpu, 0xdaa6)) goto puff;
            }
            LdxAbs(cpu, 0xdaa8, LIVE_PLAYER);
            SetAbsX(cpu, 0xdaab, PLAYER_POSE, POSE_BOUNCING);
        puff:
            GUEST_CALL(CreateTask(cpu, 0xdab1, TASK_BRAKE_PUFF));
            LdaAbs(cpu, 0xdab8, LIVE_PLAYER);
            StaAbsY(cpu, 0xdabb, TASK_WORD_B);
            LdaImm(cpu, 0xdabe, 0);
            LdxAbs(cpu, 0xdac1, AIRBORNE);
            if (!Beq(cpu, 0xdac4)) {
                LdyImm(cpu, 0xdac6, 0xf);
                Bra(cpu, 0xdac9);
            } else {
                LdyImm(cpu, 0xdacb, 3);
                Bra(cpu, 0xdace);
            }
        } else {
            LdaImm(cpu, 0xdad0, 2);
            LdxAbs(cpu, 0xdad3, AIRBORNE);
            if (!Beq(cpu, 0xdad6)) {
                LdyImm(cpu, 0xdad8, 0xf);
                Bra(cpu, 0xdadb);
            } else {
                LdyImm(cpu, 0xdadd, 3);
            }
        }
        StaAbs(cpu, 0xdae0, ROLL_MODE);
        StyAbs(cpu, 0xdae3, ROLL_MODE_TIME);
        LdyImm(cpu, 0xdae6, 0x16);
        StyAbs(cpu, 0xdae9, ROLL_MODE_WAIT);
        /* Too fast to control. */
        LdaAbs(cpu, 0xdaec, VELOCITY_X);
        NegateIfMinus(cpu, 0xdaef);
        StaDp(cpu, 0xdaf5, SPEED);
        LdaAbs(cpu, 0xdaf7, VELOCITY_Y);
        NegateIfMinus(cpu, 0xdafa);
        AddDp(cpu, 0xdb00, SPEED);
        CmpImm(cpu, 0xdb03, 0x3001);
        if (!Bcs(cpu, 0xdb06)) {
            LdaAbs(cpu, 0xdb08, VELOCITY_Z);
            NegateIfMinus(cpu, 0xdb0b);
            CmpImm(cpu, 0xdb11, 0x3801);
            if (Bcc(cpu, 0xdb14)) {
                LdaAbs(cpu, 0xdb1c, ROLL_MODE_WAIT);
                return Rts(cpu, 0xdb1f);
            }
        }
        SetAbs(cpu, 0xdb16, ROLL_MODE, 0xffff);
    }
    LdaAbs(cpu, 0xdb1c, ROLL_MODE_WAIT);
    return Rts(cpu, 0xdb1f);
}

/* $82:DB20: on a bounce add the chosen part of each velocity to it. */
static RecompReturn BounceChange(CpuState *cpu) {
    enum { CHANGE = 0x00 };
    LdaAbs(cpu, 0xdb20, LANDED);
    OraAbs(cpu, 0xdb23, HIT_WALL);
    OraAbs(cpu, 0xdb26, HIT_EDGE);
    if (!Beq(cpu, 0xdb29)) {
        /* ROLL_MODE is 0 for A, 2 for Y and negative for none. */
        LdxAbs(cpu, 0xdb2b, ROLL_MODE);
        if (!Bmi(cpu, 0xdb2e)) {
            LdaLongX(cpu, 0xdb30, BOUNCE_CHANGES);
            StaDp(cpu, 0xdb34, CHANGE);
            Tax(cpu, 0xdb36);
            LdaAbs(cpu, 0xdb37, VELOCITY_X);
            if (!Beq(cpu, 0xdb3a)) {
                GUEST_CALL(JslGuest(cpu, 0xdb3c, AT(KdcHleMultiplySignedByByte)));
                LdaAbs(cpu, 0xdb40, PRODUCT_MID);
                AddAbs(cpu, 0xdb43, VELOCITY_X);
                StaAbs(cpu, 0xdb47, VELOCITY_X);
            }
            LdaAbs(cpu, 0xdb4a, VELOCITY_Y);
            if (!Beq(cpu, 0xdb4d)) {
                LdxDp(cpu, 0xdb4f, CHANGE);
                GUEST_CALL(JslGuest(cpu, 0xdb51, AT(KdcHleMultiplySignedByByte)));
                LdaAbs(cpu, 0xdb55, PRODUCT_MID);
                AddAbs(cpu, 0xdb58, VELOCITY_Y);
                StaAbs(cpu, 0xdb5c, VELOCITY_Y);
            }
            LdaAbs(cpu, 0xdb5f, VELOCITY_Z);
            if (!Beq(cpu, 0xdb62)) {
                LdxDp(cpu, 0xdb64, CHANGE);
                GUEST_CALL(JslGuest(cpu, 0xdb66, AT(KdcHleMultiplySignedByByte)));
                LdaAbs(cpu, 0xdb6a, PRODUCT_MID);
                AddAbs(cpu, 0xdb6d, VELOCITY_Z);
                StaAbs(cpu, 0xdb71, VELOCITY_Z);
            }
        }
    }
    return Rts(cpu, 0xdb74);
}

const KdcRoutine kdc_abilities_routines[] = {
    { 0x82c875, 3, 0, CheckAbilityActivation, RESUMES(0xc8d2) },
    { 0x82c920, 3, 0, StartNothing, NULL },
    { 0x82c921, 3, 0, StoneStart, NULL },
    { 0x82c965, 3, 0, ParasolStart, RESUMES(0xc9ab) },
    { 0x82c9b3, 2, 0, SpeedHalve, NULL },
    { 0x82c9d4, 3, 0, FireballStart, RESUMES(0xca47) },
    { 0x82ca72, 2, 0, FireballVelocity, NULL },
    { 0x82caa5, 3, 0, NeedleStart, NULL },
    { 0x82cb01, 3, 0, TornadoStart, NULL },
    { 0x82cb77, 3, 0, WheelStart, NULL },
    { 0x82cbeb, 2, 0, WheelVelocity, NULL },
    { 0x82cc0e, 3, 0, SparkStart, NULL },
    { 0x82cc43, 3, 0, HiJumpStart, RESUMES(0xcc66) },
    { 0x82ccae, 3, 0, FreezeStart, NULL },
    { 0x82cce5, 3, 0, UfoStart, RESUMES(0xcd98, 0xcda3, 0xcdae) },
    { 0x82cdbb, 3, 0, AbilityUpdate, NULL },
    { 0x82cdff, 3, 0, AirbornePlain, NULL },
    { 0x82ce2b, 3, 0, StoneFalls, NULL },
    { 0x82ce97, 3, 0, ParasolFlies, NULL },
    { 0x82cf3b, 2, 0, ParasolOpenOrClose, NULL },
    { 0x82cf91, 3, 0, FireballFlies, NULL },
    { 0x82cf99, 3, 0, FireballRuns, NULL },
    { 0x82d030, 3, 0, NeedleFalls, NULL },
    { 0x82d04c, 3, 0, TornadoFlies, NULL },
    { 0x82d05a, 3, 0, WheelFlies, NULL },
    { 0x82d115, 3, 0, WheelCrashes, NULL },
    { 0x82d136, 3, 0, WheelEnds, NULL },
    { 0x82d152, 2, 0, WheelDrag, NULL },
    { 0x82d17d, 2, 0, WheelOnCurrent, NULL },
    { 0x82d197, 2, 0, WheelSetSpeed, NULL },
    { 0x82d1a9, 2, 0, WheelKeepSpeed, NULL },
    { 0x82d1aa, 3, 0, SparkFlies, NULL },
    { 0x82d1b9, 3, 0, HiJumpFlies, NULL },
    { 0x82d1fc, 3, 0, FreezeFlies, NULL },
    { 0x82d208, 3, 0, UfoFlies, RESUMES(0xd27d) },
    { 0x82d388, 2, 0, UfoOverEdge, NULL },
    { 0x82d405, 0, 0, SlopeAheadTest, NULL },
    { 0x82d429, 2, 0, SlopeHigh2, NULL },
    { 0x82d433, 2, 0, SlopeHigh3, NULL },
    { 0x82d43d, 2, 0, SlopeHigh0, NULL },
    { 0x82d444, 2, 0, SlopeHigh1, NULL },
    { 0x82d44e, 2, 0, SlopeHigh23, NULL },
    { 0x82d45d, 2, 0, SlopeHigh30, NULL },
    { 0x82d469, 2, 0, SlopeHigh01, NULL },
    { 0x82d475, 2, 0, SlopeHigh12, NULL },
    { 0x82d484, 2, 0, UfoHeightTest, NULL },
    { 0x82d4a6, 2, 0, UfoEndTest, NULL },
    { 0x82d4d3, 2, 0, UfoThrownUp, NULL },
    { 0x82d4d9, 2, 0, UfoEnds, NULL },
    { 0x82d4fc, 2, 0, UfoOnFloorEvent, NULL },
    { 0x82d515, 2, 0, EndUfoFlightOnB, NULL },
    { 0x82d588, 3, 0, RollingPlain, NULL },
    { 0x82d591, 3, 0, StoneOnGround, NULL },
    { 0x82d5e9, 3, 0, ParasolOnGround, NULL },
    { 0x82d629, 3, 0, FireballOnGround, NULL },
    { 0x82d643, 3, 0, NeedleOnGround, NULL },
    { 0x82d65f, 3, 0, TornadoOnGround, NULL },
    { 0x82d7a8, 3, 0, WheelOnGround, NULL },
    { 0x82d826, 3, 0, SparkOnGround, NULL },
    { 0x82d827, 3, 0, HiJumpOnGround, NULL },
    { 0x82d82a, 3, 0, FreezeOnGround, NULL },
    { 0x82d893, 3, 0, UfoOnGround, NULL },
    { 0x82d8fc, 3, 0, AbilityEnds, NULL },
    { 0x82d923, 2, 0, AbilityDrowns, NULL },
    { 0x82d94f, 2, 0, WasOnCurrent, NULL },
    { 0x82d954, 2, 0, IsOnCurrent, NULL },
    { 0x82d957, 2, 0, IsCurrent, NULL },
    { 0x82d96a, 2, 0, IsCarriedByBelt, NULL },
    { 0x82d986, 2, 0, IsOnSpinner, NULL },
    { 0x82d997, 2, 0, SandFlies, NULL },
    { 0x82d9c2, 3, 0, IceMelts, NULL },
    { 0x82d9d2, 0, 0, AbilityAnnounce, NULL },
    { 0x82da15, 3, 0, AnnounceParasol, NULL },
    { 0x82da24, 3, 0, AnnounceBySide, RESUMES(0xda28) },
    { 0x82da2a, 3, 0, AnnounceByHeading, NULL },
    { 0x82da2d, 3, 0, AnnounceWait, RESUMES(0xda44) },
    { 0x82da51, 2, 0, BounceControl, NULL },
    { 0x82db20, 2, 0, BounceChange, NULL },
};
const unsigned kdc_abilities_routine_count =
    sizeof(kdc_abilities_routines) / sizeof(kdc_abilities_routines[0]);
