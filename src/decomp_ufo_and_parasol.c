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
    PAD_HELD = 0x67, BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, LAYOUT_BANK = 0x9e,
    PARASOL_DISTANCE_X = 0xb6, PARASOL_DISTANCE_Y = 0xb8,      /* for ParasolOverlay */
    SPRITE_LAYOUT = 0xc0,                                      /* for the sprite queue */
    DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,           /* TASK_ENTRY */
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

    /* Routines by ABILITY_PHASE, in bank $85: from the start of the task and from the loop of
     * each phase, where the phase itself goes on without its head. */
    PARASOL_HEADS = 0xb318, FLOAT_NEXT = 0xb352, ROLL_NEXT = 0xb4e2, STAND_NEXT = 0xb64f,
};

/* Words of the UFO's task. */
enum {
    UFO_STEP_TIME = TASK_WORD_A,                 /* frames left of the animation step */
    UFO_STEP = TASK_WORD_C,
    UFO_HUM_TIME = TASK_WORD_D,                  /* frames to the next hum */
    UFO_SINK_COUNT = TASK_WORD_F,                /* 4 until the ball sinks, then to -1 */
};

/* Words of the parasol's task. */
enum {
    PARASOL_SHOWN_IMAGE = TASK_WORD_B,           /* PLAYER_IMAGE that the tiles belong to */
    TUMBLE_DIRECTION = TASK_WORD_A, TUMBLE_TIME = TASK_WORD_C, TUMBLE_TURN = TASK_WORD_D,
    STAND_DISTANCE_X = TASK_WORD_E, STAND_DISTANCE_Y = TASK_WORD_F,
};

