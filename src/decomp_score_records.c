/* Looking at the best scores, $81:F64D-$81:F92B, and the page that follows a new record,
 * $81:FC45-$81:FD88.
 *
 * The last row of the file menu shows a page for each of the eight courses of the set in
 * use. A page has the 30 records of the course in order, five at a time: place, picture of
 * the member, total, medal, and how often the course was played. Left and right change the
 * page, up and down the record, and A shows the strokes of its eight holes on a score card.
 * Every page keeps its own cursor.
 *
 * src/decomp_save_files.c has the format of the records and of the order list.
 *
 * docs/save-files.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_NOW = 0x4f, PAD_REPEATING = 0x57, PAD_REPEAT_FIRST = 0x75,
    PAD_REPEAT_NEXT = 0x77, BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, BG2_SCROLL_X = 0x8a,
    BG2_SCROLL_Y = 0x8c,
    RECORDS_COURSE = 0xec89,
    RECORD_LINE_ROWS = 0x81f871, MEDAL_TILE_PLACES = 0x81f91f,

    /* The maps of all windows, layer by layer, and the pieces for their text. */
    WINDOW_MAPS_PACKED = 0x919a6f, WINDOW_BACK_MAPS_PACKED = 0x93aef7,
    TEXT_TILES_PACKED = 0x93ce8d, TEXT_TILES = 0xdadc,
    /* Behind the score card of a record: its own map and that of the scenery. */
    CARD_MAP_PACKED = 0x94a123, SCENERY_MAP = 0x6b90,
    CARD_MAP_LIST = 0xfa37, SCENERY_MAP_LIST = 0xfa40,       /* upload lists */

    /* Direct page. */
    RECORD = 0x00, RECORD_BANK = 0x02,                       /* from RecordPointer */
    MAP_PLACE = 0xbc,                                        /* from WindowPlacePointer */

    /* A record, seven words: owner, total (a word), times played (a word), last place, and the
     * strokes of eight holes. */
    RECORD_TOTAL = 1, RECORD_PLAYS = 3, RECORD_STROKES = 6,

    /* Values. */
    LAST_LINE = 4, MAPS_RECORDS = 5, MAPS_RECORDS_CLEAR = 6, LAST_PAGE = 7,
    EXTRA_FIRST_COURSE = 8, MAPS_CLEAR = 8, NEWS_RECORD = 8, RECORD_BYTES = 0xe,
    SAVED_RECORDS = 0x19, COURSE_RECORDS = 0x1e, BUTTON_A = 0x80, SONG_RECORDS = 0x83,
    TASK_FILE_SCREEN = 0x98, PAD_RIGHT = 0x100, PAD_LEFT = 0x200,
    SAVED_RECORD_BASE = (uint16_t)SAVED_RECORD_MEMBER,
    PAD_DOWN = 0x400, PAD_UP = 0x800, NO_RECORD = 0x4444, MAP_MENU = 0x3000, MAP_RECORDS = 0x5000,
    BUTTON_B = 0x8000, BUTTONS_A_B = 0x8080, MAP_MENU_BACK = 0x9800, MEDAL_TILES = 0xe066,
};

static RecompReturn RecordPointer(CpuState *cpu);
static RecompReturn RecordPageDraw(CpuState *cpu);
static RecompReturn RecordLineDraw(CpuState *cpu);

/* $81:F64D: Point RECORD at the record under the cursor of the page in use. */
static RecompReturn RecordUnderCursor(CpuState *cpu) {
    LdaAbs(cpu, 0xf64d, RECORDS_PAGE);
    AslA(cpu, 0xf650);
    Tax(cpu, 0xf651);
    LdaAbsX(cpu, 0xf652, RECORDS_TOP);
    AddAbsX(cpu, 0xf655, RECORDS_CURSOR);
    return RecordPointer(cpu);
}

/* $81:F659: A = place, 0-29. Point RECORD at the record that has this place on
 * RECORDS_COURSE, in battery memory or in the ROM. */
static RecompReturn RecordPointer(CpuState *cpu) {
    enum { OFFSET = 0xb6, PLACE = 0xba, NUMBER = 0xba };
    StaDp(cpu, 0xf659, PLACE);
    /* The order list of the course gives the number of the record. */
    LdaAbs(cpu, 0xf65b, RECORDS_COURSE);
    LdaWordTable(cpu, 0xf65e, COURSE_ORDER_OFFSETS);
    AddDp(cpu, 0xf664, PLACE);
    Tax(cpu, 0xf667);
    LdaLongX(cpu, 0xf668, SAVED_RECORD_ORDER);
    AndImm(cpu, 0xf66c, 0xff);
    StaDp(cpu, 0xf66f, NUMBER);
    CmpImm(cpu, 0xf671, SAVED_RECORDS);
    if (!Bcc(cpu, 0xf674)) {
        /* 25 and more: one of the five records in the ROM. */
        SubImm(cpu, 0xf676, SAVED_RECORDS);
        LdaWordTable(cpu, 0xf67a, RECORD_OFFSETS);
        StaDp(cpu, 0xf680, OFFSET);
        LdaAbs(cpu, 0xf682, RECORDS_COURSE);
        LdaWordTable(cpu, 0xf685, ROM_RECORDS);
        AddDp(cpu, 0xf68b, OFFSET);
        StaDp(cpu, 0xf68e, RECORD);
        SetDp(cpu, 0xf690, RECORD_BANK, ROM_RECORDS >> 16);
        return Rts(cpu, 0xf695);
    }
    /* A saved record. */
    LdaWordTable(cpu, 0xf696, RECORD_OFFSETS);
    StaDp(cpu, 0xf69c, OFFSET);
    LdaAbs(cpu, 0xf69e, RECORDS_COURSE);
    LdaWordTable(cpu, 0xf6a1, COURSE_RECORD_OFFSETS);
    AddDp(cpu, 0xf6a7, OFFSET);
    AddImm(cpu, 0xf6aa, SAVED_RECORD_BASE);
    StaDp(cpu, 0xf6ae, RECORD);
    SetDp(cpu, 0xf6b0, RECORD_BANK, SAVE_MEMORY >> 16);
    return Rts(cpu, 0xf6b5);
}

