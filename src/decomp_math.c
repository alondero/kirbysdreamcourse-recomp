/* Arithmetic services and the paced stream decoder, $80:A206-$80:A5A2.
 *
 * The CPU's unsigned 8x8 multiplier needs eight machine cycles and its divider
 * sixteen, which the original fills with NOPs or useful stores. The PPU's signed
 * 16x8 multiplier has no latency, but is free only outside Mode 7. */
#include "decomp_math.h"

#include "decomp_65816.h"

enum {
    M7A = 0x211b, M7B = 0x211c,                  /* PPU multiplier: 16-bit, 8-bit */
    MPYL = 0x2134, MPYM = 0x2135, MPYH = 0x2136,
    WRMPYA = 0x4202, WRMPYB = 0x4203,            /* CPU multiplier and divider */
    WRDIVL = 0x4204, WRDIVB = 0x4206,
    RDDIVL = 0x4214, RDMPYL = 0x4216,

    RANDOM_STATE = 0x0079, RANDOM_SEED = 0x007b,

    PRODUCT = 0x389e, PRODUCT_MID = 0x389f,      /* 32-bit result, by byte */
    PRODUCT_HIGH = 0x38a0, PRODUCT_TOP = 0x38a1,
    FACTOR_A = 0x00b9, FACTOR_B = 0x00bb,        /* bank $00 */

    /* Direct page of Direction. */
    DX = 0x8a, DY = 0x8c, SHORT_SIDE = 0x8e, DIVIDEND = 0x90, DIVISOR = 0x92, SCALED = 0x94,

    /* Direct page $0000 of the stream decoder. */
    STREAM_SOURCE = 0xa2, STREAM_SOURCE_BANK = 0xa4, STREAM_ORIGIN = 0xa5,
    RUN = 0xa7, KIND = 0xa9,
    STREAM_ACTIVE = 0xab, STREAM_OUT = 0xad, STREAM_IN = 0xaf,
    STREAM_BUDGET = 0xb1, STREAM_STOP = 0xb3,
};
#define SINE_TABLE 0x80a5a2u
#define COSINE_TABLE 0x80a656u
#define ARCTANGENT_TABLE 0x80a928u

/* $80:87DD. A = a random byte. The seed is a multiplicative generator, seed =
 * high(state) * low(seed) + $6D, whose product also feeds a rotating state. */
static RecompReturn Random(CpuState *cpu) {
    Php(cpu, 0x87dd);
    Rep(cpu, 0x87de, 0x20);
    LdaAbs(cpu, 0x87e0, RANDOM_STATE);
    Sep(cpu, 0x87e3, 0x20);
    Xba(cpu, 0x87e5);
    LdaAbs(cpu, 0x87e6, RANDOM_SEED);
    Rep(cpu, 0x87e9, 0x20);
    StaLong(cpu, 0x87eb, WRMPYA);
    Clc(cpu, 0x87ef);
    AdcImm(cpu, 0x87f0, 0x006d);
    StaAbs(cpu, 0x87f3, RANDOM_SEED);
    LdaLong(cpu, 0x87f6, RDMPYL);
    RorA(cpu, 0x87fa);
    RorA(cpu, 0x87fb);
    Pha(cpu, 0x87fc);
    AndImm(cpu, 0x87fd, 0x0003);
    Clc(cpu, 0x8800);
    AdcAbs(cpu, 0x8801, RANDOM_STATE);
    RorA(cpu, 0x8804);
    if (!Bcc(cpu, 0x8805)) OraImm(cpu, 0x8807, 0x8000);
    StaAbs(cpu, 0x880a, RANDOM_STATE);
    Pla(cpu, 0x880d);
    RorA(cpu, 0x880e);
    RorA(cpu, 0x880f);
    AndImm(cpu, 0x8810, 0x00ff);
    Plp(cpu, 0x8813);
    return Rtl(cpu, 0x8814);
}

/* ---- Paced stream decoder --------------------------------------------------- */

/* The format of the decoder at $80:9F18. A command byte is kkknnnnn, or
 * 111kkknn nnnnnnnn for runs over 32; n is the run length minus one.
 *   000 literal bytes        001 repeat a byte      010 repeat a word n times
 *   011 rising bytes         100 copy earlier output, from a big-endian offset
 *   101 the same with every byte's bits reversed    110 the same, backwards
 * $FF ends the stream. DB is the output's bank; X is the output cursor and Y
 * the source offset throughout, and A is eight bits wide. */

