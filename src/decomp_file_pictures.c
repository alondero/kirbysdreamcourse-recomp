/* The pictures of the save files: formats, conversion, stamps and moving, $81:CF37-$81:DF46
 * in parts.
 *
 * The player draws a picture for each save file. Battery memory keeps it with one bit per
 * pixel, 32 by 24 pixels in $60 bytes, row by row. The outer two pixels on each side are a
 * border: only 28 by 20 pixels can be drawn. There are eleven sources ($81:CFAA): the five
 * files, five ROM pictures for the members who own the ROM records, and one more for the
 * award scene.
 *
 * For the screen PictureExpand makes 12 tiles of 16 colors (4 by 3) with one color each for
 * drawn pixels, empty pixels and the border. The picture being edited exists only in that
 * form, at $39DA, which other code uses for the points of the aim preview (POINT_SCREEN_X).
 * Drawn pixels have color 1, empty ones $A and the border $B, so the lowest bit plane
 * without the border is the saved picture again. An enlarged copy, two by two pixels for
 * each, is made at $3DDA (POINT_ART).
 *
 * Seven more ROM pictures are stamps for the editor (src/decomp_picture_editor.c).
 *
 * docs/file-pictures.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    ENLARGED_PICTURE = 0x3dda, MERGE_BUFFER = 0x6bf0, ICON_SHEET = 0x8bb0,
    STAMP_COUNTER = 0xec7b, MEMBER_PICTURE_BANKS = 0x81cf94,
    SAVED_MEMBER_PICTURES = 0x81cfaa, STAMP_SOURCES = 0x81d107,
    STAMP_TILES = 0x81d115, STAMP_UPLOADS = 0x81d123, STAMP_ICONS = 0x81d2e1,
    ICON_ROWS = 0x81d2ef, ICON_MASKS = 0x81d3af, TOOL_STAMPS = 0x81d528, COLOR_PLANES = 0x81d64e,
    PICTURE_ROWS = 0x81d68e, BORDER_MASKS = 0x81d74e, DOUBLED_BITS = 0x81d8cb,
    ENLARGED_COLUMNS = 0x81d8db, PIXEL_MASKS = 0x81dfd1,
    BLANK_ICONS_PACKED = 0x928fde,          /* the icons of the tool wheel without a stamp */
    EDITOR_UPLOADS = 0xdc2a,                /* what EditorUpload does, by A */

    /* Upload lists. */
    FILE_PICTURES_LIST = 0xcf56,            /* members 0-4 */
    ROM_MEMBER_PICTURES_LIST = 0xcf5f,      /* members 5-9 */
    STAMP_ICONS_LIST = 0xd2d8, EDITED_PICTURE_LIST = 0xdc68, ENLARGED_PICTURE_LIST = 0xdc79,

    /* Direct page. */
    PICTURE_SOURCE = 0x20, PICTURE_SOURCE_BANK = 0x22, PICTURE_TARGET = 0x24,
    PICTURE_TARGET_BANK = 0x26,
    ENLARGE_SOURCE = 0x10, ENLARGE_SOURCE_BANK = 0x12,       /* for PictureEnlarge */
    STAMP_SHIFT_X = 0x00, STAMP_DISTANCE_X = 0x02, STAMP_SHIFT_Y = 0x04, /* for PictureStamp */
    STAMP_SHAPE = 0x08, STAMP_SHAPE_BANK = 0x0a,
    MOVE_X = 0x00, MOVE_Y = 0x02,                            /* for PictureMove */

    /* Values. */
    COLOR_DRAWN = 1, UPLOAD_ENLARGED = 2, LAST_STAMP = 6, COLOR_EMPTY = 0xa, MEMBERS = 0xa,
    COLOR_BORDER = 0xb, PICTURE_BYTES = 0x60, BLANK_PICTURE = 0x3bba,
    BLANK_SAVED_PICTURE = 0x3b5a,

    /* Places in expanded pictures: four tiles to a row, three rows. */
    UPPER_PLANES = 0x10,                    /* bit planes 3 and 4 in a tile */
    NEXT_TILE = 0x20,
    INNER_FIRST_ROW = EDITED_PICTURE + 4,   /* the first row below the border */
    TOP_TILE_END = EDITED_PICTURE + 0xe, MIDDLE_TILE = EDITED_PICTURE + 0x80,
    MIDDLE_TILE_END = EDITED_PICTURE + 0x8e, BOTTOM_TILE = EDITED_PICTURE + 0x100,
    INNER_LAST_ROW = EDITED_PICTURE + 0x10a,
};

static RecompReturn StampIconDraw(CpuState *cpu);
static RecompReturn StampMoveRows(CpuState *cpu);
static RecompReturn StampMoveColumns(CpuState *cpu);
static RecompReturn EditorPictureUpload(CpuState *cpu);
static RecompReturn PictureRowMove(CpuState *cpu);
static RecompReturn PictureColumnMove(CpuState *cpu);
static RecompReturn PictureColumnUp(CpuState *cpu);
static RecompReturn PictureColumnDown(CpuState *cpu);

/* $81:CF37: Expand the pictures of members 0-9 and queue their upload to $1C00 in video
 * memory. */
RecompReturn MemberPicturesUpload(CpuState *cpu) {
    Rep(cpu, 0xcf37, 0x30);
    LdaImm(cpu, 0xcf39, 0);
    do {
        /* Expand each of the ten pictures. */
        Pha(cpu, 0xcf3c);
        GUEST_CALL(JsrBody(cpu, 0xcf3d, MemberPictureExpand));
        Pla(cpu, 0xcf40);
        IncA(cpu, 0xcf41);
        CmpImm(cpu, 0xcf42, MEMBERS);
    } while (Bcc(cpu, 0xcf45));
    /* Upload them in two halves. */
    GUEST_CALL(QueueUpload(cpu, 0xcf47, FILE_PICTURES_LIST));
    GUEST_CALL(QueueUpload(cpu, 0xcf4e, ROM_MEMBER_PICTURES_LIST));
    return Rts(cpu, 0xcf55);
}

/* $81:CF68: A = member. Expand that picture in colors 1, 0 and 2 into its place for
 * MemberPicturesUpload. */
RecompReturn MemberPictureExpand(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xcf68, MemberPicturePointers));
    LdaImm(cpu, 0xcf6c, 1);
    LdxImm(cpu, 0xcf6f, 0);
    LdyImm(cpu, 0xcf72, 2);
    GUEST_CALL(JslBody(cpu, 0xcf75, PictureExpand));
    return Rts(cpu, 0xcf79);
}

/* $81:CF7A: A = member, 0-4 the files, 5-9 the owners of the ROM records, 10 one more. Set
 * PICTURE_SOURCE to the picture and PICTURE_TARGET to the place of its tiles. */
RecompReturn MemberPicturePointers(CpuState *cpu) {
    LdaWordTable(cpu, 0xcf7a, SAVED_MEMBER_PICTURES);
    StaDp(cpu, 0xcf80, PICTURE_SOURCE);
    LdaLongX(cpu, 0xcf82, MEMBER_PICTURE_BANKS);
    StaDp(cpu, 0xcf86, PICTURE_SOURCE_BANK);
    LdaLongX(cpu, 0xcf88, MEMBER_PICTURES);
    StaDp(cpu, 0xcf8c, PICTURE_TARGET);
    SetDp(cpu, 0xcf8e, PICTURE_TARGET_BANK, 0x7e);
    return Rtl(cpu, 0xcf93);
}

/* $81:CFD6: Make the sprites of the seven stamps: small ones for the tool wheel, drawn into
 * a sheet of blank icons, and enlarged ones that show where the stamp will go. */