/* $81:F6B6: Fourth row of the file menu: show the pages of records until B is pressed, then
 * the menu again. */
static RecompReturn RecordScreen(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Leave the menu upwards and let the first page come in from the right. */
    JSR_AWAY(0xf6b6, AT(ScreenSlideUp));
    StzAbs(cpu, 0xf6b9, RECORDS_PAGE);
    JSR_AWAY(0xf6bc, AT(RecordPageShow));
    JSR_AWAY(0xf6bf, AT(ScreenSlideRight));
    /* Up and down repeat after 16 frames, then every third. The arrows blink from now on. */
    SetAbs(cpu, 0xf6c2, PAD_REPEAT_FIRST, 0x10);
    SetAbs(cpu, 0xf6c8, PAD_REPEAT_NEXT, 3);
    IncAbs(cpu, 0xf6ce, RECORDS_SHOWN);
    for (;;) {
        JSR_AWAY(0xf6d1, AT(RecordCursorUp));
        if (!Bcs(cpu, 0xf6d4)) {
            JSR_AWAY(0xf6d6, AT(RecordCursorDown));
            if (!Bcs(cpu, 0xf6d9)) {
                /* A: the strokes of each hole. */
                LdaAbs(cpu, 0xf6db, PAD_BUTTONS);
                AndImm(cpu, 0xf6de, BUTTON_A);
                if (!Beq(cpu, 0xf6e1)) {
                    JSR_AWAY(0xf6e3, AT(RecordScoreCard));
                }
                /* B: clear both maps of pages while they are not seen, and go back to the
                 * menu. */
                LdaAbs(cpu, 0xf6e6, PAD_BUTTONS);
                AndImm(cpu, 0xf6e9, BUTTON_B);
                if (!Beq(cpu, 0xf6ec)) {
                    StzAbs(cpu, 0xf6ee, RECORDS_SHOWN);
                    GUEST_CALL(JsrBody(cpu, 0xf6f1, FileSoundBack));
                    LdaAbs(cpu, 0xf6f4, RECORDS_PAGE);
                    AndImm(cpu, 0xf6f7, 1);
                    Tay(cpu, 0xf6fa);
                    LdaImm(cpu, 0xf6fb, MAPS_RECORDS_CLEAR);
                    JSR_AWAY(0xf6fe, AT(ScreenMapsUpload));
                    JSR_AWAY(0xf701, AT(ScreenSlideLeft));
                    LdaAbs(cpu, 0xf704, RECORDS_PAGE);
                    IncA(cpu, 0xf707);
                    AndImm(cpu, 0xf708, 1);
                    Tay(cpu, 0xf70b);
                    LdaImm(cpu, 0xf70c, MAPS_RECORDS_CLEAR);
                    JSR_AWAY(0xf70f, AT(ScreenMapsUpload));
                    StzAbs(cpu, 0xf712, BG_SCROLL_X);
                    StzAbs(cpu, 0xf715, BG2_SCROLL_X);
                    JSR_AWAY(0xf718, AT(ScreenSlideDown));
                    JmpAbs(cpu, 0xf71b);
                    return JumpAway(cpu, AT(FileMenuRun));
                }
                /* Right: the next page slides in. */
                LdaAbs(cpu, 0xf71e, PAD_NOW);
                Tay(cpu, 0xf721);
                AndImm(cpu, 0xf722, PAD_RIGHT);
                if (!Beq(cpu, 0xf725)) {
                    StzAbs(cpu, 0xf727, RECORDS_SHOWN);
                    GUEST_CALL(JsrBody(cpu, 0xf72a, RecordSoundPage));
                    LdaAbs(cpu, 0xf72d, RECORDS_PAGE);
                    IncA(cpu, 0xf730);
                    AndImm(cpu, 0xf731, LAST_PAGE);
                    StaAbs(cpu, 0xf734, RECORDS_PAGE);
                    JSR_AWAY(0xf737, AT(RecordPageShow));
                    JSR_AWAY(0xf73a, AT(ScreenSlideRight));
                    IncAbs(cpu, 0xf73d, RECORDS_SHOWN);
                    JmpAbs(cpu, 0xf740);
                    continue;
                }
                /* Left: the page before slides in. */
                Tya(cpu, 0xf743);
                AndImm(cpu, 0xf744, PAD_LEFT);
                if (!Beq(cpu, 0xf747)) {
                    StzAbs(cpu, 0xf749, RECORDS_SHOWN);
                    GUEST_CALL(JsrBody(cpu, 0xf74c, RecordSoundPage));
                    LdaAbs(cpu, 0xf74f, RECORDS_PAGE);
                    DecA(cpu, 0xf752);
                    AndImm(cpu, 0xf753, LAST_PAGE);
                    StaAbs(cpu, 0xf756, RECORDS_PAGE);
                    JSR_AWAY(0xf759, AT(RecordPageShow));
                    JSR_AWAY(0xf75c, AT(ScreenSlideLeft));
                    IncAbs(cpu, 0xf75f, RECORDS_SHOWN);
                    JmpAbs(cpu, 0xf762);
                    continue;
                }
                /* Next frame. */
                JSL_AWAY(0xf765, AT(KdcFlowFrameStep));
                JmpAbs(cpu, 0xf769);
            }
        }
    }
    }
}

