/* The shot, from the launch until both balls lie still: $82:BFBC-$82:C851, with the scene
 * of a lost life ($82:E1EE) and the save and return of both balls ($82:F399-$82:F4FC).
 *
 * Every frame moves player 1's ball and then player 2's: load its record, one step of the
 * physics, its ability and its reaction, camera and shadow, store the record. Then the two
 * balls may touch, and the frame is shown. docs/shot-and-abilities.md. */
#include "character_archetypes.h"
#include "decomp_course_scenes.h"
#include "decomp_player_state.h"
#include "decomp_shot_state.h"
#include "decomp_scene_memory.h"
#include "haptic_points.h"

enum {

    /* The state to which a ball returns that fell off the course, per player. */
    RETURN_WORDS = 0xda7c,

    /* Direct page of $82:E7B0: two spheres at $00 and $20, each with position (12 bytes),
     * radius, mass, velocity and new velocity; then how far they are apart. The names are
     * those of src/decomp_obstacle.c: the first sphere is the ball, the second the object. */
    SPHERE_RADIUS = 0x0c, MASS_A = 0x0e, IN_X = 0x10, IN_Y = 0x12, IN_Z = 0x14,
    NEXT_SPHERE = 0x20, MASS_B = 0x2e, OBJ_X = 0x30, OBJ_Y = 0x32, OBJ_Z = 0x34,
    APART_X = 0x40, APART_Y = 0x44, APART_Z = 0x48,      /* two words each */
    DISTANCE_X = 0x4c, DISTANCE_Y = 0x50, DISTANCE_Z = 0x54,
    NEW_VELOCITY_X = 0x16, NEW_VELOCITY_Y = 0x18, NEW_VELOCITY_Z = 0x1a,
    WAITING_VELOCITY_X = 0x36, WAITING_VELOCITY_Y = 0x38, WAITING_VELOCITY_Z = 0x3a,
    /* Direct page: half a distance above; and the place that KdcHleProjectPosition projects. */
    HALF_DISTANCE = 0x00,
    PROJECT_X_FRACTION = 0x40, PROJECT_X_CELL = 0x42, PROJECT_Y_FRACTION = 0x44,
    PROJECT_Y_CELL = 0x46, PROJECT_Z_FRACTION = 0x48, PROJECT_Z_LEVEL = 0x4a,
    SCENE_PAGE = 0x1e00,                         /* where the direct page is in memory */

    BALL_RADIUS = 0x2800,                        /* of the test between the balls */
    HOP_ALONG = 0x3e8, HOP_LIFT = 0x400, BUMP_LIFT = 0xa00, SPARK_SPEED = 0x1f40,
};

#define FALL_ENERGY 0x80dd5eu                    /* energy that a fall costs with two players */
/* Words per effect of the waiting player's ball: rows with a byte per effect of the other. */
#define CONTACT_ENERGY 0x82c41eu
#define TURN_RESPONSES 0x82c6bau
#define WAITING_RESPONSES 0x82c728u
/* The routines that these numbers stand for, words in bank $82. */
#define TURN_RESPONSE_ROUTINES 0xc4acu
#define WAITING_RESPONSE_ROUTINES 0xc607u

/* A ball's saved record that a return needs, in the order of the copy. */
static const uint16_t kReturnFields[] = {
    PLAYER_FELL_OUT, PLAYER_AIM, PLAYER_LOFT, PLAYER_SPIN_SIDE, PLAYER_SPIN_AHEAD, PLAYER_ABILITY,
    PLAYER_IN_WATER, PLAYER_X_FRACTION, PLAYER_X_CELL, PLAYER_Y_FRACTION, PLAYER_Y_CELL,
    PLAYER_Z_FRACTION, PLAYER_Z_LEVEL, PLAYER_LAYER, PLAYER_PRIORITY,
    0xd966,                                      /* PLAYER_PRIORITY's neighbor; no reader is known */
    PLAYER_OCCLUSION,
    PLAYER_VIEW_X, PLAYER_VIEW_Y, SHADOW_SHAPE, PLAYER_SHADOW_PRIORITY,
    0xd99e,                                      /* nothing else in the game uses it */
    SHADOW_X, SHADOW_Y,
};
enum { RETURN_FIELD_COUNT = sizeof(kReturnFields) / sizeof(kReturnFields[0]) };

/* Both balls into the spheres of $82:E701. */
static void BallsToSpheres(CpuState *cpu, uint16_t pc) {
    static const uint16_t kPosition[] = { PLAYER_X_FRACTION, PLAYER_X_CELL, PLAYER_Y_FRACTION,
                                          PLAYER_Y_CELL, PLAYER_Z_FRACTION, PLAYER_Z_LEVEL };
    for (unsigned player = 0; player < 2; ++player) {
        for (unsigned i = 0; i < 6; ++i, pc += 5) {
            LdaAbs(cpu, pc, (uint16_t)(kPosition[i] + 2 * player));
            StaDp(cpu, (uint16_t)(pc + 3), (uint8_t)(NEXT_SPHERE * player + 2 * i));
        }
        SetDp(cpu, pc, (uint8_t)(NEXT_SPHERE * player + SPHERE_RADIUS), BALL_RADIUS);
        pc += 5;
    }
}

static RecompReturn BallsTouchAtStart(CpuState *cpu);
static RecompReturn LaunchEffects(CpuState *cpu);
static RecompReturn HurtTimes(CpuState *cpu);
static RecompReturn BothStopped(CpuState *cpu);
static RecompReturn ContactStars(CpuState *cpu);
static RecompReturn Halfway(CpuState *cpu);
static RecompReturn TurnBallTurnsBack(CpuState *cpu);
static RecompReturn TurnBallStays(CpuState *cpu);
static RecompReturn ReturnPointSave(CpuState *cpu);
static RecompReturn ReturnPointLoad(CpuState *cpu);

