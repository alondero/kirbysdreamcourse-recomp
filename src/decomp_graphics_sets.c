/* Everything that puts tiles into video memory in one call, $80:CA3D-$80:D2F4 and
 * $80:D618-$80:D809, with the screen layouts and the color math.
 *
 * Each family has one entry that takes the number of a set and jumps through a table:
 * layouts, scenery, windows, sprites, the score card and the switches on the course. A set
 * is mostly a compressed stream, decoded to $7F:0000, and a list that says where its parts
 * go. An entry of a list has a kind, a size, a long source address and a VRAM word address;
 * $FF ends the list. Some sets are plain data and only have the list. Others pick a list by
 * the player, the time of day or a switch.
 *
 * A number that is too large hangs the game on purpose. The colors are in
 * src/decomp_palette_sets.c.
 *
 * docs/graphics-sets.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    DISPLAY_LAYOUTS = 0x80cac7, ARROW_LISTS = 0x80cf06, READY_SIGN_LISTS = 0x80cff8,
    CUP_KIRBY_LISTS = 0x80d030, READY_FIGURE_LISTS = 0x80d0fc,
    READY_FIGURE_LISTS_PLAYER_2 = 0x80d10c, PLAYER_FIGURE_LISTS = 0x80d252,
    SOLO_CARD_STREAMS = 0x80d663, SOLO_CARD_BANKS = 0x80d66b,

    /* The routine of each set, by its number. */
    BACKDROP_ROUTINES = 0xcc03, SCENERY_ROUTINES = 0xcc8b, SECOND_SCENERY_ROUTINES = 0xcd65,
    WINDOW_ROUTINES = 0xcd93, SPRITE_ROUTINES = 0xce4f, CARD_ROUTINES = 0xd622,
    SWITCH_ROUTINES = 0xd7bf,

    /* Values. */
    FLOOR_WITH_WATER = 2, SWITCHES_END = 3, BACKDROPS_END = 4, CARDS_END = 4, WINDOWS_END = 6,
    SCENERIES_END = 8, SPRITE_SETS_END = 0x1c, SCENE_BUFFER = 0x39da, LAYER_BUFFER = 0xdadc,
};

/* The compressed streams, by the picture they hold. */
enum {
    CUP_LIGHT_STREAM = 0x929f3a, CUP_LIGHT_OTHER_SHAPE_STREAM = 0x92b840,
    CUP_SCENE_STREAM = 0x93ba06, HOLE_IN_ONE_STREAM = 0x93b2b0, SKY_TO_DAY_STREAM = 0x93db81,
    SKY_TO_DAY_STREAM_2 = 0x91d124, SKY_TO_NIGHT_STREAM = 0x93ab37, CARRIER_DAY_STREAM = 0x91fd84,
    CARRIER_NIGHT_STREAM = 0x93edb1, COURSE_TILES_STREAM_2 = 0x8bdab1,
    COURSE_TILES_STREAM = 0x909e9e, FILE_LETTERING_STREAM = 0x8c8000, FILE_SCREEN_STREAM = 0x8af2f9,
    COURSE_MAP_STREAM = 0x8acec0, AWARD_STAGE_STREAM = 0x919404, MAP_CLOUDS_STREAM = 0x8ebf86,
    STATUS_BAR_VERSUS_STREAM = 0x929505, STATUS_BAR_STREAM = 0x93a3b1, FONT_STREAM = 0x90fbbc,
    FONT_CLEAR_STREAM = 0x92c1f2, PATTERN_STREAM = 0x91bf95, COURSE_SPRITES_STREAM = 0x8dca0a,
    PENCIL_STREAM = 0x93fe96, FILE_DIGITS_STREAM = 0x92f368, READY_SIGN_STREAM = 0x93e7d5,
    MAP_SPRITES_STREAM = 0x8edd91, DEMO_SIGN_STREAM = 0x94cfa1, BATTLE_SPRITES_STREAM = 0x8dec8c,
    POWER_GLOW_STREAM = 0x93e1b6, SHOT_PANEL_STREAM = 0x90de0e, CARD_FILE_STREAM = 0x92fc08,
    VERSUS_CARD_STREAM = 0x94d99a, UNUSED_CARD_STREAM = 0x90d59c, UNUSED_CARD_STREAM_2 = 0x938800,
    LESSON_FRAME_STREAM = 0x94f222,
};
#define STREAM_PLACE(stream) ((uint16_t)(stream))
#define STREAM_BANK(stream) ((uint16_t)((uint32_t)(stream) >> 16))
/* As the paced decoder takes them: the bank of the output above that of the stream. */
#define DECODE_BANKS(output, stream) ((uint16_t)((output) << 8 | STREAM_BANK(stream)))

/* The upload lists, all in bank $80. */
enum {
    COURSE_TILES_LIST = 0xccb7, COURSE_TILES_AGAIN_LIST = 0xccd6, WATER_LIST = 0xccef,
    NO_WATER_LIST = 0xccf8, FILE_LETTERING_LIST = 0xcd10, FILE_SCREEN_LIST = 0xcd26,
    COURSE_MAP_LIST = 0xcd3c, AWARD_STAGE_LIST = 0xcd52, MAP_CLOUDS_LIST = 0xcd78,
    STATUS_BAR_VERSUS_LIST = 0xcdd1, STATUS_BAR_LIST = 0xcdc8, PORTRAIT_LIST = 0xcdda,
    FONT_LIST = 0xcdf0, STATUS_BAR_SELECTION_LIST = 0xce06, FONT_CLEAR_LIST = 0xce26,
    FILE_PATTERN_LIST = 0xce3c, COURSE_SPRITES_LIST = 0xce96, SHOT_SPRITES_LIST = 0xcea7,
    EFFECT_SPRITES_LIST = 0xceb8, WINNER_LIST = 0xced1, WINNER_PLAYER_2_LIST = 0xceda,
    POWER_BAR_LIST = 0xceeb, CUP_LEAVE_LIST = 0xcf4f, CUP_LIGHT_LIST = 0xcf70,
    CUP_LIGHT_OTHER_SHAPE_LIST = 0xcf81, CUP_SCENE_LIST = 0xcfaa, PENCIL_LIST = 0xcfcd,
    FILE_DIGITS_LIST = 0xcfd6, CARD_KIRBYS_LIST = 0xd043, CARD_DIGITS_LIST = 0xd064,
    HOLE_IN_ONE_LIST = 0xd08d, SKY_TO_DAY_LIST = 0xd0a6, SKY_TO_NIGHT_LIST = 0xd0b7,
    MAP_SPRITES_FEW_LIST = 0xd0cd, CARRIER_LIST = 0xd0de, KIRBY_APPEARS_LIST = 0xd224,
    KRACKO_LIST = 0xd235, DEMO_SIGN_LIST = 0xd28a, BATTLE_SPRITES_LIST = 0xd2b7,
    MAP_SPRITES_LIST = 0xd2eb, CARD_FILE_LIST = 0xd639, SCORE_CARD_LIST = 0xd673,
    UNUSED_CARD_LIST = 0xd696, UNUSED_CARD_LIST_2 = 0xd69f, LESSON_PATTERN_LIST = 0xd7a3,
    SCENERY_MAP_LIST = 0xd7ac, SKY_SWITCHES_DAY_LIST = 0xd7d5, SKY_SWITCHES_NIGHT_LIST = 0xd7de,
    SPINNER_SWITCHES_OFF_LIST = 0xd7f7, SPINNER_SWITCHES_ON_LIST = 0xd800,
    WATER_SWITCHES_LIST = 0xd822, WATER_SWITCHES_OFF_LIST = 0xd819,
};

