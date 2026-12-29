/* The small machines of the final battle, $87:9351-$87:9873, $87:996B and $87:9A32-$87:9A85.
 *
 * The boss sends out up to two small copies of himself, one to each side (tasks $DC and
 * $DD). One flies out, falls to the floor, and walks to the row of the tee, straight or with
 * a step to the side. It waits there for the ball, for a second at most. When the ball lies
 * in that row, it runs at it along the row, and falls off the course if it misses. A moving
 * ball knocks it away. If it touches a ball that waits, the shot is lost.
 *
 * These tasks keep their place on the course where other tasks have their clone number and
 * the values of the mover: X in TASK_X_FRACTION and TASK_X_CELL, Y and Z in the MINION
 * words.
 *
 * The last two routines have nothing to do with them: the script of the ball calls them to
 * put the ball in front of or behind the terrain.
 *
 * docs/final-battle.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    DP_LAYOUT = 0xc0, DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,
    PLACE = 0x40,                           /* X and Y, fraction and cell of each */
    POINT_X = 0x40,                         /* X, Y and Z, fraction and cell of each */
    MINION_Z_FRACTION = 0x5a1c, MINION_Z_LEVEL = 0x5a9c, PLAYER_2_PRIORITY = 0xd964,
    MINION_TASKS = 0xed51, GRAVITY = 0x80db6f,
    MINION_DROP_SPEEDS = 0x879341, MINION_DROP_LIFT = 0x879345, MINION_CHASE_SPEEDS = 0x879349,
    MINION_WAIT = 0x87934d, MINION_FALL_LIFT = 0x87934f, MINION_CHASE_PICTURES = 0x8794e8,
    MINION_VANISH_TIMES = 0x879559, MINION_VANISH_PICTURES = 0x87956d,
    MINION_WALK_FIRST = 0x879593, MINION_WALK_ASIDE = 0x879595,
    MINION_ASIDE_DIRECTIONS = 0x87966f, MINION_SPEEDS_X = 0x8796b0, MINION_SPEEDS_Y = 0x8796c4,
    MINION_BUCKETS = 0x8799da,
    MINION_PATH_ROUTINES = 0x95a7,          /* by MINION_PATH, in bank $87 */
    AT_IsBeforeCorner = 0x8799de,           /* src/decomp_sprite_finish.c */

    /* Values. */
    MINION_FLIES = 0, MINION_WALKS = 1, MINION_WAITS = 2, DIRECTION_AHEAD = 2, SHOT_RUNS = 2,
    MINION_GONE = 3, SOUND_MINION_LANDS = 0x3c, SOUND_MINION_KNOCKED = 0x3f,
    TASK_BATTLE_MINION_LEFT = 0xdc, CONTACT_RADIUS = 0x2800, FRAMES_A_STEP = 8,
    LAYOUT_MINION_WALKS_A = 0xc685, LAYOUT_MINION_WALKS_B = 0xc6a3, LAYOUT_MINION_STANDS = 0xc6c1,
    LAYOUT_MINION_FLIES = 0xc6df,
};

/* Work words of a small machine, with the MINION words of decomp_scene_memory.h. */
enum {
    MINION_PATH = TASK_WORD_A,              /* 0 straight ahead, 1 with a step to the side */
    MINION_SPEED_ROW = TASK_WORD_C,         /* offset in the tables of speeds */
    MINION_DIRECTION = TASK_WORD_D,         /* column in them, 0 to 4 */
    MINION_STEP_TIME = TASK_WORD_E,         /* frames to the next picture of walking */
    MINION_TIME_LEFT = TASK_WORD_I,         /* frames of this part of the way, or of waiting */
    /* While it vanishes. */
    VANISH_PICTURE_TIME = TASK_WORD_D, VANISH_STEP = MINION_VELOCITY_Y,
};

static RecompReturn BattleMinionLeave(CpuState *cpu);
static RecompReturn BattleMinionVanish(CpuState *cpu);
static RecompReturn BattleMinionToFloor(CpuState *cpu);
static RecompReturn BattleMinionAtTeeRow(CpuState *cpu);
static RecompReturn BattleMinionSpeedSet(CpuState *cpu);
static RecompReturn BattleMinionStep(CpuState *cpu);
static RecompReturn BattleMinionStop(CpuState *cpu);
static RecompReturn BattleMinionMove(CpuState *cpu);

/* $87:9351: Tasks $DC (left) and $DD (right). MINION_PATH and MINION_SPEED_ROW
 * are set by the stage of the battle. MINION_STATE = 0 in the air, 1 walks, 2 at the
 * row of the tee, 3 gone. Frees its place in MINION_TASKS at the end. */
