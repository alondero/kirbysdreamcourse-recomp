/* Animation scripts, $87:803B-$87:85BD.
 *
 * Eight channels each interpret a byte-coded script from bank $87. A script
 * animates an actor and the graphics around it: it selects poses, queues VRAM
 * uploads, copies palettes, plays sounds, does small arithmetic on WRAM words
 * and calls native routines. A channel is bound to a WRAM state variable and a
 * table of scripts. Whenever the variable changes, the channel abandons what it
 * was doing and starts the table's script for the new value.
 *
 * Opcodes are even bytes, used directly as an offset into the table at $80F4.
 * Operands follow inline. Several opcodes select an entry of an inline table
 * with a WRAM word; an index past the table's end stops the game in a
 * one-instruction loop at the bounds check, which the interpreter runs. */
#include "decomp_script_vm.h"

#include "decomp_65816.h"

enum {
    CHANNEL_BYTES = 0x10,            /* eight channels, one word each */
    CH_ACTOR = 0x6830,               /* actor offset; negative: channel free */
    CH_VARIABLE = 0x6840,            /* address of the bound state variable */
    CH_STATE = 0x6850,               /* value the running script belongs to */
    CH_SCRIPTS = 0x6860,             /* table of scripts, one per state */
    CH_CURSOR = 0x6870,
    CH_DELAY = 0x6880,               /* passes until the script continues */
    CH_CALLBACK = 0x6890,            /* called every pass; zero: none */
    CH_RETURN = 0x68a0,              /* one level of script subroutine */
    CH_LOOP_COUNT = 0x68b0,
    CH_LOOP_START = 0x68c0,

    ACTOR_POSE = 0x0b7e,
    JUMP_TARGET = 0x1ee0,
    STATE_NONE = 0xffff,
    SCRIPT_BANK = 0x0087,
};
enum {                               /* direct page */
    DP_HEADER = 0xbc, DP_HEADER_BANK = 0xbe,
    DP_CURSOR = 0xd0, DP_CURSOR_BANK = 0xd2,
    DP_POINTER = 0xd6,
    DP_CHANNEL = 0xd8,
    DP_STEP_UPLOAD = 0xda, DP_STEP_POSE = 0xdc, DP_STEP_DELAY = 0xde,
    DP_OPERAND = 0xe2, DP_DESTINATION = 0xe4,
};
#define UPLOAD_LIST_QUEUE 0x808696u
#define PALETTE_COPY 0x8090c8u
#define SOUND_EFFECT_PLAY 0x80b542u
#define MUSIC_PLAY 0x80b4acu

/* Where the machine continues. Each value is also a resume point. */
typedef enum Stage {
    STAGE_CHANNEL,                   /* $8096: examine channel X */
    STAGE_NEXT_CHANNEL,              /* $809D: X still holds this channel */
    STAGE_CALLBACKS,                 /* $80A7: second pass, channel X */
    STAGE_FETCH,                     /* $80E9: next opcode of DP_CHANNEL */
} Stage;

/* ---- Channel control ------------------------------------------------------- */

/* $87:803B */
static RecompReturn ScriptClearAll(CpuState *cpu) {
    LdxImm(cpu, 0x803b, 0);
    LdaImm(cpu, 0x803e, 0xffff);
    do {
        StaAbsX(cpu, 0x8041, CH_ACTOR);
        Inx(cpu, 0x8044);
        Inx(cpu, 0x8045);
        CpxImm(cpu, 0x8046, CHANNEL_BYTES);
    } while (Bne(cpu, 0x8049));
    return Rtl(cpu, 0x804b);
}

/* $87:804C. A = header {actor, variable, script table} in bank $87. Takes the
 * first free channel without checking that there is one; returns X = channel. */
static RecompReturn ScriptStart(CpuState *cpu) {
    StaDp(cpu, 0x804c, DP_HEADER);
    LdxImm(cpu, 0x804e, 0);
    for (;;) {
        LdaAbsX(cpu, 0x8051, CH_ACTOR);
        if (Bmi(cpu, 0x8054)) break;
        Inx(cpu, 0x8056);
        Inx(cpu, 0x8057);
        Bra(cpu, 0x8058);
    }
    LdaImm(cpu, 0x805a, SCRIPT_BANK);
    StaDp(cpu, 0x805d, DP_HEADER_BANK);
    LdaDpLong(cpu, 0x805f, DP_HEADER);
    StaAbsX(cpu, 0x8061, CH_ACTOR);
    IncDp(cpu, 0x8064, DP_HEADER);
    IncDp(cpu, 0x8066, DP_HEADER);
    LdaDpLong(cpu, 0x8068, DP_HEADER);
    StaAbsX(cpu, 0x806a, CH_VARIABLE);
    IncDp(cpu, 0x806d, DP_HEADER);
    IncDp(cpu, 0x806f, DP_HEADER);
    LdaDpLong(cpu, 0x8071, DP_HEADER);
    StaAbsX(cpu, 0x8073, CH_SCRIPTS);
    StaDp(cpu, 0x8076, DP_HEADER);
    LdaImm(cpu, 0x8078, STATE_NONE);    /* the first pass loads a script */
    StaAbsX(cpu, 0x807b, CH_STATE);
    LdaImm(cpu, 0x807e, 0);
    StaAbsX(cpu, 0x8081, CH_CALLBACK);
    return Rtl(cpu, 0x8084);
}