static RecompReturn StampPicturesUpload(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xcfd6, LAST_STAMP);
    do {
        /* Expand the seven stamps for the icons, on a filled background. */
        Pha(cpu, 0xcfd9);
        LdaWordTable(cpu, 0xcfda, STAMP_SOURCES);
        StaDp(cpu, 0xcfe0, PICTURE_SOURCE);
        SetDp(cpu, 0xcfe2, PICTURE_SOURCE_BANK, 0x81);
        LdaLongX(cpu, 0xcfe7, STAMP_TILES);
        StaDp(cpu, 0xcfeb, PICTURE_TARGET);
        SetDp(cpu, 0xcfed, PICTURE_TARGET_BANK, 0x7e);
        LdaImm(cpu, 0xcff2, 0xe);
        LdxImm(cpu, 0xcff5, 0xd);
        LdyImm(cpu, 0xcff8, 0);
        GUEST_CALL(JslBody(cpu, 0xcffb, PictureExpand));
        Pla(cpu, 0xcfff);
        DecA(cpu, 0xd000);
    } while (Bpl(cpu, 0xd001));
    /* Unpack the sheet of blank icons and draw a stamp on each. */
    LdaImm(cpu, 0xd003, BLANK_ICONS_PACKED >> 16);
    LdxImm(cpu, 0xd006, (uint16_t)BLANK_ICONS_PACKED);
    LdyImm(cpu, 0xd009, ICON_SHEET);
    JSL_AWAY(0xd00c, AT(KdcHleCourseStreamDecode));
    LdaImm(cpu, 0xd010, LAST_STAMP);
    do {
        Pha(cpu, 0xd013);
        LdaWordTable(cpu, 0xd014, STAMP_TILES);
        StaDp(cpu, 0xd01a, PICTURE_SOURCE);
        SetDp(cpu, 0xd01c, PICTURE_SOURCE_BANK, 0x7e);
        LdaLongX(cpu, 0xd021, STAMP_ICONS);
        StaDp(cpu, 0xd025, PICTURE_TARGET);
        SetDp(cpu, 0xd027, PICTURE_TARGET_BANK, 0x7e);
        GUEST_CALL(JsrBody(cpu, 0xd02c, StampIconDraw));
        Pla(cpu, 0xd02f);
        DecA(cpu, 0xd030);
    } while (Bpl(cpu, 0xd031));
    /* Upload the sheet. */
    GUEST_CALL(QueueUpload(cpu, 0xd033, STAMP_ICONS_LIST));
    LdaImm(cpu, 0xd03a, LAST_STAMP);
    do {
        /* Expand the stamps again, on a transparent background. */
        Pha(cpu, 0xd03d);
        LdaWordTable(cpu, 0xd03e, STAMP_SOURCES);
        StaDp(cpu, 0xd044, PICTURE_SOURCE);
        SetDp(cpu, 0xd046, PICTURE_SOURCE_BANK, 0x81);
        LdaLongX(cpu, 0xd04b, STAMP_TILES);
        StaDp(cpu, 0xd04f, PICTURE_TARGET);
        SetDp(cpu, 0xd051, PICTURE_TARGET_BANK, 0x7e);
        LdaImm(cpu, 0xd056, 0xe);
        LdxImm(cpu, 0xd059, 0);
        LdyImm(cpu, 0xd05c, 0);
        GUEST_CALL(JslBody(cpu, 0xd05f, PictureExpand));
        Pla(cpu, 0xd063);
        DecA(cpu, 0xd064);
    } while (Bpl(cpu, 0xd065));
    /* Enlarge each and upload it with its own list. */
    StzAbs(cpu, 0xd067, STAMP_COUNTER);
    do {
        LdxAbs(cpu, 0xd06a, STAMP_COUNTER);
        LdaLongX(cpu, 0xd06d, STAMP_TILES);
        StaDp(cpu, 0xd071, ENLARGE_SOURCE);
        SetDp(cpu, 0xd073, ENLARGE_SOURCE_BANK, 0x7e);
        GUEST_CALL(JsrBody(cpu, 0xd078, PictureEnlarge));
        LdxAbs(cpu, 0xd07b, STAMP_COUNTER);
        LdaLongX(cpu, 0xd07e, STAMP_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xd082, AT(KdcHleUploadListQueue)));
        LdaAbs(cpu, 0xd086, STAMP_COUNTER);
        IncA(cpu, 0xd089);
        IncA(cpu, 0xd08a);
        StaAbs(cpu, 0xd08b, STAMP_COUNTER);
        CmpImm(cpu, 0xd08e, 0xe);
    } while (Bcc(cpu, 0xd091));
    return Rts(cpu, 0xd093);
    }
}

/* $81:D094: Draw the expanded picture at PICTURE_SOURCE over the icon at PICTURE_TARGET: the
 * middle 20 rows, without the pixels at the sides. */
static RecompReturn StampIconDraw(CpuState *cpu) {
    enum { SOURCE_ROW = 0x00, SOURCE_ROW_UPPER = 0x02, ICON_ROW = 0x04, ICON_ROW_UPPER = 0x06,
           PLANES = 0x08, PIXEL_MASK = 0x1c, ROW_WORD = 0xba };
    /* ROW_WORD counts the words of the row tables, X the bytes of the mask. Both start at
     * the third row. */
    LdxImm(cpu, 0xd094, 8);
    Txa(cpu, 0xd097);
    AslA(cpu, 0xd098);
    StaDp(cpu, 0xd099, ROW_WORD);
    do {
        Phx(cpu, 0xd09b);
        LdaLongX(cpu, 0xd09c, ICON_MASKS);
        StaDp(cpu, 0xd0a0, PIXEL_MASK);
        /* The row in both halves of the source tile and of the icon. */
        LdxDp(cpu, 0xd0a2, ROW_WORD);
        LdaLongX(cpu, 0xd0a4, PICTURE_ROWS);
        StaDp(cpu, 0xd0a8, SOURCE_ROW);
        Tay(cpu, 0xd0aa);
        AddImm(cpu, 0xd0ab, 0x10);
        StaDp(cpu, 0xd0af, SOURCE_ROW_UPPER);
        LdaLongX(cpu, 0xd0b1, ICON_ROWS);
        StaDp(cpu, 0xd0b5, ICON_ROW);
        AddImm(cpu, 0xd0b7, 0x10);
        StaDp(cpu, 0xd0bb, ICON_ROW_UPPER);
        /* The four bit planes of the source, through the mask. */
        Sep(cpu, 0xd0bd, 0x20);
        LdaDpLongY(cpu, 0xd0bf, PICTURE_SOURCE);
        AndDp(cpu, 0xd0c1, PIXEL_MASK);
        StaDp(cpu, 0xd0c3, PLANES);
        Iny(cpu, 0xd0c5);
        LdaDpLongY(cpu, 0xd0c6, PICTURE_SOURCE);
        AndDp(cpu, 0xd0c8, PIXEL_MASK);
        StaDp(cpu, 0xd0ca, PLANES + 1);
        LdyDp(cpu, 0xd0cc, SOURCE_ROW_UPPER);
        LdaDpLongY(cpu, 0xd0ce, PICTURE_SOURCE);
        AndDp(cpu, 0xd0d0, PIXEL_MASK);
        StaDp(cpu, 0xd0d2, PLANES + 2);
        Iny(cpu, 0xd0d4);
        LdaDpLongY(cpu, 0xd0d5, PICTURE_SOURCE);
        AndDp(cpu, 0xd0d7, PIXEL_MASK);
        StaDp(cpu, 0xd0d9, PLANES + 3);
        /* Add them to the icon. */
        LdyDp(cpu, 0xd0db, ICON_ROW);
        LdaDpLongY(cpu, 0xd0dd, PICTURE_TARGET);
        OraDp(cpu, 0xd0df, PLANES);
        StaDpLongY(cpu, 0xd0e1, PICTURE_TARGET);
        Iny(cpu, 0xd0e3);
        LdaDpLongY(cpu, 0xd0e4, PICTURE_TARGET);
        OraDp(cpu, 0xd0e6, PLANES + 1);
        StaDpLongY(cpu, 0xd0e8, PICTURE_TARGET);
        LdyDp(cpu, 0xd0ea, ICON_ROW_UPPER);
        LdaDpLongY(cpu, 0xd0ec, PICTURE_TARGET);
        OraDp(cpu, 0xd0ee, PLANES + 2);
        StaDpLongY(cpu, 0xd0f0, PICTURE_TARGET);
        Iny(cpu, 0xd0f2);
        LdaDpLongY(cpu, 0xd0f3, PICTURE_TARGET);
        OraDp(cpu, 0xd0f5, PLANES + 3);
        StaDpLongY(cpu, 0xd0f7, PICTURE_TARGET);
        Rep(cpu, 0xd0f9, 0x20);
        IncDp(cpu, 0xd0fb, ROW_WORD);
        IncDp(cpu, 0xd0fd, ROW_WORD);
        Plx(cpu, 0xd0ff);
        Inx(cpu, 0xd100);
        CpxImm(cpu, 0xd101, 0x58);
    } while (Bcc(cpu, 0xd104));
    return Rts(cpu, 0xd106);
}

/* $81:D40F: Put the stamp of the current tool into the edited picture, centered on the
 * cursor. Pixels are only added. Takes three frames and uploads the result. */
