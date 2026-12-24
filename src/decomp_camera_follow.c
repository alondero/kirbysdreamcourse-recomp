/* How the camera follows a ball in motion, $80:B943-$80:BAB4.
 *
 * BallPictureUpdate calls CameraFollowBall for each ball in turn. The camera follows the
 * ball of the player on turn; when that ball lies still or fell off the course, it follows
 * the other one, which it may have hit. The state of each ball in CAMERA_FOLLOW_PHASE is 0
 * before it moves, 1 while the camera comes closer, and 2 when the camera has caught up and
 * moves with it.
 *
 * The camera does not keep the ball in the middle. CameraTrailUpdate pushes it back against
 * the motion, by 24 times the distance of one frame, at most $70 across and $60 down, and
 * slowly. A fast ball is therefore near the edge that it runs to.
 *
 * docs/hole-flow.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PLAYER_INDEX = 0x1809, CAMERA_TRAIL_X = 0x38c2, CAMERA_TRAIL_Y = 0x38c4,
    CAMERA_OFFSET_X = 0x38c6, CAMERA_OFFSET_Y = 0x38c8, CAMERA_FOLLOW_PHASE = 0x39d6,
    PLAYER_STOPPED = 0xd842, PLAYER_FELL_OUT = 0xd876, PLAYER_VELOCITY_X = 0xd87a,
    PLAYER_VELOCITY_Y = 0xd87e, PLAYER_VELOCITY_Z = 0xd882, STOPPED = 0xd9be, VELOCITY_X = 0xd9d4,
    VELOCITY_Y = 0xd9d6, VELOCITY_Z = 0xd9d8, BALL_PICTURE_X_FRACTION = 0xda56,
    BALL_PICTURE_X = 0xda58, BALL_PICTURE_Y_FRACTION = 0xda5a, BALL_PICTURE_Y = 0xda5c,
    OLD_PICTURE_X_FRACTION = 0xda5e, OLD_PICTURE_X = 0xda60, OLD_PICTURE_Y_FRACTION = 0xda62,
    OLD_PICTURE_Y = 0xda64,

    /* Direct page. */
    GOAL_X = 0x08, GOAL_Y = 0x0a, NEXT_X = 0x0c, NEXT_Y = 0x0e, FOLLOWED_BALL = 0x10,

    /* Values. */
    NEAR = 2, MOST_STEP = 4, MOST_TRAIL_Y = 0x60, HALF_SCREEN_HEIGHT = 0x70, MOST_TRAIL_X = 0x70,
    HALF_SCREEN_WIDTH = 0x80,
};

static RecompReturn CameraFollowApproach(CpuState *cpu);
static RecompReturn CameraFollowLocked(CpuState *cpu);
static RecompReturn CameraFollowStep(CpuState *cpu);
static RecompReturn CameraTrailUpdate(CpuState *cpu);

/* $80:B943: Move the camera after the live ball, if it is the one to follow. A ball that
 * rests is not followed. The first call for a ball starts the approach and puts the other
 * ball's state back. */
