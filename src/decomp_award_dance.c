/* The dance steps of the award ceremony, $83:DFFE-$83:EFE6: three dances and four finales.
 *
 * The ceremony (src/decomp_award_ceremony.c) has three dancers, a middle one and two at his
 * sides, and a shadow on the floor for each. Every course has a dance and a finale; the
 * tables of the ceremony combine three dances with four finales, so that twelve courses get
 * twelve different shows. A routine here is a script for one task: set a motion, show a
 * pose, sleep, and so on. A dance goes back to the ceremony through TASK_RETURN_PC; a finale
 * is the end, and the ones of the middle dancer set AWARD_DANCE_STATE to $FFFF.
 *
 * The shadow does not know what its dancer does. It has a script of its own that repeats
 * only the sideways part of the motion, with the same times. Facings are 0-$E in steps of 2,
 * $E towards the player; the high byte of a pose is its picture.
 *
 * docs/dances.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_LOOPS = 0x631c, TASK_LOOPS_A = 0x639c,
    TASK_RETURN_PC = 0x641c, TASK_RETURN_BANK = 0x649c, AWARD_DANCE_STATE = 0x698a,

    /* Values. */
    FACING_FRONT = 0xe, SLEEP_LONG = 0x7fff, DANCE_OVER = 0xffff,
};


/* $83:DFFE: Dance A, the same for all three dancers: a high hop on the spot, a rolling jump
 * of 24 pixels to the left, and a walk back. Returns through TASK_RETURN_PC. */
static RecompReturn DanceHopAndWalk(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, facing the player. */
    LdaImm(cpu, 0xdffe, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe001, 0x85, AwardPoseReady));
    SLEEP(0xe005, 15);
    /* A high hop on the spot. */
    TASK_MOVE(0xe00c, 0x40, 0, 7, -0xec);
    LdaImm(cpu, 0xe015, 0x300);
    GUEST_CALL(JslBody(cpu, 0xe018, 0x85, AwardPoseGesture));
    SLEEP(0xe01c, 15);
    /* Land. */
    TASK_HALT(0xe023);
    GUEST_CALL(JslBody(cpu, 0xe026, 0x85, AwardPoseLand));
    SLEEP(0xe02a, 3);
    /* Roll to the left in an arc. */
    TASK_MOVE_PULLED(0xe031, 0x48, 0, 4, 0, 0xc0, 0x42);
    LdaImm(cpu, 0xe03d, 0xa);
    GUEST_CALL(JslBody(cpu, 0xe040, 0x85, AwardPoseRollFacing));
    SLEEP(0xe044, 7);
    LdaImm(cpu, 0xe04b, 0x10a);
    GUEST_CALL(JslBody(cpu, 0xe04e, 0x85, AwardPoseRollFacing));
    SLEEP(0xe052, 3);
    LdaImm(cpu, 0xe059, 0x20a);
    GUEST_CALL(JslBody(cpu, 0xe05c, 0x85, AwardPoseRollFacing));
    SLEEP(0xe060, 3);
    LdaImm(cpu, 0xe067, 0x30a);
    GUEST_CALL(JslBody(cpu, 0xe06a, 0x85, AwardPoseRollFacing));
    SLEEP(0xe06e, 3);
    LdaImm(cpu, 0xe075, 0x40a);
    GUEST_CALL(JslBody(cpu, 0xe078, 0x85, AwardPoseRollFacing));
    SLEEP(0xe07c, 3);
    LdaImm(cpu, 0xe083, 0x50a);
    GUEST_CALL(JslBody(cpu, 0xe086, 0x85, AwardPoseRollFacing));
    SLEEP(0xe08a, 7);
    /* Land and stand. */
    TASK_HALT(0xe091);
    GUEST_CALL(JslBody(cpu, 0xe094, 0x85, AwardPoseLand));
    SLEEP(0xe098, 5);
    GUEST_CALL(JslBody(cpu, 0xe09f, 0x85, AwardPoseStand));
    SLEEP(0xe0a3, 14);
    /* Walk back to the right, six pictures. */
    TASK_DRIFT(0xe0aa, 0x88, 0);
    LdaImm(cpu, 0xe0b1, 0x101);
    GUEST_CALL(JslBody(cpu, 0xe0b4, 0x85, AwardPoseWalk));
    SLEEP(0xe0b8, 7);
    LdaImm(cpu, 0xe0bf, 0x201);
    GUEST_CALL(JslBody(cpu, 0xe0c2, 0x85, AwardPoseWalk));
    SLEEP(0xe0c6, 8);
    LdaImm(cpu, 0xe0cd, 0x301);
    GUEST_CALL(JslBody(cpu, 0xe0d0, 0x85, AwardPoseWalk));
    SLEEP(0xe0d4, 7);
    LdaImm(cpu, 0xe0db, 0x401);
    GUEST_CALL(JslBody(cpu, 0xe0de, 0x85, AwardPoseWalk));
    SLEEP(0xe0e2, 7);
    LdaImm(cpu, 0xe0e9, 0x501);
    GUEST_CALL(JslBody(cpu, 0xe0ec, 0x85, AwardPoseWalk));
    SLEEP(0xe0f0, 8);
    LdaImm(cpu, 0xe0f7, 0x601);
    GUEST_CALL(JslBody(cpu, 0xe0fa, 0x85, AwardPoseWalk));
    SLEEP(0xe0fe, 7);
    /* Stop, squash and stand. */
    TASK_DRIFT(0xe105, 0, 0);
    GUEST_CALL(JslBody(cpu, 0xe10c, 0x85, AwardPoseLand));
    SLEEP(0xe110, 15);
    LdaImm(cpu, 0xe117, 0);
    GUEST_CALL(JslBody(cpu, 0xe11a, 0x85, AwardPoseGesture));
    SLEEP(0xe11e, 22);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe125, TASK_RETURN_PC);
    StaDp(cpu, 0xe128, 0xde);
    LdaAbsY(cpu, 0xe12a, TASK_RETURN_BANK);
    StaDp(cpu, 0xe12d, 0xe0);
    return JmlAway(cpu, 0xe12f, 0x1ede);
    }
}

/* $83:E132: Dance B, the middle dancer: a high hop, then a long jump with two turns, arms
 * up, while the others run under him. Returns through TASK_RETURN_PC. */
static RecompReturn DanceSpinHighLead(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, facing the player. */
    LdaImm(cpu, 0xe132, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe135, 0x85, AwardPoseReady));
    SLEEP(0xe139, 15);
    /* A high hop on the spot. */
    TASK_MOVE(0xe140, 0x40, 0, 7, -0xe2);
    LdaImm(cpu, 0xe149, 0);
    GUEST_CALL(JslBody(cpu, 0xe14c, 0x85, AwardPoseGesture));
    SLEEP(0xe150, 15);
    /* Land. */
    TASK_HALT(0xe157);
    GUEST_CALL(JslBody(cpu, 0xe15a, 0x85, AwardPoseLand));
    SLEEP(0xe15e, 15);
    /* The long jump: rises slowly for 32 frames and falls for as long. */
    TASK_MOVE_PULLED(0xe165, 0x40, 0, 4, 0, 0xc0, 0x22);
    for (;;) {
        /* One turn in eight steps of four frames, twice. */
        SetAbsY(cpu, 0xe171, TASK_WORD_A, FACING_FRONT);
        SetAbsY(cpu, 0xe177, TASK_LOOPS, 8);
        for (;;) {
            LdaAbsY(cpu, 0xe17d, TASK_WORD_A);
            DecA(cpu, 0xe180);
            DecA(cpu, 0xe181);
            AndImm(cpu, 0xe182, 0xf);
            StaAbsY(cpu, 0xe185, TASK_WORD_A);
            OraImm(cpu, 0xe188, 0);
            GUEST_CALL(JslBody(cpu, 0xe18b, 0x85, AwardPoseArmsUp));
            SLEEP(0xe18f, 3);
            DecTask(cpu, 0xe196, TASK_LOOPS);
            if (Beq(cpu, 0xe19a)) break;
            JmpAbs(cpu, 0xe19c);
        }
        LdaAbsY(cpu, 0xe19f, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe1a2)) SetAbsY(cpu, 0xe1a4, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xe1aa, TASK_LOOPS_A);
        if (Beq(cpu, 0xe1ae)) break;
        JmpAbs(cpu, 0xe1b0);
    }
    /* Land and stand. */
    TASK_HALT(0xe1b3);
    GUEST_CALL(JslBody(cpu, 0xe1b6, 0x85, AwardPoseLand));
    SLEEP(0xe1ba, 31);
    GUEST_CALL(JslBody(cpu, 0xe1c1, 0x85, AwardPoseStand));
    SLEEP(0xe1c5, 33);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe1cc, TASK_RETURN_PC);
    StaDp(cpu, 0xe1cf, 0xde);
    LdaAbsY(cpu, 0xe1d1, TASK_RETURN_BANK);
    StaDp(cpu, 0xe1d4, 0xe0);
    return JmlAway(cpu, 0xe1d6, 0x1ede);
    }
}

