/* Drawing for the save-file screens, $81:C854-$81:C890 and $81:EBB1-$81:F2C3: sounds,
 * medals, uploads, sliding and text.
 *
 * The windows of these screens are tile maps in bank $7F. WINDOW_MAP selects one: $3000 the
 * menu, $3800 the list of files, $4000 the chosen file, $4800 the question before erasing,
 * $5000 a page of records, $5800 the picture editor. WINDOW_COLUMN and WINDOW_ROW are the
 * place where the next piece goes. Numbers, pictures and course names are copied from maps
 * that were unpacked at $DADC. ScreenMapsUpload then sends the finished map to video memory.
 *
 * Colors of the text are palette numbers in the map: 3 is plain, 2 is lit.
 *
 * docs/save-files.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    FRAME_COUNTER = 0x4e, BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, BG2_SCROLL_X = 0x8a,
    BG2_SCROLL_Y = 0x8c, BG3_SCROLL_X = 0x8e, BG3_SCROLL_Y = 0x90,
    DIGIT_TILES = 0xdadc,
    MEDAL_SPRITES = 0x81ecc8, MEDAL_PLACES = 0x81ecd8,
    PICTURE_PLACES = 0x81f0fa, COURSE_PLACES = 0x81f14d, TITLE_PLACES = 0x81f1ad,
    DIGIT_OFFSETS = 0x81f1d3, COURSE_TILE_OFFSETS = 0x81f1e9, FILE_ROWS = 0x81f25e,
    SCREEN_MAPS_ENTRIES = 0xee3c,                            /* of ScreenMapsUpload, by A */

    /* Upload lists of ScreenMapsUpload. */
    MENU_MAPS_LIST = 0xee5d, FILE_LIST_MAP_LIST = 0xee78, FILE_LIST_BACK_MAP_LIST = 0xee89,
    CHOSEN_FILE_MAPS_LIST = 0xee9c, ERASE_FILE_MAPS_LIST = 0xeebf, EDITOR_MAPS_LIST = 0xef5d,
    CLEAR_MAPS_LIST = 0xef78,
    RECORDS_MAPS_LISTS = 0x81eee6, RECORDS_CLEAR_LISTS = 0x81ef2d,   /* tables of lists, by Y */

    /* Words of FileScreenTask. */
    ARROWS_ON = TASK_WORD_A, ARROWS_TIME = TASK_WORD_B,
    /* Words of FileMedalsTask. */
    MEDALS_FILE = TASK_WORD_A, MEDALS_PLACE = TASK_WORD_B, MEDALS_LIT = TASK_WORD_C,

    /* Direct page. */
    HUNDREDS = 0x42, TENS = 0x43, ONES = 0x44,               /* from NumberToDigits */
    MEDAL_POINT = 0xb2, MEDAL_POINT_BANK = 0xb4,             /* place of the medal to draw */
    MEDAL_PICTURES = 0xba,                                   /* offset: plain or lit ones */
    MAP_PLACE = 0xbc, MAP_PLACE_BANK = 0xbe,                 /* from WindowPlacePointer */
    SPRITE_LAYOUT = 0xc0, SPRITE_X = 0xc2,                   /* for the sprite queue */

    /* Values. */
    SOUND_STAMP = 4, FILES = 5, SOUND_ERASE = 0xb, COURSES = 0x10, SLIDE_FRAMES = 0x10,
    TITLE_BYTES = 0x1c, SOUND_REFUSE = 0x3c, SOUND_CURSOR = 0x44, SOUND_ACCEPT = 0x45,
    SOUND_MOVE = 0x46, SOUND_CHOOSE = 0x51, SOUND_DRAW = 0x53, SOUND_PAGE = 0x55,
    SOUND_EDITOR_OPENS = 0x76, SOUND_BACK = 0x77, SOUND_CLEAR = 0x7c, MAP_BANK = 0x7f,
    TASK_FILE_MEDALS = 0x99, PALETTE_LIT = 0x800, PALETTE_PLAIN = 0xc00, MAP_FILE_LIST = 0x3800,
    MAP_RECORDS = 0x5000,
    SPRITE_EXTRA_SIGN = 0x82f3, SPRITE_ARROW_RIGHT = 0x8993, SPRITE_ARROW_LEFT = 0x89a7,
    NO_FILE = 0x9999, PICTURE_TILES = 0xdb1e, COURSE_BLANK_TILES = 0xdc26, COURSE_TILES = 0xdc4a,
    TITLE_TILES = 0xde8a, PALETTE_BITS_OFF = 0xe3ff, NO_TASK = 0xffff,
};

static RecompReturn FileSoundPlay(CpuState *cpu);
static RecompReturn FileMedalDraw(CpuState *cpu);
static RecompReturn ScreenSlide(CpuState *cpu);
static RecompReturn WindowNumberDraw(CpuState *cpu);
static RecompReturn WindowDigitDraw(CpuState *cpu);

/* $81:C854: Sound of a choice that opens something. */
RecompReturn FileSoundChoose(CpuState *cpu) {
    LdaImm(cpu, 0xc854, SOUND_CHOOSE);
    Bra(cpu, 0xc857);
    return FileSoundPlay(cpu);
}

/* $81:C859: Sound of a choice that is final: a file, erasing, a finished picture. */
RecompReturn FileSoundAccept(CpuState *cpu) {
    LdaImm(cpu, 0xc859, SOUND_ACCEPT);
    Bra(cpu, 0xc85c);
    return FileSoundPlay(cpu);
}

/* $81:C85E: Sound of going back, also played when no file exists. */
RecompReturn FileSoundBack(CpuState *cpu) {
    LdaImm(cpu, 0xc85e, SOUND_BACK);
    Bra(cpu, 0xc861);
    return FileSoundPlay(cpu);
}

/* $81:C863: Sound of a cursor that moves. */
RecompReturn FileSoundCursor(CpuState *cpu) {
    LdaImm(cpu, 0xc863, SOUND_CURSOR);
    Bra(cpu, 0xc866);
    return FileSoundPlay(cpu);
}

