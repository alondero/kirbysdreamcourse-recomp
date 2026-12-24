/* The score card and its digits, $83:C8DD-$83:D2AA and $83:D3ED-$83:D4F5.
 *
 * The card appears in four ways: at once with all holes so far (on pause and from the
 * records screen), after each hole with the new score popping up (ScoreCardAfterHole), and
 * after the course sliding in while the holes appear one by one (ScoreCardAfterCourse).
 * Every number is a task of its own (ScoreNumberTask) that can wait, make a sound and a
 * flash, and then draws three digits as sprites until the screen is reset. The mark of a
 * hole in one is part of the number. The routine that draws the holes also adds up
 * TOTAL_SCORE.
 *
 * One player sees his scores and the best record of the course with the pictures of both
 * members; two players see both of their scores.
 *
 * docs/score-cards.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_BUTTONS = 0x5f, FADE_REQUEST = 0x7f, BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88,
    BG2_SCROLL_X = 0x8a, BG2_SCROLL_Y = 0x8c, STREAM_CHUNK = 0xb1, STREAM_UPLOAD_LIST = 0xb5,
    STREAM_VRAM = 0xb7, RECORD_SCORES = 0x1e20, TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c,
    TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c, TASK_WORD_H = 0x551c, TASK_WORD_I = 0x559c,
    TASK_WORD_E = 0x561c, TASK_WORD_F = 0x569c, TASK_WORD_J = 0x571c, SCORE_CARD_SHOWN = 0x691c,
    CUP_SCENE_KIND = 0x691e, HOLE_WINNER = 0x6b84, TOTAL_SCORE = 0xd7e0,
    TOTAL_SCORE_PLAYER_2 = 0xd7e2, PLAYER_IN_WATER = 0xd872, SAVE_MEMBER = 0xeab7,
    EXTRA_COURSES = 0xeab9, RECORDS_COURSE = 0xec81, BEST_TOTAL = 0xecb1, CAMERA_GOAL_X = 0xecbb,
    CAMERA_GOAL_Y = 0xecbd, TOTAL_SHOWN = 0xecd7, DIGIT_SET = 0xecdb,
    SAVED_RECORD_MEMBER = 0x700358, SAVED_RECORD_TOTAL = 0x700359, SAVED_RECORD_HOLES = 0x70035e,
    SAVED_RECORD_BEST = 0x701958, RECORD_COURSE_LONG = 0x81c394, RECORD_MEMBER_OFFSETS = 0x81c3b4,
    RECORD_RANK_OFFSETS = 0x81c3f4, GAME_RECORDS = 0x81cab7, GAME_RECORD_MEMBER = 0x81cad7,
    GAME_RECORD_TOTAL = 0x81cad8, GAME_RECORD_HOLES = 0x81cadd, SAVED_MEMBER_PICTURES = 0x81cfaa,
    CARD_KINDS = 0x83cbd9, CARD_KIND_UPLOADS = 0x83cbf9, CARD_COURSE_UPLOADS = 0x83cc0f,
    CARD_MATCH_COURSES = 0x83cc67, CARD_MATCH_UPLOADS = 0x83cc87, CARD_RECORDS_UPLOADS = 0x83cd2a,
    CARD_X = 0x83cd82, CARD_TOTAL_X = 0x83cd92, CARD_Y_HIGH = 0x83cd93, CARD_TOTAL_Y = 0x83cda4,
    RECORD_X = 0x83cda6, RECORD_TOTAL_X = 0x83cdb6, RECORD_Y_HIGH = 0x83cdb7,
    RECORD_TOTAL_Y = 0x83cdc8, MATCH_X = 0x83cdca, MATCH_TOTAL_X = 0x83cdda,
    MATCH_X_PLAYER_2 = 0x83cddc, MATCH_TOTAL_X_PLAYER_2 = 0x83cdec, MATCH_Y_HIGH = 0x83cded,
    MATCH_Y = 0x83cdee, MATCH_TOTAL_Y = 0x83cdfe, MATCH_Y_HIGH_PLAYER_2 = 0x83cdff,
    MATCH_Y_PLAYER_2 = 0x83ce00, MATCH_TOTAL_Y_PLAYER_2 = 0x83ce10, COUNT_UP_DELAYS = 0x83cee7,
    DIGIT_PICTURES = 0x83d212, MARK_PICTURES = 0x83d23a, MARK_TIMES = 0x83d24e,

    /* Values. */
    HOLE_IN_ONE = 1, HOLES = 8, DIGIT_WIDTH = 9, BLANK_DIGIT = 0xa, HOLES_AS_WORDS = 0x10,
    TWO_DIGITS_WIDTH = 0x12, SECOND_DIGIT_SET = 0x14, FIRST_GAME_RECORD = 0x19,
    MARK_DISTANCE = 0x1e, SLIDE_FRAMES = 0x2e, SLIDE_SLOWDOWN = 0x30, SOUND_SCORE = 0x44,
    SOUND_TOTAL = 0x45, BUTTON_CONFIRM = 0x80, TASK_WINNER_COLORS = 0x82,
    TASK_WINNER_TRAIL = 0x83, TASK_CARD_KIRBY = 0x88, TASK_CARD_KIRBY_PART = 0x89,
    TASK_SCORE_NUMBER = 0x8c, TASK_SCORE_FLASH = 0x8d, FADE_IN = 0x101, SLIDE_SPEED = 0xa40,
    SOUND_OF_HOLE = 0x1000, AFTER_30_FRAMES = 0x1e00, SOUND_OF_TOTAL = 0x2000,
    AFTER_60_FRAMES = 0x3c00, SLEEP_LONG = 0x7fff, PICTURE_FLASH = 0xb389,
    PICTURE_FLASH_FADES = 0xb38e,
};

static RecompReturn ScoreCardRecordDraw(CpuState *cpu);
static RecompReturn ScoreCardNameLoad(CpuState *cpu);
static RecompReturn ScoreCardCountUp(CpuState *cpu);
static RecompReturn ClearScorecardTotal(CpuState *cpu);
static RecompReturn ScoreCardBothHolesDraw(CpuState *cpu);
static RecompReturn ScoreNumberCreate(CpuState *cpu);
static RecompReturn ScoreDigitFlashCreate(CpuState *cpu);
static RecompReturn ScoreDigitSprite(CpuState *cpu);
static RecompReturn ScoreCardKirbyCreate(CpuState *cpu);

/* $83:C8DD: Show the card of the course in play, with the holes before HOLE and their total.
 * For one player also load the best record of the course, draw its holes and total and the
 * picture of its member. */