/* $82:BFBC: the whole shot. SHOT_CUT_SHORT lets a boss end it early. */
static RecompReturn ShotRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The camera starts from the ball or from where the player looked around. */
    LdaAbs(cpu, 0xbfbc, SHOT_CAMERA_X);
    SubAbs(cpu, 0xbfbf, BALL_PICTURE_X);
    StaAbs(cpu, 0xbfc3, CAMERA_OFFSET_X);
    LdaAbs(cpu, 0xbfc6, SHOT_CAMERA_Y);
    SubAbs(cpu, 0xbfc9, BALL_PICTURE_Y);
    StaAbs(cpu, 0xbfcd, CAMERA_OFFSET_Y);
    GUEST_CALL(JsrBody(cpu, 0xbfd0, BallsTouchAtStart));
    LdaAbs(cpu, 0xbfd3, FINAL_BATTLE);
    if (!Bne(cpu, 0xbfd6)) {
        /* A shot costs energy, except in the final battle. */
        LdaAbs(cpu, 0xbfd8, TURN_PLAYER);
        GUEST_CALL(JslGuest(cpu, 0xbfdb, AT(KdcHleFloorHudEventHurt)));
    }
    LdxAbs(cpu, 0xbfdf, TURN_PLAYER);
    LdyAbsX(cpu, 0xbfe2, PLAYER_VIEW_Y);
    LdaAbsX(cpu, 0xbfe5, PLAYER_VIEW_X);
    Tax(cpu, 0xbfe8);
    LdaImm(cpu, 0xbfe9, TASK_SHOT_PUFF);
    GUEST_CALL(JslGuest(cpu, 0xbfec, AT(KdcHleTaskCreateWorld)));
    /* Full power has its own sound and flash. */
    LdaAbs(cpu, 0xbff0, POWER);
    CmpAbs(cpu, 0xbff3, POWER_MAX);
    if (!Beq(cpu, 0xbff6)) {
        GUEST_CALL(PlaySound(cpu, 0xbff8, 0x18));
        LdaImm(cpu, 0xbfff, 2);
        JSL_AWAY(0xc002, AT(WaitFrames));
        Bra(cpu, 0xc006);
    } else {
        GUEST_CALL(PlaySound(cpu, 0xc008, 0x19));
        LdaImm(cpu, 0xc00f, 2);
        JSL_AWAY(0xc012, AT(WaitFrames));
        GUEST_CALL(CreateTask(cpu, 0xc016, TASK_FULL_POWER));
        Tyx(cpu, 0xc01d);
        StzAbsX(cpu, 0xc01e, TASK_CLONE_NUMBER);
    }
    GUEST_CALL(JsrBody(cpu, 0xc021, LaunchEffects));
    SetAbs(cpu, 0xc024, SHOT_STARTED, 2);
    StzAbs(cpu, 0xc02a, 0xd748);
    StzAbs(cpu, 0xc02d, PLAYER_ABILITY_TIMER);
    StzAbs(cpu, 0xc030, PLAYER_ABILITY_TIMER + PLAYER_2);
    for (;;) {
        /* Player 1's ball. One that lies still is skipped. */
        LdaAbs(cpu, 0xc033, PLAYER_STOPPED);
        if (!Beq(cpu, 0xc036)) {
            SetAbs(cpu, 0xc038, PLAYER_ROLL_MODE, 0xffff);
            JmpAbs(cpu, 0xc03e);
        } else {
            SetAbs(cpu, 0xc041, LIVE_PLAYER_INDEX, 0);
            StaAbs(cpu, 0xc047, LIVE_PLAYER);
            IncA(cpu, 0xc04a);
            StaAbs(cpu, 0xc04b, OTHER_PLAYER_INDEX);
            AslA(cpu, 0xc04e);
            StaAbs(cpu, 0xc04f, OTHER_PLAYER);
            GUEST_CALL(JslGuest(cpu, 0xc052, AT(KdcHlePlayerStateLoad)));
            GUEST_CALL(JslGuest(cpu, 0xc056, AT(KdcHleBallStep)));
            GUEST_CALL(JslBody(cpu, 0xc05a, BattleBallHitsBoss));
            JSL_AWAY(0xc05e, AT(AbilityUpdate));
            JSL_AWAY(0xc062, AT(ReactionUpdate));
            GUEST_CALL(JslBody(cpu, 0xc066, BallPictureUpdate));
            GUEST_CALL(JslBody(cpu, 0xc06a, BallShadowUpdate));
            GUEST_CALL(JslGuest(cpu, 0xc06e, AT(KdcHleTerrainOcclusionClassify)));
            GUEST_CALL(JslBody(cpu, 0xc072, BallStopTest));
            JSL_AWAY(0xc076, AT(CheckAbilityActivation));
            /* It fell off the course in this step. With two players that costs energy. */
            LdaAbs(cpu, 0xc07a, FELL_OUT);
            AndAbs(cpu, 0xc07d, PLAYER_FELL_OUT);
            AndImm(cpu, 0xc080, 1);
            if (!Bne(cpu, 0xc083)) {
                LdaAbs(cpu, 0xc085, FELL_OUT);
                AndImm(cpu, 0xc088, 1);
                if (!Beq(cpu, 0xc08b)) {
                    LdaAbs(cpu, 0xc08d, TWO_PLAYER);
                    if (!Beq(cpu, 0xc090)) {
                        LdaLong(cpu, 0xc092, FALL_ENERGY);
                        Tax(cpu, 0xc096);
                        LdaImm(cpu, 0xc097, 0);
                        GUEST_CALL(JsrBody(cpu, 0xc09a, HurtTimes));
                    }
                }
            }
            GUEST_CALL(JslBody(cpu, 0xc09d, BallEdgeStar));
            GUEST_CALL(JslGuest(cpu, 0xc0a1, AT(KdcHlePlayerStateStore)));
            LdxImm(cpu, 0xc0a5, 0);
            /* A foe hit it: start the reaction it asked for. */
            LdaAbs(cpu, 0xc0a8, PLAYER_REACTION);
            if (!Beq(cpu, 0xc0ab)) {
                JSL_AWAY(0xc0ad, AT(ReactionStart));
                StzAbs(cpu, 0xc0b1, PLAYER_REACTION);
            }
            /* BALL_OCCLUSION belongs to the ball on turn. */
            LdaAbs(cpu, 0xc0b4, TURN);
            if (!Bne(cpu, 0xc0b7)) {
                LdaAbs(cpu, 0xc0b9, PLAYER_OCCLUSION);
                StaAbs(cpu, 0xc0bc, BALL_OCCLUSION);
            }
        }
        /* The same for player 2's ball. */
        LdaAbs(cpu, 0xc0bf, PLAYER_STOPPED + PLAYER_2);
        if (!Beq(cpu, 0xc0c2)) {
            SetAbs(cpu, 0xc0c4, PLAYER_ROLL_MODE + PLAYER_2, 0xffff);
            Bra(cpu, 0xc0ca);
        } else {
            SetAbs(cpu, 0xc0cc, LIVE_PLAYER_INDEX, 1);
            AslA(cpu, 0xc0d2);
            StaAbs(cpu, 0xc0d3, LIVE_PLAYER);
            SetAbs(cpu, 0xc0d6, OTHER_PLAYER_INDEX, 0);
            StaAbs(cpu, 0xc0dc, OTHER_PLAYER);
            GUEST_CALL(JslGuest(cpu, 0xc0df, AT(KdcHlePlayerStateLoad)));
            GUEST_CALL(JslGuest(cpu, 0xc0e3, AT(KdcHleBallStep)));
            JSL_AWAY(0xc0e7, AT(AbilityUpdate));
            JSL_AWAY(0xc0eb, AT(ReactionUpdate));
            GUEST_CALL(JslBody(cpu, 0xc0ef, BallPictureUpdate));
            GUEST_CALL(JslBody(cpu, 0xc0f3, BallShadowUpdate));
            GUEST_CALL(JslGuest(cpu, 0xc0f7, AT(KdcHleTerrainOcclusionClassify)));
            GUEST_CALL(JslBody(cpu, 0xc0fb, BallStopTest));
            JSL_AWAY(0xc0ff, AT(CheckAbilityActivation));
            LdaAbs(cpu, 0xc103, FELL_OUT);
            AndAbs(cpu, 0xc106, PLAYER_FELL_OUT + PLAYER_2);
            AndImm(cpu, 0xc109, 1);
            if (!Bne(cpu, 0xc10c)) {
                LdaAbs(cpu, 0xc10e, FELL_OUT);
                AndImm(cpu, 0xc111, 1);
                if (!Beq(cpu, 0xc114)) {
                    LdaLong(cpu, 0xc116, FALL_ENERGY);
                    Tax(cpu, 0xc11a);
                    LdaImm(cpu, 0xc11b, 2);
                    GUEST_CALL(JsrBody(cpu, 0xc11e, HurtTimes));
                }
            }
            GUEST_CALL(JslBody(cpu, 0xc121, BallEdgeStar));
            GUEST_CALL(JslGuest(cpu, 0xc125, AT(KdcHlePlayerStateStore)));
            LdaAbs(cpu, 0xc129, PLAYER_REACTION + PLAYER_2);
            if (!Beq(cpu, 0xc12c)) {
                JSL_AWAY(0xc12e, AT(ReactionStart));
                StzAbs(cpu, 0xc132, PLAYER_REACTION + PLAYER_2);
            }
            LdaAbs(cpu, 0xc135, TURN);
            if (!Beq(cpu, 0xc138)) {
                LdaAbs(cpu, 0xc13a, PLAYER_OCCLUSION + PLAYER_2);
                StaAbs(cpu, 0xc13d, BALL_OCCLUSION);
            }
        }
        /* Two players: the balls against each other. */
        LdaAbs(cpu, 0xc140, TWO_PLAYER);
        if (!Beq(cpu, 0xc143)) {
            JSL_AWAY(0xc145, AT(BallsContact));
            GUEST_CALL(JslBody(cpu, 0xc149, NoEnergyMarksUpdate));
        }
        JSL_AWAY(0xc14d, AT(WaitForFrame));
        LdaAbs(cpu, 0xc151, SHOT_CUT_SHORT);
        if (Bne(cpu, 0xc154)) goto cut_short;
        GUEST_CALL(JsrBody(cpu, 0xc156, BothStopped));
        if (Bne(cpu, 0xc159)) break;
        JmpAbs(cpu, 0xc15b);
    }
    Bra(cpu, 0xc15e);
    goto let_scenes_finish;
