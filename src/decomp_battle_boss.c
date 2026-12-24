/* The boss of the final battle: a machine in the shape of King Dedede, $87:85BD-$87:9194 and
 * $87:EA11-$87:EBE3.
 *
 * He drops into the course behind the starting line and Dedede climbs in. Then the machine
 * walks toward the tee. It has a place on the course like a ball (BOSS_X_FRACTION and on)
 * and one long task ($D9). That task takes a step every few frames, in turns a slow and a
 * quick gait, sends out small machines, and answers a hit: it is knocked back, but not over
 * the far edge, and blinks. The stage of the battle rises with time and makes all of it
 * faster. If the machine reaches the row of the tee, the player loses all lives. If its
 * strength is gone, it explodes and Dedede flies away.
 *
 * The machine is one large sprite whose moving parts are pictures. BOSS_PART_A to
 * BOSS_PART_C name the picture of each part; an odd number means that it still has to be
 * uploaded, which task $DB does, one part a frame. Dedede himself is drawn from a list of
 * poses that the course introduction uses too.
 *
 * The course of the battle is in src/decomp_final_battle.c, the small machines in
 * src/decomp_battle_minions.c.
 *
 * docs/final-battle.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_BUTTONS_PLAYER_2 = 0x61, BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88,
    SKY_SCROLL_VALUES = 0x1210, TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c,
    TASK_WORD_D = 0x549c, TASK_WORD_H = 0x551c, TASK_WORD_I = 0x559c, TASK_WORD_E = 0x561c,
    TASK_WORD_F = 0x569c, TASK_WORD_J = 0x571c, TASK_WORD_G = 0x579c, TASK_LAYOUTS = 0x5e1c,
    TASK_LOOPS = 0x631c, TASK_RETURN_PC = 0x641c, TASK_RETURN_BANK = 0x649c,
    BATTLE_STAGE = 0x69c4, WORLD_X = 0x6a82, WORLD_Y = 0x6a86, TEE_Y = 0x6b66,
    CELL_SHAPES = 0x6b90, COURSE_WIDTH = 0x8b92, SHOT_CUT_SHORT = 0xd74a, LIVES = 0xd7f4,
    EXTRA_COURSES = 0xeab9, BOSS_WON = 0xed0b, BOSS_BODY = 0xed11, BOSS_BODY_SECOND = 0xed13,
    BOSS_BODY_THIRD = 0xed15, BOSS_SHADOW = 0xed17, BOSS_BUCKET = 0xed19,
    BOSS_PICTURE_WANTED = 0xed1d, BOSS_PICTURE_SHOWN = 0xed20, BOSS_SCREEN_X = 0xed23,
    BOSS_SCREEN_Y = 0xed25, BOSS_SHADOW_X = 0xed27, BOSS_SHADOW_Y = 0xed29, BOSS_TASK = 0xed2b,
    BOSS_STRENGTH = 0xed2d, BOSS_X_FRACTION = 0xed2f, BOSS_X_CELL = 0xed31,
    BOSS_Y_FRACTION = 0xed33, BOSS_Y_CELL = 0xed35, BOSS_Z_FRACTION = 0xed37,
    BOSS_Z_LEVEL = 0xed39, BOSS_VELOCITY_X = 0xed3b, BOSS_VELOCITY_Y = 0xed3d,
    BOSS_VELOCITY_Z = 0xed3f, BOSS_READY = 0xed41, BOSS_HIT = 0xed47, BOSS_HIT_FORCE = 0xed49,
    BOSS_PART_A = 0xed4b, BOSS_PART_B = 0xed4d, BOSS_PART_C = 0xed4f, MINION_TASK = 0xed51,
    MINION_TASK_SECOND = 0xed53, STAGE_TIMES = 0x878951, MINION_INTERVALS = 0x878959,
    GAIT_STEPS = 0x878969, GAIT_DELAYS = 0x878979, MINION_KINDS = 0x878989,
    GAIT_SPEEDS = 0x878999, KNOCK_SPEEDS = 0x8789a9, KNOCK_BRAKES = 0x8789c9,
    MINION_TASK_TYPES = 0x878b7b, BOSS_ARMS = 0x878b7f, BOSS_PALETTES = 0x878b83,
    EXPLOSION_PLACES_X = 0x879216, EXPLOSION_PLACES_Y = 0x879226, BOSS_PART_UPLOADS = 0x87ea24,
    DEDEDE_POSES = 0x87ebe4, BOSS_DEPTH_FRONT = 0x87eee4, BOSS_DEPTH_BACK = 0x87eee6,

    /* Values. */
    MINION_GONE = 3, BATTLE_STAGES = 4, DEDEDE_POSE_COUNT = 0x24, BUTTON_X = 0x40,
    SOUND_BOSS_QUICK_STEP = 0x40, SOUND_BOSS_HIT = 0x41, SONG_BATTLE = 0x9a,
    SONG_BOSS_NEAR = 0x9b, SONG_BOSS_ENTERS = 0x9c, TASK_BATTLE_BOSS = 0xd9,
    TASK_BATTLE_HIT_FLASH = 0xda, TASK_BATTLE_BOSS_PARTS = 0xdb, TASK_BATTLE_EXPLOSION = 0xe0,
    MINION_VANISH_PC = 0x950b,
};

static RecompReturn BattleBossStop(CpuState *cpu);
static RecompReturn BattleBossMove(CpuState *cpu);
static RecompReturn BattleCameraShake(CpuState *cpu);
static RecompReturn BattleBossPartsUpload(CpuState *cpu);
static RecompReturn BattleDededeRise(CpuState *cpu);
static RecompReturn BattleDededeSink(CpuState *cpu);
static RecompReturn BattleDededeShift(CpuState *cpu);
static RecompReturn BattleDededeDraw(CpuState *cpu);

/* $87:85BD: Task $DE: the lives in the corner, the sky and the cycling colors of the battle.
 * All in its draw routine. */
static RecompReturn BattleDisplayTask(CpuState *cpu) {
    SetAbsY(cpu, 0x85bd, TASK_WORD_B, 0xffff);
    StaAbsY(cpu, 0x85c3, TASK_WORD_A);
    SetTaskDraw(cpu, 0x85c6, 0x8785e7);   /* BattleDisplayDraw */
    LdyDp(cpu, 0x85d2, DP_TASK);
    SetAbsY(cpu, 0x85d4, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0x85da, 0x8785d2);
    return Rtl(cpu, 0x85e6);
}

/* $87:85E7: Draw routine: every second frame move the sky by one line, draw the lives in two
 * digits with their panel, and every six frames set two colors, probably of the floor, to
 * the next step of a cycle. */
static RecompReturn BattleDisplayDraw(CpuState *cpu) {
    LdaAbs(cpu, 0x85e7, 0x4e);
    AndImm(cpu, 0x85ea, 1);
    if (!Beq(cpu, 0x85ed)) {
        /* One word of every entry in the sky's table, 224 lines. */
        LdaImm(cpu, 0x85ef, 0xa9fc);
        SubImm(cpu, 0x85f2, 0xa75c);
        Tax(cpu, 0x85f6);
        Sep(cpu, 0x85f7, 0x20);
        do {
            DecAbsX(cpu, 0x85f9, SKY_SCROLL_VALUES);
            Dex(cpu, 0x85fc);
            Dex(cpu, 0x85fd);
            Dex(cpu, 0x85fe);
        } while (Bpl(cpu, 0x85ff));
        Rep(cpu, 0x8601, 0x20);
    }
    /* The lives: two digits and the panel behind them. */
    LdaAbs(cpu, 0x8603, LIVES);
    GUEST_CALL(JslBody(cpu, 0x8606, 0x83, NumberToDigits));
    SetAbs(cpu, 0x860a, SPRITE_PRIORITY, 0);
    LdaDp(cpu, 0x8610, 0x43);
    AndImm(cpu, 0x8612, 0xff);
    LdaWordTable(cpu, 0x8615, 0x89b247);
    LdxImm(cpu, 0x861b, 0xdf);
    LdyImm(cpu, 0x861e, 0xc2);
    GUEST_CALL(JslGuest(cpu, 0x8621, 0x808b02));   /* KdcSpriteQueueEnqueueStaged */
    LdaDp(cpu, 0x8625, 0x44);
    AndImm(cpu, 0x8627, 0xff);
    LdaWordTable(cpu, 0x862a, 0x89b247);
    LdxImm(cpu, 0x8630, 0xe7);
    LdyImm(cpu, 0x8633, 0xc2);
    GUEST_CALL(JslGuest(cpu, 0x8636, 0x808b02));   /* KdcSpriteQueueEnqueueStaged */
    LdaImm(cpu, 0x863a, 0xc653);
    LdxImm(cpu, 0x863d, 0xd8);
    LdyImm(cpu, 0x8640, 0xc0);
    GUEST_CALL(JslGuest(cpu, 0x8643, 0x808b02));   /* KdcSpriteQueueEnqueueStaged */
    /* Time for the next colors? */
    LdyDp(cpu, 0x8647, DP_TASK);
    DecTask(cpu, 0x8649, TASK_WORD_B);
    if (!Bpl(cpu, 0x864d)) {
        LdaAbsY(cpu, 0x864f, TASK_WORD_A);
        IncA(cpu, 0x8652);
        for (;;) {
            StaAbsY(cpu, 0x8653, TASK_WORD_A);
            Tax(cpu, 0x8656);
            LdaLongX(cpu, 0x8657, 0x878689);
            AndImm(cpu, 0x865b, 0xff);
            CmpImm(cpu, 0x865e, 0xff);
            if (Bne(cpu, 0x8661)) break;
            LdaImm(cpu, 0x8663, 0);
            Bra(cpu, 0x8666);
        }
        /* Two colors a step. */
        AslA(cpu, 0x8668);
        LdaWordTable(cpu, 0x8669, 0x98edc4);
        StaAbs(cpu, 0x866f, 0x04e6);
        LdaLongX(cpu, 0x8672, 0x98edc6);
        StaAbs(cpu, 0x8676, 0x04f0);
        LdaImm(cpu, 0x8679, 1);
        OraAbs(cpu, 0x867c, 0xa0);
        StaAbs(cpu, 0x867f, 0xa0);
        SetAbsY(cpu, 0x8682, TASK_WORD_B, 5);
    }
    return Rtl(cpu, 0x8688);
}