/* $83:E1D9: Dance B, the left dancer: run 15 pixels to the middle, crouch while the middle
 * dancer is in the air, and walk back. Returns through TASK_RETURN_PC. */
static RecompReturn DanceSpinHighLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, behind the middle dancer. */
    SetAbsY(cpu, 0xe1d9, TASK_SPRITE_BUCKET, 4);
    LdaImm(cpu, 0xe1df, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe1e2, 0x85, AwardPoseReady));
    SLEEP(0xe1e6, 15);
    TASK_HALT(0xe1ed);
    /* Run to the right, a new picture every two frames. */
    TASK_DRIFT(0xe1f0, 0x140, 0);
    SetAbsY(cpu, 0xe1f7, TASK_WORD_A, 3);
    SetAbsY(cpu, 0xe1fd, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xe203, TASK_WORD_A);
        AddImm(cpu, 0xe206, 0x100);
        StaAbsY(cpu, 0xe20a, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xe20d, 0x85, AwardPoseWalk));
        SLEEP(0xe211, 1);
        DecTask(cpu, 0xe218, TASK_LOOPS);
        if (Beq(cpu, 0xe21c)) break;
        JmpAbs(cpu, 0xe21e);
    }
    /* Stop and crouch, with a rolling picture in between. */
    TASK_DRIFT(0xe221, 0, 0);
    LdaImm(cpu, 0xe228, 2);
    GUEST_CALL(JslBody(cpu, 0xe22b, 0x85, AwardPoseCrouch));
    SLEEP(0xe22f, 7);
    LdaImm(cpu, 0xe236, 0x602);
    GUEST_CALL(JslBody(cpu, 0xe239, 0x85, AwardPoseRollFacing));
    SLEEP(0xe23d, 7);
    LdaImm(cpu, 0xe244, 2);
    GUEST_CALL(JslBody(cpu, 0xe247, 0x85, AwardPoseCrouch));
    SLEEP(0xe24b, 47);
    /* Walk back to the left. */
    TASK_DRIFT(0xe252, -0x90, 0);
    SetAbsY(cpu, 0xe259, TASK_WORD_A, 1);
    SetAbsY(cpu, 0xe25f, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xe265, TASK_WORD_A);
        AddImm(cpu, 0xe268, 0x100);
        StaAbsY(cpu, 0xe26c, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xe26f, 0x85, AwardPoseWalk));
        SLEEP(0xe273, 3);
        DecTask(cpu, 0xe27a, TASK_LOOPS);
        if (Beq(cpu, 0xe27e)) break;
        JmpAbs(cpu, 0xe280);
    }
    /* Stop, squash and stand. */
    TASK_DRIFT(0xe283, 0, 0);
    GUEST_CALL(JslBody(cpu, 0xe28a, 0x85, AwardPoseLand));
    SLEEP(0xe28e, 27);
    GUEST_CALL(JslBody(cpu, 0xe295, 0x85, AwardPoseStand));
    SLEEP(0xe299, 33);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe2a0, TASK_RETURN_PC);
    StaDp(cpu, 0xe2a3, 0xde);
    LdaAbsY(cpu, 0xe2a5, TASK_RETURN_BANK);
    StaDp(cpu, 0xe2a8, 0xe0);
    return JmlAway(cpu, 0xe2aa, 0x1ede);
    }
}

/* $83:E2AD: Dance B, the right dancer: DanceSpinHighLeft the other way round. Returns
 * through TASK_RETURN_PC. */
static RecompReturn DanceSpinHighRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, behind the middle dancer. */
    SetAbsY(cpu, 0xe2ad, TASK_SPRITE_BUCKET, 4);
    LdaImm(cpu, 0xe2b3, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe2b6, 0x85, AwardPoseReady));
    SLEEP(0xe2ba, 15);
    TASK_HALT(0xe2c1);
    /* Run to the left, a new picture every two frames. */
    TASK_DRIFT(0xe2c4, -0x140, 0);
    SetAbsY(cpu, 0xe2cb, TASK_WORD_A, 1);
    SetAbsY(cpu, 0xe2d1, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xe2d7, TASK_WORD_A);
        AddImm(cpu, 0xe2da, 0x100);
        StaAbsY(cpu, 0xe2de, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xe2e1, 0x85, AwardPoseWalk));
        SLEEP(0xe2e5, 1);
        DecTask(cpu, 0xe2ec, TASK_LOOPS);
        if (Beq(cpu, 0xe2f0)) break;
        JmpAbs(cpu, 0xe2f2);
    }
    /* Stop and crouch, with a rolling picture in between. */
    TASK_DRIFT(0xe2f5, 0, 0);
    LdaImm(cpu, 0xe2fc, 0xa);
    GUEST_CALL(JslBody(cpu, 0xe2ff, 0x85, AwardPoseCrouch));
    SLEEP(0xe303, 7);
    LdaImm(cpu, 0xe30a, 0x60a);
    GUEST_CALL(JslBody(cpu, 0xe30d, 0x85, AwardPoseRollFacing));
    SLEEP(0xe311, 7);
    LdaImm(cpu, 0xe318, 0xa);
    GUEST_CALL(JslBody(cpu, 0xe31b, 0x85, AwardPoseCrouch));
    SLEEP(0xe31f, 47);
    /* Walk back to the right. */
    TASK_DRIFT(0xe326, 0x90, 0);
    SetAbsY(cpu, 0xe32d, TASK_WORD_A, 3);
    SetAbsY(cpu, 0xe333, TASK_LOOPS, 6);
    for (;;) {
        LdaAbsY(cpu, 0xe339, TASK_WORD_A);
        AddImm(cpu, 0xe33c, 0x100);
        StaAbsY(cpu, 0xe340, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xe343, 0x85, AwardPoseWalk));
        SLEEP(0xe347, 3);
        DecTask(cpu, 0xe34e, TASK_LOOPS);
        if (Beq(cpu, 0xe352)) break;
        JmpAbs(cpu, 0xe354);
    }
    /* Stop, squash and stand. */
    TASK_DRIFT(0xe357, 0, 0);
    GUEST_CALL(JslBody(cpu, 0xe35e, 0x85, AwardPoseLand));
    SLEEP(0xe362, 27);
    GUEST_CALL(JslBody(cpu, 0xe369, 0x85, AwardPoseStand));
    SLEEP(0xe36d, 33);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe374, TASK_RETURN_PC);
    StaDp(cpu, 0xe377, 0xde);
    LdaAbsY(cpu, 0xe379, TASK_RETURN_BANK);
    StaDp(cpu, 0xe37c, 0xe0);
    return JmlAway(cpu, 0xe37e, 0x1ede);
    }
}

/* $83:E381: Dance C, the middle dancer: a high hop, a somersault on the spot while the
 * others swap places, then a slow rise and fall with one turn. Returns through
 * TASK_RETURN_PC. */
