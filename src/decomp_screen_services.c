/* The screen services that every scene calls, $80:8542-$80:90E7: background setup, the frame
 * steps, fades and layout records.
 *
 * There are two frame steps. WaitForFrame is for a course: it also commits the camera,
 * scrolls the tilemap, runs the actors and draws the text of a lesson. The menu step
 * ($80:8F5B, with its rest in MenuFrameStepBody) leaves these out. Everything that waits is
 * built on one of the two.
 *
 * Registers that cannot be read back have a shadow in low memory. A layout record sets the
 * mode, the sprite size and all four backgrounds at once.
 *
 * docs/screen-and-tasks.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    DISPLAY_SHADOW = 0x7d, FADE_REQUEST = 0x7f, FADE_STEP = 0x80, OBSEL_SHADOW = 0x82,
    BGMODE_SHADOW = 0x83, BG12NBA_SHADOW = 0x84, BG34NBA_SHADOW = 0x85, BG_SCROLL_X = 0x86,
    BG_SCROLL_Y = 0x88, BG2_SCROLL_X = 0x8a, BG2_SCROLL_Y = 0x8c, BG3_SCROLL_X = 0x8e,
    BG3_SCROLL_Y = 0x90, BG4_SCROLL_X = 0x92, BG4_SCROLL_Y = 0x94, LAYER_1_TILES = 0x0820,
    LAYER_2_TILES = 0x0822, LAYER_3_TILES = 0x0824, LAYER_4_TILES = 0x0826, LAYER_1_MAP = 0x0828,
    LAYER_2_MAP = 0x082a, LAYER_3_MAP = 0x082c, LAYER_4_MAP = 0x082e, LAYER_1_MAP_SIZE = 0x0830,
    LAYER_2_MAP_SIZE = 0x0831, LAYER_3_MAP_SIZE = 0x0832, LAYER_4_MAP_SIZE = 0x0833,
    RANDOM_ORDER = 0x379a, WARM_BOOT_MARK_LOW = 0x808ecc, WARM_BOOT_MARK_HIGH = 0x808ed2,

    WORK_RAM_START = 0x0000, WORK_RAM_LAST_WORDS = 0x7efffa,        /* for the warm boot mark */

    /* Direct page. */
    MAP_SIZE = 0xb6,

    /* DisplayLayoutApply: the fields of a layout record. */
    LAYOUT_MODE = 0x00, LAYOUT_SPRITES = 0x01, LAYOUT_1_MAP = 0x02, LAYOUT_1_TILES = 0x04,
    LAYOUT_2_MAP = 0x06, LAYOUT_2_TILES = 0x08, LAYOUT_3_MAP = 0x0a, LAYOUT_3_TILES = 0x0c,
    LAYOUT_4_MAP = 0x0e, LAYOUT_4_TILES = 0x10,

    /* RandomOrderMake and RandomOrderPlace. */
    ORDER_ENTRY = 0x40, ORDER_COUNT = 0x42, /* less 1 at first */ ORDER_FIRST_NUMBER = 0x43,

    /* Values. */
    FULL_BRIGHTNESS = 0xf, FORCED_BLANK = 0x80, PALETTE_LIST_END = 0xff, FADE_IN = 0x101,
    FADE_OUT = 0xff01,
};

static RecompReturn ScreenFadeInWait(CpuState *cpu);
static RecompReturn ScreenFadeOutWait(CpuState *cpu);

/* $80:8542: Set up background 1. A = map size (0-3, as in BG1SC), X = VRAM word address of
 * its tiles, Y = VRAM word address of its tilemap. Writes the registers and their shadows
 * and puts the scroll at zero. */
