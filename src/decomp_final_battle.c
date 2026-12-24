/* The course of the final battle, $87:E554-$87:E94C, $87:EEEE-$87:F020 and
 * $87:9236-$87:932A.
 *
 * After the last course on the map, $80:F1E7 calls BattleRun instead of a course of eight
 * holes. The battle is one map ($B8) with one player. The loop is that of a hole: aim,
 * shoot, and the ball returns to the tee. But the boss walks on all the time, so a shot can
 * also end because a small machine has touched the ball or because the boss has arrived.
 * Each lost ball costs a life; a ball that comes to rest on the course does not.
 *
 * The boss is a box around his place on the course. The ball's step tests it
 * (BattleBallHitsBoss) and hands the boss task a force that depends on the height at which
 * the ball hit.
 *
 * The boss himself is in src/decomp_battle_boss.c, the small machines in
 * src/decomp_battle_minions.c.
 *
 * docs/final-battle.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BALL_SPRITE_X = 0x091e, SPRITE_X_B = 0x0922, BALL_SPRITE_Y = 0x093e, SPRITE_Y_B = 0x0942,
    SPRITE_FRAME_B = 0x0b82, TASK_WORD_B = 0x531c, TASK_WORD_H = 0x551c, TASK_LAYOUTS = 0x5e1c,
    LAST_SCENE_BUSY = 0x68f4, READY_SIGN_DONE = 0x692a, WARP_READY = 0x699c,
    PLAYER_HIDDEN = 0x6a3e, WORLD_X = 0x6a82, WORLD_Y = 0x6a86, TEE_X = 0x6b64, TEE_Y = 0x6b66,
    TEE_LEVEL = 0x6b68, MAP_ID = 0xabb2, MAP_WORD = 0xabb4, OBJECT_KIND = 0xb4b8,
    SHOT_CUT_SHORT = 0xd74a, LIFE_SCENE_DONE = 0xd798, PLAYER_POSE = 0xd7d4, LIVES = 0xd7f4,
    PLAYER_FELL_OUT = 0xd876, PLAYER_X_FRACTION = 0xd8aa, PLAYER_Y_FRACTION = 0xd8b2,
    PLAYER_Z_FRACTION = 0xd8ba, PLAYER_Z_LEVEL = 0xd8be, SHADOW_SHAPE = 0xd996,
    X_FRACTION = 0xd9f0, Z_FRACTION = 0xd9f8, Z_LEVEL = 0xd9fa, FLOOR_FRACTION = 0xda06,
    FLOOR_LEVEL = 0xda08, SHOT_OVER = 0xed09, BOSS_WON = 0xed0b, TEE_COURSE_X = 0xed0d,
    TEE_COURSE_Y = 0xed0f, BOSS_SCREEN_X = 0xed23, BOSS_SCREEN_Y = 0xed25, BOSS_TASK = 0xed2b,
    BOSS_STRENGTH = 0xed2d, BOSS_X_FRACTION = 0xed2f, BOSS_X_CELL = 0xed31,
    BOSS_Y_FRACTION = 0xed33, BOSS_Y_CELL = 0xed35, BOSS_Z_FRACTION = 0xed37,
    BOSS_Z_LEVEL = 0xed39, BOSS_READY = 0xed41, BOSS_HIT_IN_STEP = 0xed45, BOSS_HIT = 0xed47,
    BOSS_HIT_FORCE = 0xed49, MINION_TASK = 0xed51, MINION_TASK_SECOND = 0xed53,
    MINION_HIT_BALL = 0xed55, MINION_HIT_BALL_SECOND = 0xed57, VICTORY_SCROLL = 0xed59,
    BOSS_DEPTH_FRONT = 0x87eee4, BOSS_DEPTH_BACK = 0x87eee6, BOSS_HALF_WIDTH = 0x87eee8,
    BOSS_HEIGHT_FRACTION = 0x87eeea, BOSS_HEIGHT = 0x87eeec, HIT_HEIGHTS = 0x87ef88,
    ELEVATION_HEIGHTS = 0x888000, ELEVATION_WORDS = 0x8880c8,

    /* Values. */
    LEAST_LIVES = 2, POSE_HIDDEN = 3, FLOOR_BOSS = 0xd, BATTLE_STRENGTH = 0x18,
    TASK_WARP_VANISH = 0x3f, TASK_WARP_APPEAR = 0x40, TASK_READY_SIGN = 0x68,
    SOUND_BALL_VANISHES = 0x76, SOUND_BALL_APPEARS = 0x77, SONG_BATTLE_LOST = 0x8f,
    SONG_BATTLE_WON = 0x9d, BATTLE_MAP = 0xb8, TASK_LAST_BREATH = 0xbe,
    TASK_BATTLE_DISPLAY = 0xde, TASK_BATTLE_ENTRANCE = 0xdf, TASK_BATTLE_KIRBY_HOP = 0xe1,
    TASK_ENDING_LOSER = 0xe2, TASK_ENDING_BURST = 0xe3, CONTEXT_MENU = 0x16d9,
};

static RecompReturn BattleLifeLost(CpuState *cpu);

/* $87:9236: Task $E1: after the victory Kirby hops at the tee for ever, in the place of the
 * ball, which is hidden. */
