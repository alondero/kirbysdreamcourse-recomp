/* The dance after a tied match, $83:EFE7-$83:F984.
 *
 * Both Kirbys dance, each with one partner, and the two pairs do the same steps as mirror
 * images. There is only one dance for all courses, and no finale: each script runs to the
 * last pose, and player 1's ends the ceremony. As in src/decomp_award_dance.c, every shadow
 * has a script of its own with the sideways part of the motion. Bank $85
 * (src/decomp_award_ceremony.c) starts the scripts.
 *
 * docs/dances.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    TASK_WORD_A = 0x539c, TASK_LOOPS = 0x631c, AWARD_DANCE_STATE = 0x698a,

    /* Values. */
    FACING_FRONT = 0xe, SLEEP_LONG = 0x7fff, DANCE_OVER = 0xffff,
};


/* $83:EFE7: The Kirby of player 1 after a tie: two jumps to the left, a circle, a jump, a
 * run to the right with turns, and half a circle. Mirrors TieDancePlayerTwo. Ends the
 * ceremony and stays as it is. */
static RecompReturn TieDancePlayerOne(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, facing the player. */
    SetAbsY(cpu, 0xefe7, TASK_SPRITE_BUCKET, 3);
    LdaImm(cpu, 0xefed, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xeff0, 0x85, AwardPoseReady));
    SLEEP(0xeff4, 15);
    /* A quick jump to the left. */
    TASK_MOVE_PULLED(0xeffb, 0x44, 0, 4, 0, 0xc0, 0x8b);
    LdaImm(cpu, 0xf007, 0x300);
    GUEST_CALL(JslBody(cpu, 0xf00a, 0x85, AwardPoseGesture));
    SLEEP(0xf00e, 15);
    /* Land, squash and crouch. */
    TASK_HALT(0xf015);
    LdaImm(cpu, 0xf018, 0x60a);
    GUEST_CALL(JslBody(cpu, 0xf01b, 0x85, AwardPoseRollFacing));
    SLEEP(0xf01f, 3);
    LdaImm(cpu, 0xf026, 0xa);
    GUEST_CALL(JslBody(cpu, 0xf029, 0x85, AwardPoseCrouch));
    SLEEP(0xf02d, 7);
    /* A longer jump to the left, rolled up. */
    TASK_MOVE_PULLED(0xf034, 0x4b, 0, 4, 0, 0xc0, 0x6b);
    LdaImm(cpu, 0xf040, 0xa);
    GUEST_CALL(JslBody(cpu, 0xf043, 0x85, AwardPoseRollFacing));
    SLEEP(0xf047, 7);
    LdaImm(cpu, 0xf04e, 0x10a);
    GUEST_CALL(JslBody(cpu, 0xf051, 0x85, AwardPoseRollFacing));
    SLEEP(0xf055, 7);
    /* Land and look at the player. */
    TASK_HALT(0xf05c);
    LdaImm(cpu, 0xf05f, 0x10e);
    GUEST_CALL(JslBody(cpu, 0xf062, 0x85, AwardPoseRollFacing));
    SLEEP(0xf066, 22);
    /* A full circle in 72 frames while he turns round once. */
    TASK_MOVE(0xf06d, 0x80, -0x380, 1, 0);
    SetAbsY(cpu, 0xf076, TASK_WORD_A, 0x10e);
    SetAbsY(cpu, 0xf07c, TASK_LOOPS, 8);
    for (;;) {
        LdaAbsY(cpu, 0xf082, TASK_WORD_A);
        DecA(cpu, 0xf085);
        DecA(cpu, 0xf086);
        AndImm(cpu, 0xf087, 0xf);
        StaAbsY(cpu, 0xf08a, TASK_WORD_A);
        OraImm(cpu, 0xf08d, 0x100);
        GUEST_CALL(JslBody(cpu, 0xf090, 0x85, AwardPoseRollFacing));
        SLEEP(0xf094, 8);
        DecTask(cpu, 0xf09b, TASK_LOOPS);
        if (Beq(cpu, 0xf09f)) break;
        JmpAbs(cpu, 0xf0a1);
    }
    /* A jump on the spot. */
    TASK_MOVE_PULLED(0xf0a4, 0x40, 0, 4, 0, 0xc0, 0x80);
    SetAbsY(cpu, 0xf0b0, TASK_WORD_A, 0x10e);
    SetAbsY(cpu, 0xf0b6, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xf0bc, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf0bf, 0x85, AwardPoseRollFacing));
        LdaAbsY(cpu, 0xf0c3, TASK_WORD_A);
        AddImm(cpu, 0xf0c6, 0x100);
        StaAbsY(cpu, 0xf0ca, TASK_WORD_A);
        SLEEP(0xf0cd, 3);
        DecTask(cpu, 0xf0d4, TASK_LOOPS);
        if (Beq(cpu, 0xf0d8)) break;
        JmpAbs(cpu, 0xf0da);
    }
    /* Drawn behind his partner from here. */
    SetAbsY(cpu, 0xf0dd, TASK_SPRITE_BUCKET, 5);
    LdaImm(cpu, 0xf0e3, 0x50e);
    GUEST_CALL(JslBody(cpu, 0xf0e6, 0x85, AwardPoseRollFacing));
    SLEEP(0xf0ea, 3);
    /* Land and stand on one leg. */
    TASK_HALT(0xf0f1);
    LdaImm(cpu, 0xf0f4, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf0f7, 0x85, AwardPoseKick));
    SLEEP(0xf0fb, 28);
    LdaImm(cpu, 0xf102, 0);
    GUEST_CALL(JslBody(cpu, 0xf105, 0x85, AwardPoseKick));
    SLEEP(0xf109, 3);
    LdaImm(cpu, 0xf110, 2);
    GUEST_CALL(JslBody(cpu, 0xf113, 0x85, AwardPoseKick));
    SLEEP(0xf117, 3);
    /* Run to the right with one turn, arms up. */
    TASK_DRIFT(0xf11e, 0xf0, 0);
    SetAbsY(cpu, 0xf125, TASK_WORD_A, 2);
    SetAbsY(cpu, 0xf12b, TASK_LOOPS, 8);
    for (;;) {
        LdaAbsY(cpu, 0xf131, TASK_WORD_A);
        IncA(cpu, 0xf134);
        IncA(cpu, 0xf135);
        AndImm(cpu, 0xf136, 0xff0f);
        StaAbsY(cpu, 0xf139, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf13c, 0x85, AwardPoseArmsUp));
        SLEEP(0xf140, 3);
        DecTask(cpu, 0xf147, TASK_LOOPS);
        if (Beq(cpu, 0xf14b)) break;
        JmpAbs(cpu, 0xf14d);
    }
    /* Stop on one leg. */
    TASK_DRIFT(0xf150, 0, 0);
    SetAbsY(cpu, 0xf157, TASK_WORD_A, 2);
    GUEST_CALL(JslBody(cpu, 0xf15d, 0x85, AwardPoseKick));
    SLEEP(0xf161, 31);
    /* Half a circle in 24 frames, on one leg. */
    TASK_MOVE(0xf168, 0xc0, 0x590, 2, 0);
    SetAbsY(cpu, 0xf171, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xf177, TASK_WORD_A);
        IncA(cpu, 0xf17a);
        IncA(cpu, 0xf17b);
        AndImm(cpu, 0xf17c, 0xff0f);
        StaAbsY(cpu, 0xf17f, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf182, 0x85, AwardPoseKick));
        SLEEP(0xf186, 5);
        DecTask(cpu, 0xf18d, TASK_LOOPS);
        if (Beq(cpu, 0xf191)) break;
        JmpAbs(cpu, 0xf193);
    }
    /* Stop, squash. */
    TASK_MOVE(0xf196, 0, 0, 0, 0);
    LdaImm(cpu, 0xf19f, 0xa);
    GUEST_CALL(JslBody(cpu, 0xf1a2, 0x85, AwardPoseKick));
    SLEEP(0xf1a6, 15);
    GUEST_CALL(JslBody(cpu, 0xf1ad, 0x85, AwardPoseLand));
    SLEEP(0xf1b1, 31);
    /* The last pose for 90 frames, then tell the scene that the dance is over. */
    GUEST_CALL(JslBody(cpu, 0xf1b8, 0x85, AwardPoseStand));
    SLEEP(0xf1bc, 89);
    SetAbs(cpu, 0xf1c3, AWARD_DANCE_STATE, DANCE_OVER);
    LdyDp(cpu, 0xf1c9, DP_TASK);
    SetAbsY(cpu, 0xf1cb, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xf1d1, 0x83f1c9);
    return Rtl(cpu, 0xf1dd);
    }
}