/* $87:8087. X = channel. */
static RecompReturn ScriptStop(CpuState *cpu) {
    LdaImm(cpu, 0x8087, 0xffff);
    StaAbsX(cpu, 0x808a, CH_ACTOR);
    return Rtl(cpu, 0x808d);
}

/* ---- Operands -------------------------------------------------------------- */

/* The original repeats these sequences inline; each helper is one of them,
 * placed at the PC it is given. */

static void SkipWord(CpuState *cpu, uint16_t pc) {                /* 4 bytes */
    IncDp(cpu, pc, DP_CURSOR);
    IncDp(cpu, (uint16_t)(pc + 2), DP_CURSOR);
}
static void ReadWord(CpuState *cpu, uint16_t pc) {                /* 6 bytes */
    LdaDpLong(cpu, pc, DP_CURSOR);
    SkipWord(cpu, (uint16_t)(pc + 2));
}
static void ReadByte(CpuState *cpu, uint16_t pc) {                /* 7 bytes */
    LdaDpLong(cpu, pc, DP_CURSOR);
    IncDp(cpu, (uint16_t)(pc + 2), DP_CURSOR);
    AndImm(cpu, (uint16_t)(pc + 4), 0x00ff);
}
static void ReadPointer(CpuState *cpu, uint16_t pc) {             /* 8 bytes */
    ReadWord(cpu, pc);
    StaDp(cpu, (uint16_t)(pc + 6), DP_POINTER);
}
/* {variable, count, entries}: leaves the index in A and the cursor on count.
 * Returns true at the bounds check, 12 bytes on, if the index is too large. */
static bool ReadSelector(CpuState *cpu, uint16_t pc) {            /* 14 bytes */
    LdaDpLong(cpu, pc, DP_CURSOR);
    StaDp(cpu, (uint16_t)(pc + 2), DP_POINTER);
    SkipWord(cpu, (uint16_t)(pc + 4));
    LdaDpInd(cpu, (uint16_t)(pc + 8), DP_POINTER);
    CmpDpLong(cpu, (uint16_t)(pc + 10), DP_CURSOR);
    return Bcs(cpu, (uint16_t)(pc + 12));
}
#define SELECT(pc) do { \
        if (ReadSelector(cpu, (pc))) \
            return GuestResumeOriginal(cpu, (uint16_t)((pc) + 12)); \
    } while (0)

/* Skip the table whose size A holds, plus carry-free A bytes. */
static void SkipTable(CpuState *cpu, uint16_t pc) {               /* 5 bytes */
    Clc(cpu, pc);
    AdcDp(cpu, (uint16_t)(pc + 1), DP_CURSOR);
    StaDp(cpu, (uint16_t)(pc + 3), DP_CURSOR);
}

static RecompReturn NextOpcode(CpuState *cpu, uint16_t pc, Stage *stage) {
    JmpAbs(cpu, pc);
    *stage = STAGE_FETCH;
    return RECOMP_RETURN_NORMAL;
}
static RecompReturn EndPass(CpuState *cpu, uint16_t pc, Stage *stage) {
    JmpAbs(cpu, pc);
    *stage = STAGE_NEXT_CHANNEL;
    return RECOMP_RETURN_NORMAL;
}
/* Remember the cursor and leave the channel until its delay runs out. */
static RecompReturn Suspend(CpuState *cpu, uint16_t pc, Stage *stage) {
    LdaDp(cpu, pc, DP_CURSOR);
    StaAbsX(cpu, (uint16_t)(pc + 2), CH_CURSOR);
    return EndPass(cpu, (uint16_t)(pc + 5), stage);
}
static RecompReturn ReadDelay(CpuState *cpu, uint16_t pc, Stage *stage) {
    ReadByte(cpu, pc);
    StaAbsX(cpu, (uint16_t)(pc + 7), CH_DELAY);
    return Suspend(cpu, (uint16_t)(pc + 10), stage);
}
static RecompReturn ReadUpload(CpuState *cpu, uint16_t pc) {      /* 10 bytes */
    ReadWord(cpu, pc);
    return JslGuest(cpu, (uint16_t)(pc + 6), UPLOAD_LIST_QUEUE);
}
static void ReadPose(CpuState *cpu, uint16_t pc) {                /* 15 bytes */
    LdxDp(cpu, pc, DP_CHANNEL);
    ReadByte(cpu, (uint16_t)(pc + 2));
    LdyAbsX(cpu, (uint16_t)(pc + 9), CH_ACTOR);
    StaAbsY(cpu, (uint16_t)(pc + 12), ACTOR_POSE);
}
/* {source, first color, byte count} */
static RecompReturn ReadPalette(CpuState *cpu, uint16_t pc) {     /* 29 bytes */
    ReadWord(cpu, pc);
    StaDp(cpu, (uint16_t)(pc + 6), DP_OPERAND);
    ReadByte(cpu, (uint16_t)(pc + 8));
    Tay(cpu, (uint16_t)(pc + 15));
    ReadByte(cpu, (uint16_t)(pc + 16));
    LdxDp(cpu, (uint16_t)(pc + 23), DP_OPERAND);
    return JslGuest(cpu, (uint16_t)(pc + 25), PALETTE_COPY);
}
/* The selected four-byte record {source, first color, byte count}; A = index. */
static RecompReturn CopySelectedPalette(CpuState *cpu, uint16_t pc) { /* 28 bytes */
    AslA(cpu, pc);
    AslA(cpu, (uint16_t)(pc + 1));
    Tay(cpu, (uint16_t)(pc + 2));
    LdaDpLongY(cpu, (uint16_t)(pc + 3), DP_CURSOR);
    Tax(cpu, (uint16_t)(pc + 5));
    Iny(cpu, (uint16_t)(pc + 6));
    Iny(cpu, (uint16_t)(pc + 7));
    LdaDpLongY(cpu, (uint16_t)(pc + 8), DP_CURSOR);
    AndImm(cpu, (uint16_t)(pc + 10), 0x00ff);
    Pha(cpu, (uint16_t)(pc + 13));
    Iny(cpu, (uint16_t)(pc + 14));
    LdaDpLongY(cpu, (uint16_t)(pc + 15), DP_CURSOR);
    AndImm(cpu, (uint16_t)(pc + 17), 0x00ff);
    Ply(cpu, (uint16_t)(pc + 20));
    return JslGuest(cpu, (uint16_t)(pc + 21), PALETTE_COPY);
}
static void SkipPaletteTable(CpuState *cpu, uint16_t pc) {        /* 9 bytes */
    LdaDp(cpu, pc, DP_OPERAND);
    AslA(cpu, (uint16_t)(pc + 2));
    AslA(cpu, (uint16_t)(pc + 3));
    SkipTable(cpu, (uint16_t)(pc + 4));
}

