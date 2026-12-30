/* The course map, where the player chooses a course, $83:967D-$83:A744.
 *
 * The screen shows a part of a map three screens wide and three high. Scenery hides the
 * courses that are not open yet; when a course has just opened, its scenery grows on the map
 * before Kirby may leave. What the last course brought ($EC4B) decides the entrance: first
 * visit, new medal, next course opened, last course opened, or none. Then Up goes to the
 * next course, Down to the previous one, Start or A plays, and B leaves to the menu.
 *
 * The map is two layers of tile numbers at $7F:0000 and $7F:5000. Backgrounds 1 and 2 hold
 * only the part around the screen. Each frame the rows and columns that scrolling has
 * uncovered are copied. Background 3 is the sky. HDMA gives each line of it a vertical
 * scroll of its own, in larger steps at the top than at the bottom, and the whole table
 * moves, so the clouds seem to come nearer. The panel at the bottom is background 3 as well,
 * from line 175 on, where the table has one long entry without scroll.
 *
 * Kirby and everything else that moves are tasks: src/decomp_course_map_actors.c.
 *
 * docs/course-map.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    HDMA_ENABLED = 0x16, VBLANK_CALLBACK = 0x20, PAD_NOW = 0x4f, FADE_REQUEST = 0x7f,
    BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, BG2_SCROLL_X = 0x8a, BG2_SCROLL_Y = 0x8c,
    BG3_SCROLL_X = 0x8e, BG3_SCROLL_Y = 0x90,
    COURSE_MAP_SKY_FRACTION = 0x167d, COURSE_MAP_SKY_Y = 0x167f, PICTURE_ADDRESS = 0xeabb,

    /* Vertical scroll of background 3: an HDMA table with a count and a word for each line, its
     * original, and in line 175 the long entry of the panel. */
    SKY_SCROLL_TABLE = 0x120f, SKY_SCROLL_ROM = 0x83a75c, PANEL_SCROLL_ENTRY = 0x83aa01,
    PANEL_LINE = 3 * 175, SKY_HDMA = 0xa757, PANEL_HDMA = 0xa745,

    /* The buffer of the rows and columns to copy, as offsets from MAP_UPLOADS: an upload request
     * for a column and one for each half of a row, then the tiles of the column and the row. All
     * of it follows for the second layer. */
    MAP_UPLOADS = 0x39da, COLUMN_REQUEST = 0, ROW_REQUEST = 0x10, HALF_ROW_REQUEST = 0x10,
    COLUMN_TILES = 0x40, ROW_TILES = 0x80, SECOND_LAYER = 0x100,
    /* The fields of a request. The kind of upload comes first. */
    REQUEST_SIZE = MAP_UPLOADS + 1, REQUEST_SOURCE = MAP_UPLOADS + 3,
    REQUEST_SOURCE_BANK = MAP_UPLOADS + 5, COURSE_MAP_REQUEST_TARGET = MAP_UPLOADS + 6,
    REQUEST_LIST_END = MAP_UPLOADS + 8,
    /* In bank $7F: the front layer of the map, and the decoded pictures of the scenery. */
    FRONT_LAYER = 0x5000, SCENERY_PICTURES = 0xa000,
    /* Both tilemaps in video memory. */
    BACK_LAYER_VRAM = 0x5000, FRONT_LAYER_VRAM = 0x5800,

    /* Upload lists. */
    SKY_AND_PANEL_TILES_UPLOAD = 0x97e4, SKY_TILEMAP_UPLOAD = 0x97ed, PANEL_UPLOAD = 0x9b31,
    PANEL_TEXT_UPLOAD = 0x9b3a,
    /* Compressed graphics and tilemaps. */
    PANEL_TILES = 0xef0a,                   /* bank $92 */
    SKY_TILES = 0x9ae4,                     /* bank $94 */
    SKY_TILES_EXTRA = 0xd1d5, SKY_TILEMAP = 0xde9f, SKY_TILEMAP_EXTRA = 0xbd99, /* bank $93 */
    BACK_LAYER_MAP = 0xd59c,                /* bank $90 */
    FRONT_LAYER_MAP = 0x8800,               /* bank $93 */
    PANEL_TILEMAP = 0xe0b8,                 /* bank $94 */
    /* Tiles of the names, of the number of the course and of the lives, by rows. */
    COURSE_NAME_TILES = 0x94f07c, COURSE_DIGITS = 0x94f348, COURSE_DIGITS_MIDDLE = 0x94f368,
    COURSE_DIGITS_LOWER = 0x94f388, LIFE_DIGITS = 0x94f496, LIFE_DIGITS_MIDDLE = 0x94f4aa,
    LIFE_DIGITS_LOWER = 0x94f4be, PANEL_NUMBER = SCREEN_TILES + 0x5e6,
    SAVED_MEMBER_PICTURES = 0x81cfaa,
    COURSE_MAP_TILES_AT = 0xd7a6, COURSE_MAP_REQUEST_AT = 0xd7a8, COURSE_MAP_COLUMN = 0xd7aa,
    COURSE_MAP_ROW = 0xd7ac, COURSE_MAP_COLUMN_DRAWN = 0xd7ae, COURSE_MAP_ROW_DRAWN = 0xd7b0,
    COURSE_MAP_FIRST_COLUMN = 0xd7b2, COURSE_MAP_FIRST_ROW = 0xd7b4, COURSE_MAP_SCENERY = 0xd7b8,
    SAVED_CHECKSUM = 0x70020e, COURSE_MAP_PLACES_X = 0x839a24, COURSE_MAP_PLACES_Y = 0x839a36,
    COURSE_MAP_SCENERY_FINISHED = 0x839b80, COURSE_MAP_PUFF_LISTS = 0x839c42,
    COURSE_MAP_SCENERY_GROWTH = 0x839d24, COURSE_MAP_SCENERY_UPLOADS = 0x839e93,
    COURSE_MAP_SCENERY_BANKS = 0x83a244, COURSE_MAP_SCENERY_PICTURES = 0x83a256,

    /* Direct page: arguments of PictureExpand and PictureToFourColors. */
    PICTURE_SOURCE = 0x20, PICTURE_SOURCE_BANK = 0x22, PICTURE_TARGET = 0x24,
    PICTURE_TARGET_BANK = 0x26,
    TENS = 0x43, ONES = 0x44,               /* digits of NumberToDigits */
    MAP_SEEN_BIT = 0xb8,                    /* of this map in SAVED_FLAGS */
    PUFF_LIST = 0xbc, PUFF_LIST_BANK = 0xbe,
    /* Direct page: a tile of the map, its page, its place in the page and its address. */
    TILE_COLUMN = 0x00, TILE_ROW = 0x02, LAST_PAGE = 0x04, PAGE_COLUMN = 0x06, PAGE_ROW = 0x08,
    COLUMN_IN_PAGE = 0x0a, ROW_IN_PAGE = 0x0c, PAGE_OFFSET = 0x0e, TILE = 0x12, TILE_BANK = 0x14,
    OTHER_LAYER_TILE = 0x16, OTHER_LAYER_TILE_BANK = 0x18, LAYER = 0x34,
    /* Direct page: copying a row or column to video memory. */
    TILEMAP_VRAM = 0x36, TILES_LEFT = 0x60, ROWS_LEFT = 0x62,
    /* Direct page: the list of a course's scenery and the block that it covers. */
    SCENERY_LIST = 0x50, SCENERY_LIST_BANK = 0x52, LIST_OFFSET = 0x4c, SCENERY_PICTURE = 0x1a,
    SCENERY_PICTURE_BANK = 0x1c, BLOCK_WIDTH = 0x54, BLOCK_HEIGHT = 0x56, BLOCK_ROWS_LEFT = 0x58,
    BLOCK_COLUMN = 0x5a, BLOCK_ROW = 0x5c,

    /* Task words: of Kirby, the task that moves the map, and 1 until he has landed; the course
     * of a new medal; the timing of a puff. */
    KIRBY_JOURNEY = TASK_WORD_A, KIRBY_TRAVELS = TASK_WORD_B, NEW_MEDAL_COURSE = TASK_WORD_B,
    PUFF_TIMING = TASK_WORD_B,

    /* Values. */
    FADE_IN = 0x101, FADE_OUT = 0xff01,
    RESULT_MEDAL = 1, RESULT_NEXT_OPENED = 2, RESULT_LAST_OPENED = 4, LAST_COURSE = 8,
    TASK_COURSE_MAP_SCENERY = 0x9b, TASK_COURSE_MAP_PUFF = 0x9c, TASK_COURSE_MAP_LAST = 0x9e,
    TASK_COURSE_MAP_MEDAL = 0x9f, TASK_COURSE_MAP_NEW_MEDAL = 0xa0, TASK_COURSE_MAP_KIRBY = 0xa2,
    TASK_COURSE_MAP_JOURNEY = 0xa7, LIST_END = 0xff, BUTTON_DOWN = 0x400, BUTTON_UP = 0x800,
    SCENERY_END = 0xfff, BUTTONS_START_A = 0x1080, BUTTON_B = 0x8000,
};

static RecompReturn CourseMapPanelDraw(CpuState *cpu);
static RecompReturn CourseMapDigitDraw(CpuState *cpu);
static RecompReturn CourseMapBlockCopy(CpuState *cpu);
static RecompReturn CourseMapBlockClear(CpuState *cpu);
static RecompReturn CourseMapDrawAll(CpuState *cpu);
static RecompReturn CourseMapTileFind(CpuState *cpu);
static RecompReturn CourseMapUploadsPrepare(CpuState *cpu);
static RecompReturn CourseMapColumnBegin(CpuState *cpu);
static RecompReturn CourseMapRowBegin(CpuState *cpu);
static RecompReturn CourseMapRowBeginBack(CpuState *cpu);
static RecompReturn CourseMapColumnTarget(CpuState *cpu);
static RecompReturn CourseMapColumnCopy(CpuState *cpu);
static RecompReturn CourseMapRowTarget(CpuState *cpu);
static RecompReturn CourseMapRowCopy(CpuState *cpu);
static RecompReturn CourseMapUploadWrite(CpuState *cpu);
static RecompReturn CourseMapTileSplit(CpuState *cpu);
static RecompReturn CourseMapPageCheck(CpuState *cpu);
static RecompReturn CourseMapWait(CpuState *cpu);
static RecompReturn CourseMapSkyStart(CpuState *cpu);
static RecompReturn CourseMapSkyScroll(CpuState *cpu);

/* $83:967D: Load graphics, colors, music and the map, draw the scenery of the open courses,
 * the panel and the whole screen, and clear the state. Leaves the screen dark. */