static RecompReturn PictureStamp(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Pixels from the middle to the cursor, sideways, also without the sign; the same in
     * rows. */
    LdaAbs(cpu, 0xd40f, CURSOR_X);
    LsrA(cpu, 0xd412);
    SubImm(cpu, 0xd413, 0xf);
    StaDp(cpu, 0xd417, STAMP_SHIFT_X);
    if (!Bpl(cpu, 0xd419)) {
        EorImm(cpu, 0xd41b, 0xffff);
        IncA(cpu, 0xd41e);
    }
    StaDp(cpu, 0xd41f, STAMP_DISTANCE_X);
    LdaAbs(cpu, 0xd421, CURSOR_Y);
    LsrA(cpu, 0xd424);
    SubImm(cpu, 0xd425, 0xc);
    StaDp(cpu, 0xd429, STAMP_SHIFT_Y);
    /* Move the stamp in an empty buffer. */
    LdaImm(cpu, 0xd42b, 0);
    Tax(cpu, 0xd42e);
    do {
        StaAbsX(cpu, 0xd42f, STAMP_BUFFER);
        Inx(cpu, 0xd432);
        Inx(cpu, 0xd433);
        CpxImm(cpu, 0xd434, PICTURE_BYTES);
    } while (Bcc(cpu, 0xd437));
    LdaAbs(cpu, 0xd439, TOOL);
    LdaWordTable(cpu, 0xd43c, TOOL_STAMPS);
    StaDp(cpu, 0xd442, STAMP_SHAPE);
    SetDp(cpu, 0xd444, STAMP_SHAPE_BANK, 0x81);
    GUEST_CALL(JsrBody(cpu, 0xd449, StampMoveRows));
    GUEST_CALL(JsrBody(cpu, 0xd44c, StampMoveColumns));
    /* Reduce the edited picture to the same format. */
    SetDp(cpu, 0xd44f, PICTURE_TARGET, MERGE_BUFFER);
    SetDp(cpu, 0xd454, PICTURE_TARGET_BANK, 0x7e);
    GUEST_CALL(JsrBody(cpu, 0xd459, PictureReduce));
    JSL_AWAY(0xd45c, AT(KdcFlowFrameStep));
    /* Join the two. */
    LdxImm(cpu, 0xd460, 0);
    do {
        LdaAbsX(cpu, 0xd463, STAMP_BUFFER);
        OraAbsX(cpu, 0xd466, MERGE_BUFFER);
        StaAbsX(cpu, 0xd469, MERGE_BUFFER);
        Inx(cpu, 0xd46c);
        Inx(cpu, 0xd46d);
        CpxImm(cpu, 0xd46e, PICTURE_BYTES);
    } while (Bcc(cpu, 0xd471));
    /* That is the new edited picture. */
    SetDp(cpu, 0xd473, PICTURE_SOURCE, MERGE_BUFFER);
    SetDp(cpu, 0xd478, PICTURE_TARGET, EDITED_PICTURE);
    SetDp(cpu, 0xd47d, PICTURE_TARGET_BANK, 0x7e);
    StaDp(cpu, 0xd482, PICTURE_SOURCE_BANK);
    LdaImm(cpu, 0xd484, COLOR_DRAWN);
    LdxImm(cpu, 0xd487, COLOR_EMPTY);
    LdyImm(cpu, 0xd48a, COLOR_BORDER);
    GUEST_CALL(JslBody(cpu, 0xd48d, PictureExpand));
    JSL_AWAY(0xd491, AT(KdcFlowFrameStep));
    /* Show it enlarged. */
    SetDp(cpu, 0xd495, ENLARGE_SOURCE, EDITED_PICTURE);
    SetDp(cpu, 0xd49a, ENLARGE_SOURCE_BANK, 0x7e);
    GUEST_CALL(JsrBody(cpu, 0xd49f, PictureEnlarge));
    LdaImm(cpu, 0xd4a2, UPLOAD_ENLARGED);
    JSL_AWAY(0xd4a5, AT(EditorUpload));
    return Rts(cpu, 0xd4a9);
    }
}

/* $81:D4AA: Copy the stamp at STAMP_SHAPE to STAMP_BUFFER, moved down by STAMP_SHIFT_Y rows,
 * up if negative. What leaves the 20 rows is lost. */
static RecompReturn StampMoveRows(CpuState *cpu) {
    /* X = target row, Y = source row, both from the third on, four bytes each. */
    LdaDp(cpu, 0xd4aa, STAMP_SHIFT_Y);
    if (!Bmi(cpu, 0xd4ac)) {
        AslA(cpu, 0xd4ae);
        AslA(cpu, 0xd4af);
        AddImm(cpu, 0xd4b0, 8);
        Tax(cpu, 0xd4b4);
        LdyImm(cpu, 0xd4b5, 8);
        Bra(cpu, 0xd4b8);
    } else {
        EorImm(cpu, 0xd4ba, 0xffff);
        IncA(cpu, 0xd4bd);
        AslA(cpu, 0xd4be);
        AslA(cpu, 0xd4bf);
        AddImm(cpu, 0xd4c0, 8);
        Tay(cpu, 0xd4c4);
        LdxImm(cpu, 0xd4c5, 8);
    }
    do {
        /* Copy until one of them reaches the lower border. */
        LdaDpLongY(cpu, 0xd4c8, STAMP_SHAPE);
        StaAbsX(cpu, 0xd4ca, STAMP_BUFFER);
        Iny(cpu, 0xd4cd);
        Iny(cpu, 0xd4ce);
        CpyImm(cpu, 0xd4cf, 0x58);
        if (Bcs(cpu, 0xd4d2)) break;
        Inx(cpu, 0xd4d4);
        Inx(cpu, 0xd4d5);
        CpxImm(cpu, 0xd4d6, 0x58);
    } while (Bcc(cpu, 0xd4d9));
    return Rts(cpu, 0xd4db);
}

/* $81:D4DC: Move the stamp in STAMP_BUFFER sideways by STAMP_DISTANCE_X pixels, left if
 * STAMP_SHIFT_X is negative, otherwise right, and clear the border. */
static RecompReturn StampMoveColumns(CpuState *cpu) {
    enum { ROW_LEFT_HALF = 0x06 };
    LdaDp(cpu, 0xd4dc, STAMP_DISTANCE_X);
    if (!Bne(cpu, 0xd4de)) return Rts(cpu, 0xd4e0);
    LdxImm(cpu, 0xd4e1, 8);
    do {
        /* A row of 32 pixels, in ROW_LEFT_HALF and A with the high byte first. */
        LdyDp(cpu, 0xd4e4, STAMP_DISTANCE_X);
        LdaDp(cpu, 0xd4e6, STAMP_SHIFT_X);
        if (!Bpl(cpu, 0xd4e8)) {
            /* To the left. */
            LdaAbsX(cpu, 0xd4ea, STAMP_BUFFER);
            Xba(cpu, 0xd4ed);
            StaDp(cpu, 0xd4ee, ROW_LEFT_HALF);
            LdaAbsX(cpu, 0xd4f0, STAMP_BUFFER + 2);
            Xba(cpu, 0xd4f3);
            do {
                AslA(cpu, 0xd4f4);
                RolDp(cpu, 0xd4f5, ROW_LEFT_HALF);
                Dey(cpu, 0xd4f7);
            } while (Bne(cpu, 0xd4f8));
            Bra(cpu, 0xd4fa);
        } else {
            /* To the right. */
            LdyDp(cpu, 0xd4fc, STAMP_DISTANCE_X);
            LdaAbsX(cpu, 0xd4fe, STAMP_BUFFER);
            Xba(cpu, 0xd501);
            StaDp(cpu, 0xd502, ROW_LEFT_HALF);
            LdaAbsX(cpu, 0xd504, STAMP_BUFFER + 2);
            Xba(cpu, 0xd507);
            do {
                LsrDp(cpu, 0xd508, ROW_LEFT_HALF);
                RorA(cpu, 0xd50a);
                Dey(cpu, 0xd50b);
            } while (Bne(cpu, 0xd50c));
        }
        /* Clear the border and put the row back. */
        AndImm(cpu, 0xd50e, 0xfffc);
        Xba(cpu, 0xd511);
        StaAbsX(cpu, 0xd512, STAMP_BUFFER + 2);
        LdaDp(cpu, 0xd515, ROW_LEFT_HALF);
        AndImm(cpu, 0xd517, 0x3fff);
        Xba(cpu, 0xd51a);
        StaAbsX(cpu, 0xd51b, STAMP_BUFFER);
        for (unsigned i = 0; i < 4; ++i)
            Inx(cpu, (uint16_t)(0xd51e + i));
        CpxImm(cpu, 0xd522, 0x58);
    } while (Bcc(cpu, 0xd525));
    return Rts(cpu, 0xd527);
}

/* $81:D538: Reduce the 12 tiles at PICTURE_SOURCE to four colors, by copying the first two
 * bit planes of each to PICTURE_TARGET. */