/* $83:F1DE: The left partner, made by player 1: a circle with turns, two somersaults, and a
 * jump back to the left. Stays as it is after that. */
static RecompReturn TieDanceLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, facing the player. */
    SetAbsY(cpu, 0xf1de, TASK_SPRITE_BUCKET, 5);
    LdaImm(cpu, 0xf1e4, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf1e7, 0x85, AwardPoseReady));
    SLEEP(0xf1eb, 15);
    /* Crouch while the others jump. */
    LdaImm(cpu, 0xf1f2, 2);
    GUEST_CALL(JslBody(cpu, 0xf1f5, 0x85, AwardPoseCrouch));
    SLEEP(0xf1f9, 32);
    /* Up again and on one leg. */
    LdaImm(cpu, 0xf200, 2);
    GUEST_CALL(JslBody(cpu, 0xf203, 0x85, AwardPoseArmsUp));
    SLEEP(0xf207, 5);
    LdaImm(cpu, 0xf20e, 0);
    GUEST_CALL(JslBody(cpu, 0xf211, 0x85, AwardPoseArmsUp));
    SLEEP(0xf215, 4);
    LdaImm(cpu, 0xf21c, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf21f, 0x85, AwardPoseKick));
    SLEEP(0xf223, 22);
    /* A full circle in 72 frames with turns on one leg. */
    TASK_MOVE(0xf22a, 0x80, -0x380, 1, 0);
    SetAbsY(cpu, 0xf233, TASK_WORD_A, FACING_FRONT);
    SetAbsY(cpu, 0xf239, TASK_LOOPS, 0xc);
    for (;;) {
        LdaAbsY(cpu, 0xf23f, TASK_WORD_A);
        DecA(cpu, 0xf242);
        AndImm(cpu, 0xf243, 0xf);
        StaAbsY(cpu, 0xf246, TASK_WORD_A);
        OraImm(cpu, 0xf249, 0);
        GUEST_CALL(JslBody(cpu, 0xf24c, 0x85, AwardPoseKick));
        SLEEP(0xf250, 5);
        DecTask(cpu, 0xf257, TASK_LOOPS);
        if (Beq(cpu, 0xf25b)) break;
        JmpAbs(cpu, 0xf25d);
    }
    /* A somersault on the spot. */
    TASK_MOVE_PULLED(0xf260, 0x40, 0, 4, 0, 0xc0, 0x4f);
    SetAbsY(cpu, 0xf26c, TASK_WORD_A, FACING_FRONT);
    SetAbsY(cpu, 0xf272, TASK_LOOPS, 5);
    for (;;) {
        LdaAbsY(cpu, 0xf278, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf27b, 0x85, AwardPoseRollFacing));
        LdaAbsY(cpu, 0xf27f, TASK_WORD_A);
        AddImm(cpu, 0xf282, 0x100);
        StaAbsY(cpu, 0xf286, TASK_WORD_A);
        SLEEP(0xf289, 3);
        DecTask(cpu, 0xf290, TASK_LOOPS);
        if (Beq(cpu, 0xf294)) break;
        JmpAbs(cpu, 0xf296);
    }
    /* Drawn in front of his Kirby from here. */
    SetAbsY(cpu, 0xf299, TASK_SPRITE_BUCKET, 3);
    LdaImm(cpu, 0xf29f, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf2a2, 0x85, AwardPoseRollFacing));
    SLEEP(0xf2a6, 3);
    /* Land and look at the player. */
    TASK_HALT(0xf2ad);
    LdaImm(cpu, 0xf2b0, 0x10e);
    GUEST_CALL(JslBody(cpu, 0xf2b3, 0x85, AwardPoseRollFacing));
    SLEEP(0xf2b7, 28);
    /* A second, longer somersault. */
    TASK_MOVE_PULLED(0xf2be, 0x40, 0, 4, 0, 0xc0, 0x6a);
    SetAbsY(cpu, 0xf2ca, TASK_WORD_A, FACING_FRONT);
    SetAbsY(cpu, 0xf2d0, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xf2d6, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf2d9, 0x85, AwardPoseRollFacing));
        LdaAbsY(cpu, 0xf2dd, TASK_WORD_A);
        AddImm(cpu, 0xf2e0, 0x100);
        StaAbsY(cpu, 0xf2e4, TASK_WORD_A);
        SLEEP(0xf2e7, 3);
        DecTask(cpu, 0xf2ee, TASK_LOOPS);
        if (Beq(cpu, 0xf2f2)) break;
        JmpAbs(cpu, 0xf2f4);
    }
    /* Land and stand; turn to the side. */
    TASK_HALT(0xf2f7);
    GUEST_CALL(JslBody(cpu, 0xf2fa, 0x85, AwardPoseLand));
    SLEEP(0xf2fe, 43);
    LdaImm(cpu, 0xf305, 0);
    GUEST_CALL(JslBody(cpu, 0xf308, 0x85, AwardPoseRollFacing));
    SLEEP(0xf30c, 7);
    /* A jump to the left, rolling backward. */
    TASK_MOVE_PULLED(0xf313, 0x48, 0, 4, 0, 0xc0, 0x52);
    SetAbsY(cpu, 0xf31f, TASK_WORD_A, 0x500);
    SetAbsY(cpu, 0xf325, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xf32b, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf32e, 0x85, AwardPoseRollFacing));
        LdaAbsY(cpu, 0xf332, TASK_WORD_A);
        SubImm(cpu, 0xf335, 0x100);
        StaAbsY(cpu, 0xf339, TASK_WORD_A);
        SLEEP(0xf33c, 3);
        DecTask(cpu, 0xf343, TASK_LOOPS);
        if (Beq(cpu, 0xf347)) break;
        JmpAbs(cpu, 0xf349);
    }
    /* Land. */
    TASK_HALT(0xf34c);
    GUEST_CALL(JslBody(cpu, 0xf34f, 0x85, AwardPoseLand));
    SLEEP(0xf353, 39);
    /* The last pose. */
    GUEST_CALL(JslBody(cpu, 0xf35a, 0x85, AwardPoseStand));
    LdyDp(cpu, 0xf35e, DP_TASK);
    SetAbsY(cpu, 0xf360, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xf366, 0x83f35e);
    return Rtl(cpu, 0xf372);
    }
}