static RecompReturn ScoreCards(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbs(cpu, 0xc8dd, CARDS_LOADING, 0);
    LdaImm(cpu, 0xc8e3, 0x10);
    JSL_AWAY(0xc8e6, 0x80d2fe);   /* PaletteLoad */
    LdyImm(cpu, 0xc8ea, 0);
    LdaImm(cpu, 0xc8ed, 1);
    JSL_AWAY(0xc8f0, 0x80d618);   /* StatusGraphicsLoad */
    JSL_AWAY(0xc8f4, 0x83cb48);   /* ScoreCardGraphicsLoad */
    /* The holes that are finished, at once. */
    LdaAbs(cpu, 0xc8f8, HOLE);
    GUEST_CALL(JslBody(cpu, 0xc8fb, 0x83, ScoreCardHolesDraw));
    StzAbs(cpu, 0xc8ff, BG_SCROLL_Y);
    StzAbs(cpu, 0xc902, BG_SCROLL_X);
    /* Two players have no record on the card. */
    LdaAbs(cpu, 0xc905, TWO_PLAYER);
    if (!Beq(cpu, 0xc908)) {
        JmpAbs(cpu, 0xc90a);
    } else {
        /* Who holds the best record of this course? */
        LdxAbs(cpu, 0xc90d, COURSE_WORD);
        LdaLongX(cpu, 0xc910, RECORD_RANK_OFFSETS);
        Tax(cpu, 0xc914);
        LdaLongX(cpu, 0xc915, SAVED_RECORD_BEST);
        AndImm(cpu, 0xc919, 0xff);
        StaDp(cpu, 0xc91c, 0xb6);
        CmpImm(cpu, 0xc91e, FIRST_GAME_RECORD);
        if (!Bcc(cpu, 0xc921)) {
            /* A record of the game itself: total, member and eight holes from the ROM. */
            LdxAbs(cpu, 0xc923, COURSE_WORD);
            LdaLongX(cpu, 0xc926, GAME_RECORDS);
            SubImm(cpu, 0xc92a, 0xcad7);
            Tax(cpu, 0xc92e);
            LdaLongX(cpu, 0xc92f, GAME_RECORD_TOTAL);
            StaAbs(cpu, 0xc933, BEST_TOTAL);
            LdaLongX(cpu, 0xc936, GAME_RECORD_MEMBER);
            AndImm(cpu, 0xc93a, 0xff);
            StaDp(cpu, 0xc93d, 0xb6);
            LdyImm(cpu, 0xc93f, 0);
            do {
                LdaLongX(cpu, 0xc942, GAME_RECORD_HOLES);
                AndImm(cpu, 0xc946, 0xff);
                StaAbsY(cpu, 0xc949, RECORD_SCORES);
                Inx(cpu, 0xc94c);
                Iny(cpu, 0xc94d);
                Iny(cpu, 0xc94e);
                CpyImm(cpu, 0xc94f, HOLES_AS_WORDS);
            } while (Bcc(cpu, 0xc952));
            Bra(cpu, 0xc954);
        } else {
            /* A record in the save memory: course offset plus the member's offset. */
            LdxAbs(cpu, 0xc956, COURSE_WORD);
            LdaLongX(cpu, 0xc959, RECORD_COURSE_LONG);
            StaDp(cpu, 0xc95d, 0xb0);
            LdaDp(cpu, 0xc95f, 0xb6);
            LdaWordTable(cpu, 0xc961, RECORD_MEMBER_OFFSETS);
            AddDp(cpu, 0xc967, 0xb0);
            Tax(cpu, 0xc96a);
            LdaLongX(cpu, 0xc96b, SAVED_RECORD_TOTAL);
            StaAbs(cpu, 0xc96f, BEST_TOTAL);
            LdaLongX(cpu, 0xc972, SAVED_RECORD_MEMBER);
            AndImm(cpu, 0xc976, 0xff);
            StaDp(cpu, 0xc979, 0xb6);
            LdyImm(cpu, 0xc97b, 0);
            do {
                LdaLongX(cpu, 0xc97e, SAVED_RECORD_HOLES);
                AndImm(cpu, 0xc982, 0xff);
                StaAbsY(cpu, 0xc985, RECORD_SCORES);
                Inx(cpu, 0xc988);
                Iny(cpu, 0xc989);
                Iny(cpu, 0xc98a);
                CpyImm(cpu, 0xc98b, HOLES_AS_WORDS);
            } while (Bcc(cpu, 0xc98e));
        }
        /* Draw the record, then the picture of its member. */
        LdaDp(cpu, 0xc990, 0xb6);
        Pha(cpu, 0xc992);
        GUEST_CALL(JsrBody(cpu, 0xc993, ScoreCardRecordDraw));
        Pla(cpu, 0xc996);
        GUEST_CALL(JslBody(cpu, 0xc997, 0x81, MemberPicturePointers));
        SetDp(cpu, 0xc99b, 0x24, 0x1600);
        SetDp(cpu, 0xc9a0, 0x26, 0x7f);
        LdaImm(cpu, 0xc9a5, 0xf);
        LdxImm(cpu, 0xc9a8, 0xe);
        LdyImm(cpu, 0xc9ab, 9);
        GUEST_CALL(JslBody(cpu, 0xc9ae, 0x81, PictureExpand));
        GUEST_CALL(QueueUpload(cpu, 0xc9b2, 0xc9f6));
    }
    return Rtl(cpu, 0xc9b9);
    }
}

/* $83:C9BA: Draw the eight holes of the best record from RECORD_SCORES, and BEST_TOTAL. */
static RecompReturn ScoreCardRecordDraw(CpuState *cpu) {
    LdaImm(cpu, 0xc9ba, HOLES);
    LdxImm(cpu, 0xc9bd, 0);
    do {
        Pha(cpu, 0xc9c0);
        Phx(cpu, 0xc9c1);
        /* The table starts a byte early, so that Y has y in its high byte and the mark in
         * its low one. */
        LdaLongX(cpu, 0xc9c2, RECORD_Y_HIGH);
        Tay(cpu, 0xc9c6);
        LdaLongX(cpu, 0xc9c7, RECORD_X);
        Pha(cpu, 0xc9cb);
        LdaAbsX(cpu, 0xc9cc, RECORD_SCORES);
        CmpImm(cpu, 0xc9cf, HOLE_IN_ONE);
        if (!Bne(cpu, 0xc9d2)) Iny(cpu, 0xc9d4);
        Pha(cpu, 0xc9d5);
        Tya(cpu, 0xc9d6);
        Xba(cpu, 0xc9d7);
        Tay(cpu, 0xc9d8);
        Pla(cpu, 0xc9d9);
        Plx(cpu, 0xc9da);
        GUEST_CALL(JsrBody(cpu, 0xc9db, ScoreNumberCreate));
        Plx(cpu, 0xc9de);
        Inx(cpu, 0xc9df);
        Inx(cpu, 0xc9e0);
        Pla(cpu, 0xc9e1);
        DecA(cpu, 0xc9e2);
    } while (Bne(cpu, 0xc9e3));
    /* The record's total. */
    LdaLong(cpu, 0xc9e5, RECORD_TOTAL_Y);
    Tay(cpu, 0xc9e9);
    LdaLong(cpu, 0xc9ea, RECORD_TOTAL_X);
    Tax(cpu, 0xc9ee);
    LdaAbs(cpu, 0xc9ef, BEST_TOTAL);
    GUEST_CALL(JsrBody(cpu, 0xc9f2, ScoreNumberCreate));
    return Rts(cpu, 0xc9f5);
}

/* $83:C9FF: The card after the last hole: load it over the running scene in small steps, let
 * it slide in, show the holes one by one, and wait for A once the total is there. */
static RecompReturn ScoreCardAfterCourse(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Stop everything that moves, and show the layers of the card only. */
    GUEST_CALL(JslBody(cpu, 0xc9ff, 0x80, TasksReset));
    GUEST_CALL(JslGuest(cpu, 0xca03, 0x87803b));   /* KdcHleScriptClearAll */
    GUEST_CALL(JslBody(cpu, 0xca07, 0x80, ActorsReset));
    Sep(cpu, 0xca0b, 0x20);
    LdaImm(cpu, 0xca0d, 0x15);
    StaLong(cpu, 0xca0f, TM);
    Rep(cpu, 0xca13, 0x20);
    StzAbs(cpu, 0xca15, BG_SCROLL_X);
    StzAbs(cpu, 0xca18, BG_SCROLL_Y);
    GUEST_CALL(QueueUpload(cpu, 0xca1b, 0xcb2b));
    JSL_AWAY(0xca22, 0x808f5b);
    /* The graphics come in pieces of $A80 bytes while frames go on, decoded by task 1. */
    SetAbs(cpu, 0xca26, STREAM_UPLOAD_LIST, 0x181b);
    SetAbs(cpu, 0xca2c, STREAM_VRAM, 0);
    SetAbs(cpu, 0xca32, STREAM_CHUNK, 0xa80);
    LdaImm(cpu, 0xca38, 0x7f8c);
    LdxImm(cpu, 0xca3b, 0xe478);
    LdyImm(cpu, 0xca3e, 0);
    GUEST_CALL(JslBody(cpu, 0xca41, 0x80, PacedUploadStart));
    /* The tilemap for one or two players the same way. */
    SetAbs(cpu, 0xca45, STREAM_UPLOAD_LIST, 0x1825);
    SetAbs(cpu, 0xca4b, STREAM_VRAM, 0x5400);
    SetAbs(cpu, 0xca51, STREAM_CHUNK, 0x100);
    LdaImm(cpu, 0xca57, 0x7e94);
    LdxImm(cpu, 0xca5a, 0xa123);
    LdyAbs(cpu, 0xca5d, TWO_PLAYER);
    if (!Beq(cpu, 0xca60)) {
        LdaImm(cpu, 0xca62, 0x7e94);
        LdxImm(cpu, 0xca65, 0xd99a);
    }
    LdyImm(cpu, 0xca68, 0xdadc);
    GUEST_CALL(JslBody(cpu, 0xca6b, 0x80, PacedUploadStart));
    /* Seven frames are enough for both. */
    LdaImm(cpu, 0xca6f, 6);
    IncA(cpu, 0xca72);
    JSL_AWAY(0xca73, 0x808faa);   /* MenuWaitFrames */
    /* One player: the picture of his member. */
    LdaAbs(cpu, 0xca77, TWO_PLAYER);
    if (!Bne(cpu, 0xca7a)) {
        LdaAbs(cpu, 0xca7c, SAVE_MEMBER);
        LdaWordTable(cpu, 0xca7f, SAVED_MEMBER_PICTURES);
        StaDp(cpu, 0xca85, 0x20);
        SetDp(cpu, 0xca87, 0x22, 0x70);
        SetDp(cpu, 0xca8c, 0x24, 0x1400);
        SetDp(cpu, 0xca91, 0x26, 0x7f);
        LdaImm(cpu, 0xca96, 0xf);
        LdxImm(cpu, 0xca99, 0xe);
        LdyImm(cpu, 0xca9c, 9);
        GUEST_CALL(JslBody(cpu, 0xca9f, 0x81, PictureExpand));
        GUEST_CALL(QueueUpload(cpu, 0xcaa3, 0xcb36));
        GUEST_CALL(QueueUpload(cpu, 0xcaaa, 0xcb3f));
    }
    GUEST_CALL(JslBody(cpu, 0xcab1, 0x83, ScoreCardNameLoad));
    JSL_AWAY(0xcab5, 0x808f5b);
    /* Switch background 1 to the card and slide it in. */
    Sep(cpu, 0xcab9, 0x20);
    LdaImm(cpu, 0xcabb, 0x52);
    StaLong(cpu, 0xcabd, BG1SC);
    Rep(cpu, 0xcac1, 0x20);
    SetAbs(cpu, 0xcac3, CARDS_LOADING, 0);
    LdaImm(cpu, 0xcac9, 0x10);
    JSL_AWAY(0xcacc, 0x80d2fe);   /* PaletteLoad */
    JSR_AWAY(0xcad0, 0x83caee);   /* ScoreCardSlideIn */
    /* Show the holes one by one. */
    StzAbs(cpu, 0xcad3, DIGIT_SET);
    GUEST_CALL(JsrBody(cpu, 0xcad6, ScoreCardCountUp));
    StzAbs(cpu, 0xcad9, TOTAL_SHOWN);
    for (;;) {
        /* A works only after the total has appeared. */
        JSL_AWAY(0xcadc, 0x808f5b);
        LdaAbs(cpu, 0xcae0, TOTAL_SHOWN);
        if (!Beq(cpu, 0xcae3)) {
            LdaAbs(cpu, 0xcae5, PAD_BUTTONS);
            AndImm(cpu, 0xcae8, BUTTON_CONFIRM);
            if (!Beq(cpu, 0xcaeb)) break;
        }
    }
    return Rtl(cpu, 0xcaed);
    }
}