cut_short:
    /* Ended early: the ball of the player on turn stops here. */
    LdxAbs(cpu, 0xc160, TURN_PLAYER);
    StzAbsX(cpu, 0xc163, PLAYER_VELOCITY_X);
    StzAbsX(cpu, 0xc166, PLAYER_VELOCITY_Y);
    StzAbsX(cpu, 0xc169, PLAYER_VELOCITY_Z);
    StzAbsX(cpu, 0xc16c, PLAYER_AIRBORNE);
    StzAbsX(cpu, 0xc16f, PLAYER_SPINNING);
    do {
    let_scenes_finish:
        JSL_AWAY(0xc172, AT(WaitForFrame));
        /* Whatever still plays on the course may finish. */
        LdaAbs(cpu, 0xc176, LAST_SCENE_BUSY);
    } while (Bne(cpu, 0xc179));
    return Rtl(cpu, 0xc17b);
    }
}

/* $82:C17C: A and the zero flag: have both balls stopped? The two tests before are left over. */
static RecompReturn BothStopped(CpuState *cpu) {
    LdaAbs(cpu, 0xc17c, PLAYER_STOPPED);
    (void)Beq(cpu, 0xc17f);
    LdaAbs(cpu, 0xc181, PLAYER_STOPPED + PLAYER_2);
    (void)Beq(cpu, 0xc184);
    LdaAbs(cpu, 0xc186, PLAYER_STOPPED);
    AndAbs(cpu, 0xc189, PLAYER_STOPPED + PLAYER_2);
    return Rts(cpu, 0xc18c);
}

/* $82:C18D: the player at word offset A loses X points of energy. */
static RecompReturn HurtTimes(CpuState *cpu) {
    do {
        Phx(cpu, 0xc18d);
        Pha(cpu, 0xc18e);
        GUEST_CALL(JslGuest(cpu, 0xc18f, AT(KdcHleFloorHudEventHurt)));
        Pla(cpu, 0xc193);
        Plx(cpu, 0xc194);
        Dex(cpu, 0xc195);
    } while (Bne(cpu, 0xc196));
    return Rts(cpu, 0xc198);
}

/* $82:C199: do the balls touch? Then find their new velocities, and let each respond in the
 * way that the abilities of both call for. BALLS_TOUCH stays set until they are apart. */
static RecompReturn BallsContact(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* A ball that fell off or is in the cup touches nothing. */
    LdaAbs(cpu, 0xc199, PLAYER_FELL_OUT);
    OraAbs(cpu, 0xc19c, PLAYER_FELL_OUT + PLAYER_2);
    AndImm(cpu, 0xc19f, 0x8001);
    if (!Beq(cpu, 0xc1a2)) return Rtl(cpu, 0xc1a4);
    LdaAbs(cpu, 0xc1a5, PLAYER_SINKING);
    OraAbs(cpu, 0xc1a8, PLAYER_SINKING + PLAYER_2);
    if (!Beq(cpu, 0xc1ab)) return Rtl(cpu, 0xc1ad);
    BallsToSpheres(cpu, 0xc1ae);
    GUEST_CALL(JslGuest(cpu, 0xc1f4, AT(KdcHleObstacleSphereTest)));
    if (!Bcs(cpu, 0xc1f8)) {
        StzAbs(cpu, 0xc1fa, BALLS_TOUCH);
        StzAbs(cpu, 0xc1fd, BALL_CONTACT);
        return Rtl(cpu, 0xc200);
    }
    LdaAbs(cpu, 0xc201, BALLS_TOUCH);
    OraAbs(cpu, 0xc204, CONTACTS_OFF);
    if (Bne(cpu, 0xc207)) return Rtl(cpu, 0xc200);
    IncAbs(cpu, 0xc209, BALLS_TOUCH);
    IncAbs(cpu, 0xc20c, BALL_CONTACT);
    /* Both masses are 1. */
    LdxAbs(cpu, 0xc20f, TURN_PLAYER);
    LdyAbs(cpu, 0xc212, WAITING_PLAYER);
    LdaAbsX(cpu, 0xc215, PLAYER_VELOCITY_X);
    StaDp(cpu, 0xc218, IN_X);
    LdaAbsX(cpu, 0xc21a, PLAYER_VELOCITY_Y);
    StaDp(cpu, 0xc21d, IN_Y);
    LdaAbsX(cpu, 0xc21f, PLAYER_VELOCITY_Z);
    StaDp(cpu, 0xc222, IN_Z);
    LdaAbsY(cpu, 0xc224, PLAYER_VELOCITY_X);
    StaDp(cpu, 0xc227, OBJ_X);
    LdaAbsY(cpu, 0xc229, PLAYER_VELOCITY_Y);
    StaDp(cpu, 0xc22c, OBJ_Y);
    LdaAbsY(cpu, 0xc22e, PLAYER_VELOCITY_Z);
    StaDp(cpu, 0xc231, OBJ_Z);
    SetDp(cpu, 0xc233, MASS_A, 1);
    StaDp(cpu, 0xc238, MASS_B);
    GUEST_CALL(JslGuest(cpu, 0xc23a, AT(KdcHleObstacleSphereCollision)));
    GUEST_CALL(JsrBody(cpu, 0xc23e, ContactStars));
    JSR_AWAY(0xc241, AT(ContactDamage));
    JSR_AWAY(0xc244, AT(TurnBallRespond));
    JSR_AWAY(0xc247, AT(WaitingBallRespond));
    /* Stone and needle last for two contacts. */
    LdxAbs(cpu, 0xc24a, WAITING_PLAYER);
    LdaAbsX(cpu, 0xc24d, PLAYER_EFFECT);
    CmpImm(cpu, 0xc250, STONE);
    if (!Beq(cpu, 0xc253)) {
        CmpImm(cpu, 0xc255, NEEDLE);
        if (Bne(cpu, 0xc258)) goto test_turn_ball;
    }
    DecAbs(cpu, 0xc25a, CONTACTS_LEFT);
    if (!Bne(cpu, 0xc25d)) {
        SetAbsX(cpu, 0xc25f, PLAYER_POSE, POSE_ROLLING);
        Bra(cpu, 0xc265);
        goto effect_ends;
    test_turn_ball:
        LdxAbs(cpu, 0xc267, TURN_PLAYER);
        LdaAbsX(cpu, 0xc26a, PLAYER_EFFECT);
        CmpImm(cpu, 0xc26d, STONE);
        if (!Beq(cpu, 0xc270)) {
            CmpImm(cpu, 0xc272, NEEDLE);
            if (Bne(cpu, 0xc275)) return Rtl(cpu, 0xc29d);
        }
        DecAbs(cpu, 0xc277, CONTACTS_LEFT);
        if (!Bne(cpu, 0xc27a)) {
            SetAbsX(cpu, 0xc27c, PLAYER_POSE, POSE_ROLLING);
            StzAbsX(cpu, 0xc282, PLAYER_STOPPED);
        effect_ends:
            SetAbsX(cpu, 0xc285, PLAYER_EFFECT, NO_EFFECT);
            StaAbsX(cpu, 0xc28b, PLAYER_LAST_EFFECT);
            SetAbsX(cpu, 0xc28e, SPRITE_FRAME_A, 0);
            StaAbsX(cpu, 0xc294, PLAYER_LAYER);
            SetAbs(cpu, 0xc297, CONTACTS_LEFT, 2);
        }
    }
    return Rtl(cpu, 0xc29d);
    }
}