static RecompReturn WindowsClear(CpuState *cpu);
static RecompReturn GraphicsDecodeTo(CpuState *cpu);
static RecompReturn SceneryWater(CpuState *cpu);

/* $80:CA3D: Set up the color math of a course: white is added to backgrounds 1 and 2, the
 * sprites and the backdrop, but only inside window 1, where these layers are cut from the
 * main screen. It shows nothing until something opens the window. */
RecompReturn ColorMathForCourse(CpuState *cpu) {
    Php(cpu, 0xca3d);
    Sep(cpu, 0xca3e, 0x20);
    /* All three parts of the fixed color at full. */
    LdaImm(cpu, 0xca40, 0xff);
    StaLong(cpu, 0xca42, COLDATA);
    /* Add at normal strength to backgrounds 1 and 2, the sprites and the backdrop. */
    LdaImm(cpu, 0xca46, 0x33);
    StaLong(cpu, 0xca48, CGADSUB);
    /* Window 1 cuts the sprites, backgrounds 1 and 2, and is the color window. */
    LdaImm(cpu, 0xca4c, 0x22);
    StaLong(cpu, 0xca4e, WOBJSEL);
    LdaImm(cpu, 0xca52, 0x13);
    StaLong(cpu, 0xca54, TMW);
    Plp(cpu, 0xca58);
    return Rtl(cpu, 0xca59);
}

/* $80:CA5A: Set up the color window for the title and the final battle: both windows on for
 * it, both empty. Goes on in WindowsClear. */
RecompReturn WindowsForTitle(CpuState *cpu) {
    Php(cpu, 0xca5a);
    Sep(cpu, 0xca5b, 0x20);
    /* Both windows make up the color window. */
    LdaImm(cpu, 0xca5d, 0xa0);
    StaLong(cpu, 0xca5f, WOBJSEL);
    /* Window 2 has its left edge right of its right edge: it is empty. */
    LdaImm(cpu, 0xca63, 0x80);
    StaLong(cpu, 0xca65, WH2);
    DecA(cpu, 0xca69);
    StaLong(cpu, 0xca6a, WH3);
    Bra(cpu, 0xca6e);
    return WindowsClear(cpu);
}

/* $80:CA70: Set up the color window for a course: window 1 for the color math, and empty.
 * Goes on in WindowsClear. */
RecompReturn WindowsForCourse(CpuState *cpu) {
    Php(cpu, 0xca70);
    Sep(cpu, 0xca71, 0x20);
    /* Only window 1 makes up the color window. */
    LdaImm(cpu, 0xca73, 0x20);
    StaLong(cpu, 0xca75, WOBJSEL);
    return WindowsClear(cpu);
}

/* $80:CA79: The rest of the two window setups: color math only inside the color window, no
 * window on the second screen, and window 1 empty, its left edge being right of its right
 * edge. Restores the flags that the caller pushed. */
static RecompReturn WindowsClear(CpuState *cpu) {
    /* Where the color math applies, and how windows combine. */
    LdaImm(cpu, 0xca79, 0x10);
    StaLong(cpu, 0xca7b, CGWSEL);
    LdaImm(cpu, 0xca7f, 0);
    StaLong(cpu, 0xca81, WBGLOG);
    StaLong(cpu, 0xca85, WOBJLOG);
    LdaImm(cpu, 0xca89, 0);
    StaLong(cpu, 0xca8b, TSW);
    /* Window 1 is empty. */
    LdaImm(cpu, 0xca8f, 0x80);
    StaLong(cpu, 0xca91, WH0);
    DecA(cpu, 0xca95);
    StaLong(cpu, 0xca96, WH1);
    Plp(cpu, 0xca9a);
    return Rtl(cpu, 0xca9b);
}

/* $80:CA9C: A:X = compressed stream. Decode it to $7F:0000. */
static RecompReturn GraphicsDecode(CpuState *cpu) {
    LdyImm(cpu, 0xca9c, 0);
    return GraphicsDecodeTo(cpu);
}

/* $80:CA9F: A:X = compressed stream, Y = address in bank $7F. Decode it there. */
static RecompReturn GraphicsDecodeTo(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The decoder writes to the data bank, $7F. */
    Pea(cpu, 0xca9f, 0x7e7f);
    Plb(cpu, 0xcaa2);
    JSL_AWAY(0xcaa3, AT(KdcHleCourseStreamDecode));
    Plb(cpu, 0xcaa7);
    return Rtl(cpu, 0xcaa8);
    }
}

/* $80:CAA9: A:X = compressed stream, Y = upload list in bank $80. Decode to $7F:0000 and
 * queue the list for the next vertical blanks. */
static RecompReturn GraphicsDecodeAndUpload(CpuState *cpu) {
    GUEST_RESUMABLE {
    Pea(cpu, 0xcaa9, 0x7e7f);
    Plb(cpu, 0xcaac);
    Phy(cpu, 0xcaad);
    LdyImm(cpu, 0xcaae, 0);
    JSL_AWAY(0xcab1, AT(KdcHleCourseStreamDecode));
    /* Queue the list when the pictures are there. */
    Pla(cpu, 0xcab5);
    GUEST_CALL(JslGuest(cpu, 0xcab6, AT(KdcHleUploadListQueue)));
    Plb(cpu, 0xcaba);
    return Rtl(cpu, 0xcabb);
    }
}

/* $80:CABC: A = number of a layout. Apply it: mode, sprites and the places of the four
 * backgrounds. 0 is the course; the document has the rest. */
RecompReturn DisplayLayoutLoad(CpuState *cpu) {
    LdaWordTable(cpu, 0xcabc, DISPLAY_LAYOUTS);
    GUEST_CALL(JslBody(cpu, 0xcac2, DisplayLayoutApply));
    return Rtl(cpu, 0xcac6);
}

/* $80:CBF9: A = 0-3. Start the tasks that decode the pictures of a scene while the game goes
 * on: 0 cup scene, 1 hole in one, 2 change of the sky, 3 return of a fallen ball. FADE_BUSY
 * tells when a task is done. Larger numbers hang the game. */
static RecompReturn BackdropDecodeStart(CpuState *cpu) {
    CmpImm(cpu, 0xcbf9, BACKDROPS_END);
    while (Bcs(cpu, 0xcbfc)) {}
    AslA(cpu, 0xcbfe);
    Tax(cpu, 0xcbff);
    return JmpTableAway(cpu, 0xcc00, BACKDROP_ROUTINES);
}

