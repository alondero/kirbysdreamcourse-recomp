/* Two screens of their own: the chooser of the rule lessons, $82:F5BA-$82:F902, and MAP
 * SELECT with the single hole that it plays, $82:F903-$82:FD72.
 *
 * Lessons are recorded shots. Save memory holds which of the 20 were seen and the cursor,
 * with a checksum. docs/lessons-and-map-select.md. */
#include "decomp_course_scenes.h"
#include "decomp_shot_state.h"

enum {
    TEXT_HOLDS_GAME = 0x0008, KEPT_HELD = 0x000e, KEPT_REPEAT = 0x0010, KEPT_PRESSED = 0x0012,
    PADS_HELD = 0x0067, PADS_REPEAT = 0x0069, SCROLLS = 0x0086, WINDOW_ERASE_LIST = 0x0020,
    FRAME_COUNT = 0x004e, PAD_NOW = 0x004f, LAG_HOLD = 0x00a0, DEMO = 0x00c2,
    FADE_REQUEST = 0x007f, COURSE = 0x6a5a, COURSE_WORD = 0x6a5c, HOLE = 0x6a5e, HOLE_WORD = 0x6a60,

    /* The text of a lesson: up to four windows, each with a text, a place and a duration. */
    TEXT_CURSOR = 0x69a2, TEXT_PLACES = 0x69a6, TEXT_WINDOWS = 0x69b0, TEXT_TIMES = 0x69b8,
    LESSON = 0xed5d, LESSON_COLUMN = 0xed5f, LESSON_ROW = 0xed61,
    TEXT_WANTED = 0xed63, TEXT_TIME = 0xed65, TEXT_LAST_FRAME = 0xed67,

    /* MAP SELECT. Rows: 0 set of courses, 1 course, 2 hole, 3 start. */
    ROW_TILES = 0xed69, SET_TILES = 0xed85, NUMBER_TILE = 0xed89,
    ROW = 0xed91, HAS_EXTRA_SET = 0xed93, CHOSEN_COURSE = 0xed95, CHOSEN_HOLE = 0xed97,
    CHOSEN_SET = 0xed99, SINGLE_HOLE = 0xed9b, EXTRA_UNLOCKED = 0xeab3, EXTRA_SET = 0xeab9,
    PALE = 0x2400, BRIGHT = 0x2800,

    SPRITES_HELD = 0x2882, SPIN_DELAY = 0x6b38, SHOT_TASK = 0x6b48, SHOT_HOLD = 0x697e,
    SHOT_COUNT = 0x6a64, LESSON_END = 0x6a02,

    BUTTON_B = 0x8000, BUTTON_SELECT = 0x2000, BUTTON_START = 0x1000, BUTTON_UP = 0x800,
    BUTTON_DOWN = 0x400, BUTTON_LEFT = 0x200, BUTTON_RIGHT = 0x100, BUTTON_A = 0x80,
    BUTTON_L = 0x20, BUTTON_R = 0x10,
    CONTEXT_MENU = 0x16d9, CONTEXT_MAP_SELECT = 0x16e3, CONTEXT_COURSE = 0x16cf,
    TM = 0x212c,
};

#define LESSONS_SEEN 0x701b3eu                   /* 20 bytes */
#define TILEMAP 0x7f0000u
#define SAVED_COLUMN 0x701b52u
#define SAVED_ROW 0x701b54u
#define SAVED_CHECKSUM 0x701b56u
#define LESSON_PICTURES 0x82f7c6u                /* place in the tilemap by lesson */
#define DECODE 0x80ca9cu                       /* packed data from A:X to $7F:0000 */
#define DECODE_AT 0x80ca9fu                    /* the same, to $7F:Y */
#define MENU_WINDOW 0x83b33du
#define WINDOW_ERASE 0x83b326u
#define ROW_SOURCES 0x82fb6eu
#define ROW_UPLOADS 0x82fba3u
#define SET_SOURCES 0x82fbf0u
#define SINGLE_HOLE_PLAY 0x82fbfcu
#define MAP_SELECT_LOOP 0x82f9c7u

/* The steps of a hole, as the ordinary course runs them. */
#define COURSE_BEGIN 0x80c15fu
#define COURSE_GRAPHICS 0x80c307u
#define COURSE_OBJECTS 0x80c459u
#define COURSE_READY 0x80c490u
#define HOLE_OPEN 0x82b0c1u
#define FIRST_SHOT_INTRO 0x82b271u
#define TURN_WAKE 0x80c79au
#define AIM_BEGIN 0x80c5f1u
#define AIM 0x81a619u
#define SHOT_START 0x81be7au
#define SHOT_RUN 0x82bfbcu
#define LIFE_LOST 0x82e1eeu
#define BALL_LOST 0x80f830u                      /* fell off: message */
#define BALL_RETURN 0x80f59au
#define LIFE_SPENT 0x80f85cu
#define WARP_OR_FALL 0x839589u
#define SCORE_CAMERA 0x83c8a0u
#define SCORE_MUSIC 0x83d2abu

/* Still lifted, or in another unit without a header for it. */
RecompReturn Routine_80c025(CpuState *cpu);
RecompReturn Routine_80c036(CpuState *cpu);
RecompReturn Routine_80c12c(CpuState *cpu);
RecompReturn Routine_80c2f5(CpuState *cpu);
RecompReturn Routine_80c342(CpuState *cpu);
RecompReturn Routine_80c4ff(CpuState *cpu);
RecompReturn Routine_80c611(CpuState *cpu);
RecompReturn Routine_80cabc(CpuState *cpu);
RecompReturn Routine_80f6fe(CpuState *cpu);

static RecompReturn LessonChecksum(CpuState *cpu);
static RecompReturn LessonMarkSeen(CpuState *cpu);
static RecompReturn RowTilesLoad(CpuState *cpu);
static RecompReturn NumberLoad(CpuState *cpu);
static RecompReturn RowUploadBright(CpuState *cpu);
static RecompReturn SetNameLoad(CpuState *cpu);
static RecompReturn RowUploadPale(CpuState *cpu);
static RecompReturn MapSelectLoop(CpuState *cpu);
static RecompReturn MapSelectKeys(CpuState *cpu);
static RecompReturn ShowSet(CpuState *cpu);
static RecompReturn ShowCourse(CpuState *cpu);
static RecompReturn ShowHole(CpuState *cpu);
static RecompReturn MapSelectPlay(CpuState *cpu);
static RecompReturn ShowRowPale(CpuState *cpu);
static RecompReturn RowUpload(CpuState *cpu);

/* Add up 12 words of save memory from the first at pc. */
static void SumSavedWords(CpuState *cpu, uint16_t pc) {
    LdaLong(cpu, pc, SAVED_COLUMN);
    AddLong(cpu, (uint16_t)(pc + 4), SAVED_ROW);
    for (unsigned i = 0; i < 10; ++i)            /* with the carries of the words before */
        AdcLong(cpu, (uint16_t)(pc + 9 + 4 * i), LESSONS_SEEN + 2 * i);
}