static void DecrementRun(CpuState *cpu, uint16_t pc) {
    Rep(cpu, pc, 0x20);
    DecDp(cpu, (uint16_t)(pc + 2), RUN);
    Sep(cpu, (uint16_t)(pc + 4), 0x20);
}

/* $A243: consume the command. A = its kind in bits 5-7, RUN = its length. */
static void ReadCommand(CpuState *cpu) {
    AndImm(cpu, 0xa243, 0xe0);
    CmpImm(cpu, 0xa245, 0xe0);
    if (!Bne(cpu, 0xa247)) {
        LdaDpLongY(cpu, 0xa249, STREAM_SOURCE);
        AslA(cpu, 0xa24b);
        AslA(cpu, 0xa24c);
        AslA(cpu, 0xa24d);
        AndImm(cpu, 0xa24e, 0xe0);
        Pha(cpu, 0xa250);
        LdaDpLongY(cpu, 0xa251, STREAM_SOURCE);
        Iny(cpu, 0xa253);
        AndImm(cpu, 0xa254, 3);
        StaDp(cpu, 0xa256, RUN + 1);
        LdaDpLongY(cpu, 0xa258, STREAM_SOURCE);
        Iny(cpu, 0xa25a);
        StaDp(cpu, 0xa25b, RUN);
        Rep(cpu, 0xa25d, 0x20);
        IncDp(cpu, 0xa25f, RUN);
        Sep(cpu, 0xa261, 0x20);
        Bra(cpu, 0xa263);
    } else {
        Pha(cpu, 0xa265);
        LdaDpLongY(cpu, 0xa266, STREAM_SOURCE);
        Iny(cpu, 0xa268);
        AndImm(cpu, 0xa269, 0x1f);
        IncA(cpu, 0xa26b);
        StaDp(cpu, 0xa26c, RUN);
        StzDp(cpu, 0xa26e, RUN + 1);
    }
    Pla(cpu, 0xa270);
}

static void CopyLiterals(CpuState *cpu) {
    do {
        LdaDpLongY(cpu, 0xa282, STREAM_SOURCE);
        Iny(cpu, 0xa284);
        StaAbsX(cpu, 0xa285, 0);
        Inx(cpu, 0xa288);
        DecrementRun(cpu, 0xa289);
    } while (Bne(cpu, 0xa28f));
    JmpAbs(cpu, 0xa291);
}
static void RepeatByte(CpuState *cpu) {
    LdaDpLongY(cpu, 0xa294, STREAM_SOURCE);
    Iny(cpu, 0xa296);
    Phy(cpu, 0xa297);
    LdyDp(cpu, 0xa298, RUN);
    do {
        StaAbsX(cpu, 0xa29a, 0);
        Inx(cpu, 0xa29d);
        Dey(cpu, 0xa29e);
    } while (Bne(cpu, 0xa29f));
    Ply(cpu, 0xa2a1);
    JmpAbs(cpu, 0xa2a2);
}
static void RepeatWord(CpuState *cpu) {
    Rep(cpu, 0xa2a5, 0x20);
    LdaDpLongY(cpu, 0xa2a7, STREAM_SOURCE);
    Iny(cpu, 0xa2a9);
    Iny(cpu, 0xa2aa);
    Phy(cpu, 0xa2ab);
    LdyDp(cpu, 0xa2ac, RUN);
    do {
        StaAbsX(cpu, 0xa2ae, 0);
        Inx(cpu, 0xa2b1);
        Inx(cpu, 0xa2b2);
        Dey(cpu, 0xa2b3);
    } while (Bne(cpu, 0xa2b4));
    Ply(cpu, 0xa2b6);
    Sep(cpu, 0xa2b7, 0x20);
    JmpAbs(cpu, 0xa2b9);
}
static void RisingBytes(CpuState *cpu) {
    LdaDpLongY(cpu, 0xa2bc, STREAM_SOURCE);
    Iny(cpu, 0xa2be);
    Phy(cpu, 0xa2bf);
    LdyDp(cpu, 0xa2c0, RUN);
    do {
        StaAbsX(cpu, 0xa2c2, 0);
        Inx(cpu, 0xa2c5);
        IncA(cpu, 0xa2c6);
        Dey(cpu, 0xa2c7);
    } while (Bne(cpu, 0xa2c8));
    Ply(cpu, 0xa2ca);
    JmpAbs(cpu, 0xa2cb);
}
static void CopyForwards(CpuState *cpu) {
    do {
        LdaAbsY(cpu, 0xa2ec, 0);
        StaAbsX(cpu, 0xa2ef, 0);
        Iny(cpu, 0xa2f2);
        Inx(cpu, 0xa2f3);
        DecrementRun(cpu, 0xa2f4);
    } while (Bne(cpu, 0xa2fa));
    Ply(cpu, 0xa2fc);
    JmpAbs(cpu, 0xa2fd);
}
static void CopyReversed(CpuState *cpu) {
    do {
        LdaAbsY(cpu, 0xa300, 0);
        StaDp(cpu, 0xa303, KIND);
        for (uint16_t pc = 0xa305; pc < 0xa31d; pc += 3) {   /* unrolled */
            AslDp(cpu, pc, KIND);
            RorA(cpu, (uint16_t)(pc + 2));
        }
        StaAbsX(cpu, 0xa31d, 0);
        Iny(cpu, 0xa320);
        Inx(cpu, 0xa321);
        DecrementRun(cpu, 0xa322);
    } while (Bne(cpu, 0xa328));
    Ply(cpu, 0xa32a);
    JmpAbs(cpu, 0xa32b);
}
static void CopyBackwards(CpuState *cpu) {
    do {
        LdaAbsY(cpu, 0xa32e, 0);
        StaAbsX(cpu, 0xa331, 0);
        Dey(cpu, 0xa334);
        Inx(cpu, 0xa335);
        DecrementRun(cpu, 0xa336);
    } while (Bne(cpu, 0xa33c));
    Ply(cpu, 0xa33e);
    JmpAbs(cpu, 0xa33f);
}

