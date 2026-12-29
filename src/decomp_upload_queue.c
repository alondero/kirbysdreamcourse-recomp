/* Upload requests, $80:8696-$80:879F and $80:9091-$80:90E6.
 *
 * VRAM transfers are eight-byte requests in a 512-byte ring that the NMI
 * handler drains. The main thread also reserves transfer source space from a
 * second ring, stages HDMA channel settings, and marks palette halves dirty.
 *
 * Two loops wait for the NMI handler. When a wait is really needed, control
 * passes to the interpreter at the poll itself, whose PC the port registers as
 * an idle site. With the display forced off, a request is transferred at once
 * by DMA; the interpreter runs that branch too, since it models the bus stall. */
#include "decomp_upload_queue.h"

#include "decomp_65816.h"
#include "decomp_scene_memory.h"

/* Bodies that this unit calls directly, for JslBody and JmlBody. */
enum {
    AT_UploadQueue = AT(KdcHleUploadQueue),
    AT_HdmaChannelStageLong = AT(KdcHleHdmaChannelStageLong),
};

enum {
    HDMA_STAGE = 0x0018,             /* control|register, table, bank, $43x0, bit */
    HDMA_ENABLE = 0x0016,            /* shadow of $420C */
    RING_READ = 0x0022,
    RING_WRITE = 0x0024,
    FRAME_BYTES = 0x0026,            /* bytes queued for the coming NMI */
    BUFFER_HEAD = 0x0028,
    BUFFER_TAIL = 0x002a,
    NMI_WAIT_REQUEST = 0x004b,
    NMI_WAIT_DONE = 0x004d,
    DISPLAY_SHADOW = 0x007d,         /* word; bit 15 is forced blank */
    PALETTE_DIRTY = 0x00a0,          /* bit 0: colors 0-127, bit 1: 128-255 */
    PALETTE_SHADOW = 0x0400,

    HDMA_CHANNEL_OFFSETS = 0x8087d5, /* channel * 16 */

    REQUEST_SIZE = 8,
    REQUEST_RING_MASK = 0x01ff,
    FRAME_BYTE_LIMIT = 0x1400,
    BUFFER_GUARD = 0x0400,

    /* Where the interpreter takes over: transfers at once, and the three polls. */
    UPLOAD_AT_ONCE = 0x8730, BUDGET_POLL = 0x86fc, RING_POLL = 0x8726, BUFFER_POLL = 0x878c,
};

/* Request record fields, addressed as direct page + X. */
enum { REQ_MODE = 0, REQ_SIZE = 1, REQ_SOURCE_HIGH = 2, REQ_BANK = 4, REQ_VRAM = 6 };

/* ---- VRAM request ring --------------------------------------------------- */

/* $80:86E6. A = direct-page offset of the request. Never wraps a request:
 * the ring size is a multiple of eight. */
static RecompReturn UploadQueue(CpuState *cpu) {
    Php(cpu, 0x86e6);
    Phy(cpu, 0x86e7);
    Tax(cpu, 0x86e8);
    LdyAbs(cpu, 0x86e9, DISPLAY_SHADOW);
    if (Bmi(cpu, 0x86ec)) return GuestResumeOriginal(cpu, UPLOAD_AT_ONCE);

    LdaDpX(cpu, 0x86ee, REQ_SIZE);
    Clc(cpu, 0x86f0);
    AdcAbs(cpu, 0x86f1, FRAME_BYTES);
    StaAbs(cpu, 0x86f4, FRAME_BYTES);
    CmpImm(cpu, 0x86f7, FRAME_BYTE_LIMIT);
    if (!Bcc(cpu, 0x86fa)) {
        /* Over budget: wait for the NMI to reset the count. */
        LdaAbs(cpu, 0x86fc, FRAME_BYTES);
        if (Bne(cpu, 0x86ff)) return GuestResumeOriginal(cpu, BUDGET_POLL);
        LdaDpX(cpu, 0x8701, REQ_SIZE);
        StaAbs(cpu, 0x8703, FRAME_BYTES);
    }

    LdyAbs(cpu, 0x8706, RING_WRITE);
    LdaDpX(cpu, 0x8709, REQ_MODE);
    StaAbsY(cpu, 0x870b, REQUEST_RING);
    LdaDpX(cpu, 0x870e, REQ_SOURCE_HIGH);
    StaAbsY(cpu, 0x8710, REQUEST_RING + 2);
    LdaDpX(cpu, 0x8713, REQ_BANK);
    StaAbsY(cpu, 0x8715, REQUEST_RING + 4);
    LdaDpX(cpu, 0x8718, REQ_VRAM);
    StaAbsY(cpu, 0x871a, REQUEST_RING + 6);
    Tya(cpu, 0x871d);
    Clc(cpu, 0x871e);
    AdcImm(cpu, 0x871f, REQUEST_SIZE);
    AndImm(cpu, 0x8722, REQUEST_RING_MASK);
    Tay(cpu, 0x8725);
    CpyAbs(cpu, 0x8726, RING_READ);
    if (Beq(cpu, 0x8729)) return GuestResumeOriginal(cpu, RING_POLL); /* full */
    StyAbs(cpu, 0x872b, RING_WRITE);
    Bra(cpu, 0x872e);
    Ply(cpu, 0x8765);
    Plp(cpu, 0x8766);
    return Rtl(cpu, 0x8767);
}

