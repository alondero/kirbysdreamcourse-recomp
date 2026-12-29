/* Camera and course tilemap streaming, $80:BB8B-$80:BF8F and $81:BA8A.
 *
 * The course picture is wider than the 64x32 hardware tilemap. Each tile row r
 * has a first column, a last column and a word offset into two decompressed
 * tile streams at $7F:3000 and $7F:9800. When the camera crosses a tile edge,
 * the exposed row or column is assembled in the $7E transfer buffer and queued
 * for both background maps, at VRAM words $5000 and $5800. */
#include "decomp_camera_scroll.h"

#include "decomp_65816.h"
#include "decomp_scene_memory.h"

/* Bodies that this unit calls directly, for JslBody and JmlBody. */
enum {
    AT_CameraCommit = AT(KdcHleCameraCommit),
};

#define STREAM_BANK 0x7f0000u
#define STREAM_A 0x3000u
#define STREAM_B 0x9800u

enum {
    BG_SCROLL_X = 0x0086, BG_SCROLL_Y = 0x0088,
    BG2_SCROLL_X = 0x008a, BG2_SCROLL_Y = 0x008c,
    NMITIMEN_SHADOW = 0x007d,
    COLUMN = 0x38b8, ROW = 0x38ba,            /* tile position being drawn */
    DRAWN_COLUMN = 0x38bc, DRAWN_ROW = 0x38be, /* tile position on screen */

    COLUMN_BYTES = 0x40,                      /* 32 tiles for one map */
    MAP_A = 0x5000, MAP_B = 0x5800, MAP_SIZE = 0x0800, SCREEN_SIZE = 0x0400,
};

/* ---- Camera ----------------------------------------------------------------- */

/* Read-modify-write the interrupt-enable shadow and register, 8-bit. */
static void SetInterruptEnable(CpuState *cpu, uint16_t pc, bool enable) {
    Sep(cpu, pc, 0x20);
    Pha(cpu, (uint16_t)(pc + 0x2));
    LdaAbs(cpu, (uint16_t)(pc + 0x3), NMITIMEN_SHADOW);
    if (enable) OraImm(cpu, (uint16_t)(pc + 0x6), 0x81);
    else AndImm(cpu, (uint16_t)(pc + 0x6), 0x7f);
    StaAbs(cpu, (uint16_t)(pc + 0x8), NMITIMEN_SHADOW);
    StaLong(cpu, (uint16_t)(pc + 0xb), NMITIMEN);
    Pla(cpu, (uint16_t)(pc + 0xf));
    Rep(cpu, (uint16_t)(pc + 0x10), 0x20);
}

/* $80:BF4D. Publish the camera to both backgrounds with NMI held off, so the
 * handler never sees half of an update. */
static RecompReturn CameraCommit(CpuState *cpu) {
    SetInterruptEnable(cpu, 0xbf4d, false);
    Rep(cpu, 0xbf5f, 0x20);
    LdaAbs(cpu, 0xbf61, CAMERA_X);
    StaAbs(cpu, 0xbf64, BG_SCROLL_X);
    StaAbs(cpu, 0xbf67, BG2_SCROLL_X);
    StaAbs(cpu, 0xbf6a, ACTOR_BACKGROUND_X);
    LdaAbs(cpu, 0xbf6d, COURSE_PIXEL_HEIGHT);
    Sec(cpu, 0xbf70);
    SbcAbs(cpu, 0xbf71, CAMERA_Y);
    StaAbs(cpu, 0xbf74, BG_SCROLL_Y);
    StaAbs(cpu, 0xbf77, BG2_SCROLL_Y);
    StaAbs(cpu, 0xbf7a, ACTOR_BACKGROUND_Y);
    SetInterruptEnable(cpu, 0xbf7d, true);
    return Rtl(cpu, 0xbf8f);
}

static void NegateIf(CpuState *cpu, uint16_t branch_pc) {
    if (Bpl(cpu, branch_pc)) return;
    EorImm(cpu, (uint16_t)(branch_pc + 2), 0xffff);
    IncA(cpu, (uint16_t)(branch_pc + 5));
}

/* One axis: move by distance/8 + 1, at most `limit`. Counts an arrival. The
 * comparison before this leaves the signed distance in A and its flags. */
static void EaseAxis(CpuState *cpu, uint16_t pc, uint16_t camera, uint16_t limit) {
    if (!Bne(cpu, pc)) {
        IncAbs(cpu, (uint16_t)(pc + 0x2), CAMERA_ARRIVED);
        Bra(cpu, (uint16_t)(pc + 0x5));
        return;
    }
    Php(cpu, (uint16_t)(pc + 0x7));
    NegateIf(cpu, (uint16_t)(pc + 0x8));
    LsrA(cpu, (uint16_t)(pc + 0xe));
    LsrA(cpu, (uint16_t)(pc + 0xf));
    LsrA(cpu, (uint16_t)(pc + 0x10));
    IncA(cpu, (uint16_t)(pc + 0x11));
    CmpImm(cpu, (uint16_t)(pc + 0x12), limit);
    if (!Bcc(cpu, (uint16_t)(pc + 0x15)))
        LdaImm(cpu, (uint16_t)(pc + 0x17), limit);
    Plp(cpu, (uint16_t)(pc + 0x1a));
    NegateIf(cpu, (uint16_t)(pc + 0x1b));
    Clc(cpu, (uint16_t)(pc + 0x21));
    AdcAbs(cpu, (uint16_t)(pc + 0x22), camera);
    StaAbs(cpu, (uint16_t)(pc + 0x25), camera);
}

