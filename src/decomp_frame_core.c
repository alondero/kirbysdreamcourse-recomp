/* The frame heartbeat, $80:8216-$80:84D6: the services the NMI handler runs in
 * vertical blank, and the waits of the main program that they end.
 *
 * The handler itself, $80:819E, stays original: it ends in RTI. It runs these
 * services only when the main program had finished its frame and was waiting
 * (LAG is zero); a late frame gets the counters and nothing else. */
#include "decomp_frame_core.h"

#include "decomp_65816.h"
#include "decomp_scene_memory.h"

enum {

    /* Direct page $0000. */
    SCRATCH = 0x14,
    HDMA_ENABLED = 0x16,
    HDMA_DMAP = 0x18, HDMA_TABLE = 0x1a, HDMA_TABLE_BANK = 0x1c,
    HDMA_CHANNEL = 0x1d,             /* address of its registers */
    HDMA_CHANNEL_BIT = 0x1f,         /* nonzero: a channel is staged */
    VBLANK_CALLBACK = 0x20,          /* runs once */
    REQUEST_READ = 0x22, REQUEST_WRITE = 0x24, REQUEST_BYTES = 0x26,
    LAG = 0x4b,                      /* nonzero while the main program computes */
    FRAME_FLAG = 0x4d,
    PAD_NOW = 0x4f, PAD_REPEATING = 0x57, PAD_NEW = 0x5f,      /* two pads each */
    PAD_HELD = 0x67, PLAYER_REPEAT = 0x69,
    REPEAT_TIMER = 0x6d, REPEAT_DELAY = 0x75, REPEAT_PERIOD = 0x77,
    NMI_ENABLED = 0x7d,
    FADE_PERIOD = 0x7f, FADE_STEP = 0x80, FADE_TIMER = 0x81,
    SCROLLS = 0x86,                  /* three layers, horizontal then vertical */
    LATE_WRITE_ADDRESS = 0x96, LATE_WRITE_VALUE = 0x98,
    PALETTE_REQUEST = 0xa0,          /* index of a PALETTE_REGIONS entry */

    REQUEST_SOURCE = 0x0203, REQUEST_SOURCE_BANK = 0x0205, REQUEST_ADDRESS = 0x0206,
    RESET_BUTTONS = 0x3030,          /* Start, Select, L and R */

    /* Saved execution contexts. */
    CONTEXT_DB = 0, CONTEXT_RETURN = 1, CONTEXT_STATUS = 4,
    CONTEXT_DP = 5, CONTEXT_STACK = 7,
    /* ContextSave and ContextRestore: on the stack, below the pushed data bank. */
    STACK_DB = 1, STACK_RETURN = 2,

    SOFT_RESET = 0x8331,             /* leaves through the context of the menu, $16D9 */
    DEMO_FRAME = 0x8491,             /* reads the recording; can leave through $16CF */
    FRAME_POLL = 0x8471, SCANLINE_POLL = 0x8478, BLANK_POLL = 0x84cc,
};
/* By request, eight bytes each: byte count, source, first color. */
#define PALETTE_REGIONS 0x808288u

/* ---- Vertical blank ------------------------------------------------------------ */

/* $80:8216. Step the fade every FADE_PERIOD frames, then write the brightness.
 * Fading below zero ends in forced blank with HDMA off. */