/* $80:CC0B: Set 0: the light of the cup scene for the shape of the cup, then its other
 * pictures. */
static RecompReturn BackdropCupScene(CpuState *cpu) {
    /* The light of a normal cup, or that of the other shape. */
    LdxImm(cpu, 0xcc0b, STREAM_PLACE(CUP_LIGHT_STREAM));
    LdaImm(cpu, 0xcc0e, DECODE_BANKS(0x7f, CUP_LIGHT_STREAM));
    LdyAbs(cpu, 0xcc11, CUP_SHAPE);
    if (!Beq(cpu, 0xcc14)) {
        LdxImm(cpu, 0xcc16, STREAM_PLACE(CUP_LIGHT_OTHER_SHAPE_STREAM));
        LdaImm(cpu, 0xcc19, DECODE_BANKS(0x7f, CUP_LIGHT_OTHER_SHAPE_STREAM));
    }
    LdyImm(cpu, 0xcc1c, 0);
    /* The first task works at the usual pace, the second at the same number of bytes. */
    GUEST_CALL(JslBody(cpu, 0xcc1f, PacedDecodeStart));
    LdxImm(cpu, 0xcc23, STREAM_PLACE(CUP_SCENE_STREAM));
    LdaImm(cpu, 0xcc26, DECODE_BANKS(0x7e, CUP_SCENE_STREAM));
    LdyImm(cpu, 0xcc29, SCENE_BUFFER);
    return JmlBody(cpu, 0xcc2c, PacedDecodeStartAt);
}

/* $80:CC30: Set 1: the letters and fireworks of the hole in one. */
static RecompReturn BackdropHoleInOne(CpuState *cpu) {
    LdaImm(cpu, 0xcc30, DECODE_BANKS(0x7e, HOLE_IN_ONE_STREAM));
    LdxImm(cpu, 0xcc33, STREAM_PLACE(HOLE_IN_ONE_STREAM));
    LdyImm(cpu, 0xcc36, SCENE_BUFFER);
    return JmlBody(cpu, 0xcc39, PacedDecodeStart);
}

/* $80:CC3D: Set 2: the pictures for the sky that is coming. The change to day has a second
 * stream. */
static RecompReturn BackdropSkyChange(CpuState *cpu) {
    /* By day: what comes first, and a second stream for the larger buffer. */
    LdaAbs(cpu, 0xcc3d, IS_NIGHT);
    if (!Bne(cpu, 0xcc40)) {
        LdaImm(cpu, 0xcc42, DECODE_BANKS(0x7e, SKY_TO_DAY_STREAM));
        LdxImm(cpu, 0xcc45, STREAM_PLACE(SKY_TO_DAY_STREAM));
        LdyImm(cpu, 0xcc48, SCENE_BUFFER);
        GUEST_CALL(JslBody(cpu, 0xcc4b, PacedDecodeStart));
        LdaImm(cpu, 0xcc4f, DECODE_BANKS(0x7f, SKY_TO_DAY_STREAM_2));
        LdxImm(cpu, 0xcc52, STREAM_PLACE(SKY_TO_DAY_STREAM_2));
        LdyImm(cpu, 0xcc55, 0);
        return JmlBody(cpu, 0xcc58, PacedDecodeStartAt);
    }
    /* By night: one stream. */
    LdaImm(cpu, 0xcc5c, DECODE_BANKS(0x7e, SKY_TO_NIGHT_STREAM));
    LdxImm(cpu, 0xcc5f, STREAM_PLACE(SKY_TO_NIGHT_STREAM));
    LdyImm(cpu, 0xcc62, SCENE_BUFFER);
    return JmlBody(cpu, 0xcc65, PacedDecodeStart);
}

/* $80:CC69: Set 3: the carrier that brings a fallen ball back, by day or by night. */
static RecompReturn BackdropBallReturn(CpuState *cpu) {
    LdaImm(cpu, 0xcc69, DECODE_BANKS(0x7e, CARRIER_DAY_STREAM));
    LdxImm(cpu, 0xcc6c, STREAM_PLACE(CARRIER_DAY_STREAM));
    LdyAbs(cpu, 0xcc6f, IS_NIGHT);
    if (!Beq(cpu, 0xcc72)) {
        LdaImm(cpu, 0xcc74, DECODE_BANKS(0x7e, CARRIER_NIGHT_STREAM));
        LdxImm(cpu, 0xcc77, STREAM_PLACE(CARRIER_NIGHT_STREAM));
    }
    LdyImm(cpu, 0xcc7a, SCENE_BUFFER);
    return JmlBody(cpu, 0xcc7d, PacedDecodeStart);
}

/* $80:CC81: A = 0-6. Load tiles for the backgrounds: 0 course, 1 the part of it that the
 * score cards overwrote, 2 water, 3 cards of the files, 4 file screen, 5 course map, 6 award
 * stage. Larger numbers hang the game. */
static RecompReturn ReloadScenery(CpuState *cpu) {
    CmpImm(cpu, 0xcc81, SCENERIES_END);
    while (Bcs(cpu, 0xcc84)) {}
    AslA(cpu, 0xcc86);
    Tax(cpu, 0xcc87);
    return JmpTableAway(cpu, 0xcc88, SCENERY_ROUTINES);
}

/* $80:CC9B: Entry 7: hang the game. */
static RecompReturn ReloadSceneryHalt(CpuState *cpu) {
    return Halt(cpu, 0xcc9b);
}

/* $80:CC9D: Set 0: both streams of tiles that all courses share. */
static RecompReturn SceneryCourse(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The first stream goes to $7F:2000, right behind where the second one goes, so that one
     * list uploads both. */
    LdaImm(cpu, 0xcc9d, STREAM_BANK(COURSE_TILES_STREAM_2));
    LdxImm(cpu, 0xcca0, STREAM_PLACE(COURSE_TILES_STREAM_2));
    LdyImm(cpu, 0xcca3, 0x2000);
    JSL_AWAY(0xcca6, AT(GraphicsDecodeTo));
    LdaImm(cpu, 0xccaa, STREAM_BANK(COURSE_TILES_STREAM));
    LdxImm(cpu, 0xccad, STREAM_PLACE(COURSE_TILES_STREAM));
    LdyImm(cpu, 0xccb0, COURSE_TILES_LIST);
    return JmlBody(cpu, 0xccb3, GraphicsDecodeAndUpload);
    }
}

/* $80:CCC0: Set 1: the second stream of the course again, which has the first $2000 bytes of
 * its tiles. On a course whose moving floor is kind 2, the water tiles as well. */
static RecompReturn SceneryAfterCards(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xccc0, STREAM_BANK(COURSE_TILES_STREAM));
    LdxImm(cpu, 0xccc3, STREAM_PLACE(COURSE_TILES_STREAM));
    LdyImm(cpu, 0xccc6, COURSE_TILES_AGAIN_LIST);
    JSL_AWAY(0xccc9, AT(GraphicsDecodeAndUpload));
    /* Water shares this place. */
    LdaAbs(cpu, 0xcccd, MOVING_FLOOR);
    CmpImm(cpu, 0xccd0, FLOOR_WITH_WATER);
    if (Beq(cpu, 0xccd3)) return SceneryWater(cpu);
    return Rtl(cpu, 0xccd5);
    }
}