static RecompReturn CourseMapSetup(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslGuest(cpu, 0x967d, AT(KdcHleSoundSilence)));
    GUEST_CALL(JslBody(cpu, 0x9681, SceneReset));
    JSL_AWAY(0x9685, AT(KdcHleBlankWaitLong));
    LdaImm(cpu, 0x9689, 5);
    GUEST_CALL(JslBody(cpu, 0x968c, DisplayLayoutLoad));
    /* All backgrounds but the fourth and the sprites; no color math. */
    Sep(cpu, 0x9690, 0x20);
    LdaImm(cpu, 0x9692, 0x17);
    StaLong(cpu, 0x9694, TM);
    LdaImm(cpu, 0x9698, 0);
    StaLong(cpu, 0x969a, TS);
    StaLong(cpu, 0x969e, CGWSEL);
    StaLong(cpu, 0x96a2, CGADSUB);
    StaLong(cpu, 0x96a6, COLDATA);
    Rep(cpu, 0x96aa, 0x30);
    /* Start with the course shown in the middle of the screen. */
    LdxAbs(cpu, 0x96ac, COURSE_MAP_COURSE_WORD);
    LdaLongX(cpu, 0x96af, COURSE_MAP_PLACES_X);
    StaAbs(cpu, 0x96b3, COURSE_MAP_GOAL_X);
    StaAbs(cpu, 0x96b6, BG_SCROLL_X);
    StaAbs(cpu, 0x96b9, BG2_SCROLL_X);
    LdaLongX(cpu, 0x96bc, COURSE_MAP_PLACES_Y);
    StaAbs(cpu, 0x96c0, COURSE_MAP_GOAL_Y);
    StaAbs(cpu, 0x96c3, BG_SCROLL_Y);
    StaAbs(cpu, 0x96c6, BG2_SCROLL_Y);
    StzAbs(cpu, 0x96c9, BG3_SCROLL_Y);
    StzAbs(cpu, 0x96cc, BG3_SCROLL_X);
    /* The graphics, the palettes, and the tiles of the panel. */
    LdaImm(cpu, 0x96cf, 5);
    JSL_AWAY(0x96d2, AT(ReloadScenery));
    LdaImm(cpu, 0x96d6, 0);
    JSL_AWAY(0x96d9, AT(ScenerySecondLoad));
    LdaImm(cpu, 0x96dd, 0x18);
    JSL_AWAY(0x96e0, AT(GraphicsLoad));
    LdaImm(cpu, 0x96e4, 0x15);
    JSL_AWAY(0x96e7, AT(PaletteLoad));
    LdaImm(cpu, 0x96eb, 0x16);
    JSL_AWAY(0x96ee, AT(PaletteLoad));
    LdaImm(cpu, 0x96f2, 0x92);
    LdxImm(cpu, 0x96f5, PANEL_TILES);
    LdyImm(cpu, 0x96f8, 0x1000);
    JSL_AWAY(0x96fb, AT(GraphicsDecodeTo));
    GUEST_CALL(PlayMusic(cpu, 0x96ff, 0x95));
    /* The player's name from the save, drawn as tiles for the panel. */
    LdaAbs(cpu, 0x9706, SAVE_MEMBER);
    LdaWordTable(cpu, 0x9709, SAVED_MEMBER_PICTURES);
    StaDp(cpu, 0x970f, PICTURE_SOURCE);
    SetDp(cpu, 0x9711, PICTURE_SOURCE_BANK, 0x70);
    SetDp(cpu, 0x9716, PICTURE_TARGET, PICTURE_ADDRESS);
    SetDp(cpu, 0x971b, PICTURE_TARGET_BANK, 0x7e);
    LdaImm(cpu, 0x9720, 3);
    LdxImm(cpu, 0x9723, 1);
    LdyImm(cpu, 0x9726, 2);
    GUEST_CALL(JslBody(cpu, 0x9729, PictureExpand));
    SetDp(cpu, 0x972d, PICTURE_SOURCE, PICTURE_ADDRESS);
    SetDp(cpu, 0x9732, PICTURE_SOURCE_BANK, 0x7e);
    SetDp(cpu, 0x9737, PICTURE_TARGET, 0x1000);
    SetDp(cpu, 0x973c, PICTURE_TARGET_BANK, 0x7f);
    GUEST_CALL(JslBody(cpu, 0x9741, PictureToFourColors));
    /* The tiles of the sky: one set for the normal courses, one for the extra courses. */
    LdaImm(cpu, 0x9745, 0x94);
    LdxImm(cpu, 0x9748, SKY_TILES);
    LdyAbs(cpu, 0x974b, EXTRA_COURSES);
    if (!Beq(cpu, 0x974e)) {
        LdaImm(cpu, 0x9750, 0x93);
        LdxImm(cpu, 0x9753, SKY_TILES_EXTRA);
    }
    LdyImm(cpu, 0x9756, 0x800);
    JSL_AWAY(0x9759, AT(GraphicsDecodeTo));
    GUEST_CALL(QueueUpload(cpu, 0x975d, SKY_AND_PANEL_TILES_UPLOAD));
    /* The tilemap of the sky in the same way. */
    LdaImm(cpu, 0x9764, 0x93);
    LdxImm(cpu, 0x9767, SKY_TILEMAP);
    LdyAbs(cpu, 0x976a, EXTRA_COURSES);
    if (!Beq(cpu, 0x976d)) {
        LdaImm(cpu, 0x976f, 0x93);
        LdxImm(cpu, 0x9772, SKY_TILEMAP_EXTRA);
    }
    JSL_AWAY(0x9775, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0x9779, SKY_TILEMAP_UPLOAD));
    JSR_AWAY(0x9780, AT(CourseMapPanelOpen));
    GUEST_CALL(JsrBody(cpu, 0x9783, CourseMapUploadsPrepare));
    /* Both layers of the map. */
    LdaImm(cpu, 0x9786, 0x90);
    LdxImm(cpu, 0x9789, BACK_LAYER_MAP);
    JSL_AWAY(0x978c, AT(GraphicsDecode));
    LdaImm(cpu, 0x9790, 0x93);
    LdxImm(cpu, 0x9793, FRONT_LAYER_MAP);
    LdyImm(cpu, 0x9796, FRONT_LAYER);
    JSL_AWAY(0x9799, AT(GraphicsDecodeTo));
    /* Put the open courses into the map, then show it. */
    JSR_AWAY(0x979d, AT(CourseMapSceneryAll));
    GUEST_CALL(JsrBody(cpu, 0x97a0, CourseMapDrawAll));
    GUEST_CALL(JsrBody(cpu, 0x97a3, CourseMapSkyStart));
    /* Clear the state. B may leave at once: COURSE_NOT_CHOSEN starts at 1. */
    StzAbs(cpu, 0x97a6, COURSE_MAP_TILES_AT);
    StzAbs(cpu, 0x97a9, COURSE_MAP_REQUEST_AT);
    StzAbs(cpu, 0x97ac, COURSE_MAP_BUSY);
    StzAbs(cpu, 0x97af, COURSE_MAP_CHOSEN);
    SetAbs(cpu, 0x97b2, COURSE_NOT_CHOSEN, 1);
    /* All around the screen is drawn; remember for which tile. */
    LdaAbs(cpu, 0x97b8, BG_SCROLL_X);
    LsrA(cpu, 0x97bb);
    LsrA(cpu, 0x97bc);
    LsrA(cpu, 0x97bd);
    StaAbs(cpu, 0x97be, COURSE_MAP_COLUMN);
    StaAbs(cpu, 0x97c1, COURSE_MAP_COLUMN_DRAWN);
    LdaAbs(cpu, 0x97c4, BG_SCROLL_Y);
    LsrA(cpu, 0x97c7);
    LsrA(cpu, 0x97c8);
    LsrA(cpu, 0x97c9);
    StaAbs(cpu, 0x97ca, COURSE_MAP_ROW);
    StaAbs(cpu, 0x97cd, COURSE_MAP_ROW_DRAWN);
    StzAbs(cpu, 0x97d0, 0x169d);
    StzAbs(cpu, 0x97d3, 0x16ad);
    StzAbs(cpu, 0x97d6, COURSE_MAP_SKY_Y);
    StzAbs(cpu, 0x97d9, COURSE_MAP_SKY_FRACTION);
    GUEST_CALL(CreateTask(cpu, 0x97dc, TASK_COURSE_MAP_SCENERY));
    return Rts(cpu, 0x97e3);
    }
}

/* $83:97F6: Make a medal (task $9F) beside every course of the set shown where one was won. */
static RecompReturn CourseMapMedalsShow(CpuState *cpu) {
    /* The extra courses have the second eight medals. */
    LdyImm(cpu, 0x97f6, 0);
    LdaAbs(cpu, 0x97f9, EXTRA_COURSES);
    if (!Beq(cpu, 0x97fc)) LdyImm(cpu, 0x97fe, 0x10);
    LdxImm(cpu, 0x9801, 0);
    do {
        Phx(cpu, 0x9804);
        Phy(cpu, 0x9805);
        LdaAbsY(cpu, 0x9806, COURSE_MEDALS);
        if (!Beq(cpu, 0x9809)) {
            /* Its place is that of the course plus the middle of the screen. */
            Pha(cpu, 0x980b);
            LdaLongX(cpu, 0x980c, COURSE_MAP_PLACES_Y);
            AddImm(cpu, 0x9810, 0x70);
            Tay(cpu, 0x9814);
            LdaLongX(cpu, 0x9815, COURSE_MAP_PLACES_X);
            AddImm(cpu, 0x9819, 0x80);
            Tax(cpu, 0x981d);
            LdaImm(cpu, 0x981e, TASK_COURSE_MAP_MEDAL);
            GUEST_CALL(JslGuest(cpu, 0x9821, AT(KdcHleTaskCreateWorld)));
            Pla(cpu, 0x9825);
            StaAbsY(cpu, 0x9826, TASK_ANIMATION);
        }
        Ply(cpu, 0x9829);
        Plx(cpu, 0x982a);
        Iny(cpu, 0x982b);
        Iny(cpu, 0x982c);
        Inx(cpu, 0x982d);
        Inx(cpu, 0x982e);
        CpxImm(cpu, 0x982f, 0x10);
    } while (Bcc(cpu, 0x9832));
    return Rts(cpu, 0x9834);
}

/* $83:9835: The first time that this save shows the map of the normal or of the extra
 * courses: mark it as seen, let Kirby fly in, and grow the first course. Carry set if it
 * did; the first course is then chosen already. */
static RecompReturn CourseMapFirstVisit(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Bit 0: the map has been seen; bit 1: that of the extra courses. */
    LdaImm(cpu, 0x9835, 1);
    LdxAbs(cpu, 0x9838, EXTRA_COURSES);
    if (!Beq(cpu, 0x983b)) LdaImm(cpu, 0x983d, 2);
    StaDp(cpu, 0x9840, MAP_SEEN_BIT);
    LdaAbs(cpu, 0x9842, SAVE_MEMBER);
    LdaWordTable(cpu, 0x9845, SAVED_FLAGS);
    AndDp(cpu, 0x984b, MAP_SEEN_BIT);
    if (!Beq(cpu, 0x984d)) {
        Clc(cpu, 0x984f);
        return Rts(cpu, 0x9850);
    }
    /* Mark it, and correct the checksum of the save. */
    LdaLongX(cpu, 0x9851, SAVED_FLAGS);
    OraDp(cpu, 0x9855, MAP_SEEN_BIT);
    StaLongX(cpu, 0x9857, SAVED_FLAGS);
    Phx(cpu, 0x985b);
    LdaAbs(cpu, 0x985c, SAVE_MEMBER);
    GUEST_CALL(JslBody(cpu, 0x985f, SaveChecksum));
    Plx(cpu, 0x9863);
    StaLongX(cpu, 0x9864, SAVED_CHECKSUM);
    /* Kirby flies in while the picture gets bright; then course 1 grows. */
    GUEST_CALL(CreateTask(cpu, 0x9868, TASK_COURSE_MAP_KIRBY));
    SetAbsY(cpu, 0x986f, TASK_CLONE_NUMBER, 2);
    SetAbs(cpu, 0x9875, FADE_REQUEST, FADE_IN);
    JSR_AWAY(0x987b, AT(CourseMapWait));
    JSL_AWAY(0x987e, AT(CourseMapCourseGrow));
    Sec(cpu, 0x9882);
    return Rts(cpu, 0x9883);
    }
}

/* $83:9884: If the last course has just opened, show how it appears and bring Kirby there:
 * carry set. Otherwise carry clear, with the last course standing on the map if it is open. */
static RecompReturn CourseMapLastOpened(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0x9884, COURSE_NEWS);
    AndImm(cpu, 0x9887, RESULT_LAST_OPENED);
    if (!Bne(cpu, 0x988a)) {
        /* Opened before: it just stands there. */
        LdaAbs(cpu, 0x988c, COURSE_MAP_FURTHEST);
        CmpImm(cpu, 0x988f, LAST_COURSE);
        if (!Bne(cpu, 0x9892)) {
            LdaImm(cpu, 0x9894, TASK_COURSE_MAP_LAST);
            GUEST_CALL(JslGuest(cpu, 0x9897, AT(KdcHleTaskCreateWorld)));
        }
        Clc(cpu, 0x989b);
        return Rts(cpu, 0x989c);
    }
    /* Kirby hops, watches, and jumps there. */
    GUEST_CALL(CreateTask(cpu, 0x989d, TASK_COURSE_MAP_KIRBY));
    SetAbsY(cpu, 0x98a4, TASK_CLONE_NUMBER, 3);
    SetAbs(cpu, 0x98aa, FADE_REQUEST, FADE_IN);
    JSR_AWAY(0x98b0, AT(CourseMapWait));
    /* The furthest course is now the last one. */
    GUEST_CALL(JslBody(cpu, 0x98b3, SaveCourseLoad));
    GUEST_CALL(JsrBody(cpu, 0x98b7, CourseMapPanelDraw));
    Sec(cpu, 0x98ba);
    return Rts(cpu, 0x98bb);
    }
}