/* $83:F373: The Kirby of player 2 after a tie: the steps of TieDancePlayerOne the other way
 * round, but without the end of the ceremony. Stays as it is after that. */
static RecompReturn TieDancePlayerTwo(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, facing the player. */
    SetAbsY(cpu, 0xf373, TASK_SPRITE_BUCKET, 4);
    LdaImm(cpu, 0xf379, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf37c, 0x85, AwardPoseReady));
    SLEEP(0xf380, 15);
    /* A quick jump to the right. */
    TASK_MOVE_PULLED(0xf387, 0x3a, 0, 4, 0, 0xc0, 0x8b);
    LdaImm(cpu, 0xf393, 0x300);
    GUEST_CALL(JslBody(cpu, 0xf396, 0x85, AwardPoseGesture));
    SLEEP(0xf39a, 15);
    /* Land, squash and crouch. */
    TASK_HALT(0xf3a1);
    LdaImm(cpu, 0xf3a4, 0x602);
    GUEST_CALL(JslBody(cpu, 0xf3a7, 0x85, AwardPoseRollFacing));
    SLEEP(0xf3ab, 3);
    LdaImm(cpu, 0xf3b2, 2);
    GUEST_CALL(JslBody(cpu, 0xf3b5, 0x85, AwardPoseCrouch));
    SLEEP(0xf3b9, 7);
    /* A longer jump to the right, rolled up. */
    TASK_MOVE_PULLED(0xf3c0, 0x35, 0, 4, 0, 0xc0, 0x6b);
    LdaImm(cpu, 0xf3cc, 2);
    GUEST_CALL(JslBody(cpu, 0xf3cf, 0x85, AwardPoseRollFacing));
    SLEEP(0xf3d3, 7);
    LdaImm(cpu, 0xf3da, 0x102);
    GUEST_CALL(JslBody(cpu, 0xf3dd, 0x85, AwardPoseRollFacing));
    SLEEP(0xf3e1, 7);
    /* Land and look at the player. */
    TASK_HALT(0xf3e8);
    SetAbsY(cpu, 0xf3eb, TASK_WORD_A, 0x10e);
    GUEST_CALL(JslBody(cpu, 0xf3f1, 0x85, AwardPoseRollFacing));
    SLEEP(0xf3f5, 22);
    /* A full circle in 72 frames while he turns round once. */
    TASK_MOVE(0xf3fc, 0, 0x380, 1, 0);
    SetAbsY(cpu, 0xf405, TASK_LOOPS, 8);
    for (;;) {
        LdaAbsY(cpu, 0xf40b, TASK_WORD_A);
        IncA(cpu, 0xf40e);
        IncA(cpu, 0xf40f);
        AndImm(cpu, 0xf410, 0xff0f);
        StaAbsY(cpu, 0xf413, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf416, 0x85, AwardPoseRollFacing));
        SLEEP(0xf41a, 8);
        DecTask(cpu, 0xf421, TASK_LOOPS);
        if (Beq(cpu, 0xf425)) break;
        JmpAbs(cpu, 0xf427);
    }
    /* A jump on the spot. */
    TASK_MOVE_PULLED(0xf42a, 0x40, 0, 4, 0, 0xc0, 0x80);
    SetAbsY(cpu, 0xf436, TASK_WORD_A, 0x10e);
    SetAbsY(cpu, 0xf43c, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xf442, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf445, 0x85, AwardPoseRollFacing));
        LdaAbsY(cpu, 0xf449, TASK_WORD_A);
        AddImm(cpu, 0xf44c, 0x100);
        StaAbsY(cpu, 0xf450, TASK_WORD_A);
        SLEEP(0xf453, 3);
        DecTask(cpu, 0xf45a, TASK_LOOPS);
        if (Beq(cpu, 0xf45e)) break;
        JmpAbs(cpu, 0xf460);
    }
    /* Drawn behind his partner from here. */
    SetAbsY(cpu, 0xf463, TASK_SPRITE_BUCKET, 6);
    LdaImm(cpu, 0xf469, 0x50e);
    GUEST_CALL(JslBody(cpu, 0xf46c, 0x85, AwardPoseRollFacing));
    SLEEP(0xf470, 3);
    /* Land and stand on one leg. */
    TASK_HALT(0xf477);
    LdaImm(cpu, 0xf47a, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf47d, 0x85, AwardPoseKick));
    SLEEP(0xf481, 28);
    LdaImm(cpu, 0xf488, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf48b, 0x85, AwardPoseKick));
    SLEEP(0xf48f, 3);
    LdaImm(cpu, 0xf496, 0xa);
    GUEST_CALL(JslBody(cpu, 0xf499, 0x85, AwardPoseKick));
    SLEEP(0xf49d, 3);
    /* Run to the left with one turn, arms up. */
    TASK_DRIFT(0xf4a4, -0xf0, 0);
    SetAbsY(cpu, 0xf4ab, TASK_WORD_A, 0xc);
    SetAbsY(cpu, 0xf4b1, TASK_LOOPS, 8);
    for (;;) {
        LdaAbsY(cpu, 0xf4b7, TASK_WORD_A);
        DecA(cpu, 0xf4ba);
        DecA(cpu, 0xf4bb);
        AndImm(cpu, 0xf4bc, 0xf);
        StaAbsY(cpu, 0xf4bf, TASK_WORD_A);
        OraImm(cpu, 0xf4c2, 0);
        GUEST_CALL(JslBody(cpu, 0xf4c5, 0x85, AwardPoseArmsUp));
        SLEEP(0xf4c9, 3);
        DecTask(cpu, 0xf4d0, TASK_LOOPS);
        if (Beq(cpu, 0xf4d4)) break;
        JmpAbs(cpu, 0xf4d6);
    }
    /* Stop on one leg. */
    TASK_DRIFT(0xf4d9, 0, 0);
    SetAbsY(cpu, 0xf4e0, TASK_WORD_A, 0xa);
    GUEST_CALL(JslBody(cpu, 0xf4e6, 0x85, AwardPoseKick));
    SLEEP(0xf4ea, 31);
    /* Half a circle in 24 frames, on one leg. */
    TASK_MOVE(0xf4f1, 0x40, 0x590, 2, 0);
    SetAbsY(cpu, 0xf4fa, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xf500, TASK_WORD_A);
        IncA(cpu, 0xf503);
        IncA(cpu, 0xf504);
        AndImm(cpu, 0xf505, 0xff0f);
        StaAbsY(cpu, 0xf508, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf50b, 0x85, AwardPoseKick));
        SLEEP(0xf50f, 5);
        DecTask(cpu, 0xf516, TASK_LOOPS);
        if (Beq(cpu, 0xf51a)) break;
        JmpAbs(cpu, 0xf51c);
    }
    /* Stop, squash. */
    TASK_MOVE(0xf51f, 0, 0, 0, 0);
    LdaImm(cpu, 0xf528, 2);
    GUEST_CALL(JslBody(cpu, 0xf52b, 0x85, AwardPoseKick));
    SLEEP(0xf52f, 15);
    GUEST_CALL(JslBody(cpu, 0xf536, 0x85, AwardPoseLand));
    SLEEP(0xf53a, 31);
    /* The last pose. Player 1 ends the ceremony. */
    GUEST_CALL(JslBody(cpu, 0xf541, 0x85, AwardPoseStand));
    LdyDp(cpu, 0xf545, DP_TASK);
    SetAbsY(cpu, 0xf547, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xf54d, 0x83f545);
    return Rtl(cpu, 0xf559);
    }
}

