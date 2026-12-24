/* Kirby's pictures for scenes, by set, direction and number, $87:DA00-$87:DACA.
 *
 * Scenes such as the award ceremony, the continue screen and the return after a fall show
 * Kirby in poses that the ball never takes. The poses are kept in sets ($87:DB32). A set
 * starts with three bytes: the number of pictures, the bank of the sprite layouts, and how
 * far the direction is shifted right, which tells how many directions the set has. Then
 * follows a row for each direction: the address of a layout and one upload list per picture.
 *
 * Up to four Kirbys can be on the screen. Each has tiles of its own in video memory, so the
 * layout and the upload list are copied to its buffers with its tile numbers put in.
 *
 * docs/ball-pictures-by-direction.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PICTURE_PLAYER = 0x17f9, PICTURE_TILES = 0x87daae, PICTURE_PALETTES = 0x87dab6,
    PICTURE_LAYOUT_BUFFERS = 0x87daba, PICTURE_UPLOAD_BUFFERS = 0x87dac2, PICTURE_SETS = 0x87db32,

    /* Values. */
    LAYOUT_LONG_START = 0x7e, UPLOADS_END = 0xff, ATTRIBUTES_KEPT = 0xf01f,
};

static RecompReturn KirbyPictureFind(CpuState *cpu);

/* $87:DA00: KirbyPictureBuild, and queue the upload. A = layout on return. */
RecompReturn KirbyPictureShow(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xda00, 0x87, KirbyPictureBuild));
    Pha(cpu, 0xda04);
    Txa(cpu, 0xda05);
    GUEST_CALL(JslGuest(cpu, 0xda06, 0x808696));   /* KdcHleUploadListQueue */
    Pla(cpu, 0xda0a);
    return Rtl(cpu, 0xda0b);
}

/* $87:DA0C: A = set, X = 0 or 2 for the first or second palette, Y = direction (0-$0F) in
 * the low byte and picture in the high byte, PICTURE_PLAYER = word number of the buffers (0,
 * 2, 4, 6). Returns A = sprite layout, X = upload list, both in bank $7E or below. */
RecompReturn KirbyPictureBuild(CpuState *cpu) {
    Phx(cpu, 0xda0c);
    /* Where the original layout and upload list are. */
    GUEST_CALL(JslBody(cpu, 0xda0d, 0x87, KirbyPictureFind));
    StxDp(cpu, 0xda11, 0xb8);
    StaDp(cpu, 0xda13, 0xbc);
    StyDp(cpu, 0xda15, 0xbe);
    Plx(cpu, 0xda17);
    /* Palette, first tile and buffer of this Kirby. */
    LdaLongX(cpu, 0xda18, PICTURE_PALETTES);
    StaDp(cpu, 0xda1c, 0x4c);
    LdxAbs(cpu, 0xda1e, PICTURE_PLAYER);
    LdaLongX(cpu, 0xda21, PICTURE_TILES);
    StaDp(cpu, 0xda25, 0x46);
    LdaLongX(cpu, 0xda27, PICTURE_LAYOUT_BUFFERS);
    StaDp(cpu, 0xda2b, 0x48);
    StaDp(cpu, 0xda2d, 0x42);
    StzDp(cpu, 0xda2f, 0x4a);
    LdyImm(cpu, 0xda31, 0);
    /* A layout may start with $7E and a word more, which are copied as they are. */
    LdaDpLongY(cpu, 0xda34, 0xbc);
    AndImm(cpu, 0xda36, 0xff);
    CmpImm(cpu, 0xda39, LAYOUT_LONG_START);
    if (Bne(cpu, 0xda3c)) goto at_da47;
    StaDpLongY(cpu, 0xda3e, 0x48);
    Iny(cpu, 0xda40);
    LdaDpLongY(cpu, 0xda41, 0xbc);
    StaDpLongY(cpu, 0xda43, 0x48);
    do {
        Iny(cpu, 0xda45);
        Iny(cpu, 0xda46);
    at_da47:
        /* One sprite is five bytes. Put the tile and the palette in; the last word has the
         * end mark in bit 15. */
        LdaDpLongY(cpu, 0xda47, 0xbc);
        StaDpLongY(cpu, 0xda49, 0x48);
        Iny(cpu, 0xda4b);
        LdaDpLongY(cpu, 0xda4c, 0xbc);
        AndImm(cpu, 0xda4e, ATTRIBUTES_KEPT);
        OraDp(cpu, 0xda51, 0x46);
        OraDp(cpu, 0xda53, 0x4c);
        StaDpLongY(cpu, 0xda55, 0x48);
        Iny(cpu, 0xda57);
        Iny(cpu, 0xda58);
        LdaDpLongY(cpu, 0xda59, 0xbc);
        StaDpLongY(cpu, 0xda5b, 0x48);
        Xba(cpu, 0xda5d);
        AndImm(cpu, 0xda5e, 0x80);
    } while (Beq(cpu, 0xda61));
    /* The upload list in the same way: three words as they are, */
    SetDp(cpu, 0xda63, 0xbe, 0x87);
    LdaDp(cpu, 0xda68, 0xb8);
    StaDp(cpu, 0xda6a, 0xbc);
    LdxAbs(cpu, 0xda6c, PICTURE_PLAYER);
    LdaLongX(cpu, 0xda6f, PICTURE_UPLOAD_BUFFERS);
    StaDp(cpu, 0xda73, 0x48);
    StaDp(cpu, 0xda75, 0x44);
    LdyImm(cpu, 0xda77, 0);
    do {
        LdxImm(cpu, 0xda7a, 3);
        do {
            LdaDpLongY(cpu, 0xda7d, 0xbc);
            StaDpLongY(cpu, 0xda7f, 0x48);
            Iny(cpu, 0xda81);
            Iny(cpu, 0xda82);
            Dex(cpu, 0xda83);
        } while (Bne(cpu, 0xda84));
        /* and the target in video memory, moved to the tiles of this Kirby. */
        LdaDpLongY(cpu, 0xda86, 0xbc);
        AndImm(cpu, 0xda88, 0x1f0);
        StaDp(cpu, 0xda8b, 0xb6);
        LdaDp(cpu, 0xda8d, 0x46);
        for (unsigned i = 0; i < 4; ++i)
            AslA(cpu, (uint16_t)(0xda8f + i));
        OraDp(cpu, 0xda93, 0xb6);
        AddImm(cpu, 0xda95, 0x6000);
        StaDpLongY(cpu, 0xda99, 0x48);
        Iny(cpu, 0xda9b);
        Iny(cpu, 0xda9c);
        /* $FF ends the list. */
        LdaDpLongY(cpu, 0xda9d, 0xbc);
        AndImm(cpu, 0xda9f, 0xff);
        CmpImm(cpu, 0xdaa2, UPLOADS_END);
    } while (Bne(cpu, 0xdaa5));
    StaDpLongY(cpu, 0xdaa7, 0x48);
    LdaDp(cpu, 0xdaa9, 0x42);
    LdxDp(cpu, 0xdaab, 0x44);
    return Rtl(cpu, 0xdaad);
}

