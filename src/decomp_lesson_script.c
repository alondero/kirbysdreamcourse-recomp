/* The cursor of the lesson list and the texts of a lesson, $83:9409-$83:9576.
 *
 * A lesson is a recorded hole. While it plays, one task brings up its texts at the right
 * moments. The list of a lesson ($88:D8EC, one long address each) has the number of frames
 * until the first text and then the addresses of its texts, up to a zero. A text starts with
 * the number of frames that it stays and the number of frames until the next one; zero there
 * means that the next text appears together with it. The task hands up to four texts at a
 * time to LessonText (src/decomp_map_select.c), which stops the game and shows them.
 *
 * docs/lesson-script.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c,
    HOLE_OPENED = 0x699e, STATUS_HELD_BACK = 0x69a0, TEXT_CURSOR = 0x69a2, TEXT_COUNT = 0x69a4,
    TEXT_BANKS = 0x69a6, TEXT_ADDRESSES = 0x69b0, TEXT_TIMES = 0x69b8, LESSON_NUMBER = 0xed5d,
    LESSON_COLUMN = 0xed5f, LESSON_ROW = 0xed61, TEXT_WANTED = 0xed63, LESSON_SCRIPTS = 0x88d8ec,
    LESSON_CURSOR_COLORS = 0x98f53a,

    /* Values. */
    LESSON_LAST_ROW = 4, LESSON_CURSOR_SHADES = 0xc, BUTTONS_START_A_B = 0x9080,
    TEXTS_END = 0xffff,
};


/* $83:9409: Task $09: the frame around the lesson chosen on the list. Its color goes through
 * twelve shades, four frames each. */
static RecompReturn LessonCursorTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x9409, 0x839446);   /* LessonCursorUpdate */
    SetAbsY(cpu, 0x9415, TASK_WORD_B, 0xffff);
    IncA(cpu, 0x941b);
    StaAbsY(cpu, 0x941c, TASK_WORD_A);
    for (;;) {
        /* The next shade. */
        LdaAbsY(cpu, 0x941f, TASK_WORD_B);
        IncA(cpu, 0x9422);
        CmpImm(cpu, 0x9423, LESSON_CURSOR_SHADES);
        if (!Bcc(cpu, 0x9426)) LdaImm(cpu, 0x9428, 0);
        StaAbsY(cpu, 0x942b, TASK_WORD_B);
        LdaWordTable(cpu, 0x942e, LESSON_CURSOR_COLORS);
        StaAbs(cpu, 0x9434, 0x0502);
        /* Have the palette uploaded. */
        LdaImm(cpu, 0x9437, 2);
        TsbAbs(cpu, 0x943a, 0xa0);
        SLEEP(0x943d, 3);
        Bra(cpu, 0x9444);
    }
    }
}

/* $83:9446: Update routine: draw the frame at the cursor's column and row, a wide one on the
 * last row, which leaves the list. Also moves the pattern behind the list one pixel every
 * second frame. */
