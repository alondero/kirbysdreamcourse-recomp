/* The contents of the status bar: energy, numbers and stars, $83:AA05-$83:B180.
 *
 * The bar is a block of tiles at $E2DC that is uploaded when the bar is shown. With one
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

enum {
    /* Memory and tables. */
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_WORD_D = 0x549c, STATUS_HELD_BACK = 0x69a0,
    PLAYER_STARS = 0x6a10, OTHER_PLAYER_STARS = 0x6a12, GOAL_STARS = 0x6a14,
    OTHER_GOAL_STARS = 0x6a16, TOTAL_SCORE = 0xd7e0, TOTAL_SCORE_PLAYER_2 = 0xd7e2,
    HOLE_STARS = 0xd7e4, HOLE_STARS_PLAYER_2 = 0xd7e6, STAR_LEAD = 0xd7e8,
    STAR_LEAD_SIZE = 0xd7ea, PLAYER_ENERGY = 0xd7f0, PLAYER_2_ENERGY = 0xd7f2, LIVES = 0xd7f4,
    SHOT_NUMBER = 0xd9b2, STATUS_BAR_TILES = 0xe2dc, STAR_COLUMNS = 0xe9dc,
    ENERGY_BARS = 0x83ad00, STAR_COLUMN_PLACES = 0x83ae29,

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
    LdxImm(cpu, 0xaa08, 0xefcb);
    LdyAbs(cpu, 0xaa0b, TWO_PLAYER);
    if (!Beq(cpu, 0xaa0e)) {
        LdaImm(cpu, 0xaa10, 0x94);
        LdxImm(cpu, 0xaa13, 0xed7e);
    }
    LdyImm(cpu, 0xaa16, 0xe2dc);
    JSL_AWAY(0xaa19, 0x809f18);   /* KdcHleCourseStreamDecode */
    LdaImm(cpu, 0xaa1d, 9);
    JSL_AWAY(0xaa20, 0x80d2fe);   /* PaletteLoad */
    /* Fill empty tiles with the scenery behind them, in both versions of the bar, and keep a
     * copy of it. */
    LdxImm(cpu, 0xaa24, 0);
    do {
        LdaAbsX(cpu, 0xaa27, 0xe01c);
        LdyAbsX(cpu, 0xaa2a, STATUS_BAR_TILES);
        if (!Bne(cpu, 0xaa2d)) StaAbsX(cpu, 0xaa2f, STATUS_BAR_TILES);
        LdyAbsX(cpu, 0xaa32, 0xe45c);
        if (!Bne(cpu, 0xaa35)) StaAbsX(cpu, 0xaa37, 0xe45c);
        LdyAbsX(cpu, 0xaa3a, 0xe5dc);
        StaAbsX(cpu, 0xaa3d, 0xe5dc);
        Inx(cpu, 0xaa40);
        Inx(cpu, 0xaa41);
        CpxImm(cpu, 0xaa42, 0x180);
    } while (Bne(cpu, 0xaa45));
    /* Take what lies under the star columns before any star is drawn. */
    GUEST_CALL(JslBody(cpu, 0xaa47, 0x83, StarColumnsClear));
    GUEST_CALL(CreateTask(cpu, 0xaa4b, TASK_STATUS_BAR));
    JSL_AWAY(0xaa52, 0x83ae80);   /* StatusBarText */
    return Rtl(cpu, 0xaa56);
    }
}

/* $83:AA57: A = number, up to 32767. $40-$44 = its five decimal digits, one byte each. A
 * negative number is first halved as an unsigned one. */
