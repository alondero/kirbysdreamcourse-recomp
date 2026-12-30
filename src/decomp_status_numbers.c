/* The contents of the status bar: energy, numbers and stars, $83:AA05-$83:B180.
 *
 * The bar is a block of tiles at STATUS_BAR_TILES that is uploaded when the bar is shown. With one
 * player it holds the energy, the hole, the number of the shot and the lives; with two
 * players the energy of both and their stars in all. The stars of the hole being played
 * stand outside the bar, in columns at both edges of the screen: a large star for five, a
 * small one for each that is left over.
 *
 * At the end of a two-player hole the stars of the columns are added to the totals one by
 * one. The task that shows and hides the bar is in src/decomp_status_bar.c.
 *
 * docs/status-numbers.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"
#include "flow_points.h"

enum {
    /* Memory and tables. */
    WINDOW_HDMA_BANK = WINDOW_HDMA + 4,
    /* The bar, six rows of 32 tiles; its version for events with two players; and the scenery
     * behind it, which comes from the bottom of the screen. */
    STATUS_BAR_TILES = 0xe2dc, EVENT_BAR_TILES = STATUS_BAR_TILES + 0x180,
    BAR_SCENERY = STATUS_BAR_TILES + 0x300, SCREEN_UNDER_BAR = SCREEN_TILES + 0x15 * 0x40,
    /* The star columns: two of 20 tiles for player 1, then two for player 2. */
    STAR_COLUMN_BYTES = 0x28, STAR_COLUMNS = 0xe9dc,
    STAR_COLUMNS_PLAYER_2 = STAR_COLUMNS + 2 * STAR_COLUMN_BYTES,
    ENERGY_BARS = 0x83ad00, STAR_COLUMN_PLACES = 0x83ae29,
    STATUS_BAR_UPLOAD = 0xb096, EVENT_BAR_UPLOAD = 0xb09f, STAR_COLUMNS_UPLOAD = 0xaea0,
    STAR_COLUMNS_UPLOAD_PLAYER_2 = 0xaeb1, EVENT_BAR_WINDOW = 0xaf6c, /* HDMA list */
    /* Compressed tilemaps of the bar, bank $94. */
    SOLO_BAR = 0xefcb, VERSUS_BARS = 0xed7e,
    /* Tiles of the digits, by style. */
    LIFE_DIGITS = 0x8dffe6, SHOT_DIGITS = 0x8affcb, HOLE_DIGITS = 0x94f456,
    STAR_DIGITS = 0x94f406, STAR_DIGITS_LOWER = 0x94f41a, STAR_DIGITS_PLAYER_2 = 0x94f42e,
    STAR_DIGITS_LOWER_PLAYER_2 = 0x94f442,
    /* Tiles of the energy. */
    ENERGY_BAR_PICTURES = 0x94ef17, FULL_POINT = 0x8cffe1, EMPTY_POINT = 0x8cffe7,
    FULL_POINT_PLAYER_2 = 0x8cffed, EMPTY_POINT_PLAYER_2 = 0x8cfff3,
    /* Tiles of a large and a small star, bank $91. */
    STARS_PLAYER_1 = 0xffe0, STARS_PLAYER_2 = 0xfff0,

    /* Direct page: the digits of a number, a byte each, and how to draw them. */
    TEN_THOUSANDS = 0x40, THOUSANDS = 0x41, HUNDREDS = 0x42, TENS = 0x43, ONES = 0x44,
    DIGITS_LEFT = 0xb0, DIGIT_STYLE = 0xba,
    /* Direct page: a star column being drawn. */
    STAR_TILES = 0xbc, STAR_TILES_BANK = 0xbe, STAR_COLUMN = 0xb8,

    /* The jump tables by style of the ones, tens and hundreds. */
    STYLES_ONES = 0xaacb, STYLES_TENS = 0xaae9, STYLES_HUNDREDS = 0xab07,
    /* From a tile in a tilemap to its neighbors. */
    RIGHT = 2, BELOW = 0x40, BELOW_RIGHT = 0x42,

    /* The words of a reaction task: 1 until the face has settled, player offset, and in the
     * second of two tasks the first one. */
    REACTION_RUNS = TASK_WORD_A, REACTION_PLAYER = TASK_WORD_B, FIRST_REACTION = TASK_WORD_D,

    /* Values. */
    STYLE_LIVES = 0, STYLE_SHOTS = 2, STYLE_HOLE = 4, STYLE_STARS = 6, STYLE_STARS_PLAYER_2 = 8,
    DIGIT_BLANK = 0xa, TASK_STATUS_BAR = 0xe, SOUND_ENERGY_LOST = 0x10,
    TASK_PORTRAIT_REACTION = 0x11, SOUND_STAR_COUNTED = 0x51, SOUND_ENERGY_GAINED = 0x52,
    EVENT_LOSS = 0x100,
};

static RecompReturn StarColumnDraw(CpuState *cpu);
static RecompReturn StarColumnDrawOne(CpuState *cpu);
static RecompReturn StarColumnsClear(CpuState *cpu);
static RecompReturn StarsCountUp(CpuState *cpu);

/* $83:AA05: At the start of a hole. Decode the bar for one or two players over the bottom of
 * the scenery, fill it in, and start its task ($0E). */