static RecompReturn BattleKirbyHopTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The ball itself is not drawn; Kirby stands where it was at the start. */
    SetAbs(cpu, 0x9236, PLAYER_POSE, POSE_HIDDEN);
    SetAbs(cpu, 0x923c, ACTOR_POSE, 0xffff);
    LdaAbs(cpu, 0x9242, TEE_COURSE_X);
    DecA(cpu, 0x9245);
    StaAbsY(cpu, 0x9246, TASK_X);
    LdaAbs(cpu, 0x9249, SCREEN_FLIP_HEIGHT);
    SubAbs(cpu, 0x924c, TEE_COURSE_Y);
    DecA(cpu, 0x9250);
    DecA(cpu, 0x9251);
    StaAbsY(cpu, 0x9252, TASK_Y);
    SetTaskUpdate(cpu, 0x9255, 0x87932a);   /* BattleKirbyHopUpdate */
    for (;;) {
        /* On the ground for 16 frames. */
        LdaImm(cpu, 0x9261, 1);
        LdxImm(cpu, 0x9264, 0);
        LdyImm(cpu, 0x9267, 0xe);
        GUEST_CALL(JslBody(cpu, 0x926a, 0x87, KirbyPictureShow));
        LdyDp(cpu, 0x926e, DP_TASK);
        StaAbsY(cpu, 0x9270, TASK_LAYOUTS);
        SetAbsY(cpu, 0x9273, TASK_VELOCITY_X_FRACTION, 0);
        SetAbsY(cpu, 0x9279, TASK_VELOCITY_X, 0);
        SetAbsY(cpu, 0x927f, TASK_VELOCITY_Y_FRACTION, 0);
        SetAbsY(cpu, 0x9285, TASK_VELOCITY_Y, 0);
        SLEEP(0x928b, 15);
        /* Up at two and a half pixels a frame, then slower. */
        LdaImm(cpu, 0x9292, 2);
        LdxImm(cpu, 0x9295, 0);
        LdyImm(cpu, 0x9298, 0xe);
        GUEST_CALL(JslBody(cpu, 0x929b, 0x87, KirbyPictureShow));
        LdyDp(cpu, 0x929f, DP_TASK);
        StaAbsY(cpu, 0x92a1, TASK_LAYOUTS);
        SetAbsY(cpu, 0x92a4, TASK_VELOCITY_Y_FRACTION, 0x8000);
        SetAbsY(cpu, 0x92aa, TASK_VELOCITY_Y, 0xfffe);
        SLEEP(0x92b0, 7);
        SetAbsY(cpu, 0x92b7, TASK_VELOCITY_Y_FRACTION, 0x8000);
        SetAbsY(cpu, 0x92bd, TASK_VELOCITY_Y, 0xffff);
        SLEEP(0x92c3, 1);
        /* At the top, and down again. */
        LdaImm(cpu, 0x92ca, 2);
        LdxImm(cpu, 0x92cd, 0);
        LdyImm(cpu, 0x92d0, 0x50e);
        GUEST_CALL(JslBody(cpu, 0x92d3, 0x87, KirbyPictureShow));
        LdyDp(cpu, 0x92d7, DP_TASK);
        StaAbsY(cpu, 0x92d9, TASK_LAYOUTS);
        SetAbsY(cpu, 0x92dc, TASK_VELOCITY_Y_FRACTION, 0x8000);
        SetAbsY(cpu, 0x92e2, TASK_VELOCITY_Y, 0);
        SLEEP(0x92e8, 1);
        SetAbsY(cpu, 0x92ef, TASK_VELOCITY_Y_FRACTION, 0x8000);
        SetAbsY(cpu, 0x92f5, TASK_VELOCITY_Y, 1);
        SLEEP(0x92fb, 7);
        /* Landed: the next picture for eight frames. */
        LdaImm(cpu, 0x9302, 2);
        LdxImm(cpu, 0x9305, 0);
        LdyImm(cpu, 0x9308, 0x60e);
        GUEST_CALL(JslBody(cpu, 0x930b, 0x87, KirbyPictureShow));
        LdyDp(cpu, 0x930f, DP_TASK);
        StaAbsY(cpu, 0x9311, TASK_LAYOUTS);
        SetAbsY(cpu, 0x9314, TASK_VELOCITY_Y_FRACTION, 0);
        SetAbsY(cpu, 0x931a, TASK_VELOCITY_Y, 0);
        SLEEP(0x9320, 7);
        JmpAbs(cpu, 0x9327);
    }
    }
}

/* $87:932A: Update routine: move, and draw the picture in TASK_LAYOUTS. */
static RecompReturn BattleKirbyHopUpdate(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0x932a, 0x80e5e2));   /* KdcHleSpritePositionUpdate */
    LdaAbsY(cpu, 0x932e, TASK_LAYOUTS);
    StaDp(cpu, 0x9331, 0xc0);
    LdxAbsY(cpu, 0x9333, TASK_X);
    LdaAbsY(cpu, 0x9336, TASK_Y);
    Tay(cpu, 0x9339);
    LdaImm(cpu, 0x933a, 0);
    JmpLong(cpu, 0x933d, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $87:E554: One player, map $B8. Load the map, graphics, colors and the sky, find the boss's
 * place on the map (floor kind $0D) and put him there. */
static RecompReturn BattleLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbs(cpu, 0xe554, TERRAIN_BUCKETS_ENABLED, 1);
    StzAbs(cpu, 0xe55a, TWO_PLAYER);
    StzAbs(cpu, 0xe55d, TURN);
    StzAbs(cpu, 0xe560, PLAYER_WORD);
    /* Course, hole and their word forms are zero. */
    for (unsigned i = 0; i < 5; ++i)
        StzAbs(cpu, (uint16_t)(0xe563 + 3 * i), (uint16_t)(COURSE + 2 * i));
    /* The map's number in its three forms. */
    SetAbs(cpu, 0xe572, MAP_ID, BATTLE_MAP);
    AslA(cpu, 0xe578);
    StaAbs(cpu, 0xe579, MAP_WORD);
    AddAbs(cpu, 0xe57c, MAP_ID);
    StaAbs(cpu, 0xe580, MAP_LONG);
    /* The course's graphics and colors, as for a hole. */
    JSL_AWAY(0xe583, 0x80c168);
    LdaImm(cpu, 0xe587, 0);
    GUEST_CALL(JslBody(cpu, 0xe58a, 0x80, DisplayLayoutLoad));
    LdaImm(cpu, 0xe58e, 0);
    JSL_AWAY(0xe591, 0x80cc81);   /* ReloadScenery */
    LdaImm(cpu, 0xe595, 0);
    JSL_AWAY(0xe598, 0x80ce45);   /* GraphicsLoad */
    LdaImm(cpu, 0xe59c, 0);
    JSL_AWAY(0xe59f, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0xe5a3, 0x1d);
    JSL_AWAY(0xe5a6, 0x80d2fe);   /* PaletteLoad */
    /* The sky of the course map, without its panel. */
    LdaImm(cpu, 0xe5aa, 0x94);
    LdxImm(cpu, 0xe5ad, 0x9ae4);
    LdyImm(cpu, 0xe5b0, 0x800);
    JSL_AWAY(0xe5b3, 0x80ca9f);   /* GraphicsDecodeTo */
    GUEST_CALL(QueueUpload(cpu, 0xe5b7, 0xe67b));
    LdaImm(cpu, 0xe5be, 0x93);
    LdxImm(cpu, 0xe5c1, 0xde9f);
    JSL_AWAY(0xe5c4, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xe5c8, 0xe684));
    GUEST_CALL(JslBody(cpu, 0xe5cf, 0x83, SkyScrollTableStart));
    /* The colors of the sky. */
    GUEST_CALL(CopyPalette(cpu, 0xe5d3, 0x40, 0xd770, 0));
    GUEST_CALL(JslBody(cpu, 0xe5e0, 0x80, WindowsForTitle));
    GUEST_CALL(JslBody(cpu, 0xe5e4, 0x80, ColorMathForCourse));
    /* Window settings for the sprites and for color math. */
    Sep(cpu, 0xe5e8, 0x20);
    LdaImm(cpu, 0xe5ea, 0xaa);
    StaLong(cpu, 0xe5ec, WOBJSEL);
    Rep(cpu, 0xe5f0, 0x20);
    JSL_AWAY(0xe5f2, 0x82b14b);
    /* A cell with a floor kind of its own marks where the boss stands. */
    LdaImm(cpu, 0xe5f6, FLOOR_BOSS);
    GUEST_CALL(JslBody(cpu, 0xe5f9, 0x82, FindFloorKind));
    Pha(cpu, 0xe5fd);
    LdaDp(cpu, 0xe5fe, 0xbc);
    StaAbs(cpu, 0xe600, BOSS_X_CELL);
    StaDp(cpu, 0xe603, 0x42);
    LdaDp(cpu, 0xe605, 0xbe);
    StaAbs(cpu, 0xe607, BOSS_Y_CELL);
    StaDp(cpu, 0xe60a, 0x46);
    SetAbs(cpu, 0xe60c, BOSS_X_FRACTION, 0x8000);
    StaAbs(cpu, 0xe612, BOSS_Y_FRACTION);
    StaDp(cpu, 0xe615, 0x40);
    StaDp(cpu, 0xe617, 0x44);
    /* One level above that floor. */
    Pla(cpu, 0xe619);
    IncA(cpu, 0xe61a);
    LdaWordTable(cpu, 0xe61b, ELEVATION_HEIGHTS);
    StaAbs(cpu, 0xe621, BOSS_Z_FRACTION);
    StaDp(cpu, 0xe624, 0x48);
    LdaLongX(cpu, 0xe626, ELEVATION_WORDS);
    StaAbs(cpu, 0xe62a, BOSS_Z_LEVEL);
    StaDp(cpu, 0xe62d, 0x4a);
    /* Where that is on the screen. */
    GUEST_CALL(JslGuest(cpu, 0xe62f, 0x81a4c6));   /* KdcHleProjectPosition */
    LdaAbs(cpu, 0xe633, WORLD_X);
    StaAbs(cpu, 0xe636, BOSS_SCREEN_X);
    LdaAbs(cpu, 0xe639, WORLD_Y);
    StaAbs(cpu, 0xe63c, BOSS_SCREEN_Y);
    /* Graphics and colors of the battle. */
    LdaImm(cpu, 0xe63f, 0x1c);
    JSL_AWAY(0xe642, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0xe646, 0x16);
    JSL_AWAY(0xe649, 0x80ce45);   /* GraphicsLoad */
    LdaImm(cpu, 0xe64d, 0x8f);
    LdxImm(cpu, 0xe650, 0xa9b9);
    LdyImm(cpu, 0xe653, 0xac00);
    JSL_AWAY(0xe656, 0x80ca9f);   /* GraphicsDecodeTo */
    GUEST_CALL(QueueUpload(cpu, 0xe65a, 0xe662));
    return Rts(cpu, 0xe661);
    }
}

