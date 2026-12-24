/* Playback of recorded button presses, $83:DA41-$83:DB40, for the attract demos and the
 * lessons.
 *
 * A recording starts with one word for each address in the list at $83:DA7C: the number of
 * players, course, hole, who starts, the random numbers, abilities, lives, energy, totals
 * and the handicap levels. After it come pairs of words, buttons and frames; zero frames end
 * the recording. The joypad read calls DemoPadRead once a frame and takes its buttons
 * instead of the pad's while DEMO_MODE is set.
 *
 * docs/order-and-demo.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    DEMO_NEXT = 0xece5, LESSON_NUMBER = 0xed5d, LESSON_LONG = 0x7eed5b,
    DEMO_STATE_ADDRESSES = 0x83da7c, DEMO_RECORDINGS = 0x88c870, DEMO_RECORDING_BANKS = 0x88c872,
    LESSON_RECORDINGS = 0x88c880, LESSON_RECORDING_BANKS = 0x88c882,

    /* Direct page. */
    PAD_NOW = 0x4f, PAD_BUTTONS = 0x5f, PAD_BUTTONS_PLAYER_2 = 0x61, PAD_HELD = 0x67,
    PAD_PRESSED = 0x6b, DEMO_RUNNING = 0xc0, DEMO_MODE = 0xc2, DEMO_BUTTONS = 0xc4,
    DEMO_FRAMES = 0xc6, DEMO_OFFSET = 0xc8, DEMO_TARGET = 0xcc, DEMO_DATA = 0xce,
    DEMO_DATA_BANK = 0xd0,

    /* Values. */
    LAST_DEMO = 3, DEMO_CONTEXT = 0x16cf, BUTTONS_LEAVE_DEMO = 0x9080,
    BUTTONS_LEAVE_LESSON = 0xa000, LIST_END = 0xffff,
};


/* $83:DA41: Y:X = recording (bank, address). Set the state of the game from the recording's
 * first words and get ready for its first pair. DemoPadRead does nothing until DEMO_RUNNING
 * is set. */
static RecompReturn DemoStart(CpuState *cpu) {
    /* Direct page 0, whatever the caller has. */
    Phd(cpu, 0xda41);
    Pea(cpu, 0xda42, 0x0000);
    Pld(cpu, 0xda45);
    StxDp(cpu, 0xda46, DEMO_DATA);
    StyDp(cpu, 0xda48, DEMO_DATA_BANK);
    LdyImm(cpu, 0xda4a, 0);
    for (;;) {
        /* One word of the recording goes to each address of the list. */
        Tyx(cpu, 0xda4d);
        LdaLongX(cpu, 0xda4e, DEMO_STATE_ADDRESSES);
        CmpImm(cpu, 0xda52, LIST_END);
        if (Beq(cpu, 0xda55)) break;
        StaDp(cpu, 0xda57, DEMO_TARGET);
        LdaDpLongY(cpu, 0xda59, DEMO_DATA);
        StaDpInd(cpu, 0xda5b, DEMO_TARGET);
        Iny(cpu, 0xda5d);
        Iny(cpu, 0xda5e);
        Bra(cpu, 0xda5f);
    }
    /* The pairs start after the word for the end of the list. */
    Iny(cpu, 0xda61);
    Iny(cpu, 0xda62);
    StyDp(cpu, 0xda63, DEMO_OFFSET);
    /* The words that hold course and hole times two. */
    LdaAbs(cpu, 0xda65, COURSE);
    AslA(cpu, 0xda68);
    StaAbs(cpu, 0xda69, COURSE_WORD);
    LdaAbs(cpu, 0xda6c, HOLE);
    AslA(cpu, 0xda6f);
    StaAbs(cpu, 0xda70, HOLE_WORD);
    /* One frame from now the first pair is due. */
    SetDp(cpu, 0xda73, DEMO_FRAMES, 1);
    StzDp(cpu, 0xda78, DEMO_RUNNING);
    Pld(cpu, 0xda7a);
    return Rtl(cpu, 0xda7b);
}

/* $83:DAA6: Stop taking buttons from the recording; DemoPadRead gives none until
 * DEMO_RUNNING is set again. */
RecompReturn DemoPause(CpuState *cpu) {
    StzAbs(cpu, 0xdaa6, 0xc0);
    return Rtl(cpu, 0xdaa9);
}

/* $83:DAAA: One frame of the recording: set PAD_HELD and PAD_PRESSED for player 1. Returns
 * carry set, with the demo ended, if the player pressed a button: B or SELECT in a lesson,
 * START, A or B of either pad in the attract demo. */