static RecompReturn BrightnessFade(CpuState *cpu) {
    enum { LATE_WRITE_REGISTER = 0 /* X = LATE_WRITE_ADDRESS */ };
    Sep(cpu, 0x8216, 0x20);
    LdaDp(cpu, 0x8218, FADE_STEP);
    bool write = Beq(cpu, 0x821a);
    if (!write) {
        DecDp(cpu, 0x821c, FADE_TIMER);
        if (!Bne(cpu, 0x821e)) {
            LdaDp(cpu, 0x8220, FADE_PERIOD);
            StaDp(cpu, 0x8222, FADE_TIMER);
            LdaDp(cpu, 0x8224, BRIGHTNESS);
            AndImm(cpu, 0x8226, 0x0f);
            Clc(cpu, 0x8228);
            AdcDp(cpu, 0x8229, FADE_STEP);
            bool ended = true;
            if (!Bpl(cpu, 0x822b)) {
                LdaImm(cpu, 0x822d, 0x80);
                StzAbs(cpu, 0x822f, HDMA_ENABLED);
                Bra(cpu, 0x8232);
            } else {
                CmpImm(cpu, 0x8234, 0x0f);
                ended = !Bcc(cpu, 0x8236);
            }
            if (ended) StzDp(cpu, 0x8238, FADE_STEP);
            StaDp(cpu, 0x823a, BRIGHTNESS);
            write = true;
        }
    }
    if (write) {
        LdaDp(cpu, 0x823c, BRIGHTNESS);
        StaAbs(cpu, 0x823e, INIDISP);
    }
    Rep(cpu, 0x8241, 0x30);
    LdxDp(cpu, 0x8243, LATE_WRITE_ADDRESS);
    if (!Beq(cpu, 0x8245)) {
        StzDp(cpu, 0x8247, LATE_WRITE_ADDRESS);
        Sep(cpu, 0x8249, 0x20);
        LdaDp(cpu, 0x824b, LATE_WRITE_VALUE);
        StaDpX(cpu, 0x824d, LATE_WRITE_REGISTER);
    }
    return Rts(cpu, 0x824f);
}

/* $80:8250. Copy the requested part of the palette from $7E to CGRAM. */
static RecompReturn PaletteUpload(CpuState *cpu) {
    Rep(cpu, 0x8250, 0x20);
    Rep(cpu, 0x8252, 0x10);
    LdaAbs(cpu, 0x8254, PALETTE_REQUEST);
    if (!Beq(cpu, 0x8257)) {
        AslA(cpu, 0x8259);
        AslA(cpu, 0x825a);
        AslA(cpu, 0x825b);
        Tax(cpu, 0x825c);
        LdaLongX(cpu, 0x825d, PALETTE_REGIONS);
        StaAbs(cpu, 0x8261, DAS0L);
        LdaLongX(cpu, 0x8264, PALETTE_REGIONS + 2);
        StaAbs(cpu, 0x8268, A1T0L);
        LdaLongX(cpu, 0x826b, PALETTE_REGIONS + 4);
        Sep(cpu, 0x826f, 0x20);
        StaAbs(cpu, 0x8271, CGADD);
        StzAbs(cpu, 0x8274, DMAP0);
        StzAbs(cpu, 0x8277, A1B0);
        LdaImm(cpu, 0x827a, 0x22);
        StaAbs(cpu, 0x827c, BBAD0);
        LdaImm(cpu, 0x827f, 1);
        StaAbs(cpu, 0x8281, MDMAEN);
        StzAbs(cpu, 0x8284, PALETTE_REQUEST);
    }
    return Rts(cpu, 0x8287);
}

/* $80:82CE. Both pads, last one first. PAD_REPEATING holds the buttons of a new
 * press and again each time the timer runs out while they stay down; the timer
 * restarts only if no direction was held before. A pad whose identity bits are
 * not zero is no standard pad and reads as idle. */