static RecompReturn Layer1Setup(CpuState *cpu) {
    /* The map size goes into the low bits of the tilemap register. */
    Php(cpu, 0x8542);
    Sep(cpu, 0x8543, 0x20);
    AndImm(cpu, 0x8545, 3);
    StaDp(cpu, 0x8547, MAP_SIZE);
    StaAbs(cpu, 0x8549, LAYER_1_MAP_SIZE);
    LdaAbs(cpu, 0x854c, BG12NBA_SHADOW);
    AndImm(cpu, 0x854f, 0xf0);
    StaAbs(cpu, 0x8551, BG12NBA_SHADOW);
    /* The tile address, in units of $1000 words, is the low half of the shared register. */
    Rep(cpu, 0x8554, 0x20);
    Txa(cpu, 0x8556);
    StaAbs(cpu, 0x8557, LAYER_1_TILES);
    Sep(cpu, 0x855a, 0x20);
    Xba(cpu, 0x855c);
    for (unsigned i = 0; i < 4; ++i)
        LsrA(cpu, (uint16_t)(0x855d + i));
    OraAbs(cpu, 0x8561, BG12NBA_SHADOW);
    StaAbs(cpu, 0x8564, BG12NBA_SHADOW);
    StaLong(cpu, 0x8567, BG12NBA);
    /* The tilemap address, in units of $400 words. */
    Rep(cpu, 0x856b, 0x20);
    Tya(cpu, 0x856d);
    StaAbs(cpu, 0x856e, LAYER_1_MAP);
    Sep(cpu, 0x8571, 0x20);
    Xba(cpu, 0x8573);
    AndImm(cpu, 0x8574, 0xfc);
    OraDp(cpu, 0x8576, MAP_SIZE);
    StaLong(cpu, 0x8578, BG1SC);
    /* Scroll to zero, register and shadow. */
    LdaImm(cpu, 0x857c, 0);
    StaLong(cpu, 0x857e, BG1HOFS);
    StaLong(cpu, 0x8582, BG1HOFS);
    StaLong(cpu, 0x8586, BG1VOFS);
    StaLong(cpu, 0x858a, BG1VOFS);
    Rep(cpu, 0x858e, 0x20);
    StzAbs(cpu, 0x8590, BG_SCROLL_X);
    StzAbs(cpu, 0x8593, BG_SCROLL_Y);
    Plp(cpu, 0x8596);
    return Rtl(cpu, 0x8597);
}

/* $80:8598: Set up background 2. A = map size, X = VRAM word address of its tiles, Y = of
 * its tilemap; as Layer1Setup. */
static RecompReturn Layer2Setup(CpuState *cpu) {
    /* The map size goes into the low bits of the tilemap register. */
    Php(cpu, 0x8598);
    Sep(cpu, 0x8599, 0x20);
    AndImm(cpu, 0x859b, 3);
    StaDp(cpu, 0x859d, MAP_SIZE);
    StaAbs(cpu, 0x859f, LAYER_2_MAP_SIZE);
    LdaAbs(cpu, 0x85a2, BG12NBA_SHADOW);
    AndImm(cpu, 0x85a5, 0xf);
    StaAbs(cpu, 0x85a7, BG12NBA_SHADOW);
    /* The tile address, in units of $1000 words, is the high half of the shared register. */
    Rep(cpu, 0x85aa, 0x20);
    Txa(cpu, 0x85ac);
    StaAbs(cpu, 0x85ad, LAYER_2_TILES);
    Sep(cpu, 0x85b0, 0x20);
    Xba(cpu, 0x85b2);
    AndImm(cpu, 0x85b3, 0xf0);
    OraAbs(cpu, 0x85b5, BG12NBA_SHADOW);
    StaAbs(cpu, 0x85b8, BG12NBA_SHADOW);
    StaLong(cpu, 0x85bb, BG12NBA);
    /* The tilemap address, in units of $400 words. */
    Rep(cpu, 0x85bf, 0x20);
    Tya(cpu, 0x85c1);
    StaAbs(cpu, 0x85c2, LAYER_2_MAP);
    Sep(cpu, 0x85c5, 0x20);
    Xba(cpu, 0x85c7);
    AndImm(cpu, 0x85c8, 0xfc);
    OraDp(cpu, 0x85ca, MAP_SIZE);
    StaLong(cpu, 0x85cc, BG2SC);
    /* Scroll to zero, register and shadow. */
    LdaImm(cpu, 0x85d0, 0);
    StaLong(cpu, 0x85d2, BG2HOFS);
    StaLong(cpu, 0x85d6, BG2HOFS);
    StaLong(cpu, 0x85da, BG2VOFS);
    StaLong(cpu, 0x85de, BG2VOFS);
    Rep(cpu, 0x85e2, 0x20);
    StzAbs(cpu, 0x85e4, BG2_SCROLL_X);
    StzAbs(cpu, 0x85e7, BG2_SCROLL_Y);
    Plp(cpu, 0x85ea);
    return Rtl(cpu, 0x85eb);
}

/* $80:85EC: Set up background 3. A = map size, X = VRAM word address of its tiles, Y = of
 * its tilemap; as Layer1Setup. */