static RecompReturn DanceSwapLead(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, facing the player. */
    LdaImm(cpu, 0xe381, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe384, 0x85, AwardPoseReady));
    SLEEP(0xe388, 15);
    /* A high hop on the spot. */
    TASK_MOVE(0xe38f, 0x40, 0, 7, -0xec);
    GUEST_CALL(JslBody(cpu, 0xe398, 0x85, AwardPoseStand));
    SLEEP(0xe39c, 15);
    /* Land. */
    TASK_HALT(0xe3a3);
    GUEST_CALL(JslBody(cpu, 0xe3a6, 0x85, AwardPoseLand));
    SLEEP(0xe3aa, 3);
    /* A somersault straight up: roll through six pictures. */
    TASK_MOVE_PULLED(0xe3b1, 0x40, 0, 4, 0, 0xc0, 0x44);
    SetAbsY(cpu, 0xe3bd, TASK_WORD_A, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe3c3, 0x85, AwardPoseRollFacing));
    SLEEP(0xe3c7, 7);
    SetAbsY(cpu, 0xe3ce, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xe3d4, TASK_WORD_A);
        AddImm(cpu, 0xe3d7, 0x100);
        StaAbsY(cpu, 0xe3db, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xe3de, 0x85, AwardPoseRollFacing));
        SLEEP(0xe3e2, 3);
        DecTask(cpu, 0xe3e9, TASK_LOOPS);
        if (Beq(cpu, 0xe3ed)) break;
        JmpAbs(cpu, 0xe3ef);
    }
    LdaImm(cpu, 0xe3f2, 0x50e);
    GUEST_CALL(JslBody(cpu, 0xe3f5, 0x85, AwardPoseRollFacing));
    SLEEP(0xe3f9, 7);
    /* Land, and be ready again. */
    TASK_HALT(0xe400);
    GUEST_CALL(JslBody(cpu, 0xe403, 0x85, AwardPoseLand));
    SLEEP(0xe407, 5);
    LdaImm(cpu, 0xe40e, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe411, 0x85, AwardPoseReady));
    SLEEP(0xe415, 14);
    /* Slowly up and down again while he turns round once. */
    TASK_MOVE(0xe41c, 0x40, 0, 4, -0x29);
    SetAbsY(cpu, 0xe425, TASK_WORD_A, 0xc);
    SetAbsY(cpu, 0xe42b, TASK_LOOPS, 8);
    for (;;) {
        LdaAbsY(cpu, 0xe431, TASK_WORD_A);
        IncA(cpu, 0xe434);
        IncA(cpu, 0xe435);
        AndImm(cpu, 0xe436, 0xff0f);
        StaAbsY(cpu, 0xe439, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xe43c, 0x85, AwardPoseRollFacing));
        SLEEP(0xe440, 5);
        DecTask(cpu, 0xe447, TASK_LOOPS);
        if (Beq(cpu, 0xe44b)) break;
        JmpAbs(cpu, 0xe44d);
    }
    /* Land and stand. */
    LdaImm(cpu, 0xe450, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe453, 0x85, AwardPoseRollFacing));
    SLEEP(0xe457, 1);
    TASK_MOVE(0xe45e, 0, 0, 0, 0);
    GUEST_CALL(JslBody(cpu, 0xe467, 0x85, AwardPoseLand));
    SLEEP(0xe46b, 15);
    GUEST_CALL(JslBody(cpu, 0xe472, 0x85, AwardPoseStand));
    SLEEP(0xe476, 22);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe47d, TASK_RETURN_PC);
    StaDp(cpu, 0xe480, 0xde);
    LdaAbsY(cpu, 0xe482, TASK_RETURN_BANK);
    StaDp(cpu, 0xe485, 0xe0);
    return JmlAway(cpu, 0xe487, 0x1ede);
    }
}

/* $83:E48A: Dance C, the left dancer: a high hop, a rolling jump of 48 pixels to the right
 * behind the middle dancer, and one turn on the spot. Returns through TASK_RETURN_PC. */
static RecompReturn DanceSwapLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, in front of the right dancer. */
    SetAbsY(cpu, 0xe48a, TASK_SPRITE_BUCKET, 4);
    LdaImm(cpu, 0xe490, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe493, 0x85, AwardPoseReady));
    SLEEP(0xe497, 15);
    /* A high hop on the spot. */
    TASK_MOVE(0xe49e, 0x40, 0, 7, -0xec);
    GUEST_CALL(JslBody(cpu, 0xe4a7, 0x85, AwardPoseStand));
    SLEEP(0xe4ab, 15);
    /* Land. */
    TASK_HALT(0xe4b2);
    GUEST_CALL(JslBody(cpu, 0xe4b5, 0x85, AwardPoseLand));
    SLEEP(0xe4b9, 3);
    /* Roll to the right in a high arc. */
    TASK_MOVE_PULLED(0xe4c0, 0x2f, 0, 4, 0, 0xc0, 0x3f);
    SetAbsY(cpu, 0xe4cc, TASK_WORD_A, 2);
    GUEST_CALL(JslBody(cpu, 0xe4d2, 0x85, AwardPoseRollFacing));
    SLEEP(0xe4d6, 7);
    SetAbsY(cpu, 0xe4dd, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xe4e3, TASK_WORD_A);
        AddImm(cpu, 0xe4e6, 0x100);
        StaAbsY(cpu, 0xe4ea, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xe4ed, 0x85, AwardPoseRollFacing));
        SLEEP(0xe4f1, 3);
        DecTask(cpu, 0xe4f8, TASK_LOOPS);
        if (Beq(cpu, 0xe4fc)) break;
        JmpAbs(cpu, 0xe4fe);
    }
    LdaImm(cpu, 0xe501, 0x502);
    GUEST_CALL(JslBody(cpu, 0xe504, 0x85, AwardPoseRollFacing));
    SLEEP(0xe508, 7);
    /* Land, and be ready again. */
    TASK_HALT(0xe50f);
    GUEST_CALL(JslBody(cpu, 0xe512, 0x85, AwardPoseLand));
    SLEEP(0xe516, 5);
    LdaImm(cpu, 0xe51d, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe520, 0x85, AwardPoseReady));
    SLEEP(0xe524, 14);
    /* Turn round once, rolled up, in eight steps. */
    TASK_DRIFT(0xe52b, 0, 0);
    SetAbsY(cpu, 0xe532, TASK_WORD_A, 0x60c);
    SetAbsY(cpu, 0xe538, TASK_LOOPS, 8);
    for (;;) {
        LdaAbsY(cpu, 0xe53e, TASK_WORD_A);
        IncA(cpu, 0xe541);
        IncA(cpu, 0xe542);
        AndImm(cpu, 0xe543, 0xff0f);
        StaAbsY(cpu, 0xe546, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xe549, 0x85, AwardPoseRollFacing));
        SLEEP(0xe54d, 5);
        DecTask(cpu, 0xe554, TASK_LOOPS);
        if (Beq(cpu, 0xe558)) break;
        JmpAbs(cpu, 0xe55a);
    }
    /* Squash and stand. */
    GUEST_CALL(JslBody(cpu, 0xe55d, 0x85, AwardPoseLand));
    SLEEP(0xe561, 1);
    TASK_DRIFT(0xe568, 0, 0);
    SLEEP(0xe56f, 15);
    GUEST_CALL(JslBody(cpu, 0xe576, 0x85, AwardPoseStand));
    SLEEP(0xe57a, 22);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe581, TASK_RETURN_PC);
    StaDp(cpu, 0xe584, 0xde);
    LdaAbsY(cpu, 0xe586, TASK_RETURN_BANK);
    StaDp(cpu, 0xe589, 0xe0);
    return JmlAway(cpu, 0xe58b, 0x1ede);
    }
}

/* $83:E58E: Dance C, the right dancer: a high hop, a rolling jump of 48 pixels to the left
 * behind both others, and one turn the other way. Returns through TASK_RETURN_PC. */