static void RunCommand(CpuState *cpu) {
    if (!Bpl(cpu, 0xa271)) {
        JmpAbs(cpu, 0xa273);
        StaDp(cpu, 0xa2ce, KIND);
        Rep(cpu, 0xa2d0, 0x20);
        LdaDpLongY(cpu, 0xa2d2, STREAM_SOURCE);
        Xba(cpu, 0xa2d4);
        Clc(cpu, 0xa2d5);
        AdcDp(cpu, 0xa2d6, STREAM_ORIGIN);
        Iny(cpu, 0xa2d8);
        Iny(cpu, 0xa2d9);
        Phy(cpu, 0xa2da);
        Tay(cpu, 0xa2db);
        Sep(cpu, 0xa2dc, 0x20);
        LdaDp(cpu, 0xa2de, KIND);
        CmpImm(cpu, 0xa2e0, 0x80);
        if (Beq(cpu, 0xa2e2)) { CopyForwards(cpu); return; }
        CmpImm(cpu, 0xa2e4, 0xa0);
        if (Beq(cpu, 0xa2e6)) { CopyReversed(cpu); return; }
        CmpImm(cpu, 0xa2e8, 0xc0);
        if (Beq(cpu, 0xa2ea)) { CopyBackwards(cpu); return; }
        CopyForwards(cpu);    /* 111, the long form of $FC-$FE: the original falls through */
        return;
    }
    CmpImm(cpu, 0xa276, 0x20);
    if (Beq(cpu, 0xa278)) { RepeatByte(cpu); return; }
    CmpImm(cpu, 0xa27a, 0x40);
    if (Beq(cpu, 0xa27c)) { RepeatWord(cpu); return; }
    CmpImm(cpu, 0xa27e, 0x60);
    if (Beq(cpu, 0xa280)) { RisingBytes(cpu); return; }
    CopyLiterals(cpu);
}

/* $80:A206. Decode at least STREAM_BUDGET bytes, whole commands only, then save
 * the cursors and return; the next call continues. The first call takes the
 * source in A.low:X and the output in Y. STREAM_ACTIVE is zero once the stream
 * has ended, and callers use it to spread one stream over several frames. */