/* $83:CAEE: Slide the card into the screen by BG_SCROLL_Y for 46 frames. The speed starts at
 * 10.25 lines a frame and drops by 3/16 each frame. */
static RecompReturn ScoreCardSlideIn(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetDp(cpu, 0xcaee, 0x00, SLIDE_SPEED);
    SetDp(cpu, 0xcaf3, 0x02, SLIDE_SLOWDOWN);
    StzDp(cpu, 0xcaf8, 0x04);
    StzDp(cpu, 0xcafa, 0x06);
    LdyImm(cpu, 0xcafc, SLIDE_FRAMES);
    do {
        /* Position += speed, as 8.8 numbers. */
        Phy(cpu, 0xcaff);
        LdaDp(cpu, 0xcb00, 0x00);
        Xba(cpu, 0xcb02);
        AndImm(cpu, 0xcb03, 0xff);
        Pha(cpu, 0xcb06);
        LdaDp(cpu, 0xcb07, 0x00);
        AndImm(cpu, 0xcb09, 0xff);
        AddDp(cpu, 0xcb0c, 0x04);
        StaDp(cpu, 0xcb0f, 0x04);
        Pla(cpu, 0xcb11);
        AdcDp(cpu, 0xcb12, 0x06);
        StaDp(cpu, 0xcb14, 0x06);
        /* The speed goes down. */
        LdaDp(cpu, 0xcb16, 0x00);
        SubDp(cpu, 0xcb18, 0x02);
        StaDp(cpu, 0xcb1b, 0x00);
        LdaDp(cpu, 0xcb1d, 0x06);
        StaAbs(cpu, 0xcb1f, BG_SCROLL_Y);
        JSL_AWAY(0xcb22, 0x808f5b);
        Ply(cpu, 0xcb26);
        Dey(cpu, 0xcb27);
    } while (Bne(cpu, 0xcb28));
    return Rts(cpu, 0xcb2a);
    }
}

/* $83:CB48: Load the graphics of the card and, for one player, the picture of his member.
 * Goes on with ScoreCardNameLoad. */
static RecompReturn ScoreCardGraphicsLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0xcb48, DIGIT_SET);
    LdaImm(cpu, 0xcb4b, 0x8c);
    LdxImm(cpu, 0xcb4e, 0xe478);
    JSL_AWAY(0xcb51, 0x80ca9c);   /* GraphicsDecode */
    LdaAbs(cpu, 0xcb55, TWO_PLAYER);
    if (!Bne(cpu, 0xcb58)) {
        /* The picture of the current member, from the save memory. */
        LdaAbs(cpu, 0xcb5a, SAVE_MEMBER);
        LdaWordTable(cpu, 0xcb5d, SAVED_MEMBER_PICTURES);
        StaDp(cpu, 0xcb63, 0x20);
        SetDp(cpu, 0xcb65, 0x22, 0x70);
        SetDp(cpu, 0xcb6a, 0x24, 0x1400);
        SetDp(cpu, 0xcb6f, 0x26, 0x7f);
        LdaImm(cpu, 0xcb74, 0xf);
        LdxImm(cpu, 0xcb77, 0xe);
        LdyImm(cpu, 0xcb7a, 9);
        GUEST_CALL(JslBody(cpu, 0xcb7d, 0x81, PictureExpand));
    }
    GUEST_CALL(QueueUpload(cpu, 0xcb81, 0xcbc8));
    return ScoreCardNameLoad(cpu);
    }
}

/* $83:CB88: Queue the tiles that name the course: for one player by the kind of course and
 * its number, for two players by the course. */
static RecompReturn ScoreCardNameLoad(CpuState *cpu) {
    LdaAbs(cpu, 0xcb88, TWO_PLAYER);
    if (!Beq(cpu, 0xcb8b)) {
        JmpAbs(cpu, 0xcb8d);
    } else {
        /* The kind of the course, then its number. */
        LdxAbs(cpu, 0xcb90, COURSE);
        LdaLongX(cpu, 0xcb93, CARD_KINDS);
        AndImm(cpu, 0xcb97, 0xff);
        Tax(cpu, 0xcb9a);
        LdaLongX(cpu, 0xcb9b, CARD_KIND_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xcb9f, 0x808696));   /* KdcHleUploadListQueue */
        LdaAbs(cpu, 0xcba3, COURSE);
        AndImm(cpu, 0xcba6, 7);
        LdaWordTable(cpu, 0xcba9, CARD_COURSE_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xcbaf, 0x808696));   /* KdcHleUploadListQueue */
        return Rtl(cpu, 0xcbb3);
    }
    /* Two players: one upload for each course. */
    LdxAbs(cpu, 0xcbb4, COURSE);
    LdaLongX(cpu, 0xcbb7, CARD_MATCH_COURSES);
    AndImm(cpu, 0xcbbb, 0xff);
    Tax(cpu, 0xcbbe);
    LdaLongX(cpu, 0xcbbf, CARD_MATCH_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xcbc3, 0x808696));   /* KdcHleUploadListQueue */
    return Rtl(cpu, 0xcbc7);
}

/* $83:CCB3: A = member of the save file. The card of the records screen: load graphics, the
 * member's picture and the name of the course chosen there, and use the second set of
 * digits. */