/* $80:CCDF: Set 2: the tiles of the water surface, or empty ones when WATER_OFF is set. */
static RecompReturn SceneryWater(CpuState *cpu) {
    LdaImm(cpu, 0xccdf, WATER_LIST);
    LdxAbs(cpu, 0xcce2, WATER_OFF);
    if (!Beq(cpu, 0xcce5)) LdaImm(cpu, 0xcce7, NO_WATER_LIST);
    GUEST_CALL(JslGuest(cpu, 0xccea, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xccee);
}

/* $80:CD03: Set 3: the lettering of the file and record screens. */
static RecompReturn SceneryFileCards(CpuState *cpu) {
    LdaImm(cpu, 0xcd03, STREAM_BANK(FILE_LETTERING_STREAM));
    LdxImm(cpu, 0xcd06, STREAM_PLACE(FILE_LETTERING_STREAM));
    LdyImm(cpu, 0xcd09, FILE_LETTERING_LIST);
    return JmlBody(cpu, 0xcd0c, GraphicsDecodeAndUpload);
}

/* $80:CD19: Set 4: the frames and pictures of the file screen. */
static RecompReturn SceneryFileScreen(CpuState *cpu) {
    LdaImm(cpu, 0xcd19, STREAM_BANK(FILE_SCREEN_STREAM));
    LdxImm(cpu, 0xcd1c, STREAM_PLACE(FILE_SCREEN_STREAM));
    LdyImm(cpu, 0xcd1f, FILE_SCREEN_LIST);
    return JmlBody(cpu, 0xcd22, GraphicsDecodeAndUpload);
}

/* $80:CD2F: Set 5: the tiles of the course map. */
static RecompReturn SceneryCourseMap(CpuState *cpu) {
    LdaImm(cpu, 0xcd2f, STREAM_BANK(COURSE_MAP_STREAM));
    LdxImm(cpu, 0xcd32, STREAM_PLACE(COURSE_MAP_STREAM));
    LdyImm(cpu, 0xcd35, COURSE_MAP_LIST);
    return JmlBody(cpu, 0xcd38, GraphicsDecodeAndUpload);
}

/* $80:CD45: Set 6: the stage of the ceremony. */
static RecompReturn SceneryAwardStage(CpuState *cpu) {
    LdaImm(cpu, 0xcd45, STREAM_BANK(AWARD_STAGE_STREAM));
    LdxImm(cpu, 0xcd48, STREAM_PLACE(AWARD_STAGE_STREAM));
    LdyImm(cpu, 0xcd4b, AWARD_STAGE_LIST);
    return JmlBody(cpu, 0xcd4e, GraphicsDecodeAndUpload);
}

/* $80:CD5B: A = 0. Load a second set of background tiles; only the course map has one. 1
 * hangs the game, as do larger numbers. */
static RecompReturn ScenerySecondLoad(CpuState *cpu) {
    CmpImm(cpu, 0xcd5b, 2);
    while (Bcs(cpu, 0xcd5e)) {}
    AslA(cpu, 0xcd60);
    Tax(cpu, 0xcd61);
    return JmpTableAway(cpu, 0xcd62, SECOND_SCENERY_ROUTINES);
}

/* $80:CD69: Entry 1: hang the game. */
static RecompReturn ScenerySecondHalt(CpuState *cpu) {
    return Halt(cpu, 0xcd69);
}

/* $80:CD6B: Set 0: the clouds of the course map, in two places. */
static RecompReturn SceneryMapClouds(CpuState *cpu) {
    LdaImm(cpu, 0xcd6b, STREAM_BANK(MAP_CLOUDS_STREAM));
    LdxImm(cpu, 0xcd6e, STREAM_PLACE(MAP_CLOUDS_STREAM));
    LdyImm(cpu, 0xcd71, MAP_CLOUDS_LIST);
    return JmlBody(cpu, 0xcd74, GraphicsDecodeAndUpload);
}

/* $80:CD89: A = 0-4. Load the tiles for text and windows: 0 status bar, 1 font, 2 status bar
 * of the course selection, 3 font without a background, 4 pattern of the file screen. Larger
 * numbers hang the game. */
static RecompReturn WindowGraphicsLoad(CpuState *cpu) {
    CmpImm(cpu, 0xcd89, WINDOWS_END);
    while (Bcs(cpu, 0xcd8c)) {}
    AslA(cpu, 0xcd8e);
    Tax(cpu, 0xcd8f);
    return JmpTableAway(cpu, 0xcd90, WINDOW_ROUTINES);
}

/* $80:CD9F: Entry 5: hang the game. */
static RecompReturn WindowGraphicsHalt(CpuState *cpu) {
    return Halt(cpu, 0xcd9f);
}

/* $80:CDA1: Set 0: the tiles of the status bar for one or two players. One player also gets
 * his portrait from $7E:EABB. */
static RecompReturn WindowStatusBar(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Two players. */
    LdyAbs(cpu, 0xcda1, TWO_PLAYER);
    if (!Beq(cpu, 0xcda4)) {
        LdaImm(cpu, 0xcda6, STREAM_BANK(STATUS_BAR_VERSUS_STREAM));
        LdxImm(cpu, 0xcda9, STREAM_PLACE(STATUS_BAR_VERSUS_STREAM));
        LdyImm(cpu, 0xcdac, STATUS_BAR_VERSUS_LIST);
        return JmlBody(cpu, 0xcdaf, GraphicsDecodeAndUpload);
    }
    /* One player: the tiles, then the portrait. */
    LdaImm(cpu, 0xcdb3, STREAM_BANK(STATUS_BAR_STREAM));
    LdxImm(cpu, 0xcdb6, STREAM_PLACE(STATUS_BAR_STREAM));
    LdyImm(cpu, 0xcdb9, STATUS_BAR_LIST);
    JSL_AWAY(0xcdbc, AT(GraphicsDecodeAndUpload));
    GUEST_CALL(QueueUpload(cpu, 0xcdc0, PORTRAIT_LIST));
    return Rtl(cpu, 0xcdc7);
    }
}

/* $80:CDE3: Set 1: the font on a filled background. */
static RecompReturn WindowFont(CpuState *cpu) {
    LdaImm(cpu, 0xcde3, STREAM_BANK(FONT_STREAM));
    LdxImm(cpu, 0xcde6, STREAM_PLACE(FONT_STREAM));
    LdyImm(cpu, 0xcde9, FONT_LIST);
    return JmlBody(cpu, 0xcdec, GraphicsDecodeAndUpload);
}

/* $80:CDF9: Set 2: the status bar of two players and one empty tile, for the course
 * selection. */
static RecompReturn WindowStatusBarVersus(CpuState *cpu) {
    LdaImm(cpu, 0xcdf9, STREAM_BANK(STATUS_BAR_VERSUS_STREAM));
    LdxImm(cpu, 0xcdfc, STREAM_PLACE(STATUS_BAR_VERSUS_STREAM));
    LdyImm(cpu, 0xcdff, STATUS_BAR_SELECTION_LIST);
    return JmlBody(cpu, 0xce02, GraphicsDecodeAndUpload);
}

