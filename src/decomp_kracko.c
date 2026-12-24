/* Kracko: the thunder cloud over a course cell, its lightning and its sparks,
 * $84:E166-$84:EF27.
 *
 * Three kinds of the same cloud differ only in how often they attack.
 * src/decomp_special_floors.c tests the ball against the task's place and state.
 *
 * Words of a Kracko: TASK_WORD_C its cell; TASK_WORD_D 0 calm, 1 warning, 2 lightning;
 * TASK_WORD_F hit by a ball; TASK_WORD_J step of the shake; TASK_WORD_I and TASK_WORD_E
 * player 1 and 2 lay under it at the last attack; TASK_WORD_H shadow shown; TASK_WORD_G
 * destroyed. In the lightning and the sparks TASK_WORD_G is the Kracko's task.
 *
 * The rests and the attack are subroutines of the task that sleep. They return through the
 * address set with SetTaskReturn.
 *
 * docs/course-actors.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, LAYOUT_BANK = 0x9e, TASK_WORD_B = 0x531c,
    TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c, TASK_WORD_H = 0x551c,
    TASK_WORD_I = 0x559c, TASK_WORD_E = 0x561c, TASK_WORD_F = 0x569c, TASK_WORD_J = 0x571c,
    TASK_WORD_G = 0x579c, TASK_LAYOUTS = 0x5e1c, TASK_LOOPS = 0x631c, TASK_RETURN_PC = 0x641c,
    TASK_RETURN_BANK = 0x649c, PLAYER_X_FRACTION = 0xd8aa, OTHER_PLAYER_X_FRACTION = 0xd8ac,
    PLAYER_Y_FRACTION = 0xd8b2, OTHER_PLAYER_Y_FRACTION = 0xd8b4, SAVED_CELL = 0xd8c2,
    OTHER_SAVED_CELL = 0xd8c4, PLAYER_SINKING = 0xd956, OTHER_PLAYER_SINKING = 0xd958,
    KRACKO_SHAKE_PICTURES = 0x84e1f5, LIGHTNING_LAYOUTS_A = 0x84e7df,
    LIGHTNING_TIMES_A = 0x84e7e1, LIGHTNING_LAYOUTS_B = 0x84e801, LIGHTNING_TIMES_B = 0x84e803,
    KRACKO_SHADOW_LAYOUT = 0x89ccdb,

    /* Values. */
    KRACKO_CALM = 0, KRACKO_WARNS = 1, KRACKO_STRIKES = 2, SHOT_FLIES = 2, SOUND_PERIOD = 0xc,
    SOUND_LIGHTNING = 0x39, SOUND_DESTROYED = 0x3a, TASK_LIGHTNING = 0x54, TASK_SPARK_UP = 0x55,
    TASK_SPARK_UP_LEFT = 0x56, TASK_SPARK_UP_RIGHT = 0x57, TASK_SPARK_LEFT = 0x58,
    TASK_SPARK_RIGHT = 0x59, TASK_SPARK_DOWN_LEFT = 0x5a, TASK_SPARK_DOWN_RIGHT = 0x5b,
    PICTURES_END = 0xff, LAYOUTS_KRACKO = 0xccd3, LAYOUTS_SPARK = 0xccdd,
    LAYOUTS_KRACKO_BURST = 0xcce1, PICTURE_NONE = 0xffff, LAYOUTS_END = 0xffff,
};

static RecompReturn KrackoRest192(CpuState *cpu);
static RecompReturn KrackoRest128(CpuState *cpu);
static RecompReturn KrackoRest64(CpuState *cpu);
static RecompReturn KrackoRest32(CpuState *cpu);
static RecompReturn KrackoAttack(CpuState *cpu);
static RecompReturn LightningSound(CpuState *cpu);

/* $84:E166: Y = the task of a Kracko. Set its update, its draw callback, its layouts and its
 * place, and clear its state. */
static RecompReturn KrackoSetup(CpuState *cpu) {
    /* Update and draw. */
    SetTaskUpdate(cpu, 0xe166, 0x84e1b4);   /* KrackoUpdate */
    SetTaskDraw(cpu, 0xe172, 0x84e217);   /* KrackoDraw */
    SetAbsY(cpu, 0xe17e, TASK_LAYOUTS, LAYOUTS_KRACKO);
    /* The middle of the cloud. */
    LdaAbsY(cpu, 0xe184, TASK_X);
    AddImm(cpu, 0xe187, 0x20);
    StaAbsY(cpu, 0xe18b, TASK_X);
    LdaAbsY(cpu, 0xe18e, TASK_Y);
    SubImm(cpu, 0xe191, 1);
    StaAbsY(cpu, 0xe195, TASK_Y);
    SetAbsY(cpu, 0xe198, TASK_WORD_H, 1);
    /* Calm, not hit, nobody under it. */
    SetAbsY(cpu, 0xe19e, TASK_WORD_D, 0);
    StaAbsY(cpu, 0xe1a4, TASK_WORD_I);
    StaAbsY(cpu, 0xe1a7, TASK_WORD_E);
    StaAbsY(cpu, 0xe1aa, TASK_WORD_F);
    StaAbsY(cpu, 0xe1ad, TASK_ANIMATION);
    StaAbsY(cpu, 0xe1b0, TASK_WORD_G);
    return Rts(cpu, 0xe1b3);
}

/* $84:E1B4: Update of a Kracko: end when TASK_WORD_G says that it is destroyed. When a ball
 * has hit it (TASK_WORD_F) while it is calm, play the shaking pictures once; a hit during an
 * attack is dropped. */
static RecompReturn KrackoUpdate(CpuState *cpu) {
    LdaAbsX(cpu, 0xe1b4, TASK_WORD_G);
    if (!Beq(cpu, 0xe1b7)) {
        LdyDp(cpu, 0xe1b9, DP_TASK);
        JmpLong(cpu, 0xe1bb, 0x80);
        return KdcHleTaskFree(cpu);
    }
    /* Hit by the ball. */
    LdaAbsX(cpu, 0xe1bf, TASK_WORD_F);
    if (!Beq(cpu, 0xe1c2)) {
        CmpImm(cpu, 0xe1c4, 1);
        if (!Bne(cpu, 0xe1c7)) {
            /* Not while it attacks. */
            LdaAbsX(cpu, 0xe1c9, TASK_WORD_D);
            if (!Beq(cpu, 0xe1cc)) {
                StzAbsX(cpu, 0xe1ce, TASK_WORD_F);
                Bra(cpu, 0xe1d1);
                return Rtl(cpu, 0xe1f4);
            }
            IncAbsX(cpu, 0xe1d3, TASK_WORD_F);
            StzAbsX(cpu, 0xe1d6, TASK_WORD_J);
        }
        /* The next picture of the shake. */
        IncAbsX(cpu, 0xe1d9, TASK_WORD_J);
        LdxAbsY(cpu, 0xe1dc, TASK_WORD_J);
        LdaLongX(cpu, 0xe1df, KRACKO_SHAKE_PICTURES);
        AndImm(cpu, 0xe1e3, 0xff);
        CmpImm(cpu, 0xe1e6, PICTURES_END);
        if (!Bne(cpu, 0xe1e9)) {
            Tyx(cpu, 0xe1eb);
            StzAbsX(cpu, 0xe1ec, TASK_WORD_F);
            Bra(cpu, 0xe1ef);
        } else {
            StaAbsY(cpu, 0xe1f1, TASK_ANIMATION);
        }
    }
    return Rtl(cpu, 0xe1f4);
}