/* $81:BA8A. A, X = world point to center. Carry is not the result: CAMERA_ARRIVED
 * ends as 1 only when both axes had already arrived. */
static RecompReturn CameraEase(CpuState *cpu) {
    StzAbs(cpu, 0xba8a, CAMERA_ARRIVED);
    Phx(cpu, 0xba8d);
    Sec(cpu, 0xba8e);
    SbcImm(cpu, 0xba8f, 0x0080);
    Sec(cpu, 0xba92);
    SbcAbs(cpu, 0xba93, CAMERA_X);
    EaseAxis(cpu, 0xba96, CAMERA_X, 10);
    Pla(cpu, 0xbabe);
    Clc(cpu, 0xbabf);
    AdcImm(cpu, 0xbac0, 0x0070);
    Sec(cpu, 0xbac3);
    SbcAbs(cpu, 0xbac4, CAMERA_Y);
    EaseAxis(cpu, 0xbac7, CAMERA_Y, 5);
    LsrAbs(cpu, 0xbaef, CAMERA_ARRIVED);
    return Rtl(cpu, 0xbaf2);
}

/* ---- Tile position --------------------------------------------------------- */

/* Scroll / 8 with the sign restored. Ends in RTS. */
static RecompReturn TilePosition(CpuState *cpu, uint16_t pc, uint16_t scroll,
                                 uint16_t position) {
    LdaAbs(cpu, pc, scroll);
    Php(cpu, (uint16_t)(pc + 0x3));
    LsrA(cpu, (uint16_t)(pc + 0x4));
    LsrA(cpu, (uint16_t)(pc + 0x5));
    LsrA(cpu, (uint16_t)(pc + 0x6));
    Plp(cpu, (uint16_t)(pc + 0x7));
    if (!Bpl(cpu, (uint16_t)(pc + 0x8))) OraImm(cpu, (uint16_t)(pc + 0xa), 0xe000);
    StaAbs(cpu, (uint16_t)(pc + 0xd), position);
    return Rts(cpu, (uint16_t)(pc + 0x10));
}

/* $80:BBAE */
static RecompReturn CameraColumn(CpuState *cpu) {
    return TilePosition(cpu, 0xbbae, BG_SCROLL_X, COLUMN);
}

/* $80:BBC3 */
static RecompReturn CameraRow(CpuState *cpu) {
    return TilePosition(cpu, 0xbbc3, BG_SCROLL_Y, ROW);
}

/* ---- Row and column assembly ------------------------------------------------ */

/* Direct-page work area while drawing a row. */
enum {
    R_LEFT = 0x00, R_TOP = 0x02, R_RIGHT = 0x04,
    R_BUFFER_A = 0x06, R_BUFFER_B = 0x08,
    R_DEST = 0x0a, R_SOURCE = 0x0c, R_BYTES = 0x0e,
    R_FIRST = 0x10, R_LAST = 0x12, R_OFFSET = 0x14,
    R_MAP_X = 0x16, R_MAP_Y = 0x18,
    R_REQ_A = 0x1a, R_REQ_B = 0x22,
};

/* Upload request fields inside the work areas. */
enum { REQ_SIZE = 1, REQ_SOURCE = 3, REQ_BANK = 5, REQ_VRAM = 6 };

/* Reserve `bytes` of buffer for each map and clear both to tile zero. */
static RecompReturn ReserveLine(CpuState *cpu, uint16_t pc, uint16_t bytes,
                                uint8_t buffer_a, uint8_t buffer_b) {
    LdaImm(cpu, pc, (uint16_t)(2 * bytes));
    GUEST_STEP(JslGuest(cpu, (uint16_t)(pc + 0x3), AT(KdcHleUploadBufferReserveLong)));
    Tax(cpu, (uint16_t)(pc + 0x7));
    StaDp(cpu, (uint16_t)(pc + 0x8), buffer_a);
    Clc(cpu, (uint16_t)(pc + 0xa));
    AdcImm(cpu, (uint16_t)(pc + 0xb), bytes);
    StaDp(cpu, (uint16_t)(pc + 0xe), buffer_b);
    StzAbsX(cpu, (uint16_t)(pc + 0x10), 0);
    Txy(cpu, (uint16_t)(pc + 0x13));
    Iny(cpu, (uint16_t)(pc + 0x14));
    LdaImm(cpu, (uint16_t)(pc + 0x15), (uint16_t)(2 * bytes - 2));
    Mvn(cpu, (uint16_t)(pc + 0x18), 0x7e, 0x7e);
    return RECOMP_RETURN_NORMAL;
}