static RecompReturn ScoreCardMemberLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    Pha(cpu, 0xccb3);
    SetAbs(cpu, 0xccb4, DIGIT_SET, SECOND_DIGIT_SET);
    LdaImm(cpu, 0xccba, 0x8c);
    LdxImm(cpu, 0xccbd, 0xe478);
    JSL_AWAY(0xccc0, 0x80ca9c);   /* GraphicsDecode */
    /* The picture of the member. */
    Pla(cpu, 0xccc4);
    GUEST_CALL(JslBody(cpu, 0xccc5, 0x81, MemberPicturePointers));
    SetDp(cpu, 0xccc9, 0x24, 0x1400);
    SetDp(cpu, 0xccce, 0x26, 0x7f);
    LdaImm(cpu, 0xccd3, 0xf);
    LdxImm(cpu, 0xccd6, 0xe);
    LdyImm(cpu, 0xccd9, 9);
    GUEST_CALL(JslBody(cpu, 0xccdc, 0x81, PictureExpand));
    GUEST_CALL(QueueUpload(cpu, 0xcce0, 0xcd07));
    /* Normal or extra courses, then the course. */
    LdaImm(cpu, 0xcce7, 0xcd18);
    LdyAbs(cpu, 0xccea, EXTRA_COURSES);
    if (!Beq(cpu, 0xcced)) LdaImm(cpu, 0xccef, 0xcd21);
    GUEST_CALL(JslGuest(cpu, 0xccf2, 0x808696));   /* KdcHleUploadListQueue */
    LdaAbs(cpu, 0xccf6, RECORDS_COURSE);
    AndImm(cpu, 0xccf9, 7);
    LdaWordTable(cpu, 0xccfc, CARD_RECORDS_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xcd02, 0x808696));   /* KdcHleUploadListQueue */
    return Rtl(cpu, 0xcd06);
    }
}

/* $83:CE12: Show all eight holes one after another, 18 frames apart, add up the totals and
 * show them last. */
static RecompReturn ScoreCardCountUp(CpuState *cpu) {
    StzAbs(cpu, 0xce12, TOTAL_SCORE);
    StzAbs(cpu, 0xce15, TOTAL_SCORE_PLAYER_2);
    LdxImm(cpu, 0xce18, 0);
    LdyAbs(cpu, 0xce1b, TWO_PLAYER);
    if (!Beq(cpu, 0xce1e)) {
        JmpAbs(cpu, 0xce20);
    } else {
        do {
            /* One player: y, and x with the delay of this hole in the high byte. */
            Phx(cpu, 0xce23);
            LdaLongX(cpu, 0xce24, CARD_Y_HIGH);
            Tay(cpu, 0xce28);
            LdaLongX(cpu, 0xce29, CARD_X);
            OraLongX(cpu, 0xce2d, COUNT_UP_DELAYS);
            Pha(cpu, 0xce31);
            /* A hole in one gets the mark. Add the score to the total. */
            LdaAbsX(cpu, 0xce32, SCORES);
            CmpImm(cpu, 0xce35, HOLE_IN_ONE);
            if (!Bne(cpu, 0xce38)) Iny(cpu, 0xce3a);
            Pha(cpu, 0xce3b);
            AddAbs(cpu, 0xce3c, TOTAL_SCORE);
            StaAbs(cpu, 0xce40, TOTAL_SCORE);
            Tya(cpu, 0xce43);
            Xba(cpu, 0xce44);
            Tay(cpu, 0xce45);
            Pla(cpu, 0xce46);
            /* Create the number, with the sound of a hole. */
            OraImm(cpu, 0xce47, SOUND_OF_HOLE);
            Plx(cpu, 0xce4a);
            GUEST_CALL(JsrBody(cpu, 0xce4b, ScoreNumberCreate));
            Plx(cpu, 0xce4e);
            Inx(cpu, 0xce4f);
            Inx(cpu, 0xce50);
            CpxImm(cpu, 0xce51, HOLES_AS_WORDS);
        } while (Bcc(cpu, 0xce54));
        /* The total comes after the last hole, with its own sound. */
        LdaLong(cpu, 0xce56, CARD_TOTAL_Y);
        Tay(cpu, 0xce5a);
        LdaLong(cpu, 0xce5b, CARD_TOTAL_X);
        OraLongX(cpu, 0xce5f, COUNT_UP_DELAYS);
        Tax(cpu, 0xce63);
        LdaAbs(cpu, 0xce64, TOTAL_SCORE);
        OraImm(cpu, 0xce67, SOUND_OF_TOTAL);
        JmpAbs(cpu, 0xce6a);
        return ScoreNumberCreate(cpu);
    }
    for (;;) {
        /* Two players: the first player's score, with the sound. */
        Phx(cpu, 0xce6d);
        LdaLongX(cpu, 0xce6e, MATCH_Y);
        Tay(cpu, 0xce72);
        LdaLongX(cpu, 0xce73, MATCH_X);
        OraLongX(cpu, 0xce77, COUNT_UP_DELAYS);
        Pha(cpu, 0xce7b);
        LdaAbsX(cpu, 0xce7c, SCORES);
        Pha(cpu, 0xce7f);
        AddAbs(cpu, 0xce80, TOTAL_SCORE);
        StaAbs(cpu, 0xce84, TOTAL_SCORE);
        Pla(cpu, 0xce87);
        OraImm(cpu, 0xce88, SOUND_OF_HOLE);
        Plx(cpu, 0xce8b);
        GUEST_CALL(JsrBody(cpu, 0xce8c, ScoreNumberCreate));
        Plx(cpu, 0xce8f);
        /* The second player's score at the same time, silent. */
        Phx(cpu, 0xce90);
        LdaLongX(cpu, 0xce91, MATCH_Y_PLAYER_2);
        Tay(cpu, 0xce95);
        LdaLongX(cpu, 0xce96, MATCH_X_PLAYER_2);
        OraLongX(cpu, 0xce9a, COUNT_UP_DELAYS);
        Pha(cpu, 0xce9e);
        LdaAbsX(cpu, 0xce9f, SCORES_PLAYER_2);
        Pha(cpu, 0xcea2);
        AddAbs(cpu, 0xcea3, TOTAL_SCORE_PLAYER_2);
        StaAbs(cpu, 0xcea7, TOTAL_SCORE_PLAYER_2);
        Pla(cpu, 0xceaa);
        Plx(cpu, 0xceab);
        GUEST_CALL(JsrBody(cpu, 0xceac, ScoreNumberCreate));
        Plx(cpu, 0xceaf);
        Inx(cpu, 0xceb0);
        Inx(cpu, 0xceb1);
        CpxImm(cpu, 0xceb2, HOLES_AS_WORDS);
        if (Bcs(cpu, 0xceb5)) break;
        JmpAbs(cpu, 0xceb7);
    }
    /* Both totals. */
    Phx(cpu, 0xceba);
    LdaLong(cpu, 0xcebb, MATCH_TOTAL_Y);
    Tay(cpu, 0xcebf);
    LdaLong(cpu, 0xcec0, MATCH_TOTAL_X);
    OraLongX(cpu, 0xcec4, COUNT_UP_DELAYS);
    Tax(cpu, 0xcec8);
    LdaAbs(cpu, 0xcec9, TOTAL_SCORE);
    OraImm(cpu, 0xcecc, SOUND_OF_TOTAL);
    GUEST_CALL(JsrBody(cpu, 0xcecf, ScoreNumberCreate));
    Plx(cpu, 0xced2);
    LdaLong(cpu, 0xced3, MATCH_TOTAL_Y_PLAYER_2);
    Tay(cpu, 0xced7);
    LdaLong(cpu, 0xced8, MATCH_TOTAL_X_PLAYER_2);
    OraLongX(cpu, 0xcedc, COUNT_UP_DELAYS);
    Tax(cpu, 0xcee0);
    LdaAbs(cpu, 0xcee1, TOTAL_SCORE_PLAYER_2);
    JmpAbs(cpu, 0xcee4);
    return ScoreNumberCreate(cpu);
}

/* $83:CEF9: A = hole. Draw the holes before it at once, then its score after 30 frames and
 * the total after 60, for one or two players. The path for one player goes on at $83:CF26
 * and ScoreCardAddTotal. */
