/* What the scripts of the ball do in native code, $87:9B85-$87:D8AD.
 *
 * The script machine (src/decomp_script_vm.c) poses the ball of each player from byte code
 * in bank $87. Where a script needs more than a picture it names a routine in the same bank,
 * called once (command $06) or in every pass (command $22). The scripts and their routines
 * exist twice, one set for each player: $87:9AD8 and on for player 1, a copy for player 2
 * behind it.
 *
 * docs/ball-pictures-by-direction.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    STREAM_CHUNK = 0xb1, STREAM_UPLOAD_LIST = 0xb5, STREAM_VRAM = 0xb7,  /* of PacedUploadStart */
    SCREEN_X_PLAYER_2 = 0x08e0, SCREEN_Y_PLAYER_2 = 0x0900,
    TILES_UPLOAD = 0x181b,                  /* the upload list that the task fills in */
    SCENE_BUFFER = 0x39da,

    /* A pair for each player that BallScriptWatchOther compares with his cell. No instruction
     * names them to write them, so they should stay 0. */
    UNSET_X_CELL = 0xd8ea, UNSET_Y_CELL = 0xd8f2,

    PLAYER_2_MIRROR = 0xd75c,
    FLAT_FACING_PLAYER_2 = 0xd792, PLAYER_2_FACING = 0xd7c6,
    PLAYER_2_LAYER = 0xd960, BUBBLE_PLACES = 0x879c71,
    BUBBLE_DELAYS = 0x879c77, FLAT_LAYOUTS_FIRST = 0x879ea5, FLAT_LAYOUTS_SECOND = 0x879eb5,
    FLAT_PICTURES_FIRST = 0x879ec5, FLAT_PICTURES_SECOND = 0x879ed5, MIRROR_PAIRS = 0x87a71e,
    DIRECTION_LAYOUTS = 0x87ab4e, DIRECTION_PICTURES = 0x87ab5e,
    FLAT_LAYOUTS_FIRST_PLAYER_2 = 0x87bd46, FLAT_LAYOUTS_SECOND_PLAYER_2 = 0x87bd56,
    FLAT_PICTURES_FIRST_PLAYER_2 = 0x87bd66, FLAT_PICTURES_SECOND_PLAYER_2 = 0x87bd76,
    DIRECTION_LAYOUTS_PLAYER_2 = 0x87c9bb, DIRECTION_PICTURES_PLAYER_2 = 0x87c9cb,
    UPLOADED_STREAM = 0x93b664, KEPT_STREAM = 0x8e8000,     /* what they show is not known */

    /* Values. */
    SHOT_RUNS = 2, POSE_STOPPED = 9, TASK_SINGLE_BUBBLE = 0x45,

    BUBBLE_DELAY = TASK_WORD_B,
};

static RecompReturn BallScriptFaceOther(CpuState *cpu);
static RecompReturn BallScriptFaceOtherDone(CpuState *cpu);
static RecompReturn BallScriptFaceOtherPlayer2(CpuState *cpu);
static RecompReturn BallScriptFaceOtherDonePlayer2(CpuState *cpu);

/* $87:9B85: In every pass, player 1's ball at rest: while a shot runs, player 2's ball is on
 * the screen and has left its cell, turn to face it. The test of the cell takes X from
 * player 1 and Y from player 2, probably by mistake, and compares with UNSET_X_CELL. */
