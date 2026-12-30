/* The Order Roll of a two-player match, $84:9503-$84:972E and $84:A725-$84:A7C2.
 *
 * Before the Handicap Grid each player stops a die to decide who shoots first. The screen in
 * bank $83 makes one die for each player, the prompt under them and the figures of both
 * players; they talk through three words. DICE_ROLLING counts the dice that still roll.
 * DIE_RESULT holds the face of each die, 1-6, or -1 before the roll; the screen sets it to
 * zero or more to start a die, and sets it to -1 again to have it rolled once more after a
 * tie. FIRST_PLAYER is negative until the screen has compared the dice.
 *
 * docs/order-roll.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Direct page and task words. */
    DP_LAYOUT = 0xc0, DP_SCREEN_X = 0xc2, DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,
    DIE_PLAYER = TASK_WORD_B,       /* 0 or 2 */
    DIE_SKIPS_FRAME = TASK_WORD_A, SOUND_FRAMES = TASK_WORD_B,

    /* Memory and tables. */
    PAD_NOW = 0x4f, RANDOM_ORDER = 0x4dda,
    DIE_LAYOUTS = 0x84961e, WINNER_UPLOADS_A = 0x84a7c6, WINNER_UPLOADS_B = 0x84a7ca,
    WINNER_UPLOADS_C = 0x84a7ce,

    /* Values. */
    SOUND_ROLL = 0x13, DIE_PICTURES = 0x18, DIE_Y = 0x2e, DIE_X = 0x48, SOUND_DIE_STOPS = 0x52,
    DIE_2_X = 0xb8, DIE_TIME = 0x12c, BUTTON_A_OR_START = 0x1080, FIGURE_1 = 0x8c45,
    FIGURE_2 = 0x8c59, PROMPT_NONE = 0x972f, PROMPT_TEXT = 0x9740, PROMPT_TIE = 0x9751,
    FIGURE_1_PLAIN = 0x9f88, FIGURE_2_PLAIN = 0xa1c4,
};


/* $84:9503: Task type $0B: a die at the player's side. Waits
 * for the start, rolls, stops on A or Start or after 5 seconds, stores the face in
 * DIE_RESULT and waits for another round. */
