/* The sets of colors, $80:D2FE-$80:D60B and $80:D82B.
 *
 * PaletteLoad takes the number of a set and jumps to a short routine that copies it from
 * bank $98 to the palette in memory. Most copy one row or part of one: number of bytes in A,
 * source in X, first color in Y, of 256. Colors 0-127 are for backgrounds, 128-255 for
 * sprites. The copy also marks the palette, and the next NMI uploads it. The tables of the
 * sky are longer; CourseSkyPaletteLoad picks one.
 *
 * A number that is too large hangs the game on purpose.
 *
 * docs/graphics-sets.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PALETTE_DIRTY = 0xa0,
    BALL_COLOR_PLACES = 0x80d3ed,
    STARTUP_COLOR_LIST = 0xd35b,            /* for CopyCoursePalette */
    PALETTE_ROUTINES = 0xd308, SKY_ROUTINES = 0xd835,
    STARTUP_BACKDROP = 0x98f908,

    /* Values. */
    DIRTY = 3, BALL_COLOR_BYTES = 0xe, PALETTE_SETS_END = 0x21, SPRITE_COLORS = 0x80,
    BALL_ONE_COLOR = 0x82, BALL_TWO_COLOR = 0x92, HALF_PALETTE = 0x100, WHOLE_PALETTE = 0x200,
};

/* The colors, all in bank $98. */
enum {
    COURSE_COLORS = 0xc000,
    SCENERY_RAMP_COLORS = 0xc330,
    BALL_ONE_COLORS = 0xc77a,
    BALL_TWO_COLORS = 0xc788,
    BALL_ONE_WATER_COLORS = 0xc796,
    BALL_TWO_WATER_COLORS = 0xc7a4,
    FIREBALL_COLORS = 0xc7b2,
    UNUSED_COLORS_6 = 0xc84e,
    CUP_SCENE_COLORS = 0xce42,
    STATUS_BAR_COLORS = 0xce48,
    STATUS_BAR_VERSUS_COLORS = 0xce84,
    STATUS_BAR_EVENT_COLORS = 0xceac,
    AWARD_COLORS = 0xcec4,
    AWARD_VERSUS_COLORS = 0xd0c4,
    AWARD_ROW_COLORS = 0xd0cc,
    AWARD_SPRITE_COLORS = 0xd272,
    SCORE_CARD_COLORS = 0xd2c2,
    SCORE_CARD_VERSUS_COLORS = 0xd302,
    AIMING_COLORS = 0xd3d6,
    SKY_TO_NIGHT_COLORS = 0xd4d0,
    SKY_TO_DAY_COLORS = 0xd4e6,
    COURSE_MAP_COLORS = 0xd770,
    COURSE_MAP_EXTRA_COLORS = 0xd870,
    COURSE_MAP_SPRITE_COLORS = 0xd970,
    CARRIER_DAY_COLORS = 0xdcb0,
    CARRIER_NIGHT_COLORS = 0xdcc0,
    KRACKO_COLORS = 0xdcf8,
    GAME_OVER_COLORS = 0xdd04,
    BATTLE_ENTRANCE_COLORS = 0xeaa4,
    BATTLE_SPRITE_COLORS = 0xebc4,
    BATTLE_BACKGROUND_COLORS = 0xecc4,
    FILE_SCREEN_COLORS = 0xee50,
    FILE_SCREEN_EXTRA_COLORS = 0xef50,
    FILE_SCREEN_SPRITE_COLORS = 0xf050,
    EDITOR_COLORS = 0xf198,
    EDITOR_SPRITE_COLORS = 0xf1f8,
    MAP_SELECT_COLORS = 0xf90a,
};

static RecompReturn PaletteBallOne(CpuState *cpu);
static RecompReturn PaletteBallTwo(CpuState *cpu);
static RecompReturn CourseSkyPaletteLoad(CpuState *cpu);

/* $80:D2FE: A = 0-31, Y = row for set 14. Load a set of colors into the palette. 0 is the
 * whole palette of a course; the document lists the rest. Larger numbers hang the game. */