static RecompReturn ScoreCardAddHole(CpuState *cpu) {
    LdxAbs(cpu, 0xcef9, TWO_PLAYER);
    if (!Beq(cpu, 0xcefc)) {
        JmpAbs(cpu, 0xcefe);
    } else {
        /* One player: the holes before this one. */
        Pha(cpu, 0xcf01);
        GUEST_CALL(JsrBody(cpu, 0xcf02, ClearScorecardTotal));
        Pla(cpu, 0xcf05);
        /* The new score, with its mark. */
        LdaWordTable(cpu, 0xcf06, CARD_Y_HIGH);
        Tay(cpu, 0xcf0c);
        LdaLongX(cpu, 0xcf0d, CARD_X);
        OraImm(cpu, 0xcf11, AFTER_30_FRAMES);
        Pha(cpu, 0xcf14);
        LdaAbsX(cpu, 0xcf15, SCORES);
        CmpImm(cpu, 0xcf18, HOLE_IN_ONE);
        if (!Bne(cpu, 0xcf1b)) Iny(cpu, 0xcf1d);
        Pha(cpu, 0xcf1e);
        AddAbs(cpu, 0xcf1f, TOTAL_SCORE);
        StaAbs(cpu, 0xcf23, TOTAL_SCORE);
        return JumpAway(cpu, 0x83cf26);
    }
    /* Two players: the holes before this one. */
    Pha(cpu, 0xcf47);
    GUEST_CALL(JsrBody(cpu, 0xcf48, ScoreCardBothHolesDraw));
    /* The new score of the first player. */
    Pla(cpu, 0xcf4b);
    AslA(cpu, 0xcf4c);
    Tax(cpu, 0xcf4d);
    Phx(cpu, 0xcf4e);
    LdaLongX(cpu, 0xcf4f, MATCH_Y);
    Tay(cpu, 0xcf53);
    LdaLongX(cpu, 0xcf54, MATCH_X);
    OraImm(cpu, 0xcf58, AFTER_30_FRAMES);
    Pha(cpu, 0xcf5b);
    LdaAbsX(cpu, 0xcf5c, SCORES);
    Pha(cpu, 0xcf5f);
    AddAbs(cpu, 0xcf60, TOTAL_SCORE);
    StaAbs(cpu, 0xcf64, TOTAL_SCORE);
    Pla(cpu, 0xcf67);
    OraImm(cpu, 0xcf68, SOUND_OF_HOLE);
    Plx(cpu, 0xcf6b);
    GUEST_CALL(JsrBody(cpu, 0xcf6c, ScoreNumberCreate));
    /* The new score of the second player. */
    Plx(cpu, 0xcf6f);
    LdaLongX(cpu, 0xcf70, MATCH_Y_PLAYER_2);
    Tay(cpu, 0xcf74);
    LdaLongX(cpu, 0xcf75, MATCH_X_PLAYER_2);
    OraImm(cpu, 0xcf79, AFTER_30_FRAMES);
    Pha(cpu, 0xcf7c);
    LdaAbsX(cpu, 0xcf7d, SCORES_PLAYER_2);
    Pha(cpu, 0xcf80);
    AddAbs(cpu, 0xcf81, TOTAL_SCORE_PLAYER_2);
    StaAbs(cpu, 0xcf85, TOTAL_SCORE_PLAYER_2);
    Pla(cpu, 0xcf88);
    Plx(cpu, 0xcf89);
    GUEST_CALL(JsrBody(cpu, 0xcf8a, ScoreNumberCreate));
    /* The two totals, 30 frames after the scores. */
    LdaLong(cpu, 0xcf8d, MATCH_TOTAL_Y);
    Tay(cpu, 0xcf91);
    LdaLong(cpu, 0xcf92, MATCH_TOTAL_X);
    OraImm(cpu, 0xcf96, AFTER_60_FRAMES);
    Tax(cpu, 0xcf99);
    LdaAbs(cpu, 0xcf9a, TOTAL_SCORE);
    OraImm(cpu, 0xcf9d, SOUND_OF_TOTAL);
    GUEST_CALL(JsrBody(cpu, 0xcfa0, ScoreNumberCreate));
    LdaLong(cpu, 0xcfa3, MATCH_TOTAL_Y_PLAYER_2);
    Tay(cpu, 0xcfa7);
    LdaLong(cpu, 0xcfa8, MATCH_TOTAL_X_PLAYER_2);
    OraImm(cpu, 0xcfac, AFTER_60_FRAMES);
    Tax(cpu, 0xcfaf);
    LdaAbs(cpu, 0xcfb0, TOTAL_SCORE_PLAYER_2);
    JmpAbs(cpu, 0xcfb3);
    return ScoreNumberCreate(cpu);
}

/* $83:CF2E: The end of ScoreCardAddHole for one player: create the number of the hole and
 * then the total. */
static RecompReturn ScoreCardAddTotal(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xcf2e, ScoreNumberCreate));
    LdaLong(cpu, 0xcf31, CARD_TOTAL_Y);
    Tay(cpu, 0xcf35);
    LdaLong(cpu, 0xcf36, CARD_TOTAL_X);
    OraImm(cpu, 0xcf3a, AFTER_60_FRAMES);
    Tax(cpu, 0xcf3d);
    LdaAbs(cpu, 0xcf3e, TOTAL_SCORE);
    OraImm(cpu, 0xcf41, SOUND_OF_TOTAL);
    JmpAbs(cpu, 0xcf44);
    return ScoreNumberCreate(cpu);
}

/* $83:CFB6: A = number of holes. Draw that many holes and the total, for one or two players,
 * at once. Nothing if there are none. */
RecompReturn ScoreCardHolesDraw(CpuState *cpu) {
    Tay(cpu, 0xcfb6);
    if (!Bne(cpu, 0xcfb7)) return Rtl(cpu, 0xcfb9);
    LdxAbs(cpu, 0xcfba, TWO_PLAYER);
    if (!Bne(cpu, 0xcfbd)) {
        /* One player: the holes, then the total. */
        GUEST_CALL(JsrBody(cpu, 0xcfbf, ClearScorecardTotal));
        LdaLong(cpu, 0xcfc2, CARD_TOTAL_Y);
        Tay(cpu, 0xcfc6);
        LdaLong(cpu, 0xcfc7, CARD_TOTAL_X);
        Tax(cpu, 0xcfcb);
        LdaAbs(cpu, 0xcfcc, TOTAL_SCORE);
        GUEST_CALL(JsrBody(cpu, 0xcfcf, ScoreNumberCreate));
        return Rtl(cpu, 0xcfd2);
    }
    /* Two players: the holes, then both totals. */
    GUEST_CALL(JsrBody(cpu, 0xcfd3, ScoreCardBothHolesDraw));
    LdaLong(cpu, 0xcfd6, MATCH_TOTAL_Y);
    Tay(cpu, 0xcfda);
    LdaLong(cpu, 0xcfdb, MATCH_TOTAL_X);
    Tax(cpu, 0xcfdf);
    LdaAbs(cpu, 0xcfe0, TOTAL_SCORE);
    GUEST_CALL(JsrBody(cpu, 0xcfe3, ScoreNumberCreate));
    LdaLong(cpu, 0xcfe6, MATCH_TOTAL_Y_PLAYER_2);
    Tay(cpu, 0xcfea);
    LdaLong(cpu, 0xcfeb, MATCH_TOTAL_X_PLAYER_2);
    Tax(cpu, 0xcfef);
    LdaAbs(cpu, 0xcff0, TOTAL_SCORE_PLAYER_2);
    GUEST_CALL(JsrBody(cpu, 0xcff3, ScoreNumberCreate));
    return Rtl(cpu, 0xcff6);
}

/* $83:CFF7: A = number of holes. Clear the total, then draw the holes of one player and add
 * them up. A score of 1 gets the mark of a hole in one. */
static RecompReturn ClearScorecardTotal(CpuState *cpu) {
    StzAbs(cpu, 0xcff7, TOTAL_SCORE);
    Tay(cpu, 0xcffa);
    if (!Bne(cpu, 0xcffb)) return Rts(cpu, 0xcffd);
    LdxImm(cpu, 0xcffe, 0);
    do {
        Pha(cpu, 0xd001);
        Phx(cpu, 0xd002);
        LdaLongX(cpu, 0xd003, CARD_Y_HIGH);
        Tay(cpu, 0xd007);
        LdaLongX(cpu, 0xd008, CARD_X);
        Pha(cpu, 0xd00c);
        /* A hole in one gets the mark. Add the score to the total. */
        LdaAbsX(cpu, 0xd00d, SCORES);
        CmpImm(cpu, 0xd010, HOLE_IN_ONE);
        if (!Bne(cpu, 0xd013)) Iny(cpu, 0xd015);
        Pha(cpu, 0xd016);
        AddAbs(cpu, 0xd017, TOTAL_SCORE);
        StaAbs(cpu, 0xd01b, TOTAL_SCORE);
        Tya(cpu, 0xd01e);
        Xba(cpu, 0xd01f);
        Tay(cpu, 0xd020);
        Pla(cpu, 0xd021);
        Plx(cpu, 0xd022);
        GUEST_CALL(JsrBody(cpu, 0xd023, ScoreNumberCreate));
        Plx(cpu, 0xd026);
        Inx(cpu, 0xd027);
        Inx(cpu, 0xd028);
        Pla(cpu, 0xd029);
        DecA(cpu, 0xd02a);
    } while (Bne(cpu, 0xd02b));
    return Rts(cpu, 0xd02d);
}

