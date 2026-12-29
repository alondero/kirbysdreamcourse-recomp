/* What happens before a hole and before each turn, $80:C025-$80:C958.
 *
 * A new game and a new course reset the players. HoleSetup then clears the state of a hole
 * and loads its floor, HoleGraphicsLoad its pictures, HoleBallsPlace puts the balls on the
 * tee, HoleObjectsBuild makes foes, spinners and switches, and HoleViewOpen starts the music
 * and the camera. The caller in src/decomp_game_flow.c runs them in this order.
 *
 * At the start of a turn, TurnStart first deals with what happened to the ball of the
 * player: it brings back a ball that fell off the course, frees one that was hit, and makes
 * a player without energy miss a turn. TurnPrepare then clears the last shot, sets the
 * ordinary physics and aims at the cup.
 *
 * docs/hole-flow.md. */
#include "decomp_course_scenes.h"
#include "decomp_player_state.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    DISPLAY_SHADOW = 0x7d,
    SCENERY_TASK = 0x4e1a,
    START_LIVES = 0xd7f8,
    GRAVITY = 0xda38,
    BALL_SCRIPTS = 0x80c451,
    SHADOW_SCRIPTS = 0x80c455, BALL_STOP_SPEED = 0x80dd01,
    BALL_FRICTION = 0x80dd0d, BALL_BOUNCE_SPEED = 0x80dd0f, BALL_BOUNCE_HEIGHT = 0x80dd11,
    BALL_WALL_RESTITUTION = 0x80dd13, BALL_WALL_RESTITUTION_Z = 0x80dd15,
    ENERGY_REFILL_COUNT = 0x80dd5c, EFFECT_ENDS_WITH_TURN = 0x80defd,

    /* Priority of the sprites in the layouts of objects, 0 to 3; foe stars have their own. */
    FRAME_FLAGS = 0x6942,                        /* twelve words: images queued this frame */

    /* Direct page. */
    PLACED_PLAYER = 0x02,

    /* Values. */
    START_LIVES_SHOWN = 2, NOBODY = 2, CAMERA_LOCKED = 2, PALETTE_BALL_ONE = 3, TIRED_BELOW = 3,
    SOLO_ENERGY = 4, PALETTE_BALL_TWO = 4, POSE_STANCE = 4, VERSUS_ENERGY = 6, MIDDLE_SPIN = 6,
    LAST_HOLE = 7, POSE_WAITING = 9, POSE_KNOCKED_OUT = 0xa, PALETTE_AIMING = 0xb,
    POSE_TIRED = 0xb, FIRST_REACTION = 0xc, RUN_OVER = 0xe, FROZEN = 0x10,
    TASK_KNOCKED_OUT_MARK = 0x14, REACTIONS_END = 0x16, LAYERS_OF_COURSE = 0x17,
    TASK_FLAT_BALL_POPS_UP = 0x17, REFILL_FRAMES = 0x1e, LAST_ENERGY_FRAMES = 0x24,
    POSE_THAWING = 0x2d, TIRED_FRAMES = 0x50, MOST_SHOTS_PLUS_ONE = 0x64, TASK_COURSE_GLOW = 0x6f,
    TASK_VENT_GLOW = 0x79, TASK_SCENERY = 0x7e, FALL_STARTS = 0xf0, KNOCKED_OUT_FRAMES = 0xf0,
    CELL_MIDDLE = 0x8000, NOT_ON_COURSE = 0x8000, FELL_OUT_BITS = 0x8001,
    BALL_SCRIPT_START = 0x9ad8, BALL_SCRIPT_START_PLAYER_2 = 0xb98a, NONE = 0xffff,
};

static RecompReturn BallActorsCreate(CpuState *cpu);
static RecompReturn BallPlaceOnTee(CpuState *cpu);
static RecompReturn BallPhysicsDefault(CpuState *cpu);
static RecompReturn TurnStartTired(CpuState *cpu);
static RecompReturn BallPlaceLoad(CpuState *cpu);
static RecompReturn AimAtCup(CpuState *cpu);

/* $80:C025: Free all tasks, picture scripts, actors and sprites, before a new screen is
 * built. */
RecompReturn SceneReset(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xc025, TasksReset));
    GUEST_CALL(JslGuest(cpu, 0xc029, AT(KdcHleScriptClearAll)));
    GUEST_CALL(JslBody(cpu, 0xc02d, ActorsReset));
    GUEST_CALL(JslBody(cpu, 0xc031, SpritesClear));
    return Rtl(cpu, 0xc035);
}

/* $80:C036: Reset everything of a game: turn, course, hole, three lives (the counter shows
 * 2), energy, abilities and matches won. MATCH_LEAD becomes 2, nobody. */
RecompReturn GameStateReset(CpuState *cpu) {
    /* Player 1 is on turn, player 2 waits. First course, first hole. */
    StzAbs(cpu, 0xc036, TURN);
    StzAbs(cpu, 0xc039, TURN_PLAYER);
    SetAbs(cpu, 0xc03c, WAITING_INDEX, 1);
    AslA(cpu, 0xc042);
    StaAbs(cpu, 0xc043, WAITING_PLAYER);
    for (unsigned i = 0; i < 4; ++i)
        StzAbs(cpu, (uint16_t)(0xc046 + 3 * i), (uint16_t)(COURSE + 2 * i));
    /* The counter of lives shows the ones left after this one. */
    StzAbs(cpu, 0xc052, INTRO_RUNNING);
    SetAbs(cpu, 0xc055, LIVES, START_LIVES_SHOWN);
    StaAbs(cpu, 0xc05b, START_LIVES);
    StaAbs(cpu, 0xc05e, 0xd7f6);
    /* One player starts with 4 energy; of two, player 1 has 4 and player 2 has 6. */
    LdaImm(cpu, 0xc061, SOLO_ENERGY);
    LdxAbs(cpu, 0xc064, TWO_PLAYER);
    if (!Beq(cpu, 0xc067)) {
        SetAbs(cpu, 0xc069, PLAYER_2_ENERGY, VERSUS_ENERGY);
        StzAbs(cpu, 0xc06f, RETURN_ABILITY_PLAYER_2);
        StzAbs(cpu, 0xc072, PLAYER_2_ABILITY);
    }
    StaAbs(cpu, 0xc075, PLAYER_ENERGY);
    StzAbs(cpu, 0xc078, RETURN_ABILITY);
    StzAbs(cpu, 0xc07b, PLAYER_ABILITY);
    /* No match won yet, and nobody leads. */
    for (unsigned i = 0; i < 6; ++i)
        StzAbs(cpu, (uint16_t)(0xc07e + 3 * i), (uint16_t)(MATCH_WINS + 2 * i));
    SetAbs(cpu, 0xc090, MATCH_LEAD, NOBODY);
    AslA(cpu, 0xc096);
    StaAbs(cpu, 0xc097, MATCH_LEAD_WORD);
    SetAbs(cpu, 0xc09a, 0xece1, 0xffff);
    return Rtl(cpu, 0xc0a0);
}

/* $80:C0A1: Give the players back their lives, energy and no ability. The course loop does
 * this when it comes back to the course selection. */
RecompReturn PlayersRestock(CpuState *cpu) {
    LdaAbs(cpu, 0xc0a1, START_LIVES);
    StaAbs(cpu, 0xc0a4, LIVES);
    LdaImm(cpu, 0xc0a7, SOLO_ENERGY);
    LdxAbs(cpu, 0xc0aa, TWO_PLAYER);
    if (!Beq(cpu, 0xc0ad)) {
        SetAbs(cpu, 0xc0af, PLAYER_2_ENERGY, VERSUS_ENERGY);
        StzAbs(cpu, 0xc0b5, RETURN_ABILITY_PLAYER_2);
        StzAbs(cpu, 0xc0b8, PLAYER_2_ABILITY);
    }
    StaAbs(cpu, 0xc0bb, PLAYER_ENERGY);
    StzAbs(cpu, 0xc0be, RETURN_ABILITY);
    StzAbs(cpu, 0xc0c1, PLAYER_ABILITY);
    return Rtl(cpu, 0xc0c4);
}

/* $80:C0C5: Reset what belongs to a course: hole 0, all scores, energy and abilities. Two
 * players keep their old star totals in OLD_TOTAL_SCORE, for HoleOrderChoose; one player has
 * at least the lives that show as 2. */