static RecompReturn PacedStreamDecode(CpuState *cpu) {
    Phd(cpu, 0xa206);
    Pea(cpu, 0xa207, 0x0000);
    Pld(cpu, 0xa20a);
    Php(cpu, 0xa20b);
    Pha(cpu, 0xa20c);
    LdaDp(cpu, 0xa20d, STREAM_ACTIVE);
    if (!Bne(cpu, 0xa20f)) {
        Pla(cpu, 0xa211);
        StaDp(cpu, 0xa212, STREAM_SOURCE_BANK);
        StxDp(cpu, 0xa214, STREAM_SOURCE);
        StyDp(cpu, 0xa216, STREAM_ORIGIN);
        IncDp(cpu, 0xa218, STREAM_ACTIVE);
        StyDp(cpu, 0xa21a, STREAM_OUT);
        StzDp(cpu, 0xa21c, STREAM_IN);
        Bra(cpu, 0xa21e);
    } else {
        Pla(cpu, 0xa220);
    }
    LdxDp(cpu, 0xa221, STREAM_OUT);
    Txa(cpu, 0xa223);
    Clc(cpu, 0xa224);
    AdcDp(cpu, 0xa225, STREAM_BUDGET);
    StaDp(cpu, 0xa227, STREAM_STOP);
    LdyDp(cpu, 0xa229, STREAM_IN);
    Sep(cpu, 0xa22b, 0x20);
    for (;;) {
        CpxDp(cpu, 0xa22d, STREAM_STOP);
        if (!Bcc(cpu, 0xa22f)) {
            StxDp(cpu, 0xa231, STREAM_OUT);
            StyDp(cpu, 0xa233, STREAM_IN);
            Plp(cpu, 0xa235);
            Pld(cpu, 0xa236);
            return Rtl(cpu, 0xa237);
        }
        LdaDpLongY(cpu, 0xa238, STREAM_SOURCE);
        CmpImm(cpu, 0xa23a, 0xff);
        if (!Bne(cpu, 0xa23c)) {
            StzDp(cpu, 0xa23e, STREAM_ACTIVE);
            Plp(cpu, 0xa240);
            Pld(cpu, 0xa241);
            return Rtl(cpu, 0xa242);
        }
        ReadCommand(cpu);
        RunCommand(cpu);
    }
}

/* ---- Multiplication -------------------------------------------------------- */

/* $80:A342. A * X's low byte, both signed, to the 24-bit PRODUCT. */
static RecompReturn MultiplySignedByByte(CpuState *cpu) {
    Sep(cpu, 0xa342, 0x20);
    StaLong(cpu, 0xa344, M7A);
    Xba(cpu, 0xa348);
    StaLong(cpu, 0xa349, M7A);
    Txa(cpu, 0xa34d);
    StaLong(cpu, 0xa34e, M7B);
    StaLong(cpu, 0xa352, M7B);
    LdaLong(cpu, 0xa356, MPYH);
    StaAbs(cpu, 0xa35a, PRODUCT_HIGH);
    Rep(cpu, 0xa35d, 0x20);
    LdaLong(cpu, 0xa35f, MPYL);
    StaAbs(cpu, 0xa363, PRODUCT);
    return Rtl(cpu, 0xa366);
}

/* $80:A378. A * X, both signed 16-bit, to the 32-bit PRODUCT. The PPU multiplies
 * 16 by 8 bits signed, so X's halves are applied in turn. When X's low byte has
 * bit 7 set the PPU took it as negative, and A << 8 is added back. */
static RecompReturn MultiplySigned(CpuState *cpu) {
    Phy(cpu, 0xa378);
    Tay(cpu, 0xa379);
    Sep(cpu, 0xa37a, 0x20);
    StaLong(cpu, 0xa37c, M7A);
    Xba(cpu, 0xa380);
    StaLong(cpu, 0xa381, M7A);
    Txa(cpu, 0xa385);
    StaLong(cpu, 0xa386, M7B);
    Rep(cpu, 0xa38a, 0x20);
    LdaLong(cpu, 0xa38c, MPYL);
    StaAbs(cpu, 0xa390, PRODUCT);
    LdaLong(cpu, 0xa393, MPYM);
    AndImm(cpu, 0xa397, 0xff00);
    if (!Bpl(cpu, 0xa39a)) {
        OraImm(cpu, 0xa39c, 0x00ff);
    }
    Xba(cpu, 0xa39f);
    StaAbs(cpu, 0xa3a0, PRODUCT_HIGH);
    Txa(cpu, 0xa3a3);
    Xba(cpu, 0xa3a4);
    Sep(cpu, 0xa3a5, 0x20);
    StaLong(cpu, 0xa3a7, M7B);
    Rep(cpu, 0xa3ab, 0x20);
    LdaLong(cpu, 0xa3ad, MPYL);
    AndImm(cpu, 0xa3b1, 0x00ff);
    Xba(cpu, 0xa3b4);
    Clc(cpu, 0xa3b5);
    AdcAbs(cpu, 0xa3b6, PRODUCT);
    StaAbs(cpu, 0xa3b9, PRODUCT);
    LdaLong(cpu, 0xa3bc, MPYM);
    AdcAbs(cpu, 0xa3c0, PRODUCT_HIGH);
    StaAbs(cpu, 0xa3c3, PRODUCT_HIGH);
    Txa(cpu, 0xa3c6);
    AndImm(cpu, 0xa3c7, 0x0080);
    if (!Beq(cpu, 0xa3ca)) {
        Tya(cpu, 0xa3cc);
        Clc(cpu, 0xa3cd);
        AdcAbs(cpu, 0xa3ce, PRODUCT_MID);
        StaAbs(cpu, 0xa3d1, PRODUCT_MID);
        if (!Bcc(cpu, 0xa3d4)) {
            IncAbs(cpu, 0xa3d6, PRODUCT_TOP);
        }
        Tya(cpu, 0xa3d9);
        if (!Bpl(cpu, 0xa3da)) {
            DecAbs(cpu, 0xa3dc, PRODUCT_TOP);
        }
    }
    Ply(cpu, 0xa3df);
    return Rtl(cpu, 0xa3e0);
}