static RecompReturn BattleMinionTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Wait half a second before it shows. */
    SetAbsY(cpu, 0x9351, MINION_STATE, MINION_FLIES);
    SLEEP(0x9357, 29);
    SetTaskDraw(cpu, 0x935e, AT(BattleMinionDraw));
    /* The task type tells the side. */
    LdaImm(cpu, 0x936a, 0);
    LdxAbsY(cpu, 0x936d, TASK_TYPE);
    CpxImm(cpu, 0x9370, TASK_BATTLE_MINION_LEFT);
    if (!Beq(cpu, 0x9373)) LdaImm(cpu, 0x9375, 2);
    StaAbsY(cpu, 0x9378, MINION_SIDE);
    /* Start behind the boss and above the floor. */
    LdaAbs(cpu, 0x937b, BOSS_X_FRACTION);
    StaAbsY(cpu, 0x937e, TASK_X_FRACTION);
    LdaAbs(cpu, 0x9381, BOSS_X_CELL);
    StaAbsY(cpu, 0x9384, TASK_X_CELL);
    LdaAbs(cpu, 0x9387, BOSS_Y_FRACTION);
    AddImm(cpu, 0x938a, 0x4000);
    StaAbsY(cpu, 0x938e, MINION_Y_FRACTION);
    LdaAbs(cpu, 0x9391, BOSS_Y_CELL);
    AdcImm(cpu, 0x9394, 1);
    StaAbsY(cpu, 0x9397, MINION_Y_CELL);
    LdaAbs(cpu, 0x939a, BOSS_Z_FRACTION);
    AddImm(cpu, 0x939d, 0x3000);
    StaAbsY(cpu, 0x93a1, MINION_Z_FRACTION);
    LdaAbs(cpu, 0x93a4, BOSS_Z_LEVEL);
    AdcImm(cpu, 0x93a7, 0);
    StaAbsY(cpu, 0x93aa, MINION_Z_LEVEL);
    GUEST_CALL(JsrBody(cpu, 0x93ad, BattleMinionStop));
    /* Fly up and outward. */
    LdxAbsY(cpu, 0x93b0, MINION_SIDE);
    LdaLongX(cpu, 0x93b3, MINION_DROP_SPEEDS);
    StaAbsY(cpu, 0x93b7, MINION_VELOCITY_X);
    LdaLong(cpu, 0x93ba, MINION_DROP_LIFT);
    StaAbsY(cpu, 0x93be, MINION_VELOCITY_Z);
    SetAbsY(cpu, 0x93c1, TASK_LAYOUTS, LAYOUT_MINION_FLIES);
    for (;;) {
        /* Until it is below the height of the floor. */
        GUEST_CALL(JsrBody(cpu, 0x93c7, BattleMinionMove));
        LdaAbsY(cpu, 0x93ca, MINION_Z_LEVEL);
        CmpAbs(cpu, 0x93cd, BOSS_Z_LEVEL);
        if (!Bne(cpu, 0x93d0)) {
            LdaAbsY(cpu, 0x93d2, MINION_Z_FRACTION);
            CmpAbs(cpu, 0x93d5, BOSS_Z_FRACTION);
        }
        if (Bcc(cpu, 0x93d8)) break;
        SLEEP(0x93da, 0);
        Bra(cpu, 0x93e1);
    }
    /* Landed: a short stop. */
    GUEST_CALL(JsrBody(cpu, 0x93e3, BattleMinionToFloor));
    GUEST_CALL(JsrBody(cpu, 0x93e6, BattleMinionStop));
    SetAbsY(cpu, 0x93e9, TASK_LAYOUTS, LAYOUT_MINION_STANDS);
    GUEST_CALL(PlaySound(cpu, 0x93ef, SOUND_MINION_LANDS));
    SLEEP(0x93f6, 7);
    /* From here on it can touch the ball. Walk to the tee; the way returns behind the jump. */
    SetAbsY(cpu, 0x93fd, MINION_STATE, MINION_WALKS);
    SetTaskUpdate(cpu, 0x9403, AT(BattleMinionBallTest));
    SetTaskReturnBehindJump(cpu, 0x940f, BattleMinionTask);
    JmpLong(cpu, 0x941b, BANK_OF(BattleMinionTask));
    goto choose_path;
    /* Stand exactly in the middle of the row. */
case 0x941f:
    LdaAbs(cpu, 0x941f, TEE_Y);
    StaAbsY(cpu, 0x9422, MINION_Y_CELL);
    SetAbsY(cpu, 0x9425, MINION_Y_FRACTION, 0x8000);
    GUEST_CALL(JsrBody(cpu, 0x942b, BattleMinionStop));
    SetAbsY(cpu, 0x942e, MINION_STATE, MINION_WAITS);
    LdaLong(cpu, 0x9434, MINION_WAIT);
    StaAbsY(cpu, 0x9438, MINION_TIME_LEFT);
    do {
        /* Wait on the spot, a second at most, for a ball that is at rest in the same row. */
        LdaAbs(cpu, 0x943b, SHOT_OVER);
        if (!Bne(cpu, 0x943e)) {
            LdaAbs(cpu, 0x9440, PLAYER_Y_CELL);
            CmpAbs(cpu, 0x9443, TEE_Y);
            if (Beq(cpu, 0x9446)) goto ball_in_row;
        }
        LdaImm(cpu, 0x9448, 2);
        GUEST_CALL(JsrBody(cpu, 0x944b, BattleMinionStep));
        GUEST_CALL(JsrBody(cpu, 0x944e, BattleMinionToFloor));
        SLEEP(0x9451, 0);
        DecAbsX(cpu, 0x9458, MINION_TIME_LEFT);
    } while (Bne(cpu, 0x945b));
    /* Nobody came: vanish. */
    JmpAbs(cpu, 0x945d);
    return BattleMinionVanish(cpu);
