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
    BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, SKY_SCROLL_TABLE = 0x120f,
    COURSE_MAP_SKY_FRACTION = 0x167d, COURSE_MAP_SKY_Y = 0x167f, COURSE_MAP_PANEL = 0x168d,
    COURSE_MAP_REQUEST_TARGET = 0x39e0, TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c,
    COURSE_MAP_GOAL_X = 0x6992, COURSE_MAP_GOAL_Y = 0x6994, COURSE_MAP_LEAVE = 0xd7a2,
    COURSE_MAP_TILES_AT = 0xd7a6, COURSE_MAP_REQUEST_AT = 0xd7a8, COURSE_MAP_COLUMN = 0xd7aa,
    COURSE_MAP_ROW = 0xd7ac, COURSE_MAP_COLUMN_DRAWN = 0xd7ae, COURSE_MAP_ROW_DRAWN = 0xd7b0,
    COURSE_MAP_FIRST_COLUMN = 0xd7b2, COURSE_MAP_FIRST_ROW = 0xd7b4, COURSE_MAP_SCENERY = 0xd7b8,
    COURSE_MAP_BUSY = 0xd7ba, COURSE_MAP_FURTHEST = 0xd7bc, COURSE_MAP_COURSE = 0xd7be,
    COURSE_MAP_COURSE_WORD = 0xd7c0, COURSE_MAP_CHOSEN = 0xd7c2, PLAYER_ENERGY = 0xd7f0,
    LIVES = 0xd7f4, PLAYER_ABILITY = 0xd852, SCREEN_TILES = 0xdadc, SAVE_MEMBER = 0xeab7,
    EXTRA_COURSES = 0xeab9, NEW_MEDAL = 0xec4b, COURSE_MEDALS = 0xec4f, SAVE_FLAGS = 0x70001a,
    SAVE_CHECKSUMS = 0x70020e, COURSE_MAP_PLACES_X = 0x839a24, COURSE_MAP_PLACES_Y = 0x839a36,
    COURSE_MAP_SCENERY_FINISHED = 0x839b80, COURSE_MAP_PUFF_LISTS = 0x839c42,
    COURSE_MAP_SCENERY_GROWTH = 0x839d24, COURSE_MAP_SCENERY_UPLOADS = 0x839e93,
    COURSE_MAP_SCENERY_BANKS = 0x83a244, COURSE_MAP_SCENERY_PICTURES = 0x83a256,

    /* Values. */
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
    GUEST_CALL(JslGuest(cpu, 0x967d, 0x80b5d6));   /* KdcHleSoundSilence */
    GUEST_CALL(JslBody(cpu, 0x9681, 0x80, SceneReset));
    JSL_AWAY(0x9685, 0x8084ba);   /* KdcHleBlankWaitLong */
    LdaImm(cpu, 0x9689, 5);
    GUEST_CALL(JslBody(cpu, 0x968c, 0x80, DisplayLayoutLoad));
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
    StaAbs(cpu, 0x96b9, 0x8a);
    LdaLongX(cpu, 0x96bc, COURSE_MAP_PLACES_Y);
    StaAbs(cpu, 0x96c0, COURSE_MAP_GOAL_Y);
    StaAbs(cpu, 0x96c3, BG_SCROLL_Y);
    StaAbs(cpu, 0x96c6, 0x8c);
    StzAbs(cpu, 0x96c9, 0x90);
    StzAbs(cpu, 0x96cc, 0x8e);
    /* The graphics, the palettes, and the back layer of the map. */
    LdaImm(cpu, 0x96cf, 5);
    JSL_AWAY(0x96d2, 0x80cc81);   /* ReloadScenery */
    LdaImm(cpu, 0x96d6, 0);
    JSL_AWAY(0x96d9, 0x80cd5b);   /* ScenerySecondLoad */
    LdaImm(cpu, 0x96dd, 0x18);
    JSL_AWAY(0x96e0, 0x80ce45);   /* GraphicsLoad */
    LdaImm(cpu, 0x96e4, 0x15);
    JSL_AWAY(0x96e7, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0x96eb, 0x16);
    JSL_AWAY(0x96ee, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0x96f2, 0x92);
    LdxImm(cpu, 0x96f5, 0xef0a);
    LdyImm(cpu, 0x96f8, 0x1000);
    JSL_AWAY(0x96fb, 0x80ca9f);   /* GraphicsDecodeTo */
    GUEST_CALL(PlayMusic(cpu, 0x96ff, 0x95));
    /* The player's name from the save, drawn as tiles for the panel. */
    LdaAbs(cpu, 0x9706, SAVE_MEMBER);
    LdaWordTable(cpu, 0x9709, 0x81cfaa);
    StaDp(cpu, 0x970f, 0x20);
    SetDp(cpu, 0x9711, 0x22, 0x70);
    SetDp(cpu, 0x9716, 0x24, 0xeabb);
    SetDp(cpu, 0x971b, 0x26, 0x7e);
    LdaImm(cpu, 0x9720, 3);
    LdxImm(cpu, 0x9723, 1);
    LdyImm(cpu, 0x9726, 2);
    GUEST_CALL(JslBody(cpu, 0x9729, 0x81, PictureExpand));
    SetDp(cpu, 0x972d, 0x20, 0xeabb);
    SetDp(cpu, 0x9732, 0x22, 0x7e);
    SetDp(cpu, 0x9737, 0x24, 0x1000);
    SetDp(cpu, 0x973c, 0x26, 0x7f);
    GUEST_CALL(JslBody(cpu, 0x9741, 0x81, PictureToFourColors));
    /* Tiles and front layer: one set for the normal courses, one for the extra courses. */
    LdaImm(cpu, 0x9745, 0x94);
    LdxImm(cpu, 0x9748, 0x9ae4);
    LdyAbs(cpu, 0x974b, EXTRA_COURSES);
    if (!Beq(cpu, 0x974e)) {
        LdaImm(cpu, 0x9750, 0x93);
        LdxImm(cpu, 0x9753, 0xd1d5);
    }
    LdyImm(cpu, 0x9756, 0x800);
    JSL_AWAY(0x9759, 0x80ca9f);   /* GraphicsDecodeTo */
    GUEST_CALL(QueueUpload(cpu, 0x975d, 0x97e4));
    /* The second set of tiles in the same way. */
    LdaImm(cpu, 0x9764, 0x93);
    LdxImm(cpu, 0x9767, 0xde9f);
    LdyAbs(cpu, 0x976a, EXTRA_COURSES);
    if (!Beq(cpu, 0x976d)) {
        LdaImm(cpu, 0x976f, 0x93);
        LdxImm(cpu, 0x9772, 0xbd99);
    }
    JSL_AWAY(0x9775, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0x9779, 0x97ed));
    JSR_AWAY(0x9780, 0x839a48);   /* CourseMapPanelOpen */
    GUEST_CALL(JsrBody(cpu, 0x9783, CourseMapUploadsPrepare));
    /* Both layers of the map. */
    LdaImm(cpu, 0x9786, 0x90);
    LdxImm(cpu, 0x9789, 0xd59c);
    JSL_AWAY(0x978c, 0x80ca9c);   /* GraphicsDecode */
    LdaImm(cpu, 0x9790, 0x93);
    LdxImm(cpu, 0x9793, 0x8800);
    LdyImm(cpu, 0x9796, 0x5000);
    JSL_AWAY(0x9799, 0x80ca9f);   /* GraphicsDecodeTo */
    /* Put the open courses into the map, then show it. */
    JSR_AWAY(0x979d, 0x839b43);   /* CourseMapSceneryAll */
    GUEST_CALL(JsrBody(cpu, 0x97a0, CourseMapDrawAll));
    GUEST_CALL(JsrBody(cpu, 0x97a3, CourseMapSkyStart));
    /* Clear the state. B may leave at once: COURSE_MAP_LEAVE starts at 1. */
    StzAbs(cpu, 0x97a6, COURSE_MAP_TILES_AT);
    StzAbs(cpu, 0x97a9, COURSE_MAP_REQUEST_AT);
    StzAbs(cpu, 0x97ac, COURSE_MAP_BUSY);
    StzAbs(cpu, 0x97af, COURSE_MAP_CHOSEN);
    SetAbs(cpu, 0x97b2, COURSE_MAP_LEAVE, 1);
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
            GUEST_CALL(JslGuest(cpu, 0x9821, 0x80e4f2));   /* KdcHleTaskCreateWorld */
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
    StaDp(cpu, 0x9840, 0xb8);
    LdaAbs(cpu, 0x9842, SAVE_MEMBER);
    LdaWordTable(cpu, 0x9845, SAVE_FLAGS);
    AndDp(cpu, 0x984b, 0xb8);
    if (!Beq(cpu, 0x984d)) {
        Clc(cpu, 0x984f);
        return Rts(cpu, 0x9850);
    }
    /* Mark it, and correct the checksum of the save. */
    LdaLongX(cpu, 0x9851, SAVE_FLAGS);
    OraDp(cpu, 0x9855, 0xb8);
    StaLongX(cpu, 0x9857, SAVE_FLAGS);
    Phx(cpu, 0x985b);
    LdaAbs(cpu, 0x985c, SAVE_MEMBER);
    GUEST_CALL(JslBody(cpu, 0x985f, 0x81, SaveChecksum));
    Plx(cpu, 0x9863);
    StaLongX(cpu, 0x9864, SAVE_CHECKSUMS);
    /* Kirby flies in while the picture gets bright; then course 1 grows. */
    GUEST_CALL(CreateTask(cpu, 0x9868, TASK_COURSE_MAP_KIRBY));
    SetAbsY(cpu, 0x986f, TASK_CLONE_NUMBER, 2);
    SetAbs(cpu, 0x9875, 0x7f, 0x101);
    JSR_AWAY(0x987b, 0x83a66c);   /* CourseMapWait */
    JSL_AWAY(0x987e, 0x839bf2);   /* CourseMapCourseGrow */
    Sec(cpu, 0x9882);
    return Rts(cpu, 0x9883);
    }
}