/* $83:F55A: The right partner, made by player 2: TieDanceLeft the other way round. Stays as
 * it is after that. */
static RecompReturn TieDanceRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, facing the player. */
    SetAbsY(cpu, 0xf55a, TASK_SPRITE_BUCKET, 6);
    LdaImm(cpu, 0xf560, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf563, 0x85, AwardPoseReady));
    SLEEP(0xf567, 15);
    /* Crouch while the others jump. */
    LdaImm(cpu, 0xf56e, 0xa);
    GUEST_CALL(JslBody(cpu, 0xf571, 0x85, AwardPoseCrouch));
    SLEEP(0xf575, 32);
    /* Up again and on one leg. */
    LdaImm(cpu, 0xf57c, 0xa);
    GUEST_CALL(JslBody(cpu, 0xf57f, 0x85, AwardPoseArmsUp));
    SLEEP(0xf583, 5);
    LdaImm(cpu, 0xf58a, 0xc);
    GUEST_CALL(JslBody(cpu, 0xf58d, 0x85, AwardPoseArmsUp));
    SLEEP(0xf591, 4);
    SetAbsY(cpu, 0xf598, TASK_WORD_A, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf59e, 0x85, AwardPoseKick));
    SLEEP(0xf5a2, 22);
    /* A full circle in 72 frames with turns on one leg. */
    TASK_MOVE(0xf5a9, 0, 0x380, 1, 0);
    SetAbsY(cpu, 0xf5b2, TASK_LOOPS, 0xc);
    for (;;) {
        LdaAbsY(cpu, 0xf5b8, TASK_WORD_A);
        IncA(cpu, 0xf5bb);
        AndImm(cpu, 0xf5bc, 0xff0f);
        StaAbsY(cpu, 0xf5bf, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf5c2, 0x85, AwardPoseKick));
        SLEEP(0xf5c6, 5);
        DecTask(cpu, 0xf5cd, TASK_LOOPS);
        if (Beq(cpu, 0xf5d1)) break;
        JmpAbs(cpu, 0xf5d3);
    }
    /* A somersault on the spot. */
    TASK_MOVE_PULLED(0xf5d6, 0x40, 0, 4, 0, 0xc0, 0x4f);
    SetAbsY(cpu, 0xf5e2, TASK_WORD_A, FACING_FRONT);
    SetAbsY(cpu, 0xf5e8, TASK_LOOPS, 5);
    for (;;) {
        LdaAbsY(cpu, 0xf5ee, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf5f1, 0x85, AwardPoseRollFacing));
        LdaAbsY(cpu, 0xf5f5, TASK_WORD_A);
        AddImm(cpu, 0xf5f8, 0x100);
        StaAbsY(cpu, 0xf5fc, TASK_WORD_A);
        SLEEP(0xf5ff, 3);
        DecTask(cpu, 0xf606, TASK_LOOPS);
        if (Beq(cpu, 0xf60a)) break;
        JmpAbs(cpu, 0xf60c);
    }
    /* Drawn in front of his Kirby from here. */
    SetAbsY(cpu, 0xf60f, TASK_SPRITE_BUCKET, 4);
    LdaImm(cpu, 0xf615, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xf618, 0x85, AwardPoseRollFacing));
    SLEEP(0xf61c, 3);
    /* Land and look at the player. */
    TASK_HALT(0xf623);
    LdaImm(cpu, 0xf626, 0x10e);
    GUEST_CALL(JslBody(cpu, 0xf629, 0x85, AwardPoseRollFacing));
    SLEEP(0xf62d, 28);
    /* A second, longer somersault. */
    TASK_MOVE_PULLED(0xf634, 0x40, 0, 4, 0, 0xc0, 0x6a);
    SetAbsY(cpu, 0xf640, TASK_WORD_A, FACING_FRONT);
    SetAbsY(cpu, 0xf646, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xf64c, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf64f, 0x85, AwardPoseRollFacing));
        LdaAbsY(cpu, 0xf653, TASK_WORD_A);
        AddImm(cpu, 0xf656, 0x100);
        StaAbsY(cpu, 0xf65a, TASK_WORD_A);
        SLEEP(0xf65d, 3);
        DecTask(cpu, 0xf664, TASK_LOOPS);
        if (Beq(cpu, 0xf668)) break;
        JmpAbs(cpu, 0xf66a);
    }
    /* Land and stand; turn to the side. */
    TASK_HALT(0xf66d);
    GUEST_CALL(JslBody(cpu, 0xf670, 0x85, AwardPoseLand));
    SLEEP(0xf674, 43);
    LdaImm(cpu, 0xf67b, 0xc);
    GUEST_CALL(JslBody(cpu, 0xf67e, 0x85, AwardPoseRollFacing));
    SLEEP(0xf682, 7);
    /* A jump to the right, rolling backward. */
    TASK_MOVE_PULLED(0xf689, 0x38, 0, 4, 0, 0xc0, 0x52);
    SetAbsY(cpu, 0xf695, TASK_WORD_A, 0x50c);
    SetAbsY(cpu, 0xf69b, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xf6a1, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xf6a4, 0x85, AwardPoseRollFacing));
        LdaAbsY(cpu, 0xf6a8, TASK_WORD_A);
        SubImm(cpu, 0xf6ab, 0x100);
        StaAbsY(cpu, 0xf6af, TASK_WORD_A);
        SLEEP(0xf6b2, 3);
        DecTask(cpu, 0xf6b9, TASK_LOOPS);
        if (Beq(cpu, 0xf6bd)) break;
        JmpAbs(cpu, 0xf6bf);
    }
    /* Land. */
    TASK_HALT(0xf6c2);
    GUEST_CALL(JslBody(cpu, 0xf6c5, 0x85, AwardPoseLand));
    SLEEP(0xf6c9, 39);
    /* The last pose. */
    GUEST_CALL(JslBody(cpu, 0xf6d0, 0x85, AwardPoseStand));
    LdyDp(cpu, 0xf6d4, DP_TASK);
    SetAbsY(cpu, 0xf6d6, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xf6dc, 0x83f6d4);
    return Rtl(cpu, 0xf6e8);
    }
}