/* $81:C868: Sound of a choice that is not possible. */
RecompReturn FileSoundRefuse(CpuState *cpu) {
    LdaImm(cpu, 0xc868, SOUND_REFUSE);
    Bra(cpu, 0xc86b);
    return FileSoundPlay(cpu);
}

/* $81:C86D: Sound of the picture editor's window as it opens. */
RecompReturn EditorSoundOpen(CpuState *cpu) {
    LdaImm(cpu, 0xc86d, SOUND_EDITOR_OPENS);
    Bra(cpu, 0xc870);
    return FileSoundPlay(cpu);
}

/* $81:C872: Sound of clearing the picture. */
RecompReturn EditorSoundClear(CpuState *cpu) {
    LdaImm(cpu, 0xc872, SOUND_CLEAR);
    Bra(cpu, 0xc875);
    return FileSoundPlay(cpu);
}

/* $81:C877: Sound of a stamp. */
RecompReturn EditorSoundStamp(CpuState *cpu) {
    LdaImm(cpu, 0xc877, SOUND_STAMP);
    Bra(cpu, 0xc87a);
    return FileSoundPlay(cpu);
}

/* $81:C87C: Sound of drawing. */
RecompReturn EditorSoundDraw(CpuState *cpu) {
    LdaImm(cpu, 0xc87c, SOUND_DRAW);
    Bra(cpu, 0xc87f);
    return FileSoundPlay(cpu);
}

/* $81:C881: Sound of erasing. */
RecompReturn EditorSoundErase(CpuState *cpu) {
    LdaImm(cpu, 0xc881, SOUND_ERASE);
    Bra(cpu, 0xc884);
    return FileSoundPlay(cpu);
}

/* $81:C886: Sound of moving the picture. */
RecompReturn EditorSoundMove(CpuState *cpu) {
    LdaImm(cpu, 0xc886, SOUND_MOVE);
    Bra(cpu, 0xc889);
    return FileSoundPlay(cpu);
}

/* $81:C88B: Sound of turning to another page of records. */
RecompReturn RecordSoundPage(CpuState *cpu) {
    LdaImm(cpu, 0xc88b, SOUND_PAGE);
    Bra(cpu, 0xc88e);
    return FileSoundPlay(cpu);
}

/* $81:C890: Play sound A. The end of all the sounds above. */
static RecompReturn FileSoundPlay(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xc890, AT(KdcHleSoundEffectPlay)));
    return Rts(cpu, 0xc894);
}

/* $81:EBB1: Each frame of FileScreenTask: move background 3 slowly, show the sign for the
 * extra courses, and blink the arrows at both sides while a page of records is shown. */
static RecompReturn FileScreenDecorate(CpuState *cpu) {
    /* Background 3 moves by one pixel every fourth frame. */
    LdaAbs(cpu, 0xebb1, FRAME_COUNTER);
    AndImm(cpu, 0xebb4, 3);
    if (!Bne(cpu, 0xebb7)) {
        IncAbs(cpu, 0xebb9, BG3_SCROLL_X);
        DecAbs(cpu, 0xebbc, BG3_SCROLL_Y);
    }
    /* The sign for the extra courses at the top. */
    LdaAbs(cpu, 0xebbf, EXTRA_COURSES);
    if (!Beq(cpu, 0xebc2)) {
        SetDp(cpu, 0xebc4, SPRITE_LAYOUT, SPRITE_EXTRA_SIGN);
        SetDp(cpu, 0xebc9, SPRITE_X, 0x18);
        LdaImm(cpu, 0xebce, 0x18);
        SubAbs(cpu, 0xebd1, BG_SCROLL_Y);
        Tay(cpu, 0xebd5);
        LdaImm(cpu, 0xebd6, 0);
        GUEST_CALL(JslGuest(cpu, 0xebd9, AT(KdcSpriteQueueEnqueue)));
    }
    /* Arrows: 16 frames on, 16 frames off, but only on a page of records. */
    LdyDp(cpu, 0xebdd, DP_TASK);
    Tyx(cpu, 0xebdf);
    LdaAbs(cpu, 0xebe0, RECORDS_SHOWN);
    if (!Bne(cpu, 0xebe3)) {
        StzAbsX(cpu, 0xebe5, ARROWS_TIME);
        StzAbsX(cpu, 0xebe8, ARROWS_ON);
        Bra(cpu, 0xebeb);
    } else {
        DecAbsX(cpu, 0xebed, ARROWS_TIME);
        if (!Bpl(cpu, 0xebf0)) {
            SetAbsY(cpu, 0xebf2, ARROWS_TIME, 0xf);
            LdaAbsY(cpu, 0xebf8, ARROWS_ON);
            EorImm(cpu, 0xebfb, 1);
            StaAbsY(cpu, 0xebfe, ARROWS_ON);
        }
        LdaAbsY(cpu, 0xec01, ARROWS_ON);
        if (!Beq(cpu, 0xec04)) {
            /* Left, then right. */
            SetAbs(cpu, 0xec06, SPRITE_PRIORITY, 1);
            LdaImm(cpu, 0xec0c, SPRITE_ARROW_LEFT);
            LdxImm(cpu, 0xec0f, 0x13);
            LdyImm(cpu, 0xec12, 0x70);
            GUEST_CALL(JslGuest(cpu, 0xec15, AT(KdcSpriteQueueEnqueueStaged)));
            LdaImm(cpu, 0xec19, SPRITE_ARROW_RIGHT);
            LdxImm(cpu, 0xec1c, 0xed);
            LdyImm(cpu, 0xec1f, 0x70);
            GUEST_CALL(JslGuest(cpu, 0xec22, AT(KdcSpriteQueueEnqueueStaged)));
        }
    }
    return Rtl(cpu, 0xec26);
}

/* $81:EC27: Task type $99: show the medals of one file. MEDALS_FILE is the file,
 * MEDALS_PLACE the place, 0-4 in the list, 5 the erase window, 6 the window of the chosen
 * file, MEDALS_LIT 1 for the lit pictures. */
static RecompReturn FileMedalsTask(CpuState *cpu) {
    SetTaskUpdate(cpu, 0xec27, AT(FileMedalsDraw));
    LdyDp(cpu, 0xec33, DP_TASK);
    SetAbsY(cpu, 0xec35, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xec3b, FileMedalsTask);
    return Rtl(cpu, 0xec47);
}