/* $83:9884: If the last course has just opened, show how it appears and bring Kirby there:
 * carry set. Otherwise carry clear, with the last course standing on the map if it is open. */
static RecompReturn CourseMapLastOpened(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0x9884, NEW_MEDAL);
    AndImm(cpu, 0x9887, RESULT_LAST_OPENED);
    if (!Bne(cpu, 0x988a)) {
        /* Opened before: it just stands there. */
        LdaAbs(cpu, 0x988c, COURSE_MAP_FURTHEST);
        CmpImm(cpu, 0x988f, LAST_COURSE);
        if (!Bne(cpu, 0x9892)) {
            LdaImm(cpu, 0x9894, TASK_COURSE_MAP_LAST);
            GUEST_CALL(JslGuest(cpu, 0x9897, 0x80e4f2));   /* KdcHleTaskCreateWorld */
        }
        Clc(cpu, 0x989b);
        return Rts(cpu, 0x989c);
    }
    /* Kirby hops, watches, and jumps there. */
    GUEST_CALL(CreateTask(cpu, 0x989d, TASK_COURSE_MAP_KIRBY));
    SetAbsY(cpu, 0x98a4, TASK_CLONE_NUMBER, 3);
    SetAbs(cpu, 0x98aa, 0x7f, 0x101);
    JSR_AWAY(0x98b0, 0x83a66c);   /* CourseMapWait */
    /* The furthest course is now the last one. */
    GUEST_CALL(JslBody(cpu, 0x98b3, 0x81, SaveCourseLoad));
    GUEST_CALL(JsrBody(cpu, 0x98b7, CourseMapPanelDraw));
    Sec(cpu, 0x98ba);
    return Rts(cpu, 0x98bb);
    }
}

/* $83:98BC: The next course has just opened: Kirby jumps there, its scenery grows, and it
 * becomes the course shown. */
static RecompReturn CourseMapNextOpened(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0x98bc, 0x81, SaveCourseLoad));
    SetAbs(cpu, 0x98c0, 0x7f, 0x101);
    /* The journey task moves the map, Kirby's task starts it when he jumps. */
    GUEST_CALL(CreateTask(cpu, 0x98c6, TASK_COURSE_MAP_JOURNEY));
    SetAbsY(cpu, 0x98cd, TASK_CLONE_NUMBER, 0);
    Phy(cpu, 0x98d3);
    GUEST_CALL(CreateTask(cpu, 0x98d4, TASK_COURSE_MAP_KIRBY));
    SetAbsY(cpu, 0x98db, TASK_CLONE_NUMBER, 0);
    Pla(cpu, 0x98e1);
    StaAbsY(cpu, 0x98e2, TASK_WORD_A);
    /* Kirby's task clears the word when he has landed. */
    SetAbsY(cpu, 0x98e5, TASK_WORD_B, 1);
    do {
        Phy(cpu, 0x98eb);
        JSR_AWAY(0x98ec, 0x83a63d);   /* CourseMapFrame */
        Ply(cpu, 0x98ef);
        LdaAbsY(cpu, 0x98f0, TASK_WORD_B);
    } while (Bne(cpu, 0x98f3));
    /* The new course grows around him. */
    GUEST_CALL(PlaySound(cpu, 0x98f5, 0x4d));
    JSL_AWAY(0x98fc, 0x839bf2);   /* CourseMapCourseGrow */
    GUEST_CALL(JsrBody(cpu, 0x9900, CourseMapPanelDraw));
    return Rts(cpu, 0x9903);
    }
}

/* $83:9904: Nothing new: Kirby hops out and waits. */
static RecompReturn CourseMapArrive(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(CreateTask(cpu, 0x9904, TASK_COURSE_MAP_KIRBY));
    SetAbsY(cpu, 0x990b, TASK_CLONE_NUMBER, 1);
    SetAbs(cpu, 0x9911, 0x7f, 0x101);
    JSR_AWAY(0x9917, 0x83a66c);   /* CourseMapWait */
    JSR_AWAY(0x991a, 0x83a63d);   /* CourseMapFrame */
    JmpAbs(cpu, 0x991d);
    return CourseMapWait(cpu);
    }
}

/* $83:9920: The whole screen. Returns COURSE and COURSE_WORD, and COURSE_MAP_LEAVE = 0 to
 * play the course or 1 to go back to the menu. Reached by a jump from the course select
 * state ($83:D518). */