/* $83:98BC: The next course has just opened: Kirby jumps there, its scenery grows, and it
 * becomes the course shown. */
static RecompReturn CourseMapNextOpened(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0x98bc, SaveCourseLoad));
    SetAbs(cpu, 0x98c0, FADE_REQUEST, FADE_IN);
    /* The journey task moves the map, Kirby's task starts it when he jumps. */
    GUEST_CALL(CreateTask(cpu, 0x98c6, TASK_COURSE_MAP_JOURNEY));
    SetAbsY(cpu, 0x98cd, TASK_CLONE_NUMBER, 0);
    Phy(cpu, 0x98d3);
    GUEST_CALL(CreateTask(cpu, 0x98d4, TASK_COURSE_MAP_KIRBY));
    SetAbsY(cpu, 0x98db, TASK_CLONE_NUMBER, 0);
    Pla(cpu, 0x98e1);
    StaAbsY(cpu, 0x98e2, KIRBY_JOURNEY);
    /* Kirby's task clears the word when he has landed. */
    SetAbsY(cpu, 0x98e5, KIRBY_TRAVELS, 1);
    do {
        Phy(cpu, 0x98eb);
        JSR_AWAY(0x98ec, AT(CourseMapFrame));
        Ply(cpu, 0x98ef);
        LdaAbsY(cpu, 0x98f0, KIRBY_TRAVELS);
    } while (Bne(cpu, 0x98f3));
    /* The new course grows around him. */
    GUEST_CALL(PlaySound(cpu, 0x98f5, 0x4d));
    JSL_AWAY(0x98fc, AT(CourseMapCourseGrow));
    GUEST_CALL(JsrBody(cpu, 0x9900, CourseMapPanelDraw));
    return Rts(cpu, 0x9903);
    }
}

/* $83:9904: Nothing new: Kirby hops out and waits. */
static RecompReturn CourseMapArrive(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(CreateTask(cpu, 0x9904, TASK_COURSE_MAP_KIRBY));
    SetAbsY(cpu, 0x990b, TASK_CLONE_NUMBER, 1);
    SetAbs(cpu, 0x9911, FADE_REQUEST, FADE_IN);
    JSR_AWAY(0x9917, AT(CourseMapWait));
    JSR_AWAY(0x991a, AT(CourseMapFrame));
    JmpAbs(cpu, 0x991d);
    return CourseMapWait(cpu);
    }
}

/* $83:9920: The whole screen. Returns COURSE and COURSE_WORD, and COURSE_NOT_CHOSEN = 0 to
 * play the course or 1 to go back to the menu. Reached by a jump from the course select
 * state ($83:D518). */
static RecompReturn CourseMapRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSR_AWAY(0x9920, AT(CourseMapSetup));
    JSR_AWAY(0x9923, AT(CourseMapFirstVisit));
    if (!Bcs(cpu, 0x9926)) {
        /* A map seen before: medals, and what the last course brought. */
        GUEST_CALL(JsrBody(cpu, 0x9928, CourseMapMedalsShow));
        GUEST_CALL(JslBody(cpu, 0x992b, SavedMedalsLoad));
        /* A medal flashes up beside the course that was played. */
        LdaAbs(cpu, 0x992f, COURSE_NEWS);
        AndImm(cpu, 0x9932, RESULT_MEDAL);
        if (!Beq(cpu, 0x9935)) {
            LdaImm(cpu, 0x9937, TASK_COURSE_MAP_NEW_MEDAL);
            GUEST_CALL(JslGuest(cpu, 0x993a, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0x993e, COURSE);
            StaAbsY(cpu, 0x9941, NEW_MEDAL_COURSE);
        }
        /* The last course, the next course, or nothing. */
        JSR_AWAY(0x9944, AT(CourseMapLastOpened));
        if (!Bcs(cpu, 0x9947)) {
            LdaAbs(cpu, 0x9949, COURSE_NEWS);
            AndImm(cpu, 0x994c, RESULT_NEXT_OPENED);
            if (!Beq(cpu, 0x994f)) {
                JSR_AWAY(0x9951, AT(CourseMapNextOpened));
                Bra(cpu, 0x9954);
            } else {
                JSR_AWAY(0x9956, AT(CourseMapArrive));
            }
        }
    }
    /* The results have been shown. From here on the player chooses. */
    StzAbs(cpu, 0x9959, COURSE_NEWS);
    for (;;) {
        JSR_AWAY(0x995c, AT(CourseMapFrame));
        LdaAbs(cpu, 0x995f, PAD_NOW);
        Tay(cpu, 0x9962);
        AndImm(cpu, 0x9963, BUTTON_UP);
        if (!Beq(cpu, 0x9966)) {
            JmpAbs(cpu, 0x9968);
        } else {
            Tya(cpu, 0x996b);
            AndImm(cpu, 0x996c, BUTTON_DOWN);
            if (!Beq(cpu, 0x996f)) {
                JmpAbs(cpu, 0x9971);
                goto previous_course;
            }
            LdaAbs(cpu, 0x9974, PAD_BUTTONS);
            Tay(cpu, 0x9977);
            AndImm(cpu, 0x9978, BUTTON_B);
            if (!Beq(cpu, 0x997b)) {
                /* Back to the menu: energy and lives start afresh, abilities are lost. */
                SetAbs(cpu, 0x997d, PLAYER_ENERGY, 4);
                SetAbs(cpu, 0x9983, LIVES, 2);
                StzAbs(cpu, 0x9989, PLAYER_ABILITY);
                StzAbs(cpu, 0x998c, RETURN_ABILITY);
                JmpAbs(cpu, 0x998f);
            } else {
                Tya(cpu, 0x9992);
                AndImm(cpu, 0x9993, BUTTONS_START_A);
                if (!Bne(cpu, 0x9996)) {
                    JmpAbs(cpu, 0x9998);
                    continue;
                }
                /* Play: Kirby leaves with a hop. */
                IncAbs(cpu, 0x999b, COURSE_MAP_CHOSEN);
                JSR_AWAY(0x999e, AT(CourseMapWait));
                LdaImm(cpu, 0x99a1, 0xa);
                JSR_AWAY(0x99a4, AT(CourseMapFrames));
                StzAbs(cpu, 0x99a7, COURSE_NOT_CHOSEN);
            }
            /* Fade out. */
            SetAbs(cpu, 0x99aa, FADE_REQUEST, FADE_OUT);
            LdaImm(cpu, 0x99b0, 0x10);
            JSR_AWAY(0x99b3, AT(CourseMapFrames));
            /* The extra courses are 8 to 15 (16 for the last one). */
            LdaImm(cpu, 0x99b6, 0);
            LdxAbs(cpu, 0x99b9, EXTRA_COURSES);
            if (!Beq(cpu, 0x99bc)) LdaImm(cpu, 0x99be, 8);
            AddAbs(cpu, 0x99c1, COURSE_MAP_COURSE);
            StaAbs(cpu, 0x99c5, COURSE);
            AslA(cpu, 0x99c8);
            StaAbs(cpu, 0x99c9, COURSE_WORD);
            return Rtl(cpu, 0x99cc);
        }
        /* Up: only as far as the furthest course that is open. */
        LdaAbs(cpu, 0x99cd, COURSE_MAP_COURSE);
        CmpAbs(cpu, 0x99d0, COURSE_MAP_FURTHEST);
        if (!Bcc(cpu, 0x99d3)) {
            JmpAbs(cpu, 0x99d5);
            continue;
        }
        GUEST_CALL(CreateTask(cpu, 0x99d8, TASK_COURSE_MAP_JOURNEY));
        SetAbsY(cpu, 0x99df, TASK_CLONE_NUMBER, 1);
        JSR_AWAY(0x99e5, AT(CourseMapWait));
        IncAbs(cpu, 0x99e8, COURSE_MAP_COURSE);
        Bra(cpu, 0x99eb);
        goto settle;
    previous_course:
        /* Down: not below the first course. */
        LdaAbs(cpu, 0x99ed, COURSE_MAP_COURSE);
        if (!Bne(cpu, 0x99f0)) {
            JmpAbs(cpu, 0x99f2);
            continue;
        }
        GUEST_CALL(CreateTask(cpu, 0x99f5, TASK_COURSE_MAP_JOURNEY));
        SetAbsY(cpu, 0x99fc, TASK_CLONE_NUMBER, 2);
        JSR_AWAY(0x9a02, AT(CourseMapWait));
        DecAbs(cpu, 0x9a05, COURSE_MAP_COURSE);
    settle:
        /* Settle exactly on the place of the course and show its name. */
        LdaAbs(cpu, 0x9a08, COURSE_MAP_COURSE);
        AslA(cpu, 0x9a0b);
        StaAbs(cpu, 0x9a0c, COURSE_MAP_COURSE_WORD);
        Tax(cpu, 0x9a0f);
        LdaLongX(cpu, 0x9a10, COURSE_MAP_PLACES_X);
        StaAbs(cpu, 0x9a14, COURSE_MAP_GOAL_X);
        LdaLongX(cpu, 0x9a17, COURSE_MAP_PLACES_Y);
        StaAbs(cpu, 0x9a1b, COURSE_MAP_GOAL_Y);
        GUEST_CALL(JsrBody(cpu, 0x9a1e, CourseMapPanelDraw));
        JmpAbs(cpu, 0x9a21);
    }
    }
}

/* $83:9A48: Decode the tiles of the panel, queue all of it, and draw the course and the
 * lives. */
static RecompReturn CourseMapPanelOpen(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x9a48, 0x94);
    LdxImm(cpu, 0x9a4b, PANEL_TILEMAP);
    LdyImm(cpu, 0x9a4e, SCREEN_TILES);
    JSL_AWAY(0x9a51, AT(KdcHleCourseStreamDecode));
    GUEST_CALL(QueueUpload(cpu, 0x9a55, PANEL_UPLOAD));
    return CourseMapPanelDraw(cpu);
    }
}

/* $83:9A5C: Write the name and number of the course shown and the lives into the panel, and
 * queue it. */