/* $82:C29E: balls that touch before the shot do not collide until they have parted. */
static RecompReturn BallsTouchAtStart(CpuState *cpu) {
    StzAbs(cpu, 0xc29e, BALLS_TOUCH);
    LdaAbs(cpu, 0xc2a1, TWO_PLAYER);
    if (!Beq(cpu, 0xc2a4)) {
        BallsToSpheres(cpu, 0xc2a6);
        GUEST_CALL(JslGuest(cpu, 0xc2ec, AT(KdcHleObstacleSphereTest)));
        if (!Bcc(cpu, 0xc2f0)) IncAbs(cpu, 0xc2f2, BALLS_TOUCH);
    }
    return Rts(cpu, 0xc2f5);
}

/* $82:C2F6: stars where the balls touch, halfway between them, and a splash under water. */
static RecompReturn ContactStars(CpuState *cpu) {
    KDC_HAPTIC(cpu, KDC_HAPTIC_BALL_HIT);
    /* The sphere test left the distance along each axis, and its sign in the high word of
     * APART. The point that is projected overwrites the latter. */
    LdaDp(cpu, 0xc2f6, DISTANCE_X);
    LsrA(cpu, 0xc2f8);
    StaDp(cpu, 0xc2f9, HALF_DISTANCE);
    LdaAbs(cpu, 0xc2fb, PLAYER_X_FRACTION + PLAYER_2);
    LdxAbs(cpu, 0xc2fe, PLAYER_X_CELL + PLAYER_2);
    LdyDp(cpu, 0xc301, APART_X + 2);
    GUEST_CALL(JsrBody(cpu, 0xc303, Halfway));
    StaDp(cpu, 0xc306, PROJECT_X_CELL);
    StyDp(cpu, 0xc308, PROJECT_X_FRACTION);
    LdaDp(cpu, 0xc30a, DISTANCE_Y);
    LsrA(cpu, 0xc30c);
    StaDp(cpu, 0xc30d, HALF_DISTANCE);
    LdaAbs(cpu, 0xc30f, PLAYER_Y_FRACTION + PLAYER_2);
    LdxAbs(cpu, 0xc312, PLAYER_Y_CELL + PLAYER_2);
    LdyDp(cpu, 0xc315, APART_Y + 2);
    GUEST_CALL(JsrBody(cpu, 0xc317, Halfway));
    StaDp(cpu, 0xc31a, PROJECT_Y_CELL);
    StyDp(cpu, 0xc31c, PROJECT_Y_FRACTION);
    LdaDp(cpu, 0xc31e, DISTANCE_Z);
    LsrA(cpu, 0xc320);
    StaDp(cpu, 0xc321, HALF_DISTANCE);
    LdaAbs(cpu, 0xc323, PLAYER_Z_FRACTION + PLAYER_2);
    LdxAbs(cpu, 0xc326, PLAYER_Z_LEVEL + PLAYER_2);
    LdyDp(cpu, 0xc329, APART_Z + 2);
    GUEST_CALL(JsrBody(cpu, 0xc32b, Halfway));
    StaDp(cpu, 0xc32e, PROJECT_Z_LEVEL);
    StyDp(cpu, 0xc330, PROJECT_Z_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xc332, AT(KdcHleProjectPosition)));
    LdxAbs(cpu, 0xc336, WORLD_X);
    LdyAbs(cpu, 0xc339, WORLD_Y);
    LdaImm(cpu, 0xc33c, TASK_BALLS_CLASH);
    GUEST_CALL(JslGuest(cpu, 0xc33f, AT(KdcHleTaskCreateWorldFlipped)));
    LdaAbs(cpu, 0xc343, LIVE_PLAYER);
    StaAbsY(cpu, 0xc346, TASK_PLAYER);
    /* Player 1's ball twice: the second was probably meant to be player 2's. */
    LdaAbs(cpu, 0xc349, PLAYER_IN_WATER);
    AndAbs(cpu, 0xc34c, PLAYER_IN_WATER);
    if (!Beq(cpu, 0xc34f)) {
        LdxAbs(cpu, 0xc351, WORLD_X);
        LdyAbs(cpu, 0xc354, WORLD_Y);
        LdaImm(cpu, 0xc357, TASK_CLASH_SPLASH);
        GUEST_CALL(JslGuest(cpu, 0xc35a, AT(KdcHleTaskCreateWorldFlipped)));
        SetAbsY(cpu, 0xc35e, TASK_WORD_B, 1);
        LdxAbs(cpu, 0xc364, WORLD_X);
        LdyAbs(cpu, 0xc367, WORLD_Y);
        LdaImm(cpu, 0xc36a, TASK_CLASH_SPLASH);
        GUEST_CALL(JslGuest(cpu, 0xc36d, AT(KdcHleTaskCreateWorldFlipped)));
        SetAbsY(cpu, 0xc371, TASK_WORD_B, 8);
        LdxAbs(cpu, 0xc377, WORLD_X);
        LdyAbs(cpu, 0xc37a, WORLD_Y);
        LdaImm(cpu, 0xc37d, TASK_CLASH_SPLASH);
        GUEST_CALL(JslGuest(cpu, 0xc380, AT(KdcHleTaskCreateWorldFlipped)));
        SetAbsY(cpu, 0xc384, TASK_WORD_B, 0xc);
        LdxAbs(cpu, 0xc38a, WORLD_X);
        LdyAbs(cpu, 0xc38d, WORLD_Y);
        LdaImm(cpu, 0xc390, TASK_CLASH_SPLASH);
        GUEST_CALL(JslGuest(cpu, 0xc393, AT(KdcHleTaskCreateWorldFlipped)));
        SetAbsY(cpu, 0xc397, TASK_WORD_B, 4);
    }
    return Rts(cpu, 0xc39d);
}

/* $82:C39E: Y and A = coordinate X:A of ball 2 moved by HALF_DISTANCE towards ball 1;
 * the sign flag tells the direction. */
static RecompReturn Halfway(CpuState *cpu) {
    if (!Bmi(cpu, 0xc39e)) {
        SubDp(cpu, 0xc3a0, HALF_DISTANCE);
        Tay(cpu, 0xc3a3);
        Txa(cpu, 0xc3a4);
        SbcImm(cpu, 0xc3a5, 0);
        return Rts(cpu, 0xc3a8);
    }
    AddDp(cpu, 0xc3a9, HALF_DISTANCE);
    Tay(cpu, 0xc3ac);
    Txa(cpu, 0xc3ad);
    AdcImm(cpu, 0xc3ae, 0);
    return Rts(cpu, 0xc3b1);
}

/* $82:C3B2: who loses energy, by the abilities of both. Without any ability on either side the
 * players exchange the abilities they hold. */