/* $81:EC48: Each frame of FileMedalsTask: draw the medals of the set of eight courses in
 * use. */
static RecompReturn FileMedalsDraw(CpuState *cpu) {
    enum { SET_OFFSET = 0xb0, MEDAL = 0xbc, MEDAL_BANK = 0xbe };
    /* The pictures, plain or lit. */
    LdaAbsY(cpu, 0xec48, MEDALS_LIT);
    AslA(cpu, 0xec4b);
    AslA(cpu, 0xec4c);
    AslA(cpu, 0xec4d);
    StaDp(cpu, 0xec4e, MEDAL_PICTURES);
    /* The medals of the file, for the set of courses in use. */
    LdaImm(cpu, 0xec50, 0);
    LdxAbs(cpu, 0xec53, EXTRA_COURSES);
    if (!Beq(cpu, 0xec56)) LdaImm(cpu, 0xec58, 0x20);
    StaDp(cpu, 0xec5b, SET_OFFSET);
    LdaAbsY(cpu, 0xec5d, MEDALS_FILE);
    Xba(cpu, 0xec60);
    LsrA(cpu, 0xec61);
    LsrA(cpu, 0xec62);
    AddDp(cpu, 0xec63, SET_OFFSET);
    AdcImm(cpu, 0xec66, (uint16_t)SAVED_MEDAL);
    StaDp(cpu, 0xec69, MEDAL);
    SetDp(cpu, 0xec6b, MEDAL_BANK, SAVE_MEMORY >> 16);
    /* The places of the eight medals, X and Y in a byte each. */
    LdaAbsY(cpu, 0xec70, MEDALS_PLACE);
    for (unsigned i = 0; i < 4; ++i)
        AslA(cpu, (uint16_t)(0xec73 + i));
    AddImm(cpu, 0xec77, (uint16_t)MEDAL_PLACES);
    StaDp(cpu, 0xec7b, MEDAL_POINT);
    SetDp(cpu, 0xec7d, MEDAL_POINT_BANK, MEDAL_PLACES >> 16);
    LdyImm(cpu, 0xec82, 8);
    do {
        /* Medal 0 is none. */
        Phy(cpu, 0xec85);
        LdaDpLong(cpu, 0xec86, MEDAL);
        AndImm(cpu, 0xec88, 3);
        if (!Beq(cpu, 0xec8b)) {
            GUEST_CALL(JsrBody(cpu, 0xec8d, FileMedalDraw));
        }
        LdaDp(cpu, 0xec90, MEDAL);
        for (unsigned i = 0; i < 4; ++i)
            IncA(cpu, (uint16_t)(0xec92 + i));
        StaDp(cpu, 0xec96, MEDAL);
        LdaDp(cpu, 0xec98, MEDAL_POINT);
        IncA(cpu, 0xec9a);
        IncA(cpu, 0xec9b);
        StaDp(cpu, 0xec9c, MEDAL_POINT);
        Ply(cpu, 0xec9e);
        Dey(cpu, 0xec9f);
    } while (Bne(cpu, 0xeca0));
    return Rtl(cpu, 0xeca2);
}

/* $81:ECA3: A = medal, 1-3. Draw it at the place that MEDAL_POINT points at. */
static RecompReturn FileMedalDraw(CpuState *cpu) {
    AslA(cpu, 0xeca3);
    AddDp(cpu, 0xeca4, MEDAL_PICTURES);
    Tax(cpu, 0xeca7);
    LdaLongX(cpu, 0xeca8, MEDAL_SPRITES);
    StaDp(cpu, 0xecac, SPRITE_LAYOUT);
    LdaDpLong(cpu, 0xecae, MEDAL_POINT);
    Xba(cpu, 0xecb0);
    AndImm(cpu, 0xecb1, 0xff);
    StaDp(cpu, 0xecb4, SPRITE_X);
    LdaDpLong(cpu, 0xecb6, MEDAL_POINT);
    AndImm(cpu, 0xecb8, 0xff);
    SubAbs(cpu, 0xecbb, BG_SCROLL_Y);
    Tay(cpu, 0xecbf);
    LdaImm(cpu, 0xecc0, 0);
    GUEST_CALL(JslGuest(cpu, 0xecc3, AT(KdcSpriteQueueEnqueue)));
    return Rts(cpu, 0xecc7);
}

/* $81:EDE6: Display registers for the file screens: backgrounds 1 and 3 and sprites, with
 * background 2 mixed half into background 3. */
RecompReturn FileScreenLayers(CpuState *cpu) {
    Sep(cpu, 0xede6, 0x20);
    LdaImm(cpu, 0xede8, 0x15);
    StaLong(cpu, 0xedea, TM);
    LdaImm(cpu, 0xedee, 2);
    StaLong(cpu, 0xedf0, TS);
    LdaImm(cpu, 0xedf4, 2);
    StaLong(cpu, 0xedf6, CGWSEL);
    LdaImm(cpu, 0xedfa, 0x64);
    StaLong(cpu, 0xedfc, CGADSUB);
    LdaImm(cpu, 0xee00, 0);
    StaLong(cpu, 0xee02, BG12NBA);
    LdaImm(cpu, 0xee06, 0xe0);
    StaLong(cpu, 0xee08, COLDATA);
    Rep(cpu, 0xee0c, 0x20);
    return Rts(cpu, 0xee0e);
}

/* $81:EE0F: Display registers for the picture editor: backgrounds 2 and 3 and sprites,
 * nothing mixed. */
RecompReturn EditorScreenLayers(CpuState *cpu) {
    Sep(cpu, 0xee0f, 0x20);
    LdaImm(cpu, 0xee11, 0x16);
    StaLong(cpu, 0xee13, TM);
    LdaImm(cpu, 0xee17, 0);
    StaLong(cpu, 0xee19, TS);
    LdaImm(cpu, 0xee1d, 0);
    StaLong(cpu, 0xee1f, CGWSEL);
    LdaImm(cpu, 0xee23, 0);
    StaLong(cpu, 0xee25, CGADSUB);
    LdaImm(cpu, 0xee29, 0x33);
    StaLong(cpu, 0xee2b, BG12NBA);
    Rep(cpu, 0xee2f, 0x20);
    return Rts(cpu, 0xee31);
}