/* $83:F6E9: Shadow of player 1 in the tie dance. Moves itself and its Kirby one pixel down
 * for the first half. Stays as it is after that. */
static RecompReturn TieDancePlayerOneShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* He and his shadow stand one pixel lower for the first half. */
    IncTask(cpu, 0xf6e9, TASK_Y);
    IncAbsX(cpu, 0xf6ed, TASK_Y);
    SLEEP(0xf6f0, 15);
    /* With the first jump. */
    TASK_DRIFT(0xf6f7, -0x70, 0);
    SLEEP(0xf6fe, 15);
    TASK_DRIFT(0xf705, 0, 0);
    SLEEP(0xf70c, 11);
    /* With the second jump. */
    TASK_DRIFT(0xf713, -0x108, 0);
    SLEEP(0xf71a, 15);
    TASK_DRIFT(0xf721, 0, 0);
    SLEEP(0xf728, 22);
    /* The same circle. */
    TASK_MOVE(0xf72f, 0x80, -0x380, 1, 0);
    SLEEP(0xf738, 71);
    /* A little down with the jump. */
    TASK_MOVE(0xf73f, 0, 0, 0, 0);
    TASK_DRIFT(0xf748, 0, 0x40);
    SLEEP(0xf74f, 19);
    /* Both go back up by the pixel. */
    DecTask(cpu, 0xf756, TASK_Y);
    DecAbsX(cpu, 0xf75a, TASK_Y);
    TASK_DRIFT(0xf75d, 0, 0);
    SLEEP(0xf764, 36);
    /* With the run to the right. */
    TASK_DRIFT(0xf76b, 0xf0, 0);
    SLEEP(0xf772, 31);
    TASK_DRIFT(0xf779, 0, 0);
    SLEEP(0xf780, 31);
    /* The same half circle. */
    TASK_MOVE(0xf787, 0xc0, 0x590, 2, 0);
    SLEEP(0xf790, 23);
    TASK_MOVE(0xf797, 0, 0, 0, 0);
    SLEEP(0xf7a0, 81);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xf7a7, DP_TASK);
    SetAbsY(cpu, 0xf7a9, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xf7af, 0x83f7a7);
    return Rtl(cpu, 0xf7bb);
    }
}