static RecompReturn OrderDie(CpuState *cpu) {
    enum { FIRST_NUMBER = 0x40 /* player 1's random number */ };
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x9503, DIE_X);
    LdxAbsY(cpu, 0x9506, DIE_PLAYER);
    if (!Beq(cpu, 0x9509)) LdaImm(cpu, 0x950b, DIE_2_X);
    StaAbsY(cpu, 0x950e, TASK_SCREEN_X);
    SetTaskDraw(cpu, 0x9511, AT(OrderDieDraw));
    for (;;) {
        SetAbsY(cpu, 0x951d, DIE_SKIPS_FRAME, 0);
        do {
            /* Wait for the start of the round. */
            SLEEP(0x9523, 0);
            LdxAbsY(cpu, 0x952a, DIE_PLAYER);
            LdaAbsX(cpu, 0x952d, DIE_RESULT);
        } while (Bmi(cpu, 0x9530));
        /* Roll for a random time of at least 30 frames before the player may stop the die. */
        SetTaskUpdate(cpu, 0x9532, AT(OrderDieRoll));
        GUEST_CALL(JslGuest(cpu, 0x953e, AT(KdcHleRandom)));
        AndImm(cpu, 0x9542, 7);
        LdxAbsY(cpu, 0x9545, DIE_PLAYER);
        if (!Bne(cpu, 0x9548)) {
            StaDp(cpu, 0x954a, FIRST_NUMBER);
            Bra(cpu, 0x954c);
        } else {
            for (;;) {
                /* Player 2 draws again until the number differs from player 1's, so that the
                 * dice are not in step. */
                CmpDp(cpu, 0x954e, FIRST_NUMBER);
                if (Bne(cpu, 0x9550)) break;
                GUEST_CALL(JslGuest(cpu, 0x9552, AT(KdcHleRandom)));
                AndImm(cpu, 0x9556, 7);
                Bra(cpu, 0x9559);
            }
        }
        /* The times are a list that the game has shuffled. */
        AslA(cpu, 0x955b);
        Tax(cpu, 0x955c);
        LdyDp(cpu, 0x955d, DP_TASK);
        LdaAbsX(cpu, 0x955f, RANDOM_ORDER);
        AdcImm(cpu, 0x9562, 0x1e);
        JSL_AWAY(0x9565, AT(TaskSleep));
        /* The player on this side stops the die, or it stops by itself after 300 frames. */
        SetAbsY(cpu, 0x9569, TASK_LOOPS, DIE_TIME);
        for (;;) {
            LdxAbsY(cpu, 0x956f, DIE_PLAYER);
            LdaAbsX(cpu, 0x9572, PAD_NOW);
            AndImm(cpu, 0x9575, BUTTON_A_OR_START);
            if (Bne(cpu, 0x9578)) break;
            SLEEP(0x957a, 0);
            DecTask(cpu, 0x9581, TASK_LOOPS);
            if (Beq(cpu, 0x9585)) break;
            JmpAbs(cpu, 0x9587);
        }
        for (;;) {
            /* Every fourth picture is a whole face; go on to the next one. */
            LdaAbsY(cpu, 0x958a, TASK_ANIMATION);
            AndImm(cpu, 0x958d, 3);
            if (Beq(cpu, 0x9590)) break;
            SLEEP(0x9592, 0);
            Bra(cpu, 0x9599);
        }
        /* It lies still. Which face does the picture show? */
        SetAbsY(cpu, 0x959b, TASK_CALLBACK_PC, 0);
        DecAbs(cpu, 0x95a1, DICE_ROLLING);
        LdaImm(cpu, 0x95a4, 1);
        LdxAbsY(cpu, 0x95a7, TASK_ANIMATION);
        CpxImm(cpu, 0x95aa, 0);
        if (!Beq(cpu, 0x95ad)) {
            IncA(cpu, 0x95af);
            CpxImm(cpu, 0x95b0, 0xc);
            if (!Beq(cpu, 0x95b3)) {
                IncA(cpu, 0x95b5);
                CpxImm(cpu, 0x95b6, 4);
                if (!Beq(cpu, 0x95b9)) {
                    IncA(cpu, 0x95bb);
                    CpxImm(cpu, 0x95bc, 0x10);
                    if (!Beq(cpu, 0x95bf)) {
                        IncA(cpu, 0x95c1);
                        CpxImm(cpu, 0x95c2, 8);
                        if (!Beq(cpu, 0x95c5)) IncA(cpu, 0x95c7);
                    }
                }
            }
        }
        /* Tell the screen the result. */
        LdxAbsY(cpu, 0x95c8, DIE_PLAYER);
        StaAbsX(cpu, 0x95cb, DIE_RESULT);
        GUEST_CALL(PlaySound(cpu, 0x95ce, SOUND_DIE_STOPS));
        LdyDp(cpu, 0x95d5, DP_TASK);
        do {
            /* Wait until the screen takes the result back for another round. */
            SLEEP(0x95d7, 0);
            LdxAbsY(cpu, 0x95de, DIE_PLAYER);
            LdaAbsX(cpu, 0x95e1, DIE_RESULT);
        } while (Bpl(cpu, 0x95e4));
        JmpAbs(cpu, 0x95e6);
    }
    }
}

/* $84:95E9: Update callback of a rolling OrderDie: every second frame the next of 24
 * pictures. */
static RecompReturn OrderDieRoll(CpuState *cpu) {
    LdaAbsY(cpu, 0x95e9, DIE_SKIPS_FRAME);
    EorImm(cpu, 0x95ec, 1);
    StaAbsY(cpu, 0x95ef, DIE_SKIPS_FRAME);
    if (!Bne(cpu, 0x95f2)) {
        LdaAbsY(cpu, 0x95f4, TASK_ANIMATION);
        IncA(cpu, 0x95f7);
        CmpImm(cpu, 0x95f8, DIE_PICTURES);
        if (!Bcc(cpu, 0x95fb)) LdaImm(cpu, 0x95fd, 0);
        StaAbsY(cpu, 0x9600, TASK_ANIMATION);
    }
    return Rtl(cpu, 0x9603);
}

/* $84:9604: Draw callback of OrderDie: the current picture at the die's X and Y = 46. */
static RecompReturn OrderDieDraw(CpuState *cpu) {
    LdaAbsY(cpu, 0x9604, TASK_ANIMATION);
    LdaWordTable(cpu, 0x9607, DIE_LAYOUTS);
    StaDp(cpu, 0x960d, DP_LAYOUT);
    LdaAbsY(cpu, 0x960f, TASK_SCREEN_X);
    StaDp(cpu, 0x9612, DP_SCREEN_X);
    LdyImm(cpu, 0x9614, DIE_Y);
    LdaImm(cpu, 0x9617, 4);
    return JmlBody(cpu, 0x961a, KdcSpriteQueueEnqueue);
}

/* $84:964E: Task type $0C: a line of text that blinks every 30 frames while the dice roll,
 * with the sound of the roll. If both faces are the same it shows the text for a tie and
 * ends; otherwise the callback removes it. The test at $84:96C1 is entered twice as a
 * subroutine within the task. */