/* $84:E217: Draw callback of a Kracko: the cloud, and its shadow while TASK_WORD_H is set. */
static RecompReturn KrackoDraw(CpuState *cpu) {
    /* The cloud. */
    LdaAbsY(cpu, 0xe217, TASK_ANIMATION);
    AslA(cpu, 0xe21a);
    AddAbsY(cpu, 0xe21b, TASK_LAYOUTS);
    StaDp(cpu, 0xe21f, 0xde);
    LdaAbs(cpu, 0xe221, LAYOUT_BANK);
    StaDp(cpu, 0xe224, 0xe0);
    LdaDpLong(cpu, 0xe226, 0xde);
    StaDp(cpu, 0xe228, 0xc0);
    LdxAbsY(cpu, 0xe22a, TASK_X);
    LdaAbsY(cpu, 0xe22d, TASK_Y);
    Tay(cpu, 0xe230);
    LdaImm(cpu, 0xe231, 4);
    GUEST_CALL(JslGuest(cpu, 0xe234, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    LdyDp(cpu, 0xe238, DP_TASK);
    LdaAbsY(cpu, 0xe23a, TASK_WORD_H);
    if (!Bne(cpu, 0xe23d)) return Rtl(cpu, 0xe23f);
    /* Its shadow, below other sprites. */
    LdaLong(cpu, 0xe240, KRACKO_SHADOW_LAYOUT);
    StaDp(cpu, 0xe244, 0xc0);
    LdxAbsY(cpu, 0xe246, TASK_X);
    LdaAbsY(cpu, 0xe249, TASK_Y);
    Tay(cpu, 0xe24c);
    LdaImm(cpu, 0xe24d, 8);
    JmpLong(cpu, 0xe250, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $84:E254: Task $51, kind $AC: a Kracko that only floats. */
static RecompReturn KrackoCalmTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xe254, KrackoSetup));
    for (;;) {
        SetTaskReturn(cpu, 0xe257, 0x84e267);
        JmpLong(cpu, 0xe263, 0x84);
        return KrackoRest192(cpu);
    case 0xe267:
        JmpAbs(cpu, 0xe267);
    }
    }
}

/* $84:E26A: Task $52, kind $AD: rests of 128, 192, 64 and 64 frames, each followed by an
 * attack. */
static RecompReturn KrackoSlowTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xe26a, KrackoSetup));
    for (;;) {
        /* 128 frames. */
        SetTaskReturn(cpu, 0xe26d, 0x84e27d);
        JmpLong(cpu, 0xe279, 0x84);
        return KrackoRest128(cpu);
    case 0xe27d:
        SetTaskReturn(cpu, 0xe27d, 0x84e28d);
        JmpLong(cpu, 0xe289, 0x84);
        return KrackoAttack(cpu);
        /* 192 frames. */
    case 0xe28d:
        SetTaskReturn(cpu, 0xe28d, 0x84e29d);
        JmpLong(cpu, 0xe299, 0x84);
        return KrackoRest192(cpu);
    case 0xe29d:
        SetTaskReturn(cpu, 0xe29d, 0x84e2ad);
        JmpLong(cpu, 0xe2a9, 0x84);
        return KrackoAttack(cpu);
        /* 64 frames. */
    case 0xe2ad:
        SetTaskReturn(cpu, 0xe2ad, 0x84e2bd);
        JmpLong(cpu, 0xe2b9, 0x84);
        return KrackoRest64(cpu);
    case 0xe2bd:
        SetTaskReturn(cpu, 0xe2bd, 0x84e2cd);
        JmpLong(cpu, 0xe2c9, 0x84);
        return KrackoAttack(cpu);
        /* 64 frames. */
    case 0xe2cd:
        SetTaskReturn(cpu, 0xe2cd, 0x84e2dd);
        JmpLong(cpu, 0xe2d9, 0x84);
        return KrackoRest64(cpu);
    case 0xe2dd:
        SetTaskReturn(cpu, 0xe2dd, 0x84e2ed);
        JmpLong(cpu, 0xe2e9, 0x84);
        return KrackoAttack(cpu);
    case 0xe2ed:
        JmpAbs(cpu, 0xe2ed);
    }
    }
}

/* $84:E2F0: Task $53, kind $AE: rests of 64, 64, 128 and 32 frames, each followed by an
 * attack. */
static RecompReturn KrackoQuickTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xe2f0, KrackoSetup));
    for (;;) {
        /* 64 frames. */
        SetTaskReturn(cpu, 0xe2f3, 0x84e303);
        JmpLong(cpu, 0xe2ff, 0x84);
        return KrackoRest64(cpu);
    case 0xe303:
        SetTaskReturn(cpu, 0xe303, 0x84e313);
        JmpLong(cpu, 0xe30f, 0x84);
        return KrackoAttack(cpu);
        /* 64 frames. */
    case 0xe313:
        SetTaskReturn(cpu, 0xe313, 0x84e323);
        JmpLong(cpu, 0xe31f, 0x84);
        return KrackoRest64(cpu);
    case 0xe323:
        SetTaskReturn(cpu, 0xe323, 0x84e333);
        JmpLong(cpu, 0xe32f, 0x84);
        return KrackoAttack(cpu);
        /* 128 frames. */
    case 0xe333:
        SetTaskReturn(cpu, 0xe333, 0x84e343);
        JmpLong(cpu, 0xe33f, 0x84);
        return KrackoRest128(cpu);
    case 0xe343:
        SetTaskReturn(cpu, 0xe343, 0x84e353);
        JmpLong(cpu, 0xe34f, 0x84);
        return KrackoAttack(cpu);
        /* 32 frames. */
    case 0xe353:
        SetTaskReturn(cpu, 0xe353, 0x84e363);
        JmpLong(cpu, 0xe35f, 0x84);
        return KrackoRest32(cpu);
    case 0xe363:
        SetTaskReturn(cpu, 0xe363, 0x84e373);
        JmpLong(cpu, 0xe36f, 0x84);
        return KrackoAttack(cpu);
    case 0xe373:
        JmpAbs(cpu, 0xe373);
    }
    }
}

/* $84:E376: A part of a Kracko's life that sleeps and returns through SetTaskReturn: float
 * for 192 frames. Goes on with KrackoRest128. An attack that is called off comes here too. */
static RecompReturn KrackoRest192(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Eight pictures of 8 frames. */
    SetAbsY(cpu, 0xe376, TASK_ANIMATION, 0);
    SLEEP(0xe37c, 7);
    SetAbsY(cpu, 0xe383, TASK_ANIMATION, 1);
    SLEEP(0xe389, 7);
    SetAbsY(cpu, 0xe390, TASK_ANIMATION, 2);
    SLEEP(0xe396, 7);
    SetAbsY(cpu, 0xe39d, TASK_ANIMATION, 1);
    SLEEP(0xe3a3, 7);
    SetAbsY(cpu, 0xe3aa, TASK_ANIMATION, 0);
    SLEEP(0xe3b0, 7);
    SetAbsY(cpu, 0xe3b7, TASK_ANIMATION, 1);
    SLEEP(0xe3bd, 7);
    SetAbsY(cpu, 0xe3c4, TASK_ANIMATION, 2);
    SLEEP(0xe3ca, 7);
    SetAbsY(cpu, 0xe3d1, TASK_ANIMATION, 1);
    SLEEP(0xe3d7, 7);
    return KrackoRest128(cpu);
    }
}

/* $84:E3DE: Float for 128 frames; goes on with KrackoRest64. */
static RecompReturn KrackoRest128(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xe3de, TASK_ANIMATION, 0);
    SLEEP(0xe3e4, 7);
    SetAbsY(cpu, 0xe3eb, TASK_ANIMATION, 1);
    SLEEP(0xe3f1, 7);
    SetAbsY(cpu, 0xe3f8, TASK_ANIMATION, 2);
    SLEEP(0xe3fe, 7);
    SetAbsY(cpu, 0xe405, TASK_ANIMATION, 1);
    SLEEP(0xe40b, 7);
    SetAbsY(cpu, 0xe412, TASK_ANIMATION, 0);
    SLEEP(0xe418, 7);
    SetAbsY(cpu, 0xe41f, TASK_ANIMATION, 1);
    SLEEP(0xe425, 7);
    SetAbsY(cpu, 0xe42c, TASK_ANIMATION, 2);
    SLEEP(0xe432, 7);
    SetAbsY(cpu, 0xe439, TASK_ANIMATION, 1);
    SLEEP(0xe43f, 7);
    return KrackoRest64(cpu);
    }
}

/* $84:E446: Float for 64 frames; goes on with KrackoRest32. */
static RecompReturn KrackoRest64(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xe446, TASK_ANIMATION, 0);
    SLEEP(0xe44c, 7);
    SetAbsY(cpu, 0xe453, TASK_ANIMATION, 1);
    SLEEP(0xe459, 7);
    SetAbsY(cpu, 0xe460, TASK_ANIMATION, 2);
    SLEEP(0xe466, 7);
    SetAbsY(cpu, 0xe46d, TASK_ANIMATION, 1);
    SLEEP(0xe473, 7);
    return KrackoRest32(cpu);
    }
}