RecompReturn PictureToFourColors(CpuState *cpu) {
    LdxImm(cpu, 0xd538, 0xc);
    do {
        /* 16 of the 32 bytes of a tile. */
        LdyImm(cpu, 0xd53b, 0xe);
        do {
            LdaDpLongY(cpu, 0xd53e, PICTURE_SOURCE);
            StaDpLongY(cpu, 0xd540, PICTURE_TARGET);
            Dey(cpu, 0xd542);
            Dey(cpu, 0xd543);
        } while (Bpl(cpu, 0xd544));
        LdaDp(cpu, 0xd546, PICTURE_SOURCE);
        AddImm(cpu, 0xd548, 0x20);
        StaDp(cpu, 0xd54c, PICTURE_SOURCE);
        LdaDp(cpu, 0xd54e, PICTURE_TARGET);
        AddImm(cpu, 0xd550, 0x10);
        StaDp(cpu, 0xd554, PICTURE_TARGET);
        Dex(cpu, 0xd556);
    } while (Bne(cpu, 0xd557));
    return Rtl(cpu, 0xd559);
}

/* $81:D55A: Turn the saved picture at PICTURE_SOURCE into 12 tiles of 16 colors at
 * PICTURE_TARGET. A = color of drawn pixels, X = color of empty ones, Y = color of the
 * border. The source pointer moves behind the picture. */
RecompReturn PictureExpand(CpuState *cpu) {
    enum { DRAWN_COLOR = 0x00, EMPTY_COLOR = 0x08, BORDER_COLOR = 0x10, DRAWN_PIXELS = 0x18,
           EMPTY_PIXELS = 0x1a, BORDER_PIXELS = 0x1c, INNER_PIXELS = 0x1e, COMBINED = 0x28,
           UPPER_ROW = 0x2a };
    /* The four planes of the three colors, a word for each plane. */
    Sep(cpu, 0xd55a, 0x20);
    Phx(cpu, 0xd55c);
    AslA(cpu, 0xd55d);
    AslA(cpu, 0xd55e);
    Tax(cpu, 0xd55f);
    for (unsigned i = 0; i < 4; ++i) {
        LdaLongX(cpu, (uint16_t)(0xd560 + 6 * i), (uint32_t)(COLOR_PLANES + i));
        StaDp(cpu, (uint16_t)(0xd564 + 6 * i), (uint16_t)(DRAWN_COLOR + 2 * i));
    }
    Plx(cpu, 0xd578);
    Txa(cpu, 0xd579);
    AslA(cpu, 0xd57a);
    AslA(cpu, 0xd57b);
    Tax(cpu, 0xd57c);
    for (unsigned i = 0; i < 4; ++i) {
        LdaLongX(cpu, (uint16_t)(0xd57d + 6 * i), (uint32_t)(COLOR_PLANES + i));
        StaDp(cpu, (uint16_t)(0xd581 + 6 * i), (uint16_t)(EMPTY_COLOR + 2 * i));
    }
    Tya(cpu, 0xd595);
    AslA(cpu, 0xd596);
    AslA(cpu, 0xd597);
    Tax(cpu, 0xd598);
    for (unsigned i = 0; i < 4; ++i) {
        LdaLongX(cpu, (uint16_t)(0xd599 + 6 * i), (uint32_t)(COLOR_PLANES + i));
        StaDp(cpu, (uint16_t)(0xd59d + 6 * i), (uint16_t)(BORDER_COLOR + 2 * i));
    }
    Rep(cpu, 0xd5b1, 0x20);
    /* Each byte of the picture: eight pixels of a row. */
    LdxImm(cpu, 0xd5b3, 0);
    for (;;) {
        Txy(cpu, 0xd5b6);
        Txa(cpu, 0xd5b7);
        LdaWordTable(cpu, 0xd5b8, PICTURE_ROWS);
        Tyx(cpu, 0xd5be);
        Tay(cpu, 0xd5bf);
        AddImm(cpu, 0xd5c0, 0x10);
        StaDp(cpu, 0xd5c4, UPPER_ROW);
        Sep(cpu, 0xd5c6, 0x20);
        /* Combine drawn pixels, empty ones and the border for the first plane. */
        LdaDpLong(cpu, 0xd5c8, PICTURE_SOURCE);
        StaDp(cpu, 0xd5ca, DRAWN_PIXELS);
        AndDp(cpu, 0xd5cc, DRAWN_COLOR);
        StaDp(cpu, 0xd5ce, COMBINED);
        LdaDp(cpu, 0xd5d0, DRAWN_PIXELS);
        EorImm(cpu, 0xd5d2, 0xff);
        StaDp(cpu, 0xd5d4, EMPTY_PIXELS);
        AndDp(cpu, 0xd5d6, EMPTY_COLOR);
        OraDp(cpu, 0xd5d8, COMBINED);
        StaDp(cpu, 0xd5da, COMBINED);
        LdaLongX(cpu, 0xd5dc, BORDER_MASKS);
        StaDp(cpu, 0xd5e0, BORDER_PIXELS);
        EorImm(cpu, 0xd5e2, 0xff);
        StaDp(cpu, 0xd5e4, INNER_PIXELS);
        LdaDp(cpu, 0xd5e6, COMBINED);
        AndDp(cpu, 0xd5e8, INNER_PIXELS);
        StaDp(cpu, 0xd5ea, COMBINED);
        LdaDp(cpu, 0xd5ec, BORDER_PIXELS);
        AndDp(cpu, 0xd5ee, BORDER_COLOR);
        OraDp(cpu, 0xd5f0, COMBINED);
        StaDpLongY(cpu, 0xd5f2, PICTURE_TARGET);
        /* The second plane. */
        Iny(cpu, 0xd5f4);
        LdaDp(cpu, 0xd5f5, DRAWN_PIXELS);
        AndDp(cpu, 0xd5f7, DRAWN_COLOR + 2);
        StaDp(cpu, 0xd5f9, COMBINED);
        LdaDp(cpu, 0xd5fb, EMPTY_PIXELS);
        AndDp(cpu, 0xd5fd, EMPTY_COLOR + 2);
        OraDp(cpu, 0xd5ff, COMBINED);
        AndDp(cpu, 0xd601, INNER_PIXELS);
        StaDp(cpu, 0xd603, COMBINED);
        LdaDp(cpu, 0xd605, BORDER_PIXELS);
        AndDp(cpu, 0xd607, BORDER_COLOR + 2);
        OraDp(cpu, 0xd609, COMBINED);
        StaDpLongY(cpu, 0xd60b, PICTURE_TARGET);
        /* The third and fourth are 16 bytes further. */
        LdyDp(cpu, 0xd60d, UPPER_ROW);
        LdaDp(cpu, 0xd60f, DRAWN_PIXELS);
        AndDp(cpu, 0xd611, DRAWN_COLOR + 4);
        StaDp(cpu, 0xd613, COMBINED);
        LdaDp(cpu, 0xd615, EMPTY_PIXELS);
        AndDp(cpu, 0xd617, EMPTY_COLOR + 4);
        OraDp(cpu, 0xd619, COMBINED);
        AndDp(cpu, 0xd61b, INNER_PIXELS);
        StaDp(cpu, 0xd61d, COMBINED);
        LdaDp(cpu, 0xd61f, BORDER_PIXELS);
        AndDp(cpu, 0xd621, BORDER_COLOR + 4);
        OraDp(cpu, 0xd623, COMBINED);
        StaDpLongY(cpu, 0xd625, PICTURE_TARGET);
        Iny(cpu, 0xd627);
        LdaDp(cpu, 0xd628, DRAWN_PIXELS);
        AndDp(cpu, 0xd62a, DRAWN_COLOR + 6);
        StaDp(cpu, 0xd62c, COMBINED);
        LdaDp(cpu, 0xd62e, EMPTY_PIXELS);
        AndDp(cpu, 0xd630, EMPTY_COLOR + 6);
        OraDp(cpu, 0xd632, COMBINED);
        AndDp(cpu, 0xd634, INNER_PIXELS);
        StaDp(cpu, 0xd636, COMBINED);
        LdaDp(cpu, 0xd638, BORDER_PIXELS);
        AndDp(cpu, 0xd63a, BORDER_COLOR + 6);
        OraDp(cpu, 0xd63c, COMBINED);
        StaDpLongY(cpu, 0xd63e, PICTURE_TARGET);
        /* Next byte. */
        Rep(cpu, 0xd640, 0x20);
        IncDp(cpu, 0xd642, PICTURE_SOURCE);
        Inx(cpu, 0xd644);
        CpxImm(cpu, 0xd645, PICTURE_BYTES);
        if (Bcs(cpu, 0xd648)) break;
        JmpAbs(cpu, 0xd64a);
    }
    return Rtl(cpu, 0xd64d);
}