RecompReturn CourseStateReset(CpuState *cpu) {
    /* The first hole of the course, player 1's turn. */
    LdaAbs(cpu, 0xc0c5, COURSE);
    AslA(cpu, 0xc0c8);
    StaAbs(cpu, 0xc0c9, COURSE_WORD);
    StzAbs(cpu, 0xc0cc, HOLE);
    StzAbs(cpu, 0xc0cf, HOLE_WORD);
    StzAbs(cpu, 0xc0d2, INTRO_RUNNING);
    StzAbs(cpu, 0xc0d5, TURN);
    StzAbs(cpu, 0xc0d8, TURN_PLAYER);
    /* Clear the scores of all eight holes for both players. */
    LdxImm(cpu, 0xc0db, 0xe);
    LdaImm(cpu, 0xc0de, 0);
    do {
        StaAbsX(cpu, 0xc0e1, SCORES);
        StaAbsX(cpu, 0xc0e4, SCORES_PLAYER_2);
        Dex(cpu, 0xc0e7);
        Dex(cpu, 0xc0e8);
    } while (Bpl(cpu, 0xc0e9));
    LdaAbs(cpu, 0xc0eb, TWO_PLAYER);
    if (!Bne(cpu, 0xc0ee)) {
        /* One player: at least the lives of a new game. */
        StzAbs(cpu, 0xc0f0, OLD_TOTAL_SCORE);
        StzAbs(cpu, 0xc0f3, OLD_TOTAL_SCORE_PLAYER_2);
        LdaAbs(cpu, 0xc0f6, LIVES);
        CmpImm(cpu, 0xc0f9, START_LIVES_SHOWN);
        if (!Bcs(cpu, 0xc0fc)) SetAbs(cpu, 0xc0fe, LIVES, START_LIVES_SHOWN);
        LdaImm(cpu, 0xc104, SOLO_ENERGY);
        JmpAbs(cpu, 0xc107);
    } else {
        /* Two players: the stars so far decide who begins the first hole. */
        LdaAbs(cpu, 0xc10a, TOTAL_SCORE);
        StaAbs(cpu, 0xc10d, OLD_TOTAL_SCORE);
        LdaAbs(cpu, 0xc110, TOTAL_SCORE_PLAYER_2);
        StaAbs(cpu, 0xc113, OLD_TOTAL_SCORE_PLAYER_2);
        SetAbs(cpu, 0xc116, PLAYER_2_ENERGY, VERSUS_ENERGY);
        StzAbs(cpu, 0xc11c, TOTAL_SCORE_PLAYER_2);
        StzAbs(cpu, 0xc11f, RETURN_ABILITY_PLAYER_2);
    }
    StaAbs(cpu, 0xc122, PLAYER_ENERGY);
    StzAbs(cpu, 0xc125, TOTAL_SCORE);
    StzAbs(cpu, 0xc128, RETURN_ABILITY);
    return Rtl(cpu, 0xc12b);
}

/* $80:C12C: Choose who plays first on this hole and set the turn. One player: player 1. Two
 * players: the winner of the last hole if anybody won stars, else the choice stays. Goes on
 * in TurnSetFirst. */
RecompReturn HoleOrderChoose(CpuState *cpu) {
    LdaAbs(cpu, 0xc12c, TWO_PLAYER);
    if (!Bne(cpu, 0xc12f)) {
        StzAbs(cpu, 0xc131, FIRST_PLAYER);
        Bra(cpu, 0xc134);
    } else {
        LdaAbs(cpu, 0xc136, OLD_TOTAL_SCORE);
        OraAbs(cpu, 0xc139, OLD_TOTAL_SCORE_PLAYER_2);
        if (!Beq(cpu, 0xc13c)) {
            LdaAbs(cpu, 0xc13e, HOLE_WINNER);
            StaAbs(cpu, 0xc141, FIRST_PLAYER);
        }
    }
    StzAbs(cpu, 0xc144, OLD_TOTAL_SCORE);
    StzAbs(cpu, 0xc147, OLD_TOTAL_SCORE_PLAYER_2);
    return TurnSetFirst(cpu);
}

/* $80:C14A: Set the turn and its three copies from FIRST_PLAYER. */
RecompReturn TurnSetFirst(CpuState *cpu) {
    LdaAbs(cpu, 0xc14a, FIRST_PLAYER);
    StaAbs(cpu, 0xc14d, TURN);
    AslA(cpu, 0xc150);
    StaAbs(cpu, 0xc151, TURN_PLAYER);
    EorImm(cpu, 0xc154, 2);
    StaAbs(cpu, 0xc157, WAITING_PLAYER);
    LsrA(cpu, 0xc15a);
    StaAbs(cpu, 0xc15b, WAITING_INDEX);
    return Rtl(cpu, 0xc15e);
}

/* $80:C15F: Work out the number of the map, note that this is no final battle, and go on in
 * HoleStateReset through $80:C168, which other scenes also enter. */
static RecompReturn HoleSetup(CpuState *cpu) {
    Rep(cpu, 0xc15f, 0x20);
    GUEST_CALL(JslBody(cpu, 0xc161, ComputeMapNumber));
    StzAbs(cpu, 0xc165, FINAL_BATTLE);
    return JumpAway(cpu, AT(KdcFlowMapSelected));
}

/* $80:C16E: Empty the scene, put all state of a hole to its start values and load the floor:
 * collision, tee and the limits for looking around. */
static RecompReturn HoleStateReset(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Free everything of the last scene. */
    GUEST_CALL(JslBody(cpu, 0xc16e, SceneReset));
    LdaImm(cpu, 0xc172, 0);
    GUEST_CALL(JslBody(cpu, 0xc175, DisplayLayoutLoad));
    /* Numbers of players, objects and tasks: none yet. */
    SetAbs(cpu, 0xc179, PLAYER_LOFT, NONE);
    StaAbs(cpu, 0xc17f, PLAYER_LOFT + PLAYER_2);
    StaAbs(cpu, 0xc182, CUP_SCENE_TASK);
    StaAbs(cpu, 0xc185, LAST_FOE_OBJECT);
    StaAbs(cpu, 0xc188, LAST_FOE_TASK);
    StaAbs(cpu, 0xc18b, CUP_OPEN);
    StaAbs(cpu, 0xc18e, IMPACT_STAR_REPEATS);
    StaAbs(cpu, 0xc191, HOLE_WINNER);
    StaAbs(cpu, 0xc194, NO_ENERGY_MARK);
    StaAbs(cpu, 0xc197, NO_ENERGY_MARK + PLAYER_2);
    StaAbs(cpu, 0xc19a, DISSOLVE_SLOT);
    StaAbs(cpu, 0xc19d, DISSOLVE_SLOT + 2);
    StaAbs(cpu, 0xc1a0, OVERLAY_SIDE);
    StaAbs(cpu, 0xc1a3, OVERLAY_SIDE + PLAYER_2);
    /* Nobody is knocked out. */
    for (unsigned i = 0; i < 4; ++i)
        StzAbs(cpu, (uint16_t)(0xc1a6 + 3 * i), (uint16_t)(OUT_OF_ACTION + 2 * i));
    StzAbs(cpu, 0xc1b2, STATUS_SHOWN);
    LdaAbs(cpu, 0xc1b5, TWO_PLAYER);
    if (!Beq(cpu, 0xc1b8)) {
        /* Two players: whoever ran out of energy gets 4 for the new hole. */
        LdxImm(cpu, 0xc1ba, SOLO_ENERGY);
        LdaAbs(cpu, 0xc1bd, PLAYER_ENERGY);
        if (!Bne(cpu, 0xc1c0)) StxAbs(cpu, 0xc1c2, PLAYER_ENERGY);
        LdaAbs(cpu, 0xc1c5, PLAYER_2_ENERGY);
        if (!Bne(cpu, 0xc1c8)) StxAbs(cpu, 0xc1ca, PLAYER_2_ENERGY);
    }
    /* Both balls lie still, before their first shot, and are not on the course yet. */
    SetAbs(cpu, 0xc1cd, PLAYER_STOPPED, 1);
    StaAbs(cpu, 0xc1d3, PLAYER_2_STOPPED);
    StzAbs(cpu, 0xc1d6, IN_COURSE_SELECT);
    SetAbs(cpu, 0xc1d9, PLAYER_SHOT_NUMBER, 1);
    StaAbs(cpu, 0xc1df, PLAYER_SHOT_NUMBER + PLAYER_2);
    SetAbs(cpu, 0xc1e2, PLAYER_FELL_OUT, NOT_ON_COURSE);
    StaAbs(cpu, 0xc1e8, PLAYER_2_FELL_OUT);
    /* Nothing is in the cup. */
    StzAbs(cpu, 0xc1eb, PLAYER_SINKING);
    StzAbs(cpu, 0xc1ee, PLAYER_2_SINKING);
    StzAbs(cpu, 0xc1f1, PLAYER_CUP_DEPTH);
    StzAbs(cpu, 0xc1f4, PLAYER_CUP_DEPTH + PLAYER_2);
    StzAbs(cpu, 0xc1f7, CUP_DEPTH);
    StzAbs(cpu, 0xc1fa, SINKING);
    StzAbs(cpu, 0xc1fd, START_X);
    StzAbs(cpu, 0xc200, START_Y);
    StzAbs(cpu, 0xc203, SINK_FRACTION);
    StzAbs(cpu, 0xc206, SINK_LEVEL);
    StzAbs(cpu, 0xc209, SHOT_COUNT);
    StzAbs(cpu, 0xc20c, RESULT_CARDS);
    StzAbs(cpu, 0xc20f, PLAYER_IN_WATER);
    StzAbs(cpu, 0xc212, PLAYER_2_IN_WATER);
    /* The sound driver forgets its song and effects, so that the next song starts afresh. */
    StzAbs(cpu, 0xc215, CURRENT_SONG);
    StzAbs(cpu, 0xc218, LAST_SOUND);
    LdxImm(cpu, 0xc21b, 4);
    do {
        StzAbsX(cpu, 0xc21e, CHANNEL_PRIORITY);
        Dex(cpu, 0xc221);
        Dex(cpu, 0xc222);
    } while (Bpl(cpu, 0xc223));
    /* A ball that falls off the course does it for the first time. */
    SetAbs(cpu, 0xc225, FALL_TIME, FALL_STARTS);
    StaAbs(cpu, 0xc22b, FALL_TIME + PLAYER_2);
    /* Abilities come back as they were at the return point. */
    LdaAbs(cpu, 0xc22e, RETURN_ABILITY);
    StaAbs(cpu, 0xc231, PLAYER_ABILITY);
    LdaAbs(cpu, 0xc234, RETURN_ABILITY_PLAYER_2);
    StaAbs(cpu, 0xc237, PLAYER_2_ABILITY);
    /* No misses, effects, reactions or ice. */
    StzAbs(cpu, 0xc23a, PLAYER_MISSES);
    StzAbs(cpu, 0xc23d, PLAYER_MISSES + PLAYER_2);
    StzAbs(cpu, 0xc240, PLAYER_EFFECT);
    StzAbs(cpu, 0xc243, PLAYER_EFFECT + PLAYER_2);
    StzAbs(cpu, 0xc246, PLAYER_REACTION);
    StzAbs(cpu, 0xc249, PLAYER_2_REACTION);
    StzAbs(cpu, 0xc24c, IN_ICE_BLOCK);
    StzAbs(cpu, 0xc24f, IN_ICE_BLOCK + PLAYER_2);
    /* Floors that move or act on a ball are at rest. */
    StzAbs(cpu, 0xc252, MOVING_FLOOR);
    StzAbs(cpu, 0xc255, PLAYER_VENT_EFFECT);
    StzAbs(cpu, 0xc258, PLAYER_VENT_EFFECT + PLAYER_2);
    StzAbs(cpu, 0xc25b, PLAYER_SKY_SWITCH);
    StzAbs(cpu, 0xc25e, PLAYER_SKY_SWITCH + PLAYER_2);
    StzAbs(cpu, 0xc261, LAST_SKY);
    StzAbs(cpu, 0xc264, PLAYER_ON_WARP);
    StzAbs(cpu, 0xc267, PLAYER_ON_WARP + PLAYER_2);
    StzAbs(cpu, 0xc26a, WARPING);
    SetAbs(cpu, 0xc26d, PAUSED_TASKS_TOP, 0xfffe);
    StaAbs(cpu, 0xc273, GOAL_STAR_TASK);
    StzAbs(cpu, 0xc276, WATER_FROZEN);
    StzAbs(cpu, 0xc279, STAR_COLORS_SWAPPED);
    SetAbs(cpu, 0xc27c, FOE_STAR_PRIORITY, 3);
    StzAbs(cpu, 0xc282, STARS_CHANGED_HANDS);
    StzAbs(cpu, 0xc285, PLAYER_HIDDEN);
    StzAbs(cpu, 0xc288, PLAYER_HIDDEN + PLAYER_2);
    StzAbs(cpu, 0xc28b, WHISPY_COUNT);
    StzAbs(cpu, 0xc28e, PLAYER_IN_VENT);
    StzAbs(cpu, 0xc291, PLAYER_2_IN_VENT);
    /* No stars taken on this hole. */
    for (unsigned i = 0; i < 4; ++i)
        StzAbs(cpu, (uint16_t)(0xc294 + 3 * i), (uint16_t)(PLAYER_STARS + 2 * i));
    StzAbs(cpu, 0xc2a0, SHOT_HOLD);
    StzAbs(cpu, 0xc2a3, ROULETTE_RUNNING);
    SetAbs(cpu, 0xc2a6, LAYOUT_PRIORITY, 3);
    StzAbs(cpu, 0xc2ac, INTRO_RUNNING);
    StzAbs(cpu, 0xc2af, READY_SIGN_DONE);
    SetAbs(cpu, 0xc2b2, PLAYER_OCCLUSION, 3);
    StaAbs(cpu, 0xc2b8, OTHER_PLAYER_OCCLUSION);
    StzAbs(cpu, 0xc2bb, PLAYER_BEHIND_TERRAIN);
    StzAbs(cpu, 0xc2be, PLAYER_BEHIND_TERRAIN + PLAYER_2);
    /* Load the floor, find the tee, and limit the view to the course. */
    JSL_AWAY(0xc2c1, AT(KdcHleCourseCollisionLoad));
    GUEST_CALL(JslGuest(cpu, 0xc2c5, AT(KdcHleFloorFindTee)));
    GUEST_CALL(JslGuest(cpu, 0xc2c9, AT(KdcHleAimLookLimits)));
    StzAbs(cpu, 0xc2cd, SCENE_HOLD_B);
    return FrameFlagsClear(cpu);
    }
}