/* $81:EE32: A = 0-8, Y as the entry needs it. Queue the upload of both layers of a window,
 * most with a wait for the next frame. 0 menu, 1 list of files, 2 its second layer, 3 chosen
 * file, 4 erase question, 5 page of records, 6 clear a page, 7 editor, 8 clear the visible
 * screen. */
static RecompReturn ScreenMapsUpload(CpuState *cpu) {
    CmpImm(cpu, 0xee32, 9);
    while (Bcs(cpu, 0xee35)) {}
    AslA(cpu, 0xee37);
    Tax(cpu, 0xee38);
    return JmpTableAway(cpu, 0xee39, SCREEN_MAPS_ENTRIES);
}

/* $81:EE4E: Wait for the next frame after an upload was queued. */
static RecompReturn ScreenMapsWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xee4e, AT(KdcFlowFrameStep));
    return Rts(cpu, 0xee52);
    }
}

/* $81:EE53: Upload the menu, both layers. */
static RecompReturn ScreenMapsMenu(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xee53, MENU_MAPS_LIST));
    JmpAbs(cpu, 0xee5a);
    return ScreenMapsWait(cpu);
}

/* $81:EE6E: Upload the first layer of the list of files. */
static RecompReturn ScreenMapsFileList(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xee6e, FILE_LIST_MAP_LIST));
    JmpAbs(cpu, 0xee75);
    return ScreenMapsWait(cpu);
}

/* $81:EE81: Upload the second layer of the list of files, without a wait. */
static RecompReturn ScreenMapsFileListBack(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xee81, FILE_LIST_BACK_MAP_LIST));
    return Rts(cpu, 0xee88);
}

/* $81:EE92: Upload the window of the chosen file over the upper part of the list, and the
 * second layer. */
static RecompReturn ScreenMapsChosenFile(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xee92, CHOSEN_FILE_MAPS_LIST));
    JmpAbs(cpu, 0xee99);
    return ScreenMapsWait(cpu);
}

/* $81:EEB5: Upload the window that asks before erasing over the upper part of the list, and
 * the second layer. */
static RecompReturn ScreenMapsEraseFile(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xeeb5, ERASE_FILE_MAPS_LIST));
    JmpAbs(cpu, 0xeebc);
    return ScreenMapsWait(cpu);
}

/* $81:EED8: Upload the page of records. The four maps of a layer form a square. Y = 0: to
 * the lower right one, 1: to the lower left, 2: to the upper left, which the screen after a
 * course uses. */
static RecompReturn ScreenMapsRecords(CpuState *cpu) {
    Tya(cpu, 0xeed8);
    LdaWordTable(cpu, 0xeed9, RECORDS_MAPS_LISTS);
    GUEST_CALL(JslGuest(cpu, 0xeedf, AT(KdcHleUploadListQueue)));
    JmpAbs(cpu, 0xeee3);
    return ScreenMapsWait(cpu);
}

/* $81:EF1F: Y = 0: clear the lower left map, 1: the lower right. This is the opposite order
 * of ScreenMapsRecords, so the Y of the visible page clears the other map. */
static RecompReturn ScreenMapsRecordsClear(CpuState *cpu) {
    Tya(cpu, 0xef1f);
    LdaWordTable(cpu, 0xef20, RECORDS_CLEAR_LISTS);
    GUEST_CALL(JslGuest(cpu, 0xef26, AT(KdcHleUploadListQueue)));
    JmpAbs(cpu, 0xef2a);
    return ScreenMapsWait(cpu);
}

/* $81:EF53: Upload the picture editor, both layers. */
static RecompReturn ScreenMapsEditor(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xef53, EDITOR_MAPS_LIST));
    JmpAbs(cpu, 0xef5a);
    return ScreenMapsWait(cpu);
}

/* $81:EF6E: Clear all maps of both layers. */
static RecompReturn ScreenMapsClear(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xef6e, CLEAR_MAPS_LIST));
    JmpAbs(cpu, 0xef75);
    return ScreenMapsWait(cpu);
}

/* $81:EF8B: Scroll both window layers up by one screen of 256 lines in 16 frames. */
static RecompReturn ScreenSlideUp(CpuState *cpu) {
    LdxImm(cpu, 0xef8b, 0);
    LdyImm(cpu, 0xef8e, 0xfff0);
    Bra(cpu, 0xef91);
    return ScreenSlide(cpu);
}

/* $81:EF93: Scroll both window layers down by one screen. */
static RecompReturn ScreenSlideDown(CpuState *cpu) {
    LdxImm(cpu, 0xef93, 0);
    LdyImm(cpu, 0xef96, 0x10);
    Bra(cpu, 0xef99);
    return ScreenSlide(cpu);
}

/* $81:EF9B: Scroll both window layers left by one screen. */
static RecompReturn ScreenSlideLeft(CpuState *cpu) {
    LdxImm(cpu, 0xef9b, 0xfff0);
    LdyImm(cpu, 0xef9e, 0);
    Bra(cpu, 0xefa1);
    return ScreenSlide(cpu);
}

/* $81:EFA3: Scroll both window layers right by one screen. */
static RecompReturn ScreenSlideRight(CpuState *cpu) {
    LdxImm(cpu, 0xefa3, 0x10);
    LdyImm(cpu, 0xefa6, 0);
    Bra(cpu, 0xefa9);
    return ScreenSlide(cpu);
}