ball_in_row:
    /* The ball is here. Turn to its side. */
    SetAbsY(cpu, 0x9460, TASK_LAYOUTS, LAYOUT_MINION_STANDS);
    GUEST_CALL(JsrBody(cpu, 0x9466, BattleMinionToFloor));
    SLEEP(0x9469, 3);
    LdxImm(cpu, 0x9470, 0);
    LdaAbsY(cpu, 0x9473, TASK_X_CELL);
    CmpAbs(cpu, 0x9476, PLAYER_X_CELL);
    if (!Bne(cpu, 0x9479)) {
        LdaAbsY(cpu, 0x947b, TASK_X_FRACTION);
        CmpAbs(cpu, 0x947e, PLAYER_X_FRACTION);
    }
    if (!Bcs(cpu, 0x9481)) {
        Inx(cpu, 0x9483);
        Inx(cpu, 0x9484);
    }
    LdaLongX(cpu, 0x9485, MINION_CHASE_SPEEDS);
    StaAbsY(cpu, 0x9489, MINION_VELOCITY_X);
    LdaLongX(cpu, 0x948c, MINION_CHASE_PICTURES);
    StaAbsY(cpu, 0x9490, TASK_LAYOUTS);
    for (;;) {
        /* Run along the row until there is no floor below. */
        GUEST_CALL(JsrBody(cpu, 0x9493, BattleMinionMove));
        LdaAbsY(cpu, 0x9496, MINION_Y_CELL);
        Xba(cpu, 0x9499);
        OraAbs(cpu, 0x949a, COURSE_WIDTH);
        StaLong(cpu, 0x949d, WRMPYA);
        LdaAbsY(cpu, 0x94a1, TASK_X_CELL);
        AddLong(cpu, 0x94a4, RDMPYL);
        Tax(cpu, 0x94a9);
        LdaAbsX(cpu, 0x94aa, CELL_SHAPES);
        AndImm(cpu, 0x94ad, 0xff);
        if (Beq(cpu, 0x94b0)) break;
        GUEST_CALL(JsrBody(cpu, 0x94b2, BattleMinionToFloor));
        SLEEP(0x94b5, 0);
        Bra(cpu, 0x94bc);
    }
    /* Off the course: hop, and fall four levels deep. */
    LdaLong(cpu, 0x94be, MINION_FALL_LIFT);
    StaAbsY(cpu, 0x94c2, MINION_VELOCITY_Z);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0x94c5, BattleMinionMove));
        SLEEP(0x94c8, 0);
        LdaAbsY(cpu, 0x94cf, MINION_Z_LEVEL);
        if (!Bpl(cpu, 0x94d2)) {
            CmpImm(cpu, 0x94d4, 0xfffc);
            if (!Bcs(cpu, 0x94d7)) break;
        }
    }
    return BattleMinionLeave(cpu);
choose_path:
    /* Two ways to the tee: straight, or with a step aside. */
    LdaAbsY(cpu, 0x9597, MINION_PATH);
    AndImm(cpu, 0x959a, 0xff);
    CmpImm(cpu, 0x959d, 2);
    while (Bcs(cpu, 0x95a0)) {}
    AslA(cpu, 0x95a2);
    Tax(cpu, 0x95a3);
    return JmpTableAway(cpu, 0x95a4, MINION_PATH_ROUTINES);
    }
}

/* $87:94D9: Free this minion's place for the next one, then the task. */
static RecompReturn BattleMinionLeave(CpuState *cpu) {
    /* Its place is free for the next one. */
    LdaImm(cpu, 0x94d9, 0xffff);
    LdxAbsY(cpu, 0x94dc, MINION_SIDE);
    StaAbsX(cpu, 0x94df, MINION_TASKS);
    LdyDp(cpu, 0x94e2, DP_TASK);
    return JmlBody(cpu, 0x94e4, KdcHleTaskFree);
}

/* $87:94EC: A ball has knocked the minion away; the contact check stores this place in the
 * task. Fly on for 32 frames, then vanish. */
static RecompReturn BattleMinionKnocked(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x94ec, TASK_CALLBACK_PC, 0);
    SetAbsY(cpu, 0x94f2, TASK_LOOPS, 0x20);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0x94f8, BattleMinionMove));
        SLEEP(0x94fb, 0);
        DecTask(cpu, 0x9502, TASK_LOOPS);
        if (Beq(cpu, 0x9506)) return BattleMinionVanish(cpu);
        JmpAbs(cpu, 0x9508);
    }
    }
}

/* $87:950B: No more contact: show a list of pictures with a time each, up to the zero that
 * ends it, then leave. */
static RecompReturn BattleMinionVanish(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Vanish: no more contact, then a list of pictures with a time each; zero ends it. */
    SetAbsY(cpu, 0x950b, TASK_CALLBACK_PC, 0);
    GUEST_CALL(PlaySound(cpu, 0x9511, 0xf));
    LdyDp(cpu, 0x9518, DP_TASK);
    SetAbsY(cpu, 0x951a, MINION_STATE, MINION_GONE);
    SetAbsY(cpu, 0x9520, VANISH_PICTURE_TIME, 0xffff);
    StaAbsY(cpu, 0x9526, VANISH_STEP);
    Tyx(cpu, 0x9529);
    for (;;) {
        DecAbsX(cpu, 0x952a, VANISH_PICTURE_TIME);
        if (!Bpl(cpu, 0x952d)) {
            LdaAbsY(cpu, 0x952f, VANISH_STEP);
            IncA(cpu, 0x9532);
            StaAbsY(cpu, 0x9533, VANISH_STEP);
            Tax(cpu, 0x9536);
            LdaLongX(cpu, 0x9537, MINION_VANISH_TIMES);
            AndImm(cpu, 0x953b, 0xff);
            if (Beq(cpu, 0x953e)) break;
            StaAbsY(cpu, 0x9540, VANISH_PICTURE_TIME);
            Txa(cpu, 0x9543);
            LdaWordTable(cpu, 0x9544, MINION_VANISH_PICTURES);
            StaAbsY(cpu, 0x954a, TASK_LAYOUTS);
        }
        SLEEP(0x954d, 0);
        Bra(cpu, 0x9554);
    }
    JmpAbs(cpu, 0x9556);
    return BattleMinionLeave(cpu);
    }
}

/* $87:95AB: Task subroutine, returns to TASK_RETURN_PC: walk straight ahead to the middle of
 * the tee's row. */
static RecompReturn BattleMinionWalkStraight(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x95ab, MINION_DIRECTION, DIRECTION_AHEAD);
    GUEST_CALL(JsrBody(cpu, 0x95b1, BattleMinionSpeedSet));
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0x95b4, BattleMinionToFloor));
        LdaImm(cpu, 0x95b7, FRAMES_A_STEP);
        GUEST_CALL(JsrBody(cpu, 0x95ba, BattleMinionStep));
        GUEST_CALL(JsrBody(cpu, 0x95bd, BattleMinionMove));
        GUEST_CALL(JsrBody(cpu, 0x95c0, BattleMinionAtTeeRow));
        if (Bcs(cpu, 0x95c3)) break;
        SLEEP(0x95c5, 0);
        Bra(cpu, 0x95cc);
    }
    GUEST_CALL(JsrBody(cpu, 0x95ce, BattleMinionToFloor));
    LdaAbsY(cpu, 0x95d1, TASK_RETURN_PC);
    StaDp(cpu, 0x95d4, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x95d6, TASK_RETURN_BANK);
    StaDp(cpu, 0x95d9, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x95db, TASK_ENTRY);
    }
}