/* $87:E68D: Clear the state of the battle, give the boss his strength and the player at
 * least two lives, place the ball, point the camera at it, and decode the pictures of the
 * boss. */
static RecompReturn BattleStateStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbs(cpu, 0xe68d, OBJECT_KIND, 0xffff);
    /* No hit, no small machines, nobody has won. */
    StzAbs(cpu, 0xe693, OCCLUDER_COUNT);
    StzAbs(cpu, 0xe696, MINION_HIT_BALL);
    StzAbs(cpu, 0xe699, MINION_HIT_BALL_SECOND);
    StzAbs(cpu, 0xe69c, BOSS_HIT);
    SetAbs(cpu, 0xe69f, MINION_TASK, 0xffff);
    StaAbs(cpu, 0xe6a5, MINION_TASK_SECOND);
    StzAbs(cpu, 0xe6a8, SHOT_OVER);
    StzAbs(cpu, 0xe6ab, BOSS_WON);
    StzAbs(cpu, 0xe6ae, LAST_SCENE_BUSY);
    SetAbs(cpu, 0xe6b1, BOSS_STRENGTH, BATTLE_STRENGTH);
    /* At least two lives, whatever the player brings along. */
    LdaAbs(cpu, 0xe6b7, LIVES);
    CmpImm(cpu, 0xe6ba, LEAST_LIVES);
    if (!Bcs(cpu, 0xe6bd)) LdaImm(cpu, 0xe6bf, LEAST_LIVES);
    StaAbs(cpu, 0xe6c2, LIVES);
    GUEST_CALL(CreateTask(cpu, 0xe6c5, TASK_BATTLE_DISPLAY));
    GUEST_CALL(JslBody(cpu, 0xe6cc, 0x80, HoleBallsPlace));
    SetAbs(cpu, 0xe6d0, 0xd82e, 0xffff);
    StzAbs(cpu, 0xe6d6, SHOT_STARTED);
    StzAbs(cpu, 0xe6d9, 0xd83e);
    StzAbs(cpu, 0xe6dc, 0x4e);
    JSL_AWAY(0xe6df, 0x80845f);   /* KdcHleFrameWaitLong */
    /* Remember where the ball starts; the camera begins there. */
    LdaAbs(cpu, 0xe6e3, BALL_COURSE_X);
    StaAbs(cpu, 0xe6e6, TEE_COURSE_X);
    SubImm(cpu, 0xe6e9, 0x80);
    StaAbs(cpu, 0xe6ed, CAMERA_X);
    LdaAbs(cpu, 0xe6f0, BALL_COURSE_Y);
    StaAbs(cpu, 0xe6f3, TEE_COURSE_Y);
    AddImm(cpu, 0xe6f6, 0x70);
    StaAbs(cpu, 0xe6fa, CAMERA_Y);
    GUEST_CALL(JslGuest(cpu, 0xe6fd, 0x80bb8b));   /* KdcHleTilemapDrawAll */
    /* Start the script that poses the ball. */
    SetAbs(cpu, 0xe701, PLAYER_POSE, 0);
    LdaImm(cpu, 0xe707, 0x9ad8);
    GUEST_CALL(JslGuest(cpu, 0xe70a, 0x87804c));   /* KdcHleScriptStart */
    StxAbs(cpu, 0xe70e, 0x17fb);
    LdaImm(cpu, 0xe711, 1);
    /* Decode the pictures of the machine only. */
    JSL_AWAY(0xe714, 0x87eb48);   /* BattleBossGraphicsDecode */
    return Rts(cpu, 0xe718);
    }
}