/* $80:C2D0: Clear the twelve words of FRAME_FLAGS, which hold for one frame. Every
 * frame step ends with this. */
RecompReturn FrameFlagsClear(CpuState *cpu) {
    for (unsigned i = 0; i < 12; ++i)
        StzAbs(cpu, (uint16_t)(0xc2d0 + 3 * i), (uint16_t)(FRAME_FLAGS + 2 * i));
    return Rtl(cpu, 0xc2f4);
}

/* $80:C2F5: Set ON_LAST_HOLE to 1 on the eighth hole of the course, else 0. */
RecompReturn LastHoleCheck(CpuState *cpu) {
    StzAbs(cpu, 0xc2f5, ON_LAST_HOLE);
    LdaAbs(cpu, 0xc2f8, HOLE);
    CmpImm(cpu, 0xc2fb, LAST_HOLE);
    if (!Bne(cpu, 0xc2fe)) SetAbs(cpu, 0xc300, ON_LAST_HOLE, 1);
    return Rtl(cpu, 0xc306);
}

/* $80:C307: Load all pictures of a hole: layout, course tiles, sprites, colors, scenery,
 * status windows, color math and the map of the floor. */
static RecompReturn HoleGraphicsLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Set 0 of everything is that of a course; the scenery depends on the course number. */
    LdaImm(cpu, 0xc307, 0);
    GUEST_CALL(JslBody(cpu, 0xc30a, DisplayLayoutLoad));
    LdaImm(cpu, 0xc30e, 0);
    JSL_AWAY(0xc311, AT(ReloadScenery));
    LdaImm(cpu, 0xc315, 0);
    JSL_AWAY(0xc318, AT(GraphicsLoad));
    LdaImm(cpu, 0xc31c, 0);
    JSL_AWAY(0xc31f, AT(PaletteLoad));
    JSL_AWAY(0xc323, AT(CourseSceneryLoad));
    LdaImm(cpu, 0xc327, 0);
    JSL_AWAY(0xc32a, AT(WindowGraphicsLoad));
    LdaImm(cpu, 0xc32e, 1);
    JSL_AWAY(0xc331, AT(WindowGraphicsLoad));
    /* Color math for the scenery, then the picture of the floor. */
    GUEST_CALL(JslBody(cpu, 0xc335, WindowsForCourse));
    GUEST_CALL(JslBody(cpu, 0xc339, ColorMathForCourse));
    JSL_AWAY(0xc33d, AT(KdcFlowLoadMapGraphics));
    return Rtl(cpu, 0xc341);
    }
}

/* $80:C342: Put the ball of each player on the tee, with its sprite and its shadow. */
RecompReturn HoleBallsPlace(CpuState *cpu) {
    StzDp(cpu, 0xc342, PLACED_PLAYER);
    /* Player 1, or the only one. */
    GUEST_CALL(JsrBody(cpu, 0xc344, BallPlaceOnTee));
    GUEST_CALL(JsrBody(cpu, 0xc347, BallActorsCreate));
    /* Player 2 starts from the same tee. */
    LdaAbs(cpu, 0xc34a, TWO_PLAYER);
    if (!Beq(cpu, 0xc34d)) {
        SetDp(cpu, 0xc34f, PLACED_PLAYER, 2);
        GUEST_CALL(JsrBody(cpu, 0xc354, BallPlaceOnTee));
        GUEST_CALL(JsrBody(cpu, 0xc357, BallActorsCreate));
    }
    return Rtl(cpu, 0xc35a);
}

/* $80:C35B: PLACED_PLAYER = word offset of a player. Create the actors of the ball, in the
 * slot of that number, and of its shadow, four slots on. Both start hidden. */
static RecompReturn BallActorsCreate(CpuState *cpu) {
    enum { VIEW_X = 0x04, SCREEN_Y = 0x06, SCRIPT = 0x08 };
    /* The ball goes to the slot with the player's number. The script gets the number as its
     * first variable. */
    LdyDp(cpu, 0xc35b, PLACED_PLAYER);
    StyAbs(cpu, 0xc35d, ACTOR_NEW_VARIABLE_A);
    StyAbs(cpu, 0xc360, ACTOR_SLOT_FIRST);
    Tya(cpu, 0xc363);
    IncA(cpu, 0xc364);
    IncA(cpu, 0xc365);
    StaAbs(cpu, 0xc366, ACTOR_SLOT_LIMIT);
    /* Drawing order, script and place of the ball. */
    LdaAbsY(cpu, 0xc369, PLAYER_PRIORITY);
    StaAbs(cpu, 0xc36c, ACTOR_NEW_BUCKET);
    Tyx(cpu, 0xc36f);
    LdaLongX(cpu, 0xc370, BALL_SCRIPTS);
    StaDp(cpu, 0xc374, SCRIPT);
    LdxAbsY(cpu, 0xc376, PLAYER_VIEW_X);
    StxDp(cpu, 0xc379, VIEW_X);
    LdaAbs(cpu, 0xc37b, COURSE_PIXEL_HEIGHT);
    SubAbsY(cpu, 0xc37e, PLAYER_VIEW_Y);
    Tay(cpu, 0xc382);
    StyDp(cpu, 0xc383, SCREEN_Y);
    /* Create it, hidden. */
    LdaDp(cpu, 0xc385, SCRIPT);
    GUEST_CALL(JslBody(cpu, 0xc387, ActorCreate));
    Tax(cpu, 0xc38b);
    LdyDp(cpu, 0xc38c, PLACED_PLAYER);
    SetAbsY(cpu, 0xc38e, PLAYER_LAYER, NONE);
    StaAbsX(cpu, 0xc394, ACTOR_POSE);
    /* The shadow has the slot four on, and the same place. */
    LdaDp(cpu, 0xc397, PLACED_PLAYER);
    AddImm(cpu, 0xc399, 4);
    StaAbs(cpu, 0xc39d, ACTOR_SLOT_FIRST);
    IncA(cpu, 0xc3a0);
    IncA(cpu, 0xc3a1);
    StaAbs(cpu, 0xc3a2, ACTOR_SLOT_LIMIT);
    LdxDp(cpu, 0xc3a5, PLACED_PLAYER);
    LdaLongX(cpu, 0xc3a7, SHADOW_SCRIPTS);
    LdxDp(cpu, 0xc3ab, VIEW_X);
    LdyDp(cpu, 0xc3ad, SCREEN_Y);
    GUEST_CALL(JslBody(cpu, 0xc3af, ActorCreate));
    Tax(cpu, 0xc3b3);
    /* Hidden as well. */
    LdyDp(cpu, 0xc3b4, PLACED_PLAYER);
    SetAbsY(cpu, 0xc3b6, SHADOW_SHAPE, NONE);
    StaAbsX(cpu, 0xc3bc, ACTOR_POSE);
    /* Keep the place of the tee in the picture. */
    LdaDp(cpu, 0xc3bf, VIEW_X);
    StaAbs(cpu, 0xc3c1, TEE_PICTURE_X);
    LdaDp(cpu, 0xc3c4, SCREEN_Y);
    DecA(cpu, 0xc3c6);
    StaAbs(cpu, 0xc3c7, TEE_PICTURE_Y);
    return Rts(cpu, 0xc3ca);
}

