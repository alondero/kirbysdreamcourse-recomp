/* Music, sound effects, volume and transfers to the sound CPU,
 * $80:B4AC-$80:B729.
 *
 * The driver on the sound CPU takes commands through its four ports: a song or
 * control number in port 0, an effect in port 1 and the volume in port 2. An
 * effect number is sent with bit 7 toggled, so that repeating an effect still
 * changes the port. Command $FF switches the driver to its transfer mode, which
 * receives blocks of words until a block of size zero. */
#include "decomp_sound.h"

#include "decomp_65816.h"

enum {
    APU_COMMAND = 0x2140, APU_EFFECT = 0x2141,
    APU_VOLUME = 0x2142, APU_DATA = 0x2142,

    EFFECT_TOGGLE = 0x1002,          /* 0 or $80 */
    VOLUME = 0x1003,
    CURRENT_SONG = 0x1004,
    LAST_EFFECT = 0x1006,
    CHANNEL_PRIORITY = 0x1008,       /* three channels, one word each */
    CHANNEL_TIMER = 0x100e,          /* the NMI handler counts these down */
    EFFECTS_MUTED = 0x1014,
    FADE_TARGET = 0x1016,
    FADE_STEP = 0x1017,              /* signed; zero: no fade */
    RESET_ALLOWED = 0x16cd,          /* zero: ignore the soft-reset buttons */

    LAST_CHANNEL = 4,
    FIRST_SONG = 0x7e,               /* smaller numbers are driver controls */
    TRANSFER_READY = 0xeedd,

    /* Direct page. */
    BLOCK = 0xa0, BLOCK_BANK = 0xa2,
    HANDSHAKE = 0xa4,                /* value expected back in port 0 */
    BLOCK_LEFT = 0xa6,
    BLOCK_LIST = 0xa8, BLOCK_LIST_BANK = 0xaa,
};
#define EFFECT_CHANNELS 0x80b7c9u    /* bit n: needs channel n */
#define EFFECT_PRIORITY 0x80b847u
#define EFFECT_DURATION 0x80b8c5u
#define BANK_BLOCK_LISTS 0x80b729u
#define SONG_ADDRESSES 0x80b745u     /* 24-bit address in four bytes */
#define SONG_BANKS 0x80b747u

/* ---- Transfers --------------------------------------------------------------- */

/* The rest of the block at BLOCK: its destination and data, a word per
 * handshake. A = the block's remaining bytes; X = the handshake; X is 8-bit. */
static void SendWords(CpuState *cpu, bool word_loaded) {
    for (;;) {
        if (!word_loaded) LdaDpLong(cpu, 0xb6d0, BLOCK);
        word_loaded = false;
        do CpxAbs(cpu, 0xb6d2, APU_COMMAND); while (Bne(cpu, 0xb6d5));
        StaAbs(cpu, 0xb6d7, APU_DATA);
        StxAbs(cpu, 0xb6da, APU_COMMAND);
        Inx(cpu, 0xb6dd);
        IncDp(cpu, 0xb6de, BLOCK);
        DecDp(cpu, 0xb6e0, BLOCK_LEFT);
        if (Beq(cpu, 0xb6e2)) return;            /* odd size: one byte left */
        IncDp(cpu, 0xb6e4, BLOCK);
        DecDp(cpu, 0xb6e6, BLOCK_LEFT);
        if (!Bne(cpu, 0xb6e8)) break;
    }
    Bra(cpu, 0xb6ea);
}