/* $82:F5BA: choose a lesson from five columns and four rows; the row below them leaves. Carry
 * set: play lesson $ED5D. */
static RecompReturn LessonSelect(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslGuest(cpu, 0xf5ba, SOUND_SILENCE));
    GUEST_CALL(JslBody(cpu, 0xf5be, 0x80, Routine_80c025));
    LdaImm(cpu, 0xf5c2, 0xd);
    GUEST_CALL(JslBody(cpu, 0xf5c5, 0x80, Routine_80cabc));
    /* Damaged or never used save memory starts empty. */
    GUEST_CALL(JslBody(cpu, 0xf5c9, 0x82, LessonChecksum));
    CmpLong(cpu, 0xf5cd, SAVED_CHECKSUM);
    if (!Beq(cpu, 0xf5d1)) {
        GUEST_CALL(JslBody(cpu, 0xf5d3, 0x82, LessonProgressClear));
    }
    StzAbs(cpu, 0xf5d7, 0x16);
    StzAbs(cpu, 0xf5da, SCROLLS);
    StzAbs(cpu, 0xf5dd, 0x8a);
    StzAbs(cpu, 0xf5e0, 0x8e);
    StzAbs(cpu, 0xf5e3, SCREEN_TOP);
    StzAbs(cpu, 0xf5e6, 0x8c);
    StzAbs(cpu, 0xf5e9, 0x90);
    StzAbs(cpu, 0xf5ec, TEXT_WANTED);
    StzAbs(cpu, 0xf5ef, TEXT_TIME);
    SetAbs(cpu, 0xf5f2, TEXT_LAST_FRAME, 0xffff);
    StzAbs(cpu, 0xf5f8, DEMO);
    LdaLong(cpu, 0xf5fb, SAVED_COLUMN);
    StaAbs(cpu, 0xf5ff, LESSON_COLUMN);
    LdaLong(cpu, 0xf602, SAVED_ROW);
    StaAbs(cpu, 0xf606, LESSON_ROW);
    GUEST_CALL(JslBody(cpu, 0xf609, 0x82, LessonChecksum));
    StaLong(cpu, 0xf60d, SAVED_CHECKSUM);
    LdaImm(cpu, 0xf611, 0x92);
    LdxImm(cpu, 0xf614, 0xea9d);
    JSL_AWAY(0xf617, DECODE);
    LdaImm(cpu, 0xf61b, 0x8e);
    LdxImm(cpu, 0xf61e, 0x8ffb);
    LdyImm(cpu, 0xf621, 0x1000);
    JSL_AWAY(0xf624, DECODE_AT);
    LdaImm(cpu, 0xf628, 0x91);
    LdxImm(cpu, 0xf62b, 0xbf95);
    LdyImm(cpu, 0xf62e, 0x3000);
    JSL_AWAY(0xf631, DECODE_AT);
    LdaImm(cpu, 0xf635, 0x92);
    LdxImm(cpu, 0xf638, 0xfc08);
    LdyImm(cpu, 0xf63b, 0x3800);
    JSL_AWAY(0xf63e, DECODE_AT);
    LdxImm(cpu, 0xf642, 0x13);
    do {
        LdaLongX(cpu, 0xf645, LESSONS_SEEN);
        AndImm(cpu, 0xf649, 0xff);
        if (!Beq(cpu, 0xf64c)) {
            Txa(cpu, 0xf64e);
            Phx(cpu, 0xf64f);
            GUEST_CALL(JsrBody(cpu, 0xf650, LessonMarkSeen));
            Plx(cpu, 0xf653);
        }
        Dex(cpu, 0xf654);
    } while (Bpl(cpu, 0xf655));
    GUEST_CALL(QueueUpload(cpu, 0xf657, 0xf751));
    LdaImm(cpu, 0xf65e, 0x100);
    LdxImm(cpu, 0xf661, 0xf43a);
    LdyImm(cpu, 0xf664, 0x400);
    Phb(cpu, 0xf667);
    Mvn(cpu, 0xf668, 0x98, 0x00);
    Plb(cpu, 0xf66b);
    SetAbs(cpu, 0xf66c, LAG_HOLD, 1);
    Sep(cpu, 0xf672, 0x20);
    LdaImm(cpu, 0xf674, 0x17);
    StaLong(cpu, 0xf676, TM);
    Rep(cpu, 0xf67a, 0x20);
    GUEST_CALL(CreateTask(cpu, 0xf67c, 0x9));
    SetAbs(cpu, 0xf683, FADE_REQUEST, 0x101);
    GUEST_CALL(PlayMusic(cpu, 0xf689, 0x94));
    GUEST_CALL(JslGuest(cpu, 0xf690, VOLUME_FULL));
    JSL_AWAY(0xf694, FADE_IN_WAIT);
    for (;;) {
        JSL_AWAY(0xf698, FRAME_STEP);
        LdaAbs(cpu, 0xf69c, PAD_PRESSED);
        AndImm(cpu, 0xf69f, BUTTON_B | BUTTON_START | BUTTON_A);
        if (Bne(cpu, 0xf6a2)) break;
        LdaAbs(cpu, 0xf6a4, PAD_PRESSED);
        AndImm(cpu, 0xf6a7, 0xf00 | BUTTON_L | BUTTON_R);
        if (!Beq(cpu, 0xf6aa)) {
            /* Left and right, or L and R, change the column; up and down the row. */
            Tax(cpu, 0xf6ac);
            AndImm(cpu, 0xf6ad, BUTTON_LEFT | BUTTON_RIGHT | BUTTON_L | BUTTON_R);
            if (!Beq(cpu, 0xf6b0)) {
                AndImm(cpu, 0xf6b2, BUTTON_RIGHT | BUTTON_R);
                if (!Beq(cpu, 0xf6b5)) {
                    LdaAbs(cpu, 0xf6b7, LESSON_COLUMN);
                    IncA(cpu, 0xf6ba);
                    CmpImm(cpu, 0xf6bb, 5);
                    if (Bcc(cpu, 0xf6be)) goto at_f6c8;
                    Bra(cpu, 0xf6c0);
                    continue;
                }
                LdaAbs(cpu, 0xf6c2, LESSON_COLUMN);
                if (Beq(cpu, 0xf6c5)) continue;
                DecA(cpu, 0xf6c7);
            at_f6c8:
                StaAbs(cpu, 0xf6c8, LESSON_COLUMN);
                GUEST_CALL(PlaySound(cpu, 0xf6cb, 0x46));
                Bra(cpu, 0xf6d2);
                continue;
            }
            Txa(cpu, 0xf6d4);
            AndImm(cpu, 0xf6d5, BUTTON_DOWN);
            if (!Beq(cpu, 0xf6d8)) {
                LdaAbs(cpu, 0xf6da, LESSON_ROW);
                IncA(cpu, 0xf6dd);
                CmpImm(cpu, 0xf6de, 5);
                if (Bcc(cpu, 0xf6e1)) goto at_f6eb;
                Bra(cpu, 0xf6e3);
                continue;
            }
            LdaAbs(cpu, 0xf6e5, LESSON_ROW);
            if (!Beq(cpu, 0xf6e8)) {
                DecA(cpu, 0xf6ea);
            at_f6eb:
                StaAbs(cpu, 0xf6eb, LESSON_ROW);
                GUEST_CALL(PlaySound(cpu, 0xf6ee, 0x46));
                Bra(cpu, 0xf6f5);
            }
        }
    }
    AndImm(cpu, 0xf6f7, BUTTON_START | BUTTON_A);
    if (Bne(cpu, 0xf6fa)) goto at_f709;
    do {
        GUEST_CALL(PlaySound(cpu, 0xf6fc, 0xb));
        JSL_AWAY(0xf703, FADE_OUT_MENU);
        Clc(cpu, 0xf707);
        return Rtl(cpu, 0xf708);
    at_f709:
        /* The last row leaves. */
        LdaAbs(cpu, 0xf709, LESSON_ROW);
        CmpImm(cpu, 0xf70c, 4);
    } while (Beq(cpu, 0xf70f));
    OraImm(cpu, 0xf711, 0x500);
    /* Lesson = 5 * row + column. It counts as seen. */
    StaLong(cpu, 0xf714, WRMPYA);
    LdaAbs(cpu, 0xf718, LESSON_COLUMN);
    AddLong(cpu, 0xf71b, RDMPYL);
    StaAbs(cpu, 0xf720, LESSON);
    Tax(cpu, 0xf723);
    Sep(cpu, 0xf724, 0x20);
    LdaImm(cpu, 0xf726, 1);
    StaLongX(cpu, 0xf728, LESSONS_SEEN);
    Rep(cpu, 0xf72c, 0x20);
    LdaAbs(cpu, 0xf72e, LESSON_COLUMN);
    StaLong(cpu, 0xf731, SAVED_COLUMN);
    LdaAbs(cpu, 0xf735, LESSON_ROW);
    StaLong(cpu, 0xf738, SAVED_ROW);
    GUEST_CALL(JslBody(cpu, 0xf73c, 0x82, LessonChecksum));
    StaLong(cpu, 0xf740, SAVED_CHECKSUM);
    GUEST_CALL(PlaySound(cpu, 0xf744, 0x35));
    JSL_AWAY(0xf74b, FADE_OUT_MENU);
    Sec(cpu, 0xf74f);
    return Rtl(cpu, 0xf750);
    }
}