RecompReturn CameraFollowBall(CpuState *cpu) {
    /* The live ball belongs to the player on turn: follow it while it moves. */
    LdaAbs(cpu, 0xb943, TURN);
    CmpAbs(cpu, 0xb946, PLAYER_INDEX);
    if (!Bne(cpu, 0xb949)) {
        LdaAbs(cpu, 0xb94b, STOPPED);
        if (!Bne(cpu, 0xb94e)) {
            LdaAbs(cpu, 0xb950, VELOCITY_X);
            OraAbs(cpu, 0xb953, VELOCITY_Y);
            OraAbs(cpu, 0xb956, VELOCITY_Z);
            if (!Beq(cpu, 0xb959)) {
                LdxImm(cpu, 0xb95b, 0);
                Bra(cpu, 0xb95e);
                goto at_b992;
            }
        }
        return Rtl(cpu, 0xb960);
    }
    /* It is the other ball: follow it only when the ball of the player on turn has stopped
     * or fallen. */
    LdxAbs(cpu, 0xb961, PLAYER_WORD);
    LdaAbsX(cpu, 0xb964, PLAYER_FELL_OUT);
    AndImm(cpu, 0xb967, 1);
    if (!Bne(cpu, 0xb96a)) {
        LdaAbsX(cpu, 0xb96c, PLAYER_STOPPED);
        if (!Bne(cpu, 0xb96f)) {
            LdaAbsX(cpu, 0xb971, PLAYER_VELOCITY_X);
            OraAbsX(cpu, 0xb974, PLAYER_VELOCITY_Y);
            OraAbsX(cpu, 0xb977, PLAYER_VELOCITY_Z);
            if (Bne(cpu, 0xb97a)) return Rtl(cpu, 0xb991);
        }
    }
    /* And only while it moves itself. */
    LdxAbs(cpu, 0xb97c, STOPPED);
    if (!Bne(cpu, 0xb97f)) {
        LdaAbs(cpu, 0xb981, VELOCITY_X);
        OraAbs(cpu, 0xb984, VELOCITY_Y);
        OraAbs(cpu, 0xb987, VELOCITY_Z);
        if (Beq(cpu, 0xb98a)) return Rtl(cpu, 0xb991);
        LdxImm(cpu, 0xb98c, 2);
        Bra(cpu, 0xb98f);
    } else {
        return Rtl(cpu, 0xb991);
    }
at_b992:
    /* What to do depends on how far the camera has got with this ball. */
    StxDp(cpu, 0xb992, FOLLOWED_BALL);
    LdaAbsX(cpu, 0xb994, CAMERA_FOLLOW_PHASE);
    if (!Beq(cpu, 0xb997)) {
        DecA(cpu, 0xb999);
        if (Beq(cpu, 0xb99a)) goto at_b9ca;
        GUEST_CALL(JsrBody(cpu, 0xb99c, CameraFollowLocked));
        Bra(cpu, 0xb99f);
    } else {
        /* The first frame: no motion yet, no trail, and the other ball has to start again
         * later. */
        for (unsigned i = 0; i < 4; ++i) {
            LdaAbs(cpu, (uint16_t)(0xb9a1 + 6 * i), (uint16_t)(BALL_PICTURE_X_FRACTION + 2 * i));
            StaAbs(cpu, (uint16_t)(0xb9a4 + 6 * i), (uint16_t)(OLD_PICTURE_X_FRACTION + 2 * i));
        }
        StzAbs(cpu, 0xb9b9, CAMERA_OFFSET_X);
        StzAbs(cpu, 0xb9bc, CAMERA_OFFSET_Y);
        IncAbsX(cpu, 0xb9bf, CAMERA_FOLLOW_PHASE);
        Txa(cpu, 0xb9c2);
        EorImm(cpu, 0xb9c3, 2);
        Tax(cpu, 0xb9c6);
        StzAbsX(cpu, 0xb9c7, CAMERA_FOLLOW_PHASE);
    at_b9ca:
        GUEST_CALL(JsrBody(cpu, 0xb9ca, CameraFollowApproach));
    }
    return Rtl(cpu, 0xb9cd);
}

/* $80:B9CE: Phase 1. Bring the camera closer by one step. Within 1 pixel of the goal on both
 * axes, put it there and go to phase 2. */