RecompReturn Layer3Setup(CpuState *cpu) {
    /* The map size goes into the low bits of the tilemap register. */
    Php(cpu, 0x85ec);
    Sep(cpu, 0x85ed, 0x20);
    AndImm(cpu, 0x85ef, 3);
    StaDp(cpu, 0x85f1, MAP_SIZE);
    StaAbs(cpu, 0x85f3, LAYER_3_MAP_SIZE);
    LdaAbs(cpu, 0x85f6, BG34NBA_SHADOW);
    AndImm(cpu, 0x85f9, 0xf0);
    StaAbs(cpu, 0x85fb, BG34NBA_SHADOW);
    /* The tile address, in units of $1000 words, is the low half of the shared register. */
    Rep(cpu, 0x85fe, 0x20);
    Txa(cpu, 0x8600);
    StaAbs(cpu, 0x8601, LAYER_3_TILES);
    Sep(cpu, 0x8604, 0x20);
    Xba(cpu, 0x8606);
    for (unsigned i = 0; i < 4; ++i)
        LsrA(cpu, (uint16_t)(0x8607 + i));
    OraAbs(cpu, 0x860b, BG34NBA_SHADOW);
    StaAbs(cpu, 0x860e, BG34NBA_SHADOW);
    StaLong(cpu, 0x8611, BG34NBA);
    /* The tilemap address, in units of $400 words. */
    Rep(cpu, 0x8615, 0x20);
    Tya(cpu, 0x8617);
    StaAbs(cpu, 0x8618, LAYER_3_MAP);
    Sep(cpu, 0x861b, 0x20);
    Xba(cpu, 0x861d);
    AndImm(cpu, 0x861e, 0xfc);
    OraDp(cpu, 0x8620, MAP_SIZE);
    StaLong(cpu, 0x8622, BG3SC);
    /* Scroll to zero, register and shadow. */
    LdaImm(cpu, 0x8626, 0);
    StaLong(cpu, 0x8628, BG3HOFS);
    StaLong(cpu, 0x862c, BG3HOFS);
    StaLong(cpu, 0x8630, BG3VOFS);
    StaLong(cpu, 0x8634, BG3VOFS);
    Rep(cpu, 0x8638, 0x20);
    StzAbs(cpu, 0x863a, BG3_SCROLL_X);
    StzAbs(cpu, 0x863d, BG3_SCROLL_Y);
    Plp(cpu, 0x8640);
    return Rtl(cpu, 0x8641);
}

/* $80:8642: Set up background 4. A = map size, X = VRAM word address of its tiles, Y = of
 * its tilemap; as Layer1Setup. */
static RecompReturn Layer4Setup(CpuState *cpu) {
    /* The map size goes into the low bits of the tilemap register. */
    Php(cpu, 0x8642);
    Sep(cpu, 0x8643, 0x20);
    AndImm(cpu, 0x8645, 3);
    StaDp(cpu, 0x8647, MAP_SIZE);
    StaAbs(cpu, 0x8649, LAYER_4_MAP_SIZE);
    LdaAbs(cpu, 0x864c, BG34NBA_SHADOW);
    AndImm(cpu, 0x864f, 0xf);
    StaAbs(cpu, 0x8651, BG34NBA_SHADOW);
    /* The tile address, in units of $1000 words, is the high half of the shared register. */
    Rep(cpu, 0x8654, 0x20);
    Txa(cpu, 0x8656);
    StaAbs(cpu, 0x8657, LAYER_4_TILES);
    Sep(cpu, 0x865a, 0x20);
    Xba(cpu, 0x865c);
    AndImm(cpu, 0x865d, 0xf0);
    OraAbs(cpu, 0x865f, BG34NBA_SHADOW);
    StaAbs(cpu, 0x8662, BG34NBA_SHADOW);
    StaLong(cpu, 0x8665, BG34NBA);
    /* The tilemap address, in units of $400 words. */
    Rep(cpu, 0x8669, 0x20);
    Tya(cpu, 0x866b);
    StaAbs(cpu, 0x866c, LAYER_4_MAP);
    Sep(cpu, 0x866f, 0x20);
    Xba(cpu, 0x8671);
    AndImm(cpu, 0x8672, 0xfc);
    OraDp(cpu, 0x8674, MAP_SIZE);
    StaLong(cpu, 0x8676, BG4SC);
    /* Scroll to zero, register and shadow. */
    LdaImm(cpu, 0x867a, 0);
    StaLong(cpu, 0x867c, BG4HOFS);
    StaLong(cpu, 0x8680, BG4HOFS);
    StaLong(cpu, 0x8684, BG4VOFS);
    StaLong(cpu, 0x8688, BG4VOFS);
    Rep(cpu, 0x868c, 0x20);
    StzAbs(cpu, 0x868e, BG4_SCROLL_X);
    StzAbs(cpu, 0x8691, BG4_SCROLL_Y);
    Plp(cpu, 0x8694);
    return Rtl(cpu, 0x8695);
}