static RecompReturn ContactDamage(CpuState *cpu) {
    enum { TURN_ABILITY = 0xba, ROW = 0xbc };
    GUEST_RESUMABLE {
    SetDp(cpu, 0xc3b2, ROW + 2, 0x82);
    LdxAbs(cpu, 0xc3b7, WAITING_PLAYER);
    LdaAbsX(cpu, 0xc3ba, PLAYER_EFFECT);
    LdaWordTable(cpu, 0xc3bd, CONTACT_ENERGY);
    StaDp(cpu, 0xc3c3, ROW);
    LdxAbs(cpu, 0xc3c5, TURN_PLAYER);
    LdyAbsX(cpu, 0xc3c8, PLAYER_EFFECT);
    LdaDpLongY(cpu, 0xc3cb, ROW);
    /* With bit 7 the player on turn pays, by the low bits; otherwise the other one. */
    AndImm(cpu, 0xc3cd, 0xff);
    if (!Beq(cpu, 0xc3d0)) {
        Tax(cpu, 0xc3d2);
        AndImm(cpu, 0xc3d3, 0x80);
        if (!Beq(cpu, 0xc3d6)) {
            Txa(cpu, 0xc3d8);
            AndImm(cpu, 0xc3d9, 0xf);
            do {
                Pha(cpu, 0xc3dc);
                LdaAbs(cpu, 0xc3dd, TURN_PLAYER);
                GUEST_CALL(JslGuest(cpu, 0xc3e0, AT(KdcHleFloorHudEventHurt)));
                Pla(cpu, 0xc3e4);
                DecA(cpu, 0xc3e5);
            } while (Bne(cpu, 0xc3e6));
            GUEST_CALL(JslBody(cpu, 0xc3e8, NoEnergyMarksUpdate));
            Bra(cpu, 0xc3ec);
        } else {
            Txa(cpu, 0xc3ee);
            do {
                Pha(cpu, 0xc3ef);
                LdaAbs(cpu, 0xc3f0, WAITING_PLAYER);
                GUEST_CALL(JslGuest(cpu, 0xc3f3, AT(KdcHleFloorHudEventHurt)));
                Pla(cpu, 0xc3f7);
                DecA(cpu, 0xc3f8);
            } while (Bne(cpu, 0xc3f9));
        }
    }
    /* No ability on either ball. */
    LdaAbs(cpu, 0xc3fb, PLAYER_EFFECT);
    OraAbs(cpu, 0xc3fe, PLAYER_EFFECT + PLAYER_2);
    if (!Bne(cpu, 0xc401)) {
        JSL_AWAY(0xc403, AT(PortraitsExchange));
        LdxAbs(cpu, 0xc407, TURN_PLAYER);
        LdyAbs(cpu, 0xc40a, WAITING_PLAYER);
        LdaAbsX(cpu, 0xc40d, PLAYER_ABILITY);
        StaDp(cpu, 0xc410, TURN_ABILITY);
        LdaAbsY(cpu, 0xc412, PLAYER_ABILITY);
        StaAbsX(cpu, 0xc415, PLAYER_ABILITY);
        LdaDp(cpu, 0xc418, TURN_ABILITY);
        StaAbsY(cpu, 0xc41a, PLAYER_ABILITY);
    }
    return Rts(cpu, 0xc41d);
    }
}

/* $82:C481: the ball of the player on turn, by the abilities of both. */
static RecompReturn TurnBallRespond(CpuState *cpu) {
    enum { ROW = 0xbc };
    LdxAbs(cpu, 0xc481, WAITING_PLAYER);
    LdaAbsX(cpu, 0xc484, PLAYER_EFFECT);
    LdaWordTable(cpu, 0xc487, TURN_RESPONSES);
    StaDp(cpu, 0xc48d, ROW);
    SetDp(cpu, 0xc48f, ROW + 2, 0x82);
    LdxAbs(cpu, 0xc494, TURN_PLAYER);
    StzAbsX(cpu, 0xc497, PLAYER_STOPPED);
    LdyAbsX(cpu, 0xc49a, PLAYER_EFFECT);
    LdaDpLongY(cpu, 0xc49d, ROW);
    AndImm(cpu, 0xc49f, 0xff);
    CmpImm(cpu, 0xc4a2, 0xa);
    while (Bcs(cpu, 0xc4a5)) {}
    AslA(cpu, 0xc4a7);
    Tax(cpu, 0xc4a8);
    return JmpTableAway(cpu, 0xc4a9, TURN_RESPONSE_ROUTINES);
}

/* $82:C4C0: it goes on as if nothing was there. */
static RecompReturn TurnBallGoesOn(CpuState *cpu) {
    return Rts(cpu, 0xc4c0);
}

/* $82:C4C1: it takes the velocity that the collision gave it. */
static RecompReturn TurnBallBounces(CpuState *cpu) {
    LdxAbs(cpu, 0xc4c1, TURN_PLAYER);
    LdyImm(cpu, 0xc4c4, 0);
    LdaDp(cpu, 0xc4c7, NEW_VELOCITY_X);
    StaAbsX(cpu, 0xc4c9, PLAYER_VELOCITY_X);
    LdaDp(cpu, 0xc4cc, NEW_VELOCITY_Y);
    StaAbsX(cpu, 0xc4ce, PLAYER_VELOCITY_Y);
    LdaDp(cpu, 0xc4d1, NEW_VELOCITY_Z);
    StaAbsX(cpu, 0xc4d3, PLAYER_VELOCITY_Z);
    if (!Beq(cpu, 0xc4d6)) Iny(cpu, 0xc4d8);
    Tya(cpu, 0xc4d9);
    StaAbsX(cpu, 0xc4da, PLAYER_AIRBORNE);
    return Rts(cpu, 0xc4dd);
}

/* $82:C4DE: a small hop along its heading. */
static RecompReturn TurnBallHopsAlong(CpuState *cpu) {
    enum { DIRECTION = 0xb0, NEW_X = 0xb2 };
    LdxAbs(cpu, 0xc4de, TURN_PLAYER);
    SetAbsX(cpu, 0xc4e1, PLAYER_VELOCITY_Z, HOP_LIFT);
    LdaAbsX(cpu, 0xc4e7, PLAYER_HEADING);
    StaDp(cpu, 0xc4ea, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xc4ec, AT(KdcHleCosine)));
    LdxImm(cpu, 0xc4f0, HOP_ALONG);
    GUEST_CALL(JslGuest(cpu, 0xc4f3, AT(KdcHleBallFixedMultiply)));
    StaDp(cpu, 0xc4f7, NEW_X);
    LdaDp(cpu, 0xc4f9, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xc4fb, AT(KdcHleSine)));
    LdxImm(cpu, 0xc4ff, HOP_ALONG);
    GUEST_CALL(JslGuest(cpu, 0xc502, AT(KdcHleBallFixedMultiply)));
    LdxAbs(cpu, 0xc506, TURN_PLAYER);
    StaAbsX(cpu, 0xc509, PLAYER_VELOCITY_Y);
    LdaDp(cpu, 0xc50c, NEW_X);
    StaAbsX(cpu, 0xc50e, PLAYER_VELOCITY_X);
    SetAbsX(cpu, 0xc511, PLAYER_AIRBORNE, 1);
    return Rts(cpu, 0xc517);
}

/* $82:C518: a hop straight up, keeping its speed. */
static RecompReturn TurnBallHopsUp(CpuState *cpu) {
    LdxAbs(cpu, 0xc518, TURN_PLAYER);
    SetAbsX(cpu, 0xc51b, PLAYER_VELOCITY_Z, BUMP_LIFT);
    SetAbsX(cpu, 0xc521, PLAYER_AIRBORNE, 1);
    return Rts(cpu, 0xc527);
}

/* $82:C528: it runs back the way it came. */
static RecompReturn TurnBallReverses(CpuState *cpu) {
    LdxAbs(cpu, 0xc528, TURN_PLAYER);
    LdaAbsX(cpu, 0xc52b, PLAYER_VELOCITY_X);
    NegateA(cpu, 0xc52e);
    StaAbsX(cpu, 0xc532, PLAYER_VELOCITY_X);
    LdaAbsX(cpu, 0xc535, PLAYER_VELOCITY_Y);
    NegateA(cpu, 0xc538);
    StaAbsX(cpu, 0xc53c, PLAYER_VELOCITY_Y);
    return Rts(cpu, 0xc53f);
}

/* $82:C540: away from the other ball at the speed of a spark. */
static RecompReturn TurnBallShootsOff(CpuState *cpu) {
    enum { DIRECTION = 0xb0, NEW_X = 0xb2 };
    LdaDp(cpu, 0xc540, NEW_VELOCITY_X);
    OraDp(cpu, 0xc542, NEW_VELOCITY_Y);
    if (Beq(cpu, 0xc544)) return TurnBallReverses(cpu);
    LdaDp(cpu, 0xc546, NEW_VELOCITY_X);
    LdxDp(cpu, 0xc548, NEW_VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0xc54a, AT(KdcHleDirection)));
    StaDp(cpu, 0xc54e, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xc550, AT(KdcHleCosine)));
    LdxImm(cpu, 0xc554, SPARK_SPEED);
    GUEST_CALL(JslGuest(cpu, 0xc557, AT(KdcHleBallFixedMultiply)));
    StaDp(cpu, 0xc55b, NEW_X);
    LdaDp(cpu, 0xc55d, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xc55f, AT(KdcHleSine)));
    LdxImm(cpu, 0xc563, SPARK_SPEED);
    GUEST_CALL(JslGuest(cpu, 0xc566, AT(KdcHleBallFixedMultiply)));
    LdxAbs(cpu, 0xc56a, TURN_PLAYER);
    StaAbsX(cpu, 0xc56d, PLAYER_VELOCITY_Y);
    LdaAbs(cpu, 0xc570, SCENE_PAGE + NEW_X);
    StaAbsX(cpu, 0xc573, PLAYER_VELOCITY_X);
    return Rts(cpu, 0xc576);
}