/* $81:F76C: Up is pressed or repeats: move the cursor, or scroll the five lines at the
 * first. Return carry set if the page was drawn again. */
static RecompReturn RecordCursorUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xf76c, PAD_REPEATING);
    AndImm(cpu, 0xf76f, PAD_UP);
    if (!Beq(cpu, 0xf772)) {
        /* At the first record nothing happens. */
        LdaAbs(cpu, 0xf774, RECORDS_PAGE);
        AslA(cpu, 0xf777);
        Tax(cpu, 0xf778);
        LdaAbsX(cpu, 0xf779, RECORDS_CURSOR);
        OraAbsX(cpu, 0xf77c, RECORDS_TOP);
        if (Bne(cpu, 0xf77f)) goto move;
    }
    Clc(cpu, 0xf781);
    return Rts(cpu, 0xf782);
move:
    /* Scroll at the first line, otherwise move the cursor. */
    LdaAbsX(cpu, 0xf783, RECORDS_CURSOR);
    if (!Bne(cpu, 0xf786)) {
        DecAbsX(cpu, 0xf788, RECORDS_TOP);
        Bra(cpu, 0xf78b);
    } else {
        DecAbsX(cpu, 0xf78d, RECORDS_CURSOR);
    }
    /* Show it. */
    JSR_AWAY(0xf790, AT(RecordPageShow));
    GUEST_CALL(JsrBody(cpu, 0xf793, FileSoundCursor));
    Sec(cpu, 0xf796);
    return Rts(cpu, 0xf797);
    }
}

/* $81:F798: Down is pressed or repeats: move the cursor, or scroll at the last line, up to
 * the end or an empty record. Return carry set if the page was drawn again. */
static RecompReturn RecordCursorDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xf798, PAD_REPEATING);
    AndImm(cpu, 0xf79b, PAD_DOWN);
    if (!Beq(cpu, 0xf79e)) {
        /* Not at the last line: move the cursor. */
        LdaAbs(cpu, 0xf7a0, RECORDS_PAGE);
        AslA(cpu, 0xf7a3);
        Tax(cpu, 0xf7a4);
        LdaAbsX(cpu, 0xf7a5, RECORDS_CURSOR);
        CmpImm(cpu, 0xf7a8, LAST_LINE);
        if (!Bcs(cpu, 0xf7ab)) {
            IncAbsX(cpu, 0xf7ad, RECORDS_CURSOR);
            Bra(cpu, 0xf7b0);
        } else {
            /* Scroll if there is one more record. */
            LdaAbs(cpu, 0xf7b2, RECORDS_PAGE);
            AslA(cpu, 0xf7b5);
            Tax(cpu, 0xf7b6);
            LdaAbsX(cpu, 0xf7b7, RECORDS_TOP);
            AddAbsX(cpu, 0xf7ba, RECORDS_CURSOR);
            IncA(cpu, 0xf7be);
            CmpImm(cpu, 0xf7bf, COURSE_RECORDS);
            if (Bcs(cpu, 0xf7c2)) {
                Clc(cpu, 0xf7de);
                return Rts(cpu, 0xf7df);
            }
            GUEST_CALL(JsrBody(cpu, 0xf7c4, RecordPointer));
            LdaDpLong(cpu, 0xf7c7, RECORD);
            CmpImm(cpu, 0xf7c9, NO_RECORD);
            if (Beq(cpu, 0xf7cc)) {
                Clc(cpu, 0xf7de);
                return Rts(cpu, 0xf7df);
            }
            /* Scroll by one record. */
            LdaAbs(cpu, 0xf7ce, RECORDS_PAGE);
            AslA(cpu, 0xf7d1);
            Tax(cpu, 0xf7d2);
            IncAbsX(cpu, 0xf7d3, RECORDS_TOP);
        }
        JSR_AWAY(0xf7d6, AT(RecordPageShow));
        GUEST_CALL(JsrBody(cpu, 0xf7d9, FileSoundCursor));
        Sec(cpu, 0xf7dc);
        return Rts(cpu, 0xf7dd);
    }
    Clc(cpu, 0xf7de);
    return Rts(cpu, 0xf7df);
    }
}