static RecompReturn StatusBarOpen(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The bar has its own tiles for one and for two players. */
    LdaImm(cpu, 0xaa05, 0x94);
    LdxImm(cpu, 0xaa08, SOLO_BAR);
    LdyAbs(cpu, 0xaa0b, TWO_PLAYER);
    if (!Beq(cpu, 0xaa0e)) {
        LdaImm(cpu, 0xaa10, 0x94);
        LdxImm(cpu, 0xaa13, VERSUS_BARS);
    }
    LdyImm(cpu, 0xaa16, STATUS_BAR_TILES);
    JSL_AWAY(0xaa19, AT(KdcHleCourseStreamDecode));
    LdaImm(cpu, 0xaa1d, 9);
    JSL_AWAY(0xaa20, AT(PaletteLoad));
    /* Fill empty tiles with the scenery behind them, in both versions of the bar, and keep a
     * copy of it. */
    LdxImm(cpu, 0xaa24, 0);
    do {
        LdaAbsX(cpu, 0xaa27, SCREEN_UNDER_BAR);
        LdyAbsX(cpu, 0xaa2a, STATUS_BAR_TILES);
        if (!Bne(cpu, 0xaa2d)) StaAbsX(cpu, 0xaa2f, STATUS_BAR_TILES);
        LdyAbsX(cpu, 0xaa32, EVENT_BAR_TILES);
        if (!Bne(cpu, 0xaa35)) StaAbsX(cpu, 0xaa37, EVENT_BAR_TILES);
        LdyAbsX(cpu, 0xaa3a, BAR_SCENERY);
        StaAbsX(cpu, 0xaa3d, BAR_SCENERY);
        Inx(cpu, 0xaa40);
        Inx(cpu, 0xaa41);
        CpxImm(cpu, 0xaa42, 0x180);
    } while (Bne(cpu, 0xaa45));
    /* Take what lies under the star columns before any star is drawn. */
    GUEST_CALL(JslBody(cpu, 0xaa47, StarColumnsClear));
    GUEST_CALL(CreateTask(cpu, 0xaa4b, TASK_STATUS_BAR));
    JSL_AWAY(0xaa52, AT(StatusBarText));
    return Rtl(cpu, 0xaa56);
    }
}

/* $83:AA57: A = number, up to 32767. TEN_THOUSANDS to ONES = its five decimal digits, one
 * byte each. A negative number is first halved as an unsigned one. */
RecompReturn NumberToDigits(CpuState *cpu) {
    /* The last loop leaves the ones. */
    CmpImm(cpu, 0xaa57, 0);
    if (!Bpl(cpu, 0xaa5a)) LsrA(cpu, 0xaa5c);
    StzDp(cpu, 0xaa5d, TEN_THOUSANDS);
    StzDp(cpu, 0xaa5f, HUNDREDS);
    StzDp(cpu, 0xaa61, ONES);
    /* Ten thousands. */
    Sec(cpu, 0xaa63);
    Bra(cpu, 0xaa64);
    goto ten_thousands;
    do {
        IncDp(cpu, 0xaa66, TEN_THOUSANDS);
    ten_thousands:
        SbcImm(cpu, 0xaa68, 0x2710);
    } while (Bcs(cpu, 0xaa6b));
    AdcImm(cpu, 0xaa6d, 0x2710);
    /* Thousands. */
    Sec(cpu, 0xaa70);
    Bra(cpu, 0xaa71);
    goto thousands;
    do {
        IncDp(cpu, 0xaa73, THOUSANDS);
    thousands:
        SbcImm(cpu, 0xaa75, 0x3e8);
    } while (Bcs(cpu, 0xaa78));
    AdcImm(cpu, 0xaa7a, 0x3e8);
    /* Hundreds. */
    Sec(cpu, 0xaa7d);
    Bra(cpu, 0xaa7e);
    goto hundreds;
    do {
        IncDp(cpu, 0xaa80, HUNDREDS);
    hundreds:
        SbcImm(cpu, 0xaa82, 0x64);
    } while (Bcs(cpu, 0xaa85));
    AdcImm(cpu, 0xaa87, 0x64);
    /* Tens; what is left is the ones. */
    Sec(cpu, 0xaa8a);
    Bra(cpu, 0xaa8b);
    goto tens;
    do {
        IncDp(cpu, 0xaa8d, TENS);
    tens:
        SbcImm(cpu, 0xaa8f, 0xa);
    } while (Bcs(cpu, 0xaa92));
    AdcImm(cpu, 0xaa94, 0xa);
    StaDp(cpu, 0xaa97, ONES);
    return Rtl(cpu, 0xaa99);
}

/* $83:AA9A: Replace the leading zeros in TEN_THOUSANDS to TENS by $0A, a blank. The last
 * digit stays. */
RecompReturn NumberBlankZeros(CpuState *cpu) {
    Php(cpu, 0xaa9a);
    Sep(cpu, 0xaa9b, 0x30);
    /* Stop at the first digit that is not zero. */
    LdxDp(cpu, 0xaa9d, TEN_THOUSANDS);
    if (!Bne(cpu, 0xaa9f)) {
        LdaImm(cpu, 0xaaa1, DIGIT_BLANK);
        StaDp(cpu, 0xaaa3, TEN_THOUSANDS);
        LdxDp(cpu, 0xaaa5, THOUSANDS);
        if (!Bne(cpu, 0xaaa7)) {
            StaDp(cpu, 0xaaa9, THOUSANDS);
            LdxDp(cpu, 0xaaab, HUNDREDS);
            if (!Bne(cpu, 0xaaad)) {
                StaDp(cpu, 0xaaaf, HUNDREDS);
                LdxDp(cpu, 0xaab1, TENS);
                if (!Bne(cpu, 0xaab3)) StaDp(cpu, 0xaab5, TENS);
            }
        }
    }
    Plp(cpu, 0xaab7);
    return Rtl(cpu, 0xaab8);
}

/* $83:AAB9: TEN_THOUSANDS to ONES = digits, A = how many to draw, X = style (0, 2, ... 8), Y
 * = place of the last digit in bank $7E. Draws from right to left; each style routine returns
 * to the step after it. */
static RecompReturn NumberDraw(CpuState *cpu) {
    StaDp(cpu, 0xaab9, DIGITS_LEFT);
    StxDp(cpu, 0xaabb, DIGIT_STYLE);
    /* Return to the next digit. */
    LdaImm(cpu, 0xaabd, (uint16_t)(AT(NumberDrawTens) - 1));
    Pha(cpu, 0xaac0);
    LdaDp(cpu, 0xaac1, ONES);
    AndImm(cpu, 0xaac3, 0xff);
    LdxDp(cpu, 0xaac6, DIGIT_STYLE);
    return JmpTableAway(cpu, 0xaac8, STYLES_ONES);
}