RecompReturn NumberToDigits(CpuState *cpu) {
    /* The last loop leaves the ones. */
    CmpImm(cpu, 0xaa57, 0);
    if (!Bpl(cpu, 0xaa5a)) LsrA(cpu, 0xaa5c);
    StzDp(cpu, 0xaa5d, 0x40);
    StzDp(cpu, 0xaa5f, 0x42);
    StzDp(cpu, 0xaa61, 0x44);
    /* Ten thousands. */
    Sec(cpu, 0xaa63);
    Bra(cpu, 0xaa64);
    goto at_aa68;
    do {
        IncDp(cpu, 0xaa66, 0x40);
    at_aa68:
        SbcImm(cpu, 0xaa68, 0x2710);
    } while (Bcs(cpu, 0xaa6b));
    AdcImm(cpu, 0xaa6d, 0x2710);
    /* Thousands. */
    Sec(cpu, 0xaa70);
    Bra(cpu, 0xaa71);
    goto at_aa75;
    do {
        IncDp(cpu, 0xaa73, 0x41);
    at_aa75:
        SbcImm(cpu, 0xaa75, 0x3e8);
    } while (Bcs(cpu, 0xaa78));
    AdcImm(cpu, 0xaa7a, 0x3e8);
    /* Hundreds. */
    Sec(cpu, 0xaa7d);
    Bra(cpu, 0xaa7e);
    goto at_aa82;
    do {
        IncDp(cpu, 0xaa80, 0x42);
    at_aa82:
        SbcImm(cpu, 0xaa82, 0x64);
    } while (Bcs(cpu, 0xaa85));
    AdcImm(cpu, 0xaa87, 0x64);
    /* Tens; what is left is the ones. */
    Sec(cpu, 0xaa8a);
    Bra(cpu, 0xaa8b);
    goto at_aa8f;
    do {
        IncDp(cpu, 0xaa8d, 0x43);
    at_aa8f:
        SbcImm(cpu, 0xaa8f, 0xa);
    } while (Bcs(cpu, 0xaa92));
    AdcImm(cpu, 0xaa94, 0xa);
    StaDp(cpu, 0xaa97, 0x44);
    return Rtl(cpu, 0xaa99);
}

/* $83:AA9A: Replace the leading zeros in $40-$43 by $0A, a blank. The last digit stays. */
RecompReturn NumberBlankZeros(CpuState *cpu) {
    Php(cpu, 0xaa9a);
    Sep(cpu, 0xaa9b, 0x30);
    /* Stop at the first digit that is not zero. */
    LdxDp(cpu, 0xaa9d, 0x40);
    if (!Bne(cpu, 0xaa9f)) {
        LdaImm(cpu, 0xaaa1, DIGIT_BLANK);
        StaDp(cpu, 0xaaa3, 0x40);
        LdxDp(cpu, 0xaaa5, 0x41);
        if (!Bne(cpu, 0xaaa7)) {
            StaDp(cpu, 0xaaa9, 0x41);
            LdxDp(cpu, 0xaaab, 0x42);
            if (!Bne(cpu, 0xaaad)) {
                StaDp(cpu, 0xaaaf, 0x42);
                LdxDp(cpu, 0xaab1, 0x43);
                if (!Bne(cpu, 0xaab3)) StaDp(cpu, 0xaab5, 0x43);
            }
        }
    }
    Plp(cpu, 0xaab7);
    return Rtl(cpu, 0xaab8);
}

/* $83:AAB9: $40-$44 = digits, A = how many to draw, X = style (0, 2, ... 8), Y = place of
 * the last digit in bank $7E. Draws from right to left; each style routine returns to the
 * step after it. */
static RecompReturn NumberDraw(CpuState *cpu) {
    StaDp(cpu, 0xaab9, 0xb0);
    StxDp(cpu, 0xaabb, 0xba);
    /* Return to $83:AAD5, the next digit. */
    LdaImm(cpu, 0xaabd, 0xaad4);
    Pha(cpu, 0xaac0);
    LdaDp(cpu, 0xaac1, 0x44);
    AndImm(cpu, 0xaac3, 0xff);
    LdxDp(cpu, 0xaac6, 0xba);
    return JmpTableAway(cpu, 0xaac8, 0xaacb);
}

/* $83:AAD5: After the last digit: draw the tens if more digits are wanted, else return to
 * the caller of NumberDraw. */
static RecompReturn NumberDrawTens(CpuState *cpu) {
    DecDp(cpu, 0xaad5, 0xb0);
    if (!Beq(cpu, 0xaad7)) {
        Dey(cpu, 0xaad9);
        Dey(cpu, 0xaada);
        /* Return to $83:AAF3. */
        LdaImm(cpu, 0xaadb, 0xaaf2);
        Pha(cpu, 0xaade);
        LdaDp(cpu, 0xaadf, 0x43);
        AndImm(cpu, 0xaae1, 0xff);
        LdxDp(cpu, 0xaae4, 0xba);
        return JmpTableAway(cpu, 0xaae6, 0xaae9);
    }
    return Rtl(cpu, 0xab4d);
}

/* $83:AAF3: After the tens: the same for the hundreds. The game never draws more than two
 * digits here, so the two steps after this one are not used. */
