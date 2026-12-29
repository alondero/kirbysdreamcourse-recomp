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
    PAD_NOW = 0x4f, BG3_SCROLL_X = 0x8e, BG3_SCROLL_Y = 0x90, PALETTES_CHANGED = 0xa0,
    CURSOR_COLOR = 0x0502,
    HOLE_OPENED = 0x699e, TEXT_COUNT = 0x69a4,
    TEXT_BANKS = 0x69a6, TEXT_ADDRESSES = 0x69b0,
    LESSON_SCRIPTS = 0x88d8ec,
    LESSON_CURSOR_COLORS = 0x98f53a,

    /* Task words of the cursor. */
    PATTERN_FRACTION = TASK_WORD_A, CURSOR_SHADE = TASK_WORD_B,

    /* Task words of the script: its address, the number of the next word of it, and the
     * frames between the last text and the next. */
    SCRIPT_START = TASK_WORD_C, SCRIPT_START_BANK = TASK_WORD_D, SCRIPT_ENTRY = TASK_WORD_B,
    NEXT_TEXT_DELAY = TASK_WORD_A,

    /* Values. */
    SPRITE_COLORS = 2,
    LESSON_LAST_ROW = 4, LESSON_CURSOR_SHADES = 0xc, BUTTONS_START_A_B = 0x9080,
    TEXTS_END = 0xffff,
    LAYOUT_LESSON_CURSOR = 0x8a97, LAYOUT_LESSON_CURSOR_WIDE = 0x8aab,
};


/* $83:9409: Task $09: the frame around the lesson chosen on the list. Its color goes through
 * twelve shades, four frames each. */
static RecompReturn LessonCursorTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x9409, AT(LessonCursorUpdate));
    SetAbsY(cpu, 0x9415, CURSOR_SHADE, 0xffff);
    IncA(cpu, 0x941b);
    StaAbsY(cpu, 0x941c, PATTERN_FRACTION);
    for (;;) {
        /* The next shade. */
        LdaAbsY(cpu, 0x941f, CURSOR_SHADE);
        IncA(cpu, 0x9422);
        CmpImm(cpu, 0x9423, LESSON_CURSOR_SHADES);
        if (!Bcc(cpu, 0x9426)) LdaImm(cpu, 0x9428, 0);
        StaAbsY(cpu, 0x942b, CURSOR_SHADE);
        LdaWordTable(cpu, 0x942e, LESSON_CURSOR_COLORS);
        StaAbs(cpu, 0x9434, CURSOR_COLOR);
        /* Have the palette uploaded. */
        LdaImm(cpu, 0x9437, SPRITE_COLORS);
        TsbAbs(cpu, 0x943a, PALETTES_CHANGED);
        SLEEP(0x943d, 3);
        Bra(cpu, 0x9444);
    }
    }
}

/* $83:9446: Update routine: draw the frame at the cursor's column and row, a wide one on the
 * last row, which leaves the list. Also moves the pattern behind the list one pixel every
 * second frame. */
