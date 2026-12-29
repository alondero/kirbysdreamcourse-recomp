/* The course select of a two-player match, $83:D535-$83:D845.
 *
 * Four courses in a row; the one in COURSE is lit in its own colors, the others are gray.
 * The upper part shows the tally of the match: wins and losses of both players, and draws.
 * After a course that changed the tally the screen first shows the old numbers, then updates
 * them. The extra courses (EXTRA_COURSES) use the same screen with other palettes. The game
 * starts at the hand-written entry $83:D518 before this range.
 *
 * docs/menus.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_HELD = 0x67, FADE_REQUEST = 0x7f, PALETTES_CHANGED = 0xa0,
    TALLY_TILES = SCREEN_TILES, COURSE_COLOR_PLACES = 0x83d846, COURSE_COLOR_SOURCES = 0x83d847,
    FRAME_COLOR_PLACES = 0x83d848, FRAME_COLOR_SOURCES = 0x83d849, TALLY_DIGITS = 0x94f1aa,
    TALLY_DIGITS_LOWER = 0x94f1be, EXTRA_BACKDROP_COLOR = 0x98d6ba, EXTRA_COURSE_COLORS = 0x98d6bc,
    EXTRA_MORE_COLORS = 0x98d6ca, PICTURE_TILES_UPLOAD = 0xd6d7, DIGIT_TILES_UPLOAD = 0xd6e0,
    PICTURE_TILEMAPS_UPLOAD = 0xd6e9, TALLY_TILES_UPLOAD = 0xd7d8,

    /* Compressed graphics and the palettes. */
    PICTURE_TILES = 0xb825,                 /* bank $8D */
    DIGIT_TILES = 0xf368, PICTURE_TILEMAPS = 0x9a23, /* bank $92 */
    TALLY_TILEMAP = 0xdfa8, SELECT_PALETTES = 0xa729, /* bank $94 */

    /* Direct page. */
    REPEAT_DELAY = 0x40, REPEATING = 0x42, OLD_COURSE = 0x44,
    TENS = 0x43, ONES = 0x44,               /* digits of NumberToDigits */
    DIGIT_SET = 0xb6,

    /* Values. */
    DIGITS_FIRST_COLOR = 0, LEAD_TIE = 2, COURSE_SELECT_LAYOUT = 6, NEXT_REPEAT = 8,
    SOUND_MOVE = 0xd, TASK_ABILITY_PANEL = 0xf, MATCH_COURSES = 0x10, FIRST_REPEAT = 0x1e,
    DIGITS_SECOND_COLOR = 0x28, SOUND_START = 0x35, FRAMES_ONE_SECOND = 0x3c,
    DIGITS_THIRD_COLOR = 0x50, MUSIC_COURSE_SELECT = 0x92, TASK_COURSE_BLINK = 0xa9,
    FADE_IN = 0x101, BUTTONS_FORWARD = 0x110, BUTTONS_START_OR_A = 0x1080,
    BUTTONS_COURSE_SELECT = 0x13b0, BUTTONS_CONFIRM = 0x9080, BRIGHT_COLORS = 0xd59a,
    GRAY_COLORS = 0xd5fa, GRAY_COLORS_EXTRA = 0xd6f8, BRIGHT_COLORS_EXTRA = 0xd720,
};

static RecompReturn MatchTallyDraw(CpuState *cpu);
static RecompReturn MatchTallyNumber(CpuState *cpu);
static RecompReturn MatchTallyDigit(CpuState *cpu);
static RecompReturn MatchCourseHighlight(CpuState *cpu);
static RecompReturn MatchCourseColorsCopy(CpuState *cpu);

/* $83:D535: Show the four courses, let either way of LEFT and RIGHT (or L and R) move, and
 * return with COURSE = $10-$13 or, for the extra courses, $18-$1B after START or A, with the
 * screen blank. */