static RecompReturn CourseMapPanelDraw(CpuState *cpu) {
    LdxImm(cpu, 0x9a5c, 0x6c);
    /* The last course has a longer name of its own and no number. */
    LdaAbs(cpu, 0x9a5f, COURSE_MAP_COURSE);
    CmpImm(cpu, 0x9a62, LAST_COURSE);
    if (!Beq(cpu, 0x9a65)) {
        JmpAbs(cpu, 0x9a67);
    } else {
        LdaImm(cpu, 0x9a6a, 3);
        LdxImm(cpu, 0x9a6d, 0x6c);
        LdyImm(cpu, 0x9a70, 0x5d4);
        do {
            Pha(cpu, 0x9a73);
            Phy(cpu, 0x9a74);
            LdaImm(cpu, 0x9a75, 0xb);
            do {
                Pha(cpu, 0x9a78);
                LdaLongX(cpu, 0x9a79, COURSE_NAME_TILES);
                StaAbsY(cpu, 0x9a7d, SCREEN_TILES);
                Inx(cpu, 0x9a80);
                Inx(cpu, 0x9a81);
                Iny(cpu, 0x9a82);
                Iny(cpu, 0x9a83);
                Pla(cpu, 0x9a84);
                DecA(cpu, 0x9a85);
            } while (Bne(cpu, 0x9a86));
            Pla(cpu, 0x9a88);
            AddImm(cpu, 0x9a89, 0x40);
            Tay(cpu, 0x9a8d);
            Pla(cpu, 0x9a8e);
            DecA(cpu, 0x9a8f);
        } while (Bne(cpu, 0x9a90));
        JmpAbs(cpu, 0x9a92);
        goto draw_lives;
    }
    /* Three rows of nine tiles, one set for the extra courses. */
    LdxImm(cpu, 0x9a95, 0);
    LdaAbs(cpu, 0x9a98, EXTRA_COURSES);
    if (!Beq(cpu, 0x9a9b)) LdxImm(cpu, 0x9a9d, 0x36);
    LdaImm(cpu, 0x9aa0, 3);
    LdyImm(cpu, 0x9aa3, 0x5d4);
    do {
        Pha(cpu, 0x9aa6);
        Phy(cpu, 0x9aa7);
        LdaImm(cpu, 0x9aa8, 9);
        do {
            Pha(cpu, 0x9aab);
            LdaLongX(cpu, 0x9aac, COURSE_NAME_TILES);
            StaAbsY(cpu, 0x9ab0, SCREEN_TILES);
            Inx(cpu, 0x9ab3);
            Inx(cpu, 0x9ab4);
            Iny(cpu, 0x9ab5);
            Iny(cpu, 0x9ab6);
            Pla(cpu, 0x9ab7);
            DecA(cpu, 0x9ab8);
        } while (Bne(cpu, 0x9ab9));
        Pla(cpu, 0x9abb);
        AddImm(cpu, 0x9abc, 0x40);
        Tay(cpu, 0x9ac0);
        Pla(cpu, 0x9ac1);
        DecA(cpu, 0x9ac2);
    } while (Bne(cpu, 0x9ac3));
    /* The number of the course: two by three tiles. */
    LdaAbs(cpu, 0x9ac5, COURSE_MAP_COURSE_WORD);
    AndImm(cpu, 0x9ac8, 0xf);
    LdaWordTable(cpu, 0x9acb, COURSE_DIGITS);
    StaAbs(cpu, 0x9ad1, PANEL_NUMBER);
    LdaLongX(cpu, 0x9ad4, COURSE_DIGITS + 2);
    StaAbs(cpu, 0x9ad8, PANEL_NUMBER + 2);
    LdaLongX(cpu, 0x9adb, COURSE_DIGITS_MIDDLE);
    StaAbs(cpu, 0x9adf, PANEL_NUMBER + 0x40);
    LdaLongX(cpu, 0x9ae2, COURSE_DIGITS_MIDDLE + 2);
    StaAbs(cpu, 0x9ae6, PANEL_NUMBER + 0x42);
    LdaLongX(cpu, 0x9ae9, COURSE_DIGITS_LOWER);
    StaAbs(cpu, 0x9aed, PANEL_NUMBER + 0x80);
    LdaLongX(cpu, 0x9af0, COURSE_DIGITS_LOWER + 2);
    StaAbs(cpu, 0x9af4, PANEL_NUMBER + 0x82);
draw_lives:
    /* The lives in two digits. */
    LdaAbs(cpu, 0x9af7, LIVES);
    GUEST_CALL(JslBody(cpu, 0x9afa, NumberToDigits));
    LdaDp(cpu, 0x9afe, ONES);
    LdyImm(cpu, 0x9b00, 0x5f4);
    GUEST_CALL(JsrBody(cpu, 0x9b03, CourseMapDigitDraw));
    LdaDp(cpu, 0x9b06, TENS);
    LdyImm(cpu, 0x9b08, 0x5f2);
    GUEST_CALL(JsrBody(cpu, 0x9b0b, CourseMapDigitDraw));
    GUEST_CALL(QueueUpload(cpu, 0x9b0e, PANEL_TEXT_UPLOAD));
    return Rts(cpu, 0x9b15);
}

/* $83:9B16: A = digit, Y = place in SCREEN_TILES. Draw a digit three tiles high. */
static RecompReturn CourseMapDigitDraw(CpuState *cpu) {
    AndImm(cpu, 0x9b16, 0xff);
    LdaWordTable(cpu, 0x9b19, LIFE_DIGITS);
    StaAbsY(cpu, 0x9b1f, SCREEN_TILES);
    LdaLongX(cpu, 0x9b22, LIFE_DIGITS_MIDDLE);
    StaAbsY(cpu, 0x9b26, SCREEN_TILES + 0x40);
    LdaLongX(cpu, 0x9b29, LIFE_DIGITS_LOWER);
    StaAbsY(cpu, 0x9b2d, SCREEN_TILES + 0x80);
    return Rts(cpu, 0x9b30);
}

/* $83:9B43: Draw the scenery of every open course, the furthest first. Before the first
 * visit to the map none is drawn, not even that of the first course. */
static RecompReturn CourseMapSceneryAll(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Before the first visit course 1 is still hidden; it will grow. */
    LdaAbs(cpu, 0x9b43, COURSE_MAP_FURTHEST);
    if (!Bne(cpu, 0x9b46)) {
        LdaImm(cpu, 0x9b48, 1);
        LdxAbs(cpu, 0x9b4b, EXTRA_COURSES);
        if (!Beq(cpu, 0x9b4e)) LdaImm(cpu, 0x9b50, 2);
        StaDp(cpu, 0x9b53, MAP_SEEN_BIT);
        LdaAbs(cpu, 0x9b55, SAVE_MEMBER);
        LdaWordTable(cpu, 0x9b58, SAVED_FLAGS);
        AndDp(cpu, 0x9b5e, MAP_SEEN_BIT);
        if (!Bne(cpu, 0x9b60)) return Rts(cpu, 0x9b62);
    }
    LdaAbs(cpu, 0x9b63, COURSE_MAP_FURTHEST);
    AslA(cpu, 0x9b66);
    Tax(cpu, 0x9b67);
    do {
        /* Down to the first course. Each list has one finished picture. */
        Phx(cpu, 0x9b68);
        StxAbs(cpu, 0x9b69, COURSE_MAP_SCENERY);
        LdaLongX(cpu, 0x9b6c, COURSE_MAP_SCENERY_FINISHED);
        StaDp(cpu, 0x9b70, SCENERY_LIST);
        SetDp(cpu, 0x9b72, SCENERY_LIST_BANK, 0x83);
        JSR_AWAY(0x9b77, AT(CourseMapSceneryRun));
        Plx(cpu, 0x9b7a);
        Dex(cpu, 0x9b7b);
        Dex(cpu, 0x9b7c);
    } while (Bpl(cpu, 0x9b7d));
    return Rts(cpu, 0x9b7f);
    }
}

/* $83:9BF2: Let the course shown appear: puffs of smoke at places from a list, and its
 * scenery step by step. */
static RecompReturn CourseMapCourseGrow(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0x9bf2, COURSE_MAP_COURSE_WORD);
    AndImm(cpu, 0x9bf5, 0xf);
    Tax(cpu, 0x9bf8);
    LdaLongX(cpu, 0x9bf9, COURSE_MAP_PUFF_LISTS);
    StaDp(cpu, 0x9bfd, PUFF_LIST);
    SetDp(cpu, 0x9bff, PUFF_LIST_BANK, 0x83);
    LdyImm(cpu, 0x9c04, 0);
    for (;;) {
        /* Three words per puff: X, Y and timing. */
        LdaDpLong(cpu, 0x9c07, PUFF_LIST);
        IncDp(cpu, 0x9c09, PUFF_LIST);
        IncDp(cpu, 0x9c0b, PUFF_LIST);
        CmpImm(cpu, 0x9c0d, LIST_END);
        if (Beq(cpu, 0x9c10)) break;
        Tax(cpu, 0x9c12);
        LdaDpLong(cpu, 0x9c13, PUFF_LIST);
        IncDp(cpu, 0x9c15, PUFF_LIST);
        IncDp(cpu, 0x9c17, PUFF_LIST);
        Tay(cpu, 0x9c19);
        LdaImm(cpu, 0x9c1a, TASK_COURSE_MAP_PUFF);
        GUEST_CALL(JslGuest(cpu, 0x9c1d, AT(KdcHleTaskCreateScreen)));
        LdaDpLong(cpu, 0x9c21, PUFF_LIST);
        IncDp(cpu, 0x9c23, PUFF_LIST);
        IncDp(cpu, 0x9c25, PUFF_LIST);
        StaAbsY(cpu, 0x9c27, PUFF_TIMING);
        Bra(cpu, 0x9c2a);
    }
    /* The growing scenery itself. */
    LdaAbs(cpu, 0x9c2c, COURSE_MAP_COURSE_WORD);
    StaAbs(cpu, 0x9c2f, COURSE_MAP_SCENERY);
    Tax(cpu, 0x9c32);
    LdaLongX(cpu, 0x9c33, COURSE_MAP_SCENERY_GROWTH);
    StaDp(cpu, 0x9c37, SCENERY_LIST);
    SetDp(cpu, 0x9c39, SCENERY_LIST_BANK, 0x83);
    JSR_AWAY(0x9c3e, AT(CourseMapSceneryRun));
    return Rtl(cpu, 0x9c41);
    }
}

/* $83:9E30: SCENERY_LIST = list of steps in bank $83, COURSE_MAP_SCENERY = word offset of the
 * course. The list starts with column, row, width and height in tiles; then follow pairs of a
 * picture at $7F:A000 (0 clears the block) and a number of frames. A picture or a time of
 * $0FFF, or a time of zero, ends it. */
static RecompReturn CourseMapSceneryRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetDp(cpu, 0x9e30, LIST_OFFSET, 8);
    JSR_AWAY(0x9e35, AT(CourseMapSceneryDecode));
    LdyImm(cpu, 0x9e38, 0);
    /* The block that the pictures cover. */
    LdaDpLongY(cpu, 0x9e3b, SCENERY_LIST);
    StaDp(cpu, 0x9e3d, BLOCK_COLUMN);
    Iny(cpu, 0x9e3f);
    Iny(cpu, 0x9e40);
    LdaDpLongY(cpu, 0x9e41, SCENERY_LIST);
    StaDp(cpu, 0x9e43, BLOCK_ROW);
    Iny(cpu, 0x9e45);
    Iny(cpu, 0x9e46);
    LdaDpLongY(cpu, 0x9e47, SCENERY_LIST);
    StaDp(cpu, 0x9e49, BLOCK_WIDTH);
    Iny(cpu, 0x9e4b);
    Iny(cpu, 0x9e4c);
    LdaDpLongY(cpu, 0x9e4d, SCENERY_LIST);
    StaDp(cpu, 0x9e4f, BLOCK_HEIGHT);
    for (;;) {
        LdyDp(cpu, 0x9e51, LIST_OFFSET);
        /* One step: clear the block, or put a picture there. */
        LdaDpLongY(cpu, 0x9e53, SCENERY_LIST);
        if (!Bne(cpu, 0x9e55)) {
            GUEST_CALL(JsrBody(cpu, 0x9e57, CourseMapBlockClear));
            Bra(cpu, 0x9e5a);
        } else {
            CmpImm(cpu, 0x9e5c, SCENERY_END);
            if (!Bne(cpu, 0x9e5f)) {
                JmpAbs(cpu, 0x9e61);
                break;
            }
            StaDp(cpu, 0x9e64, SCENERY_PICTURE);
            SetDp(cpu, 0x9e66, SCENERY_PICTURE_BANK, 0x7f);
            GUEST_CALL(JsrBody(cpu, 0x9e6b, CourseMapBlockCopy));
        }
        /* Send the changed part to video memory and wait. */
        IncDp(cpu, 0x9e6e, LIST_OFFSET);
        IncDp(cpu, 0x9e70, LIST_OFFSET);
        LdxAbs(cpu, 0x9e72, COURSE_MAP_SCENERY);
        LdaLongX(cpu, 0x9e75, COURSE_MAP_SCENERY_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0x9e79, AT(KdcHleUploadListQueue)));
        LdyDp(cpu, 0x9e7d, LIST_OFFSET);
        LdaDpLongY(cpu, 0x9e7f, SCENERY_LIST);
        if (Beq(cpu, 0x9e81)) break;
        CmpImm(cpu, 0x9e83, SCENERY_END);
        if (Beq(cpu, 0x9e86)) break;
        JSR_AWAY(0x9e88, AT(CourseMapFrames));
        IncDp(cpu, 0x9e8b, LIST_OFFSET);
        IncDp(cpu, 0x9e8d, LIST_OFFSET);
        JmpAbs(cpu, 0x9e8f);
    }
    return Rts(cpu, 0x9e92);
    }
}