/* $80:8860: Empty the sprite queue and finish the sprite table, so that the next frame shows
 * no sprites. */
RecompReturn SpritesClear(CpuState *cpu) {
    Rep(cpu, 0x8860, 0x20);
    GUEST_CALL(JslGuest(cpu, 0x8862, AT(KdcSpriteQueueReset)));
    return KdcHleOamFinish(cpu);
}

/* $80:8EAC: Write two groups of three check words to the start and the end of the 128 KB of
 * work RAM. The first-boot logo does this; ResetHandler compares them to tell a soft reset
 * from power-on. */
RecompReturn WarmBootMarkWrite(CpuState *cpu) {
    LdxImm(cpu, 0x8eac, 4);
    do {
        LdaLongX(cpu, 0x8eaf, WARM_BOOT_MARK_LOW);
        StaAbsX(cpu, 0x8eb3, WORK_RAM_START);
        Dex(cpu, 0x8eb6);
        Dex(cpu, 0x8eb7);
    } while (Bpl(cpu, 0x8eb8));
    LdxImm(cpu, 0x8eba, 4);
    do {
        LdaLongX(cpu, 0x8ebd, WARM_BOOT_MARK_HIGH);
        StaLongX(cpu, 0x8ec1, WORK_RAM_LAST_WORDS);
        Dex(cpu, 0x8ec5);
        Dex(cpu, 0x8ec6);
    } while (Bpl(cpu, 0x8ec7));
    return Rtl(cpu, 0x8ec9);
}

/* $80:8EDD: A, low byte = count less 1; high byte = first number. Fill the table
 * RANDOM_ORDER with that many numbers in random order, by hashing with the hardware
 * multiplier. Clears the table first; a cell that is 0 is free. No caller was found, and
 * RandomOrderPlace has a fault. */
static RecompReturn RandomOrderMake(CpuState *cpu) {
    GUEST_RESUMABLE {
    StaDp(cpu, 0x8edd, ORDER_COUNT);
    AndImm(cpu, 0x8edf, 0xff);
    StaLong(cpu, 0x8ee2, WRMPYA);
    /* Clear the table: the first byte is 0, and the move copies it on. */
    StzAbs(cpu, 0x8ee6, RANDOM_ORDER);
    LdaImm(cpu, 0x8ee9, 0xfe);
    LdxImm(cpu, 0x8eec, RANDOM_ORDER);
    LdyImm(cpu, 0x8eef, RANDOM_ORDER + 1);
    Mvn(cpu, 0x8ef2, 0x7e, 0x7e);
    Sep(cpu, 0x8ef5, 0x30);
    LdaDp(cpu, 0x8ef7, ORDER_COUNT);
    if (!Beq(cpu, 0x8ef9)) {
        StzDp(cpu, 0x8efb, ORDER_ENTRY);
        /* A full table of 256 needs no multiplication. */
        LdaDp(cpu, 0x8efd, ORDER_COUNT);
        CmpImm(cpu, 0x8eff, 0xff);
        if (!Beq(cpu, 0x8f01)) {
            IncDp(cpu, 0x8f03, ORDER_COUNT);
            do {
                /* A random cell below the count. */
                GUEST_CALL(JslGuest(cpu, 0x8f05, AT(KdcHleRandom)));
                StaLong(cpu, 0x8f09, WRMPYB);
                Nop(cpu, 0x8f0d);
                Nop(cpu, 0x8f0e);
                Nop(cpu, 0x8f0f);
                LdaLong(cpu, 0x8f10, RDMPYL + 1);
                JSR_AWAY(0x8f14, AT(RandomOrderPlace));
                IncDp(cpu, 0x8f17, ORDER_ENTRY);
                LdaDp(cpu, 0x8f19, ORDER_ENTRY);
                CmpDp(cpu, 0x8f1b, ORDER_COUNT);
            } while (Bcc(cpu, 0x8f1d));
            Bra(cpu, 0x8f1f);
        } else {
            do {
                GUEST_CALL(JslGuest(cpu, 0x8f21, AT(KdcHleRandom)));
                JSR_AWAY(0x8f25, AT(RandomOrderPlace));
                IncDp(cpu, 0x8f28, ORDER_ENTRY);
            } while (Bne(cpu, 0x8f2a));
        }
    }
    Rep(cpu, 0x8f2c, 0x30);
    return Rtl(cpu, 0x8f2e);
    }
}

