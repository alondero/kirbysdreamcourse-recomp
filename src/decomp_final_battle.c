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
#include "decomp_player_state.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"
#include "flow_points.h"

enum {
    /* Memory and tables. */
    INSIDE_X = 0x14, INSIDE_Y = 0x18,       /* point for BattleInsideBoss: fraction and cell */
    POINT_X = 0x40, POINT_Y = 0x44, POINT_Z = 0x48,     /* point to project, likewise */
    DP_LAYOUT = 0xc0, FRAME_COUNTER = 0x4e, BG3_SCROLL_X = 0x8e, PALETTES_CHANGED = 0xa0,
    NEVER_READ = 0xd83e,                    /* cleared before a hole too; no code reads it */
    TEE_COURSE_X = 0xed0d, TEE_COURSE_Y = 0xed0f, BOSS_HIT_IN_STEP = 0xed45,
    VICTORY_SCROLL = 0xed59,                /* fraction of BG3_SCROLL_X */
    BOSS_HEIGHT_FRACTION = 0x87eeea, BOSS_HEIGHT = 0x87eeec, HIT_HEIGHTS = 0x87ef88,

    /* Values. */
    LEAST_LIVES = 2, POSE_HIDDEN = 3, FLOOR_BOSS = 0xd, BATTLE_STRENGTH = 0x18,
    TASK_WARP_VANISH = 0x3f, TASK_WARP_APPEAR = 0x40, TASK_READY_SIGN = 0x68,
    SOUND_BALL_VANISHES = 0x76, SOUND_BALL_APPEARS = 0x77, SONG_BATTLE_LOST = 0x8f,
    SONG_BATTLE_WON = 0x9d, BATTLE_MAP = 0xb8, TASK_LAST_BREATH = 0xbe,
    TASK_BATTLE_DISPLAY = 0xde, TASK_BATTLE_ENTRANCE = 0xdf, TASK_BATTLE_KIRBY_HOP = 0xe1,
    TASK_ENDING_LOSER = 0xe2, TASK_ENDING_BURST = 0xe3, CONTEXT_MENU = 0x16d9,
    BALL_SCRIPT_START = 0x9ad8, ALL_COLORS = 0x200,
    VOLUME_BACK_TO_FULL = 0xfaff,           /* target $FF, step -6: full at once */

    /* Compressed pictures. BATTLE_PICTURES also holds the parts of the machine. */
    MAP_SPRITES_STREAM = 0x8edd91, BATTLE_PICTURES_STREAM = 0x8fa9b9,
    VICTORY_TILEMAPS_STREAM = 0x908a80, VICTORY_TILES_STREAM = 0x91f829,
    SKY_TILEMAP_STREAM = 0x93de9f, SKY_TILES_STREAM = 0x949ae4,
    SKY_TILES = 0x0800, BATTLE_PICTURES = 0xac00,       /* places in $7F for two of them */
    SKY_COLORS = 0xd770, VICTORY_COLORS = 0xad29,       /* in banks $98 and $94 */

    /* Upload lists in bank $87. */
    BATTLE_PICTURES_UPLOADS = 0xe662, SKY_TILES_UPLOAD = 0xe67b, SKY_TILEMAP_UPLOAD = 0xe684,
    VICTORY_TILES_UPLOADS = 0xf0d5, VICTORY_SKY_UPLOAD = 0xf0e6, VICTORY_TILEMAPS_UPLOADS = 0xf0ef,
    VICTORY_SPRITES_UPLOAD = 0xf108,

    /* Work words of the tasks that this scene waits for or starts. */
    BOSS_SIGNAL = TASK_WORD_B,              /* src/decomp_battle_boss.c */
    LAST_BREATH_MOTION = TASK_WORD_B,       /* src/decomp_last_breath_and_bubbles.c */
};

#define STREAM_PLACE(stream) ((uint16_t)(stream))
#define STREAM_BANK(stream) ((uint16_t)((uint32_t)(stream) >> 16))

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
    StaAbsY(cpu, 0x9246, TASK_SCREEN_X);
    LdaAbs(cpu, 0x9249, COURSE_PIXEL_HEIGHT);
    SubAbs(cpu, 0x924c, TEE_COURSE_Y);
    DecA(cpu, 0x9250);
    DecA(cpu, 0x9251);
    StaAbsY(cpu, 0x9252, TASK_SCREEN_Y);
    SetTaskUpdate(cpu, 0x9255, AT(BattleKirbyHopUpdate));
    for (;;) {
        /* On the ground for 16 frames. */
        LdaImm(cpu, 0x9261, 1);
        LdxImm(cpu, 0x9264, 0);
        LdyImm(cpu, 0x9267, 0xe);
        GUEST_CALL(JslBody(cpu, 0x926a, KirbyPictureShow));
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
        GUEST_CALL(JslBody(cpu, 0x929b, KirbyPictureShow));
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
        GUEST_CALL(JslBody(cpu, 0x92d3, KirbyPictureShow));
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
        GUEST_CALL(JslBody(cpu, 0x930b, KirbyPictureShow));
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
    GUEST_CALL(JslGuest(cpu, 0x932a, AT(KdcHleSpritePositionUpdate)));
    LdaAbsY(cpu, 0x932e, TASK_LAYOUTS);
    StaDp(cpu, 0x9331, DP_LAYOUT);
    LdxAbsY(cpu, 0x9333, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x9336, TASK_SCREEN_Y);
    Tay(cpu, 0x9339);
    LdaImm(cpu, 0x933a, 0);
    return JmlBody(cpu, 0x933d, KdcHleSpriteSubmitWorld);
}