static RecompReturn CourseMapRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSR_AWAY(0x9920, 0x83967d);   /* CourseMapSetup */
    JSR_AWAY(0x9923, 0x839835);   /* CourseMapFirstVisit */
    if (!Bcs(cpu, 0x9926)) {
        /* A map seen before: medals, and what the last course brought. */
        GUEST_CALL(JsrBody(cpu, 0x9928, CourseMapMedalsShow));
        GUEST_CALL(JslBody(cpu, 0x992b, 0x81, SavedMedalsLoad));
        /* A medal flashes up beside the course that was played. */
        LdaAbs(cpu, 0x992f, NEW_MEDAL);
        AndImm(cpu, 0x9932, RESULT_MEDAL);
        if (!Beq(cpu, 0x9935)) {
            LdaImm(cpu, 0x9937, TASK_COURSE_MAP_NEW_MEDAL);
            GUEST_CALL(JslGuest(cpu, 0x993a, 0x80e4f2));   /* KdcHleTaskCreateWorld */
            LdaAbs(cpu, 0x993e, COURSE);
            StaAbsY(cpu, 0x9941, TASK_WORD_B);
        }
        /* The last course, the next course, or nothing. */
        JSR_AWAY(0x9944, 0x839884);   /* CourseMapLastOpened */
        if (!Bcs(cpu, 0x9947)) {
            LdaAbs(cpu, 0x9949, NEW_MEDAL);
            AndImm(cpu, 0x994c, RESULT_NEXT_OPENED);
            if (!Beq(cpu, 0x994f)) {
                JSR_AWAY(0x9951, 0x8398bc);   /* CourseMapNextOpened */
                Bra(cpu, 0x9954);
            } else {
                JSR_AWAY(0x9956, 0x839904);   /* CourseMapArrive */
            }
        }
    }
    /* The results have been shown. From here on the player chooses. */
    StzAbs(cpu, 0x9959, NEW_MEDAL);
    for (;;) {
        JSR_AWAY(0x995c, 0x83a63d);   /* CourseMapFrame */
        LdaAbs(cpu, 0x995f, 0x4f);
        Tay(cpu, 0x9962);
        AndImm(cpu, 0x9963, BUTTON_UP);
        if (!Beq(cpu, 0x9966)) {
            JmpAbs(cpu, 0x9968);
        } else {
            Tya(cpu, 0x996b);
            AndImm(cpu, 0x996c, BUTTON_DOWN);
            if (!Beq(cpu, 0x996f)) {
                JmpAbs(cpu, 0x9971);
                goto at_99ed;
            }
            LdaAbs(cpu, 0x9974, 0x5f);
            Tay(cpu, 0x9977);
            AndImm(cpu, 0x9978, BUTTON_B);
            if (!Beq(cpu, 0x997b)) {
                /* Back to the menu: energy and lives start afresh, abilities are lost. */
                SetAbs(cpu, 0x997d, PLAYER_ENERGY, 4);
                SetAbs(cpu, 0x9983, LIVES, 2);
                StzAbs(cpu, 0x9989, PLAYER_ABILITY);
                StzAbs(cpu, 0x998c, 0xda90);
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
                JSR_AWAY(0x999e, 0x83a66c);   /* CourseMapWait */
                LdaImm(cpu, 0x99a1, 0xa);
                JSR_AWAY(0x99a4, 0x83a661);   /* CourseMapFrames */
                StzAbs(cpu, 0x99a7, COURSE_MAP_LEAVE);
            }
            /* Fade out. */
            SetAbs(cpu, 0x99aa, 0x7f, 0xff01);
            LdaImm(cpu, 0x99b0, 0x10);
            JSR_AWAY(0x99b3, 0x83a661);   /* CourseMapFrames */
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
        JSR_AWAY(0x99e5, 0x83a66c);   /* CourseMapWait */
        IncAbs(cpu, 0x99e8, COURSE_MAP_COURSE);
        Bra(cpu, 0x99eb);
        goto at_9a08;
    at_99ed:
        /* Down: not below the first course. */
        LdaAbs(cpu, 0x99ed, COURSE_MAP_COURSE);
        if (!Bne(cpu, 0x99f0)) {
            JmpAbs(cpu, 0x99f2);
            continue;
        }
        GUEST_CALL(CreateTask(cpu, 0x99f5, TASK_COURSE_MAP_JOURNEY));
        SetAbsY(cpu, 0x99fc, TASK_CLONE_NUMBER, 2);
        JSR_AWAY(0x9a02, 0x83a66c);   /* CourseMapWait */
        DecAbs(cpu, 0x9a05, COURSE_MAP_COURSE);
    at_9a08:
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
    LdxImm(cpu, 0x9a4b, 0xe0b8);
    LdyImm(cpu, 0x9a4e, 0xdadc);
    JSL_AWAY(0x9a51, 0x809f18);   /* KdcHleCourseStreamDecode */
    GUEST_CALL(QueueUpload(cpu, 0x9a55, 0x9b31));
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
                LdaLongX(cpu, 0x9a79, 0x94f07c);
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
        goto at_9af7;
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
            LdaLongX(cpu, 0x9aac, 0x94f07c);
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
    LdaWordTable(cpu, 0x9acb, 0x94f348);
    StaAbs(cpu, 0x9ad1, 0xe0c2);
    LdaLongX(cpu, 0x9ad4, 0x94f34a);
    StaAbs(cpu, 0x9ad8, 0xe0c4);
    LdaLongX(cpu, 0x9adb, 0x94f368);
    StaAbs(cpu, 0x9adf, 0xe102);
    LdaLongX(cpu, 0x9ae2, 0x94f36a);
    StaAbs(cpu, 0x9ae6, 0xe104);
    LdaLongX(cpu, 0x9ae9, 0x94f388);
    StaAbs(cpu, 0x9aed, 0xe142);
    LdaLongX(cpu, 0x9af0, 0x94f38a);
    StaAbs(cpu, 0x9af4, 0xe144);
at_9af7:
    /* The lives in two digits. */
    LdaAbs(cpu, 0x9af7, LIVES);
    GUEST_CALL(JslBody(cpu, 0x9afa, 0x83, NumberToDigits));
    LdaDp(cpu, 0x9afe, 0x44);
    LdyImm(cpu, 0x9b00, 0x5f4);
    GUEST_CALL(JsrBody(cpu, 0x9b03, CourseMapDigitDraw));
    LdaDp(cpu, 0x9b06, 0x43);
    LdyImm(cpu, 0x9b08, 0x5f2);
    GUEST_CALL(JsrBody(cpu, 0x9b0b, CourseMapDigitDraw));
    GUEST_CALL(QueueUpload(cpu, 0x9b0e, 0x9b3a));
    return Rts(cpu, 0x9b15);
}

/* $83:9B16: A = digit, Y = place in SCREEN_TILES. Draw a digit three tiles high. */
static RecompReturn CourseMapDigitDraw(CpuState *cpu) {
    AndImm(cpu, 0x9b16, 0xff);
    LdaWordTable(cpu, 0x9b19, 0x94f496);
    StaAbsY(cpu, 0x9b1f, SCREEN_TILES);
    LdaLongX(cpu, 0x9b22, 0x94f4aa);
    StaAbsY(cpu, 0x9b26, 0xdb1c);
    LdaLongX(cpu, 0x9b29, 0x94f4be);
    StaAbsY(cpu, 0x9b2d, 0xdb5c);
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
        StaDp(cpu, 0x9b53, 0xb8);
        LdaAbs(cpu, 0x9b55, SAVE_MEMBER);
        LdaWordTable(cpu, 0x9b58, SAVE_FLAGS);
        AndDp(cpu, 0x9b5e, 0xb8);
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
        StaDp(cpu, 0x9b70, 0x50);
        SetDp(cpu, 0x9b72, 0x52, 0x83);
        JSR_AWAY(0x9b77, 0x839e30);   /* CourseMapSceneryRun */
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
    StaDp(cpu, 0x9bfd, 0xbc);
    SetDp(cpu, 0x9bff, 0xbe, 0x83);
    LdyImm(cpu, 0x9c04, 0);
    for (;;) {
        /* Three words per puff: X, Y and timing. */
        LdaDpLong(cpu, 0x9c07, 0xbc);
        IncDp(cpu, 0x9c09, 0xbc);
        IncDp(cpu, 0x9c0b, 0xbc);
        CmpImm(cpu, 0x9c0d, LIST_END);
        if (Beq(cpu, 0x9c10)) break;
        Tax(cpu, 0x9c12);
        LdaDpLong(cpu, 0x9c13, 0xbc);
        IncDp(cpu, 0x9c15, 0xbc);
        IncDp(cpu, 0x9c17, 0xbc);
        Tay(cpu, 0x9c19);
        LdaImm(cpu, 0x9c1a, TASK_COURSE_MAP_PUFF);
        GUEST_CALL(JslGuest(cpu, 0x9c1d, 0x80e526));   /* KdcHleTaskCreateScreen */
        LdaDpLong(cpu, 0x9c21, 0xbc);
        IncDp(cpu, 0x9c23, 0xbc);
        IncDp(cpu, 0x9c25, 0xbc);
        StaAbsY(cpu, 0x9c27, TASK_WORD_B);
        Bra(cpu, 0x9c2a);
    }
    /* The growing scenery itself. */
    LdaAbs(cpu, 0x9c2c, COURSE_MAP_COURSE_WORD);
    StaAbs(cpu, 0x9c2f, COURSE_MAP_SCENERY);
    Tax(cpu, 0x9c32);
    LdaLongX(cpu, 0x9c33, COURSE_MAP_SCENERY_GROWTH);
    StaDp(cpu, 0x9c37, 0x50);
    SetDp(cpu, 0x9c39, 0x52, 0x83);
    JSR_AWAY(0x9c3e, 0x839e30);   /* CourseMapSceneryRun */
    return Rtl(cpu, 0x9c41);
    }
}