/* $80:A367. A unsigned, X signed: undo the sign A was given. */
static RecompReturn MultiplyMixed(CpuState *cpu) {
    Pha(cpu, 0xa367);
    GUEST_CALL(JslBody(cpu, 0xa368, 0x80, MultiplySigned));
    Pla(cpu, 0xa36c);
    if (!Bpl(cpu, 0xa36d)) {
        Txa(cpu, 0xa36f);
        Clc(cpu, 0xa370);
        AdcAbs(cpu, 0xa371, PRODUCT_HIGH);
        StaAbs(cpu, 0xa374, PRODUCT_HIGH);
    }
    return Rtl(cpu, 0xa377);
}

/* $80:A3E2. A = A.low * X.low, unsigned, with exact CPU multiplier latency. */
static RecompReturn MultiplyBytes(CpuState *cpu) {
    Xba(cpu, 0xa3e2);
    Sep(cpu, 0xa3e3, 0x20);
    Txa(cpu, 0xa3e5);
    Rep(cpu, 0xa3e6, 0x20);
    StaLong(cpu, 0xa3e8, WRMPYA);
    Nop(cpu, 0xa3ec);
    Nop(cpu, 0xa3ed);
    Nop(cpu, 0xa3ee);
    Nop(cpu, 0xa3ef);
    LdaLong(cpu, 0xa3f0, RDMPYL);
    return Rtl(cpu, 0xa3f4);
}

/* $80:A3F5. A * X, both unsigned 16-bit, to the 32-bit PRODUCT: the four byte
 * products, each started while the previous one is stored. PRODUCT_TOP only
 * holds carries on top of the high product. */
static RecompReturn MultiplyUnsigned(CpuState *cpu) {
    Phb(cpu, 0xa3f5);
    Pea(cpu, 0xa3f6, 0x0000);
    Plb(cpu, 0xa3f9);
    Plb(cpu, 0xa3fa);
    StaAbs(cpu, 0xa3fb, FACTOR_A);
    StxAbs(cpu, 0xa3fe, FACTOR_B);
    Sep(cpu, 0xa401, 0x30);
    StaAbs(cpu, 0xa403, WRMPYA);
    StxAbs(cpu, 0xa406, WRMPYB);
    Rep(cpu, 0xa409, 0x10);
    LdaAbs(cpu, 0xa40b, FACTOR_B + 1);
    LdyAbs(cpu, 0xa40e, RDMPYL);
    StaAbs(cpu, 0xa411, WRMPYB);
    LdaAbs(cpu, 0xa414, FACTOR_A + 1);
    StaAbs(cpu, 0xa417, WRMPYA);
    LdaAbs(cpu, 0xa41a, FACTOR_B + 1);
    LdxAbs(cpu, 0xa41d, RDMPYL);
    StaAbs(cpu, 0xa420, WRMPYB);
    StyAbs(cpu, 0xa423, FACTOR_A);
    LdaAbs(cpu, 0xa426, FACTOR_B);
    LdyAbs(cpu, 0xa429, RDMPYL);
    StaAbs(cpu, 0xa42c, WRMPYB);
    Rep(cpu, 0xa42f, 0x20);
    Plb(cpu, 0xa431);
    StyAbs(cpu, 0xa432, PRODUCT_HIGH);
    LdaAbs(cpu, 0xa435, FACTOR_A);
    StaAbs(cpu, 0xa438, PRODUCT);
    Txa(cpu, 0xa43b);
    Clc(cpu, 0xa43c);
    AdcAbs(cpu, 0xa43d, PRODUCT_MID);
    if (!Bcc(cpu, 0xa440)) {
        IncAbs(cpu, 0xa442, PRODUCT_TOP);
        Clc(cpu, 0xa445);
    }
    AdcLong(cpu, 0xa446, RDMPYL);
    StaAbs(cpu, 0xa44a, PRODUCT_MID);
    if (!Bcc(cpu, 0xa44d)) {
        IncAbs(cpu, 0xa44f, PRODUCT_TOP);
    }
    return Rtl(cpu, 0xa452);
}

