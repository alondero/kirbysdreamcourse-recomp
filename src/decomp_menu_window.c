/* The text window of the menus and lessons, $83:B33D-$83:B4AC.
 *
 * A window is a copy of ten tile rows in WINDOW_TILES ($7E:E75C): an ornament from the ROM,
 * with the picture of the screen where the ornament is empty, and a text on top. The copy
 * then goes to the tilemap of background 3 in one upload. The text is a string of tile
 * numbers with control codes from $F0: $F6-$FD choose a palette, $FE starts a new line, and
 * $F0-$F5 and $FF end the text.
 *
 * docs/menus.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    WINDOW_UPLOAD_SIZE = 0x1812, WINDOW_SOURCE_BANK = 0x1816,
    WINDOW_UPLOAD_END = 0x1819, TEXT_PALETTES = 0x83b4ac, WINDOW_ORNAMENT = 0x93f556,
    TEXT_CODES = 0xb46a,                    /* jump table, one routine for each code */

    /* Direct page. */
    TILE_KEPT = 0xb6,                       /* tile offset, while a control code is handled */
    TEXT = 0x00, TEXT_BANK = 0x02, TILES = 0x04, TILES_BANK = 0x06, LEFT_COLUMN = 0x08,
    RIGHT_COLUMN = 0x0a, COLUMN = 0x10, ROW = 0x12, TEXT_ATTRIBUTE = 0x14, TEXT_OFFSET = 0x16,

    /* Values. */
    ONE_ROW_AND_ONE_TILE = 0x42, MARK_ABOVE = 0x7e, SECOND_MARK_ABOVE = 0x7f, TEXT_CONTROL = 0xf0,
    WINDOW_BYTES = 0x280, MENU_TILEMAP = 0x3c00, TEXT_NORMAL = 0x3c00,
};

static RecompReturn WindowTextDraw(CpuState *cpu);
static RecompReturn WindowTileOffset(CpuState *cpu);

/* $83:B33D: A:X = text (address, bank), Y = tile row of the window. Build the window in
 * WINDOW_TILES, draw the text in it from column 3, and queue the upload to the tilemap at
 * VRAM $3C00. */
static RecompReturn MenuWindow(CpuState *cpu) {
    enum { FIRST_ROW = 0xb6 };
    GUEST_RESUMABLE {
    StaDp(cpu, 0xb33d, TEXT);
    StxDp(cpu, 0xb33f, TEXT_BANK);
    StyDp(cpu, 0xb341, FIRST_ROW);
    /* The text goes to WINDOW_TILES, from column 3 up to column $1C, from row 1. */
    SetDp(cpu, 0xb343, TILES, WINDOW_TILES);
    SetDp(cpu, 0xb348, TILES_BANK, 0x7e);
    SetDp(cpu, 0xb34d, LEFT_COLUMN, 3);
    StaDp(cpu, 0xb352, COLUMN);
    SetDp(cpu, 0xb354, RIGHT_COLUMN, 0x1c);
    SetDp(cpu, 0xb359, ROW, 1);
    /* Y = offset of the window's first row in the copy of the screen. */
    LdaDp(cpu, 0xb35e, FIRST_ROW);
    Xba(cpu, 0xb360);
    LsrA(cpu, 0xb361);
    LsrA(cpu, 0xb362);
    Tay(cpu, 0xb363);
    /* Copy the ornament; a zero word shows the screen behind the window. */
    LdxImm(cpu, 0xb364, 0);
    do {
        LdaLongX(cpu, 0xb367, WINDOW_ORNAMENT);
        if (!Bne(cpu, 0xb36b)) LdaAbsY(cpu, 0xb36d, SCREEN_TILES);
        StaAbsX(cpu, 0xb370, WINDOW_TILES);
        Iny(cpu, 0xb373);
        Iny(cpu, 0xb374);
        Inx(cpu, 0xb375);
        Inx(cpu, 0xb376);
        CpxImm(cpu, 0xb377, WINDOW_BYTES);
    } while (Bne(cpu, 0xb37a));
    /* An upload list with one entry: the window to its row of the tilemap. */
    SetAbs(cpu, 0xb37c, WINDOW_UPLOAD, 0);
    SetAbs(cpu, 0xb382, WINDOW_UPLOAD_SIZE, WINDOW_BYTES);
    SetAbs(cpu, 0xb388, WINDOW_SOURCE, WINDOW_TILES);
    SetAbs(cpu, 0xb38e, WINDOW_SOURCE_BANK, 0x7e);
    LdaDp(cpu, 0xb394, FIRST_ROW);
    for (unsigned i = 0; i < 5; ++i)
        AslA(cpu, (uint16_t)(0xb396 + i));
    AddImm(cpu, 0xb39b, MENU_TILEMAP);
    StaAbs(cpu, 0xb39f, WINDOW_PLACE);
    SetAbs(cpu, 0xb3a2, WINDOW_UPLOAD_END, 0xff);
    /* Draw the text, then queue the upload. */
    JSL_AWAY(0xb3a8, AT(WindowTextStart));
    GUEST_CALL(QueueUpload(cpu, 0xb3ac, WINDOW_UPLOAD));
    return Rtl(cpu, 0xb3b3);
    }
}