/* $87:869B: Task $D9: the machine from the start of the battle to its end. TASK_WORD_B =
 * frames left of the stage, TASK_WORD_F = gait (0 or 2), TASK_WORD_J = steps left in it,
 * TASK_WORD_G = frames to the next step, TASK_WORD_H and TASK_WORD_I = the clock of the
 * small machines, TASK_WORD_C = braking after a hit. Goes on after the battle as the scene
 * of victory or defeat. */
static RecompReturn BattleBossTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Stage 0, at rest, slow gait. */
    StzAbs(cpu, 0x869b, BATTLE_STAGE);
    LdaLong(cpu, 0x869e, STAGE_TIMES);
    StaAbsY(cpu, 0x86a2, TASK_WORD_B);
    StzAbsX(cpu, 0x86a5, TASK_CLONE_PARENT);
    StzAbsX(cpu, 0x86a8, TASK_SPEED);
    GUEST_CALL(JsrBody(cpu, 0x86ab, BattleBossStop));
    StzAbs(cpu, 0x86ae, BOSS_READY);
    SetAbs(cpu, 0x86b1, BOSS_BUCKET, 4);
    StzAbsX(cpu, 0x86b7, TASK_WORD_H);
    /* The first small machine comes after MINION_INTERVALS. */
    LdaLong(cpu, 0x86ba, MINION_INTERVALS);
    StaAbsY(cpu, 0x86be, TASK_WORD_I);
    StzAbsX(cpu, 0x86c1, TASK_WORD_E);
    SetAbsY(cpu, 0x86c4, TASK_WORD_F, 0);
    LdaLong(cpu, 0x86ca, GAIT_STEPS);
    StaAbsY(cpu, 0x86ce, TASK_WORD_J);
    LdaLong(cpu, 0x86d1, GAIT_DELAYS);
    StaAbsY(cpu, 0x86d5, TASK_WORD_G);
    SetTaskUpdate(cpu, 0x86d8, 0x878a2c);   /* BattleBossUpdate */
    SetTaskDraw(cpu, 0x86e4, 0x878ac0);   /* BattleBossDraw */
    for (;;) {
        /* Not yet time for a step. */
        DecAbsX(cpu, 0x86f0, TASK_WORD_G);
        if (!Beq(cpu, 0x86f3)) {
            JmpAbs(cpu, 0x86f5);
        } else {
            /* Four bytes per stage: slow gait, quick gait. */
            LdaAbs(cpu, 0x86f8, BATTLE_STAGE);
            AslA(cpu, 0x86fb);
            AslA(cpu, 0x86fc);
            AddAbsY(cpu, 0x86fd, TASK_WORD_F);
            Tax(cpu, 0x8701);
            LdaLongX(cpu, 0x8702, GAIT_SPEEDS);
            StaAbs(cpu, 0x8706, BOSS_VELOCITY_Y);
            GUEST_CALL(JsrBody(cpu, 0x8709, BattleBossMove));
            if (!Bcc(cpu, 0x870c)) {
                /* The front is at the tee: the player has lost. */
                JmpAbs(cpu, 0x870e);
                break;
            }
            /* After so many steps change the gait. */
            LdyDp(cpu, 0x8711, DP_TASK);
            DecTask(cpu, 0x8713, TASK_WORD_J);
            if (!Bne(cpu, 0x8717)) {
                LdaAbsY(cpu, 0x8719, TASK_WORD_F);
                EorImm(cpu, 0x871c, 2);
                StaAbsY(cpu, 0x871f, TASK_WORD_F);
                LdaAbs(cpu, 0x8722, BATTLE_STAGE);
                AslA(cpu, 0x8725);
                AslA(cpu, 0x8726);
                AddAbsY(cpu, 0x8727, TASK_WORD_F);
                Tax(cpu, 0x872b);
                LdaLongX(cpu, 0x872c, GAIT_STEPS);
                StaAbsY(cpu, 0x8730, TASK_WORD_J);
                if (!Beq(cpu, 0x8733)) {
                    GUEST_CALL(PlaySound(cpu, 0x8735, SOUND_BOSS_QUICK_STEP));
                    LdyDp(cpu, 0x873c, DP_TASK);
                }
            }
            /* The time to the next step, and the pictures that go with the gait and with the
             * foot. */
            LdaAbs(cpu, 0x873e, BATTLE_STAGE);
            AslA(cpu, 0x8741);
            AslA(cpu, 0x8742);
            AddAbsY(cpu, 0x8743, TASK_WORD_F);
            Tax(cpu, 0x8747);
            LdaLongX(cpu, 0x8748, GAIT_DELAYS);
            StaAbsY(cpu, 0x874c, TASK_WORD_G);
            LdxImm(cpu, 0x874f, 1);
            LdaAbsY(cpu, 0x8752, TASK_WORD_F);
            if (!Beq(cpu, 0x8755)) LdxImm(cpu, 0x8757, 5);
            StxAbs(cpu, 0x875a, BOSS_PART_A);
            LdaAbsY(cpu, 0x875d, TASK_WORD_J);
            Pha(cpu, 0x8760);
            LdxImm(cpu, 0x8761, 7);
            LdyImm(cpu, 0x8764, 0xf);
            Pla(cpu, 0x8767);
            AndImm(cpu, 0x8768, 1);
            if (!Beq(cpu, 0x876b)) {
                LdxImm(cpu, 0x876d, 9);
                LdyImm(cpu, 0x8770, 0xd);
            }
            StxAbs(cpu, 0x8773, BOSS_PART_B);
            StyAbs(cpu, 0x8776, BOSS_PART_C);
            GUEST_CALL(JsrBody(cpu, 0x8779, BattleBossPartsUpload));
        }
        SLEEP(0x877c, 0);
        /* BOSS_HIT is set by the ball's step. */
        LdaAbs(cpu, 0x8783, BOSS_HIT);
        if (!Bne(cpu, 0x8786)) {
            JmpAbs(cpu, 0x8788);
            continue;
        }
        /* Take the force of the hit off the strength, half as much on the extra courses. */
        LdaAbs(cpu, 0x878b, BOSS_HIT_FORCE);
        LdyAbs(cpu, 0x878e, EXTRA_COURSES);
        if (!Beq(cpu, 0x8791)) LsrA(cpu, 0x8793);
        StaDp(cpu, 0x8794, 0xb0);
        LdaAbs(cpu, 0x8796, BOSS_STRENGTH);
        SubDp(cpu, 0x8799, 0xb0);
        if (!Bpl(cpu, 0x879c)) LdaImm(cpu, 0x879e, 0);
        StaAbs(cpu, 0x87a1, BOSS_STRENGTH);
        /* The flash, and the face and arms of a hit. */
        GUEST_CALL(CreateTask(cpu, 0x87a4, TASK_BATTLE_HIT_FLASH));
        SetAbsY(cpu, 0x87ab, TASK_WORD_B, 1);
        SetAbs(cpu, 0x87b1, BOSS_PART_A, 3);
        SetAbs(cpu, 0x87b7, BOSS_PART_B, 9);
        SetAbs(cpu, 0x87bd, BOSS_PART_C, 0x11);
        GUEST_CALL(JsrBody(cpu, 0x87c3, BattleBossPartsUpload));
        /* No strength left. */
        LdaAbs(cpu, 0x87c6, BOSS_STRENGTH);
        if (!Bne(cpu, 0x87c9)) {
            JmpAbs(cpu, 0x87cb);
            goto at_8f45;
        }
        GUEST_CALL(PlaySound(cpu, 0x87ce, SOUND_BOSS_HIT));
        LdyDp(cpu, 0x87d5, DP_TASK);
        /* Speed and braking of the knock-back, by stage and by force. */
        LdaAbs(cpu, 0x87d7, BATTLE_STAGE);
        AslA(cpu, 0x87da);
        AslA(cpu, 0x87db);
        AslA(cpu, 0x87dc);
        AddAbs(cpu, 0x87dd, BOSS_HIT_FORCE);
        Tax(cpu, 0x87e1);
        LdaLongX(cpu, 0x87e2, KNOCK_SPEEDS);
        StaAbs(cpu, 0x87e6, BOSS_VELOCITY_Y);
        LdaLongX(cpu, 0x87e9, KNOCK_BRAKES);
        StaAbsY(cpu, 0x87ed, TASK_WORD_C);
        do {
            GUEST_CALL(JsrBody(cpu, 0x87f0, BattleBossMove));
            /* Is there floor under his back? */
            LdaAbs(cpu, 0x87f3, BOSS_Y_FRACTION);
            AddLong(cpu, 0x87f6, BOSS_DEPTH_BACK);
            StaDp(cpu, 0x87fb, 0xb2);
            LdaAbs(cpu, 0x87fd, BOSS_Y_CELL);
            AdcImm(cpu, 0x8800, 0);
            AndImm(cpu, 0x8803, 0xff);
            StaDp(cpu, 0x8806, 0xb4);
            Xba(cpu, 0x8808);
            OraAbs(cpu, 0x8809, COURSE_WIDTH);
            StaLong(cpu, 0x880c, WRMPYA);
            LdaAbs(cpu, 0x8810, BOSS_X_CELL);
            AddLong(cpu, 0x8813, RDMPYL);
            Tax(cpu, 0x8818);
            LdaAbsX(cpu, 0x8819, CELL_SHAPES);
            AndImm(cpu, 0x881c, 0xff);
            if (!Bne(cpu, 0x881f)) {
                /* No: stop at the edge of the cell in front of the hole. */
                LdaDp(cpu, 0x8821, 0xb4);
                DecA(cpu, 0x8823);
                StaAbs(cpu, 0x8824, BOSS_Y_CELL);
                LdaImm(cpu, 0x8827, 0xffff);
                SubLong(cpu, 0x882a, BOSS_DEPTH_BACK);
                IncA(cpu, 0x882f);
                StaAbs(cpu, 0x8830, BOSS_Y_FRACTION);
            }
            SLEEP(0x8833, 0);
            /* Slow down until the movement ends. */
            LdaAbsY(cpu, 0x883a, TASK_WORD_C);
            StaDp(cpu, 0x883d, 0xb0);
            LdaAbs(cpu, 0x883f, BOSS_VELOCITY_Y);
            SubDp(cpu, 0x8842, 0xb0);
            StaAbs(cpu, 0x8845, BOSS_VELOCITY_Y);
        } while (Bpl(cpu, 0x8848));
        /* Blink three times, then walk on. */
        StzAbs(cpu, 0x884a, BOSS_VELOCITY_Y);
        SetAbs(cpu, 0x884d, BOSS_PART_A, 1);
        GUEST_CALL(JsrBody(cpu, 0x8853, BattleBossPartsUpload));
        SLEEP(0x8856, 5);
        SetAbs(cpu, 0x885d, BOSS_PART_A, 3);
        GUEST_CALL(JsrBody(cpu, 0x8863, BattleBossPartsUpload));
        SLEEP(0x8866, 2);
        SetAbs(cpu, 0x886d, BOSS_PART_A, 1);
        GUEST_CALL(JsrBody(cpu, 0x8873, BattleBossPartsUpload));
        SLEEP(0x8876, 5);
        SetAbs(cpu, 0x887d, BOSS_PART_A, 3);
        GUEST_CALL(JsrBody(cpu, 0x8883, BattleBossPartsUpload));
        SLEEP(0x8886, 2);
        SetAbs(cpu, 0x888d, BOSS_PART_A, 1);
        GUEST_CALL(JsrBody(cpu, 0x8893, BattleBossPartsUpload));
        SLEEP(0x8896, 5);
        SetAbs(cpu, 0x889d, BOSS_PART_A, 3);
        GUEST_CALL(JsrBody(cpu, 0x88a3, BattleBossPartsUpload));
        SLEEP(0x88a6, 9);
        /* The hit is over; the ball can hit again. */
        SetAbs(cpu, 0x88ad, BOSS_PART_A, 1);
        SetAbs(cpu, 0x88b3, BOSS_PART_C, 0xb);
        GUEST_CALL(JsrBody(cpu, 0x88b9, BattleBossPartsUpload));
        StzAbs(cpu, 0x88bc, BOSS_HIT);
        JmpAbs(cpu, 0x88bf);
    }
    /* The machine has reached the tee: no lives left, and the shot ends. */
    IncAbs(cpu, 0x88c2, BOSS_WON);
    StzAbs(cpu, 0x88c5, LIVES);
    IncAbs(cpu, 0x88c8, SHOT_CUT_SHORT);
    /* Make the small machines vanish, unless they already do. */
    LdxAbs(cpu, 0x88cb, MINION_TASK);
    if (!Bmi(cpu, 0x88ce)) {
        LdaAbsX(cpu, 0x88d0, TASK_WORD_B);
        CmpImm(cpu, 0x88d3, MINION_GONE);
        if (!Bcs(cpu, 0x88d6)) SetAbsX(cpu, 0x88d8, TASK_RESUME_PC, MINION_VANISH_PC);
    }
    LdxAbs(cpu, 0x88de, MINION_TASK_SECOND);
    if (!Bmi(cpu, 0x88e1)) {
        LdaAbsX(cpu, 0x88e3, TASK_WORD_B);
        CmpImm(cpu, 0x88e6, MINION_GONE);
        if (!Bcs(cpu, 0x88e9)) SetAbsX(cpu, 0x88eb, TASK_RESUME_PC, MINION_VANISH_PC);
    }
    /* March on the spot for ever. */
    LdyDp(cpu, 0x88f1, DP_TASK);
    Tyx(cpu, 0x88f3);
    SetAbsY(cpu, 0x88f4, TASK_WORD_F, 0xffff);
    StaAbsY(cpu, 0x88fa, TASK_WORD_J);
    SetTaskUpdate(cpu, 0x88fd, 0x8789e9);   /* BattleBossWonColors */
    SetTaskDraw(cpu, 0x8909, 0x878ac0);   /* BattleBossDraw */
    SetAbs(cpu, 0x8915, BOSS_PART_A, 1);
    for (;;) {
        /* One foot, eight frames. */
        SetAbs(cpu, 0x891b, BOSS_PART_B, 7);
        SetAbs(cpu, 0x8921, BOSS_PART_C, 0xf);
        GUEST_CALL(JsrBody(cpu, 0x8927, BattleBossPartsUpload));
        SLEEP(0x892a, 7);
        /* The other foot. */
        SetAbs(cpu, 0x8931, BOSS_PART_B, 9);
        SetAbs(cpu, 0x8937, BOSS_PART_C, 0xd);
        GUEST_CALL(JsrBody(cpu, 0x893d, BattleBossPartsUpload));
        SLEEP(0x8940, 7);
        GUEST_CALL(PlaySound(cpu, 0x8947, SOUND_BOSS_QUICK_STEP));
        JmpAbs(cpu, 0x894e);
    }