/* $87:E719: Open the scene, show the ready sign (task $68), move the camera to the boss, and
 * wait until he has made his entrance (task $DF). */
static RecompReturn BattleEntrance(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xe719, 0x82b0c1);   /* HoleOpen */
    SetAbsX(cpu, 0xe71d, PLAYER_POSE, 0);
    LdaImm(cpu, 0xe723, 6);
    JSL_AWAY(0xe726, 0x80ce45);   /* GraphicsLoad */
    /* The ready sign says when it has finished. */
    StzAbs(cpu, 0xe72a, READY_SIGN_DONE);
    LdxImm(cpu, 0xe72d, 8);
    LdyImm(cpu, 0xe730, 0);
    LdaImm(cpu, 0xe733, TASK_READY_SIGN);
    GUEST_CALL(JslGuest(cpu, 0xe736, 0x80e526));   /* KdcHleTaskCreateScreen */
    do {
        JSL_AWAY(0xe73a, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xe73e, READY_SIGN_DONE);
    } while (Beq(cpu, 0xe741));
    do {
        /* Over to the boss. */
        LdaAbs(cpu, 0xe743, BOSS_SCREEN_X);
        LdxAbs(cpu, 0xe746, BOSS_SCREEN_Y);
        GUEST_CALL(JslGuest(cpu, 0xe749, 0x81ba8a));   /* KdcHleCameraEase */
        JSL_AWAY(0xe74d, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xe751, CAMERA_ARRIVED);
    } while (Beq(cpu, 0xe754));
    /* His entrance; BOSS_READY ends it. */
    GUEST_CALL(CreateTask(cpu, 0xe756, TASK_BATTLE_ENTRANCE));
    do {
        JSL_AWAY(0xe75d, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xe761, BOSS_READY);
    } while (Beq(cpu, 0xe764));
    return Rts(cpu, 0xe766);
    }
}

/* $87:E767: The whole battle. Returns when the player has lost. After a victory it plays the
 * ending and does not return. */
static RecompReturn BattleRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The first three bytes do nothing. */
    Nop(cpu, 0xe767);
    Nop(cpu, 0xe768);
    Nop(cpu, 0xe769);
    /* No reset while the battle loads. */
    StzAbs(cpu, 0xe76a, RESET_ALLOWED);
    JSR_AWAY(0xe76d, 0x87e554);   /* BattleLoad */
    JSR_AWAY(0xe770, 0x87e68d);   /* BattleStateStart */
    SetAbs(cpu, 0xe773, RESET_ALLOWED, 1);
    StzAbs(cpu, 0xe779, SPRITES_HELD);
    JSR_AWAY(0xe77c, 0x87e719);   /* BattleEntrance */
    for (;;) {
        /* A new shot. Everything can move on while the player aims. */
        JSL_AWAY(0xe77f, 0x82b0c1);   /* HoleOpen */
        GUEST_CALL(JslBody(cpu, 0xe783, 0x80, TurnPrepare));
        StzAbs(cpu, 0xe787, SHOT_OVER);
        do {
            /* Aim. Carry set: the aim was ended by the boss or a small machine. */
            JSL_AWAY(0xe78a, 0x80c5f1);   /* TurnAimOpen */
            JSL_AWAY(0xe78e, 0x81a815);
            if (!Bcc(cpu, 0xe792)) {
                JmpAbs(cpu, 0xe794);
                goto at_e818;
            }
            GUEST_CALL(JslGuest(cpu, 0xe797, 0x81be7a));   /* KdcHleAimShotStart */
            do {
                /* The power of the shot. This too can be cut short. */
                JSL_AWAY(0xe79b, 0x808f78);   /* WaitForFrame */
                LdaAbs(cpu, 0xe79f, MINION_HIT_BALL);
                OraAbs(cpu, 0xe7a2, MINION_HIT_BALL_SECOND);
                OraAbs(cpu, 0xe7a5, BOSS_WON);
                if (!Beq(cpu, 0xe7a8)) {
                    /* Remove what belongs to the shot. */
                    SetAbs(cpu, 0xe7aa, FADE_TARGET, 0xfaff);
                    LdyAbs(cpu, 0xe7b0, SHOT_TASK);
                    GUEST_CALL(JslGuest(cpu, 0xe7b3, 0x80e060));   /* KdcHleTaskFree */
                    GUEST_CALL(JslGuest(cpu, 0xe7b7, 0x81c100));   /* KdcHleAimShotTasksRemove */
                    JmpAbs(cpu, 0xe7bb);
                    goto at_e818;
                }
                LdyAbs(cpu, 0xe7be, SHOT_TASK);
                /* Zero: still choosing; negative: back to the aim. */
                LdaAbsY(cpu, 0xe7c1, TASK_WORD_B);
            } while (Beq(cpu, 0xe7c4));
        } while (Bmi(cpu, 0xe7c6));
        /* Shoot, and wait for the end of the shot. */
        GUEST_CALL(JslBody(cpu, 0xe7c8, 0x82, ReturnPointsSave));
        GUEST_CALL(JslBody(cpu, 0xe7cc, 0x80, ShotBallPrepare));
        JSL_AWAY(0xe7d0, 0x82bfbc);   /* ShotRun */
        StzAbs(cpu, 0xe7d4, SHOT_STARTED);
        IncAbs(cpu, 0xe7d7, SHOT_OVER);
        /* Still on the course: no life lost. */
        LdaAbs(cpu, 0xe7da, PLAYER_FELL_OUT);
        AndImm(cpu, 0xe7dd, 1);
        if (!Bne(cpu, 0xe7e0)) {
            JSR_AWAY(0xe7e2, 0x87e918);   /* BattleBallVanish */
            LdaAbs(cpu, 0xe7e5, BOSS_WON);
            if (!Beq(cpu, 0xe7e8)) {
                JmpAbs(cpu, 0xe7ea);
                break;
            }
            /* The boss has no strength left. */
            LdaAbs(cpu, 0xe7ed, BOSS_STRENGTH);
            if (!Bne(cpu, 0xe7f0)) {
                JmpAbs(cpu, 0xe7f2);
                goto at_e86d;
            }
            JSR_AWAY(0xe7f5, 0x87e94c);   /* BattleBallToTee */
            JmpAbs(cpu, 0xe7f8);
            continue;
        }
        /* Off the course: it costs a life, or the battle if none is left. */
        LdaAbs(cpu, 0xe7fb, LIVES);
        if (!Bne(cpu, 0xe7fe)) {
            JmpAbs(cpu, 0xe800);
            break;
        }
        GUEST_CALL(JsrBody(cpu, 0xe803, BattleLifeLost));
        GUEST_CALL(JslBody(cpu, 0xe806, 0x82, ReturnPointsLoad));
        LdaAbs(cpu, 0xe80a, BOSS_WON);
        if (!Beq(cpu, 0xe80d)) {
            JmpAbs(cpu, 0xe80f);
            break;
        }
        JSR_AWAY(0xe812, 0x87e94c);   /* BattleBallToTee */
        JmpAbs(cpu, 0xe815);
        continue;
    at_e818:
        /* The ball was lost before the shot. */
        IncAbs(cpu, 0xe818, SHOT_OVER);
        LdaAbs(cpu, 0xe81b, BOSS_WON);
        if (!Beq(cpu, 0xe81e)) {
            JmpAbs(cpu, 0xe820);
            break;
        }
        LdaAbs(cpu, 0xe823, LIVES);
        if (!Bne(cpu, 0xe826)) {
            JmpAbs(cpu, 0xe828);
            break;
        }
        JSR_AWAY(0xe82b, 0x87e8ce);   /* BattleBallLost */
        GUEST_CALL(JsrBody(cpu, 0xe82e, BattleLifeLost));
        LdaAbs(cpu, 0xe831, BOSS_WON);
        if (!Beq(cpu, 0xe834)) {
            JmpAbs(cpu, 0xe836);
            break;
        }
        JSR_AWAY(0xe839, 0x87e94c);   /* BattleBallToTee */
        JmpAbs(cpu, 0xe83c);
    }
    do {
        /* Defeat. Back to the tee, where Kirby gives up. */
        LdaAbs(cpu, 0xe83f, TEE_COURSE_X);
        LdxAbs(cpu, 0xe842, TEE_COURSE_Y);
        GUEST_CALL(JslGuest(cpu, 0xe845, 0x81ba8a));   /* KdcHleCameraEase */
        JSL_AWAY(0xe849, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xe84d, CAMERA_ARRIVED);
    } while (Beq(cpu, 0xe850));
    JSR_AWAY(0xe852, 0x87e94c);   /* BattleBallToTee */
    GUEST_CALL(PlayMusic(cpu, 0xe855, SONG_BATTLE_LOST));
    JSR_AWAY(0xe85c, 0x87e8ce);   /* BattleBallLost */
    /* Two seconds, then fade out. The caller goes on with the end of the game. */
    LdaImm(cpu, 0xe85f, 0x78);
    JSL_AWAY(0xe862, 0x808fb6);   /* WaitFrames */
    JSL_AWAY(0xe866, 0x808ffe);   /* CourseFadeOut */
    JmpAbs(cpu, 0xe86a);
    return Rtl(cpu, 0xe8c3);