/* $81:F7E0: Draw the page and upload it for the screen after a course. */
static RecompReturn RecordPageShowAfter(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xf7e0, RecordPageDraw));
    LdyImm(cpu, 0xf7e3, 2);
    LdaImm(cpu, 0xf7e6, MAPS_RECORDS);
    JmpAbs(cpu, 0xf7e9);
    return JumpAway(cpu, AT(ScreenMapsUpload));
}

/* $81:F7EC: Draw the page and upload it to one of two maps, by whether its number is odd, so
 * that the next page can slide in beside it. */
static RecompReturn RecordPageShow(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xf7ec, RecordPageDraw));
    LdaAbs(cpu, 0xf7ef, RECORDS_PAGE);
    AndImm(cpu, 0xf7f2, 1);
    Tay(cpu, 0xf7f5);
    LdaImm(cpu, 0xf7f6, MAPS_RECORDS);
    JmpAbs(cpu, 0xf7f9);
    return JumpAway(cpu, AT(ScreenMapsUpload));
}

/* $81:F7FC: Draw page RECORDS_PAGE: title of the course, five records, and light on the one
 * under the cursor. */
static RecompReturn RecordPageDraw(CpuState *cpu) {
    /* The pages of the extra set are courses 8-15. */
    LdaImm(cpu, 0xf7fc, 0);
    LdxAbs(cpu, 0xf7ff, EXTRA_COURSES);
    if (!Beq(cpu, 0xf802)) LdaImm(cpu, 0xf804, EXTRA_FIRST_COURSE);
    AddAbs(cpu, 0xf807, RECORDS_PAGE);
    StaAbs(cpu, 0xf80b, RECORDS_COURSE);
    GUEST_CALL(JsrBody(cpu, 0xf80e, WindowCourseTitle));
    /* Five records from the first that is shown. */
    LdaAbs(cpu, 0xf811, RECORDS_PAGE);
    AslA(cpu, 0xf814);
    Tay(cpu, 0xf815);
    LdaAbsY(cpu, 0xf816, RECORDS_TOP);
    StaAbs(cpu, 0xf819, FILE_LINE);
    SetAbs(cpu, 0xf81c, WINDOW_MAP, MAP_RECORDS);
    LdxImm(cpu, 0xf822, 0);
    do {
        Phx(cpu, 0xf825);
        LdaLongX(cpu, 0xf826, RECORD_LINE_ROWS);
        StaAbs(cpu, 0xf82a, WINDOW_ROW);
        GUEST_CALL(JsrBody(cpu, 0xf82d, RecordLineDraw));
        IncAbs(cpu, 0xf830, FILE_LINE);
        Plx(cpu, 0xf833);
        Inx(cpu, 0xf834);
        Inx(cpu, 0xf835);
        CpxImm(cpu, 0xf836, 0xa);
    } while (Bcc(cpu, 0xf839));
    /* All lines plain. */
    SetAbs(cpu, 0xf83b, WINDOW_COLUMN, 3);
    SetAbs(cpu, 0xf841, WINDOW_ROW, 9);
    SetAbs(cpu, 0xf847, WINDOW_RIGHT, 0x1c);
    SetAbs(cpu, 0xf84d, WINDOW_BOTTOM, 0x18);
    GUEST_CALL(JsrBody(cpu, 0xf853, WindowTextPlain));
    /* The line under the cursor lit. */
    LdaAbs(cpu, 0xf856, RECORDS_PAGE);
    AslA(cpu, 0xf859);
    Tax(cpu, 0xf85a);
    LdaAbsX(cpu, 0xf85b, RECORDS_CURSOR);
    LdaWordTable(cpu, 0xf85e, RECORD_LINE_ROWS);
    StaAbs(cpu, 0xf864, WINDOW_ROW);
    AddImm(cpu, 0xf867, 2);
    StaAbs(cpu, 0xf86b, WINDOW_BOTTOM);
    JmpAbs(cpu, 0xf86e);
    return WindowTextLight(cpu);
}

/* $81:F87B: Draw the record at place FILE_LINE on row WINDOW_ROW: place, picture of the
 * member, total, times played, and the medal that this total earns. */