at_8f45:
    /* Defeat. Explosions until the scene of the battle gives the signal in word B. */
    LdyDp(cpu, 0x8f45, DP_TASK);
    SetAbsY(cpu, 0x8f47, TASK_WORD_B, 0);
    StaAbsY(cpu, 0x8f4d, TASK_WORD_A);
    SetTaskUpdate(cpu, 0x8f50, 0x87916b);   /* BattleExplosionsUpdate */
    SetAbsY(cpu, 0x8f5c, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x8f62, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x8f65, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x8f68, TASK_VELOCITY_Y_FRACTION);
    /* Make the small machines vanish. */
    LdyAbs(cpu, 0x8f6b, MINION_TASK);
    if (!Bmi(cpu, 0x8f6e)) {
        LdaAbsY(cpu, 0x8f70, TASK_WORD_B);
        CmpImm(cpu, 0x8f73, MINION_GONE);
        if (!Bcs(cpu, 0x8f76)) SetAbsY(cpu, 0x8f78, TASK_RESUME_PC, MINION_VANISH_PC);
    }
    LdyAbs(cpu, 0x8f7e, MINION_TASK_SECOND);
    if (!Bmi(cpu, 0x8f81)) {
        LdaAbsY(cpu, 0x8f83, TASK_WORD_B);
        CmpImm(cpu, 0x8f86, MINION_GONE);
        if (!Bcs(cpu, 0x8f89)) SetAbsY(cpu, 0x8f8b, TASK_RESUME_PC, MINION_VANISH_PC);
    }
    do {
        /* BattleRun moves the camera here first. */
        SLEEP(0x8f91, 0);
        LdaAbsY(cpu, 0x8f98, TASK_WORD_B);
    } while (Beq(cpu, 0x8f9b));
    /* Two and a half seconds more of explosions. */
    SLEEP(0x8f9d, 155);
    SetAbsY(cpu, 0x8fa4, TASK_CALLBACK_PC, 0);
    SLEEP(0x8faa, 9);
    /* The machine is gone; Dedede stands in its place. */
    StzAbs(cpu, 0x8fb1, BOSS_PICTURE_SHOWN);
    SetTaskDraw(cpu, 0x8fb4, 0x87917e);   /* BattleDefeatDededeDraw */
    LdaAbs(cpu, 0x8fc0, BOSS_SCREEN_X);
    StaAbsY(cpu, 0x8fc3, TASK_X);
    StaAbs(cpu, 0x8fc6, BOSS_SHADOW_X);
    LdaAbs(cpu, 0x8fc9, BOSS_SCREEN_Y);
    StaAbsY(cpu, 0x8fcc, TASK_Y);
    StaAbs(cpu, 0x8fcf, BOSS_SHADOW_Y);
    LdaImm(cpu, 0x8fd2, 0x1b);
    JSL_AWAY(0x8fd5, 0x80d2fe);   /* PaletteLoad */
    LdyDp(cpu, 0x8fd9, DP_TASK);
    /* He flickers between two poses, faster and faster: high byte = times, low byte = frames
     * of the first pose. */
    LdxImm(cpu, 0x8fdb, 0x801);
    SetTaskReturn(cpu, 0x8fde, 0x878fee);
    JmpLong(cpu, 0x8fea, 0x87);
    goto at_911a;
case 0x8fee:
    LdxImm(cpu, 0x8fee, 0x602);
    SetTaskReturn(cpu, 0x8ff1, 0x879001);
    JmpLong(cpu, 0x8ffd, 0x87);
    goto at_911a;
case 0x9001:
    LdxImm(cpu, 0x9001, 0x404);
    SetTaskReturn(cpu, 0x9004, 0x879014);
    JmpLong(cpu, 0x9010, 0x87);
    goto at_911a;
case 0x9014:
    LdxImm(cpu, 0x9014, 0x206);
    SetTaskReturn(cpu, 0x9017, 0x879027);
    JmpLong(cpu, 0x9023, 0x87);
    goto at_911a;
case 0x9027:
    LdxImm(cpu, 0x9027, 0x206);
    SetTaskReturn(cpu, 0x902a, 0x87903a);
    JmpLong(cpu, 0x9036, 0x87);
    goto at_911a;
    /* He comes to rest. */