/* $83:AAD5: After the last digit: draw the tens if more digits are wanted, else return to
 * the caller of NumberDraw. */
static RecompReturn NumberDrawTens(CpuState *cpu) {
    DecDp(cpu, 0xaad5, DIGITS_LEFT);
    if (!Beq(cpu, 0xaad7)) {
        Dey(cpu, 0xaad9);
        Dey(cpu, 0xaada);
         LdaImm(cpu, 0xaadb, (uint16_t)(AT(NumberDrawHundreds) - 1));
        Pha(cpu, 0xaade);
        LdaDp(cpu, 0xaadf, TENS);
        AndImm(cpu, 0xaae1, 0xff);
        LdxDp(cpu, 0xaae4, DIGIT_STYLE);
        return JmpTableAway(cpu, 0xaae6, STYLES_TENS);
    }
    return Rtl(cpu, 0xab4d);
}

/* $83:AAF3: After the tens: the same for the hundreds. The game never draws more than two
 * digits here, so the two steps after this one are not used. */
static RecompReturn NumberDrawHundreds(CpuState *cpu) {
    enum { DRAW_THOUSANDS = 0xab11 };
    DecDp(cpu, 0xaaf3, DIGITS_LEFT);
    if (Beq(cpu, 0xaaf5)) return Rtl(cpu, 0xab4d);
    Dey(cpu, 0xaaf7);
    Dey(cpu, 0xaaf8);
    LdaImm(cpu, 0xaaf9, DRAW_THOUSANDS - 1);
    Pha(cpu, 0xaafc);
    LdaDp(cpu, 0xaafd, HUNDREDS);
    AndImm(cpu, 0xaaff, 0xff);
    LdxDp(cpu, 0xab02, DIGIT_STYLE);
    return JmpTableAway(cpu, 0xab04, STYLES_HUNDREDS);
}

/* $83:AB4E: Style 0, the lives: A = digit, Y = place. One tile. */
static RecompReturn NumberStyleOneTile(CpuState *cpu) {
    LdaWordTable(cpu, 0xab4e, LIFE_DIGITS);
    StaAbsY(cpu, 0xab54, 0x00);
    return Rts(cpu, 0xab57);
}

/* $83:AB58: Style 2, the number of the shot: two tiles, one above the other. */
static RecompReturn NumberStyleShots(CpuState *cpu) {
    AslA(cpu, 0xab58);
    LdaWordTable(cpu, 0xab59, SHOT_DIGITS);
    StaAbsY(cpu, 0xab5f, 0x00);
    LdaLongX(cpu, 0xab62, SHOT_DIGITS + 2);
    StaAbsY(cpu, 0xab66, BELOW);
    return Rts(cpu, 0xab69);
}

/* $83:AB6A: Style 4, the number of the hole: two by two tiles. */
static RecompReturn NumberStyleHole(CpuState *cpu) {
    AslA(cpu, 0xab6a);
    AslA(cpu, 0xab6b);
    LdaWordTable(cpu, 0xab6c, HOLE_DIGITS);
    StaAbsY(cpu, 0xab72, 0x00);
    LdaLongX(cpu, 0xab75, HOLE_DIGITS + 2);
    StaAbsY(cpu, 0xab79, RIGHT);
    LdaLongX(cpu, 0xab7c, HOLE_DIGITS + 4);
    StaAbsY(cpu, 0xab80, BELOW);
    LdaLongX(cpu, 0xab83, HOLE_DIGITS + 6);
    StaAbsY(cpu, 0xab87, BELOW_RIGHT);
    return Rts(cpu, 0xab8a);
}

/* $83:AB8B: Style 6, the total of player 1's stars: two tiles, one above the other. */
static RecompReturn NumberStyleStars(CpuState *cpu) {
    LdaWordTable(cpu, 0xab8b, STAR_DIGITS);
    StaAbsY(cpu, 0xab91, 0x00);
    LdaLongX(cpu, 0xab94, STAR_DIGITS_LOWER);
    StaAbsY(cpu, 0xab98, BELOW);
    return Rts(cpu, 0xab9b);
}

/* $83:AB9C: Style 8, the total of player 2's stars, in the colors of player 2. */
static RecompReturn NumberStyleStarsPlayer2(CpuState *cpu) {
    LdaWordTable(cpu, 0xab9c, STAR_DIGITS_PLAYER_2);
    StaAbsY(cpu, 0xaba2, 0x00);
    LdaLongX(cpu, 0xaba5, STAR_DIGITS_LOWER_PLAYER_2);
    StaAbsY(cpu, 0xaba9, BELOW);
    return Rts(cpu, 0xabac);
}

/* $83:ABDD: A = player word, plus $100 for a loss. Take one point of energy away, or add
 * one; with a sound. Energy does not go below zero. */
RecompReturn EnergyChange(CpuState *cpu) {
    enum { EVENT = 0xb6 };
    KDC_FLOW_POINT(cpu, 0xabdd);
    StaDp(cpu, 0xabdd, EVENT);
    AndImm(cpu, 0xabdf, 0xff);
    Tax(cpu, 0xabe2);
    LdaDp(cpu, 0xabe3, EVENT);
    AndImm(cpu, 0xabe5, EVENT_LOSS);
    if (Beq(cpu, 0xabe8)) return EnergyGain(cpu);
    /* A loss. */
    Bra(cpu, 0xabea);
    LdaAbsX(cpu, 0xac0c, PLAYER_ENERGY);
    DecA(cpu, 0xac0f);
    if (!Bmi(cpu, 0xac10)) {
        StaAbsX(cpu, 0xac12, PLAYER_ENERGY);
        GUEST_CALL(PlaySound(cpu, 0xac15, SOUND_ENERGY_LOST));
    }
    return Rtl(cpu, 0xac1c);
}

/* $83:ABEC: X = player word. Add one point of energy with a sound, up to 4 with one player
 * or 6 with two. */