/* $80:A453. A * X's low byte, both unsigned. The product is 24 bits wide; the
 * word at PRODUCT_HIGH is cleared before the high byte's product is added at
 * PRODUCT_MID, which leaves PRODUCT_TOP zero. */
static RecompReturn MultiplyByByte(CpuState *cpu) {
    Tay(cpu, 0xa453);
    Sep(cpu, 0xa454, 0x20);
    Xba(cpu, 0xa456);
    Txa(cpu, 0xa457);
    Rep(cpu, 0xa458, 0x20);
    StaLong(cpu, 0xa45a, WRMPYA);
    Tya(cpu, 0xa45e);
    Sep(cpu, 0xa45f, 0x20);
    Txa(cpu, 0xa461);
    Rep(cpu, 0xa462, 0x20);
    Tax(cpu, 0xa464);
    LdaLong(cpu, 0xa465, RDMPYL);
    StaAbs(cpu, 0xa469, PRODUCT);
    Txa(cpu, 0xa46c);
    StaLong(cpu, 0xa46d, WRMPYA);
    StzAbs(cpu, 0xa471, PRODUCT_HIGH);
    Nop(cpu, 0xa474);
    Clc(cpu, 0xa475);
    LdaLong(cpu, 0xa476, RDMPYL);
    AdcAbs(cpu, 0xa47a, PRODUCT_MID);
    StaAbs(cpu, 0xa47d, PRODUCT_MID);
    return Rtl(cpu, 0xa480);
}

/* ---- Angles ---------------------------------------------------------------- */

/* $80:A4B3. A = cos(A degrees), 1.15 fixed point. Clobbers X. */
static RecompReturn Cosine(CpuState *cpu) {
    AslA(cpu, 0xa4b3);
    Tax(cpu, 0xa4b4);
    LdaLongX(cpu, 0xa4b5, COSINE_TABLE);
    return Rtl(cpu, 0xa4b9);
}

/* $80:A4BA. A = sin(A degrees). The tables overlap: cosine is sine from 90. */
static RecompReturn Sine(CpuState *cpu) {
    AslA(cpu, 0xa4ba);
    Tax(cpu, 0xa4bb);
    LdaLongX(cpu, 0xa4bc, SINE_TABLE);
    return Rtl(cpu, 0xa4c0);
}

/* $80:A546. X = X / A as a byte fraction, for X < A. Divisors of eight bits or
 * more are first scaled up to bit 15, so only their high byte is used; the
 * estimate can then reach 1.0 and is limited to $FF. Returns with M set. */