/* $81:EFAB: X, Y = pixels per frame. Scroll backgrounds 1 and 2 for 16 frames. */
static RecompReturn ScreenSlide(CpuState *cpu) {
    enum { STEP_X = 0xbc, STEP_Y = 0xbe };
    GUEST_RESUMABLE {
    StxDp(cpu, 0xefab, STEP_X);
    StyDp(cpu, 0xefad, STEP_Y);
    LdyImm(cpu, 0xefaf, SLIDE_FRAMES);
    do {
        /* Vertical and horizontal scroll of both layers. */
        LdaAbs(cpu, 0xefb2, BG_SCROLL_Y);
        AddDp(cpu, 0xefb5, STEP_Y);
        StaAbs(cpu, 0xefb8, BG_SCROLL_Y);
        StaAbs(cpu, 0xefbb, BG2_SCROLL_Y);
        LdaAbs(cpu, 0xefbe, BG_SCROLL_X);
        AddDp(cpu, 0xefc1, STEP_X);
        StaAbs(cpu, 0xefc4, BG_SCROLL_X);
        StaAbs(cpu, 0xefc7, BG2_SCROLL_X);
        /* One frame; the steps do not survive it. */
        LdaDp(cpu, 0xefca, STEP_X);
        Pha(cpu, 0xefcc);
        LdaDp(cpu, 0xefcd, STEP_Y);
        Pha(cpu, 0xefcf);
        Phy(cpu, 0xefd0);
        JSL_AWAY(0xefd1, AT(KdcFlowFrameStep));
        Ply(cpu, 0xefd5);
        Pla(cpu, 0xefd6);
        StaDp(cpu, 0xefd7, STEP_Y);
        Pla(cpu, 0xefd9);
        StaDp(cpu, 0xefda, STEP_X);
        Dey(cpu, 0xefdc);
    } while (Bne(cpu, 0xefdd));
    return Rts(cpu, 0xefdf);
    }
}

/* $81:EFE0: Point MAP_PLACE at the place WINDOW_COLUMN, WINDOW_ROW of the map in use. */
RecompReturn WindowPlacePointer(CpuState *cpu) {
    LdaAbs(cpu, 0xefe0, WINDOW_ROW);
    for (unsigned i = 0; i < 5; ++i)
        AslA(cpu, (uint16_t)(0xefe3 + i));
    AddAbs(cpu, 0xefe8, WINDOW_COLUMN);
    AslA(cpu, 0xefec);
    AddAbs(cpu, 0xefed, WINDOW_MAP);
    StaDp(cpu, 0xeff1, MAP_PLACE);
    LdxImm(cpu, 0xeff3, MAP_BANK);
    StxDp(cpu, 0xeff6, MAP_PLACE_BANK);
    return Rts(cpu, 0xeff8);
}

/* $81:EFF9: Give the tiles from WINDOW_COLUMN, WINDOW_ROW to WINDOW_RIGHT, WINDOW_BOTTOM
 * palette 2, the lit one. */
RecompReturn WindowTextLight(CpuState *cpu) {
    enum { ROW_END = 0xb6, ROWS_LEFT = 0xba };
    /* MAP_PLACE: start of the row. */
    LdaAbs(cpu, 0xeff9, WINDOW_ROW);
    Xba(cpu, 0xeffc);
    LsrA(cpu, 0xeffd);
    LsrA(cpu, 0xeffe);
    AddAbs(cpu, 0xefff, WINDOW_MAP);
    StaDp(cpu, 0xf003, MAP_PLACE);
    SetDp(cpu, 0xf005, MAP_PLACE_BANK, MAP_BANK);
    LdaAbs(cpu, 0xf00a, WINDOW_RIGHT);
    IncA(cpu, 0xf00d);
    AslA(cpu, 0xf00e);
    StaDp(cpu, 0xf00f, ROW_END);
    LdaAbs(cpu, 0xf011, WINDOW_BOTTOM);
    IncA(cpu, 0xf014);
    SubAbs(cpu, 0xf015, WINDOW_ROW);
    StaDp(cpu, 0xf019, ROWS_LEFT);
    do {
        LdaAbs(cpu, 0xf01b, WINDOW_COLUMN);
        AslA(cpu, 0xf01e);
        Tay(cpu, 0xf01f);
        do {
            /* Palette 2 in each tile. */
            LdaDpLongY(cpu, 0xf020, MAP_PLACE);
            AndImm(cpu, 0xf022, PALETTE_BITS_OFF);
            OraImm(cpu, 0xf025, PALETTE_LIT);
            StaDpLongY(cpu, 0xf028, MAP_PLACE);
            Iny(cpu, 0xf02a);
            Iny(cpu, 0xf02b);
            CpyDp(cpu, 0xf02c, ROW_END);
        } while (Bcc(cpu, 0xf02e));
        LdaDp(cpu, 0xf030, MAP_PLACE);
        AddImm(cpu, 0xf032, 0x40);
        StaDp(cpu, 0xf036, MAP_PLACE);
        DecDp(cpu, 0xf038, ROWS_LEFT);
    } while (Bne(cpu, 0xf03a));
    return Rts(cpu, 0xf03c);
}

/* $81:F03D: The same area as WindowTextLight, but palette 3, the plain one. */
RecompReturn WindowTextPlain(CpuState *cpu) {
    enum { ROW_END = 0xb6, ROWS_LEFT = 0xba };
    /* MAP_PLACE: start of the row. */
    LdaAbs(cpu, 0xf03d, WINDOW_ROW);
    Xba(cpu, 0xf040);
    LsrA(cpu, 0xf041);
    LsrA(cpu, 0xf042);
    AddAbs(cpu, 0xf043, WINDOW_MAP);
    StaDp(cpu, 0xf047, MAP_PLACE);
    SetDp(cpu, 0xf049, MAP_PLACE_BANK, MAP_BANK);
    LdaAbs(cpu, 0xf04e, WINDOW_RIGHT);
    IncA(cpu, 0xf051);
    AslA(cpu, 0xf052);
    StaDp(cpu, 0xf053, ROW_END);
    LdaAbs(cpu, 0xf055, WINDOW_BOTTOM);
    IncA(cpu, 0xf058);
    SubAbs(cpu, 0xf059, WINDOW_ROW);
    StaDp(cpu, 0xf05d, ROWS_LEFT);
    do {
        LdaAbs(cpu, 0xf05f, WINDOW_COLUMN);
        AslA(cpu, 0xf062);
        Tay(cpu, 0xf063);
        do {
            /* Palette 3 in each tile. */
            LdaDpLongY(cpu, 0xf064, MAP_PLACE);
            AndImm(cpu, 0xf066, PALETTE_BITS_OFF);
            OraImm(cpu, 0xf069, PALETTE_PLAIN);
            StaDpLongY(cpu, 0xf06c, MAP_PLACE);
            Iny(cpu, 0xf06e);
            Iny(cpu, 0xf06f);
            CpyDp(cpu, 0xf070, ROW_END);
        } while (Bcc(cpu, 0xf072));
        LdaDp(cpu, 0xf074, MAP_PLACE);
        AddImm(cpu, 0xf076, 0x40);
        StaDp(cpu, 0xf07a, MAP_PLACE);
        DecDp(cpu, 0xf07c, ROWS_LEFT);
    } while (Bne(cpu, 0xf07e));
    return Rts(cpu, 0xf080);
}