at_e86d:
    /* Victory. Kirby hops, the camera moves to the boss. */
    JSR_AWAY(0xe86d, 0x87e94c);   /* BattleBallToTee */
    GUEST_CALL(CreateTask(cpu, 0xe870, TASK_BATTLE_KIRBY_HOP));
    do {
        LdaAbs(cpu, 0xe877, SCREEN_FLIP_HEIGHT);
        SubAbs(cpu, 0xe87a, BOSS_SCREEN_Y);
        AddImm(cpu, 0xe87e, 0x20);
        Tax(cpu, 0xe882);
        LdaAbs(cpu, 0xe883, BOSS_SCREEN_X);
        GUEST_CALL(JslGuest(cpu, 0xe886, 0x81ba8a));   /* KdcHleCameraEase */
        JSL_AWAY(0xe88a, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xe88e, CAMERA_ARRIVED);
    } while (Beq(cpu, 0xe891));
    /* Let the boss's task play its last scene. */
    LdxAbs(cpu, 0xe893, BOSS_TASK);
    IncAbsX(cpu, 0xe896, TASK_WORD_B);
    GUEST_CALL(PlayMusic(cpu, 0xe899, SONG_BATTLE_WON));
    do {
        /* It counts the word up once more when Dedede is gone. */
        JSL_AWAY(0xe8a0, 0x808f78);   /* WaitForFrame */
        LdyAbs(cpu, 0xe8a4, BOSS_TASK);
        LdaAbsY(cpu, 0xe8a7, TASK_WORD_B);
        CmpImm(cpu, 0xe8aa, 1);
    } while (Beq(cpu, 0xe8ad));
    /* The ending. The last screen never returns; the jump behind it would go to the menu. */
    JSL_AWAY(0xe8af, 0x808ffe);   /* CourseFadeOut */
    JSL_AWAY(0xe8b3, 0x87f020);   /* BattleVictoryScene */
    JSL_AWAY(0xe8b7, 0x84fb26);   /* LastScreenShow */
    LdaImm(cpu, 0xe8bb, CONTEXT_MENU);
    Tax(cpu, 0xe8be);
    JmpLong(cpu, 0xe8bf, 0x80);
    return JumpAway(cpu, 0x80843e);
    return Rtl(cpu, 0xe8c3);
    }
}

/* $87:E8C4: One life less, not below zero. */
static RecompReturn BattleLifeLost(CpuState *cpu) {
    LdaAbs(cpu, 0xe8c4, LIVES);
    DecA(cpu, 0xe8c7);
    if (!Bmi(cpu, 0xe8c8)) StaAbs(cpu, 0xe8ca, LIVES);
    return Rts(cpu, 0xe8cd);
}