/* $87:95DE: Task subroutine, returns to TASK_RETURN_PC: walk ahead for 160 frames, aside for
 * 64, and ahead again, until the middle of the tee's row is reached. */
static RecompReturn BattleMinionWalkAside(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x95de, MINION_DIRECTION, DIRECTION_AHEAD);
    GUEST_CALL(JsrBody(cpu, 0x95e4, BattleMinionSpeedSet));
    /* Straight ahead first. */
    LdaLong(cpu, 0x95e7, MINION_WALK_FIRST);
    StaAbsY(cpu, 0x95eb, MINION_TIME_LEFT);
    do {
        GUEST_CALL(JsrBody(cpu, 0x95ee, BattleMinionToFloor));
        LdaImm(cpu, 0x95f1, FRAMES_A_STEP);
        GUEST_CALL(JsrBody(cpu, 0x95f4, BattleMinionStep));
        GUEST_CALL(JsrBody(cpu, 0x95f7, BattleMinionMove));
        GUEST_CALL(JsrBody(cpu, 0x95fa, BattleMinionAtTeeRow));
        if (Bcs(cpu, 0x95fd)) goto reached_tee_row;
        SLEEP(0x95ff, 0);
        DecAbsX(cpu, 0x9606, MINION_TIME_LEFT);
    } while (Bne(cpu, 0x9609));
    /* Then aside, across toward the other side. */
    LdxAbsY(cpu, 0x960b, MINION_SIDE);
    LdaLongX(cpu, 0x960e, MINION_ASIDE_DIRECTIONS);
    StaAbsY(cpu, 0x9612, MINION_DIRECTION);
    GUEST_CALL(JsrBody(cpu, 0x9615, BattleMinionSpeedSet));
    LdaLong(cpu, 0x9618, MINION_WALK_ASIDE);
    StaAbsY(cpu, 0x961c, MINION_TIME_LEFT);
    do {
        GUEST_CALL(JsrBody(cpu, 0x961f, BattleMinionToFloor));
        LdaImm(cpu, 0x9622, FRAMES_A_STEP);
        GUEST_CALL(JsrBody(cpu, 0x9625, BattleMinionStep));
        GUEST_CALL(JsrBody(cpu, 0x9628, BattleMinionMove));
        GUEST_CALL(JsrBody(cpu, 0x962b, BattleMinionAtTeeRow));
        if (Bcs(cpu, 0x962e)) goto reached_tee_row;
        SLEEP(0x9630, 0);
        DecAbsX(cpu, 0x9637, MINION_TIME_LEFT);
    } while (Bne(cpu, 0x963a));
    /* And ahead again to the tee. */
    SetAbsY(cpu, 0x963c, MINION_DIRECTION, DIRECTION_AHEAD);
    GUEST_CALL(JsrBody(cpu, 0x9642, BattleMinionSpeedSet));
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0x9645, BattleMinionToFloor));
        LdaImm(cpu, 0x9648, FRAMES_A_STEP);
        GUEST_CALL(JsrBody(cpu, 0x964b, BattleMinionStep));
        GUEST_CALL(JsrBody(cpu, 0x964e, BattleMinionMove));
        GUEST_CALL(JsrBody(cpu, 0x9651, BattleMinionAtTeeRow));
        if (Bcs(cpu, 0x9654)) break;
        SLEEP(0x9656, 0);
        Bra(cpu, 0x965d);
    }
reached_tee_row:
    GUEST_CALL(JsrBody(cpu, 0x965f, BattleMinionToFloor));
    LdaAbsY(cpu, 0x9662, TASK_RETURN_PC);
    StaDp(cpu, 0x9665, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x9667, TASK_RETURN_BANK);
    StaDp(cpu, 0x966a, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x966c, TASK_ENTRY);
    }
}

/* $87:9673: Put the current small machine on the floor, the height of the boss, and end its
 * fall. Returns Y = task. */
static RecompReturn BattleMinionToFloor(CpuState *cpu) {
    LdyDp(cpu, 0x9673, DP_TASK);
    LdaAbs(cpu, 0x9675, BOSS_Z_FRACTION);
    StaAbsY(cpu, 0x9678, MINION_Z_FRACTION);
    LdaAbs(cpu, 0x967b, BOSS_Z_LEVEL);
    StaAbsY(cpu, 0x967e, MINION_Z_LEVEL);
    SetAbsY(cpu, 0x9681, MINION_VELOCITY_Z, 0);
    return Rts(cpu, 0x9687);
}

/* $87:9688: Y = task. Carry set when it has reached the middle of the tee's row or is past
 * it. */
static RecompReturn BattleMinionAtTeeRow(CpuState *cpu) {
    LdaAbs(cpu, 0x9688, TEE_Y);
    CmpAbsY(cpu, 0x968b, MINION_Y_CELL);
    if (!Bne(cpu, 0x968e)) {
        LdaImm(cpu, 0x9690, 0x8000);
        CmpAbsY(cpu, 0x9693, MINION_Y_FRACTION);
    }
    return Rts(cpu, 0x9696);
}

/* $87:9697: Y = task, MINION_DIRECTION = direction (0 to 4), MINION_SPEED_ROW = row of
 * speeds. Take the speed along X and Y from the tables. */