/* $83:9E30: $50 = list of steps in bank $83, COURSE_MAP_SCENERY = word offset of the course.
 * The list starts with column, row, width and height in tiles; then follow pairs of a
 * picture at $7F:A000 (0 clears the block) and a number of frames. A picture or a time of
 * $0FFF, or a time of zero, ends it. */
static RecompReturn CourseMapSceneryRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetDp(cpu, 0x9e30, 0x4c, 8);
    JSR_AWAY(0x9e35, 0x83a22f);   /* CourseMapSceneryDecode */
    LdyImm(cpu, 0x9e38, 0);
    /* The block that the pictures cover. */
    LdaDpLongY(cpu, 0x9e3b, 0x50);
    StaDp(cpu, 0x9e3d, 0x5a);
    Iny(cpu, 0x9e3f);
    Iny(cpu, 0x9e40);
    LdaDpLongY(cpu, 0x9e41, 0x50);
    StaDp(cpu, 0x9e43, 0x5c);
    Iny(cpu, 0x9e45);
    Iny(cpu, 0x9e46);
    LdaDpLongY(cpu, 0x9e47, 0x50);
    StaDp(cpu, 0x9e49, 0x54);
    Iny(cpu, 0x9e4b);
    Iny(cpu, 0x9e4c);
    LdaDpLongY(cpu, 0x9e4d, 0x50);
    StaDp(cpu, 0x9e4f, 0x56);
    for (;;) {
        LdyDp(cpu, 0x9e51, 0x4c);
        /* One step: clear the block, or put a picture there. */
        LdaDpLongY(cpu, 0x9e53, 0x50);
        if (!Bne(cpu, 0x9e55)) {
            GUEST_CALL(JsrBody(cpu, 0x9e57, CourseMapBlockClear));
            Bra(cpu, 0x9e5a);
        } else {
            CmpImm(cpu, 0x9e5c, SCENERY_END);
            if (!Bne(cpu, 0x9e5f)) {
                JmpAbs(cpu, 0x9e61);
                break;
            }
            StaDp(cpu, 0x9e64, 0x1a);
            SetDp(cpu, 0x9e66, 0x1c, 0x7f);
            GUEST_CALL(JsrBody(cpu, 0x9e6b, CourseMapBlockCopy));
        }
        /* Send the changed part to video memory and wait. */
        IncDp(cpu, 0x9e6e, 0x4c);
        IncDp(cpu, 0x9e70, 0x4c);
        LdxAbs(cpu, 0x9e72, COURSE_MAP_SCENERY);
        LdaLongX(cpu, 0x9e75, COURSE_MAP_SCENERY_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0x9e79, 0x808696));   /* KdcHleUploadListQueue */
        LdyDp(cpu, 0x9e7d, 0x4c);
        LdaDpLongY(cpu, 0x9e7f, 0x50);
        if (Beq(cpu, 0x9e81)) break;
        CmpImm(cpu, 0x9e83, SCENERY_END);
        if (Beq(cpu, 0x9e86)) break;
        JSR_AWAY(0x9e88, 0x83a661);   /* CourseMapFrames */
        IncDp(cpu, 0x9e8b, 0x4c);
        IncDp(cpu, 0x9e8d, 0x4c);
        JmpAbs(cpu, 0x9e8f);
    }
    return Rts(cpu, 0x9e92);
    }
}

/* $83:9EA5: $1A = tiles, $5A,$5C = column and row, $54,$56 = width and height. Copy a block
 * of tiles to the front layer of the map. */
static RecompReturn CourseMapBlockCopy(CpuState *cpu) {
    SetDp(cpu, 0x9ea5, 0x14, 0x7f);
    LdyImm(cpu, 0x9eaa, 0);
    LdaDp(cpu, 0x9ead, 0x5c);
    StaDp(cpu, 0x9eaf, 0x02);
    LdaDp(cpu, 0x9eb1, 0x56);
    StaDp(cpu, 0x9eb3, 0x58);
    /* $34 = $5000 picks the front layer. */
    SetDp(cpu, 0x9eb5, 0x34, 0x5000);
    do {
        LdaDp(cpu, 0x9eba, 0x5a);
        StaDp(cpu, 0x9ebc, 0x00);
        /* No page yet, so that the address is worked out. */
        SetDp(cpu, 0x9ebe, 0x04, 0xffff);
        LdxDp(cpu, 0x9ec3, 0x54);
        do {
            Phx(cpu, 0x9ec5);
            Phy(cpu, 0x9ec6);
            LdaImm(cpu, 0x9ec7, 0);
            GUEST_CALL(JsrBody(cpu, 0x9eca, CourseMapPageCheck));
            Ply(cpu, 0x9ecd);
            Plx(cpu, 0x9ece);
            LdaDpLongY(cpu, 0x9ecf, 0x1a);
            StaDpLong(cpu, 0x9ed1, 0x12);
            Iny(cpu, 0x9ed3);
            Iny(cpu, 0x9ed4);
            IncDp(cpu, 0x9ed5, 0x00);
            IncDp(cpu, 0x9ed7, 0x12);
            IncDp(cpu, 0x9ed9, 0x12);
            Dex(cpu, 0x9edb);
        } while (Bne(cpu, 0x9edc));
        IncDp(cpu, 0x9ede, 0x02);
        DecDp(cpu, 0x9ee0, 0x58);
    } while (Bne(cpu, 0x9ee2));
    return Rts(cpu, 0x9ee4);
}