/* $B6B8: blocks of {size, destination, data} until a size of zero. */
static RecompReturn SendBlocks(CpuState *cpu) {
    for (;;) {
        LdaDpLong(cpu, 0xb6b8, BLOCK);
        if (Beq(cpu, 0xb6ba)) break;
        do CpxAbs(cpu, 0xb6bc, APU_COMMAND); while (Bne(cpu, 0xb6bf));
        StaAbs(cpu, 0xb6c1, APU_DATA);
        StxAbs(cpu, 0xb6c4, APU_COMMAND);
        Inx(cpu, 0xb6c7);
        IncDp(cpu, 0xb6c8, BLOCK);
        IncDp(cpu, 0xb6ca, BLOCK);
        IncA(cpu, 0xb6cc);                       /* the destination word */
        IncA(cpu, 0xb6cd);
        StaDp(cpu, 0xb6ce, BLOCK_LEFT);
        SendWords(cpu, false);
    }
    Rep(cpu, 0xb6ec, 0x10);
    StxDp(cpu, 0xb6ee, HANDSHAKE);
    return Rts(cpu, 0xb6f0);
}
static RecompReturn NextWord(CpuState *cpu) {
    SendWords(cpu, false);
    return SendBlocks(cpu);
}
static RecompReturn PollWord(CpuState *cpu) {
    SendWords(cpu, true);
    return SendBlocks(cpu);
}

/* $80:B6B4. DB = $00. */
static RecompReturn TransferSend(CpuState *cpu) {
    Sep(cpu, 0xb6b4, 0x10);
    LdxDp(cpu, 0xb6b6, HANDSHAKE);
    return SendBlocks(cpu);
}

/* $B702: the driver clears port 0 once it runs normally again. */
static RecompReturn PollIdle(CpuState *cpu) {
    do LdaAbs(cpu, 0xb702, APU_COMMAND); while (Bne(cpu, 0xb705));
    Rep(cpu, 0xb707, 0x20);
    return Rts(cpu, 0xb709);
}
/* $80:B6F1. Send the zero size that ends the transfer. */
static RecompReturn TransferEnd(CpuState *cpu) {
    Sep(cpu, 0xb6f1, 0x20);
    LdaDp(cpu, 0xb6f3, HANDSHAKE);
    do CmpAbs(cpu, 0xb6f5, APU_COMMAND); while (Bne(cpu, 0xb6f8));
    Rep(cpu, 0xb6fa, 0x20);
    StzAbs(cpu, 0xb6fc, APU_DATA);
    StaAbs(cpu, 0xb6ff, APU_COMMAND);
    return PollIdle(cpu);
}

/* $B718: ask for transfer mode until the driver announces it. */
static RecompReturn PollReady(CpuState *cpu) {
    do {
        LdaImm(cpu, 0xb718, 0x00ff);
        StaAbs(cpu, 0xb71b, APU_COMMAND);
        LdaAbs(cpu, 0xb71e, APU_COMMAND);
        CmpImm(cpu, 0xb721, TRANSFER_READY);
    } while (Bne(cpu, 0xb724));
    StaDp(cpu, 0xb726, HANDSHAKE);
    return Rts(cpu, 0xb728);
}
/* $80:B70A. DB = $00. */
static RecompReturn TransferBegin(CpuState *cpu) {
    StzAbs(cpu, 0xb70a, APU_DATA);
    StzAbs(cpu, 0xb70d, APU_COMMAND);
    do {
        LdaAbs(cpu, 0xb710, APU_COMMAND);
        CmpImm(cpu, 0xb713, 0);
    } while (Bne(cpu, 0xb716));
    return PollReady(cpu);
}

/* $80:B651. A = bank number. Sends each block sequence in the bank's list and
 * resets the sound state, at full volume. */