static RecompReturn DemoPadRead(CpuState *cpu) {
    Phd(cpu, 0xdaaa);
    Pea(cpu, 0xdaab, 0x0000);
    Pld(cpu, 0xdaae);
    /* Which buttons end it? */
    LdaLong(cpu, 0xdaaf, LESSON_LONG);
    if (!Beq(cpu, 0xdab3)) {
        LdaDp(cpu, 0xdab5, PAD_NOW);
        AndImm(cpu, 0xdab7, BUTTONS_LEAVE_LESSON);
        if (Bne(cpu, 0xdaba)) goto at_dafb;
        Bra(cpu, 0xdabc);
    } else {
        LdaDp(cpu, 0xdabe, PAD_BUTTONS);
        OraDp(cpu, 0xdac0, PAD_BUTTONS_PLAYER_2);
        AndImm(cpu, 0xdac2, BUTTONS_LEAVE_DEMO);
        if (Bne(cpu, 0xdac5)) goto at_dafb;
    }
    /* Paused: no buttons. */
    LdaDp(cpu, 0xdac7, DEMO_RUNNING);
    if (!Bne(cpu, 0xdac9)) {
        StzDp(cpu, 0xdacb, PAD_HELD);
        Bra(cpu, 0xdacd);
    } else {
        /* Is the time of this pair over? */
        LdaDp(cpu, 0xdacf, DEMO_BUTTONS);
        StaDp(cpu, 0xdad1, DEMO_TARGET);
        DecDp(cpu, 0xdad3, DEMO_FRAMES);
        if (!Bne(cpu, 0xdad5)) {
            /* The next pair. Zero frames: no more buttons. */
            LdyDp(cpu, 0xdad7, DEMO_OFFSET);
            LdaDpLongY(cpu, 0xdad9, DEMO_DATA);
            Tax(cpu, 0xdadb);
            Iny(cpu, 0xdadc);
            Iny(cpu, 0xdadd);
            LdaDpLongY(cpu, 0xdade, DEMO_DATA);
            StaDp(cpu, 0xdae0, DEMO_FRAMES);
            if (!Bne(cpu, 0xdae2)) Tax(cpu, 0xdae4);
            StxDp(cpu, 0xdae5, DEMO_BUTTONS);
            Iny(cpu, 0xdae7);
            Iny(cpu, 0xdae8);
            StyDp(cpu, 0xdae9, DEMO_OFFSET);
        }
        /* Newly pressed = held now and not held before. */
        LdaDp(cpu, 0xdaeb, DEMO_TARGET);
        EorImm(cpu, 0xdaed, 0xffff);
        AndDp(cpu, 0xdaf0, DEMO_BUTTONS);
        StaDp(cpu, 0xdaf2, PAD_PRESSED);
        LdaDp(cpu, 0xdaf4, DEMO_BUTTONS);
        StaDp(cpu, 0xdaf6, PAD_HELD);
    }
    Clc(cpu, 0xdaf8);
    Pld(cpu, 0xdaf9);
    return Rtl(cpu, 0xdafa);
at_dafb:
    /* The player wants to go on: end the demo and tell the caller. */
    StzDp(cpu, 0xdafb, DEMO_RUNNING);
    StzDp(cpu, 0xdafd, DEMO_MODE);
    Sec(cpu, 0xdaff);
    Pld(cpu, 0xdb00);
    return Rtl(cpu, 0xdb01);
}

/* $83:DB02: End the demo and jump back to the context saved at $16CF, which leaves the
 * course and goes to the title screen. */
static RecompReturn DemoLeave(CpuState *cpu) {
    StzAbs(cpu, 0xdb02, 0xc0);
    StzAbs(cpu, 0xdb05, 0xc2);
    LdaImm(cpu, 0xdb08, DEMO_CONTEXT);
    Tax(cpu, 0xdb0b);
    JmpLong(cpu, 0xdb0c, 0x80);
    return JumpAway(cpu, 0x80843e);
}

/* $83:DB10: Start the next of the four attract demos. */
RecompReturn DemoStartNext(CpuState *cpu) {
    LdaAbs(cpu, 0xdb10, DEMO_NEXT);
    Tax(cpu, 0xdb13);
    IncA(cpu, 0xdb14);
    AndImm(cpu, 0xdb15, LAST_DEMO);
    StaAbs(cpu, 0xdb18, DEMO_NEXT);
    Txa(cpu, 0xdb1b);
    AslA(cpu, 0xdb1c);
    LdaWordTable(cpu, 0xdb1d, DEMO_RECORDING_BANKS);
    Tay(cpu, 0xdb23);
    LdaLongX(cpu, 0xdb24, DEMO_RECORDINGS);
    Tax(cpu, 0xdb28);
    JmpLong(cpu, 0xdb29, 0x83);
    return DemoStart(cpu);
}

/* $83:DB2D: Start the recording of the lesson in LESSON_NUMBER. */
RecompReturn DemoStartLesson(CpuState *cpu) {
    LdaAbs(cpu, 0xdb2d, LESSON_NUMBER);
    AslA(cpu, 0xdb30);
    LdaWordTable(cpu, 0xdb31, LESSON_RECORDING_BANKS);
    Tay(cpu, 0xdb37);
    LdaLongX(cpu, 0xdb38, LESSON_RECORDINGS);
    Tax(cpu, 0xdb3c);
    JmpLong(cpu, 0xdb3d, 0x83);
    return DemoStart(cpu);
}

const KdcRoutine kdc_demo_playback_routines[] = {
    { 0x83da41, 3, 0, DemoStart, NULL },
    { 0x83daa6, 3, 0, DemoPause, NULL },
    { 0x83daaa, 3, 0, DemoPadRead, NULL },
    { 0x83db02, 0, 0, DemoLeave, NULL },
    { 0x83db10, 3, 0, DemoStartNext, NULL },
    { 0x83db2d, 3, 0, DemoStartLesson, NULL },
};
const unsigned kdc_demo_playback_routine_count =
    sizeof(kdc_demo_playback_routines) / sizeof(kdc_demo_playback_routines[0]);