RecompReturn EnergyGain(CpuState *cpu) {
    enum { LIMIT = 0xb6 };
    /* One more than the most he can have. */
    LdyImm(cpu, 0xabec, 5);
    LdaAbs(cpu, 0xabef, TWO_PLAYER);
    if (!Beq(cpu, 0xabf2)) LdyImm(cpu, 0xabf4, 7);
    StyDp(cpu, 0xabf7, LIMIT);
    LdaAbsX(cpu, 0xabf9, PLAYER_ENERGY);
    IncA(cpu, 0xabfc);
    CmpDp(cpu, 0xabfd, LIMIT);
    if (!Bcs(cpu, 0xabff)) {
        StaAbsX(cpu, 0xac01, PLAYER_ENERGY);
        GUEST_CALL(PlaySound(cpu, 0xac04, SOUND_ENERGY_GAINED));
    }
    return Rtl(cpu, 0xac0b);
}

/* $83:AD0A: Draw the numbers of the bar: lives, shot and hole with one player, both totals
 * of stars with two. */
static RecompReturn StatusBarNumbers(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xad0a, TWO_PLAYER);
    if (!Bne(cpu, 0xad0d)) {
        /* One player: the lives, */
        LdaAbs(cpu, 0xad0f, LIVES);
        GUEST_CALL(JslBody(cpu, 0xad12, NumberToDigits));
        LdaImm(cpu, 0xad16, 2);
        LdxImm(cpu, 0xad19, STYLE_LIVES);
        LdyImm(cpu, 0xad1c, STATUS_BAR_TILES + 0x134);
        JSL_AWAY(0xad1f, AT(NumberDraw));
        /* the number of the shot, */
        LdaAbs(cpu, 0xad23, SHOT_NUMBER);
        GUEST_CALL(JslBody(cpu, 0xad26, NumberToDigits));
        LdaImm(cpu, 0xad2a, 2);
        LdxImm(cpu, 0xad2d, STYLE_SHOTS);
        LdyImm(cpu, 0xad30, STATUS_BAR_TILES + 0xe4);
        JSL_AWAY(0xad33, AT(NumberDraw));
        /* and the hole, a single digit. */
        LdaAbs(cpu, 0xad37, HOLE);
        StaDp(cpu, 0xad3a, ONES);
        LdaImm(cpu, 0xad3c, 1);
        LdxImm(cpu, 0xad3f, STYLE_HOLE);
        LdyImm(cpu, 0xad42, STATUS_BAR_TILES + 0xdc);
        return JmlBody(cpu, 0xad45, NumberDraw);
    }
    /* Two players: the stars of the match so far. */
    LdaAbs(cpu, 0xad49, TOTAL_SCORE);
    GUEST_CALL(JslBody(cpu, 0xad4c, NumberToDigits));
    LdaImm(cpu, 0xad50, 2);
    LdxImm(cpu, 0xad53, STYLE_STARS);
    LdyImm(cpu, 0xad56, STATUS_BAR_TILES + 0x58);
    JSL_AWAY(0xad59, AT(NumberDraw));
    LdaAbs(cpu, 0xad5d, TOTAL_SCORE_PLAYER_2);
    GUEST_CALL(JslBody(cpu, 0xad60, NumberToDigits));
    LdaImm(cpu, 0xad64, 2);
    LdxImm(cpu, 0xad67, STYLE_STARS_PLAYER_2);
    LdyImm(cpu, 0xad6a, STATUS_BAR_TILES + 0x68);
    return JmlBody(cpu, 0xad6d, NumberDraw);
    }
}

/* $83:AD71: With two players: put the scenery back into the copy of the columns and draw the
 * stars of this hole over it, for each player the stars collected plus those from the last
 * foe. */
RecompReturn BuildTwoPlayerStarColumns(CpuState *cpu) {
    LdaAbs(cpu, 0xad71, TWO_PLAYER);
    if (!Bne(cpu, 0xad74)) return Rtl(cpu, 0xad76);
    GUEST_CALL(JslBody(cpu, 0xad77, StarColumnsClear));
    /* Player 1, at the left edge. */
    SetDp(cpu, 0xad7b, STAR_TILES_BANK, 0x91);
    SetDp(cpu, 0xad80, STAR_TILES, STARS_PLAYER_1);
    SetDp(cpu, 0xad85, STAR_COLUMN, STAR_COLUMNS);
    LdaAbs(cpu, 0xad8a, PLAYER_STARS);
    AddAbs(cpu, 0xad8d, GOAL_STARS);
    GUEST_CALL(JsrBody(cpu, 0xad91, StarColumnDraw));
    /* Player 2, at the right edge. */
    SetDp(cpu, 0xad94, STAR_TILES_BANK, 0x91);
    SetDp(cpu, 0xad99, STAR_TILES, STARS_PLAYER_2);
    SetDp(cpu, 0xad9e, STAR_COLUMN, STAR_COLUMNS_PLAYER_2);
    LdaAbs(cpu, 0xada3, OTHER_PLAYER_STARS);
    AddAbs(cpu, 0xada6, OTHER_GOAL_STARS);
    GUEST_CALL(JsrBody(cpu, 0xadaa, StarColumnDraw));
    return Rtl(cpu, 0xadad);
}

/* $83:ADAE: A = stars, STAR_COLUMN = column in the copy, STAR_TILES = tiles. Draw one large
 * star for each five and then one small star for each that is left. */