static RecompReturn DanceSwapRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Ready, behind the left dancer. */
    SetAbsY(cpu, 0xe58e, TASK_SPRITE_BUCKET, 5);
    LdaImm(cpu, 0xe594, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe597, 0x85, AwardPoseReady));
    SLEEP(0xe59b, 15);
    /* A high hop on the spot. */
    TASK_MOVE(0xe5a2, 0x40, 0, 7, -0xec);
    GUEST_CALL(JslBody(cpu, 0xe5ab, 0x85, AwardPoseStand));
    SLEEP(0xe5af, 15);
    /* Land. */
    TASK_HALT(0xe5b6);
    GUEST_CALL(JslBody(cpu, 0xe5b9, 0x85, AwardPoseLand));
    SLEEP(0xe5bd, 3);
    /* Roll to the left in a high arc. */
    TASK_MOVE_PULLED(0xe5c4, 0x50, 0, 4, 0, 0xc0, 0x3f);
    SetAbsY(cpu, 0xe5d0, TASK_WORD_A, 0xa);
    GUEST_CALL(JslBody(cpu, 0xe5d6, 0x85, AwardPoseRollFacing));
    SLEEP(0xe5da, 7);
    SetAbsY(cpu, 0xe5e1, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xe5e7, TASK_WORD_A);
        AddImm(cpu, 0xe5ea, 0x100);
        StaAbsY(cpu, 0xe5ee, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xe5f1, 0x85, AwardPoseRollFacing));
        SLEEP(0xe5f5, 3);
        DecTask(cpu, 0xe5fc, TASK_LOOPS);
        if (Beq(cpu, 0xe600)) break;
        JmpAbs(cpu, 0xe602);
    }
    LdaImm(cpu, 0xe605, 0x50a);
    GUEST_CALL(JslBody(cpu, 0xe608, 0x85, AwardPoseRollFacing));
    SLEEP(0xe60c, 7);
    /* Land, and be ready again. */
    TASK_HALT(0xe613);
    LdaImm(cpu, 0xe616, 0x60a);
    GUEST_CALL(JslBody(cpu, 0xe619, 0x85, AwardPoseRollFacing));
    SLEEP(0xe61d, 5);
    LdaImm(cpu, 0xe624, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe627, 0x85, AwardPoseReady));
    SLEEP(0xe62b, 14);
    /* Turn round once the other way. */
    TASK_DRIFT(0xe632, 0, 0);
    SetAbsY(cpu, 0xe639, TASK_WORD_A, 0);
    SetAbsY(cpu, 0xe63f, TASK_LOOPS, 8);
    for (;;) {
        LdaAbsY(cpu, 0xe645, TASK_WORD_A);
        DecA(cpu, 0xe648);
        DecA(cpu, 0xe649);
        AndImm(cpu, 0xe64a, 0xf);
        StaAbsY(cpu, 0xe64d, TASK_WORD_A);
        OraImm(cpu, 0xe650, 0x600);
        GUEST_CALL(JslBody(cpu, 0xe653, 0x85, AwardPoseRollFacing));
        SLEEP(0xe657, 5);
        DecTask(cpu, 0xe65e, TASK_LOOPS);
        if (Beq(cpu, 0xe662)) break;
        JmpAbs(cpu, 0xe664);
    }
    /* Squash and stand. */
    GUEST_CALL(JslBody(cpu, 0xe667, 0x85, AwardPoseLand));
    SLEEP(0xe66b, 1);
    TASK_DRIFT(0xe672, 0, 0);
    SLEEP(0xe679, 15);
    GUEST_CALL(JslBody(cpu, 0xe680, 0x85, AwardPoseStand));
    SLEEP(0xe684, 22);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe68b, TASK_RETURN_PC);
    StaDp(cpu, 0xe68e, 0xde);
    LdaAbsY(cpu, 0xe690, TASK_RETURN_BANK);
    StaDp(cpu, 0xe693, 0xe0);
    return JmlAway(cpu, 0xe695, 0x1ede);
    }
}

/* $83:E698: Shadow of dance A: to the left with the rolling jump and back with the walk.
 * Returns through TASK_RETURN_PC. */
static RecompReturn DanceHopAndWalkShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xe698, 35);
    /* With the rolling jump. */
    TASK_DRIFT(0xe69f, -0xc0, 0);
    SLEEP(0xe6a6, 31);
    TASK_DRIFT(0xe6ad, 0, 0);
    SLEEP(0xe6b4, 20);
    /* With the walk back. */
    TASK_DRIFT(0xe6bb, 0x88, 0);
    SLEEP(0xe6c2, 49);
    TASK_DRIFT(0xe6c9, 0, 0);
    SLEEP(0xe6d0, 38);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe6d7, TASK_RETURN_PC);
    StaDp(cpu, 0xe6da, 0xde);
    LdaAbsY(cpu, 0xe6dc, TASK_RETURN_BANK);
    StaDp(cpu, 0xe6df, 0xe0);
    return JmlAway(cpu, 0xe6e1, 0x1ede);
    }
}

/* $83:E6E4: Shadow of the middle dancer in dance B: lie still for 177 frames. Returns
 * through TASK_RETURN_PC. */
static RecompReturn DanceSpinHighLeadShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xe6e4, 176);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe6eb, TASK_RETURN_PC);
    StaDp(cpu, 0xe6ee, 0xde);
    LdaAbsY(cpu, 0xe6f0, TASK_RETURN_BANK);
    StaDp(cpu, 0xe6f3, 0xe0);
    return JmlAway(cpu, 0xe6f5, 0x1ede);
    }
}

/* $83:E6F8: Shadow of the left dancer in dance B: in and back out with him. Returns through
 * TASK_RETURN_PC. */
static RecompReturn DanceSpinHighLeftShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xe6f8, 15);
    /* With the run in. */
    TASK_DRIFT(0xe6ff, 0x140, 0);
    SLEEP(0xe706, 11);
    TASK_DRIFT(0xe70d, 0, 0);
    SLEEP(0xe714, 63);
    /* With the walk back. */
    TASK_DRIFT(0xe71b, -0x90, 0);
    SLEEP(0xe722, 23);
    TASK_DRIFT(0xe729, 0, 0);
    SLEEP(0xe730, 61);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe737, TASK_RETURN_PC);
    StaDp(cpu, 0xe73a, 0xde);
    LdaAbsY(cpu, 0xe73c, TASK_RETURN_BANK);
    StaDp(cpu, 0xe73f, 0xe0);
    return JmlAway(cpu, 0xe741, 0x1ede);
    }
}

/* $83:E744: Shadow of the right dancer in dance B: in and back out with him. Returns through
 * TASK_RETURN_PC. */
static RecompReturn DanceSpinHighRightShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xe744, 15);
    /* With the run in. */
    TASK_DRIFT(0xe74b, -0x140, 0);
    SLEEP(0xe752, 11);
    TASK_DRIFT(0xe759, 0, 0);
    SLEEP(0xe760, 63);
    /* With the walk back. */
    TASK_DRIFT(0xe767, 0x90, 0);
    SLEEP(0xe76e, 23);
    TASK_DRIFT(0xe775, 0, 0);
    SLEEP(0xe77c, 61);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe783, TASK_RETURN_PC);
    StaDp(cpu, 0xe786, 0xde);
    LdaAbsY(cpu, 0xe788, TASK_RETURN_BANK);
    StaDp(cpu, 0xe78b, 0xe0);
    return JmlAway(cpu, 0xe78d, 0x1ede);
    }
}

/* $83:E790: Shadow of the middle dancer in dance C: lie still, and move three pixels down
 * during the slow rise. Returns through TASK_RETURN_PC. */
static RecompReturn DanceSwapLeadShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xe790, 88);
    /* He comes down a little nearer to the player. */
    TASK_DRIFT(0xe797, 0, 0x10);
    SLEEP(0xe79e, 49);
    TASK_DRIFT(0xe7a5, 0, 0);
    SLEEP(0xe7ac, 38);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe7b3, TASK_RETURN_PC);
    StaDp(cpu, 0xe7b6, 0xde);
    LdaAbsY(cpu, 0xe7b8, TASK_RETURN_BANK);
    StaDp(cpu, 0xe7bb, 0xe0);
    return JmlAway(cpu, 0xe7bd, 0x1ede);
    }
}

/* $83:E7C0: Shadow of the left dancer in dance C: 48 pixels to the right. Returns through
 * TASK_RETURN_PC. */
static RecompReturn DanceSwapLeftShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xe7c0, 35);
    /* With the rolling jump. */
    TASK_DRIFT(0xe7c7, 0x180, 0);
    SLEEP(0xe7ce, 31);
    TASK_DRIFT(0xe7d5, 0, 0);
    SLEEP(0xe7dc, 109);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe7e3, TASK_RETURN_PC);
    StaDp(cpu, 0xe7e6, 0xde);
    LdaAbsY(cpu, 0xe7e8, TASK_RETURN_BANK);
    StaDp(cpu, 0xe7eb, 0xe0);
    return JmlAway(cpu, 0xe7ed, 0x1ede);
    }
}

/* $83:E7F0: Shadow of the right dancer in dance C: 48 pixels to the left. Returns through
 * TASK_RETURN_PC. */
static RecompReturn DanceSwapRightShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xe7f0, 35);
    /* With the rolling jump. */
    TASK_DRIFT(0xe7f7, -0x180, 0);
    SLEEP(0xe7fe, 31);
    TASK_DRIFT(0xe805, 0, 0);
    SLEEP(0xe80c, 109);
    /* Return to the ceremony, which goes on with the finale. */
    LdaAbsY(cpu, 0xe813, TASK_RETURN_PC);
    StaDp(cpu, 0xe816, 0xde);
    LdaAbsY(cpu, 0xe818, TASK_RETURN_BANK);
    StaDp(cpu, 0xe81b, 0xe0);
    return JmlAway(cpu, 0xe81d, 0x1ede);
    }
}

/* $83:E820: Finale A, for all three: two rolling hops to the right and one long jump back to
 * the left. Ends the ceremony and stays as it is. */