/* $83:B3B4: A:X = text. Empty four rows of the window and start its text there, without
 * drawing the frame again. Nothing is known to call it. */
static RecompReturn MenuWindowPrint(CpuState *cpu) {
    enum { ROW_POINTER = 0xbc, ROW_POINTER_BANK = 0xbe };
    GUEST_RESUMABLE {
    StaDp(cpu, 0xb3b4, TEXT);
    StxDp(cpu, 0xb3b6, TEXT_BANK);
    SetDp(cpu, 0xb3b8, ROW_POINTER, SCREEN_TILES + 0x14 * 0x40);
    SetDp(cpu, 0xb3bd, ROW_POINTER_BANK, 0x7e);
    LdxImm(cpu, 0xb3c2, 4);
    Bra(cpu, 0xb3c5);
    goto next_row;
    for (;;) {
        StaDpLongY(cpu, 0xb3c7, ROW_POINTER);
        Iny(cpu, 0xb3c9);
        Iny(cpu, 0xb3ca);
        CpyImm(cpu, 0xb3cb, 0x36);
        if (!Bcc(cpu, 0xb3ce)) {
            Dex(cpu, 0xb3d0);
            if (Beq(cpu, 0xb3d1)) break;
            LdaDp(cpu, 0xb3d3, ROW_POINTER);
            AddImm(cpu, 0xb3d5, 0x40);
            StaDp(cpu, 0xb3d9, ROW_POINTER);
        next_row:
            LdyImm(cpu, 0xb3db, 0xa);
            LdaImm(cpu, 0xb3de, 0);
            Bra(cpu, 0xb3e1);
        }
    }
    SetDp(cpu, 0xb3e3, COLUMN, 5);
    SetDp(cpu, 0xb3e8, ROW, 0x14);
    SetDp(cpu, 0xb3ed, LEFT_COLUMN, 5);
    SetDp(cpu, 0xb3f2, RIGHT_COLUMN, 0x1a);
    SetDp(cpu, 0xb3f7, TILES, SCREEN_TILES);
    SetDp(cpu, 0xb3fc, TILES_BANK, 0x7e);
    JSL_AWAY(0xb401, AT(WindowTextStart));
    return Rtl(cpu, 0xb405);
    }
}

/* $83:B406: Start the text at COLUMN and ROW with the normal palette. The end column becomes
 * exclusive. Falls into WindowTextDraw. */
static RecompReturn WindowTextStart(CpuState *cpu) {
    IncDp(cpu, 0xb406, RIGHT_COLUMN);
    StzDp(cpu, 0xb408, TEXT_OFFSET);
    SetDp(cpu, 0xb40a, TEXT_ATTRIBUTE, TEXT_NORMAL);
    GUEST_CALL(JsrBody(cpu, 0xb40f, WindowTileOffset));
    return WindowTextDraw(cpu);
}

/* $83:B412: X = offset of the next tile. Draw characters until the line is full or a control
 * code comes. $7E and $7F are marks that go above the character that was drawn last. Control
 * codes go through the table at $83:B46A. */