static RecompReturn BattleMinionSpeedSet(CpuState *cpu) {
    LdaAbsY(cpu, 0x9697, MINION_DIRECTION);
    AslA(cpu, 0x969a);
    AddAbsY(cpu, 0x969b, MINION_SPEED_ROW);
    LdaWordTable(cpu, 0x969f, MINION_SPEEDS_X);
    StaAbsY(cpu, 0x96a5, MINION_VELOCITY_X);
    LdaLongX(cpu, 0x96a8, MINION_SPEEDS_Y);
    StaAbsY(cpu, 0x96ac, MINION_VELOCITY_Y);
    return Rts(cpu, 0x96af);
}

/* $87:96D8: Y = task, A = frames per picture. Change between the two pictures of walking. */
static RecompReturn BattleMinionStep(CpuState *cpu) {
    DecTask(cpu, 0x96d8, MINION_STEP_TIME);
    if (!Beq(cpu, 0x96dc)) {
        CmpAbsY(cpu, 0x96de, MINION_STEP_TIME);
        if (Bcs(cpu, 0x96e1)) return Rts(cpu, 0x96f7);
    }
    StaAbsY(cpu, 0x96e3, MINION_STEP_TIME);
    LdaImm(cpu, 0x96e6, LAYOUT_MINION_WALKS_A);
    LdxAbsY(cpu, 0x96e9, TASK_LAYOUTS);
    CpxImm(cpu, 0x96ec, LAYOUT_MINION_WALKS_A);
    if (!Bne(cpu, 0x96ef)) LdaImm(cpu, 0x96f1, LAYOUT_MINION_WALKS_B);
    StaAbsY(cpu, 0x96f4, TASK_LAYOUTS);
    return Rts(cpu, 0x96f7);
}

/* $87:96F8: Y = task. Velocity = 0. */
static RecompReturn BattleMinionStop(CpuState *cpu) {
    SetAbsY(cpu, 0x96f8, MINION_VELOCITY_X, 0);
    StaAbsY(cpu, 0x96fe, MINION_VELOCITY_Y);
    StaAbsY(cpu, 0x9701, MINION_VELOCITY_Z);
    return Rts(cpu, 0x9704);
}

/* $87:9705: Y = task. Move by the velocity, not into the boss once it has landed. A vertical
 * speed also changes by gravity; zero means that it stays at its height. */
static RecompReturn BattleMinionMove(CpuState *cpu) {
    enum { OLD_PLACE = 0x00, INSIDE_X = 0x14, INSIDE_Y = 0x18, SIGN = 0xb0 };
    /* Keep the old place for the case that the boss is in the way. */
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsY(cpu, (uint16_t)(0x9705 + 5 * i), (uint16_t)(TASK_X_FRACTION + 128 * i));
        StaDp(cpu, (uint16_t)(0x9708 + 5 * i), (uint16_t)(OLD_PLACE + 2 * i));
    }
    /* Along X, with the sign carried on. */
    StzDp(cpu, 0x9719, SIGN);
    LdaAbsY(cpu, 0x971b, MINION_VELOCITY_X);
    if (!Bpl(cpu, 0x971e)) DecDp(cpu, 0x9720, SIGN);
    AddAbsY(cpu, 0x9722, TASK_X_FRACTION);
    StaAbsY(cpu, 0x9726, TASK_X_FRACTION);
    StaDp(cpu, 0x9729, INSIDE_X);
    LdaAbsY(cpu, 0x972b, TASK_X_CELL);
    AdcDp(cpu, 0x972e, SIGN);
    StaAbsY(cpu, 0x9730, TASK_X_CELL);
    StaDp(cpu, 0x9733, INSIDE_X + 2);
    /* Along Y. */
    StzDp(cpu, 0x9735, SIGN);
    LdaAbsY(cpu, 0x9737, MINION_VELOCITY_Y);
    if (!Bpl(cpu, 0x973a)) DecDp(cpu, 0x973c, SIGN);
    AddAbsY(cpu, 0x973e, MINION_Y_FRACTION);
    StaAbsY(cpu, 0x9742, MINION_Y_FRACTION);
    StaDp(cpu, 0x9745, INSIDE_Y);
    LdaAbsY(cpu, 0x9747, MINION_Y_CELL);
    AdcDp(cpu, 0x974a, SIGN);
    StaAbsY(cpu, 0x974c, MINION_Y_CELL);
    StaDp(cpu, 0x974f, INSIDE_Y + 2);
    /* In the air it may still be inside the boss. */
    LdaAbsY(cpu, 0x9751, MINION_STATE);
    if (!Beq(cpu, 0x9754)) {
        GUEST_CALL(JslBody(cpu, 0x9756, BattleInsideBoss));
        LdyDp(cpu, 0x975a, DP_TASK);
        if (!Bcc(cpu, 0x975c)) {
            /* Blocked: back to the old place. */
            for (unsigned i = 0; i < 4; ++i) {
                LdaDp(cpu, (uint16_t)(0x975e + 5 * i), (uint16_t)(OLD_PLACE + 2 * i));
                StaAbsY(cpu, (uint16_t)(0x9760 + 5 * i), (uint16_t)(TASK_X_FRACTION + 128 * i));
            }
        }
    }
    /* Along Z, with gravity. */
    StzDp(cpu, 0x9772, SIGN);
    LdaAbsY(cpu, 0x9774, MINION_VELOCITY_Z);
    if (!Beq(cpu, 0x9777)) {
        if (!Bpl(cpu, 0x9779)) DecDp(cpu, 0x977b, SIGN);
        AddAbsY(cpu, 0x977d, MINION_Z_FRACTION);
        StaAbsY(cpu, 0x9781, MINION_Z_FRACTION);
        LdaAbsY(cpu, 0x9784, MINION_Z_LEVEL);
        AdcDp(cpu, 0x9787, SIGN);
        StaAbsY(cpu, 0x9789, MINION_Z_LEVEL);
        LdaAbsY(cpu, 0x978c, MINION_VELOCITY_Z);
        AddLong(cpu, 0x978f, GRAVITY);
        StaAbsY(cpu, 0x9794, MINION_VELOCITY_Z);
    }
    return Rts(cpu, 0x9797);
}