static RecompReturn JoypadRead(CpuState *cpu) {
    Rep(cpu, 0x82ce, 0x30);
    LdxImm(cpu, 0x82d0, 2);
    do {
        LdaAbsX(cpu, 0x82d3, JOY1L);
        StaDp(cpu, 0x82d6, SCRATCH);
        AndImm(cpu, 0x82d8, 0x000f);
        if (!Beq(cpu, 0x82db)) StzDp(cpu, 0x82dd, SCRATCH);
        LdaDpX(cpu, 0x82df, PAD_NOW);
        Tay(cpu, 0x82e1);
        EorImm(cpu, 0x82e2, 0xffff);
        AndDp(cpu, 0x82e5, SCRATCH);
        StaDpX(cpu, 0x82e7, PAD_NEW);
        LdaDp(cpu, 0x82e9, SCRATCH);
        CmpDpX(cpu, 0x82eb, PAD_NOW);
        StaDpX(cpu, 0x82ed, PAD_NOW);
        if (!Beq(cpu, 0x82ef)) {
            LdaDpX(cpu, 0x82f1, PAD_NEW);
            StaDpX(cpu, 0x82f3, PAD_REPEATING);
            Tya(cpu, 0x82f5);
            AndImm(cpu, 0x82f6, 0x0f00);
            if (!Bne(cpu, 0x82f9)) {
                LdaDp(cpu, 0x82fb, REPEAT_DELAY);
                StaDpX(cpu, 0x82fd, REPEAT_TIMER);
                Bra(cpu, 0x82ff);
            }
        } else {
            LdyDpX(cpu, 0x8301, REPEAT_TIMER);
            if (!Beq(cpu, 0x8303)) {
                DecDpX(cpu, 0x8305, REPEAT_TIMER);
                StzDpX(cpu, 0x8307, PAD_REPEATING);
                Bra(cpu, 0x8309);
            } else {
                StaDpX(cpu, 0x830b, PAD_REPEATING);
                LdaDp(cpu, 0x830d, REPEAT_PERIOD);
                StaDpX(cpu, 0x830f, REPEAT_TIMER);
            }
        }
        Dex(cpu, 0x8311);
        Dex(cpu, 0x8312);
    } while (Bpl(cpu, 0x8313));

    LdxAbs(cpu, 0x8315, ACTIVE_PAD);
    LdaDpX(cpu, 0x8318, PAD_NOW);
    StaDp(cpu, 0x831a, PAD_HELD);
    LdaDpX(cpu, 0x831c, PAD_NEW);
    StaDp(cpu, 0x831e, PAD_PRESSED);
    LdaDpX(cpu, 0x8320, PAD_REPEATING);
    StaDp(cpu, 0x8322, PLAYER_REPEAT);
    LdaAbs(cpu, 0x8324, RESET_ALLOWED);
    if (!Beq(cpu, 0x8327)) {
        LdaAbsX(cpu, 0x8329, PAD_NOW);
        CmpImm(cpu, 0x832c, RESET_BUTTONS);
        /* The soft reset leaves the handler through the context at $16D9. */
        if (!Bne(cpu, 0x832f)) return GuestResumeOriginal(cpu, SOFT_RESET);
    }
    return Rts(cpu, 0x8346);
}

/* $80:8347. Each PPU scroll register takes its low byte, then its high byte. */
static RecompReturn ScrollUpload(CpuState *cpu) {
    Sep(cpu, 0x8347, 0x20);
    for (unsigned i = 0; i < 12; ++i) {
        const uint16_t pc = (uint16_t)(0x8349 + 5 * i);
        LdaDp(cpu, pc, (uint8_t)(SCROLLS + i));
        StaAbs(cpu, (uint16_t)(pc + 2), (uint16_t)(BG1HOFS + i / 2));
    }
    return Rts(cpu, 0x8385);
}

/* $80:8386. Run every queued request {kind, byte count, source, address}. */
static RecompReturn VramRequestsUpload(CpuState *cpu) {
    Rep(cpu, 0x8386, 0x30);
    LdxDp(cpu, 0x8388, REQUEST_READ);
    Bra(cpu, 0x838a);
    for (;;) {
        CpxDp(cpu, 0x83c9, REQUEST_WRITE);
        if (!Bne(cpu, 0x83cb)) break;
        LdaAbsX(cpu, 0x838c, VRAM_REQUESTS);
        AndImm(cpu, 0x838f, 0x00ff);
        Tay(cpu, 0x8392);
        LdaAbsY(cpu, 0x8393, DMA_KINDS);
        StaAbs(cpu, 0x8396, DMAP0);
        LdaAbsX(cpu, 0x8399, VRAM_REQUESTS + 1);
        StaAbs(cpu, 0x839c, DAS0L);
        LdaAbsX(cpu, 0x839f, REQUEST_SOURCE);
        StaAbs(cpu, 0x83a2, A1T0L);
        LdaAbsX(cpu, 0x83a5, REQUEST_ADDRESS);
        StaAbs(cpu, 0x83a8, VMADDL);
        Sep(cpu, 0x83ab, 0x20);
        LdaAbsY(cpu, 0x83ad, DMA_KINDS + 2);
        StaAbs(cpu, 0x83b0, VMAIN);
        LdaAbsX(cpu, 0x83b3, REQUEST_SOURCE_BANK);
        StaAbs(cpu, 0x83b6, A1B0);
        LdaImm(cpu, 0x83b9, 1);
        StaAbs(cpu, 0x83bb, MDMAEN);
        Rep(cpu, 0x83be, 0x20);
        Txa(cpu, 0x83c0);
        Clc(cpu, 0x83c1);
        AdcImm(cpu, 0x83c2, 8);
        AndImm(cpu, 0x83c5, 0x01ff);
        Tax(cpu, 0x83c8);
    }
    StxDp(cpu, 0x83cd, REQUEST_READ);
    StzDp(cpu, 0x83cf, REQUEST_BYTES);
    return Rts(cpu, 0x83d1);
}