static RecompReturn MatchCourseSelect(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xd535, SceneReset));
    LdaImm(cpu, 0xd539, COURSE_SELECT_LAYOUT);
    GUEST_CALL(JslBody(cpu, 0xd53c, DisplayLayoutLoad));
    /* The pictures of the courses, the windows and the tilemaps. */
    LdaImm(cpu, 0xd540, 0x8d);
    LdxImm(cpu, 0xd543, PICTURE_TILES);
    JSL_AWAY(0xd546, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xd54a, PICTURE_TILES_UPLOAD));
    LdaImm(cpu, 0xd551, 0x92);
    LdxImm(cpu, 0xd554, DIGIT_TILES);
    JSL_AWAY(0xd557, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xd55b, DIGIT_TILES_UPLOAD));
    LdaImm(cpu, 0xd562, 2);
    JSL_AWAY(0xd565, AT(WindowGraphicsLoad));
    LdaImm(cpu, 0xd569, 0x92);
    LdxImm(cpu, 0xd56c, PICTURE_TILEMAPS);
    JSL_AWAY(0xd56f, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xd573, PICTURE_TILEMAPS_UPLOAD));
    /* All palettes to the copy of the palette memory. */
    LdaImm(cpu, 0xd57a, 0x200);
    LdxImm(cpu, 0xd57d, SELECT_PALETTES);
    LdyImm(cpu, 0xd580, PALETTE_COLORS);
    Phb(cpu, 0xd583);
    Mvn(cpu, 0xd584, 0x94, 0x00);
    Plb(cpu, 0xd587);
    SetAbs(cpu, 0xd588, PALETTES_CHANGED, 3);
    /* The extra courses change the colors of the background and of all four pictures. */
    LdaAbs(cpu, 0xd58e, EXTRA_COURSES);
    if (!Beq(cpu, 0xd591)) {
        LdaLong(cpu, 0xd593, EXTRA_BACKDROP_COLOR);
        StaAbs(cpu, 0xd597, PALETTE_COLORS);
        LdyImm(cpu, 0xd59a, 7);
        LdxImm(cpu, 0xd59d, 0);
        do {
            Phy(cpu, 0xd5a0);
            LdaLongX(cpu, 0xd5a1, EXTRA_COURSE_COLORS);
            StaAbsX(cpu, 0xd5a5, PALETTE_COLORS + 2 * 5);
            Inx(cpu, 0xd5a8);
            Inx(cpu, 0xd5a9);
            Ply(cpu, 0xd5aa);
            Dey(cpu, 0xd5ab);
        } while (Bne(cpu, 0xd5ac));
        for (unsigned i = 0; i < 3; ++i) {
            LdaLong(cpu, (uint16_t)(0xd5ae + 7 * i), (uint32_t)(EXTRA_MORE_COLORS + 2 * i));
            StaAbs(cpu, (uint16_t)(0xd5b2 + 7 * i), (uint16_t)(PALETTE_COLORS + 2 * 0x2b + 2 * i));
        }
        GUEST_CALL(CopyPalette(cpu, 0xd5c3, 0x14, GRAY_COLORS_EXTRA, 0x21));
        GUEST_CALL(CopyPalette(cpu, 0xd5d0, 0x14, GRAY_COLORS_EXTRA + 0x14, 0x31));
    }
    /* All four layers and the sprites, not scrolled. */
    Sep(cpu, 0xd5dd, 0x20);
    LdaImm(cpu, 0xd5df, 0x17);
    StaLong(cpu, 0xd5e1, TM);
    LdaImm(cpu, 0xd5e5, 0x10);
    StaLong(cpu, 0xd5e7, CGWSEL);
    Rep(cpu, 0xd5eb, 0x20);
    for (unsigned i = 0; i < 3; ++i) {
        StzAbs(cpu, (uint16_t)(0xd5ed + 6 * i), (uint16_t)(SCREEN_TOP + 4 * i));
        StzAbs(cpu, (uint16_t)(0xd5f0 + 6 * i), (uint16_t)(SCREEN_LEFT + 4 * i));
    }
    /* Start on the course that was played last. */
    LdaAbs(cpu, 0xd5ff, COURSE);
    AndImm(cpu, 0xd602, 3);
    StaDp(cpu, 0xd605, OLD_COURSE);
    StaAbs(cpu, 0xd607, COURSE);
    StzAbs(cpu, 0xd60a, COURSE_CHOSEN);
    /* Light it and draw the tally as it was. */
    GUEST_CALL(JsrBody(cpu, 0xd60d, MatchCourseHighlight));
    JSR_AWAY(0xd610, AT(MatchTallyLoad));
    /* Both players show ability $C here; the panel tasks read it. */
    SetAbs(cpu, 0xd613, PLAYER_ABILITY, 0xc);
    StaAbs(cpu, 0xd619, PLAYER_2_ABILITY);
    GUEST_CALL(CreateTask(cpu, 0xd61c, TASK_ABILITY_PANEL));
    GUEST_CALL(CreateTask(cpu, 0xd623, TASK_COURSE_BLINK));
    JSL_AWAY(0xd62a, AT(KdcFlowFrameStep));
    SetAbs(cpu, 0xd62e, FADE_REQUEST, FADE_IN);
    GUEST_CALL(PlayMusic(cpu, 0xd634, MUSIC_COURSE_SELECT));
    JSL_AWAY(0xd63b, AT(ScreenFadeInWait));
    /* The first press counts at once. Then show what the last match changed. */
    SetDp(cpu, 0xd63f, REPEAT_DELAY, 1);
    StzDp(cpu, 0xd644, REPEATING);
    JSR_AWAY(0xd646, AT(MatchTallyUpdate));
    for (;;) {
        /* Nothing held: the next press counts at once again. */
        JSL_AWAY(0xd649, AT(KdcFlowFrameStep));
        LdaAbs(cpu, 0xd64d, PAD_HELD);
        AndImm(cpu, 0xd650, BUTTONS_COURSE_SELECT);
        if (!Bne(cpu, 0xd653)) {
            SetDp(cpu, 0xd655, REPEAT_DELAY, 1);
            StzDp(cpu, 0xd65a, REPEATING);
            Bra(cpu, 0xd65c);
            continue;
        }
        /* LEFT and RIGHT, or L and R, move around the four courses. */
        AndImm(cpu, 0xd65e, BUTTONS_START_OR_A);
        if (!Bne(cpu, 0xd661)) {
            DecDp(cpu, 0xd663, REPEAT_DELAY);
            if (Bne(cpu, 0xd665)) continue;
            LdxAbs(cpu, 0xd667, COURSE);
            StxDp(cpu, 0xd66a, OLD_COURSE);
            LdxImm(cpu, 0xd66c, 1);
            LdaAbs(cpu, 0xd66f, PAD_HELD);
            AndImm(cpu, 0xd672, BUTTONS_FORWARD);
            if (!Bne(cpu, 0xd675)) LdxImm(cpu, 0xd677, 0xffff);
            Txa(cpu, 0xd67a);
            AddAbs(cpu, 0xd67b, COURSE);
            AndImm(cpu, 0xd67f, 3);
            StaAbs(cpu, 0xd682, COURSE);
            GUEST_CALL(JsrBody(cpu, 0xd685, MatchCourseHighlight));
            /* Repeat after 30 frames the first time, then after 8. */
            LdaImm(cpu, 0xd688, NEXT_REPEAT);
            LdxDp(cpu, 0xd68b, REPEATING);
            if (!Bne(cpu, 0xd68d)) {
                LdaImm(cpu, 0xd68f, FIRST_REPEAT);
                IncDp(cpu, 0xd692, REPEATING);
            }
            StaDp(cpu, 0xd694, REPEAT_DELAY);
            GUEST_CALL(PlaySound(cpu, 0xd696, SOUND_MOVE));
            Bra(cpu, 0xd69d);
            continue;
        }
        /* START or A, newly pressed, chooses the course. B is in the mask but does not get
         * here by itself. */
        LdaAbs(cpu, 0xd69f, PAD_PRESSED);
        AndImm(cpu, 0xd6a2, BUTTONS_CONFIRM);
        if (!Beq(cpu, 0xd6a5)) break;
    }
    /* TASK_COURSE_BLINK lets the course blink until the screen is dark. */
    IncAbs(cpu, 0xd6a7, COURSE_CHOSEN);
    GUEST_CALL(PlaySound(cpu, 0xd6aa, SOUND_START));
    LdaImm(cpu, 0xd6b1, FRAMES_ONE_SECOND);
    JSL_AWAY(0xd6b4, AT(MenuWaitFrames));
    JSL_AWAY(0xd6b8, AT(ScreenFadeOut));
    /* Match courses are $10-$13 and, for the extra ones, $18-$1B. */
    LdaAbs(cpu, 0xd6bc, COURSE);
    AddImm(cpu, 0xd6bf, MATCH_COURSES);
    LdxAbs(cpu, 0xd6c3, EXTRA_COURSES);
    if (!Beq(cpu, 0xd6c6)) AddImm(cpu, 0xd6c8, 8);
    StaAbs(cpu, 0xd6cc, COURSE);
    AslA(cpu, 0xd6cf);
    StaAbs(cpu, 0xd6d0, COURSE_WORD);
    StzAbs(cpu, 0xd6d3, COURSE_NOT_CHOSEN);
    return Rtl(cpu, 0xd6d6);
    }
}