static RecompReturn LessonCursorUpdate(CpuState *cpu) {
    /* Y = (row * 5 + 5) tiles, by the multiplier of the processor. */
    LdaAbs(cpu, 0x9446, LESSON_ROW);
    OraImm(cpu, 0x9449, 0x500);
    StaLong(cpu, 0x944c, WRMPYA);
    LdaImm(cpu, 0x9450, 5);
    AddLong(cpu, 0x9453, RDMPYL);
    AslA(cpu, 0x9458);
    AslA(cpu, 0x9459);
    AslA(cpu, 0x945a);
    StaDp(cpu, 0x945b, 0xb6);
    /* The row at the bottom has one wide field in the middle. */
    LdaAbs(cpu, 0x945d, LESSON_COLUMN);
    Tax(cpu, 0x9460);
    LdyImm(cpu, 0x9461, 0x8a97);
    LdaAbs(cpu, 0x9464, LESSON_ROW);
    CmpImm(cpu, 0x9467, LESSON_LAST_ROW);
    if (!Bcc(cpu, 0x946a)) {
        LdxImm(cpu, 0x946c, 2);
        LdyImm(cpu, 0x946f, 0x8aab);
    }
    /* X = (column * 5 + 4) tiles. */
    Txa(cpu, 0x9472);
    OraImm(cpu, 0x9473, 0x500);
    StaLong(cpu, 0x9476, WRMPYA);
    LdaImm(cpu, 0x947a, 4);
    AddLong(cpu, 0x947d, RDMPYL);
    AslA(cpu, 0x9482);
    AslA(cpu, 0x9483);
    AslA(cpu, 0x9484);
    StyDp(cpu, 0x9485, 0xc0);
    Tax(cpu, 0x9487);
    LdyDp(cpu, 0x9488, 0xb6);
    LdaImm(cpu, 0x948a, 4);
    GUEST_CALL(JslGuest(cpu, 0x948d, 0x80e635));   /* KdcHleSpriteSubmitScreen */
    /* Half a pixel a frame: the carry comes every second time. */
    LdaAbsY(cpu, 0x9491, TASK_WORD_A);
    AddImm(cpu, 0x9494, 0x8000);
    StaAbsY(cpu, 0x9498, TASK_WORD_A);
    if (!Bcc(cpu, 0x949b)) {
        DecAbs(cpu, 0x949d, 0x8e);
        DecAbs(cpu, 0x94a0, 0x90);
    }
    return Rtl(cpu, 0x94a3);
}

/* $83:94A4: Task $08, made at the start of a lesson. Waits until the hole is open, then
 * hands the texts of the lesson to LessonText one group after another, and frees itself when
 * there are no more. */