/* $80:83E7. Write the staged channel's registers and mark it enabled. */
static RecompReturn HdmaChannelCommit(CpuState *cpu) {
    enum { /* of the channel at X */ CHANNEL_DMAP = 0, CHANNEL_TABLE = 2, CHANNEL_TABLE_BANK = 4 };
    LdxDp(cpu, 0x83e7, HDMA_CHANNEL);
    LdyDp(cpu, 0x83e9, HDMA_DMAP);
    StyDpX(cpu, 0x83eb, CHANNEL_DMAP);
    LdyDp(cpu, 0x83ed, HDMA_TABLE);
    StyDpX(cpu, 0x83ef, CHANNEL_TABLE);
    LdaDp(cpu, 0x83f1, HDMA_TABLE_BANK);
    StaDpX(cpu, 0x83f3, CHANNEL_TABLE_BANK);
    LdaDp(cpu, 0x83f5, HDMA_CHANNEL_BIT);
    TsbDp(cpu, 0x83f7, HDMA_ENABLED);
    StzDp(cpu, 0x83f9, HDMA_CHANNEL_BIT);
    return Rts(cpu, 0x83fb);
}
/* $80:83D2. Commit a staged channel and enable HDMA, unless the screen is
 * blanked. */
static RecompReturn HdmaCommit(CpuState *cpu) {
    Sep(cpu, 0x83d2, 0x20);
    Rep(cpu, 0x83d4, 0x10);
    LdaDp(cpu, 0x83d6, HDMA_CHANNEL_BIT);
    if (!Beq(cpu, 0x83d8)) GUEST_CALL(JsrBody(cpu, 0x83da, HdmaChannelCommit));
    LdaDp(cpu, 0x83dd, BRIGHTNESS);
    if (!Bmi(cpu, 0x83df)) {
        LdaDp(cpu, 0x83e1, HDMA_ENABLED);
        StaAbs(cpu, 0x83e3, HDMAEN);
    }
    return Rts(cpu, 0x83e6);
}
/* $80:83FC. For the main program, outside vertical blank. */
static RecompReturn HdmaChannelCommitLong(CpuState *cpu) {
    Php(cpu, 0x83fc);
    Phd(cpu, 0x83fd);
    Pea(cpu, 0x83fe, 0x0000);
    Pld(cpu, 0x8401);
    Sep(cpu, 0x8402, 0x20);
    Rep(cpu, 0x8404, 0x10);
    GUEST_CALL(JsrBody(cpu, 0x8406, HdmaChannelCommit));
    Pld(cpu, 0x8409);
    Plp(cpu, 0x840a);
    return Rtl(cpu, 0x840b);
}

/* $80:840C. Run the one-shot callback; its RTS returns to the handler. */
static RecompReturn VblankCallback(CpuState *cpu) {
    Rep(cpu, 0x840c, 0x30);
    LdaDp(cpu, 0x840e, VBLANK_CALLBACK);
    if (!Bne(cpu, 0x8410)) return Rts(cpu, 0x8412);
    StaDp(cpu, 0x8413, SCRATCH);
    StzDp(cpu, 0x8415, VBLANK_CALLBACK);
    return GuestResumeOriginal(cpu, JmpInd(cpu, 0x8417, SCRATCH));
}

/* ---- Saved contexts --------------------------------------------------------------- */

/* $80:841A. Save the caller's return address, status, direct page and stack in
 * the record at $00:A, and return zero. Restoring it returns there again, with
 * the value given to ContextRestore. */