static RecompReturn PaletteLoad(CpuState *cpu) {
    CmpImm(cpu, 0xd2fe, PALETTE_SETS_END);
    while (Bcs(cpu, 0xd301)) {}
    AslA(cpu, 0xd303);
    Tax(cpu, 0xd304);
    return JmpTableAway(cpu, 0xd305, PALETTE_ROUTINES);
}

/* $80:D34A: Entry 32: hang the game. */
static RecompReturn PaletteLoadHalt(CpuState *cpu) {
    return Halt(cpu, 0xd34a);
}

/* $80:D34C: Set 30: the colors of the first logo, and its backdrop. */
static RecompReturn PaletteStartup(CpuState *cpu) {
    LdaImm(cpu, 0xd34c, STARTUP_COLOR_LIST);
    GUEST_CALL(JslBody(cpu, 0xd34f, CopyCoursePalette));
    LdaLong(cpu, 0xd353, STARTUP_BACKDROP);
    StaAbs(cpu, 0xd357, PALETTE);
    return Rtl(cpu, 0xd35a);
}

/* $80:D369: Set 0: the whole palette of a course, then the colors of its scenery and sky
 * through PaletteCourseScenery. */
static RecompReturn PaletteCourse(CpuState *cpu) {
    /* All 256 colors at once, then the mark for the NMI. */
    LdaImm(cpu, 0xd369, WHOLE_PALETTE);
    LdxImm(cpu, 0xd36c, COURSE_COLORS);
    LdyImm(cpu, 0xd36f, PALETTE);
    Phb(cpu, 0xd372);
    Mvn(cpu, 0xd373, 0x98, 0x00);
    Plb(cpu, 0xd376);
    SetAbs(cpu, 0xd377, PALETTE_DIRTY, DIRTY);
    return Rtl(cpu, 0xd37d);
}

/* $80:D37E: Set 1: colors 32-63 again, then the sky for the present time of day. Used when
 * the score cards close during the aiming. */
static RecompReturn PaletteCourseScenery(CpuState *cpu) {
    GUEST_CALL(CopyPalette(cpu, 0xd37e, 0x40, COURSE_COLORS + 0x40, 0x20));
    /* The sky for the time of day. */
    LdaImm(cpu, 0xd38b, 0);
    LdxAbs(cpu, 0xd38e, IS_NIGHT);
    if (!Beq(cpu, 0xd391)) LdaImm(cpu, 0xd393, 1);
    return JmlBody(cpu, 0xd396, CourseSkyPaletteLoad);
}

/* $80:D39A: Set 31: the colors of the map selection of the extra courses. */
static RecompReturn PaletteMapSelect(CpuState *cpu) {
    LdxImm(cpu, 0xd39a, MAP_SELECT_COLORS);
    LdyImm(cpu, 0xd39d, 0);
    LdaImm(cpu, 0xd3a0, 0x40);
    return JmlBody(cpu, 0xd3a3, KdcHlePaletteCopy);
}

/* $80:D3A7: Set 2: the ordinary colors of both balls. */
static RecompReturn PaletteBalls(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xd3a7, PaletteBallOne));
    Bra(cpu, 0xd3ab);
    return PaletteBallTwo(cpu);
}

/* $80:D3AD: Set 3: the ordinary colors of player 1's ball, or those of a ball in the water. */
static RecompReturn PaletteBallOne(CpuState *cpu) {
    LdaImm(cpu, 0xd3ad, BALL_COLOR_BYTES);
    LdyImm(cpu, 0xd3b0, BALL_ONE_COLOR);
    LdxAbs(cpu, 0xd3b3, PLAYER_IN_WATER);
    if (!Beq(cpu, 0xd3b6)) {
        LdxImm(cpu, 0xd3b8, BALL_ONE_WATER_COLORS);
        Bra(cpu, 0xd3bb);
    } else {
        LdxImm(cpu, 0xd3bd, BALL_ONE_COLORS);
    }
    return JmlBody(cpu, 0xd3c0, KdcHlePaletteCopy);
}