static RecompReturn SoundBankLoad(CpuState *cpu) {
    Phb(cpu, 0xb651);
    Pea(cpu, 0xb652, 0x0000);
    Plb(cpu, 0xb655);
    Plb(cpu, 0xb656);
    AslA(cpu, 0xb657);
    Tax(cpu, 0xb658);
    LdaLongX(cpu, 0xb659, BANK_BLOCK_LISTS);
    StaDp(cpu, 0xb65d, BLOCK_LIST);
    LdaImm(cpu, 0xb65f, 0x0080);
    StaDp(cpu, 0xb662, BLOCK_LIST_BANK);
    GUEST_CALL(JsrBody(cpu, 0xb664, TransferBegin));
    for (;;) {
        LdaDpLong(cpu, 0xb667, BLOCK_LIST);
        if (Beq(cpu, 0xb669)) break;
        StaDp(cpu, 0xb66b, BLOCK);
        IncDp(cpu, 0xb66d, BLOCK_LIST);
        IncDp(cpu, 0xb66f, BLOCK_LIST);
        LdaDpLong(cpu, 0xb671, BLOCK_LIST);
        StaDp(cpu, 0xb673, BLOCK_BANK);
        IncDp(cpu, 0xb675, BLOCK_LIST);
        IncDp(cpu, 0xb677, BLOCK_LIST);
        GUEST_CALL(JsrBody(cpu, 0xb679, TransferSend));
        Bra(cpu, 0xb67c);
    }
    GUEST_CALL(JsrBody(cpu, 0xb67e, TransferEnd));
    StzAbs(cpu, 0xb681, CURRENT_SONG);
    StzAbs(cpu, 0xb684, LAST_EFFECT);
    StzAbs(cpu, 0xb687, EFFECTS_MUTED);
    StzAbs(cpu, 0xb68a, CHANNEL_PRIORITY);
    StzAbs(cpu, 0xb68d, CHANNEL_PRIORITY + 2);
    StzAbs(cpu, 0xb690, CHANNEL_PRIORITY + 4);
    Plb(cpu, 0xb693);
    LdaImm(cpu, 0xb694, 0x00ff);
    StaAbs(cpu, 0xb697, VOLUME);
    return Rtl(cpu, 0xb69a);
}

/* $80:B69B. A = song number less FIRST_SONG. */
static RecompReturn SongLoad(CpuState *cpu) {
    AslA(cpu, 0xb69b);
    AslA(cpu, 0xb69c);
    Tax(cpu, 0xb69d);
    LdaLongX(cpu, 0xb69e, SONG_BANKS);
    StaDp(cpu, 0xb6a2, BLOCK_BANK);
    LdaLongX(cpu, 0xb6a4, SONG_ADDRESSES);
    StaDp(cpu, 0xb6a8, BLOCK);
    GUEST_CALL(JsrBody(cpu, 0xb6aa, TransferBegin));
    GUEST_CALL(JsrBody(cpu, 0xb6ad, TransferSend));
    GUEST_CALL(JsrBody(cpu, 0xb6b0, TransferEnd));
    return Rts(cpu, 0xb6b3);
}

/* ---- Music --------------------------------------------------------------------- */

static void EnterBankZero(CpuState *cpu, uint16_t pc) {
    Phb(cpu, pc);
    Pea(cpu, (uint16_t)(pc + 1), 0x0000);
    Plb(cpu, (uint16_t)(pc + 4));
    Plb(cpu, (uint16_t)(pc + 5));
    AndImm(cpu, (uint16_t)(pc + 6), 0x00ff);
}
static void StopMusic(CpuState *cpu, uint16_t pc) {
    LdaImm(cpu, pc, 0);
    StaAbs(cpu, (uint16_t)(pc + 3), APU_COMMAND);
    StaAbs(cpu, (uint16_t)(pc + 6), APU_DATA);
    StzAbs(cpu, (uint16_t)(pc + 9), CURRENT_SONG);
}
/* The loaded song is always driver command FIRST_SONG. */
static void StartLoadedSong(CpuState *cpu, uint16_t pc) {
    LdaImm(cpu, pc, FIRST_SONG);
    Sep(cpu, (uint16_t)(pc + 3), 0x20);
    StaAbs(cpu, (uint16_t)(pc + 5), APU_COMMAND);
    LdaAbs(cpu, (uint16_t)(pc + 8), VOLUME);
    StaAbs(cpu, (uint16_t)(pc + 11), APU_VOLUME);
    Rep(cpu, (uint16_t)(pc + 14), 0x20);
}