/* $80:8696. Queue a $FF-terminated list of requests. A = list address, in
 * the caller's program bank when A is in ROM space, else in its data bank. An
 * eleven-byte scratch frame is taken just below the caller's direct page. */
static RecompReturn UploadListQueue(CpuState *cpu) {
    enum { LIST = 0x00, LIST_HIGH = 0x01, LIST_BANK = 0x02, REQUEST = 0x03,
           /* On the stack: two bytes of DB, D, P, then the frame of the JSL. */
           CALLER_DB = 1, CALLER_PB = 7 };
    Php(cpu, 0x8696);
    Rep(cpu, 0x8697, 0x20);
    Phd(cpu, 0x8699);
    Pha(cpu, 0x869a);
    Tdc(cpu, 0x869b);
    Sec(cpu, 0x869c);
    SbcImm(cpu, 0x869d, 0x000b);
    Tcd(cpu, 0x86a0);
    Pla(cpu, 0x86a1);
    Phb(cpu, 0x86a2);
    StaDp(cpu, 0x86a3, LIST);
    Sep(cpu, 0x86a5, 0x30);
    LdyImm(cpu, 0x86a7, 0);
    Phy(cpu, 0x86a9);
    Plb(cpu, 0x86aa);
    LdaDp(cpu, 0x86ab, LIST_HIGH);
    if (!Bmi(cpu, 0x86ad)) {
        LdaStack(cpu, 0x86af, CALLER_DB);
        Bra(cpu, 0x86b1);
    } else {
        LdaStack(cpu, 0x86b3, CALLER_PB);
    }
    StaDp(cpu, 0x86b5, LIST_BANK);
    Rep(cpu, 0x86b7, 0x30);
    Bra(cpu, 0x86b9);
    for (;;) {
        LdaDpLongY(cpu, 0x86d6, LIST);
        StaDp(cpu, 0x86d8, REQUEST);
        AndImm(cpu, 0x86da, 0x00ff);
        CmpImm(cpu, 0x86dd, 0x00ff);
        if (!Bne(cpu, 0x86e0)) break;
        for (unsigned i = 0; i < 3; ++i) {
            uint16_t pc = (uint16_t)(0x86bb + 6 * i);
            Iny(cpu, pc);
            Iny(cpu, (uint16_t)(pc + 1));
            LdaDpLongY(cpu, (uint16_t)(pc + 2), LIST);
            StaDp(cpu, (uint16_t)(pc + 4), (uint8_t)(REQUEST + 2 + 2 * i));
        }
        Iny(cpu, 0x86cd);
        Iny(cpu, 0x86ce);
        LdaImm(cpu, 0x86cf, REQUEST);
        GUEST_CALL(JslBody(cpu, 0x86d2, UploadQueue));
    }
    Plb(cpu, 0x86e2);
    Pld(cpu, 0x86e3);
    Plp(cpu, 0x86e4);
    return Rtl(cpu, 0x86e5);
}

/* ---- Transfer source buffer ----------------------------------------------- */