static RecompReturn CameraFollowApproach(CpuState *cpu) {
    /* One step nearer. */
    GUEST_CALL(JsrBody(cpu, 0xb9ce, CameraTrailUpdate));
    GUEST_CALL(JsrBody(cpu, 0xb9d1, CameraFollowStep));
    StxDp(cpu, 0xb9d4, 0xb0);
    Txa(cpu, 0xb9d6);
    AddAbs(cpu, 0xb9d7, CAMERA_X);
    StaDp(cpu, 0xb9db, NEXT_X);
    Tya(cpu, 0xb9dd);
    AddAbs(cpu, 0xb9de, CAMERA_Y);
    StaDp(cpu, 0xb9e2, NEXT_Y);
    /* Is it within 1 pixel of the goal, first across, then down? */
    LdaAbs(cpu, 0xb9e4, BALL_PICTURE_X);
    SubImm(cpu, 0xb9e7, HALF_SCREEN_WIDTH);
    AddAbs(cpu, 0xb9eb, CAMERA_OFFSET_X);
    StaDp(cpu, 0xb9ef, GOAL_X);
    SubDp(cpu, 0xb9f1, NEXT_X);
    if (!Bpl(cpu, 0xb9f4)) {
        EorImm(cpu, 0xb9f6, 0xffff);
        IncA(cpu, 0xb9f9);
    }
    CmpImm(cpu, 0xb9fa, NEAR);
    if (!Bcs(cpu, 0xb9fd)) {
        LdaAbs(cpu, 0xb9ff, BALL_PICTURE_Y);
        AddImm(cpu, 0xba02, HALF_SCREEN_HEIGHT);
        AddAbs(cpu, 0xba06, CAMERA_OFFSET_Y);
        StaDp(cpu, 0xba0a, GOAL_Y);
        SubDp(cpu, 0xba0c, NEXT_Y);
        if (!Bpl(cpu, 0xba0f)) {
            EorImm(cpu, 0xba11, 0xffff);
            IncA(cpu, 0xba14);
        }
        CmpImm(cpu, 0xba15, NEAR);
        if (!Bcs(cpu, 0xba18)) {
            /* Yes: go to the goal and stay locked to the ball. */
            LdaDp(cpu, 0xba1a, GOAL_X);
            StaAbs(cpu, 0xba1c, CAMERA_X);
            LdaDp(cpu, 0xba1f, GOAL_Y);
            StaAbs(cpu, 0xba21, CAMERA_Y);
            LdxDp(cpu, 0xba24, FOLLOWED_BALL);
            IncAbsX(cpu, 0xba26, CAMERA_FOLLOW_PHASE);
            return Rts(cpu, 0xba29);
        }
    }
    LdaDp(cpu, 0xba2a, NEXT_X);
    StaAbs(cpu, 0xba2c, CAMERA_X);
    LdaDp(cpu, 0xba2f, NEXT_Y);
    StaAbs(cpu, 0xba31, CAMERA_Y);
    return Rts(cpu, 0xba34);
}

/* $80:BA35: Phase 2. Put the camera at its goal: the ball's picture, the half screen and the
 * trail. */
static RecompReturn CameraFollowLocked(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xba35, CameraTrailUpdate));
    LdaAbs(cpu, 0xba38, BALL_PICTURE_X);
    SubImm(cpu, 0xba3b, HALF_SCREEN_WIDTH);
    AddAbs(cpu, 0xba3f, CAMERA_OFFSET_X);
    StaAbs(cpu, 0xba43, CAMERA_X);
    LdaAbs(cpu, 0xba46, BALL_PICTURE_Y);
    AddImm(cpu, 0xba49, HALF_SCREEN_HEIGHT);
    AddAbs(cpu, 0xba4d, CAMERA_OFFSET_Y);
    StaAbs(cpu, 0xba51, CAMERA_Y);
    return Rts(cpu, 0xba54);
}

/* $80:BA55: Returns X and Y = signed steps toward the goal: an eighth of the distance plus
 * 1, at most 4 pixels, and 0 when there. */
static RecompReturn CameraFollowStep(CpuState *cpu) {
    /* Distance to the goal across. */
    LdxImm(cpu, 0xba55, 0);
    LdaAbs(cpu, 0xba58, BALL_PICTURE_X);
    SubImm(cpu, 0xba5b, HALF_SCREEN_WIDTH);
    AddAbs(cpu, 0xba5f, CAMERA_OFFSET_X);
    SubAbs(cpu, 0xba63, CAMERA_X);
    if (!Beq(cpu, 0xba67)) {
        Php(cpu, 0xba69);
        if (!Bpl(cpu, 0xba6a)) {
            EorImm(cpu, 0xba6c, 0xffff);
            IncA(cpu, 0xba6f);
        }
        /* An eighth of it plus 1, at most 4, with the sign put back. */
        LsrA(cpu, 0xba70);
        LsrA(cpu, 0xba71);
        LsrA(cpu, 0xba72);
        IncA(cpu, 0xba73);
        CmpImm(cpu, 0xba74, MOST_STEP);
        if (!Bcc(cpu, 0xba77)) LdaImm(cpu, 0xba79, MOST_STEP);
        Plp(cpu, 0xba7c);
        if (!Bpl(cpu, 0xba7d)) {
            EorImm(cpu, 0xba7f, 0xffff);
            IncA(cpu, 0xba82);
        }
        Tax(cpu, 0xba83);
    }
    /* The same down. */
    LdyImm(cpu, 0xba84, 0);
    LdaAbs(cpu, 0xba87, BALL_PICTURE_Y);
    AddImm(cpu, 0xba8a, HALF_SCREEN_HEIGHT);
    AddAbs(cpu, 0xba8e, CAMERA_OFFSET_Y);
    SubAbs(cpu, 0xba92, CAMERA_Y);
    if (!Beq(cpu, 0xba96)) {
        Php(cpu, 0xba98);
        if (!Bpl(cpu, 0xba99)) {
            EorImm(cpu, 0xba9b, 0xffff);
            IncA(cpu, 0xba9e);
        }
        LsrA(cpu, 0xba9f);
        LsrA(cpu, 0xbaa0);
        LsrA(cpu, 0xbaa1);
        IncA(cpu, 0xbaa2);
        CmpImm(cpu, 0xbaa3, MOST_STEP);
        if (!Bcc(cpu, 0xbaa6)) LdaImm(cpu, 0xbaa8, MOST_STEP);
        Plp(cpu, 0xbaab);
        if (!Bpl(cpu, 0xbaac)) {
            EorImm(cpu, 0xbaae, 0xffff);
            IncA(cpu, 0xbab1);
        }
        Tay(cpu, 0xbab2);
    }
    return Rts(cpu, 0xbab3);
}