static RecompReturn LessonCursorUpdate(CpuState *cpu) {
    enum { CURSOR_Y = 0xb6, CURSOR_LAYOUT = 0xc0 };
    /* Y = (row * 5 + 5) tiles, by the multiplier of the processor. */
    LdaAbs(cpu, 0x9446, LESSON_ROW);
    OraImm(cpu, 0x9449, 0x500);
    StaLong(cpu, 0x944c, WRMPYA);
    LdaImm(cpu, 0x9450, 5);
    AddLong(cpu, 0x9453, RDMPYL);
    AslA(cpu, 0x9458);
    AslA(cpu, 0x9459);
    AslA(cpu, 0x945a);
    StaDp(cpu, 0x945b, CURSOR_Y);
    /* The row at the bottom has one wide field in the middle. */
    LdaAbs(cpu, 0x945d, LESSON_COLUMN);
    Tax(cpu, 0x9460);
    LdyImm(cpu, 0x9461, LAYOUT_LESSON_CURSOR);
    LdaAbs(cpu, 0x9464, LESSON_ROW);
    CmpImm(cpu, 0x9467, LESSON_LAST_ROW);
    if (!Bcc(cpu, 0x946a)) {
        LdxImm(cpu, 0x946c, 2);
        LdyImm(cpu, 0x946f, LAYOUT_LESSON_CURSOR_WIDE);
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
    StyDp(cpu, 0x9485, CURSOR_LAYOUT);
    Tax(cpu, 0x9487);
    LdyDp(cpu, 0x9488, CURSOR_Y);
    LdaImm(cpu, 0x948a, 4);
    GUEST_CALL(JslGuest(cpu, 0x948d, AT(KdcHleSpriteSubmitScreen)));
    /* Half a pixel a frame: the carry comes every second time. */
    LdaAbsY(cpu, 0x9491, PATTERN_FRACTION);
    AddImm(cpu, 0x9494, 0x8000);
    StaAbsY(cpu, 0x9498, PATTERN_FRACTION);
    if (!Bcc(cpu, 0x949b)) {
        DecAbs(cpu, 0x949d, BG3_SCROLL_X);
        DecAbs(cpu, 0x94a0, BG3_SCROLL_Y);
    }
    return Rtl(cpu, 0x94a3);
}

/* $83:94A4: Task $08, made at the start of a lesson. Waits until the hole is open, then
 * hands the texts of the lesson to LessonText one group after another, and frees itself when
 * there are no more. */
static RecompReturn LessonScriptTask(CpuState *cpu) {
    enum { SCRIPT = 0xbc, SCRIPT_BANK = 0xbe };
    GUEST_RESUMABLE {
    /* Hold the status bar back while texts are expected. */
    StzAbs(cpu, 0x94a4, HOLE_OPENED);
    SetAbs(cpu, 0x94a7, STATUS_HELD_BACK, 1);
    LdaAbs(cpu, 0x94ad, TEXTS_END);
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
    StaAbsY(cpu, 0x94cf, SCRIPT_START);
    StaDp(cpu, 0x94d2, SCRIPT);
    LdaLongX(cpu, 0x94d4, LESSON_SCRIPTS + 2);
    StaAbsY(cpu, 0x94d8, SCRIPT_START_BANK);
    StaDp(cpu, 0x94db, SCRIPT_BANK);
    SetAbsY(cpu, 0x94dd, SCRIPT_ENTRY, 1);
    /* Its first word: the frames until the first text. */
    LdaDpLong(cpu, 0x94e3, SCRIPT);
    if (!Beq(cpu, 0x94e5)) {
        JSL_AWAY(0x94e7, AT(TaskSleep));
    }
    for (;;) {
        /* The next entry; zero ends the list. */
        LdyDp(cpu, 0x94eb, DP_TASK);
        LdaAbsY(cpu, 0x94ed, SCRIPT_START);
        StaDp(cpu, 0x94f0, SCRIPT);
        LdaAbsY(cpu, 0x94f2, SCRIPT_START_BANK);
        StaDp(cpu, 0x94f5, SCRIPT_BANK);
        LdaAbsY(cpu, 0x94f7, SCRIPT_ENTRY);
        AslA(cpu, 0x94fa);
        Tay(cpu, 0x94fb);
        LdaDpLongY(cpu, 0x94fc, SCRIPT);
        CmpImm(cpu, 0x94fe, 0);
        if (Beq(cpu, 0x9501)) break;
        StaDp(cpu, 0x9503, SCRIPT);
        LdyDp(cpu, 0x9505, DP_TASK);
        /* How long the text stays, how long until the next, and the text itself. */
        LdxAbs(cpu, 0x9507, TEXT_COUNT);
        LdaDpLong(cpu, 0x950a, SCRIPT);
        IncDp(cpu, 0x950c, SCRIPT);
        IncDp(cpu, 0x950e, SCRIPT);
        StaAbsX(cpu, 0x9510, TEXT_TIMES);
        LdaDpLong(cpu, 0x9513, SCRIPT);
        IncDp(cpu, 0x9515, SCRIPT);
        IncDp(cpu, 0x9517, SCRIPT);
        StaAbsY(cpu, 0x9519, NEXT_TEXT_DELAY);
        LdaDp(cpu, 0x951c, SCRIPT);
        StaAbsX(cpu, 0x951e, TEXT_ADDRESSES);
        LdaDp(cpu, 0x9521, SCRIPT_BANK);
        StaAbsX(cpu, 0x9523, TEXT_BANKS);
        IncTask(cpu, 0x9526, SCRIPT_ENTRY);
        IncAbs(cpu, 0x952a, TEXT_COUNT);
        IncAbs(cpu, 0x952d, TEXT_COUNT);
        /* No time until the next text: it belongs to the same group. */
        LdaAbsY(cpu, 0x9530, NEXT_TEXT_DELAY);
        if (!Beq(cpu, 0x9533)) {
            /* Close the group. */
            LdxAbs(cpu, 0x9535, TEXT_COUNT);
            SetAbsX(cpu, 0x9538, TEXT_BANKS, TEXTS_END);
            /* Show the group, unless a button of the first pad is down. TEXT_WANTED makes
             * LessonText stop the game; the bar goes away and the colors change for as long. */
            LdaAbs(cpu, 0x953e, PAD_NOW);
            AndImm(cpu, 0x9541, BUTTONS_START_A_B);
            if (!Bne(cpu, 0x9544)) {
                IncAbs(cpu, 0x9546, TEXT_WANTED);
                GUEST_CALL(JslGuest(cpu, 0x9549, AT(KdcHleAimStatusClear)));
                LdyDp(cpu, 0x954d, DP_TASK);
                LdaImm(cpu, 0x954f, 0xa);
                JSL_AWAY(0x9552, AT(PaletteLoad));
                SLEEP(0x9556, 0);
                JSR_AWAY(0x955d, AT(LessonScriptEnd));
            }
            /* Wait until the next group is due. LessonText has shown this one by then. */
            LdaAbsY(cpu, 0x9560, NEXT_TEXT_DELAY);
            JSL_AWAY(0x9563, AT(TaskSleep));
            StzAbs(cpu, 0x9567, TEXT_COUNT);
            JmpAbs(cpu, 0x956a);
        }
    }
    JSR_AWAY(0x956d, AT(LessonScriptEnd));
    LdyDp(cpu, 0x9570, DP_TASK);
    return JmlBody(cpu, 0x9572, KdcHleTaskFree);
    }
}

/* $83:9576: After a group of texts: let the status bar appear for events again and load its
 * colors ($80:D2FE, set 9). Returns Y = task. */
static RecompReturn LessonScriptEnd(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0x9576, STATUS_DELAY);
    SetAbs(cpu, 0x9579, HUD_EVENTS_ON, 1);
    LdaImm(cpu, 0x957f, 9);
    JSL_AWAY(0x9582, AT(PaletteLoad));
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