static RecompReturn NumberDrawHundreds(CpuState *cpu) {
    DecDp(cpu, 0xaaf3, 0xb0);
    if (Beq(cpu, 0xaaf5)) return Rtl(cpu, 0xab4d);
    Dey(cpu, 0xaaf7);
    Dey(cpu, 0xaaf8);
    /* Return to $83:AB11, for the thousands. */
    LdaImm(cpu, 0xaaf9, 0xab10);
    Pha(cpu, 0xaafc);
    LdaDp(cpu, 0xaafd, 0x42);
    AndImm(cpu, 0xaaff, 0xff);
    LdxDp(cpu, 0xab02, 0xba);
    return JmpTableAway(cpu, 0xab04, 0xab07);
}

/* $83:AB4E: Style 0, the lives: A = digit, Y = place. One tile. */
static RecompReturn NumberStyleOneTile(CpuState *cpu) {
    LdaWordTable(cpu, 0xab4e, 0x8dffe6);
    StaAbsY(cpu, 0xab54, 0x00);
    return Rts(cpu, 0xab57);
}

/* $83:AB58: Style 2, the number of the shot: two tiles, one above the other. */
static RecompReturn NumberStyleShots(CpuState *cpu) {
    AslA(cpu, 0xab58);
    LdaWordTable(cpu, 0xab59, 0x8affcb);
    StaAbsY(cpu, 0xab5f, 0x00);
    LdaLongX(cpu, 0xab62, 0x8affcd);
    StaAbsY(cpu, 0xab66, 0x40);
    return Rts(cpu, 0xab69);
}

/* $83:AB6A: Style 4, the number of the hole: two by two tiles. */
static RecompReturn NumberStyleHole(CpuState *cpu) {
    AslA(cpu, 0xab6a);
    AslA(cpu, 0xab6b);
    LdaWordTable(cpu, 0xab6c, 0x94f456);
    StaAbsY(cpu, 0xab72, 0x00);
    LdaLongX(cpu, 0xab75, 0x94f458);
    StaAbsY(cpu, 0xab79, 0x02);
    LdaLongX(cpu, 0xab7c, 0x94f45a);
    StaAbsY(cpu, 0xab80, 0x40);
    LdaLongX(cpu, 0xab83, 0x94f45c);
    StaAbsY(cpu, 0xab87, 0x42);
    return Rts(cpu, 0xab8a);
}

/* $83:AB8B: Style 6, the total of player 1's stars: two tiles, one above the other. */
static RecompReturn NumberStyleStars(CpuState *cpu) {
    LdaWordTable(cpu, 0xab8b, 0x94f406);
    StaAbsY(cpu, 0xab91, 0x00);
    LdaLongX(cpu, 0xab94, 0x94f41a);
    StaAbsY(cpu, 0xab98, 0x40);
    return Rts(cpu, 0xab9b);
}

/* $83:AB9C: Style 8, the total of player 2's stars, in the colors of player 2. */
static RecompReturn NumberStyleStarsPlayer2(CpuState *cpu) {
    LdaWordTable(cpu, 0xab9c, 0x94f42e);
    StaAbsY(cpu, 0xaba2, 0x00);
    LdaLongX(cpu, 0xaba5, 0x94f442);
    StaAbsY(cpu, 0xaba9, 0x40);
    return Rts(cpu, 0xabac);
}

/* $83:ABDD: A = player word, plus $100 for a loss. Take one point of energy away, or add
 * one; with a sound. Energy does not go below zero. */