static RecompReturn StarColumnDraw(CpuState *cpu) {
    enum { SMALL_STARS = 0xb2, LARGE_STARS = 0xb4, ALL_STARS = 0xb6 };
    StaDp(cpu, 0xadae, ALL_STARS);
    StzDp(cpu, 0xadb0, LARGE_STARS);
    for (;;) {
        /* Divide by five. */
        SubImm(cpu, 0xadb2, 5);
        if (Bmi(cpu, 0xadb6)) break;
        IncDp(cpu, 0xadb8, LARGE_STARS);
        Bra(cpu, 0xadba);
    }
    AddImm(cpu, 0xadbc, 5);
    StaDp(cpu, 0xadc0, SMALL_STARS);
    /* The large stars at the top. */
    LdxImm(cpu, 0xadc2, 0);
    for (;;) {
        DecDp(cpu, 0xadc5, LARGE_STARS);
        if (Bmi(cpu, 0xadc7)) break;
        GUEST_CALL(JsrBody(cpu, 0xadc9, StarColumnDrawOne));
        Bra(cpu, 0xadcc);
    }
    /* The small stars use the next four tiles. */
    LdaDp(cpu, 0xadce, STAR_TILES);
    AddImm(cpu, 0xadd0, 8);
    StaDp(cpu, 0xadd4, STAR_TILES);
    for (;;) {
        DecDp(cpu, 0xadd6, SMALL_STARS);
        if (Bmi(cpu, 0xadd8)) break;
        GUEST_CALL(JsrBody(cpu, 0xadda, StarColumnDrawOne));
        Bra(cpu, 0xaddd);
    }
    return Rts(cpu, 0xaddf);
}

/* $83:ADE0: X = place in the table of offsets, STAR_TILES = tiles, STAR_COLUMN = column. Draw
 * one star of two by two tiles and move X on to the next place. */
static RecompReturn StarColumnDrawOne(CpuState *cpu) {
    /* Upper left, upper right, lower left, lower right. */
    LdaLongX(cpu, 0xade0, STAR_COLUMN_PLACES);
    AndImm(cpu, 0xade4, 0xff);
    Tay(cpu, 0xade7);
    LdaDpLong(cpu, 0xade8, STAR_TILES);
    StaDpIndY(cpu, 0xadea, STAR_COLUMN);
    IncDp(cpu, 0xadec, STAR_TILES);
    IncDp(cpu, 0xadee, STAR_TILES);
    LdaLongX(cpu, 0xadf0, STAR_COLUMN_PLACES + 1);
    AndImm(cpu, 0xadf4, 0xff);
    Tay(cpu, 0xadf7);
    LdaDpLong(cpu, 0xadf8, STAR_TILES);
    StaDpIndY(cpu, 0xadfa, STAR_COLUMN);
    IncDp(cpu, 0xadfc, STAR_TILES);
    IncDp(cpu, 0xadfe, STAR_TILES);
    LdaLongX(cpu, 0xae00, STAR_COLUMN_PLACES + 2);
    AndImm(cpu, 0xae04, 0xff);
    Tay(cpu, 0xae07);
    LdaDpLong(cpu, 0xae08, STAR_TILES);
    StaDpIndY(cpu, 0xae0a, STAR_COLUMN);
    IncDp(cpu, 0xae0c, STAR_TILES);
    IncDp(cpu, 0xae0e, STAR_TILES);
    LdaLongX(cpu, 0xae10, STAR_COLUMN_PLACES + 3);
    AndImm(cpu, 0xae14, 0xff);
    Tay(cpu, 0xae17);
    LdaDpLong(cpu, 0xae18, STAR_TILES);
    StaDpIndY(cpu, 0xae1a, STAR_COLUMN);
    /* The same tiles for the next star. */
    LdaDp(cpu, 0xae1c, STAR_TILES);
    SubImm(cpu, 0xae1e, 6);
    StaDp(cpu, 0xae22, STAR_TILES);
    for (unsigned i = 0; i < 4; ++i)
        Inx(cpu, (uint16_t)(0xae24 + i));
    return Rts(cpu, 0xae28);
}

/* $83:AE51: Copy the 20 rows of scenery under the star columns, two tiles wide at each edge
 * of the screen, to the copy that is uploaded. */
static RecompReturn StarColumnsClear(CpuState *cpu) {
    /* Start one row below the top of the screen. */
    LdyImm(cpu, 0xae51, 0x40);
    LdxImm(cpu, 0xae54, 0);
    LdaImm(cpu, 0xae57, 0x14);
    do {
        Pha(cpu, 0xae5a);
        LdaAbsY(cpu, 0xae5b, SCREEN_TILES + 2 * 1);
        StaAbsX(cpu, 0xae5e, STAR_COLUMNS);
        LdaAbsY(cpu, 0xae61, SCREEN_TILES + 2 * 2);
        StaAbsX(cpu, 0xae64, STAR_COLUMNS + STAR_COLUMN_BYTES);
        LdaAbsY(cpu, 0xae67, SCREEN_TILES + 2 * 29);
        StaAbsX(cpu, 0xae6a, STAR_COLUMNS_PLAYER_2);
        LdaAbsY(cpu, 0xae6d, SCREEN_TILES + 2 * 30);
        StaAbsX(cpu, 0xae70, STAR_COLUMNS_PLAYER_2 + STAR_COLUMN_BYTES);
        Tya(cpu, 0xae73);
        AddImm(cpu, 0xae74, 0x40);
        Tay(cpu, 0xae78);
        Inx(cpu, 0xae79);
        Inx(cpu, 0xae7a);
        Pla(cpu, 0xae7b);
        DecA(cpu, 0xae7c);
    } while (Bne(cpu, 0xae7d));
    return Rtl(cpu, 0xae7f);
}

/* $83:AE80: Draw the whole bar: numbers and energy. Also takes the stars out of the copy of
 * the columns. */
static RecompReturn StatusBarText(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xae80, AT(StatusBarNumbers));
    GUEST_CALL(JslBody(cpu, 0xae84, StarColumnsClear));
    return StatusBarEnergy(cpu);
    }
}

/* $83:AE88: Draw the energy: a bar of four with one player; with two players six points
 * each, player 1's from the left and player 2's from the right. */