/* Queue the staged request pair. */
static RecompReturn QueuePair(CpuState *cpu, uint16_t pc, uint16_t a, uint16_t b) {
    LdaImm(cpu, pc, a);
    GUEST_STEP(JslGuest(cpu, (uint16_t)(pc + 0x3), AT(KdcHleUploadQueue)));
    LdaImm(cpu, (uint16_t)(pc + 0x7), b);
    return JslGuest(cpu, (uint16_t)(pc + 0xa), AT(KdcHleUploadQueue));
}

/* Copy the visible span of one stream into its row buffer. */
static void CopyRowSpan(CpuState *cpu, uint16_t pc, uint16_t stream, uint8_t buffer) {
    LdaDp(cpu, pc, R_SOURCE);
    Clc(cpu, (uint16_t)(pc + 0x2));
    AdcImm(cpu, (uint16_t)(pc + 0x3), stream);
    Tax(cpu, (uint16_t)(pc + 0x6));
    LdaDp(cpu, (uint16_t)(pc + 0x7), R_DEST);
    Clc(cpu, (uint16_t)(pc + 0x9));
    AdcDp(cpu, (uint16_t)(pc + 0xa), buffer);
    Tay(cpu, (uint16_t)(pc + 0xc));
    LdaDp(cpu, (uint16_t)(pc + 0xd), R_BYTES);
    Mvn(cpu, (uint16_t)(pc + 0xf), 0x7f, 0x7e);
}

/* $80:BC36. Intersect the row's columns with the 33 visible ones and copy the
 * overlap. A row outside the course or the view stays blank. */
static void FillRow(CpuState *cpu) {
    /* On entry A was loaded from ROW and N reflects it. */
    if (!Bpl(cpu, 0xbc37)) { JmpAbs(cpu, 0xbc39); return; }
    AslA(cpu, 0xbc3c);
    Tax(cpu, 0xbc3d);
    LdaAbsX(cpu, 0xbc3e, ROW_FIRST);
    StaDp(cpu, 0xbc41, R_FIRST);
    LdaAbsX(cpu, 0xbc43, ROW_OFFSET);
    StaDp(cpu, 0xbc46, R_OFFSET);
    LdaAbsX(cpu, 0xbc48, ROW_LAST);
    StaDp(cpu, 0xbc4b, R_LAST);
    CmpDp(cpu, 0xbc4d, R_FIRST);
    if (!Bne(cpu, 0xbc4f)) { JmpAbs(cpu, 0xbc51); return; }

    LdaDp(cpu, 0xbc54, R_LEFT);
    if (!Bpl(cpu, 0xbc56)) {
        /* The view starts left of column zero. */
        LdaDp(cpu, 0xbc58, R_RIGHT);
        if (!Bpl(cpu, 0xbc5a)) { JmpAbs(cpu, 0xbc5c); return; }
        CmpDp(cpu, 0xbc5f, R_FIRST);
        if (!Bne(cpu, 0xbc61)) { JmpAbs(cpu, 0xbc63); return; }
        if (!Bcs(cpu, 0xbc66)) { JmpAbs(cpu, 0xbc68); return; }
        LdaDp(cpu, 0xbc6b, R_OFFSET);
        AslA(cpu, 0xbc6d);
        StaDp(cpu, 0xbc6e, R_SOURCE);
        LdaDp(cpu, 0xbc70, R_LEFT);
        EorImm(cpu, 0xbc72, 0xffff);
        IncA(cpu, 0xbc75);
        Clc(cpu, 0xbc76);
        AdcDp(cpu, 0xbc77, R_FIRST);
        AslA(cpu, 0xbc79);
        StaDp(cpu, 0xbc7a, R_DEST);
        LdaDp(cpu, 0xbc7c, R_RIGHT);
        CmpDp(cpu, 0xbc7e, R_LAST);
        if (!Bcs(cpu, 0xbc80)) {
            Sec(cpu, 0xbc82);
            SbcDp(cpu, 0xbc83, R_FIRST);
            Bra(cpu, 0xbc85);
        } else {
            LdaDp(cpu, 0xbc87, R_LAST);
            Sec(cpu, 0xbc89);
            SbcDp(cpu, 0xbc8a, R_FIRST);
            IncA(cpu, 0xbc8c);
            Bra(cpu, 0xbc8d);
        }
    } else {
        LdaDp(cpu, 0xbc8f, R_FIRST);
        CmpDp(cpu, 0xbc91, R_RIGHT);
        if (!Bcc(cpu, 0xbc93)) { JmpAbs(cpu, 0xbc95); return; }
        CmpDp(cpu, 0xbc98, R_LEFT);
        if (!Bcc(cpu, 0xbc9a)) {
            LdaDp(cpu, 0xbc9c, R_OFFSET);
            AslA(cpu, 0xbc9e);
            StaDp(cpu, 0xbc9f, R_SOURCE);
            LdaDp(cpu, 0xbca1, R_FIRST);
            Sec(cpu, 0xbca3);
            SbcDp(cpu, 0xbca4, R_LEFT);
            AslA(cpu, 0xbca6);
            StaDp(cpu, 0xbca7, R_DEST);
            Bra(cpu, 0xbca9);
        } else {
            LdaDp(cpu, 0xbcab, R_LEFT);
            CmpDp(cpu, 0xbcad, R_LAST);
            if (!Beq(cpu, 0xbcaf) && !Bcc(cpu, 0xbcb1)) {
                JmpAbs(cpu, 0xbcb3);
                return;
            }
            Sec(cpu, 0xbcb6);
            SbcDp(cpu, 0xbcb7, R_FIRST);
            Clc(cpu, 0xbcb9);
            AdcDp(cpu, 0xbcba, R_OFFSET);
            AslA(cpu, 0xbcbc);
            StaDp(cpu, 0xbcbd, R_SOURCE);
            StzDp(cpu, 0xbcbf, R_DEST);
        }
        LdaDp(cpu, 0xbcc1, R_LEFT);
        CmpDp(cpu, 0xbcc3, R_FIRST);
        if (!Bcc(cpu, 0xbcc5)) {
            LdaDp(cpu, 0xbcc7, R_LAST);
            CmpDp(cpu, 0xbcc9, R_RIGHT);
            if (!Bcc(cpu, 0xbccb)) {
                LdaImm(cpu, 0xbccd, 0x21);
                Bra(cpu, 0xbcd0);
            } else {
                IncA(cpu, 0xbcd2);
                Sec(cpu, 0xbcd3);
                SbcDp(cpu, 0xbcd4, R_LEFT);
                Bra(cpu, 0xbcd6);
            }
        } else {
            LdaDp(cpu, 0xbcd8, R_LAST);
            CmpDp(cpu, 0xbcda, R_RIGHT);
            if (!Bcc(cpu, 0xbcdc)) {
                LdaDp(cpu, 0xbcde, R_RIGHT);
                Bra(cpu, 0xbce0);
            } else {
                IncA(cpu, 0xbce2);
            }
            Sec(cpu, 0xbce3);
            SbcDp(cpu, 0xbce4, R_FIRST);
        }
    }
    AslA(cpu, 0xbce6);
    DecA(cpu, 0xbce7);
    StaDp(cpu, 0xbce8, R_BYTES);
    CopyRowSpan(cpu, 0xbcea, STREAM_A, R_BUFFER_A);
    CopyRowSpan(cpu, 0xbcfc, STREAM_B, R_BUFFER_B);
}