/* $87:9798: Update routine: does it touch the ball? A ball in motion bounces off and sends
 * it away; a ball that waits is lost, and both small machines vanish. Nothing once it is
 * gone. */
static RecompReturn BattleMinionBallTest(CpuState *cpu) {
    enum { /* two balls, for the sphere test */
        BALL_X = 0x00, BALL_RADIUS = 0x0c, MASS_A = 0x0e, IN_X = 0x10, OBSTACLE_X = 0x20,
        OBSTACLE_RADIUS = 0x2c, MASS_B = 0x2e, OBJ_X = 0x30, OBJ_OUT_X = 0x36, OBJ_OUT_Y = 0x38,
    };
    LdaAbsY(cpu, 0x9798, MINION_STATE);
    CmpImm(cpu, 0x979b, MINION_GONE);
    if (!Bcc(cpu, 0x979e)) return Rtl(cpu, 0x97a0);
    /* Player 1's ball and this machine, as two balls of 5/32 of a cell. */
    for (unsigned i = 0; i < 6; ++i) {
        LdaAbs(cpu, (uint16_t)(0x97a1 + 5 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
        StaDp(cpu, (uint16_t)(0x97a4 + 5 * i), (uint16_t)(BALL_X + 2 * i));
    }
    SetDp(cpu, 0x97bf, BALL_RADIUS, CONTACT_RADIUS);
    for (unsigned i = 0; i < 6; ++i) {
        LdaAbsY(cpu, (uint16_t)(0x97c4 + 5 * i), (uint16_t)(TASK_X_FRACTION + 128 * i));
        StaDp(cpu, (uint16_t)(0x97c7 + 5 * i), (uint16_t)(OBSTACLE_X + 2 * i));
    }
    SetDp(cpu, 0x97e2, OBSTACLE_RADIUS, CONTACT_RADIUS);
    GUEST_CALL(JslGuest(cpu, 0x97e7, AT(KdcHleObstacleSphereTest)));
    if (!Bcc(cpu, 0x97eb)) {
        /* They touch. Both have the same mass. */
        LdyDp(cpu, 0x97ed, DP_TASK);
        SetDp(cpu, 0x97ef, MASS_A, 1);
        for (unsigned i = 0; i < 3; ++i) {
            LdaAbs(cpu, (uint16_t)(0x97f4 + 5 * i), (uint16_t)(PLAYER_VELOCITY_X + 4 * i));
            StaDp(cpu, (uint16_t)(0x97f7 + 5 * i), (uint16_t)(IN_X + 2 * i));
        }
        SetDp(cpu, 0x9803, MASS_B, 1);
        for (unsigned i = 0; i < 3; ++i) {
            LdaAbsY(cpu, (uint16_t)(0x9808 + 5 * i), (uint16_t)(MINION_VELOCITY_X + 128 * i));
            StaDp(cpu, (uint16_t)(0x980b + 5 * i), (uint16_t)(OBJ_X + 2 * i));
        }
        GUEST_CALL(JslGuest(cpu, 0x9817, AT(KdcHleObstacleSphereCollision)));
        /* The ball's present step ends here. */
        IncAbs(cpu, 0x981b, SHOT_CUT_SHORT);
        LdyDp(cpu, 0x981e, DP_TASK);
        LdaAbs(cpu, 0x9820, SHOT_STARTED);
        CmpImm(cpu, 0x9823, SHOT_RUNS);
        if (Bne(cpu, 0x9826)) goto waiting_ball_lost;
        /* The ball was moving: this machine rolls on at the speed it has been given, then
         * vanishes. */
        SetAbsY(cpu, 0x9828, TASK_RESUME_PC, (uint16_t)AT(BattleMinionKnocked));
        LdaDp(cpu, 0x982e, OBJ_OUT_X);
        StaAbsY(cpu, 0x9830, MINION_VELOCITY_X);
        LdaDp(cpu, 0x9833, OBJ_OUT_Y);
        StaAbsY(cpu, 0x9835, MINION_VELOCITY_Y);
        GUEST_CALL(PlaySound(cpu, 0x9838, SOUND_MINION_KNOCKED));
    }
    return Rtl(cpu, 0x983f);
waiting_ball_lost:
    /* The ball was waiting: the shot is lost. */
    SetAbsY(cpu, 0x9840, TASK_RESUME_PC, (uint16_t)AT(BattleMinionVanish));
    SetAbsY(cpu, 0x9846, MINION_STATE, MINION_GONE);
    /* The other machine vanishes too, if it has landed. */
    LdxAbsY(cpu, 0x984c, MINION_SIDE);
    IncAbsX(cpu, 0x984f, MINION_HIT_BALL);
    Txa(cpu, 0x9852);
    EorImm(cpu, 0x9853, 2);
    Tax(cpu, 0x9856);
    LdyAbsX(cpu, 0x9857, MINION_TASKS);
    if (!Bmi(cpu, 0x985a)) {
        LdaAbsY(cpu, 0x985c, MINION_STATE);
        if (!Beq(cpu, 0x985f)) {
            CmpImm(cpu, 0x9861, MINION_GONE);
            if (!Bcs(cpu, 0x9864)) {
                SetAbsY(cpu, 0x9866, TASK_RESUME_PC, (uint16_t)AT(BattleMinionVanish));
                SetAbsY(cpu, 0x986c, MINION_STATE, MINION_GONE);
            }
        }
    }
    return Rtl(cpu, 0x9872);
}

/* $87:9873: Draw routine: project its place on the course and draw it in the order of
 * BattleMinionBucket. */
static RecompReturn BattleMinionDraw(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (unsigned i = 0; i < 6; ++i) {
        LdaAbsY(cpu, (uint16_t)(0x9873 + 5 * i), (uint16_t)(TASK_X_FRACTION + 128 * i));
        StaDp(cpu, (uint16_t)(0x9876 + 5 * i), (uint16_t)(POINT_X + 2 * i));
    }
    /* The projection writes FELL_OUT, which belongs to the ball. */
    LdaAbs(cpu, 0x9891, FELL_OUT);
    Pha(cpu, 0x9894);
    GUEST_CALL(JslGuest(cpu, 0x9895, AT(KdcHleProjectPosition)));
    Pla(cpu, 0x9899);
    StaAbs(cpu, 0x989a, FELL_OUT);
    /* Draw order against the boss and the other machine. */
    LdyDp(cpu, 0x989d, DP_TASK);
    LdxAbsY(cpu, 0x989f, MINION_SIDE);
    JSR_AWAY(0x98a2, AT(BattleMinionBucket));
    LdyDp(cpu, 0x98a5, DP_TASK);
    StaAbsY(cpu, 0x98a7, TASK_SPRITE_BUCKET);
    LdaAbsY(cpu, 0x98aa, TASK_LAYOUTS);
    StaDp(cpu, 0x98ad, DP_LAYOUT);
    LdaAbs(cpu, 0x98af, WORLD_X);
    StaAbsY(cpu, 0x98b2, TASK_SCREEN_X);
    Tax(cpu, 0x98b5);
    LdaAbs(cpu, 0x98b6, COURSE_PIXEL_HEIGHT);
    SubAbs(cpu, 0x98b9, WORLD_Y);
    StaAbsY(cpu, 0x98bd, TASK_SCREEN_Y);
    Pha(cpu, 0x98c0);
    LdaAbsY(cpu, 0x98c1, TASK_SPRITE_BUCKET);
    Ply(cpu, 0x98c4);
    return JmlBody(cpu, 0x98c5, KdcHleSpriteSubmitWorld);
    }
}

/* $87:996B: X = side (0 or 2). A = sprite bucket of that small machine, by its place in
 * front of or behind the boss and the other one. */
static RecompReturn BattleMinionBucket(CpuState *cpu) {
    enum { CORNER_X = 0x48, CORNER_Y = 0x4c, BEFORE_BOSS = 0xb8, SIDE = 0xba };
    GUEST_RESUMABLE {
    StxDp(cpu, 0x996b, SIDE);
    /* Is it in front of the boss's right front corner? That counts two. */
    LdyAbsX(cpu, 0x996d, MINION_TASKS);
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsY(cpu, (uint16_t)(0x9970 + 5 * i), (uint16_t)(TASK_X_FRACTION + 128 * i));
        StaDp(cpu, (uint16_t)(0x9973 + 5 * i), (uint16_t)(PLACE + 2 * i));
    }
    LdaAbs(cpu, 0x9984, BOSS_X_FRACTION);
    AddLong(cpu, 0x9987, BOSS_HALF_WIDTH);
    StaDp(cpu, 0x998c, CORNER_X);
    LdaAbs(cpu, 0x998e, BOSS_X_CELL);
    AdcImm(cpu, 0x9991, 0);
    StaDp(cpu, 0x9994, CORNER_X + 2);
    LdaAbs(cpu, 0x9996, BOSS_Y_FRACTION);
    SubLong(cpu, 0x9999, BOSS_DEPTH_FRONT);
    StaDp(cpu, 0x999e, CORNER_Y);
    LdaAbs(cpu, 0x99a0, BOSS_Y_CELL);
    SbcImm(cpu, 0x99a3, 0);
    StaDp(cpu, 0x99a6, CORNER_Y + 2);
    JSR_AWAY(0x99a8, AT(IsBeforeCorner));
    AslA(cpu, 0x99ab);
    StaDp(cpu, 0x99ac, BEFORE_BOSS);
    /* Is it in front of the other machine? That counts one. */
    LdaDp(cpu, 0x99ae, SIDE);
    EorImm(cpu, 0x99b0, 2);
    Tax(cpu, 0x99b3);
    LdyAbsX(cpu, 0x99b4, MINION_TASKS);
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsY(cpu, (uint16_t)(0x99b7 + 5 * i), (uint16_t)(TASK_X_FRACTION + 128 * i));
        StaDp(cpu, (uint16_t)(0x99ba + 5 * i), (uint16_t)(CORNER_X + 2 * i));
    }
    JSR_AWAY(0x99cb, AT(IsBeforeCorner));
    AddDp(cpu, 0x99ce, BEFORE_BOSS);
    Tax(cpu, 0x99d1);
    LdaLongX(cpu, 0x99d2, MINION_BUCKETS);
    AndImm(cpu, 0x99d6, 0xff);
    return Rts(cpu, 0x99d9);
    }
}