/* $87:E554: One player, map $B8. Load the map, graphics, colors and the sky, find the boss's
 * place on the map (floor kind $0D) and put him there. */
static RecompReturn BattleLoad(CpuState *cpu) {
    enum { FOUND_COLUMN = 0xbc, FOUND_ROW = 0xbe };
    GUEST_RESUMABLE {
    SetAbs(cpu, 0xe554, FINAL_BATTLE, 1);
    StzAbs(cpu, 0xe55a, TWO_PLAYER);
    StzAbs(cpu, 0xe55d, TURN);
    StzAbs(cpu, 0xe560, TURN_PLAYER);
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
    JSL_AWAY(0xe583, AT(KdcFlowMapSelected));
    LdaImm(cpu, 0xe587, 0);
    GUEST_CALL(JslBody(cpu, 0xe58a, DisplayLayoutLoad));
    LdaImm(cpu, 0xe58e, 0);
    JSL_AWAY(0xe591, AT(ReloadScenery));
    LdaImm(cpu, 0xe595, 0);
    JSL_AWAY(0xe598, AT(GraphicsLoad));
    LdaImm(cpu, 0xe59c, 0);
    JSL_AWAY(0xe59f, AT(PaletteLoad));
    LdaImm(cpu, 0xe5a3, 0x1d);
    JSL_AWAY(0xe5a6, AT(PaletteLoad));
    /* The sky of the course map, without its panel. */
    LdaImm(cpu, 0xe5aa, STREAM_BANK(SKY_TILES_STREAM));
    LdxImm(cpu, 0xe5ad, STREAM_PLACE(SKY_TILES_STREAM));
    LdyImm(cpu, 0xe5b0, SKY_TILES);
    JSL_AWAY(0xe5b3, AT(GraphicsDecodeTo));
    GUEST_CALL(QueueUpload(cpu, 0xe5b7, SKY_TILES_UPLOAD));
    LdaImm(cpu, 0xe5be, STREAM_BANK(SKY_TILEMAP_STREAM));
    LdxImm(cpu, 0xe5c1, STREAM_PLACE(SKY_TILEMAP_STREAM));
    JSL_AWAY(0xe5c4, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xe5c8, SKY_TILEMAP_UPLOAD));
    GUEST_CALL(JslBody(cpu, 0xe5cf, SkyScrollTableStart));
    /* The colors of the sky. */
    GUEST_CALL(CopyPalette(cpu, 0xe5d3, 0x40, SKY_COLORS, 0));
    GUEST_CALL(JslBody(cpu, 0xe5e0, WindowsForTitle));
    GUEST_CALL(JslBody(cpu, 0xe5e4, ColorMathForCourse));
    /* Window settings for the sprites and for color math. */
    Sep(cpu, 0xe5e8, 0x20);
    LdaImm(cpu, 0xe5ea, 0xaa);
    StaLong(cpu, 0xe5ec, WOBJSEL);
    Rep(cpu, 0xe5f0, 0x20);
    JSL_AWAY(0xe5f2, AT(KdcFlowLoadMapGraphics));
    /* A cell with a floor kind of its own marks where the boss stands. */
    LdaImm(cpu, 0xe5f6, FLOOR_BOSS);
    GUEST_CALL(JslBody(cpu, 0xe5f9, FindFloorKind));
    Pha(cpu, 0xe5fd);
    LdaDp(cpu, 0xe5fe, FOUND_COLUMN);
    StaAbs(cpu, 0xe600, BOSS_X_CELL);
    StaDp(cpu, 0xe603, POINT_X + 2);
    LdaDp(cpu, 0xe605, FOUND_ROW);
    StaAbs(cpu, 0xe607, BOSS_Y_CELL);
    StaDp(cpu, 0xe60a, POINT_Y + 2);
    SetAbs(cpu, 0xe60c, BOSS_X_FRACTION, 0x8000);
    StaAbs(cpu, 0xe612, BOSS_Y_FRACTION);
    StaDp(cpu, 0xe615, POINT_X);
    StaDp(cpu, 0xe617, POINT_Y);
    /* One level above that floor. */
    Pla(cpu, 0xe619);
    IncA(cpu, 0xe61a);
    LdaWordTable(cpu, 0xe61b, ELEVATION_FRACTIONS);
    StaAbs(cpu, 0xe621, BOSS_Z_FRACTION);
    StaDp(cpu, 0xe624, POINT_Z);
    LdaLongX(cpu, 0xe626, ELEVATION_LEVELS);
    StaAbs(cpu, 0xe62a, BOSS_Z_LEVEL);
    StaDp(cpu, 0xe62d, POINT_Z + 2);
    /* Where that is on the screen. */
    GUEST_CALL(JslGuest(cpu, 0xe62f, AT(KdcHleProjectPosition)));
    LdaAbs(cpu, 0xe633, WORLD_X);
    StaAbs(cpu, 0xe636, BOSS_SCREEN_X);
    LdaAbs(cpu, 0xe639, WORLD_Y);
    StaAbs(cpu, 0xe63c, BOSS_SCREEN_Y);
    /* Graphics and colors of the battle. */
    LdaImm(cpu, 0xe63f, 0x1c);
    JSL_AWAY(0xe642, AT(PaletteLoad));
    LdaImm(cpu, 0xe646, 0x16);
    JSL_AWAY(0xe649, AT(GraphicsLoad));
    LdaImm(cpu, 0xe64d, STREAM_BANK(BATTLE_PICTURES_STREAM));
    LdxImm(cpu, 0xe650, STREAM_PLACE(BATTLE_PICTURES_STREAM));
    LdyImm(cpu, 0xe653, BATTLE_PICTURES);
    JSL_AWAY(0xe656, AT(GraphicsDecodeTo));
    GUEST_CALL(QueueUpload(cpu, 0xe65a, BATTLE_PICTURES_UPLOADS));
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
    GUEST_CALL(JslBody(cpu, 0xe6cc, HoleBallsPlace));
    SetAbs(cpu, 0xe6d0, PLAYER_AIM, 0xffff);
    StzAbs(cpu, 0xe6d6, SHOT_STARTED);
    StzAbs(cpu, 0xe6d9, NEVER_READ);
    StzAbs(cpu, 0xe6dc, FRAME_COUNTER);
    JSL_AWAY(0xe6df, AT(KdcHleFrameWaitLong));
    /* Remember where the ball starts; the camera begins there. */
    LdaAbs(cpu, 0xe6e3, PLAYER_VIEW_X);
    StaAbs(cpu, 0xe6e6, TEE_COURSE_X);
    SubImm(cpu, 0xe6e9, 0x80);
    StaAbs(cpu, 0xe6ed, CAMERA_X);
    LdaAbs(cpu, 0xe6f0, PLAYER_VIEW_Y);
    StaAbs(cpu, 0xe6f3, TEE_COURSE_Y);
    AddImm(cpu, 0xe6f6, 0x70);
    StaAbs(cpu, 0xe6fa, CAMERA_Y);
    GUEST_CALL(JslGuest(cpu, 0xe6fd, AT(KdcHleTilemapDrawAll)));
    /* Start the script that poses the ball. */
    SetAbs(cpu, 0xe701, PLAYER_POSE, 0);
    LdaImm(cpu, 0xe707, BALL_SCRIPT_START);
    GUEST_CALL(JslGuest(cpu, 0xe70a, AT(KdcHleScriptStart)));
    StxAbs(cpu, 0xe70e, BALL_SCRIPT);
    LdaImm(cpu, 0xe711, 1);
    /* Decode the pictures of the machine only. */
    JSL_AWAY(0xe714, AT(BattleBossGraphicsDecode));
    return Rts(cpu, 0xe718);
    }
}