/* $80:D3C4: Set 4: the ordinary colors of player 2's ball, or those of a ball in the water. */
static RecompReturn PaletteBallTwo(CpuState *cpu) {
    LdaImm(cpu, 0xd3c4, BALL_COLOR_BYTES);
    LdyImm(cpu, 0xd3c7, BALL_TWO_COLOR);
    LdxAbs(cpu, 0xd3ca, PLAYER_2_IN_WATER);
    if (!Beq(cpu, 0xd3cd)) {
        LdxImm(cpu, 0xd3cf, BALL_TWO_WATER_COLORS);
        Bra(cpu, 0xd3d2);
    } else {
        LdxImm(cpu, 0xd3d4, BALL_TWO_COLORS);
    }
    return JmlBody(cpu, 0xd3d7, KdcHlePaletteCopy);
}

/* $80:D3DB: Set 5: the fireball's colors for the ball of the player on turn. */
static RecompReturn PaletteFireball(CpuState *cpu) {
    LdxAbs(cpu, 0xd3db, TURN_PLAYER);
    LdaLongX(cpu, 0xd3de, BALL_COLOR_PLACES);
    Tay(cpu, 0xd3e2);
    LdxImm(cpu, 0xd3e3, FIREBALL_COLORS);
    LdaImm(cpu, 0xd3e6, 0xc);
    return JmlBody(cpu, 0xd3e9, KdcHlePaletteCopy);
}

/* $80:D3F1: Set 6: another set of colors for the ball of the player on turn. No caller was
 * found. */
static RecompReturn PaletteBallOther(CpuState *cpu) {
    LdxAbs(cpu, 0xd3f1, TURN_PLAYER);
    LdaLongX(cpu, 0xd3f4, BALL_COLOR_PLACES);
    Tay(cpu, 0xd3f8);
    LdxImm(cpu, 0xd3f9, UNUSED_COLORS_6);
    LdaImm(cpu, 0xd3fc, 0xc);
    return JmlBody(cpu, 0xd3ff, KdcHlePaletteCopy);
}

/* $80:D403: Set 7: the colors of the file screen, for the normal or the extra courses. */
static RecompReturn PaletteFileScreen(CpuState *cpu) {
    /* The backgrounds, for the normal or the extra courses. */
    LdxImm(cpu, 0xd403, FILE_SCREEN_COLORS);
    LdaAbs(cpu, 0xd406, EXTRA_COURSES);
    if (!Beq(cpu, 0xd409)) LdxImm(cpu, 0xd40b, FILE_SCREEN_EXTRA_COLORS);
    LdaImm(cpu, 0xd40e, HALF_PALETTE);
    LdyImm(cpu, 0xd411, 0);
    GUEST_CALL(JslGuest(cpu, 0xd414, AT(KdcHlePaletteCopy)));
    /* The sprites are the same for both. */
    LdaImm(cpu, 0xd418, HALF_PALETTE);
    LdxImm(cpu, 0xd41b, FILE_SCREEN_SPRITE_COLORS);
    LdyImm(cpu, 0xd41e, SPRITE_COLORS);
    return JmlBody(cpu, 0xd421, KdcHlePaletteCopy);
}

/* $80:D425: Set 8: the colors of the editor for the member's picture. */
static RecompReturn PalettePictureEditor(CpuState *cpu) {
    GUEST_CALL(CopyPalette(cpu, 0xd425, 0x80, EDITOR_SPRITE_COLORS, 0x80));
    LdaImm(cpu, 0xd432, 0x60);
    LdxImm(cpu, 0xd435, EDITOR_COLORS);
    LdyImm(cpu, 0xd438, 0x20);
    return JmlBody(cpu, 0xd43b, KdcHlePaletteCopy);
}