case 0x903a:
    SetAbs(cpu, 0x903a, BOSS_PICTURE_WANTED, 0x15);
    GUEST_CALL(JsrBody(cpu, 0x9040, BattleDededeRise));
    SLEEP(0x9043, 7);
    SetAbs(cpu, 0x904a, BOSS_PICTURE_WANTED, 0x23);
    GUEST_CALL(JsrBody(cpu, 0x9050, BattleDededeSink));
    SLEEP(0x9053, 0);
    SetAbs(cpu, 0x905a, BOSS_PICTURE_WANTED, 0x15);
    GUEST_CALL(JsrBody(cpu, 0x9060, BattleDededeRise));
    SLEEP(0x9063, 31);
    /* Another pose, then he sinks 24 lines. */
    SetAbs(cpu, 0x906a, BOSS_PICTURE_WANTED, 0x16);
    SLEEP(0x9070, 7);
    SetAbs(cpu, 0x9077, BOSS_PICTURE_WANTED, 0x15);
    SLEEP(0x907d, 7);
    SetAbsY(cpu, 0x9084, TASK_VELOCITY_Y_FRACTION, 0x8000);
    SetAbsY(cpu, 0x908a, TASK_VELOCITY_Y, 1);
    SLEEP(0x9090, 15);
    SetAbsY(cpu, 0x9097, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x909d, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x90a0, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x90a3, TASK_VELOCITY_Y_FRACTION);
    /* Eight times two poses of four frames each. */
    SetAbsY(cpu, 0x90a6, TASK_LOOPS, 8);
    for (;;) {
        SetAbs(cpu, 0x90ac, BOSS_PICTURE_WANTED, 0x18);
        SLEEP(0x90b2, 3);
        SetAbs(cpu, 0x90b9, BOSS_PICTURE_WANTED, 0x19);
        SLEEP(0x90bf, 3);
        DecTask(cpu, 0x90c6, TASK_LOOPS);
        if (Beq(cpu, 0x90ca)) break;
        JmpAbs(cpu, 0x90cc);
    }
    /* Two more poses, then he flies up and away at four lines a frame. */
    SetAbs(cpu, 0x90cf, BOSS_PICTURE_WANTED, 0x10);
    SLEEP(0x90d5, 31);
    SetAbs(cpu, 0x90dc, BOSS_PICTURE_WANTED, 0xd);
    SLEEP(0x90e2, 15);
    SetAbsY(cpu, 0x90e9, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x90ef, TASK_VELOCITY_Y, 0xfffc);
    SetAbs(cpu, 0x90f5, BOSS_PICTURE_WANTED, 0xf);
    SLEEP(0x90fb, 59);
    /* Tell the scene of the battle that this is over. */
    IncAbsX(cpu, 0x9102, TASK_WORD_B);
    LdyDp(cpu, 0x9105, DP_TASK);
    SetAbsY(cpu, 0x9107, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0x910d, 0x879105);
    return Rtl(cpu, 0x9119);
at_911a:
    /* A subroutine of the task: X = times and frames, returns to TASK_RETURN_PC. */
    Txa(cpu, 0x911a);
    Xba(cpu, 0x911b);
    AndImm(cpu, 0x911c, 0xff);
    StaAbsY(cpu, 0x911f, TASK_WORD_C);
    Txa(cpu, 0x9122);
    AndImm(cpu, 0x9123, 0xff);
    StaAbsY(cpu, 0x9126, TASK_WORD_D);
    do {
        /* The first pose is taller and is drawn higher. */
        SetAbs(cpu, 0x9129, BOSS_PICTURE_WANTED, 0x15);
        GUEST_CALL(JsrBody(cpu, 0x912f, BattleDededeRise));
        LdaAbsY(cpu, 0x9132, TASK_WORD_D);
        JSL_AWAY(0x9135, 0x80e445);   /* TaskSleep */
        SetAbs(cpu, 0x9139, BOSS_PICTURE_WANTED, 0x23);
        GUEST_CALL(JsrBody(cpu, 0x913f, BattleDededeSink));
        SLEEP(0x9142, 0);
        DecAbsX(cpu, 0x9149, TASK_WORD_C);
    } while (Bne(cpu, 0x914c));
    LdaAbsY(cpu, 0x914e, TASK_RETURN_PC);
    StaDp(cpu, 0x9151, 0xde);
    LdaAbsY(cpu, 0x9153, TASK_RETURN_BANK);
    StaDp(cpu, 0x9156, 0xe0);
    return JmlAway(cpu, 0x9158, 0x1ede);
    }
}

/* $87:89E9: Update routine after the machine has won: every two frames set one color to the
 * next step, probably that of the starting line, which turns red. */
static RecompReturn BattleBossWonColors(CpuState *cpu) {
    DecAbsX(cpu, 0x89e9, TASK_WORD_F);
    if (!Bpl(cpu, 0x89ec)) {
        /* The next step; $FF starts over. */
        LdaAbsY(cpu, 0x89ee, TASK_WORD_J);
        IncA(cpu, 0x89f1);
        for (;;) {
            StaAbsY(cpu, 0x89f2, TASK_WORD_J);
            Tax(cpu, 0x89f5);
            LdaLongX(cpu, 0x89f6, 0x878a20);
            AndImm(cpu, 0x89fa, 0xff);
            CmpImm(cpu, 0x89fd, 0xff);
            if (Bne(cpu, 0x8a00)) break;
            LdaImm(cpu, 0x8a02, 0);
            Bra(cpu, 0x8a05);
        }
        LdaWordTable(cpu, 0x8a07, 0x98ede4);
        StaAbs(cpu, 0x8a0d, 0x04ec);
        LdaImm(cpu, 0x8a10, 1);
        OraAbs(cpu, 0x8a13, 0xa0);
        StaAbs(cpu, 0x8a16, 0xa0);
        SetAbsY(cpu, 0x8a19, TASK_WORD_F, 1);
    }
    return Rtl(cpu, 0x8a1f);
}

/* $87:8A2C: Update routine: advance the stage of the battle when its time is over, and send
 * out a small machine when one is due and not both are out. X on the second pad flips a
 * switch in TASK_SPEED that nothing reads, probably left over from testing. */
static RecompReturn BattleBossUpdate(CpuState *cpu) {
    /* The last stage lasts until the end. */
    DecAbsX(cpu, 0x8a2c, TASK_WORD_B);
    if (!Bne(cpu, 0x8a2f)) {
        LdaAbs(cpu, 0x8a31, BATTLE_STAGE);
        IncA(cpu, 0x8a34);
        CmpImm(cpu, 0x8a35, BATTLE_STAGES);
        if (!Bcs(cpu, 0x8a38)) {
            StaAbs(cpu, 0x8a3a, BATTLE_STAGE);
            LdaWordTable(cpu, 0x8a3d, STAGE_TIMES);
            StaAbsY(cpu, 0x8a43, TASK_WORD_B);
        }
    }
    /* Count the time of the other arms. */
    LdaAbsY(cpu, 0x8a46, TASK_WORD_E);
    DecA(cpu, 0x8a49);
    if (!Bmi(cpu, 0x8a4a)) StaAbsY(cpu, 0x8a4c, TASK_WORD_E);
    DecAbsX(cpu, 0x8a4f, TASK_WORD_I);
    if (!Bne(cpu, 0x8a52)) {
        /* Word H stays 0, so the interval is always the first of the table. */
        LdxAbsY(cpu, 0x8a54, TASK_WORD_H);
        LdaLongX(cpu, 0x8a57, MINION_INTERVALS);
        StaAbsY(cpu, 0x8a5b, TASK_WORD_I);
        /* With no machine out, take either side by chance. */
        LdaAbs(cpu, 0x8a5e, MINION_TASK);
        CmpAbs(cpu, 0x8a61, MINION_TASK_SECOND);
        if (!Bne(cpu, 0x8a64)) {
            GUEST_CALL(JslGuest(cpu, 0x8a66, 0x8087dd));   /* KdcHleRandom */
            AndImm(cpu, 0x8a6a, 2);
            Tax(cpu, 0x8a6d);
            Bra(cpu, 0x8a6e);
        } else {
            /* One is out: take the other side. */
            LdxImm(cpu, 0x8a70, 0);
            LdaAbs(cpu, 0x8a73, MINION_TASK);
            if (!Bmi(cpu, 0x8a76)) {
                LdxImm(cpu, 0x8a78, 2);
                LdaAbs(cpu, 0x8a7b, MINION_TASK_SECOND);
                if (!Bmi(cpu, 0x8a7e)) {
                    Bra(cpu, 0x8a80);
                    goto at_8aae;
                }
            }
        }
        /* Kind of path and row of speeds depend on the stage. */
        LdaLongX(cpu, 0x8a82, MINION_TASK_TYPES);
        Phx(cpu, 0x8a86);
        GUEST_CALL(JslGuest(cpu, 0x8a87, 0x80dfba));   /* KdcHleTaskCreate */
        Plx(cpu, 0x8a8b);
        Tya(cpu, 0x8a8c);
        StaAbsX(cpu, 0x8a8d, MINION_TASK);
        LdaAbs(cpu, 0x8a90, BATTLE_STAGE);
        AslA(cpu, 0x8a93);
        LdaWordTable(cpu, 0x8a94, MINION_KINDS);
        StaAbsY(cpu, 0x8a9a, TASK_WORD_A);
        LdaLongX(cpu, 0x8a9d, 0x87898b);
        StaAbsY(cpu, 0x8aa1, TASK_WORD_C);
        LdyDp(cpu, 0x8aa4, DP_TASK);
        SetAbsY(cpu, 0x8aa6, TASK_WORD_E, 0x3c);
        LdyDp(cpu, 0x8aac, DP_TASK);
    }
at_8aae:
    /* Left over: nothing reads this switch. */
    LdaAbs(cpu, 0x8aae, PAD_BUTTONS_PLAYER_2);
    AndImm(cpu, 0x8ab1, BUTTON_X);
    if (!Beq(cpu, 0x8ab4)) {
        LdaAbsY(cpu, 0x8ab6, TASK_SPEED);
        EorImm(cpu, 0x8ab9, 1);
        StaAbsY(cpu, 0x8abc, TASK_SPEED);
    }
    return Rtl(cpu, 0x8abf);
}

/* $87:8AC0: Draw routine: change the music when the machine comes near the tee or is driven
 * off again, load the palette for its strength, and draw body and arms at its place on the
 * course. For 60 frames after a small machine was sent out it shows other arms. */