/* $83:9EA5: Copy the tiles at SCENERY_PICTURE to a block of the front layer of the map: its
 * place is BLOCK_COLUMN and BLOCK_ROW, its size BLOCK_WIDTH and BLOCK_HEIGHT. */
static RecompReturn CourseMapBlockCopy(CpuState *cpu) {
    SetDp(cpu, 0x9ea5, TILE_BANK, 0x7f);
    LdyImm(cpu, 0x9eaa, 0);
    LdaDp(cpu, 0x9ead, BLOCK_ROW);
    StaDp(cpu, 0x9eaf, TILE_ROW);
    LdaDp(cpu, 0x9eb1, BLOCK_HEIGHT);
    StaDp(cpu, 0x9eb3, BLOCK_ROWS_LEFT);
    SetDp(cpu, 0x9eb5, LAYER, FRONT_LAYER);
    do {
        LdaDp(cpu, 0x9eba, BLOCK_COLUMN);
        StaDp(cpu, 0x9ebc, TILE_COLUMN);
        /* No page yet, so that the address is worked out. */
        SetDp(cpu, 0x9ebe, LAST_PAGE, 0xffff);
        LdxDp(cpu, 0x9ec3, BLOCK_WIDTH);
        do {
            Phx(cpu, 0x9ec5);
            Phy(cpu, 0x9ec6);
            LdaImm(cpu, 0x9ec7, 0);
            GUEST_CALL(JsrBody(cpu, 0x9eca, CourseMapPageCheck));
            Ply(cpu, 0x9ecd);
            Plx(cpu, 0x9ece);
            LdaDpLongY(cpu, 0x9ecf, SCENERY_PICTURE);
            StaDpLong(cpu, 0x9ed1, TILE);
            Iny(cpu, 0x9ed3);
            Iny(cpu, 0x9ed4);
            IncDp(cpu, 0x9ed5, TILE_COLUMN);
            IncDp(cpu, 0x9ed7, TILE);
            IncDp(cpu, 0x9ed9, TILE);
            Dex(cpu, 0x9edb);
        } while (Bne(cpu, 0x9edc));
        IncDp(cpu, 0x9ede, TILE_ROW);
        DecDp(cpu, 0x9ee0, BLOCK_ROWS_LEFT);
    } while (Bne(cpu, 0x9ee2));
    return Rts(cpu, 0x9ee4);
}

/* $83:9EE5: Clear a block of the front layer of the map, given in the same way. */
static RecompReturn CourseMapBlockClear(CpuState *cpu) {
    SetDp(cpu, 0x9ee5, TILE_BANK, 0x7f);
    LdaDp(cpu, 0x9eea, BLOCK_ROW);
    StaDp(cpu, 0x9eec, TILE_ROW);
    LdaDp(cpu, 0x9eee, BLOCK_HEIGHT);
    StaDp(cpu, 0x9ef0, BLOCK_ROWS_LEFT);
    SetDp(cpu, 0x9ef2, LAYER, FRONT_LAYER);
    do {
        LdaDp(cpu, 0x9ef7, BLOCK_COLUMN);
        StaDp(cpu, 0x9ef9, TILE_COLUMN);
        SetDp(cpu, 0x9efb, LAST_PAGE, 0xffff);
        LdxDp(cpu, 0x9f00, BLOCK_WIDTH);
        do {
            Phx(cpu, 0x9f02);
            LdaImm(cpu, 0x9f03, 0);
            GUEST_CALL(JsrBody(cpu, 0x9f06, CourseMapPageCheck));
            Plx(cpu, 0x9f09);
            LdaImm(cpu, 0x9f0a, 0);
            StaDpLong(cpu, 0x9f0d, TILE);
            IncDp(cpu, 0x9f0f, TILE_COLUMN);
            IncDp(cpu, 0x9f11, TILE);
            IncDp(cpu, 0x9f13, TILE);
            Dex(cpu, 0x9f15);
        } while (Bne(cpu, 0x9f16));
        IncDp(cpu, 0x9f18, TILE_ROW);
        DecDp(cpu, 0x9f1a, BLOCK_ROWS_LEFT);
    } while (Bne(cpu, 0x9f1c));
    return Rts(cpu, 0x9f1e);
}

/* $83:A22F: COURSE_MAP_SCENERY = word offset of a course. Decode the pictures of its scenery
 * to $7F:A000. */
static RecompReturn CourseMapSceneryDecode(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xa22f, COURSE_MAP_SCENERY);
    LdaLongX(cpu, 0xa232, COURSE_MAP_SCENERY_PICTURES);
    Tay(cpu, 0xa236);
    LdaLongX(cpu, 0xa237, COURSE_MAP_SCENERY_BANKS);
    Tyx(cpu, 0xa23b);
    LdyImm(cpu, 0xa23c, SCENERY_PICTURES);
    JSL_AWAY(0xa23f, AT(GraphicsDecodeTo));
    return Rts(cpu, 0xa243);
    }
}

/* $83:A268: Copy the 32 rows around the screen, both layers, to video memory. */
static RecompReturn CourseMapDrawAll(CpuState *cpu) {
    SetDp(cpu, 0xa268, ROWS_LEFT, 0x20);
    /* Start one pixel early to the left, as rows do when scrolling. */
    LdxAbs(cpu, 0xa26d, BG_SCROLL_X);
    if (!Beq(cpu, 0xa270)) Dex(cpu, 0xa272);
    LdaAbs(cpu, 0xa273, BG_SCROLL_Y);
    GUEST_CALL(JsrBody(cpu, 0xa276, CourseMapTileFind));
    for (;;) {
        /* Background 2's half, overwritten by the next two calls. */
        GUEST_CALL(JsrBody(cpu, 0xa279, CourseMapRowBeginBack));
        GUEST_CALL(JsrBody(cpu, 0xa27c, CourseMapRowTarget));
        GUEST_CALL(JsrBody(cpu, 0xa27f, CourseMapRowBegin));
        GUEST_CALL(JsrBody(cpu, 0xa282, CourseMapRowTarget));
        /* One row: two requests per layer. */
        GUEST_CALL(JsrBody(cpu, 0xa285, CourseMapRowCopy));
        GUEST_CALL(QueueUpload(cpu, 0xa288, MAP_UPLOADS + ROW_REQUEST));
        LdaImm(cpu, 0xa28f, MAP_UPLOADS + ROW_REQUEST);
        AddImm(cpu, 0xa292, HALF_ROW_REQUEST);
        GUEST_CALL(JslGuest(cpu, 0xa296, AT(KdcHleUploadListQueue)));
        GUEST_CALL(QueueUpload(cpu, 0xa29a, MAP_UPLOADS + SECOND_LAYER + ROW_REQUEST));
        LdaImm(cpu, 0xa2a1, MAP_UPLOADS + SECOND_LAYER + ROW_REQUEST);
        AddImm(cpu, 0xa2a4, HALF_ROW_REQUEST);
        GUEST_CALL(JslGuest(cpu, 0xa2a8, AT(KdcHleUploadListQueue)));
        LdaAbs(cpu, 0xa2ac, COURSE_MAP_FIRST_COLUMN);
        StaDp(cpu, 0xa2af, TILE_COLUMN);
        IncDp(cpu, 0xa2b1, TILE_ROW);
        DecDp(cpu, 0xa2b3, ROWS_LEFT);
        LdaDp(cpu, 0xa2b5, ROWS_LEFT);
        if (Beq(cpu, 0xa2b7)) break;
        JmpAbs(cpu, 0xa2b9);
    }
    return Rts(cpu, 0xa2bc);
}

/* $83:A2BD: X, A = place in the map in pixels. Return TILE_COLUMN and TILE_ROW, also kept for the
 * next row. */
static RecompReturn CourseMapTileFind(CpuState *cpu) {
    LsrA(cpu, 0xa2bd);
    LsrA(cpu, 0xa2be);
    LsrA(cpu, 0xa2bf);
    StaDp(cpu, 0xa2c0, TILE_ROW);
    StaAbs(cpu, 0xa2c2, COURSE_MAP_FIRST_ROW);
    Txa(cpu, 0xa2c5);
    LsrA(cpu, 0xa2c6);
    LsrA(cpu, 0xa2c7);
    LsrA(cpu, 0xa2c8);
    StaDp(cpu, 0xa2c9, TILE_COLUMN);
    StaAbs(cpu, 0xa2cb, COURSE_MAP_FIRST_COLUMN);
    return Rts(cpu, 0xa2ce);
}