/* $80:C3CB: PLACED_PLAYER = word offset of a player. Put the ball in the middle of the tee's
 * cell, at the height of its floor, and work out its place in the picture. */
static RecompReturn BallPlaceOnTee(CpuState *cpu) {
    enum {
        PROJECT_X_FRACTION = 0x40, PROJECT_X_CELL = 0x42, PROJECT_Y_FRACTION = 0x44,
        PROJECT_Y_CELL = 0x46, PROJECT_Z_FRACTION = 0x48, PROJECT_Z_LEVEL = 0x4a,
    };
    /* The middle of the cell, for the record, the live ball and the projection below. */
    LdyDp(cpu, 0xc3cb, PLACED_PLAYER);
    SetAbsY(cpu, 0xc3cd, PLAYER_X_FRACTION, CELL_MIDDLE);
    StaAbs(cpu, 0xc3d3, X_FRACTION);
    StaDp(cpu, 0xc3d6, PROJECT_X_FRACTION);
    StaAbsY(cpu, 0xc3d8, PLAYER_Y_FRACTION);
    StaAbs(cpu, 0xc3db, Y_FRACTION);
    StaDp(cpu, 0xc3de, PROJECT_Y_FRACTION);
    LdaAbs(cpu, 0xc3e0, TEE_X);
    StaAbsY(cpu, 0xc3e3, PLAYER_X_CELL);
    StaAbs(cpu, 0xc3e6, X_CELL);
    StaDp(cpu, 0xc3e9, PROJECT_X_CELL);
    LdaAbs(cpu, 0xc3eb, TEE_Y);
    StaAbsY(cpu, 0xc3ee, PLAYER_Y_CELL);
    StaAbs(cpu, 0xc3f1, Y_CELL);
    StaDp(cpu, 0xc3f4, PROJECT_Y_CELL);
    /* Number of the cell: row times the width of the course, plus column. */
    LdaAbs(cpu, 0xc3f6, TEE_Y);
    Xba(cpu, 0xc3f9);
    OraAbs(cpu, 0xc3fa, COURSE_WIDTH);
    StaLong(cpu, 0xc3fd, WRMPYA);
    LdaAbs(cpu, 0xc401, TEE_X);
    AddLong(cpu, 0xc404, RDMPYL);
    StaAbsY(cpu, 0xc409, PLAYER_CELL);
    /* Height of the floor there. */
    LdaAbs(cpu, 0xc40c, TEE_LEVEL);
    LdaWordTable(cpu, 0xc40f, ELEVATION_FRACTIONS);
    StaAbsY(cpu, 0xc415, PLAYER_Z_FRACTION);
    StaAbs(cpu, 0xc418, Z_FRACTION);
    StaDp(cpu, 0xc41b, PROJECT_Z_FRACTION);
    LdaLongX(cpu, 0xc41d, ELEVATION_LEVELS);
    StaAbsY(cpu, 0xc421, PLAYER_Z_LEVEL);
    StaAbs(cpu, 0xc424, Z_LEVEL);
    StaDp(cpu, 0xc427, PROJECT_Z_LEVEL);
    /* Drawn in front of the floor. */
    SetAbsY(cpu, 0xc429, 0xd966, 0);
    SetAbsY(cpu, 0xc42f, PLAYER_PRIORITY, 1);
    StaAbsY(cpu, 0xc435, PLAYER_SHADOW_PRIORITY);
    /* Project the place; ball and shadow are at the same spot. */
    GUEST_CALL(JslGuest(cpu, 0xc438, AT(KdcHleProjectPosition)));
    LdyDp(cpu, 0xc43c, PLACED_PLAYER);
    LdaAbs(cpu, 0xc43e, WORLD_X);
    StaAbsY(cpu, 0xc441, PLAYER_VIEW_X);
    StaAbsY(cpu, 0xc444, SHADOW_X);
    LdaAbs(cpu, 0xc447, WORLD_Y);
    StaAbsY(cpu, 0xc44a, PLAYER_VIEW_Y);
    StaAbsY(cpu, 0xc44d, SHADOW_Y);
    return Rts(cpu, 0xc450);
}

/* $80:C459: Build the objects of the hole: foes and other objects, spinners, Kracko,
 * switches and moving floors. Then start the tasks for the glow of floors and vents, the
 * moving scenery and the status bar. */
static RecompReturn HoleObjectsBuild(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Objects by kind, in the order in which their tasks have to run. */
    GUEST_CALL(JslBody(cpu, 0xc459, ObjectsBuild));
    StzAbs(cpu, 0xc45d, ON_SPINNER_SWITCH);
    GUEST_CALL(JslBody(cpu, 0xc460, SpinnersBuild));
    JSL_AWAY(0xc464, AT(KrackoBuild));
    JSL_AWAY(0xc468, AT(SwitchesBuild));
    JSL_AWAY(0xc46c, AT(MovingFloorsBuild));
    /* The glow of special floors and of vents. */
    GUEST_CALL(CreateTask(cpu, 0xc470, TASK_COURSE_GLOW));
    GUEST_CALL(CreateTask(cpu, 0xc477, TASK_VENT_GLOW));
    /* Moving scenery and the status bar. No aim has been saved. */
    GUEST_CALL(JslBody(cpu, 0xc47e, SceneryTaskStart));
    JSL_AWAY(0xc482, AT(StatusBarOpen));
    SetAbs(cpu, 0xc486, PLAYER_AIM, NONE);
    StaAbs(cpu, 0xc48c, PLAYER_AIM + PLAYER_2);
    return Rtl(cpu, 0xc48f);
    }
}

/* $80:C490: Start the music, put the camera on the ball of the player on turn and draw the
 * tilemap. If the screen is still dark, turn on its layers. Start the picture scripts of
 * both balls. */
static RecompReturn HoleViewOpen(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0xc490, SHOT_STARTED);
    StzAbs(cpu, 0xc493, 0xd83e);
    StzAbs(cpu, 0xc496, 0xd840);
    GUEST_CALL(JslGuest(cpu, 0xc499, AT(KdcHleCourseMusic)));
    /* The ball in the middle of the screen. */
    LdxAbs(cpu, 0xc49d, TURN_PLAYER);
    LdaAbsX(cpu, 0xc4a0, PLAYER_VIEW_X);
    SubImm(cpu, 0xc4a3, 0x80);
    StaAbs(cpu, 0xc4a7, CAMERA_X);
    LdaAbsX(cpu, 0xc4aa, PLAYER_VIEW_Y);
    AddImm(cpu, 0xc4ad, 0x70);
    StaAbs(cpu, 0xc4b1, CAMERA_Y);
    GUEST_CALL(JslGuest(cpu, 0xc4b4, AT(KdcHleTilemapDrawAll)));
    /* Dark screen: show the three backgrounds and the sprites, and run one frame. */
    LdaAbs(cpu, 0xc4b8, DISPLAY_SHADOW);
    if (!Bpl(cpu, 0xc4bb)) {
        Sep(cpu, 0xc4bd, 0x20);
        LdaImm(cpu, 0xc4bf, LAYERS_OF_COURSE);
        StaLong(cpu, 0xc4c1, TM);
        Rep(cpu, 0xc4c5, 0x20);
        JSL_AWAY(0xc4c7, AT(WaitForFrame));
    }
    /* One picture script for each ball; the pose tells it what to show. */
    SetAbs(cpu, 0xc4cb, PLAYER_POSE, 0);
    LdaImm(cpu, 0xc4d1, BALL_SCRIPT_START);
    GUEST_CALL(JslGuest(cpu, 0xc4d4, AT(KdcHleScriptStart)));
    StxAbs(cpu, 0xc4d8, BALL_SCRIPT);
    SetAbs(cpu, 0xc4db, PLAYER_2_POSE, 0);
    LdaImm(cpu, 0xc4e1, BALL_SCRIPT_START_PLAYER_2);
    GUEST_CALL(JslGuest(cpu, 0xc4e4, AT(KdcHleScriptStart)));
    StxAbs(cpu, 0xc4e8, BALL_SCRIPT_PLAYER_2);
    return Rtl(cpu, 0xc4eb);
    }
}