static RecompReturn RatioByte(CpuState *cpu) {
    Xba(cpu, 0xa546);
    if (!Beq(cpu, 0xa547)) {
        Xba(cpu, 0xa549);
        StxDp(cpu, 0xa54a, DIVIDEND);
        do {
            AslDp(cpu, 0xa54c, DIVIDEND);
            AslA(cpu, 0xa54e);
        } while (Bpl(cpu, 0xa54f));
        StaDp(cpu, 0xa551, SCALED);
        LdxDp(cpu, 0xa553, DIVIDEND);
        StxAbs(cpu, 0xa555, WRDIVL);
        Sep(cpu, 0xa558, 0x20);
        StaAbs(cpu, 0xa55a, WRMPYA);
        Xba(cpu, 0xa55d);
        StaAbs(cpu, 0xa55e, WRDIVB);
        StaDp(cpu, 0xa561, DIVISOR);
        Nop(cpu, 0xa563);
        Nop(cpu, 0xa564);
        Nop(cpu, 0xa565);
        Nop(cpu, 0xa566);
        Nop(cpu, 0xa567);
        LdxAbs(cpu, 0xa568, RDDIVL);
        CpxImm(cpu, 0xa56b, 0x0100);
        if (!Bcc(cpu, 0xa56e)) {
            LdxImm(cpu, 0xa570, 0x00ff);
            Bra(cpu, 0xa573);
        }
        LdaImm(cpu, 0xa575, 0);
        Xba(cpu, 0xa577);
        return Rts(cpu, 0xa578);
    }
    Tay(cpu, 0xa579);
    Txa(cpu, 0xa57a);
    Xba(cpu, 0xa57b);
    AndImm(cpu, 0xa57c, 0xff00);
    StaAbs(cpu, 0xa57f, WRDIVL);
    Tya(cpu, 0xa582);
    Sep(cpu, 0xa583, 0x20);
    Xba(cpu, 0xa585);
    StaAbs(cpu, 0xa586, WRDIVB);
    LdaImm(cpu, 0xa589, 0);
    Xba(cpu, 0xa58b);
    Nop(cpu, 0xa58c);
    Nop(cpu, 0xa58d);
    Nop(cpu, 0xa58e);
    Nop(cpu, 0xa58f);
    LdxAbs(cpu, 0xa590, RDDIVL);
    return Rts(cpu, 0xa593);
}

/* $A4D9: A = degrees from the X axis, 0-90, of the vector (A, X) folded into
 * the first quadrant. The table is indexed by the smaller side over the larger;
 * past 45 degrees its angle is subtracted from 90. RatioByte returns with M set
 * and A's high byte zero, so the byte read is the whole angle. */
static RecompReturn AcuteAngle(CpuState *cpu) {
    CmpImm(cpu, 0xa4d9, 0);
    if (!Bne(cpu, 0xa4dc)) {
        LdaImm(cpu, 0xa4de, 90);
        Bra(cpu, 0xa4e1);
    } else {
        if (!Bpl(cpu, 0xa4e3)) {
            EorImm(cpu, 0xa4e5, 0xffff);
            IncA(cpu, 0xa4e8);
        }
        StaDp(cpu, 0xa4e9, SHORT_SIDE);
        Txa(cpu, 0xa4eb);
        if (!Bpl(cpu, 0xa4ec)) {
            EorImm(cpu, 0xa4ee, 0xffff);
            IncA(cpu, 0xa4f1);
        }
        CmpDp(cpu, 0xa4f2, SHORT_SIDE);
        if (!Beq(cpu, 0xa4f4)) {
            if (!Bcs(cpu, 0xa4f6)) {
                Tax(cpu, 0xa4f8);
                LdaDp(cpu, 0xa4f9, SHORT_SIDE);
                GUEST_CALL(JsrBody(cpu, 0xa4fb, RatioByte));
                LdaLongX(cpu, 0xa4fe, ARCTANGENT_TABLE);
                Rep(cpu, 0xa502, 0x20);
                Bra(cpu, 0xa504);
                return RECOMP_RETURN_NORMAL;
            }
            LdxDp(cpu, 0xa506, SHORT_SIDE);
            GUEST_CALL(JsrBody(cpu, 0xa508, RatioByte));
            LdaImm(cpu, 0xa50b, 90);
            Sec(cpu, 0xa50d);
            SbcLongX(cpu, 0xa50e, ARCTANGENT_TABLE);
            Rep(cpu, 0xa512, 0x20);
            Bra(cpu, 0xa514);
        } else {
            LdaImm(cpu, 0xa516, 45);
        }
    }
    return RECOMP_RETURN_NORMAL;
}

/* $80:A4C1. A = heading in degrees, 0-359, of the vector (A, X). -$8000 has no
 * absolute value in 16 bits and is moved to -$7FFF first. A vector with a zero
 * X component is vertical, the zero vector included. Clobbers DP $8A-$94. */