static RecompReturn OrderRollPrompt(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(QueueUpload(cpu, 0x964e, PROMPT_NONE));
    LdyDp(cpu, 0x9655, DP_TASK);
    SetAbsY(cpu, 0x9657, SOUND_FRAMES, 1);
    do {
        /* Wait for the start of the round. */
        SLEEP(0x965d, 0);
        LdaAbs(cpu, 0x9664, DIE_RESULT);
    } while (Bmi(cpu, 0x9667));
    SetTaskUpdate(cpu, 0x9669, AT(OrderRollPromptEnd));
    SetTaskDraw(cpu, 0x9675, AT(OrderRollSound));
    for (;;) {
        /* Nothing for 30 frames, then the text for 30 frames. After each, look for a tie. */
        GUEST_CALL(QueueUpload(cpu, 0x9681, PROMPT_NONE));
        LdyDp(cpu, 0x9688, DP_TASK);
        SLEEP(0x968a, 29);
        SetTaskReturnBehindJump(cpu, 0x9691, OrderRollPrompt);
        JmpLong(cpu, 0x969d, BANK_OF(OrderRollPrompt));
        break;
    case 0x96a1:
        GUEST_CALL(QueueUpload(cpu, 0x96a1, PROMPT_TEXT));
        SLEEP(0x96a8, 29);
        SetTaskReturnBehindJump(cpu, 0x96af, OrderRollPrompt);
        JmpLong(cpu, 0x96bb, BANK_OF(OrderRollPrompt));
        break;
    case 0x96bf:
        Bra(cpu, 0x96bf);
    }
    /* Both dice lie still and show the same face? */
    LdaAbs(cpu, 0x96c1, DICE_ROLLING);
    if (!Bne(cpu, 0x96c4)) {
        LdaAbs(cpu, 0x96c6, DIE_RESULT);
        CmpAbs(cpu, 0x96c9, DIE_2_RESULT);
        if (Beq(cpu, 0x96cc)) goto tie;
    }
    /* No: back into the loop, by the address in the task. */
    LdaAbsY(cpu, 0x96ce, TASK_RETURN_PC);
    StaDp(cpu, 0x96d1, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x96d3, TASK_RETURN_BANK);
    StaDp(cpu, 0x96d6, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x96d8, TASK_ENTRY);
tie:
    /* Yes: the text for a tie stays on the screen. */
    GUEST_CALL(QueueUpload(cpu, 0x96db, PROMPT_TIE));
    GUEST_CALL(PlaySound(cpu, 0x96e2, SOUND_DIE_STOPS));
    LdyDp(cpu, 0x96e9, DP_TASK);
    return JmlBody(cpu, 0x96eb, KdcHleTaskFree);
    }
}

/* $84:96EF: Update callback of OrderRollPrompt: when both dice lie still, stop the sound; if
 * their faces differ, remove the text and end the task. */
static RecompReturn OrderRollPromptEnd(CpuState *cpu) {
    LdaAbs(cpu, 0x96ef, DICE_ROLLING);
    if (!Bne(cpu, 0x96f2)) {
        LdaAbs(cpu, 0x96f4, DIE_RESULT);
        CmpAbs(cpu, 0x96f7, DIE_2_RESULT);
        if (!Bne(cpu, 0x96fa)) {
            /* A tie: only the sound stops here; the loop shows the text. */
            SetAbsY(cpu, 0x96fc, TASK_DRAW_PC, 0);
            if (Beq(cpu, 0x9702)) return Rtl(cpu, 0x9718);
        }
        GUEST_CALL(QueueUpload(cpu, 0x9704, PROMPT_NONE));
        GUEST_CALL(PlaySound(cpu, 0x970b, SOUND_DIE_STOPS));
        LdyDp(cpu, 0x9712, DP_TASK);
        return JmlBody(cpu, 0x9714, KdcHleTaskFree);
    }
    return Rtl(cpu, 0x9718);
}

/* $84:9719: Draw callback of OrderRollPrompt: the sound of the rolling dice every 8 frames. */
static RecompReturn OrderRollSound(CpuState *cpu) {
    DecTask(cpu, 0x9719, SOUND_FRAMES);
    if (!Bne(cpu, 0x971d)) {
        LdyDp(cpu, 0x971f, DP_TASK);
        SetAbsY(cpu, 0x9721, SOUND_FRAMES, 8);
        GUEST_CALL(PlaySound(cpu, 0x9727, SOUND_ROLL));
    }
    return Rtl(cpu, 0x972e);
}