/* $80:CE19: Set 3: the font on a clear background. No caller was found. */
static RecompReturn WindowFontClear(CpuState *cpu) {
    LdaImm(cpu, 0xce19, STREAM_BANK(FONT_CLEAR_STREAM));
    LdxImm(cpu, 0xce1c, STREAM_PLACE(FONT_CLEAR_STREAM));
    LdyImm(cpu, 0xce1f, FONT_CLEAR_LIST);
    return JmlBody(cpu, 0xce22, GraphicsDecodeAndUpload);
}

/* $80:CE2F: Set 4: the pattern behind the file screen. */
static RecompReturn WindowFilePattern(CpuState *cpu) {
    LdaImm(cpu, 0xce2f, STREAM_BANK(PATTERN_STREAM));
    LdxImm(cpu, 0xce32, STREAM_PLACE(PATTERN_STREAM));
    LdyImm(cpu, 0xce35, FILE_PATTERN_LIST);
    return JmlBody(cpu, 0xce38, GraphicsDecodeAndUpload);
}

/* $80:CE45: A = 0-26, Y = picture for set 18. Load a set of sprite tiles. 0 is the full set
 * of a course; the others replace parts of it for a scene. Larger numbers hang the game. The
 * document lists them. */
static RecompReturn GraphicsLoad(CpuState *cpu) {
    CmpImm(cpu, 0xce45, SPRITE_SETS_END);
    while (Bcs(cpu, 0xce48)) {}
    AslA(cpu, 0xce4a);
    Tax(cpu, 0xce4b);
    return JmpTableAway(cpu, 0xce4c, SPRITE_ROUTINES);
}

/* $80:CE87: Entry 27: hang the game. */
static RecompReturn GraphicsLoadHalt(CpuState *cpu) {
    return Halt(cpu, 0xce87);
}

/* $80:CE89: Set 0: all sprite tiles of a course. */
static RecompReturn SpritesCourse(CpuState *cpu) {
    LdaImm(cpu, 0xce89, STREAM_BANK(COURSE_SPRITES_STREAM));
    LdxImm(cpu, 0xce8c, STREAM_PLACE(COURSE_SPRITES_STREAM));
    LdyImm(cpu, 0xce8f, COURSE_SPRITES_LIST);
    return JmlBody(cpu, 0xce92, GraphicsDecodeAndUpload);
}

/* $80:CE9F: Set 1: put back the part at $6100 that the cup scene, the sky and other scenes
 * overwrite. */
static RecompReturn SpritesShotBack(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xce9f, SHOT_SPRITES_LIST));
    return Rtl(cpu, 0xcea6);
}

/* $80:CEB0: Set 2: put back the stars and puffs at $6400, where the arrow and the power bar
 * are during the aiming. */
static RecompReturn SpritesEffectsBack(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xceb0, EFFECT_SPRITES_LIST));
    return Rtl(cpu, 0xceb7);
}

/* $80:CEC1: Set 26: the picture of the winner of the hole, by HOLE_WINNER, for the end of
 * the cup scene. */
static RecompReturn SpritesWinner(CpuState *cpu) {
    LdaImm(cpu, 0xcec1, WINNER_LIST);
    LdxAbs(cpu, 0xcec4, HOLE_WINNER);
    if (!Beq(cpu, 0xcec7)) LdaImm(cpu, 0xcec9, WINNER_PLAYER_2_LIST);
    GUEST_CALL(JslGuest(cpu, 0xcecc, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xced0);
}

/* $80:CEE3: Set 4: the bar of the power meter. */
static RecompReturn SpritesPowerBar(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xcee3, POWER_BAR_LIST));
    return Rtl(cpu, 0xceea);
}

/* $80:CEF4: Set 3: the aiming arrow for the player on turn, whose handicap decides its
 * picture. Applies the handicap first. */
static RecompReturn SpritesArrow(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xcef4, AT(KdcFlowHandicapApply)));
    /* The picture depends on the power that the handicap leaves. */
    LdaAbs(cpu, 0xcef8, SHOT_POWER_LEVEL);
    LdaWordTable(cpu, 0xcefb, ARROW_LISTS);
    GUEST_CALL(JslGuest(cpu, 0xcf01, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xcf05);
}

/* $80:CF47: Set 8: the pictures for the winner who leaves the cup. */
static RecompReturn SpritesCupLeave(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xcf47, CUP_LEAVE_LIST));
    return Rtl(cpu, 0xcf4e);
}

/* $80:CF60: Set 13: the light of the cup scene, decoded before by BackdropCupScene, for the
 * shape of the cup. */
static RecompReturn SpritesCupLight(CpuState *cpu) {
    LdaImm(cpu, 0xcf60, CUP_LIGHT_LIST);
    LdxAbs(cpu, 0xcf63, CUP_SHAPE);
    if (!Beq(cpu, 0xcf66)) LdaImm(cpu, 0xcf68, CUP_LIGHT_OTHER_SHAPE_LIST);
    GUEST_CALL(JslGuest(cpu, 0xcf6b, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xcf6f);
}

/* $80:CFA2: Set 14: the other pictures of the cup scene, from $7E:39DA. */
static RecompReturn SpritesCupScene(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xcfa2, CUP_SCENE_LIST));
    return Rtl(cpu, 0xcfa9);
}

/* $80:CFB3: Set 5: the pencil, other signs and digits of the file screen. */
static RecompReturn SpritesFileScreen(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The pencil and other signs. */
    LdaImm(cpu, 0xcfb3, STREAM_BANK(PENCIL_STREAM));
    LdxImm(cpu, 0xcfb6, STREAM_PLACE(PENCIL_STREAM));
    LdyImm(cpu, 0xcfb9, PENCIL_LIST);
    JSL_AWAY(0xcfbc, AT(GraphicsDecodeAndUpload));
    /* The digits. */
    LdaImm(cpu, 0xcfc0, STREAM_BANK(FILE_DIGITS_STREAM));
    LdxImm(cpu, 0xcfc3, STREAM_PLACE(FILE_DIGITS_STREAM));
    LdyImm(cpu, 0xcfc6, FILE_DIGITS_LIST);
    return JmlBody(cpu, 0xcfc9, GraphicsDecodeAndUpload);
    }
}

/* $80:CFDF: Set 6: decode the ready sign and upload the parts for the player on turn. */
static RecompReturn SpritesReadySign(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xcfdf, STREAM_BANK(READY_SIGN_STREAM));
    LdxImm(cpu, 0xcfe2, STREAM_PLACE(READY_SIGN_STREAM));
    LdyImm(cpu, 0xcfe5, SCENE_BUFFER);
    JSL_AWAY(0xcfe8, AT(KdcHleCourseStreamDecode));
    LdxAbs(cpu, 0xcfec, TURN_PLAYER);
    LdaLongX(cpu, 0xcfef, READY_SIGN_LISTS);
    GUEST_CALL(JslGuest(cpu, 0xcff3, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xcff7);
    }
}