/* $82:F78A: the picture of lesson A, five by four tiles, in the palette of the seen ones. */
static RecompReturn LessonMarkSeen(CpuState *cpu) {
    LdaWordTable(cpu, 0xf78a, LESSON_PICTURES);
    Tax(cpu, 0xf790);
    LdyImm(cpu, 0xf791, 4);
    do {
        LdaLongX(cpu, 0xf794, TILEMAP + 0x800);
        OraImm(cpu, 0xf798, 0x400);
        StaLongX(cpu, 0xf79b, TILEMAP + 0x800);
        LdaLongX(cpu, 0xf79f, TILEMAP + 0x840);
        OraImm(cpu, 0xf7a3, 0x400);
        StaLongX(cpu, 0xf7a6, TILEMAP + 0x840);
        LdaLongX(cpu, 0xf7aa, TILEMAP + 0x880);
        OraImm(cpu, 0xf7ae, 0x400);
        StaLongX(cpu, 0xf7b1, TILEMAP + 0x880);
        LdaLongX(cpu, 0xf7b5, TILEMAP + 0x8c0);
        OraImm(cpu, 0xf7b9, 0x400);
        StaLongX(cpu, 0xf7bc, TILEMAP + 0x8c0);
        Inx(cpu, 0xf7c0);
        Inx(cpu, 0xf7c1);
        Dey(cpu, 0xf7c2);
    } while (Bne(cpu, 0xf7c3));
    return Rts(cpu, 0xf7c5);
}

/* $82:F7EE: called in every frame of a lesson. If text is due the game stands still while its
 * windows show, each for its time. B or select skip the rest, as does start or A held for 45
 * frames. */