/* $80:BBD8. Draw tile row ROW from column COLUMN: 33 tiles, split where the
 * 64-column map wraps. Ends in RTS. */
static RecompReturn DrawRow(CpuState *cpu) {
    Sep(cpu, 0xbbd8, 0x20);
    LdaImm(cpu, 0xbbda, 0x00);
    StaDp(cpu, 0xbbdc, R_REQ_A);
    StaDp(cpu, 0xbbde, R_REQ_B);
    LdaImm(cpu, 0xbbe0, 0x7e);
    StaDp(cpu, 0xbbe2, R_REQ_A + REQ_BANK);
    StaDp(cpu, 0xbbe4, R_REQ_B + REQ_BANK);
    Rep(cpu, 0xbbe6, 0x20);
    GUEST_CALL(ReserveLine(cpu, 0xbbe8, 0x42, R_BUFFER_A, R_BUFFER_B));

    LdaAbs(cpu, 0xbc03, COLUMN);
    StaDp(cpu, 0xbc06, R_LEFT);
    Tay(cpu, 0xbc08);
    Clc(cpu, 0xbc09);
    AdcImm(cpu, 0xbc0a, 0x21);
    StaDp(cpu, 0xbc0d, R_RIGHT);
    Tya(cpu, 0xbc0f);
    AndImm(cpu, 0xbc10, 0x1f);
    StaDp(cpu, 0xbc13, R_MAP_X);
    LdaAbs(cpu, 0xbc15, ROW);
    StaDp(cpu, 0xbc18, R_TOP);
    Tax(cpu, 0xbc1a);
    AndImm(cpu, 0xbc1b, 0x1f);
    for (unsigned i = 0; i < 5; ++i) AslA(cpu, (uint16_t)(0xbc1e + i));
    StaDp(cpu, 0xbc23, R_MAP_Y);
    Tya(cpu, 0xbc25);
    AndImm(cpu, 0xbc26, 0x3f);
    CmpImm(cpu, 0xbc29, 0x20);
    if (!Bcc(cpu, 0xbc2c)) {
        LdaImm(cpu, 0xbc2e, SCREEN_SIZE);
        Clc(cpu, 0xbc31);
        AdcDp(cpu, 0xbc32, R_MAP_Y);
        StaDp(cpu, 0xbc34, R_MAP_Y);
    }
    Txa(cpu, 0xbc36);
    FillRow(cpu);

    /* First part: up to the right edge of the current 32-column screen. */
    Phb(cpu, 0xbd0e);
    Pea(cpu, 0xbd0f, 0);
    Plb(cpu, 0xbd12);
    Plb(cpu, 0xbd13);
    LdaDp(cpu, 0xbd14, R_BUFFER_A);
    StaDp(cpu, 0xbd16, R_REQ_A + REQ_SOURCE);
    LdaDp(cpu, 0xbd18, R_BUFFER_B);
    StaDp(cpu, 0xbd1a, R_REQ_B + REQ_SOURCE);
    LdaDp(cpu, 0xbd1c, R_MAP_Y);
    Clc(cpu, 0xbd1e);
    AdcDp(cpu, 0xbd1f, R_MAP_X);
    Tax(cpu, 0xbd21);
    AdcImm(cpu, 0xbd22, MAP_A);
    StaDp(cpu, 0xbd25, R_REQ_A + REQ_VRAM);
    Txa(cpu, 0xbd27);
    Clc(cpu, 0xbd28);
    AdcImm(cpu, 0xbd29, MAP_B);
    StaDp(cpu, 0xbd2c, R_REQ_B + REQ_VRAM);
    LdaImm(cpu, 0xbd2e, 0x40);
    Sec(cpu, 0xbd31);
    SbcDp(cpu, 0xbd32, R_MAP_X);
    SbcDp(cpu, 0xbd34, R_MAP_X);
    StaDp(cpu, 0xbd36, R_REQ_A + REQ_SIZE);
    StaDp(cpu, 0xbd38, R_REQ_B + REQ_SIZE);
    GUEST_CALL(QueuePair(cpu, 0xbd3a, R_REQ_A, R_REQ_B));

    /* Second part: the remainder, from column zero of the other screen. */
    LdaDp(cpu, 0xbd48, R_BUFFER_A);
    Clc(cpu, 0xbd4a);
    AdcDp(cpu, 0xbd4b, R_REQ_A + REQ_SIZE);
    StaDp(cpu, 0xbd4d, R_REQ_A + REQ_SOURCE);
    LdaDp(cpu, 0xbd4f, R_BUFFER_B);
    Clc(cpu, 0xbd51);
    AdcDp(cpu, 0xbd52, R_REQ_B + REQ_SIZE);
    StaDp(cpu, 0xbd54, R_REQ_B + REQ_SOURCE);
    LdaDp(cpu, 0xbd56, R_MAP_Y);
    Clc(cpu, 0xbd58);
    AdcImm(cpu, 0xbd59, SCREEN_SIZE);
    AndImm(cpu, 0xbd5c, MAP_SIZE - 1);
    Tax(cpu, 0xbd5f);
    Clc(cpu, 0xbd60);
    AdcImm(cpu, 0xbd61, MAP_A);
    StaDp(cpu, 0xbd64, R_REQ_A + REQ_VRAM);
    Txa(cpu, 0xbd66);
    Clc(cpu, 0xbd67);
    AdcImm(cpu, 0xbd68, MAP_B);
    StaDp(cpu, 0xbd6b, R_REQ_B + REQ_VRAM);
    LdaImm(cpu, 0xbd6d, 0x42);
    Sec(cpu, 0xbd70);
    SbcDp(cpu, 0xbd71, R_REQ_A + REQ_SIZE);
    StaDp(cpu, 0xbd73, R_REQ_A + REQ_SIZE);
    StaDp(cpu, 0xbd75, R_REQ_B + REQ_SIZE);
    GUEST_CALL(QueuePair(cpu, 0xbd77, R_REQ_A, R_REQ_B));
    Plb(cpu, 0xbd85);
    return Rts(cpu, 0xbd86);
}