static RecompReturn LessonScriptTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Hold the status bar back while texts are expected. */
    StzAbs(cpu, 0x94a4, HOLE_OPENED);
    SetAbs(cpu, 0x94a7, STATUS_HELD_BACK, 1);
    LdaAbs(cpu, 0x94ad, 0xffff);
    StaAbs(cpu, 0x94b0, TEXT_ADDRESSES);
    StzAbs(cpu, 0x94b3, TEXT_CURSOR);
    StzAbs(cpu, 0x94b6, TEXT_COUNT);
    do {
        /* FirstShotIntro counts the word up when the hole is open. */
        SLEEP(0x94b9, 0);
        LdaAbs(cpu, 0x94c0, HOLE_OPENED);
    } while (Beq(cpu, 0x94c3));
    /* The list of this lesson; keep its address, the direct page is not ours after a sleep. */
    LdaAbs(cpu, 0x94c5, LESSON_NUMBER);
    AslA(cpu, 0x94c8);
    LdaWordTable(cpu, 0x94c9, LESSON_SCRIPTS);
    StaAbsY(cpu, 0x94cf, TASK_WORD_C);
    StaDp(cpu, 0x94d2, 0xbc);
    LdaLongX(cpu, 0x94d4, 0x88d8ee);
    StaAbsY(cpu, 0x94d8, TASK_WORD_D);
    StaDp(cpu, 0x94db, 0xbe);
    SetAbsY(cpu, 0x94dd, TASK_WORD_B, 1);
    /* Its first word: the frames until the first text. */
    LdaDpLong(cpu, 0x94e3, 0xbc);
    if (!Beq(cpu, 0x94e5)) {
        JSL_AWAY(0x94e7, 0x80e445);   /* TaskSleep */
    }
    for (;;) {
        /* The next entry; zero ends the list. */
        LdyDp(cpu, 0x94eb, DP_TASK);
        LdaAbsY(cpu, 0x94ed, TASK_WORD_C);
        StaDp(cpu, 0x94f0, 0xbc);
        LdaAbsY(cpu, 0x94f2, TASK_WORD_D);
        StaDp(cpu, 0x94f5, 0xbe);
        LdaAbsY(cpu, 0x94f7, TASK_WORD_B);
        AslA(cpu, 0x94fa);
        Tay(cpu, 0x94fb);
        LdaDpLongY(cpu, 0x94fc, 0xbc);
        CmpImm(cpu, 0x94fe, 0);
        if (Beq(cpu, 0x9501)) break;
        StaDp(cpu, 0x9503, 0xbc);
        LdyDp(cpu, 0x9505, DP_TASK);
        /* How long the text stays, how long until the next, and the text itself. */
        LdxAbs(cpu, 0x9507, TEXT_COUNT);
        LdaDpLong(cpu, 0x950a, 0xbc);
        IncDp(cpu, 0x950c, 0xbc);
        IncDp(cpu, 0x950e, 0xbc);
        StaAbsX(cpu, 0x9510, TEXT_TIMES);
        LdaDpLong(cpu, 0x9513, 0xbc);
        IncDp(cpu, 0x9515, 0xbc);
        IncDp(cpu, 0x9517, 0xbc);
        StaAbsY(cpu, 0x9519, TASK_WORD_A);
        LdaDp(cpu, 0x951c, 0xbc);
        StaAbsX(cpu, 0x951e, TEXT_ADDRESSES);
        LdaDp(cpu, 0x9521, 0xbe);
        StaAbsX(cpu, 0x9523, TEXT_BANKS);
        IncTask(cpu, 0x9526, TASK_WORD_B);
        IncAbs(cpu, 0x952a, TEXT_COUNT);
        IncAbs(cpu, 0x952d, TEXT_COUNT);
        /* No time until the next text: it belongs to the same group. */
        LdaAbsY(cpu, 0x9530, TASK_WORD_A);
        if (!Beq(cpu, 0x9533)) {
            /* Close the group. */
            LdxAbs(cpu, 0x9535, TEXT_COUNT);
            SetAbsX(cpu, 0x9538, TEXT_BANKS, TEXTS_END);
            /* Show the group, unless a button of the first pad is down. $ED63 makes
             * LessonText stop the game; the bar goes away and the colors change for as long. */
            LdaAbs(cpu, 0x953e, 0x4f);
            AndImm(cpu, 0x9541, BUTTONS_START_A_B);
            if (!Bne(cpu, 0x9544)) {
                IncAbs(cpu, 0x9546, TEXT_WANTED);
                GUEST_CALL(JslGuest(cpu, 0x9549, 0x83af96));   /* KdcHleAimStatusClear */
                LdyDp(cpu, 0x954d, DP_TASK);
                LdaImm(cpu, 0x954f, 0xa);
                JSL_AWAY(0x9552, 0x80d2fe);   /* PaletteLoad */
                SLEEP(0x9556, 0);
                JSR_AWAY(0x955d, 0x839576);   /* LessonScriptEnd */
            }
            /* Wait until the next group is due. LessonText has shown this one by then. */
            LdaAbsY(cpu, 0x9560, TASK_WORD_A);
            JSL_AWAY(0x9563, 0x80e445);   /* TaskSleep */
            StzAbs(cpu, 0x9567, TEXT_COUNT);
            JmpAbs(cpu, 0x956a);
        }
    }
    JSR_AWAY(0x956d, 0x839576);   /* LessonScriptEnd */
    LdyDp(cpu, 0x9570, DP_TASK);
    JmpLong(cpu, 0x9572, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $83:9576: After a group of texts: let the status bar appear for events again and load its
 * colors ($80:D2FE, set 9). Returns Y = task. */
static RecompReturn LessonScriptEnd(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0x9576, STATUS_DELAY);
    SetAbs(cpu, 0x9579, HUD_EVENTS_ON, 1);
    LdaImm(cpu, 0x957f, 9);
    JSL_AWAY(0x9582, 0x80d2fe);   /* PaletteLoad */
    LdyDp(cpu, 0x9586, DP_TASK);
    return Rts(cpu, 0x9588);
    }
}

const KdcRoutine kdc_lesson_script_routines[] = {
    { 0x839409, 0, 0, LessonCursorTask, RESUMES(0x9444) },
    { 0x839446, 3, 0, LessonCursorUpdate, NULL },
    { 0x8394a4, 3, 0, LessonScriptTask, RESUMES(0x94c0, 0x94eb, 0x9556, 0x955d, 0x9560, 0x9567,
        0x9570) },
    { 0x839576, 2, 0, LessonScriptEnd, RESUMES(0x9586) },
};
const unsigned kdc_lesson_script_routine_count =
    sizeof(kdc_lesson_script_routines) / sizeof(kdc_lesson_script_routines[0]);