/* $84:A725: Task type $0A: the pictures of both players beside the dice. When FIRST_PLAYER
 * is known, change them in three steps to those of a winner and a loser. Then stays as it
 * is. */
static RecompReturn OrderRollFigures(CpuState *cpu) {
    enum { ORDER_OFFSET = TASK_WORD_B /* FIRST_PLAYER as a word offset */ };
    GUEST_RESUMABLE {
    Tyx(cpu, 0xa725);
    StzAbsX(cpu, 0xa726, ORDER_OFFSET);
    StzAbsX(cpu, 0xa729, TASK_WORD_H);
    SetTaskUpdate(cpu, 0xa72c, AT(OrderRollFiguresDraw));
    GUEST_CALL(QueueUpload(cpu, 0xa738, FIGURE_1_PLAIN));
    GUEST_CALL(QueueUpload(cpu, 0xa73f, FIGURE_2_PLAIN));
    LdyDp(cpu, 0xa746, DP_TASK);
    do {
        /* Wait for the order. */
        SLEEP(0xa748, 0);
        LdaAbs(cpu, 0xa74f, FIRST_PLAYER);
    } while (Bmi(cpu, 0xa752));
    /* Three pictures for each player, by who has won. */
    AslA(cpu, 0xa754);
    StaAbsY(cpu, 0xa755, ORDER_OFFSET);
    Tax(cpu, 0xa758);
    LdaLongX(cpu, 0xa759, WINNER_UPLOADS_A);
    GUEST_CALL(JslGuest(cpu, 0xa75d, AT(KdcHleUploadListQueue)));
    LdyDp(cpu, 0xa761, DP_TASK);
    SLEEP(0xa763, 15);
    LdxAbsY(cpu, 0xa76a, ORDER_OFFSET);
    LdaLongX(cpu, 0xa76d, WINNER_UPLOADS_B);
    GUEST_CALL(JslGuest(cpu, 0xa771, AT(KdcHleUploadListQueue)));
    LdyDp(cpu, 0xa775, DP_TASK);
    SLEEP(0xa777, 3);
    LdxAbsY(cpu, 0xa77e, ORDER_OFFSET);
    LdaLongX(cpu, 0xa781, WINNER_UPLOADS_C);
    GUEST_CALL(JslGuest(cpu, 0xa785, AT(KdcHleUploadListQueue)));
    /* Nothing more to do; the callback goes on drawing. */
    LdyDp(cpu, 0xa789, DP_TASK);
    SetAbsY(cpu, 0xa78b, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xa791, OrderRollFigures);
    return Rtl(cpu, 0xa79d);
    }
}

/* $84:A79E: Update callback of OrderRollFigures: draw player 1 at (36, 47) and player 2 at
 * (220, 47). */
static RecompReturn OrderRollFiguresDraw(CpuState *cpu) {
    SetDp(cpu, 0xa79e, DP_LAYOUT, FIGURE_1);
    SetDp(cpu, 0xa7a3, DP_SCREEN_X, 0x24);
    LdyImm(cpu, 0xa7a8, 0x2f);
    LdaImm(cpu, 0xa7ab, 4);
    GUEST_CALL(JslGuest(cpu, 0xa7ae, AT(KdcSpriteQueueEnqueue)));
    SetDp(cpu, 0xa7b2, DP_LAYOUT, FIGURE_2);
    SetDp(cpu, 0xa7b7, DP_SCREEN_X, 0xdc);
    LdyImm(cpu, 0xa7bc, 0x2f);
    LdaImm(cpu, 0xa7bf, 4);
    return JmlBody(cpu, 0xa7c2, KdcSpriteQueueEnqueue);
}

const KdcRoutine kdc_order_roll_routines[] = {
    { 0x849503, 0, 0, OrderDie, RESUMES(0x952a, 0x9569, 0x9581, 0x9599, 0x95de) },
    { 0x8495e9, 3, 0, OrderDieRoll, NULL },
    { 0x849604, 3, 0, OrderDieDraw, NULL },
    { 0x84964e, 3, 0, OrderRollPrompt, RESUMES(0x9664, 0x9691, 0x96a1, 0x96af, 0x96bf) },
    { 0x8496ef, 3, 0, OrderRollPromptEnd, NULL },
    { 0x849719, 3, 0, OrderRollSound, NULL },
    { 0x84a725, 3, 0, OrderRollFigures, RESUMES(0xa74f, 0xa76a, 0xa77e) },
    { 0x84a79e, 3, 0, OrderRollFiguresDraw, NULL },
};
const unsigned kdc_order_roll_routine_count =
    sizeof(kdc_order_roll_routines) / sizeof(kdc_order_roll_routines[0]);