static RecompReturn LessonText(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xf7ee, TEXT_WANTED);
    if (!Bne(cpu, 0xf7f1)) {
        JmpAbs(cpu, 0xf7f3);
    } else {
        /* Negative: the first window is not open yet. Keep the pads that the lesson plays. */
        LdaAbs(cpu, 0xf7f6, TEXT_LAST_FRAME);
        if (Bpl(cpu, 0xf7f9)) goto at_f84c;
        LdaAbs(cpu, 0xf7fb, PADS_HELD);
        StaAbs(cpu, 0xf7fe, KEPT_HELD);
        LdaAbs(cpu, 0xf801, PADS_REPEAT);
        StaAbs(cpu, 0xf804, KEPT_REPEAT);
        LdaAbs(cpu, 0xf807, PAD_PRESSED);
        StaAbs(cpu, 0xf80a, KEPT_PRESSED);
        IncAbs(cpu, 0xf80d, TEXT_HOLDS_GAME);
        StzAbs(cpu, 0xf810, PAD_NOW);
        StzDp(cpu, 0xf813, 0xb0);
        SetDp(cpu, 0xf815, 0xb2, 0x2d);
        StzAbs(cpu, 0xf81a, TEXT_CURSOR);
        for (;;) {
            LdaAbs(cpu, 0xf81d, FRAME_COUNT);
            AndImm(cpu, 0xf820, 0xff);
            IncA(cpu, 0xf823);
            StaAbs(cpu, 0xf824, TEXT_LAST_FRAME);
        at_f827:
            /* The next window. */
            LdxAbs(cpu, 0xf827, TEXT_CURSOR);
            LdyAbsX(cpu, 0xf82a, TEXT_PLACES);
            if (Bmi(cpu, 0xf82d)) goto at_f889;
            LdaAbsX(cpu, 0xf82f, TEXT_TIMES);
            StaAbs(cpu, 0xf832, TEXT_TIME);
            LdaAbsX(cpu, 0xf835, TEXT_WINDOWS);
            Tyx(cpu, 0xf838);
            LdyImm(cpu, 0xf839, 0x12);
            JSL_AWAY(0xf83c, MENU_WINDOW);
            IncAbs(cpu, 0xf840, TEXT_CURSOR);
            IncAbs(cpu, 0xf843, TEXT_CURSOR);
            SetAbs(cpu, 0xf846, WINDOW_ERASE_LIST, 0x8386);
        at_f84c:
            /* The player's own pad. */
            LdaAbs(cpu, 0xf84c, PAD_NOW);
            Tax(cpu, 0xf84f);
            AndImm(cpu, 0xf850, BUTTON_B | BUTTON_SELECT);
            if (Bne(cpu, 0xf853)) goto at_f889;
            Txa(cpu, 0xf855);
            AndImm(cpu, 0xf856, BUTTON_B | BUTTON_START | BUTTON_A);
            if (!Bne(cpu, 0xf859)) {
                StzDp(cpu, 0xf85b, 0xb0);
                SetDp(cpu, 0xf85d, 0xb2, 0x2d);
                Bra(cpu, 0xf862);
                break;
            }
            LdaDp(cpu, 0xf864, 0xb0);
            if (Bne(cpu, 0xf866)) break;
            IncDp(cpu, 0xf868, 0xb0);
            Bra(cpu, 0xf86a);
        }
        /* Once per frame. */
        LdaAbs(cpu, 0xf86c, FRAME_COUNT);
        AndImm(cpu, 0xf86f, 0xff);
        CmpAbs(cpu, 0xf872, TEXT_LAST_FRAME);
        if (Beq(cpu, 0xf875)) goto at_f84c;
        StaAbs(cpu, 0xf877, TEXT_LAST_FRAME);
        LdaDp(cpu, 0xf87a, 0xb0);
        if (!Beq(cpu, 0xf87c)) {
            DecDp(cpu, 0xf87e, 0xb2);
            if (Beq(cpu, 0xf880)) goto at_f889;
        }
        DecAbs(cpu, 0xf882, TEXT_TIME);
        if (Bpl(cpu, 0xf885)) goto at_f84c;
        Bra(cpu, 0xf887);
        goto at_f827;
    at_f889:
        /* Done: the lesson goes on where it stopped. */
        GUEST_CALL(JslGuest(cpu, 0xf889, WINDOW_ERASE));
        SetAbs(cpu, 0xf88d, TEXT_LAST_FRAME, 0xffff);
        StzAbs(cpu, 0xf893, TEXT_TIME);
        StzAbs(cpu, 0xf896, TEXT_WANTED);
        StzAbs(cpu, 0xf899, TEXT_HOLDS_GAME);
        LdaAbs(cpu, 0xf89c, KEPT_HELD);
        StaAbs(cpu, 0xf89f, PADS_HELD);
        LdaAbs(cpu, 0xf8a2, KEPT_REPEAT);
        StaAbs(cpu, 0xf8a5, PADS_REPEAT);
        LdaAbs(cpu, 0xf8a8, KEPT_PRESSED);
        StaAbs(cpu, 0xf8ab, PAD_PRESSED);
    }
    return Rtl(cpu, 0xf8ae);
    }
}

/* $82:F8AF: A = sum of cursor and marks. */
static RecompReturn LessonChecksum(CpuState *cpu) {
    SumSavedWords(cpu, 0xf8af);
    EorImm(cpu, 0xf8e0, 0xeefe);
    return Rtl(cpu, 0xf8e3);
}

/* $82:F8E4: no lesson seen yet. */
RecompReturn LessonProgressClear(CpuState *cpu) {
    LdaImm(cpu, 0xf8e4, 0);
    StaLong(cpu, 0xf8e7, SAVED_COLUMN);
    StaLong(cpu, 0xf8eb, SAVED_ROW);
    LdxImm(cpu, 0xf8ef, 0x12);
    do {
        StaLongX(cpu, 0xf8f2, LESSONS_SEEN);
        Dex(cpu, 0xf8f6);
        Dex(cpu, 0xf8f7);
    } while (Bpl(cpu, 0xf8f8));
    GUEST_CALL(JslBody(cpu, 0xf8fa, 0x82, LessonChecksum));
    StaLong(cpu, 0xf8fe, SAVED_CHECKSUM);
    return Rtl(cpu, 0xf902);
}

/* $82:F903: draw the screen and keep the last choice. */
static RecompReturn MapSelect(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xf903, 0x11);
    GUEST_CALL(JslBody(cpu, 0xf906, 0x80, Routine_80cabc));
    GUEST_CALL(JslBody(cpu, 0xf90a, 0x80, Routine_80c025));
    GUEST_CALL(JslGuest(cpu, 0xf90e, SOUND_SILENCE));
    GUEST_CALL(JslGuest(cpu, 0xf912, VOLUME_FULL));
    LdaImm(cpu, 0xf916, 0x92);
    LdxImm(cpu, 0xf919, 0xc1f2);
    LdyImm(cpu, 0xf91c, 0x1000);
    JSL_AWAY(0xf91f, DECODE_AT);
    LdaImm(cpu, 0xf923, 0x94);
    LdxImm(cpu, 0xf926, 0xa326);
    JSL_AWAY(0xf929, DECODE);
    GUEST_CALL(QueueUpload(cpu, 0xf92d, 0xfb35));
    LdaImm(cpu, 0xf934, 0x1f);
    JSL_AWAY(0xf937, PALETTE_LOAD);
    Sep(cpu, 0xf93b, 0x20);
    LdaImm(cpu, 0xf93d, 4);
    StaLong(cpu, 0xf93f, TM);
    Rep(cpu, 0xf943, 0x20);
    LdaAbs(cpu, 0xf945, EXTRA_SET);
    StaAbs(cpu, 0xf948, CHOSEN_SET);
    LdaAbs(cpu, 0xf94b, COURSE);
    StaAbs(cpu, 0xf94e, CHOSEN_COURSE);
    LdaAbs(cpu, 0xf951, HOLE);
    StaAbs(cpu, 0xf954, CHOSEN_HOLE);
    LdaImm(cpu, 0xf957, 0);
    LdxAbs(cpu, 0xf95a, EXTRA_UNLOCKED);
    if (!Beq(cpu, 0xf95d)) IncA(cpu, 0xf95f);
    StaAbs(cpu, 0xf960, HAS_EXTRA_SET);
    /* Course in its set. */
    LdaAbs(cpu, 0xf963, CHOSEN_COURSE);
    AndImm(cpu, 0xf966, 7);
    StaAbs(cpu, 0xf969, CHOSEN_COURSE);
    IncAbs(cpu, 0xf96c, SINGLE_HOLE);
    SetDp(cpu, 0xf96f, 0x42, 1);
    GUEST_CALL(JsrBody(cpu, 0xf974, RowTilesLoad));
    LdaAbs(cpu, 0xf977, CHOSEN_COURSE);
    IncA(cpu, 0xf97a);
    GUEST_CALL(JsrBody(cpu, 0xf97b, NumberLoad));
    GUEST_CALL(JsrBody(cpu, 0xf97e, RowUploadBright));
    SetDp(cpu, 0xf981, 0x42, 2);
    GUEST_CALL(JsrBody(cpu, 0xf986, RowTilesLoad));
    LdaAbs(cpu, 0xf989, CHOSEN_HOLE);
    IncA(cpu, 0xf98c);
    GUEST_CALL(JsrBody(cpu, 0xf98d, NumberLoad));
    GUEST_CALL(JsrBody(cpu, 0xf990, RowUploadBright));
    SetDp(cpu, 0xf993, 0x42, 3);
    GUEST_CALL(JsrBody(cpu, 0xf998, RowTilesLoad));
    GUEST_CALL(JsrBody(cpu, 0xf99b, RowUploadBright));
    StzAbs(cpu, 0xf99e, ROW);
    SetDp(cpu, 0xf9a1, 0x42, 0);
    GUEST_CALL(JsrBody(cpu, 0xf9a6, RowTilesLoad));
    GUEST_CALL(JsrBody(cpu, 0xf9a9, SetNameLoad));
    GUEST_CALL(JsrBody(cpu, 0xf9ac, RowUploadPale));
    GUEST_CALL(CreateTask(cpu, 0xf9af, 0x7));
    SetAbs(cpu, 0xf9b6, FADE_REQUEST, 0x101);
    GUEST_CALL(PlayMusic(cpu, 0xf9bc, 0x83));
    JSL_AWAY(0xf9c3, FADE_IN);
    return MapSelectLoop(cpu);
    }
}