static RecompReturn FinaleTwoHops(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Squash, then the first hop to the upper right. */
    GUEST_CALL(JslBody(cpu, 0xe820, 0x85, AwardPoseLand));
    SLEEP(0xe824, 7);
    TASK_MOVE_PULLED(0xe82b, 0x30, 0, 3, 0, 0xc0, 0x40);
    LdaImm(cpu, 0xe837, 0x40c);
    GUEST_CALL(JslBody(cpu, 0xe83a, 0x85, AwardPoseRollFacing));
    SLEEP(0xe83e, 10);
    LdaImm(cpu, 0xe845, 0x30c);
    GUEST_CALL(JslBody(cpu, 0xe848, 0x85, AwardPoseRollFacing));
    SLEEP(0xe84c, 10);
    /* Touch the ground. */
    TASK_HALT(0xe853);
    LdaImm(cpu, 0xe856, 0x20c);
    GUEST_CALL(JslBody(cpu, 0xe859, 0x85, AwardPoseRollFacing));
    SLEEP(0xe85d, 7);
    /* The second hop. */
    TASK_MOVE_PULLED(0xe864, 0x30, 0, 3, 0, 0xc0, 0x40);
    LdaImm(cpu, 0xe870, 0x10c);
    GUEST_CALL(JslBody(cpu, 0xe873, 0x85, AwardPoseRollFacing));
    SLEEP(0xe877, 10);
    LdaImm(cpu, 0xe87e, 0xc);
    GUEST_CALL(JslBody(cpu, 0xe881, 0x85, AwardPoseRollFacing));
    SLEEP(0xe885, 10);
    /* Land and stand. */
    TASK_HALT(0xe88c);
    GUEST_CALL(JslBody(cpu, 0xe88f, 0x85, AwardPoseLand));
    SLEEP(0xe893, 15);
    GUEST_CALL(JslBody(cpu, 0xe89a, 0x85, AwardPoseStand));
    SLEEP(0xe89e, 23);
    /* The long jump back to the left. */
    TASK_MOVE_PULLED(0xe8a5, 0x4d, 0, 3, 0, 0xc0, 0x1f);
    LdaImm(cpu, 0xe8b1, 0xc);
    GUEST_CALL(JslBody(cpu, 0xe8b4, 0x85, AwardPoseRollFacing));
    SLEEP(0xe8b8, 17);
    LdaImm(cpu, 0xe8bf, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe8c2, 0x85, AwardPoseRollFacing));
    SLEEP(0xe8c6, 5);
    LdaImm(cpu, 0xe8cd, 0);
    GUEST_CALL(JslBody(cpu, 0xe8d0, 0x85, AwardPoseRollFacing));
    SLEEP(0xe8d4, 9);
    LdaImm(cpu, 0xe8db, 0x500);
    GUEST_CALL(JslBody(cpu, 0xe8de, 0x85, AwardPoseRollFacing));
    SLEEP(0xe8e2, 16);
    /* Land. */
    TASK_HALT(0xe8e9);
    GUEST_CALL(JslBody(cpu, 0xe8ec, 0x85, AwardPoseLand));
    SLEEP(0xe8f0, 15);
    /* The last pose for 90 frames, then tell the scene that the dance is over. */
    GUEST_CALL(JslBody(cpu, 0xe8f7, 0x85, AwardPoseStand));
    SLEEP(0xe8fb, 89);
    SetAbs(cpu, 0xe902, AWARD_DANCE_STATE, DANCE_OVER);
    LdyDp(cpu, 0xe908, DP_TASK);
    SetAbsY(cpu, 0xe90a, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xe910, 0x83e908);
    return Rtl(cpu, 0xe91c);
    }
}

/* $83:E91D: Finale B, for all three: a rolling jump to the right, a pose, and a walk back
 * with nearly two turns. Ends the ceremony and stays as it is. */
static RecompReturn FinaleWalkBack(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Crouch, then a rolling jump to the right. */
    LdaImm(cpu, 0xe91d, 0x602);
    GUEST_CALL(JslBody(cpu, 0xe920, 0x85, AwardPoseRollFacing));
    SLEEP(0xe924, 7);
    TASK_MOVE_PULLED(0xe92b, 0x33, 0, 4, 0, 0xc0, 0x40);
    LdaImm(cpu, 0xe937, 2);
    GUEST_CALL(JslBody(cpu, 0xe93a, 0x85, AwardPoseRollFacing));
    SLEEP(0xe93e, 7);
    LdaImm(cpu, 0xe945, 0x102);
    GUEST_CALL(JslBody(cpu, 0xe948, 0x85, AwardPoseRollFacing));
    SLEEP(0xe94c, 3);
    LdaImm(cpu, 0xe953, 0x202);
    GUEST_CALL(JslBody(cpu, 0xe956, 0x85, AwardPoseRollFacing));
    SLEEP(0xe95a, 3);
    LdaImm(cpu, 0xe961, 0x302);
    GUEST_CALL(JslBody(cpu, 0xe964, 0x85, AwardPoseRollFacing));
    SLEEP(0xe968, 3);
    LdaImm(cpu, 0xe96f, 0x402);
    GUEST_CALL(JslBody(cpu, 0xe972, 0x85, AwardPoseRollFacing));
    SLEEP(0xe976, 3);
    LdaImm(cpu, 0xe97d, 0x502);
    GUEST_CALL(JslBody(cpu, 0xe980, 0x85, AwardPoseRollFacing));
    SLEEP(0xe984, 7);
    /* On the ground: stop, squash and stand ready. */
    TASK_MOVE_PULLED(0xe98b, 0, 6, 0, 0, 0, 0);
    LdaImm(cpu, 0xe997, 0x602);
    GUEST_CALL(JslBody(cpu, 0xe99a, 0x85, AwardPoseRollFacing));
    SLEEP(0xe99e, 15);
    LdaImm(cpu, 0xe9a5, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xe9a8, 0x85, AwardPoseReady));
    SLEEP(0xe9ac, 23);
    /* Turn to the right side. */
    LdaImm(cpu, 0xe9b3, 0);
    GUEST_CALL(JslBody(cpu, 0xe9b6, 0x85, AwardPoseReady));
    SLEEP(0xe9ba, 3);
    LdaImm(cpu, 0xe9c1, 2);
    GUEST_CALL(JslBody(cpu, 0xe9c4, 0x85, AwardPoseReady));
    SLEEP(0xe9c8, 3);
    /* Walk back to the left and turn an eighth every four frames. */
    TASK_DRIFT(0xe9cf, -0xb0, 0);
    SetAbsY(cpu, 0xe9d6, TASK_WORD_A, 4);
    SetAbsY(cpu, 0xe9dc, TASK_LOOPS, 0xd);
    for (;;) {
        LdxAbsY(cpu, 0xe9e2, TASK_WORD_B);
        LdaAbsY(cpu, 0xe9e5, TASK_WORD_A);
        IncA(cpu, 0xe9e8);
        IncA(cpu, 0xe9e9);
        AndImm(cpu, 0xe9ea, 0xff0f);
        StaAbsY(cpu, 0xe9ed, TASK_WORD_A);
        Tay(cpu, 0xe9f0);
        LdaImm(cpu, 0xe9f1, 1);
        GUEST_CALL(JslBody(cpu, 0xe9f4, 0x85, AwardPoseSet));
        SLEEP(0xe9f8, 3);
        DecTask(cpu, 0xe9ff, TASK_LOOPS);
        if (Beq(cpu, 0xea03)) break;
        JmpAbs(cpu, 0xea05);
    }
    /* Stop and squash. */
    TASK_DRIFT(0xea08, 0, 0);
    LdaImm(cpu, 0xea0f, 0x602);
    GUEST_CALL(JslBody(cpu, 0xea12, 0x85, AwardPoseRollFacing));
    SLEEP(0xea16, 15);
    /* The last pose for 90 frames, then tell the scene that the dance is over. */
    GUEST_CALL(JslBody(cpu, 0xea1d, 0x85, AwardPoseStand));
    SLEEP(0xea21, 89);
    SetAbs(cpu, 0xea28, AWARD_DANCE_STATE, DANCE_OVER);
    LdyDp(cpu, 0xea2e, DP_TASK);
    SetAbsY(cpu, 0xea30, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xea36, 0x83ea2e);
    return Rtl(cpu, 0xea42);
    }
}

/* $83:EA43: Finale C, for all three: two fast turns with arms up, a dash up to the right and
 * one up to the left, and a slow fall with wide-open eyes and changing pictures. Ends the
 * ceremony and stays as it is. */