/* ---- Opcodes --------------------------------------------------------------- */

/* Upload list, pose, delay. */
static RecompReturn OpUploadPoseDelay(CpuState *cpu, Stage *stage) {
    GUEST_CALL(ReadUpload(cpu, 0x814e));
    ReadPose(cpu, 0x8158);
    return ReadDelay(cpu, 0x8167, stage);
}
static RecompReturn OpJump(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x8179, DP_CHANNEL);
    LdaDpLong(cpu, 0x817b, DP_CURSOR);
    StaAbsX(cpu, 0x817d, CH_CURSOR);
    StaDp(cpu, 0x8180, DP_CURSOR);
    return NextOpcode(cpu, 0x8182, stage);
}
static RecompReturn OpJumpSelected(CpuState *cpu, Stage *stage) {
    SELECT(0x8185);
    SkipWord(cpu, 0x8193);
    AslA(cpu, 0x8197);
    Tay(cpu, 0x8198);
    LdaDpLongY(cpu, 0x8199, DP_CURSOR);
    StaDp(cpu, 0x819b, DP_CURSOR);
    return NextOpcode(cpu, 0x819d, stage);
}
/* Call a native routine in bank $87 that ends in RTS. It is not recovered, so the
 * interpreter runs it, returns to $81B0 and enters C again at $80E9. */