/* $83:F7BC: Shadow of the left partner. Stays as it is after that. */
static RecompReturn TieDanceLeftShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xf7bc, 82);
    /* The same circle. */
    TASK_MOVE(0xf7c3, 0x80, -0x380, 1, 0);
    SLEEP(0xf7cc, 71);
    TASK_MOVE(0xf7d3, 0, 0, 0, 0);
    SLEEP(0xf7dc, 52);
    /* A little down with the somersault. */
    TASK_DRIFT(0xf7e3, 0, 0x20);
    SLEEP(0xf7ea, 23);
    TASK_DRIFT(0xf7f1, 0, 0);
    SLEEP(0xf7f8, 51);
    /* With the jump aside, and up again. */
    TASK_DRIFT(0xf7ff, -0xc8, -0x40);
    SLEEP(0xf806, 23);
    /* He and his shadow go up by a pixel. */
    DecTask(cpu, 0xf80d, TASK_Y);
    DecAbsX(cpu, 0xf811, TASK_Y);
    TASK_DRIFT(0xf814, 0, 0);
    SLEEP(0xf81b, 76);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xf822, DP_TASK);
    SetAbsY(cpu, 0xf824, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xf82a, 0x83f822);
    return Rtl(cpu, 0xf836);
    }
}

/* $83:F837: Shadow of player 2 in the tie dance; the shadow of player 1 the other way round.
 * Stays as it is after that. */