static RecompReturn WindowTextDraw(CpuState *cpu) {
    for (;;) {
        LdyDp(cpu, 0xb412, TEXT_OFFSET);
        LdaDpLongY(cpu, 0xb414, TEXT);
        AndImm(cpu, 0xb416, 0xff);
        CmpImm(cpu, 0xb419, TEXT_CONTROL);
        if (!Bcc(cpu, 0xb41c)) {
            Bra(cpu, 0xb41e);
            goto control_code;
        }
        CmpImm(cpu, 0xb420, MARK_ABOVE);
        if (!Beq(cpu, 0xb423)) {
            CmpImm(cpu, 0xb425, SECOND_MARK_ABOVE);
            if (Bne(cpu, 0xb428)) goto character;
        }
        /* A mark goes one row up and one tile back, and does not move the column. */
        OraDp(cpu, 0xb42a, TEXT_ATTRIBUTE);
        Pha(cpu, 0xb42c);
        Txa(cpu, 0xb42d);
        SubImm(cpu, 0xb42e, ONE_ROW_AND_ONE_TILE);
        Tay(cpu, 0xb432);
        Pla(cpu, 0xb433);
        StaDpLongY(cpu, 0xb434, TILES);
        IncDp(cpu, 0xb436, TEXT_OFFSET);
        Bra(cpu, 0xb438);
        continue;
    character:
        /* A normal character moves one tile to the right. */
        OraDp(cpu, 0xb43a, TEXT_ATTRIBUTE);
        Txy(cpu, 0xb43c);
        StaDpLongY(cpu, 0xb43d, TILES);
        Inx(cpu, 0xb43f);
        Inx(cpu, 0xb440);
        IncDp(cpu, 0xb441, TEXT_OFFSET);
        LdaDp(cpu, 0xb443, COLUMN);
        IncA(cpu, 0xb445);
        StaDp(cpu, 0xb446, COLUMN);
        CmpDp(cpu, 0xb448, RIGHT_COLUMN);
        if (!Bcc(cpu, 0xb44a)) break;
    }
    return JumpAway(cpu, AT(WindowTextNewLine));
control_code:
    /* Codes $F0-$FF: keep the tile offset and jump through the table. */
    StxDp(cpu, 0xb457, TILE_KEPT);
    IncDp(cpu, 0xb459, TEXT_OFFSET);
    Tay(cpu, 0xb45b);
    SubImm(cpu, 0xb45c, TEXT_CONTROL);
    CmpImm(cpu, 0xb460, 0x10);
    while (Bcs(cpu, 0xb463)) {}
    AslA(cpu, 0xb465);
    Tax(cpu, 0xb466);
    return JmpTableAway(cpu, 0xb467, TEXT_CODES);
}

/* $83:B44C: Go on at the left column of the next row. Reached at the end of a line and for
 * the code $FE. */
static RecompReturn WindowTextNewLine(CpuState *cpu) {
    IncDp(cpu, 0xb44c, ROW);
    LdaDp(cpu, 0xb44e, LEFT_COLUMN);
    StaDp(cpu, 0xb450, COLUMN);
    GUEST_CALL(JsrBody(cpu, 0xb452, WindowTileOffset));
    Bra(cpu, 0xb455);
    return JumpAway(cpu, AT(WindowTextDraw));
}

/* $83:B48A: Y = control code $F6-$FD. Take the tile attributes for the next characters from
 * TEXT_PALETTES, then go on. */
static RecompReturn WindowTextPalette(CpuState *cpu) {
    Tya(cpu, 0xb48a);
    SubImm(cpu, 0xb48b, 0xf6);
    LdaWordTable(cpu, 0xb48f, TEXT_PALETTES);
    StaDp(cpu, 0xb495, TEXT_ATTRIBUTE);
    LdxDp(cpu, 0xb497, TILE_KEPT);
    JmpAbs(cpu, 0xb499);
    return WindowTextDraw(cpu);
}

/* $83:B49C: The text is complete (codes $F0-$F5 and $FF). */
static RecompReturn WindowTextEnd(CpuState *cpu) {
    return Rtl(cpu, 0xb49c);
}

/* $83:B49D: Return X = offset in bytes of the tile at COLUMN and ROW. */
static RecompReturn WindowTileOffset(CpuState *cpu) {
    enum { ROW_OFFSET_IN_MAP = 0xb0 };
    LdaDp(cpu, 0xb49d, ROW);
    Xba(cpu, 0xb49f);
    LsrA(cpu, 0xb4a0);
    LsrA(cpu, 0xb4a1);
    StaDp(cpu, 0xb4a2, ROW_OFFSET_IN_MAP);
    LdaDp(cpu, 0xb4a4, COLUMN);
    AslA(cpu, 0xb4a6);
    AddDp(cpu, 0xb4a7, ROW_OFFSET_IN_MAP);
    Tax(cpu, 0xb4aa);
    return Rts(cpu, 0xb4ab);
}

const KdcRoutine kdc_menu_window_routines[] = {
    { 0x83b33d, 3, 0, MenuWindow, RESUMES(0xb3ac) },
    { 0x83b3b4, 3, 0, MenuWindowPrint, RESUMES(0xb405) },
    { 0x83b406, 0, 0, WindowTextStart, NULL },
    { 0x83b412, 0, 0, WindowTextDraw, NULL },
    { 0x83b44c, 0, 0, WindowTextNewLine, NULL },
    { 0x83b48a, 0, 0, WindowTextPalette, NULL },
    { 0x83b49c, 3, 0, WindowTextEnd, NULL },
    { 0x83b49d, 2, 0, WindowTileOffset, NULL },
};
const unsigned kdc_menu_window_routine_count =
    sizeof(kdc_menu_window_routines) / sizeof(kdc_menu_window_routines[0]);