/* $81:F081: A = number. Draw WINDOW_DIGITS digits of it, 1-3, with blanks for leading zeros. */
RecompReturn WindowNumberBlanks(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xf081, NumberToDigits));
    GUEST_CALL(JslBody(cpu, 0xf085, NumberBlankZeros));
    Bra(cpu, 0xf089);
    return WindowNumberDraw(cpu);
}

/* $81:F08B: A = number. Draw WINDOW_DIGITS digits of it with leading zeros. */
RecompReturn WindowNumberZeros(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xf08b, NumberToDigits));
    return WindowNumberDraw(cpu);
}

/* $81:F08F: Draw the last WINDOW_DIGITS digits of the number, from right to left. WINDOW_COLUMN
 * is the place of the last one. */
static RecompReturn WindowNumberDraw(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xf08f, WindowPlacePointer));
    LdaDp(cpu, 0xf092, ONES);
    GUEST_CALL(JsrBody(cpu, 0xf094, WindowDigitDraw));
    DecAbs(cpu, 0xf097, WINDOW_DIGITS);
    if (!Beq(cpu, 0xf09a)) {
        LdaDp(cpu, 0xf09c, TENS);
        GUEST_CALL(JsrBody(cpu, 0xf09e, WindowDigitDraw));
        DecAbs(cpu, 0xf0a1, WINDOW_DIGITS);
        if (!Beq(cpu, 0xf0a4)) {
            LdaDp(cpu, 0xf0a6, HUNDREDS);
            GUEST_CALL(JsrBody(cpu, 0xf0a8, WindowDigitDraw));
        }
    }
    return Rts(cpu, 0xf0ab);
}

/* $81:F0AC: A = digit, 10 for a blank. Draw it three tiles high and go one column to the
 * left. */
static RecompReturn WindowDigitDraw(CpuState *cpu) {
    AndImm(cpu, 0xf0ac, 0xff);
    LdaWordTable(cpu, 0xf0af, DIGIT_OFFSETS);
    Tax(cpu, 0xf0b5);
    /* Top, middle and bottom tile. */
    LdaAbsX(cpu, 0xf0b6, DIGIT_TILES);
    StaDpLong(cpu, 0xf0b9, MAP_PLACE);
    LdyImm(cpu, 0xf0bb, 0x40);
    LdaAbsX(cpu, 0xf0be, DIGIT_TILES + 2);
    StaDpLongY(cpu, 0xf0c1, MAP_PLACE);
    LdyImm(cpu, 0xf0c3, 0x80);
    LdaAbsX(cpu, 0xf0c6, DIGIT_TILES + 4);
    StaDpLongY(cpu, 0xf0c9, MAP_PLACE);
    DecDp(cpu, 0xf0cb, MAP_PLACE);
    DecDp(cpu, 0xf0cd, MAP_PLACE);
    return Rts(cpu, 0xf0cf);
}

/* $81:F0D0: A = member plus one. Draw the member's picture, four by three tiles. */
RecompReturn WindowPictureDraw(CpuState *cpu) {
    enum { MEMBER = 0xb0, TILES = 0xb6 };
    /* 24 bytes of tiles per picture. */
    StaDp(cpu, 0xf0d0, MEMBER);
    AslA(cpu, 0xf0d2);
    AddDp(cpu, 0xf0d3, MEMBER);
    AslA(cpu, 0xf0d6);
    AslA(cpu, 0xf0d7);
    AslA(cpu, 0xf0d8);
    AddImm(cpu, 0xf0d9, PICTURE_TILES);
    StaDp(cpu, 0xf0dd, TILES);
    GUEST_CALL(JsrBody(cpu, 0xf0df, WindowPlacePointer));
    LdxImm(cpu, 0xf0e2, 0);
    do {
        LdaLongX(cpu, 0xf0e5, PICTURE_PLACES);
        Tay(cpu, 0xf0e9);
        LdaDpInd(cpu, 0xf0ea, TILES);
        StaDpLongY(cpu, 0xf0ec, MAP_PLACE);
        IncDp(cpu, 0xf0ee, TILES);
        IncDp(cpu, 0xf0f0, TILES);
        Inx(cpu, 0xf0f2);
        Inx(cpu, 0xf0f3);
        CpxImm(cpu, 0xf0f4, 0x18);
    } while (Bcc(cpu, 0xf0f7));
    return Rts(cpu, 0xf0f9);
}

/* $81:F112: A = course, 0-15. Draw its name, six by three tiles. An empty file or another
 * number gives a blank. */
static RecompReturn WindowCourseDraw(CpuState *cpu) {
    enum { TILES = 0xb6 };
    Tay(cpu, 0xf112);
    GUEST_CALL(JsrBody(cpu, 0xf113, WindowPlacePointer));
    /* The blank, unless the course number is good. */
    SetDp(cpu, 0xf116, TILES, COURSE_BLANK_TILES);
    Tya(cpu, 0xf11b);
    CmpImm(cpu, 0xf11c, NO_FILE);
    if (!Beq(cpu, 0xf11f)) {
        Tya(cpu, 0xf121);
        if (!Bmi(cpu, 0xf122)) {
            CmpImm(cpu, 0xf124, COURSES);
            if (!Bcs(cpu, 0xf127)) {
                LdaWordTable(cpu, 0xf129, COURSE_TILE_OFFSETS);
                AddImm(cpu, 0xf12f, COURSE_TILES);
                StaDp(cpu, 0xf133, TILES);
            }
        }
    }
    /* Copy the 18 tiles. */
    LdxImm(cpu, 0xf135, 0);
    do {
        LdaLongX(cpu, 0xf138, COURSE_PLACES);
        Tay(cpu, 0xf13c);
        LdaDpInd(cpu, 0xf13d, TILES);
        StaDpLongY(cpu, 0xf13f, MAP_PLACE);
        IncDp(cpu, 0xf141, TILES);
        IncDp(cpu, 0xf143, TILES);
        Inx(cpu, 0xf145);
        Inx(cpu, 0xf146);
        CpxImm(cpu, 0xf147, 0x24);
    } while (Bcc(cpu, 0xf14a));
    return Rts(cpu, 0xf14c);
}