RecompReturn EnergyChange(CpuState *cpu) {
    StaDp(cpu, 0xabdd, 0xb6);
    AndImm(cpu, 0xabdf, 0xff);
    Tax(cpu, 0xabe2);
    LdaDp(cpu, 0xabe3, 0xb6);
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
    /* One more than the most he can have. */
    LdyImm(cpu, 0xabec, 5);
    LdaAbs(cpu, 0xabef, TWO_PLAYER);
    if (!Beq(cpu, 0xabf2)) LdyImm(cpu, 0xabf4, 7);
    StyDp(cpu, 0xabf7, 0xb6);
    LdaAbsX(cpu, 0xabf9, PLAYER_ENERGY);
    IncA(cpu, 0xabfc);
    CmpDp(cpu, 0xabfd, 0xb6);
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
        GUEST_CALL(JslBody(cpu, 0xad12, 0x83, NumberToDigits));
        LdaImm(cpu, 0xad16, 2);
        LdxImm(cpu, 0xad19, STYLE_LIVES);
        LdyImm(cpu, 0xad1c, 0xe410);
        JSL_AWAY(0xad1f, 0x83aab9);   /* NumberDraw */
        /* the number of the shot, */
        LdaAbs(cpu, 0xad23, SHOT_NUMBER);
        GUEST_CALL(JslBody(cpu, 0xad26, 0x83, NumberToDigits));
        LdaImm(cpu, 0xad2a, 2);
        LdxImm(cpu, 0xad2d, STYLE_SHOTS);
        LdyImm(cpu, 0xad30, 0xe3c0);
        JSL_AWAY(0xad33, 0x83aab9);   /* NumberDraw */
        /* and the hole, a single digit. */
        LdaAbs(cpu, 0xad37, HOLE);
        StaDp(cpu, 0xad3a, 0x44);
        LdaImm(cpu, 0xad3c, 1);
        LdxImm(cpu, 0xad3f, STYLE_HOLE);
        LdyImm(cpu, 0xad42, 0xe3b8);
        JmpLong(cpu, 0xad45, 0x83);
        return NumberDraw(cpu);
    }
    /* Two players: the stars of the match so far. */
    LdaAbs(cpu, 0xad49, TOTAL_SCORE);
    GUEST_CALL(JslBody(cpu, 0xad4c, 0x83, NumberToDigits));
    LdaImm(cpu, 0xad50, 2);
    LdxImm(cpu, 0xad53, STYLE_STARS);
    LdyImm(cpu, 0xad56, 0xe334);
    JSL_AWAY(0xad59, 0x83aab9);   /* NumberDraw */
    LdaAbs(cpu, 0xad5d, TOTAL_SCORE_PLAYER_2);
    GUEST_CALL(JslBody(cpu, 0xad60, 0x83, NumberToDigits));
    LdaImm(cpu, 0xad64, 2);
    LdxImm(cpu, 0xad67, STYLE_STARS_PLAYER_2);
    LdyImm(cpu, 0xad6a, 0xe344);
    JmpLong(cpu, 0xad6d, 0x83);
    return NumberDraw(cpu);
    }
}

/* $83:AD71: With two players: put the scenery back into the copy of the columns and draw the
 * stars of this hole over it, for each player the stars collected plus those from the last
 * foe. */
RecompReturn BuildTwoPlayerStarColumns(CpuState *cpu) {
    LdaAbs(cpu, 0xad71, TWO_PLAYER);
    if (!Bne(cpu, 0xad74)) return Rtl(cpu, 0xad76);
    GUEST_CALL(JslBody(cpu, 0xad77, 0x83, StarColumnsClear));
    /* Player 1, at the left edge. */
    SetDp(cpu, 0xad7b, 0xbe, 0x91);
    SetDp(cpu, 0xad80, 0xbc, 0xffe0);
    SetDp(cpu, 0xad85, 0xb8, 0xe9dc);
    LdaAbs(cpu, 0xad8a, PLAYER_STARS);
    AddAbs(cpu, 0xad8d, GOAL_STARS);
    GUEST_CALL(JsrBody(cpu, 0xad91, StarColumnDraw));
    /* Player 2, at the right edge. */
    SetDp(cpu, 0xad94, 0xbe, 0x91);
    SetDp(cpu, 0xad99, 0xbc, 0xfff0);
    SetDp(cpu, 0xad9e, 0xb8, 0xea2c);
    LdaAbs(cpu, 0xada3, OTHER_PLAYER_STARS);
    AddAbs(cpu, 0xada6, OTHER_GOAL_STARS);
    GUEST_CALL(JsrBody(cpu, 0xadaa, StarColumnDraw));
    return Rtl(cpu, 0xadad);
}

/* $83:ADAE: A = stars, $B8 = column in the copy, $BC = tiles. Draw one large star for each
 * five and then one small star for each that is left. */