/* $87:DACA: A = set, Y = direction and picture as above. Returns A = address and Y = bank of
 * the layout, X = upload list in bank $87. */
static RecompReturn KirbyPictureFind(CpuState *cpu) {
    StyDp(cpu, 0xdaca, 0x40);
    LdaWordTable(cpu, 0xdacc, PICTURE_SETS);
    StaDp(cpu, 0xdad2, 0xbc);
    SetDp(cpu, 0xdad4, 0xbe, 0x87);
    /* Take the picture and the direction apart. */
    LdaDp(cpu, 0xdad9, 0x40);
    AndImm(cpu, 0xdadb, 0xff00);
    Xba(cpu, 0xdade);
    StaDp(cpu, 0xdadf, 0x42);
    LdaDp(cpu, 0xdae1, 0x40);
    AndImm(cpu, 0xdae3, 0xff);
    StaDp(cpu, 0xdae6, 0x40);
    /* The three bytes at the start of the set. */
    LdaDpLong(cpu, 0xdae8, 0xbc);
    IncDp(cpu, 0xdaea, 0xbc);
    AndImm(cpu, 0xdaec, 0xff);
    StaDp(cpu, 0xdaef, 0x44);
    LdaDpLong(cpu, 0xdaf1, 0xbc);
    IncDp(cpu, 0xdaf3, 0xbc);
    AndImm(cpu, 0xdaf5, 0xff);
    StaDp(cpu, 0xdaf8, 0x46);
    LdaDpLong(cpu, 0xdafa, 0xbc);
    IncDp(cpu, 0xdafc, 0xbc);
    AndImm(cpu, 0xdafe, 0xff);
    if (!Beq(cpu, 0xdb01)) {
        Tay(cpu, 0xdb03);
        /* Sets with fewer directions leave the low bits out. */
        LdaDp(cpu, 0xdb04, 0x40);
        do {
            LsrA(cpu, 0xdb06);
            Dey(cpu, 0xdb07);
        } while (Bne(cpu, 0xdb08));
        StaDp(cpu, 0xdb0a, 0x40);
    }
    /* Size of a row in bytes, times the direction. */
    LdaDp(cpu, 0xdb0c, 0x44);
    IncA(cpu, 0xdb0e);
    AslA(cpu, 0xdb0f);
    Xba(cpu, 0xdb10);
    OraDp(cpu, 0xdb11, 0x40);
    StaLong(cpu, 0xdb13, WRMPYA);
    LdaDpLong(cpu, 0xdb17, 0xbc);
    AddLong(cpu, 0xdb19, RDMPYL);
    StaDp(cpu, 0xdb1e, 0xbc);
    /* The layout comes first in the row, then the upload lists. */
    LdaDpLong(cpu, 0xdb20, 0xbc);
    Pha(cpu, 0xdb22);
    IncDp(cpu, 0xdb23, 0xbc);
    IncDp(cpu, 0xdb25, 0xbc);
    LdaDp(cpu, 0xdb27, 0x42);
    AslA(cpu, 0xdb29);
    Tay(cpu, 0xdb2a);
    LdaDpLongY(cpu, 0xdb2b, 0xbc);
    Tax(cpu, 0xdb2d);
    Pla(cpu, 0xdb2e);
    LdyDp(cpu, 0xdb2f, 0x46);
    return Rtl(cpu, 0xdb31);
}

const KdcRoutine kdc_kirby_pictures_routines[] = {
    { 0x87da00, 3, 0, KirbyPictureShow, NULL },
    { 0x87da0c, 3, 0, KirbyPictureBuild, NULL },
    { 0x87daca, 3, 0, KirbyPictureFind, NULL },
};
const unsigned kdc_kirby_pictures_routine_count =
    sizeof(kdc_kirby_pictures_routines) / sizeof(kdc_kirby_pictures_routines[0]);