/* $84:E47A: Float for 32 frames and return. */
static RecompReturn KrackoRest32(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xe47a, TASK_ANIMATION, 0);
    SLEEP(0xe480, 7);
    SetAbsY(cpu, 0xe487, TASK_ANIMATION, 1);
    SLEEP(0xe48d, 7);
    SetAbsY(cpu, 0xe494, TASK_ANIMATION, 2);
    SLEEP(0xe49a, 7);
    SetAbsY(cpu, 0xe4a1, TASK_ANIMATION, 1);
    SLEEP(0xe4a7, 7);
    /* Return to the routine that asked for the rest. */
    LdaAbsY(cpu, 0xe4ae, TASK_RETURN_PC);
    StaDp(cpu, 0xe4b1, 0xde);
    LdaAbsY(cpu, 0xe4b3, TASK_RETURN_BANK);
    StaDp(cpu, 0xe4b6, 0xe0);
    return JmlAway(cpu, 0xe4b8, 0x1ede);
    }
}

/* $84:E4BB: A warning and then lightning; returns like the rests. It is called off, for a
 * rest of 192 frames, when a ball has just hit the cloud or when a ball that waits for its
 * shot lies under it. TASK_WORD_D = 1 during the warning, 2 during the lightning, 0 after
 * it. */
static RecompReturn KrackoAttack(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Not when it has just been hit. */
    LdaAbsY(cpu, 0xe4bb, TASK_WORD_F);
    if (!Bne(cpu, 0xe4be)) {
        /* Was player 1 under it the last time? Not again while the ball is there. */
        LdaAbsY(cpu, 0xe4c0, TASK_WORD_I);
        if (!Beq(cpu, 0xe4c3)) {
            LdaAbs(cpu, 0xe4c5, PLAYER_Y_FRACTION);
            LdxAbs(cpu, 0xe4c8, PLAYER_X_FRACTION);
            GUEST_CALL(JslGuest(cpu, 0xe4cb, 0x82edd8));   /* KdcHleObstacleQuarterBoxTest */
            if (Bcs(cpu, 0xe4cf)) {
                JmpAbs(cpu, 0xe515);
                return KrackoRest192(cpu);
            }
            SetAbsY(cpu, 0xe4d1, TASK_WORD_I, 0);
        }
        LdaAbs(cpu, 0xe4d7, TWO_PLAYER);
        if (!Beq(cpu, 0xe4da)) {
            /* The same for player 2. */
            LdaAbsY(cpu, 0xe4dc, TASK_WORD_E);
            if (!Beq(cpu, 0xe4df)) {
                LdaAbs(cpu, 0xe4e1, OTHER_PLAYER_Y_FRACTION);
                LdxAbs(cpu, 0xe4e4, OTHER_PLAYER_X_FRACTION);
                GUEST_CALL(JslGuest(cpu, 0xe4e7, 0x82edd8));   /* KdcHleObstacleQuarterBoxTest */
                if (Bcs(cpu, 0xe4eb)) {
                    JmpAbs(cpu, 0xe515);
                    return KrackoRest192(cpu);
                }
                SetAbsY(cpu, 0xe4ed, TASK_WORD_E, 0);
            }
        }
        /* While a shot is on its way nobody is spared. */
        LdaAbs(cpu, 0xe4f3, SHOT_STARTED);
        CmpImm(cpu, 0xe4f6, SHOT_FLIES);
        if (Beq(cpu, 0xe4f9)) goto at_e539;
        /* Player 1 lies in this cell, under the cloud: call the attack off. */
        LdaAbsY(cpu, 0xe4fb, TASK_WORD_C);
        CmpAbs(cpu, 0xe4fe, SAVED_CELL);
        if (Bne(cpu, 0xe501)) goto at_e518;
        LdaAbs(cpu, 0xe503, PLAYER_Y_FRACTION);
        LdxAbs(cpu, 0xe506, PLAYER_X_FRACTION);
        GUEST_CALL(JslGuest(cpu, 0xe509, 0x82edd8));   /* KdcHleObstacleQuarterBoxTest */
        if (Bcc(cpu, 0xe50d)) goto at_e518;
        SetAbsY(cpu, 0xe50f, TASK_WORD_I, 1);
    }
    for (;;) {
        JmpAbs(cpu, 0xe515);
        return KrackoRest192(cpu);
    at_e518:
        LdaAbs(cpu, 0xe518, TWO_PLAYER);
        if (Beq(cpu, 0xe51b)) break;
        /* The same for player 2. */
        LdaAbsY(cpu, 0xe51d, TASK_WORD_C);
        CmpAbs(cpu, 0xe520, OTHER_SAVED_CELL);
        if (Bne(cpu, 0xe523)) break;
        LdaAbs(cpu, 0xe525, OTHER_PLAYER_Y_FRACTION);
        LdxAbs(cpu, 0xe528, OTHER_PLAYER_X_FRACTION);
        GUEST_CALL(JslGuest(cpu, 0xe52b, 0x82edd8));   /* KdcHleObstacleQuarterBoxTest */
        if (Bcc(cpu, 0xe52f)) break;
        SetAbsY(cpu, 0xe531, TASK_WORD_E, 1);
        Bra(cpu, 0xe537);
    }
at_e539:
    /* The warning: the pictures change slower and slower. */
    SetAbsY(cpu, 0xe539, TASK_WORD_D, KRACKO_WARNS);
    SetAbsY(cpu, 0xe53f, TASK_ANIMATION, 0);
    SLEEP(0xe545, 6);
    SetAbsY(cpu, 0xe54c, TASK_ANIMATION, 1);
    SLEEP(0xe552, 6);
    SetAbsY(cpu, 0xe559, TASK_ANIMATION, 2);
    SLEEP(0xe55f, 6);
    SetAbsY(cpu, 0xe566, TASK_ANIMATION, 1);
    SLEEP(0xe56c, 8);
    SetAbsY(cpu, 0xe573, TASK_ANIMATION, 0);
    SLEEP(0xe579, 10);
    SetAbsY(cpu, 0xe580, TASK_ANIMATION, 1);
    SLEEP(0xe586, 12);
    /* Not while a ball goes into the cup. */
    LdaAbs(cpu, 0xe58d, PLAYER_SINKING);
    OraAbs(cpu, 0xe590, OTHER_PLAYER_SINKING);
    if (!Beq(cpu, 0xe593)) {
        JmpAbs(cpu, 0xe595);
    } else {
        SetAbsY(cpu, 0xe598, TASK_ANIMATION, 2);
        SLEEP(0xe59e, 39);
        /* The lightning is a task of its own, at the same place. */
        SetAbsY(cpu, 0xe5a5, TASK_ANIMATION, 3);
        SLEEP(0xe5ab, 1);
        LdxAbsY(cpu, 0xe5b2, TASK_X);
        LdaAbsY(cpu, 0xe5b5, TASK_Y);
        Tay(cpu, 0xe5b8);
        GUEST_CALL(CreateTask(cpu, 0xe5b9, TASK_LIGHTNING));
        LdxDp(cpu, 0xe5c0, DP_TASK);
        LdaAbsX(cpu, 0xe5c2, TASK_X);
        StaAbsY(cpu, 0xe5c5, TASK_X);
        LdaAbsX(cpu, 0xe5c8, TASK_Y);
        StaAbsY(cpu, 0xe5cb, TASK_Y);
        Txa(cpu, 0xe5ce);
        StaAbsY(cpu, 0xe5cf, TASK_WORD_G);
        Txy(cpu, 0xe5d2);
        /* From here on it hurts a ball. */
        SetAbsY(cpu, 0xe5d3, TASK_WORD_D, KRACKO_STRIKES);
        /* The cloud and its shadow flicker, 12 times 8 frames. */
        SetAbsY(cpu, 0xe5d9, TASK_LOOPS, 0xc);
        for (;;) {
            SetAbsY(cpu, 0xe5df, TASK_WORD_H, 1);
            SetAbsY(cpu, 0xe5e5, TASK_ANIMATION, 0);
            SLEEP(0xe5eb, 0);
            SetAbsY(cpu, 0xe5f2, TASK_WORD_H, 0);
            SetAbsY(cpu, 0xe5f8, TASK_ANIMATION, 0);
            SLEEP(0xe5fe, 0);
            SetAbsY(cpu, 0xe605, TASK_ANIMATION, 3);
            SLEEP(0xe60b, 1);
            SetAbsY(cpu, 0xe612, TASK_WORD_H, 1);
            SetAbsY(cpu, 0xe618, TASK_ANIMATION, 2);
            SLEEP(0xe61e, 0);
            SetAbsY(cpu, 0xe625, TASK_WORD_H, 0);
            SetAbsY(cpu, 0xe62b, TASK_ANIMATION, 2);
            SLEEP(0xe631, 0);
            SetAbsY(cpu, 0xe638, TASK_ANIMATION, 3);
            SLEEP(0xe63e, 1);
            DecTask(cpu, 0xe645, TASK_LOOPS);
            if (Beq(cpu, 0xe649)) break;
            JmpAbs(cpu, 0xe64b);
        }
        SetAbsY(cpu, 0xe64e, TASK_WORD_H, 1);
    }
    /* Calm again. */
    SetAbsY(cpu, 0xe654, TASK_WORD_D, KRACKO_CALM);
    LdaAbsY(cpu, 0xe65a, TASK_RETURN_PC);
    StaDp(cpu, 0xe65d, 0xde);
    LdaAbsY(cpu, 0xe65f, TASK_RETURN_BANK);
    StaDp(cpu, 0xe662, 0xe0);
    return JmlAway(cpu, 0xe664, 0x1ede);
    }
}