static RecompReturn RecordLineDraw(CpuState *cpu) {
    enum { MEDAL = 0xb6, MEDAL_AGAIN = 0xb0, TILES = 0xb6 };
    /* Place, counted from 1. */
    SetAbs(cpu, 0xf87b, WINDOW_COLUMN, 7);
    SetAbs(cpu, 0xf881, WINDOW_DIGITS, 2);
    LdaAbs(cpu, 0xf887, FILE_LINE);
    IncA(cpu, 0xf88a);
    GUEST_CALL(JsrBody(cpu, 0xf88b, WindowNumberZeros));
    /* Picture of the owner. */
    LdaAbs(cpu, 0xf88e, FILE_LINE);
    GUEST_CALL(JsrBody(cpu, 0xf891, RecordPointer));
    SetAbs(cpu, 0xf894, WINDOW_COLUMN, 9);
    LdyImm(cpu, 0xf89a, 0);
    LdaDpLongY(cpu, 0xf89d, RECORD);
    AndImm(cpu, 0xf89f, 0xff);
    IncA(cpu, 0xf8a2);
    GUEST_CALL(JsrBody(cpu, 0xf8a3, WindowPictureDraw));
    /* Total. */
    SetAbs(cpu, 0xf8a6, WINDOW_COLUMN, 0x10);
    SetAbs(cpu, 0xf8ac, WINDOW_DIGITS, 3);
    LdyImm(cpu, 0xf8b2, RECORD_TOTAL);
    LdaDpLongY(cpu, 0xf8b5, RECORD);
    GUEST_CALL(JsrBody(cpu, 0xf8b7, WindowNumberBlanks));
    /* Times played. */
    SetAbs(cpu, 0xf8ba, WINDOW_COLUMN, 0x19);
    SetAbs(cpu, 0xf8c0, WINDOW_DIGITS, 3);
    LdyImm(cpu, 0xf8c6, RECORD_PLAYS);
    LdaDpLongY(cpu, 0xf8c9, RECORD);
    GUEST_CALL(JsrBody(cpu, 0xf8cb, WindowNumberBlanks));
    /* The medal: how many of the course's limits the total does not exceed. */
    SetAbs(cpu, 0xf8ce, WINDOW_COLUMN, 0x13);
    LdaAbs(cpu, 0xf8d4, RECORDS_COURSE);
    AslA(cpu, 0xf8d7);
    AslA(cpu, 0xf8d8);
    Tax(cpu, 0xf8d9);
    LdyImm(cpu, 0xf8da, RECORD_TOTAL);
    StzDp(cpu, 0xf8dd, MEDAL);
    for (;;) {
        LdaLongX(cpu, 0xf8df, MEDAL_LIMITS);
        AndImm(cpu, 0xf8e3, 0xff);
        if (Beq(cpu, 0xf8e6)) break;
        CmpDpLongY(cpu, 0xf8e8, RECORD);
        if (Bcc(cpu, 0xf8ea)) break;
        IncDp(cpu, 0xf8ec, MEDAL);
        Inx(cpu, 0xf8ee);
        Bra(cpu, 0xf8ef);
    }
    LdaDp(cpu, 0xf8f1, MEDAL);
    JmpAbs(cpu, 0xf8f3);
    /* Copy the six tiles of the medal; 0 is a blank. */
    StaDp(cpu, 0xf8f6, MEDAL_AGAIN);
    AslA(cpu, 0xf8f8);
    AddDp(cpu, 0xf8f9, MEDAL_AGAIN);
    AslA(cpu, 0xf8fc);
    AslA(cpu, 0xf8fd);
    AddImm(cpu, 0xf8fe, MEDAL_TILES);
    StaDp(cpu, 0xf902, TILES);
    GUEST_CALL(JsrBody(cpu, 0xf904, WindowPlacePointer));
    LdxImm(cpu, 0xf907, 0);
    do {
        LdaLongX(cpu, 0xf90a, MEDAL_TILE_PLACES);
        Tay(cpu, 0xf90e);
        LdaDpInd(cpu, 0xf90f, TILES);
        StaDpLongY(cpu, 0xf911, MAP_PLACE);
        IncDp(cpu, 0xf913, TILES);
        IncDp(cpu, 0xf915, TILES);
        Inx(cpu, 0xf917);
        Inx(cpu, 0xf918);
        CpxImm(cpu, 0xf919, 0xc);
    } while (Bcc(cpu, 0xf91c));
    return Rts(cpu, 0xf91e);
}

/* $81:F92B: Show the record under the cursor on a score card until A or B is pressed, then
 * load the page of records again. */