/* $80:D43F: Set 9: the status bar, for one or two players. */
static RecompReturn PaletteStatusBar(CpuState *cpu) {
    LdaImm(cpu, 0xd43f, 0x18);
    LdxImm(cpu, 0xd442, STATUS_BAR_COLORS);
    LdyAbs(cpu, 0xd445, TWO_PLAYER);
    if (!Beq(cpu, 0xd448)) LdxImm(cpu, 0xd44a, STATUS_BAR_VERSUS_COLORS);
    LdyImm(cpu, 0xd44d, 0x14);
    return JmlBody(cpu, 0xd450, KdcHlePaletteCopy);
}

/* $80:D454: Set 10: the status bar while it shows an event or a lesson. */
static RecompReturn PaletteStatusBarEvent(CpuState *cpu) {
    LdaImm(cpu, 0xd454, 0x18);
    LdxImm(cpu, 0xd457, STATUS_BAR_EVENT_COLORS);
    LdyImm(cpu, 0xd45a, 0x14);
    return JmlBody(cpu, 0xd45d, KdcHlePaletteCopy);
}

/* $80:D461: Set 11: the arrow and the panel of the aiming. */
static RecompReturn PaletteAiming(CpuState *cpu) {
    LdaImm(cpu, 0xd461, 0x10);
    LdxImm(cpu, 0xd464, AIMING_COLORS);
    LdyImm(cpu, 0xd467, 0xb2);
    return JmlBody(cpu, 0xd46a, KdcHlePaletteCopy);
}

/* $80:D46E: Set 12: three colors for the cup scene. */
static RecompReturn PaletteCupScene(CpuState *cpu) {
    LdxImm(cpu, 0xd46e, CUP_SCENE_COLORS);
    LdaImm(cpu, 0xd471, 6);
    LdyImm(cpu, 0xd474, 0xb2);
    return JmlBody(cpu, 0xd477, KdcHlePaletteCopy);
}

/* $80:D47B: Set 13: the whole palette of the ceremony. Two players change four colors of it,
 * and the sprites get one more row. */
static RecompReturn PaletteAwardStage(CpuState *cpu) {
    /* Backgrounds and sprites at once. */
    LdxImm(cpu, 0xd47b, AWARD_COLORS);
    LdaImm(cpu, 0xd47e, WHOLE_PALETTE);
    LdyImm(cpu, 0xd481, 0);
    GUEST_CALL(JslGuest(cpu, 0xd484, AT(KdcHlePaletteCopy)));
    /* Two players: four other colors. */
    LdaAbs(cpu, 0xd488, TWO_PLAYER);
    if (!Beq(cpu, 0xd48b)) {
        LdxImm(cpu, 0xd48d, AWARD_VERSUS_COLORS);
        LdaImm(cpu, 0xd490, 8);
        LdyImm(cpu, 0xd493, 0x1c);
        GUEST_CALL(JslGuest(cpu, 0xd496, AT(KdcHlePaletteCopy)));
    }
    /* The sprites' borrowed row. */
    LdxImm(cpu, 0xd49a, AWARD_SPRITE_COLORS);
    LdaImm(cpu, 0xd49d, 0x10);
    LdyImm(cpu, 0xd4a0, 0xb1);
    return JmlBody(cpu, 0xd4a3, KdcHlePaletteCopy);
}

/* $80:D4A7: Set 14: Y = number of a row. Colors for a sprite of the ceremony. */
static RecompReturn PaletteAwardRow(CpuState *cpu) {
    Tya(cpu, 0xd4a7);
    for (unsigned i = 0; i < 4; ++i)
        AslA(cpu, (uint16_t)(0xd4a8 + i));
    AddImm(cpu, 0xd4ac, AWARD_ROW_COLORS);
    Tax(cpu, 0xd4b0);
    LdaImm(cpu, 0xd4b1, 0x10);
    LdyImm(cpu, 0xd4b4, 0xb0);
    return JmlBody(cpu, 0xd4b7, KdcHlePaletteCopy);
}