/* $80:8F2F: A = cell to start at, ORDER_ENTRY, ORDER_FIRST_NUMBER. Store their
 * sum in the next free cell. It should go on at cell 0 behind the last one, but the
 * instruction for that was assembled for 16-bit X and runs with 8-bit X, so the game would
 * meet a BRK there. */
static RecompReturn RandomOrderPlace(CpuState *cpu) {
    Tax(cpu, 0x8f2f);
    for (;;) {
        LdaAbsX(cpu, 0x8f30, RANDOM_ORDER);
        if (Beq(cpu, 0x8f33)) goto cell_free;
        Inx(cpu, 0x8f35);
        if (!Beq(cpu, 0x8f36)) {
            CpxDp(cpu, 0x8f38, ORDER_COUNT);
            if (!Bcc(cpu, 0x8f3a)) break;
        }
    }
    LdxImm(cpu, 0x8f3c, 0);
    return GuestResumeOriginal(cpu, 0x8f3e);   /* BRK */
cell_free:
    LdaDp(cpu, 0x8f41, ORDER_ENTRY);
    Clc(cpu, 0x8f43);
    AdcDp(cpu, 0x8f44, ORDER_FIRST_NUMBER);
    StaAbsX(cpu, 0x8f46, RANDOM_ORDER);
    return Rts(cpu, 0x8f49);
}

/* $80:8F4A: One frame without tasks: finish the sprites, wait for the NMI and empty the
 * sprite queue. Keeps the flags. No caller was found. */
static RecompReturn SpriteFrameStep(CpuState *cpu) {
    GUEST_RESUMABLE {
    Php(cpu, 0x8f4a);
    Rep(cpu, 0x8f4b, 0x30);
    GUEST_CALL(JslGuest(cpu, 0x8f4d, AT(KdcHleOamFinish)));
    JSL_AWAY(0x8f51, AT(KdcHleFrameWaitLong));
    GUEST_CALL(JslGuest(cpu, 0x8f55, AT(KdcSpriteQueueReset)));
    Plp(cpu, 0x8f59);
    return Rtl(cpu, 0x8f5a);
    }
}

/* $80:8F5E: The rest of the menu frame step at $80:8F5B, which has pushed the flags: run the
 * tasks and scripts, finish the sprites, wait for the NMI, and clear the sprite queue and
 * the flags of the frame. */
static RecompReturn MenuFrameStepBody(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslGuest(cpu, 0x8f5e, AT(KdcHleTaskRunFrame)));
    GUEST_CALL(JslGuest(cpu, 0x8f62, AT(KdcHleScriptRun)));
    GUEST_CALL(JslGuest(cpu, 0x8f66, AT(KdcHleOamFinish)));
    JSL_AWAY(0x8f6a, AT(KdcHleFrameWaitLong));
    GUEST_CALL(JslGuest(cpu, 0x8f6e, AT(KdcSpriteQueueReset)));
    GUEST_CALL(JslBody(cpu, 0x8f72, FrameFlagsClear));
    Plp(cpu, 0x8f76);
    return Rtl(cpu, 0x8f77);
    }
}

/* $80:8F78: One frame of a course: commit the camera, scroll the tilemap, run the tasks,
 * scripts and actors, finish the sprites and wait for the NMI. In a lesson, also advance its
 * text. Keeps the register widths, not the registers. */
static RecompReturn WaitForFrame(CpuState *cpu) {
    GUEST_RESUMABLE {
    Php(cpu, 0x8f78);
    Rep(cpu, 0x8f79, 0x30);
    GUEST_CALL(JslGuest(cpu, 0x8f7b, AT(KdcHleCameraCommit)));
    GUEST_CALL(JslGuest(cpu, 0x8f7f, AT(KdcHleTilemapScroll)));
    GUEST_CALL(JslGuest(cpu, 0x8f83, AT(KdcHleTaskRunFrame)));
    GUEST_CALL(JslGuest(cpu, 0x8f87, AT(KdcHleScriptRun)));
    JSL_AWAY(0x8f8b, AT(ActorsRun));
    GUEST_CALL(JslGuest(cpu, 0x8f8f, AT(KdcHleOamFinish)));
    JSL_AWAY(0x8f93, AT(KdcHleFrameWaitLong));
    LdaAbs(cpu, 0x8f97, LESSON);
    if (!Beq(cpu, 0x8f9a)) {
        JSL_AWAY(0x8f9c, AT(LessonText));
    }
    GUEST_CALL(JslGuest(cpu, 0x8fa0, AT(KdcSpriteQueueReset)));
    GUEST_CALL(JslBody(cpu, 0x8fa4, FrameFlagsClear));
    Plp(cpu, 0x8fa8);
    return Rtl(cpu, 0x8fa9);
    }
}