/* $82:C577: a wheel keeps its speed and takes the new direction. */
static RecompReturn WheelTurnsAway(CpuState *cpu) {
    enum { DIRECTION = 0xb0, NEW_X = 0xb2 };
    LdaDp(cpu, 0xc577, NEW_VELOCITY_X);
    OraDp(cpu, 0xc579, NEW_VELOCITY_Y);
    if (Beq(cpu, 0xc57b)) return TurnBallTurnsBack(cpu);
    LdaDp(cpu, 0xc57d, NEW_VELOCITY_X);
    LdxDp(cpu, 0xc57f, NEW_VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0xc581, AT(KdcHleDirection)));
    StaDp(cpu, 0xc585, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xc587, AT(KdcHleCosine)));
    LdxAbs(cpu, 0xc58b, ABILITY_COUNT);
    GUEST_CALL(JslGuest(cpu, 0xc58e, AT(KdcHleBallFixedMultiply)));
    StaDp(cpu, 0xc592, NEW_X);
    LdaDp(cpu, 0xc594, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xc596, AT(KdcHleSine)));
    LdxAbs(cpu, 0xc59a, ABILITY_COUNT);
    GUEST_CALL(JslGuest(cpu, 0xc59d, AT(KdcHleBallFixedMultiply)));
    LdxAbs(cpu, 0xc5a1, TURN_PLAYER);
    StaAbsX(cpu, 0xc5a4, PLAYER_VELOCITY_Y);
    StaAbs(cpu, 0xc5a7, WHEEL_VELOCITY_Y);
    LdaDp(cpu, 0xc5aa, NEW_X);
    StaAbsX(cpu, 0xc5ac, PLAYER_VELOCITY_X);
    StaAbs(cpu, 0xc5af, WHEEL_VELOCITY_X);
    return Rts(cpu, 0xc5b2);
}

/* $82:C5B3: it runs back the way it came. */
static RecompReturn TurnBallTurnsBack(CpuState *cpu) {
    LdxAbs(cpu, 0xc5b3, TURN_PLAYER);
    LdaAbsX(cpu, 0xc5b6, PLAYER_VELOCITY_X);
    NegateA(cpu, 0xc5b9);
    StaAbsX(cpu, 0xc5bd, PLAYER_VELOCITY_X);
    LdaAbsX(cpu, 0xc5c0, PLAYER_VELOCITY_Y);
    NegateA(cpu, 0xc5c3);
    StaAbsX(cpu, 0xc5c7, PLAYER_VELOCITY_Y);
    return Rts(cpu, 0xc5ca);
}

/* $82:C5CB: the new velocity, or back if that has none along the ground. */
static RecompReturn TurnBallBouncesOrTurns(CpuState *cpu) {
    LdaDp(cpu, 0xc5cb, NEW_VELOCITY_X);
    OraDp(cpu, 0xc5cd, NEW_VELOCITY_Y);
    if (Beq(cpu, 0xc5cf)) return TurnBallTurnsBack(cpu);
    JmpAbs(cpu, 0xc5d1);
    return TurnBallBounces(cpu);
}

/* $82:C5D4: the new velocity, as a ball that was knocked. */
static RecompReturn TurnBallKnocked(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xc5d4, TurnBallBounces));
    LdaImm(cpu, 0xc5d7, KNOCKED);
    JSL_AWAY(0xc5da, AT(ReactionStart));
    return TurnBallStays(cpu);
    }
}

/* $82:C5DE: nothing. */
static RecompReturn TurnBallStays(CpuState *cpu) {
    return Rts(cpu, 0xc5de);
}

/* $82:C5DF: the ball of the waiting player, by the abilities of both. */
static RecompReturn WaitingBallRespond(CpuState *cpu) {
    enum { ROW = 0xbc };
    LdxAbs(cpu, 0xc5df, WAITING_PLAYER);
    KDC_TUNE_POINT(cpu, 0xc5e2);
    LdaAbsX(cpu, 0xc5e2, PLAYER_EFFECT);
    LdaWordTable(cpu, 0xc5e5, WAITING_RESPONSES);
    StaDp(cpu, 0xc5eb, ROW);
    SetDp(cpu, 0xc5ed, ROW + 2, 0x82);
    LdxAbs(cpu, 0xc5f2, TURN_PLAYER);
    LdyAbsX(cpu, 0xc5f5, PLAYER_EFFECT);
    LdaDpLongY(cpu, 0xc5f8, ROW);
    AndImm(cpu, 0xc5fa, 0xff);
    CmpImm(cpu, 0xc5fd, 7);
    while (Bcs(cpu, 0xc600)) {}
    AslA(cpu, 0xc602);
    Tax(cpu, 0xc603);
    return JmpTableAway(cpu, 0xc604, WAITING_RESPONSE_ROUTINES);
}

/* $82:C616: it takes the velocity that the collision gave it. */
static RecompReturn WaitingBallKnocked(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xc616, WAITING_PLAYER);
    StzAbsX(cpu, 0xc619, PLAYER_STOPPED);
    LdxAbs(cpu, 0xc61c, WAITING_PLAYER);
    LdaDp(cpu, 0xc61f, WAITING_VELOCITY_X);
    StaAbsX(cpu, 0xc621, PLAYER_VELOCITY_X);
    LdaDp(cpu, 0xc624, WAITING_VELOCITY_Y);
    StaAbsX(cpu, 0xc626, PLAYER_VELOCITY_Y);
    LdyImm(cpu, 0xc629, 0);
    LdaDp(cpu, 0xc62c, WAITING_VELOCITY_Z);
    StaAbsX(cpu, 0xc62e, PLAYER_VELOCITY_Z);
    if (!Beq(cpu, 0xc631)) Iny(cpu, 0xc633);
    Tya(cpu, 0xc634);
    StaAbsX(cpu, 0xc635, PLAYER_AIRBORNE);
    LdaImm(cpu, 0xc638, KNOCKED);
    JSL_AWAY(0xc63b, AT(ReactionStart));
    return Rts(cpu, 0xc63f);
    }
}

/* $82:C640: nothing. */
static RecompReturn WaitingBallStays(CpuState *cpu) {
    return Rts(cpu, 0xc640);
}

/* $82:C641: a quarter of the new velocity. */
static RecompReturn WaitingBallNudged(CpuState *cpu) {
    LdxAbs(cpu, 0xc641, WAITING_PLAYER);
    LdaDp(cpu, 0xc644, WAITING_VELOCITY_X);
    Php(cpu, 0xc646);
    NegateIfMinus(cpu, 0xc647);
    LsrA(cpu, 0xc64d);
    LsrA(cpu, 0xc64e);
    Plp(cpu, 0xc64f);
    NegateIfMinus(cpu, 0xc650);
    StaAbsX(cpu, 0xc656, PLAYER_VELOCITY_X);
    LdaDp(cpu, 0xc659, WAITING_VELOCITY_Y);
    Php(cpu, 0xc65b);
    NegateIfMinus(cpu, 0xc65c);
    LsrA(cpu, 0xc662);
    LsrA(cpu, 0xc663);
    Plp(cpu, 0xc664);
    NegateIfMinus(cpu, 0xc665);
    StaAbsX(cpu, 0xc66b, PLAYER_VELOCITY_Y);
    StzAbsX(cpu, 0xc66e, PLAYER_STOPPED);
    return Rts(cpu, 0xc671);
}