/* $80:C4EC: Create the task that moves the scenery behind the course and keep its slot in
 * SCENERY_TASK. */
RecompReturn SceneryTaskStart(CpuState *cpu) {
    GUEST_CALL(CreateTask(cpu, 0xc4ec, TASK_SCENERY));
    StyAbs(cpu, 0xc4f3, SCENERY_TASK);
    return Rtl(cpu, 0xc4f6);
}

/* $80:C4F7: Free the task that moves the scenery. The final battle does this. */
RecompReturn SceneryTaskStop(CpuState *cpu) {
    LdyAbs(cpu, 0xc4f7, SCENERY_TASK);
    GUEST_CALL(JslGuest(cpu, 0xc4fa, AT(KdcHleTaskFree)));
    return Rtl(cpu, 0xc4fe);
}

/* $80:C4FF: Count the next shot of the player on turn, up to 99, and go on in TurnPrepare. */
RecompReturn TurnCountAndPrepare(CpuState *cpu) {
    LdxAbs(cpu, 0xc4ff, TURN_PLAYER);
    LdaAbsX(cpu, 0xc502, PLAYER_SHOT_NUMBER);
    IncA(cpu, 0xc505);
    CmpImm(cpu, 0xc506, MOST_SHOTS_PLUS_ONE);
    if (Bcs(cpu, 0xc509)) return TurnPrepare(cpu);
    StaAbsX(cpu, 0xc50b, PLAYER_SHOT_NUMBER);
    return TurnPrepare(cpu);
}

/* $80:C50E: Clear what the last shot left behind: physics, picture, abilities in use,
 * contacts and the camera. Then aim at the cup, along the nearest eighth of a circle, or
 * straight at it in the final battle. */
RecompReturn TurnPrepare(CpuState *cpu) {
    /* Ordinary physics, a visible ball, and its place. */
    GUEST_CALL(JsrBody(cpu, 0xc50e, BallPhysicsDefault));
    GUEST_CALL(JslBody(cpu, 0xc511, BallPictureShow));
    GUEST_CALL(JslBody(cpu, 0xc515, BallPlaceLoad));
    /* It is on the course now. */
    LdaImm(cpu, 0xc519, FELL_OUT_BITS);
    LdxAbs(cpu, 0xc51c, TURN_PLAYER);
    if (!Bne(cpu, 0xc51f)) {
        TrbAbs(cpu, 0xc521, PLAYER_FELL_OUT);
        Bra(cpu, 0xc524);
    } else {
        TrbAbs(cpu, 0xc526, PLAYER_2_FELL_OUT);
    }
    LdaAbsX(cpu, 0xc529, PLAYER_FELL_OUT);
    StaAbs(cpu, 0xc52c, FELL_OUT);
    /* No scenery covers it. */
    SetAbsX(cpu, 0xc52f, PLAYER_OCCLUSION, 3);
    StaAbs(cpu, 0xc535, BALL_OCCLUSION);
    /* No ability runs and nothing is left of the last effect. */
    LdxAbs(cpu, 0xc538, TURN_PLAYER);
    StzAbsX(cpu, 0xc53b, PLAYER_LAST_EFFECT);
    StzAbsX(cpu, 0xc53e, PLAYER_EFFECT);
    StzAbsX(cpu, 0xc541, PLAYER_ABILITY_SPENT);
    StzAbs(cpu, 0xc544, LAST_EFFECT);
    StzAbs(cpu, 0xc547, ACTIVE_EFFECT);
    StzAbs(cpu, 0xc54a, ABILITY_SPENT);
    StzAbs(cpu, 0xc54d, CONTACTS_OFF);
    StzAbs(cpu, 0xc550, BALL_CONTACT);
    SetAbs(cpu, 0xc553, PLAYER_ROLL_MODE, NONE);
    StaAbs(cpu, 0xc559, PLAYER_ROLL_MODE + PLAYER_2);
    /* No floor, contact or foe from the last shot. */
    StzAbs(cpu, 0xc55c, PLAYER_ON_FLOOR);
    StzAbs(cpu, 0xc55f, PLAYER_ON_FLOOR + PLAYER_2);
    StzAbs(cpu, 0xc562, SAND_CLOUD_ENDS);
    StzAbs(cpu, 0xc565, FLOOR_STATE);
    StzAbs(cpu, 0xc568, SEAM_STEPS);
    StzAbs(cpu, 0xc56b, PLAYER_TOOK_FOE);
    StzAbs(cpu, 0xc56e, PLAYER_TOOK_FOE + PLAYER_2);
    StzAbs(cpu, 0xc571, SKY_CHANGING);
    /* The camera is with the ball and does not trail. */
    SetAbs(cpu, 0xc574, CAMERA_FOLLOW_PHASE, CAMERA_LOCKED);
    StzAbs(cpu, 0xc57a, 0x39d8);
    StzAbs(cpu, 0xc57d, CAMERA_TRAIL_X);
    StzAbs(cpu, 0xc580, CAMERA_OFFSET_X);
    StzAbs(cpu, 0xc583, CAMERA_TRAIL_Y);
    StzAbs(cpu, 0xc586, CAMERA_OFFSET_Y);
    StzAbs(cpu, 0xc589, SLOW_FRAMES);
    StzAbs(cpu, 0xc58c, PLAYER_SLOW_FRAMES);
    StzAbs(cpu, 0xc58f, PLAYER_SLOW_FRAMES + PLAYER_2);
    LdaAbs(cpu, 0xc592, FINAL_BATTLE);
    if (!Beq(cpu, 0xc595)) {
        /* The final battle: aim straight at the target, whose place is copied to that of the
         * cup. */
        for (unsigned i = 0; i < 4; ++i) {
            LdaAbs(cpu, (uint16_t)(0xc597 + 6 * i), (uint16_t)(BOSS_X_FRACTION + 2 * i));
            StaAbs(cpu, (uint16_t)(0xc59a + 6 * i), (uint16_t)(CUP_X_FRACTION + 2 * i));
        }
        GUEST_CALL(JslGuest(cpu, 0xc5af, AT(KdcHleFloorCupDirection)));
        StaAbs(cpu, 0xc5b3, AIM_ANGLE);
        StzAbs(cpu, 0xc5b6, LOFT);
        SetAbs(cpu, 0xc5b9, CHOSEN_SPIN_SIDE, MIDDLE_SPIN);
        SetAbs(cpu, 0xc5bf, CHOSEN_SPIN_AHEAD, MIDDLE_SPIN);
        JmpAbs(cpu, 0xc5c5);
    } else {
        /* An ordinary hole: note the nearest foe and aim at the cup, with a middle spin. */
        GUEST_CALL(JslGuest(cpu, 0xc5c8, AT(KdcHleFloorNearestFoe)));
        GUEST_CALL(JsrBody(cpu, 0xc5cc, AimAtCup));
        StzAbs(cpu, 0xc5cf, LOFT);
        SetAbs(cpu, 0xc5d2, CHOSEN_SPIN_SIDE, MIDDLE_SPIN);
        SetAbs(cpu, 0xc5d8, CHOSEN_SPIN_AHEAD, MIDDLE_SPIN);
        /* Nothing in the cup and no contact. */
        StzAbs(cpu, 0xc5de, PLAYER_SINKING);
        StzAbs(cpu, 0xc5e1, PLAYER_2_SINKING);
        SetAbs(cpu, 0xc5e4, CUP_BALL_TASK, NONE);
        StaAbs(cpu, 0xc5ea, EDGE_SIDE);
        StaAbs(cpu, 0xc5ed, CONTACT_SOUND);
    }
    return Rtl(cpu, 0xc5f0);
}

/* $80:C5F1: Apply the handicap, load the colors for aiming, work out the speed of a full
 * shot, save the start for the preview and let the player's figure take its stance. */
static RecompReturn TurnAimOpen(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslGuest(cpu, 0xc5f1, AT(KdcFlowHandicapApply)));
    LdaImm(cpu, 0xc5f5, PALETTE_AIMING);
    JSL_AWAY(0xc5f8, AT(PaletteLoad));
    /* How fast is a shot of full power? */
    StzAbs(cpu, 0xc5fc, PREVIEW_STEPS);
    LdaAbs(cpu, 0xc5ff, POWER_MAX);
    GUEST_CALL(JslGuest(cpu, 0xc602, AT(KdcHleAimShotSpeed)));
    GUEST_CALL(JslGuest(cpu, 0xc606, AT(KdcHleAimStartSave)));
    SetAbsX(cpu, 0xc60a, PLAYER_POSE, POSE_STANCE);
    return Rtl(cpu, 0xc610);
    }
}

/* $80:C611: Make the ball of the player on turn the live one, just before it is shot: no
 * wall touched, in the air or rolling as planned, its cell found, and its state stored. The
 * other ball counts as stopped. */