/* $83:A2CF: Copy every column and row of tiles that has come into sight since the last call. */
static RecompReturn CourseMapScrollDraw(CpuState *cpu) {
    /* Columns first. */
    LdaAbs(cpu, 0xa2cf, BG_SCROLL_X);
    LsrA(cpu, 0xa2d2);
    LsrA(cpu, 0xa2d3);
    LsrA(cpu, 0xa2d4);
    StaAbs(cpu, 0xa2d5, COURSE_MAP_COLUMN);
    for (;;) {
        LdaAbs(cpu, 0xa2d8, COURSE_MAP_COLUMN);
        CmpAbs(cpu, 0xa2db, COURSE_MAP_COLUMN_DRAWN);
        if (!Bne(cpu, 0xa2de)) {
            LdaAbs(cpu, 0xa2e0, BG_SCROLL_X);
            LsrA(cpu, 0xa2e3);
            LsrA(cpu, 0xa2e4);
            LsrA(cpu, 0xa2e5);
            StaAbs(cpu, 0xa2e6, COURSE_MAP_COLUMN);
            StaAbs(cpu, 0xa2e9, COURSE_MAP_COLUMN_DRAWN);
            JmpAbs(cpu, 0xa2ec);
            break;
        }
        if (!Bcc(cpu, 0xa2ef)) {
            JmpAbs(cpu, 0xa2f1);
        } else {
            /* Moved left: the column at the left edge. */
            LdxAbs(cpu, 0xa2f4, BG_SCROLL_X);
            LdaAbs(cpu, 0xa2f7, BG_SCROLL_Y);
            if (!Beq(cpu, 0xa2fa)) DecA(cpu, 0xa2fc);
            GUEST_CALL(JsrBody(cpu, 0xa2fd, CourseMapTileFind));
            GUEST_CALL(JsrBody(cpu, 0xa300, CourseMapColumnBegin));
            GUEST_CALL(JsrBody(cpu, 0xa303, CourseMapColumnTarget));
            GUEST_CALL(JsrBody(cpu, 0xa306, CourseMapColumnCopy));
            GUEST_CALL(QueueUpload(cpu, 0xa309, MAP_UPLOADS + COLUMN_REQUEST));
            GUEST_CALL(QueueUpload(cpu, 0xa310, MAP_UPLOADS + SECOND_LAYER + COLUMN_REQUEST));
            /* One column per round until the screen is reached. */
            IncAbs(cpu, 0xa317, COURSE_MAP_COLUMN);
            JmpAbs(cpu, 0xa31a);
            continue;
        }
        /* Moved right: the column just beyond the right edge. */
        LdaAbs(cpu, 0xa31d, BG_SCROLL_X);
        AddImm(cpu, 0xa320, 0x100);
        Tax(cpu, 0xa324);
        LdaAbs(cpu, 0xa325, BG_SCROLL_Y);
        if (!Beq(cpu, 0xa328)) DecA(cpu, 0xa32a);
        GUEST_CALL(JsrBody(cpu, 0xa32b, CourseMapTileFind));
        GUEST_CALL(JsrBody(cpu, 0xa32e, CourseMapColumnBegin));
        GUEST_CALL(JsrBody(cpu, 0xa331, CourseMapColumnTarget));
        GUEST_CALL(JsrBody(cpu, 0xa334, CourseMapColumnCopy));
        GUEST_CALL(QueueUpload(cpu, 0xa337, MAP_UPLOADS + COLUMN_REQUEST));
        GUEST_CALL(QueueUpload(cpu, 0xa33e, MAP_UPLOADS + SECOND_LAYER + COLUMN_REQUEST));
        DecAbs(cpu, 0xa345, COURSE_MAP_COLUMN);
        JmpAbs(cpu, 0xa348);
    }
    /* The same for the rows. */
    LdaAbs(cpu, 0xa34b, BG_SCROLL_Y);
    LsrA(cpu, 0xa34e);
    LsrA(cpu, 0xa34f);
    LsrA(cpu, 0xa350);
    StaAbs(cpu, 0xa351, COURSE_MAP_ROW);
    for (;;) {
        LdaAbs(cpu, 0xa354, COURSE_MAP_ROW);
        CmpAbs(cpu, 0xa357, COURSE_MAP_ROW_DRAWN);
        if (!Bne(cpu, 0xa35a)) {
            LdaAbs(cpu, 0xa35c, BG_SCROLL_Y);
            LsrA(cpu, 0xa35f);
            LsrA(cpu, 0xa360);
            LsrA(cpu, 0xa361);
            StaAbs(cpu, 0xa362, COURSE_MAP_ROW);
            StaAbs(cpu, 0xa365, COURSE_MAP_ROW_DRAWN);
            return Rtl(cpu, 0xa368);
        }
        if (!Bcc(cpu, 0xa369)) {
            JmpAbs(cpu, 0xa36b);
        } else {
            /* Moved up: the row at the top. */
            LdxAbs(cpu, 0xa36e, BG_SCROLL_X);
            if (!Beq(cpu, 0xa371)) Dex(cpu, 0xa373);
            LdaAbs(cpu, 0xa374, BG_SCROLL_Y);
            GUEST_CALL(JsrBody(cpu, 0xa377, CourseMapTileFind));
            GUEST_CALL(JsrBody(cpu, 0xa37a, CourseMapRowBegin));
            GUEST_CALL(JsrBody(cpu, 0xa37d, CourseMapRowTarget));
            GUEST_CALL(JsrBody(cpu, 0xa380, CourseMapRowCopy));
            GUEST_CALL(QueueUpload(cpu, 0xa383, MAP_UPLOADS + ROW_REQUEST));
            LdaImm(cpu, 0xa38a, MAP_UPLOADS + ROW_REQUEST);
            AddImm(cpu, 0xa38d, HALF_ROW_REQUEST);
            GUEST_CALL(JslGuest(cpu, 0xa391, AT(KdcHleUploadListQueue)));
            GUEST_CALL(QueueUpload(cpu, 0xa395, MAP_UPLOADS + SECOND_LAYER + ROW_REQUEST));
            LdaImm(cpu, 0xa39c, MAP_UPLOADS + SECOND_LAYER + ROW_REQUEST);
            AddImm(cpu, 0xa39f, HALF_ROW_REQUEST);
            GUEST_CALL(JslGuest(cpu, 0xa3a3, AT(KdcHleUploadListQueue)));
            IncAbs(cpu, 0xa3a7, COURSE_MAP_ROW);
            JmpAbs(cpu, 0xa3aa);
            continue;
        }
        /* Moved down: the row at the bottom. */
        LdxAbs(cpu, 0xa3ad, BG_SCROLL_X);
        if (!Beq(cpu, 0xa3b0)) Dex(cpu, 0xa3b2);
        LdaAbs(cpu, 0xa3b3, BG_SCROLL_Y);
        AddImm(cpu, 0xa3b6, 0xe0);
        GUEST_CALL(JsrBody(cpu, 0xa3ba, CourseMapTileFind));
        GUEST_CALL(JsrBody(cpu, 0xa3bd, CourseMapRowBegin));
        GUEST_CALL(JsrBody(cpu, 0xa3c0, CourseMapRowTarget));
        GUEST_CALL(JsrBody(cpu, 0xa3c3, CourseMapRowCopy));
        GUEST_CALL(QueueUpload(cpu, 0xa3c6, MAP_UPLOADS + ROW_REQUEST));
        LdaImm(cpu, 0xa3cd, MAP_UPLOADS + ROW_REQUEST);
        AddImm(cpu, 0xa3d0, HALF_ROW_REQUEST);
        GUEST_CALL(JslGuest(cpu, 0xa3d4, AT(KdcHleUploadListQueue)));
        GUEST_CALL(QueueUpload(cpu, 0xa3d8, MAP_UPLOADS + SECOND_LAYER + ROW_REQUEST));
        LdaImm(cpu, 0xa3df, MAP_UPLOADS + SECOND_LAYER + ROW_REQUEST);
        AddImm(cpu, 0xa3e2, HALF_ROW_REQUEST);
        GUEST_CALL(JslGuest(cpu, 0xa3e6, AT(KdcHleUploadListQueue)));
        DecAbs(cpu, 0xa3ea, COURSE_MAP_ROW);
        JmpAbs(cpu, 0xa3ed);
    }
}

/* $83:A3F0: Fill in the fixed parts of the upload requests: one column and two half rows,
 * for each layer. */
static RecompReturn CourseMapUploadsPrepare(CpuState *cpu) {
    LdxAbs(cpu, 0xa3f0, BG_SCROLL_X);
    LdaAbs(cpu, 0xa3f3, BG_SCROLL_Y);
    GUEST_CALL(JsrBody(cpu, 0xa3f6, CourseMapTileFind));
    /* A row of the first layer, in two halves of 64 bytes. */
    LdaImm(cpu, 0xa3f9, 0);
    LdxImm(cpu, 0xa3fc, ROW_REQUEST);
    LdyImm(cpu, 0xa3ff, MAP_UPLOADS + ROW_TILES);
    GUEST_CALL(JsrBody(cpu, 0xa402, CourseMapUploadWrite));
    LdaImm(cpu, 0xa405, ROW_REQUEST);
    AddImm(cpu, 0xa408, HALF_ROW_REQUEST);
    Tax(cpu, 0xa40c);
    LdaImm(cpu, 0xa40d, MAP_UPLOADS + ROW_TILES);
    AddImm(cpu, 0xa410, 0x40);
    Tay(cpu, 0xa414);
    LdaImm(cpu, 0xa415, 0);
    GUEST_CALL(JsrBody(cpu, 0xa418, CourseMapUploadWrite));
    /* A row of the second layer. */
    LdaImm(cpu, 0xa41b, 0);
    LdxImm(cpu, 0xa41e, SECOND_LAYER + ROW_REQUEST);
    LdyImm(cpu, 0xa421, MAP_UPLOADS + SECOND_LAYER + ROW_TILES);
    GUEST_CALL(JsrBody(cpu, 0xa424, CourseMapUploadWrite));
    LdaImm(cpu, 0xa427, SECOND_LAYER + ROW_REQUEST);
    AddImm(cpu, 0xa42a, HALF_ROW_REQUEST);
    Tax(cpu, 0xa42e);
    LdaImm(cpu, 0xa42f, MAP_UPLOADS + SECOND_LAYER + ROW_TILES);
    AddImm(cpu, 0xa432, 0x40);
    Tay(cpu, 0xa436);
    LdaImm(cpu, 0xa437, 0);
    GUEST_CALL(JsrBody(cpu, 0xa43a, CourseMapUploadWrite));
    /* A column of each layer; kind $1B steps down in video memory. */
    LdaImm(cpu, 0xa43d, 0x1b);
    LdxImm(cpu, 0xa440, COLUMN_REQUEST);
    LdyImm(cpu, 0xa443, MAP_UPLOADS + COLUMN_TILES);
    GUEST_CALL(JsrBody(cpu, 0xa446, CourseMapUploadWrite));
    LdaImm(cpu, 0xa449, 0x1b);
    LdxImm(cpu, 0xa44c, SECOND_LAYER + COLUMN_REQUEST);
    LdyImm(cpu, 0xa44f, MAP_UPLOADS + SECOND_LAYER + COLUMN_TILES);
    GUEST_CALL(JsrBody(cpu, 0xa452, CourseMapUploadWrite));
    return Rts(cpu, 0xa455);
}

/* $83:A456: Set up the copy of a column: 32 tiles. */
static RecompReturn CourseMapColumnBegin(CpuState *cpu) {
    SetDp(cpu, 0xa456, TILES_LEFT, 0x20);
    SetDp(cpu, 0xa45b, TILEMAP_VRAM, BACK_LAYER_VRAM);
    SetAbs(cpu, 0xa460, COURSE_MAP_REQUEST_AT, COLUMN_REQUEST);
    SetAbs(cpu, 0xa466, COURSE_MAP_TILES_AT, COLUMN_TILES);
    StzDp(cpu, 0xa46c, LAYER);
    return Rts(cpu, 0xa46e);
}

/* $83:A46F: Set up the copy of a second column of tiles, at the other half of the requests.
 * Nothing is known to call it. */
static RecompReturn CourseMapColumnSecondBegin(CpuState *cpu) {
    SetDp(cpu, 0xa46f, TILEMAP_VRAM, FRONT_LAYER_VRAM);
    SetAbs(cpu, 0xa474, COURSE_MAP_REQUEST_AT, SECOND_LAYER + COLUMN_REQUEST);
    SetAbs(cpu, 0xa47a, COURSE_MAP_TILES_AT, SECOND_LAYER + COLUMN_TILES);
    return Rts(cpu, 0xa480);
}

/* $83:A481: Set up the copy of a row: 34 tiles, one more than fit on the screen. */
static RecompReturn CourseMapRowBegin(CpuState *cpu) {
    SetDp(cpu, 0xa481, TILES_LEFT, 0x22);
    SetDp(cpu, 0xa486, TILEMAP_VRAM, BACK_LAYER_VRAM);
    SetAbs(cpu, 0xa48b, COURSE_MAP_REQUEST_AT, ROW_REQUEST);
    SetAbs(cpu, 0xa491, COURSE_MAP_TILES_AT, ROW_TILES);
    StzDp(cpu, 0xa497, LAYER);
    return Rts(cpu, 0xa499);
}

/* $83:A49A: Aim at the request for a row of background 2. The only caller sets up background 1
 * after it, which fills in both, so this has no lasting effect. */
static RecompReturn CourseMapRowBeginBack(CpuState *cpu) {
    SetDp(cpu, 0xa49a, TILEMAP_VRAM, FRONT_LAYER_VRAM);
    SetAbs(cpu, 0xa49f, COURSE_MAP_REQUEST_AT, SECOND_LAYER + ROW_REQUEST);
    SetAbs(cpu, 0xa4a5, COURSE_MAP_TILES_AT, SECOND_LAYER + ROW_TILES);
    return Rts(cpu, 0xa4ab);
}

/* $83:A4AC: TILE_COLUMN = column. Write its address in video memory into the requests of both
 * layers. */
static RecompReturn CourseMapColumnTarget(CpuState *cpu) {
    LdyDp(cpu, 0xa4ac, TILEMAP_VRAM);
    LdxAbs(cpu, 0xa4ae, COURSE_MAP_REQUEST_AT);
    /* Every second page of 32 columns is $400 words further. */
    LdaDp(cpu, 0xa4b1, TILE_COLUMN);
    AslA(cpu, 0xa4b3);
    AslA(cpu, 0xa4b4);
    AslA(cpu, 0xa4b5);
    Xba(cpu, 0xa4b6);
    AndImm(cpu, 0xa4b7, 1);
    if (!Beq(cpu, 0xa4ba)) {
        Tya(cpu, 0xa4bc);
        AddImm(cpu, 0xa4bd, 0x400);
        Tay(cpu, 0xa4c1);
    }
    Tya(cpu, 0xa4c2);
    AddDp(cpu, 0xa4c3, TILE_COLUMN);
    AndImm(cpu, 0xa4c6, 0xff1f);
    StaAbsX(cpu, 0xa4c9, COURSE_MAP_REQUEST_TARGET);
    /* The other layer: $800 words further, its request $100 bytes further. */
    AddImm(cpu, 0xa4cc, 0x800);
    Tay(cpu, 0xa4d0);
    Txa(cpu, 0xa4d1);
    AddImm(cpu, 0xa4d2, SECOND_LAYER);
    Tax(cpu, 0xa4d6);
    Tya(cpu, 0xa4d7);
    StaAbsX(cpu, 0xa4d8, COURSE_MAP_REQUEST_TARGET);
    return Rts(cpu, 0xa4db);
}