static RecompReturn BallScriptWatchOther(CpuState *cpu) {
    LdaAbs(cpu, 0x9b85, SHOT_STARTED);
    CmpImm(cpu, 0x9b88, SHOT_RUNS);
    if (Bne(cpu, 0x9b8b)) return BallScriptFaceOtherDone(cpu);
    /* Not while the moving ball is off the screen. */
    LdaAbs(cpu, 0x9b8d, SCREEN_X_PLAYER_2);
    OraAbs(cpu, 0x9b90, SCREEN_Y_PLAYER_2);
    if (Bmi(cpu, 0x9b93)) return BallScriptFaceOtherDone(cpu);
    CmpImm(cpu, 0x9b95, 0x100);
    if (Bcs(cpu, 0x9b98)) return BallScriptFaceOtherDone(cpu);
    /* Has it left its cell? */
    LdaAbs(cpu, 0x9b9a, PLAYER_X_CELL);
    CmpAbs(cpu, 0x9b9d, UNSET_X_CELL);
    if (Bne(cpu, 0x9ba0)) return BallScriptFaceOther(cpu);
    LdaAbs(cpu, 0x9ba2, PLAYER_Y_CELL + PLAYER_2);
    CmpAbs(cpu, 0x9ba5, UNSET_Y_CELL + PLAYER_2);
    if (Beq(cpu, 0x9ba8)) return BallScriptFaceOtherDone(cpu);
    return BallScriptFaceOther(cpu);
}

/* $87:9BAA: Turn player 1's ball to face the other one. In water it first has to leave its
 * reaction; under ice it cannot turn. */
static RecompReturn BallScriptFaceOther(CpuState *cpu) {
    LdaAbs(cpu, 0x9baa, PLAYER_IN_WATER);
    if (!Beq(cpu, 0x9bad)) {
        /* Frozen: stay as he is. */
        LdaAbs(cpu, 0x9baf, WATER_FROZEN);
        if (Bne(cpu, 0x9bb2)) return BallScriptFaceOtherDone(cpu);
        StzAbs(cpu, 0x9bb4, PLAYER_REACTION);
    }
    GUEST_CALL(JslBody(cpu, 0x9bb7, WaitingBallFaceOther));
    return BallScriptFaceOtherDone(cpu);
}

/* $87:9BBB: The common return of the two routines before. */
static RecompReturn BallScriptFaceOtherDone(CpuState *cpu) {
    return Rts(cpu, 0x9bbb);
}

/* $87:9C31: If player 1's ball lies in water, turn it to facing 2 and make three bubbles
 * (task $45) at its place, each a little later and to another side. */
static RecompReturn BallScriptBubbles(CpuState *cpu) {
    enum { BUBBLE = 0xb6 };                 /* counted down from 2 */
    LdaAbs(cpu, 0x9c31, PLAYER_IN_WATER);
    if (!Beq(cpu, 0x9c34)) {
        /* Facing 2, then three bubbles. */
        SetAbs(cpu, 0x9c36, PLAYER_FACING, 2);
        LdaImm(cpu, 0x9c3c, 2);
        do {
            Pha(cpu, 0x9c3f);
            LdaImm(cpu, 0x9c40, TASK_SINGLE_BUBBLE);
            GUEST_CALL(JslGuest(cpu, 0x9c43, AT(KdcHleTaskCreateWorld)));
            /* In the same drawing order as the ball. */
            LdaAbs(cpu, 0x9c47, BALL_BUCKET);
            StaAbsY(cpu, 0x9c4a, TASK_SPRITE_BUCKET);
            Pla(cpu, 0x9c4d);
            StaDp(cpu, 0x9c4e, BUBBLE);
            /* When each one starts, and where. */
            LdaWordTable(cpu, 0x9c50, BUBBLE_DELAYS);
            StaAbsY(cpu, 0x9c56, BUBBLE_DELAY);
            LdaLongX(cpu, 0x9c59, BUBBLE_PLACES);
            Tyx(cpu, 0x9c5d);
            AddAbs(cpu, 0x9c5e, BALL_SPRITE_X);
            StaAbsY(cpu, 0x9c62, TASK_SCREEN_X);
            LdaAbs(cpu, 0x9c65, BALL_SPRITE_Y);
            StaAbsY(cpu, 0x9c68, TASK_SCREEN_Y);
            LdaDp(cpu, 0x9c6b, BUBBLE);
            DecA(cpu, 0x9c6d);
        } while (Bpl(cpu, 0x9c6e));
    }
    return Rts(cpu, 0x9c70);
}