/* $87:E719: Open the scene, show the ready sign (task $68), move the camera to the boss, and
 * wait until he has made his entrance (task $DF). */
static RecompReturn BattleEntrance(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xe719, AT(HoleOpen));
    SetAbsX(cpu, 0xe71d, PLAYER_POSE, 0);
    LdaImm(cpu, 0xe723, 6);
    JSL_AWAY(0xe726, AT(GraphicsLoad));
    /* The ready sign says when it has finished. */
    StzAbs(cpu, 0xe72a, READY_SIGN_DONE);
    LdxImm(cpu, 0xe72d, 8);
    LdyImm(cpu, 0xe730, 0);
    LdaImm(cpu, 0xe733, TASK_READY_SIGN);
    GUEST_CALL(JslGuest(cpu, 0xe736, AT(KdcHleTaskCreateScreen)));
    do {
        JSL_AWAY(0xe73a, AT(WaitForFrame));
        LdaAbs(cpu, 0xe73e, READY_SIGN_DONE);
    } while (Beq(cpu, 0xe741));
    do {
        /* Over to the boss. */
        LdaAbs(cpu, 0xe743, BOSS_SCREEN_X);
        LdxAbs(cpu, 0xe746, BOSS_SCREEN_Y);
        GUEST_CALL(JslGuest(cpu, 0xe749, AT(KdcHleCameraEase)));
        JSL_AWAY(0xe74d, AT(WaitForFrame));
        LdaAbs(cpu, 0xe751, CAMERA_ARRIVED);
    } while (Beq(cpu, 0xe754));
    /* His entrance; BOSS_READY ends it. */
    GUEST_CALL(CreateTask(cpu, 0xe756, TASK_BATTLE_ENTRANCE));
    do {
        JSL_AWAY(0xe75d, AT(WaitForFrame));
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
    JSR_AWAY(0xe76d, AT(BattleLoad));
    JSR_AWAY(0xe770, AT(BattleStateStart));
    SetAbs(cpu, 0xe773, RESET_ALLOWED, 1);
    StzAbs(cpu, 0xe779, SPRITES_HELD);
    JSR_AWAY(0xe77c, AT(BattleEntrance));
    for (;;) {
        /* A new shot. Everything can move on while the player aims. */
        JSL_AWAY(0xe77f, AT(HoleOpen));
        GUEST_CALL(JslBody(cpu, 0xe783, TurnPrepare));
        StzAbs(cpu, 0xe787, SHOT_OVER);
        do {
            /* Aim. Carry set: the aim was ended by the boss or a small machine. */
            JSL_AWAY(0xe78a, AT(TurnAimOpen));
            JSL_AWAY(0xe78e, AT(BossTurn));
            if (!Bcc(cpu, 0xe792)) {
                JmpAbs(cpu, 0xe794);
                goto ball_lost_before_shot;
            }
            GUEST_CALL(JslGuest(cpu, 0xe797, AT(KdcHleAimShotStart)));
            do {
                /* The power of the shot. This too can be cut short. */
                JSL_AWAY(0xe79b, AT(WaitForFrame));
                LdaAbs(cpu, 0xe79f, MINION_HIT_BALL);
                OraAbs(cpu, 0xe7a2, MINION_HIT_BALL_SECOND);
                OraAbs(cpu, 0xe7a5, BOSS_WON);
                if (!Beq(cpu, 0xe7a8)) {
                    /* Remove what belongs to the shot. */
                    SetAbs(cpu, 0xe7aa, VOLUME_FADE_TARGET, VOLUME_BACK_TO_FULL);
                    LdyAbs(cpu, 0xe7b0, SHOT_TASK);
                    GUEST_CALL(JslGuest(cpu, 0xe7b3, AT(KdcHleTaskFree)));
                    GUEST_CALL(JslGuest(cpu, 0xe7b7, AT(KdcHleAimShotTasksRemove)));
                    JmpAbs(cpu, 0xe7bb);
                    goto ball_lost_before_shot;
                }
                LdyAbs(cpu, 0xe7be, SHOT_TASK);
                /* Zero: still choosing; negative: back to the aim. */
                LdaAbsY(cpu, 0xe7c1, TASK_SIGNAL);
            } while (Beq(cpu, 0xe7c4));
        } while (Bmi(cpu, 0xe7c6));
        /* Shoot, and wait for the end of the shot. */
        GUEST_CALL(JslBody(cpu, 0xe7c8, ReturnPointsSave));
        GUEST_CALL(JslBody(cpu, 0xe7cc, ShotBallPrepare));
        JSL_AWAY(0xe7d0, AT(ShotRun));
        StzAbs(cpu, 0xe7d4, SHOT_STARTED);
        IncAbs(cpu, 0xe7d7, SHOT_OVER);
        /* Still on the course: no life lost. */
        LdaAbs(cpu, 0xe7da, PLAYER_FELL_OUT);
        AndImm(cpu, 0xe7dd, 1);
        if (!Bne(cpu, 0xe7e0)) {
            JSR_AWAY(0xe7e2, AT(BattleBallVanish));
            LdaAbs(cpu, 0xe7e5, BOSS_WON);
            if (!Beq(cpu, 0xe7e8)) {
                JmpAbs(cpu, 0xe7ea);
                break;
            }
            /* The boss has no strength left. */
            LdaAbs(cpu, 0xe7ed, BOSS_STRENGTH);
            if (!Bne(cpu, 0xe7f0)) {
                JmpAbs(cpu, 0xe7f2);
                goto victory;
            }
            JSR_AWAY(0xe7f5, AT(BattleBallToTee));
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
        GUEST_CALL(JslBody(cpu, 0xe806, ReturnPointsLoad));
        LdaAbs(cpu, 0xe80a, BOSS_WON);
        if (!Beq(cpu, 0xe80d)) {
            JmpAbs(cpu, 0xe80f);
            break;
        }
        JSR_AWAY(0xe812, AT(BattleBallToTee));
        JmpAbs(cpu, 0xe815);
        continue;
    ball_lost_before_shot:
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
        JSR_AWAY(0xe82b, AT(BattleBallLost));
        GUEST_CALL(JsrBody(cpu, 0xe82e, BattleLifeLost));
        LdaAbs(cpu, 0xe831, BOSS_WON);
        if (!Beq(cpu, 0xe834)) {
            JmpAbs(cpu, 0xe836);
            break;
        }
        JSR_AWAY(0xe839, AT(BattleBallToTee));
        JmpAbs(cpu, 0xe83c);
    }
    do {
        /* Defeat. Back to the tee, where Kirby gives up. */
        LdaAbs(cpu, 0xe83f, TEE_COURSE_X);
        LdxAbs(cpu, 0xe842, TEE_COURSE_Y);
        GUEST_CALL(JslGuest(cpu, 0xe845, AT(KdcHleCameraEase)));
        JSL_AWAY(0xe849, AT(WaitForFrame));
        LdaAbs(cpu, 0xe84d, CAMERA_ARRIVED);
    } while (Beq(cpu, 0xe850));
    JSR_AWAY(0xe852, AT(BattleBallToTee));
    GUEST_CALL(PlayMusic(cpu, 0xe855, SONG_BATTLE_LOST));
    JSR_AWAY(0xe85c, AT(BattleBallLost));
    /* Two seconds, then fade out. The caller goes on with the end of the game. */
    LdaImm(cpu, 0xe85f, 0x78);
    JSL_AWAY(0xe862, AT(WaitFrames));
    JSL_AWAY(0xe866, AT(CourseFadeOut));
    JmpAbs(cpu, 0xe86a);
    return Rtl(cpu, 0xe8c3);
victory:
    /* Victory. Kirby hops, the camera moves to the boss. */
    JSR_AWAY(0xe86d, AT(BattleBallToTee));
    GUEST_CALL(CreateTask(cpu, 0xe870, TASK_BATTLE_KIRBY_HOP));
    do {
        LdaAbs(cpu, 0xe877, COURSE_PIXEL_HEIGHT);
        SubAbs(cpu, 0xe87a, BOSS_SCREEN_Y);
        AddImm(cpu, 0xe87e, 0x20);
        Tax(cpu, 0xe882);
        LdaAbs(cpu, 0xe883, BOSS_SCREEN_X);
        GUEST_CALL(JslGuest(cpu, 0xe886, AT(KdcHleCameraEase)));
        JSL_AWAY(0xe88a, AT(WaitForFrame));
        LdaAbs(cpu, 0xe88e, CAMERA_ARRIVED);
    } while (Beq(cpu, 0xe891));
    /* Let the boss's task play its last scene. */
    LdxAbs(cpu, 0xe893, BOSS_TASK);
    IncAbsX(cpu, 0xe896, BOSS_SIGNAL);
    GUEST_CALL(PlayMusic(cpu, 0xe899, SONG_BATTLE_WON));
    do {
        /* It counts the word up once more when Dedede is gone. */
        JSL_AWAY(0xe8a0, AT(WaitForFrame));
        LdyAbs(cpu, 0xe8a4, BOSS_TASK);
        LdaAbsY(cpu, 0xe8a7, BOSS_SIGNAL);
        CmpImm(cpu, 0xe8aa, 1);
    } while (Beq(cpu, 0xe8ad));
    /* The ending. The last screen never returns; the jump behind it would go to the menu. */
    JSL_AWAY(0xe8af, AT(CourseFadeOut));
    JSL_AWAY(0xe8b3, AT(BattleVictoryScene));
    JSL_AWAY(0xe8b7, AT(LastScreenShow));
    LdaImm(cpu, 0xe8bb, CONTEXT_MENU);
    Tax(cpu, 0xe8be);
    return JmlTo(cpu, 0xe8bf, AT(KdcHleContextRestore));
    }
}