/* $84:E667: Task $54, the lightning of a Kracko, for 96 frames. TASK_WORD_G = the Kracko. It
 * creates the seven sparks and draws the flashes. */
static RecompReturn LightningTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xe667, 0x84e743);   /* LightningDraw */
    /* Both layout loops start with their first entry in the next frame. */
    SetAbsX(cpu, 0xe673, TASK_WORD_B, 0xffff);
    StaAbsX(cpu, 0xe679, TASK_WORD_H);
    SetAbsX(cpu, 0xe67c, TASK_WORD_A, 1);
    StaAbsX(cpu, 0xe682, TASK_WORD_I);
    StaAbsX(cpu, 0xe685, TASK_CLONE_PARENT);
    StzAbsX(cpu, 0xe688, TASK_WORD_C);
    StzAbsX(cpu, 0xe68b, TASK_WORD_E);
    /* One spark in each direction but straight down; each knows the Kracko. */
    LdyDp(cpu, 0xe68e, DP_TASK);
    LdxAbsY(cpu, 0xe690, TASK_X);
    LdaAbsY(cpu, 0xe693, TASK_Y);
    Tay(cpu, 0xe696);
    LdaImm(cpu, 0xe697, TASK_SPARK_UP);
    GUEST_CALL(JslGuest(cpu, 0xe69a, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdxDp(cpu, 0xe69e, DP_TASK);
    LdaAbsX(cpu, 0xe6a0, TASK_WORD_G);
    StaAbsY(cpu, 0xe6a3, TASK_WORD_G);
    LdyDp(cpu, 0xe6a6, DP_TASK);
    LdxAbsY(cpu, 0xe6a8, TASK_X);
    LdaAbsY(cpu, 0xe6ab, TASK_Y);
    Tay(cpu, 0xe6ae);
    LdaImm(cpu, 0xe6af, TASK_SPARK_UP_LEFT);
    GUEST_CALL(JslGuest(cpu, 0xe6b2, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdxDp(cpu, 0xe6b6, DP_TASK);
    LdaAbsX(cpu, 0xe6b8, TASK_WORD_G);
    StaAbsY(cpu, 0xe6bb, TASK_WORD_G);
    LdyDp(cpu, 0xe6be, DP_TASK);
    LdxAbsY(cpu, 0xe6c0, TASK_X);
    LdaAbsY(cpu, 0xe6c3, TASK_Y);
    Tay(cpu, 0xe6c6);
    LdaImm(cpu, 0xe6c7, TASK_SPARK_UP_RIGHT);
    GUEST_CALL(JslGuest(cpu, 0xe6ca, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdxDp(cpu, 0xe6ce, DP_TASK);
    LdaAbsX(cpu, 0xe6d0, TASK_WORD_G);
    StaAbsY(cpu, 0xe6d3, TASK_WORD_G);
    LdyDp(cpu, 0xe6d6, DP_TASK);
    LdxAbsY(cpu, 0xe6d8, TASK_X);
    LdaAbsY(cpu, 0xe6db, TASK_Y);
    Tay(cpu, 0xe6de);
    LdaImm(cpu, 0xe6df, TASK_SPARK_LEFT);
    GUEST_CALL(JslGuest(cpu, 0xe6e2, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdxDp(cpu, 0xe6e6, DP_TASK);
    LdaAbsX(cpu, 0xe6e8, TASK_WORD_G);
    StaAbsY(cpu, 0xe6eb, TASK_WORD_G);
    LdyDp(cpu, 0xe6ee, DP_TASK);
    LdxAbsY(cpu, 0xe6f0, TASK_X);
    LdaAbsY(cpu, 0xe6f3, TASK_Y);
    Tay(cpu, 0xe6f6);
    LdaImm(cpu, 0xe6f7, TASK_SPARK_RIGHT);
    GUEST_CALL(JslGuest(cpu, 0xe6fa, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdxDp(cpu, 0xe6fe, DP_TASK);
    LdaAbsX(cpu, 0xe700, TASK_WORD_G);
    StaAbsY(cpu, 0xe703, TASK_WORD_G);
    LdyDp(cpu, 0xe706, DP_TASK);
    LdxAbsY(cpu, 0xe708, TASK_X);
    LdaAbsY(cpu, 0xe70b, TASK_Y);
    Tay(cpu, 0xe70e);
    LdaImm(cpu, 0xe70f, TASK_SPARK_DOWN_LEFT);
    GUEST_CALL(JslGuest(cpu, 0xe712, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdxDp(cpu, 0xe716, DP_TASK);
    LdaAbsX(cpu, 0xe718, TASK_WORD_G);
    StaAbsY(cpu, 0xe71b, TASK_WORD_G);
    LdyDp(cpu, 0xe71e, DP_TASK);
    LdxAbsY(cpu, 0xe720, TASK_X);
    LdaAbsY(cpu, 0xe723, TASK_Y);
    Tay(cpu, 0xe726);
    LdaImm(cpu, 0xe727, TASK_SPARK_DOWN_RIGHT);
    GUEST_CALL(JslGuest(cpu, 0xe72a, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdxDp(cpu, 0xe72e, DP_TASK);
    LdaAbsX(cpu, 0xe730, TASK_WORD_G);
    StaAbsY(cpu, 0xe733, TASK_WORD_G);
    /* 96 frames. */
    SLEEP(0xe736, 95);
    LdyDp(cpu, 0xe73d, DP_TASK);
    JmpLong(cpu, 0xe73f, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:E743: Draw callback of the lightning: two loops of layouts, each with its own times.
 * If the Kracko is destroyed, play the sound for that and end. */
static RecompReturn LightningDraw(CpuState *cpu) {
    /* The Kracko is gone. */
    LdaAbsY(cpu, 0xe743, TASK_WORD_G);
    Tax(cpu, 0xe746);
    LdaAbsX(cpu, 0xe747, TASK_WORD_G);
    if (!Beq(cpu, 0xe74a)) {
        GUEST_CALL(PlaySound(cpu, 0xe74c, SOUND_DESTROYED));
        LdyDp(cpu, 0xe753, DP_TASK);
        JmpLong(cpu, 0xe755, 0x80);
        return KdcHleTaskFree(cpu);
    }
    GUEST_CALL(JsrBody(cpu, 0xe759, LightningSound));
    /* First loop: the flash itself. */
    LdyDp(cpu, 0xe75c, DP_TASK);
    DecTask(cpu, 0xe75e, TASK_WORD_A);
    if (!Bne(cpu, 0xe762)) {
        IncAbsX(cpu, 0xe764, TASK_WORD_B);
        LdaAbsX(cpu, 0xe767, TASK_WORD_B);
        AslA(cpu, 0xe76a);
        AslA(cpu, 0xe76b);
        Tax(cpu, 0xe76c);
        for (;;) {
            LdaLongX(cpu, 0xe76d, LIGHTNING_LAYOUTS_A);
            CmpImm(cpu, 0xe771, LAYOUTS_END);
            if (Bne(cpu, 0xe774)) break;
            SetAbsY(cpu, 0xe776, TASK_WORD_B, 0);
            Tax(cpu, 0xe77c);
            Bra(cpu, 0xe77d);
        }
        StaAbsY(cpu, 0xe77f, TASK_WORD_C);
        LdaLongX(cpu, 0xe782, LIGHTNING_TIMES_A);
        StaAbsY(cpu, 0xe786, TASK_WORD_A);
    }
    /* Second loop. */
    LdxDp(cpu, 0xe789, DP_TASK);
    DecAbsX(cpu, 0xe78b, TASK_WORD_I);
    if (!Bne(cpu, 0xe78e)) {
        IncAbsX(cpu, 0xe790, TASK_WORD_H);
        LdaAbsX(cpu, 0xe793, TASK_WORD_H);
        AslA(cpu, 0xe796);
        AslA(cpu, 0xe797);
        Tax(cpu, 0xe798);
        for (;;) {
            LdaLongX(cpu, 0xe799, LIGHTNING_LAYOUTS_B);
            CmpImm(cpu, 0xe79d, LAYOUTS_END);
            if (Bne(cpu, 0xe7a0)) break;
            SetAbsY(cpu, 0xe7a2, TASK_WORD_H, 0);
            Tax(cpu, 0xe7a8);
            Bra(cpu, 0xe7a9);
        }
        StaAbsY(cpu, 0xe7ab, TASK_WORD_E);
        LdaLongX(cpu, 0xe7ae, LIGHTNING_TIMES_B);
        StaAbsY(cpu, 0xe7b2, TASK_WORD_I);
    }
    /* The first may be empty. */
    LdaAbsY(cpu, 0xe7b5, TASK_WORD_C);
    if (!Beq(cpu, 0xe7b8)) {
        StaDp(cpu, 0xe7ba, 0xc0);
        LdxAbsY(cpu, 0xe7bc, TASK_X);
        LdaAbsY(cpu, 0xe7bf, TASK_Y);
        Tay(cpu, 0xe7c2);
        LdaImm(cpu, 0xe7c3, 4);
        GUEST_CALL(JslGuest(cpu, 0xe7c6, 0x80e60b));   /* KdcHleSpriteSubmitWorld */
    }
    LdyDp(cpu, 0xe7ca, DP_TASK);
    LdaAbsY(cpu, 0xe7cc, TASK_WORD_E);
    StaDp(cpu, 0xe7cf, 0xc0);
    LdxAbsY(cpu, 0xe7d1, TASK_X);
    LdaAbsY(cpu, 0xe7d4, TASK_Y);
    Tay(cpu, 0xe7d7);
    LdaImm(cpu, 0xe7d8, 4);
    JmpLong(cpu, 0xe7db, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $84:E813: Every 12 frames, play the lightning sound if the lightning is on the screen or
 * near it. TASK_CLONE_PARENT counts the frames. */
static RecompReturn LightningSound(CpuState *cpu) {
    DecTask(cpu, 0xe813, TASK_CLONE_PARENT);
    if (!Bne(cpu, 0xe817)) {
        SetAbsX(cpu, 0xe819, TASK_CLONE_PARENT, SOUND_PERIOD);
        /* Only near the screen. */
        LdaAbsX(cpu, 0xe81f, TASK_Y);
        SubAbs(cpu, 0xe822, BG_SCROLL_Y);
        CmpImm(cpu, 0xe826, 0xfffc);
        if (!Bcs(cpu, 0xe829)) {
            CmpImm(cpu, 0xe82b, 0x113);
            if (Bcs(cpu, 0xe82e)) return Rts(cpu, 0xe848);
        }
        LdaAbsX(cpu, 0xe830, TASK_X);
        SubAbs(cpu, 0xe833, BG_SCROLL_X);
        CmpImm(cpu, 0xe837, 0xffe8);
        if (!Bcs(cpu, 0xe83a)) {
            CmpImm(cpu, 0xe83c, 0x11c);
            if (Bcs(cpu, 0xe83f)) return Rts(cpu, 0xe848);
        }
        GUEST_CALL(PlaySound(cpu, 0xe841, SOUND_LIGHTNING));
    }
    return Rts(cpu, 0xe848);
}

/* $84:E849: Y = a spark. Remember its start in TASK_WORD_B and TASK_WORD_A, two pixels
 * higher than the Kracko's place, and set layouts and update. */
static RecompReturn SparkSetup(CpuState *cpu) {
    LdaAbsY(cpu, 0xe849, TASK_X);
    StaAbsY(cpu, 0xe84c, TASK_WORD_B);
    LdaAbsY(cpu, 0xe84f, TASK_Y);
    SubImm(cpu, 0xe852, 2);
    StaAbsY(cpu, 0xe856, TASK_WORD_A);
    StaAbsY(cpu, 0xe859, TASK_Y);
    SetAbsY(cpu, 0xe85c, TASK_LAYOUTS, LAYOUTS_SPARK);
    SetAbsY(cpu, 0xe862, TASK_SPRITE_BUCKET, 4);
    SetTaskUpdate(cpu, 0xe868, 0x84e875);   /* SparkUpdate */
    return Rts(cpu, 0xe874);
}

/* $84:E875: Update of a spark: end when its Kracko is destroyed. */
static RecompReturn SparkUpdate(CpuState *cpu) {
    LdaAbsY(cpu, 0xe875, TASK_WORD_G);
    Tax(cpu, 0xe878);
    LdaAbsX(cpu, 0xe879, TASK_WORD_G);
    if (!Beq(cpu, 0xe87c)) {
        LdyDp(cpu, 0xe87e, DP_TASK);
        JmpLong(cpu, 0xe880, 0x80);
        return KdcHleTaskFree(cpu);
    }
    return Rtl(cpu, 0xe884);
}

/* $84:E885: Task $55, a spark that flies up from the Kracko for 6 frames, crackles there for
 * 10, and starts again, 6 times. */
static RecompReturn SparkUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xe885, SparkSetup));
    SetAbsY(cpu, 0xe888, TASK_LOOPS, 6);
    for (;;) {
        /* Fly out. */
        SetAbsY(cpu, 0xe88e, TASK_VELOCITY_Y_FRACTION, 0);
        SetAbsY(cpu, 0xe894, TASK_VELOCITY_Y, 0xfffe);
        SetAbsY(cpu, 0xe89a, TASK_ANIMATION, 0);
        SLEEP(0xe8a0, 1);
        SetAbsY(cpu, 0xe8a7, TASK_ANIMATION, 1);
        SLEEP(0xe8ad, 1);
        SetAbsY(cpu, 0xe8b4, TASK_ANIMATION, 0);
        SLEEP(0xe8ba, 1);
        /* Stop and crackle. */
        SetAbsY(cpu, 0xe8c1, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xe8c7, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xe8ca, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xe8cd, TASK_VELOCITY_Y_FRACTION);
        SetAbsY(cpu, 0xe8d0, TASK_ANIMATION, 1);
        SLEEP(0xe8d6, 1);
        SetAbsY(cpu, 0xe8dd, TASK_ANIMATION, 0);
        SLEEP(0xe8e3, 1);
        SetAbsY(cpu, 0xe8ea, TASK_ANIMATION, 1);
        SLEEP(0xe8f0, 1);
        SetAbsY(cpu, 0xe8f7, TASK_ANIMATION, 0);
        SLEEP(0xe8fd, 1);
        SetAbsY(cpu, 0xe904, TASK_ANIMATION, 1);
        SLEEP(0xe90a, 1);
        /* Back to the start. */
        LdaAbsY(cpu, 0xe911, TASK_WORD_B);
        StaAbsY(cpu, 0xe914, TASK_X);
        LdaAbsY(cpu, 0xe917, TASK_WORD_A);
        StaAbsY(cpu, 0xe91a, TASK_Y);
        DecTask(cpu, 0xe91d, TASK_LOOPS);
        if (Beq(cpu, 0xe921)) break;
        JmpAbs(cpu, 0xe923);
    }
    LdyDp(cpu, 0xe926, DP_TASK);
    JmpLong(cpu, 0xe928, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:E92C: Task $56, a spark that flies up and left from the Kracko for 6 frames, crackles
 * there for 10, and starts again, 5 times. */
static RecompReturn SparkUpLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xe92c, SparkSetup));
    SetAbsY(cpu, 0xe92f, TASK_LOOPS, 5);
    for (;;) {
        SetAbsY(cpu, 0xe935, TASK_ANIMATION, PICTURE_NONE);
        SLEEP(0xe93b, 2);
        /* Fly out. */
        SetAbsY(cpu, 0xe942, TASK_VELOCITY_X_FRACTION, 0xc000);
        SetAbsY(cpu, 0xe948, TASK_VELOCITY_X, 0xfffe);
        SetAbsY(cpu, 0xe94e, TASK_VELOCITY_Y_FRACTION, 0xc000);
        SetAbsY(cpu, 0xe954, TASK_VELOCITY_Y, 0xfffe);
        SetAbsY(cpu, 0xe95a, TASK_ANIMATION, 0);
        SLEEP(0xe960, 1);
        SetAbsY(cpu, 0xe967, TASK_ANIMATION, 1);
        SLEEP(0xe96d, 1);
        SetAbsY(cpu, 0xe974, TASK_ANIMATION, 0);
        SLEEP(0xe97a, 1);
        SetAbsY(cpu, 0xe981, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xe987, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xe98a, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xe98d, TASK_VELOCITY_Y_FRACTION);
        SetAbsY(cpu, 0xe990, TASK_ANIMATION, 1);
        SLEEP(0xe996, 1);
        SetAbsY(cpu, 0xe99d, TASK_ANIMATION, 0);
        SLEEP(0xe9a3, 1);
        SetAbsY(cpu, 0xe9aa, TASK_ANIMATION, 1);
        SLEEP(0xe9b0, 1);
        SetAbsY(cpu, 0xe9b7, TASK_ANIMATION, 0);
        SLEEP(0xe9bd, 1);
        SetAbsY(cpu, 0xe9c4, TASK_ANIMATION, 1);
        SLEEP(0xe9ca, 1);
        LdaAbsY(cpu, 0xe9d1, TASK_WORD_B);
        StaAbsY(cpu, 0xe9d4, TASK_X);
        LdaAbsY(cpu, 0xe9d7, TASK_WORD_A);
        StaAbsY(cpu, 0xe9da, TASK_Y);
        DecTask(cpu, 0xe9dd, TASK_LOOPS);
        if (Beq(cpu, 0xe9e1)) break;
        JmpAbs(cpu, 0xe9e3);
    }
    SetAbsY(cpu, 0xe9e6, TASK_ANIMATION, 0xffff);
    SLEEP(0xe9ec, 2);
    SetAbsY(cpu, 0xe9f3, TASK_VELOCITY_X_FRACTION, 0xc000);
    SetAbsY(cpu, 0xe9f9, TASK_VELOCITY_X, 0xfffe);
    SetAbsY(cpu, 0xe9ff, TASK_VELOCITY_Y_FRACTION, 0xc000);
    SetAbsY(cpu, 0xea05, TASK_VELOCITY_Y, 0xfffe);
    SetAbsY(cpu, 0xea0b, TASK_ANIMATION, 0);
    SLEEP(0xea11, 1);
    SetAbsY(cpu, 0xea18, TASK_ANIMATION, 1);
    SLEEP(0xea1e, 1);
    SetAbsY(cpu, 0xea25, TASK_ANIMATION, 0);
    SLEEP(0xea2b, 1);
    SetAbsY(cpu, 0xea32, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xea38, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xea3b, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xea3e, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xea41, TASK_ANIMATION, 1);
    SLEEP(0xea47, 1);
    SetAbsY(cpu, 0xea4e, TASK_ANIMATION, 0);
    SLEEP(0xea54, 1);
    LdyDp(cpu, 0xea5b, DP_TASK);
    JmpLong(cpu, 0xea5d, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:EA61: Task $57, a spark that flies up and right from the Kracko for 6 frames, crackles
 * there for 10, and starts again, 5 times. */
static RecompReturn SparkUpRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xea61, SparkSetup));
    SetAbsY(cpu, 0xea64, TASK_LOOPS, 5);
    for (;;) {
        SetAbsY(cpu, 0xea6a, TASK_ANIMATION, PICTURE_NONE);
        SLEEP(0xea70, 4);
        /* Fly out. */
        SetAbsY(cpu, 0xea77, TASK_VELOCITY_X_FRACTION, 0x4000);
        SetAbsY(cpu, 0xea7d, TASK_VELOCITY_X, 1);
        SetAbsY(cpu, 0xea83, TASK_VELOCITY_Y_FRACTION, 0xc000);
        SetAbsY(cpu, 0xea89, TASK_VELOCITY_Y, 0xfffe);
        SetAbsY(cpu, 0xea8f, TASK_ANIMATION, 0);
        SLEEP(0xea95, 1);
        SetAbsY(cpu, 0xea9c, TASK_ANIMATION, 1);
        SLEEP(0xeaa2, 1);
        SetAbsY(cpu, 0xeaa9, TASK_ANIMATION, 0);
        SLEEP(0xeaaf, 1);
        /* Stop and crackle. */
        SetAbsY(cpu, 0xeab6, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xeabc, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xeabf, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xeac2, TASK_VELOCITY_Y_FRACTION);
        SetAbsY(cpu, 0xeac5, TASK_ANIMATION, 1);
        SLEEP(0xeacb, 1);
        SetAbsY(cpu, 0xead2, TASK_ANIMATION, 0);
        SLEEP(0xead8, 1);
        SetAbsY(cpu, 0xeadf, TASK_ANIMATION, 1);
        SLEEP(0xeae5, 1);
        SetAbsY(cpu, 0xeaec, TASK_ANIMATION, 0);
        SLEEP(0xeaf2, 1);
        SetAbsY(cpu, 0xeaf9, TASK_ANIMATION, 1);
        SLEEP(0xeaff, 1);
        LdaAbsY(cpu, 0xeb06, TASK_WORD_B);
        StaAbsY(cpu, 0xeb09, TASK_X);
        LdaAbsY(cpu, 0xeb0c, TASK_WORD_A);
        StaAbsY(cpu, 0xeb0f, TASK_Y);
        DecTask(cpu, 0xeb12, TASK_LOOPS);
        if (Beq(cpu, 0xeb16)) break;
        JmpAbs(cpu, 0xeb18);
    }
    LdyDp(cpu, 0xeb1b, DP_TASK);
    JmpLong(cpu, 0xeb1d, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:EB21: Task $58, a spark that flies to the left from the Kracko for 6 frames, crackles
 * there for 10, and starts again, 4 times, and a last time in part. */
static RecompReturn SparkLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xeb21, SparkSetup));
    SetAbsY(cpu, 0xeb24, TASK_LOOPS, 4);
    for (;;) {
        SetAbsY(cpu, 0xeb2a, TASK_ANIMATION, PICTURE_NONE);
        SLEEP(0xeb30, 6);
        /* Fly out. */
        SetAbsY(cpu, 0xeb37, TASK_VELOCITY_X_FRACTION, 0);
        SetAbsY(cpu, 0xeb3d, TASK_VELOCITY_X, 0xfffe);
        SetAbsY(cpu, 0xeb43, TASK_VELOCITY_Y_FRACTION, 0xe000);
        SetAbsY(cpu, 0xeb49, TASK_VELOCITY_Y, 0xffff);
        SetAbsY(cpu, 0xeb4f, TASK_ANIMATION, 0);
        SLEEP(0xeb55, 1);
        SetAbsY(cpu, 0xeb5c, TASK_ANIMATION, 1);
        SLEEP(0xeb62, 1);
        SetAbsY(cpu, 0xeb69, TASK_ANIMATION, 0);
        SLEEP(0xeb6f, 1);
        /* Stop and crackle. */
        SetAbsY(cpu, 0xeb76, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xeb7c, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xeb7f, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xeb82, TASK_VELOCITY_Y_FRACTION);
        SetAbsY(cpu, 0xeb85, TASK_ANIMATION, 1);
        SLEEP(0xeb8b, 1);
        SetAbsY(cpu, 0xeb92, TASK_ANIMATION, 0);
        SLEEP(0xeb98, 1);
        SetAbsY(cpu, 0xeb9f, TASK_ANIMATION, 1);
        SLEEP(0xeba5, 1);
        SetAbsY(cpu, 0xebac, TASK_ANIMATION, 0);
        SLEEP(0xebb2, 1);
        SetAbsY(cpu, 0xebb9, TASK_ANIMATION, 1);
        SLEEP(0xebbf, 1);
        LdaAbsY(cpu, 0xebc6, TASK_WORD_B);
        StaAbsY(cpu, 0xebc9, TASK_X);
        LdaAbsY(cpu, 0xebcc, TASK_WORD_A);
        StaAbsY(cpu, 0xebcf, TASK_Y);
        DecTask(cpu, 0xebd2, TASK_LOOPS);
        if (Beq(cpu, 0xebd6)) break;
        JmpAbs(cpu, 0xebd8);
    }
    /* Once more, cut short by the end of the lightning. */
    SetAbsY(cpu, 0xebdb, TASK_VELOCITY_X_FRACTION, 0);
    SetAbsY(cpu, 0xebe1, TASK_VELOCITY_X, 0xfffe);
    SetAbsY(cpu, 0xebe7, TASK_VELOCITY_Y_FRACTION, 0xe000);
    SetAbsY(cpu, 0xebed, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xebf3, TASK_ANIMATION, 0);
    SLEEP(0xebf9, 1);
    SetAbsY(cpu, 0xec00, TASK_ANIMATION, 1);
    SLEEP(0xec06, 1);
    SetAbsY(cpu, 0xec0d, TASK_ANIMATION, 0);
    SLEEP(0xec13, 1);
    SetAbsY(cpu, 0xec1a, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xec20, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xec23, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xec26, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xec29, TASK_ANIMATION, 1);
    SLEEP(0xec2f, 1);
    LdyDp(cpu, 0xec36, DP_TASK);
    JmpLong(cpu, 0xec38, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:EC3C: Task $59, a spark that flies to the right from the Kracko for 6 frames, crackles
 * there for 10, and starts again, 5 times. */
static RecompReturn SparkRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xec3c, SparkSetup));
    SetAbsY(cpu, 0xec3f, TASK_LOOPS, 5);
    for (;;) {
        SetAbsY(cpu, 0xec45, TASK_ANIMATION, PICTURE_NONE);
        SLEEP(0xec4b, 5);
        /* Fly out. */
        SetAbsY(cpu, 0xec52, TASK_VELOCITY_X_FRACTION, 0);
        SetAbsY(cpu, 0xec58, TASK_VELOCITY_X, 2);
        SetAbsY(cpu, 0xec5e, TASK_VELOCITY_Y_FRACTION, 0xe000);
        SetAbsY(cpu, 0xec64, TASK_VELOCITY_Y, 0xffff);
        SetAbsY(cpu, 0xec6a, TASK_ANIMATION, 0);
        SLEEP(0xec70, 1);
        SetAbsY(cpu, 0xec77, TASK_ANIMATION, 1);
        SLEEP(0xec7d, 1);
        SetAbsY(cpu, 0xec84, TASK_ANIMATION, 0);
        SLEEP(0xec8a, 1);
        /* Stop and crackle. */
        SetAbsY(cpu, 0xec91, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xec97, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xec9a, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xec9d, TASK_VELOCITY_Y_FRACTION);
        SetAbsY(cpu, 0xeca0, TASK_ANIMATION, 1);
        SLEEP(0xeca6, 1);
        SetAbsY(cpu, 0xecad, TASK_ANIMATION, 0);
        SLEEP(0xecb3, 1);
        SetAbsY(cpu, 0xecba, TASK_ANIMATION, 1);
        SLEEP(0xecc0, 1);
        SetAbsY(cpu, 0xecc7, TASK_ANIMATION, 0);
        SLEEP(0xeccd, 1);
        SetAbsY(cpu, 0xecd4, TASK_ANIMATION, 1);
        SLEEP(0xecda, 1);
        LdaAbsY(cpu, 0xece1, TASK_WORD_B);
        StaAbsY(cpu, 0xece4, TASK_X);
        LdaAbsY(cpu, 0xece7, TASK_WORD_A);
        StaAbsY(cpu, 0xecea, TASK_Y);
        DecTask(cpu, 0xeced, TASK_LOOPS);
        if (Beq(cpu, 0xecf1)) break;
        JmpAbs(cpu, 0xecf3);
    }
    LdyDp(cpu, 0xecf6, DP_TASK);
    JmpLong(cpu, 0xecf8, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:ECFC: Task $5A, a spark that flies down and left from the Kracko for 6 frames,
 * crackles there for 10, and starts again, 5 times. */
static RecompReturn SparkDownLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xecfc, SparkSetup));
    SetAbsY(cpu, 0xecff, TASK_LOOPS, 5);
    for (;;) {
        SetAbsY(cpu, 0xed05, TASK_ANIMATION, PICTURE_NONE);
        SLEEP(0xed0b, 3);
        /* Fly out. */
        SetAbsY(cpu, 0xed12, TASK_VELOCITY_X_FRACTION, 0);
        SetAbsY(cpu, 0xed18, TASK_VELOCITY_X, 0xffff);
        SetAbsY(cpu, 0xed1e, TASK_VELOCITY_Y_FRACTION, 0);
        SetAbsY(cpu, 0xed24, TASK_VELOCITY_Y, 1);
        SetAbsY(cpu, 0xed2a, TASK_ANIMATION, 0);
        SLEEP(0xed30, 1);
        SetAbsY(cpu, 0xed37, TASK_ANIMATION, 1);
        SLEEP(0xed3d, 1);
        SetAbsY(cpu, 0xed44, TASK_ANIMATION, 0);
        SLEEP(0xed4a, 1);
        /* Stop and crackle. */
        SetAbsY(cpu, 0xed51, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xed57, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xed5a, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xed5d, TASK_VELOCITY_Y_FRACTION);
        SetAbsY(cpu, 0xed60, TASK_ANIMATION, 1);
        SLEEP(0xed66, 1);
        SetAbsY(cpu, 0xed6d, TASK_ANIMATION, 0);
        SLEEP(0xed73, 1);
        SetAbsY(cpu, 0xed7a, TASK_ANIMATION, 1);
        SLEEP(0xed80, 1);
        SetAbsY(cpu, 0xed87, TASK_ANIMATION, 0);
        SLEEP(0xed8d, 1);
        SetAbsY(cpu, 0xed94, TASK_ANIMATION, 1);
        SLEEP(0xed9a, 1);
        LdaAbsY(cpu, 0xeda1, TASK_WORD_B);
        StaAbsY(cpu, 0xeda4, TASK_X);
        LdaAbsY(cpu, 0xeda7, TASK_WORD_A);
        StaAbsY(cpu, 0xedaa, TASK_Y);
        DecTask(cpu, 0xedad, TASK_LOOPS);
        if (Beq(cpu, 0xedb1)) break;
        JmpAbs(cpu, 0xedb3);
    }
    LdyDp(cpu, 0xedb6, DP_TASK);
    JmpLong(cpu, 0xedb8, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:EDBC: Task $5B, a spark that flies down and right from the Kracko for 6 frames,
 * crackles there for 10, and starts again, 4 times, and a last time in part. */
static RecompReturn SparkDownRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xedbc, SparkSetup));
    SetAbsY(cpu, 0xedbf, TASK_LOOPS, 4);
    for (;;) {
        SetAbsY(cpu, 0xedc5, TASK_ANIMATION, PICTURE_NONE);
        SLEEP(0xedcb, 7);
        /* Fly out. */
        SetAbsY(cpu, 0xedd2, TASK_VELOCITY_X_FRACTION, 0);
        SetAbsY(cpu, 0xedd8, TASK_VELOCITY_X, 1);
        SetAbsY(cpu, 0xedde, TASK_VELOCITY_Y_FRACTION, 0);
        SetAbsY(cpu, 0xede4, TASK_VELOCITY_Y, 1);
        SetAbsY(cpu, 0xedea, TASK_ANIMATION, 0);
        SLEEP(0xedf0, 1);
        SetAbsY(cpu, 0xedf7, TASK_ANIMATION, 1);
        SLEEP(0xedfd, 1);
        SetAbsY(cpu, 0xee04, TASK_ANIMATION, 0);
        SLEEP(0xee0a, 1);
        /* Stop and crackle. */
        SetAbsY(cpu, 0xee11, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xee17, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xee1a, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xee1d, TASK_VELOCITY_Y_FRACTION);
        SetAbsY(cpu, 0xee20, TASK_ANIMATION, 1);
        SLEEP(0xee26, 1);
        SetAbsY(cpu, 0xee2d, TASK_ANIMATION, 0);
        SLEEP(0xee33, 1);
        SetAbsY(cpu, 0xee3a, TASK_ANIMATION, 1);
        SLEEP(0xee40, 1);
        SetAbsY(cpu, 0xee47, TASK_ANIMATION, 0);
        SLEEP(0xee4d, 1);
        SetAbsY(cpu, 0xee54, TASK_ANIMATION, 1);
        SLEEP(0xee5a, 1);
        LdaAbsY(cpu, 0xee61, TASK_WORD_B);
        StaAbsY(cpu, 0xee64, TASK_X);
        LdaAbsY(cpu, 0xee67, TASK_WORD_A);
        StaAbsY(cpu, 0xee6a, TASK_Y);
        DecTask(cpu, 0xee6d, TASK_LOOPS);
        if (Beq(cpu, 0xee71)) break;
        JmpAbs(cpu, 0xee73);
    }
    /* Once more, cut short by the end of the lightning. */
    SetAbsY(cpu, 0xee76, TASK_VELOCITY_X_FRACTION, 0);
    SetAbsY(cpu, 0xee7c, TASK_VELOCITY_X, 1);
    SetAbsY(cpu, 0xee82, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xee88, TASK_VELOCITY_Y, 1);
    SetAbsY(cpu, 0xee8e, TASK_ANIMATION, 0);
    SLEEP(0xee94, 1);
    SetAbsY(cpu, 0xee9b, TASK_ANIMATION, 1);
    SLEEP(0xeea1, 1);
    SetAbsY(cpu, 0xeea8, TASK_ANIMATION, 0);
    SLEEP(0xeeae, 1);
    LdyDp(cpu, 0xeeb5, DP_TASK);
    JmpLong(cpu, 0xeeb7, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:EEBB: Task $3C: the burst of a destroyed Kracko. 14 pictures, then end. */
static RecompReturn KrackoBurstTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xeebb, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xeec1, TASK_LAYOUTS, LAYOUTS_KRACKO_BURST);
    SetAbsY(cpu, 0xeec7, TASK_ANIMATION, 0);
    SLEEP(0xeecd, 3);
    /* Slow pictures, quick ones, and slow ones again. */
    SetAbsY(cpu, 0xeed4, TASK_LOOPS, 3);
    for (;;) {
        IncTask(cpu, 0xeeda, TASK_ANIMATION);
        SLEEP(0xeede, 3);
        DecTask(cpu, 0xeee5, TASK_LOOPS);
        if (Beq(cpu, 0xeee9)) break;
        JmpAbs(cpu, 0xeeeb);
    }
    SetAbsY(cpu, 0xeeee, TASK_LOOPS, 3);
    for (;;) {
        IncTask(cpu, 0xeef4, TASK_ANIMATION);
        SLEEP(0xeef8, 1);
        DecTask(cpu, 0xeeff, TASK_LOOPS);
        if (Beq(cpu, 0xef03)) break;
        JmpAbs(cpu, 0xef05);
    }
    SetAbsY(cpu, 0xef08, TASK_LOOPS, 7);
    for (;;) {
        IncTask(cpu, 0xef0e, TASK_ANIMATION);
        SLEEP(0xef12, 3);
        DecTask(cpu, 0xef19, TASK_LOOPS);
        if (Beq(cpu, 0xef1d)) break;
        JmpAbs(cpu, 0xef1f);
    }
    LdyDp(cpu, 0xef22, DP_TASK);
    JmpLong(cpu, 0xef24, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

const KdcRoutine kdc_kracko_routines[] = {
    { 0x84e166, 2, 0, KrackoSetup, NULL },
    { 0x84e1b4, 3, 0, KrackoUpdate, NULL },
    { 0x84e217, 3, 0, KrackoDraw, NULL },
    { 0x84e254, 0, 0, KrackoCalmTask, RESUMES(0xe267) },
    { 0x84e26a, 0, 0, KrackoSlowTask, RESUMES(0xe27d, 0xe28d, 0xe29d, 0xe2ad, 0xe2bd, 0xe2cd,
        0xe2dd, 0xe2ed) },
    { 0x84e2f0, 0, 0, KrackoQuickTask, RESUMES(0xe303, 0xe313, 0xe323, 0xe333, 0xe343, 0xe353,
        0xe363, 0xe373) },
    { 0x84e376, 0, 0, KrackoRest192, RESUMES(0xe383, 0xe390, 0xe39d, 0xe3aa, 0xe3b7, 0xe3c4,
        0xe3d1) },
    { 0x84e3de, 0, 0, KrackoRest128, RESUMES(0xe3eb, 0xe3f8, 0xe405, 0xe412, 0xe41f, 0xe42c,
        0xe439) },
    { 0x84e446, 0, 0, KrackoRest64, RESUMES(0xe453, 0xe460, 0xe46d) },
    { 0x84e47a, 0, 0, KrackoRest32, RESUMES(0xe487, 0xe494, 0xe4a1, 0xe4ae) },
    { 0x84e4bb, 0, 0, KrackoAttack, RESUMES(0xe54c, 0xe559, 0xe566, 0xe573, 0xe580, 0xe58d, 0xe5a5,
        0xe5b2, 0xe5f2, 0xe605, 0xe612, 0xe625, 0xe638, 0xe645) },
    { 0x84e667, 3, 0, LightningTask, RESUMES(0xe73d) },
    { 0x84e743, 3, 0, LightningDraw, NULL },
    { 0x84e813, 2, 0, LightningSound, NULL },
    { 0x84e849, 2, 0, SparkSetup, NULL },
    { 0x84e875, 3, 0, SparkUpdate, NULL },
    { 0x84e885, 3, 0, SparkUp, RESUMES(0xe8a7, 0xe8b4, 0xe8c1, 0xe8dd, 0xe8ea, 0xe8f7, 0xe904,
        0xe911) },
    { 0x84e92c, 3, 0, SparkUpLeft, RESUMES(0xe942, 0xe967, 0xe974, 0xe981, 0xe99d, 0xe9aa, 0xe9b7,
        0xe9c4, 0xe9d1, 0xe9f3, 0xea18, 0xea25, 0xea32, 0xea4e, 0xea5b) },
    { 0x84ea61, 3, 0, SparkUpRight, RESUMES(0xea77, 0xea9c, 0xeaa9, 0xeab6, 0xead2, 0xeadf, 0xeaec,
        0xeaf9, 0xeb06) },
    { 0x84eb21, 3, 0, SparkLeft, RESUMES(0xeb37, 0xeb5c, 0xeb69, 0xeb76, 0xeb92, 0xeb9f, 0xebac,
        0xebb9, 0xebc6, 0xec00, 0xec0d, 0xec1a, 0xec36) },
    { 0x84ec3c, 3, 0, SparkRight, RESUMES(0xec52, 0xec77, 0xec84, 0xec91, 0xecad, 0xecba, 0xecc7,
        0xecd4, 0xece1) },
    { 0x84ecfc, 3, 0, SparkDownLeft, RESUMES(0xed12, 0xed37, 0xed44, 0xed51, 0xed6d, 0xed7a,
        0xed87, 0xed94, 0xeda1) },
    { 0x84edbc, 3, 0, SparkDownRight, RESUMES(0xedd2, 0xedf7, 0xee04, 0xee11, 0xee2d, 0xee3a,
        0xee47, 0xee54, 0xee61, 0xee9b, 0xeea8, 0xeeb5) },
    { 0x84eebb, 3, 0, KrackoBurstTask, RESUMES(0xeed4, 0xeee5, 0xeeff, 0xef19) },
};
const unsigned kdc_kracko_routine_count =
    sizeof(kdc_kracko_routines) / sizeof(kdc_kracko_routines[0]);
