/* The UFO and the parasol, $85:ADA0-$85:B80C.
 *
 * Two tasks that draw something in place of the ball or together with it, through the
 * overlay words of the ball's sprite (OVERLAY_LAYOUT, OVERLAY_X, OVERLAY_Y, OVERLAY_SIDE).
 * Both upload a new set of tiles whenever the animation or the direction of the ball needs
 * one, and both end when PLAYER_EFFECT no longer names their ability.
 *
 * The UFO follows UFO_CONTACT: 0 while it flies, 1 while it sinks into the cup or leaves, 2
 * after a crash. The parasol follows ABILITY_PHASE: 0 rolling with the parasol in the hand,
 * 1 in the air below the open parasol, 2 standing or landed. Each phase has a head that sets
 * the callbacks, and a loop that sleeps one frame at a time and jumps to the head of a new
 * phase. The test that ends the parasol sits between the two; it returns to the loop through
 * TASK_RETURN_PC as long as nothing ended. When the parasol ends, a task $34 at its last
 * place lets it disappear.
 *
 * docs/shot-effects.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_HELD = 0x67, BRIGHTNESS = 0x7e, BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88,
    BALL_SPRITE_X = 0x091e, BALL_SPRITE_Y = 0x093e, TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c,
    TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c, TASK_WORD_H = 0x551c, TASK_WORD_I = 0x559c,
    TASK_WORD_E = 0x561c, TASK_WORD_F = 0x569c, TASK_LAYOUTS = 0x5e1c, TASK_RETURN_PC = 0x641c,
    TASK_RETURN_BANK = 0x649c, SCENE_HOLD_C = 0x68f2, ROULETTE_RUNNING = 0x6a06,
    SKY_CHANGING = 0x6a3c, PLAYER_HIDDEN = 0x6a3e, SCENE_HOLD_A = 0x6a8c, BALL_IN_FRONT = 0x6a90,
    PLAYER_MIRROR = 0xd75a, PLAYER_IMAGE = 0xd75e, ABILITY_TIME = 0xd762, PLAYER_MISSES = 0xd76c,
    ABILITY_PHASE = 0xd778, UFO_CONTACT = 0xd77a, PLAYER_POSE = 0xd7d4, PLAYER_STOPPED = 0xd842,
    PLAYER_EFFECT = 0xd85a, PLAYER_FELL_OUT = 0xd876, PLAYER_VELOCITY_X = 0xd87a,
    PLAYER_VELOCITY_Y = 0xd87e, PLAYER_VELOCITY_Z = 0xd882, PLAYER_GRAVITY = 0xd932,
    PLAYER_SINKING = 0xd956, PLAYER_LAYER = 0xd95e, ROLLING_GRAVITY = 0x80db6d,
    UFO_LAYOUTS = 0x85afa9, UFO_STEP_TIMES = 0x85afad, UFO_STEP_COUNTS = 0x85afb0,
    UFO_PICTURE_LISTS = 0x85afba, UFO_UPLOAD_LISTS = 0x85afe6, UFO_UPLOAD_LISTS_SECOND = 0x85affa,
    PARASOL_FLOAT_UPLOADS = 0x85b3b8, PARASOL_FLOAT_X = 0x85b3ff, PARASOL_FLOAT_Y = 0x85b401,
    PARASOL_PICTURES = 0x85b539, PARASOL_ROLL_UPLOADS = 0x85b549, PARASOL_ROLL_X = 0x85b5d9,
    PARASOL_ROLL_Y = 0x85b5db, PARASOL_STAND_UPLOADS = 0x85b69d, PARASOL_STAND_X = 0x85b6dc,
    PARASOL_STAND_Y = 0x85b6de, PARASOL_LAYOUTS = 0x85b7f0,

    /* Values. */
    CONTACT_LEAVES = 1, EFFECT_PARASOL = 2, POSE_ROLLING = 2, PARASOL_PHASES = 3, BUCKET_LAST = 9,
    EFFECT_UFO = 0xa, HUM_FRAMES = 0xa, EFFECT_LIMIT = 0xc, POSE_HANGING = 0x1e,
    POSE_TUMBLING = 0x1f, SOUND_BALL_IN_CUP = 0x21, TASK_PARASOL_LOOSE = 0x34,
    SOUND_UFO_LEAVES = 0x73, SOUND_UFO_CRASH = 0x74, SOUND_UFO_HUM = 0x75, SCREEN_BLANK = 0x80,
    BUTTON_LEFT = 0x200, LAYOUTS_PARASOL_GONE = 0x9381, LAYOUT_PARASOL_OPEN = 0xa144,
    LAYOUT_PARASOL_OPEN_SECOND = 0xa186, UPLOADS_BALL = 0xb1e0, UPLOADS_BALL_SECOND = 0xb1f1,
    NO_IMAGE = 0xffff,
};

static RecompReturn UfoSinkSound(CpuState *cpu);
static RecompReturn UfoFollow(CpuState *cpu);
static RecompReturn UfoAnimate(CpuState *cpu);
static RecompReturn ParasolFloatNext(CpuState *cpu);
static RecompReturn ParasolRollNext(CpuState *cpu);
static RecompReturn ParasolRollStay(CpuState *cpu);
static RecompReturn ParasolStandNext(CpuState *cpu);
static RecompReturn ParasolStandStay(CpuState *cpu);
static RecompReturn ParasolStandUpload(CpuState *cpu);
static RecompReturn ParasolStandOffset(CpuState *cpu);
static RecompReturn ParasolEndTest(CpuState *cpu);
static RecompReturn ParasolLose(CpuState *cpu);
static RecompReturn ParasolOverlay(CpuState *cpu);
static RecompReturn ParasolBallLayer(CpuState *cpu);

/* $85:ADA0: Task $31, the UFO itself. Sets up the animation and the callbacks, hums every 10
 * frames while it flies, and plays a sound when UFO_CONTACT changes to 1 and to 2.
 * TASK_WORD_A = frames left of the animation step, TASK_WORD_C = step, TASK_WORD_D = frames
 * to the next hum, TASK_WORD_F = 4 until the ball sinks into the cup. The words H, I and E
 * belong to the countdown in src/decomp_status_bar.c. */