/* $83:D02E: A = number of holes. The same for two players, without marks. */
static RecompReturn ScoreCardBothHolesDraw(CpuState *cpu) {
    StzAbs(cpu, 0xd02e, TOTAL_SCORE);
    StzAbs(cpu, 0xd031, TOTAL_SCORE_PLAYER_2);
    Tay(cpu, 0xd034);
    if (!Bne(cpu, 0xd035)) return Rts(cpu, 0xd037);
    LdxImm(cpu, 0xd038, 0);
    do {
        Pha(cpu, 0xd03b);
        Phx(cpu, 0xd03c);
        /* The first player's score. */
        LdaLongX(cpu, 0xd03d, MATCH_Y_HIGH);
        Tay(cpu, 0xd041);
        LdaLongX(cpu, 0xd042, MATCH_X);
        Pha(cpu, 0xd046);
        LdaAbsX(cpu, 0xd047, SCORES);
        Pha(cpu, 0xd04a);
        AddAbs(cpu, 0xd04b, TOTAL_SCORE);
        StaAbs(cpu, 0xd04f, TOTAL_SCORE);
        Tya(cpu, 0xd052);
        Xba(cpu, 0xd053);
        Tay(cpu, 0xd054);
        Pla(cpu, 0xd055);
        Plx(cpu, 0xd056);
        GUEST_CALL(JsrBody(cpu, 0xd057, ScoreNumberCreate));
        Plx(cpu, 0xd05a);
        Phx(cpu, 0xd05b);
        /* The second player's score. */
        LdaLongX(cpu, 0xd05c, MATCH_Y_HIGH_PLAYER_2);
        Tay(cpu, 0xd060);
        LdaLongX(cpu, 0xd061, MATCH_X_PLAYER_2);
        Pha(cpu, 0xd065);
        LdaAbsX(cpu, 0xd066, SCORES_PLAYER_2);
        Pha(cpu, 0xd069);
        AddAbs(cpu, 0xd06a, TOTAL_SCORE_PLAYER_2);
        StaAbs(cpu, 0xd06e, TOTAL_SCORE_PLAYER_2);
        Tya(cpu, 0xd071);
        Xba(cpu, 0xd072);
        Tay(cpu, 0xd073);
        Pla(cpu, 0xd074);
        Plx(cpu, 0xd075);
        GUEST_CALL(JsrBody(cpu, 0xd076, ScoreNumberCreate));
        Plx(cpu, 0xd079);
        Inx(cpu, 0xd07a);
        Inx(cpu, 0xd07b);
        Pla(cpu, 0xd07c);
        DecA(cpu, 0xd07d);
    } while (Bne(cpu, 0xd07e));
    return Rts(cpu, 0xd080);
}

/* $83:D081: A = number and, in the top four bits, its sound; X = x of the last digit and, in
 * the high byte, frames to wait; Y = y and, in the high byte, whether it gets the mark of a
 * hole in one. Create the number's task. */
static RecompReturn ScoreNumberCreate(CpuState *cpu) {
    StaDp(cpu, 0xd081, 0xb6);
    StxDp(cpu, 0xd083, 0xbc);
    StyDp(cpu, 0xd085, 0xbe);
    /* Split the number into digits and blank the leading zeros. */
    AndImm(cpu, 0xd087, 0xfff);
    GUEST_CALL(JslBody(cpu, 0xd08a, 0x83, NumberToDigits));
    GUEST_CALL(JslBody(cpu, 0xd08e, 0x83, NumberBlankZeros));
    GUEST_CALL(CreateTask(cpu, 0xd092, TASK_SCORE_NUMBER));
    /* Ones to TASK_WORD_C, tens to TASK_WORD_A, hundreds to TASK_WORD_B. */
    for (unsigned i = 0; i < 3; ++i) {
        LdaDp(cpu, (uint16_t)(0xd099 + 8 * i), (uint16_t)(0x44 - i));
        AndImm(cpu, (uint16_t)(0xd09b + 8 * i), 0xff);
        StaAbsY(cpu, (uint16_t)(0xd09e + 8 * i), (uint16_t)(TASK_WORD_C - 128 * i));
    }
    /* The place, the delay and the mark from the two bytes of X and Y. */
    LdaDp(cpu, 0xd0b1, 0xbc);
    AndImm(cpu, 0xd0b3, 0xff);
    StaAbsY(cpu, 0xd0b6, TASK_WORD_H);
    LdaDp(cpu, 0xd0b9, 0xbe);
    AndImm(cpu, 0xd0bb, 0xff);
    StaAbsY(cpu, 0xd0be, TASK_WORD_I);
    LdaDp(cpu, 0xd0c1, 0xbc);
    AndImm(cpu, 0xd0c3, 0xff00);
    Xba(cpu, 0xd0c6);
    StaAbsY(cpu, 0xd0c7, TASK_WORD_D);
    LdaDp(cpu, 0xd0ca, 0xbe);
    AndImm(cpu, 0xd0cc, 0xff00);
    StaAbsY(cpu, 0xd0cf, TASK_WORD_E);
    /* The sound: 0 none, 1 a hole, 2 the total. */
    LdaDp(cpu, 0xd0d2, 0xb6);
    AndImm(cpu, 0xd0d4, 0xf000);
    for (unsigned i = 0; i < 4; ++i)
        LsrA(cpu, (uint16_t)(0xd0d7 + i));
    Xba(cpu, 0xd0db);
    StaAbsY(cpu, 0xd0dc, TASK_CLONE_PARENT);
    return Rts(cpu, 0xd0df);
}

/* $83:D0E0: Task $8C, a number on the card. If it has to wait: sleep, play its sound, flash
 * at each digit and draw from eight frames later. Else draw at once. It stays until the
 * tasks are reset. */
static RecompReturn ScoreNumberTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xd0e0, TASK_WORD_F, 0);
    StaAbsY(cpu, 0xd0e6, TASK_WORD_J);
    StaAbsY(cpu, 0xd0e9, TASK_CLONE_NUMBER);
    SetTaskUpdate(cpu, 0xd0ec, 0x83d177);   /* ScoreNumberUpdate */
    /* Without a delay the number is there at once. */
    LdaAbsY(cpu, 0xd0f8, TASK_WORD_D);
    if (!Beq(cpu, 0xd0fb)) {
        JSL_AWAY(0xd0fd, 0x80e445);   /* TaskSleep */
        /* The sound; the total also tells the card that all is shown. */
        LdxAbsY(cpu, 0xd101, TASK_CLONE_PARENT);
        if (!Beq(cpu, 0xd104)) {
            LdaImm(cpu, 0xd106, SOUND_SCORE);
            Dex(cpu, 0xd109);
            if (!Beq(cpu, 0xd10a)) {
                LdaImm(cpu, 0xd10c, SOUND_TOTAL);
                IncAbs(cpu, 0xd10f, TOTAL_SHOWN);
            }
            GUEST_CALL(JslGuest(cpu, 0xd112, 0x80b542));   /* KdcHleSoundEffectPlay */
        }
        /* A flash for each of the three digits. */
        LdyDp(cpu, 0xd116, DP_TASK);
        LdxAbsY(cpu, 0xd118, TASK_WORD_H);
        LdaAbsY(cpu, 0xd11b, TASK_WORD_C);
        GUEST_CALL(JsrBody(cpu, 0xd11e, ScoreDigitFlashCreate));
        LdaAbsY(cpu, 0xd121, TASK_WORD_H);
        SubImm(cpu, 0xd124, DIGIT_WIDTH);
        Tax(cpu, 0xd128);
        LdaAbsY(cpu, 0xd129, TASK_WORD_A);
        GUEST_CALL(JsrBody(cpu, 0xd12c, ScoreDigitFlashCreate));
        LdaAbsY(cpu, 0xd12f, TASK_WORD_H);
        SubImm(cpu, 0xd132, TWO_DIGITS_WIDTH);
        Tax(cpu, 0xd136);
        LdaAbsY(cpu, 0xd137, TASK_WORD_B);
        GUEST_CALL(JsrBody(cpu, 0xd13a, ScoreDigitFlashCreate));
        SLEEP(0xd13d, 7);
    }
    /* From now on the update draws. */
    IncAbsX(cpu, 0xd144, TASK_CLONE_NUMBER);
    LdyDp(cpu, 0xd147, DP_TASK);
    SetAbsY(cpu, 0xd149, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xd14f, 0x83d147);
    return Rtl(cpu, 0xd15b);
    }
}