/* $80:B4AC. A = song: zero stops the music; otherwise load the song unless it
 * already is, and start it. The soft reset is held off during the transfer. */
static RecompReturn MusicPlay(CpuState *cpu) {
    StzAbs(cpu, 0xb4ac, RESET_ALLOWED);
    EnterBankZero(cpu, 0xb4af);
    if (!Bne(cpu, 0xb4b8)) {
        StopMusic(cpu, 0xb4ba);
        Plb(cpu, 0xb4c6);
        return Rtl(cpu, 0xb4c7);                 /* and stays held off */
    }
    CmpImm(cpu, 0xb4c8, FIRST_SONG);
    if (!Bcc(cpu, 0xb4cb)) {
        CmpAbs(cpu, 0xb4cd, CURRENT_SONG);
        if (!Beq(cpu, 0xb4d0)) {
            StaAbs(cpu, 0xb4d2, CURRENT_SONG);
            Sec(cpu, 0xb4d5);
            SbcImm(cpu, 0xb4d6, FIRST_SONG);
            GUEST_CALL(JsrBody(cpu, 0xb4d9, SongLoad));
        }
        StartLoadedSong(cpu, 0xb4dc);
    }
    Plb(cpu, 0xb4ec);
    IncAbs(cpu, 0xb4ed, RESET_ALLOWED);
    return Rtl(cpu, 0xb4f0);
}

/* $80:B4F1. Start or stop the song that is loaded. */
static RecompReturn MusicStart(CpuState *cpu) {
    EnterBankZero(cpu, 0xb4f1);
    if (!Bne(cpu, 0xb4fa)) {
        StopMusic(cpu, 0xb4fc);
        Bra(cpu, 0xb508);
    } else {
        CmpImm(cpu, 0xb50a, FIRST_SONG);
        if (!Bcc(cpu, 0xb50d)) StartLoadedSong(cpu, 0xb50f);
    }
    Plb(cpu, 0xb51f);
    return Rtl(cpu, 0xb520);
}

/* $80:B521. Load a song without starting it. */
static RecompReturn MusicLoad(CpuState *cpu) {
    EnterBankZero(cpu, 0xb521);
    if (!Beq(cpu, 0xb52a)) {
        CmpImm(cpu, 0xb52c, FIRST_SONG);
        if (!Bcc(cpu, 0xb52f)) {
            CmpAbs(cpu, 0xb531, CURRENT_SONG);
            if (!Beq(cpu, 0xb534)) {
                StaAbs(cpu, 0xb536, CURRENT_SONG);
                Sec(cpu, 0xb539);
                SbcImm(cpu, 0xb53a, FIRST_SONG);
                GUEST_CALL(JsrBody(cpu, 0xb53d, SongLoad));
            }
        }
    }
    Plb(cpu, 0xb540);
    return Rtl(cpu, 0xb541);
}

/* ---- Sound effects --------------------------------------------------------------- */

/* $80:B5A4. C = effect X may take channel Y from what plays there. */
static RecompReturn EffectClaim(CpuState *cpu) {
    Pha(cpu, 0xb5a4);
    LdaLongX(cpu, 0xb5a5, EFFECT_PRIORITY);
    AndImm(cpu, 0xb5a9, 0x00ff);
    CmpAbsY(cpu, 0xb5ac, CHANNEL_PRIORITY);
    Pla(cpu, 0xb5af);
    return Rts(cpu, 0xb5b0);
}
/* $80:B5B1. Reserve channel Y for effect X. */
static RecompReturn EffectReserve(CpuState *cpu) {
    Pha(cpu, 0xb5b1);
    Phx(cpu, 0xb5b2);
    LdaLongX(cpu, 0xb5b3, EFFECT_PRIORITY);
    AndImm(cpu, 0xb5b7, 0x00ff);
    StaAbsY(cpu, 0xb5ba, CHANNEL_PRIORITY);
    LdaLongX(cpu, 0xb5bd, EFFECT_DURATION);
    AndImm(cpu, 0xb5c1, 0x00ff);
    StaAbsY(cpu, 0xb5c4, CHANNEL_TIMER);
    Plx(cpu, 0xb5c7);
    Pla(cpu, 0xb5c8);
    return Rts(cpu, 0xb5c9);
}