/* $80:D4BB: Set 16: the score card, for one or two players. */
static RecompReturn PaletteScoreCard(CpuState *cpu) {
    LdxImm(cpu, 0xd4bb, SCORE_CARD_COLORS);
    LdaAbs(cpu, 0xd4be, TWO_PLAYER);
    if (!Beq(cpu, 0xd4c1)) LdxImm(cpu, 0xd4c3, SCORE_CARD_VERSUS_COLORS);
    LdaImm(cpu, 0xd4c6, 0x40);
    LdyImm(cpu, 0xd4c9, 0x20);
    return JmlBody(cpu, 0xd4cc, KdcHlePaletteCopy);
}

/* $80:D4D0: Set 15: one color, for the last scene in the cup. */
static RecompReturn PaletteCupLeave(CpuState *cpu) {
    LdxImm(cpu, 0xd4d0, AWARD_SPRITE_COLORS);
    LdaImm(cpu, 0xd4d3, 2);
    LdyImm(cpu, 0xd4d6, 0x81);
    return JmlBody(cpu, 0xd4d9, KdcHlePaletteCopy);
}

/* $80:D537: Set 18: colors 0-19 of the sceneries 2 and 6 by day, as BackdropRamp in
 * src/decomp_course_flow.c has them. No caller was found. */
static RecompReturn PaletteDayRamp(CpuState *cpu) {
    LdaImm(cpu, 0xd537, 0x28);
    LdxImm(cpu, 0xd53a, SCENERY_RAMP_COLORS);
    LdyImm(cpu, 0xd53d, 0);
    return JmlBody(cpu, 0xd540, KdcHlePaletteCopy);
}

/* $80:D544: Set 19: the sun or the moon of the change of the sky. */
static RecompReturn PaletteSkyChange(CpuState *cpu) {
    LdxImm(cpu, 0xd544, SKY_TO_DAY_COLORS);
    LdaAbs(cpu, 0xd547, IS_NIGHT);
    if (!Beq(cpu, 0xd54a)) LdxImm(cpu, 0xd54c, SKY_TO_NIGHT_COLORS);
    LdaImm(cpu, 0xd54f, 0xe);
    LdyImm(cpu, 0xd552, 0xb2);
    return JmlBody(cpu, 0xd555, KdcHlePaletteCopy);
}

/* $80:D559: Set 20: the ordinary colors of the row that aiming and scenes borrow. */
static RecompReturn PaletteEffects(CpuState *cpu) {
    LdxImm(cpu, 0xd559, COURSE_COLORS + 2 * 0xb1);
    LdaImm(cpu, 0xd55c, 0x1e);
    LdyImm(cpu, 0xd55f, 0xb1);
    return JmlBody(cpu, 0xd562, KdcHlePaletteCopy);
}

/* $80:D566: Set 21: the course map, for the normal or the extra courses, with the first four
 * rows of the sprites. */
static RecompReturn PaletteCourseMap(CpuState *cpu) {
    /* The first four rows of the sprites. */
    LdxImm(cpu, 0xd566, COURSE_COLORS + HALF_PALETTE);
    LdaImm(cpu, 0xd569, 0x80);
    LdyImm(cpu, 0xd56c, SPRITE_COLORS);
    GUEST_CALL(JslGuest(cpu, 0xd56f, AT(KdcHlePaletteCopy)));
    /* The backgrounds, for the normal or the extra courses. */
    LdxImm(cpu, 0xd573, COURSE_MAP_COLORS);
    LdaAbs(cpu, 0xd576, EXTRA_COURSES);
    if (!Beq(cpu, 0xd579)) LdxImm(cpu, 0xd57b, COURSE_MAP_EXTRA_COLORS);
    LdaImm(cpu, 0xd57e, HALF_PALETTE);
    LdyImm(cpu, 0xd581, 0);
    return JmlBody(cpu, 0xd584, KdcHlePaletteCopy);
}

/* $80:D588: Set 22: all sprites of the course map. */
static RecompReturn PaletteCourseMapSprites(CpuState *cpu) {
    LdxImm(cpu, 0xd588, COURSE_MAP_SPRITE_COLORS);
    LdaImm(cpu, 0xd58b, HALF_PALETTE);
    LdyImm(cpu, 0xd58e, SPRITE_COLORS);
    return JmlBody(cpu, 0xd591, KdcHlePaletteCopy);
}