/* $83:D15C: A = digit, X = x. Create the flash at the place of a digit, at the number's y. */
static RecompReturn ScoreDigitFlashCreate(CpuState *cpu) {
    Phx(cpu, 0xd15c);
    Pha(cpu, 0xd15d);
    GUEST_CALL(CreateTask(cpu, 0xd15e, TASK_SCORE_FLASH));
    Pla(cpu, 0xd165);
    StaAbsY(cpu, 0xd166, TASK_WORD_B);
    Pla(cpu, 0xd169);
    StaAbsY(cpu, 0xd16a, TASK_WORD_C);
    LdxDp(cpu, 0xd16d, DP_TASK);
    LdaAbsX(cpu, 0xd16f, TASK_WORD_I);
    StaAbsY(cpu, 0xd172, TASK_WORD_D);
    Txy(cpu, 0xd175);
    return Rts(cpu, 0xd176);
}

/* $83:D177: Update of the task: draw the three digits, 9 pixels apart, and step and draw the
 * mark of a hole in one 30 pixels left of the last digit. */
static RecompReturn ScoreNumberUpdate(CpuState *cpu) {
    /* The digits, once they are to be seen. */
    LdaAbsY(cpu, 0xd177, TASK_CLONE_NUMBER);
    if (!Beq(cpu, 0xd17a)) {
        LdaAbsY(cpu, 0xd17c, TASK_WORD_H);
        LdxAbsY(cpu, 0xd17f, TASK_WORD_C);
        GUEST_CALL(JsrBody(cpu, 0xd182, ScoreDigitSprite));
        LdaAbsY(cpu, 0xd185, TASK_WORD_H);
        SubImm(cpu, 0xd188, DIGIT_WIDTH);
        LdxAbsY(cpu, 0xd18c, TASK_WORD_A);
        GUEST_CALL(JsrBody(cpu, 0xd18f, ScoreDigitSprite));
        LdaAbsY(cpu, 0xd192, TASK_WORD_H);
        SubImm(cpu, 0xd195, TWO_DIGITS_WIDTH);
        LdxAbsY(cpu, 0xd199, TASK_WORD_B);
        GUEST_CALL(JsrBody(cpu, 0xd19c, ScoreDigitSprite));
    }
    /* Does it have a mark? */
    LdaAbsY(cpu, 0xd19f, TASK_WORD_E);
    if (!Beq(cpu, 0xd1a2)) {
        /* Next picture of the mark when its time is over; zero starts the table again. */
        DecAbsX(cpu, 0xd1a4, TASK_WORD_F);
        if (!Bpl(cpu, 0xd1a7)) {
            LdaAbsY(cpu, 0xd1a9, TASK_WORD_J);
            IncA(cpu, 0xd1ac);
            IncA(cpu, 0xd1ad);
            for (;;) {
                StaAbsY(cpu, 0xd1ae, TASK_WORD_J);
                StaDp(cpu, 0xd1b1, 0xb0);
                LdaAbs(cpu, 0xd1b3, DIGIT_SET);
                LsrA(cpu, 0xd1b6);
                AddDp(cpu, 0xd1b7, 0xb0);
                Tax(cpu, 0xd1ba);
                LdaLongX(cpu, 0xd1bb, MARK_PICTURES);
                if (Bne(cpu, 0xd1bf)) break;
                LdaImm(cpu, 0xd1c1, 0);
                Bra(cpu, 0xd1c4);
            }
            StaAbsY(cpu, 0xd1c6, 0x579c);
            LdaLongX(cpu, 0xd1c9, MARK_TIMES);
            StaAbsY(cpu, 0xd1cd, TASK_WORD_F);
        }
        /* Draw the mark left of the number. */
        LdaAbsY(cpu, 0xd1d0, TASK_CLONE_NUMBER);
        if (!Beq(cpu, 0xd1d3)) {
            LdaAbsY(cpu, 0xd1d5, 0x579c);
            StaDp(cpu, 0xd1d8, 0xc0);
            LdaAbsY(cpu, 0xd1da, TASK_WORD_H);
            SubImm(cpu, 0xd1dd, MARK_DISTANCE);
            StaDp(cpu, 0xd1e1, 0xc2);
            LdaAbsY(cpu, 0xd1e3, TASK_WORD_I);
            Tay(cpu, 0xd1e6);
            LdaImm(cpu, 0xd1e7, 0);
            GUEST_CALL(JslGuest(cpu, 0xd1ea, 0x808b09));   /* KdcSpriteQueueEnqueue */
        }
    }
    return Rtl(cpu, 0xd1ee);
}

/* $83:D1EF: A = x, X = digit, Y = task. Draw a digit of the current set; $A is blank.
 * Returns X = Y = the task. */
static RecompReturn ScoreDigitSprite(CpuState *cpu) {
    StaDp(cpu, 0xd1ef, 0xc2);
    Txa(cpu, 0xd1f1);
    CmpImm(cpu, 0xd1f2, BLANK_DIGIT);
    if (!Bcs(cpu, 0xd1f5)) {
        AslA(cpu, 0xd1f7);
        AddAbs(cpu, 0xd1f8, DIGIT_SET);
        Tax(cpu, 0xd1fc);
        LdaLongX(cpu, 0xd1fd, DIGIT_PICTURES);
        StaDp(cpu, 0xd201, 0xc0);
        LdaAbsY(cpu, 0xd203, TASK_WORD_I);
        Tay(cpu, 0xd206);
        LdaImm(cpu, 0xd207, 0);
        GUEST_CALL(JslGuest(cpu, 0xd20a, 0x808b09));   /* KdcSpriteQueueEnqueue */
        LdyDp(cpu, 0xd20e, DP_TASK);
    }
    Tyx(cpu, 0xd210);
    return Rts(cpu, 0xd211);
}

/* $83:D262: Task $8D: a flash of two pictures, four frames each. Ends at once for a blank
 * digit. */