/* $83:A4DC: TILE_COLUMN, TILE_ROW = first tile, TILES_LEFT = number of tiles. Copy a column
 * of both layers from the map to the upload buffer, in the order of video memory. */
static RecompReturn CourseMapColumnCopy(CpuState *cpu) {
    SetDp(cpu, 0xa4dc, TILE_BANK, 0x7f);
    StaDp(cpu, 0xa4e1, OTHER_LAYER_TILE_BANK);
    SetDp(cpu, 0xa4e3, LAST_PAGE, 0xffff);
    do {
        LdaImm(cpu, 0xa4e8, 1);
        GUEST_CALL(JsrBody(cpu, 0xa4eb, CourseMapPageCheck));
        /* Rows wrap around after 32, as in video memory. */
        LdaDp(cpu, 0xa4ee, TILE_ROW);
        AndImm(cpu, 0xa4f0, 0x1f);
        AslA(cpu, 0xa4f3);
        AddAbs(cpu, 0xa4f4, COURSE_MAP_TILES_AT);
        Tax(cpu, 0xa4f8);
        LdaDpLong(cpu, 0xa4f9, TILE);
        StaAbsX(cpu, 0xa4fb, MAP_UPLOADS);
        /* The same tile of the other layer. */
        LdaDp(cpu, 0xa4fe, TILE);
        AddImm(cpu, 0xa500, FRONT_LAYER);
        StaDp(cpu, 0xa504, OTHER_LAYER_TILE);
        Txa(cpu, 0xa506);
        AddImm(cpu, 0xa507, SECOND_LAYER);
        Tax(cpu, 0xa50b);
        LdaDpLong(cpu, 0xa50c, OTHER_LAYER_TILE);
        StaAbsX(cpu, 0xa50e, MAP_UPLOADS);
        IncDp(cpu, 0xa511, TILE_ROW);
        LdaDp(cpu, 0xa513, TILE);
        AddImm(cpu, 0xa515, 0x40);
        StaDp(cpu, 0xa519, TILE);
        DecDp(cpu, 0xa51b, TILES_LEFT);
    } while (Bne(cpu, 0xa51d));
    return Rts(cpu, 0xa51f);
}

/* $83:A520: TILE_ROW = row. Write its address in video memory into the requests: two halves, two
 * layers. */
static RecompReturn CourseMapRowTarget(CpuState *cpu) {
    LdxAbs(cpu, 0xa520, COURSE_MAP_REQUEST_AT);
    LdaDp(cpu, 0xa523, TILE_ROW);
    AndImm(cpu, 0xa525, 0x1f);
    Xba(cpu, 0xa528);
    LsrA(cpu, 0xa529);
    LsrA(cpu, 0xa52a);
    LsrA(cpu, 0xa52b);
    AddDp(cpu, 0xa52c, TILEMAP_VRAM);
    StaAbsX(cpu, 0xa52f, COURSE_MAP_REQUEST_TARGET);
    /* The other layer, then the right half of both. */
    AddImm(cpu, 0xa532, 0x800);
    Tay(cpu, 0xa536);
    Txa(cpu, 0xa537);
    AddImm(cpu, 0xa538, SECOND_LAYER);
    Tax(cpu, 0xa53c);
    Tya(cpu, 0xa53d);
    StaAbsX(cpu, 0xa53e, COURSE_MAP_REQUEST_TARGET);
    LdaAbs(cpu, 0xa541, COURSE_MAP_REQUEST_AT);
    Tay(cpu, 0xa544);
    AddImm(cpu, 0xa545, HALF_ROW_REQUEST);
    Tax(cpu, 0xa549);
    LdaAbsY(cpu, 0xa54a, COURSE_MAP_REQUEST_TARGET);
    AddImm(cpu, 0xa54d, 0x400);
    StaAbsX(cpu, 0xa551, COURSE_MAP_REQUEST_TARGET);
    AddImm(cpu, 0xa554, 0x800);
    Tay(cpu, 0xa558);
    Txa(cpu, 0xa559);
    AddImm(cpu, 0xa55a, SECOND_LAYER);
    Tax(cpu, 0xa55e);
    Tya(cpu, 0xa55f);
    StaAbsX(cpu, 0xa560, COURSE_MAP_REQUEST_TARGET);
    return Rts(cpu, 0xa563);
}

/* $83:A564: TILE_COLUMN, TILE_ROW = first tile, TILES_LEFT = number of tiles. Copy a row of
 * both layers from the map to the upload buffer, in the order of video memory. */
static RecompReturn CourseMapRowCopy(CpuState *cpu) {
    SetDp(cpu, 0xa564, TILE_BANK, 0x7f);
    StaDp(cpu, 0xa569, OTHER_LAYER_TILE_BANK);
    SetDp(cpu, 0xa56b, LAST_PAGE, 0xffff);
    do {
        LdaImm(cpu, 0xa570, 0);
        GUEST_CALL(JsrBody(cpu, 0xa573, CourseMapPageCheck));
        /* Columns wrap around after 64, as in video memory. */
        LdaDp(cpu, 0xa576, TILE_COLUMN);
        AndImm(cpu, 0xa578, 0x3f);
        AslA(cpu, 0xa57b);
        AddAbs(cpu, 0xa57c, COURSE_MAP_TILES_AT);
        Tax(cpu, 0xa580);
        LdaDpLong(cpu, 0xa581, TILE);
        StaAbsX(cpu, 0xa583, MAP_UPLOADS);
        /* The same tile of the other layer. */
        LdaDp(cpu, 0xa586, TILE);
        AddImm(cpu, 0xa588, FRONT_LAYER);
        StaDp(cpu, 0xa58c, OTHER_LAYER_TILE);
        Txa(cpu, 0xa58e);
        AddImm(cpu, 0xa58f, SECOND_LAYER);
        Tax(cpu, 0xa593);
        LdaDpLong(cpu, 0xa594, OTHER_LAYER_TILE);
        StaAbsX(cpu, 0xa596, MAP_UPLOADS);
        IncDp(cpu, 0xa599, TILE_COLUMN);
        IncDp(cpu, 0xa59b, TILE);
        IncDp(cpu, 0xa59d, TILE);
        DecDp(cpu, 0xa59f, TILES_LEFT);
    } while (Bne(cpu, 0xa5a1));
    return Rts(cpu, 0xa5a3);
}

/* $83:A5A4: Set TILE to the address of the tile at TILE_COLUMN and TILE_ROW in LAYER, bank $7F.
 * The map is made of pages of 32 by 32 tiles, three pages to a row. */
static RecompReturn CourseMapTileAddress(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa5a4, CourseMapTileSplit));
    /* Three pages of $800 bytes to a row of pages. */
    LdaImm(cpu, 0xa5a7, 0);
    LdxDp(cpu, 0xa5aa, PAGE_ROW);
    if (!Beq(cpu, 0xa5ac)) {
        LdaImm(cpu, 0xa5ae, 0x1800);
        for (;;) {
            Dex(cpu, 0xa5b1);
            if (Beq(cpu, 0xa5b2)) break;
            AslA(cpu, 0xa5b4);
            Bra(cpu, 0xa5b5);
        }
    }
    StaDp(cpu, 0xa5b7, PAGE_OFFSET);
    LdaDp(cpu, 0xa5b9, PAGE_COLUMN);
    Xba(cpu, 0xa5bb);
    AslA(cpu, 0xa5bc);
    AslA(cpu, 0xa5bd);
    AslA(cpu, 0xa5be);
    AddDp(cpu, 0xa5bf, PAGE_OFFSET);
    StaDp(cpu, 0xa5c2, PAGE_OFFSET);
    /* In the page: 64 bytes to a row of tiles. */
    LdaDp(cpu, 0xa5c4, COLUMN_IN_PAGE);
    AslA(cpu, 0xa5c6);
    StaDp(cpu, 0xa5c7, TILE);
    LdaDp(cpu, 0xa5c9, ROW_IN_PAGE);
    Xba(cpu, 0xa5cb);
    OraImm(cpu, 0xa5cc, 0x40);
    StaLong(cpu, 0xa5cf, WRMPYA);
    LdaDp(cpu, 0xa5d3, TILE);
    AddLong(cpu, 0xa5d5, RDMPYL);
    AddDp(cpu, 0xa5da, PAGE_OFFSET);
    AddDp(cpu, 0xa5dd, LAYER);
    StaDp(cpu, 0xa5e0, TILE);
    return Rts(cpu, 0xa5e2);
}

/* $83:A5E3: A = kind of upload, X = place of the request in the buffer, Y = tiles in bank
 * $7E. Write a request for 64 bytes and the end mark. */
static RecompReturn CourseMapUploadWrite(CpuState *cpu) {
    StaAbsX(cpu, 0xa5e3, MAP_UPLOADS);
    SetAbsX(cpu, 0xa5e6, REQUEST_SIZE, 0x40);
    Tya(cpu, 0xa5ec);
    StaAbsX(cpu, 0xa5ed, REQUEST_SOURCE);
    SetAbsX(cpu, 0xa5f0, REQUEST_SOURCE_BANK, 0x7e);
    SetAbsX(cpu, 0xa5f6, REQUEST_LIST_END, 0xff);
    return Rts(cpu, 0xa5fc);
}

/* $83:A5FD: Split TILE_COLUMN and TILE_ROW into the page and the place in the page. */
static RecompReturn CourseMapTileSplit(CpuState *cpu) {
    LdaDp(cpu, 0xa5fd, TILE_COLUMN);
    for (unsigned i = 0; i < 5; ++i)
        LsrA(cpu, (uint16_t)(0xa5ff + i));
    StaDp(cpu, 0xa604, PAGE_COLUMN);
    Xba(cpu, 0xa606);
    LsrA(cpu, 0xa607);
    LsrA(cpu, 0xa608);
    LsrA(cpu, 0xa609);
    StaDp(cpu, 0xa60a, COLUMN_IN_PAGE);
    /* What is left inside the page. */
    LdaDp(cpu, 0xa60c, TILE_COLUMN);
    SubDp(cpu, 0xa60e, COLUMN_IN_PAGE);
    StaDp(cpu, 0xa611, COLUMN_IN_PAGE);
    LdaDp(cpu, 0xa613, TILE_ROW);
    for (unsigned i = 0; i < 5; ++i)
        LsrA(cpu, (uint16_t)(0xa615 + i));
    StaDp(cpu, 0xa61a, PAGE_ROW);
    Xba(cpu, 0xa61c);
    LsrA(cpu, 0xa61d);
    LsrA(cpu, 0xa61e);
    LsrA(cpu, 0xa61f);
    StaDp(cpu, 0xa620, ROW_IN_PAGE);
    LdaDp(cpu, 0xa622, TILE_ROW);
    SubDp(cpu, 0xa624, ROW_IN_PAGE);
    StaDp(cpu, 0xa627, ROW_IN_PAGE);
    return Rts(cpu, 0xa629);
}

/* $83:A62A: A = 0 along a row, 1 along a column. Work the address in TILE out again if the
 * tile is on another page than the last one (LAST_PAGE). */
static RecompReturn CourseMapPageCheck(CpuState *cpu) {
    AslA(cpu, 0xa62a);
    Tax(cpu, 0xa62b);
    LdaDpX(cpu, 0xa62c, TILE_COLUMN);
    for (unsigned i = 0; i < 5; ++i)
        LsrA(cpu, (uint16_t)(0xa62e + i));
    CmpDp(cpu, 0xa633, LAST_PAGE);
    if (!Beq(cpu, 0xa635)) {
        StaDp(cpu, 0xa637, LAST_PAGE);
        GUEST_CALL(JsrBody(cpu, 0xa639, CourseMapTileAddress));
    }
    return Rts(cpu, 0xa63c);
}

/* $83:A63D: One frame: scroll to the goal, draw what comes into sight, run the tasks, move
 * the sky. */