static RecompReturn RecordScoreCard(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Remember the scroll of the page. */
    GUEST_CALL(JsrBody(cpu, 0xf92b, FileSoundChoose));
    LdaAbs(cpu, 0xf92e, BG_SCROLL_X);
    Pha(cpu, 0xf931);
    LdaAbs(cpu, 0xf932, BG_SCROLL_Y);
    Pha(cpu, 0xf935);
    /* Load the strokes and the total as if this course had just been played. */
    GUEST_CALL(JsrBody(cpu, 0xf936, RecordUnderCursor));
    LdyImm(cpu, 0xf939, RECORD_STROKES);
    LdxImm(cpu, 0xf93c, 0);
    do {
        LdaDpLongY(cpu, 0xf93f, RECORD);
        AndImm(cpu, 0xf941, 0xff);
        StaAbsX(cpu, 0xf944, SCORES);
        Iny(cpu, 0xf947);
        Inx(cpu, 0xf948);
        Inx(cpu, 0xf949);
        CpxImm(cpu, 0xf94a, 0x10);
    } while (Bcc(cpu, 0xf94d));
    LdyImm(cpu, 0xf94f, RECORD_TOTAL);
    LdaDpLongY(cpu, 0xf952, RECORD);
    StaAbs(cpu, 0xf954, TOTAL_SCORE);
    /* Owner of the record, for the picture on the card. */
    LdaDpLong(cpu, 0xf957, RECORD);
    AndImm(cpu, 0xf959, 0xff);
    Pha(cpu, 0xf95c);
    /* Fade out and load the screen of the score card. The page number takes the place of the
     * hole. */
    JSL_AWAY(0xf95d, AT(ScreenFadeOut));
    GUEST_CALL(JslBody(cpu, 0xf961, TasksReset));
    LdaAbs(cpu, 0xf965, RECORDS_PAGE);
    StaAbs(cpu, 0xf968, HOLE);
    AslA(cpu, 0xf96b);
    StaAbs(cpu, 0xf96c, HOLE_WORD);
    Sep(cpu, 0xf96f, 0x20);
    LdaImm(cpu, 0xf971, 0x15);
    StaLong(cpu, 0xf973, TM);
    LdaImm(cpu, 0xf977, 0);
    StaLong(cpu, 0xf979, TS);
    LdaImm(cpu, 0xf97d, 0);
    StaLong(cpu, 0xf97f, BG12NBA);
    Rep(cpu, 0xf983, 0x20);
    /* Colors, graphics and scenery of the card. */
    LdaImm(cpu, 0xf985, 3);
    GUEST_CALL(JslBody(cpu, 0xf988, DisplayLayoutLoad));
    SetAbs(cpu, 0xf98c, CARDS_LOADING, 0);
    LdaImm(cpu, 0xf992, 0);
    JSL_AWAY(0xf995, AT(PaletteLoad));
    LdaImm(cpu, 0xf999, 0x10);
    JSL_AWAY(0xf99c, AT(PaletteLoad));
    StzAbs(cpu, 0xf9a0, IS_NIGHT);
    LdaImm(cpu, 0xf9a3, 0x11);
    JSL_AWAY(0xf9a6, AT(PaletteLoad));
    LdaImm(cpu, 0xf9aa, CARD_MAP_PACKED >> 16);
    LdxImm(cpu, 0xf9ad, (uint16_t)CARD_MAP_PACKED);
    JSL_AWAY(0xf9b0, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xf9b4, CARD_MAP_LIST));
    GUEST_CALL(JslGuest(cpu, 0xf9bb, AT(KdcHleSceneryLoadA)));
    LdyImm(cpu, 0xf9bf, SCENERY_MAP);
    JSL_AWAY(0xf9c2, AT(KdcHleCourseStreamDecode));
    GUEST_CALL(QueueUpload(cpu, 0xf9c6, SCENERY_MAP_LIST));
    /* Picture of the member, the strokes of eight holes and their total. */
    Pla(cpu, 0xf9cd);
    JSL_AWAY(0xf9ce, AT(ScoreCardMemberLoad));
    LdaImm(cpu, 0xf9d2, 8);
    GUEST_CALL(JslBody(cpu, 0xf9d5, ScoreCardHolesDraw));
    GUEST_CALL(JslBody(cpu, 0xf9d9, SceneryTaskStart));
    StzAbs(cpu, 0xf9dd, BG_SCROLL_Y);
    StzAbs(cpu, 0xf9e0, BG_SCROLL_X);
    JSL_AWAY(0xf9e3, AT(ScreenFadeIn));
    for (;;) {
        /* Wait for A or B. */
        LdaAbs(cpu, 0xf9e7, PAD_BUTTONS);
        AndImm(cpu, 0xf9ea, BUTTONS_A_B);
        if (Bne(cpu, 0xf9ed)) break;
        JSL_AWAY(0xf9ef, AT(KdcFlowFrameStep));
        Bra(cpu, 0xf9f3);
    }
    /* Fade out and load the page of records again. */
    GUEST_CALL(JsrBody(cpu, 0xf9f5, FileSoundBack));
    JSL_AWAY(0xf9f8, AT(ScreenFadeOut));
    GUEST_CALL(JslBody(cpu, 0xf9fc, TasksReset));
    LdaImm(cpu, 0xfa00, 2);
    GUEST_CALL(JslBody(cpu, 0xfa03, DisplayLayoutLoad));
    Pla(cpu, 0xfa07);
    StaAbs(cpu, 0xfa08, BG2_SCROLL_Y);
    StaAbs(cpu, 0xfa0b, BG_SCROLL_Y);
    Pla(cpu, 0xfa0e);
    StaAbs(cpu, 0xfa0f, BG2_SCROLL_X);
    StaAbs(cpu, 0xfa12, BG_SCROLL_X);
    /* Display, task, colors and maps as before. */
    GUEST_CALL(JsrBody(cpu, 0xfa15, FileScreenLayers));
    GUEST_CALL(CreateTask(cpu, 0xfa18, TASK_FILE_SCREEN));
    LdaImm(cpu, 0xfa1f, 7);
    JSL_AWAY(0xfa22, AT(PaletteLoad));
    LdaImm(cpu, 0xfa26, MAPS_CLEAR);
    JSR_AWAY(0xfa29, AT(ScreenMapsUpload));
    JSR_AWAY(0xfa2c, AT(FileMenuShow));
    JSR_AWAY(0xfa2f, AT(RecordPageShow));
    JSL_AWAY(0xfa32, AT(ScreenFadeIn));
    return Rts(cpu, 0xfa36);
    }
}

/* $81:FC45: After a course that entered the records: show its page with the new record under
 * the cursor until A is pressed. Otherwise return at once. */