static RecompReturn ScoreDigitFlashTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xd262, TASK_WORD_B);
    CmpImm(cpu, 0xd265, BLANK_DIGIT);
    if (!Bcs(cpu, 0xd268)) {
        SetTaskUpdate(cpu, 0xd26a, 0x83d296);   /* ScoreDigitFlashDraw */
        /* Bright, then fading. */
        SetAbsY(cpu, 0xd276, TASK_WORD_A, PICTURE_FLASH);
        SLEEP(0xd27c, 3);
        SetAbsY(cpu, 0xd283, TASK_WORD_A, PICTURE_FLASH_FADES);
        SLEEP(0xd289, 3);
    }
    LdyDp(cpu, 0xd290, DP_TASK);
    JmpLong(cpu, 0xd292, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $83:D296: Update of the flash: draw its picture. */
static RecompReturn ScoreDigitFlashDraw(CpuState *cpu) {
    LdaAbsY(cpu, 0xd296, TASK_WORD_A);
    StaDp(cpu, 0xd299, 0xc0);
    LdaAbsY(cpu, 0xd29b, TASK_WORD_C);
    StaDp(cpu, 0xd29e, 0xc2);
    LdaAbsY(cpu, 0xd2a0, TASK_WORD_D);
    Tay(cpu, 0xd2a3);
    LdaImm(cpu, 0xd2a4, 0);
    JmpLong(cpu, 0xd2a7, 0x80);
    return KdcSpriteQueueEnqueue(cpu);
}

/* $83:D3ED: The card after a hole: reset the screen, store the scores, load the card, add
 * the new hole, and let the winner's Kirby (and the loser's) fly past. The rest, $83:D495,
 * waits for a button of the winner's pad. */
static RecompReturn ScoreCardAfterHole(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Blank the screen and load the card. */
    GUEST_CALL(JslBody(cpu, 0xd3ed, 0x80, SceneReset));
    JSL_AWAY(0xd3f1, 0x8084ba);   /* KdcHleBlankWaitLong */
    SetAbs(cpu, 0xd3f5, CARDS_LOADING, 1);
    JSL_AWAY(0xd3fb, 0x83cb48);   /* ScoreCardGraphicsLoad */
    Sep(cpu, 0xd3ff, 0x20);
    LdaImm(cpu, 0xd401, 0x15);
    StaLong(cpu, 0xd403, TM);
    LdaImm(cpu, 0xd407, 0);
    StaLong(cpu, 0xd409, BG12NBA);
    Rep(cpu, 0xd40d, 0x20);
    /* The status bar, the palette and the graphics of the card. */
    LdyImm(cpu, 0xd40f, 1);
    LdaImm(cpu, 0xd412, 1);
    JSL_AWAY(0xd415, 0x80d618);   /* StatusGraphicsLoad */
    LdaImm(cpu, 0xd419, 0x10);
    JSL_AWAY(0xd41c, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0xd420, 9);
    JSL_AWAY(0xd423, 0x80ce45);   /* GraphicsLoad */
    GUEST_CALL(JslBody(cpu, 0xd427, 0x80, SceneryTaskStart));
    /* Store the scores of this hole and show the card with them. */
    GUEST_CALL(JslGuest(cpu, 0xd42b, 0x83d4f6));   /* KdcHleScoreStore */
    LdaAbs(cpu, 0xd42f, HOLE);
    JSR_AWAY(0xd432, 0x83cef9);   /* ScoreCardAddHole */
    /* The Kirbys behave as on a card, not as at the cup. */
    SetAbs(cpu, 0xd435, SCORE_CARD_SHOWN, 1);
    StaAbs(cpu, 0xd43b, CUP_SCENE_KIND);
    StzAbs(cpu, 0xd43e, PLAYER_IN_WATER);
    StzAbs(cpu, 0xd441, 0xd874);
    /* The palette, graphics and colors of the Kirbys. */
    LdaImm(cpu, 0xd444, 2);
    JSL_AWAY(0xd447, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0xd44b, 0xa);
    JSL_AWAY(0xd44e, 0x80ce45);   /* GraphicsLoad */
    GUEST_CALL(CreateTask(cpu, 0xd452, TASK_WINNER_COLORS));
    /* The winner, then the other player. */
    LdaAbs(cpu, 0xd459, HOLE_WINNER);
    GUEST_CALL(JsrBody(cpu, 0xd45c, ScoreCardKirbyCreate));
    LdaAbs(cpu, 0xd45f, TWO_PLAYER);
    if (!Beq(cpu, 0xd462)) {
        LdaAbs(cpu, 0xd464, HOLE_WINNER);
        EorImm(cpu, 0xd467, 1);
        GUEST_CALL(JsrBody(cpu, 0xd46a, ScoreCardKirbyCreate));
    }
    /* All layers at their start, then fade in. */
    StzAbs(cpu, 0xd46d, BG_SCROLL_Y);
    StzAbs(cpu, 0xd470, BG_SCROLL_X);
    SetAbs(cpu, 0xd473, BG2_SCROLL_Y, 0x100);
    StzAbs(cpu, 0xd479, BG2_SCROLL_X);
    StzAbs(cpu, 0xd47c, 0x90);
    StzAbs(cpu, 0xd47f, 0x8e);
    SetAbs(cpu, 0xd482, FADE_REQUEST, FADE_IN);
    JSL_AWAY(0xd488, 0x808fc8);   /* ScreenFadeInWait */
    JSL_AWAY(0xd48c, 0x808f5b);
    LdaAbs(cpu, 0xd490, HOLE_WINNER);
    AslA(cpu, 0xd493);
    Tax(cpu, 0xd494);
    return JumpAway(cpu, 0x83d495);
    }
}

/* $83:D49D: Fade out, stop the sound and free all tasks. */
static RecompReturn ScoreCardLeave(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xd49d, 0x808fd8);   /* ScreenFadeOut */
    Sep(cpu, 0xd4a1, 0x20);
    LdaImm(cpu, 0xd4a3, 2);
    StaLong(cpu, 0xd4a5, BG12NBA);
    Rep(cpu, 0xd4a9, 0x20);
    GUEST_CALL(JslGuest(cpu, 0xd4ab, 0x80b5d6));   /* KdcHleSoundSilence */
    GUEST_CALL(JslBody(cpu, 0xd4af, 0x80, TasksReset));
    GUEST_CALL(JslBody(cpu, 0xd4b3, 0x80, SpritesClear));
    JSL_AWAY(0xd4b7, 0x8084ba);   /* KdcHleBlankWaitLong */
    return Rtl(cpu, 0xd4bb);
    }
}

/* $83:D4BC: A = player. Create his Kirby, the part that follows him and his trail at the
 * place that CAMERA_GOAL_X and CAMERA_GOAL_Y hold. */
static RecompReturn ScoreCardKirbyCreate(CpuState *cpu) {
    /* He himself; clone number = player. */
    StaDp(cpu, 0xd4bc, 0x00);
    LdaImm(cpu, 0xd4be, TASK_CARD_KIRBY);
    LdxAbs(cpu, 0xd4c1, CAMERA_GOAL_X);
    LdyAbs(cpu, 0xd4c4, CAMERA_GOAL_Y);
    GUEST_CALL(JslGuest(cpu, 0xd4c7, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaDp(cpu, 0xd4cb, 0x00);
    StaAbsY(cpu, 0xd4cd, TASK_CLONE_NUMBER);
    StyDp(cpu, 0xd4d0, 0xb8);
    /* The part that goes with him. */
    LdaImm(cpu, 0xd4d2, TASK_CARD_KIRBY_PART);
    LdxAbs(cpu, 0xd4d5, CAMERA_GOAL_X);
    LdyAbs(cpu, 0xd4d8, CAMERA_GOAL_Y);
    GUEST_CALL(JslGuest(cpu, 0xd4db, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaDp(cpu, 0xd4df, 0x00);
    StaAbsY(cpu, 0xd4e1, TASK_CLONE_NUMBER);
    LdaDp(cpu, 0xd4e4, 0xb8);
    StaAbsY(cpu, 0xd4e6, TASK_WORD_B);
    /* His trail. */
    GUEST_CALL(CreateTask(cpu, 0xd4e9, TASK_WINNER_TRAIL));
    LdaDp(cpu, 0xd4f0, 0xb8);
    StaAbsY(cpu, 0xd4f2, TASK_WORD_B);
    return Rts(cpu, 0xd4f5);
}

const KdcRoutine kdc_score_card_routines[] = {
    { 0x83c8dd, 3, 0, ScoreCards, RESUMES(0xc8ea, 0xc8f4, 0xc8f8) },
    { 0x83c9ba, 2, 0, ScoreCardRecordDraw, NULL },
    { 0x83c9ff, 3, 0, ScoreCardAfterCourse, RESUMES(0xca26, 0xca77, 0xcab9, 0xcad0, 0xcad3,
        0xcae0) },
    { 0x83caee, 2, 0, ScoreCardSlideIn, RESUMES(0xcb26) },
    { 0x83cb48, 3, 0, ScoreCardGraphicsLoad, RESUMES(0xcb55) },
    { 0x83cb88, 3, 0, ScoreCardNameLoad, NULL },
    { 0x83ccb3, 3, 0, ScoreCardMemberLoad, RESUMES(0xccc4) },
    { 0x83ce12, 2, 0, ScoreCardCountUp, NULL },
    { 0x83cef9, 2, 0, ScoreCardAddHole, NULL },
    { 0x83cf2e, 2, 0, ScoreCardAddTotal, NULL },
    { 0x83cfb6, 3, 0, ScoreCardHolesDraw, NULL },
    { 0x83cff7, 2, 0, ClearScorecardTotal, NULL },
    { 0x83d02e, 2, 0, ScoreCardBothHolesDraw, NULL },
    { 0x83d081, 2, 0, ScoreNumberCreate, NULL },
    { 0x83d0e0, 3, 0, ScoreNumberTask, RESUMES(0xd101, 0xd144) },
    { 0x83d15c, 2, 0, ScoreDigitFlashCreate, NULL },
    { 0x83d177, 3, 0, ScoreNumberUpdate, NULL },
    { 0x83d1ef, 2, 0, ScoreDigitSprite, NULL },
    { 0x83d262, 3, 0, ScoreDigitFlashTask, RESUMES(0xd283, 0xd290) },
    { 0x83d296, 3, 0, ScoreDigitFlashDraw, NULL },
    { 0x83d3ed, 0, 0, ScoreCardAfterHole, RESUMES(0xd3f5, 0xd3ff, 0xd419, 0xd420, 0xd427, 0xd435,
        0xd44b, 0xd452, 0xd48c, 0xd490) },
    { 0x83d49d, 3, 0, ScoreCardLeave, RESUMES(0xd4a1, 0xd4bb) },
    { 0x83d4bc, 2, 0, ScoreCardKirbyCreate, NULL },
};
const unsigned kdc_score_card_routine_count =
    sizeof(kdc_score_card_routines) / sizeof(kdc_score_card_routines[0]);