/* $80:8FAA: A = number of frames, at least 1. Run that many frames of a menu. */
static RecompReturn MenuWaitFrames(CpuState *cpu) {
    GUEST_RESUMABLE {
    Rep(cpu, 0x8faa, 0x30);
    do {
        Pha(cpu, 0x8fac);
        JSL_AWAY(0x8fad, AT(KdcFlowFrameStep));
        Pla(cpu, 0x8fb1);
        DecA(cpu, 0x8fb2);
    } while (Bne(cpu, 0x8fb3));
    return Rtl(cpu, 0x8fb5);
    }
}

/* $80:8FB6: A = number of frames, at least 1. Run that many frames of a course. */
static RecompReturn WaitFrames(CpuState *cpu) {
    GUEST_RESUMABLE {
    Rep(cpu, 0x8fb6, 0x30);
    do {
        Pha(cpu, 0x8fb8);
        JSL_AWAY(0x8fb9, AT(WaitForFrame));
        Pla(cpu, 0x8fbd);
        DecA(cpu, 0x8fbe);
    } while (Bne(cpu, 0x8fbf));
    return Rtl(cpu, 0x8fc1);
    }
}

/* $80:8FC2: Fade in one step per frame, and run frames of a menu until the screen has full
 * brightness. */
static RecompReturn ScreenFadeIn(CpuState *cpu) {
    SetAbs(cpu, 0x8fc2, FADE_REQUEST, FADE_IN);
    return ScreenFadeInWait(cpu);
}

/* $80:8FC8: Run frames of a menu until the screen has full brightness. The fade must have
 * been requested before. */
static RecompReturn ScreenFadeInWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        JSL_AWAY(0x8fc8, AT(KdcFlowFrameStep));
        LdaAbs(cpu, 0x8fcc, BRIGHTNESS);
        AndImm(cpu, 0x8fcf, 0xff);
        CmpImm(cpu, 0x8fd2, FULL_BRIGHTNESS);
    } while (Bne(cpu, 0x8fd5));
    return Rtl(cpu, 0x8fd7);
    }
}

/* $80:8FD8: Fade out one step per frame, and run frames of a menu until the screen is blank. */
static RecompReturn ScreenFadeOut(CpuState *cpu) {
    SetAbs(cpu, 0x8fd8, FADE_REQUEST, FADE_OUT);
    return ScreenFadeOutWait(cpu);
}

/* $80:8FDE: Run frames of a menu until the screen is blank. The fade must have been
 * requested before. */
static RecompReturn ScreenFadeOutWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        JSL_AWAY(0x8fde, AT(KdcFlowFrameStep));
        LdaAbs(cpu, 0x8fe2, DISPLAY_SHADOW);
    } while (Bpl(cpu, 0x8fe5));
    return Rtl(cpu, 0x8fe7);
    }
}

/* $80:8FE8: Fade in one step per frame, and run frames of a course until the screen has full
 * brightness. No caller was found. */
static RecompReturn CourseFadeIn(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbs(cpu, 0x8fe8, FADE_REQUEST, FADE_IN);
    do {
        JSL_AWAY(0x8fee, AT(WaitForFrame));
        LdaAbs(cpu, 0x8ff2, BRIGHTNESS);
        AndImm(cpu, 0x8ff5, 0xff);
        CmpImm(cpu, 0x8ff8, FULL_BRIGHTNESS);
    } while (Bne(cpu, 0x8ffb));
    return Rtl(cpu, 0x8ffd);
    }
}

/* $80:8FFE: Fade out one step per frame, and run frames of a course until the screen is
 * blank. */
static RecompReturn CourseFadeOut(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbs(cpu, 0x8ffe, FADE_REQUEST, FADE_OUT);
    do {
        JSL_AWAY(0x9004, AT(WaitForFrame));
        LdaAbs(cpu, 0x9008, DISPLAY_SHADOW);
    } while (Bpl(cpu, 0x900b));
    return Rtl(cpu, 0x900d);
    }
}

/* $80:900E: Returns A = 0 when the fade that was requested is at its end, 1 while it is
 * going on. A rising fade ends at full brightness, a falling one when the screen is blank.
 * No caller was found. */