/* $82:F9C7: each frame the row with the cursor handles the pad. */
static RecompReturn MapSelectLoop(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xf9c7, FRAME_STEP);
    LdaAbs(cpu, 0xf9cb, ROW);
    CmpImm(cpu, 0xf9ce, 4);
    while (Bcs(cpu, 0xf9d1)) {}
    AslA(cpu, 0xf9d3);
    Tax(cpu, 0xf9d4);
    return JmpTableAway(cpu, 0xf9d5, 0xf9d8);
    }
}

/* $82:F9E0: left and right: ordinary or extra courses, if these are unlocked. */
static RecompReturn RowSet(CpuState *cpu) {
    LdaAbs(cpu, 0xf9e0, PAD_PRESSED);
    AndImm(cpu, 0xf9e3, BUTTON_LEFT | BUTTON_RIGHT);
    if (!Bne(cpu, 0xf9e6)) {
        JmpAbs(cpu, 0xf9e8);
        return MapSelectKeys(cpu);
    }
    AndImm(cpu, 0xf9eb, BUTTON_LEFT);
    if (!Beq(cpu, 0xf9ee)) {
        LdaAbs(cpu, 0xf9f0, CHOSEN_SET);
        if (Beq(cpu, 0xf9f3)) return MapSelectLoop(cpu);
        DecA(cpu, 0xf9f5);
        Bra(cpu, 0xf9f6);
    } else {
        LdaAbs(cpu, 0xf9f8, HAS_EXTRA_SET);
        if (Beq(cpu, 0xf9fb)) return MapSelectLoop(cpu);
        CmpAbs(cpu, 0xf9fd, CHOSEN_SET);
        if (Beq(cpu, 0xfa00)) return MapSelectLoop(cpu);
    }
    StaAbs(cpu, 0xfa02, CHOSEN_SET);
    GUEST_CALL(PlaySound(cpu, 0xfa05, 0x53));
    JmpAbs(cpu, 0xfa0c);
    return ShowSet(cpu);
}

/* $82:FA0F: left and right: course 1 to 8. */
static RecompReturn RowCourse(CpuState *cpu) {
    LdaAbs(cpu, 0xfa0f, PAD_PRESSED);
    AndImm(cpu, 0xfa12, BUTTON_LEFT | BUTTON_RIGHT);
    if (!Bne(cpu, 0xfa15)) {
        JmpAbs(cpu, 0xfa17);
        return MapSelectKeys(cpu);
    }
    AndImm(cpu, 0xfa1a, BUTTON_LEFT);
    if (!Beq(cpu, 0xfa1d)) {
        LdaAbs(cpu, 0xfa1f, CHOSEN_COURSE);
        DecA(cpu, 0xfa22);
        if (Bpl(cpu, 0xfa23)) goto at_fa34;
        JmpAbs(cpu, 0xfa25);
        return MapSelectLoop(cpu);
    }
    LdaAbs(cpu, 0xfa28, CHOSEN_COURSE);
    IncA(cpu, 0xfa2b);
    CmpImm(cpu, 0xfa2c, 8);
    if (!Bcc(cpu, 0xfa2f)) {
        JmpAbs(cpu, 0xfa31);
        return MapSelectLoop(cpu);
    }
at_fa34:
    StaAbs(cpu, 0xfa34, CHOSEN_COURSE);
    GUEST_CALL(PlaySound(cpu, 0xfa37, 0x53));
    JmpAbs(cpu, 0xfa3e);
    return ShowCourse(cpu);
}

/* $82:FA41: left and right: hole 1 to 8. */
static RecompReturn RowHole(CpuState *cpu) {
    LdaAbs(cpu, 0xfa41, PAD_PRESSED);
    AndImm(cpu, 0xfa44, BUTTON_LEFT | BUTTON_RIGHT);
    if (!Bne(cpu, 0xfa47)) {
        JmpAbs(cpu, 0xfa49);
        return MapSelectKeys(cpu);
    }
    AndImm(cpu, 0xfa4c, BUTTON_LEFT);
    if (!Beq(cpu, 0xfa4f)) {
        LdaAbs(cpu, 0xfa51, CHOSEN_HOLE);
        DecA(cpu, 0xfa54);
        if (Bpl(cpu, 0xfa55)) goto at_fa66;
        JmpAbs(cpu, 0xfa57);
        return MapSelectLoop(cpu);
    }
    LdaAbs(cpu, 0xfa5a, CHOSEN_HOLE);
    IncA(cpu, 0xfa5d);
    CmpImm(cpu, 0xfa5e, 8);
    if (!Bcc(cpu, 0xfa61)) {
        JmpAbs(cpu, 0xfa63);
        return MapSelectLoop(cpu);
    }
at_fa66:
    StaAbs(cpu, 0xfa66, CHOSEN_HOLE);
    GUEST_CALL(PlaySound(cpu, 0xfa69, 0x53));
    JmpAbs(cpu, 0xfa70);
    return ShowHole(cpu);
}

/* $82:FA73: A starts, too. */
static RecompReturn RowStart(CpuState *cpu) {
    LdaAbs(cpu, 0xfa73, PAD_PRESSED);
    AndImm(cpu, 0xfa76, BUTTON_A);
    if (Beq(cpu, 0xfa79)) return MapSelectKeys(cpu);
    JmpAbs(cpu, 0xfa7b);
    return MapSelectPlay(cpu);
}