static RecompReturn OpCallNative(CpuState *cpu, Stage *stage) {
    (void)stage;
    LdaDpLong(cpu, 0x81a0, DP_CURSOR);
    StaAbs(cpu, 0x81a2, JUMP_TARGET);
    SkipWord(cpu, 0x81a5);
    LdaImm(cpu, 0x81a9, 0x81af);
    Pha(cpu, 0x81ac);
    return GuestResumeOriginal(cpu, JmpInd(cpu, 0x81ad, JUMP_TARGET));
}
static RecompReturn OpStore(CpuState *cpu, Stage *stage) {
    ReadPointer(cpu, 0x81b3);
    ReadWord(cpu, 0x81bb);
    StaDpInd(cpu, 0x81c1, DP_POINTER);
    return NextOpcode(cpu, 0x81c3, stage);
}
static RecompReturn OpUpload(CpuState *cpu, Stage *stage) {
    GUEST_CALL(ReadUpload(cpu, 0x81c6));
    return NextOpcode(cpu, 0x81d0, stage);
}
static RecompReturn OpPose(CpuState *cpu, Stage *stage) {
    ReadPose(cpu, 0x81d3);
    return NextOpcode(cpu, 0x81e2, stage);
}
/* Also the tail of every "...Delay" opcode that branches here. */
static RecompReturn OpDelay(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x81e5, DP_CHANNEL);
    return ReadDelay(cpu, 0x81e7, stage);
}
static RecompReturn OpUploadPose(CpuState *cpu, Stage *stage) {
    GUEST_CALL(ReadUpload(cpu, 0x81f9));
    ReadPose(cpu, 0x8203);
    return NextOpcode(cpu, 0x8212, stage);
}
static RecompReturn OpUploadDelay(CpuState *cpu, Stage *stage) {
    GUEST_CALL(ReadUpload(cpu, 0x8215));
    Bra(cpu, 0x821f);
    return OpDelay(cpu, stage);
}
static RecompReturn OpPoseDelay(CpuState *cpu, Stage *stage) {
    ReadPose(cpu, 0x8221);
    Bra(cpu, 0x8230);
    return OpDelay(cpu, stage);
}
/* Upload, pose and delay staged by an earlier native call. */
static RecompReturn OpStagedStep(CpuState *cpu, Stage *stage) {
    LdaDp(cpu, 0x8232, DP_STEP_UPLOAD);
    CmpImm(cpu, 0x8234, 0xffff);
    if (!Beq(cpu, 0x8237)) GUEST_CALL(JslGuest(cpu, 0x8239, UPLOAD_LIST_QUEUE));
    LdxDp(cpu, 0x823d, DP_CHANNEL);
    LdaDp(cpu, 0x823f, DP_STEP_POSE);
    CmpImm(cpu, 0x8241, 0x00ff);
    if (!Beq(cpu, 0x8244)) {
        LdyAbsX(cpu, 0x8246, CH_ACTOR);
        StaAbsY(cpu, 0x8249, ACTOR_POSE);
    }
    LdaDp(cpu, 0x824c, DP_STEP_DELAY);
    StaAbsX(cpu, 0x824e, CH_DELAY);
    return Suspend(cpu, 0x8251, stage);
}
static RecompReturn OpPaletteSelected(CpuState *cpu, Stage *stage) {
    SELECT(0x8259);
    Tax(cpu, 0x8267);
    ReadWord(cpu, 0x8268);
    StaDp(cpu, 0x826e, DP_OPERAND);
    Txa(cpu, 0x8270);
    GUEST_CALL(CopySelectedPalette(cpu, 0x8271));
    SkipPaletteTable(cpu, 0x828a);
    return NextOpcode(cpu, 0x8293, stage);
}
static RecompReturn OpPaletteSelectedDelay(CpuState *cpu, Stage *stage) {
    SELECT(0x8296);
    Pha(cpu, 0x82a4);
    ReadWord(cpu, 0x82a5);
    StaDp(cpu, 0x82ab, DP_OPERAND);
    ReadByte(cpu, 0x82ad);
    LdxDp(cpu, 0x82b4, DP_CHANNEL);
    StaAbsX(cpu, 0x82b6, CH_DELAY);
    Pla(cpu, 0x82b9);
    GUEST_CALL(CopySelectedPalette(cpu, 0x82ba));
    SkipPaletteTable(cpu, 0x82d3);
    LdxDp(cpu, 0x82dc, DP_CHANNEL);
    StaAbsX(cpu, 0x82de, CH_CURSOR);
    return EndPass(cpu, 0x82e1, stage);
}
static RecompReturn OpPalette(CpuState *cpu, Stage *stage) {
    GUEST_CALL(ReadPalette(cpu, 0x82e4));
    return NextOpcode(cpu, 0x8301, stage);
}
static RecompReturn OpUploadPalette(CpuState *cpu, Stage *stage) {
    GUEST_CALL(ReadUpload(cpu, 0x8304));
    Bra(cpu, 0x830e);
    return OpPalette(cpu, stage);
}
static RecompReturn OpPaletteDelay(CpuState *cpu, Stage *stage) {
    GUEST_CALL(ReadPalette(cpu, 0x8310));
    JmpAbs(cpu, 0x832d);
    return OpDelay(cpu, stage);
}
static RecompReturn OpSetCallback(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x8330, DP_CHANNEL);
    ReadWord(cpu, 0x8332);
    StaAbsX(cpu, 0x8338, CH_CALLBACK);
    return NextOpcode(cpu, 0x833b, stage);
}
static RecompReturn OpClearCallback(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x833e, DP_CHANNEL);
    StzAbsX(cpu, 0x8340, CH_CALLBACK);
    return NextOpcode(cpu, 0x8343, stage);
}
static RecompReturn OpUploadSelected(CpuState *cpu, Stage *stage) {
    SELECT(0x8346);
    Tax(cpu, 0x8354);
    LdaDpLong(cpu, 0x8355, DP_CURSOR);
    StaDp(cpu, 0x8357, DP_OPERAND);
    Txa(cpu, 0x8359);
    SkipWord(cpu, 0x835a);
    AslA(cpu, 0x835e);
    Tay(cpu, 0x835f);
    LdaDpLongY(cpu, 0x8360, DP_CURSOR);
    GUEST_CALL(JslGuest(cpu, 0x8362, UPLOAD_LIST_QUEUE));
    LdaDp(cpu, 0x8366, DP_OPERAND);
    AslA(cpu, 0x8368);
    SkipTable(cpu, 0x8369);
    return NextOpcode(cpu, 0x836e, stage);
}
static RecompReturn OpUploadSelectedDelay(CpuState *cpu, Stage *stage) {
    SELECT(0x8371);
    Tay(cpu, 0x837f);
    ReadWord(cpu, 0x8380);
    StaDp(cpu, 0x8386, DP_OPERAND);
    LdxDp(cpu, 0x8388, DP_CHANNEL);
    ReadByte(cpu, 0x838a);
    StaAbsX(cpu, 0x8391, CH_DELAY);
    Tya(cpu, 0x8394);
    AslA(cpu, 0x8395);
    Tay(cpu, 0x8396);
    Phx(cpu, 0x8397);
    LdaDpLongY(cpu, 0x8398, DP_CURSOR);
    GUEST_CALL(JslGuest(cpu, 0x839a, UPLOAD_LIST_QUEUE));
    Plx(cpu, 0x839e);
    LdaDp(cpu, 0x839f, DP_OPERAND);
    AslA(cpu, 0x83a1);
    Clc(cpu, 0x83a2);
    AdcDp(cpu, 0x83a3, DP_CURSOR);
    StaAbsX(cpu, 0x83a5, CH_CURSOR);
    return EndPass(cpu, 0x83a8, stage);
}
static RecompReturn OpPoseSelected(CpuState *cpu, Stage *stage) {
    SELECT(0x83ab);
    Tax(cpu, 0x83b9);
    LdaDpLong(cpu, 0x83ba, DP_CURSOR);
    StaDp(cpu, 0x83bc, DP_OPERAND);
    Txy(cpu, 0x83be);
    SkipWord(cpu, 0x83bf);
    LdaDpLongY(cpu, 0x83c3, DP_CURSOR);
    AndImm(cpu, 0x83c5, 0x00ff);
    LdxDp(cpu, 0x83c8, DP_CHANNEL);
    LdyAbsX(cpu, 0x83ca, CH_ACTOR);
    StaAbsY(cpu, 0x83cd, ACTOR_POSE);
    LdaDp(cpu, 0x83d0, DP_OPERAND);
    SkipTable(cpu, 0x83d2);
    return NextOpcode(cpu, 0x83d7, stage);
}
/* {destination, variable, count, words} */
static RecompReturn OpStoreSelected(CpuState *cpu, Stage *stage) {
    ReadWord(cpu, 0x83da);
    StaDp(cpu, 0x83e0, DP_DESTINATION);
    SELECT(0x83e2);
    AslA(cpu, 0x83f0);
    Tax(cpu, 0x83f1);
    LdaDpLong(cpu, 0x83f2, DP_CURSOR);
    AslA(cpu, 0x83f4);
    StaDp(cpu, 0x83f5, DP_OPERAND);
    Txy(cpu, 0x83f7);
    SkipWord(cpu, 0x83f8);
    LdaDpLongY(cpu, 0x83fc, DP_CURSOR);
    StaDpInd(cpu, 0x83fe, DP_DESTINATION);
    LdaDp(cpu, 0x8400, DP_OPERAND);
    SkipTable(cpu, 0x8402);
    return NextOpcode(cpu, 0x8407, stage);
}
/* Script subroutines are one level deep. */
static RecompReturn OpCall(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x840a, DP_CHANNEL);
    LdaDp(cpu, 0x840c, DP_CURSOR);
    IncA(cpu, 0x840e);
    IncA(cpu, 0x840f);
    StaAbsX(cpu, 0x8410, CH_RETURN);
    LdaDpLong(cpu, 0x8413, DP_CURSOR);
    StaAbsX(cpu, 0x8415, CH_CURSOR);
    StaDp(cpu, 0x8418, DP_CURSOR);
    return NextOpcode(cpu, 0x841a, stage);
}
static RecompReturn OpCallSelected(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x841d, DP_CHANNEL);
    SELECT(0x841f);
    AslA(cpu, 0x842d);
    Tay(cpu, 0x842e);
    LdaDpLong(cpu, 0x842f, DP_CURSOR);
    AslA(cpu, 0x8431);
    Clc(cpu, 0x8432);
    AdcDp(cpu, 0x8433, DP_CURSOR);
    Clc(cpu, 0x8435);
    AdcImm(cpu, 0x8436, 2);
    StaAbsX(cpu, 0x8439, CH_RETURN);
    SkipWord(cpu, 0x843c);
    LdaDpLongY(cpu, 0x8440, DP_CURSOR);
    StaDp(cpu, 0x8442, DP_CURSOR);
    return NextOpcode(cpu, 0x8444, stage);
}
static RecompReturn OpReturn(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x8447, DP_CHANNEL);
    LdaAbsX(cpu, 0x8449, CH_RETURN);
    StaDp(cpu, 0x844c, DP_CURSOR);
    return NextOpcode(cpu, 0x844e, stage);
}
static RecompReturn OpIncrement(CpuState *cpu, Stage *stage) {
    ReadPointer(cpu, 0x8451);
    LdaDpInd(cpu, 0x8459, DP_POINTER);
    IncA(cpu, 0x845b);
    StaDpInd(cpu, 0x845c, DP_POINTER);
    return NextOpcode(cpu, 0x845e, stage);
}
static RecompReturn OpDecrement(CpuState *cpu, Stage *stage) {
    ReadPointer(cpu, 0x8461);
    LdaDpInd(cpu, 0x8469, DP_POINTER);
    DecA(cpu, 0x846b);
    StaDpInd(cpu, 0x846c, DP_POINTER);
    return NextOpcode(cpu, 0x846e, stage);
}
static RecompReturn OpIncrementDelay(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x8471, DP_CHANNEL);
    ReadPointer(cpu, 0x8473);
    LdaDpInd(cpu, 0x847b, DP_POINTER);
    IncA(cpu, 0x847d);
    StaDpInd(cpu, 0x847e, DP_POINTER);
    return ReadDelay(cpu, 0x8480, stage);
}
static RecompReturn OpDecrementDelay(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x8492, DP_CHANNEL);
    ReadPointer(cpu, 0x8494);
    LdaDpInd(cpu, 0x849c, DP_POINTER);
    DecA(cpu, 0x849e);
    StaDpInd(cpu, 0x849f, DP_POINTER);
    return ReadDelay(cpu, 0x84a1, stage);
}
static RecompReturn OpAnd(CpuState *cpu, Stage *stage) {
    ReadPointer(cpu, 0x84b3);
    ReadWord(cpu, 0x84bb);
    AndDpInd(cpu, 0x84c1, DP_POINTER);
    StaDpInd(cpu, 0x84c3, DP_POINTER);
    return NextOpcode(cpu, 0x84c5, stage);
}
static RecompReturn OpOr(CpuState *cpu, Stage *stage) {
    ReadPointer(cpu, 0x84c8);
    ReadWord(cpu, 0x84d0);
    OraDpInd(cpu, 0x84d6, DP_POINTER);
    StaDpInd(cpu, 0x84d8, DP_POINTER);
    return NextOpcode(cpu, 0x84da, stage);
}
static RecompReturn OpExclusiveOr(CpuState *cpu, Stage *stage) {
    ReadPointer(cpu, 0x84dd);
    ReadWord(cpu, 0x84e5);
    EorDpInd(cpu, 0x84eb, DP_POINTER);
    StaDpInd(cpu, 0x84ed, DP_POINTER);
    return NextOpcode(cpu, 0x84ef, stage);
}
static RecompReturn OpAdd(CpuState *cpu, Stage *stage) {
    ReadPointer(cpu, 0x84f2);
    ReadWord(cpu, 0x84fa);
    Clc(cpu, 0x8500);
    AdcDpInd(cpu, 0x8501, DP_POINTER);
    StaDpInd(cpu, 0x8503, DP_POINTER);
    return NextOpcode(cpu, 0x8505, stage);
}
static RecompReturn OpSubtract(CpuState *cpu, Stage *stage) {
    ReadPointer(cpu, 0x8508);
    ReadWord(cpu, 0x8510);
    StaDp(cpu, 0x8516, DP_DESTINATION);
    LdaDpInd(cpu, 0x8518, DP_POINTER);
    Sec(cpu, 0x851a);
    SbcDp(cpu, 0x851b, DP_DESTINATION);
    StaDpInd(cpu, 0x851d, DP_POINTER);
    return NextOpcode(cpu, 0x851f, stage);
}
static RecompReturn OpDelayFromVariable(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x8522, DP_CHANNEL);
    ReadPointer(cpu, 0x8524);
    LdaDpInd(cpu, 0x852c, DP_POINTER);
    AndImm(cpu, 0x852e, 0x00ff);
    StaAbsX(cpu, 0x8531, CH_DELAY);
    return Suspend(cpu, 0x8534, stage);
}
static RecompReturn OpDelaySelected(CpuState *cpu, Stage *stage) {
    SELECT(0x853c);
    Tax(cpu, 0x854a);
    LdaDpLong(cpu, 0x854b, DP_CURSOR);
    StaDp(cpu, 0x854d, DP_OPERAND);
    Txy(cpu, 0x854f);
    SkipWord(cpu, 0x8550);
    LdaDpLongY(cpu, 0x8554, DP_CURSOR);
    AndImm(cpu, 0x8556, 0x00ff);
    LdxDp(cpu, 0x8559, DP_CHANNEL);
    StaAbsX(cpu, 0x855b, CH_DELAY);
    LdaDp(cpu, 0x855e, DP_OPERAND);
    SkipTable(cpu, 0x8560);
    StaAbsX(cpu, 0x8565, CH_CURSOR);
    return EndPass(cpu, 0x8568, stage);
}
static RecompReturn OpSoundEffect(CpuState *cpu, Stage *stage) {
    ReadByte(cpu, 0x856b);
    GUEST_CALL(JslGuest(cpu, 0x8572, SOUND_EFFECT_PLAY));
    return NextOpcode(cpu, 0x8576, stage);
}
static RecompReturn OpMusic(CpuState *cpu, Stage *stage) {
    ReadByte(cpu, 0x8579);
    GUEST_CALL(JslGuest(cpu, 0x8580, MUSIC_PLAY));
    return NextOpcode(cpu, 0x8584, stage);
}
/* Hold until the state changes. The delay runs out after 65,535 passes, which
 * would restart the script at the cursor of its last delay. The channel is then
 * examined once more, using up the first of them. */