static RecompReturn UfoTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xada0, PLAYER_WORD);
    LdaLongX(cpu, 0xada3, UFO_LAYOUTS);
    StaAbsY(cpu, 0xada7, TASK_LAYOUTS);
    SetTaskUpdate(cpu, 0xadaa, 0x85ae8f);   /* UfoUpdate */
    SetTaskDraw(cpu, 0xadb6, 0x85af78);   /* UfoDraw */
    /* The first call of UfoAnimate starts step 0. The words H, I and E are for the
     * countdown. */
    SetAbsY(cpu, 0xadc2, TASK_WORD_A, 1);
    StaAbsY(cpu, 0xadc8, TASK_WORD_I);
    StaAbsY(cpu, 0xadcb, TASK_WORD_E);
    DecA(cpu, 0xadce);
    StaAbsY(cpu, 0xadcf, TASK_WORD_C);
    DecA(cpu, 0xadd2);
    StaAbsY(cpu, 0xadd3, TASK_WORD_H);
    SetAbsY(cpu, 0xadd6, TASK_WORD_D, HUM_FRAMES);
    SetAbsY(cpu, 0xaddc, TASK_WORD_F, 4);
    do {
        /* It flies: animate, and hum every 10 frames. */
        GUEST_CALL(JsrBody(cpu, 0xade2, UfoAnimate));
        LdyDp(cpu, 0xade5, DP_TASK);
        SLEEP(0xade7, 0);
        DecTask(cpu, 0xadee, TASK_WORD_D);
        if (!Bne(cpu, 0xadf2)) {
            SetAbsY(cpu, 0xadf4, TASK_WORD_D, HUM_FRAMES);
            /* No hum while something holds the course or the shot is over. */
            LdaAbs(cpu, 0xadfa, SCENE_HOLD_C);
            if (!Bne(cpu, 0xadfd)) {
                LdxAbs(cpu, 0xadff, PLAYER_WORD);
                LdaAbsX(cpu, 0xae02, PLAYER_MISSES);
                OraAbs(cpu, 0xae05, SCENE_HOLD_A);
                OraAbs(cpu, 0xae08, ROULETTE_RUNNING);
                OraAbs(cpu, 0xae0b, SKY_CHANGING);
                if (!Bne(cpu, 0xae0e)) {
                    GUEST_CALL(PlaySound(cpu, 0xae10, SOUND_UFO_HUM));
                    LdyDp(cpu, 0xae17, DP_TASK);
                }
            }
        }
        /* 0 as long as the UFO has touched nothing. */
        LdaAbs(cpu, 0xae19, UFO_CONTACT);
    } while (Beq(cpu, 0xae1c));
    CmpImm(cpu, 0xae1e, CONTACT_LEAVES);
    if (!Bne(cpu, 0xae21)) {
        /* It leaves; the state can still change to a crash. */
        GUEST_CALL(PlaySound(cpu, 0xae23, SOUND_UFO_LEAVES));
        do {
            GUEST_CALL(JsrBody(cpu, 0xae2a, UfoAnimate));
            LdyDp(cpu, 0xae2d, DP_TASK);
            SLEEP(0xae2f, 0);
            GUEST_CALL(JsrBody(cpu, 0xae36, UfoSinkSound));
            LdaAbs(cpu, 0xae39, UFO_CONTACT);
            CmpImm(cpu, 0xae3c, CONTACT_LEAVES);
        } while (Beq(cpu, 0xae3f));
    }
    /* It crashed: start the animation again, at the speed of this state. */
    SetAbsY(cpu, 0xae41, TASK_WORD_A, 1);
    DecA(cpu, 0xae47);
    StaAbsY(cpu, 0xae48, TASK_WORD_C);
    GUEST_CALL(PlaySound(cpu, 0xae4b, SOUND_UFO_CRASH));
    for (;;) {
        /* Until the update ends the task. */
        GUEST_CALL(JsrBody(cpu, 0xae52, UfoAnimate));
        LdyDp(cpu, 0xae55, DP_TASK);
        SLEEP(0xae57, 0);
        GUEST_CALL(JsrBody(cpu, 0xae5e, UfoSinkSound));
        Bra(cpu, 0xae61);
    }
    }
}

/* $85:AE63: Y = the UFO. When the ball sinks into the cup, stop the sound effect and play
 * the sound of the cup a few frames later, once. TASK_WORD_F counts from 4 to -1. */
static RecompReturn UfoSinkSound(CpuState *cpu) {
    LdxAbs(cpu, 0xae63, PLAYER_WORD);
    LdaAbsX(cpu, 0xae66, PLAYER_SINKING);
    if (!Beq(cpu, 0xae69)) {
        /* Negative: done already. */
        LdaAbsY(cpu, 0xae6b, TASK_WORD_F);
        if (!Bmi(cpu, 0xae6e)) {
            CmpImm(cpu, 0xae70, 4);
            if (!Bne(cpu, 0xae73)) {
                /* First the silence, then the sound of the cup four frames later. */
                LdxImm(cpu, 0xae75, 0);
                DecA(cpu, 0xae78);
                StaAbsY(cpu, 0xae79, TASK_WORD_F);
                Bra(cpu, 0xae7c);
            } else {
                DecA(cpu, 0xae7e);
                StaAbsY(cpu, 0xae7f, TASK_WORD_F);
                if (Bpl(cpu, 0xae82)) return Rts(cpu, 0xae8e);
                LdxImm(cpu, 0xae84, SOUND_BALL_IN_CUP);
            }
            Txa(cpu, 0xae87);
            GUEST_CALL(JslGuest(cpu, 0xae88, 0x80b542));   /* KdcHleSoundEffectPlay */
            LdyDp(cpu, 0xae8c, DP_TASK);
        }
    }
    return Rts(cpu, 0xae8e);
}

/* $85:AE8F: Update of the UFO: let the countdown of the last seconds run, unless a scene,
 * the roulette or the change of the sky holds the course, and follow the ball. */
static RecompReturn UfoUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0xae8f, SCENE_HOLD_A);
    OraAbs(cpu, 0xae92, ROULETTE_RUNNING);
    OraAbs(cpu, 0xae95, SKY_CHANGING);
    if (Bne(cpu, 0xae98)) return UfoFollow(cpu);
    /* Negative: the countdown is through. */
    LdaAbsY(cpu, 0xae9a, TASK_WORD_B);
    if (Bmi(cpu, 0xae9d)) return UfoFollow(cpu);
    GUEST_CALL(JslBody(cpu, 0xae9f, 0x84, PortraitUfoCountdown));
    LdyDp(cpu, 0xaea3, DP_TASK);
    return UfoFollow(cpu);
}

/* $85:AEA5: Y = the UFO; the rest of its update. Take the ball's place and drawing order,
 * and clear its speed when ABILITY_TIME is 0. Ends when the ball is no longer a UFO; when
 * the shot is over it may first load the plain ball's tiles, if $D85E is negative and the
 * screen is on. */