static RecompReturn Direction(CpuState *cpu) {
    Pea(cpu, 0xa4c1, 0x7e00);
    Plb(cpu, 0xa4c4);
    StaDp(cpu, 0xa4c5, DX);
    CmpImm(cpu, 0xa4c7, 0x8000);
    if (!Bne(cpu, 0xa4ca)) {
        IncDp(cpu, 0xa4cc, DX);
        IncA(cpu, 0xa4ce);
    }
    StxDp(cpu, 0xa4cf, DY);
    CpxImm(cpu, 0xa4d1, 0x8000);
    if (!Bne(cpu, 0xa4d4)) {
        IncDp(cpu, 0xa4d6, DY);
        Inx(cpu, 0xa4d8);
    }
    GUEST_STEP(AcuteAngle(cpu));
    StaDp(cpu, 0xa519, SHORT_SIDE);
    LdaDp(cpu, 0xa51b, DX);
    EorDp(cpu, 0xa51d, DY);
    Php(cpu, 0xa51f);
    LdaImm(cpu, 0xa520, 180);
    LdyDp(cpu, 0xa523, DX);
    if (!Bmi(cpu, 0xa525)) {
        LdaImm(cpu, 0xa527, 360);
        LdyDp(cpu, 0xa52a, DY);
        if (!Bmi(cpu, 0xa52c)) {
            LdaImm(cpu, 0xa52e, 0);
        }
    }
    Plp(cpu, 0xa531);
    if (!Bmi(cpu, 0xa532)) {
        Clc(cpu, 0xa534);
        AdcDp(cpu, 0xa535, SHORT_SIDE);
        Bra(cpu, 0xa537);
    } else {
        Sec(cpu, 0xa539);
        SbcDp(cpu, 0xa53a, SHORT_SIDE);
    }
    CmpImm(cpu, 0xa53c, 360);
    if (!Bcc(cpu, 0xa53f)) {
        SbcImm(cpu, 0xa541, 360);
    }
    Plb(cpu, 0xa544);
    return Rtl(cpu, 0xa545);
}

/* $80:A594. Rounds the 32-bit X:A to its middle 16 bits, carrying into X.
 * The low byte of X becomes the high byte of A. */
static RecompReturn RoundToByte(CpuState *cpu) {
    Php(cpu, 0xa594);
    Clc(cpu, 0xa595);
    AdcImm(cpu, 0xa596, 0x0080);
    if (!Bcc(cpu, 0xa599)) {
        Inx(cpu, 0xa59b);
    }
    Sep(cpu, 0xa59c, 0x20);
    Txa(cpu, 0xa59e);
    Xba(cpu, 0xa59f);
    Plp(cpu, 0xa5a0);
    return Rtl(cpu, 0xa5a1);
}

RecompReturn KdcHlePacedStreamDecode(CpuState *cpu) {
    return GuestEnter(cpu, 0xa206, 3, GuestNative16(cpu), PacedStreamDecode);
}
RecompReturn KdcHleRandom(CpuState *cpu) {
    return GuestEnter(cpu, 0x87dd, 3, GuestNative(cpu), Random);
}
RecompReturn KdcHleMultiplySignedByByte(CpuState *cpu) {
    return GuestEnter(cpu, 0xa342, 3, GuestNative16(cpu), MultiplySignedByByte);
}
RecompReturn KdcHleMultiplyMixed(CpuState *cpu) {
    return GuestEnter(cpu, 0xa367, 3, GuestNative16(cpu), MultiplyMixed);
}
RecompReturn KdcHleMultiplySigned(CpuState *cpu) {
    return GuestEnter(cpu, 0xa378, 3, GuestNative16(cpu), MultiplySigned);
}
RecompReturn KdcHleMultiplyBytes(CpuState *cpu) {
    return GuestEnter(cpu, 0xa3e2, 3, GuestNative16(cpu), MultiplyBytes);
}
RecompReturn KdcHleMultiplyUnsigned(CpuState *cpu) {
    return GuestEnter(cpu, 0xa3f5, 3, GuestNative16(cpu), MultiplyUnsigned);
}
RecompReturn KdcHleMultiplyByByte(CpuState *cpu) {
    return GuestEnter(cpu, 0xa453, 3, GuestNative16(cpu), MultiplyByByte);
}
RecompReturn KdcHleCosine(CpuState *cpu) {
    return GuestEnter(cpu, 0xa4b3, 3, GuestNative16(cpu), Cosine);
}
RecompReturn KdcHleSine(CpuState *cpu) {
    return GuestEnter(cpu, 0xa4ba, 3, GuestNative16(cpu), Sine);
}
RecompReturn KdcHleDirection(CpuState *cpu) {
    return GuestEnter(cpu, 0xa4c1, 3, GuestNative16(cpu), Direction);
}
RecompReturn KdcHleRoundToByte(CpuState *cpu) {
    return GuestEnter(cpu, 0xa594, 3, GuestNative16(cpu), RoundToByte);
}