static RecompReturn StarColumnDraw(CpuState *cpu) {
    StaDp(cpu, 0xadae, 0xb6);
    StzDp(cpu, 0xadb0, 0xb4);
    for (;;) {
        /* Divide by five. */
        SubImm(cpu, 0xadb2, 5);
        if (Bmi(cpu, 0xadb6)) break;
        IncDp(cpu, 0xadb8, 0xb4);
        Bra(cpu, 0xadba);
    }
    AddImm(cpu, 0xadbc, 5);
    StaDp(cpu, 0xadc0, 0xb2);
    /* The large stars at the top. */
    LdxImm(cpu, 0xadc2, 0);
    for (;;) {
        DecDp(cpu, 0xadc5, 0xb4);
        if (Bmi(cpu, 0xadc7)) break;
        GUEST_CALL(JsrBody(cpu, 0xadc9, StarColumnDrawOne));
        Bra(cpu, 0xadcc);
    }
    /* The small stars use the next four tiles. */
    LdaDp(cpu, 0xadce, 0xbc);
    AddImm(cpu, 0xadd0, 8);
    StaDp(cpu, 0xadd4, 0xbc);
    for (;;) {
        DecDp(cpu, 0xadd6, 0xb2);
        if (Bmi(cpu, 0xadd8)) break;
        GUEST_CALL(JsrBody(cpu, 0xadda, StarColumnDrawOne));
        Bra(cpu, 0xaddd);
    }
    return Rts(cpu, 0xaddf);
}

/* $83:ADE0: X = place in the table of offsets, $BC = tiles, $B8 = column. Draw one star of
 * two by two tiles and move X on to the next place. */
static RecompReturn StarColumnDrawOne(CpuState *cpu) {
    /* Upper left, upper right, lower left, lower right. */
    LdaLongX(cpu, 0xade0, STAR_COLUMN_PLACES);
    AndImm(cpu, 0xade4, 0xff);
    Tay(cpu, 0xade7);
    LdaDpLong(cpu, 0xade8, 0xbc);
    StaDpIndY(cpu, 0xadea, 0xb8);
    IncDp(cpu, 0xadec, 0xbc);
    IncDp(cpu, 0xadee, 0xbc);
    LdaLongX(cpu, 0xadf0, 0x83ae2a);
    AndImm(cpu, 0xadf4, 0xff);
    Tay(cpu, 0xadf7);
    LdaDpLong(cpu, 0xadf8, 0xbc);
    StaDpIndY(cpu, 0xadfa, 0xb8);
    IncDp(cpu, 0xadfc, 0xbc);
    IncDp(cpu, 0xadfe, 0xbc);
    LdaLongX(cpu, 0xae00, 0x83ae2b);
    AndImm(cpu, 0xae04, 0xff);
    Tay(cpu, 0xae07);
    LdaDpLong(cpu, 0xae08, 0xbc);
    StaDpIndY(cpu, 0xae0a, 0xb8);
    IncDp(cpu, 0xae0c, 0xbc);
    IncDp(cpu, 0xae0e, 0xbc);
    LdaLongX(cpu, 0xae10, 0x83ae2c);
    AndImm(cpu, 0xae14, 0xff);
    Tay(cpu, 0xae17);
    LdaDpLong(cpu, 0xae18, 0xbc);
    StaDpIndY(cpu, 0xae1a, 0xb8);
    /* The same tiles for the next star. */
    LdaDp(cpu, 0xae1c, 0xbc);
    SubImm(cpu, 0xae1e, 6);
    StaDp(cpu, 0xae22, 0xbc);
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
        LdaAbsY(cpu, 0xae5b, 0xdade);
        StaAbsX(cpu, 0xae5e, STAR_COLUMNS);
        LdaAbsY(cpu, 0xae61, 0xdae0);
        StaAbsX(cpu, 0xae64, 0xea04);
        LdaAbsY(cpu, 0xae67, 0xdb16);
        StaAbsX(cpu, 0xae6a, 0xea2c);
        LdaAbsY(cpu, 0xae6d, 0xdb18);
        StaAbsX(cpu, 0xae70, 0xea54);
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
    JSL_AWAY(0xae80, 0x83ad0a);   /* StatusBarNumbers */
    GUEST_CALL(JslBody(cpu, 0xae84, 0x83, StarColumnsClear));
    return StatusBarEnergy(cpu);
    }
}

/* $83:AE88: Draw the energy: a bar of four with one player; with two players six points
 * each, player 1's from the left and player 2's from the right. */