static RecompReturn UfoFollow(CpuState *cpu) {
    LdxAbs(cpu, 0xaea5, PLAYER_WORD);
    /* No time left: the ball stands still. */
    LdaAbs(cpu, 0xaea8, ABILITY_TIME);
    if (!Bne(cpu, 0xaeab)) {
        StzAbsX(cpu, 0xaead, PLAYER_VELOCITY_X);
        StzAbsX(cpu, 0xaeb0, PLAYER_VELOCITY_Y);
    }
    /* Follow the ball. */
    LdaAbsX(cpu, 0xaeb3, BALL_SPRITE_X);
    StaAbsY(cpu, 0xaeb6, TASK_X);
    LdaAbsX(cpu, 0xaeb9, BALL_SPRITE_Y);
    StaAbsY(cpu, 0xaebc, TASK_Y);
    LdaAbsX(cpu, 0xaebf, BALL_BUCKET);
    StaAbsY(cpu, 0xaec2, TASK_SPRITE_BUCKET);
    LdaAbsX(cpu, 0xaec5, PLAYER_MISSES);
    if (!Bne(cpu, 0xaec8)) {
        LdaAbsX(cpu, 0xaeca, PLAYER_EFFECT);
        CmpImm(cpu, 0xaecd, EFFECT_UFO);
        if (Bne(cpu, 0xaed0)) {
            LdyDp(cpu, 0xaeef, DP_TASK);
            JmpLong(cpu, 0xaef1, 0x80);
            return KdcHleTaskFree(cpu);
        }
        return Rtl(cpu, 0xaed2);
    }
    /* The shot is over: load the plain ball's tiles, if the screen shows them. */
    LdaAbs(cpu, 0xaed3, 0xd85e);
    if (!Bpl(cpu, 0xaed6)) {
        LdaAbs(cpu, 0xaed8, BRIGHTNESS);
        AndImm(cpu, 0xaedb, SCREEN_BLANK);
        if (!Bne(cpu, 0xaede)) {
            LdaImm(cpu, 0xaee0, UPLOADS_BALL);
            LdxAbs(cpu, 0xaee3, TURN);
            if (!Beq(cpu, 0xaee6)) LdaImm(cpu, 0xaee8, UPLOADS_BALL_SECOND);
            GUEST_CALL(JslGuest(cpu, 0xaeeb, 0x808696));   /* KdcHleUploadListQueue */
        }
    }
    LdyDp(cpu, 0xaeef, DP_TASK);
    JmpLong(cpu, 0xaef1, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:AEF5: One frame of the animation, done by the task. When the step is over, take the
 * next one from the lists for PLAYER_IMAGE and queue its tiles for the player. UFO_CONTACT
 * sets the time of a step. Does nothing when the UFO or the shot is over. */
static RecompReturn UfoAnimate(CpuState *cpu) {
    LdxAbs(cpu, 0xaef5, PLAYER_WORD);
    LdaAbsX(cpu, 0xaef8, PLAYER_EFFECT);
    CmpImm(cpu, 0xaefb, EFFECT_UFO);
    if (!Bne(cpu, 0xaefe)) {
        LdaAbsX(cpu, 0xaf00, PLAYER_MISSES);
        if (!Bne(cpu, 0xaf03)) {
            /* Is the step over? */
            LdyDp(cpu, 0xaf05, DP_TASK);
            DecTask(cpu, 0xaf07, TASK_WORD_A);
            if (Beq(cpu, 0xaf0b)) goto at_af0e;
        }
    }
    return Rts(cpu, 0xaf0d);
at_af0e:
    /* The state sets how long the next step stays. */
    LdxAbs(cpu, 0xaf0e, UFO_CONTACT);
    LdaLongX(cpu, 0xaf11, UFO_STEP_TIMES);
    AndImm(cpu, 0xaf15, 0xff);
    StaAbsY(cpu, 0xaf18, TASK_WORD_A);
    /* The ball's image picks the lists. */
    LdxAbs(cpu, 0xaf1b, PLAYER_WORD);
    LdaAbsX(cpu, 0xaf1e, PLAYER_IMAGE);
    Tax(cpu, 0xaf21);
    AslA(cpu, 0xaf22);
    StaDp(cpu, 0xaf23, 0x04);
    LdaLongX(cpu, 0xaf25, UFO_STEP_COUNTS);
    AndImm(cpu, 0xaf29, 0xff);
    StaDp(cpu, 0xaf2c, 0x00);
    /* The next step, in a circle. */
    LdaAbsY(cpu, 0xaf2e, TASK_WORD_C);
    IncA(cpu, 0xaf31);
    CmpDp(cpu, 0xaf32, 0x00);
    if (!Bcc(cpu, 0xaf34)) SetAbsY(cpu, 0xaf36, TASK_WORD_C, 0);
    StaAbsY(cpu, 0xaf3c, TASK_WORD_C);
    StaDp(cpu, 0xaf3f, 0x02);
    /* The picture of the step. */
    SetDp(cpu, 0xaf41, 0xbe, 0x85);
    LdxDp(cpu, 0xaf46, 0x04);
    LdaLongX(cpu, 0xaf48, UFO_PICTURE_LISTS);
    StaDp(cpu, 0xaf4c, 0xbc);
    LdyDp(cpu, 0xaf4e, 0x02);
    LdaDpLongY(cpu, 0xaf50, 0xbc);
    AndImm(cpu, 0xaf52, 0xff);
    LdyDp(cpu, 0xaf55, DP_TASK);
    StaAbsY(cpu, 0xaf57, TASK_ANIMATION);
    LdxDp(cpu, 0xaf5a, 0x04);
    /* The tiles of the step; each player has lists of his own. */
    LdaAbs(cpu, 0xaf5c, TURN);
    if (!Bne(cpu, 0xaf5f)) {
        LdaLongX(cpu, 0xaf61, UFO_UPLOAD_LISTS);
        Bra(cpu, 0xaf65);
    } else {
        LdaLongX(cpu, 0xaf67, UFO_UPLOAD_LISTS_SECOND);
    }
    StaDp(cpu, 0xaf6b, 0xbc);
    LdaDp(cpu, 0xaf6d, 0x02);
    AslA(cpu, 0xaf6f);
    Tay(cpu, 0xaf70);
    LdaDpLongY(cpu, 0xaf71, 0xbc);
    GUEST_CALL(JslGuest(cpu, 0xaf73, 0x808696));   /* KdcHleUploadListQueue */
    return Rts(cpu, 0xaf77);
}

/* $85:AF78: Draw callback: hand the layout and the place on the screen to the ball's
 * overlay. A negative TASK_ANIMATION leaves the overlay as it is. */
static RecompReturn UfoDraw(CpuState *cpu) {
    LdaAbsY(cpu, 0xaf78, TASK_ANIMATION);
    if (!Bmi(cpu, 0xaf7b)) {
        AslA(cpu, 0xaf7d);
        AddAbsY(cpu, 0xaf7e, TASK_LAYOUTS);
        StaDp(cpu, 0xaf82, 0x00);
        LdaAbs(cpu, 0xaf84, 0x9e);
        StaDp(cpu, 0xaf87, 0x02);
        LdaDpLong(cpu, 0xaf89, 0x00);
        LdxAbs(cpu, 0xaf8b, PLAYER_WORD);
        StaAbsX(cpu, 0xaf8e, OVERLAY_LAYOUT);
        LdaAbsY(cpu, 0xaf91, TASK_X);
        SubAbs(cpu, 0xaf94, BG_SCROLL_X);
        StaAbsX(cpu, 0xaf98, OVERLAY_X);
        LdaAbsY(cpu, 0xaf9b, TASK_Y);
        SubAbs(cpu, 0xaf9e, BG_SCROLL_Y);
        StaAbsX(cpu, 0xafa2, OVERLAY_Y);
        StzAbsX(cpu, 0xafa5, OVERLAY_SIDE);
    }
    return Rtl(cpu, 0xafa8);
}

/* $85:B202: Task $34, a parasol without a ball that holds it. With TASK_WORD_B = 0 it shows
 * the parasol over the ball for 57 frames, when the ability is announced. Otherwise it is
 * the parasol that a ball just lost: one last picture at its place, unless TASK_WORD_D is
 * set, then three pictures while it disappears. */
static RecompReturn ParasolLooseTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xb202, TASK_WORD_B);
    if (!Bne(cpu, 0xb205)) {
        /* Announced: open over the ball for 57 frames. */
        SetTaskDraw(cpu, 0xb207, 0x85b220);   /* ParasolAnnounceDraw */
        SLEEP(0xb213, 56);
        LdyDp(cpu, 0xb21a, DP_TASK);
        JmpLong(cpu, 0xb21c, 0x80);
        return KdcHleTaskFree(cpu);
    }
    /* Lost: in front of the ball or behind it, as it was in the hand. */
    LdxAbs(cpu, 0xb258, PLAYER_WORD);
    LdaAbsX(cpu, 0xb25b, BALL_BUCKET);
    CmpImm(cpu, 0xb25e, BUCKET_LAST);
    if (!Beq(cpu, 0xb261)) AddAbsX(cpu, 0xb263, BALL_IN_FRONT);
    StaAbsY(cpu, 0xb267, TASK_SPRITE_BUCKET);
    LdaAbs(cpu, 0xb26a, PLAYER_WORD);
    StaAbsY(cpu, 0xb26d, TASK_WORD_H);
    SetAbsY(cpu, 0xb270, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xb276, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xb279, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xb27c, TASK_VELOCITY_Y_FRACTION);
    SetTaskUpdate(cpu, 0xb27f, 0x80e55a);   /* KdcHleSpriteDrawWorld */
    /* One more time the way it was in the hand. */
    LdaAbsY(cpu, 0xb28b, TASK_WORD_D);
    if (!Bne(cpu, 0xb28e)) {
        SetTaskDraw(cpu, 0xb290, 0x85b2dc);   /* ParasolLooseDraw */
    }
    /* Then it disappears in three pictures. */
    SetAbsY(cpu, 0xb29c, TASK_LAYOUTS, LAYOUTS_PARASOL_GONE);
    SetAbsY(cpu, 0xb2a2, TASK_ANIMATION, 0);
    SLEEP(0xb2a8, 3);
    SetAbsY(cpu, 0xb2af, TASK_DRAW_PC, 0);
    IncTask(cpu, 0xb2b5, TASK_ANIMATION);
    SLEEP(0xb2b9, 1);
    IncTask(cpu, 0xb2c0, TASK_ANIMATION);
    SLEEP(0xb2c4, 1);
    IncTask(cpu, 0xb2cb, TASK_ANIMATION);
    SLEEP(0xb2cf, 1);
    LdyDp(cpu, 0xb2d6, DP_TASK);
    JmpLong(cpu, 0xb2d8, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:B220: Draw callback of the announced parasol: the open parasol as the ball's overlay,
 * with the offset for the direction the ball faces. */
static RecompReturn ParasolAnnounceDraw(CpuState *cpu) {
    LdaImm(cpu, 0xb220, LAYOUT_PARASOL_OPEN);
    LdyAbs(cpu, 0xb223, PLAYER_WORD);
    if (!Beq(cpu, 0xb226)) LdaImm(cpu, 0xb228, LAYOUT_PARASOL_OPEN_SECOND);
    StaAbsY(cpu, 0xb22b, OVERLAY_LAYOUT);
    /* Offset by the direction, two words each. */
    LdaAbsY(cpu, 0xb22e, PLAYER_MIRROR);
    LsrA(cpu, 0xb231);
    AslA(cpu, 0xb232);
    AslA(cpu, 0xb233);
    Tax(cpu, 0xb234);
    LdaAbsY(cpu, 0xb235, BALL_SPRITE_Y);
    AddLongX(cpu, 0xb238, PARASOL_STAND_Y);
    SubAbs(cpu, 0xb23d, BG_SCROLL_Y);
    StaAbsY(cpu, 0xb241, OVERLAY_Y);
    LdaAbsY(cpu, 0xb244, BALL_SPRITE_X);
    AddLongX(cpu, 0xb247, PARASOL_STAND_X);
    SubAbs(cpu, 0xb24c, BG_SCROLL_X);
    StaAbsY(cpu, 0xb250, OVERLAY_X);
    Tyx(cpu, 0xb253);
    StzAbsX(cpu, 0xb254, OVERLAY_SIDE);
    return Rtl(cpu, 0xb257);
}

/* $85:B2DC: Draw callback of a lost parasol: the layout it had in the hand, for the player
 * TASK_WORD_H, as a sprite on the course. */
static RecompReturn ParasolLooseDraw(CpuState *cpu) {
    Tyx(cpu, 0xb2dc);
    LdaAbsY(cpu, 0xb2dd, TASK_WORD_H);
    AddAbsX(cpu, 0xb2e0, TASK_ANIMATION);
    LdaWordTable(cpu, 0xb2e4, PARASOL_LAYOUTS);
    StaDp(cpu, 0xb2ea, 0xc0);
    LdaAbsY(cpu, 0xb2ec, TASK_SPRITE_BUCKET);
    Pha(cpu, 0xb2ef);
    LdxAbsY(cpu, 0xb2f0, TASK_X);
    LdaAbsY(cpu, 0xb2f3, TASK_Y);
    Tay(cpu, 0xb2f6);
    Pla(cpu, 0xb2f7);
    JmpLong(cpu, 0xb2f8, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $85:B2FC: Task $33, the parasol in the hand of the ball. Goes to the head of the phase
 * ABILITY_PHASE; a phase above 2 would hang. */
static RecompReturn ParasolTask(CpuState *cpu) {
    SetAbsY(cpu, 0xb2fc, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xb302, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xb305, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xb308, TASK_VELOCITY_Y_FRACTION);
    LdaAbs(cpu, 0xb30b, ABILITY_PHASE);
    CmpImm(cpu, 0xb30e, PARASOL_PHASES);
    while (Bcs(cpu, 0xb311)) {}
    AslA(cpu, 0xb313);
    Tax(cpu, 0xb314);
    return JmpTableAway(cpu, 0xb315, 0xb318);
}

/* $85:B31E: Head of phase 1: the ball hangs below the open parasol. Sets the callbacks and
 * the pose, and makes the first update load the tiles. */
static RecompReturn ParasolFloat(CpuState *cpu) {
    SetTaskUpdate(cpu, 0xb31e, 0x85b381);   /* ParasolFloatUpdate */
    SetTaskDraw(cpu, 0xb32a, 0x85b3dc);   /* ParasolFloatDraw */
    SetAbsY(cpu, 0xb336, TASK_WORD_B, NO_IMAGE);
    LdxAbs(cpu, 0xb33c, PLAYER_WORD);
    SetAbsX(cpu, 0xb33f, PLAYER_POSE, POSE_HANGING);
    return ParasolFloatNext(cpu);
}

/* $85:B345: Loop of phase 1: go on by ABILITY_PHASE. */
static RecompReturn ParasolFloatNext(CpuState *cpu) {
    LdaAbs(cpu, 0xb345, ABILITY_PHASE);
    CmpImm(cpu, 0xb348, PARASOL_PHASES);
    while (Bcs(cpu, 0xb34b)) {}
    AslA(cpu, 0xb34d);
    Tax(cpu, 0xb34e);
    return JmpTableAway(cpu, 0xb34f, 0xb352);
}

/* $85:B358: Phase 1 goes on: test the end and sleep a frame. If the ball fell out of the
 * course, the ability ends here: the ball falls with the gravity of a rolling ball and turns
 * with the parasol, one way or the other by whether Left is held at that moment, until the
 * shot is over. */
static RecompReturn ParasolFloatStay(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* A fall out of the course has an end of its own. */
    LdxAbs(cpu, 0xb358, PLAYER_WORD);
    LdaAbsX(cpu, 0xb35b, PLAYER_FELL_OUT);
    AndImm(cpu, 0xb35e, 1);
    if (!Bne(cpu, 0xb361)) {
        LdyDp(cpu, 0xb363, DP_TASK);
        /* ParasolEndTest comes back here while the parasol lasts. */
        SetTaskReturn(cpu, 0xb365, 0x85b375);
        JmpLong(cpu, 0xb371, 0x85);
        return ParasolEndTest(cpu);
    case 0xb375:
        SLEEP(0xb375, 0);
        Bra(cpu, 0xb37c);
        return ParasolFloatNext(cpu);
    }
    JmpAbs(cpu, 0xb37e);
    /* The ability is over, but this task goes on: the ball falls and turns with the parasol. */
    LdxAbs(cpu, 0xb41f, PLAYER_WORD);
    SetAbsX(cpu, 0xb422, PLAYER_POSE, POSE_TUMBLING);
    LdaLong(cpu, 0xb428, ROLLING_GRAVITY);
    StaAbsX(cpu, 0xb42c, PLAYER_GRAVITY);
    StzAbsX(cpu, 0xb42f, PLAYER_VELOCITY_Z);
    SetAbsX(cpu, 0xb432, PLAYER_EFFECT, 0);
    /* Turn every 6 frames, one way if Left is held now and the other way if not. */
    SetTaskUpdate(cpu, 0xb438, 0x85b47b);   /* ParasolTumbleUpdate */
    SetAbsY(cpu, 0xb444, TASK_WORD_A, 0xffff);
    SetAbsY(cpu, 0xb44a, TASK_WORD_C, 0xf);
    LdxImm(cpu, 0xb450, 1);
    LdaAbs(cpu, 0xb453, PAD_HELD);
    AndImm(cpu, 0xb456, BUTTON_LEFT);
    if (!Bne(cpu, 0xb459)) LdxImm(cpu, 0xb45b, 0xffff);
    Txa(cpu, 0xb45e);
    StaAbsY(cpu, 0xb45f, TASK_WORD_D);
    for (;;) {
        /* Until the shot is over or another ability starts. */
        LdxAbs(cpu, 0xb462, PLAYER_WORD);
        LdaAbsX(cpu, 0xb465, PLAYER_EFFECT);
        if (Bne(cpu, 0xb468)) break;
        LdaAbsX(cpu, 0xb46a, PLAYER_MISSES);
        if (Bne(cpu, 0xb46d)) break;
        SLEEP(0xb46f, 0);
        Bra(cpu, 0xb476);
    }
    JmpAbs(cpu, 0xb478);
    return ParasolLose(cpu);
    }
}

/* $85:B381: Update of phase 1: when PLAYER_IMAGE changed, choose the parasol's picture and
 * queue the tiles of the player. TASK_WORD_B keeps the image, $FFFF = none yet. */
static RecompReturn ParasolFloatUpdate(CpuState *cpu) {
    Tyx(cpu, 0xb381);
    LdyAbs(cpu, 0xb382, PLAYER_WORD);
    LdaAbsY(cpu, 0xb385, PLAYER_IMAGE);
    CmpAbsX(cpu, 0xb388, TASK_WORD_B);
    if (!Beq(cpu, 0xb38b)) {
        /* A new direction: the picture and its tiles. */
        StaAbsX(cpu, 0xb38d, TASK_WORD_B);
        Txy(cpu, 0xb390);
        AndImm(cpu, 0xb391, 0xe);
        StaDp(cpu, 0xb394, 0xb6);
        Tax(cpu, 0xb396);
        LdaLongX(cpu, 0xb397, PARASOL_PICTURES);
        AndImm(cpu, 0xb39b, 0xff);
        StaAbsY(cpu, 0xb39e, TASK_ANIMATION);
        /* The list of uploads for this player. */
        SetDp(cpu, 0xb3a1, 0xbe, 0x85);
        LdxAbs(cpu, 0xb3a6, PLAYER_WORD);
        LdaLongX(cpu, 0xb3a9, PARASOL_FLOAT_UPLOADS);
        StaDp(cpu, 0xb3ad, 0xbc);
        LdyDp(cpu, 0xb3af, 0xb6);
        LdaDpLongY(cpu, 0xb3b1, 0xbc);
        GUEST_CALL(JslGuest(cpu, 0xb3b3, 0x808696));   /* KdcHleUploadListQueue */
    }
    return Rtl(cpu, 0xb3b7);
}

/* $85:B3DC: Draw callback of phase 1: the parasol above the ball, by the direction the ball
 * faces. */
static RecompReturn ParasolFloatDraw(CpuState *cpu) {
    LdxAbs(cpu, 0xb3dc, PLAYER_WORD);
    LdaAbsX(cpu, 0xb3df, PLAYER_MIRROR);
    LsrA(cpu, 0xb3e2);
    AslA(cpu, 0xb3e3);
    LdaWordTable(cpu, 0xb3e4, PARASOL_FLOAT_X);
    StaDp(cpu, 0xb3ea, 0xb6);
    LdaLongX(cpu, 0xb3ec, PARASOL_FLOAT_Y);
    StaDp(cpu, 0xb3f0, 0xb8);
    /* On the front side of the ball. */
    LdxAbs(cpu, 0xb3f2, PLAYER_WORD);
    StzAbsX(cpu, 0xb3f5, OVERLAY_SIDE);
    GUEST_CALL(JsrBody(cpu, 0xb3f8, ParasolOverlay));
    GUEST_CALL(JsrBody(cpu, 0xb3fb, ParasolBallLayer));
    return Rtl(cpu, 0xb3fe);
}

/* $85:B47B: Update of a fall out of the course: every 6 frames, turn the ball by one of
 * eight directions, TASK_WORD_D = 1 or -1. TASK_WORD_A = direction, TASK_WORD_C = frames
 * left. */
static RecompReturn ParasolTumbleUpdate(CpuState *cpu) {
    DecTask(cpu, 0xb47b, TASK_WORD_C);
    if (!Bne(cpu, 0xb47f)) {
        SetAbsY(cpu, 0xb481, TASK_WORD_C, 6);
        /* The next of eight directions, for the ball's image and its mirror flag. */
        LdxAbs(cpu, 0xb487, PLAYER_WORD);
        LdaAbsY(cpu, 0xb48a, TASK_WORD_D);
        StaDp(cpu, 0xb48d, 0xb0);
        LdaAbsY(cpu, 0xb48f, TASK_WORD_A);
        AddDp(cpu, 0xb492, 0xb0);
        AndImm(cpu, 0xb495, 7);
        StaAbsY(cpu, 0xb498, TASK_WORD_A);
        AslA(cpu, 0xb49b);
        StaAbsX(cpu, 0xb49c, PLAYER_IMAGE);
        StaAbsX(cpu, 0xb49f, PLAYER_MIRROR);
        JmpAbs(cpu, 0xb4a2);
        return ParasolFloatUpdate(cpu);
    }
    return Rtl(cpu, 0xb4a5);
}

/* $85:B4A6: Head of phase 0: the ball rolls with the parasol beside it. Sets the callbacks
 * and the pose, unless PLAYER_EFFECT is 12 or more. */
static RecompReturn ParasolRoll(CpuState *cpu) {
    SetTaskUpdate(cpu, 0xb4a6, 0x85b503);   /* ParasolRollUpdate */
    SetTaskDraw(cpu, 0xb4b2, 0x85b58d);   /* ParasolRollDraw */
    SetAbsY(cpu, 0xb4be, TASK_WORD_B, NO_IMAGE);
    /* The abilities from 12 on have a pose of their own. */
    LdxAbs(cpu, 0xb4c4, PLAYER_WORD);
    LdaAbsX(cpu, 0xb4c7, PLAYER_EFFECT);
    CmpImm(cpu, 0xb4ca, EFFECT_LIMIT);
    if (Bcs(cpu, 0xb4cd)) return ParasolRollStay(cpu);
    SetAbsX(cpu, 0xb4cf, PLAYER_POSE, POSE_ROLLING);
    return ParasolRollNext(cpu);
}

/* $85:B4D5: Loop of phase 0: go on by ABILITY_PHASE. */
static RecompReturn ParasolRollNext(CpuState *cpu) {
    LdaAbs(cpu, 0xb4d5, ABILITY_PHASE);
    CmpImm(cpu, 0xb4d8, PARASOL_PHASES);
    while (Bcs(cpu, 0xb4db)) {}
    AslA(cpu, 0xb4dd);
    Tax(cpu, 0xb4de);
    return JmpTableAway(cpu, 0xb4df, 0xb4e2);
}

/* $85:B4E8: Phase 0 goes on: test the end and sleep a frame. */
static RecompReturn ParasolRollStay(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdyDp(cpu, 0xb4e8, DP_TASK);
    SetTaskReturn(cpu, 0xb4ea, 0x85b4fa);
    JmpLong(cpu, 0xb4f6, 0x85);
    return ParasolEndTest(cpu);
case 0xb4fa:
    SLEEP(0xb4fa, 0);
    Bra(cpu, 0xb501);
    return ParasolRollNext(cpu);
    }
}

/* $85:B503: Update of phase 0: like ParasolFloatUpdate, with 16 instead of 8 directions of
 * tiles. */
static RecompReturn ParasolRollUpdate(CpuState *cpu) {
    Tyx(cpu, 0xb503);
    LdyAbs(cpu, 0xb504, PLAYER_WORD);
    LdaAbsY(cpu, 0xb507, PLAYER_IMAGE);
    CmpAbsX(cpu, 0xb50a, TASK_WORD_B);
    if (!Beq(cpu, 0xb50d)) {
        /* A new direction: the picture and its tiles. */
        StaAbsX(cpu, 0xb50f, TASK_WORD_B);
        Txy(cpu, 0xb512);
        StaDp(cpu, 0xb513, 0xb6);
        Tax(cpu, 0xb515);
        LdaLongX(cpu, 0xb516, PARASOL_PICTURES);
        AndImm(cpu, 0xb51a, 0xff);
        StaAbsY(cpu, 0xb51d, TASK_ANIMATION);
        /* The list of uploads for this player. */
        SetDp(cpu, 0xb520, 0xbe, 0x85);
        LdxAbs(cpu, 0xb525, PLAYER_WORD);
        LdaLongX(cpu, 0xb528, PARASOL_ROLL_UPLOADS);
        StaDp(cpu, 0xb52c, 0xbc);
        LdaDp(cpu, 0xb52e, 0xb6);
        AslA(cpu, 0xb530);
        Tay(cpu, 0xb531);
        LdaDpLongY(cpu, 0xb532, 0xbc);
        GUEST_CALL(JslGuest(cpu, 0xb534, 0x808696));   /* KdcHleUploadListQueue */
    }
    return Rtl(cpu, 0xb538);
}

/* $85:B58D: Draw callback of phase 0: the parasol beside the ball, on the other side of it
 * for the directions 3 to 9 than for the rest. */
static RecompReturn ParasolRollDraw(CpuState *cpu) {
    /* Direct page $BA = direction, $B6 and $B8 = distance from the ball. */
    LdxAbs(cpu, 0xb58d, PLAYER_WORD);
    LdaAbsX(cpu, 0xb590, PLAYER_MIRROR);
    StaDp(cpu, 0xb593, 0xba);
    AslA(cpu, 0xb595);
    LdaWordTable(cpu, 0xb596, PARASOL_ROLL_X);
    StaDp(cpu, 0xb59c, 0xb6);
    LdaLongX(cpu, 0xb59e, PARASOL_ROLL_Y);
    StaDp(cpu, 0xb5a2, 0xb8);
    /* Directions 3 to 9: on the front side of the ball. */
    LdaDp(cpu, 0xb5a4, 0xba);
    CmpImm(cpu, 0xb5a6, 3);
    if (!Bcc(cpu, 0xb5a9)) {
        CmpImm(cpu, 0xb5ab, 0xa);
        if (!Bcs(cpu, 0xb5ae)) {
            LdxAbs(cpu, 0xb5b0, PLAYER_WORD);
            StzAbsX(cpu, 0xb5b3, OVERLAY_SIDE);
            GUEST_CALL(JsrBody(cpu, 0xb5b6, ParasolOverlay));
            GUEST_CALL(JsrBody(cpu, 0xb5b9, ParasolBallLayer));
            return Rtl(cpu, 0xb5bc);
        }
    }
    /* The others: on the back side. */
    LdaDp(cpu, 0xb5bd, 0xb6);
    Pha(cpu, 0xb5bf);
    LdaDp(cpu, 0xb5c0, 0xb8);
    Pha(cpu, 0xb5c2);
    GUEST_CALL(JsrBody(cpu, 0xb5c3, ParasolBallLayer));
    Pla(cpu, 0xb5c6);
    StaDp(cpu, 0xb5c7, 0xb8);
    Pla(cpu, 0xb5c9);
    StaDp(cpu, 0xb5ca, 0xb6);
    LdxAbs(cpu, 0xb5cc, PLAYER_WORD);
    SetAbsX(cpu, 0xb5cf, OVERLAY_SIDE, 1);
    GUEST_CALL(JsrBody(cpu, 0xb5d5, ParasolOverlay));
    return Rtl(cpu, 0xb5d8);
}

/* $85:B619: Head of phase 2: the ball hardly moves or has landed. Loads the tiles and the
 * offset once; they do not follow the ball's direction. No update. */
static RecompReturn ParasolStand(CpuState *cpu) {
    SetAbsY(cpu, 0xb619, TASK_CALLBACK_PC, 0);
    SetTaskDraw(cpu, 0xb61f, 0x85b6fc);   /* ParasolStandDraw */
    GUEST_CALL(JsrBody(cpu, 0xb62b, ParasolStandUpload));
    GUEST_CALL(JsrBody(cpu, 0xb62e, ParasolStandOffset));
    /* The abilities from 12 on have a pose of their own. */
    LdxAbs(cpu, 0xb631, PLAYER_WORD);
    LdaAbsX(cpu, 0xb634, PLAYER_EFFECT);
    CmpImm(cpu, 0xb637, EFFECT_LIMIT);
    if (Bcs(cpu, 0xb63a)) return ParasolStandStay(cpu);
    SetAbsX(cpu, 0xb63c, PLAYER_POSE, POSE_HANGING);
    return ParasolStandNext(cpu);
}

/* $85:B642: Loop of phase 2: go on by ABILITY_PHASE. */
static RecompReturn ParasolStandNext(CpuState *cpu) {
    LdaAbs(cpu, 0xb642, ABILITY_PHASE);
    CmpImm(cpu, 0xb645, PARASOL_PHASES);
    while (Bcs(cpu, 0xb648)) {}
    AslA(cpu, 0xb64a);
    Tax(cpu, 0xb64b);
    return JmpTableAway(cpu, 0xb64c, 0xb64f);
}

/* $85:B655: Phase 2 goes on: test the end and sleep a frame. */
static RecompReturn ParasolStandStay(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdyDp(cpu, 0xb655, DP_TASK);
    SetTaskReturn(cpu, 0xb657, 0x85b667);
    JmpLong(cpu, 0xb663, 0x85);
    return ParasolEndTest(cpu);
case 0xb667:
    SLEEP(0xb667, 0);
    Bra(cpu, 0xb66e);
    return ParasolStandNext(cpu);
    }
}

/* $85:B670: Y = the parasol. Choose its picture for PLAYER_IMAGE and queue the tiles of
 * phase 2. */
static RecompReturn ParasolStandUpload(CpuState *cpu) {
    LdxAbs(cpu, 0xb670, PLAYER_WORD);
    LdaAbsX(cpu, 0xb673, PLAYER_IMAGE);
    AndImm(cpu, 0xb676, 0xe);
    Tax(cpu, 0xb679);
    StaDp(cpu, 0xb67a, 0xb6);
    LdaLongX(cpu, 0xb67c, PARASOL_PICTURES);
    AndImm(cpu, 0xb680, 0xff);
    StaAbsY(cpu, 0xb683, TASK_ANIMATION);
    SetDp(cpu, 0xb686, 0xbe, 0x85);
    LdxAbs(cpu, 0xb68b, PLAYER_WORD);
    LdaLongX(cpu, 0xb68e, PARASOL_STAND_UPLOADS);
    StaDp(cpu, 0xb692, 0xbc);
    LdyDp(cpu, 0xb694, 0xb6);
    LdaDpLongY(cpu, 0xb696, 0xbc);
    GUEST_CALL(JslGuest(cpu, 0xb698, 0x808696));   /* KdcHleUploadListQueue */
    return Rts(cpu, 0xb69c);
}

/* $85:B6C1: Set TASK_WORD_E and TASK_WORD_F, the parasol's distance from the ball in x and
 * y, by the direction the ball faces. Returns Y = the task. */
static RecompReturn ParasolStandOffset(CpuState *cpu) {
    LdyDp(cpu, 0xb6c1, DP_TASK);
    LdxAbs(cpu, 0xb6c3, PLAYER_WORD);
    LdaAbsX(cpu, 0xb6c6, PLAYER_MIRROR);
    LsrA(cpu, 0xb6c9);
    AslA(cpu, 0xb6ca);
    LdaWordTable(cpu, 0xb6cb, PARASOL_STAND_X);
    StaAbsY(cpu, 0xb6d1, TASK_WORD_E);
    LdaLongX(cpu, 0xb6d4, PARASOL_STAND_Y);
    StaAbsY(cpu, 0xb6d8, TASK_WORD_F);
    return Rts(cpu, 0xb6db);
}

/* $85:B6FC: Draw callback of phase 2: the parasol at the distance that ParasolStandOffset
 * chose. */
static RecompReturn ParasolStandDraw(CpuState *cpu) {
    LdaAbsY(cpu, 0xb6fc, TASK_WORD_E);
    StaDp(cpu, 0xb6ff, 0xb6);
    LdaAbsY(cpu, 0xb701, TASK_WORD_F);
    StaDp(cpu, 0xb704, 0xb8);
    LdxAbs(cpu, 0xb706, PLAYER_WORD);
    StzAbsX(cpu, 0xb709, OVERLAY_SIDE);
    GUEST_CALL(JsrBody(cpu, 0xb70c, ParasolOverlay));
    GUEST_CALL(JsrBody(cpu, 0xb70f, ParasolBallLayer));
    return Rtl(cpu, 0xb712);
}

/* $85:B713: Y = the parasol. While the ball has the parasol and the shot runs, jump back to
 * TASK_RETURN_PC. Otherwise show the plain ball again, or none when it sinks into the cup,
 * and end with ParasolLose. */
static RecompReturn ParasolEndTest(CpuState *cpu) {
    /* Still the parasol, and the shot still runs? */
    LdxAbs(cpu, 0xb713, PLAYER_WORD);
    LdaAbsX(cpu, 0xb716, PLAYER_EFFECT);
    CmpImm(cpu, 0xb719, EFFECT_LIMIT);
    if (!Bcs(cpu, 0xb71c)) {
        CmpImm(cpu, 0xb71e, EFFECT_PARASOL);
        if (!Bne(cpu, 0xb721)) {
            LdaAbsX(cpu, 0xb723, PLAYER_MISSES);
            if (!Bne(cpu, 0xb726)) {
                /* Go on at the return address. */
                LdaAbsY(cpu, 0xb728, TASK_RETURN_PC);
                StaDp(cpu, 0xb72b, 0xde);
                LdaAbsY(cpu, 0xb72d, TASK_RETURN_BANK);
                StaDp(cpu, 0xb730, 0xe0);
                return JmlAway(cpu, 0xb732, 0x1ede);
            }
        }
    }
    /* It is over: the plain ball again, or no ball at all in the cup. */
    LdxAbs(cpu, 0xb735, PLAYER_WORD);
    LdyDp(cpu, 0xb738, DP_TASK);
    LdaAbsX(cpu, 0xb73a, PLAYER_SINKING);
    if (!Bne(cpu, 0xb73d)) {
        GUEST_CALL(JslBody(cpu, 0xb73f, 0x87, BallDirectionShow));
        Bra(cpu, 0xb743);
        return ParasolLose(cpu);
    }
    LdaImm(cpu, 0xb745, 0xffff);
    LdxAbs(cpu, 0xb748, PLAYER_WORD);
    StaAbsX(cpu, 0xb74b, ACTOR_POSE);
    StaAbsX(cpu, 0xb74e, PLAYER_LAYER);
    return ParasolLose(cpu);
}

/* $85:B751: End the parasol: create a loose one (task $34) in its place with its picture. If
 * the ball still rolls, the last picture in the hand is left out. */
static RecompReturn ParasolLose(CpuState *cpu) {
    /* The parasol disappears where it was. */
    GUEST_CALL(CreateTask(cpu, 0xb751, TASK_PARASOL_LOOSE));
    LdxDp(cpu, 0xb758, DP_TASK);
    LdaAbsX(cpu, 0xb75a, TASK_X);
    StaAbsY(cpu, 0xb75d, TASK_X);
    LdaAbsX(cpu, 0xb760, TASK_Y);
    StaAbsY(cpu, 0xb763, TASK_Y);
    LdaAbsX(cpu, 0xb766, TASK_ANIMATION);
    StaAbsY(cpu, 0xb769, TASK_ANIMATION);
    LdaAbs(cpu, 0xb76c, ABILITY_PHASE);
    StaAbsY(cpu, 0xb76f, TASK_WORD_C);
    /* The same drawing order as in the hand. */
    LdxAbs(cpu, 0xb772, PLAYER_WORD);
    LdaAbsX(cpu, 0xb775, BALL_BUCKET);
    CmpImm(cpu, 0xb778, BUCKET_LAST);
    if (!Beq(cpu, 0xb77b)) AddAbsX(cpu, 0xb77d, BALL_IN_FRONT);
    StaAbsY(cpu, 0xb781, TASK_SPRITE_BUCKET);
    /* The words A and C are set for the loose parasol, which does not read them. */
    LdaAbsX(cpu, 0xb784, PLAYER_IMAGE);
    StaAbsY(cpu, 0xb787, TASK_WORD_A);
    SetAbsY(cpu, 0xb78a, TASK_WORD_D, 0);
    /* The ball has not stopped: the loose parasol starts with its first picture. The second
     * half of the test has no player offset. */
    LdaAbsX(cpu, 0xb790, PLAYER_STOPPED);
    OraAbs(cpu, 0xb793, PLAYER_MISSES);
    if (!Bne(cpu, 0xb796)) SetAbsY(cpu, 0xb798, TASK_WORD_D, 1);
    SetAbsY(cpu, 0xb79e, TASK_WORD_B, 1);
    LdyDp(cpu, 0xb7a4, DP_TASK);
    JmpLong(cpu, 0xb7a6, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:B7AA: Direct page $B6, $B8 = distance from the ball. Set the overlay to the parasol's
 * layout for its picture and player, and its place on the course. While the ball is hidden,
 * OVERLAY_SIDE becomes $FFFF: no overlay. */
static RecompReturn ParasolOverlay(CpuState *cpu) {
    /* Hidden ball: no overlay either. */
    LdxAbs(cpu, 0xb7aa, PLAYER_WORD);
    LdaAbsX(cpu, 0xb7ad, PLAYER_HIDDEN);
    if (!Beq(cpu, 0xb7b0)) {
        SetAbsX(cpu, 0xb7b2, OVERLAY_SIDE, 0xffff);
        Bra(cpu, 0xb7b8);
    } else {
        /* Two pictures for each player. */
        LdyDp(cpu, 0xb7ba, DP_TASK);
        LdaAbsY(cpu, 0xb7bc, TASK_ANIMATION);
        AddAbs(cpu, 0xb7bf, PLAYER_WORD);
        LdaWordTable(cpu, 0xb7c3, PARASOL_LAYOUTS);
        LdxAbs(cpu, 0xb7c9, PLAYER_WORD);
        StaAbsX(cpu, 0xb7cc, OVERLAY_LAYOUT);
        /* Place on the course for the task, place on the screen for the overlay. */
        LdaAbsX(cpu, 0xb7cf, BALL_SPRITE_X);
        AddDp(cpu, 0xb7d2, 0xb6);
        StaAbsY(cpu, 0xb7d5, TASK_X);
        SubAbs(cpu, 0xb7d8, BG_SCROLL_X);
        StaAbsX(cpu, 0xb7dc, OVERLAY_X);
        LdaAbsX(cpu, 0xb7df, BALL_SPRITE_Y);
        AddDp(cpu, 0xb7e2, 0xb8);
        StaAbsY(cpu, 0xb7e5, TASK_Y);
        SubAbs(cpu, 0xb7e8, BG_SCROLL_Y);
        StaAbsX(cpu, 0xb7ec, OVERLAY_Y);
    }
    return Rts(cpu, 0xb7ef);
}

/* $85:B7F8: Set PLAYER_LAYER to the parasol's picture plus 6, the layer of a ball that holds
 * it, unless the ball is hidden. */
static RecompReturn ParasolBallLayer(CpuState *cpu) {
    LdxAbs(cpu, 0xb7f8, PLAYER_WORD);
    LdaAbsX(cpu, 0xb7fb, PLAYER_HIDDEN);
    if (!Bne(cpu, 0xb7fe)) {
        LdyDp(cpu, 0xb800, DP_TASK);
        LdaAbsY(cpu, 0xb802, TASK_ANIMATION);
        AddImm(cpu, 0xb805, 6);
        StaAbsX(cpu, 0xb809, PLAYER_LAYER);
    }
    return Rts(cpu, 0xb80c);
}

const KdcRoutine kdc_ufo_and_parasol_routines[] = {
    { 0x85ada0, 0, 0, UfoTask, RESUMES(0xadee, 0xae36, 0xae5e) },
    { 0x85ae63, 2, 0, UfoSinkSound, NULL },
    { 0x85ae8f, 3, 0, UfoUpdate, NULL },
    { 0x85aea5, 3, 0, UfoFollow, NULL },
    { 0x85aef5, 2, 0, UfoAnimate, NULL },
    { 0x85af78, 3, 0, UfoDraw, NULL },
    { 0x85b202, 3, 0, ParasolLooseTask, RESUMES(0xb21a, 0xb2af, 0xb2c0, 0xb2cb, 0xb2d6) },
    { 0x85b220, 3, 0, ParasolAnnounceDraw, NULL },
    { 0x85b2dc, 3, 0, ParasolLooseDraw, NULL },
    { 0x85b2fc, 0, 0, ParasolTask, NULL },
    { 0x85b31e, 0, 0, ParasolFloat, NULL },
    { 0x85b345, 0, 0, ParasolFloatNext, NULL },
    { 0x85b358, 3, 0, ParasolFloatStay, RESUMES(0xb375, 0xb37c, 0xb476) },
    { 0x85b381, 3, 0, ParasolFloatUpdate, NULL },
    { 0x85b3dc, 3, 0, ParasolFloatDraw, NULL },
    { 0x85b47b, 3, 0, ParasolTumbleUpdate, NULL },
    { 0x85b4a6, 3, 0, ParasolRoll, NULL },
    { 0x85b4d5, 0, 0, ParasolRollNext, NULL },
    { 0x85b4e8, 3, 0, ParasolRollStay, RESUMES(0xb4fa, 0xb501) },
    { 0x85b503, 3, 0, ParasolRollUpdate, NULL },
    { 0x85b58d, 3, 0, ParasolRollDraw, NULL },
    { 0x85b619, 3, 0, ParasolStand, NULL },
    { 0x85b642, 0, 0, ParasolStandNext, NULL },
    { 0x85b655, 3, 0, ParasolStandStay, RESUMES(0xb667, 0xb66e) },
    { 0x85b670, 2, 0, ParasolStandUpload, NULL },
    { 0x85b6c1, 2, 0, ParasolStandOffset, NULL },
    { 0x85b6fc, 3, 0, ParasolStandDraw, NULL },
    { 0x85b713, 3, 0, ParasolEndTest, NULL },
    { 0x85b751, 3, 0, ParasolLose, NULL },
    { 0x85b7aa, 2, 0, ParasolOverlay, NULL },
    { 0x85b7f8, 2, 0, ParasolBallLayer, NULL },
};
const unsigned kdc_ufo_and_parasol_routine_count =
    sizeof(kdc_ufo_and_parasol_routines) / sizeof(kdc_ufo_and_parasol_routines[0]);