/* $83:D6FA: If the wins, losses or draws differ from the shown ones: wait a second, draw the
 * new ones and, unless the last match was a draw, let the status bar move three units to the
 * winner. Clears the arguments of that move. */
static RecompReturn MatchTallyUpdate(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Nothing new to show? */
    LdaAbs(cpu, 0xd6fa, MATCH_WINS);
    CmpAbs(cpu, 0xd6fd, MATCH_WINS_SHOWN);
    if (!Bne(cpu, 0xd700)) {
        LdaAbs(cpu, 0xd702, MATCH_WINS_PLAYER_2);
        CmpAbs(cpu, 0xd705, MATCH_WINS_PLAYER_2_SHOWN);
        if (!Bne(cpu, 0xd708)) {
            LdaAbs(cpu, 0xd70a, MATCH_TIES);
            CmpAbs(cpu, 0xd70d, MATCH_TIES_SHOWN);
            if (Beq(cpu, 0xd710)) goto tally_shown;
        }
    }
    /* Let the players see the old numbers for a second. */
    LdaImm(cpu, 0xd712, FRAMES_ONE_SECOND);
    JSL_AWAY(0xd715, AT(MenuWaitFrames));
    for (unsigned i = 0; i < 3; ++i) {
        LdaAbs(cpu, (uint16_t)(0xd719 + 6 * i), (uint16_t)(MATCH_WINS + 2 * i));
        StaAbs(cpu, (uint16_t)(0xd71c + 6 * i), (uint16_t)(MATCH_WINS_SHOWN + 2 * i));
    }
    GUEST_CALL(JsrBody(cpu, 0xd72b, MatchTallyDraw));
    /* The status bar moves towards the winner; not after a draw. */
    LdxAbs(cpu, 0xd72e, MATCH_LEAD);
    CpxImm(cpu, 0xd731, LEAD_TIE);
    if (!Beq(cpu, 0xd734)) {
        SetAbs(cpu, 0xd736, STAR_LEAD_SIZE, 3);
        LdxAbs(cpu, 0xd73c, MATCH_LEAD);
        if (!Beq(cpu, 0xd73f)) LdaImm(cpu, 0xd741, 0xfffd);
        StaAbs(cpu, 0xd744, STAR_LEAD);
        LdxImm(cpu, 0xd747, 1);
        JSL_AWAY(0xd74a, AT(PortraitReactionsRun));
    }
tally_shown:
    StzAbs(cpu, 0xd74e, STAR_LEAD_SIZE);
    StzAbs(cpu, 0xd751, STAR_LEAD);
    StzAbs(cpu, 0xd754, HOLE_STARS);
    StzAbs(cpu, 0xd757, HOLE_STARS_PLAYER_2);
    SetAbs(cpu, 0xd75a, 0xece1, 0xffff);
    return Rts(cpu, 0xd760);
    }
}