RecompReturn StatusBarEnergy(CpuState *cpu) {
    goto at_ae88;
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
                LdaLongX(cpu, 0xac37, 0x94ef17);
                StaAbsY(cpu, 0xac3b, STATUS_BAR_TILES);
                Inx(cpu, 0xac3e);
                Inx(cpu, 0xac3f);
                Iny(cpu, 0xac40);
                Iny(cpu, 0xac41);
                CpyImm(cpu, 0xac42, 0xba);
            } while (Bcc(cpu, 0xac45));
            LdyImm(cpu, 0xac47, 0xe8);
            do {
                LdaLongX(cpu, 0xac4a, 0x94ef17);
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
        SetDp(cpu, 0xac5b, 0xb6, 6);
        LdyImm(cpu, 0xac60, 0xd0);
        LdxAbs(cpu, 0xac63, PLAYER_ENERGY);
        do {
            Dex(cpu, 0xac66);
            if (!Bmi(cpu, 0xac67)) {
                /* A full point is three tiles high; both versions of the bar get it. */
                for (unsigned i = 0; i < 3; ++i) {
                    LdaLong(cpu, (uint16_t)(0xac69 + 10 * i), (uint32_t)(0x8cffe1 + 2 * i));
                    StaAbsY(cpu, (uint16_t)(0xac6d + 10 * i), (uint16_t)(STATUS_BAR_TILES + 64 * i));
                    StaAbsY(cpu, (uint16_t)(0xac70 + 10 * i), (uint16_t)(0xe45c + 64 * i));
                }
                Bra(cpu, 0xac87);
            } else {
                for (unsigned i = 0; i < 3; ++i) {
                    LdaLong(cpu, (uint16_t)(0xac89 + 10 * i), (uint32_t)(0x8cffe7 + 2 * i));
                    StaAbsY(cpu, (uint16_t)(0xac8d + 10 * i), (uint16_t)(STATUS_BAR_TILES + 64 * i));
                    StaAbsY(cpu, (uint16_t)(0xac90 + 10 * i), (uint16_t)(0xe45c + 64 * i));
                }
            }
            Iny(cpu, 0xaca7);
            Iny(cpu, 0xaca8);
            DecDp(cpu, 0xaca9, 0xb6);
        } while (Bne(cpu, 0xacab));
        /* Player 2: from right to left. */
        SetDp(cpu, 0xacad, 0xb6, 6);
        LdyImm(cpu, 0xacb2, 0xee);
        LdxAbs(cpu, 0xacb5, PLAYER_2_ENERGY);
        do {
            Dex(cpu, 0xacb8);
            if (!Bmi(cpu, 0xacb9)) {
                for (unsigned i = 0; i < 3; ++i) {
                    LdaLong(cpu, (uint16_t)(0xacbb + 10 * i), (uint32_t)(0x8cffed + 2 * i));
                    StaAbsY(cpu, (uint16_t)(0xacbf + 10 * i), (uint16_t)(STATUS_BAR_TILES + 64 * i));
                    StaAbsY(cpu, (uint16_t)(0xacc2 + 10 * i), (uint16_t)(0xe45c + 64 * i));
                }
                Bra(cpu, 0xacd9);
            } else {
                for (unsigned i = 0; i < 3; ++i) {
                    LdaLong(cpu, (uint16_t)(0xacdb + 10 * i), (uint32_t)(0x8cfff3 + 2 * i));
                    StaAbsY(cpu, (uint16_t)(0xacdf + 10 * i), (uint16_t)(STATUS_BAR_TILES + 64 * i));
                    StaAbsY(cpu, (uint16_t)(0xace2 + 10 * i), (uint16_t)(0xe45c + 64 * i));
                }
            }
            Dey(cpu, 0xacf9);
            Dey(cpu, 0xacfa);
            DecDp(cpu, 0xacfb, 0xb6);
        } while (Bne(cpu, 0xacfd));
        return Rtl(cpu, 0xacff);
    at_ae88:
        JmpLong(cpu, 0xae88, 0x83);
    }
}

/* $83:AE8C: With two players: queue both star columns. */
RecompReturn UploadTwoPlayerStarColumns(CpuState *cpu) {
    LdaAbs(cpu, 0xae8c, TWO_PLAYER);
    if (!Beq(cpu, 0xae8f)) {
        GUEST_CALL(QueueUpload(cpu, 0xae91, 0xaea0));
        GUEST_CALL(QueueUpload(cpu, 0xae98, 0xaeb1));
    }
    return Rtl(cpu, 0xae9f);
}

/* $83:AEC2: Two players: clear the star columns and queue the uploads of both. Nothing is
 * known to call it. */