static RecompReturn TieDancePlayerTwoShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* He and his shadow stand one pixel lower for the first half. */
    IncTask(cpu, 0xf837, TASK_Y);
    IncAbsX(cpu, 0xf83b, TASK_Y);
    SLEEP(0xf83e, 15);
    /* With the first jump. */
    TASK_DRIFT(0xf845, 0x70, 0);
    SLEEP(0xf84c, 15);
    TASK_DRIFT(0xf853, 0, 0);
    SLEEP(0xf85a, 11);
    /* With the second jump. */
    TASK_DRIFT(0xf861, 0x108, 0);
    SLEEP(0xf868, 15);
    TASK_DRIFT(0xf86f, 0, 0);
    SLEEP(0xf876, 22);
    /* The same circle. */
    TASK_MOVE(0xf87d, 0, 0x380, 1, 0);
    SLEEP(0xf886, 71);
    /* A little down with the jump. */
    TASK_MOVE(0xf88d, 0, 0, 0, 0);
    TASK_DRIFT(0xf896, 0, 0x40);
    SLEEP(0xf89d, 19);
    /* Both go back up by the pixel. */
    DecTask(cpu, 0xf8a4, TASK_Y);
    DecAbsX(cpu, 0xf8a8, TASK_Y);
    TASK_DRIFT(0xf8ab, 0, 0);
    SLEEP(0xf8b2, 36);
    /* With the run to the left. */
    TASK_DRIFT(0xf8b9, -0xf0, 0);
    SLEEP(0xf8c0, 31);
    TASK_DRIFT(0xf8c7, 0, 0);
    SLEEP(0xf8ce, 31);
    /* The same half circle. */
    TASK_MOVE(0xf8d5, 0x40, 0x590, 2, 0);
    SLEEP(0xf8de, 23);
    TASK_MOVE(0xf8e5, 0, 0, 0, 0);
    SLEEP(0xf8ee, 81);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xf8f5, DP_TASK);
    SetAbsY(cpu, 0xf8f7, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xf8fd, 0x83f8f5);
    return Rtl(cpu, 0xf909);
    }
}