static RecompReturn CourseMapFrame(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The callback for the blank, then scroll. */
    SetAbs(cpu, 0xa63d, VBLANK_CALLBACK, (uint16_t)AT(CourseMapVblank));
    LdaAbs(cpu, 0xa643, COURSE_MAP_GOAL_X);
    StaAbs(cpu, 0xa646, BG_SCROLL_X);
    StaAbs(cpu, 0xa649, BG2_SCROLL_X);
    LdaAbs(cpu, 0xa64c, COURSE_MAP_GOAL_Y);
    StaAbs(cpu, 0xa64f, BG_SCROLL_Y);
    StaAbs(cpu, 0xa652, BG2_SCROLL_Y);
    GUEST_CALL(JslBody(cpu, 0xa655, CourseMapScrollDraw));
    JSL_AWAY(0xa659, AT(KdcFlowFrameStep));
    GUEST_CALL(JsrBody(cpu, 0xa65d, CourseMapSkyScroll));
    return Rts(cpu, 0xa660);
    }
}

/* $83:A661: A = number of frames to run. */
static RecompReturn CourseMapFrames(CpuState *cpu) {
    GUEST_RESUMABLE {
    Rep(cpu, 0xa661, 0x30);
    do {
        Pha(cpu, 0xa663);
        JSR_AWAY(0xa664, AT(CourseMapFrame));
        Pla(cpu, 0xa667);
        DecA(cpu, 0xa668);
    } while (Bne(cpu, 0xa669));
    return Rts(cpu, 0xa66b);
    }
}

/* $83:A66C: Run frames until a task has cleared COURSE_MAP_BUSY. */
static RecompReturn CourseMapWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    IncAbs(cpu, 0xa66c, COURSE_MAP_BUSY);
    do {
        JSR_AWAY(0xa66f, AT(CourseMapFrame));
        LdaAbs(cpu, 0xa672, COURSE_MAP_BUSY);
    } while (Bne(cpu, 0xa675));
    return Rts(cpu, 0xa677);
    }
}

/* $83:A678: Copy the table of the sky to memory and start both HDMA channels for background
 * 3: 3 for its vertical scroll, 5 for its horizontal scroll, which only the panel uses. */
static RecompReturn CourseMapSkyStart(CpuState *cpu) {
    Phb(cpu, 0xa678);
    LdaImm(cpu, 0xa679, 0x2a3);
    LdxImm(cpu, 0xa67c, (uint16_t)SKY_SCROLL_ROM);
    LdyImm(cpu, 0xa67f, SKY_SCROLL_TABLE);
    /* 224 entries of one line each. */
    Mvn(cpu, 0xa682, 0x83, 0x00);
    Plb(cpu, 0xa685);
    /* From line 175 on the panel: 72 lines without scroll. */
    LdyImm(cpu, 0xa686, PANEL_LINE);
    LdaLong(cpu, 0xa689, PANEL_SCROLL_ENTRY);
    StaAbsY(cpu, 0xa68d, SKY_SCROLL_TABLE);
    LdaLong(cpu, 0xa690, PANEL_SCROLL_ENTRY + 2);
    StaAbsY(cpu, 0xa694, SKY_SCROLL_TABLE + 2);
    SetAbs(cpu, 0xa697, COURSE_MAP_PANEL, 1);
    LdaImm(cpu, 0xa69d, 3);
    LdxImm(cpu, 0xa6a0, SKY_HDMA);
    GUEST_CALL(JslGuest(cpu, 0xa6a3, AT(KdcHleHdmaChannelStageLong)));
    GUEST_CALL(JslGuest(cpu, 0xa6a7, AT(KdcHleHdmaChannelCommitLong)));
    LdaImm(cpu, 0xa6ab, 5);
    LdxImm(cpu, 0xa6ae, PANEL_HDMA);
    GUEST_CALL(JslGuest(cpu, 0xa6b1, AT(KdcHleHdmaChannelStageLong)));
    return Rts(cpu, 0xa6b5);
}

/* $83:A6B6: The same table and the vertical channel only, for the final battle, where the
 * sky has no panel below it. */
RecompReturn SkyScrollTableStart(CpuState *cpu) {
    Phb(cpu, 0xa6b6);
    LdaImm(cpu, 0xa6b7, 0x2a3);
    LdxImm(cpu, 0xa6ba, (uint16_t)SKY_SCROLL_ROM);
    LdyImm(cpu, 0xa6bd, SKY_SCROLL_TABLE);
    Mvn(cpu, 0xa6c0, 0x83, 0x00);
    Plb(cpu, 0xa6c3);
    LdaImm(cpu, 0xa6c4, 3);
    LdxImm(cpu, 0xa6c7, SKY_HDMA);
    GUEST_CALL(JslGuest(cpu, 0xa6ca, AT(KdcHleHdmaChannelStageLong)));
    return Rtl(cpu, 0xa6ce);
}

/* $83:A6CF: During the blank. While COURSE_MAP_PANEL is set: put the panel's entry back in
 * the table and start the channels again. Otherwise continue the sky to the bottom and turn
 * channel 5 off. */
RecompReturn CourseMapSkyCommit(CpuState *cpu) {
    LdaAbs(cpu, 0xa6cf, COURSE_MAP_PANEL);
    if (!Beq(cpu, 0xa6d2)) {
        LdyImm(cpu, 0xa6d4, PANEL_LINE);
        LdaLong(cpu, 0xa6d7, PANEL_SCROLL_ENTRY);
        StaAbsY(cpu, 0xa6db, SKY_SCROLL_TABLE);
        LdaLong(cpu, 0xa6de, PANEL_SCROLL_ENTRY + 2);
        StaAbsY(cpu, 0xa6e2, SKY_SCROLL_TABLE + 2);
        GUEST_CALL(JslGuest(cpu, 0xa6e5, AT(KdcHleHdmaChannelCommitLong)));
        LdaImm(cpu, 0xa6e9, 5);
        LdxImm(cpu, 0xa6ec, PANEL_HDMA);
        GUEST_CALL(JslGuest(cpu, 0xa6ef, AT(KdcHleHdmaChannelStageLong)));
        return Rtl(cpu, 0xa6f3);
    }
    /* No panel: the entry of the sky itself, with its scroll. */
    LdyImm(cpu, 0xa6f4, PANEL_LINE);
    LdaLong(cpu, 0xa6f7, SKY_SCROLL_ROM + PANEL_LINE);
    StaAbsY(cpu, 0xa6fb, SKY_SCROLL_TABLE);
    LdaLong(cpu, 0xa6fe, SKY_SCROLL_ROM + PANEL_LINE + 2);
    StaAbsY(cpu, 0xa702, SKY_SCROLL_TABLE + 2);
    LdaAbsY(cpu, 0xa705, SKY_SCROLL_VALUES);
    SubAbs(cpu, 0xa708, COURSE_MAP_SKY_Y);
    StaAbsY(cpu, 0xa70c, SKY_SCROLL_VALUES);
    LdaImm(cpu, 0xa70f, 0x20);
    TrbAbs(cpu, 0xa712, HDMA_ENABLED);
    return Rtl(cpu, 0xa715);
}

/* $83:A716: Move the sky down half a pixel and work out every entry of the table anew. */
static RecompReturn CourseMapSkyScroll(CpuState *cpu) {
    LdaImm(cpu, 0xa716, 0x8000);
    AddAbs(cpu, 0xa719, COURSE_MAP_SKY_FRACTION);
    StaAbs(cpu, 0xa71d, COURSE_MAP_SKY_FRACTION);
    LdaImm(cpu, 0xa720, 0);
    AdcAbs(cpu, 0xa723, COURSE_MAP_SKY_Y);
    StaAbs(cpu, 0xa726, COURSE_MAP_SKY_Y);
    LdxImm(cpu, 0xa729, 0);
    for (;;) {
        /* One entry per line; a count of zero ends the table. */
        LdaAbsX(cpu, 0xa72c, SKY_SCROLL_TABLE + 3);
        AndImm(cpu, 0xa72f, 0xff);
        if (Beq(cpu, 0xa732)) break;
        LdaLongX(cpu, 0xa734, SKY_SCROLL_ROM + 1);
        SubAbs(cpu, 0xa738, COURSE_MAP_SKY_Y);
        StaAbsX(cpu, 0xa73c, SKY_SCROLL_VALUES);
        Inx(cpu, 0xa73f);
        Inx(cpu, 0xa740);
        Inx(cpu, 0xa741);
        Bra(cpu, 0xa742);
    }
    return Rts(cpu, 0xa744);
}

const KdcRoutine kdc_course_map_routines[] = {
    { 0x83967d, 2, 0, CourseMapSetup, RESUMES(0x9689, 0x96d6, 0x96dd, 0x96e4, 0x96eb, 0x96f2,
        0x96ff, 0x975d, 0x9779, 0x9783, 0x9790, 0x979d, 0x97a0) },
    { 0x8397f6, 2, 0, CourseMapMedalsShow, NULL },
    { 0x839835, 2, 0, CourseMapFirstVisit, RESUMES(0x987e, 0x9882) },
    { 0x839884, 2, 0, CourseMapLastOpened, RESUMES(0x98b3) },
    { 0x8398bc, 2, 0, CourseMapNextOpened, RESUMES(0x98ef, 0x9900) },
    { 0x839904, 2, 0, CourseMapArrive, RESUMES(0x991a, 0x991d) },
    { 0x839920, 3, 0, CourseMapRun, RESUMES(0x9923, 0x9926, 0x9947, 0x9954, 0x9959, 0x995f, 0x99a1,
        0x99a7, 0x99b6, 0x99e8, 0x9a05) },
    { 0x839a48, 2, 0, CourseMapPanelOpen, RESUMES(0x9a55) },
    { 0x839a5c, 2, 0, CourseMapPanelDraw, NULL },
    { 0x839b16, 2, 0, CourseMapDigitDraw, NULL },
    { 0x839b43, 2, 0, CourseMapSceneryAll, RESUMES(0x9b7a) },
    { 0x839bf2, 3, 0, CourseMapCourseGrow, RESUMES(0x9c41) },
    { 0x839e30, 2, 0, CourseMapSceneryRun, RESUMES(0x9e38, 0x9e8b) },
    { 0x839ea5, 2, 0, CourseMapBlockCopy, NULL },
    { 0x839ee5, 2, 0, CourseMapBlockClear, NULL },
    { 0x83a22f, 2, 0, CourseMapSceneryDecode, RESUMES(0xa243) },
    { 0x83a268, 2, 0, CourseMapDrawAll, NULL },
    { 0x83a2bd, 2, 0, CourseMapTileFind, NULL },
    { 0x83a2cf, 3, 0, CourseMapScrollDraw, NULL },
    { 0x83a3f0, 2, 0, CourseMapUploadsPrepare, NULL },
    { 0x83a456, 2, 0, CourseMapColumnBegin, NULL },
    { 0x83a46f, 2, 0, CourseMapColumnSecondBegin, NULL },
    { 0x83a481, 2, 0, CourseMapRowBegin, NULL },
    { 0x83a49a, 2, 0, CourseMapRowBeginBack, NULL },
    { 0x83a4ac, 2, 0, CourseMapColumnTarget, NULL },
    { 0x83a4dc, 2, 0, CourseMapColumnCopy, NULL },
    { 0x83a520, 2, 0, CourseMapRowTarget, NULL },
    { 0x83a564, 2, 0, CourseMapRowCopy, NULL },
    { 0x83a5a4, 2, 0, CourseMapTileAddress, NULL },
    { 0x83a5e3, 2, 0, CourseMapUploadWrite, NULL },
    { 0x83a5fd, 2, 0, CourseMapTileSplit, NULL },
    { 0x83a62a, 2, 0, CourseMapPageCheck, NULL },
    { 0x83a63d, 2, 0, CourseMapFrame, RESUMES(0xa65d) },
    { 0x83a661, 2, 0, CourseMapFrames, RESUMES(0xa667) },
    { 0x83a66c, 2, 0, CourseMapWait, RESUMES(0xa672) },
    { 0x83a678, 2, 0, CourseMapSkyStart, NULL },
    { 0x83a6b6, 3, 0, SkyScrollTableStart, NULL },
    { 0x83a6cf, 3, 0, CourseMapSkyCommit, NULL },
    { 0x83a716, 2, 0, CourseMapSkyScroll, NULL },
};
const unsigned kdc_course_map_routine_count =
    sizeof(kdc_course_map_routines) / sizeof(kdc_course_map_routines[0]);