/* The effect's next channel bit, 14 bytes a time. A channel reserved before a
 * later one refuses stays reserved although the effect is dropped. */
static RecompReturn TakeChannel(CpuState *cpu, uint16_t pc, uint16_t channel,
                                bool *refused) {
    LsrA(cpu, pc);
    if (Bcc(cpu, (uint16_t)(pc + 1))) return RECOMP_RETURN_NORMAL;
    LdyImm(cpu, (uint16_t)(pc + 3), channel);
    GUEST_CALL(JsrBody(cpu, (uint16_t)(pc + 6), EffectClaim));
    *refused = Bcc(cpu, (uint16_t)(pc + 9));
    if (*refused) return RECOMP_RETURN_NORMAL;
    GUEST_CALL(JsrBody(cpu, (uint16_t)(pc + 11), EffectReserve));
    return RECOMP_RETURN_NORMAL;
}

/* $80:B542. A = effect; zero frees the channels and sends no effect. Returns
 * the effect in A, or $FFFF if it was dropped. */
static RecompReturn EffectPlay(CpuState *cpu) {
    Tax(cpu, 0xb542);
    if (!Bne(cpu, 0xb543)) {
        LdxImm(cpu, 0xb545, LAST_CHANNEL);
        do {
            StzAbsX(cpu, 0xb548, CHANNEL_PRIORITY);
            Dex(cpu, 0xb54b);
            Dex(cpu, 0xb54c);
        } while (Bpl(cpu, 0xb54d));
        LdxImm(cpu, 0xb54f, 0);
        Bra(cpu, 0xb552);
    } else {
        LdaAbs(cpu, 0xb554, EFFECTS_MUTED);
        bool refused = Bne(cpu, 0xb557);
        if (!refused) LdaLongX(cpu, 0xb559, EFFECT_CHANNELS);
        if (!refused) GUEST_STEP(TakeChannel(cpu, 0xb55d, 0, &refused));
        if (!refused) GUEST_STEP(TakeChannel(cpu, 0xb56b, 2, &refused));
        if (!refused) GUEST_STEP(TakeChannel(cpu, 0xb579, 4, &refused));
        if (refused) {
            LdaImm(cpu, 0xb5a0, 0xffff);
            return Rtl(cpu, 0xb5a3);
        }
    }
    StxAbs(cpu, 0xb587, LAST_EFFECT);
    Txa(cpu, 0xb58a);
    Sep(cpu, 0xb58b, 0x20);
    OraAbs(cpu, 0xb58d, EFFECT_TOGGLE);
    StaLong(cpu, 0xb590, APU_EFFECT);
    LdaAbs(cpu, 0xb594, EFFECT_TOGGLE);
    EorImm(cpu, 0xb597, 0x80);
    StaAbs(cpu, 0xb599, EFFECT_TOGGLE);
    Rep(cpu, 0xb59c, 0x20);
    Txa(cpu, 0xb59e);
    return Rtl(cpu, 0xb59f);
}

/* $80:B5D6. Stop music and effects. */
static RecompReturn Silence(CpuState *cpu) {
    LdaImm(cpu, 0xb5d6, 0);
    StaLong(cpu, 0xb5d9, APU_COMMAND);
    StzAbs(cpu, 0xb5dd, CURRENT_SONG);
    StzAbs(cpu, 0xb5e0, LAST_EFFECT);
    LdxImm(cpu, 0xb5e3, LAST_CHANNEL);
    do {
        StzAbsX(cpu, 0xb5e6, CHANNEL_PRIORITY);
        StzAbsX(cpu, 0xb5e9, CHANNEL_TIMER);
        Dex(cpu, 0xb5ec);
        Dex(cpu, 0xb5ed);
    } while (Bpl(cpu, 0xb5ee));
    return Rtl(cpu, 0xb5f0);
}