/* $83:F90A: Shadow of the right partner. Stays as it is after that. */
static RecompReturn TieDanceRightShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xf90a, 82);
    /* The same circle. */
    TASK_MOVE(0xf911, 0, 0x380, 1, 0);
    SLEEP(0xf91a, 71);
    TASK_MOVE(0xf921, 0, 0, 0, 0);
    SLEEP(0xf92a, 52);
    /* A little down with the somersault. */
    TASK_DRIFT(0xf931, 0, 0x20);
    SLEEP(0xf938, 23);
    TASK_DRIFT(0xf93f, 0, 0);
    SLEEP(0xf946, 51);
    /* With the jump aside, and up again. */
    TASK_DRIFT(0xf94d, 0xc0, -0x40);
    SLEEP(0xf954, 23);
    /* He and his shadow go up by a pixel. */
    DecTask(cpu, 0xf95b, TASK_Y);
    DecAbsX(cpu, 0xf95f, TASK_Y);
    TASK_DRIFT(0xf962, 0, 0);
    SLEEP(0xf969, 76);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xf970, DP_TASK);
    SetAbsY(cpu, 0xf972, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xf978, 0x83f970);
    return Rtl(cpu, 0xf984);
    }
}

const KdcRoutine kdc_award_tie_dance_routines[] = {
    { 0x83efe7, 3, 0, TieDancePlayerOne, RESUMES(0xeffb, 0xf015, 0xf026, 0xf034, 0xf04e, 0xf05c,
        0xf06d, 0xf09b, 0xf0d4, 0xf0f1, 0xf102, 0xf110, 0xf11e, 0xf147, 0xf168, 0xf18d, 0xf1ad,
        0xf1b8, 0xf1c3) },
    { 0x83f1de, 3, 0, TieDanceLeft, RESUMES(0xf1f2, 0xf200, 0xf20e, 0xf21c, 0xf22a, 0xf257, 0xf290,
        0xf2ad, 0xf2be, 0xf2ee, 0xf305, 0xf313, 0xf343, 0xf35a) },
    { 0x83f373, 3, 0, TieDancePlayerTwo, RESUMES(0xf387, 0xf3a1, 0xf3b2, 0xf3c0, 0xf3da, 0xf3e8,
        0xf3fc, 0xf421, 0xf45a, 0xf477, 0xf488, 0xf496, 0xf4a4, 0xf4d0, 0xf4f1, 0xf516, 0xf536,
        0xf541) },
    { 0x83f55a, 3, 0, TieDanceRight, RESUMES(0xf56e, 0xf57c, 0xf58a, 0xf598, 0xf5a9, 0xf5cd,
        0xf606, 0xf623, 0xf634, 0xf664, 0xf67b, 0xf689, 0xf6b9, 0xf6d0) },
    { 0x83f6e9, 3, 0, TieDancePlayerOneShadow, RESUMES(0xf6f7, 0xf705, 0xf713, 0xf721, 0xf72f,
        0xf73f, 0xf756, 0xf76b, 0xf779, 0xf787, 0xf797, 0xf7a7) },
    { 0x83f7bc, 3, 0, TieDanceLeftShadow, RESUMES(0xf7c3, 0xf7d3, 0xf7e3, 0xf7f1, 0xf7ff, 0xf80d,
        0xf822) },
    { 0x83f837, 3, 0, TieDancePlayerTwoShadow, RESUMES(0xf845, 0xf853, 0xf861, 0xf86f, 0xf87d,
        0xf88d, 0xf8a4, 0xf8b9, 0xf8c7, 0xf8d5, 0xf8e5, 0xf8f5) },
    { 0x83f90a, 3, 0, TieDanceRightShadow, RESUMES(0xf911, 0xf921, 0xf931, 0xf93f, 0xf94d, 0xf95b,
        0xf970) },
};
const unsigned kdc_award_tie_dance_routine_count =
    sizeof(kdc_award_tie_dance_routines) / sizeof(kdc_award_tie_dance_routines[0]);