/* $83:9EE5: $5A,$5C = column and row, $54,$56 = width and height. Clear a block of the front
 * layer of the map. */
static RecompReturn CourseMapBlockClear(CpuState *cpu) {
    SetDp(cpu, 0x9ee5, 0x14, 0x7f);
    LdaDp(cpu, 0x9eea, 0x5c);
    StaDp(cpu, 0x9eec, 0x02);
    LdaDp(cpu, 0x9eee, 0x56);
    StaDp(cpu, 0x9ef0, 0x58);
    /* The front layer. */
    SetDp(cpu, 0x9ef2, 0x34, 0x5000);
    do {
        LdaDp(cpu, 0x9ef7, 0x5a);
        StaDp(cpu, 0x9ef9, 0x00);
        SetDp(cpu, 0x9efb, 0x04, 0xffff);
        LdxDp(cpu, 0x9f00, 0x54);
        do {
            Phx(cpu, 0x9f02);
            LdaImm(cpu, 0x9f03, 0);
            GUEST_CALL(JsrBody(cpu, 0x9f06, CourseMapPageCheck));
            Plx(cpu, 0x9f09);
            LdaImm(cpu, 0x9f0a, 0);
            StaDpLong(cpu, 0x9f0d, 0x12);
            IncDp(cpu, 0x9f0f, 0x00);
            IncDp(cpu, 0x9f11, 0x12);
            IncDp(cpu, 0x9f13, 0x12);
            Dex(cpu, 0x9f15);
        } while (Bne(cpu, 0x9f16));
        IncDp(cpu, 0x9f18, 0x02);
        DecDp(cpu, 0x9f1a, 0x58);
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
    LdyImm(cpu, 0xa23c, 0xa000);
    JSL_AWAY(0xa23f, 0x80ca9f);   /* GraphicsDecodeTo */
    return Rts(cpu, 0xa243);
    }
}

/* $83:A268: Copy the 32 rows around the screen, both layers, to video memory. */
static RecompReturn CourseMapDrawAll(CpuState *cpu) {
    SetDp(cpu, 0xa268, 0x62, 0x20);
    /* Start one pixel early to the left, as rows do when scrolling. */
    LdxAbs(cpu, 0xa26d, BG_SCROLL_X);
    if (!Beq(cpu, 0xa270)) Dex(cpu, 0xa272);
    LdaAbs(cpu, 0xa273, BG_SCROLL_Y);
    GUEST_CALL(JsrBody(cpu, 0xa276, CourseMapTileFind));
    for (;;) {
        /* The back layer's half, overwritten by the next two calls. */
        GUEST_CALL(JsrBody(cpu, 0xa279, CourseMapRowBeginBack));
        GUEST_CALL(JsrBody(cpu, 0xa27c, CourseMapRowTarget));
        GUEST_CALL(JsrBody(cpu, 0xa27f, CourseMapRowBegin));
        GUEST_CALL(JsrBody(cpu, 0xa282, CourseMapRowTarget));
        /* One row: two requests per layer. */
        GUEST_CALL(JsrBody(cpu, 0xa285, CourseMapRowCopy));
        GUEST_CALL(QueueUpload(cpu, 0xa288, 0x39ea));
        LdaImm(cpu, 0xa28f, 0x39ea);
        AddImm(cpu, 0xa292, 0x10);
        GUEST_CALL(JslGuest(cpu, 0xa296, 0x808696));   /* KdcHleUploadListQueue */
        GUEST_CALL(QueueUpload(cpu, 0xa29a, 0x3aea));
        LdaImm(cpu, 0xa2a1, 0x3aea);
        AddImm(cpu, 0xa2a4, 0x10);
        GUEST_CALL(JslGuest(cpu, 0xa2a8, 0x808696));   /* KdcHleUploadListQueue */
        LdaAbs(cpu, 0xa2ac, COURSE_MAP_FIRST_COLUMN);
        StaDp(cpu, 0xa2af, 0x00);
        IncDp(cpu, 0xa2b1, 0x02);
        DecDp(cpu, 0xa2b3, 0x62);
        LdaDp(cpu, 0xa2b5, 0x62);
        if (Beq(cpu, 0xa2b7)) break;
        JmpAbs(cpu, 0xa2b9);
    }
    return Rts(cpu, 0xa2bc);
}

/* $83:A2BD: X, A = place in the map in pixels. $00 = column, $02 = row; also kept for the
 * next row. */
static RecompReturn CourseMapTileFind(CpuState *cpu) {
    LsrA(cpu, 0xa2bd);
    LsrA(cpu, 0xa2be);
    LsrA(cpu, 0xa2bf);
    StaDp(cpu, 0xa2c0, 0x02);
    StaAbs(cpu, 0xa2c2, COURSE_MAP_FIRST_ROW);
    Txa(cpu, 0xa2c5);
    LsrA(cpu, 0xa2c6);
    LsrA(cpu, 0xa2c7);
    LsrA(cpu, 0xa2c8);
    StaDp(cpu, 0xa2c9, 0x00);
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
            GUEST_CALL(QueueUpload(cpu, 0xa309, 0x39da));
            GUEST_CALL(QueueUpload(cpu, 0xa310, 0x3ada));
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
        GUEST_CALL(QueueUpload(cpu, 0xa337, 0x39da));
        GUEST_CALL(QueueUpload(cpu, 0xa33e, 0x3ada));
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
            GUEST_CALL(QueueUpload(cpu, 0xa383, 0x39ea));
            LdaImm(cpu, 0xa38a, 0x39ea);
            AddImm(cpu, 0xa38d, 0x10);
            GUEST_CALL(JslGuest(cpu, 0xa391, 0x808696));   /* KdcHleUploadListQueue */
            GUEST_CALL(QueueUpload(cpu, 0xa395, 0x3aea));
            LdaImm(cpu, 0xa39c, 0x3aea);
            AddImm(cpu, 0xa39f, 0x10);
            GUEST_CALL(JslGuest(cpu, 0xa3a3, 0x808696));   /* KdcHleUploadListQueue */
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
        GUEST_CALL(QueueUpload(cpu, 0xa3c6, 0x39ea));
        LdaImm(cpu, 0xa3cd, 0x39ea);
        AddImm(cpu, 0xa3d0, 0x10);
        GUEST_CALL(JslGuest(cpu, 0xa3d4, 0x808696));   /* KdcHleUploadListQueue */
        GUEST_CALL(QueueUpload(cpu, 0xa3d8, 0x3aea));
        LdaImm(cpu, 0xa3df, 0x3aea);
        AddImm(cpu, 0xa3e2, 0x10);
        GUEST_CALL(JslGuest(cpu, 0xa3e6, 0x808696));   /* KdcHleUploadListQueue */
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
    LdxImm(cpu, 0xa3fc, 0x10);
    LdyImm(cpu, 0xa3ff, 0x3a5a);
    GUEST_CALL(JsrBody(cpu, 0xa402, CourseMapUploadWrite));
    LdaImm(cpu, 0xa405, 0x10);
    AddImm(cpu, 0xa408, 0x10);
    Tax(cpu, 0xa40c);
    LdaImm(cpu, 0xa40d, 0x3a5a);
    AddImm(cpu, 0xa410, 0x40);
    Tay(cpu, 0xa414);
    LdaImm(cpu, 0xa415, 0);
    GUEST_CALL(JsrBody(cpu, 0xa418, CourseMapUploadWrite));
    /* A row of the second layer. */
    LdaImm(cpu, 0xa41b, 0);
    LdxImm(cpu, 0xa41e, 0x110);
    LdyImm(cpu, 0xa421, 0x3b5a);
    GUEST_CALL(JsrBody(cpu, 0xa424, CourseMapUploadWrite));
    LdaImm(cpu, 0xa427, 0x110);
    AddImm(cpu, 0xa42a, 0x10);
    Tax(cpu, 0xa42e);
    LdaImm(cpu, 0xa42f, 0x3b5a);
    AddImm(cpu, 0xa432, 0x40);
    Tay(cpu, 0xa436);
    LdaImm(cpu, 0xa437, 0);
    GUEST_CALL(JsrBody(cpu, 0xa43a, CourseMapUploadWrite));
    /* A column of each layer; kind $1B steps down in video memory. */
    LdaImm(cpu, 0xa43d, 0x1b);
    LdxImm(cpu, 0xa440, 0);
    LdyImm(cpu, 0xa443, 0x3a1a);
    GUEST_CALL(JsrBody(cpu, 0xa446, CourseMapUploadWrite));
    LdaImm(cpu, 0xa449, 0x1b);
    LdxImm(cpu, 0xa44c, 0x100);
    LdyImm(cpu, 0xa44f, 0x3b1a);
    GUEST_CALL(JsrBody(cpu, 0xa452, CourseMapUploadWrite));
    return Rts(cpu, 0xa455);
}