/* ---- Volume ------------------------------------------------------------------------ */

/* $80:B5F4. A = volume. */
static RecompReturn VolumeSet(CpuState *cpu) {
    Sep(cpu, 0xb5f4, 0x20);
    StaAbs(cpu, 0xb5f6, VOLUME);
    StaLong(cpu, 0xb5f9, APU_VOLUME);
    Rep(cpu, 0xb5fd, 0x20);
    return Rtl(cpu, 0xb5ff);
}
/* $80:B5F1 */
static RecompReturn VolumeFull(CpuState *cpu) {
    LdaImm(cpu, 0xb5f1, 0x00ff);
    return VolumeSet(cpu);
}
/* $80:B600. Add A's signed low byte, limited to 0-$FF. */
static RecompReturn VolumeAdjust(CpuState *cpu) {
    Sep(cpu, 0xb600, 0x30);
    Clc(cpu, 0xb602);
    Tax(cpu, 0xb603);
    if (!Bmi(cpu, 0xb604)) {
        AdcAbs(cpu, 0xb606, VOLUME);
        if (!Bcc(cpu, 0xb609)) {
            LdaImm(cpu, 0xb60b, 0xff);
            Bra(cpu, 0xb60d);
        }
    } else {
        AdcAbs(cpu, 0xb60f, VOLUME);
        if (!Bcs(cpu, 0xb612)) LdaImm(cpu, 0xb614, 0);
    }
    StaAbs(cpu, 0xb616, VOLUME);
    StaLong(cpu, 0xb619, APU_VOLUME);
    Rep(cpu, 0xb61d, 0x30);
    return Rtl(cpu, 0xb61f);
}
/* $80:B620. The NMI handler calls this every frame. Step the volume towards
 * FADE_TARGET and end the fade on reaching or passing it. */
static RecompReturn VolumeFade(CpuState *cpu) {
    Sep(cpu, 0xb620, 0x20);
    Clc(cpu, 0xb622);
    LdaAbs(cpu, 0xb623, FADE_STEP);
    if (Beq(cpu, 0xb626)) {
        Rep(cpu, 0xb64e, 0x20);
        return Rtl(cpu, 0xb650);
    }
    if (!Bmi(cpu, 0xb628)) {
        AdcAbs(cpu, 0xb62a, VOLUME);
        bool reached = Bcs(cpu, 0xb62d);
        if (!reached) {
            CmpAbs(cpu, 0xb62f, FADE_TARGET);
            reached = !Bcc(cpu, 0xb632);
        }
        if (reached) {
            LdaAbs(cpu, 0xb634, FADE_TARGET);
            StzAbs(cpu, 0xb637, FADE_STEP);
        }
        Bra(cpu, 0xb63a);
    } else {
        AdcAbs(cpu, 0xb63c, VOLUME);
        bool reached = Bcc(cpu, 0xb63f);
        if (!reached) {
            CmpAbs(cpu, 0xb641, FADE_TARGET);
            reached = !Bcs(cpu, 0xb644);
        }
        if (reached) {
            LdaAbs(cpu, 0xb646, FADE_TARGET);
            StzAbs(cpu, 0xb649, FADE_STEP);
        }
        Bra(cpu, 0xb64c);
    }
    return VolumeSet(cpu);
}

/* ---- Entry points -------------------------------------------------------------------- */