RecompReturn StatusBarEnergy(CpuState *cpu) {
    enum { POINTS_LEFT = 0xb6 };
    goto entry;
    for (;;) {
        LdaAbs(cpu, 0xac1d, TWO_PLAYER);
        if (!Bne(cpu, 0xac20)) {
            /* One player: five pictures of the bar, zero to four points, two rows of nine
             * tiles. */
            LdaAbs(cpu, 0xac22, PLAYER_ENERGY);
            CmpImm(cpu, 0xac25, 5);
            if (!Bcc(cpu, 0xac28)) LdaImm(cpu, 0xac2a, 4);
            LdaWordTable(cpu, 0xac2d, ENERGY_BARS);
            Tax(cpu, 0xac33);
            LdyImm(cpu, 0xac34, 0xa8);
            do {
                LdaLongX(cpu, 0xac37, ENERGY_BAR_PICTURES);
                StaAbsY(cpu, 0xac3b, STATUS_BAR_TILES);
                Inx(cpu, 0xac3e);
                Inx(cpu, 0xac3f);
                Iny(cpu, 0xac40);
                Iny(cpu, 0xac41);
                CpyImm(cpu, 0xac42, 0xba);
            } while (Bcc(cpu, 0xac45));
            LdyImm(cpu, 0xac47, 0xe8);
            do {
                LdaLongX(cpu, 0xac4a, ENERGY_BAR_PICTURES);
                StaAbsY(cpu, 0xac4e, STATUS_BAR_TILES);
                Inx(cpu, 0xac51);
                Inx(cpu, 0xac52);
                Iny(cpu, 0xac53);
                Iny(cpu, 0xac54);
                CpyImm(cpu, 0xac55, 0xfa);
            } while (Bcc(cpu, 0xac58));
            return Rtl(cpu, 0xac5a);
        }
        /* Player 1: six points from left to right, full ones first. */
        SetDp(cpu, 0xac5b, POINTS_LEFT, 6);
        LdyImm(cpu, 0xac60, 0xd0);
        LdxAbs(cpu, 0xac63, PLAYER_ENERGY);
        do {
            Dex(cpu, 0xac66);
            if (!Bmi(cpu, 0xac67)) {
                /* A full point is three tiles high; both versions of the bar get it. */
                for (unsigned i = 0; i < 3; ++i) {
                    LdaLong(cpu, (uint16_t)(0xac69 + 10 * i), (uint32_t)(FULL_POINT + 2 * i));
                    StaAbsY(cpu, (uint16_t)(0xac6d + 10 * i), (uint16_t)(STATUS_BAR_TILES + 64 * i));
                    StaAbsY(cpu, (uint16_t)(0xac70 + 10 * i), (uint16_t)(EVENT_BAR_TILES + 64 * i));
                }
                Bra(cpu, 0xac87);
            } else {
                for (unsigned i = 0; i < 3; ++i) {
                    LdaLong(cpu, (uint16_t)(0xac89 + 10 * i), (uint32_t)(EMPTY_POINT + 2 * i));
                    StaAbsY(cpu, (uint16_t)(0xac8d + 10 * i), (uint16_t)(STATUS_BAR_TILES + 64 * i));
                    StaAbsY(cpu, (uint16_t)(0xac90 + 10 * i), (uint16_t)(EVENT_BAR_TILES + 64 * i));
                }
            }
            Iny(cpu, 0xaca7);
            Iny(cpu, 0xaca8);
            DecDp(cpu, 0xaca9, POINTS_LEFT);
        } while (Bne(cpu, 0xacab));
        /* Player 2: from right to left. */
        SetDp(cpu, 0xacad, POINTS_LEFT, 6);
        LdyImm(cpu, 0xacb2, 0xee);
        LdxAbs(cpu, 0xacb5, PLAYER_2_ENERGY);
        do {
            Dex(cpu, 0xacb8);
            if (!Bmi(cpu, 0xacb9)) {
                for (unsigned i = 0; i < 3; ++i) {
                    LdaLong(cpu, (uint16_t)(0xacbb + 10 * i), (uint32_t)(FULL_POINT_PLAYER_2 + 2 * i));
                    StaAbsY(cpu, (uint16_t)(0xacbf + 10 * i), (uint16_t)(STATUS_BAR_TILES + 64 * i));
                    StaAbsY(cpu, (uint16_t)(0xacc2 + 10 * i), (uint16_t)(EVENT_BAR_TILES + 64 * i));
                }
                Bra(cpu, 0xacd9);
            } else {
                for (unsigned i = 0; i < 3; ++i) {
                    LdaLong(cpu, (uint16_t)(0xacdb + 10 * i), (uint32_t)(EMPTY_POINT_PLAYER_2 + 2 * i));
                    StaAbsY(cpu, (uint16_t)(0xacdf + 10 * i), (uint16_t)(STATUS_BAR_TILES + 64 * i));
                    StaAbsY(cpu, (uint16_t)(0xace2 + 10 * i), (uint16_t)(EVENT_BAR_TILES + 64 * i));
                }
            }
            Dey(cpu, 0xacf9);
            Dey(cpu, 0xacfa);
            DecDp(cpu, 0xacfb, POINTS_LEFT);
        } while (Bne(cpu, 0xacfd));
        return Rtl(cpu, 0xacff);
    entry:
        JmpLong(cpu, 0xae88, BANK_OF(StatusBarEnergy));
    }
}

/* $83:AE8C: With two players: queue both star columns. */
RecompReturn UploadTwoPlayerStarColumns(CpuState *cpu) {
    LdaAbs(cpu, 0xae8c, TWO_PLAYER);
    if (!Beq(cpu, 0xae8f)) {
        GUEST_CALL(QueueUpload(cpu, 0xae91, STAR_COLUMNS_UPLOAD));
        GUEST_CALL(QueueUpload(cpu, 0xae98, STAR_COLUMNS_UPLOAD_PLAYER_2));
    }
    return Rtl(cpu, 0xae9f);
}

/* $83:AEC2: Two players: clear the star columns and queue the uploads of both. Nothing is
 * known to call it. */
static RecompReturn StarColumnsClearShown(CpuState *cpu) {
    LdaAbs(cpu, 0xaec2, TWO_PLAYER);
    if (!Beq(cpu, 0xaec5)) {
        GUEST_CALL(JslBody(cpu, 0xaec7, StarColumnsClear));
        GUEST_CALL(QueueUpload(cpu, 0xaecb, STAR_COLUMNS_UPLOAD));
        GUEST_CALL(QueueUpload(cpu, 0xaed2, STAR_COLUMNS_UPLOAD_PLAYER_2));
    }
    return Rtl(cpu, 0xaed9);
}