/* $83:A456: Set up the copy of a column: 32 tiles. */
static RecompReturn CourseMapColumnBegin(CpuState *cpu) {
    SetDp(cpu, 0xa456, 0x60, 0x20);
    SetDp(cpu, 0xa45b, 0x36, 0x5000);
    SetAbs(cpu, 0xa460, COURSE_MAP_REQUEST_AT, 0);
    SetAbs(cpu, 0xa466, COURSE_MAP_TILES_AT, 0x40);
    StzDp(cpu, 0xa46c, 0x34);
    return Rts(cpu, 0xa46e);
}

/* $83:A46F: Set up the copy of a second column of tiles, at the other half of the requests.
 * Nothing is known to call it. */
static RecompReturn CourseMapColumnSecondBegin(CpuState *cpu) {
    SetDp(cpu, 0xa46f, 0x36, 0x5800);
    SetAbs(cpu, 0xa474, COURSE_MAP_REQUEST_AT, 0x100);
    SetAbs(cpu, 0xa47a, COURSE_MAP_TILES_AT, 0x140);
    return Rts(cpu, 0xa480);
}

/* $83:A481: Set up the copy of a row: 34 tiles, one more than fit on the screen. */
static RecompReturn CourseMapRowBegin(CpuState *cpu) {
    SetDp(cpu, 0xa481, 0x60, 0x22);
    SetDp(cpu, 0xa486, 0x36, 0x5000);
    SetAbs(cpu, 0xa48b, COURSE_MAP_REQUEST_AT, 0x10);
    SetAbs(cpu, 0xa491, COURSE_MAP_TILES_AT, 0x80);
    StzDp(cpu, 0xa497, 0x34);
    return Rts(cpu, 0xa499);
}

/* $83:A49A: Aim at the request for a row of the back layer. The only caller sets up the
 * front layer after it, which fills in both, so this has no lasting effect. */
static RecompReturn CourseMapRowBeginBack(CpuState *cpu) {
    SetDp(cpu, 0xa49a, 0x36, 0x5800);
    SetAbs(cpu, 0xa49f, COURSE_MAP_REQUEST_AT, 0x110);
    SetAbs(cpu, 0xa4a5, COURSE_MAP_TILES_AT, 0x180);
    return Rts(cpu, 0xa4ab);
}

/* $83:A4AC: $00 = column. Write its address in video memory into the requests of both
 * layers. */
static RecompReturn CourseMapColumnTarget(CpuState *cpu) {
    LdyDp(cpu, 0xa4ac, 0x36);
    LdxAbs(cpu, 0xa4ae, COURSE_MAP_REQUEST_AT);
    /* Every second page of 32 columns is $400 words further. */
    LdaDp(cpu, 0xa4b1, 0x00);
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
    AddDp(cpu, 0xa4c3, 0x00);
    AndImm(cpu, 0xa4c6, 0xff1f);
    StaAbsX(cpu, 0xa4c9, COURSE_MAP_REQUEST_TARGET);
    /* The other layer: $800 words further, its request $100 bytes further. */
    AddImm(cpu, 0xa4cc, 0x800);
    Tay(cpu, 0xa4d0);
    Txa(cpu, 0xa4d1);
    AddImm(cpu, 0xa4d2, 0x100);
    Tax(cpu, 0xa4d6);
    Tya(cpu, 0xa4d7);
    StaAbsX(cpu, 0xa4d8, COURSE_MAP_REQUEST_TARGET);
    return Rts(cpu, 0xa4db);
}

/* $83:A4DC: $00,$02 = first tile, $60 = number of tiles. Copy a column of both layers from
 * the map to the upload buffer, in the order of video memory. */
static RecompReturn CourseMapColumnCopy(CpuState *cpu) {
    SetDp(cpu, 0xa4dc, 0x14, 0x7f);
    StaDp(cpu, 0xa4e1, 0x18);
    SetDp(cpu, 0xa4e3, 0x04, 0xffff);
    do {
        LdaImm(cpu, 0xa4e8, 1);
        GUEST_CALL(JsrBody(cpu, 0xa4eb, CourseMapPageCheck));
        /* Rows wrap around after 32, as in video memory. */
        LdaDp(cpu, 0xa4ee, 0x02);
        AndImm(cpu, 0xa4f0, 0x1f);
        AslA(cpu, 0xa4f3);
        AddAbs(cpu, 0xa4f4, COURSE_MAP_TILES_AT);
        Tax(cpu, 0xa4f8);
        LdaDpLong(cpu, 0xa4f9, 0x12);
        StaAbsX(cpu, 0xa4fb, POINT_SCREEN_X);
        /* The same tile of the other layer. */
        LdaDp(cpu, 0xa4fe, 0x12);
        AddImm(cpu, 0xa500, 0x5000);
        StaDp(cpu, 0xa504, 0x16);
        Txa(cpu, 0xa506);
        AddImm(cpu, 0xa507, 0x100);
        Tax(cpu, 0xa50b);
        LdaDpLong(cpu, 0xa50c, 0x16);
        StaAbsX(cpu, 0xa50e, POINT_SCREEN_X);
        IncDp(cpu, 0xa511, 0x02);
        LdaDp(cpu, 0xa513, 0x12);
        AddImm(cpu, 0xa515, 0x40);
        StaDp(cpu, 0xa519, 0x12);
        DecDp(cpu, 0xa51b, 0x60);
    } while (Bne(cpu, 0xa51d));
    return Rts(cpu, 0xa51f);
}

/* $83:A520: $02 = row. Write its address in video memory into the requests: two halves, two
 * layers. */