/* $87:9E62: The end of a script: player 1's ball has stopped; pose 9 in layer 0. */
static RecompReturn BallScriptStopped(CpuState *cpu) {
    /* The shot code waits for this word. */
    SetAbs(cpu, 0x9e62, PLAYER_STOPPED, 1);
    SetAbs(cpu, 0x9e68, PLAYER_LAYER, 0);
    SetAbs(cpu, 0x9e6e, PLAYER_POSE, POSE_STOPPED);
    return Rts(cpu, 0x9e74);
}

/* $87:9E75: Show the first picture of player 1's ball pressed flat, for the direction
 * FLAT_FACING. */
static RecompReturn BallScriptFlatFirst(CpuState *cpu) {
    LdaAbs(cpu, 0x9e75, FLAT_FACING);
    LdaWordTable(cpu, 0x9e78, FLAT_LAYOUTS_FIRST);
    StaAbs(cpu, 0x9e7e, PLAYER_LAYER);
    StaAbs(cpu, 0x9e81, ACTOR_POSE);
    /* The picture that goes with the layout. */
    LdaLongX(cpu, 0x9e84, FLAT_PICTURES_FIRST);
    GUEST_CALL(JslGuest(cpu, 0x9e88, AT(KdcHleUploadListQueue)));
    return Rts(cpu, 0x9e8c);
}

/* $87:9E8D: The second picture of the same. */
static RecompReturn BallScriptFlatSecond(CpuState *cpu) {
    LdaAbs(cpu, 0x9e8d, FLAT_FACING);
    LdaWordTable(cpu, 0x9e90, FLAT_LAYOUTS_SECOND);
    StaAbs(cpu, 0x9e96, PLAYER_LAYER);
    StaAbs(cpu, 0x9e99, ACTOR_POSE);
    /* The picture that goes with the layout. */
    LdaLongX(cpu, 0x9e9c, FLAT_PICTURES_SECOND);
    GUEST_CALL(JslGuest(cpu, 0x9ea0, AT(KdcHleUploadListQueue)));
    return Rts(cpu, 0x9ea4);
}

/* $87:A710: Replace player 1's direction in PLAYER_MIRROR, 0 to 7, by the number of its
 * picture, 1 to 5: two directions that are mirror images of each other get the same number. */
static RecompReturn BallScriptMirrorPair(CpuState *cpu) {
    LdxAbs(cpu, 0xa710, PLAYER_MIRROR);
    LdaLongX(cpu, 0xa713, MIRROR_PAIRS);
    AndImm(cpu, 0xa717, 0xff);
    StaAbs(cpu, 0xa71a, PLAYER_MIRROR);
    return Rts(cpu, 0xa71d);
}

/* $87:AB28: X = player word. Upload the picture PLAYER_IMAGE of the ball of the player on
 * turn and set the sprite layout for PLAYER_MIRROR. Each player has tables of his own. */