static RecompReturn OpHold(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x8587, DP_CHANNEL);
    LdaImm(cpu, 0x8589, 0xffff);
    StaAbsX(cpu, 0x858c, CH_DELAY);
    JmpAbs(cpu, 0x858f);
    *stage = STAGE_CHANNEL;
    return RECOMP_RETURN_NORMAL;
}
static RecompReturn OpLoopStart(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x8592, DP_CHANNEL);
    ReadByte(cpu, 0x8594);
    StaAbsX(cpu, 0x859b, CH_LOOP_COUNT);
    LdaDp(cpu, 0x859e, DP_CURSOR);
    StaAbsX(cpu, 0x85a0, CH_LOOP_START);
    return NextOpcode(cpu, 0x85a3, stage);
}
static RecompReturn OpLoopEnd(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x85a6, DP_CHANNEL);
    DecAbsX(cpu, 0x85a8, CH_LOOP_COUNT);
    if (!Beq(cpu, 0x85ab)) {
        LdaAbsX(cpu, 0x85ad, CH_LOOP_START);
        StaDp(cpu, 0x85b0, DP_CURSOR);
    }
    return NextOpcode(cpu, 0x85b2, stage);
}
/* Clears the actor word instead of freeing the channel with $FFFF: the channel
 * stays allocated to actor 0 and holds. */