RecompReturn KdcHleMusicPlay(CpuState *cpu) {
    return GuestEnter(cpu, 0xb4ac, 3, GuestNative16(cpu), MusicPlay);
}
RecompReturn KdcHleMusicStart(CpuState *cpu) {
    return GuestEnter(cpu, 0xb4f1, 3, GuestNative16(cpu), MusicStart);
}
RecompReturn KdcHleMusicLoad(CpuState *cpu) {
    return GuestEnter(cpu, 0xb521, 3, GuestNative16(cpu), MusicLoad);
}
RecompReturn KdcHleSoundEffectPlay(CpuState *cpu) {
    return GuestEnter(cpu, 0xb542, 3, GuestNative16(cpu), EffectPlay);
}
RecompReturn KdcHleSoundEffectClaim(CpuState *cpu) {
    return GuestEnter(cpu, 0xb5a4, 2, GuestNative16(cpu), EffectClaim);
}
RecompReturn KdcHleSoundEffectReserve(CpuState *cpu) {
    return GuestEnter(cpu, 0xb5b1, 2, GuestNative16(cpu), EffectReserve);
}
RecompReturn KdcHleSoundSilence(CpuState *cpu) {
    return GuestEnter(cpu, 0xb5d6, 3, GuestNative16(cpu), Silence);
}
RecompReturn KdcHleVolumeFull(CpuState *cpu) {
    return GuestEnter(cpu, 0xb5f1, 3, GuestNative16(cpu), VolumeFull);
}
RecompReturn KdcHleVolumeSet(CpuState *cpu) {
    return GuestEnter(cpu, 0xb5f4, 3, GuestNative(cpu), VolumeSet);
}
RecompReturn KdcHleVolumeAdjust(CpuState *cpu) {
    return GuestEnter(cpu, 0xb600, 3, GuestNative(cpu), VolumeAdjust);
}
RecompReturn KdcHleVolumeFade(CpuState *cpu) {
    return GuestEnter(cpu, 0xb620, 3, GuestNative(cpu), VolumeFade);
}
RecompReturn KdcHleSoundBankLoad(CpuState *cpu) {
    return GuestEnter(cpu, 0xb651, 3, GuestNative16(cpu), SoundBankLoad);
}
RecompReturn KdcHleSongLoad(CpuState *cpu) {
    return GuestEnter(cpu, 0xb69b, 2, GuestNative16(cpu), SongLoad);
}
RecompReturn KdcHleApuTransferSend(CpuState *cpu) {
    return GuestEnter(cpu, 0xb6b4, 2, GuestNative16(cpu), TransferSend);
}
RecompReturn KdcHleApuTransferEnd(CpuState *cpu) {
    return GuestEnter(cpu, 0xb6f1, 2, GuestNative16(cpu), TransferEnd);
}
RecompReturn KdcHleApuTransferBegin(CpuState *cpu) {
    return GuestEnter(cpu, 0xb70a, 2, GuestNative16(cpu), TransferBegin);
}

static RecompReturn Continue(CpuState *cpu, uint16_t pc, bool byte_index, GuestBody body) {
    if (!GuestNative(cpu) || cpu->m_flag || cpu->x_flag != byte_index)
        return GuestDecline(cpu, pc);
    return GuestContinue(cpu, pc, body);
}
RecompReturn KdcHleApuTransferNextBlock(CpuState *cpu) {
    return Continue(cpu, 0xb6b8, true, SendBlocks);
}
RecompReturn KdcHleApuTransferNextWord(CpuState *cpu) {
    return Continue(cpu, 0xb6d0, true, NextWord);
}
RecompReturn KdcHleApuTransferPollWord(CpuState *cpu) {
    return Continue(cpu, 0xb6d2, true, PollWord);
}
RecompReturn KdcHleApuTransferPollIdle(CpuState *cpu) {
    return Continue(cpu, 0xb702, false, PollIdle);
}
RecompReturn KdcHleApuTransferPollReady(CpuState *cpu) {
    return Continue(cpu, 0xb718, false, PollReady);
}