/* $80:D01E: Set 7: the figures in the cup scene, by which of the balls sank. */
static RecompReturn SpritesCupKirbys(CpuState *cpu) {
    /* Bit 0: player 1 is in the cup; bit 1: player 2. */
    LdaAbs(cpu, 0xd01e, PLAYER_2_SINKING);
    LsrA(cpu, 0xd021);
    OraAbs(cpu, 0xd022, PLAYER_SINKING);
    LdaWordTable(cpu, 0xd025, CUP_KIRBY_LISTS);
    GUEST_CALL(JslGuest(cpu, 0xd02b, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xd02f);
}

/* $80:D054: Set 10: the figures of both players, for the card after a hole. */
static RecompReturn SpritesCardKirbys(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xd054, CARD_KIRBYS_LIST));
    return Rtl(cpu, 0xd05b);
}

/* $80:D05C: Set 9: the large digits of the score card. */
static RecompReturn SpritesCardDigits(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xd05c, CARD_DIGITS_LIST));
    return Rtl(cpu, 0xd063);
}

/* $80:D085: Set 11: the letters and fireworks of the hole in one, from $7E:39DA. */
static RecompReturn SpritesHoleInOne(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xd085, HOLE_IN_ONE_LIST));
    return Rtl(cpu, 0xd08c);
}

/* $80:D096: Set 12: the pictures for the change of the sky, by the new time of day, from the
 * two buffers. */
static RecompReturn SpritesSkyChange(CpuState *cpu) {
    LdaImm(cpu, 0xd096, SKY_TO_DAY_LIST);
    LdxAbs(cpu, 0xd099, IS_NIGHT);
    if (!Beq(cpu, 0xd09c)) LdaImm(cpu, 0xd09e, SKY_TO_NIGHT_LIST);
    GUEST_CALL(JslGuest(cpu, 0xd0a1, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xd0a5);
}

/* $80:D0C0: Set 15: the first part of the sprites of the course map. No caller was found. */
static RecompReturn SpritesMapFew(CpuState *cpu) {
    LdaImm(cpu, 0xd0c0, STREAM_BANK(MAP_SPRITES_STREAM));
    LdxImm(cpu, 0xd0c3, STREAM_PLACE(MAP_SPRITES_STREAM));
    LdyImm(cpu, 0xd0c6, MAP_SPRITES_FEW_LIST);
    return JmlBody(cpu, 0xd0c9, GraphicsDecodeAndUpload);
}

/* $80:D0D6: Set 16: the carrier that brings a fallen ball back, from $7E:39DA. */
static RecompReturn SpritesBallReturn(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xd0d6, CARRIER_LIST));
    return Rtl(cpu, 0xd0dd);
}

/* $80:D0E7: Set 18: Y = 0-7. One picture of the figure that walks to the ball before the
 * first shot, in the version for the player on turn. */
static RecompReturn SpritesReadyFigure(CpuState *cpu) {
    Tya(cpu, 0xd0e7);
    LdaWordTable(cpu, 0xd0e8, READY_FIGURE_LISTS);
    LdyAbs(cpu, 0xd0ee, TURN);
    if (!Beq(cpu, 0xd0f1)) LdaLongX(cpu, 0xd0f3, READY_FIGURE_LISTS_PLAYER_2);
    GUEST_CALL(JslGuest(cpu, 0xd0f7, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xd0fb);
}

/* $80:D21C: Set 21: Kirby appears with a new life. */
static RecompReturn SpritesKirbyAppears(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xd21c, KIRBY_APPEARS_LIST));
    return Rtl(cpu, 0xd223);
}

/* $80:D22D: Set 17: Kracko. */
static RecompReturn SpritesKracko(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xd22d, KRACKO_LIST));
    return Rtl(cpu, 0xd234);
}

/* $80:D246: Set 19: a figure for the player on turn. No caller was found. */
static RecompReturn SpritesPlayerFigure(CpuState *cpu) {
    LdxAbs(cpu, 0xd246, TURN_PLAYER);
    LdaLongX(cpu, 0xd249, PLAYER_FIGURE_LISTS);
    GUEST_CALL(JslGuest(cpu, 0xd24d, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xd251);
}

/* $80:D278: Set 20: the pad and the word for a demo. */
static RecompReturn SpritesDemoSign(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xd278, STREAM_BANK(DEMO_SIGN_STREAM));
    LdxImm(cpu, 0xd27b, STREAM_PLACE(DEMO_SIGN_STREAM));
    JSL_AWAY(0xd27e, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xd282, DEMO_SIGN_LIST));
    return Rtl(cpu, 0xd289);
    }
}

/* $80:D2AB: Set 22: the sprites of the final battle. */
static RecompReturn SpritesFinalBattle(CpuState *cpu) {
    LdaImm(cpu, 0xd2ab, STREAM_BANK(BATTLE_SPRITES_STREAM));
    LdxImm(cpu, 0xd2ae, STREAM_PLACE(BATTLE_SPRITES_STREAM));
    LdyImm(cpu, 0xd2b1, BATTLE_SPRITES_LIST);
    JmpAbs(cpu, 0xd2b4);
    return GraphicsDecodeAndUpload(cpu);
}

/* $80:D2D0: Set 23: decode the glow around the ball while the power builds up. PowerGlowTask
 * uploads it picture by picture. */
static RecompReturn SpritesPowerGlow(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xd2d0, STREAM_BANK(POWER_GLOW_STREAM));
    LdxImm(cpu, 0xd2d3, STREAM_PLACE(POWER_GLOW_STREAM));
    LdyImm(cpu, 0xd2d6, SCENE_BUFFER);
    JSL_AWAY(0xd2d9, AT(KdcHleCourseStreamDecode));
    return Rtl(cpu, 0xd2dd);
    }
}

/* $80:D2DE: Set 24: the sprites of the course map. */
static RecompReturn SpritesCourseMap(CpuState *cpu) {
    LdaImm(cpu, 0xd2de, STREAM_BANK(MAP_SPRITES_STREAM));
    LdxImm(cpu, 0xd2e1, STREAM_PLACE(MAP_SPRITES_STREAM));
    LdyImm(cpu, 0xd2e4, MAP_SPRITES_LIST);
    return JmlBody(cpu, 0xd2e7, GraphicsDecodeAndUpload);
}

/* $80:D2F4: Set 25: decode the panel for the spin. ShotPanel uploads the parts that it
 * shows. */
static RecompReturn SpritesShotPanel(CpuState *cpu) {
    LdaImm(cpu, 0xd2f4, STREAM_BANK(SHOT_PANEL_STREAM));
    LdxImm(cpu, 0xd2f7, STREAM_PLACE(SHOT_PANEL_STREAM));
    return JmlBody(cpu, 0xd2fa, GraphicsDecode);
}

/* $80:D618: A = 0-2, Y = card for set 1. Load the tiles of a card: 0 digits of the file
 * screen, 1 score card, 2 a pair of streams without a known caller. Larger numbers hang the
 * game. */