/* $81:D7AE: Write the edited picture to the file in use. */
RecompReturn PictureSave(CpuState *cpu) {
    LdaAbs(cpu, 0xd7ae, SAVE_MEMBER);
    LdaWordTable(cpu, 0xd7b1, PICTURE_OFFSETS);
    AddImm(cpu, 0xd7b7, (uint16_t)SAVED_PICTURE);
    StaDp(cpu, 0xd7bb, PICTURE_TARGET);
    SetDp(cpu, 0xd7bd, PICTURE_TARGET_BANK, SAVE_MEMORY >> 16);
    return PictureReduce(cpu);
}

/* $81:D7C2: Turn the edited picture back into one bit per pixel, with an empty border, at
 * PICTURE_TARGET. */
RecompReturn PictureReduce(CpuState *cpu) {
    enum { PICTURE_BYTE = 0xba };
    StzDp(cpu, 0xd7c2, PICTURE_BYTE);
    do {
        /* The lowest plane has the drawn pixels; mask the border out. */
        LdaDp(cpu, 0xd7c4, PICTURE_BYTE);
        LdaWordTable(cpu, 0xd7c6, PICTURE_ROWS);
        Tay(cpu, 0xd7cc);
        Sep(cpu, 0xd7cd, 0x20);
        LdxDp(cpu, 0xd7cf, PICTURE_BYTE);
        LdaLongX(cpu, 0xd7d1, BORDER_MASKS);
        EorImm(cpu, 0xd7d5, 0xff);
        AndAbsY(cpu, 0xd7d7, EDITED_PICTURE);
        LdyDp(cpu, 0xd7da, PICTURE_BYTE);
        StaDpLongY(cpu, 0xd7dc, PICTURE_TARGET);
        Rep(cpu, 0xd7de, 0x20);
        IncDp(cpu, 0xd7e0, PICTURE_BYTE);
        LdaDp(cpu, 0xd7e2, PICTURE_BYTE);
        CmpImm(cpu, 0xd7e4, PICTURE_BYTES);
    } while (Bcc(cpu, 0xd7e7));
    return Rts(cpu, 0xd7e9);
}

/* $81:D7EA: Enlarge the picture being edited; see PictureEnlarge. */
RecompReturn EditedPictureEnlarge(CpuState *cpu) {
    SetDp(cpu, 0xd7ea, ENLARGE_SOURCE, EDITED_PICTURE);
    SetDp(cpu, 0xd7ef, ENLARGE_SOURCE_BANK, 0x7e);
    return PictureEnlarge(cpu);
}

/* $81:D7F4: Double the 12 tiles at ENLARGE_SOURCE in both directions and put them at
 * ENLARGED_PICTURE, as rows of tiles for 64 by 48 pixels. */
RecompReturn PictureEnlarge(CpuState *cpu) {
    enum { ROW_PAIR = 0x00, BYTE_NUMBER = 0x02, TILE_ROW = 0x04, LEFT_HALF = 0x08,
           RIGHT_HALF = 0x0c, UPPER_ROW = 0x14 };
    /* ROW_PAIR: 0, 2, 4, 6, the target row pair in a tile; TILE_ROW: offset of the target
     * tile row. LEFT_HALF and RIGHT_HALF: a doubled byte for each of the four planes. */
    StzDp(cpu, 0xd7f4, ROW_PAIR);
    StzDp(cpu, 0xd7f6, BYTE_NUMBER);
    StzDp(cpu, 0xd7f8, TILE_ROW);
    LdyImm(cpu, 0xd7fa, 0);
    for (;;) {
        Phy(cpu, 0xd7fd);
        Tya(cpu, 0xd7fe);
        LdaWordTable(cpu, 0xd7ff, PICTURE_ROWS);
        Tay(cpu, 0xd805);
        AddImm(cpu, 0xd806, 0x10);
        StaDp(cpu, 0xd80a, UPPER_ROW);
        LdaImm(cpu, 0xd80c, 0);
        /* Double the bits of both halves of the byte, for all four planes. */
        Sep(cpu, 0xd80f, 0x20);
        LdaDpLongY(cpu, 0xd811, ENLARGE_SOURCE);
        for (unsigned i = 0; i < 4; ++i)
            LsrA(cpu, (uint16_t)(0xd813 + i));
        Tax(cpu, 0xd817);
        LdaLongX(cpu, 0xd818, DOUBLED_BITS);
        StaDp(cpu, 0xd81c, LEFT_HALF);
        LdaDpLongY(cpu, 0xd81e, ENLARGE_SOURCE);
        AndImm(cpu, 0xd820, 0xf);
        Tax(cpu, 0xd822);
        LdaLongX(cpu, 0xd823, DOUBLED_BITS);
        StaDp(cpu, 0xd827, RIGHT_HALF);
        Iny(cpu, 0xd829);
        LdaDpLongY(cpu, 0xd82a, ENLARGE_SOURCE);
        for (unsigned i = 0; i < 4; ++i)
            LsrA(cpu, (uint16_t)(0xd82c + i));
        Tax(cpu, 0xd830);
        LdaLongX(cpu, 0xd831, DOUBLED_BITS);
        StaDp(cpu, 0xd835, LEFT_HALF + 1);
        LdaDpLongY(cpu, 0xd837, ENLARGE_SOURCE);
        AndImm(cpu, 0xd839, 0xf);
        Tax(cpu, 0xd83b);
        LdaLongX(cpu, 0xd83c, DOUBLED_BITS);
        StaDp(cpu, 0xd840, RIGHT_HALF + 1);
        LdyDp(cpu, 0xd842, UPPER_ROW);
        LdaDpLongY(cpu, 0xd844, ENLARGE_SOURCE);
        for (unsigned i = 0; i < 4; ++i)
            LsrA(cpu, (uint16_t)(0xd846 + i));
        Tax(cpu, 0xd84a);
        LdaLongX(cpu, 0xd84b, DOUBLED_BITS);
        StaDp(cpu, 0xd84f, LEFT_HALF + 2);
        LdaDpLongY(cpu, 0xd851, ENLARGE_SOURCE);
        AndImm(cpu, 0xd853, 0xf);
        Tax(cpu, 0xd855);
        LdaLongX(cpu, 0xd856, DOUBLED_BITS);
        StaDp(cpu, 0xd85a, RIGHT_HALF + 2);
        Iny(cpu, 0xd85c);
        LdaDpLongY(cpu, 0xd85d, ENLARGE_SOURCE);
        for (unsigned i = 0; i < 4; ++i)
            LsrA(cpu, (uint16_t)(0xd85f + i));
        Tax(cpu, 0xd863);
        LdaLongX(cpu, 0xd864, DOUBLED_BITS);
        StaDp(cpu, 0xd868, LEFT_HALF + 3);
        LdaDpLongY(cpu, 0xd86a, ENLARGE_SOURCE);
        AndImm(cpu, 0xd86c, 0xf);
        Tax(cpu, 0xd86e);
        LdaLongX(cpu, 0xd86f, DOUBLED_BITS);
        StaDp(cpu, 0xd873, RIGHT_HALF + 3);
        Rep(cpu, 0xd875, 0x20);
        /* Write the left and right half, each on two rows. */
        LdxDp(cpu, 0xd877, ROW_PAIR);
        LdaDp(cpu, 0xd879, BYTE_NUMBER);
        AndImm(cpu, 0xd87b, 0xc);
        AddLongX(cpu, 0xd87e, ENLARGED_COLUMNS);
        AddDp(cpu, 0xd883, TILE_ROW);
        Tax(cpu, 0xd886);
        LdaDp(cpu, 0xd887, LEFT_HALF);
        StaAbsX(cpu, 0xd889, ENLARGED_PICTURE);
        StaAbsX(cpu, 0xd88c, ENLARGED_PICTURE + 2);
        LdaDp(cpu, 0xd88f, RIGHT_HALF);
        StaAbsX(cpu, 0xd891, ENLARGED_PICTURE + NEXT_TILE);
        StaAbsX(cpu, 0xd894, ENLARGED_PICTURE + NEXT_TILE + 2);
        LdaDp(cpu, 0xd897, LEFT_HALF + 2);
        StaAbsX(cpu, 0xd899, ENLARGED_PICTURE + UPPER_PLANES);
        StaAbsX(cpu, 0xd89c, ENLARGED_PICTURE + UPPER_PLANES + 2);
        LdaDp(cpu, 0xd89f, RIGHT_HALF + 2);
        StaAbsX(cpu, 0xd8a1, ENLARGED_PICTURE + NEXT_TILE + UPPER_PLANES);
        StaAbsX(cpu, 0xd8a4, ENLARGED_PICTURE + NEXT_TILE + UPPER_PLANES + 2);
        /* The next four bytes are a row below. */
        LdaDp(cpu, 0xd8a7, ROW_PAIR);
        IncA(cpu, 0xd8a9);
        IncA(cpu, 0xd8aa);
        AndImm(cpu, 0xd8ab, 7);
        StaDp(cpu, 0xd8ae, ROW_PAIR);
        IncDp(cpu, 0xd8b0, BYTE_NUMBER);
        LdaDp(cpu, 0xd8b2, BYTE_NUMBER);
        for (unsigned i = 0; i < 4; ++i)
            LsrA(cpu, (uint16_t)(0xd8b4 + i));
        Xba(cpu, 0xd8b8);
        AndImm(cpu, 0xd8b9, 0xff00);
        StaDp(cpu, 0xd8bc, TILE_ROW);
        Ply(cpu, 0xd8be);
        Iny(cpu, 0xd8bf);
        CpyImm(cpu, 0xd8c0, PICTURE_BYTES);
        if (Bcs(cpu, 0xd8c3)) break;
        JmpAbs(cpu, 0xd8c5);
    }
    Rep(cpu, 0xd8c8, 0x20);
    return Rts(cpu, 0xd8ca);
}