/* $81:F171: A = course. Draw its title at the top of the page of records, seven by two
 * tiles. */
RecompReturn WindowCourseTitle(CpuState *cpu) {
    enum { TILES = 0xb6 };
    Tay(cpu, 0xf171);
    /* Always at the same place of the page of records. */
    SetAbs(cpu, 0xf172, WINDOW_COLUMN, 0x13);
    SetAbs(cpu, 0xf178, WINDOW_ROW, 4);
    SetAbs(cpu, 0xf17e, WINDOW_MAP, MAP_RECORDS);
    GUEST_CALL(JsrBody(cpu, 0xf184, WindowPlacePointer));
    Tya(cpu, 0xf187);
    LdxImm(cpu, 0xf188, TITLE_BYTES);
    GUEST_CALL(JslGuest(cpu, 0xf18b, AT(KdcHleMultiplyBytes)));
    AddImm(cpu, 0xf18f, TITLE_TILES);
    StaDp(cpu, 0xf193, TILES);
    /* Copy the 14 tiles. */
    LdxImm(cpu, 0xf195, 0);
    do {
        LdaLongX(cpu, 0xf198, TITLE_PLACES);
        Tay(cpu, 0xf19c);
        LdaDpInd(cpu, 0xf19d, TILES);
        StaDpLongY(cpu, 0xf19f, MAP_PLACE);
        IncDp(cpu, 0xf1a1, TILES);
        IncDp(cpu, 0xf1a3, TILES);
        Inx(cpu, 0xf1a5);
        Inx(cpu, 0xf1a6);
        CpxImm(cpu, 0xf1a7, 0x1c);
    } while (Bcc(cpu, 0xf1aa));
    return Rts(cpu, 0xf1ac);
}

/* $81:F213: Draw the five lines of the list of files, and start the medals of each line
 * where none is running. */
RecompReturn FileListDraw(CpuState *cpu) {
    SetAbs(cpu, 0xf213, WINDOW_MAP, MAP_FILE_LIST);
    StzAbs(cpu, 0xf219, FILE_LINE);
    do {
        /* The line of the file. */
        LdxAbs(cpu, 0xf21c, FILE_LINE);
        LdaLongX(cpu, 0xf21f, FILE_ROWS);
        AndImm(cpu, 0xf223, 0xff);
        StaAbs(cpu, 0xf226, WINDOW_ROW);
        GUEST_CALL(JsrBody(cpu, 0xf229, FileLineDraw));
        /* Its medals, if they are not shown yet. */
        LdaAbs(cpu, 0xf22c, FILE_LINE);
        AslA(cpu, 0xf22f);
        Tax(cpu, 0xf230);
        LdaAbsX(cpu, 0xf231, MEDAL_TASKS);
        if (!Bpl(cpu, 0xf234)) {
            GUEST_CALL(CreateTask(cpu, 0xf236, TASK_FILE_MEDALS));
            SetAbsY(cpu, 0xf23d, MEDALS_LIT, 0);
            LdaAbs(cpu, 0xf243, FILE_LINE);
            StaAbsY(cpu, 0xf246, MEDALS_PLACE);
            StaAbsY(cpu, 0xf249, MEDALS_FILE);
            AslA(cpu, 0xf24c);
            Tax(cpu, 0xf24d);
            Tya(cpu, 0xf24e);
            StaAbsX(cpu, 0xf24f, MEDAL_TASKS);
        }
        IncAbs(cpu, 0xf252, FILE_LINE);
        LdaAbs(cpu, 0xf255, FILE_LINE);
        CmpImm(cpu, 0xf258, FILES);
    } while (Bcc(cpu, 0xf25b));
    return Rts(cpu, 0xf25d);
}

/* $81:F263: Draw file FILE_LINE on row WINDOW_ROW: number, picture and the course it has
 * reached. In the first set no course beyond the eighth is shown. */
RecompReturn FileLineDraw(CpuState *cpu) {
    /* The number, 1-5. */
    SetAbs(cpu, 0xf263, WINDOW_COLUMN, 5);
    SetAbs(cpu, 0xf269, WINDOW_DIGITS, 1);
    LdaAbs(cpu, 0xf26f, FILE_LINE);
    IncA(cpu, 0xf272);
    GUEST_CALL(JsrBody(cpu, 0xf273, WindowNumberZeros));
    /* The picture. */
    LdaAbs(cpu, 0xf276, FILE_LINE);
    IncA(cpu, 0xf279);
    LdyImm(cpu, 0xf27a, 7);
    StyAbs(cpu, 0xf27d, WINDOW_COLUMN);
    GUEST_CALL(JsrBody(cpu, 0xf280, WindowPictureDraw));
    /* The course. */
    SetAbs(cpu, 0xf283, WINDOW_COLUMN, 0xc);
    LdaAbs(cpu, 0xf289, FILE_LINE);
    LdaWordTable(cpu, 0xf28c, SAVED_COURSE);
    CmpImm(cpu, 0xf292, NO_FILE);
    if (!Beq(cpu, 0xf295)) {
        LdxAbs(cpu, 0xf297, EXTRA_COURSES);
        if (!Bne(cpu, 0xf29a)) {
            CmpImm(cpu, 0xf29c, 8);
            if (!Bcc(cpu, 0xf29f)) LdaImm(cpu, 0xf2a1, 7);
        }
    }
    GUEST_CALL(JsrBody(cpu, 0xf2a4, WindowCourseDraw));
    return Rts(cpu, 0xf2a7);
}