RecompReturn ShotBallPrepare(CpuState *cpu) {
    /* It touches nothing and rolls in no special way. A shot through the air starts in the
     * air. */
    SetAbs(cpu, 0xc611, EDGE_SIDE, NONE);
    StaAbs(cpu, 0xc617, WALL_SIDE);
    StaAbs(cpu, 0xc61a, ROLL_MODE);
    StzAbs(cpu, 0xc61d, WIND_TIME);
    LdaAbs(cpu, 0xc620, SHOT_ROLLS);
    EorImm(cpu, 0xc623, 1);
    StaAbs(cpu, 0xc626, AIRBORNE);
    StzAbs(cpu, 0xc629, SEAM_STEPS);
    /* It may knock against the other ball twice. */
    SetAbs(cpu, 0xc62c, CONTACTS_LEFT, 2);
    /* Its picture has not moved, its cell is known, and it stands on the floor. This is the
     * state before the first step. */
    GUEST_CALL(JslBody(cpu, 0xc632, BallPictureKeepOld));
    GUEST_CALL(JslGuest(cpu, 0xc636, AT(KdcHleBallCellUpdate)));
    GUEST_CALL(JslGuest(cpu, 0xc63a, AT(KdcHleAimBallToFloor)));
    GUEST_CALL(JslGuest(cpu, 0xc63e, AT(KdcHleBallStateSnapshot)));
    /* Nothing has ended the shot, and the figures are at rest. */
    StzAbs(cpu, 0xc642, SHOT_CUT_SHORT);
    StzAbs(cpu, 0xc645, HIT_EFFECT_OBJECT);
    StzAbs(cpu, 0xc648, PLAYER_HIT_EFFECT_OBJECT);
    StzAbs(cpu, 0xc64b, PLAYER_HIT_EFFECT_OBJECT + PLAYER_2);
    /* The live ball is that of the player on turn. */
    LdaAbs(cpu, 0xc64e, TURN);
    StaAbs(cpu, 0xc651, LIVE_PLAYER_INDEX);
    EorImm(cpu, 0xc654, 1);
    StaAbs(cpu, 0xc657, OTHER_PLAYER_INDEX);
    LdxAbs(cpu, 0xc65a, TURN_PLAYER);
    StxAbs(cpu, 0xc65d, LIVE_PLAYER);
    Txa(cpu, 0xc660);
    EorImm(cpu, 0xc661, 2);
    StaAbs(cpu, 0xc664, OTHER_PLAYER);
    /* It moves; the other one counts as stopped. */
    StzAbsX(cpu, 0xc667, PLAYER_STOPPED);
    StzAbs(cpu, 0xc66a, STOPPED);
    LdaAbsX(cpu, 0xc66d, PLAYER_IN_WATER);
    StaAbs(cpu, 0xc670, IN_WATER);
    LdaImm(cpu, 0xc673, 1);
    LdxAbs(cpu, 0xc676, WAITING_PLAYER);
    StaAbsX(cpu, 0xc679, PLAYER_STOPPED);
    StzAbs(cpu, 0xc67c, SCENE_HOLD_C);
    /* Store the live ball in the player's record. */
    GUEST_CALL(JslGuest(cpu, 0xc67f, AT(KdcHlePlayerStateStore)));
    GUEST_CALL(JslGuest(cpu, 0xc683, AT(KdcHlePlayerMotionClear)));
    return Rtl(cpu, 0xc687);
}

/* $80:C688: Set friction, bounce, gravity and the speed at which a ball stops to their
 * ordinary values, for the live ball and both saved ones. */
static RecompReturn BallPhysicsDefault(CpuState *cpu) {
    /* Friction. */
    LdaLong(cpu, 0xc688, BALL_FRICTION);
    StaAbs(cpu, 0xc68c, DEFAULT_FRICTION);
    StaAbs(cpu, 0xc68f, PLAYER_DEFAULT_FRICTION);
    StaAbs(cpu, 0xc692, PLAYER_DEFAULT_FRICTION + PLAYER_2);
    StaAbs(cpu, 0xc695, FRICTION);
    StaAbs(cpu, 0xc698, PLAYER_FRICTION);
    StaAbs(cpu, 0xc69b, PLAYER_FRICTION + PLAYER_2);
    /* Speed kept after a bounce. */
    LdaLong(cpu, 0xc69e, BALL_BOUNCE_SPEED);
    StaAbs(cpu, 0xc6a2, DEFAULT_BOUNCE_SPEED);
    StaAbs(cpu, 0xc6a5, PLAYER_DEFAULT_BOUNCE_SPEED);
    StaAbs(cpu, 0xc6a8, PLAYER_DEFAULT_BOUNCE_SPEED + PLAYER_2);
    StaAbs(cpu, 0xc6ab, BOUNCE_SPEED);
    StaAbs(cpu, 0xc6ae, PLAYER_BOUNCE_SPEED);
    StaAbs(cpu, 0xc6b1, PLAYER_BOUNCE_SPEED + PLAYER_2);
    /* Height kept after a bounce. */
    LdaLong(cpu, 0xc6b4, BALL_BOUNCE_HEIGHT);
    StaAbs(cpu, 0xc6b8, DEFAULT_BOUNCE_HEIGHT);
    StaAbs(cpu, 0xc6bb, PLAYER_DEFAULT_BOUNCE_HEIGHT);
    StaAbs(cpu, 0xc6be, PLAYER_DEFAULT_BOUNCE_HEIGHT + PLAYER_2);
    StaAbs(cpu, 0xc6c1, BOUNCE_HEIGHT);
    StaAbs(cpu, 0xc6c4, PLAYER_BOUNCE_HEIGHT);
    StaAbs(cpu, 0xc6c7, PLAYER_BOUNCE_HEIGHT + PLAYER_2);
    /* Speed kept along a wall that was hit. */
    LdaLong(cpu, 0xc6ca, BALL_WALL_RESTITUTION);
    StaAbs(cpu, 0xc6ce, DEFAULT_WALL_RESTITUTION);
    StaAbs(cpu, 0xc6d1, PLAYER_DEFAULT_WALL_RESTITUTION);
    StaAbs(cpu, 0xc6d4, PLAYER_DEFAULT_WALL_RESTITUTION + PLAYER_2);
    StaAbs(cpu, 0xc6d7, WALL_RESTITUTION);
    StaAbs(cpu, 0xc6da, PLAYER_WALL_RESTITUTION);
    StaAbs(cpu, 0xc6dd, PLAYER_WALL_RESTITUTION + PLAYER_2);
    /* Speed kept upward at a wall. */
    LdaLong(cpu, 0xc6e0, BALL_WALL_RESTITUTION_Z);
    StaAbs(cpu, 0xc6e4, DEFAULT_WALL_RESTITUTION_Z);
    StaAbs(cpu, 0xc6e7, PLAYER_DEFAULT_WALL_RESTITUTION_Z);
    StaAbs(cpu, 0xc6ea, PLAYER_DEFAULT_WALL_RESTITUTION_Z + PLAYER_2);
    StaAbs(cpu, 0xc6ed, WALL_RESTITUTION_Z);
    StaAbs(cpu, 0xc6f0, PLAYER_WALL_RESTITUTION_Z);
    StaAbs(cpu, 0xc6f3, PLAYER_WALL_RESTITUTION_Z + PLAYER_2);
    /* Nothing that was found reads this one. */
    LdaLong(cpu, 0xc6f6, 0x80dcff);
    StaAbs(cpu, 0xc6fa, 0xda44);
    StaAbs(cpu, 0xc6fd, 0xd94a);
    StaAbs(cpu, 0xc700, 0xd94c);
    /* The speed below which a ball stops. */
    LdaLong(cpu, 0xc703, BALL_STOP_SPEED);
    StaAbs(cpu, 0xc707, STOP_SPEED);
    StaAbs(cpu, 0xc70a, PLAYER_STOP_SPEED);
    StaAbs(cpu, 0xc70d, PLAYER_STOP_SPEED + PLAYER_2);
    /* Gravity. */
    LdaLong(cpu, 0xc710, BALL_GRAVITY);
    StaAbs(cpu, 0xc714, GRAVITY);
    StaAbs(cpu, 0xc717, PLAYER_GRAVITY);
    StaAbs(cpu, 0xc71a, PLAYER_GRAVITY + PLAYER_2);
    return Rts(cpu, 0xc71d);
}

/* $80:C71E: Show the figure of the player who waits. A ball that was not shot yet or fell
 * off the course is hidden. An effect that has to end with the turn, by the table
 * EFFECT_ENDS_WITH_TURN, is cleared, and the figure waits by the ball. */
RecompReturn WaitingPlayerReset(CpuState *cpu) {
    /* Off the course, or before its first shot: no figure. */
    LdxAbs(cpu, 0xc71e, WAITING_PLAYER);
    LdaAbsX(cpu, 0xc721, PLAYER_FELL_OUT);
    AndImm(cpu, 0xc724, 1);
    if (!Bne(cpu, 0xc727)) {
        LdaAbsX(cpu, 0xc729, PLAYER_SHOT_NUMBER);
        DecA(cpu, 0xc72c);
        if (Bne(cpu, 0xc72d)) goto on_course;
    }
    LdaImm(cpu, 0xc72f, 0);
    Bra(cpu, 0xc732);
    StaAbsX(cpu, 0xc756, PLAYER_POSE);
    return Rtl(cpu, 0xc759);
on_course:
    /* Does the effect that is on the ball end with the turn? */
    Txy(cpu, 0xc734);
    LdaAbsX(cpu, 0xc735, PLAYER_EFFECT);
    LdaWordTable(cpu, 0xc738, EFFECT_ENDS_WITH_TURN);
    if (!Beq(cpu, 0xc73e)) {
        /* Yes: clear it and let the figure wait by its ball. */
        Tyx(cpu, 0xc740);
        StzAbsX(cpu, 0xc741, PLAYER_EFFECT);
        StzAbsX(cpu, 0xc744, PLAYER_LAST_EFFECT);
        StzAbsX(cpu, 0xc747, PLAYER_ABILITY_SPENT);
        SetAbsX(cpu, 0xc74a, PLAYER_LAYER, 0);
        StaAbsX(cpu, 0xc750, ACTOR_POSE);
        LdaImm(cpu, 0xc753, POSE_WAITING);
        StaAbsX(cpu, 0xc756, PLAYER_POSE);
    }
    return Rtl(cpu, 0xc759);
}