static RecompReturn ContextSave(CpuState *cpu) {
    Tay(cpu, 0x841a);
    Phb(cpu, 0x841b);
    Pea(cpu, 0x841c, 0x0000);
    Plb(cpu, 0x841f);
    Plb(cpu, 0x8420);
    LdaStack(cpu, 0x8421, STACK_DB);        /* DB and the first byte of three */
    StaAbsY(cpu, 0x8423, CONTEXT_DB);
    LdaStack(cpu, 0x8426, STACK_RETURN + 1);
    StaAbsY(cpu, 0x8428, CONTEXT_RETURN + 1);
    Php(cpu, 0x842b);
    Php(cpu, 0x842c);
    Pla(cpu, 0x842d);
    StaAbsY(cpu, 0x842e, CONTEXT_STATUS);
    Tdc(cpu, 0x8431);
    StaAbsY(cpu, 0x8432, CONTEXT_DP);
    Tsc(cpu, 0x8435);
    StaAbsY(cpu, 0x8436, CONTEXT_STACK);
    Plb(cpu, 0x8439);
    LdaImm(cpu, 0x843a, 0);
    return Rtl(cpu, 0x843d);
}
/* $80:843E. A = record, X = value to return. */
static RecompReturn ContextRestore(CpuState *cpu) {
    Tay(cpu, 0x843e);
    Pea(cpu, 0x843f, 0x0000);
    Plb(cpu, 0x8442);
    Plb(cpu, 0x8443);
    LdaAbsY(cpu, 0x8444, CONTEXT_STACK);
    Tcs(cpu, 0x8447);
    LdaAbsY(cpu, 0x8448, CONTEXT_DP);
    Tcd(cpu, 0x844b);
    LdaAbsY(cpu, 0x844c, CONTEXT_STATUS - 1);
    Pha(cpu, 0x844f);
    Plp(cpu, 0x8450);
    Plp(cpu, 0x8451);
    LdaAbsY(cpu, 0x8452, CONTEXT_DB);
    StaStack(cpu, 0x8455, STACK_DB);
    LdaAbsY(cpu, 0x8457, CONTEXT_RETURN + 1);
    StaStack(cpu, 0x845a, STACK_RETURN + 1);
    Plb(cpu, 0x845c);
    Txa(cpu, 0x845d);
    return Rtl(cpu, 0x845e);
}

/* ---- Frame waits -------------------------------------------------------------------- */

/* $80:8463. End the main program's frame: clear LAG, which lets the next NMI run
 * the services above, and wait for it. With NMIs off, wait for the start of
 * vertical blank instead. src/decomp_stage4_entries.c has the polls; without it
 * the interpreter runs them, and replays an idle one to the frame's deadline. */
static RecompReturn FrameWait(CpuState *cpu) {
    Php(cpu, 0x8463);
    Rep(cpu, 0x8464, 0x20);
    Pha(cpu, 0x8466);
    StzAbs(cpu, 0x8467, LAG);
    Sep(cpu, 0x846a, 0x20);
    BitAbs(cpu, 0x846c, NMI_ENABLED);
    return GuestResumeOriginal(cpu, Bpl(cpu, 0x846f) ? SCANLINE_POLL : FRAME_POLL);
}
/* $8484. A frame has begun; the caller's A and P are on the stack. */
static RecompReturn FrameWaitDone(CpuState *cpu) {
    StzAbs(cpu, 0x8484, FRAME_FLAG);
    Rep(cpu, 0x8487, 0x20);
    IncAbs(cpu, 0x8489, LAG);
    LdaAbs(cpu, 0x848c, DEMO_MODE);
    /* A demo takes its buttons from a recording, and ends when the player presses one. */
    if (!Beq(cpu, 0x848f)) return GuestResumeOriginal(cpu, DEMO_FRAME);
    Pla(cpu, 0x84ae);
    Plp(cpu, 0x84af);
    return Rts(cpu, 0x84b0);
}
/* $80:845F */
static RecompReturn FrameWaitLong(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x845f, FrameWait));
    return Rtl(cpu, 0x8462);
}

/* $80:84BE. Blank the screen, turn HDMA off and wait for that to take effect.
 * Unlike FrameWait it leaves LAG clear. */