static RecompReturn CourseMapRowTarget(CpuState *cpu) {
    LdxAbs(cpu, 0xa520, COURSE_MAP_REQUEST_AT);
    LdaDp(cpu, 0xa523, 0x02);
    AndImm(cpu, 0xa525, 0x1f);
    Xba(cpu, 0xa528);
    LsrA(cpu, 0xa529);
    LsrA(cpu, 0xa52a);
    LsrA(cpu, 0xa52b);
    AddDp(cpu, 0xa52c, 0x36);
    StaAbsX(cpu, 0xa52f, COURSE_MAP_REQUEST_TARGET);
    /* The other layer, then the right half of both. */
    AddImm(cpu, 0xa532, 0x800);
    Tay(cpu, 0xa536);
    Txa(cpu, 0xa537);
    AddImm(cpu, 0xa538, 0x100);
    Tax(cpu, 0xa53c);
    Tya(cpu, 0xa53d);
    StaAbsX(cpu, 0xa53e, COURSE_MAP_REQUEST_TARGET);
    LdaAbs(cpu, 0xa541, COURSE_MAP_REQUEST_AT);
    Tay(cpu, 0xa544);
    AddImm(cpu, 0xa545, 0x10);
    Tax(cpu, 0xa549);
    LdaAbsY(cpu, 0xa54a, COURSE_MAP_REQUEST_TARGET);
    AddImm(cpu, 0xa54d, 0x400);
    StaAbsX(cpu, 0xa551, COURSE_MAP_REQUEST_TARGET);
    AddImm(cpu, 0xa554, 0x800);
    Tay(cpu, 0xa558);
    Txa(cpu, 0xa559);
    AddImm(cpu, 0xa55a, 0x100);
    Tax(cpu, 0xa55e);
    Tya(cpu, 0xa55f);
    StaAbsX(cpu, 0xa560, COURSE_MAP_REQUEST_TARGET);
    return Rts(cpu, 0xa563);
}

/* $83:A564: $00,$02 = first tile, $60 = number of tiles. Copy a row of both layers from the
 * map to the upload buffer, in the order of video memory. */
static RecompReturn CourseMapRowCopy(CpuState *cpu) {
    SetDp(cpu, 0xa564, 0x14, 0x7f);
    StaDp(cpu, 0xa569, 0x18);
    SetDp(cpu, 0xa56b, 0x04, 0xffff);
    do {
        LdaImm(cpu, 0xa570, 0);
        GUEST_CALL(JsrBody(cpu, 0xa573, CourseMapPageCheck));
        /* Columns wrap around after 64, as in video memory. */
        LdaDp(cpu, 0xa576, 0x00);
        AndImm(cpu, 0xa578, 0x3f);
        AslA(cpu, 0xa57b);
        AddAbs(cpu, 0xa57c, COURSE_MAP_TILES_AT);
        Tax(cpu, 0xa580);
        LdaDpLong(cpu, 0xa581, 0x12);
        StaAbsX(cpu, 0xa583, POINT_SCREEN_X);
        /* The same tile of the other layer. */
        LdaDp(cpu, 0xa586, 0x12);
        AddImm(cpu, 0xa588, 0x5000);
        StaDp(cpu, 0xa58c, 0x16);
        Txa(cpu, 0xa58e);
        AddImm(cpu, 0xa58f, 0x100);
        Tax(cpu, 0xa593);
        LdaDpLong(cpu, 0xa594, 0x16);
        StaAbsX(cpu, 0xa596, POINT_SCREEN_X);
        IncDp(cpu, 0xa599, 0x00);
        IncDp(cpu, 0xa59b, 0x12);
        IncDp(cpu, 0xa59d, 0x12);
        DecDp(cpu, 0xa59f, 0x60);
    } while (Bne(cpu, 0xa5a1));
    return Rts(cpu, 0xa5a3);
}

/* $83:A5A4: $00,$02 = column and row, $34 = layer. $12 = address of the tile in bank $7F.
 * The map is made of pages of 32 by 32 tiles, three pages to a row. */
static RecompReturn CourseMapTileAddress(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa5a4, CourseMapTileSplit));
    /* Three pages of $800 bytes to a row of pages. */
    LdaImm(cpu, 0xa5a7, 0);
    LdxDp(cpu, 0xa5aa, 0x08);
    if (!Beq(cpu, 0xa5ac)) {
        LdaImm(cpu, 0xa5ae, 0x1800);
        for (;;) {
            Dex(cpu, 0xa5b1);
            if (Beq(cpu, 0xa5b2)) break;
            AslA(cpu, 0xa5b4);
            Bra(cpu, 0xa5b5);
        }
    }
    StaDp(cpu, 0xa5b7, 0x0e);
    LdaDp(cpu, 0xa5b9, 0x06);
    Xba(cpu, 0xa5bb);
    AslA(cpu, 0xa5bc);
    AslA(cpu, 0xa5bd);
    AslA(cpu, 0xa5be);
    AddDp(cpu, 0xa5bf, 0x0e);
    StaDp(cpu, 0xa5c2, 0x0e);
    /* In the page: 64 bytes to a row of tiles. */
    LdaDp(cpu, 0xa5c4, 0x0a);
    AslA(cpu, 0xa5c6);
    StaDp(cpu, 0xa5c7, 0x12);
    LdaDp(cpu, 0xa5c9, 0x0c);
    Xba(cpu, 0xa5cb);
    OraImm(cpu, 0xa5cc, 0x40);
    StaLong(cpu, 0xa5cf, WRMPYA);
    LdaDp(cpu, 0xa5d3, 0x12);
    AddLong(cpu, 0xa5d5, RDMPYL);
    AddDp(cpu, 0xa5da, 0x0e);
    AddDp(cpu, 0xa5dd, 0x34);
    StaDp(cpu, 0xa5e0, 0x12);
    return Rts(cpu, 0xa5e2);
}

/* $83:A5E3: A = kind of upload, X = place of the request in the buffer, Y = tiles in bank
 * $7E. Write a request for 64 bytes and the end mark. */
static RecompReturn CourseMapUploadWrite(CpuState *cpu) {
    StaAbsX(cpu, 0xa5e3, POINT_SCREEN_X);
    SetAbsX(cpu, 0xa5e6, 0x39db, 0x40);
    Tya(cpu, 0xa5ec);
    StaAbsX(cpu, 0xa5ed, 0x39dd);
    SetAbsX(cpu, 0xa5f0, 0x39df, 0x7e);
    SetAbsX(cpu, 0xa5f6, 0x39e2, 0xff);
    return Rts(cpu, 0xa5fc);
}

/* $83:A5FD: $00,$02 = column and row. $06,$08 = page; $0A,$0C = column and row in the page. */
static RecompReturn CourseMapTileSplit(CpuState *cpu) {
    LdaDp(cpu, 0xa5fd, 0x00);
    for (unsigned i = 0; i < 5; ++i)
        LsrA(cpu, (uint16_t)(0xa5ff + i));
    StaDp(cpu, 0xa604, 0x06);
    Xba(cpu, 0xa606);
    LsrA(cpu, 0xa607);
    LsrA(cpu, 0xa608);
    LsrA(cpu, 0xa609);
    StaDp(cpu, 0xa60a, 0x0a);
    /* What is left inside the page. */
    LdaDp(cpu, 0xa60c, 0x00);
    SubDp(cpu, 0xa60e, 0x0a);
    StaDp(cpu, 0xa611, 0x0a);
    LdaDp(cpu, 0xa613, 0x02);
    for (unsigned i = 0; i < 5; ++i)
        LsrA(cpu, (uint16_t)(0xa615 + i));
    StaDp(cpu, 0xa61a, 0x08);
    Xba(cpu, 0xa61c);
    LsrA(cpu, 0xa61d);
    LsrA(cpu, 0xa61e);
    LsrA(cpu, 0xa61f);
    StaDp(cpu, 0xa620, 0x0c);
    LdaDp(cpu, 0xa622, 0x02);
    SubDp(cpu, 0xa624, 0x0c);
    StaDp(cpu, 0xa627, 0x0c);
    return Rts(cpu, 0xa629);
}