/* Direct-page work area while drawing a column. */
enum {
    C_COLUMN = 0x00, C_TOP = 0x02, C_MAP = 0x04, C_MAP_X = 0x06, C_MAP_Y = 0x08,
    C_FIRST = 0x0a, C_REMAINING = 0x0c, C_ROW = 0x0e,
    C_REQ_A = 0x10, C_REQ_B = 0x18,
    C_BUFFER_A = 0x20, C_BUFFER_B = 0x22, C_SCREEN = 0x24,
};

/* $80:BDE9. Look the column up in each of 32 rows. A = X = top row. */
static void FillColumn(CpuState *cpu) {
    Txa(cpu, 0xbde9);
    AslA(cpu, 0xbdea);
    Tax(cpu, 0xbdeb);
    LdaDp(cpu, 0xbdec, C_TOP);
    if (!Bpl(cpu, 0xbdee)) {
        /* Skip the rows above row zero. */
        Clc(cpu, 0xbdf0);
        AdcImm(cpu, 0xbdf1, 0x20);
        if (Bmi(cpu, 0xbdf4) || Beq(cpu, 0xbdf6)) return;
        LdaDp(cpu, 0xbdf8, C_TOP);
        Clc(cpu, 0xbdfa);
        AdcImm(cpu, 0xbdfb, 0x20);
        StaDp(cpu, 0xbdfe, C_REMAINING);
        LdaDp(cpu, 0xbe00, C_TOP);
        EorImm(cpu, 0xbe02, 0xffff);
        IncA(cpu, 0xbe05);
        AslA(cpu, 0xbe06);
        Clc(cpu, 0xbe07);
        AdcDp(cpu, 0xbe08, C_BUFFER_A);
        Tay(cpu, 0xbe0a);
        LdxImm(cpu, 0xbe0b, 0);
        Bra(cpu, 0xbe0e);
    } else {
        LdyDp(cpu, 0xbe10, C_BUFFER_A);
        LdaImm(cpu, 0xbe12, 0x20);
        StaDp(cpu, 0xbe15, C_REMAINING);
    }
    do {
        LdaAbsX(cpu, 0xbe17, ROW_FIRST);
        CmpAbsX(cpu, 0xbe1a, ROW_LAST);
        bool visible = !Beq(cpu, 0xbe1d);
        if (visible) {
            StaDp(cpu, 0xbe1f, C_FIRST);
            CmpDp(cpu, 0xbe21, C_COLUMN);
            if (!Beq(cpu, 0xbe23)) {
                visible = !Bcs(cpu, 0xbe25);
                if (visible) {
                    LdaDp(cpu, 0xbe27, C_COLUMN);
                    CmpAbsX(cpu, 0xbe29, ROW_LAST);
                    visible = Beq(cpu, 0xbe2c) || !Bcs(cpu, 0xbe2e);
                }
            }
        }
        if (visible) {
            StxDp(cpu, 0xbe30, C_ROW);
            Sec(cpu, 0xbe32);
            SbcDp(cpu, 0xbe33, C_FIRST);
            Clc(cpu, 0xbe35);
            AdcAbsX(cpu, 0xbe36, ROW_OFFSET);
            AslA(cpu, 0xbe39);
            Tax(cpu, 0xbe3a);
            LdaLongX(cpu, 0xbe3b, STREAM_BANK | STREAM_A);
            StaAbsY(cpu, 0xbe3f, 0);
            LdaLongX(cpu, 0xbe42, STREAM_BANK | STREAM_B);
            StaAbsY(cpu, 0xbe46, COLUMN_BYTES);
            LdxDp(cpu, 0xbe49, C_ROW);
        }
        Inx(cpu, 0xbe4b);
        Inx(cpu, 0xbe4c);
        Iny(cpu, 0xbe4d);
        Iny(cpu, 0xbe4e);
        DecDp(cpu, 0xbe4f, C_REMAINING);
    } while (Bne(cpu, 0xbe51));
}