/* $81:F2A8: End the medals of all five lines. */
RecompReturn FileMedalsRemoveAll(CpuState *cpu) {
    LdaImm(cpu, 0xf2a8, 4);
    do {
        Pha(cpu, 0xf2ab);
        GUEST_CALL(JsrBody(cpu, 0xf2ac, FileMedalsRemove));
        Pla(cpu, 0xf2af);
        DecA(cpu, 0xf2b0);
    } while (Bpl(cpu, 0xf2b1));
    return Rts(cpu, 0xf2b3);
}

/* $81:F2B4: End the medals of the first three lines, where another window will cover the
 * list. */
RecompReturn FileMedalsRemoveUpper(CpuState *cpu) {
    LdaImm(cpu, 0xf2b4, 0);
    GUEST_CALL(JsrBody(cpu, 0xf2b7, FileMedalsRemove));
    LdaImm(cpu, 0xf2ba, 1);
    GUEST_CALL(JsrBody(cpu, 0xf2bd, FileMedalsRemove));
    LdaImm(cpu, 0xf2c0, 2);
    return FileMedalsRemove(cpu);
}

/* $81:F2C3: A = place, 0-6. End the medals there, if any. */
RecompReturn FileMedalsRemove(CpuState *cpu) {
    AslA(cpu, 0xf2c3);
    Tax(cpu, 0xf2c4);
    LdyAbsX(cpu, 0xf2c5, MEDAL_TASKS);
    CpyImm(cpu, 0xf2c8, NO_TASK);
    if (!Beq(cpu, 0xf2cb)) {
        SetAbsX(cpu, 0xf2cd, MEDAL_TASKS, NO_TASK);
        GUEST_CALL(JslGuest(cpu, 0xf2d3, AT(KdcHleTaskFree)));
    }
    return Rts(cpu, 0xf2d7);
}

const KdcRoutine kdc_file_window_routines[] = {
    { 0x81c854, 2, 0, FileSoundChoose, NULL },
    { 0x81c859, 2, 0, FileSoundAccept, NULL },
    { 0x81c85e, 2, 0, FileSoundBack, NULL },
    { 0x81c863, 2, 0, FileSoundCursor, NULL },
    { 0x81c868, 2, 0, FileSoundRefuse, NULL },
    { 0x81c86d, 2, 0, EditorSoundOpen, NULL },
    { 0x81c872, 2, 0, EditorSoundClear, NULL },
    { 0x81c877, 2, 0, EditorSoundStamp, NULL },
    { 0x81c87c, 2, 0, EditorSoundDraw, NULL },
    { 0x81c881, 2, 0, EditorSoundErase, NULL },
    { 0x81c886, 2, 0, EditorSoundMove, NULL },
    { 0x81c88b, 2, 0, RecordSoundPage, NULL },
    { 0x81c890, 2, 0, FileSoundPlay, NULL },
    { 0x81ebb1, 3, 0, FileScreenDecorate, NULL },
    { 0x81ec27, 3, 0, FileMedalsTask, NULL },
    { 0x81ec48, 3, 0, FileMedalsDraw, NULL },
    { 0x81eca3, 2, 0, FileMedalDraw, NULL },
    { 0x81ede6, 2, 0, FileScreenLayers, NULL },
    { 0x81ee0f, 2, 0, EditorScreenLayers, NULL },
    { 0x81ee32, 0, 0, ScreenMapsUpload, NULL },
    { 0x81ee4e, 2, 0, ScreenMapsWait, RESUMES(0xee52) },
    { 0x81ee53, 2, 0, ScreenMapsMenu, NULL },
    { 0x81ee6e, 2, 0, ScreenMapsFileList, NULL },
    { 0x81ee81, 2, 0, ScreenMapsFileListBack, NULL },
    { 0x81ee92, 2, 0, ScreenMapsChosenFile, NULL },
    { 0x81eeb5, 2, 0, ScreenMapsEraseFile, NULL },
    { 0x81eed8, 2, 0, ScreenMapsRecords, NULL },
    { 0x81ef1f, 2, 0, ScreenMapsRecordsClear, NULL },
    { 0x81ef53, 2, 0, ScreenMapsEditor, NULL },
    { 0x81ef6e, 2, 0, ScreenMapsClear, NULL },
    { 0x81ef8b, 2, 0, ScreenSlideUp, NULL },
    { 0x81ef93, 2, 0, ScreenSlideDown, NULL },
    { 0x81ef9b, 2, 0, ScreenSlideLeft, NULL },
    { 0x81efa3, 2, 0, ScreenSlideRight, NULL },
    { 0x81efab, 2, 0, ScreenSlide, RESUMES(0xefd5) },
    { 0x81efe0, 2, 0, WindowPlacePointer, NULL },
    { 0x81eff9, 2, 0, WindowTextLight, NULL },
    { 0x81f03d, 2, 0, WindowTextPlain, NULL },
    { 0x81f081, 2, 0, WindowNumberBlanks, NULL },
    { 0x81f08b, 2, 0, WindowNumberZeros, NULL },
    { 0x81f08f, 2, 0, WindowNumberDraw, NULL },
    { 0x81f0ac, 2, 0, WindowDigitDraw, NULL },
    { 0x81f0d0, 2, 0, WindowPictureDraw, NULL },
    { 0x81f112, 2, 0, WindowCourseDraw, NULL },
    { 0x81f171, 2, 0, WindowCourseTitle, NULL },
    { 0x81f213, 2, 0, FileListDraw, NULL },
    { 0x81f263, 2, 0, FileLineDraw, NULL },
    { 0x81f2a8, 2, 0, FileMedalsRemoveAll, NULL },
    { 0x81f2b4, 2, 0, FileMedalsRemoveUpper, NULL },
    { 0x81f2c3, 2, 0, FileMedalsRemove, NULL },
};
const unsigned kdc_file_window_routine_count =
    sizeof(kdc_file_window_routines) / sizeof(kdc_file_window_routines[0]);