static RecompReturn OpDetach(CpuState *cpu, Stage *stage) {
    LdxDp(cpu, 0x85b5, DP_CHANNEL);
    StzAbsX(cpu, 0x85b7, CH_ACTOR);
    return EndPass(cpu, 0x85ba, stage);
}

/* The table at $87:80F4, in opcode order. */
typedef struct Opcode {
    uint16_t pc;
    RecompReturn (*run)(CpuState *cpu, Stage *stage);
} Opcode;
static const Opcode kOpcodes[] = {
    { 0x814e, OpUploadPoseDelay },       /* 00 */
    { 0x8179, OpJump },                  /* 02 */
    { 0x8185, OpJumpSelected },          /* 04 */
    { 0x81a0, OpCallNative },            /* 06 */
    { 0x81b3, OpStore },                 /* 08 */
    { 0x81c6, OpUpload },                /* 0A */
    { 0x81d3, OpPose },                  /* 0C */
    { 0x81e5, OpDelay },                 /* 0E */
    { 0x81f9, OpUploadPose },            /* 10 */
    { 0x8215, OpUploadDelay },           /* 12 */
    { 0x8221, OpPoseDelay },             /* 14 */
    { 0x8232, OpStagedStep },            /* 16, 18, 1A */
    { 0x82e4, OpPalette },               /* 1C */
    { 0x8304, OpUploadPalette },         /* 1E */
    { 0x8310, OpPaletteDelay },          /* 20 */
    { 0x8330, OpSetCallback },           /* 22 */
    { 0x833e, OpClearCallback },         /* 24 */
    { 0x8346, OpUploadSelected },        /* 26 */
    { 0x8371, OpUploadSelectedDelay },   /* 28 */
    { 0x83ab, OpPoseSelected },          /* 2A */
    { 0x83da, OpStoreSelected },         /* 2C */
    { 0x840a, OpCall },                  /* 2E */
    { 0x841d, OpCallSelected },          /* 30 */
    { 0x8447, OpReturn },                /* 32 */
    { 0x8451, OpIncrement },             /* 34 */
    { 0x8461, OpDecrement },             /* 36 */
    { 0x8471, OpIncrementDelay },        /* 38 */
    { 0x8492, OpDecrementDelay },        /* 3A */
    { 0x84b3, OpAnd },                   /* 3C */
    { 0x84c8, OpOr },                    /* 3E */
    { 0x84dd, OpExclusiveOr },           /* 40 */
    { 0x84f2, OpAdd },                   /* 42 */
    { 0x8508, OpSubtract },              /* 44 */
    { 0x8522, OpDelayFromVariable },     /* 46 */
    { 0x853c, OpDelaySelected },         /* 48 */
    { 0x8259, OpPaletteSelected },       /* 4A */
    { 0x8296, OpPaletteSelectedDelay },  /* 4C */
    { 0x856b, OpSoundEffect },           /* 4E */
    { 0x8579, OpMusic },                 /* 50 */
    { 0x8587, OpHold },                  /* 52 */
    { 0x8592, OpLoopStart },             /* 54 */
    { 0x85a6, OpLoopEnd },               /* 56 */
    { 0x85b5, OpDetach },                /* 58 */
};
enum { OPCODE_COUNT = sizeof(kOpcodes) / sizeof(kOpcodes[0]) };