/* The start both upload paths share: absolute data bank zero, both buffers,
 * and both VRAM addresses for the first part. */
static void StageColumn(CpuState *cpu, uint16_t pc) {
    Phb(cpu, pc);
    Pea(cpu, (uint16_t)(pc + 0x1), 0);
    Plb(cpu, (uint16_t)(pc + 0x4));
    Plb(cpu, (uint16_t)(pc + 0x5));
    LdaDp(cpu, (uint16_t)(pc + 0x6), C_BUFFER_A);
    StaDp(cpu, (uint16_t)(pc + 0x8), C_REQ_A + REQ_SOURCE);
    LdaDp(cpu, (uint16_t)(pc + 0xa), C_BUFFER_B);
    StaDp(cpu, (uint16_t)(pc + 0xc), C_REQ_B + REQ_SOURCE);
    LdaDp(cpu, (uint16_t)(pc + 0xe), C_MAP);
    Clc(cpu, (uint16_t)(pc + 0x10));
    AdcImm(cpu, (uint16_t)(pc + 0x11), MAP_A);
    StaDp(cpu, (uint16_t)(pc + 0x14), C_REQ_A + REQ_VRAM);
    AdcImm(cpu, (uint16_t)(pc + 0x16), MAP_SIZE);
    StaDp(cpu, (uint16_t)(pc + 0x19), C_REQ_B + REQ_VRAM);
}

/* $80:BD87. Draw tile column COLUMN from row ROW: 32 tiles, split where the
 * 32-row map wraps. Ends in RTS. */