/* $80:C75A: Let the player on turn take up the ball. Replays a fall off the course, counts
 * down a block of ice, plays the end of a reaction, and shows a player without energy as
 * knocked out. Returns carry clear if the player misses this turn, set if it goes on. */
static RecompReturn TurnStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The ball fell off the course in the last shot: replay how it comes back. If that
     * leaves a ball in the cup, the turn goes on. */
    LdxAbs(cpu, 0xc75a, TURN_PLAYER);
    LdaAbsX(cpu, 0xc75d, PLAYER_FELL_OUT);
    AndImm(cpu, 0xc760, 1);
    if (!Beq(cpu, 0xc763)) {
        Txa(cpu, 0xc765);
        JSL_AWAY(0xc766, AT(BallReturnRun));
        LdaAbs(cpu, 0xc76a, SINKING);
        if (!Beq(cpu, 0xc76d)) {
            Sec(cpu, 0xc76f);
            return Rtl(cpu, 0xc770);
        }
    }
    /* In a block of ice, the player misses turns until its count is 1. */
    LdxAbs(cpu, 0xc771, TURN_PLAYER);
    LdaAbsX(cpu, 0xc774, IN_ICE_BLOCK);
    DecA(cpu, 0xc777);
    if (!Beq(cpu, 0xc778)) {
        /* Get out of a reaction, then wait a moment. */
        JSR_AWAY(0xc77a, AT(TurnReactionEnd));
        LdaImm(cpu, 0xc77d, 0xf);
        JSL_AWAY(0xc780, AT(WaitFrames));
        /* No energy: the first time the player misses the turn, the next time energy comes
         * back. */
        LdxAbs(cpu, 0xc784, TURN_PLAYER);
        LdaAbsX(cpu, 0xc787, PLAYER_ENERGY);
        if (Bne(cpu, 0xc78a)) return TurnStartTired(cpu);
        LdaAbsX(cpu, 0xc78c, OUT_OF_ACTION);
        if (Beq(cpu, 0xc78f)) goto knocked_out;
        LdxAbs(cpu, 0xc791, TURN_PLAYER);
        JSR_AWAY(0xc794, AT(CameraToPlayerWait));
        JSR_AWAY(0xc797, AT(EnergyRefill));
        return TurnStartTired(cpu);
    }
    /* Still in the ice: the other player goes on. */
    StaAbsX(cpu, 0xc7cf, IN_ICE_BLOCK);
    Clc(cpu, 0xc7d2);
    return Rtl(cpu, 0xc7d3);
knocked_out:
    /* Knocked out: show it, with its mark, for four seconds. */
    JSR_AWAY(0xc7d4, AT(CameraToPlayerWait));
    LdxAbs(cpu, 0xc7d7, TURN_PLAYER);
    IncAbsX(cpu, 0xc7da, OUT_OF_ACTION);
    IncAbsX(cpu, 0xc7dd, KNOCKED_OUT);
    StzAbsX(cpu, 0xc7e0, PLAYER_LAST_EFFECT);
    SetAbsX(cpu, 0xc7e3, PLAYER_POSE, POSE_KNOCKED_OUT);
    SetAbsX(cpu, 0xc7e9, ACTOR_POSE, 0);
    StaAbsX(cpu, 0xc7ef, PLAYER_LAYER);
    SetAbsX(cpu, 0xc7f2, PLAYER_EFFECT, 0);
    LdaImm(cpu, 0xc7f8, TASK_KNOCKED_OUT_MARK);
    GUEST_CALL(JslGuest(cpu, 0xc7fb, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0xc7ff, TURN_PLAYER);
    StaAbsY(cpu, 0xc802, TASK_WORD_B);
    LdaImm(cpu, 0xc805, KNOCKED_OUT_FRAMES);
    JSL_AWAY(0xc808, AT(WaitFrames));
    Clc(cpu, 0xc80c);
    return Rtl(cpu, 0xc80d);
    }
}

/* $80:C79A: The end of TurnStart. With less than 3 energy, first show the tired figure for
 * 80 frames, or 116 with the last one. Returns carry set. */
static RecompReturn TurnStartTired(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Little energy left: the figure is tired. */
    LdxAbs(cpu, 0xc79a, TURN_PLAYER);
    LdaAbsX(cpu, 0xc79d, PLAYER_ENERGY);
    CmpImm(cpu, 0xc7a0, TIRED_BELOW);
    if (!Bcs(cpu, 0xc7a3)) {
        JSR_AWAY(0xc7a5, AT(CameraToPlayerWait));
        LdxAbs(cpu, 0xc7a8, TURN_PLAYER);
        SetAbsX(cpu, 0xc7ab, PLAYER_POSE, POSE_TIRED);
        SetAbsX(cpu, 0xc7b1, ACTOR_POSE, 0);
        /* With the last energy it takes longer. */
        LdaAbsX(cpu, 0xc7b7, PLAYER_ENERGY);
        CmpImm(cpu, 0xc7ba, 1);
        if (!Bne(cpu, 0xc7bd)) {
            LdaImm(cpu, 0xc7bf, LAST_ENERGY_FRAMES);
            JSL_AWAY(0xc7c2, AT(WaitFrames));
        }
        LdaImm(cpu, 0xc7c6, TIRED_FRAMES);
        JSL_AWAY(0xc7c9, AT(WaitFrames));
    }
    Sec(cpu, 0xc7cd);
    return Rtl(cpu, 0xc7ce);
    }
}

/* $80:C80E: The player missed a turn: give back some energy (1 if the check of the program
 * failed), wait 30 frames for each, and forget the missed turn. */
static RecompReturn EnergyRefill(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Queue one gain of energy after another for the status bar. */
    LdaLong(cpu, 0xc80e, ENERGY_REFILL_COUNT);
    LdxAbs(cpu, 0xc812, ROM_CHECK);
    if (!Beq(cpu, 0xc815)) LdaImm(cpu, 0xc817, 1);
    do {
        Pha(cpu, 0xc81a);
        LdaAbs(cpu, 0xc81b, TURN_PLAYER);
        GUEST_CALL(JslGuest(cpu, 0xc81e, AT(KdcHleFloorHudEventPlayer)));
        Pla(cpu, 0xc822);
        DecA(cpu, 0xc823);
    } while (Bne(cpu, 0xc824));
    /* Wait until they have been shown. */
    LdaLong(cpu, 0xc826, ENERGY_REFILL_COUNT);
    do {
        Pha(cpu, 0xc82a);
        LdaImm(cpu, 0xc82b, REFILL_FRAMES);
        JSL_AWAY(0xc82e, AT(WaitFrames));
        Pla(cpu, 0xc832);
        DecA(cpu, 0xc833);
    } while (Bne(cpu, 0xc834));
    LdxAbs(cpu, 0xc836, TURN_PLAYER);
    StzAbsX(cpu, 0xc839, OUT_OF_ACTION);
    StzAbsX(cpu, 0xc83c, KNOCKED_OUT);
    return Rts(cpu, 0xc83f);
    }
}

/* $80:C840: Play the end of a reaction before the turn: a ball that was run over pops back
 * into shape, a frozen one thaws. Waits until the figure is done. Any reaction number
 * outside 12-21 but above 11 hangs the game. */
static RecompReturn TurnReactionEnd(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Which reaction is the ball in? */
    LdxAbs(cpu, 0xc840, TURN_PLAYER);
    LdaAbsX(cpu, 0xc843, PLAYER_EFFECT);
    CmpImm(cpu, 0xc846, FIRST_REACTION);
    if (!Bcc(cpu, 0xc849)) {
        CmpImm(cpu, 0xc84b, REACTIONS_END);
        if (Bcc(cpu, 0xc84e)) goto in_reaction;
        return Halt(cpu, 0xc850);
    }
    for (;;) {
        return Rts(cpu, 0xc852);
    in_reaction:
        CmpImm(cpu, 0xc853, FROZEN);
        if (Beq(cpu, 0xc856)) goto thaws;
        CmpImm(cpu, 0xc858, RUN_OVER);
        if (Beq(cpu, 0xc85b)) break;
        Bra(cpu, 0xc85d);
    }
    /* Run over: the flat ball pops up in front of everything. FLAT_STEP says when it is
     * done. */
    LdxAbs(cpu, 0xc85f, TURN_PLAYER);
    SetAbsX(cpu, 0xc862, BALL_BUCKET, 6);
    JSR_AWAY(0xc868, AT(CameraToPlayerWait));
    LdxAbs(cpu, 0xc86b, TURN_PLAYER);
    SetAbsX(cpu, 0xc86e, SHADOW_POSE, 0);
    LdyAbsX(cpu, 0xc874, ACTOR_Y);
    LdaAbsX(cpu, 0xc877, ACTOR_X);
    Tax(cpu, 0xc87a);
    LdaImm(cpu, 0xc87b, TASK_FLAT_BALL_POPS_UP);
    GUEST_CALL(JslGuest(cpu, 0xc87e, AT(KdcHleTaskCreateWorld)));
    StzAbs(cpu, 0xc882, FLAT_STEP);
    do {
        JSL_AWAY(0xc885, AT(WaitForFrame));
        LdaAbs(cpu, 0xc889, FLAT_STEP);
    } while (Beq(cpu, 0xc88c));
    return Rts(cpu, 0xc88e);
thaws:
    /* Frozen: the figure thaws. FLAT_STEP says when it is done. */
    JSR_AWAY(0xc88f, AT(CameraToPlayerWait));
    LdxAbs(cpu, 0xc892, TURN_PLAYER);
    SetAbsX(cpu, 0xc895, PLAYER_POSE, POSE_THAWING);
    StzAbs(cpu, 0xc89b, FLAT_STEP);
    do {
        JSL_AWAY(0xc89e, AT(WaitForFrame));
        LdaAbs(cpu, 0xc8a2, FLAT_STEP);
    } while (Beq(cpu, 0xc8a5));
    return Rts(cpu, 0xc8a7);
    }
}