static RecompReturn BlankWait(CpuState *cpu) {
    Php(cpu, 0x84be);
    Sep(cpu, 0x84bf, 0x20);
    LdaImm(cpu, 0x84c1, 0x80);
    TsbAbs(cpu, 0x84c3, BRIGHTNESS);
    StzAbs(cpu, 0x84c6, HDMA_ENABLED);
    StzAbs(cpu, 0x84c9, LAG);
    return GuestResumeOriginal(cpu, BLANK_POLL);
}
/* $84D1 */
static RecompReturn BlankWaitDone(CpuState *cpu) {
    StzAbs(cpu, 0x84d1, FRAME_FLAG);
    Plp(cpu, 0x84d4);
    return Rts(cpu, 0x84d5);
}
/* $80:84BA */
static RecompReturn BlankWaitLong(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x84ba, BlankWait));
    return Rtl(cpu, 0x84bd);
}

/* ---- Entry points --------------------------------------------------------------------- */

/* Inside the NMI handler no deadline applies, so these bodies run to their
 * return or to the one instruction they hand over at. */
RecompReturn KdcHleBrightnessFade(CpuState *cpu) {
    return GuestEnter(cpu, 0x8216, 2, GuestNative(cpu), BrightnessFade);
}
RecompReturn KdcHlePaletteUpload(CpuState *cpu) {
    return GuestEnter(cpu, 0x8250, 2, GuestNative(cpu), PaletteUpload);
}
RecompReturn KdcHleJoypadRead(CpuState *cpu) {
    return GuestEnter(cpu, 0x82ce, 2, GuestNative(cpu), JoypadRead);
}
RecompReturn KdcHleScrollUpload(CpuState *cpu) {
    return GuestEnter(cpu, 0x8347, 2, GuestNative(cpu), ScrollUpload);
}
RecompReturn KdcHleVramRequestsUpload(CpuState *cpu) {
    return GuestEnter(cpu, 0x8386, 2, GuestNative(cpu), VramRequestsUpload);
}
RecompReturn KdcHleHdmaCommit(CpuState *cpu) {
    return GuestEnter(cpu, 0x83d2, 2, GuestNative(cpu), HdmaCommit);
}
RecompReturn KdcHleHdmaChannelCommit(CpuState *cpu) {
    return GuestEnter(cpu, 0x83e7, 2, GuestNative(cpu) && cpu->m_flag && !cpu->x_flag,
                      HdmaChannelCommit);
}
RecompReturn KdcHleVblankCallback(CpuState *cpu) {
    return GuestEnter(cpu, 0x840c, 2, GuestNative(cpu), VblankCallback);
}

RecompReturn KdcHleHdmaChannelCommitLong(CpuState *cpu) {
    return GuestEnter(cpu, 0x83fc, 3, GuestNative(cpu), HdmaChannelCommitLong);
}
RecompReturn KdcHleContextSave(CpuState *cpu) {
    return GuestEnter(cpu, 0x841a, 3, GuestNative16(cpu), ContextSave);
}
/* Its RTL leaves a stack no caller of this routine knows, so only interpreted
 * jumps to it enter here: src/recovered_entries.c. */
RecompReturn KdcHleContextRestore(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x843e, ContextRestore)
                              : GuestDecline(cpu, 0x843e);
}
RecompReturn KdcHleFrameWaitLong(CpuState *cpu) {
    return GuestEnter(cpu, 0x845f, 3, GuestNative(cpu), FrameWaitLong);
}
RecompReturn KdcHleFrameWait(CpuState *cpu) {
    return GuestEnter(cpu, 0x8463, 2, GuestNative(cpu), FrameWait);
}
RecompReturn KdcHleFrameWaitDone(CpuState *cpu) {
    return GuestNative(cpu) ? GuestContinue(cpu, 0x8484, FrameWaitDone)
                            : GuestDecline(cpu, 0x8484);
}
RecompReturn KdcHleBlankWaitLong(CpuState *cpu) {
    return GuestEnter(cpu, 0x84ba, 3, GuestNative(cpu), BlankWaitLong);
}
RecompReturn KdcHleBlankWait(CpuState *cpu) {
    return GuestEnter(cpu, 0x84be, 2, GuestNative(cpu), BlankWait);
}
RecompReturn KdcHleBlankWaitDone(CpuState *cpu) {
    return GuestNative(cpu) ? GuestContinue(cpu, 0x84d1, BlankWaitDone)
                            : GuestDecline(cpu, 0x84d1);
}