/* $81:DC20: A = 0: load the picture of the file in use into the editor and upload it; 1:
 * upload the edited picture; 2: upload its enlarged copy. */
static RecompReturn EditorUpload(CpuState *cpu) {
    CmpImm(cpu, 0xdc20, 3);
    while (Bcs(cpu, 0xdc23)) {}
    AslA(cpu, 0xdc25);
    Tax(cpu, 0xdc26);
    return JmpTableAway(cpu, 0xdc27, EDITOR_UPLOADS);
}

/* $81:DC30: Expand the picture of the file in use as the edited picture, then upload it. */
static RecompReturn EditorPictureLoad(CpuState *cpu) {
    /* The multiplier gives the offset, $60 bytes per file. */
    LdaAbs(cpu, 0xdc30, SAVE_MEMBER);
    OraImm(cpu, 0xdc33, 0x6000);
    StaLong(cpu, 0xdc36, WRMPYA);
    SetDp(cpu, 0xdc3a, PICTURE_SOURCE_BANK, SAVE_MEMORY >> 16);
    LdaImm(cpu, 0xdc3f, (uint16_t)SAVED_PICTURE);
    AddLong(cpu, 0xdc42, RDMPYL);
    StaDp(cpu, 0xdc47, PICTURE_SOURCE);
    SetDp(cpu, 0xdc49, PICTURE_TARGET_BANK, 0x7e);
    SetDp(cpu, 0xdc4e, PICTURE_TARGET, EDITED_PICTURE);
    LdaImm(cpu, 0xdc53, COLOR_DRAWN);
    LdxImm(cpu, 0xdc56, COLOR_EMPTY);
    LdyImm(cpu, 0xdc59, COLOR_BORDER);
    GUEST_CALL(JslBody(cpu, 0xdc5c, PictureExpand));
    return EditorPictureUpload(cpu);
}

/* $81:DC60: Queue the upload of the edited picture to $3A00 in video memory. */
static RecompReturn EditorPictureUpload(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xdc60, EDITED_PICTURE_LIST));
    return Rtl(cpu, 0xdc67);
}

/* $81:DC71: Queue the upload of the enlarged picture to $3AC0 in video memory. */
static RecompReturn EditorEnlargedUpload(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xdc71, ENLARGED_PICTURE_LIST));
    return Rtl(cpu, 0xdc78);
}

/* $81:DC82: Make an expanded picture without a drawn pixel, BLANK_PICTURE. The editor copies it to
 * clear the picture. */
RecompReturn EditorBlankPicture(CpuState *cpu) {
    /* An empty saved picture, then its expanded form. */
    LdyImm(cpu, 0xdc82, 0x30);
    LdxImm(cpu, 0xdc85, BLANK_SAVED_PICTURE - EDITED_PICTURE);
    LdaImm(cpu, 0xdc88, 0);
    do {
        StaAbsX(cpu, 0xdc8b, EDITED_PICTURE);
        Inx(cpu, 0xdc8e);
        Inx(cpu, 0xdc8f);
        Dey(cpu, 0xdc90);
    } while (Bne(cpu, 0xdc91));
    SetDp(cpu, 0xdc93, PICTURE_SOURCE, BLANK_SAVED_PICTURE);
    SetDp(cpu, 0xdc98, PICTURE_TARGET, BLANK_PICTURE);
    SetDp(cpu, 0xdc9d, PICTURE_SOURCE_BANK, 0x7e);
    StaDp(cpu, 0xdca2, PICTURE_TARGET_BANK);
    LdaImm(cpu, 0xdca4, COLOR_DRAWN);
    LdxImm(cpu, 0xdca7, COLOR_EMPTY);
    LdyImm(cpu, 0xdcaa, COLOR_BORDER);
    GUEST_CALL(JslBody(cpu, 0xdcad, PictureExpand));
    return Rtl(cpu, 0xdcb1);
}

/* $81:DD37: Move the edited picture one pixel: X = 1 right, -1 left; Y = 1 down, -1 up; 0
 * not at all. What leaves on one side comes back on the other. */
RecompReturn PictureMove(CpuState *cpu) {
    StxDp(cpu, 0xdd37, MOVE_X);
    StyDp(cpu, 0xdd39, MOVE_Y);
    /* Sideways: each of the 24 rows in four planes. */
    LdaDp(cpu, 0xdd3b, MOVE_X);
    if (!Beq(cpu, 0xdd3d)) {
        LdyImm(cpu, 0xdd3f, 0);
        do {
            Phy(cpu, 0xdd42);
            Tya(cpu, 0xdd43);
            AslA(cpu, 0xdd44);
            AslA(cpu, 0xdd45);
            LdaWordTable(cpu, 0xdd46, PICTURE_ROWS);
            Tay(cpu, 0xdd4c);
            GUEST_CALL(JsrBody(cpu, 0xdd4d, PictureRowMove));
            Iny(cpu, 0xdd50);
            GUEST_CALL(JsrBody(cpu, 0xdd51, PictureRowMove));
            Tya(cpu, 0xdd54);
            AddImm(cpu, 0xdd55, 0xf);
            Tay(cpu, 0xdd59);
            GUEST_CALL(JsrBody(cpu, 0xdd5a, PictureRowMove));
            Iny(cpu, 0xdd5d);
            GUEST_CALL(JsrBody(cpu, 0xdd5e, PictureRowMove));
            Ply(cpu, 0xdd61);
            Iny(cpu, 0xdd62);
            CpyImm(cpu, 0xdd63, 0x18);
        } while (Bcc(cpu, 0xdd66));
    }
    /* Up or down: each of the four tile columns. */
    LdaDp(cpu, 0xdd68, MOVE_Y);
    if (!Beq(cpu, 0xdd6a)) {
        LdyImm(cpu, 0xdd6c, 0);
        GUEST_CALL(JsrBody(cpu, 0xdd6f, PictureColumnMove));
        LdyImm(cpu, 0xdd72, 0x20);
        GUEST_CALL(JsrBody(cpu, 0xdd75, PictureColumnMove));
        LdyImm(cpu, 0xdd78, 0x40);
        GUEST_CALL(JsrBody(cpu, 0xdd7b, PictureColumnMove));
        LdyImm(cpu, 0xdd7e, 0x60);
        GUEST_CALL(JsrBody(cpu, 0xdd81, PictureColumnMove));
    }
    return Rts(cpu, 0xdd84);
}

/* $81:DD85: Y = offset of one bit plane of a pixel row. Rotate its 28 inner pixels by one,
 * right if MOVE_X is positive, left if negative. The border stays. */