/* $83:D761: Decode the tilemap of the tally to TALLY_TILES. Goes on with MatchTallyDraw. */
static RecompReturn MatchTallyLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xd761, 0x94);
    LdxImm(cpu, 0xd764, TALLY_TILEMAP);
    LdyImm(cpu, 0xd767, TALLY_TILES);
    JSL_AWAY(0xd76a, AT(KdcHleCourseStreamDecode));
    return MatchTallyDraw(cpu);
    }
}

/* $83:D76E: Draw the shown wins, losses and draws for both players and queue the upload. One
 * player's losses are the other's wins. */
static RecompReturn MatchTallyDraw(CpuState *cpu) {
    /* Player 1: wins and losses. */
    LdaAbs(cpu, 0xd76e, MATCH_WINS_SHOWN);
    LdxImm(cpu, 0xd771, DIGITS_FIRST_COLOR);
    LdyImm(cpu, 0xd774, 0x610);
    GUEST_CALL(JsrBody(cpu, 0xd777, MatchTallyNumber));
    LdaAbs(cpu, 0xd77a, MATCH_WINS_PLAYER_2_SHOWN);
    LdxImm(cpu, 0xd77d, DIGITS_FIRST_COLOR);
    LdyImm(cpu, 0xd780, 0x616);
    GUEST_CALL(JsrBody(cpu, 0xd783, MatchTallyNumber));
    /* Player 2: the same numbers the other way round. */
    LdaAbs(cpu, 0xd786, MATCH_WINS_PLAYER_2_SHOWN);
    LdxImm(cpu, 0xd789, DIGITS_SECOND_COLOR);
    LdyImm(cpu, 0xd78c, 0x630);
    GUEST_CALL(JsrBody(cpu, 0xd78f, MatchTallyNumber));
    LdaAbs(cpu, 0xd792, MATCH_WINS_SHOWN);
    LdxImm(cpu, 0xd795, DIGITS_SECOND_COLOR);
    LdyImm(cpu, 0xd798, 0x62a);
    GUEST_CALL(JsrBody(cpu, 0xd79b, MatchTallyNumber));
    /* The draws in the middle. */
    LdaAbs(cpu, 0xd79e, MATCH_TIES_SHOWN);
    LdxImm(cpu, 0xd7a1, DIGITS_THIRD_COLOR);
    LdyImm(cpu, 0xd7a4, 0x620);
    GUEST_CALL(JsrBody(cpu, 0xd7a7, MatchTallyNumber));
    GUEST_CALL(QueueUpload(cpu, 0xd7aa, TALLY_TILES_UPLOAD));
    return Rts(cpu, 0xd7b1);
}