/* $82:FA7E: start plays, B goes back to the menu, up and down move the cursor. */
static RecompReturn MapSelectKeys(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xfa7e, PAD_PRESSED);
    AndImm(cpu, 0xfa81, BUTTON_B | BUTTON_START | BUTTON_UP | BUTTON_DOWN);
    if (!Bne(cpu, 0xfa84)) {
        JmpAbs(cpu, 0xfa86);
        return MapSelectLoop(cpu);
    }
    Tax(cpu, 0xfa89);
    AndImm(cpu, 0xfa8a, BUTTON_START);
    if (Bne(cpu, 0xfa8d)) return MapSelectPlay(cpu);
    Txa(cpu, 0xfa8f);
    AndImm(cpu, 0xfa90, BUTTON_B);
    if (!Bne(cpu, 0xfa93)) {
        Txa(cpu, 0xfa95);
        AndImm(cpu, 0xfa96, BUTTON_UP);
        if (!Beq(cpu, 0xfa99)) {
            LdaAbs(cpu, 0xfa9b, ROW);
            DecA(cpu, 0xfa9e);
            if (Bpl(cpu, 0xfa9f)) goto at_fab0;
            JmpAbs(cpu, 0xfaa1);
            return MapSelectLoop(cpu);
        }
        LdaAbs(cpu, 0xfaa4, ROW);
        IncA(cpu, 0xfaa7);
        CmpImm(cpu, 0xfaa8, 4);
        if (!Bcc(cpu, 0xfaab)) {
            JmpAbs(cpu, 0xfaad);
            return MapSelectLoop(cpu);
        }
    at_fab0:
        Pha(cpu, 0xfab0);
        LdaAbs(cpu, 0xfab1, ROW);
        GUEST_CALL(JsrBody(cpu, 0xfab4, RowUploadBright));
        GUEST_CALL(PlaySound(cpu, 0xfab7, 0x53));
        JSL_AWAY(0xfabe, FRAME_STEP);
        Pla(cpu, 0xfac2);
        StaAbs(cpu, 0xfac3, ROW);
        StaDp(cpu, 0xfac6, 0x42);
        GUEST_CALL(JsrBody(cpu, 0xfac8, RowTilesLoad));
        LdaAbs(cpu, 0xfacb, ROW);
        CmpImm(cpu, 0xface, 4);
        while (Bcs(cpu, 0xfad1)) {}
        AslA(cpu, 0xfad3);
        Tax(cpu, 0xfad4);
        return JmpTableAway(cpu, 0xfad5, 0xfad8);
    }
    GUEST_CALL(PlaySound(cpu, 0xfafb, 0xb));
    JSL_AWAY(0xfb02, FADE_OUT_MENU);
    LdaImm(cpu, 0xfb06, CONTEXT_MENU);
    Tax(cpu, 0xfb09);
    JmpLong(cpu, 0xfb0a, 0x80);
    return JumpAway(cpu, LONG_JUMP);
    }
}

/* $82:FAE0: the name of the set. */
static RecompReturn ShowSet(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xfae0, SetNameLoad));
    Bra(cpu, 0xfae3);
    return ShowRowPale(cpu);
}

/* $82:FAE5: the number of the course. */
static RecompReturn ShowCourse(CpuState *cpu) {
    LdaAbs(cpu, 0xfae5, CHOSEN_COURSE);
    IncA(cpu, 0xfae8);
    GUEST_CALL(JsrBody(cpu, 0xfae9, NumberLoad));
    Bra(cpu, 0xfaec);
    return ShowRowPale(cpu);
}

/* $82:FAEE: the number of the hole. */
static RecompReturn ShowHole(CpuState *cpu) {
    LdaAbs(cpu, 0xfaee, CHOSEN_HOLE);
    IncA(cpu, 0xfaf1);
    GUEST_CALL(JsrBody(cpu, 0xfaf2, NumberLoad));
    return ShowRowPale(cpu);
}

/* $82:FAF5: and go on. */
static RecompReturn ShowRowPale(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xfaf5, RowUploadPale));
    JmpAbs(cpu, 0xfaf8);
    return MapSelectLoop(cpu);
}

/* $82:FB0E: play the hole, then show this screen again. A long jump to the saved context, for
 * a player who gives up, arrives here too. */
static RecompReturn MapSelectPlay(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(PlaySound(cpu, 0xfb0e, 0x35));
    LdaImm(cpu, 0xfb15, CONTEXT_MAP_SELECT);
    /* Zero: the context was saved. Otherwise the game came back here. */
    Tax(cpu, 0xfb18);
    GUEST_CALL(JslGuest(cpu, 0xfb19, CONTEXT_SAVE));
    if (!Beq(cpu, 0xfb1d)) {
        JSL_AWAY(0xfb1f, FADE_OUT);
        JmpAbs(cpu, 0xfb23);
        return MapSelect(cpu);
    }
    JSL_AWAY(0xfb26, FADE_OUT_MENU);
    JSL_AWAY(0xfb2a, SINGLE_HOLE_PLAY);
    JSL_AWAY(0xfb2e, FADE_OUT_MENU);
    JmpAbs(cpu, 0xfb32);
    return MapSelect(cpu);
    }
}

/* $82:FB4E: tiles of row $42. */
static RecompReturn RowTilesLoad(CpuState *cpu) {
    LdaDp(cpu, 0xfb4e, 0x42);
    LdaWordTable(cpu, 0xfb50, ROW_SOURCES);
    Tax(cpu, 0xfb56);
    LdyImm(cpu, 0xfb57, 0);
    LdaImm(cpu, 0xfb5a, 0x10);
    do {
        Pha(cpu, 0xfb5d);
        LdaLongX(cpu, 0xfb5e, TILEMAP);
        StaAbsY(cpu, 0xfb62, ROW_TILES);
        Inx(cpu, 0xfb65);
        Inx(cpu, 0xfb66);
        Iny(cpu, 0xfb67);
        Iny(cpu, 0xfb68);
        Pla(cpu, 0xfb69);
        DecA(cpu, 0xfb6a);
    } while (Bne(cpu, 0xfb6b));
    return Rts(cpu, 0xfb6d);
}

/* $82:FB76: the row with the cursor. */
static RecompReturn RowUploadPale(CpuState *cpu) {
    LdaImm(cpu, 0xfb76, PALE);
    Bra(cpu, 0xfb79);
    return RowUpload(cpu);
}

/* $82:FB7B: a row without the cursor. */
static RecompReturn RowUploadBright(CpuState *cpu) {
    LdaImm(cpu, 0xfb7b, BRIGHT);
    return RowUpload(cpu);
}

/* $82:FB7E: A = palette bits. */
static RecompReturn RowUpload(CpuState *cpu) {
    StaDp(cpu, 0xfb7e, 0x40);
    LdxImm(cpu, 0xfb80, 0);
    LdyImm(cpu, 0xfb83, 0x14);
    do {
        LdaAbsX(cpu, 0xfb86, ROW_TILES);
        AndImm(cpu, 0xfb89, 0x1ff);
        OraDp(cpu, 0xfb8c, 0x40);
        StaAbsX(cpu, 0xfb8e, ROW_TILES);
        Inx(cpu, 0xfb91);
        Inx(cpu, 0xfb92);
        Dey(cpu, 0xfb93);
    } while (Bne(cpu, 0xfb94));
    LdaDp(cpu, 0xfb96, 0x42);
    LdaWordTable(cpu, 0xfb98, ROW_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xfb9e, UPLOAD_LIST));
    return Rts(cpu, 0xfba2);
}