/* $87:E8CE: Hide the ball, play the scene of a lost life (task $BE) and wait for its end. */
static RecompReturn BattleBallLost(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Colors of the scene, and no ball. */
    LdaImm(cpu, 0xe8ce, 0x1a);
    JSL_AWAY(0xe8d1, 0x80d2fe);   /* PaletteLoad */
    SetAbs(cpu, 0xe8d5, PLAYER_POSE, POSE_HIDDEN);
    StzAbs(cpu, 0xe8db, LIFE_SCENE_DONE);
    SetAbs(cpu, 0xe8de, ACTOR_POSE, 0xffff);
    StaAbs(cpu, 0xe8e4, SPRITE_FRAME_B);
    LdyAbs(cpu, 0xe8e7, BALL_SPRITE_Y);
    LdxAbs(cpu, 0xe8ea, BALL_SPRITE_X);
    LdaImm(cpu, 0xe8ed, TASK_LAST_BREATH);
    GUEST_CALL(JslGuest(cpu, 0xe8f0, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    Tyx(cpu, 0xe8f4);
    StzAbsX(cpu, 0xe8f5, TASK_CLONE_NUMBER);
    StzAbsX(cpu, 0xe8f8, TASK_WORD_B);
    /* In front of everything; the scene sets LIFE_SCENE_DONE. */
    SetAbsY(cpu, 0xe8fb, TASK_SPRITE_BUCKET, 0);
    do {
        JSL_AWAY(0xe901, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xe905, LIFE_SCENE_DONE);
    } while (Beq(cpu, 0xe908));
    LdaImm(cpu, 0xe90a, 3);
    JSL_AWAY(0xe90d, 0x80d2fe);   /* PaletteLoad */
    /* Forget which small machine touched the ball. */
    StzAbs(cpu, 0xe911, MINION_HIT_BALL);
    StzAbs(cpu, 0xe914, MINION_HIT_BALL_SECOND);
    return Rts(cpu, 0xe917);
    }
}

/* $87:E918: The ball has come to rest on the course: let it vanish as in a warp (task $3F). */
static RecompReturn BattleBallVanish(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(PlaySound(cpu, 0xe918, SOUND_BALL_VANISHES));
    LdaImm(cpu, 0xe91f, 0xa);
    JSL_AWAY(0xe922, 0x808fb6);   /* WaitFrames */
    /* The vanishing ball is a task; the ball's own sprite stays off. */
    LdaImm(cpu, 0xe926, TASK_WARP_VANISH);
    GUEST_CALL(JslGuest(cpu, 0xe929, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xe92d, TASK_WORD_H, 0);
    SetAbs(cpu, 0xe933, PLAYER_HIDDEN, 0xffff);
    do {
        SetAbs(cpu, 0xe939, ACTOR_POSE, 0xffff);
        StaAbs(cpu, 0xe93f, SPRITE_FRAME_B);
        JSL_AWAY(0xe942, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xe946, WARP_READY);
    } while (Beq(cpu, 0xe949));
    return Rts(cpu, 0xe94b);
    }
}

/* $87:E94C: Put the ball back on the tee, with all the places that are derived from it, and
 * let it appear as out of a warp (task $40). */
static RecompReturn BattleBallToTee(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The middle of the tee's cell, on its floor. */
    LdaAbs(cpu, 0xe94c, TEE_X);
    StaAbs(cpu, 0xe94f, SAVED_X);
    StaDp(cpu, 0xe952, 0x42);
    LdaAbs(cpu, 0xe954, TEE_Y);
    StaAbs(cpu, 0xe957, SAVED_Y);
    StaDp(cpu, 0xe95a, 0x46);
    SetAbs(cpu, 0xe95c, PLAYER_X_FRACTION, 0x8000);
    StaAbs(cpu, 0xe962, PLAYER_Y_FRACTION);
    StaDp(cpu, 0xe965, 0x40);
    StaDp(cpu, 0xe967, 0x44);
    LdaAbs(cpu, 0xe969, TEE_LEVEL);
    LdaWordTable(cpu, 0xe96c, ELEVATION_HEIGHTS);
    StaAbs(cpu, 0xe972, PLAYER_Z_FRACTION);
    StaDp(cpu, 0xe975, 0x48);
    LdaLongX(cpu, 0xe977, ELEVATION_WORDS);
    StaAbs(cpu, 0xe97b, PLAYER_Z_LEVEL);
    StaDp(cpu, 0xe97e, 0x4a);
    GUEST_CALL(JslGuest(cpu, 0xe980, 0x81a4c6));   /* KdcHleProjectPosition */
    /* Ball, shadow and camera get the same place on the screen. */
    LdaAbs(cpu, 0xe984, WORLD_X);
    StaAbs(cpu, 0xe987, BALL_COURSE_X);
    StaAbs(cpu, 0xe98a, 0xd982);
    StaAbs(cpu, 0xe98d, 0xd98e);
    StaAbs(cpu, 0xe990, BALL_SPRITE_X);
    StaAbs(cpu, 0xe993, SPRITE_X_B);
    LdaAbs(cpu, 0xe996, WORLD_Y);
    StaAbs(cpu, 0xe999, BALL_COURSE_Y);
    StaAbs(cpu, 0xe99c, 0xd98a);
    StaAbs(cpu, 0xe99f, 0xd992);
    LdaAbs(cpu, 0xe9a2, SCREEN_FLIP_HEIGHT);
    SubAbs(cpu, 0xe9a5, BALL_COURSE_Y);
    StaAbs(cpu, 0xe9a9, BALL_SPRITE_Y);
    StaAbs(cpu, 0xe9ac, SPRITE_Y_B);
    /* The fractions of that place. */
    LdaAbs(cpu, 0xe9af, 0x6a80);
    StaAbs(cpu, 0xe9b2, 0xd96e);
    StaAbs(cpu, 0xe9b5, 0xd97e);
    LdaAbs(cpu, 0xe9b8, 0x6a84);
    StaAbs(cpu, 0xe9bb, 0xd976);
    StaAbs(cpu, 0xe9be, 0xd986);
    for (unsigned i = 0; i < 4; ++i)
        StzAbs(cpu, (uint16_t)(0xe9c1 + 3 * i), (uint16_t)(0x38c2 + 2 * i));
    /* A task shows how it appears; then the ball itself is drawn again. */
    LdaImm(cpu, 0xe9cd, TASK_WARP_APPEAR);
    GUEST_CALL(JslGuest(cpu, 0xe9d0, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xe9d4, TASK_WORD_H, 0);
    GUEST_CALL(PlaySound(cpu, 0xe9da, SOUND_BALL_APPEARS));
    LdaImm(cpu, 0xe9e1, 0x10);
    JSL_AWAY(0xe9e4, 0x808fb6);   /* WaitFrames */
    StzAbs(cpu, 0xe9e8, PLAYER_HIDDEN);
    LdaAbs(cpu, 0xe9eb, SHADOW_SHAPE);
    StaAbs(cpu, 0xe9ee, SPRITE_FRAME_B);
    return Rts(cpu, 0xe9f1);
    }
}

/* $87:EEEE: Called in each step of the ball. If it is inside the boss, note the hit and its
 * force, end spin and shot, and put the ball back to the place before the step. Else carry
 * clear. Does nothing outside the battle. */
RecompReturn BattleBallHitsBoss(CpuState *cpu) {
    /* Only the battle's map uses the buckets of the boss. */
    LdaAbs(cpu, 0xeeee, TERRAIN_BUCKETS_ENABLED);
    if (Bne(cpu, 0xeef1)) goto at_eef8;
    for (;;) {
        StzAbs(cpu, 0xeef3, BOSS_HIT_IN_STEP);
        Clc(cpu, 0xeef6);
        return Rtl(cpu, 0xeef7);
    at_eef8:
        /* Is the ball inside, seen from above? */
        for (unsigned i = 0; i < 4; ++i) {
            LdaAbs(cpu, (uint16_t)(0xeef8 + 5 * i), (uint16_t)(X_FRACTION + 2 * i));
            StaDp(cpu, (uint16_t)(0xeefb + 5 * i), (uint16_t)(0x14 + 2 * i));
        }
        GUEST_CALL(JslBody(cpu, 0xef0c, 0x87, BattleInsideBoss));
        if (!Bcc(cpu, 0xef10)) {
            /* And below his top? */
            LdaAbs(cpu, 0xef12, BOSS_Z_FRACTION);
            AddLong(cpu, 0xef15, BOSS_HEIGHT_FRACTION);
            StaDp(cpu, 0xef1a, 0x30);
            LdaAbs(cpu, 0xef1c, BOSS_Z_LEVEL);
            AdcLong(cpu, 0xef1f, BOSS_HEIGHT);
            StaDp(cpu, 0xef23, 0x32);
            LdaAbs(cpu, 0xef25, Z_LEVEL);
            CmpDp(cpu, 0xef28, 0x32);
            if (!Bne(cpu, 0xef2a)) {
                LdaAbs(cpu, 0xef2c, Z_FRACTION);
                CmpDp(cpu, 0xef2f, 0x30);
            }
            if (Bcc(cpu, 0xef31)) break;
            JmpAbs(cpu, 0xef33);
        }
    }
    /* Height of the ball above the floor. */
    LdaAbs(cpu, 0xef36, Z_FRACTION);
    SubAbs(cpu, 0xef39, FLOOR_FRACTION);
    StaDp(cpu, 0xef3d, 0xb2);
    LdaAbs(cpu, 0xef3f, Z_LEVEL);
    SbcAbs(cpu, 0xef42, FLOOR_LEVEL);
    StaDp(cpu, 0xef45, 0xb4);
    /* Four steps of height: a ball on the ground does nothing, a high one takes six points. */
    LdxImm(cpu, 0xef47, 0);
    for (;;) {
        LdaDp(cpu, 0xef4a, 0xb4);
        CmpLongX(cpu, 0xef4c, 0x87ef8a);
        if (!Bne(cpu, 0xef50)) {
            LdaDp(cpu, 0xef52, 0xb2);
            CmpLongX(cpu, 0xef54, HIT_HEIGHTS);
        }
        if (Bcc(cpu, 0xef58)) break;
        for (unsigned i = 0; i < 4; ++i)
            Inx(cpu, (uint16_t)(0xef5a + i));
        Bra(cpu, 0xef5e);
    }
    Txa(cpu, 0xef60);
    LsrA(cpu, 0xef61);
    StaAbs(cpu, 0xef62, BOSS_HIT_FORCE);
    /* No more spin, in both players' copies of the state. */
    for (unsigned i = 0; i < 3; ++i) {
        StzAbs(cpu, (uint16_t)(0xef65 + 6 * i), (uint16_t)(SPINNING - 2 * i));
        StzAbs(cpu, (uint16_t)(0xef68 + 6 * i), (uint16_t)(SAVED_SPIN_ON - 4 * i));
    }
    /* Tell the boss's task, and end the step. */
    IncAbs(cpu, 0xef77, BOSS_HIT);
    IncAbs(cpu, 0xef7a, BOSS_HIT_IN_STEP);
    IncAbs(cpu, 0xef7d, SHOT_CUT_SHORT);
    GUEST_CALL(JslGuest(cpu, 0xef80, 0x818e60));   /* KdcHleBallHeadingUpdate */
    JmpLong(cpu, 0xef84, 0x82);
    return KdcHleObstaclePositionRestore(cpu);
}

/* $87:EF98: $14,$16 = X and $18,$1A = Y of a point. Carry set and A = 1 if it is inside the
 * box of the boss, seen from above. */
RecompReturn BattleInsideBoss(CpuState *cpu) {
    /* The front edge. */
    LdaAbs(cpu, 0xef98, BOSS_Y_FRACTION);
    SubLong(cpu, 0xef9b, BOSS_DEPTH_FRONT);
    StaDp(cpu, 0xefa0, 0x24);
    LdaAbs(cpu, 0xefa2, BOSS_Y_CELL);
    SbcImm(cpu, 0xefa5, 0);
    StaDp(cpu, 0xefa8, 0x26);
    LdaDp(cpu, 0xefaa, 0x1a);
    CmpDp(cpu, 0xefac, 0x26);
    if (!Bne(cpu, 0xefae)) {
        LdaDp(cpu, 0xefb0, 0x18);
        CmpDp(cpu, 0xefb2, 0x24);
    }
    if (!Bcc(cpu, 0xefb4)) {
        /* The back edge. */
        LdaAbs(cpu, 0xefb6, BOSS_Y_FRACTION);
        AddLong(cpu, 0xefb9, BOSS_DEPTH_BACK);
        StaDp(cpu, 0xefbe, 0x20);
        LdaAbs(cpu, 0xefc0, BOSS_Y_CELL);
        AdcImm(cpu, 0xefc3, 0);
        StaDp(cpu, 0xefc6, 0x22);
        LdaDp(cpu, 0xefc8, 0x1a);
        CmpDp(cpu, 0xefca, 0x22);
        if (!Bne(cpu, 0xefcc)) {
            LdaDp(cpu, 0xefce, 0x18);
            CmpDp(cpu, 0xefd0, 0x20);
        }
        if (!Bcs(cpu, 0xefd2)) {
            /* His left side. */
            LdaAbs(cpu, 0xefd4, BOSS_X_FRACTION);
            SubLong(cpu, 0xefd7, BOSS_HALF_WIDTH);
            StaDp(cpu, 0xefdc, 0x2c);
            LdaAbs(cpu, 0xefde, BOSS_X_CELL);
            SbcImm(cpu, 0xefe1, 0);
            StaDp(cpu, 0xefe4, 0x2e);
            LdaDp(cpu, 0xefe6, 0x16);
            CmpDp(cpu, 0xefe8, 0x2e);
            if (!Bne(cpu, 0xefea)) {
                LdaDp(cpu, 0xefec, 0x14);
                CmpDp(cpu, 0xefee, 0x2c);
            }
            if (!Bcs(cpu, 0xeff0)) {
                JmpAbs(cpu, 0xeff2);
            } else {
                /* His right side. */
                LdaAbs(cpu, 0xeff5, BOSS_X_FRACTION);
                AddLong(cpu, 0xeff8, BOSS_HALF_WIDTH);
                StaDp(cpu, 0xeffd, 0x28);
                LdaAbs(cpu, 0xefff, BOSS_X_CELL);
                AdcImm(cpu, 0xf002, 0);
                StaDp(cpu, 0xf005, 0x2a);
                LdaDp(cpu, 0xf007, 0x16);
                CmpDp(cpu, 0xf009, 0x2a);
                if (!Bne(cpu, 0xf00b)) {
                    LdaDp(cpu, 0xf00d, 0x14);
                    CmpDp(cpu, 0xf00f, 0x28);
                }
                if (!Bcc(cpu, 0xf011)) {
                    JmpAbs(cpu, 0xf013);
                } else {
                    /* Inside. */
                    LdaImm(cpu, 0xf016, 1);
                    Sec(cpu, 0xf019);
                    return Rtl(cpu, 0xf01a);
                }
            }
        }
    }
    LdaImm(cpu, 0xf01b, 0);
    Clc(cpu, 0xf01e);
    return Rtl(cpu, 0xf01f);
}

/* $87:F020: The scene after the victory: load it, run the tasks $E2 and $E3 while a
 * background scrolls, and fade out when $E3 has finished. */
static RecompReturn BattleVictoryScene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Everything off while it loads. */
    GUEST_CALL(JslBody(cpu, 0xf020, 0x80, SceneReset));
    JSL_AWAY(0xf024, 0x8084ba);   /* KdcHleBlankWaitLong */
    LdaImm(cpu, 0xf028, 0x12);
    GUEST_CALL(JslBody(cpu, 0xf02b, 0x80, DisplayLayoutLoad));
    LdaImm(cpu, 0xf02f, 0x91);
    LdxImm(cpu, 0xf032, 0xf829);
    JSL_AWAY(0xf035, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xf039, 0xf0d5));
    LdaImm(cpu, 0xf040, 0x94);
    LdxImm(cpu, 0xf043, 0x9ae4);
    JSL_AWAY(0xf046, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xf04a, 0xf0e6));
    LdaImm(cpu, 0xf051, 0x90);
    LdxImm(cpu, 0xf054, 0x8a80);
    JSL_AWAY(0xf057, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xf05b, 0xf0ef));
    LdaImm(cpu, 0xf062, 0x8e);
    LdxImm(cpu, 0xf065, 0xdd91);
    JSL_AWAY(0xf068, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xf06c, 0xf108));
    /* All colors at once. */
    LdaImm(cpu, 0xf073, 0x200);
    LdxImm(cpu, 0xf076, 0xad29);
    LdyImm(cpu, 0xf079, 0x400);
    Phb(cpu, 0xf07c);
    Mvn(cpu, 0xf07d, 0x94, 0x00);
    Plb(cpu, 0xf080);
    SetAbs(cpu, 0xf081, 0xa0, 3);
    /* Layers and color math of the light effect. */
    LdaImm(cpu, 0xf087, 0x214);
    StaLong(cpu, 0xf08a, TM);
    LdaImm(cpu, 0xf08e, 0x1402);
    StaLong(cpu, 0xf091, CGWSEL);
    StzAbs(cpu, 0xf095, VICTORY_SCROLL);
    /* The loser in the middle, then the burst. */
    GUEST_CALL(CreateTask(cpu, 0xf098, TASK_ENDING_LOSER));
    JSL_AWAY(0xf09f, 0x808fc2);   /* ScreenFadeIn */
    GUEST_CALL(CreateTask(cpu, 0xf0a3, TASK_ENDING_BURST));
    SetAbsY(cpu, 0xf0aa, TASK_WORD_B, 1);
    do {
        /* The background moves one pixel in 64 frames. */
        Phy(cpu, 0xf0b0);
        JSL_AWAY(0xf0b1, 0x808f5b);
        LdaImm(cpu, 0xf0b5, 0x400);
        AddAbs(cpu, 0xf0b8, VICTORY_SCROLL);
        StaAbs(cpu, 0xf0bc, VICTORY_SCROLL);
        if (!Bcc(cpu, 0xf0bf)) IncAbs(cpu, 0xf0c1, 0x8e);
        Ply(cpu, 0xf0c4);
        LdaAbsY(cpu, 0xf0c5, TASK_WORD_B);
    } while (Bne(cpu, 0xf0c8));
    JSL_AWAY(0xf0ca, 0x808fd8);   /* ScreenFadeOut */
    LdaImm(cpu, 0xf0ce, 0x3c);
    JmpLong(cpu, 0xf0d1, 0x80);
    return JumpAway(cpu, 0x808faa);
    }
}