static RecompReturn BattleBossDraw(CpuState *cpu) {
    /* Near: until he is six rows away again. */
    LdaAbsY(cpu, 0x8ac0, TASK_CLONE_PARENT);
    if (!Beq(cpu, 0x8ac3)) {
        LdaAbs(cpu, 0x8ac5, TEE_Y);
        AddImm(cpu, 0x8ac8, 6);
        CmpAbs(cpu, 0x8acc, BOSS_Y_CELL);
        if (!Bne(cpu, 0x8acf)) {
            StzAbsX(cpu, 0x8ad1, TASK_CLONE_PARENT);
            LdaAbs(cpu, 0x8ad4, LIVES);
            if (!Beq(cpu, 0x8ad7)) {
                GUEST_CALL(PlayMusic(cpu, 0x8ad9, SONG_BATTLE));
                Bra(cpu, 0x8ae0);
            }
        }
    } else {
        /* Far: until he is within three rows. */
        LdaAbs(cpu, 0x8ae2, TEE_Y);
        AddImm(cpu, 0x8ae5, 3);
        CmpAbs(cpu, 0x8ae9, BOSS_Y_CELL);
        if (!Bne(cpu, 0x8aec)) {
            IncAbsX(cpu, 0x8aee, TASK_CLONE_PARENT);
            LdaAbs(cpu, 0x8af1, LIVES);
            if (!Beq(cpu, 0x8af4)) {
                GUEST_CALL(PlayMusic(cpu, 0x8af6, SONG_BOSS_NEAR));
            }
        }
    }
    /* Seven palettes, one for each four points of strength. */
    LdaAbs(cpu, 0x8afd, BOSS_STRENGTH);
    LsrA(cpu, 0x8b00);
    LsrA(cpu, 0x8b01);
    LdaWordTable(cpu, 0x8b02, BOSS_PALETTES);
    Tax(cpu, 0x8b08);
    LdaImm(cpu, 0x8b09, 0x20);
    LdyImm(cpu, 0x8b0c, 0xf0);
    GUEST_CALL(JslGuest(cpu, 0x8b0f, 0x8090c8));   /* KdcHlePaletteCopy */
    /* Project his place on the course to the screen. */
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbs(cpu, (uint16_t)(0x8b13 + 5 * i), (uint16_t)(BOSS_X_FRACTION + 2 * i));
        StaDp(cpu, (uint16_t)(0x8b16 + 5 * i), (uint16_t)(0x40 + 2 * i));
    }
    LdaAbs(cpu, 0x8b27, BOSS_Z_FRACTION);
    AddImm(cpu, 0x8b2a, 0);
    StaDp(cpu, 0x8b2e, 0x48);
    LdaAbs(cpu, 0x8b30, BOSS_Z_LEVEL);
    AdcImm(cpu, 0x8b33, 0);
    StaDp(cpu, 0x8b36, 0x4a);
    GUEST_CALL(JslGuest(cpu, 0x8b38, 0x81a4c6));   /* KdcHleProjectPosition */
    LdaAbs(cpu, 0x8b3c, WORLD_X);
    StaAbs(cpu, 0x8b3f, BOSS_SCREEN_X);
    LdaAbs(cpu, 0x8b42, SCREEN_FLIP_HEIGHT);
    SubAbs(cpu, 0x8b45, WORLD_Y);
    StaAbs(cpu, 0x8b49, BOSS_SCREEN_Y);
    SetDp(cpu, 0x8b4c, 0xc0, 0xc4f0);
    LdxAbs(cpu, 0x8b51, BOSS_SCREEN_X);
    LdyAbs(cpu, 0x8b54, BOSS_SCREEN_Y);
    LdaAbs(cpu, 0x8b57, BOSS_BUCKET);
    GUEST_CALL(JslGuest(cpu, 0x8b5a, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    /* The arms, one of two pictures. */
    LdyDp(cpu, 0x8b5e, DP_TASK);
    LdxAbsY(cpu, 0x8b60, TASK_WORD_E);
    if (!Beq(cpu, 0x8b63)) LdxImm(cpu, 0x8b65, 2);
    LdaLongX(cpu, 0x8b68, BOSS_ARMS);
    StaDp(cpu, 0x8b6c, 0xc0);
    LdxAbs(cpu, 0x8b6e, BOSS_SCREEN_X);
    LdyAbs(cpu, 0x8b71, BOSS_SCREEN_Y);
    LdaAbs(cpu, 0x8b74, BOSS_BUCKET);
    JmpLong(cpu, 0x8b77, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $87:8B91: Velocity = 0. */
static RecompReturn BattleBossStop(CpuState *cpu) {
    StzAbs(cpu, 0x8b91, BOSS_VELOCITY_X);
    StzAbs(cpu, 0x8b94, BOSS_VELOCITY_Y);
    StzAbs(cpu, 0x8b97, BOSS_VELOCITY_Z);
    return Rts(cpu, 0x8b9a);
}

/* $87:8B9B: Move the machine by its velocity. Carry set, without moving, when its front has
 * reached the row of the tee. Returns Y = task. */
static RecompReturn BattleBossMove(CpuState *cpu) {
    /* The front edge plus half a depth. */
    LdaAbs(cpu, 0x8b9b, BOSS_Y_FRACTION);
    SubLong(cpu, 0x8b9e, BOSS_DEPTH_FRONT);
    StaDp(cpu, 0x8ba3, 0xb2);
    LdaAbs(cpu, 0x8ba5, BOSS_Y_CELL);
    SbcImm(cpu, 0x8ba8, 0);
    StaDp(cpu, 0x8bab, 0xb4);
    LdaLong(cpu, 0x8bad, BOSS_DEPTH_FRONT);
    LsrA(cpu, 0x8bb1);
    StaDp(cpu, 0x8bb2, 0xb0);
    LdaDp(cpu, 0x8bb4, 0xb2);
    SubDp(cpu, 0x8bb6, 0xb0);
    StaDp(cpu, 0x8bb9, 0xb2);
    LdaDp(cpu, 0x8bbb, 0xb4);
    SbcImm(cpu, 0x8bbd, 0);
    StaDp(cpu, 0x8bc0, 0xb4);
    CmpAbs(cpu, 0x8bc2, TEE_Y);
    if (!Bne(cpu, 0x8bc5)) {
        LdyDp(cpu, 0x8bc7, DP_TASK);
        Sec(cpu, 0x8bc9);
        return Rts(cpu, 0x8bca);
    }
    /* X, Y, Z: fraction and cell, with the sign carried on. */
    StzDp(cpu, 0x8bcb, 0xb0);
    LdaAbs(cpu, 0x8bcd, BOSS_VELOCITY_X);
    if (!Bpl(cpu, 0x8bd0)) DecDp(cpu, 0x8bd2, 0xb0);
    AddAbs(cpu, 0x8bd4, BOSS_X_FRACTION);
    StaAbs(cpu, 0x8bd8, BOSS_X_FRACTION);
    LdaAbs(cpu, 0x8bdb, BOSS_X_CELL);
    AdcDp(cpu, 0x8bde, 0xb0);
    StaAbs(cpu, 0x8be0, BOSS_X_CELL);
    StzDp(cpu, 0x8be3, 0xb0);
    LdaAbs(cpu, 0x8be5, BOSS_VELOCITY_Y);
    if (!Bpl(cpu, 0x8be8)) DecDp(cpu, 0x8bea, 0xb0);
    AddAbs(cpu, 0x8bec, BOSS_Y_FRACTION);
    StaAbs(cpu, 0x8bf0, BOSS_Y_FRACTION);
    LdaAbs(cpu, 0x8bf3, BOSS_Y_CELL);
    AdcDp(cpu, 0x8bf6, 0xb0);
    StaAbs(cpu, 0x8bf8, BOSS_Y_CELL);
    StzDp(cpu, 0x8bfb, 0xb0);
    LdaAbs(cpu, 0x8bfd, BOSS_VELOCITY_Z);
    if (!Bpl(cpu, 0x8c00)) DecDp(cpu, 0x8c02, 0xb0);
    AddAbs(cpu, 0x8c04, BOSS_Z_FRACTION);
    StaAbs(cpu, 0x8c08, BOSS_Z_FRACTION);
    LdaAbs(cpu, 0x8c0b, BOSS_Z_LEVEL);
    AdcDp(cpu, 0x8c0e, 0xb0);
    StaAbs(cpu, 0x8c10, BOSS_Z_LEVEL);
    Clc(cpu, 0x8c13);
    return Rts(cpu, 0x8c14);
}

/* $87:8C15: Task $DA: the flash where the ball has hit the machine, four pictures.
 * TASK_WORD_B = 1 keeps the machine in the colors of a hit for the first four frames. */
static RecompReturn BattleHitFlashTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* At the ball, in front of the machine. */
    LdaAbs(cpu, 0x8c15, BALL_COURSE_X);
    StaAbsY(cpu, 0x8c18, TASK_X);
    LdaAbs(cpu, 0x8c1b, SCREEN_FLIP_HEIGHT);
    SubAbs(cpu, 0x8c1e, BALL_COURSE_Y);
    StaAbsY(cpu, 0x8c22, TASK_Y);
    LdaAbs(cpu, 0x8c25, BOSS_BUCKET);
    DecA(cpu, 0x8c28);
    AndImm(cpu, 0x8c29, 7);
    StaAbsY(cpu, 0x8c2c, TASK_SPRITE_BUCKET);
    SetTaskDraw(cpu, 0x8c2f, 0x878c7f);   /* BattleHitFlashDraw */
    SetAbsY(cpu, 0x8c3b, TASK_LAYOUTS, 0xc5ae);
    SLEEP(0x8c41, 3);
    /* The palette for its strength comes back. */
    StzAbsX(cpu, 0x8c48, TASK_WORD_B);
    SLEEP(0x8c4b, 0);
    SetAbsY(cpu, 0x8c52, TASK_LAYOUTS, 0xc5cc);
    SLEEP(0x8c58, 1);
    SetAbsY(cpu, 0x8c5f, TASK_LAYOUTS, 0xc5ea);
    SLEEP(0x8c65, 1);
    SetAbsY(cpu, 0x8c6c, TASK_LAYOUTS, 0xc608);
    SLEEP(0x8c72, 1);
    LdyDp(cpu, 0x8c79, DP_TASK);
    JmpLong(cpu, 0x8c7b, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $87:8C7F: Draw routine of the flash; also loads the palette of a hit while TASK_WORD_B is
 * set. */
static RecompReturn BattleHitFlashDraw(CpuState *cpu) {
    LdaAbsY(cpu, 0x8c7f, TASK_WORD_B);
    if (!Beq(cpu, 0x8c82)) {
        GUEST_CALL(CopyPalette(cpu, 0x8c84, 0x20, 0xeb84, 0xf0));
    }
    LdyDp(cpu, 0x8c91, DP_TASK);
    LdaAbsY(cpu, 0x8c93, TASK_LAYOUTS);
    StaDp(cpu, 0x8c96, 0xc0);
    LdxAbsY(cpu, 0x8c98, TASK_X);
    LdaAbsY(cpu, 0x8c9b, TASK_SPRITE_BUCKET);
    Pha(cpu, 0x8c9e);
    LdaAbsY(cpu, 0x8c9f, TASK_Y);
    Tay(cpu, 0x8ca2);
    Pla(cpu, 0x8ca3);
    JmpLong(cpu, 0x8ca4, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $87:8CA8: Task $DF: Dedede drops from the sky, strikes some poses, jumps up and away, and
 * comes down again in the machine. The ground shakes, the arms move, and the boss task takes
 * over. Sets BOSS_READY. */
static RecompReturn BattleEntranceTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0x8ca8, BOSS_READY);
    /* In the middle of the screen at the top; the shadow is where he lands. */
    LdaAbs(cpu, 0x8cab, BG_SCROLL_X);
    AddImm(cpu, 0x8cae, 0x80);
    StaAbsY(cpu, 0x8cb2, TASK_X);
    StaAbs(cpu, 0x8cb5, BOSS_SHADOW_X);
    LdaAbs(cpu, 0x8cb8, BG_SCROLL_Y);
    AddImm(cpu, 0x8cbb, 0);
    StaAbsY(cpu, 0x8cbf, TASK_Y);
    AddImm(cpu, 0x8cc2, 0x6e);
    StaAbs(cpu, 0x8cc6, BOSS_SHADOW_Y);
    LdaImm(cpu, 0x8cc9, 0x1b);
    JSL_AWAY(0x8ccc, 0x80d2fe);   /* PaletteLoad */
    LdyDp(cpu, 0x8cd0, DP_TASK);
    SetTaskDraw(cpu, 0x8cd2, 0x878e96);   /* BattleEntranceDededeDraw */
    SetAbsY(cpu, 0x8cde, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x8ce4, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x8ce7, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x8cea, TASK_VELOCITY_Y_FRACTION);
    StzAbs(cpu, 0x8ced, BOSS_PICTURE_SHOWN);
    /* Fall at three lines a frame. */
    SetAbs(cpu, 0x8cf0, BOSS_PICTURE_WANTED, 0xe);
    SetAbsY(cpu, 0x8cf6, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x8cfc, TASK_VELOCITY_Y, 3);
    SLEEP(0x8d02, 36);
    /* Landed. */
    GUEST_CALL(PlaySound(cpu, 0x8d09, 0x3b));
    LdyDp(cpu, 0x8d10, DP_TASK);
    SetAbsY(cpu, 0x8d12, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x8d18, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x8d1b, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x8d1e, TASK_VELOCITY_Y_FRACTION);
    SetAbs(cpu, 0x8d21, BOSS_PICTURE_WANTED, 0xd);
    SLEEP(0x8d27, 5);
    /* Some poses. */
    SetAbs(cpu, 0x8d2e, BOSS_PICTURE_WANTED, 0x1a);
    SLEEP(0x8d34, 31);
    SetAbs(cpu, 0x8d3b, BOSS_PICTURE_WANTED, 0xb);
    SLEEP(0x8d41, 15);
    SetAbs(cpu, 0x8d48, BOSS_PICTURE_WANTED, 0xc);
    SLEEP(0x8d4e, 7);
    SetAbs(cpu, 0x8d55, BOSS_PICTURE_WANTED, 1);
    SLEEP(0x8d5b, 5);
    /* The music of the battle begins. */
    GUEST_CALL(PlayMusic(cpu, 0x8d62, SONG_BOSS_ENTERS));
    GUEST_CALL(JslGuest(cpu, 0x8d69, 0x80b5f1));   /* KdcHleVolumeFull */
    SetAbs(cpu, 0x8d6d, BOSS_PICTURE_WANTED, 2);
    SLEEP(0x8d73, 5);
    SetAbs(cpu, 0x8d7a, BOSS_PICTURE_WANTED, 1);
    SLEEP(0x8d80, 5);
    SetAbs(cpu, 0x8d87, BOSS_PICTURE_WANTED, 0xc);
    SLEEP(0x8d8d, 47);
    /* Rise out of sight at three lines a frame. */
    SetAbs(cpu, 0x8d94, BOSS_PICTURE_WANTED, 0xd);
    SLEEP(0x8d9a, 5);
    SetAbs(cpu, 0x8da1, BOSS_PICTURE_WANTED, 0xf);
    SetAbsY(cpu, 0x8da7, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x8dad, TASK_VELOCITY_Y, 0xfffd);
    SLEEP(0x8db3, 73);
    SetAbsY(cpu, 0x8dba, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x8dc0, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x8dc3, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x8dc6, TASK_VELOCITY_Y_FRACTION);
    /* The machine comes down with him inside. */
    SetTaskDraw(cpu, 0x8dc9, 0x878eac);   /* BattleEntranceMachineDraw */
    SetAbsY(cpu, 0x8dd5, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x8ddb, TASK_VELOCITY_Y, 3);
    SLEEP(0x8de1, 73);
    SetAbsY(cpu, 0x8de8, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x8dee, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x8df1, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x8df4, TASK_VELOCITY_Y_FRACTION);
    /* It lands: shake the camera up and down, less each time. */
    IncTask(cpu, 0x8df7, TASK_Y);
    LdaImm(cpu, 0x8dfb, 4);
    GUEST_CALL(JsrBody(cpu, 0x8dfe, BattleCameraShake));
    SLEEP(0x8e01, 1);
    LdaImm(cpu, 0x8e08, 0xfff8);
    GUEST_CALL(JsrBody(cpu, 0x8e0b, BattleCameraShake));
    SLEEP(0x8e0e, 1);
    LdaImm(cpu, 0x8e15, 6);
    GUEST_CALL(JsrBody(cpu, 0x8e18, BattleCameraShake));
    SLEEP(0x8e1b, 1);
    LdaImm(cpu, 0x8e22, 0xfffc);
    GUEST_CALL(JsrBody(cpu, 0x8e25, BattleCameraShake));
    SLEEP(0x8e28, 1);
    LdaImm(cpu, 0x8e2f, 2);
    GUEST_CALL(JsrBody(cpu, 0x8e32, BattleCameraShake));
    SLEEP(0x8e35, 1);
    /* Move the arms twice. */
    SetAbs(cpu, 0x8e3c, BOSS_PART_B, 9);
    GUEST_CALL(JsrBody(cpu, 0x8e42, BattleBossPartsUpload));
    SLEEP(0x8e45, 9);
    SetAbs(cpu, 0x8e4c, BOSS_PART_B, 7);
    GUEST_CALL(JsrBody(cpu, 0x8e52, BattleBossPartsUpload));
    SLEEP(0x8e55, 9);
    SetAbs(cpu, 0x8e5c, BOSS_PART_B, 9);
    GUEST_CALL(JsrBody(cpu, 0x8e62, BattleBossPartsUpload));
    SLEEP(0x8e65, 9);
    SetAbs(cpu, 0x8e6c, BOSS_PART_B, 7);
    GUEST_CALL(JsrBody(cpu, 0x8e72, BattleBossPartsUpload));
    SLEEP(0x8e75, 38);
    /* The battle can start; hand over to the boss task. */
    IncAbs(cpu, 0x8e7c, BOSS_READY);
    SLEEP(0x8e7f, 0);
    GUEST_CALL(CreateTask(cpu, 0x8e86, TASK_BATTLE_BOSS));
    StyAbs(cpu, 0x8e8d, BOSS_TASK);
    LdyDp(cpu, 0x8e90, DP_TASK);
    JmpLong(cpu, 0x8e92, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $87:8E96: Draw routine of Dedede in the entrance: move, and draw the pose wanted. */
static RecompReturn BattleEntranceDededeDraw(CpuState *cpu) {
    LdyDp(cpu, 0x8e96, DP_TASK);
    GUEST_CALL(JslGuest(cpu, 0x8e98, 0x80e5e2));   /* KdcHleSpritePositionUpdate */
    LdaAbsY(cpu, 0x8e9c, TASK_X);
    StaAbs(cpu, 0x8e9f, BOSS_SCREEN_X);
    LdaAbsY(cpu, 0x8ea2, TASK_Y);
    StaAbs(cpu, 0x8ea5, BOSS_SCREEN_Y);
    JmpLong(cpu, 0x8ea8, 0x87);
    return BattleDededeDraw(cpu);
}

/* $87:8EAC: Draw routine of the falling machine, with a shadow on the ground where it will
 * land. */
static RecompReturn BattleEntranceMachineDraw(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0x8eac, 0x80e5e2));   /* KdcHleSpritePositionUpdate */
    LdxAbsY(cpu, 0x8eb0, TASK_X);
    LdaAbsY(cpu, 0x8eb3, TASK_Y);
    Tay(cpu, 0x8eb6);
    SetDp(cpu, 0x8eb7, 0xc0, 0xc4f0);
    LdaAbs(cpu, 0x8ebc, BOSS_BUCKET);
    GUEST_CALL(JslGuest(cpu, 0x8ebf, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    LdyDp(cpu, 0x8ec3, DP_TASK);
    LdxAbsY(cpu, 0x8ec5, TASK_X);
    LdaAbsY(cpu, 0x8ec8, TASK_Y);
    Tay(cpu, 0x8ecb);
    SetDp(cpu, 0x8ecc, 0xc0, 0xc58b);
    LdaAbs(cpu, 0x8ed1, BOSS_BUCKET);
    GUEST_CALL(JslGuest(cpu, 0x8ed4, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    SetDp(cpu, 0x8ed8, 0xc0, 0xc4c8);
    LdxAbs(cpu, 0x8edd, BOSS_SHADOW_X);
    LdyAbs(cpu, 0x8ee0, BOSS_SHADOW_Y);
    LdaImm(cpu, 0x8ee3, 9);
    JmpLong(cpu, 0x8ee6, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $87:8EEA: A = lines. Move the camera by that much. */
static RecompReturn BattleCameraShake(CpuState *cpu) {
    AddAbs(cpu, 0x8eea, CAMERA_Y);
    StaAbs(cpu, 0x8eee, CAMERA_Y);
    return Rts(cpu, 0x8ef1);
}

/* $87:8EF2: Start task $DB for the parts that have changed. */
static RecompReturn BattleBossPartsUpload(CpuState *cpu) {
    GUEST_CALL(CreateTask(cpu, 0x8ef2, TASK_BATTLE_BOSS_PARTS));
    return Rts(cpu, 0x8ef9);
}

/* $87:8EFA: Task $DB: upload the pictures of the parts that are due (an odd number), one a
 * frame, and end. */
static RecompReturn BattleBossPartsTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Third part. */
    LdaAbs(cpu, 0x8efa, BOSS_PART_C);
    LsrA(cpu, 0x8efd);
    if (!Bcc(cpu, 0x8efe)) {
        LdaAbs(cpu, 0x8f00, BOSS_PART_C);
        GUEST_CALL(JslBody(cpu, 0x8f03, 0x87, BattleBossPartQueue));
        StaAbs(cpu, 0x8f07, BOSS_PART_C);
        SLEEP(0x8f0a, 0);
    }
    /* Second part. */
    LdaAbs(cpu, 0x8f11, BOSS_PART_B);
    LsrA(cpu, 0x8f14);
    if (!Bcc(cpu, 0x8f15)) {
        LdaAbs(cpu, 0x8f17, BOSS_PART_B);
        GUEST_CALL(JslBody(cpu, 0x8f1a, 0x87, BattleBossPartQueue));
        StaAbs(cpu, 0x8f1e, BOSS_PART_B);
        SLEEP(0x8f21, 0);
    }
    /* First part. */
    LdaAbs(cpu, 0x8f28, BOSS_PART_A);
    LsrA(cpu, 0x8f2b);
    if (!Bcc(cpu, 0x8f2c)) {
        LdaAbs(cpu, 0x8f2e, BOSS_PART_A);
        GUEST_CALL(JslBody(cpu, 0x8f31, 0x87, BattleBossPartQueue));
        StaAbs(cpu, 0x8f35, BOSS_PART_A);
        SLEEP(0x8f38, 0);
    }
    LdyDp(cpu, 0x8f3f, DP_TASK);
    JmpLong(cpu, 0x8f41, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $87:915B: Y = task. Move Dedede up 24 lines, for a pose that is that much taller. */
static RecompReturn BattleDededeRise(CpuState *cpu) {
    LdaImm(cpu, 0x915b, 0xffe8);
    Bra(cpu, 0x915e);
    return BattleDededeShift(cpu);
}

/* $87:9160: Y = task. Move Dedede down 24 lines again. */
static RecompReturn BattleDededeSink(CpuState *cpu) {
    LdaImm(cpu, 0x9160, 0x18);
    return BattleDededeShift(cpu);
}

/* $87:9163: A = lines, Y = task. The rest of the two. */
static RecompReturn BattleDededeShift(CpuState *cpu) {
    AddAbsY(cpu, 0x9163, TASK_Y);
    StaAbsY(cpu, 0x9167, TASK_Y);
    return Rts(cpu, 0x916a);
}

/* $87:916B: Update routine while the machine breaks: one more explosion (task $E0) every
 * nine frames. */
static RecompReturn BattleExplosionsUpdate(CpuState *cpu) {
    DecAbsX(cpu, 0x916b, TASK_WORD_A);
    if (!Bpl(cpu, 0x916e)) {
        SetAbsX(cpu, 0x9170, TASK_WORD_A, 8);
        LdaImm(cpu, 0x9176, TASK_BATTLE_EXPLOSION);
        GUEST_CALL(JslGuest(cpu, 0x9179, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    }
    return Rtl(cpu, 0x917d);
}

/* $87:917E: Draw routine of Dedede after the defeat: move, and draw the pose wanted. The
 * same as in the entrance. */
static RecompReturn BattleDefeatDededeDraw(CpuState *cpu) {
    LdyDp(cpu, 0x917e, DP_TASK);
    GUEST_CALL(JslGuest(cpu, 0x9180, 0x80e5e2));   /* KdcHleSpritePositionUpdate */
    LdaAbsY(cpu, 0x9184, TASK_X);
    StaAbs(cpu, 0x9187, BOSS_SCREEN_X);
    LdaAbsY(cpu, 0x918a, TASK_Y);
    StaAbs(cpu, 0x918d, BOSS_SCREEN_Y);
    JmpLong(cpu, 0x9190, 0x87);
    return BattleDededeDraw(cpu);
}

/* $87:9194: Task $E0: one explosion at one of eight places on the machine, seven pictures. */
static RecompReturn BattleExplosionTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslGuest(cpu, 0x9194, 0x8087dd));   /* KdcHleRandom */
    AndImm(cpu, 0x9198, 7);
    AslA(cpu, 0x919b);
    Tax(cpu, 0x919c);
    LdyDp(cpu, 0x919d, DP_TASK);
    /* A place on the machine by chance. */
    LdaAbs(cpu, 0x919f, BOSS_SCREEN_X);
    AddLongX(cpu, 0x91a2, EXPLOSION_PLACES_X);
    StaAbsY(cpu, 0x91a7, TASK_X);
    LdaAbs(cpu, 0x91aa, BOSS_SCREEN_Y);
    AddLongX(cpu, 0x91ad, EXPLOSION_PLACES_Y);
    StaAbsY(cpu, 0x91b2, TASK_Y);
    SetAbsY(cpu, 0x91b5, TASK_SPRITE_BUCKET, 1);
    SetAbsY(cpu, 0x91bb, TASK_LAYOUTS, 0xb37b);
    SetAbsY(cpu, 0x91c1, TASK_ANIMATION, 0);
    /* Seven pictures. */
    SLEEP(0x91c7, 4);
    IncTask(cpu, 0x91ce, TASK_ANIMATION);
    SLEEP(0x91d2, 1);
    IncTask(cpu, 0x91d9, TASK_ANIMATION);
    SLEEP(0x91dd, 1);
    IncTask(cpu, 0x91e4, TASK_ANIMATION);
    SLEEP(0x91e8, 1);
    IncTask(cpu, 0x91ef, TASK_ANIMATION);
    SLEEP(0x91f3, 3);
    IncTask(cpu, 0x91fa, TASK_ANIMATION);
    SLEEP(0x91fe, 2);
    IncTask(cpu, 0x9205, TASK_ANIMATION);
    SLEEP(0x9209, 2);
    LdyDp(cpu, 0x9210, DP_TASK);
    JmpLong(cpu, 0x9212, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $87:EA11: A = picture of a part. If it is odd, queue its upload. Returns the number made
 * even: done. */
RecompReturn BattleBossPartQueue(CpuState *cpu) {
    Pha(cpu, 0xea11);
    LsrA(cpu, 0xea12);
    if (!Bcc(cpu, 0xea13)) {
        LdaWordTable(cpu, 0xea15, BOSS_PART_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xea1b, 0x808696));   /* KdcHleUploadListQueue */
    }
    Pla(cpu, 0xea1f);
    AndImm(cpu, 0xea20, 0xfffe);
    return Rtl(cpu, 0xea23);
}

/* $87:EACF: Draw Dedede in the pose BOSS_PICTURE_WANTED at BOSS_SCREEN_X and BOSS_SCREEN_Y:
 * the shadow at a place of its own, the body, and up to two more parts. */
static RecompReturn BattleDededeDraw(CpuState *cpu) {
    /* Load the pictures only when the pose has changed. */
    LdaAbs(cpu, 0xeacf, BOSS_PICTURE_WANTED);
    CmpAbs(cpu, 0xead2, BOSS_PICTURE_SHOWN);
    if (!Beq(cpu, 0xead5)) {
        GUEST_CALL(JslBody(cpu, 0xead7, 0x87, BattleDededePoseLoad));
        LdaAbs(cpu, 0xeadb, BOSS_PICTURE_WANTED);
        StaAbs(cpu, 0xeade, BOSS_PICTURE_SHOWN);
    }
    SetDp(cpu, 0xeae1, 0xbc, 0xb34b);
    SetDp(cpu, 0xeae6, 0xbe, 0x89);
    /* The shadow on the ground. */
    LdaAbs(cpu, 0xeaeb, BOSS_SHADOW);
    AslA(cpu, 0xeaee);
    Tay(cpu, 0xeaef);
    LdaDpLongY(cpu, 0xeaf0, 0xbc);
    StaDp(cpu, 0xeaf2, 0xc0);
    LdxAbs(cpu, 0xeaf4, BOSS_SHADOW_X);
    LdyAbs(cpu, 0xeaf7, BOSS_SHADOW_Y);
    LdaImm(cpu, 0xeafa, 9);
    GUEST_CALL(JslGuest(cpu, 0xeafd, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    /* The body. */
    LdaAbs(cpu, 0xeb01, BOSS_BODY);
    AslA(cpu, 0xeb04);
    Tay(cpu, 0xeb05);
    LdaDpLongY(cpu, 0xeb06, 0xbc);
    StaDp(cpu, 0xeb08, 0xc0);
    LdxAbs(cpu, 0xeb0a, BOSS_SCREEN_X);
    LdyAbs(cpu, 0xeb0d, BOSS_SCREEN_Y);
    LdaAbs(cpu, 0xeb10, BOSS_BUCKET);
    GUEST_CALL(JslGuest(cpu, 0xeb13, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    /* Two more parts, if the pose has them. */
    LdaAbs(cpu, 0xeb17, BOSS_BODY_SECOND);
    if (!Beq(cpu, 0xeb1a)) {
        AslA(cpu, 0xeb1c);
        Tay(cpu, 0xeb1d);
        LdaDpLongY(cpu, 0xeb1e, 0xbc);
        StaDp(cpu, 0xeb20, 0xc0);
        LdxAbs(cpu, 0xeb22, BOSS_SCREEN_X);
        LdyAbs(cpu, 0xeb25, BOSS_SCREEN_Y);
        LdaAbs(cpu, 0xeb28, BOSS_BUCKET);
        GUEST_CALL(JslGuest(cpu, 0xeb2b, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    }
    LdaAbs(cpu, 0xeb2f, BOSS_BODY_THIRD);
    if (!Beq(cpu, 0xeb32)) {
        AslA(cpu, 0xeb34);
        Tay(cpu, 0xeb35);
        LdaDpLongY(cpu, 0xeb36, 0xbc);
        StaDp(cpu, 0xeb38, 0xc0);
        LdxAbs(cpu, 0xeb3a, BOSS_SCREEN_X);
        LdyAbs(cpu, 0xeb3d, BOSS_SCREEN_Y);
        LdaAbs(cpu, 0xeb40, BOSS_BUCKET);
        GUEST_CALL(JslGuest(cpu, 0xeb43, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    }
    return Rtl(cpu, 0xeb47);
}

/* $87:EB48: A = 0 decodes the pictures of Dedede, 1 those of the machine, anything else
 * both. Also loads his palette. */
static RecompReturn BattleBossGraphicsDecode(CpuState *cpu) {
    GUEST_RESUMABLE {
    Pha(cpu, 0xeb48);
    LdaImm(cpu, 0xeb49, 0x1b);
    JSL_AWAY(0xeb4c, 0x80d2fe);   /* PaletteLoad */
    Pla(cpu, 0xeb50);
    Pea(cpu, 0xeb51, 0x7e7f);
    Plb(cpu, 0xeb54);
    Tay(cpu, 0xeb55);
    if (!Beq(cpu, 0xeb56)) {
        /* The machine: tiles and pictures of its parts. */
        Pha(cpu, 0xeb58);
        LdaImm(cpu, 0xeb59, 0x8e);
        LdxImm(cpu, 0xeb5c, 0xec7f);
        LdyImm(cpu, 0xeb5f, 0x7800);
        JSL_AWAY(0xeb62, 0x809f18);   /* KdcHleCourseStreamDecode */
        LdaImm(cpu, 0xeb66, 0x8d);
        LdxImm(cpu, 0xeb69, 0x9400);
        LdyImm(cpu, 0xeb6c, 0xe000);
        JSL_AWAY(0xeb6f, 0x809f18);   /* KdcHleCourseStreamDecode */
        Pla(cpu, 0xeb73);
        DecA(cpu, 0xeb74);
        if (Beq(cpu, 0xeb75)) {
            Plb(cpu, 0xeb84);
            return Rtl(cpu, 0xeb85);
        }
    }
    /* Dedede himself. */
    LdaImm(cpu, 0xeb77, 0x8f);
    LdxImm(cpu, 0xeb7a, 0xe6a4);
    LdyImm(cpu, 0xeb7d, 0x1fc0);
    JSL_AWAY(0xeb80, 0x809f18);   /* KdcHleCourseStreamDecode */
    Plb(cpu, 0xeb84);
    return Rtl(cpu, 0xeb85);
    }
}

/* $87:EB86: A = pose ($00-$23), plus $100 or more to pick the second half of its pair of
 * entries. Queue the pictures of the pose and set the sprites of its shadow and parts. */
RecompReturn BattleDededePoseLoad(CpuState *cpu) {
    Pha(cpu, 0xeb86);
    AndImm(cpu, 0xeb87, 0xff);
    /* The original hangs on a pose out of range. */
    CmpImm(cpu, 0xeb8a, DEDEDE_POSE_COUNT);
    while (Bcs(cpu, 0xeb8d)) {}
    AslA(cpu, 0xeb8f);
    StaDp(cpu, 0xeb90, 0xb0);
    Pla(cpu, 0xeb92);
    /* The high byte moves on in the list. */
    Xba(cpu, 0xeb93);
    AndImm(cpu, 0xeb94, 0xff);
    AddDp(cpu, 0xeb97, 0xb0);
    LdaWordTable(cpu, 0xeb9a, DEDEDE_POSES);
    StaDp(cpu, 0xeba0, 0xbc);
    SetDp(cpu, 0xeba2, 0xbe, 0x87);
    LdyImm(cpu, 0xeba7, 1);
    /* First the number of uploads, then their lists. */
    LdaDpLong(cpu, 0xebaa, 0xbc);
    AndImm(cpu, 0xebac, 0xff);
    if (!Beq(cpu, 0xebaf)) {
        do {
            Pha(cpu, 0xebb1);
            Phy(cpu, 0xebb2);
            LdaDpLongY(cpu, 0xebb3, 0xbc);
            GUEST_CALL(JslGuest(cpu, 0xebb5, 0x808696));   /* KdcHleUploadListQueue */
            Ply(cpu, 0xebb9);
            Iny(cpu, 0xebba);
            Iny(cpu, 0xebbb);
            Pla(cpu, 0xebbc);
            DecA(cpu, 0xebbd);
        } while (Bne(cpu, 0xebbe));
    }
    /* Then four numbers of sprite layouts. */
    LdaDpLongY(cpu, 0xebc0, 0xbc);
    AndImm(cpu, 0xebc2, 0xff);
    StaAbs(cpu, 0xebc5, BOSS_SHADOW);
    for (unsigned i = 0; i < 3; ++i) {
        Iny(cpu, (uint16_t)(0xebc8 + 9 * i));
        LdaDpLongY(cpu, (uint16_t)(0xebc9 + 9 * i), 0xbc);
        AndImm(cpu, (uint16_t)(0xebcb + 9 * i), 0xff);
        StaAbs(cpu, (uint16_t)(0xebce + 9 * i), (uint16_t)(BOSS_BODY + 2 * i));
    }
    return Rtl(cpu, 0xebe3);
}

const KdcRoutine kdc_battle_boss_routines[] = {
    { 0x8785bd, 3, 0, BattleDisplayTask, NULL },
    { 0x8785e7, 3, 0, BattleDisplayDraw, NULL },
    { 0x87869b, 3, 0, BattleBossTask, RESUMES(0x8783, 0x883a, 0x885d, 0x886d, 0x887d, 0x888d,
        0x889d, 0x88ad, 0x8931, 0x8947, 0x8f98, 0x8fa4, 0x8fb1, 0x8fd9, 0x8fee, 0x9001, 0x9014,
        0x9027, 0x903a, 0x904a, 0x905a, 0x906a, 0x9077, 0x9084, 0x9097, 0x90b9, 0x90c6, 0x90dc,
        0x90e9, 0x9102, 0x9139, 0x9149) },
    { 0x8789e9, 3, 0, BattleBossWonColors, NULL },
    { 0x878a2c, 3, 0, BattleBossUpdate, NULL },
    { 0x878ac0, 3, 0, BattleBossDraw, NULL },
    { 0x878b91, 2, 0, BattleBossStop, NULL },
    { 0x878b9b, 2, 0, BattleBossMove, NULL },
    { 0x878c15, 3, 0, BattleHitFlashTask, RESUMES(0x8c48, 0x8c52, 0x8c5f, 0x8c6c, 0x8c79) },
    { 0x878c7f, 3, 0, BattleHitFlashDraw, NULL },
    { 0x878ca8, 3, 0, BattleEntranceTask, RESUMES(0x8cd0, 0x8d09, 0x8d2e, 0x8d3b, 0x8d48, 0x8d55,
        0x8d62, 0x8d7a, 0x8d87, 0x8d94, 0x8da1, 0x8dba, 0x8de8, 0x8e08, 0x8e15, 0x8e22, 0x8e2f,
        0x8e3c, 0x8e4c, 0x8e5c, 0x8e6c, 0x8e7c, 0x8e86) },
    { 0x878e96, 3, 0, BattleEntranceDededeDraw, NULL },
    { 0x878eac, 3, 0, BattleEntranceMachineDraw, NULL },
    { 0x878eea, 2, 0, BattleCameraShake, NULL },
    { 0x878ef2, 2, 0, BattleBossPartsUpload, NULL },
    { 0x878efa, 3, 0, BattleBossPartsTask, RESUMES(0x8f11, 0x8f28, 0x8f3f) },
    { 0x87915b, 2, 0, BattleDededeRise, NULL },
    { 0x879160, 2, 0, BattleDededeSink, NULL },
    { 0x879163, 2, 0, BattleDededeShift, NULL },
    { 0x87916b, 3, 0, BattleExplosionsUpdate, NULL },
    { 0x87917e, 3, 0, BattleDefeatDededeDraw, NULL },
    { 0x879194, 3, 0, BattleExplosionTask, RESUMES(0x91ce, 0x91d9, 0x91e4, 0x91ef, 0x91fa, 0x9205,
        0x9210) },
    { 0x87ea11, 3, 0, BattleBossPartQueue, NULL },
    { 0x87eacf, 3, 0, BattleDededeDraw, NULL },
    { 0x87eb48, 3, 0, BattleBossGraphicsDecode, RESUMES(0xeb50, 0xeb66, 0xeb73, 0xeb84) },
    { 0x87eb86, 3, 0, BattleDededePoseLoad, NULL },
};
const unsigned kdc_battle_boss_routine_count =
    sizeof(kdc_battle_boss_routines) / sizeof(kdc_battle_boss_routines[0]);