static RecompReturn DrawColumn(CpuState *cpu) {
    GUEST_CALL(ReserveLine(cpu, 0xbd87, COLUMN_BYTES, C_BUFFER_A, C_BUFFER_B));
    Sep(cpu, 0xbda2, 0x20);
    LdaImm(cpu, 0xbda4, 0x1b);
    StaDp(cpu, 0xbda6, C_REQ_A);
    StaDp(cpu, 0xbda8, C_REQ_B);
    LdaImm(cpu, 0xbdaa, 0x7e);
    StaDp(cpu, 0xbdac, C_REQ_A + REQ_BANK);
    StaDp(cpu, 0xbdae, C_REQ_B + REQ_BANK);
    Rep(cpu, 0xbdb0, 0x20);

    StzDp(cpu, 0xbdb2, C_SCREEN);
    LdaAbs(cpu, 0xbdb4, COLUMN);
    StaDp(cpu, 0xbdb7, C_COLUMN);
    AndImm(cpu, 0xbdb9, 0x3f);
    StaDp(cpu, 0xbdbc, C_MAP_X);
    CmpImm(cpu, 0xbdbe, 0x20);
    if (!Bcc(cpu, 0xbdc1)) {
        Sec(cpu, 0xbdc3);
        SbcImm(cpu, 0xbdc4, 0x20);
        StaDp(cpu, 0xbdc7, C_MAP_X);
        LdaImm(cpu, 0xbdc9, SCREEN_SIZE);
        StaDp(cpu, 0xbdcc, C_SCREEN);
    }
    LdaDp(cpu, 0xbdce, C_MAP_X);
    Clc(cpu, 0xbdd0);
    AdcDp(cpu, 0xbdd1, C_SCREEN);
    StaDp(cpu, 0xbdd3, C_MAP);
    LdaAbs(cpu, 0xbdd5, ROW);
    StaDp(cpu, 0xbdd8, C_TOP);
    Tax(cpu, 0xbdda);
    AndImm(cpu, 0xbddb, 0x1f);
    StaDp(cpu, 0xbdde, C_MAP_Y);
    Xba(cpu, 0xbde0);                /* row * 32 */
    for (unsigned i = 0; i < 3; ++i) LsrA(cpu, (uint16_t)(0xbde1 + i));
    Clc(cpu, 0xbde4);
    AdcDp(cpu, 0xbde5, C_MAP);
    StaDp(cpu, 0xbde7, C_MAP);
    FillColumn(cpu);

    LdaDp(cpu, 0xbe53, C_MAP_Y);
    if (Beq(cpu, 0xbe55)) {
        /* Aligned with the map: a single transfer each. */
        StageColumn(cpu, 0xbec0);
        LdaImm(cpu, 0xbedb, COLUMN_BYTES);
        StaDp(cpu, 0xbede, C_REQ_A + REQ_SIZE);
        StaDp(cpu, 0xbee0, C_REQ_B + REQ_SIZE);
        GUEST_CALL(QueuePair(cpu, 0xbee2, C_REQ_A, C_REQ_B));
        Plb(cpu, 0xbef0);
        return Rts(cpu, 0xbef1);
    }

    StageColumn(cpu, 0xbe57);
    LdaImm(cpu, 0xbe72, 0x20);
    Sec(cpu, 0xbe75);
    SbcDp(cpu, 0xbe76, C_MAP_Y);
    AslA(cpu, 0xbe78);
    StaDp(cpu, 0xbe79, C_REQ_A + REQ_SIZE);
    StaDp(cpu, 0xbe7b, C_REQ_B + REQ_SIZE);
    GUEST_CALL(QueuePair(cpu, 0xbe7d, C_REQ_A, C_REQ_B));
    LdaDp(cpu, 0xbe8b, C_BUFFER_A);
    Clc(cpu, 0xbe8d);
    AdcDp(cpu, 0xbe8e, C_REQ_A + REQ_SIZE);
    StaDp(cpu, 0xbe90, C_REQ_A + REQ_SOURCE);
    AdcImm(cpu, 0xbe92, COLUMN_BYTES);
    StaDp(cpu, 0xbe95, C_REQ_B + REQ_SOURCE);
    LdaDp(cpu, 0xbe97, C_MAP_X);
    Clc(cpu, 0xbe99);
    AdcImm(cpu, 0xbe9a, MAP_A);
    AdcDp(cpu, 0xbe9d, C_SCREEN);
    StaDp(cpu, 0xbe9f, C_REQ_A + REQ_VRAM);
    AdcImm(cpu, 0xbea1, MAP_SIZE);
    StaDp(cpu, 0xbea4, C_REQ_B + REQ_VRAM);
    LdaImm(cpu, 0xbea6, COLUMN_BYTES);
    Sec(cpu, 0xbea9);
    SbcDp(cpu, 0xbeaa, C_REQ_A + REQ_SIZE);
    StaDp(cpu, 0xbeac, C_REQ_A + REQ_SIZE);
    StaDp(cpu, 0xbeae, C_REQ_B + REQ_SIZE);
    GUEST_CALL(QueuePair(cpu, 0xbeb0, C_REQ_A, C_REQ_B));
    Plb(cpu, 0xbebe);
    return Rts(cpu, 0xbebf);
}

/* ---- Following the camera ------------------------------------------------------ */