/* $87:E8C4: One life less, not below zero. */
static RecompReturn BattleLifeLost(CpuState *cpu) {
    KDC_FLOW_POINT(cpu, 0xe8c4);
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
    JSL_AWAY(0xe8d1, AT(PaletteLoad));
    SetAbs(cpu, 0xe8d5, PLAYER_POSE, POSE_HIDDEN);
    StzAbs(cpu, 0xe8db, LIFE_SCENE_DONE);
    SetAbs(cpu, 0xe8de, ACTOR_POSE, 0xffff);
    StaAbs(cpu, 0xe8e4, SPRITE_FRAME_B);
    LdyAbs(cpu, 0xe8e7, BALL_SPRITE_Y);
    LdxAbs(cpu, 0xe8ea, BALL_SPRITE_X);
    LdaImm(cpu, 0xe8ed, TASK_LAST_BREATH);
    GUEST_CALL(JslGuest(cpu, 0xe8f0, AT(KdcHleTaskCreateWorld)));
    Tyx(cpu, 0xe8f4);
    StzAbsX(cpu, 0xe8f5, TASK_CLONE_NUMBER);
    StzAbsX(cpu, 0xe8f8, LAST_BREATH_MOTION);
    /* In front of everything; the scene sets LIFE_SCENE_DONE. */
    SetAbsY(cpu, 0xe8fb, TASK_SPRITE_BUCKET, 0);
    do {
        JSL_AWAY(0xe901, AT(WaitForFrame));
        LdaAbs(cpu, 0xe905, LIFE_SCENE_DONE);
    } while (Beq(cpu, 0xe908));
    LdaImm(cpu, 0xe90a, 3);
    JSL_AWAY(0xe90d, AT(PaletteLoad));
    /* Forget which small machine touched the ball. */
    StzAbs(cpu, 0xe911, MINION_HIT_BALL);
    StzAbs(cpu, 0xe914, MINION_HIT_BALL_SECOND);
    return Rts(cpu, 0xe917);
    }
}