static RecompReturn RecordScreenAfterCourse(CpuState *cpu) {
    enum { RECORD_COUNT = 0xb8, LAST_PLACE = 0xb6, SAVED = 0xbc, SAVED_BANK = 0xbe };
    GUEST_RESUMABLE {
    /* No new record. */
    LdaAbs(cpu, 0xfc45, COURSE_NEWS);
    AndImm(cpu, 0xfc48, NEWS_RECORD);
    if (!Bne(cpu, 0xfc4b)) return Rtl(cpu, 0xfc4d);
    /* Load the screen as FileScreenLoad does, with other music, and the scenery of a course
     * behind it. */
    GUEST_CALL(JslBody(cpu, 0xfc4e, SceneReset));
    LdaImm(cpu, 0xfc52, 4);
    GUEST_CALL(JslBody(cpu, 0xfc55, DisplayLayoutLoad));
    LdaImm(cpu, 0xfc59, 3);
    JSL_AWAY(0xfc5c, AT(ReloadScenery));
    GUEST_CALL(JsrBody(cpu, 0xfc60, MemberPicturesUpload));
    GUEST_CALL(PlayMusic(cpu, 0xfc63, SONG_RECORDS));
    LdaImm(cpu, 0xfc6a, 0);
    JSL_AWAY(0xfc6d, AT(StatusGraphicsLoad));
    LdaImm(cpu, 0xfc71, WINDOW_MAPS_PACKED >> 16);
    LdxImm(cpu, 0xfc74, (uint16_t)WINDOW_MAPS_PACKED);
    LdyImm(cpu, 0xfc77, MAP_MENU);
    JSL_AWAY(0xfc7a, AT(GraphicsDecodeTo));
    LdaImm(cpu, 0xfc7e, WINDOW_BACK_MAPS_PACKED >> 16);
    LdxImm(cpu, 0xfc81, (uint16_t)WINDOW_BACK_MAPS_PACKED);
    LdyImm(cpu, 0xfc84, MAP_MENU_BACK);
    JSL_AWAY(0xfc87, AT(GraphicsDecodeTo));
    LdaImm(cpu, 0xfc8b, TEXT_TILES_PACKED >> 16);
    LdxImm(cpu, 0xfc8e, (uint16_t)TEXT_TILES_PACKED);
    LdyImm(cpu, 0xfc91, TEXT_TILES);
    JSL_AWAY(0xfc94, AT(KdcHleCourseStreamDecode));
    LdaImm(cpu, 0xfc98, MAPS_CLEAR);
    JSR_AWAY(0xfc9b, AT(ScreenMapsUpload));
    LdaImm(cpu, 0xfc9e, 7);
    JSL_AWAY(0xfca1, AT(PaletteLoad));
    SetAbs(cpu, 0xfca5, IS_NIGHT, 1);
    LdaImm(cpu, 0xfcab, 0x11);
    JSL_AWAY(0xfcae, AT(PaletteLoad));
    GUEST_CALL(JslGuest(cpu, 0xfcb2, AT(KdcHleSceneryLoadB)));
    GUEST_CALL(JslBody(cpu, 0xfcb6, SceneryTaskStart));
    GUEST_CALL(JsrBody(cpu, 0xfcba, FileScreenLayers));
    /* Every page starts at the top. */
    LdaImm(cpu, 0xfcbd, 0);
    Tax(cpu, 0xfcc0);
    do {
        StaAbsX(cpu, 0xfcc1, RECORDS_TOP);
        StaAbsX(cpu, 0xfcc4, RECORDS_CURSOR);
        Inx(cpu, 0xfcc7);
        Inx(cpu, 0xfcc8);
        CpxImm(cpu, 0xfcc9, 0x10);
    } while (Bcc(cpu, 0xfccc));
    /* One of the first two places: the page stays at the top. */
    LdaAbs(cpu, 0xfcce, COURSE);
    AndImm(cpu, 0xfcd1, LAST_PAGE);
    AslA(cpu, 0xfcd4);
    Tax(cpu, 0xfcd5);
    LdaAbs(cpu, 0xfcd6, NEW_RECORD_PLACE);
    CmpImm(cpu, 0xfcd9, 2);
    if (!Bcs(cpu, 0xfcdc)) {
        StaAbsX(cpu, 0xfcde, RECORDS_CURSOR);
        JmpAbs(cpu, 0xfce1);
    } else {
        /* Count the saved records of the course. With the five of the ROM that is the length
         * of the list. */
        LdxAbs(cpu, 0xfce4, COURSE_WORD);
        LdaLongX(cpu, 0xfce7, COURSE_RECORD_OFFSETS);
        AddImm(cpu, 0xfceb, SAVED_RECORD_BASE);
        StaDp(cpu, 0xfcef, SAVED);
        SetDp(cpu, 0xfcf1, SAVED_BANK, SAVE_MEMORY >> 16);
        LdyImm(cpu, 0xfcf6, 0);
        do {
            LdaDpLong(cpu, 0xfcf9, SAVED);
            CmpImm(cpu, 0xfcfb, NO_RECORD);
            if (Beq(cpu, 0xfcfe)) break;
            LdaDp(cpu, 0xfd00, SAVED);
            AddImm(cpu, 0xfd02, RECORD_BYTES);
            StaDp(cpu, 0xfd06, SAVED);
            Iny(cpu, 0xfd08);
            CpyImm(cpu, 0xfd09, SAVED_RECORDS);
        } while (Bcc(cpu, 0xfd0c));
        /* The last place: cursor on the fifth line. */
        Tya(cpu, 0xfd0e);
        AddImm(cpu, 0xfd0f, 5);
        StaDp(cpu, 0xfd13, RECORD_COUNT);
        DecA(cpu, 0xfd15);
        StaDp(cpu, 0xfd16, LAST_PLACE);
        CmpAbs(cpu, 0xfd18, NEW_RECORD_PLACE);
        if (!Beq(cpu, 0xfd1b)) {
            /* The one before: cursor on the fourth line. */
            DecA(cpu, 0xfd1d);
            CmpAbs(cpu, 0xfd1e, NEW_RECORD_PLACE);
            if (Beq(cpu, 0xfd21)) goto fourth_line;
            Bra(cpu, 0xfd23);
        } else {
            LdyImm(cpu, 0xfd25, LAST_LINE);
            Bra(cpu, 0xfd28);
            goto show_last_five;
        fourth_line:
            LdyImm(cpu, 0xfd2a, 3);
        show_last_five:
            /* In both cases the last five records are shown. */
            LdaAbs(cpu, 0xfd2d, COURSE);
            AndImm(cpu, 0xfd30, LAST_PAGE);
            AslA(cpu, 0xfd33);
            Tax(cpu, 0xfd34);
            Tya(cpu, 0xfd35);
            StaAbsX(cpu, 0xfd36, RECORDS_CURSOR);
            LdaDp(cpu, 0xfd39, RECORD_COUNT);
            SubImm(cpu, 0xfd3b, 5);
            StaAbsX(cpu, 0xfd3f, RECORDS_TOP);
            Bra(cpu, 0xfd42);
            goto show_page;
        }
        /* Any other place is shown on the third line. */
        LdaAbs(cpu, 0xfd44, COURSE);
        AndImm(cpu, 0xfd47, LAST_PAGE);
        AslA(cpu, 0xfd4a);
        Tax(cpu, 0xfd4b);
        SetAbsX(cpu, 0xfd4c, RECORDS_CURSOR, 2);
        LdaAbs(cpu, 0xfd52, NEW_RECORD_PLACE);
        SubImm(cpu, 0xfd55, 2);
        StaAbsX(cpu, 0xfd59, RECORDS_TOP);
    }
show_page:
    /* Show the page of the course until A is pressed. */
    LdaAbs(cpu, 0xfd5c, COURSE);
    AndImm(cpu, 0xfd5f, LAST_PAGE);
    StaAbs(cpu, 0xfd62, RECORDS_PAGE);
    StzAbs(cpu, 0xfd65, BG_SCROLL_X);
    StzAbs(cpu, 0xfd68, BG2_SCROLL_X);
    StzAbs(cpu, 0xfd6b, BG_SCROLL_Y);
    StzAbs(cpu, 0xfd6e, BG2_SCROLL_Y);
    JSR_AWAY(0xfd71, AT(RecordPageShowAfter));
    JSL_AWAY(0xfd74, AT(ScreenFadeIn));
    do {
        JSL_AWAY(0xfd78, AT(KdcFlowFrameStep));
        LdaAbs(cpu, 0xfd7c, PAD_BUTTONS);
        AndImm(cpu, 0xfd7f, BUTTON_A);
    } while (Beq(cpu, 0xfd82));
    JSL_AWAY(0xfd84, AT(ScreenFadeOut));
    return Rtl(cpu, 0xfd88);
    }
}