/* $80:D595: Set 23: the whole palette of the game over screens. */
static RecompReturn PaletteGameOver(CpuState *cpu) {
    LdaImm(cpu, 0xd595, WHOLE_PALETTE);
    LdxImm(cpu, 0xd598, GAME_OVER_COLORS);
    LdyImm(cpu, 0xd59b, PALETTE);
    Phb(cpu, 0xd59e);
    Mvn(cpu, 0xd59f, 0x98, 0x00);
    Plb(cpu, 0xd5a2);
    SetAbs(cpu, 0xd5a3, PALETTE_DIRTY, DIRTY);
    return Rtl(cpu, 0xd5a9);
}

/* $80:D5AA: Set 26: the colors of player 1's ball, in the water or not. */
static RecompReturn PaletteBallOneDry(CpuState *cpu) {
    LdaImm(cpu, 0xd5aa, BALL_COLOR_BYTES);
    LdyImm(cpu, 0xd5ad, BALL_ONE_COLOR);
    LdxImm(cpu, 0xd5b0, BALL_ONE_COLORS);
    return JmlBody(cpu, 0xd5b3, KdcHlePaletteCopy);
}

/* $80:D5B7: Set 24: Kracko. */
static RecompReturn PaletteKracko(CpuState *cpu) {
    LdaImm(cpu, 0xd5b7, 0xc);
    LdxImm(cpu, 0xd5ba, KRACKO_COLORS);
    LdyImm(cpu, 0xd5bd, 0xe2);
    return JmlBody(cpu, 0xd5c0, KdcHlePaletteCopy);
}

/* $80:D5C4: Set 25: the ball that comes back, for RETURN_PLAYER, and its carrier by day or
 * by night. */
static RecompReturn PaletteBallReturn(CpuState *cpu) {
    /* The ball in the colors of its player. */
    LdxImm(cpu, 0xd5c4, BALL_ONE_COLORS);
    LdyImm(cpu, 0xd5c7, BALL_ONE_COLOR);
    LdaAbs(cpu, 0xd5ca, RETURN_PLAYER);
    if (!Beq(cpu, 0xd5cd)) {
        LdxImm(cpu, 0xd5cf, BALL_TWO_COLORS);
        LdyImm(cpu, 0xd5d2, BALL_TWO_COLOR);
    }
    LdaImm(cpu, 0xd5d5, BALL_COLOR_BYTES);
    GUEST_CALL(JslGuest(cpu, 0xd5d8, AT(KdcHlePaletteCopy)));
    /* The carrier, by day or by night. */
    LdxImm(cpu, 0xd5dc, CARRIER_DAY_COLORS);
    LdaAbs(cpu, 0xd5df, IS_NIGHT);
    if (!Beq(cpu, 0xd5e2)) LdxImm(cpu, 0xd5e4, CARRIER_NIGHT_COLORS);
    LdaImm(cpu, 0xd5e7, 0x10);
    LdyImm(cpu, 0xd5ea, 0xb1);
    return JmlBody(cpu, 0xd5ed, KdcHlePaletteCopy);
}

/* $80:D5F1: Set 27: a row of sprite colors for the final battle. */
static RecompReturn PaletteBattleEntrance(CpuState *cpu) {
    LdaImm(cpu, 0xd5f1, 0x20);
    LdxImm(cpu, 0xd5f4, BATTLE_ENTRANCE_COLORS);
    LdyImm(cpu, 0xd5f7, 0xb0);
    return JmlBody(cpu, 0xd5fa, KdcHlePaletteCopy);
}

/* $80:D5FE: Set 28: all sprites of the final battle. */
static RecompReturn PaletteBattleSprites(CpuState *cpu) {
    LdaImm(cpu, 0xd5fe, HALF_PALETTE);
    LdyImm(cpu, 0xd601, SPRITE_COLORS);
    LdxImm(cpu, 0xd604, BATTLE_SPRITE_COLORS);
    return JmlBody(cpu, 0xd607, KdcHlePaletteCopy);
}