/* $82:FBCF: six tiles: the name of the set. */
static RecompReturn SetNameLoad(CpuState *cpu) {
    LdaAbs(cpu, 0xfbcf, CHOSEN_SET);
    LdaWordTable(cpu, 0xfbd2, SET_SOURCES);
    Tax(cpu, 0xfbd8);
    LdyImm(cpu, 0xfbd9, 0);
    LdaImm(cpu, 0xfbdc, 6);
    do {
        Pha(cpu, 0xfbdf);
        LdaLongX(cpu, 0xfbe0, TILEMAP);
        StaAbsY(cpu, 0xfbe4, SET_TILES);
        Inx(cpu, 0xfbe7);
        Inx(cpu, 0xfbe8);
        Iny(cpu, 0xfbe9);
        Iny(cpu, 0xfbea);
        Pla(cpu, 0xfbeb);
        DecA(cpu, 0xfbec);
    } while (Bne(cpu, 0xfbed));
    return Rts(cpu, 0xfbef);
}

/* $82:FBF4: the digit A. */
static RecompReturn NumberLoad(CpuState *cpu) {
    AddImm(cpu, 0xfbf4, 0x10);
    StaAbs(cpu, 0xfbf8, NUMBER_TILE);
    return Rts(cpu, 0xfbfb);
}

/* $82:FBFC: one hole for one player, from the course's setup to the cup or the last life. It
 * repeats the main loop at $80:F278 without turns and scores. */
static RecompReturn SingleHolePlay(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xfbfc, CONTEXT_COURSE);
    Tax(cpu, 0xfbff);
    GUEST_CALL(JslGuest(cpu, 0xfc00, CONTEXT_SAVE));
    if (!Beq(cpu, 0xfc04)) {
        JSL_AWAY(0xfc06, FADE_OUT);
    }
    StzAbs(cpu, 0xfc0a, TWO_PLAYERS);
    StzAbs(cpu, 0xfc0d, 0x6a58);
    GUEST_CALL(JslBody(cpu, 0xfc10, 0x80, Routine_80c036));
    LdaAbs(cpu, 0xfc14, CHOSEN_SET);
    /* Courses 8 to 15 are the extra set. */
    StaAbs(cpu, 0xfc17, EXTRA_SET);
    AslA(cpu, 0xfc1a);
    AslA(cpu, 0xfc1b);
    AslA(cpu, 0xfc1c);
    AddAbs(cpu, 0xfc1d, CHOSEN_COURSE);
    StaAbs(cpu, 0xfc21, COURSE);
    AslA(cpu, 0xfc24);
    StaAbs(cpu, 0xfc25, COURSE_WORD);
    LdaAbs(cpu, 0xfc28, CHOSEN_HOLE);
    StaAbs(cpu, 0xfc2b, HOLE);
    AslA(cpu, 0xfc2e);
    StaAbs(cpu, 0xfc2f, HOLE_WORD);
    LdaImm(cpu, 0xfc32, 1);
    GUEST_CALL(JslBody(cpu, 0xfc35, 0x80, Routine_80f6fe));
    GUEST_CALL(JslBody(cpu, 0xfc39, 0x80, Routine_80c12c));
    JSL_AWAY(0xfc3d, COURSE_BEGIN);
    GUEST_CALL(JslBody(cpu, 0xfc41, 0x80, Routine_80c2f5));
    JSL_AWAY(0xfc45, COURSE_GRAPHICS);
    GUEST_CALL(JslBody(cpu, 0xfc49, 0x80, Routine_80c342));
    JSL_AWAY(0xfc4d, COURSE_OBJECTS);
    JSL_AWAY(0xfc51, COURSE_READY);
    for (;;) {
        JSL_AWAY(0xfc55, HOLE_OPEN);
        JSL_AWAY(0xfc59, FRAME_WAIT_LONG);
        /* The ball starts off the course only after a fall. */
        LdaAbs(cpu, 0xfc5d, PLAYER_FELL_OUT);
        AndImm(cpu, 0xfc60, 1);
        if (!Beq(cpu, 0xfc63)) {
            LdaImm(cpu, 0xfc65, 0);
            JSL_AWAY(0xfc68, WARP_OR_FALL);
            LdaAbs(cpu, 0xfc6c, SINKING);
            if (!Beq(cpu, 0xfc6f)) {
                JmpAbs(cpu, 0xfc71);
                goto at_fd3f;
            }
        }
        JSL_AWAY(0xfc74, FIRST_SHOT_INTRO);
        StzAbs(cpu, 0xfc78, SPRITES_HELD);
        JSL_AWAY(0xfc7b, TURN_WAKE);
        GUEST_CALL(JslBody(cpu, 0xfc7f, 0x80, Routine_80c4ff));
        StzAbs(cpu, 0xfc83, SPIN_DELAY);
        for (;;) {
            /* Sprites that still move in. */
            LdaAbs(cpu, 0xfc86, SHOT_HOLD);
            if (Beq(cpu, 0xfc89)) break;
            JSL_AWAY(0xfc8b, FRAME_WAIT);
            Bra(cpu, 0xfc8f);
        }
        do {
            JSL_AWAY(0xfc91, AIM_BEGIN);
            JSL_AWAY(0xfc95, AIM);
            LdaImm(cpu, 0xfc99, 2);
            JSL_AWAY(0xfc9c, WAIT_FRAMES);
            GUEST_CALL(JslGuest(cpu, 0xfca0, SHOT_START));
            do {
                JSL_AWAY(0xfca4, FRAME_WAIT);
                LdyAbs(cpu, 0xfca8, SHOT_TASK);
                /* The task of the shot: 0 waiting, 1 shot, negative cancelled. */
                LdaAbsY(cpu, 0xfcab, TASK_WORD_B);
            } while (Beq(cpu, 0xfcae));
        } while (Bmi(cpu, 0xfcb0));
        LdaAbs(cpu, 0xfcb2, LOFT);
        StaAbs(cpu, 0xfcb5, PLAYER_LOFT);
        LdaAbs(cpu, 0xfcb8, AIM_ANGLE);
        StaAbs(cpu, 0xfcbb, PLAYER_AIM);
        LdaAbs(cpu, 0xfcbe, CHOSEN_SPIN_SIDE);
        StaAbs(cpu, 0xfcc1, PLAYER_SPIN_SIDE);
        LdaAbs(cpu, 0xfcc4, CHOSEN_SPIN_AHEAD);
        StaAbs(cpu, 0xfcc7, PLAYER_SPIN_AHEAD);
        GUEST_CALL(JslBody(cpu, 0xfcca, 0x82, ReturnPointsSave));
        GUEST_CALL(JslBody(cpu, 0xfcce, 0x80, Routine_80c611));
        JSL_AWAY(0xfcd2, SHOT_RUN);
        StzAbs(cpu, 0xfcd6, SHOT_STARTED);
        IncAbs(cpu, 0xfcd9, SHOT_COUNT);
        StzAbs(cpu, 0xfcdc, PLAYER_IN_VENT);
        /* Not in the cup. */
        LdaAbs(cpu, 0xfcdf, PLAYER_SINKING);
        if (!Bne(cpu, 0xfce2)) {
            LdaAbs(cpu, 0xfce4, PLAYER_FELL_OUT);
            AndImm(cpu, 0xfce7, 1);
            if (Beq(cpu, 0xfcea)) goto at_fd04;
            /* It fell off: the last life ends the hole. */
            LdaAbs(cpu, 0xfcec, LIVES);
            if (!Bne(cpu, 0xfcef)) {
                JmpAbs(cpu, 0xfcf1);
                break;
            }
            JSL_AWAY(0xfcf4, BALL_LOST);
            LdxImm(cpu, 0xfcf8, 0);
            JSL_AWAY(0xfcfb, BALL_RETURN);
            Bra(cpu, 0xfcff);
        } else {
            JmpAbs(cpu, 0xfd01);
            goto at_fd3f;
        at_fd04:
            LdaImm(cpu, 0xfd04, 0x1e);
            JSL_AWAY(0xfd07, WAIT_FRAMES);
            SetAbs(cpu, 0xfd0b, PLAYER_LOFT, 0xffff);
            /* No energy left. */
            LdaAbs(cpu, 0xfd11, PLAYER_ENERGY);
            if (!Bne(cpu, 0xfd14)) {
                JSL_AWAY(0xfd16, LIFE_LOST);
                LdaAbs(cpu, 0xfd1a, LIVES);
                if (Beq(cpu, 0xfd1d)) break;
                JSL_AWAY(0xfd1f, LIFE_SPENT);
                StzAbs(cpu, 0xfd23, PLAYER_ABILITY);
            }
        }
        IncAbs(cpu, 0xfd26, PLAYER_MISSES);
        StzAbs(cpu, 0xfd29, SHOT_STARTED);
        JSL_AWAY(0xfd2c, FRAME_STEP);
        JmpAbs(cpu, 0xfd30);
    }
    /* Lost. */
    IncAbs(cpu, 0xfd33, PLAYER_MISSES);
    JSL_AWAY(0xfd36, FADE_OUT);
    GUEST_CALL(JslGuest(cpu, 0xfd3a, SOUND_SILENCE));
    return Rtl(cpu, 0xfd3e);