/* $87:9A32: Native routine of a ball script: unless player 1's ball is moving in a shot,
 * whose own code does this, work out if terrain hides it, and store the bucket and the
 * objects in front of it. A bucket of 5 or more stays. */
static RecompReturn BallTerrainBucket(CpuState *cpu) {
    enum { DP_POINT_X = 0x48, DP_POINT_Y = 0x4a, DP_BUCKET = 0x4c };
    /* The shot orders a moving ball itself. */
    LdaAbs(cpu, 0x9a32, SHOT_STARTED);
    CmpImm(cpu, 0x9a35, SHOT_RUNS);
    if (!Bne(cpu, 0x9a38)) {
        LdaAbs(cpu, 0x9a3a, PLAYER_STOPPED);
        if (!Bne(cpu, 0x9a3d)) return Rtl(cpu, 0x9a3f);
    }
    /* Place on the course and on the screen, for the search among the terrain. */
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbs(cpu, (uint16_t)(0x9a40 + 5 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
        StaDp(cpu, (uint16_t)(0x9a43 + 5 * i), (uint16_t)(PLACE + 2 * i));
    }
    LdaAbs(cpu, 0x9a54, PLAYER_VIEW_X);
    StaDp(cpu, 0x9a57, DP_POINT_X);
    LdaAbs(cpu, 0x9a59, COURSE_PIXEL_HEIGHT);
    SubAbs(cpu, 0x9a5c, PLAYER_VIEW_Y);
    StaDp(cpu, 0x9a60, DP_POINT_Y);
    SetDp(cpu, 0x9a62, DP_BUCKET, 1);
    GUEST_CALL(JslGuest(cpu, 0x9a67, AT(KdcHleOccluderBucket)));
    /* Remember that something covers it. */
    Pha(cpu, 0x9a6b);
    LdaAbs(cpu, 0x9a6c, OCCLUDER_HIT_COUNT);
    OraAbs(cpu, 0x9a6f, PLAYER_OCCLUDER_HITS);
    StaAbs(cpu, 0x9a72, PLAYER_OCCLUDER_HITS);
    Pla(cpu, 0x9a75);
    LdxAbs(cpu, 0x9a76, BALL_BUCKET);
    CpxImm(cpu, 0x9a79, 5);
    if (!Bcs(cpu, 0x9a7c)) {
        StaAbs(cpu, 0x9a7e, PLAYER_PRIORITY);
        StaAbs(cpu, 0x9a81, BALL_BUCKET);
    }
    return Rtl(cpu, 0x9a84);
}

/* $87:9A85: The same for player 2's ball. */
static RecompReturn BallTerrainBucketPlayer2(CpuState *cpu) {
    enum { DP_POINT_X = 0x48, DP_POINT_Y = 0x4a, DP_BUCKET = 0x4c };
    /* Second ball, the same. */
    LdaAbs(cpu, 0x9a85, SHOT_STARTED);
    CmpImm(cpu, 0x9a88, SHOT_RUNS);
    if (!Bne(cpu, 0x9a8b)) {
        LdaAbs(cpu, 0x9a8d, PLAYER_2_STOPPED);
        if (!Bne(cpu, 0x9a90)) return Rtl(cpu, 0x9a92);
    }
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbs(cpu, (uint16_t)(0x9a93 + 5 * i), (uint16_t)(OTHER_PLAYER_X_FRACTION + 4 * i));
        StaDp(cpu, (uint16_t)(0x9a96 + 5 * i), (uint16_t)(PLACE + 2 * i));
    }
    LdaAbs(cpu, 0x9aa7, PLAYER_VIEW_X + PLAYER_2);
    StaDp(cpu, 0x9aaa, DP_POINT_X);
    LdaAbs(cpu, 0x9aac, COURSE_PIXEL_HEIGHT);
    SubAbs(cpu, 0x9aaf, PLAYER_VIEW_Y + PLAYER_2);
    StaDp(cpu, 0x9ab3, DP_POINT_Y);
    SetDp(cpu, 0x9ab5, DP_BUCKET, 1);
    GUEST_CALL(JslGuest(cpu, 0x9aba, AT(KdcHleOccluderBucket)));
    /* Remember that something covers it. */
    Pha(cpu, 0x9abe);
    LdaAbs(cpu, 0x9abf, OCCLUDER_HIT_COUNT);
    OraAbs(cpu, 0x9ac2, PLAYER_2_OCCLUDER_HITS);
    StaAbs(cpu, 0x9ac5, PLAYER_2_OCCLUDER_HITS);
    Pla(cpu, 0x9ac8);
    LdxAbs(cpu, 0x9ac9, BALL_BUCKET_TWO);
    CpxImm(cpu, 0x9acc, 5);
    if (!Bcs(cpu, 0x9acf)) {
        StaAbs(cpu, 0x9ad1, PLAYER_2_PRIORITY);
        StaAbs(cpu, 0x9ad4, BALL_BUCKET_TWO);
    }
    return Rtl(cpu, 0x9ad7);
}