/* $83:D7B2: A = number, X = digit set, an offset in the digit tables (0, $28 or $50, one
 * per color), Y = offset of the last digit. Draw two digits. */
static RecompReturn MatchTallyNumber(CpuState *cpu) {
    StxDp(cpu, 0xd7b2, DIGIT_SET);
    GUEST_CALL(JslBody(cpu, 0xd7b4, NumberToDigits));
    LdaDp(cpu, 0xd7b8, ONES);
    GUEST_CALL(JsrBody(cpu, 0xd7ba, MatchTallyDigit));
    LdaDp(cpu, 0xd7bd, TENS);
    return MatchTallyDigit(cpu);
}

/* $83:D7BF: A = digit, DIGIT_SET as above, Y = offset. Draw a digit of two tiles, one above the
 * other, and move Y one tile to the left. Also the second half of MatchTallyNumber. */
static RecompReturn MatchTallyDigit(CpuState *cpu) {
    AndImm(cpu, 0xd7bf, 0xff);
    AslA(cpu, 0xd7c2);
    AddDp(cpu, 0xd7c3, DIGIT_SET);
    Tax(cpu, 0xd7c6);
    LdaLongX(cpu, 0xd7c7, TALLY_DIGITS);
    StaAbsY(cpu, 0xd7cb, TALLY_TILES);
    LdaLongX(cpu, 0xd7ce, TALLY_DIGITS_LOWER);
    StaAbsY(cpu, 0xd7d2, TALLY_TILES_LOWER);
    Dey(cpu, 0xd7d5);
    Dey(cpu, 0xd7d6);
    return Rts(cpu, 0xd7d7);
}

/* $83:D7E1: X, Y = palettes for the normal and the extra courses. Copy the colors of the
 * course in COURSE; the blinking of the chosen course uses it. */
RecompReturn MatchCourseColors(CpuState *cpu) {
    LdaAbs(cpu, 0xd7e1, COURSE);
    GUEST_CALL(JsrBody(cpu, 0xd7e4, MatchCourseColorsCopy));
    return Rtl(cpu, 0xd7e7);
}

/* $83:D7E8: Give the old course in OLD_COURSE its gray colors and the one in COURSE its
 * bright ones. */