/* Words of the loose parasol's task. */
enum {
    LOOSE_IS_LOST = TASK_WORD_B,                 /* 0: the ability is announced */
    LOOSE_SKIPS_HAND = TASK_WORD_D,              /* not zero: no last picture as in the hand */
    LOOSE_PLAYER = TASK_WORD_H,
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
 * The words B, E, H and I belong to the countdown in src/decomp_status_bar.c. */
static RecompReturn UfoTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xada0, TURN_PLAYER);
    LdaLongX(cpu, 0xada3, UFO_LAYOUTS);
    StaAbsY(cpu, 0xada7, TASK_LAYOUTS);
    SetTaskUpdate(cpu, 0xadaa, AT(UfoUpdate));
    SetTaskDraw(cpu, 0xadb6, AT(UfoDraw));
    /* The first call of UfoAnimate starts step 0. The words H, I and E are for the
     * countdown. */
    SetAbsY(cpu, 0xadc2, UFO_STEP_TIME, 1);
    StaAbsY(cpu, 0xadc8, TASK_WORD_I);
    StaAbsY(cpu, 0xadcb, TASK_WORD_E);
    DecA(cpu, 0xadce);
    StaAbsY(cpu, 0xadcf, UFO_STEP);
    DecA(cpu, 0xadd2);
    StaAbsY(cpu, 0xadd3, TASK_WORD_H);
    SetAbsY(cpu, 0xadd6, UFO_HUM_TIME, HUM_FRAMES);
    SetAbsY(cpu, 0xaddc, UFO_SINK_COUNT, 4);
    do {
        /* It flies: animate, and hum every 10 frames. */
        GUEST_CALL(JsrBody(cpu, 0xade2, UfoAnimate));
        LdyDp(cpu, 0xade5, DP_TASK);
        SLEEP(0xade7, 0);
        DecTask(cpu, 0xadee, UFO_HUM_TIME);
        if (!Bne(cpu, 0xadf2)) {
            SetAbsY(cpu, 0xadf4, UFO_HUM_TIME, HUM_FRAMES);
            /* No hum while something holds the course or the shot is over. */
            LdaAbs(cpu, 0xadfa, SCENE_HOLD_C);
            if (!Bne(cpu, 0xadfd)) {
                LdxAbs(cpu, 0xadff, TURN_PLAYER);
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
    SetAbsY(cpu, 0xae41, UFO_STEP_TIME, 1);
    DecA(cpu, 0xae47);
    StaAbsY(cpu, 0xae48, UFO_STEP);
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
 * the sound of the cup a few frames later, once. UFO_SINK_COUNT counts from 4 to -1. */
static RecompReturn UfoSinkSound(CpuState *cpu) {
    LdxAbs(cpu, 0xae63, TURN_PLAYER);
    LdaAbsX(cpu, 0xae66, PLAYER_SINKING);
    if (!Beq(cpu, 0xae69)) {
        /* Negative: done already. */
        LdaAbsY(cpu, 0xae6b, UFO_SINK_COUNT);
        if (!Bmi(cpu, 0xae6e)) {
            CmpImm(cpu, 0xae70, 4);
            if (!Bne(cpu, 0xae73)) {
                /* First the silence, then the sound of the cup four frames later. */
                LdxImm(cpu, 0xae75, 0);
                DecA(cpu, 0xae78);
                StaAbsY(cpu, 0xae79, UFO_SINK_COUNT);
                Bra(cpu, 0xae7c);
            } else {
                DecA(cpu, 0xae7e);
                StaAbsY(cpu, 0xae7f, UFO_SINK_COUNT);
                if (Bpl(cpu, 0xae82)) return Rts(cpu, 0xae8e);
                LdxImm(cpu, 0xae84, SOUND_BALL_IN_CUP);
            }
            Txa(cpu, 0xae87);
            GUEST_CALL(JslGuest(cpu, 0xae88, AT(KdcHleSoundEffectPlay)));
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
    GUEST_CALL(JslBody(cpu, 0xae9f, PortraitUfoCountdown));
    LdyDp(cpu, 0xaea3, DP_TASK);
    return UfoFollow(cpu);
}

/* $85:AEA5: Y = the UFO; the rest of its update. Take the ball's place and drawing order,
 * and clear its speed when ABILITY_TIME is 0. Ends when the ball is no longer a UFO; when
 * the shot is over it may first load the plain ball's tiles, if PLAYER_ABILITY_SPENT is
 * negative and the screen is on. */
static RecompReturn UfoFollow(CpuState *cpu) {
    LdxAbs(cpu, 0xaea5, TURN_PLAYER);
    /* No time left: the ball stands still. */
    LdaAbs(cpu, 0xaea8, ABILITY_TIME);
    if (!Bne(cpu, 0xaeab)) {
        StzAbsX(cpu, 0xaead, PLAYER_VELOCITY_X);
        StzAbsX(cpu, 0xaeb0, PLAYER_VELOCITY_Y);
    }
    /* Follow the ball. */
    LdaAbsX(cpu, 0xaeb3, BALL_SPRITE_X);
    StaAbsY(cpu, 0xaeb6, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xaeb9, BALL_SPRITE_Y);
    StaAbsY(cpu, 0xaebc, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xaebf, BALL_BUCKET);
    StaAbsY(cpu, 0xaec2, TASK_SPRITE_BUCKET);
    LdaAbsX(cpu, 0xaec5, PLAYER_MISSES);
    if (!Bne(cpu, 0xaec8)) {
        LdaAbsX(cpu, 0xaeca, PLAYER_EFFECT);
        CmpImm(cpu, 0xaecd, EFFECT_UFO);
        if (Bne(cpu, 0xaed0)) {
            LdyDp(cpu, 0xaeef, DP_TASK);
            return JmlBody(cpu, 0xaef1, KdcHleTaskFree);
        }
        return Rtl(cpu, 0xaed2);
    }
    /* The shot is over: load the plain ball's tiles, if the screen shows them. */
    LdaAbs(cpu, 0xaed3, PLAYER_ABILITY_SPENT);
    if (!Bpl(cpu, 0xaed6)) {
        LdaAbs(cpu, 0xaed8, BRIGHTNESS);
        AndImm(cpu, 0xaedb, SCREEN_BLANK);
        if (!Bne(cpu, 0xaede)) {
            LdaImm(cpu, 0xaee0, UPLOADS_BALL);
            LdxAbs(cpu, 0xaee3, TURN);
            if (!Beq(cpu, 0xaee6)) LdaImm(cpu, 0xaee8, UPLOADS_BALL_SECOND);
            GUEST_CALL(JslGuest(cpu, 0xaeeb, AT(KdcHleUploadListQueue)));
        }
    }
    LdyDp(cpu, 0xaeef, DP_TASK);
    return JmlBody(cpu, 0xaef1, KdcHleTaskFree);
}

/* $85:AEF5: One frame of the animation, done by the task. When the step is over, take the
 * next one from the lists for PLAYER_IMAGE and queue its tiles for the player. UFO_CONTACT
 * sets the time of a step. Does nothing when the UFO or the shot is over. */
static RecompReturn UfoAnimate(CpuState *cpu) {
    enum { STEP_COUNT = 0x00, STEP = 0x02, IMAGE_WORD = 0x04, LIST = 0xbc };
    LdxAbs(cpu, 0xaef5, TURN_PLAYER);
    LdaAbsX(cpu, 0xaef8, PLAYER_EFFECT);
    CmpImm(cpu, 0xaefb, EFFECT_UFO);
    if (!Bne(cpu, 0xaefe)) {
        LdaAbsX(cpu, 0xaf00, PLAYER_MISSES);
        if (!Bne(cpu, 0xaf03)) {
            /* Is the step over? */
            LdyDp(cpu, 0xaf05, DP_TASK);
            DecTask(cpu, 0xaf07, UFO_STEP_TIME);
            if (Beq(cpu, 0xaf0b)) goto next_step;
        }
    }
    return Rts(cpu, 0xaf0d);
next_step:
    /* The state sets how long the next step stays. */
    LdxAbs(cpu, 0xaf0e, UFO_CONTACT);
    LdaLongX(cpu, 0xaf11, UFO_STEP_TIMES);
    AndImm(cpu, 0xaf15, 0xff);
    StaAbsY(cpu, 0xaf18, UFO_STEP_TIME);
    /* The ball's image picks the lists. */
    LdxAbs(cpu, 0xaf1b, TURN_PLAYER);
    LdaAbsX(cpu, 0xaf1e, PLAYER_IMAGE);
    Tax(cpu, 0xaf21);
    AslA(cpu, 0xaf22);
    StaDp(cpu, 0xaf23, IMAGE_WORD);
    LdaLongX(cpu, 0xaf25, UFO_STEP_COUNTS);
    AndImm(cpu, 0xaf29, 0xff);
    StaDp(cpu, 0xaf2c, STEP_COUNT);
    /* The next step, in a circle. */
    LdaAbsY(cpu, 0xaf2e, UFO_STEP);
    IncA(cpu, 0xaf31);
    CmpDp(cpu, 0xaf32, STEP_COUNT);
    if (!Bcc(cpu, 0xaf34)) SetAbsY(cpu, 0xaf36, UFO_STEP, 0);
    StaAbsY(cpu, 0xaf3c, UFO_STEP);
    StaDp(cpu, 0xaf3f, STEP);
    /* The picture of the step. */
    SetDp(cpu, 0xaf41, LIST + 2, 0x85);
    LdxDp(cpu, 0xaf46, IMAGE_WORD);
    LdaLongX(cpu, 0xaf48, UFO_PICTURE_LISTS);
    StaDp(cpu, 0xaf4c, LIST);
    LdyDp(cpu, 0xaf4e, STEP);
    LdaDpLongY(cpu, 0xaf50, LIST);
    AndImm(cpu, 0xaf52, 0xff);
    LdyDp(cpu, 0xaf55, DP_TASK);
    StaAbsY(cpu, 0xaf57, TASK_ANIMATION);
    LdxDp(cpu, 0xaf5a, IMAGE_WORD);
    /* The tiles of the step; each player has lists of his own. */
    LdaAbs(cpu, 0xaf5c, TURN);
    if (!Bne(cpu, 0xaf5f)) {
        LdaLongX(cpu, 0xaf61, UFO_UPLOAD_LISTS);
        Bra(cpu, 0xaf65);
    } else {
        LdaLongX(cpu, 0xaf67, UFO_UPLOAD_LISTS_SECOND);
    }
    StaDp(cpu, 0xaf6b, LIST);
    LdaDp(cpu, 0xaf6d, STEP);
    AslA(cpu, 0xaf6f);
    Tay(cpu, 0xaf70);
    LdaDpLongY(cpu, 0xaf71, LIST);
    GUEST_CALL(JslGuest(cpu, 0xaf73, AT(KdcHleUploadListQueue)));
    return Rts(cpu, 0xaf77);
}

/* $85:AF78: Draw callback: hand the layout and the place on the screen to the ball's
 * overlay. A negative TASK_ANIMATION leaves the overlay as it is. */
static RecompReturn UfoDraw(CpuState *cpu) {
    enum { LAYOUT_POINTER = 0x00 };
    LdaAbsY(cpu, 0xaf78, TASK_ANIMATION);
    if (!Bmi(cpu, 0xaf7b)) {
        AslA(cpu, 0xaf7d);
        AddAbsY(cpu, 0xaf7e, TASK_LAYOUTS);
        StaDp(cpu, 0xaf82, LAYOUT_POINTER);
        LdaAbs(cpu, 0xaf84, LAYOUT_BANK);
        StaDp(cpu, 0xaf87, LAYOUT_POINTER + 2);
        LdaDpLong(cpu, 0xaf89, LAYOUT_POINTER);
        LdxAbs(cpu, 0xaf8b, TURN_PLAYER);
        StaAbsX(cpu, 0xaf8e, OVERLAY_LAYOUT);
        LdaAbsY(cpu, 0xaf91, TASK_SCREEN_X);
        SubAbs(cpu, 0xaf94, BG_SCROLL_X);
        StaAbsX(cpu, 0xaf98, OVERLAY_X);
        LdaAbsY(cpu, 0xaf9b, TASK_SCREEN_Y);
        SubAbs(cpu, 0xaf9e, BG_SCROLL_Y);
        StaAbsX(cpu, 0xafa2, OVERLAY_Y);
        StzAbsX(cpu, 0xafa5, OVERLAY_SIDE);
    }
    return Rtl(cpu, 0xafa8);
}

/* $85:B202: Task $34, a parasol without a ball that holds it. With LOOSE_IS_LOST = 0 it shows
 * the parasol over the ball for 57 frames, when the ability is announced. Otherwise it is
 * the parasol that a ball just lost: one last picture at its place, unless
 * LOOSE_SKIPS_HAND is set, then three pictures while it disappears. */
static RecompReturn ParasolLooseTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xb202, LOOSE_IS_LOST);
    if (!Bne(cpu, 0xb205)) {
        /* Announced: open over the ball for 57 frames. */
        SetTaskDraw(cpu, 0xb207, AT(ParasolAnnounceDraw));
        SLEEP(0xb213, 56);
        LdyDp(cpu, 0xb21a, DP_TASK);
        return JmlBody(cpu, 0xb21c, KdcHleTaskFree);
    }
    /* Lost: in front of the ball or behind it, as it was in the hand. */
    LdxAbs(cpu, 0xb258, TURN_PLAYER);
    LdaAbsX(cpu, 0xb25b, BALL_BUCKET);
    CmpImm(cpu, 0xb25e, BUCKET_LAST);
    if (!Beq(cpu, 0xb261)) AddAbsX(cpu, 0xb263, BALL_IN_FRONT);
    StaAbsY(cpu, 0xb267, TASK_SPRITE_BUCKET);
    LdaAbs(cpu, 0xb26a, TURN_PLAYER);
    StaAbsY(cpu, 0xb26d, LOOSE_PLAYER);
    SetAbsY(cpu, 0xb270, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xb276, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xb279, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xb27c, TASK_VELOCITY_Y_FRACTION);
    SetTaskUpdate(cpu, 0xb27f, AT(KdcHleSpriteDrawWorld));
    /* One more time the way it was in the hand. */
    LdaAbsY(cpu, 0xb28b, LOOSE_SKIPS_HAND);
    if (!Bne(cpu, 0xb28e)) {
        SetTaskDraw(cpu, 0xb290, AT(ParasolLooseDraw));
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
    return JmlBody(cpu, 0xb2d8, KdcHleTaskFree);
    }
}

/* $85:B220: Draw callback of the announced parasol: the open parasol as the ball's overlay,
 * with the offset for the direction the ball faces. */
static RecompReturn ParasolAnnounceDraw(CpuState *cpu) {
    LdaImm(cpu, 0xb220, LAYOUT_PARASOL_OPEN);
    LdyAbs(cpu, 0xb223, TURN_PLAYER);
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
 * LOOSE_PLAYER, as a sprite on the course. */
static RecompReturn ParasolLooseDraw(CpuState *cpu) {
    Tyx(cpu, 0xb2dc);
    LdaAbsY(cpu, 0xb2dd, LOOSE_PLAYER);
    AddAbsX(cpu, 0xb2e0, TASK_ANIMATION);
    LdaWordTable(cpu, 0xb2e4, PARASOL_LAYOUTS);
    StaDp(cpu, 0xb2ea, SPRITE_LAYOUT);
    LdaAbsY(cpu, 0xb2ec, TASK_SPRITE_BUCKET);
    Pha(cpu, 0xb2ef);
    LdxAbsY(cpu, 0xb2f0, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xb2f3, TASK_SCREEN_Y);
    Tay(cpu, 0xb2f6);
    Pla(cpu, 0xb2f7);
    return JmlBody(cpu, 0xb2f8, KdcHleSpriteSubmitWorld);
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
    return JmpTableAway(cpu, 0xb315, PARASOL_HEADS);
}

/* $85:B31E: Head of phase 1: the ball hangs below the open parasol. Sets the callbacks and
 * the pose, and makes the first update load the tiles. */
static RecompReturn ParasolFloat(CpuState *cpu) {
    SetTaskUpdate(cpu, 0xb31e, AT(ParasolFloatUpdate));
    SetTaskDraw(cpu, 0xb32a, AT(ParasolFloatDraw));
    SetAbsY(cpu, 0xb336, PARASOL_SHOWN_IMAGE, NO_IMAGE);
    LdxAbs(cpu, 0xb33c, TURN_PLAYER);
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
    return JmpTableAway(cpu, 0xb34f, FLOAT_NEXT);
}

/* $85:B358: Phase 1 goes on: test the end and sleep a frame. If the ball fell out of the
 * course, the ability ends here: the ball falls with the gravity of a rolling ball and turns
 * with the parasol, one way or the other by whether Left is held at that moment, until the
 * shot is over. */
static RecompReturn ParasolFloatStay(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* A fall out of the course has an end of its own. */
    LdxAbs(cpu, 0xb358, TURN_PLAYER);
    LdaAbsX(cpu, 0xb35b, PLAYER_FELL_OUT);
    AndImm(cpu, 0xb35e, 1);
    if (!Bne(cpu, 0xb361)) {
        LdyDp(cpu, 0xb363, DP_TASK);
        /* ParasolEndTest comes back here while the parasol lasts. */
        SetTaskReturnBehindJump(cpu, 0xb365, ParasolFloatStay);
        return JmlBody(cpu, 0xb371, ParasolEndTest);
    case 0xb375:
        SLEEP(0xb375, 0);
        Bra(cpu, 0xb37c);
        return ParasolFloatNext(cpu);
    }
    JmpAbs(cpu, 0xb37e);
    /* The ability is over, but this task goes on: the ball falls and turns with the parasol. */
    LdxAbs(cpu, 0xb41f, TURN_PLAYER);
    SetAbsX(cpu, 0xb422, PLAYER_POSE, POSE_TUMBLING);
    LdaLong(cpu, 0xb428, ROLLING_GRAVITY);
    StaAbsX(cpu, 0xb42c, PLAYER_GRAVITY);
    StzAbsX(cpu, 0xb42f, PLAYER_VELOCITY_Z);
    SetAbsX(cpu, 0xb432, PLAYER_EFFECT, 0);
    /* Turn every 6 frames, one way if Left is held now and the other way if not. */
    SetTaskUpdate(cpu, 0xb438, AT(ParasolTumbleUpdate));
    SetAbsY(cpu, 0xb444, TUMBLE_DIRECTION, 0xffff);
    SetAbsY(cpu, 0xb44a, TUMBLE_TIME, 0xf);
    LdxImm(cpu, 0xb450, 1);
    LdaAbs(cpu, 0xb453, PAD_HELD);
    AndImm(cpu, 0xb456, BUTTON_LEFT);
    if (!Bne(cpu, 0xb459)) LdxImm(cpu, 0xb45b, 0xffff);
    Txa(cpu, 0xb45e);
    StaAbsY(cpu, 0xb45f, TUMBLE_TURN);
    for (;;) {
        /* Until the shot is over or another ability starts. */
        LdxAbs(cpu, 0xb462, TURN_PLAYER);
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
 * queue the tiles of the player. PARASOL_SHOWN_IMAGE keeps the image, NO_IMAGE = none yet. */
static RecompReturn ParasolFloatUpdate(CpuState *cpu) {
    enum { DIRECTION = 0xb6, UPLOADS = 0xbc };
    Tyx(cpu, 0xb381);
    LdyAbs(cpu, 0xb382, TURN_PLAYER);
    LdaAbsY(cpu, 0xb385, PLAYER_IMAGE);
    CmpAbsX(cpu, 0xb388, PARASOL_SHOWN_IMAGE);
    if (!Beq(cpu, 0xb38b)) {
        /* A new direction: the picture and its tiles. */
        StaAbsX(cpu, 0xb38d, PARASOL_SHOWN_IMAGE);
        Txy(cpu, 0xb390);
        AndImm(cpu, 0xb391, 0xe);
        StaDp(cpu, 0xb394, DIRECTION);
        Tax(cpu, 0xb396);
        LdaLongX(cpu, 0xb397, PARASOL_PICTURES);
        AndImm(cpu, 0xb39b, 0xff);
        StaAbsY(cpu, 0xb39e, TASK_ANIMATION);
        /* The list of uploads for this player. */
        SetDp(cpu, 0xb3a1, UPLOADS + 2, 0x85);
        LdxAbs(cpu, 0xb3a6, TURN_PLAYER);
        LdaLongX(cpu, 0xb3a9, PARASOL_FLOAT_UPLOADS);
        StaDp(cpu, 0xb3ad, UPLOADS);
        LdyDp(cpu, 0xb3af, DIRECTION);
        LdaDpLongY(cpu, 0xb3b1, UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xb3b3, AT(KdcHleUploadListQueue)));
    }
    return Rtl(cpu, 0xb3b7);
}

/* $85:B3DC: Draw callback of phase 1: the parasol above the ball, by the direction the ball
 * faces. */
static RecompReturn ParasolFloatDraw(CpuState *cpu) {
    LdxAbs(cpu, 0xb3dc, TURN_PLAYER);
    LdaAbsX(cpu, 0xb3df, PLAYER_MIRROR);
    LsrA(cpu, 0xb3e2);
    AslA(cpu, 0xb3e3);
    LdaWordTable(cpu, 0xb3e4, PARASOL_FLOAT_X);
    StaDp(cpu, 0xb3ea, PARASOL_DISTANCE_X);
    LdaLongX(cpu, 0xb3ec, PARASOL_FLOAT_Y);
    StaDp(cpu, 0xb3f0, PARASOL_DISTANCE_Y);
    /* On the front side of the ball. */
    LdxAbs(cpu, 0xb3f2, TURN_PLAYER);
    StzAbsX(cpu, 0xb3f5, OVERLAY_SIDE);
    GUEST_CALL(JsrBody(cpu, 0xb3f8, ParasolOverlay));
    GUEST_CALL(JsrBody(cpu, 0xb3fb, ParasolBallLayer));
    return Rtl(cpu, 0xb3fe);
}

/* $85:B47B: Update of a fall out of the course: every 6 frames, turn the ball by one of
 * eight directions, TUMBLE_TURN = 1 or -1. */
static RecompReturn ParasolTumbleUpdate(CpuState *cpu) {
    enum { TURN_BY = 0xb0 };
    DecTask(cpu, 0xb47b, TUMBLE_TIME);
    if (!Bne(cpu, 0xb47f)) {
        SetAbsY(cpu, 0xb481, TUMBLE_TIME, 6);
        /* The next of eight directions, for the ball's image and its mirror flag. */
        LdxAbs(cpu, 0xb487, TURN_PLAYER);
        LdaAbsY(cpu, 0xb48a, TUMBLE_TURN);
        StaDp(cpu, 0xb48d, TURN_BY);
        LdaAbsY(cpu, 0xb48f, TUMBLE_DIRECTION);
        AddDp(cpu, 0xb492, TURN_BY);
        AndImm(cpu, 0xb495, 7);
        StaAbsY(cpu, 0xb498, TUMBLE_DIRECTION);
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
    SetTaskUpdate(cpu, 0xb4a6, AT(ParasolRollUpdate));
    SetTaskDraw(cpu, 0xb4b2, AT(ParasolRollDraw));
    SetAbsY(cpu, 0xb4be, PARASOL_SHOWN_IMAGE, NO_IMAGE);
    /* The abilities from 12 on have a pose of their own. */
    LdxAbs(cpu, 0xb4c4, TURN_PLAYER);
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
    return JmpTableAway(cpu, 0xb4df, ROLL_NEXT);
}

/* $85:B4E8: Phase 0 goes on: test the end and sleep a frame. */
static RecompReturn ParasolRollStay(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdyDp(cpu, 0xb4e8, DP_TASK);
    SetTaskReturnBehindJump(cpu, 0xb4ea, ParasolRollStay);
    return JmlBody(cpu, 0xb4f6, ParasolEndTest);
case 0xb4fa:
    SLEEP(0xb4fa, 0);
    Bra(cpu, 0xb501);
    return ParasolRollNext(cpu);
    }
}

/* $85:B503: Update of phase 0: like ParasolFloatUpdate, with 16 instead of 8 directions of
 * tiles. */
static RecompReturn ParasolRollUpdate(CpuState *cpu) {
    enum { DIRECTION = 0xb6, UPLOADS = 0xbc };
    Tyx(cpu, 0xb503);
    LdyAbs(cpu, 0xb504, TURN_PLAYER);
    LdaAbsY(cpu, 0xb507, PLAYER_IMAGE);
    CmpAbsX(cpu, 0xb50a, PARASOL_SHOWN_IMAGE);
    if (!Beq(cpu, 0xb50d)) {
        /* A new direction: the picture and its tiles. */
        StaAbsX(cpu, 0xb50f, PARASOL_SHOWN_IMAGE);
        Txy(cpu, 0xb512);
        StaDp(cpu, 0xb513, DIRECTION);
        Tax(cpu, 0xb515);
        LdaLongX(cpu, 0xb516, PARASOL_PICTURES);
        AndImm(cpu, 0xb51a, 0xff);
        StaAbsY(cpu, 0xb51d, TASK_ANIMATION);
        /* The list of uploads for this player. */
        SetDp(cpu, 0xb520, UPLOADS + 2, 0x85);
        LdxAbs(cpu, 0xb525, TURN_PLAYER);
        LdaLongX(cpu, 0xb528, PARASOL_ROLL_UPLOADS);
        StaDp(cpu, 0xb52c, UPLOADS);
        LdaDp(cpu, 0xb52e, DIRECTION);
        AslA(cpu, 0xb530);
        Tay(cpu, 0xb531);
        LdaDpLongY(cpu, 0xb532, UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xb534, AT(KdcHleUploadListQueue)));
    }
    return Rtl(cpu, 0xb538);
}

/* $85:B58D: Draw callback of phase 0: the parasol beside the ball, on the other side of it
 * for the directions 3 to 9 than for the rest. */
static RecompReturn ParasolRollDraw(CpuState *cpu) {
    enum { DIRECTION = 0xba };
    LdxAbs(cpu, 0xb58d, TURN_PLAYER);
    LdaAbsX(cpu, 0xb590, PLAYER_MIRROR);
    StaDp(cpu, 0xb593, DIRECTION);
    AslA(cpu, 0xb595);
    LdaWordTable(cpu, 0xb596, PARASOL_ROLL_X);
    StaDp(cpu, 0xb59c, PARASOL_DISTANCE_X);
    LdaLongX(cpu, 0xb59e, PARASOL_ROLL_Y);
    StaDp(cpu, 0xb5a2, PARASOL_DISTANCE_Y);
    /* Directions 3 to 9: on the front side of the ball. */
    LdaDp(cpu, 0xb5a4, DIRECTION);
    CmpImm(cpu, 0xb5a6, 3);
    if (!Bcc(cpu, 0xb5a9)) {
        CmpImm(cpu, 0xb5ab, 0xa);
        if (!Bcs(cpu, 0xb5ae)) {
            LdxAbs(cpu, 0xb5b0, TURN_PLAYER);
            StzAbsX(cpu, 0xb5b3, OVERLAY_SIDE);
            GUEST_CALL(JsrBody(cpu, 0xb5b6, ParasolOverlay));
            GUEST_CALL(JsrBody(cpu, 0xb5b9, ParasolBallLayer));
            return Rtl(cpu, 0xb5bc);
        }
    }
    /* The others: on the back side. */
    LdaDp(cpu, 0xb5bd, PARASOL_DISTANCE_X);
    Pha(cpu, 0xb5bf);
    LdaDp(cpu, 0xb5c0, PARASOL_DISTANCE_Y);
    Pha(cpu, 0xb5c2);
    GUEST_CALL(JsrBody(cpu, 0xb5c3, ParasolBallLayer));
    Pla(cpu, 0xb5c6);
    StaDp(cpu, 0xb5c7, PARASOL_DISTANCE_Y);
    Pla(cpu, 0xb5c9);
    StaDp(cpu, 0xb5ca, PARASOL_DISTANCE_X);
    LdxAbs(cpu, 0xb5cc, TURN_PLAYER);
    SetAbsX(cpu, 0xb5cf, OVERLAY_SIDE, 1);
    GUEST_CALL(JsrBody(cpu, 0xb5d5, ParasolOverlay));
    return Rtl(cpu, 0xb5d8);
}

/* $85:B619: Head of phase 2: the ball hardly moves or has landed. Loads the tiles and the
 * offset once; they do not follow the ball's direction. No update. */
static RecompReturn ParasolStand(CpuState *cpu) {
    SetAbsY(cpu, 0xb619, TASK_CALLBACK_PC, 0);
    SetTaskDraw(cpu, 0xb61f, AT(ParasolStandDraw));
    GUEST_CALL(JsrBody(cpu, 0xb62b, ParasolStandUpload));
    GUEST_CALL(JsrBody(cpu, 0xb62e, ParasolStandOffset));
    /* The abilities from 12 on have a pose of their own. */
    LdxAbs(cpu, 0xb631, TURN_PLAYER);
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
    return JmpTableAway(cpu, 0xb64c, STAND_NEXT);
}

/* $85:B655: Phase 2 goes on: test the end and sleep a frame. */
static RecompReturn ParasolStandStay(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdyDp(cpu, 0xb655, DP_TASK);
    SetTaskReturnBehindJump(cpu, 0xb657, ParasolStandStay);
    return JmlBody(cpu, 0xb663, ParasolEndTest);
case 0xb667:
    SLEEP(0xb667, 0);
    Bra(cpu, 0xb66e);
    return ParasolStandNext(cpu);
    }
}

/* $85:B670: Y = the parasol. Choose its picture for PLAYER_IMAGE and queue the tiles of
 * phase 2. */
static RecompReturn ParasolStandUpload(CpuState *cpu) {
    enum { DIRECTION = 0xb6, UPLOADS = 0xbc };
    LdxAbs(cpu, 0xb670, TURN_PLAYER);
    LdaAbsX(cpu, 0xb673, PLAYER_IMAGE);
    AndImm(cpu, 0xb676, 0xe);
    Tax(cpu, 0xb679);
    StaDp(cpu, 0xb67a, DIRECTION);
    LdaLongX(cpu, 0xb67c, PARASOL_PICTURES);
    AndImm(cpu, 0xb680, 0xff);
    StaAbsY(cpu, 0xb683, TASK_ANIMATION);
    SetDp(cpu, 0xb686, UPLOADS + 2, 0x85);
    LdxAbs(cpu, 0xb68b, TURN_PLAYER);
    LdaLongX(cpu, 0xb68e, PARASOL_STAND_UPLOADS);
    StaDp(cpu, 0xb692, UPLOADS);
    LdyDp(cpu, 0xb694, DIRECTION);
    LdaDpLongY(cpu, 0xb696, UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xb698, AT(KdcHleUploadListQueue)));
    return Rts(cpu, 0xb69c);
}

/* $85:B6C1: Set STAND_DISTANCE_X and STAND_DISTANCE_Y, the parasol's distance from the ball,
 * by the direction the ball faces. Returns Y = the task. */
static RecompReturn ParasolStandOffset(CpuState *cpu) {
    LdyDp(cpu, 0xb6c1, DP_TASK);
    LdxAbs(cpu, 0xb6c3, TURN_PLAYER);
    LdaAbsX(cpu, 0xb6c6, PLAYER_MIRROR);
    LsrA(cpu, 0xb6c9);
    AslA(cpu, 0xb6ca);
    LdaWordTable(cpu, 0xb6cb, PARASOL_STAND_X);
    StaAbsY(cpu, 0xb6d1, STAND_DISTANCE_X);
    LdaLongX(cpu, 0xb6d4, PARASOL_STAND_Y);
    StaAbsY(cpu, 0xb6d8, STAND_DISTANCE_Y);
    return Rts(cpu, 0xb6db);
}

/* $85:B6FC: Draw callback of phase 2: the parasol at the distance that ParasolStandOffset
 * chose. */
static RecompReturn ParasolStandDraw(CpuState *cpu) {
    LdaAbsY(cpu, 0xb6fc, STAND_DISTANCE_X);
    StaDp(cpu, 0xb6ff, PARASOL_DISTANCE_X);
    LdaAbsY(cpu, 0xb701, STAND_DISTANCE_Y);
    StaDp(cpu, 0xb704, PARASOL_DISTANCE_Y);
    LdxAbs(cpu, 0xb706, TURN_PLAYER);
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
    LdxAbs(cpu, 0xb713, TURN_PLAYER);
    LdaAbsX(cpu, 0xb716, PLAYER_EFFECT);
    CmpImm(cpu, 0xb719, EFFECT_LIMIT);
    if (!Bcs(cpu, 0xb71c)) {
        CmpImm(cpu, 0xb71e, EFFECT_PARASOL);
        if (!Bne(cpu, 0xb721)) {
            LdaAbsX(cpu, 0xb723, PLAYER_MISSES);
            if (!Bne(cpu, 0xb726)) {
                /* Go on at the return address. */
                LdaAbsY(cpu, 0xb728, TASK_RETURN_PC);
                StaDp(cpu, 0xb72b, DP_TASK_ENTRY);
                LdaAbsY(cpu, 0xb72d, TASK_RETURN_BANK);
                StaDp(cpu, 0xb730, DP_TASK_ENTRY_BANK);
                return JmlAway(cpu, 0xb732, TASK_ENTRY);
            }
        }
    }
    /* It is over: the plain ball again, or no ball at all in the cup. */
    LdxAbs(cpu, 0xb735, TURN_PLAYER);
    LdyDp(cpu, 0xb738, DP_TASK);
    LdaAbsX(cpu, 0xb73a, PLAYER_SINKING);
    if (!Bne(cpu, 0xb73d)) {
        GUEST_CALL(JslBody(cpu, 0xb73f, BallDirectionShow));
        Bra(cpu, 0xb743);
        return ParasolLose(cpu);
    }
    LdaImm(cpu, 0xb745, 0xffff);
    LdxAbs(cpu, 0xb748, TURN_PLAYER);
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
    LdaAbsX(cpu, 0xb75a, TASK_SCREEN_X);
    StaAbsY(cpu, 0xb75d, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xb760, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xb763, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xb766, TASK_ANIMATION);
    StaAbsY(cpu, 0xb769, TASK_ANIMATION);
    LdaAbs(cpu, 0xb76c, ABILITY_PHASE);
    StaAbsY(cpu, 0xb76f, TASK_WORD_C);
    /* The same drawing order as in the hand. */
    LdxAbs(cpu, 0xb772, TURN_PLAYER);
    LdaAbsX(cpu, 0xb775, BALL_BUCKET);
    CmpImm(cpu, 0xb778, BUCKET_LAST);
    if (!Beq(cpu, 0xb77b)) AddAbsX(cpu, 0xb77d, BALL_IN_FRONT);
    StaAbsY(cpu, 0xb781, TASK_SPRITE_BUCKET);
    /* The words A and C are set for the loose parasol, which does not read them. */
    LdaAbsX(cpu, 0xb784, PLAYER_IMAGE);
    StaAbsY(cpu, 0xb787, TASK_WORD_A);
    SetAbsY(cpu, 0xb78a, LOOSE_SKIPS_HAND, 0);
    /* The ball has not stopped: the loose parasol starts with its first picture. The second
     * half of the test has no player offset. */
    LdaAbsX(cpu, 0xb790, PLAYER_STOPPED);
    OraAbs(cpu, 0xb793, PLAYER_MISSES);
    if (!Bne(cpu, 0xb796)) SetAbsY(cpu, 0xb798, LOOSE_SKIPS_HAND, 1);
    SetAbsY(cpu, 0xb79e, LOOSE_IS_LOST, 1);
    LdyDp(cpu, 0xb7a4, DP_TASK);
    return JmlBody(cpu, 0xb7a6, KdcHleTaskFree);
}

/* $85:B7AA: PARASOL_DISTANCE_X/Y = distance from the ball. Set the overlay to the parasol's
 * layout for its picture and player, and its place on the course. While the ball is hidden,
 * OVERLAY_SIDE becomes $FFFF: no overlay. */
static RecompReturn ParasolOverlay(CpuState *cpu) {
    /* Hidden ball: no overlay either. */
    LdxAbs(cpu, 0xb7aa, TURN_PLAYER);
    LdaAbsX(cpu, 0xb7ad, PLAYER_HIDDEN);
    if (!Beq(cpu, 0xb7b0)) {
        SetAbsX(cpu, 0xb7b2, OVERLAY_SIDE, 0xffff);
        Bra(cpu, 0xb7b8);
    } else {
        /* Two pictures for each player. */
        LdyDp(cpu, 0xb7ba, DP_TASK);
        LdaAbsY(cpu, 0xb7bc, TASK_ANIMATION);
        AddAbs(cpu, 0xb7bf, TURN_PLAYER);
        LdaWordTable(cpu, 0xb7c3, PARASOL_LAYOUTS);
        LdxAbs(cpu, 0xb7c9, TURN_PLAYER);
        StaAbsX(cpu, 0xb7cc, OVERLAY_LAYOUT);
        /* Place on the course for the task, place on the screen for the overlay. */
        LdaAbsX(cpu, 0xb7cf, BALL_SPRITE_X);
        AddDp(cpu, 0xb7d2, PARASOL_DISTANCE_X);
        StaAbsY(cpu, 0xb7d5, TASK_SCREEN_X);
        SubAbs(cpu, 0xb7d8, BG_SCROLL_X);
        StaAbsX(cpu, 0xb7dc, OVERLAY_X);
        LdaAbsX(cpu, 0xb7df, BALL_SPRITE_Y);
        AddDp(cpu, 0xb7e2, PARASOL_DISTANCE_Y);
        StaAbsY(cpu, 0xb7e5, TASK_SCREEN_Y);
        SubAbs(cpu, 0xb7e8, BG_SCROLL_Y);
        StaAbsX(cpu, 0xb7ec, OVERLAY_Y);
    }
    return Rts(cpu, 0xb7ef);
}

/* $85:B7F8: Set PLAYER_LAYER to the parasol's picture plus 6, the layer of a ball that holds
 * it, unless the ball is hidden. */
static RecompReturn ParasolBallLayer(CpuState *cpu) {
    LdxAbs(cpu, 0xb7f8, TURN_PLAYER);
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