/* ---- The pass -------------------------------------------------------------- */

/* $80C2: channel X is in use. */
static Stage ExamineChannel(CpuState *cpu) {
    LdaAbsX(cpu, 0x80c2, CH_VARIABLE);
    StaDp(cpu, 0x80c5, DP_POINTER);
    LdaDpInd(cpu, 0x80c7, DP_POINTER);
    CmpAbsX(cpu, 0x80c9, CH_STATE);
    if (!Bne(cpu, 0x80cc)) {
        DecAbsX(cpu, 0x80ce, CH_DELAY);
        if (!Beq(cpu, 0x80d1)) {
            Bra(cpu, 0x80d3);
            return STAGE_NEXT_CHANNEL;
        }
    } else {
        StaAbsX(cpu, 0x80d5, CH_STATE);
        AslA(cpu, 0x80d8);
        Tay(cpu, 0x80d9);
        LdaAbsX(cpu, 0x80da, CH_SCRIPTS);
        StaDp(cpu, 0x80dd, DP_CURSOR);
        LdaDpLongY(cpu, 0x80df, DP_CURSOR);
        StaAbsX(cpu, 0x80e1, CH_CURSOR);
    }
    LdaAbsX(cpu, 0x80e4, CH_CURSOR);
    StaDp(cpu, 0x80e7, DP_CURSOR);
    return STAGE_FETCH;
}