static RecompReturn StatusGraphicsLoad(CpuState *cpu) {
    CmpImm(cpu, 0xd618, CARDS_END);
    while (Bcs(cpu, 0xd61b)) {}
    AslA(cpu, 0xd61d);
    Tax(cpu, 0xd61e);
    return JmpTableAway(cpu, 0xd61f, CARD_ROUTINES);
}

/* $80:D62A: Entry 3: hang the game. */
static RecompReturn StatusGraphicsHalt(CpuState *cpu) {
    return Halt(cpu, 0xd62a);
}

/* $80:D62C: Set 0: the pattern behind the file and record screens, a tilemap. */
static RecompReturn CardFileTilemap(CpuState *cpu) {
    LdaImm(cpu, 0xd62c, STREAM_BANK(CARD_FILE_STREAM));
    LdxImm(cpu, 0xd62f, STREAM_PLACE(CARD_FILE_STREAM));
    LdyImm(cpu, 0xd632, CARD_FILE_LIST);
    return JmlBody(cpu, 0xd635, GraphicsDecodeAndUpload);
}

/* $80:D642: Set 1: the score card. Two players share one; one player has the version Y
 * (0-3). */
static RecompReturn CardScoreTiles(CpuState *cpu) {
    /* Two players. */
    LdaAbs(cpu, 0xd642, TWO_PLAYER);
    if (!Beq(cpu, 0xd645)) {
        LdaImm(cpu, 0xd647, STREAM_BANK(VERSUS_CARD_STREAM));
        LdxImm(cpu, 0xd64a, STREAM_PLACE(VERSUS_CARD_STREAM));
        Bra(cpu, 0xd64d);
    } else {
        /* One player: address and bank of the stream by the version. */
        Tya(cpu, 0xd64f);
        LdaWordTable(cpu, 0xd650, SOLO_CARD_STREAMS);
        Tay(cpu, 0xd656);
        LdaLongX(cpu, 0xd657, SOLO_CARD_BANKS);
        Tyx(cpu, 0xd65b);
    }
    LdyImm(cpu, 0xd65c, SCORE_CARD_LIST);
    return JmlBody(cpu, 0xd65f, GraphicsDecodeAndUpload);
}

/* $80:D67C: Set 2: two streams next to each other. No caller was found. */
static RecompReturn CardOtherTiles(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xd67c, STREAM_BANK(UNUSED_CARD_STREAM));
    LdxImm(cpu, 0xd67f, STREAM_PLACE(UNUSED_CARD_STREAM));
    LdyImm(cpu, 0xd682, UNUSED_CARD_LIST);
    JSL_AWAY(0xd685, AT(GraphicsDecodeAndUpload));
    LdaImm(cpu, 0xd689, STREAM_BANK(UNUSED_CARD_STREAM_2));
    LdxImm(cpu, 0xd68c, STREAM_PLACE(UNUSED_CARD_STREAM_2));
    LdyImm(cpu, 0xd68f, UNUSED_CARD_LIST_2);
    return JmlBody(cpu, 0xd692, GraphicsDecodeAndUpload);
    }
}

/* $80:D6A8: Load the moving scenery behind the course and its map for COURSE. A lesson first
 * loads the frame of its text over it. */
static RecompReturn CourseSceneryLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* A lesson: the frame for its text. */
    LdaAbs(cpu, 0xd6a8, LESSON);
    if (!Beq(cpu, 0xd6ab)) {
        LdaImm(cpu, 0xd6ad, STREAM_BANK(PATTERN_STREAM));
        LdxImm(cpu, 0xd6b0, STREAM_PLACE(PATTERN_STREAM));
        LdyImm(cpu, 0xd6b3, LESSON_PATTERN_LIST);
        JSL_AWAY(0xd6b6, AT(GraphicsDecodeAndUpload));
        LdaImm(cpu, 0xd6ba, STREAM_BANK(LESSON_FRAME_STREAM));
        LdxImm(cpu, 0xd6bd, STREAM_PLACE(LESSON_FRAME_STREAM));
        LdyImm(cpu, 0xd6c0, LAYER_BUFFER);
        JSL_AWAY(0xd6c3, AT(KdcHleCourseStreamDecode));
        GUEST_CALL(QueueUpload(cpu, 0xd6c7, SCENERY_MAP_LIST));
        return Rtl(cpu, 0xd6ce);
    }
    /* The scenery's tiles; the call returns with the stream of the map. */
    GUEST_CALL(JslGuest(cpu, 0xd6cf, AT(KdcHleSceneryLoadA)));
    LdyImm(cpu, 0xd6d3, LAYER_BUFFER);
    JSL_AWAY(0xd6d6, AT(KdcHleCourseStreamDecode));
    GUEST_CALL(QueueUpload(cpu, 0xd6da, SCENERY_MAP_LIST));
    return Rtl(cpu, 0xd6e1);
    }
}

/* $80:D6FD: Part of the loader of the scenery's tiles, in src/decomp_course_flow.c: the
 * scenery repeats every eight courses. Goes on at $80:D703 with A = its number. */
static RecompReturn SceneryTilesByCourse(CpuState *cpu) {
    LdaAbs(cpu, 0xd6fd, COURSE);
    AndImm(cpu, 0xd700, 7);
    return JumpAway(cpu, AT(KdcFlowSceneryMapA));
}

/* $80:D72D: Part of the loader of the scenery's map: the same choice. Goes on at $80:D733
 * with A = its number. */
static RecompReturn SceneryMapByCourse(CpuState *cpu) {
    LdaAbs(cpu, 0xd72d, COURSE);
    AndImm(cpu, 0xd730, 7);
    return JumpAway(cpu, AT(KdcFlowSceneryMapB));
}

/* $80:D7B5: A = 0 sky switches, 1 spinner switches, 2 water switches. Upload the tiles for
 * the present state of the switch. Larger numbers hang the game. */
static RecompReturn SwitchTilesLoad(CpuState *cpu) {
    CmpImm(cpu, 0xd7b5, SWITCHES_END);
    while (Bcs(cpu, 0xd7b8)) {}
    AslA(cpu, 0xd7ba);
    Tax(cpu, 0xd7bb);
    return JmpTableAway(cpu, 0xd7bc, SWITCH_ROUTINES);
}