RecompReturn BallDirectionShow(CpuState *cpu) {
    /* Player 2 has his own copy. */
    LdaAbs(cpu, 0xab28, TURN);
    if (!Beq(cpu, 0xab2b)) {
        JmpLong(cpu, 0xab2d, BANK_OF(BallDirectionShow));
        goto player_2;
    }
    Txy(cpu, 0xab31);
    /* The layout, plain or mirrored. */
    LdaAbsY(cpu, 0xab32, PLAYER_MIRROR);
    Tax(cpu, 0xab35);
    LdaLongX(cpu, 0xab36, DIRECTION_LAYOUTS);
    AndImm(cpu, 0xab3a, 0xff);
    StaAbsY(cpu, 0xab3d, ACTOR_POSE);
    /* The picture. */
    LdaAbsY(cpu, 0xab40, PLAYER_IMAGE);
    LdaWordTable(cpu, 0xab43, DIRECTION_PICTURES);
    GUEST_CALL(JslGuest(cpu, 0xab49, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xab4d);
player_2:
    Txy(cpu, 0xc99e);
    LdaAbsY(cpu, 0xc99f, PLAYER_MIRROR);
    Tax(cpu, 0xc9a2);
    LdaLongX(cpu, 0xc9a3, DIRECTION_LAYOUTS_PLAYER_2);
    AndImm(cpu, 0xc9a7, 0xff);
    StaAbsY(cpu, 0xc9aa, ACTOR_POSE);
    /* The picture. */
    LdaAbsY(cpu, 0xc9ad, PLAYER_IMAGE);
    LdaWordTable(cpu, 0xc9b0, DIRECTION_PICTURES_PLAYER_2);
    GUEST_CALL(JslGuest(cpu, 0xc9b6, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xc9ba);
}

/* $87:BA37: As BallScriptWatchOther, for player 2's ball while player 1's moves; its test
 * takes X from player 2 and Y from player 1. */
static RecompReturn BallScriptWatchOtherPlayer2(CpuState *cpu) {
    LdaAbs(cpu, 0xba37, SHOT_STARTED);
    CmpImm(cpu, 0xba3a, SHOT_RUNS);
    if (Bne(cpu, 0xba3d)) return BallScriptFaceOtherDonePlayer2(cpu);
    /* Not while the moving ball is off the screen. */
    LdaAbs(cpu, 0xba3f, SCREEN_X_PLAYER_1);
    OraAbs(cpu, 0xba42, SCREEN_Y_PLAYER_1);
    if (Bmi(cpu, 0xba45)) return BallScriptFaceOtherDonePlayer2(cpu);
    CmpImm(cpu, 0xba47, 0x100);
    if (Bcs(cpu, 0xba4a)) return BallScriptFaceOtherDonePlayer2(cpu);
    LdaAbs(cpu, 0xba4c, PLAYER_X_CELL + PLAYER_2);
    CmpAbs(cpu, 0xba4f, UNSET_X_CELL + PLAYER_2);
    if (Bne(cpu, 0xba52)) return BallScriptFaceOtherPlayer2(cpu);
    LdaAbs(cpu, 0xba54, PLAYER_Y_CELL);
    CmpAbs(cpu, 0xba57, UNSET_Y_CELL);
    if (Beq(cpu, 0xba5a)) return BallScriptFaceOtherDonePlayer2(cpu);
    return BallScriptFaceOtherPlayer2(cpu);
}

/* $87:BA5C: Turn player 2's ball to face the other one, as for player 1. */
static RecompReturn BallScriptFaceOtherPlayer2(CpuState *cpu) {
    LdaAbs(cpu, 0xba5c, PLAYER_2_IN_WATER);
    if (!Beq(cpu, 0xba5f)) {
        /* Frozen: stay as he is. */
        LdaAbs(cpu, 0xba61, WATER_FROZEN);
        if (Bne(cpu, 0xba64)) return BallScriptFaceOtherDonePlayer2(cpu);
        StzAbs(cpu, 0xba66, PLAYER_2_REACTION);
    }
    GUEST_CALL(JslBody(cpu, 0xba69, WaitingBallFaceOther));
    return BallScriptFaceOtherDonePlayer2(cpu);
}

/* $87:BA6D: The common return of the two routines before. */
static RecompReturn BallScriptFaceOtherDonePlayer2(CpuState *cpu) {
    return Rts(cpu, 0xba6d);
}

/* $87:BADE: Three bubbles from player 2's ball in water. */
static RecompReturn BallScriptBubblesPlayer2(CpuState *cpu) {
    enum { BUBBLE = 0xb6 };
    LdaAbs(cpu, 0xbade, PLAYER_2_IN_WATER);
    if (!Beq(cpu, 0xbae1)) {
        /* Facing 2, then three bubbles. */
        SetAbs(cpu, 0xbae3, PLAYER_2_FACING, 2);
        LdaImm(cpu, 0xbae9, 2);
        do {
            Pha(cpu, 0xbaec);
            LdaImm(cpu, 0xbaed, TASK_SINGLE_BUBBLE);
            GUEST_CALL(JslGuest(cpu, 0xbaf0, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xbaf4, BALL_BUCKET_TWO);
            StaAbsY(cpu, 0xbaf7, TASK_SPRITE_BUCKET);
            Pla(cpu, 0xbafa);
            StaDp(cpu, 0xbafb, BUBBLE);
            /* When each one starts, and where. */
            LdaWordTable(cpu, 0xbafd, BUBBLE_DELAYS);
            StaAbsY(cpu, 0xbb03, BUBBLE_DELAY);
            LdaLongX(cpu, 0xbb06, BUBBLE_PLACES);
            Tyx(cpu, 0xbb0a);
            AddAbs(cpu, 0xbb0b, BALL_SPRITE_X_TWO);
            StaAbsY(cpu, 0xbb0f, TASK_SCREEN_X);
            LdaAbs(cpu, 0xbb12, BALL_SPRITE_Y_TWO);
            StaAbsY(cpu, 0xbb15, TASK_SCREEN_Y);
            LdaDp(cpu, 0xbb18, BUBBLE);
            DecA(cpu, 0xbb1a);
        } while (Bpl(cpu, 0xbb1b));
    }
    return Rts(cpu, 0xbb1d);
}

/* $87:BD03: Player 2's ball has stopped; pose 9 in layer 0. */
static RecompReturn BallScriptStoppedPlayer2(CpuState *cpu) {
    SetAbs(cpu, 0xbd03, PLAYER_2_STOPPED, 1);
    SetAbs(cpu, 0xbd09, PLAYER_2_LAYER, 0);
    SetAbs(cpu, 0xbd0f, PLAYER_2_POSE, POSE_STOPPED);
    return Rts(cpu, 0xbd15);
}

/* $87:BD16: The first picture of player 2's ball pressed flat. */
static RecompReturn BallScriptFlatFirstPlayer2(CpuState *cpu) {
    LdaAbs(cpu, 0xbd16, FLAT_FACING_PLAYER_2);
    LdaWordTable(cpu, 0xbd19, FLAT_LAYOUTS_FIRST_PLAYER_2);
    StaAbs(cpu, 0xbd1f, PLAYER_2_LAYER);
    StaAbs(cpu, 0xbd22, ACTOR_POSE + PLAYER_2);
    LdaLongX(cpu, 0xbd25, FLAT_PICTURES_FIRST_PLAYER_2);
    GUEST_CALL(JslGuest(cpu, 0xbd29, AT(KdcHleUploadListQueue)));
    return Rts(cpu, 0xbd2d);
}

/* $87:BD2E: The second picture of the same. */
static RecompReturn BallScriptFlatSecondPlayer2(CpuState *cpu) {
    LdaAbs(cpu, 0xbd2e, FLAT_FACING_PLAYER_2);
    LdaWordTable(cpu, 0xbd31, FLAT_LAYOUTS_SECOND_PLAYER_2);
    StaAbs(cpu, 0xbd37, PLAYER_2_LAYER);
    StaAbs(cpu, 0xbd3a, ACTOR_POSE + PLAYER_2);
    LdaLongX(cpu, 0xbd3d, FLAT_PICTURES_SECOND_PLAYER_2);
    GUEST_CALL(JslGuest(cpu, 0xbd41, AT(KdcHleUploadListQueue)));
    return Rts(cpu, 0xbd45);
}

/* $87:C596: Picture number for player 2's direction, from the same table as for player 1. */
static RecompReturn BallScriptMirrorPairPlayer2(CpuState *cpu) {
    LdxAbs(cpu, 0xc596, PLAYER_2_MIRROR);
    LdaLongX(cpu, 0xc599, MIRROR_PAIRS);
    AndImm(cpu, 0xc59d, 0xff);
    StaAbs(cpu, 0xc5a0, PLAYER_2_MIRROR);
    return Rts(cpu, 0xc5a3);
}

/* $87:D8A8: Free the task in SCENERY_TASK. */
static RecompReturn BallScriptSceneryStop(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xd8a8, SceneryTaskStop));
    return Rts(cpu, 0xd8ac);
}

/* $87:D8AD: Start two tasks that decode graphics while the game runs: UPLOADED_STREAM
 * through SCENE_BUFFER to video memory at $4A00, and KEPT_STREAM to $7F:0000. The script runs
 * it right after BallScriptSceneryStop. */
static RecompReturn BallScriptGraphicsDecode(CpuState *cpu) {
    /* The upload list, the place in video memory, and $100 bytes a frame. */
    SetAbs(cpu, 0xd8ad, STREAM_UPLOAD_LIST, TILES_UPLOAD);
    SetAbs(cpu, 0xd8b3, STREAM_VRAM, 0x4a00);
    SetAbs(cpu, 0xd8b9, STREAM_CHUNK, 0x100);
    LdaImm(cpu, 0xd8bf, 0x7e00 | (UPLOADED_STREAM >> 16));
    LdxImm(cpu, 0xd8c2, (uint16_t)UPLOADED_STREAM);
    LdyImm(cpu, 0xd8c5, SCENE_BUFFER);
    GUEST_CALL(JslBody(cpu, 0xd8c8, PacedUploadStart));
    /* The second stream, $C0 bytes a frame, without an upload. */
    SetAbs(cpu, 0xd8cc, STREAM_CHUNK, 0xc0);
    LdaImm(cpu, 0xd8d2, 0x7f00 | (KEPT_STREAM >> 16));
    LdxImm(cpu, 0xd8d5, (uint16_t)KEPT_STREAM);
    LdyImm(cpu, 0xd8d8, 0);
    GUEST_CALL(JslBody(cpu, 0xd8db, PacedDecodeStartAt));
    return Rts(cpu, 0xd8df);
}

const KdcRoutine kdc_ball_script_calls_routines[] = {
    { 0x879b85, 2, 0, BallScriptWatchOther, NULL },
    { 0x879baa, 2, 0, BallScriptFaceOther, NULL },
    { 0x879bbb, 2, 0, BallScriptFaceOtherDone, NULL },
    { 0x879c31, 2, 0, BallScriptBubbles, NULL },
    { 0x879e62, 2, 0, BallScriptStopped, NULL },
    { 0x879e75, 2, 0, BallScriptFlatFirst, NULL },
    { 0x879e8d, 2, 0, BallScriptFlatSecond, NULL },
    { 0x87a710, 2, 0, BallScriptMirrorPair, NULL },
    { 0x87ab28, 3, 0, BallDirectionShow, NULL },
    { 0x87ba37, 2, 0, BallScriptWatchOtherPlayer2, NULL },
    { 0x87ba5c, 2, 0, BallScriptFaceOtherPlayer2, NULL },
    { 0x87ba6d, 2, 0, BallScriptFaceOtherDonePlayer2, NULL },
    { 0x87bade, 2, 0, BallScriptBubblesPlayer2, NULL },
    { 0x87bd03, 2, 0, BallScriptStoppedPlayer2, NULL },
    { 0x87bd16, 2, 0, BallScriptFlatFirstPlayer2, NULL },
    { 0x87bd2e, 2, 0, BallScriptFlatSecondPlayer2, NULL },
    { 0x87c596, 2, 0, BallScriptMirrorPairPlayer2, NULL },
    { 0x87d8a8, 2, 0, BallScriptSceneryStop, NULL },
    { 0x87d8ad, 2, 0, BallScriptGraphicsDecode, NULL },
};
const unsigned kdc_ball_script_calls_routine_count =
    sizeof(kdc_ball_script_calls_routines) / sizeof(kdc_ball_script_calls_routines[0]);