/* $83:AEDA: Mark the status bar as shown, switch its events on and queue its upload. Nothing
 * is known to call it. */
static RecompReturn StatusShowNow(CpuState *cpu) {
    SetAbs(cpu, 0xaeda, STATUS_SHOWN, 1);
    StaAbs(cpu, 0xaee0, HUD_EVENTS_ON);
    GUEST_CALL(QueueUpload(cpu, 0xaee3, STATUS_BAR_UPLOAD));
    return Rtl(cpu, 0xaeea);
}

/* $83:AF44: Show the bar because something has happened, unless it is held back. With two
 * players also start the window that cuts the bar out of the scenery. */
RecompReturn StatusBarShowForEvent(CpuState *cpu) {
    LdaAbs(cpu, 0xaf44, STATUS_HELD_BACK);
    if (!Beq(cpu, 0xaf47)) return Rtl(cpu, 0xaf49);
    LdaAbs(cpu, 0xaf4a, TWO_PLAYER);
    if (Beq(cpu, 0xaf4d)) return KdcHleAimStatusShow(cpu);
    /* The window follows a list in this bank. */
    SetAbs(cpu, 0xaf4f, STATUS_SHOWN, 1);
    StaAbs(cpu, 0xaf55, HUD_EVENTS_ON);
    GUEST_CALL(QueueUpload(cpu, 0xaf58, EVENT_BAR_UPLOAD));
    SetAbs(cpu, 0xaf5f, WINDOW_HDMA_BANK, 0x83);
    LdaImm(cpu, 0xaf65, EVENT_BAR_WINDOW);
    return JmlBody(cpu, 0xaf68, KdcHleHdmaStageWindow1);
}

/* $83:B0B1: After a two-player hole: add the stars from the last foe to those collected,
 * compare the players, and count them into the totals. The lead stays in STAR_LEAD for the
 * portraits. */
static RecompReturn StarsCount(CpuState *cpu) {
    LdaAbs(cpu, 0xb0b1, PLAYER_STARS);
    AddAbs(cpu, 0xb0b4, GOAL_STARS);
    StaAbs(cpu, 0xb0b8, HOLE_STARS);
    StaAbs(cpu, 0xb0bb, PLAYER_STARS);
    StzAbs(cpu, 0xb0be, GOAL_STARS);
    LdaAbs(cpu, 0xb0c1, OTHER_PLAYER_STARS);
    AddAbs(cpu, 0xb0c4, OTHER_GOAL_STARS);
    return StarsCountUp(cpu);
}

/* $83:B0C6: Not a routine: the second half of the instruction at $83:B0C4 read as code.
 * Nothing refers to it and it never runs. */
static RecompReturn StarsCountFalseEntry(CpuState *cpu) {
    AslDpX(cpu, 0xb0c6, 0x6a);
    return StarsCountUp(cpu);
}

/* $83:B0C8: A = player 2's stars. Work out the lead and move one star at a time from the
 * columns to the totals, every 20 frames, with a sound. */
static RecompReturn StarsCountUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    StaAbs(cpu, 0xb0c8, HOLE_STARS_PLAYER_2);
    StaAbs(cpu, 0xb0cb, OTHER_PLAYER_STARS);
    StzAbs(cpu, 0xb0ce, OTHER_GOAL_STARS);
    /* Who is ahead, and by how much. */
    LdaAbs(cpu, 0xb0d1, HOLE_STARS);
    SubAbs(cpu, 0xb0d4, HOLE_STARS_PLAYER_2);
    StaAbs(cpu, 0xb0d8, STAR_LEAD);
    if (!Bpl(cpu, 0xb0db)) {
        EorImm(cpu, 0xb0dd, 0xffff);
        IncA(cpu, 0xb0e0);
    }
    StaAbs(cpu, 0xb0e1, STAR_LEAD_SIZE);
    /* A short rest, then one star from each player who still has some. */
    LdaImm(cpu, 0xb0e4, 0x14);
    JSL_AWAY(0xb0e7, AT(WaitFrames));
    do {
        LdaAbs(cpu, 0xb0eb, PLAYER_STARS);
        DecA(cpu, 0xb0ee);
        if (!Bmi(cpu, 0xb0ef)) {
            StaAbs(cpu, 0xb0f1, PLAYER_STARS);
            IncAbs(cpu, 0xb0f4, TOTAL_SCORE);
        }
        LdaAbs(cpu, 0xb0f7, OTHER_PLAYER_STARS);
        DecA(cpu, 0xb0fa);
        if (!Bmi(cpu, 0xb0fb)) {
            StaAbs(cpu, 0xb0fd, OTHER_PLAYER_STARS);
            IncAbs(cpu, 0xb100, TOTAL_SCORE_PLAYER_2);
        }
        /* Draw both the totals and the columns again. */
        JSL_AWAY(0xb103, AT(StatusBarText));
        GUEST_CALL(JslGuest(cpu, 0xb107, AT(KdcHleAimStatusShow)));
        GUEST_CALL(JslBody(cpu, 0xb10b, BuildTwoPlayerStarColumns));
        GUEST_CALL(JslBody(cpu, 0xb10f, UploadTwoPlayerStarColumns));
        GUEST_CALL(PlaySound(cpu, 0xb113, SOUND_STAR_COUNTED));
        LdaImm(cpu, 0xb11a, 0x14);
        JSL_AWAY(0xb11d, AT(WaitFrames));
        LdaAbs(cpu, 0xb121, PLAYER_STARS);
        OraAbs(cpu, 0xb124, OTHER_PLAYER_STARS);
    } while (Bne(cpu, 0xb127));
    return Rtl(cpu, 0xb129);
    }
}