/* $80E9 */
static RecompReturn RunOpcode(CpuState *cpu, Stage *stage) {
    ReadByte(cpu, 0x80e9);
    Tax(cpu, 0x80f0);
    uint16_t target = JmpTableX(cpu, 0x80f1, 0x80f4);
    for (unsigned i = 0; i < OPCODE_COUNT; ++i)
        if (kOpcodes[i].pc == target) return kOpcodes[i].run(cpu, stage);
    return GuestResumeOriginal(cpu, target);     /* not an opcode */
}

/* $80A7: call each channel's callback, whether or not the channel is in use. The
 * callbacks are not recovered: the interpreter runs one, returns to $80B8 and
 * enters C again here for the next channel. */
static RecompReturn RunCallbacks(CpuState *cpu) {
    do {
        StxDp(cpu, 0x80a7, DP_CHANNEL);
        LdaAbsX(cpu, 0x80a9, CH_CALLBACK);
        if (!Beq(cpu, 0x80ac)) {
            LdyImm(cpu, 0x80ae, 0x80b7);
            Phy(cpu, 0x80b1);
            StaAbs(cpu, 0x80b2, JUMP_TARGET);
            return GuestResumeOriginal(cpu, JmpInd(cpu, 0x80b5, JUMP_TARGET));
        }
        LdxDp(cpu, 0x80b8, DP_CHANNEL);
        Inx(cpu, 0x80ba);
        Inx(cpu, 0x80bb);
        CpxImm(cpu, 0x80bc, CHANNEL_BYTES);
    } while (Bne(cpu, 0x80bf));
    return Rtl(cpu, 0x80c1);
}

static RecompReturn RunFrom(CpuState *cpu, Stage stage) {
    for (;;) switch (stage) {
    case STAGE_CHANNEL:
        StxDp(cpu, 0x8096, DP_CHANNEL);
        LdaAbsX(cpu, 0x8098, CH_ACTOR);
        stage = Bpl(cpu, 0x809b) ? ExamineChannel(cpu) : STAGE_NEXT_CHANNEL;
        break;
    case STAGE_NEXT_CHANNEL:
        Inx(cpu, 0x809d);
        Inx(cpu, 0x809e);
        CpxImm(cpu, 0x809f, CHANNEL_BYTES);
        stage = STAGE_CHANNEL;
        if (Bne(cpu, 0x80a2)) break;
        LdxImm(cpu, 0x80a4, 0);
        stage = STAGE_CALLBACKS;
        break;
    case STAGE_CALLBACKS:
        return RunCallbacks(cpu);
    case STAGE_FETCH:
        GUEST_STEP(RunOpcode(cpu, &stage));
        break;
    }
}

/* $87:808E: one pass over every channel, then the callbacks. */
static RecompReturn ScriptRun(CpuState *cpu) {
    LdaImm(cpu, 0x808e, SCRIPT_BANK);
    StaDp(cpu, 0x8091, DP_CURSOR_BANK);
    LdxImm(cpu, 0x8093, 0);
    return RunFrom(cpu, STAGE_CHANNEL);
}
static RecompReturn ScriptChannel(CpuState *cpu) {
    return RunFrom(cpu, STAGE_CHANNEL);
}
static RecompReturn ScriptNextChannel(CpuState *cpu) {
    return RunFrom(cpu, STAGE_NEXT_CHANNEL);
}
static RecompReturn ScriptCallbacks(CpuState *cpu) {
    return RunFrom(cpu, STAGE_CALLBACKS);
}
static RecompReturn ScriptFetch(CpuState *cpu) {
    return RunFrom(cpu, STAGE_FETCH);
}

RecompReturn KdcHleScriptClearAll(CpuState *cpu) {
    return GuestEnter(cpu, 0x803b, 3, GuestNative16(cpu), ScriptClearAll);
}
RecompReturn KdcHleScriptStart(CpuState *cpu) {
    return GuestEnter(cpu, 0x804c, 3, GuestNative16(cpu), ScriptStart);
}
RecompReturn KdcHleScriptStop(CpuState *cpu) {
    return GuestEnter(cpu, 0x8087, 3, GuestNative16(cpu), ScriptStop);
}
RecompReturn KdcHleScriptRun(CpuState *cpu) {
    return GuestEnter(cpu, 0x808e, 3, GuestNative16(cpu), ScriptRun);
}
RecompReturn KdcHleScriptChannel(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x8096, ScriptChannel)
                              : GuestDecline(cpu, 0x8096);
}
RecompReturn KdcHleScriptNextChannel(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x809d, ScriptNextChannel)
                              : GuestDecline(cpu, 0x809d);
}
RecompReturn KdcHleScriptCallbacks(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x80a7, ScriptCallbacks)
                              : GuestDecline(cpu, 0x80a7);
}
RecompReturn KdcHleScriptFetch(CpuState *cpu) {
    return GuestNative16(cpu) ? GuestContinue(cpu, 0x80e9, ScriptFetch)
                              : GuestDecline(cpu, 0x80e9);
}