/* $80:BB8B. Draw 32 rows from the camera position. */
static RecompReturn TilemapDrawAll(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xbb8b, CameraCommit));
    GUEST_CALL(JsrBody(cpu, 0xbb8f, CameraColumn));
    StaAbs(cpu, 0xbb92, DRAWN_COLUMN);
    GUEST_CALL(JsrBody(cpu, 0xbb95, CameraRow));
    StaAbs(cpu, 0xbb98, DRAWN_ROW);
    LdxImm(cpu, 0xbb9b, 0x20);
    do {
        Phx(cpu, 0xbb9e);
        GUEST_CALL(JsrBody(cpu, 0xbb9f, DrawRow));
        IncAbs(cpu, 0xbba2, ROW);
        Plx(cpu, 0xbba5);
        Dex(cpu, 0xbba6);
    } while (Bne(cpu, 0xbba7));
    return Rtl(cpu, 0xbba9);
}

/* Walk one axis from the camera to what is on screen, drawing each line that
 * became visible: the far edge when the camera advanced, the near edge when it
 * went back. */
static RecompReturn FollowAxis(CpuState *cpu, uint16_t pc, uint16_t position,
                               uint16_t drawn, uint16_t far_edge, GuestBody draw) {
    for (;;) {
        LdaAbs(cpu, pc, position);
        CmpAbs(cpu, (uint16_t)(pc + 0x3), drawn);
        if (Beq(cpu, (uint16_t)(pc + 0x6))) return RECOMP_RETURN_NORMAL;
        if (!Bmi(cpu, (uint16_t)(pc + 0x8))) {
            Pha(cpu, (uint16_t)(pc + 0xa));
            Clc(cpu, (uint16_t)(pc + 0xb));
            AdcImm(cpu, (uint16_t)(pc + 0xc), far_edge);
            StaAbs(cpu, (uint16_t)(pc + 0xf), position);
            GUEST_STEP(JsrBody(cpu, (uint16_t)(pc + 0x12), draw));
            Pla(cpu, (uint16_t)(pc + 0x15));
            DecA(cpu, (uint16_t)(pc + 0x16));
            StaAbs(cpu, (uint16_t)(pc + 0x17), position);
            Bra(cpu, (uint16_t)(pc + 0x1a));
        } else {
            GUEST_STEP(JsrBody(cpu, (uint16_t)(pc + 0x1c), draw));
            IncAbs(cpu, (uint16_t)(pc + 0x1f), position);
            Bra(cpu, (uint16_t)(pc + 0x22));
        }
    }
}

/* $80:BEF2 */
static RecompReturn TilemapScroll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xbef2, CameraColumn));
    GUEST_CALL(JsrBody(cpu, 0xbef5, CameraRow));
    GUEST_CALL(FollowAxis(cpu, 0xbef8, COLUMN, DRAWN_COLUMN, 0x20, DrawColumn));
    GUEST_CALL(FollowAxis(cpu, 0xbf1c, ROW, DRAWN_ROW, 0x1d, DrawRow));
    GUEST_CALL(JsrBody(cpu, 0xbf40, CameraColumn));
    StaAbs(cpu, 0xbf43, DRAWN_COLUMN);
    GUEST_CALL(JsrBody(cpu, 0xbf46, CameraRow));
    StaAbs(cpu, 0xbf49, DRAWN_ROW);
    return Rtl(cpu, 0xbf4c);
}

RecompReturn KdcHleTilemapDrawAll(CpuState *cpu) {
    return GuestEnter(cpu, 0xbb8b, 3, GuestNative16(cpu), TilemapDrawAll);
}

RecompReturn KdcHleTilemapCameraColumn(CpuState *cpu) {
    return GuestEnter(cpu, 0xbbae, 2, GuestNative16(cpu), CameraColumn);
}

RecompReturn KdcHleTilemapCameraRow(CpuState *cpu) {
    return GuestEnter(cpu, 0xbbc3, 2, GuestNative16(cpu), CameraRow);
}

RecompReturn KdcHleTilemapDrawRow(CpuState *cpu) {
    return GuestEnter(cpu, 0xbbd8, 2, GuestNative16(cpu), DrawRow);
}

RecompReturn KdcHleTilemapDrawColumn(CpuState *cpu) {
    return GuestEnter(cpu, 0xbd87, 2, GuestNative16(cpu), DrawColumn);
}

RecompReturn KdcHleTilemapScroll(CpuState *cpu) {
    return GuestEnter(cpu, 0xbef2, 3, GuestNative16(cpu), TilemapScroll);
}

RecompReturn KdcHleCameraCommit(CpuState *cpu) {
    return GuestEnter(cpu, 0xbf4d, 3, GuestNative16(cpu), CameraCommit);
}

RecompReturn KdcHleCameraEase(CpuState *cpu) {
    return GuestEnter(cpu, 0xba8a, 3, GuestNative16(cpu), CameraEase);
}