/* $80:BAB4: Work out how far the camera should trail behind the ball's motion and move
 * CAMERA_OFFSET_X and CAMERA_OFFSET_Y toward it, by a 32nd of the distance plus 1 each
 * frame. */
static RecompReturn CameraTrailUpdate(CpuState *cpu) {
    /* Distance of the picture since the last frame, across, times 8 and times 16. */
    LdaAbs(cpu, 0xbab4, BALL_PICTURE_X_FRACTION);
    SubAbs(cpu, 0xbab7, OLD_PICTURE_X_FRACTION);
    StaDp(cpu, 0xbabb, 0x00);
    LdaAbs(cpu, 0xbabd, BALL_PICTURE_X);
    SbcAbs(cpu, 0xbac0, OLD_PICTURE_X);
    for (unsigned i = 0; i < 3; ++i) {
        RolDp(cpu, (uint16_t)(0xbac3 + 3 * i), 0x00);
        RolA(cpu, (uint16_t)(0xbac5 + 3 * i));
    }
    LdxDp(cpu, 0xbacc, 0x00);
    StxDp(cpu, 0xbace, 0x02);
    StaDp(cpu, 0xbad0, 0x04);
    RolDp(cpu, 0xbad2, 0x00);
    RolA(cpu, 0xbad4);
    StaDp(cpu, 0xbad5, 0x06);
    /* The sum is 24 times the distance. */
    LdaDp(cpu, 0xbad7, 0x00);
    AddDp(cpu, 0xbad9, 0x02);
    StaDp(cpu, 0xbadc, 0x00);
    LdaDp(cpu, 0xbade, 0x06);
    AdcDp(cpu, 0xbae0, 0x04);
    Php(cpu, 0xbae2);
    if (!Bpl(cpu, 0xbae3)) {
        EorImm(cpu, 0xbae5, 0xffff);
        IncA(cpu, 0xbae8);
    }
    /* Limit it and turn it round: the camera stays behind the motion. */
    CmpImm(cpu, 0xbae9, MOST_TRAIL_X);
    if (!Bcc(cpu, 0xbaec)) LdaImm(cpu, 0xbaee, MOST_TRAIL_X);
    Plp(cpu, 0xbaf1);
    if (!Bmi(cpu, 0xbaf2)) {
        EorImm(cpu, 0xbaf4, 0xffff);
        IncA(cpu, 0xbaf7);
    }
    StaAbs(cpu, 0xbaf8, CAMERA_TRAIL_X);
    /* The same down. */
    LdaAbs(cpu, 0xbafb, BALL_PICTURE_Y_FRACTION);
    SubAbs(cpu, 0xbafe, OLD_PICTURE_Y_FRACTION);
    StaDp(cpu, 0xbb02, 0x00);
    LdaAbs(cpu, 0xbb04, BALL_PICTURE_Y);
    SbcAbs(cpu, 0xbb07, OLD_PICTURE_Y);
    for (unsigned i = 0; i < 3; ++i) {
        RolDp(cpu, (uint16_t)(0xbb0a + 3 * i), 0x00);
        RolA(cpu, (uint16_t)(0xbb0c + 3 * i));
    }
    LdxDp(cpu, 0xbb13, 0x00);
    StxDp(cpu, 0xbb15, 0x02);
    StaDp(cpu, 0xbb17, 0x04);
    RolDp(cpu, 0xbb19, 0x00);
    RolA(cpu, 0xbb1b);
    StaDp(cpu, 0xbb1c, 0x06);
    LdaDp(cpu, 0xbb1e, 0x00);
    AddDp(cpu, 0xbb20, 0x02);
    StaDp(cpu, 0xbb23, 0x00);
    LdaDp(cpu, 0xbb25, 0x06);
    AdcDp(cpu, 0xbb27, 0x04);
    Php(cpu, 0xbb29);
    if (!Bpl(cpu, 0xbb2a)) {
        EorImm(cpu, 0xbb2c, 0xffff);
        IncA(cpu, 0xbb2f);
    }
    /* Limit it and turn it round. */
    CmpImm(cpu, 0xbb30, MOST_TRAIL_Y);
    if (!Bcc(cpu, 0xbb33)) LdaImm(cpu, 0xbb35, MOST_TRAIL_Y);
    Plp(cpu, 0xbb38);
    if (!Bmi(cpu, 0xbb39)) {
        EorImm(cpu, 0xbb3b, 0xffff);
        IncA(cpu, 0xbb3e);
    }
    StaAbs(cpu, 0xbb3f, CAMERA_TRAIL_Y);
    /* Move the trail in use a 32nd of the way to it, and 1 more. */
    LdaAbs(cpu, 0xbb42, CAMERA_TRAIL_X);
    SubAbs(cpu, 0xbb45, CAMERA_OFFSET_X);
    if (!Beq(cpu, 0xbb49)) {
        Php(cpu, 0xbb4b);
        if (!Bpl(cpu, 0xbb4c)) {
            EorImm(cpu, 0xbb4e, 0xffff);
            IncA(cpu, 0xbb51);
        }
        for (unsigned i = 0; i < 5; ++i)
            LsrA(cpu, (uint16_t)(0xbb52 + i));
        IncA(cpu, 0xbb57);
        Plp(cpu, 0xbb58);
        if (!Bpl(cpu, 0xbb59)) {
            EorImm(cpu, 0xbb5b, 0xffff);
            IncA(cpu, 0xbb5e);
        }
        AddAbs(cpu, 0xbb5f, CAMERA_OFFSET_X);
        StaAbs(cpu, 0xbb63, CAMERA_OFFSET_X);
    }
    /* The same down. */
    LdaAbs(cpu, 0xbb66, CAMERA_TRAIL_Y);
    SubAbs(cpu, 0xbb69, CAMERA_OFFSET_Y);
    if (!Beq(cpu, 0xbb6d)) {
        Php(cpu, 0xbb6f);
        if (!Bpl(cpu, 0xbb70)) {
            EorImm(cpu, 0xbb72, 0xffff);
            IncA(cpu, 0xbb75);
        }
        for (unsigned i = 0; i < 5; ++i)
            LsrA(cpu, (uint16_t)(0xbb76 + i));
        IncA(cpu, 0xbb7b);
        Plp(cpu, 0xbb7c);
        if (!Bpl(cpu, 0xbb7d)) {
            EorImm(cpu, 0xbb7f, 0xffff);
            IncA(cpu, 0xbb82);
        }
        AddAbs(cpu, 0xbb83, CAMERA_OFFSET_Y);
        StaAbs(cpu, 0xbb87, CAMERA_OFFSET_Y);
    }
    return Rts(cpu, 0xbb8a);
}

const KdcRoutine kdc_camera_follow_routines[] = {
    { 0x80b943, 3, 0, CameraFollowBall, NULL },
    { 0x80b9ce, 2, 0, CameraFollowApproach, NULL },
    { 0x80ba35, 2, 0, CameraFollowLocked, NULL },
    { 0x80ba55, 2, 0, CameraFollowStep, NULL },
    { 0x80bab4, 2, 0, CameraTrailUpdate, NULL },
};
const unsigned kdc_camera_follow_routine_count =
    sizeof(kdc_camera_follow_routines) / sizeof(kdc_camera_follow_routines[0]);