const KdcRoutine kdc_final_battle_routines[] = {
    { 0x879236, 0, 0, BattleKirbyHopTask, RESUMES(0x9292, 0x92b7, 0x92ca, 0x92ef, 0x9302, 0x9327) },
    { 0x87932a, 3, 0, BattleKirbyHopUpdate, NULL },
    { 0x87e554, 2, 0, BattleLoad, RESUMES(0xe587, 0xe595, 0xe59c, 0xe5a3, 0xe5aa, 0xe5b7, 0xe5c8,
        0xe5f6, 0xe646, 0xe64d, 0xe65a) },
    { 0x87e68d, 2, 0, BattleStateStart, RESUMES(0xe6e3, 0xe718) },
    { 0x87e719, 2, 0, BattleEntrance, RESUMES(0xe71d, 0xe72a, 0xe73e, 0xe751, 0xe761) },
    { 0x87e767, 3, 0, BattleRun, RESUMES(0xe770, 0xe773, 0xe77f, 0xe783, 0xe78e, 0xe792, 0xe79f,
        0xe7d4, 0xe7e5, 0xe7f8, 0xe815, 0xe82e, 0xe83c, 0xe84d, 0xe855, 0xe85f, 0xe866, 0xe86a,
        0xe870, 0xe88e, 0xe8a4, 0xe8b3, 0xe8b7, 0xe8bb) },
    { 0x87e8c4, 2, 0, BattleLifeLost, NULL },
    { 0x87e8ce, 2, 0, BattleBallLost, RESUMES(0xe8d5, 0xe905, 0xe911) },
    { 0x87e918, 2, 0, BattleBallVanish, RESUMES(0xe926, 0xe946) },
    { 0x87e94c, 2, 0, BattleBallToTee, RESUMES(0xe9e8) },
    { 0x87eeee, 3, 0, BattleBallHitsBoss, NULL },
    { 0x87ef98, 3, 0, BattleInsideBoss, NULL },
    { 0x87f020, 3, 0, BattleVictoryScene, RESUMES(0xf028, 0xf039, 0xf04a, 0xf05b, 0xf06c, 0xf0a3,
        0xf0b5, 0xf0ce) },
};
const unsigned kdc_final_battle_routine_count =
    sizeof(kdc_final_battle_routines) / sizeof(kdc_final_battle_routines[0]);