/* $80:876C. A = bytes; returns A = start of the reserved space. Ends in RTS. */
static RecompReturn UploadBufferReserve(CpuState *cpu) {
    Phx(cpu, 0x876c);
    for (;;) {
        LdxAbs(cpu, 0x876d, BUFFER_HEAD);
        Phx(cpu, 0x8770);
        Pha(cpu, 0x8771);
        Clc(cpu, 0x8772);
        AdcAbs(cpu, 0x8773, BUFFER_HEAD);
        Sec(cpu, 0x8776);
        SbcImm(cpu, 0x8777, BUFFER_GUARD);
        CmpAbs(cpu, 0x877a, BUFFER_TAIL);
        if (!Bcs(cpu, 0x877d)) {
            AdcImm(cpu, 0x877f, BUFFER_GUARD);
            StaAbs(cpu, 0x8782, BUFFER_HEAD);
            Pla(cpu, 0x8785);
            Pla(cpu, 0x8786);
            Plx(cpu, 0x8787);
            return Rts(cpu, 0x8788);
        }
        StzAbs(cpu, 0x8789, NMI_WAIT_REQUEST);
        LdaAbs(cpu, 0x878c, NMI_WAIT_DONE);
        if (Beq(cpu, 0x878f)) return GuestResumeOriginal(cpu, BUFFER_POLL);
        StzAbs(cpu, 0x8791, NMI_WAIT_DONE);
        Pla(cpu, 0x8794);
        Plx(cpu, 0x8795);
        JmpAbs(cpu, 0x8796);
    }
}

/* $80:8768 */
static RecompReturn UploadBufferReserveLong(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x8768, UploadBufferReserve));
    return Rtl(cpu, 0x876b);
}

/* ---- HDMA staging --------------------------------------------------------- */

/* $80:879D. A = channel, X = five-byte setting. A setting in ROM space is read
 * from the bank two frames up. Ends in RTS. */
static RecompReturn HdmaChannelStage(CpuState *cpu) {
    enum { SETTING = 0 /* at Y */, STACK_BANK = 7 };
    Php(cpu, 0x879d);
    Sep(cpu, 0x879e, 0x20);
    Rep(cpu, 0x87a0, 0x10);
    Phb(cpu, 0x87a2);
    Txy(cpu, 0x87a3);
    if (!Bpl(cpu, 0x87a4)) {
        Tax(cpu, 0x87a6);
        LdaStack(cpu, 0x87a7, STACK_BANK);
        Pha(cpu, 0x87a9);
        Txa(cpu, 0x87aa);
        Plb(cpu, 0x87ab);
    }
    LdxAbsY(cpu, 0x87ac, SETTING);
    StxAbs(cpu, 0x87af, HDMA_STAGE);
    LdxAbsY(cpu, 0x87b2, SETTING + 2);
    StxAbs(cpu, 0x87b5, HDMA_STAGE + 2);
    Tax(cpu, 0x87b8);
    LdaAbsY(cpu, 0x87b9, SETTING + 4);
    StaAbs(cpu, 0x87bc, HDMA_STAGE + 4);
    LdaLongX(cpu, 0x87bf, HDMA_CHANNEL_OFFSETS);
    StaAbs(cpu, 0x87c3, HDMA_STAGE + 5);
    LdaImm(cpu, 0x87c6, 0x43);
    StaAbs(cpu, 0x87c8, HDMA_STAGE + 6);
    LdaLongX(cpu, 0x87cb, BIT_MASKS);
    StaAbs(cpu, 0x87cf, HDMA_STAGE + 7);
    Plb(cpu, 0x87d2);
    Plp(cpu, 0x87d3);
    return Rts(cpu, 0x87d4);
}

/* $80:8799 */
static RecompReturn HdmaChannelStageLong(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x8799, HdmaChannelStage));
    return Rtl(cpu, 0x879c);
}

/* Channel 4 drives the window registers from the table at A. The setting's
 * bank byte, WINDOW_HDMA + 4, is the caller's responsibility. */
static RecompReturn StageWindowHdma(CpuState *cpu, uint16_t pc, uint16_t control) {
    Php(cpu, pc);
    Rep(cpu, (uint16_t)(pc + 0x1), 0x30);
    StaAbs(cpu, (uint16_t)(pc + 0x3), WINDOW_HDMA + 2);
    LdaImm(cpu, (uint16_t)(pc + 0x6), control);
    StaAbs(cpu, (uint16_t)(pc + 0x9), WINDOW_HDMA);
    LdaImm(cpu, (uint16_t)(pc + 0xc), 4);
    LdxImm(cpu, (uint16_t)(pc + 0xf), WINDOW_HDMA);
    GUEST_CALL(JslBody(cpu, (uint16_t)(pc + 0x12), HdmaChannelStageLong));
    Plp(cpu, (uint16_t)(pc + 0x16));
    return Rtl(cpu, (uint16_t)(pc + 0x17));
}