const KdcRoutine kdc_score_records_routines[] = {
    { 0x81f64d, 2, 0, RecordUnderCursor, NULL },
    { 0x81f659, 2, 0, RecordPointer, NULL },
    { 0x81f6b6, 0, 0, RecordScreen, RESUMES(0xf6b9, 0xf6bf, 0xf6c2, 0xf6d4, 0xf6d9, 0xf6e6, 0xf701,
        0xf704, 0xf712, 0xf71b, 0xf73a, 0xf73d, 0xf75c, 0xf75f, 0xf769) },
    { 0x81f76c, 2, 0, RecordCursorUp, RESUMES(0xf793) },
    { 0x81f798, 2, 0, RecordCursorDown, RESUMES(0xf7d9) },
    { 0x81f7e0, 0, 0, RecordPageShowAfter, NULL },
    { 0x81f7ec, 0, 0, RecordPageShow, NULL },
    { 0x81f7fc, 2, 0, RecordPageDraw, NULL },
    { 0x81f87b, 2, 0, RecordLineDraw, NULL },
    { 0x81f92b, 2, 0, RecordScoreCard, RESUMES(0xf961, 0xf999, 0xf9a0, 0xf9aa, 0xf9b4, 0xf9c6,
        0xf9d2, 0xf9e7, 0xf9f3, 0xf9fc, 0xfa26, 0xfa2c, 0xfa2f, 0xfa32, 0xfa36) },
    { 0x81fc45, 3, 0, RecordScreenAfterCourse, RESUMES(0xfc60, 0xfc71, 0xfc7e, 0xfc8b, 0xfc98,
        0xfc9e, 0xfca5, 0xfcb2, 0xfd74, 0xfd78, 0xfd7c, 0xfd88) },
};
const unsigned kdc_score_records_routine_count =
    sizeof(kdc_score_records_routines) / sizeof(kdc_score_records_routines[0]);