static RecompReturn FadeInProgress(CpuState *cpu) {
    LdxImm(cpu, 0x900e, 1);
    Sep(cpu, 0x9011, 0x20);
    LdaAbs(cpu, 0x9013, FADE_STEP);
    if (!Bmi(cpu, 0x9016)) {
        LdaAbs(cpu, 0x9018, BRIGHTNESS);
        CmpImm(cpu, 0x901b, FULL_BRIGHTNESS);
        if (!Bne(cpu, 0x901d)) {
            Dex(cpu, 0x901f);
            Bra(cpu, 0x9020);
        }
    } else {
        LdaAbs(cpu, 0x9022, BRIGHTNESS);
        if (!Bpl(cpu, 0x9025)) Dex(cpu, 0x9027);
    }
    Rep(cpu, 0x9028, 0x20);
    Txa(cpu, 0x902a);
    return Rtl(cpu, 0x902b);
}

/* $80:902C: Turn the display off at once: forced blank in the register and in BRIGHTNESS. */
RecompReturn ScreenBlank(CpuState *cpu) {
    Sep(cpu, 0x902c, 0x20);
    LdaImm(cpu, 0x902e, FORCED_BLANK);
    StaAbs(cpu, 0x9030, BRIGHTNESS);
    StaLong(cpu, 0x9033, INIDISP);
    Rep(cpu, 0x9037, 0x20);
    return Rtl(cpu, 0x9039);
}

/* $80:903A: A = address of a layout record in the caller's bank. Bytes: screen mode, sprite
 * size and tile address; then for each of the four backgrounds a word with the tilemap's
 * address and a word with the tiles' address, which has the map size in its low bits. */
RecompReturn DisplayLayoutApply(CpuState *cpu) {
    /* The data bank becomes the caller's, from the return address. */
    Tay(cpu, 0x903a);
    Plx(cpu, 0x903b);
    Sep(cpu, 0x903c, 0x20);
    Pla(cpu, 0x903e);
    Pha(cpu, 0x903f);
    Phx(cpu, 0x9040);
    Phb(cpu, 0x9041);
    Pha(cpu, 0x9042);
    Plb(cpu, 0x9043);
    Tyx(cpu, 0x9044);
    /* Screen mode and sprite size. */
    LdaAbsX(cpu, 0x9045, LAYOUT_MODE);
    StaAbs(cpu, 0x9048, BGMODE_SHADOW);
    StaLong(cpu, 0x904b, BGMODE);
    LdaAbsX(cpu, 0x904f, LAYOUT_SPRITES);
    StaAbs(cpu, 0x9052, OBSEL_SHADOW);
    StaLong(cpu, 0x9055, OBSEL);
    Rep(cpu, 0x9059, 0x20);
    /* Background 1: tilemap address in Y, tile address and map size in A and X. */
    Phx(cpu, 0x905b);
    LdyAbsX(cpu, 0x905c, LAYOUT_1_MAP);
    LdaAbsX(cpu, 0x905f, LAYOUT_1_TILES);
    Tax(cpu, 0x9062);
    GUEST_CALL(JslBody(cpu, 0x9063, Layer1Setup));
    Plx(cpu, 0x9067);
    /* Background 2. */
    Phx(cpu, 0x9068);
    LdyAbsX(cpu, 0x9069, LAYOUT_2_MAP);
    LdaAbsX(cpu, 0x906c, LAYOUT_2_TILES);
    Tax(cpu, 0x906f);
    GUEST_CALL(JslBody(cpu, 0x9070, Layer2Setup));
    Plx(cpu, 0x9074);
    /* Background 3. */
    Phx(cpu, 0x9075);
    LdyAbsX(cpu, 0x9076, LAYOUT_3_MAP);
    LdaAbsX(cpu, 0x9079, LAYOUT_3_TILES);
    Tax(cpu, 0x907c);
    GUEST_CALL(JslBody(cpu, 0x907d, Layer3Setup));
    Plx(cpu, 0x9081);
    /* Background 4. */
    Phx(cpu, 0x9082);
    LdyAbsX(cpu, 0x9083, LAYOUT_4_MAP);
    LdaAbsX(cpu, 0x9086, LAYOUT_4_TILES);
    Tax(cpu, 0x9089);
    GUEST_CALL(JslBody(cpu, 0x908a, Layer4Setup));
    Plx(cpu, 0x908e);
    Plb(cpu, 0x908f);
    return Rtl(cpu, 0x9090);
}

/* $80:90E7: A = address of a list in the caller's bank. Each entry has three words: number
 * of bytes, source in bank $98, first color in the palette. The word $00FF ends the list. */