const KdcRoutine kdc_battle_minions_routines[] = {
    { 0x879351, 3, 0, BattleMinionTask, RESUMES(0x935e, 0x93e1, 0x93fd, 0x941f, 0x9458, 0x9470,
        0x94bc, 0x94cf) },
    { 0x8794d9, 3, 0, BattleMinionLeave, NULL },
    { 0x8794ec, 3, 0, BattleMinionKnocked, RESUMES(0x9502) },
    { 0x87950b, 3, 0, BattleMinionVanish, RESUMES(0x9554) },
    { 0x8795ab, 0, 0, BattleMinionWalkStraight, RESUMES(0x95cc) },
    { 0x8795de, 0, 0, BattleMinionWalkAside, RESUMES(0x9606, 0x9637, 0x965d) },
    { 0x879673, 2, 0, BattleMinionToFloor, NULL },
    { 0x879688, 2, 0, BattleMinionAtTeeRow, NULL },
    { 0x879697, 2, 0, BattleMinionSpeedSet, NULL },
    { 0x8796d8, 2, 0, BattleMinionStep, NULL },
    { 0x8796f8, 2, 0, BattleMinionStop, NULL },
    { 0x879705, 2, 0, BattleMinionMove, NULL },
    { 0x879798, 3, 0, BattleMinionBallTest, NULL },
    { 0x879873, 3, 0, BattleMinionDraw, RESUMES(0x98a5) },
    { 0x87996b, 2, 0, BattleMinionBucket, RESUMES(0x99ab, 0x99ce) },
    { 0x879a32, 3, 0, BallTerrainBucket, NULL },
    { 0x879a85, 3, 0, BallTerrainBucketPlayer2, NULL },
};
const unsigned kdc_battle_minions_routine_count =
    sizeof(kdc_battle_minions_routines) / sizeof(kdc_battle_minions_routines[0]);