/* $80:C8A8: Ease the camera to the ball of the player on turn, and run frames until it is
 * there. Always runs at least one. */
static RecompReturn CameraToPlayerWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        JSL_AWAY(0xc8a8, AT(WaitForFrame));
        LdxAbs(cpu, 0xc8ac, TURN_PLAYER);
        LdaAbsX(cpu, 0xc8af, PLAYER_VIEW_X);
        LdyAbsX(cpu, 0xc8b2, PLAYER_VIEW_Y);
        Tyx(cpu, 0xc8b5);
        GUEST_CALL(JslGuest(cpu, 0xc8b6, AT(KdcHleCameraEase)));
        LdaAbs(cpu, 0xc8ba, CAMERA_ARRIVED);
    } while (Beq(cpu, 0xc8bd));
    return Rts(cpu, 0xc8bf);
    }
}

/* $80:C8C0: Give the ball of the player on turn and its shadow their first picture, so that
 * they are visible. */
RecompReturn BallPictureShow(CpuState *cpu) {
    LdxAbs(cpu, 0xc8c0, TURN_PLAYER);
    SetAbsX(cpu, 0xc8c3, PLAYER_LAYER, 0);
    StaAbs(cpu, 0xc8c9, BALL_LAYER);
    StaAbsX(cpu, 0xc8cc, ACTOR_POSE);
    SetAbsX(cpu, 0xc8cf, SHADOW_SHAPE, 0);
    StaAbsX(cpu, 0xc8d5, SHADOW_POSE);
    return Rtl(cpu, 0xc8d8);
}

/* $80:C8D9: Copy the saved place of the player on turn to the live ball, across and down,
 * and find its cell and surface. */
static RecompReturn BallPlaceLoad(CpuState *cpu) {
    LdxAbs(cpu, 0xc8d9, TURN_PLAYER);
    /* Place across and down, whole and fraction. */
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsX(cpu, (uint16_t)(0xc8dc + 6 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
        StaAbs(cpu, (uint16_t)(0xc8df + 6 * i), (uint16_t)(X_FRACTION + 2 * i));
    }
    GUEST_CALL(JslGuest(cpu, 0xc8f4, AT(KdcHleBallCellUpdate)));
    LdxAbs(cpu, 0xc8f8, TURN_PLAYER);
    LdaAbs(cpu, 0xc8fb, SURFACE);
    StaAbsX(cpu, 0xc8fe, PLAYER_SURFACE);
    return Rtl(cpu, 0xc901);
}

/* $80:C902: Aim at the cup: its direction in degrees, rounded to the nearest 45, goes to
 * AIM_ANGLE. */
static RecompReturn AimAtCup(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xc902, AT(KdcHleFloorCupDirection)));
    /* Each eighth of the circle is 45 degrees wide; the first is centered on 0. */
    CmpImm(cpu, 0xc906, 0x17);
    if (!Bcc(cpu, 0xc909)) {
        CmpImm(cpu, 0xc90b, 0x44);
        if (!Bcs(cpu, 0xc90e)) {
            LdaImm(cpu, 0xc910, 0x2d);
            Bra(cpu, 0xc913);
        } else {
            CmpImm(cpu, 0xc915, 0x71);
            if (!Bcs(cpu, 0xc918)) {
                LdaImm(cpu, 0xc91a, 0x5a);
                Bra(cpu, 0xc91d);
            } else {
                CmpImm(cpu, 0xc91f, 0x9e);
                if (!Bcs(cpu, 0xc922)) {
                    LdaImm(cpu, 0xc924, 0x87);
                    Bra(cpu, 0xc927);
                } else {
                    CmpImm(cpu, 0xc929, 0xcb);
                    if (!Bcs(cpu, 0xc92c)) {
                        LdaImm(cpu, 0xc92e, 0xb4);
                        Bra(cpu, 0xc931);
                    } else {
                        CmpImm(cpu, 0xc933, 0xf8);
                        if (!Bcs(cpu, 0xc936)) {
                            LdaImm(cpu, 0xc938, 0xe1);
                            Bra(cpu, 0xc93b);
                        } else {
                            CmpImm(cpu, 0xc93d, 0x125);
                            if (!Bcs(cpu, 0xc940)) {
                                LdaImm(cpu, 0xc942, 0x10e);
                                Bra(cpu, 0xc945);
                            } else {
                                CmpImm(cpu, 0xc947, 0x152);
                                if (Bcs(cpu, 0xc94a)) {
                                    LdaImm(cpu, 0xc951, 0);
                                    StaAbs(cpu, 0xc954, AIM_ANGLE);
                                    return Rts(cpu, 0xc957);
                                }
                                LdaImm(cpu, 0xc94c, 0x13b);
                                Bra(cpu, 0xc94f);
                            }
                        }
                    }
                }
            }
        }
    } else {
        LdaImm(cpu, 0xc951, 0);
    }
    StaAbs(cpu, 0xc954, AIM_ANGLE);
    return Rts(cpu, 0xc957);
}

/* $80:C958: Load the ordinary colors of the ball whose player is on turn. Used when an
 * effect that changed them is over. */
static RecompReturn TurnBallPaletteLoad(CpuState *cpu) {
    LdaImm(cpu, 0xc958, PALETTE_BALL_ONE);
    LdxAbs(cpu, 0xc95b, TURN);
    if (!Beq(cpu, 0xc95e)) LdaImm(cpu, 0xc960, PALETTE_BALL_TWO);
    return JmlTo(cpu, 0xc963, AT(PaletteLoad));
}

const KdcRoutine kdc_hole_setup_routines[] = {
    { 0x80c025, 3, 0, SceneReset, NULL },
    { 0x80c036, 3, 0, GameStateReset, NULL },
    { 0x80c0a1, 3, 0, PlayersRestock, NULL },
    { 0x80c0c5, 3, 0, CourseStateReset, NULL },
    { 0x80c12c, 3, 0, HoleOrderChoose, NULL },
    { 0x80c14a, 3, 0, TurnSetFirst, NULL },
    { 0x80c15f, 0, 0, HoleSetup, NULL },
    { 0x80c16e, 3, 0, HoleStateReset, RESUMES(0xc2c5) },
    { 0x80c2d0, 3, 0, FrameFlagsClear, NULL },
    { 0x80c2f5, 3, 0, LastHoleCheck, NULL },
    { 0x80c307, 3, 0, HoleGraphicsLoad, RESUMES(0xc315, 0xc31c, 0xc323, 0xc327, 0xc32e, 0xc335,
        0xc341) },
    { 0x80c342, 3, 0, HoleBallsPlace, NULL },
    { 0x80c35b, 2, 0, BallActorsCreate, NULL },
    { 0x80c3cb, 2, 0, BallPlaceOnTee, NULL },
    { 0x80c459, 3, 0, HoleObjectsBuild, RESUMES(0xc468, 0xc46c, 0xc470, 0xc486) },
    { 0x80c490, 3, 0, HoleViewOpen, RESUMES(0xc4cb) },
    { 0x80c4ec, 3, 0, SceneryTaskStart, NULL },
    { 0x80c4f7, 3, 0, SceneryTaskStop, NULL },
    { 0x80c4ff, 3, 0, TurnCountAndPrepare, NULL },
    { 0x80c50e, 3, 0, TurnPrepare, NULL },
    { 0x80c5f1, 3, 0, TurnAimOpen, RESUMES(0xc5fc) },
    { 0x80c611, 3, 0, ShotBallPrepare, NULL },
    { 0x80c688, 2, 0, BallPhysicsDefault, NULL },
    { 0x80c71e, 3, 0, WaitingPlayerReset, NULL },
    { 0x80c75a, 3, 0, TurnStart, RESUMES(0xc76a, 0xc77d, 0xc784, 0xc797, 0xc7d7, 0xc80c) },
    { 0x80c79a, 3, 0, TurnStartTired, RESUMES(0xc7a8, 0xc7c6, 0xc7cd) },
    { 0x80c80e, 2, 0, EnergyRefill, RESUMES(0xc832) },
    { 0x80c840, 2, 0, TurnReactionEnd, RESUMES(0xc86b, 0xc889, 0xc892, 0xc8a2) },
    { 0x80c8a8, 2, 0, CameraToPlayerWait, RESUMES(0xc8ac) },
    { 0x80c8c0, 3, 0, BallPictureShow, NULL },
    { 0x80c8d9, 3, 0, BallPlaceLoad, NULL },
    { 0x80c902, 2, 0, AimAtCup, NULL },
    { 0x80c958, 0, 0, TurnBallPaletteLoad, NULL },
};
const unsigned kdc_hole_setup_routine_count =
    sizeof(kdc_hole_setup_routines) / sizeof(kdc_hole_setup_routines[0]);