static RecompReturn PictureRowMove(CpuState *cpu) {
    enum { OLD_LEFT = 0x0c, OLD_RIGHT = 0x0e };
    LdaDp(cpu, 0xdd85, MOVE_X);
    if (!Bmi(cpu, 0xdd87)) {
        /* To the right, through the four tiles of the row. */
        Sep(cpu, 0xdd89, 0x20);
        LdaAbsY(cpu, 0xdd8b, EDITED_PICTURE);
        StaDp(cpu, 0xdd8e, OLD_LEFT);
        AndImm(cpu, 0xdd90, 0x3f);
        LsrA(cpu, 0xdd92);
        StaAbsY(cpu, 0xdd93, EDITED_PICTURE);
        LdaAbsY(cpu, 0xdd96, EDITED_PICTURE + NEXT_TILE);
        RorA(cpu, 0xdd99);
        StaAbsY(cpu, 0xdd9a, EDITED_PICTURE + NEXT_TILE);
        LdaAbsY(cpu, 0xdd9d, EDITED_PICTURE + 2 * NEXT_TILE);
        RorA(cpu, 0xdda0);
        StaAbsY(cpu, 0xdda1, EDITED_PICTURE + 2 * NEXT_TILE);
        LdaAbsY(cpu, 0xdda4, EDITED_PICTURE + 3 * NEXT_TILE);
        StaDp(cpu, 0xdda7, OLD_RIGHT);
        RorA(cpu, 0xdda9);
        Tax(cpu, 0xddaa);
        AndImm(cpu, 0xddab, 0xfc);
        StaAbsY(cpu, 0xddad, EDITED_PICTURE + 3 * NEXT_TILE);
        /* The pixel that reached the right border comes in on the left. */
        Txa(cpu, 0xddb0);
        AndImm(cpu, 0xddb1, 2);
        if (!Beq(cpu, 0xddb3)) {
            LdaAbsY(cpu, 0xddb5, EDITED_PICTURE);
            OraImm(cpu, 0xddb8, 0x20);
            StaAbsY(cpu, 0xddba, EDITED_PICTURE);
        }
        /* Put the border pixels back. */
        LdaDp(cpu, 0xddbd, OLD_RIGHT);
        AndImm(cpu, 0xddbf, 3);
        OraAbsY(cpu, 0xddc1, EDITED_PICTURE + 3 * NEXT_TILE);
        StaAbsY(cpu, 0xddc4, EDITED_PICTURE + 3 * NEXT_TILE);
        LdaDp(cpu, 0xddc7, OLD_LEFT);
        AndImm(cpu, 0xddc9, 0xc0);
        OraAbsY(cpu, 0xddcb, EDITED_PICTURE);
        StaAbsY(cpu, 0xddce, EDITED_PICTURE);
        Rep(cpu, 0xddd1, 0x20);
        return Rts(cpu, 0xddd3);
    }
    /* To the left. */
    Sep(cpu, 0xddd4, 0x20);
    LdaAbsY(cpu, 0xddd6, EDITED_PICTURE + 3 * NEXT_TILE);
    StaDp(cpu, 0xddd9, OLD_RIGHT);
    AndImm(cpu, 0xdddb, 0xfc);
    AslA(cpu, 0xdddd);
    StaAbsY(cpu, 0xddde, EDITED_PICTURE + 3 * NEXT_TILE);
    LdaAbsY(cpu, 0xdde1, EDITED_PICTURE + 2 * NEXT_TILE);
    RolA(cpu, 0xdde4);
    StaAbsY(cpu, 0xdde5, EDITED_PICTURE + 2 * NEXT_TILE);
    LdaAbsY(cpu, 0xdde8, EDITED_PICTURE + NEXT_TILE);
    RolA(cpu, 0xddeb);
    StaAbsY(cpu, 0xddec, EDITED_PICTURE + NEXT_TILE);
    LdaAbsY(cpu, 0xddef, EDITED_PICTURE);
    StaDp(cpu, 0xddf2, OLD_LEFT);
    RolA(cpu, 0xddf4);
    Tax(cpu, 0xddf5);
    AndImm(cpu, 0xddf6, 0x3f);
    StaAbsY(cpu, 0xddf8, EDITED_PICTURE);
    /* The pixel that reached the left border comes in on the right. */
    Txa(cpu, 0xddfb);
    AndImm(cpu, 0xddfc, 0x40);
    if (!Beq(cpu, 0xddfe)) {
        LdaAbsY(cpu, 0xde00, EDITED_PICTURE + 3 * NEXT_TILE);
        OraImm(cpu, 0xde03, 4);
        StaAbsY(cpu, 0xde05, EDITED_PICTURE + 3 * NEXT_TILE);
    }
    /* Put the border pixels back. */
    LdaDp(cpu, 0xde08, OLD_RIGHT);
    AndImm(cpu, 0xde0a, 3);
    OraAbsY(cpu, 0xde0c, EDITED_PICTURE + 3 * NEXT_TILE);
    StaAbsY(cpu, 0xde0f, EDITED_PICTURE + 3 * NEXT_TILE);
    LdaDp(cpu, 0xde12, OLD_LEFT);
    AndImm(cpu, 0xde14, 0xc0);
    OraAbsY(cpu, 0xde16, EDITED_PICTURE);
    StaAbsY(cpu, 0xde19, EDITED_PICTURE);
    Rep(cpu, 0xde1c, 0x20);
    return Rts(cpu, 0xde1e);
}

/* $81:DE1F: Y = offset of the top tile of a column of three. Rotate its 20 inner rows by one
 * in all four bit planes, down if MOVE_Y is positive, up if negative. */
static RecompReturn PictureColumnMove(CpuState *cpu) {
    LdaDp(cpu, 0xde1f, MOVE_Y);
    if (!Bmi(cpu, 0xde21)) {
        JmpAbs(cpu, 0xde23);
    } else {
        /* Up, in four planes. */
        GUEST_CALL(JsrBody(cpu, 0xde26, PictureColumnUp));
        Iny(cpu, 0xde29);
        GUEST_CALL(JsrBody(cpu, 0xde2a, PictureColumnUp));
        Tya(cpu, 0xde2d);
        AddImm(cpu, 0xde2e, 0xf);
        Tay(cpu, 0xde32);
        GUEST_CALL(JsrBody(cpu, 0xde33, PictureColumnUp));
        Iny(cpu, 0xde36);
        return PictureColumnUp(cpu);
    }
    /* Down, in four planes. */
    GUEST_CALL(JsrBody(cpu, 0xdeb6, PictureColumnDown));
    Iny(cpu, 0xdeb9);
    GUEST_CALL(JsrBody(cpu, 0xdeba, PictureColumnDown));
    Tya(cpu, 0xdebd);
    AddImm(cpu, 0xdebe, 0xf);
    Tay(cpu, 0xdec2);
    GUEST_CALL(JsrBody(cpu, 0xdec3, PictureColumnDown));
    Iny(cpu, 0xdec6);
    return PictureColumnDown(cpu);
}

/* $81:DE37: Move the inner rows of one bit plane of a tile column up; the first becomes the
 * last. */
static RecompReturn PictureColumnUp(CpuState *cpu) {
    Sep(cpu, 0xde37, 0x20);
    /* Rows 2-7 of the first tile, all of the second, rows 0-5 of the third. */
    LdaAbsY(cpu, 0xde39, INNER_FIRST_ROW);
    Pha(cpu, 0xde3c);
    for (unsigned i = 0; i < 5; ++i) {
        LdaAbsY(cpu, (uint16_t)(0xde3d + 6 * i), (uint16_t)(INNER_FIRST_ROW + 2 + 2 * i));
        StaAbsY(cpu, (uint16_t)(0xde40 + 6 * i), (uint16_t)(INNER_FIRST_ROW + 2 * i));
    }
    LdaAbsY(cpu, 0xde5b, MIDDLE_TILE);
    StaAbsY(cpu, 0xde5e, TOP_TILE_END);
    for (unsigned i = 0; i < 7; ++i) {
        LdaAbsY(cpu, (uint16_t)(0xde61 + 6 * i), (uint16_t)(MIDDLE_TILE + 2 + 2 * i));
        StaAbsY(cpu, (uint16_t)(0xde64 + 6 * i), (uint16_t)(MIDDLE_TILE + 2 * i));
    }
    LdaAbsY(cpu, 0xde8b, BOTTOM_TILE);
    StaAbsY(cpu, 0xde8e, MIDDLE_TILE_END);
    for (unsigned i = 0; i < 5; ++i) {
        LdaAbsY(cpu, (uint16_t)(0xde91 + 6 * i), (uint16_t)(BOTTOM_TILE + 2 + 2 * i));
        StaAbsY(cpu, (uint16_t)(0xde94 + 6 * i), (uint16_t)(BOTTOM_TILE + 2 * i));
    }
    Pla(cpu, 0xdeaf);
    StaAbsY(cpu, 0xdeb0, INNER_LAST_ROW);
    Rep(cpu, 0xdeb3, 0x20);
    return Rts(cpu, 0xdeb5);
}

/* $81:DEC7: Move the inner rows of one bit plane of a tile column down; the last becomes the
 * first. */