static RecompReturn FinaleSpinAndFloat(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        /* One turn, arms up, in eight steps of three frames; twice. */
        SetAbsY(cpu, 0xea43, TASK_WORD_A, 0xc);
        SetAbsY(cpu, 0xea49, TASK_LOOPS, 8);
        for (;;) {
            LdaAbsY(cpu, 0xea4f, TASK_WORD_A);
            IncA(cpu, 0xea52);
            IncA(cpu, 0xea53);
            AndImm(cpu, 0xea54, 0xf);
            StaAbsY(cpu, 0xea57, TASK_WORD_A);
            OraImm(cpu, 0xea5a, 0);
            GUEST_CALL(JslBody(cpu, 0xea5d, 0x85, AwardPoseArmsUp));
            SLEEP(0xea61, 2);
            DecTask(cpu, 0xea68, TASK_LOOPS);
            if (Beq(cpu, 0xea6c)) break;
            JmpAbs(cpu, 0xea6e);
        }
        LdaAbsY(cpu, 0xea71, TASK_LOOPS_A);
        if (!Bne(cpu, 0xea74)) SetAbsY(cpu, 0xea76, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xea7c, TASK_LOOPS_A);
        if (Beq(cpu, 0xea80)) break;
        JmpAbs(cpu, 0xea82);
    }
    /* Squash, then stand ready. */
    GUEST_CALL(JslBody(cpu, 0xea85, 0x85, AwardPoseLand));
    SLEEP(0xea89, 15);
    LdaImm(cpu, 0xea90, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xea93, 0x85, AwardPoseReady));
    SLEEP(0xea97, 15);
    /* Dash to the upper right and hang there. */
    TASK_MOVE(0xea9e, 0x20, 0, 4, 0);
    LdaImm(cpu, 0xeaa7, 0);
    GUEST_CALL(JslBody(cpu, 0xeaaa, 0x85, AwardPoseRollFacing));
    SLEEP(0xeaae, 7);
    TASK_MOVE(0xeab5, 0, 0, 0, 0);
    LdaImm(cpu, 0xeabe, 0x300);
    GUEST_CALL(JslBody(cpu, 0xeac1, 0x85, AwardPoseGesture));
    SLEEP(0xeac5, 15);
    /* Dash to the upper left and hang there. */
    TASK_MOVE(0xeacc, 0x60, 0, 4, 0);
    LdaImm(cpu, 0xead5, 0xc);
    GUEST_CALL(JslBody(cpu, 0xead8, 0x85, AwardPoseRollFacing));
    SLEEP(0xeadc, 7);
    TASK_MOVE(0xeae3, 0, 0, 0, 0);
    LdaImm(cpu, 0xeaec, 0x300);
    GUEST_CALL(JslBody(cpu, 0xeaef, 0x85, AwardPoseGesture));
    SLEEP(0xeaf3, 7);
    /* Fall slowly, a new picture every four frames. */
    TASK_PULLED(0xeafa, 0xc0, 0x19);
    LdaImm(cpu, 0xeb00, 0);
    GUEST_CALL(JslBody(cpu, 0xeb03, 0x85, AwardPoseDizzy));
    SLEEP(0xeb07, 3);
    LdaImm(cpu, 0xeb0e, 0x100);
    GUEST_CALL(JslBody(cpu, 0xeb11, 0x85, AwardPoseDizzy));
    SLEEP(0xeb15, 3);
    LdaImm(cpu, 0xeb1c, 0x200);
    GUEST_CALL(JslBody(cpu, 0xeb1f, 0x85, AwardPoseDizzy));
    SLEEP(0xeb23, 3);
    LdaImm(cpu, 0xeb2a, 0x101);
    GUEST_CALL(JslBody(cpu, 0xeb2d, 0x85, AwardPoseDizzy));
    SLEEP(0xeb31, 3);
    LdaImm(cpu, 0xeb38, 1);
    GUEST_CALL(JslBody(cpu, 0xeb3b, 0x85, AwardPoseDizzy));
    SLEEP(0xeb3f, 3);
    LdaImm(cpu, 0xeb46, 0x103);
    GUEST_CALL(JslBody(cpu, 0xeb49, 0x85, AwardPoseDizzy));
    SLEEP(0xeb4d, 3);
    LdaImm(cpu, 0xeb54, 0x203);
    GUEST_CALL(JslBody(cpu, 0xeb57, 0x85, AwardPoseDizzy));
    SLEEP(0xeb5b, 3);
    LdaImm(cpu, 0xeb62, 0x102);
    GUEST_CALL(JslBody(cpu, 0xeb65, 0x85, AwardPoseDizzy));
    SLEEP(0xeb69, 3);
    /* Land. */
    TASK_PULLED(0xeb70, 0, 0);
    GUEST_CALL(JslBody(cpu, 0xeb76, 0x85, AwardPoseLand));
    SLEEP(0xeb7a, 15);
    /* The last pose for 90 frames, then tell the scene that the dance is over. */
    GUEST_CALL(JslBody(cpu, 0xeb81, 0x85, AwardPoseStand));
    SLEEP(0xeb85, 89);
    SetAbs(cpu, 0xeb8c, AWARD_DANCE_STATE, DANCE_OVER);
    LdyDp(cpu, 0xeb92, DP_TASK);
    SetAbsY(cpu, 0xeb94, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xeb9a, 0x83eb92);
    return Rtl(cpu, 0xeba6);
    }
}

/* $83:EBA7: Finale D, the middle dancer: stand, squash, and turn round twice while the
 * others jump around him. Ends the ceremony and stays as it is. */
static RecompReturn FinaleTurnLead(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Between the two others; wait and squash. */
    SetAbsY(cpu, 0xeba7, TASK_SPRITE_BUCKET, 4);
    LdaImm(cpu, 0xebad, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xebb0, 0x85, AwardPoseReady));
    SLEEP(0xebb4, 27);
    GUEST_CALL(JslBody(cpu, 0xebbb, 0x85, AwardPoseLand));
    SLEEP(0xebbf, 35);
    /* In front for the turns. */
    SetAbsY(cpu, 0xebc6, TASK_SPRITE_BUCKET, 3);
    for (;;) {
        /* One turn in eight steps, twice. */
        SetAbsY(cpu, 0xebcc, TASK_WORD_A, 0xc);
        SetAbsY(cpu, 0xebd2, TASK_LOOPS, 8);
        for (;;) {
            LdaAbsY(cpu, 0xebd8, TASK_WORD_A);
            IncA(cpu, 0xebdb);
            IncA(cpu, 0xebdc);
            AndImm(cpu, 0xebdd, 0xff0f);
            StaAbsY(cpu, 0xebe0, TASK_WORD_A);
            GUEST_CALL(JslBody(cpu, 0xebe3, 0x85, AwardPoseReady));
            SLEEP(0xebe7, 3);
            DecTask(cpu, 0xebee, TASK_LOOPS);
            if (Beq(cpu, 0xebf2)) break;
            JmpAbs(cpu, 0xebf4);
        }
        LdaAbsY(cpu, 0xebf7, TASK_LOOPS_A);
        if (!Bne(cpu, 0xebfa)) SetAbsY(cpu, 0xebfc, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xec02, TASK_LOOPS_A);
        if (Beq(cpu, 0xec06)) break;
        JmpAbs(cpu, 0xec08);
    }
    /* Squash. */
    GUEST_CALL(JslBody(cpu, 0xec0b, 0x85, AwardPoseLand));
    SLEEP(0xec0f, 29);
    /* The last pose for 90 frames, then tell the scene that the dance is over. */
    GUEST_CALL(JslBody(cpu, 0xec16, 0x85, AwardPoseStand));
    SLEEP(0xec1a, 33);
    SLEEP(0xec21, 89);
    SetAbs(cpu, 0xec28, AWARD_DANCE_STATE, DANCE_OVER);
    LdyDp(cpu, 0xec2e, DP_TASK);
    SetAbsY(cpu, 0xec30, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xec36, 0x83ec2e);
    return Rtl(cpu, 0xec42);
    }
}

/* $83:EC43: Finale D, the dancer who stands at the right: two rolling jumps to the left in
 * front, then one back to the right behind. Stays as it is after that. */