RecompReturn CopyCoursePalette(CpuState *cpu) {
    enum { LIST_WORD = 0 /* at Y */, BYTES = 0xb6, NEXT_WORD = 0xba };
    /* The data bank becomes the caller's, from the return address. */
    Tay(cpu, 0x90e7);
    Plx(cpu, 0x90e8);
    Sep(cpu, 0x90e9, 0x20);
    Pla(cpu, 0x90eb);
    Pha(cpu, 0x90ec);
    Phx(cpu, 0x90ed);
    Phb(cpu, 0x90ee);
    Pha(cpu, 0x90ef);
    Plb(cpu, 0x90f0);
    Rep(cpu, 0x90f1, 0x20);
    for (;;) {
        LdaAbsY(cpu, 0x90f3, LIST_WORD);
        CmpImm(cpu, 0x90f6, PALETTE_LIST_END);
        if (Beq(cpu, 0x90f9)) break;
        /* Number of bytes, source, and place in the palette. */
        StaDp(cpu, 0x90fb, BYTES);
        Iny(cpu, 0x90fd);
        Iny(cpu, 0x90fe);
        LdaAbsY(cpu, 0x90ff, LIST_WORD);
        Tax(cpu, 0x9102);
        Iny(cpu, 0x9103);
        Iny(cpu, 0x9104);
        LdaAbsY(cpu, 0x9105, LIST_WORD);
        Iny(cpu, 0x9108);
        Iny(cpu, 0x9109);
        StyDp(cpu, 0x910a, NEXT_WORD);
        /* Copy, and mark the palette for upload. */
        Tay(cpu, 0x910c);
        Phb(cpu, 0x910d);
        Pea(cpu, 0x910e, 0x7e7e);
        Plb(cpu, 0x9111);
        Plb(cpu, 0x9112);
        LdaDp(cpu, 0x9113, BYTES);
        GUEST_CALL(JslGuest(cpu, 0x9115, AT(KdcHlePaletteCopy)));
        Plb(cpu, 0x9119);
        LdyDp(cpu, 0x911a, NEXT_WORD);
        Bra(cpu, 0x911c);
    }
    Plb(cpu, 0x911e);
    return Rtl(cpu, 0x911f);
}

const KdcRoutine kdc_screen_services_routines[] = {
    { 0x808542, 3, 0, Layer1Setup, NULL },
    { 0x808598, 3, 0, Layer2Setup, NULL },
    { 0x8085ec, 3, 0, Layer3Setup, NULL },
    { 0x808642, 3, 0, Layer4Setup, NULL },
    { 0x808860, 3, 0, SpritesClear, NULL },
    { 0x808eac, 3, 0, WarmBootMarkWrite, NULL },
    { 0x808edd, 3, 0, RandomOrderMake, RESUMES(WITH_STATUS(0x8f17, 0x30),
        WITH_STATUS(0x8f28, 0x30)) },
    { 0x808f2f, 2, 0x30, RandomOrderPlace, NULL },
    { 0x808f4a, 3, 0, SpriteFrameStep, RESUMES(0x8f55) },
    { 0x808f5e, 3, 0, MenuFrameStepBody, RESUMES(0x8f6e) },
    { 0x808f78, 3, 0, WaitForFrame, RESUMES(0x8f8f, 0x8f97, 0x8fa0) },
    { 0x808faa, 3, 0, MenuWaitFrames, RESUMES(0x8fb1) },
    { 0x808fb6, 3, 0, WaitFrames, RESUMES(0x8fbd) },
    { 0x808fc2, 3, 0, ScreenFadeIn, NULL },
    { 0x808fc8, 3, 0, ScreenFadeInWait, RESUMES(0x8fcc) },
    { 0x808fd8, 3, 0, ScreenFadeOut, NULL },
    { 0x808fde, 3, 0, ScreenFadeOutWait, RESUMES(0x8fe2) },
    { 0x808fe8, 3, 0, CourseFadeIn, RESUMES(0x8ff2) },
    { 0x808ffe, 3, 0, CourseFadeOut, RESUMES(0x9008) },
    { 0x80900e, 3, 0, FadeInProgress, NULL },
    { 0x80902c, 3, 0, ScreenBlank, NULL },
    { 0x80903a, 3, 0, DisplayLayoutApply, NULL },
    { 0x8090e7, 3, 0, CopyCoursePalette, NULL },
};
const unsigned kdc_screen_services_routine_count =
    sizeof(kdc_screen_services_routines) / sizeof(kdc_screen_services_routines[0]);