static RecompReturn PictureColumnDown(CpuState *cpu) {
    Sep(cpu, 0xdec7, 0x20);
    /* The same rows from the bottom up. */
    LdaAbsY(cpu, 0xdec9, INNER_LAST_ROW);
    Pha(cpu, 0xdecc);
    for (unsigned i = 0; i < 5; ++i) {
        LdaAbsY(cpu, (uint16_t)(0xdecd + 6 * i), (uint16_t)(INNER_LAST_ROW - 2 - 2 * i));
        StaAbsY(cpu, (uint16_t)(0xded0 + 6 * i), (uint16_t)(INNER_LAST_ROW - 2 * i));
    }
    LdaAbsY(cpu, 0xdeeb, MIDDLE_TILE_END);
    StaAbsY(cpu, 0xdeee, BOTTOM_TILE);
    for (unsigned i = 0; i < 7; ++i) {
        LdaAbsY(cpu, (uint16_t)(0xdef1 + 6 * i), (uint16_t)(MIDDLE_TILE_END - 2 - 2 * i));
        StaAbsY(cpu, (uint16_t)(0xdef4 + 6 * i), (uint16_t)(MIDDLE_TILE_END - 2 * i));
    }
    LdaAbsY(cpu, 0xdf1b, TOP_TILE_END);
    StaAbsY(cpu, 0xdf1e, MIDDLE_TILE);
    for (unsigned i = 0; i < 5; ++i) {
        LdaAbsY(cpu, (uint16_t)(0xdf21 + 6 * i), (uint16_t)(TOP_TILE_END - 2 - 2 * i));
        StaAbsY(cpu, (uint16_t)(0xdf24 + 6 * i), (uint16_t)(TOP_TILE_END - 2 * i));
    }
    Pla(cpu, 0xdf3f);
    StaAbsY(cpu, 0xdf40, INNER_FIRST_ROW);
    Rep(cpu, 0xdf43, 0x20);
    return Rts(cpu, 0xdf45);
}

/* $81:DF46: A = color. Set the pixel of the edited picture under the cursor. */
RecompReturn PictureDrawPixel(CpuState *cpu) {
    enum { OTHER_PIXELS = 0xb0, PIXEL_BIT = 0xb6, PIXEL_COLOR = 0xb8, PIXEL_OFFSET = 0xba,
           PIXEL_X = 0xb6, PIXEL_ROW = 0xba };
    StaDp(cpu, 0xdf46, PIXEL_COLOR);
    /* The cursor counts half pixels. PIXEL_OFFSET is the byte with the pixel. */
    LdaAbs(cpu, 0xdf48, CURSOR_Y);
    AslA(cpu, 0xdf4b);
    StaDp(cpu, 0xdf4c, PIXEL_ROW);
    LdaAbs(cpu, 0xdf4e, CURSOR_X);
    LsrA(cpu, 0xdf51);
    StaDp(cpu, 0xdf52, PIXEL_X);
    LsrA(cpu, 0xdf54);
    LsrA(cpu, 0xdf55);
    LsrA(cpu, 0xdf56);
    AddDp(cpu, 0xdf57, PIXEL_ROW);
    LdaWordTable(cpu, 0xdf5a, PICTURE_ROWS);
    StaDp(cpu, 0xdf60, PIXEL_OFFSET);
    LdaDp(cpu, 0xdf62, PIXEL_X);
    AndImm(cpu, 0xdf64, 7);
    Tax(cpu, 0xdf67);
    LdaLongX(cpu, 0xdf68, PIXEL_MASKS);
    AndImm(cpu, 0xdf6c, 0xff);
    StaDp(cpu, 0xdf6f, PIXEL_BIT);
    /* Clear the pixel in all four planes. */
    Sep(cpu, 0xdf71, 0x20);
    EorImm(cpu, 0xdf73, 0xff);
    StaDp(cpu, 0xdf75, OTHER_PIXELS);
    LdyDp(cpu, 0xdf77, PIXEL_OFFSET);
    LdaAbsY(cpu, 0xdf79, EDITED_PICTURE);
    AndDp(cpu, 0xdf7c, OTHER_PIXELS);
    StaAbsY(cpu, 0xdf7e, EDITED_PICTURE);
    LdaAbsY(cpu, 0xdf81, EDITED_PICTURE + 1);
    AndDp(cpu, 0xdf84, OTHER_PIXELS);
    StaAbsY(cpu, 0xdf86, EDITED_PICTURE + 1);
    LdaAbsY(cpu, 0xdf89, EDITED_PICTURE + UPPER_PLANES);
    AndDp(cpu, 0xdf8c, OTHER_PIXELS);
    StaAbsY(cpu, 0xdf8e, EDITED_PICTURE + UPPER_PLANES);
    LdaAbsY(cpu, 0xdf91, EDITED_PICTURE + UPPER_PLANES + 1);
    AndDp(cpu, 0xdf94, OTHER_PIXELS);
    StaAbsY(cpu, 0xdf96, EDITED_PICTURE + UPPER_PLANES + 1);
    /* Set it in the planes of the color. */
    LdaDp(cpu, 0xdf99, PIXEL_COLOR);
    AslA(cpu, 0xdf9b);
    AslA(cpu, 0xdf9c);
    Tax(cpu, 0xdf9d);
    LdaLongX(cpu, 0xdf9e, COLOR_PLANES);
    AndDp(cpu, 0xdfa2, PIXEL_BIT);
    OraAbsY(cpu, 0xdfa4, EDITED_PICTURE);
    StaAbsY(cpu, 0xdfa7, EDITED_PICTURE);
    LdaLongX(cpu, 0xdfaa, COLOR_PLANES + 1);
    AndDp(cpu, 0xdfae, PIXEL_BIT);
    OraAbsY(cpu, 0xdfb0, EDITED_PICTURE + 1);
    StaAbsY(cpu, 0xdfb3, EDITED_PICTURE + 1);
    LdaLongX(cpu, 0xdfb6, COLOR_PLANES + 2);
    AndDp(cpu, 0xdfba, PIXEL_BIT);
    OraAbsY(cpu, 0xdfbc, EDITED_PICTURE + UPPER_PLANES);
    StaAbsY(cpu, 0xdfbf, EDITED_PICTURE + UPPER_PLANES);
    LdaLongX(cpu, 0xdfc2, COLOR_PLANES + 3);
    AndDp(cpu, 0xdfc6, PIXEL_BIT);
    OraAbsY(cpu, 0xdfc8, EDITED_PICTURE + UPPER_PLANES + 1);
    StaAbsY(cpu, 0xdfcb, EDITED_PICTURE + UPPER_PLANES + 1);
    Rep(cpu, 0xdfce, 0x20);
    return Rts(cpu, 0xdfd0);
}

const KdcRoutine kdc_file_pictures_routines[] = {
    { 0x81cf37, 2, 0, MemberPicturesUpload, NULL },
    { 0x81cf68, 2, 0, MemberPictureExpand, NULL },
    { 0x81cf7a, 3, 0, MemberPicturePointers, NULL },
    { 0x81cfd6, 2, 0, StampPicturesUpload, RESUMES(0xd010) },
    { 0x81d094, 2, 0, StampIconDraw, NULL },
    { 0x81d40f, 2, 0, PictureStamp, RESUMES(0xd460, 0xd495, 0xd4a9) },
    { 0x81d4aa, 2, 0, StampMoveRows, NULL },
    { 0x81d4dc, 2, 0, StampMoveColumns, NULL },
    { 0x81d538, 3, 0, PictureToFourColors, NULL },
    { 0x81d55a, 3, 0, PictureExpand, NULL },
    { 0x81d7ae, 2, 0, PictureSave, NULL },
    { 0x81d7c2, 2, 0, PictureReduce, NULL },
    { 0x81d7ea, 2, 0, EditedPictureEnlarge, NULL },
    { 0x81d7f4, 2, 0, PictureEnlarge, NULL },
    { 0x81dc20, 0, 0, EditorUpload, NULL },
    { 0x81dc30, 3, 0, EditorPictureLoad, NULL },
    { 0x81dc60, 3, 0, EditorPictureUpload, NULL },
    { 0x81dc71, 3, 0, EditorEnlargedUpload, NULL },
    { 0x81dc82, 3, 0, EditorBlankPicture, NULL },
    { 0x81dd37, 2, 0, PictureMove, NULL },
    { 0x81dd85, 2, 0, PictureRowMove, NULL },
    { 0x81de1f, 2, 0, PictureColumnMove, NULL },
    { 0x81de37, 2, 0, PictureColumnUp, NULL },
    { 0x81dec7, 2, 0, PictureColumnDown, NULL },
    { 0x81df46, 2, 0, PictureDrawPixel, NULL },
};
const unsigned kdc_file_pictures_routine_count =
    sizeof(kdc_file_pictures_routines) / sizeof(kdc_file_pictures_routines[0]);