/* $80:9091: two bytes per line to $2126/$2127. */
static RecompReturn HdmaStageWindow1(CpuState *cpu) {
    return StageWindowHdma(cpu, 0x9091, 0x2601);
}

/* $80:90A9: four bytes per line to $2126-$2129. */
static RecompReturn HdmaStageWindows(CpuState *cpu) {
    return StageWindowHdma(cpu, 0x90a9, 0x2604);
}

/* $80:90C1 */
static RecompReturn HdmaDisableChannel4(CpuState *cpu) {
    LdaImm(cpu, 0x90c1, 0x0010);
    TrbAbs(cpu, 0x90c4, HDMA_ENABLE);
    return Rtl(cpu, 0x90c7);
}

/* ---- Palette -------------------------------------------------------------- */

/* $80:90C8. Copy A bytes from $98:X to color Y and mark that half dirty. */
static RecompReturn PaletteCopy(CpuState *cpu) {
    Phy(cpu, 0x90c8);
    Phb(cpu, 0x90c9);
    Pha(cpu, 0x90ca);
    Tya(cpu, 0x90cb);
    AslA(cpu, 0x90cc);
    Clc(cpu, 0x90cd);
    AdcImm(cpu, 0x90ce, PALETTE_SHADOW);
    Tay(cpu, 0x90d1);
    Pla(cpu, 0x90d2);
    DecA(cpu, 0x90d3);
    Mvn(cpu, 0x90d4, 0x98, 0x00);
    Plb(cpu, 0x90d7);
    LdyImm(cpu, 0x90d8, 1);
    Pla(cpu, 0x90db);                /* first color */
    AndImm(cpu, 0x90dc, 0x0080);
    if (!Beq(cpu, 0x90df)) Iny(cpu, 0x90e1);
    Tya(cpu, 0x90e2);
    TsbAbs(cpu, 0x90e3, PALETTE_DIRTY);
    return Rtl(cpu, 0x90e6);
}

/* These set their own register widths. */
RecompReturn KdcHleUploadListQueue(CpuState *cpu) {
    return GuestEnter(cpu, 0x8696, 3, GuestNative(cpu), UploadListQueue);
}

RecompReturn KdcHleHdmaChannelStageLong(CpuState *cpu) {
    return GuestEnter(cpu, 0x8799, 3, GuestNative(cpu), HdmaChannelStageLong);
}

RecompReturn KdcHleHdmaChannelStage(CpuState *cpu) {
    return GuestEnter(cpu, 0x879d, 2, GuestNative(cpu), HdmaChannelStage);
}

RecompReturn KdcHleHdmaStageWindow1(CpuState *cpu) {
    return GuestEnter(cpu, 0x9091, 3, GuestNative(cpu), HdmaStageWindow1);
}

RecompReturn KdcHleHdmaStageWindows(CpuState *cpu) {
    return GuestEnter(cpu, 0x90a9, 3, GuestNative(cpu), HdmaStageWindows);
}

/* These inherit 16-bit registers. */
RecompReturn KdcHleUploadQueue(CpuState *cpu) {
    return GuestEnter(cpu, 0x86e6, 3, GuestNative16(cpu), UploadQueue);
}

RecompReturn KdcHleUploadBufferReserveLong(CpuState *cpu) {
    return GuestEnter(cpu, 0x8768, 3, GuestNative16(cpu), UploadBufferReserveLong);
}

RecompReturn KdcHleUploadBufferReserve(CpuState *cpu) {
    return GuestEnter(cpu, 0x876c, 2, GuestNative16(cpu), UploadBufferReserve);
}

RecompReturn KdcHleHdmaDisableChannel4(CpuState *cpu) {
    return GuestEnter(cpu, 0x90c1, 3, GuestNative16(cpu), HdmaDisableChannel4);
}

RecompReturn KdcHlePaletteCopy(CpuState *cpu) {
    return GuestEnter(cpu, 0x90c8, 3, GuestNative16(cpu), PaletteCopy);
}