static RecompReturn StarColumnsClearShown(CpuState *cpu) {
    LdaAbs(cpu, 0xaec2, TWO_PLAYER);
    if (!Beq(cpu, 0xaec5)) {
        GUEST_CALL(JslBody(cpu, 0xaec7, 0x83, StarColumnsClear));
        GUEST_CALL(QueueUpload(cpu, 0xaecb, 0xaea0));
        GUEST_CALL(QueueUpload(cpu, 0xaed2, 0xaeb1));
    }
    return Rtl(cpu, 0xaed9);
}

/* $83:AEDA: Mark the status bar as shown, switch its events on and queue its upload. Nothing
 * is known to call it. */
static RecompReturn StatusShowNow(CpuState *cpu) {
    SetAbs(cpu, 0xaeda, STATUS_SHOWN, 1);
    StaAbs(cpu, 0xaee0, HUD_EVENTS_ON);
    GUEST_CALL(QueueUpload(cpu, 0xaee3, 0xb096));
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
    GUEST_CALL(QueueUpload(cpu, 0xaf58, 0xb09f));
    SetAbs(cpu, 0xaf5f, 0x083a, 0x83);
    LdaImm(cpu, 0xaf65, 0xaf6c);
    JmpLong(cpu, 0xaf68, 0x80);
    return KdcHleHdmaStageWindow1(cpu);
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
    JSL_AWAY(0xb0e7, 0x808fb6);   /* WaitFrames */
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
        JSL_AWAY(0xb103, 0x83ae80);   /* StatusBarText */
        GUEST_CALL(JslGuest(cpu, 0xb107, 0x83aeeb));   /* KdcHleAimStatusShow */
        GUEST_CALL(JslBody(cpu, 0xb10b, 0x83, BuildTwoPlayerStarColumns));
        GUEST_CALL(JslBody(cpu, 0xb10f, 0x83, UploadTwoPlayerStarColumns));
        GUEST_CALL(PlaySound(cpu, 0xb113, SOUND_STAR_COUNTED));
        LdaImm(cpu, 0xb11a, 0x14);
        JSL_AWAY(0xb11d, 0x808fb6);   /* WaitFrames */
        LdaAbs(cpu, 0xb121, PLAYER_STARS);
        OraAbs(cpu, 0xb124, OTHER_PLAYER_STARS);
    } while (Bne(cpu, 0xb127));
    return Rtl(cpu, 0xb129);
    }
}

/* $83:B12A: X = 0 to run the tasks of the course as well. Let the portrait of each player
 * show his joy or grief (task $11), and return when the faces have settled. */
static RecompReturn PortraitReactionsRun(CpuState *cpu) {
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
            /* The task clears word A when it has finished. */
            Phy(cpu, 0xb13b);
            JSR_AWAY(0xb13c, 0x83b180);   /* PortraitReactionsFrame */
            Ply(cpu, 0xb13f);
            LdaAbsY(cpu, 0xb140, TASK_WORD_A);
        } while (Bne(cpu, 0xb143));
        return Rtl(cpu, 0xb145);
    }
    /* Two players: two faces. The second task remembers the first one. */
    GUEST_CALL(CreateTask(cpu, 0xb146, TASK_PORTRAIT_REACTION));
    SetAbsY(cpu, 0xb14d, TASK_WORD_B, 0);
    StyDp(cpu, 0xb153, 0xb6);
    GUEST_CALL(CreateTask(cpu, 0xb155, TASK_PORTRAIT_REACTION));
    SetAbsY(cpu, 0xb15c, TASK_WORD_B, 2);
    LdaDp(cpu, 0xb162, 0xb6);
    StaAbsY(cpu, 0xb164, TASK_WORD_D);
    Plx(cpu, 0xb167);
    for (;;) {
        Phx(cpu, 0xb168);
        Phy(cpu, 0xb169);
        JSR_AWAY(0xb16a, 0x83b180);   /* PortraitReactionsFrame */
        Ply(cpu, 0xb16d);
        /* Wait for both. */
        LdxAbsY(cpu, 0xb16e, TASK_WORD_D);
        LdaAbsX(cpu, 0xb171, TASK_WORD_A);
        if (!Bne(cpu, 0xb174)) {
            LdaAbsY(cpu, 0xb176, TASK_WORD_A);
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
        JSL_AWAY(0xb184, 0x808f5b);
        Plx(cpu, 0xb188);
        return Rts(cpu, 0xb189);
    }
    JSL_AWAY(0xb18a, 0x808f78);   /* WaitForFrame */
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