/* $83:B12A: X = 0 to run the tasks of the course as well. Let the portrait of each player
 * show his joy or grief (task $11), and return when the faces have settled. */
static RecompReturn PortraitReactionsRun(CpuState *cpu) {
    enum { FIRST_TASK = 0xb6 };
    GUEST_RESUMABLE {
    Phx(cpu, 0xb12a);
    LdaAbs(cpu, 0xb12b, TWO_PLAYER);
    if (!Beq(cpu, 0xb12e)) {
        JmpAbs(cpu, 0xb130);
    } else {
        /* One player: one face. */
        GUEST_CALL(CreateTask(cpu, 0xb133, TASK_PORTRAIT_REACTION));
        Plx(cpu, 0xb13a);
        do {
            /* The task clears REACTION_RUNS when it has finished. */
            Phy(cpu, 0xb13b);
            JSR_AWAY(0xb13c, AT(PortraitReactionsFrame));
            Ply(cpu, 0xb13f);
            LdaAbsY(cpu, 0xb140, REACTION_RUNS);
        } while (Bne(cpu, 0xb143));
        return Rtl(cpu, 0xb145);
    }
    /* Two players: two faces. The second task remembers the first one. */
    GUEST_CALL(CreateTask(cpu, 0xb146, TASK_PORTRAIT_REACTION));
    SetAbsY(cpu, 0xb14d, REACTION_PLAYER, 0);
    StyDp(cpu, 0xb153, FIRST_TASK);
    GUEST_CALL(CreateTask(cpu, 0xb155, TASK_PORTRAIT_REACTION));
    SetAbsY(cpu, 0xb15c, REACTION_PLAYER, 2);
    LdaDp(cpu, 0xb162, FIRST_TASK);
    StaAbsY(cpu, 0xb164, FIRST_REACTION);
    Plx(cpu, 0xb167);
    for (;;) {
        Phx(cpu, 0xb168);
        Phy(cpu, 0xb169);
        JSR_AWAY(0xb16a, AT(PortraitReactionsFrame));
        Ply(cpu, 0xb16d);
        /* Wait for both. */
        LdxAbsY(cpu, 0xb16e, FIRST_REACTION);
        LdaAbsX(cpu, 0xb171, REACTION_RUNS);
        if (!Bne(cpu, 0xb174)) {
            LdaAbsY(cpu, 0xb176, REACTION_RUNS);
            if (Beq(cpu, 0xb179)) break;
        }
        Plx(cpu, 0xb17b);
        Bra(cpu, 0xb17c);
    }
    Plx(cpu, 0xb17e);
    return Rtl(cpu, 0xb17f);
    }
}

/* $83:B180: One frame, with or without the tasks of the course by X. X is kept. */
static RecompReturn PortraitReactionsFrame(CpuState *cpu) {
    GUEST_RESUMABLE {
    Phx(cpu, 0xb180);
    Txa(cpu, 0xb181);
    if (!Beq(cpu, 0xb182)) {
        JSL_AWAY(0xb184, AT(KdcFlowFrameStep));
        Plx(cpu, 0xb188);
        return Rts(cpu, 0xb189);
    }
    JSL_AWAY(0xb18a, AT(WaitForFrame));
    Plx(cpu, 0xb18e);
    return Rts(cpu, 0xb18f);
    }
}

const KdcRoutine kdc_status_numbers_routines[] = {
    { 0x83aa05, 3, 0, StatusBarOpen, RESUMES(0xaa1d, 0xaa24, 0xaa56) },
    { 0x83aa57, 3, 0, NumberToDigits, NULL },
    { 0x83aa9a, 3, 0, NumberBlankZeros, NULL },
    { 0x83aab9, 0, 0, NumberDraw, NULL },
    { 0x83aad5, 3, 0, NumberDrawTens, NULL },
    { 0x83aaf3, 3, 0, NumberDrawHundreds, NULL },
    { 0x83ab4e, 2, 0, NumberStyleOneTile, NULL },
    { 0x83ab58, 2, 0, NumberStyleShots, NULL },
    { 0x83ab6a, 2, 0, NumberStyleHole, NULL },
    { 0x83ab8b, 2, 0, NumberStyleStars, NULL },
    { 0x83ab9c, 2, 0, NumberStyleStarsPlayer2, NULL },
    { 0x83abdd, 3, 0, EnergyChange, NULL },
    { 0x83abec, 3, 0, EnergyGain, NULL },
    { 0x83ad0a, 0, 0, StatusBarNumbers, RESUMES(0xad23, 0xad37, 0xad5d) },
    { 0x83ad71, 3, 0, BuildTwoPlayerStarColumns, NULL },
    { 0x83adae, 2, 0, StarColumnDraw, NULL },
    { 0x83ade0, 2, 0, StarColumnDrawOne, NULL },
    { 0x83ae51, 3, 0, StarColumnsClear, NULL },
    { 0x83ae80, 3, 0, StatusBarText, RESUMES(0xae84) },
    { 0x83ae88, 3, 0, StatusBarEnergy, NULL },
    { 0x83ae8c, 3, 0, UploadTwoPlayerStarColumns, NULL },
    { 0x83aec2, 3, 0, StarColumnsClearShown, NULL },
    { 0x83aeda, 3, 0, StatusShowNow, NULL },
    { 0x83af44, 3, 0, StatusBarShowForEvent, NULL },
    { 0x83b0b1, 3, 0, StarsCount, NULL },
    { 0x83b0c6, 3, 0, StarsCountFalseEntry, NULL },
    { 0x83b0c8, 3, 0, StarsCountUp, RESUMES(0xb0eb, 0xb107, 0xb121) },
    { 0x83b12a, 3, 0, PortraitReactionsRun, RESUMES(0xb13f, 0xb16d) },
    { 0x83b180, 2, 0, PortraitReactionsFrame, RESUMES(0xb188, 0xb18e) },
};
const unsigned kdc_status_numbers_routine_count =
    sizeof(kdc_status_numbers_routines) / sizeof(kdc_status_numbers_routines[0]);