/* $80:D7C5: The sky switches, by day or by night. */
static RecompReturn SwitchTilesSky(CpuState *cpu) {
    LdaImm(cpu, 0xd7c5, SKY_SWITCHES_DAY_LIST);
    LdxAbs(cpu, 0xd7c8, IS_NIGHT);
    if (!Beq(cpu, 0xd7cb)) LdaImm(cpu, 0xd7cd, SKY_SWITCHES_NIGHT_LIST);
    GUEST_CALL(JslGuest(cpu, 0xd7d0, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xd7d4);
}

/* $80:D7E7: The spinner switches, by SPINNERS_ON. */
static RecompReturn SwitchTilesSpinner(CpuState *cpu) {
    LdaImm(cpu, 0xd7e7, SPINNER_SWITCHES_OFF_LIST);
    LdxAbs(cpu, 0xd7ea, SPINNERS_ON);
    if (!Beq(cpu, 0xd7ed)) LdaImm(cpu, 0xd7ef, SPINNER_SWITCHES_ON_LIST);
    GUEST_CALL(JslGuest(cpu, 0xd7f2, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xd7f6);
}

/* $80:D809: The water switches, by WATER_OFF. */
static RecompReturn SwitchTilesWater(CpuState *cpu) {
    LdaImm(cpu, 0xd809, WATER_SWITCHES_LIST);
    LdxAbs(cpu, 0xd80c, WATER_OFF);
    if (!Beq(cpu, 0xd80f)) LdaImm(cpu, 0xd811, WATER_SWITCHES_OFF_LIST);
    GUEST_CALL(JslGuest(cpu, 0xd814, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xd818);
}

const KdcRoutine kdc_graphics_sets_routines[] = {
    { 0x80ca3d, 3, 0, ColorMathForCourse, NULL },
    { 0x80ca5a, 3, 0, WindowsForTitle, NULL },
    { 0x80ca70, 3, 0, WindowsForCourse, NULL },
    { 0x80ca79, 3, 0x20, WindowsClear, NULL },
    { 0x80ca9c, 3, 0, GraphicsDecode, NULL },
    { 0x80ca9f, 3, 0, GraphicsDecodeTo, RESUMES(0xcaa7) },
    { 0x80caa9, 3, 0, GraphicsDecodeAndUpload, RESUMES(0xcab5) },
    { 0x80cabc, 3, 0, DisplayLayoutLoad, NULL },
    { 0x80cbf9, 0, 0, BackdropDecodeStart, NULL },
    { 0x80cc0b, 3, 0, BackdropCupScene, NULL },
    { 0x80cc30, 3, 0, BackdropHoleInOne, NULL },
    { 0x80cc3d, 3, 0, BackdropSkyChange, NULL },
    { 0x80cc69, 3, 0, BackdropBallReturn, NULL },
    { 0x80cc81, 0, 0, ReloadScenery, NULL },
    { 0x80cc9b, 0, 0, ReloadSceneryHalt, NULL },
    { 0x80cc9d, 3, 0, SceneryCourse, RESUMES(0xccaa) },
    { 0x80ccc0, 3, 0, SceneryAfterCards, RESUMES(0xcccd) },
    { 0x80ccdf, 3, 0, SceneryWater, NULL },
    { 0x80cd03, 3, 0, SceneryFileCards, NULL },
    { 0x80cd19, 3, 0, SceneryFileScreen, NULL },
    { 0x80cd2f, 3, 0, SceneryCourseMap, NULL },
    { 0x80cd45, 3, 0, SceneryAwardStage, NULL },
    { 0x80cd5b, 0, 0, ScenerySecondLoad, NULL },
    { 0x80cd69, 0, 0, ScenerySecondHalt, NULL },
    { 0x80cd6b, 3, 0, SceneryMapClouds, NULL },
    { 0x80cd89, 0, 0, WindowGraphicsLoad, NULL },
    { 0x80cd9f, 0, 0, WindowGraphicsHalt, NULL },
    { 0x80cda1, 3, 0, WindowStatusBar, RESUMES(0xcdc0) },
    { 0x80cde3, 3, 0, WindowFont, NULL },
    { 0x80cdf9, 3, 0, WindowStatusBarVersus, NULL },
    { 0x80ce19, 3, 0, WindowFontClear, NULL },
    { 0x80ce2f, 3, 0, WindowFilePattern, NULL },
    { 0x80ce45, 0, 0, GraphicsLoad, NULL },
    { 0x80ce87, 0, 0, GraphicsLoadHalt, NULL },
    { 0x80ce89, 3, 0, SpritesCourse, NULL },
    { 0x80ce9f, 3, 0, SpritesShotBack, NULL },
    { 0x80ceb0, 3, 0, SpritesEffectsBack, NULL },
    { 0x80cec1, 3, 0, SpritesWinner, NULL },
    { 0x80cee3, 3, 0, SpritesPowerBar, NULL },
    { 0x80cef4, 3, 0, SpritesArrow, NULL },
    { 0x80cf47, 3, 0, SpritesCupLeave, NULL },
    { 0x80cf60, 3, 0, SpritesCupLight, NULL },
    { 0x80cfa2, 3, 0, SpritesCupScene, NULL },
    { 0x80cfb3, 3, 0, SpritesFileScreen, RESUMES(0xcfc0) },
    { 0x80cfdf, 3, 0, SpritesReadySign, RESUMES(0xcfec) },
    { 0x80d01e, 3, 0, SpritesCupKirbys, NULL },
    { 0x80d054, 3, 0, SpritesCardKirbys, NULL },
    { 0x80d05c, 3, 0, SpritesCardDigits, NULL },
    { 0x80d085, 3, 0, SpritesHoleInOne, NULL },
    { 0x80d096, 3, 0, SpritesSkyChange, NULL },
    { 0x80d0c0, 3, 0, SpritesMapFew, NULL },
    { 0x80d0d6, 3, 0, SpritesBallReturn, NULL },
    { 0x80d0e7, 3, 0, SpritesReadyFigure, NULL },
    { 0x80d21c, 3, 0, SpritesKirbyAppears, NULL },
    { 0x80d22d, 3, 0, SpritesKracko, NULL },
    { 0x80d246, 3, 0, SpritesPlayerFigure, NULL },
    { 0x80d278, 3, 0, SpritesDemoSign, RESUMES(0xd282) },
    { 0x80d2ab, 3, 0, SpritesFinalBattle, NULL },
    { 0x80d2d0, 3, 0, SpritesPowerGlow, RESUMES(0xd2dd) },
    { 0x80d2de, 3, 0, SpritesCourseMap, NULL },
    { 0x80d2f4, 3, 0, SpritesShotPanel, NULL },
    { 0x80d618, 0, 0, StatusGraphicsLoad, NULL },
    { 0x80d62a, 0, 0, StatusGraphicsHalt, NULL },
    { 0x80d62c, 3, 0, CardFileTilemap, NULL },
    { 0x80d642, 3, 0, CardScoreTiles, NULL },
    { 0x80d67c, 3, 0, CardOtherTiles, RESUMES(0xd689) },
    { 0x80d6a8, 3, 0, CourseSceneryLoad, RESUMES(0xd6ba, 0xd6c7, 0xd6da) },
    { 0x80d6fd, 0, 0, SceneryTilesByCourse, NULL },
    { 0x80d72d, 0, 0, SceneryMapByCourse, NULL },
    { 0x80d7b5, 0, 0, SwitchTilesLoad, NULL },
    { 0x80d7c5, 3, 0, SwitchTilesSky, NULL },
    { 0x80d7e7, 3, 0, SwitchTilesSpinner, NULL },
    { 0x80d809, 3, 0, SwitchTilesWater, NULL },
};
const unsigned kdc_graphics_sets_routine_count =
    sizeof(kdc_graphics_sets_routines) / sizeof(kdc_graphics_sets_routines[0]);