/* $82:C672: the new velocity along the ground. */
static RecompReturn WaitingBallPushed(CpuState *cpu) {
    LdxAbs(cpu, 0xc672, WAITING_PLAYER);
    LdaDp(cpu, 0xc675, WAITING_VELOCITY_X);
    StaAbsX(cpu, 0xc677, PLAYER_VELOCITY_X);
    LdaDp(cpu, 0xc67a, WAITING_VELOCITY_Y);
    StaAbsX(cpu, 0xc67c, PLAYER_VELOCITY_Y);
    StzAbsX(cpu, 0xc67f, PLAYER_STOPPED);
    return Rts(cpu, 0xc682);
}

/* $82:C683: the new velocity along the ground, then the reaction to the other's ability. */
static RecompReturn WaitingBallReacts(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xc683, WAITING_PLAYER);
    StzAbsX(cpu, 0xc686, PLAYER_STOPPED);
    LdaDp(cpu, 0xc689, WAITING_VELOCITY_X);
    StaAbsX(cpu, 0xc68b, PLAYER_VELOCITY_X);
    LdaDp(cpu, 0xc68e, WAITING_VELOCITY_Y);
    StaAbsX(cpu, 0xc690, PLAYER_VELOCITY_Y);
    JSL_AWAY(0xc693, AT(ReactionStartByAbility));
    return Rts(cpu, 0xc697);
    }
}

/* $82:C698: both abilities end, and both balls are knocked. */
static RecompReturn BothBallsKnocked(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbs(cpu, 0xc698, PLAYER_EFFECT, NO_EFFECT);
    StaAbs(cpu, 0xc69e, PLAYER_EFFECT + PLAYER_2);
    GUEST_CALL(JsrBody(cpu, 0xc6a1, TurnBallBounces));
    LdaImm(cpu, 0xc6a4, KNOCKED);
    JSL_AWAY(0xc6a7, AT(ReactionStart));
    JmpAbs(cpu, 0xc6ab);
    return WaitingBallKnocked(cpu);
    }
}

/* $82:C6AE: its ability ends and it is knocked. */
static RecompReturn WaitingBallLosesAbility(CpuState *cpu) {
    LdxAbs(cpu, 0xc6ae, WAITING_PLAYER);
    SetAbsX(cpu, 0xc6b1, PLAYER_EFFECT, NO_EFFECT);
    JmpAbs(cpu, 0xc6b7);
    return WaitingBallKnocked(cpu);
}

/* $82:C796: a strong rolling shot kicks up four puffs, unless its spin is near the middle.
 * Every shot has a trail. */