/* $87:E918: The ball has come to rest on the course: let it vanish as in a warp (task
 * $3F). */
static RecompReturn BattleBallVanish(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(PlaySound(cpu, 0xe918, SOUND_BALL_VANISHES));
    LdaImm(cpu, 0xe91f, 0xa);
    JSL_AWAY(0xe922, AT(WaitFrames));
    /* The vanishing ball is a task; the ball's own sprite stays off. */
    LdaImm(cpu, 0xe926, TASK_WARP_VANISH);
    GUEST_CALL(JslGuest(cpu, 0xe929, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xe92d, TASK_PLAYER, 0);
    SetAbs(cpu, 0xe933, PLAYER_HIDDEN, 0xffff);
    do {
        SetAbs(cpu, 0xe939, ACTOR_POSE, 0xffff);
        StaAbs(cpu, 0xe93f, SPRITE_FRAME_B);
        JSL_AWAY(0xe942, AT(WaitForFrame));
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
    StaAbs(cpu, 0xe94f, PLAYER_X_CELL);
    StaDp(cpu, 0xe952, POINT_X + 2);
    LdaAbs(cpu, 0xe954, TEE_Y);
    StaAbs(cpu, 0xe957, PLAYER_Y_CELL);
    StaDp(cpu, 0xe95a, POINT_Y + 2);
    SetAbs(cpu, 0xe95c, PLAYER_X_FRACTION, 0x8000);
    StaAbs(cpu, 0xe962, PLAYER_Y_FRACTION);
    StaDp(cpu, 0xe965, POINT_X);
    StaDp(cpu, 0xe967, POINT_Y);
    LdaAbs(cpu, 0xe969, TEE_LEVEL);
    LdaWordTable(cpu, 0xe96c, ELEVATION_FRACTIONS);
    StaAbs(cpu, 0xe972, PLAYER_Z_FRACTION);
    StaDp(cpu, 0xe975, POINT_Z);
    LdaLongX(cpu, 0xe977, ELEVATION_LEVELS);
    StaAbs(cpu, 0xe97b, PLAYER_Z_LEVEL);
    StaDp(cpu, 0xe97e, POINT_Z + 2);
    GUEST_CALL(JslGuest(cpu, 0xe980, AT(KdcHleProjectPosition)));
    /* Ball, shadow and camera get the same place on the screen. */
    LdaAbs(cpu, 0xe984, WORLD_X);
    StaAbs(cpu, 0xe987, PLAYER_VIEW_X);
    StaAbs(cpu, 0xe98a, PLAYER_OLD_VIEW_X);
    StaAbs(cpu, 0xe98d, SHADOW_X);
    StaAbs(cpu, 0xe990, BALL_SPRITE_X);
    StaAbs(cpu, 0xe993, SPRITE_X_B);
    LdaAbs(cpu, 0xe996, WORLD_Y);
    StaAbs(cpu, 0xe999, PLAYER_VIEW_Y);
    StaAbs(cpu, 0xe99c, PLAYER_OLD_VIEW_Y);
    StaAbs(cpu, 0xe99f, SHADOW_Y);
    LdaAbs(cpu, 0xe9a2, COURSE_PIXEL_HEIGHT);
    SubAbs(cpu, 0xe9a5, PLAYER_VIEW_Y);
    StaAbs(cpu, 0xe9a9, BALL_SPRITE_Y);
    StaAbs(cpu, 0xe9ac, SPRITE_Y_B);
    /* The fractions of that place. */
    LdaAbs(cpu, 0xe9af, WORLD_X_FRACTION);
    StaAbs(cpu, 0xe9b2, PLAYER_VIEW_X_FRACTION);
    StaAbs(cpu, 0xe9b5, PLAYER_OLD_VIEW_X_FRACTION);
    LdaAbs(cpu, 0xe9b8, WORLD_Y_FRACTION);
    StaAbs(cpu, 0xe9bb, PLAYER_VIEW_Y_FRACTION);
    StaAbs(cpu, 0xe9be, PLAYER_OLD_VIEW_Y_FRACTION);
    for (unsigned i = 0; i < 4; ++i)
        StzAbs(cpu, (uint16_t)(0xe9c1 + 3 * i), (uint16_t)(CAMERA_TRAIL_X + 2 * i));
    /* A task shows how it appears; then the ball itself is drawn again. */
    LdaImm(cpu, 0xe9cd, TASK_WARP_APPEAR);
    GUEST_CALL(JslGuest(cpu, 0xe9d0, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xe9d4, TASK_PLAYER, 0);
    GUEST_CALL(PlaySound(cpu, 0xe9da, SOUND_BALL_APPEARS));
    LdaImm(cpu, 0xe9e1, 0x10);
    JSL_AWAY(0xe9e4, AT(WaitFrames));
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
    enum { BOSS_TOP = 0x30, ABOVE_FLOOR = 0xb2 };
    /* Only the battle's map uses the buckets of the boss. */
    LdaAbs(cpu, 0xeeee, FINAL_BATTLE);
    if (Bne(cpu, 0xeef1)) goto test_place;
    for (;;) {
        StzAbs(cpu, 0xeef3, BOSS_HIT_IN_STEP);
        Clc(cpu, 0xeef6);
        return Rtl(cpu, 0xeef7);
    test_place:
        /* Is the ball inside, seen from above? */
        for (unsigned i = 0; i < 4; ++i) {
            LdaAbs(cpu, (uint16_t)(0xeef8 + 5 * i), (uint16_t)(X_FRACTION + 2 * i));
            StaDp(cpu, (uint16_t)(0xeefb + 5 * i), (uint16_t)(INSIDE_X + 2 * i));
        }
        GUEST_CALL(JslBody(cpu, 0xef0c, BattleInsideBoss));
        if (!Bcc(cpu, 0xef10)) {
            /* And below his top? */
            LdaAbs(cpu, 0xef12, BOSS_Z_FRACTION);
            AddLong(cpu, 0xef15, BOSS_HEIGHT_FRACTION);
            StaDp(cpu, 0xef1a, BOSS_TOP);
            LdaAbs(cpu, 0xef1c, BOSS_Z_LEVEL);
            AdcLong(cpu, 0xef1f, BOSS_HEIGHT);
            StaDp(cpu, 0xef23, BOSS_TOP + 2);
            LdaAbs(cpu, 0xef25, Z_LEVEL);
            CmpDp(cpu, 0xef28, BOSS_TOP + 2);
            if (!Bne(cpu, 0xef2a)) {
                LdaAbs(cpu, 0xef2c, Z_FRACTION);
                CmpDp(cpu, 0xef2f, BOSS_TOP);
            }
            if (Bcc(cpu, 0xef31)) break;
            JmpAbs(cpu, 0xef33);
        }
    }
    /* Height of the ball above the floor. */
    LdaAbs(cpu, 0xef36, Z_FRACTION);
    SubAbs(cpu, 0xef39, FLOOR_FRACTION);
    StaDp(cpu, 0xef3d, ABOVE_FLOOR);
    LdaAbs(cpu, 0xef3f, Z_LEVEL);
    SbcAbs(cpu, 0xef42, FLOOR_LEVEL);
    StaDp(cpu, 0xef45, ABOVE_FLOOR + 2);
    /* Four steps of height: a ball on the ground does nothing, a high one takes six points. */
    LdxImm(cpu, 0xef47, 0);
    for (;;) {
        LdaDp(cpu, 0xef4a, ABOVE_FLOOR + 2);
        CmpLongX(cpu, 0xef4c, HIT_HEIGHTS + 2);
        if (!Bne(cpu, 0xef50)) {
            LdaDp(cpu, 0xef52, ABOVE_FLOOR);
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
        StzAbs(cpu, (uint16_t)(0xef68 + 6 * i), (uint16_t)(PLAYER_SPINNING - 4 * i));
    }
    /* Tell the boss's task, and end the step. */
    IncAbs(cpu, 0xef77, BOSS_HIT);
    IncAbs(cpu, 0xef7a, BOSS_HIT_IN_STEP);
    IncAbs(cpu, 0xef7d, SHOT_CUT_SHORT);
    GUEST_CALL(JslGuest(cpu, 0xef80, AT(KdcHleBallHeadingUpdate)));
    return JmlBody(cpu, 0xef84, KdcHleObstaclePositionRestore);
}

/* $87:EF98: INSIDE_X and INSIDE_Y = a point. Carry set and A = 1 if it is inside the
 * box of the boss, seen from above. */
RecompReturn BattleInsideBoss(CpuState *cpu) {
    enum { BACK_EDGE = 0x20, FRONT_EDGE = 0x24, RIGHT_EDGE = 0x28, LEFT_EDGE = 0x2c };
    /* The front edge. */
    LdaAbs(cpu, 0xef98, BOSS_Y_FRACTION);
    SubLong(cpu, 0xef9b, BOSS_DEPTH_FRONT);
    StaDp(cpu, 0xefa0, FRONT_EDGE);
    LdaAbs(cpu, 0xefa2, BOSS_Y_CELL);
    SbcImm(cpu, 0xefa5, 0);
    StaDp(cpu, 0xefa8, FRONT_EDGE + 2);
    LdaDp(cpu, 0xefaa, INSIDE_Y + 2);
    CmpDp(cpu, 0xefac, FRONT_EDGE + 2);
    if (!Bne(cpu, 0xefae)) {
        LdaDp(cpu, 0xefb0, INSIDE_Y);
        CmpDp(cpu, 0xefb2, FRONT_EDGE);
    }
    if (!Bcc(cpu, 0xefb4)) {
        /* The back edge. */
        LdaAbs(cpu, 0xefb6, BOSS_Y_FRACTION);
        AddLong(cpu, 0xefb9, BOSS_DEPTH_BACK);
        StaDp(cpu, 0xefbe, BACK_EDGE);
        LdaAbs(cpu, 0xefc0, BOSS_Y_CELL);
        AdcImm(cpu, 0xefc3, 0);
        StaDp(cpu, 0xefc6, BACK_EDGE + 2);
        LdaDp(cpu, 0xefc8, INSIDE_Y + 2);
        CmpDp(cpu, 0xefca, BACK_EDGE + 2);
        if (!Bne(cpu, 0xefcc)) {
            LdaDp(cpu, 0xefce, INSIDE_Y);
            CmpDp(cpu, 0xefd0, BACK_EDGE);
        }
        if (!Bcs(cpu, 0xefd2)) {
            /* His left side. */
            LdaAbs(cpu, 0xefd4, BOSS_X_FRACTION);
            SubLong(cpu, 0xefd7, BOSS_HALF_WIDTH);
            StaDp(cpu, 0xefdc, LEFT_EDGE);
            LdaAbs(cpu, 0xefde, BOSS_X_CELL);
            SbcImm(cpu, 0xefe1, 0);
            StaDp(cpu, 0xefe4, LEFT_EDGE + 2);
            LdaDp(cpu, 0xefe6, INSIDE_X + 2);
            CmpDp(cpu, 0xefe8, LEFT_EDGE + 2);
            if (!Bne(cpu, 0xefea)) {
                LdaDp(cpu, 0xefec, INSIDE_X);
                CmpDp(cpu, 0xefee, LEFT_EDGE);
            }
            if (!Bcs(cpu, 0xeff0)) {
                JmpAbs(cpu, 0xeff2);
            } else {
                /* His right side. */
                LdaAbs(cpu, 0xeff5, BOSS_X_FRACTION);
                AddLong(cpu, 0xeff8, BOSS_HALF_WIDTH);
                StaDp(cpu, 0xeffd, RIGHT_EDGE);
                LdaAbs(cpu, 0xefff, BOSS_X_CELL);
                AdcImm(cpu, 0xf002, 0);
                StaDp(cpu, 0xf005, RIGHT_EDGE + 2);
                LdaDp(cpu, 0xf007, INSIDE_X + 2);
                CmpDp(cpu, 0xf009, RIGHT_EDGE + 2);
                if (!Bne(cpu, 0xf00b)) {
                    LdaDp(cpu, 0xf00d, INSIDE_X);
                    CmpDp(cpu, 0xf00f, RIGHT_EDGE);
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
    GUEST_CALL(JslBody(cpu, 0xf020, SceneReset));
    JSL_AWAY(0xf024, AT(KdcHleBlankWaitLong));
    LdaImm(cpu, 0xf028, 0x12);
    GUEST_CALL(JslBody(cpu, 0xf02b, DisplayLayoutLoad));
    LdaImm(cpu, 0xf02f, STREAM_BANK(VICTORY_TILES_STREAM));
    LdxImm(cpu, 0xf032, STREAM_PLACE(VICTORY_TILES_STREAM));
    JSL_AWAY(0xf035, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xf039, VICTORY_TILES_UPLOADS));
    LdaImm(cpu, 0xf040, STREAM_BANK(SKY_TILES_STREAM));
    LdxImm(cpu, 0xf043, STREAM_PLACE(SKY_TILES_STREAM));
    JSL_AWAY(0xf046, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xf04a, VICTORY_SKY_UPLOAD));
    LdaImm(cpu, 0xf051, STREAM_BANK(VICTORY_TILEMAPS_STREAM));
    LdxImm(cpu, 0xf054, STREAM_PLACE(VICTORY_TILEMAPS_STREAM));
    JSL_AWAY(0xf057, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xf05b, VICTORY_TILEMAPS_UPLOADS));
    LdaImm(cpu, 0xf062, STREAM_BANK(MAP_SPRITES_STREAM));
    LdxImm(cpu, 0xf065, STREAM_PLACE(MAP_SPRITES_STREAM));
    JSL_AWAY(0xf068, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xf06c, VICTORY_SPRITES_UPLOAD));
    /* All colors at once. */
    LdaImm(cpu, 0xf073, ALL_COLORS);
    LdxImm(cpu, 0xf076, VICTORY_COLORS);
    LdyImm(cpu, 0xf079, PALETTE);
    Phb(cpu, 0xf07c);
    Mvn(cpu, 0xf07d, 0x94, 0x00);
    Plb(cpu, 0xf080);
    SetAbs(cpu, 0xf081, PALETTES_CHANGED, 3);
    /* Layers and color math of the light effect. */
    LdaImm(cpu, 0xf087, 0x214);
    StaLong(cpu, 0xf08a, TM);
    LdaImm(cpu, 0xf08e, 0x1402);
    StaLong(cpu, 0xf091, CGWSEL);
    StzAbs(cpu, 0xf095, VICTORY_SCROLL);
    /* The loser in the middle, then the burst. */
    GUEST_CALL(CreateTask(cpu, 0xf098, TASK_ENDING_LOSER));
    JSL_AWAY(0xf09f, AT(ScreenFadeIn));
    GUEST_CALL(CreateTask(cpu, 0xf0a3, TASK_ENDING_BURST));
    SetAbsY(cpu, 0xf0aa, TASK_SIGNAL, 1);
    do {
        /* The background moves one pixel in 64 frames. */
        Phy(cpu, 0xf0b0);
        JSL_AWAY(0xf0b1, AT(KdcFlowFrameStep));
        LdaImm(cpu, 0xf0b5, 0x400);
        AddAbs(cpu, 0xf0b8, VICTORY_SCROLL);
        StaAbs(cpu, 0xf0bc, VICTORY_SCROLL);
        if (!Bcc(cpu, 0xf0bf)) IncAbs(cpu, 0xf0c1, BG3_SCROLL_X);
        Ply(cpu, 0xf0c4);
        LdaAbsY(cpu, 0xf0c5, TASK_SIGNAL);
    } while (Bne(cpu, 0xf0c8));
    JSL_AWAY(0xf0ca, AT(ScreenFadeOut));
    LdaImm(cpu, 0xf0ce, 0x3c);
    return JmlTo(cpu, 0xf0d1, AT(MenuWaitFrames));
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