static RecompReturn FinaleTurnFromRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* In front: the first rolling jump to the left. */
    SetAbsY(cpu, 0xec43, TASK_SPRITE_BUCKET, 3);
    TASK_MOVE_PULLED(0xec49, 0x48, 0, 4, 0, 0xc0, 0x45);
    SetAbsY(cpu, 0xec55, TASK_WORD_A, 0xa);
    GUEST_CALL(JslBody(cpu, 0xec5b, 0x85, AwardPoseRollFacing));
    SLEEP(0xec5f, 5);
    SetAbsY(cpu, 0xec66, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xec6c, TASK_WORD_A);
        AddImm(cpu, 0xec6f, 0x100);
        StaAbsY(cpu, 0xec73, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xec76, 0x85, AwardPoseRollFacing));
        SLEEP(0xec7a, 3);
        DecTask(cpu, 0xec81, TASK_LOOPS);
        if (Beq(cpu, 0xec85)) break;
        JmpAbs(cpu, 0xec87);
    }
    LdaImm(cpu, 0xec8a, 0x50a);
    GUEST_CALL(JslBody(cpu, 0xec8d, 0x85, AwardPoseRollFacing));
    SLEEP(0xec91, 5);
    /* Touch the ground. */
    TASK_HALT(0xec98);
    LdaImm(cpu, 0xec9b, 0x60a);
    GUEST_CALL(JslBody(cpu, 0xec9e, 0x85, AwardPoseRollFacing));
    SLEEP(0xeca2, 7);
    /* The second, a little lower. */
    TASK_MOVE_PULLED(0xeca9, 0x48, 0, 4, 0, 0xc0, 0x4c);
    SetAbsY(cpu, 0xecb5, TASK_WORD_A, 0xa);
    GUEST_CALL(JslBody(cpu, 0xecbb, 0x85, AwardPoseRollFacing));
    SLEEP(0xecbf, 5);
    SetAbsY(cpu, 0xecc6, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xeccc, TASK_WORD_A);
        AddImm(cpu, 0xeccf, 0x100);
        StaAbsY(cpu, 0xecd3, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xecd6, 0x85, AwardPoseRollFacing));
        SLEEP(0xecda, 3);
        DecTask(cpu, 0xece1, TASK_LOOPS);
        if (Beq(cpu, 0xece5)) break;
        JmpAbs(cpu, 0xece7);
    }
    LdaImm(cpu, 0xecea, 0x50a);
    GUEST_CALL(JslBody(cpu, 0xeced, 0x85, AwardPoseRollFacing));
    SLEEP(0xecf1, 5);
    /* Land. */
    TASK_HALT(0xecf8);
    LdaImm(cpu, 0xecfb, 0x60a);
    GUEST_CALL(JslBody(cpu, 0xecfe, 0x85, AwardPoseRollFacing));
    SLEEP(0xed02, 15);
    /* Behind the middle dancer: back to the right. */
    SetAbsY(cpu, 0xed09, TASK_SPRITE_BUCKET, 4);
    TASK_MOVE_PULLED(0xed0f, 0x34, 0, 4, 0, 0xc0, 0x45);
    SetAbsY(cpu, 0xed1b, TASK_WORD_A, 2);
    GUEST_CALL(JslBody(cpu, 0xed21, 0x85, AwardPoseRollFacing));
    SLEEP(0xed25, 7);
    SetAbsY(cpu, 0xed2c, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xed32, TASK_WORD_A);
        AddImm(cpu, 0xed35, 0x100);
        StaAbsY(cpu, 0xed39, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xed3c, 0x85, AwardPoseRollFacing));
        SLEEP(0xed40, 3);
        DecTask(cpu, 0xed47, TASK_LOOPS);
        if (Beq(cpu, 0xed4b)) break;
        JmpAbs(cpu, 0xed4d);
    }
    LdaImm(cpu, 0xed50, 0x502);
    GUEST_CALL(JslBody(cpu, 0xed53, 0x85, AwardPoseRollFacing));
    SLEEP(0xed57, 7);
    /* Land and turn to the side. */
    TASK_HALT(0xed5e);
    LdaImm(cpu, 0xed61, 0x602);
    GUEST_CALL(JslBody(cpu, 0xed64, 0x85, AwardPoseRollFacing));
    SLEEP(0xed68, 15);
    /* The last pose. */
    GUEST_CALL(JslBody(cpu, 0xed6f, 0x85, AwardPoseLand));
    SLEEP(0xed73, 29);
    LdaImm(cpu, 0xed7a, 0);
    GUEST_CALL(JslBody(cpu, 0xed7d, 0x85, AwardPoseRollFacing));
    LdyDp(cpu, 0xed81, DP_TASK);
    SetAbsY(cpu, 0xed83, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xed89, 0x83ed81);
    return Rtl(cpu, 0xed95);
    }
}

/* $83:ED96: Finale D, the dancer who stands at the left: wait, then one rolling jump to the
 * right. Stays as it is after that. */
static RecompReturn FinaleTurnFromLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Behind; wait until the other one has passed. */
    SetAbsY(cpu, 0xed96, TASK_SPRITE_BUCKET, 5);
    LdaImm(cpu, 0xed9c, FACING_FRONT);
    GUEST_CALL(JslBody(cpu, 0xed9f, 0x85, AwardPoseReady));
    SLEEP(0xeda3, 63);
    GUEST_CALL(JslBody(cpu, 0xedaa, 0x85, AwardPoseLand));
    SLEEP(0xedae, 35);
    /* The rolling jump to the right. */
    TASK_MOVE_PULLED(0xedb5, 0x3b, 0, 4, 0, 0xc0, 0x4c);
    SetAbsY(cpu, 0xedc1, TASK_WORD_A, 2);
    GUEST_CALL(JslBody(cpu, 0xedc7, 0x85, AwardPoseRollFacing));
    SLEEP(0xedcb, 5);
    SetAbsY(cpu, 0xedd2, TASK_LOOPS, 4);
    for (;;) {
        LdaAbsY(cpu, 0xedd8, TASK_WORD_A);
        AddImm(cpu, 0xeddb, 0x100);
        StaAbsY(cpu, 0xeddf, TASK_WORD_A);
        GUEST_CALL(JslBody(cpu, 0xede2, 0x85, AwardPoseRollFacing));
        SLEEP(0xede6, 3);
        DecTask(cpu, 0xeded, TASK_LOOPS);
        if (Beq(cpu, 0xedf1)) break;
        JmpAbs(cpu, 0xedf3);
    }
    LdaImm(cpu, 0xedf6, 0x502);
    GUEST_CALL(JslBody(cpu, 0xedf9, 0x85, AwardPoseRollFacing));
    SLEEP(0xedfd, 5);
    /* Land, squash and turn to the side. */
    TASK_HALT(0xee04);
    GUEST_CALL(JslBody(cpu, 0xee07, 0x85, AwardPoseLand));
    SLEEP(0xee0b, 29);
    LdaImm(cpu, 0xee12, 0xc);
    GUEST_CALL(JslBody(cpu, 0xee15, 0x85, AwardPoseRollFacing));
    LdyDp(cpu, 0xee19, DP_TASK);
    SetAbsY(cpu, 0xee1b, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xee21, 0x83ee19);
    return Rtl(cpu, 0xee2d);
    }
}

/* $83:EE2E: Shadow of finale A. Stays as it is after that. */
static RecompReturn FinaleTwoHopsShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xee2e, 5);
    /* With the first hop. */
    TASK_DRIFT(0xee35, 0x110, -0x20);
    SLEEP(0xee3c, 21);
    TASK_DRIFT(0xee43, 0, 0);
    SLEEP(0xee4a, 7);
    /* With the second hop. */
    TASK_DRIFT(0xee51, 0x110, -0x20);
    SLEEP(0xee58, 21);
    TASK_DRIFT(0xee5f, 0, 0);
    SLEEP(0xee66, 39);
    /* With the jump back. */
    TASK_DRIFT(0xee6d, -0xf0, 0x18);
    SLEEP(0xee74, 50);
    TASK_DRIFT(0xee7b, 0, 0);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xee82, DP_TASK);
    SetAbsY(cpu, 0xee84, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xee8a, 0x83ee82);
    return Rtl(cpu, 0xee96);
    }
}

/* $83:EE97: Shadow of finale B. Stays as it is after that. */
static RecompReturn FinaleWalkBackShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xee97, 9);
    /* With the rolling jump. */
    TASK_DRIFT(0xee9e, 0x120, 0x20);
    SLEEP(0xeea5, 31);
    TASK_DRIFT(0xeeac, 0, 0);
    SLEEP(0xeeb3, 47);
    /* With the walk back. */
    TASK_DRIFT(0xeeba, -0xb0, 0);
    SLEEP(0xeec1, 51);
    TASK_DRIFT(0xeec8, 0, 0);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xeecf, DP_TASK);
    SetAbsY(cpu, 0xeed1, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xeed7, 0x83eecf);
    return Rtl(cpu, 0xeee3);
    }
}

/* $83:EEE4: Shadow of finale C: to the right and back with the two dashes. Stays as it is
 * after that. */
static RecompReturn FinaleSpinAndFloatShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xeee4, 79);
    /* With the dash to the right. */
    TASK_DRIFT(0xeeeb, 0x2d0, 0);
    SLEEP(0xeef2, 7);
    TASK_DRIFT(0xeef9, 0, 0);
    SLEEP(0xef00, 15);
    /* With the dash to the left. */
    TASK_DRIFT(0xef07, -0x2d0, 0);
    SLEEP(0xef0e, 7);
    TASK_DRIFT(0xef15, 0, 0);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xef1c, DP_TASK);
    SetAbsY(cpu, 0xef1e, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xef24, 0x83ef1c);
    return Rtl(cpu, 0xef30);
    }
}

/* $83:EF31: Shadow of the middle dancer in finale D: does not move. Stays as it is after
 * that. */
static RecompReturn FinaleTurnLeadShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xef31, 185);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xef38, DP_TASK);
    SetAbsY(cpu, 0xef3a, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xef40, 0x83ef38);
    return Rtl(cpu, 0xef4c);
    }
}

/* $83:EF4D: Shadow of FinaleTurnFromRight. Stays as it is after that. */
static RecompReturn FinaleTurnFromRightShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* With the first jump. */
    TASK_DRIFT(0xef4d, -0xd0, 0);
    SLEEP(0xef54, 27);
    TASK_DRIFT(0xef5b, 0, 0);
    SLEEP(0xef62, 7);
    /* With the second jump. */
    TASK_DRIFT(0xef69, -0xc0, 0);
    SLEEP(0xef70, 27);
    TASK_DRIFT(0xef77, 0, 0);
    SLEEP(0xef7e, 15);
    /* With the jump back. */
    TASK_DRIFT(0xef85, 0x110, -0x10);
    SLEEP(0xef8c, 31);
    TASK_DRIFT(0xef93, 0, 0);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xef9a, DP_TASK);
    SetAbsY(cpu, 0xef9c, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xefa2, 0x83ef9a);
    return Rtl(cpu, 0xefae);
    }
}

/* $83:EFAF: Shadow of FinaleTurnFromLeft. Stays as it is after that. */
static RecompReturn FinaleTurnFromLeftShadow(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xefaf, 0, 0);
    SLEEP(0xefb6, 99);
    /* With the jump. */
    TASK_DRIFT(0xefbd, 0x60, 0);
    SLEEP(0xefc4, 27);
    TASK_DRIFT(0xefcb, 0, 0);
    /* Stay under the last pose. */
    LdyDp(cpu, 0xefd2, DP_TASK);
    SetAbsY(cpu, 0xefd4, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xefda, 0x83efd2);
    return Rtl(cpu, 0xefe6);
    }
}

const KdcRoutine kdc_award_dance_routines[] = {
    { 0x83dffe, 0, 0, DanceHopAndWalk, RESUMES(0xe00c, 0xe023, 0xe031, 0xe04b, 0xe059, 0xe067,
        0xe075, 0xe083, 0xe091, 0xe09f, 0xe0aa, 0xe0bf, 0xe0cd, 0xe0db, 0xe0e9, 0xe0f7, 0xe105,
        0xe117, 0xe125) },
    { 0x83e132, 0, 0, DanceSpinHighLead, RESUMES(0xe140, 0xe157, 0xe165, 0xe196, 0xe1c1, 0xe1cc) },
    { 0x83e1d9, 0, 0, DanceSpinHighLeft, RESUMES(0xe1ed, 0xe218, 0xe236, 0xe244, 0xe252, 0xe27a,
        0xe295, 0xe2a0) },
    { 0x83e2ad, 0, 0, DanceSpinHighRight, RESUMES(0xe2c1, 0xe2ec, 0xe30a, 0xe318, 0xe326, 0xe34e,
        0xe369, 0xe374) },
    { 0x83e381, 0, 0, DanceSwapLead, RESUMES(0xe38f, 0xe3a3, 0xe3b1, 0xe3ce, 0xe3e9, 0xe400,
        0xe40e, 0xe41c, 0xe447, 0xe45e, 0xe472, 0xe47d) },
    { 0x83e48a, 0, 0, DanceSwapLeft, RESUMES(0xe49e, 0xe4b2, 0xe4c0, 0xe4dd, 0xe4f8, 0xe50f,
        0xe51d, 0xe52b, 0xe554, 0xe568, 0xe576, 0xe581) },
    { 0x83e58e, 0, 0, DanceSwapRight, RESUMES(0xe5a2, 0xe5b6, 0xe5c4, 0xe5e1, 0xe5fc, 0xe613,
        0xe624, 0xe632, 0xe65e, 0xe672, 0xe680, 0xe68b) },
    { 0x83e698, 0, 0, DanceHopAndWalkShadow, RESUMES(0xe69f, 0xe6ad, 0xe6bb, 0xe6c9, 0xe6d7) },
    { 0x83e6e4, 0, 0, DanceSpinHighLeadShadow, RESUMES(0xe6eb) },
    { 0x83e6f8, 0, 0, DanceSpinHighLeftShadow, RESUMES(0xe6ff, 0xe70d, 0xe71b, 0xe729, 0xe737) },
    { 0x83e744, 0, 0, DanceSpinHighRightShadow, RESUMES(0xe74b, 0xe759, 0xe767, 0xe775, 0xe783) },
    { 0x83e790, 0, 0, DanceSwapLeadShadow, RESUMES(0xe797, 0xe7a5, 0xe7b3) },
    { 0x83e7c0, 0, 0, DanceSwapLeftShadow, RESUMES(0xe7c7, 0xe7d5, 0xe7e3) },
    { 0x83e7f0, 0, 0, DanceSwapRightShadow, RESUMES(0xe7f7, 0xe805, 0xe813) },
    { 0x83e820, 3, 0, FinaleTwoHops, RESUMES(0xe82b, 0xe845, 0xe853, 0xe864, 0xe87e, 0xe88c,
        0xe89a, 0xe8a5, 0xe8bf, 0xe8cd, 0xe8db, 0xe8e9, 0xe8f7, 0xe902) },
    { 0x83e91d, 3, 0, FinaleWalkBack, RESUMES(0xe92b, 0xe945, 0xe953, 0xe961, 0xe96f, 0xe97d,
        0xe98b, 0xe9a5, 0xe9b3, 0xe9c1, 0xe9cf, 0xe9ff, 0xea1d, 0xea28) },
    { 0x83ea43, 3, 0, FinaleSpinAndFloat, RESUMES(0xea68, 0xea90, 0xea9e, 0xeab5, 0xeacc, 0xeae3,
        0xeafa, 0xeb0e, 0xeb1c, 0xeb2a, 0xeb38, 0xeb46, 0xeb54, 0xeb62, 0xeb70, 0xeb81, 0xeb8c) },
    { 0x83eba7, 3, 0, FinaleTurnLead, RESUMES(0xebbb, 0xebc6, 0xebee, 0xec16, 0xec21, 0xec28) },
    { 0x83ec43, 3, 0, FinaleTurnFromRight, RESUMES(0xec66, 0xec81, 0xec98, 0xeca9, 0xecc6, 0xece1,
        0xecf8, 0xed09, 0xed2c, 0xed47, 0xed5e, 0xed6f, 0xed7a) },
    { 0x83ed96, 3, 0, FinaleTurnFromLeft, RESUMES(0xedaa, 0xedb5, 0xedd2, 0xeded, 0xee04, 0xee12) },
    { 0x83ee2e, 3, 0, FinaleTwoHopsShadow, RESUMES(0xee35, 0xee43, 0xee51, 0xee5f, 0xee6d,
        0xee7b) },
    { 0x83ee97, 3, 0, FinaleWalkBackShadow, RESUMES(0xee9e, 0xeeac, 0xeeba, 0xeec8) },
    { 0x83eee4, 3, 0, FinaleSpinAndFloatShadow, RESUMES(0xeeeb, 0xeef9, 0xef07, 0xef15) },
    { 0x83ef31, 3, 0, FinaleTurnLeadShadow, RESUMES(0xef38) },
    { 0x83ef4d, 3, 0, FinaleTurnFromRightShadow, RESUMES(0xef5b, 0xef69, 0xef77, 0xef85, 0xef93) },
    { 0x83efaf, 3, 0, FinaleTurnFromLeftShadow, RESUMES(0xefbd, 0xefcb) },
};
const unsigned kdc_award_dance_routine_count =
    sizeof(kdc_award_dance_routines) / sizeof(kdc_award_dance_routines[0]);