static RecompReturn LaunchEffects(CpuState *cpu) {
    LdaAbs(cpu, 0xc796, SHOT_ROLLS);
    if (!Beq(cpu, 0xc799)) {
        /* Spin 5 to 7 is the middle. */
        LdaAbs(cpu, 0xc79b, SPIN_SIDE);
        CmpImm(cpu, 0xc79e, 5);
        if (!Bcc(cpu, 0xc7a1)) {
            CmpImm(cpu, 0xc7a3, 8);
            if (Bcc(cpu, 0xc7a6)) goto trail;
        }
        LdaAbs(cpu, 0xc7a8, POWER);
        CmpImm(cpu, 0xc7ab, 0x1f);
        if (!Bcc(cpu, 0xc7ae)) {
            LdaImm(cpu, 0xc7b0, TASK_TAKE_OFF);
            GUEST_CALL(JslGuest(cpu, 0xc7b3, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xc7b7, LIVE_PLAYER);
            StaAbsY(cpu, 0xc7ba, TASK_PLAYER);
            SetAbsY(cpu, 0xc7bd, TASK_WORD_B, 0);
            LdaImm(cpu, 0xc7c3, TASK_TAKE_OFF);
            GUEST_CALL(JslGuest(cpu, 0xc7c6, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xc7ca, LIVE_PLAYER);
            StaAbsY(cpu, 0xc7cd, TASK_PLAYER);
            SetAbsY(cpu, 0xc7d0, TASK_WORD_B, 4);
            LdaImm(cpu, 0xc7d6, TASK_TAKE_OFF);
            GUEST_CALL(JslGuest(cpu, 0xc7d9, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xc7dd, LIVE_PLAYER);
            StaAbsY(cpu, 0xc7e0, TASK_PLAYER);
            SetAbsY(cpu, 0xc7e3, TASK_WORD_B, 8);
            LdaImm(cpu, 0xc7e9, TASK_TAKE_OFF);
            GUEST_CALL(JslGuest(cpu, 0xc7ec, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xc7f0, LIVE_PLAYER);
            StaAbsY(cpu, 0xc7f3, TASK_PLAYER);
            SetAbsY(cpu, 0xc7f6, TASK_WORD_B, 0xc);
        }
    }
trail:
    GUEST_CALL(CreateTask(cpu, 0xc7fc, TASK_SHOT_TRAIL));
    GUEST_CALL(JslBody(cpu, 0xc803, RollingPose));
    return Rts(cpu, 0xc807);
}

/* $82:C808: how the ball turns: by the larger of its two spins, 0 to 6 on either side. */
RecompReturn RollingPose(CpuState *cpu) {
    enum { SPIN = 0xb0 };                        /* distance from the middle */
    LdaAbs(cpu, 0xc808, SHOT_ROLLS);
    /* A rolling shot has no spin of its own. */
    if (!Beq(cpu, 0xc80b)) {
        LdaImm(cpu, 0xc80d, POSE_ROLLING);
        LdyAbs(cpu, 0xc810, TURN_PLAYER);
        Bra(cpu, 0xc813);
    } else {
        LdyAbs(cpu, 0xc815, TURN_PLAYER);
        LdaAbsY(cpu, 0xc818, PLAYER_SPIN_B);
        SubImm(cpu, 0xc81b, 6);
        NegateIfMinus(cpu, 0xc81f);
        StaDp(cpu, 0xc825, SPIN);
        LdaAbsY(cpu, 0xc827, PLAYER_SPIN_A);
        SubImm(cpu, 0xc82a, 6);
        NegateIfMinus(cpu, 0xc82e);
        CmpDp(cpu, 0xc834, SPIN);
        if (!Bcs(cpu, 0xc836)) LdaDp(cpu, 0xc838, SPIN);
        Tax(cpu, 0xc83a);
        LdaImm(cpu, 0xc83b, POSE_ROLLING);
        CpxImm(cpu, 0xc83e, 3);
        if (!Bcc(cpu, 0xc841)) {
            LdaImm(cpu, 0xc843, POSE_ROLLING_SPIN);
            CpxImm(cpu, 0xc846, 4);
            if (!Bcc(cpu, 0xc849)) LdaImm(cpu, 0xc84b, POSE_ROLLING_SPIN_MORE);
        }
    }
    StaAbsY(cpu, 0xc84e, PLAYER_POSE);
    return Rtl(cpu, 0xc851);
}

/* $82:E1EE: the ball of the only player is out of energy or fell off: stop the sound, darken
 * the course, and show the scene of a lost life. LIFE_SCENE_DONE tells when it is over. */
static RecompReturn LifeLost(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xe1ee, TWO_PLAYER);
    if (!Beq(cpu, 0xe1f1)) {
        JmpAbs(cpu, 0xe1f3);
    } else {
        /* It fell off, or has no energy left. */
        LdaAbs(cpu, 0xe1f6, FELL_OUT);
        AndImm(cpu, 0xe1f9, 1);
        if (!Bne(cpu, 0xe1fc)) {
            LdaAbs(cpu, 0xe1fe, PLAYER_ENERGY);
            if (Bne(cpu, 0xe201)) return Rtl(cpu, 0xe26a);
        }
        GUEST_CALL(PlaySound(cpu, 0xe203, 0x0));
        IncAbs(cpu, 0xe20a, SCENE_HOLD_B);
        IncAbs(cpu, 0xe20d, PLAYER_MISSES);
        LdaImm(cpu, 0xe210, 0xf);
        JSL_AWAY(0xe213, AT(WaitFrames));
        LdaImm(cpu, 0xe217, 0x1a);
        JSL_AWAY(0xe21a, AT(PaletteLoad));
        SetAbs(cpu, 0xe21e, PLAYER_POSE, POSE_READY);
        StzAbs(cpu, 0xe224, LIFE_SCENE_DONE);
        SetAbs(cpu, 0xe227, SPRITE_FRAME_A, 0xffff);
        StaAbs(cpu, 0xe22d, SPRITE_FRAME_B);
        LdyAbs(cpu, 0xe230, SPRITE_Y_A);
        LdxAbs(cpu, 0xe233, SPRITE_X_A);
        LdaImm(cpu, 0xe236, TASK_LAST_BREATH);
        GUEST_CALL(JslGuest(cpu, 0xe239, AT(KdcHleTaskCreateWorld)));
        Tyx(cpu, 0xe23d);
        StzAbsX(cpu, 0xe23e, TASK_CLONE_NUMBER);
        StzAbsX(cpu, 0xe241, TASK_WORD_B);
        GUEST_CALL(PlayMusic(cpu, 0xe244, 0x8f));
        GUEST_CALL(JslGuest(cpu, 0xe24b, AT(KdcHleAimStatusShow)));
        do {
            JSL_AWAY(0xe24f, AT(WaitForFrame));
            LdaAbs(cpu, 0xe253, LIFE_SCENE_DONE);
        } while (Beq(cpu, 0xe256));
        StzAbs(cpu, 0xe258, SCENE_HOLD_B);
        GUEST_CALL(JslGuest(cpu, 0xe25b, AT(KdcHleCourseMusic)));
        JSL_AWAY(0xe25f, AT(WaitForFrame));
        LdaImm(cpu, 0xe263, 3);
        JSL_AWAY(0xe266, AT(PaletteLoad));
    }
    return Rtl(cpu, 0xe26a);
    }
}

/* $82:F399: remember both balls before a shot. */
RecompReturn ReturnPointsSave(CpuState *cpu) {
    LdxImm(cpu, 0xf399, 0);
    LdyImm(cpu, 0xf39c, 0);
    GUEST_CALL(JsrBody(cpu, 0xf39f, ReturnPointSave));
    LdxImm(cpu, 0xf3a2, 2);
    LdyImm(cpu, 0xf3a5, 2);
    GUEST_CALL(JsrBody(cpu, 0xf3a8, ReturnPointSave));
    return Rtl(cpu, 0xf3ab);
}

/* $82:F3AC: X = player, Y = where to. */
static RecompReturn ReturnPointSave(CpuState *cpu) {
    uint16_t pc = 0xf3ac;
    for (unsigned i = 0; i < RETURN_FIELD_COUNT; ++i, pc += 6) {
        LdaAbsX(cpu, pc, kReturnFields[i]);
        StaAbsY(cpu, (uint16_t)(pc + 3), (uint16_t)(RETURN_WORDS + 4 * i));
    }
    return Rts(cpu, pc);
}

/* $82:F43D: put a ball that fell off back to where it was before the shot. It keeps the mark
 * that it fell. */
RecompReturn ReturnPointsLoad(CpuState *cpu) {
    LdaAbs(cpu, 0xf43d, PLAYER_FELL_OUT);
    AndImm(cpu, 0xf440, 1);
    if (!Beq(cpu, 0xf443)) {
        LdxImm(cpu, 0xf445, 0);
        LdyImm(cpu, 0xf448, 0);
        GUEST_CALL(JsrBody(cpu, 0xf44b, ReturnPointLoad));
        LdaImm(cpu, 0xf44e, 1);
        TsbAbs(cpu, 0xf451, PLAYER_FELL_OUT);
    }
    LdaAbs(cpu, 0xf454, PLAYER_FELL_OUT + PLAYER_2);
    AndImm(cpu, 0xf457, 1);
    if (!Beq(cpu, 0xf45a)) {
        LdxImm(cpu, 0xf45c, 2);
        LdyImm(cpu, 0xf45f, 2);
        GUEST_CALL(JsrBody(cpu, 0xf462, ReturnPointLoad));
        LdaImm(cpu, 0xf465, 1);
        TsbAbs(cpu, 0xf468, PLAYER_FELL_OUT + PLAYER_2);
    }
    return Rtl(cpu, 0xf46b);
}

/* $82:F46C: X = where from, Y = player. */
static RecompReturn ReturnPointLoad(CpuState *cpu) {
    uint16_t pc = 0xf46c;
    for (unsigned i = 0; i < RETURN_FIELD_COUNT; ++i, pc += 6) {
        LdaAbsX(cpu, pc, (uint16_t)(RETURN_WORDS + 4 * i));
        StaAbsY(cpu, (uint16_t)(pc + 3), kReturnFields[i]);
    }
    return Rts(cpu, pc);
}

const KdcRoutine kdc_shot_routines[] = {
    { 0x82bfbc, 3, 0, ShotRun, RESUMES(0xc006, 0xc016, 0xc062, 0xc066, 0xc07a, 0xc0b1, 0xc0eb,
        0xc0ef, 0xc103, 0xc132, 0xc149, 0xc151, 0xc176) },
    { 0x82c17c, 2, 0, BothStopped, NULL },
    { 0x82c18d, 2, 0, HurtTimes, NULL },
    { 0x82c199, 3, 0, BallsContact, RESUMES(0xc244, 0xc247, 0xc24a) },
    { 0x82c29e, 2, 0, BallsTouchAtStart, NULL },
    { 0x82c2f6, 2, 0, ContactStars, NULL },
    { 0x82c39e, 2, 0, Halfway, NULL },
    { 0x82c3b2, 2, 0, ContactDamage, RESUMES(0xc407) },
    { 0x82c481, 0, 0, TurnBallRespond, NULL },
    { 0x82c4c0, 2, 0, TurnBallGoesOn, NULL },
    { 0x82c4c1, 2, 0, TurnBallBounces, NULL },
    { 0x82c4de, 2, 0, TurnBallHopsAlong, NULL },
    { 0x82c518, 2, 0, TurnBallHopsUp, NULL },
    { 0x82c528, 2, 0, TurnBallReverses, NULL },
    { 0x82c540, 2, 0, TurnBallShootsOff, NULL },
    { 0x82c577, 2, 0, WheelTurnsAway, NULL },
    { 0x82c5b3, 2, 0, TurnBallTurnsBack, NULL },
    { 0x82c5cb, 2, 0, TurnBallBouncesOrTurns, NULL },
    { 0x82c5d4, 2, 0, TurnBallKnocked, NULL },
    { 0x82c5de, 2, 0, TurnBallStays, NULL },
    { 0x82c5df, 0, 0, WaitingBallRespond, NULL },
    { 0x82c616, 2, 0, WaitingBallKnocked, RESUMES(0xc63f) },
    { 0x82c640, 2, 0, WaitingBallStays, NULL },
    { 0x82c641, 2, 0, WaitingBallNudged, NULL },
    { 0x82c672, 2, 0, WaitingBallPushed, NULL },
    { 0x82c683, 2, 0, WaitingBallReacts, RESUMES(0xc697) },
    { 0x82c698, 2, 0, BothBallsKnocked, RESUMES(0xc6ab) },
    { 0x82c6ae, 2, 0, WaitingBallLosesAbility, NULL },
    { 0x82c796, 2, 0, LaunchEffects, NULL },
    { 0x82c808, 3, 0, RollingPose, NULL },
    { 0x82e1ee, 3, 0, LifeLost, RESUMES(0xe217, 0xe21e, 0xe253, 0xe263, 0xe26a) },
    { 0x82f399, 3, 0, ReturnPointsSave, NULL },
    { 0x82f3ac, 2, 0, ReturnPointSave, NULL },
    { 0x82f43d, 3, 0, ReturnPointsLoad, NULL },
    { 0x82f46c, 2, 0, ReturnPointLoad, NULL },
};
const unsigned kdc_shot_routine_count =
    sizeof(kdc_shot_routines) / sizeof(kdc_shot_routines[0]);