static RecompReturn MatchCourseHighlight(CpuState *cpu) {
    LdaDp(cpu, 0xd7e8, OLD_COURSE);
    LdxImm(cpu, 0xd7ea, GRAY_COLORS);
    LdyImm(cpu, 0xd7ed, GRAY_COLORS_EXTRA);
    GUEST_CALL(JsrBody(cpu, 0xd7f0, MatchCourseColorsCopy));
    LdaAbs(cpu, 0xd7f3, COURSE);
    LdxImm(cpu, 0xd7f6, BRIGHT_COLORS);
    LdyImm(cpu, 0xd7f9, BRIGHT_COLORS_EXTRA);
    JmpAbs(cpu, 0xd7fc);
    return MatchCourseColorsCopy(cpu);
}

/* $83:D7FF: A = course (0-3), X, Y = palettes for the normal and the extra courses. Copy the
 * ten bytes of the course's picture and the fourteen of its frame, at the places of the
 * table COURSE_COLOR_PLACES. */
static RecompReturn MatchCourseColorsCopy(CpuState *cpu) {
    enum { NORMAL_COLORS = 0x00, PICTURE_COLORS = 0x02, TABLE_ENTRY = 0xba };
    AslA(cpu, 0xd7ff);
    AslA(cpu, 0xd800);
    StaDp(cpu, 0xd801, TABLE_ENTRY);
    StxDp(cpu, 0xd803, NORMAL_COLORS);
    LdxAbs(cpu, 0xd805, EXTRA_COURSES);
    if (!Bne(cpu, 0xd808)) LdyDp(cpu, 0xd80a, NORMAL_COLORS);
    StyDp(cpu, 0xd80c, PICTURE_COLORS);
    /* The picture of the course. */
    Tax(cpu, 0xd80e);
    LdaLongX(cpu, 0xd80f, COURSE_COLOR_PLACES);
    AndImm(cpu, 0xd813, 0xff);
    Tay(cpu, 0xd816);
    LdaLongX(cpu, 0xd817, COURSE_COLOR_SOURCES);
    AndImm(cpu, 0xd81b, 0xff);
    AddDp(cpu, 0xd81e, PICTURE_COLORS);
    Tax(cpu, 0xd821);
    LdaImm(cpu, 0xd822, 0xa);
    GUEST_CALL(JslGuest(cpu, 0xd825, AT(KdcHlePaletteCopy)));
    /* Its frame; the same for normal and extra courses. */
    LdxDp(cpu, 0xd829, TABLE_ENTRY);
    LdaLongX(cpu, 0xd82b, FRAME_COLOR_PLACES);
    AndImm(cpu, 0xd82f, 0xff);
    Tay(cpu, 0xd832);
    LdaLongX(cpu, 0xd833, FRAME_COLOR_SOURCES);
    AndImm(cpu, 0xd837, 0xff);
    AddDp(cpu, 0xd83a, NORMAL_COLORS);
    Tax(cpu, 0xd83d);
    LdaImm(cpu, 0xd83e, 0xe);
    GUEST_CALL(JslGuest(cpu, 0xd841, AT(KdcHlePaletteCopy)));
    return Rts(cpu, 0xd845);
}

const KdcRoutine kdc_match_course_select_routines[] = {
    { 0x83d535, 3, 0, MatchCourseSelect, RESUMES(0xd54a, 0xd55b, 0xd569, 0xd573, 0xd613, 0xd62e,
        0xd63f, 0xd649, 0xd64d, 0xd6b8, 0xd6bc) },
    { 0x83d6fa, 2, 0, MatchTallyUpdate, RESUMES(0xd719, 0xd74e) },
    { 0x83d761, 2, 0, MatchTallyLoad, NULL },
    { 0x83d76e, 2, 0, MatchTallyDraw, NULL },
    { 0x83d7b2, 2, 0, MatchTallyNumber, NULL },
    { 0x83d7bf, 2, 0, MatchTallyDigit, NULL },
    { 0x83d7e1, 3, 0, MatchCourseColors, NULL },
    { 0x83d7e8, 2, 0, MatchCourseHighlight, NULL },
    { 0x83d7ff, 2, 0, MatchCourseColorsCopy, NULL },
};
const unsigned kdc_match_course_select_routine_count =
    sizeof(kdc_match_course_select_routines) / sizeof(kdc_match_course_select_routines[0]);