/* $80:D60B: Set 29: all backgrounds of the final battle. */
static RecompReturn PaletteBattleBackgrounds(CpuState *cpu) {
    LdaImm(cpu, 0xd60b, HALF_PALETTE);
    LdyImm(cpu, 0xd60e, 0);
    LdxImm(cpu, 0xd611, BATTLE_BACKGROUND_COLORS);
    return JmlBody(cpu, 0xd614, KdcHlePaletteCopy);
}

/* $80:D82B: A = 0 for the day, 1 for the night. Copy the colors of the sky of the course
 * through src/decomp_course_flow.c. Larger numbers hang the game. */
static RecompReturn CourseSkyPaletteLoad(CpuState *cpu) {
    CmpImm(cpu, 0xd82b, 2);
    while (Bcs(cpu, 0xd82e)) {}
    AslA(cpu, 0xd830);
    Tax(cpu, 0xd831);
    return JmpTableAway(cpu, 0xd832, SKY_ROUTINES);
}

const KdcRoutine kdc_palette_sets_routines[] = {
    { 0x80d2fe, 0, 0, PaletteLoad, NULL },
    { 0x80d34a, 0, 0, PaletteLoadHalt, NULL },
    { 0x80d34c, 3, 0, PaletteStartup, NULL },
    { 0x80d369, 3, 0, PaletteCourse, NULL },
    { 0x80d37e, 0, 0, PaletteCourseScenery, NULL },
    { 0x80d39a, 3, 0, PaletteMapSelect, NULL },
    { 0x80d3a7, 3, 0, PaletteBalls, NULL },
    { 0x80d3ad, 3, 0, PaletteBallOne, NULL },
    { 0x80d3c4, 3, 0, PaletteBallTwo, NULL },
    { 0x80d3db, 3, 0, PaletteFireball, NULL },
    { 0x80d3f1, 3, 0, PaletteBallOther, NULL },
    { 0x80d403, 3, 0, PaletteFileScreen, NULL },
    { 0x80d425, 3, 0, PalettePictureEditor, NULL },
    { 0x80d43f, 3, 0, PaletteStatusBar, NULL },
    { 0x80d454, 3, 0, PaletteStatusBarEvent, NULL },
    { 0x80d461, 3, 0, PaletteAiming, NULL },
    { 0x80d46e, 3, 0, PaletteCupScene, NULL },
    { 0x80d47b, 3, 0, PaletteAwardStage, NULL },
    { 0x80d4a7, 3, 0, PaletteAwardRow, NULL },
    { 0x80d4bb, 3, 0, PaletteScoreCard, NULL },
    { 0x80d4d0, 3, 0, PaletteCupLeave, NULL },
    { 0x80d537, 3, 0, PaletteDayRamp, NULL },
    { 0x80d544, 3, 0, PaletteSkyChange, NULL },
    { 0x80d559, 3, 0, PaletteEffects, NULL },
    { 0x80d566, 3, 0, PaletteCourseMap, NULL },
    { 0x80d588, 3, 0, PaletteCourseMapSprites, NULL },
    { 0x80d595, 3, 0, PaletteGameOver, NULL },
    { 0x80d5aa, 3, 0, PaletteBallOneDry, NULL },
    { 0x80d5b7, 3, 0, PaletteKracko, NULL },
    { 0x80d5c4, 3, 0, PaletteBallReturn, NULL },
    { 0x80d5f1, 3, 0, PaletteBattleEntrance, NULL },
    { 0x80d5fe, 3, 0, PaletteBattleSprites, NULL },
    { 0x80d60b, 3, 0, PaletteBattleBackgrounds, NULL },
    { 0x80d82b, 0, 0, CourseSkyPaletteLoad, NULL },
};
const unsigned kdc_palette_sets_routine_count =
    sizeof(kdc_palette_sets_routines) / sizeof(kdc_palette_sets_routines[0]);