at_fd3f:
    /* In the cup. */
    IncAbs(cpu, 0xfd3f, PLAYER_MISSES);
    LdaImm(cpu, 0xfd42, 3);
    JSL_AWAY(0xfd45, PALETTE_LOAD);
    JSL_AWAY(0xfd49, SCORE_CAMERA);
    LdaImm(cpu, 0xfd4d, 0x1e);
    JSL_AWAY(0xfd50, WAIT_FRAMES);
    StzAbs(cpu, 0xfd54, LESSON_END);
    JSL_AWAY(0xfd57, SCORE_MUSIC);
    JSL_AWAY(0xfd5b, STATUS_BAR_TEXT);
    GUEST_CALL(JslGuest(cpu, 0xfd5f, STATUS_SHOW));
    GUEST_CALL(JslGuest(cpu, 0xfd63, VOLUME_FULL));
    LdaImm(cpu, 0xfd67, 0x78);
    JSL_AWAY(0xfd6a, WAIT_FRAMES);
    JSL_AWAY(0xfd6e, FADE_OUT);
    return Rtl(cpu, 0xfd72);
    }
}

const KdcRoutine kdc_map_select_routines[] = {
    { 0x82f5ba, 3, 0, LessonSelect, RESUMES(0xf61b, 0xf628, 0xf635, 0xf642, 0xf698, 0xf69c,
        0xf707, 0xf74f) },
    { 0x82f78a, 2, 0, LessonMarkSeen, NULL },
    { 0x82f7ee, 3, 0, LessonText, RESUMES(0xf840) },
    { 0x82f8af, 3, 0, LessonChecksum, NULL },
    { 0x82f8e4, 3, 0, LessonProgressClear, NULL },
    { 0x82f903, 3, 0, MapSelect, RESUMES(0xf923, 0xf92d, 0xf93b) },
    { 0x82f9c7, 3, 0, MapSelectLoop, RESUMES(0xf9cb) },
    { 0x82f9e0, 3, 0, RowSet, NULL },
    { 0x82fa0f, 3, 0, RowCourse, NULL },
    { 0x82fa41, 3, 0, RowHole, NULL },
    { 0x82fa73, 3, 0, RowStart, NULL },
    { 0x82fa7e, 3, 0, MapSelectKeys, RESUMES(0xfac2, 0xfb06) },
    { 0x82fae0, 3, 0, ShowSet, NULL },
    { 0x82fae5, 3, 0, ShowCourse, NULL },
    { 0x82faee, 3, 0, ShowHole, NULL },
    { 0x82faf5, 3, 0, ShowRowPale, NULL },
    { 0x82fb0e, 3, 0, MapSelectPlay, RESUMES(0xfb23, 0xfb2a, 0xfb2e, 0xfb32) },
    { 0x82fb4e, 2, 0, RowTilesLoad, NULL },
    { 0x82fb76, 2, 0, RowUploadPale, NULL },
    { 0x82fb7b, 2, 0, RowUploadBright, NULL },
    { 0x82fb7e, 2, 0, RowUpload, NULL },
    { 0x82fbcf, 2, 0, SetNameLoad, NULL },
    { 0x82fbf4, 2, 0, NumberLoad, NULL },
    { 0x82fbfc, 3, 0, SingleHolePlay, RESUMES(0xfc0a, 0xfc41, 0xfc49, 0xfc51, 0xfc55, 0xfc59,
        0xfc5d, 0xfc6c, 0xfc78, 0xfc7f, 0xfc8f, 0xfc95, 0xfc99, 0xfca0, 0xfca8, 0xfcd6, 0xfcf8,
        0xfcff, 0xfd0b, 0xfd1a, 0xfd23, 0xfd30, 0xfd3a, 0xfd49, 0xfd4d, 0xfd54, 0xfd5b, 0xfd5f,
        0xfd6e, 0xfd72) },
};
const unsigned kdc_map_select_routine_count =
    sizeof(kdc_map_select_routines) / sizeof(kdc_map_select_routines[0]);