/* $83:A62A: A = 0 along a row, 1 along a column. Work the address in $12 out again if the
 * tile is on another page than the last one ($04). */
static RecompReturn CourseMapPageCheck(CpuState *cpu) {
    AslA(cpu, 0xa62a);
    Tax(cpu, 0xa62b);
    LdaDpX(cpu, 0xa62c, 0x00);
    for (unsigned i = 0; i < 5; ++i)
        LsrA(cpu, (uint16_t)(0xa62e + i));
    CmpDp(cpu, 0xa633, 0x04);
    if (!Beq(cpu, 0xa635)) {
        StaDp(cpu, 0xa637, 0x04);
        GUEST_CALL(JsrBody(cpu, 0xa639, CourseMapTileAddress));
    }
    return Rts(cpu, 0xa63c);
}

/* $83:A63D: One frame: scroll to the goal, draw what comes into sight, run the tasks, move
 * the sky. */
static RecompReturn CourseMapFrame(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The callback for the blank, then scroll. */
    SetAbs(cpu, 0xa63d, 0x20, 0xf92f);
    LdaAbs(cpu, 0xa643, COURSE_MAP_GOAL_X);
    StaAbs(cpu, 0xa646, BG_SCROLL_X);
    StaAbs(cpu, 0xa649, 0x8a);
    LdaAbs(cpu, 0xa64c, COURSE_MAP_GOAL_Y);
    StaAbs(cpu, 0xa64f, BG_SCROLL_Y);
    StaAbs(cpu, 0xa652, 0x8c);
    GUEST_CALL(JslBody(cpu, 0xa655, 0x83, CourseMapScrollDraw));
    JSL_AWAY(0xa659, 0x808f5b);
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
        JSR_AWAY(0xa664, 0x83a63d);   /* CourseMapFrame */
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
        JSR_AWAY(0xa66f, 0x83a63d);   /* CourseMapFrame */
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
    LdxImm(cpu, 0xa67c, 0xa75c);
    LdyImm(cpu, 0xa67f, 0x120f);
    /* 224 entries of one line each. */
    Mvn(cpu, 0xa682, 0x83, 0x00);
    Plb(cpu, 0xa685);
    /* From line 175 on the panel: 72 lines without scroll. */
    LdyImm(cpu, 0xa686, 0x20d);
    LdaLong(cpu, 0xa689, 0x83aa01);
    StaAbsY(cpu, 0xa68d, SKY_SCROLL_TABLE);
    LdaLong(cpu, 0xa690, 0x83aa03);
    StaAbsY(cpu, 0xa694, 0x1211);
    SetAbs(cpu, 0xa697, COURSE_MAP_PANEL, 1);
    LdaImm(cpu, 0xa69d, 3);
    LdxImm(cpu, 0xa6a0, 0xa757);
    GUEST_CALL(JslGuest(cpu, 0xa6a3, 0x808799));   /* KdcHleHdmaChannelStageLong */
    GUEST_CALL(JslGuest(cpu, 0xa6a7, 0x8083fc));   /* KdcHleHdmaChannelCommitLong */
    LdaImm(cpu, 0xa6ab, 5);
    LdxImm(cpu, 0xa6ae, 0xa745);
    GUEST_CALL(JslGuest(cpu, 0xa6b1, 0x808799));   /* KdcHleHdmaChannelStageLong */
    return Rts(cpu, 0xa6b5);
}

/* $83:A6B6: The same table and the vertical channel only, for the final battle, where the
 * sky has no panel below it. */
RecompReturn SkyScrollTableStart(CpuState *cpu) {
    Phb(cpu, 0xa6b6);
    LdaImm(cpu, 0xa6b7, 0x2a3);
    LdxImm(cpu, 0xa6ba, 0xa75c);
    LdyImm(cpu, 0xa6bd, 0x120f);
    Mvn(cpu, 0xa6c0, 0x83, 0x00);
    Plb(cpu, 0xa6c3);
    LdaImm(cpu, 0xa6c4, 3);
    LdxImm(cpu, 0xa6c7, 0xa757);
    GUEST_CALL(JslGuest(cpu, 0xa6ca, 0x808799));   /* KdcHleHdmaChannelStageLong */
    return Rtl(cpu, 0xa6ce);
}

/* $83:A6CF: During the blank. While COURSE_MAP_PANEL is set: put the panel's entry back in
 * the table and start the channels again. Otherwise continue the sky to the bottom and turn
 * channel 5 off. */
RecompReturn CourseMapSkyCommit(CpuState *cpu) {
    LdaAbs(cpu, 0xa6cf, COURSE_MAP_PANEL);
    if (!Beq(cpu, 0xa6d2)) {
        LdyImm(cpu, 0xa6d4, 0x20d);
        LdaLong(cpu, 0xa6d7, 0x83aa01);
        StaAbsY(cpu, 0xa6db, SKY_SCROLL_TABLE);
        LdaLong(cpu, 0xa6de, 0x83aa03);
        StaAbsY(cpu, 0xa6e2, 0x1211);
        GUEST_CALL(JslGuest(cpu, 0xa6e5, 0x8083fc));   /* KdcHleHdmaChannelCommitLong */
        LdaImm(cpu, 0xa6e9, 5);
        LdxImm(cpu, 0xa6ec, 0xa745);
        GUEST_CALL(JslGuest(cpu, 0xa6ef, 0x808799));   /* KdcHleHdmaChannelStageLong */
        return Rtl(cpu, 0xa6f3);
    }
    /* No panel: the entry of the sky itself, with its scroll. */
    LdyImm(cpu, 0xa6f4, 0x20d);
    LdaLong(cpu, 0xa6f7, 0x83a969);
    StaAbsY(cpu, 0xa6fb, SKY_SCROLL_TABLE);
    LdaLong(cpu, 0xa6fe, 0x83a96b);
    StaAbsY(cpu, 0xa702, 0x1211);
    LdaAbsY(cpu, 0xa705, 0x1210);
    SubAbs(cpu, 0xa708, COURSE_MAP_SKY_Y);
    StaAbsY(cpu, 0xa70c, 0x1210);
    LdaImm(cpu, 0xa70f, 0x20);
    TrbAbs(cpu, 0xa712, 0x16);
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
        LdaAbsX(cpu, 0xa72c, 0x1212);
        AndImm(cpu, 0xa72f, 0xff);
        if (Beq(cpu, 0xa732)) break;
        LdaLongX(cpu, 0xa734, 0x83a75d);
        SubAbs(cpu, 0xa738, COURSE_MAP_SKY_Y);
        StaAbsX(cpu, 0xa73c, 0x1210);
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
