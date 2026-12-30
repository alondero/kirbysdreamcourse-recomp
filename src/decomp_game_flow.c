/* The game from reset to the course results: $80:800B, the NMI at $80:81A1, and the main
 * program $80:F102-$80:F92F.
 *
 * Everything runs as one long program without a main loop of states. Long jumps back to
 * three saved contexts leave it: $16D9 for a soft reset, $16CF for the title screen, and
 * $16E3 for the course selection. Between the title and a hole the program goes through the
 * file screen, the course map, the order and handicap of two players, and the intro of the
 * course.
 *
 * HoleRun is the loop of a hole: a turn, a shot, and what came of it, with separate halves
 * for one and two players. When a ball is in the cup, HoleFinished counts the result, saves
 * it, and goes on to the next hole or to the ceremony after the eighth. The small gaps
 * between these routines ($80:F0FF, $80:F120, $80:F141, $80:F15D, $80:F1DF, $80:F256,
 * $80:F266 and $80:F48C) are in src/decomp_course_flow.c.
 *
 * The NMI does the uploads only when the main program has finished its frame.
 *
 * docs/hole-flow.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"
#include "flow_points.h"

enum {
    /* Memory and tables. */
    WARM_BOOT_MARK_LOW = 0x00, WARM_BOOT_MARK_MIDDLE = 0x02, WARM_BOOT_MARK_THIRD = 0x04,
    COLD_START = 0x06, NMI_KEEPS_CALLBACK = 0x08, HDMA_ENABLE = 0x16, BUFFER_HEAD = 0x28,
    BUFFER_TAIL = 0x2a, FRAME_NOT_DONE = 0x4b, FRAME_FLAG = 0x4d, FRAME_COUNT = 0x4e,
    REPEAT_DELAY = 0x75, REPEAT_PERIOD = 0x77,
    RANDOM_STATE = 0x79, RANDOM_SEED = 0x7b, DISPLAY_SHADOW = 0x7d,
    FADE_STEP = 0x80, FADE_TIMER = 0x81,
    BG12NBA_SHADOW = 0x84, LAYOUT_BANK = 0x9e, DIRECT_LAYOUT_BANK = 0x41, PALETTE_DIRTY = 0xa0,
    SRAM_SMALL = 0x701ff0, SRAM_LARGE = 0x703ff0,
    DEMO_SIGN_OFF = 0xedef,                 /* nothing that was found writes it */
    LAST_WORDS = 0x7efffa,                  /* three words of the check for a cold start */
    WARM_BOOT_SUM = 0x808eca, SOLO_REWARD_ENERGY = 0x80dd5a, WINNER_REWARD_ENERGY = 0x80dd5b,
    SAVED_MEMBER_PICTURES = 0x81cfaa,

    /* Direct page. */
    PICTURE_SOURCE = 0x20, PICTURE_SOURCE_BANK = 0x22, PICTURE_TARGET = 0x24,
    PICTURE_TARGET_BANK = 0x26,

    /* Values. */
    NEW_LIVES = 2, SECOND_SHOT = 2, GRAPHICS_ARROW = 3, TASK_DEMO_PAD = 6, REPEAT_FRAMES = 8,
    TASK_LESSON_SCRIPT = 8, FINAL_BATTLE_PLACE = 8, FILL_STEPS = 8, POSE_WAITING = 9,
    SOUND_LIFE_SPENT = 0xb, FACE_HOLE_WON = 0xc, TASK_NO_ENERGY_MARK = 0x13,
    GRAPHICS_DEMO_SIGN = 0x14, GRAPHICS_KIRBY_APPEARS = 0x15, TASK_KIRBY_APPEARS = 0x40,
    SOUND_ENERGY_GONE = 0x54, LIVES_END = 0x64, TASK_ONE_UP_SIGN = 0x67, SRAM_BANK = 0x70,
    SOUND_KIRBY_APPEARS = 0x77, SONG_FELL = 0x7e, NMI_AND_PADS_ON = 0x81, SONG_STARS_COUNT = 0x97,
    CONTEXT_COURSE = 0x16cf, CONTEXT_MAP_SELECT = 0x16e3, UPLOAD_BUFFER_ONE = 0x2000,
    UPLOAD_BUFFER_TWO = 0x2400, BUILT_IN_PICTURE_DEMO = 0xe796,
    BUILT_IN_PICTURE_PRACTICE = 0xe7f6, PICTURE_ADDRESS = 0xeabb, LOFT_NOT_CHOSEN = 0xffff,
};

static RecompReturn GameInitialize(CpuState *cpu);
static RecompReturn DemoHoleStart(CpuState *cpu);
static RecompReturn GameStart(CpuState *cpu);
static RecompReturn CourseChooseAndStart(CpuState *cpu);
static RecompReturn HoleRun(CpuState *cpu);
static RecompReturn CupBallOrder(CpuState *cpu);
static RecompReturn FallenBallRestore(CpuState *cpu);
static RecompReturn MemberPictureLoad(CpuState *cpu);
static RecompReturn TurnSwap(CpuState *cpu);
static RecompReturn MatchWinnerCount(CpuState *cpu);
static RecompReturn EnergyFill(CpuState *cpu);
static RecompReturn NoEnergyMarkUpdate(CpuState *cpu);

/* $80:800B: Clear memory and registers, test the size of the save memory and the region of
 * the console (a failure ends in one of two warning screens), find out whether this is a
 * cold start, and show the first logo. Goes on at $80:F0FF. */
static RecompReturn ResetHandler(CpuState *cpu) {
    enum { REST_OF_BANK = 0xdff8 /* bytes from $2008 on */ };
    GUEST_RESUMABLE {
    /* Clear the first 8 KB of memory; the stack and the direct page go to the top of it. */
    LdaImm(cpu, 0x800b, 0x1ff8);
    Mvn(cpu, 0x800e, 0x00, 0x00);
    Txs(cpu, 0x8011);
    LdaImm(cpu, 0x8012, 0x1e00);
    Tcd(cpu, 0x8015);
    Sep(cpu, 0x8016, 0x20);
    /* Screen off, no interrupts, and every picture register at zero. */
    LdaImm(cpu, 0x8018, 0x80);
    StaAbs(cpu, 0x801a, INIDISP);
    StaAbs(cpu, 0x801d, BRIGHTNESS);
    StzAbs(cpu, 0x8020, FADE_STEP);
    LdaImm(cpu, 0x8023, 1);
    StaAbs(cpu, 0x8025, FADE_TIMER);
    StzAbs(cpu, 0x8028, OBSEL);
    StzAbs(cpu, 0x802b, OAMADDL);
    StzAbs(cpu, 0x802e, OAMADDH);
    for (unsigned i = 0; i < 9; ++i)
        StzAbs(cpu, (uint16_t)(0x8031 + 3 * i), (uint16_t)(BGMODE + i));
    for (unsigned i = 0; i < 7; ++i) {
        StzAbs(cpu, (uint16_t)(0x804c + 6 * i), (uint16_t)(BG1HOFS + i));
        StzAbs(cpu, (uint16_t)(0x804f + 6 * i), (uint16_t)(BG1VOFS + i));
    }
    StzAbs(cpu, 0x8076, BG4VOFS);
    LdaImm(cpu, 0x8079, 0x80);
    StaAbs(cpu, 0x807b, VMAIN);
    StzAbs(cpu, 0x807e, VMADDL);
    StzAbs(cpu, 0x8081, VMADDH);
    StzAbs(cpu, 0x8084, M7SEL);
    StzAbs(cpu, 0x8087, M7A);
    LdaImm(cpu, 0x808a, 1);
    StaAbs(cpu, 0x808c, M7A);
    StzAbs(cpu, 0x808f, M7B);
    StzAbs(cpu, 0x8092, M7B);
    StzAbs(cpu, 0x8095, M7C);
    StzAbs(cpu, 0x8098, M7C);
    StzAbs(cpu, 0x809b, M7D);
    LdaImm(cpu, 0x809e, 1);
    StaAbs(cpu, 0x80a0, M7D);
    StzAbs(cpu, 0x80a3, M7X);
    StzAbs(cpu, 0x80a6, M7X);
    StzAbs(cpu, 0x80a9, M7Y);
    StzAbs(cpu, 0x80ac, M7Y);
    StzAbs(cpu, 0x80af, CGADD);
    for (unsigned i = 0; i < 9; ++i)
        StzAbs(cpu, (uint16_t)(0x80b2 + 3 * i), (uint16_t)(W12SEL + i));
    /* All layers on the main screen, none on the other. */
    LdaImm(cpu, 0x80cd, 0x1f);
    StaAbs(cpu, 0x80cf, TM);
    for (unsigned i = 0; i < 5; ++i)
        StzAbs(cpu, (uint16_t)(0x80d2 + 3 * i), (uint16_t)(TS + i));
    LdaImm(cpu, 0x80e1, 0xe0);
    StaAbs(cpu, 0x80e3, COLDATA);
    StzAbs(cpu, 0x80e6, SETINI);
    LdaImm(cpu, 0x80e9, 0xff);
    StaAbs(cpu, 0x80eb, WRMPYA);
    for (unsigned i = 0; i < 11; ++i)
        StzAbs(cpu, (uint16_t)(0x80ee + 3 * i), (uint16_t)(WRMPYA + i));
    LdaImm(cpu, 0x810f, 1);
    StaAbs(cpu, 0x8111, MEMSEL);
    StzAbs(cpu, 0x8114, HDMA_ENABLE);
    /* Write to two addresses that are the same memory in a cartridge with 8 KB. A larger
     * memory means a copy device: show the warning. */
    LdaImm(cpu, 0x8117, 0x70);
    StaLong(cpu, 0x8119, SRAM_SMALL);
    IncA(cpu, 0x811d);
    StaLong(cpu, 0x811e, SRAM_LARGE);
    CmpLong(cpu, 0x8122, SRAM_SMALL);
    if (!Beq(cpu, 0x8126)) {
        Rep(cpu, 0x8128, 0x20);
        Tax(cpu, 0x812a);
        Tsc(cpu, 0x812b);
        SbcImm(cpu, 0x812c, 0x400);
        Tcd(cpu, 0x812f);
        Txs(cpu, 0x8130);
        return JmlTo(cpu, 0x8131, AT(CopyWarningScreen));
    }
    /* A PAL console gets the other warning. */
    LdaLong(cpu, 0x8135, STAT78);
    AndImm(cpu, 0x8139, 0x10);
    if (!Beq(cpu, 0x813b)) {
        Rep(cpu, 0x813d, 0x20);
        Tax(cpu, 0x813f);
        Tsc(cpu, 0x8140);
        SbcImm(cpu, 0x8141, 0x400);
        Tcd(cpu, 0x8144);
        Txs(cpu, 0x8145);
        return JmlTo(cpu, 0x8146, AT(RegionErrorShow));
    }
    Rep(cpu, 0x814a, 0x20);
    /* Clear the rest of memory bank $7E. */
    Rep(cpu, 0x814c, 0x30);
    LdaImm(cpu, 0x814e, REST_OF_BANK - 1);
    Mvn(cpu, 0x8151, 0x7e, 0x7e);
    /* The upload lists start empty. */
    SetAbs(cpu, 0x8154, BUFFER_HEAD, UPLOAD_BUFFER_ONE);
    StaAbs(cpu, 0x815a, BUFFER_TAIL);
    SetAbs(cpu, 0x815d, SPRITES_HELD, 0xffff);
    StzAbs(cpu, 0x8163, FRAME_NOT_DONE);
    StzAbs(cpu, 0x8166, NMI_KEEPS_CALLBACK);
    StzAbs(cpu, 0x8169, 0x0c);
    SetAbs(cpu, 0x816c, LAYOUT_BANK, 0x89);
    StaAbs(cpu, 0x8172, DIRECT_LAYOUT_BANK);
    /* The logo leaves check words in memory. If their sum is right, the console was only
     * reset. */
    StzAbs(cpu, 0x8175, COLD_START);
    LdaImm(cpu, 0x8178, 0);
    AddAbs(cpu, 0x817b, WARM_BOOT_MARK_LOW);
    AdcAbs(cpu, 0x817f, WARM_BOOT_MARK_MIDDLE);
    AdcAbs(cpu, 0x8182, WARM_BOOT_MARK_THIRD);
    AdcLong(cpu, 0x8185, LAST_WORDS);
    AdcLong(cpu, 0x8189, LAST_WORDS + 2);
    AdcLong(cpu, 0x818d, LAST_WORDS + 4);
    CmpLong(cpu, 0x8191, WARM_BOOT_SUM);
    if (!Beq(cpu, 0x8195)) IncAbs(cpu, 0x8197, COLD_START);
    /* The game starts: no soft reset yet, then turn on the NMI and the automatic pad
     * reading. */
    JmpLong(cpu, 0x819a, BANK_OF(ResetHandler));
    StzAbs(cpu, 0xf0e2, RESET_ALLOWED);
    GUEST_CALL(JslBody(cpu, 0xf0e5, GameInitialize));
    Sep(cpu, 0xf0e9, 0x20);
    Pha(cpu, 0xf0eb);
    LdaAbs(cpu, 0xf0ec, DISPLAY_SHADOW);
    OraImm(cpu, 0xf0ef, NMI_AND_PADS_ON);
    StaAbs(cpu, 0xf0f1, DISPLAY_SHADOW);
    StaLong(cpu, 0xf0f4, NMITIMEN);
    Pla(cpu, 0xf0f8);
    Rep(cpu, 0xf0f9, 0x20);
    /* The first logo. */
    JSL_AWAY(0xf0fb, AT(StartupScreen));
    return JumpAway(cpu, AT(KdcFlowBootReady));
    }
}

/* $80:81A1: Once per frame: upload sprites, colors, tiles and scroll of the finished frame,
 * advance the fade, read the pads, and count the times of the sound channels. When the main
 * program is late, only the sound goes on, with the callback and the pads if
 * NMI_KEEPS_CALLBACK is set. */
static RecompReturn NmiHandler(CpuState *cpu) {
    enum { RETURN_FROM_INTERRUPT = 0x8215 };
    /* Save everything. Bank and direct page 0 for the registers. */
    Pha(cpu, 0x81a1);
    Phx(cpu, 0x81a2);
    Phy(cpu, 0x81a3);
    Phd(cpu, 0x81a4);
    Pea(cpu, 0x81a5, 0x0000);
    Pld(cpu, 0x81a8);
    Phb(cpu, 0x81a9);
    Pea(cpu, 0x81aa, 0x0000);
    Plb(cpu, 0x81ad);
    Plb(cpu, 0x81ae);
    Sep(cpu, 0x81af, 0x20);
    LdaAbs(cpu, 0x81b1, RDNMI);
    /* Tell the main program that a frame has passed. */
    IncDp(cpu, 0x81b4, FRAME_FLAG);
    IncDp(cpu, 0x81b6, FRAME_COUNT);
    /* Is the main program still busy with its frame? */
    LdaDp(cpu, 0x81b8, FRAME_NOT_DONE);
    if (!Beq(cpu, 0x81ba)) {
        /* Yes: at most wait a little for the beam, run the callback and read the pads. */
        LdaDp(cpu, 0x81bc, NMI_KEEPS_CALLBACK);
        if (!Beq(cpu, 0x81be)) {
            LdaImm(cpu, 0x81c0, 0x9a);
            do {
                DecA(cpu, 0x81c2);
            } while (Bne(cpu, 0x81c3));
            GUEST_CALL(JsrGuest(cpu, 0x81c5, AT(KdcHleVblankCallback)));
            GUEST_CALL(JsrGuest(cpu, 0x81c8, AT(KdcHleJoypadRead)));
            Sep(cpu, 0x81cb, 0x20);
        }
        StzDp(cpu, 0x81cd, FRAME_FLAG);
        Bra(cpu, 0x81cf);
    } else {
        /* No: upload everything, in the order of its urgency. */
        StzAbs(cpu, 0x81d1, HDMAEN);
        GUEST_CALL(JsrGuest(cpu, 0x81d4, AT(KdcHleOamUpload)));
        GUEST_CALL(JsrGuest(cpu, 0x81d7, AT(KdcHlePaletteUpload)));
        GUEST_CALL(JsrGuest(cpu, 0x81da, AT(KdcHleVramRequestsUpload)));
        GUEST_CALL(JsrGuest(cpu, 0x81dd, AT(KdcHleVblankCallback)));
        GUEST_CALL(JsrGuest(cpu, 0x81e0, AT(KdcHleBrightnessFade)));
        GUEST_CALL(JsrGuest(cpu, 0x81e3, AT(KdcHleScrollUpload)));
        GUEST_CALL(JsrGuest(cpu, 0x81e6, AT(KdcHleHdmaCommit)));
        GUEST_CALL(JsrGuest(cpu, 0x81e9, AT(KdcHleJoypadRead)));
        /* Swap the two buffers for uploads. */
        Rep(cpu, 0x81ec, 0x30);
        LdaImm(cpu, 0x81ee, UPLOAD_BUFFER_ONE);
        CmpDp(cpu, 0x81f1, BUFFER_TAIL);
        if (!Bne(cpu, 0x81f3)) LdaImm(cpu, 0x81f5, UPLOAD_BUFFER_TWO);
        StaDp(cpu, 0x81f8, BUFFER_TAIL);
        StaDp(cpu, 0x81fa, BUFFER_HEAD);
    }
    /* A sound channel whose time is up accepts any effect again. */
    LdxImm(cpu, 0x81fc, 4);
    do {
        DecAbsX(cpu, 0x81ff, CHANNEL_TIMER);
        if (!Bne(cpu, 0x8202)) StzAbsX(cpu, 0x8204, CHANNEL_PRIORITY);
        Dex(cpu, 0x8207);
        Dex(cpu, 0x8208);
    } while (Bpl(cpu, 0x8209));
    GUEST_CALL(JslGuest(cpu, 0x820b, AT(KdcHleVolumeFade)));
    Plb(cpu, 0x820f);
    Pld(cpu, 0x8210);
    Ply(cpu, 0x8211);
    Plx(cpu, 0x8212);
    Pla(cpu, 0x8213);
    Plp(cpu, 0x8214);
    return JumpAway(cpu, WITHIN(NmiHandler, RETURN_FROM_INTERRUPT));
}

/* $80:BF90: After reset: seed the random numbers, set the repeat of the pads, start the
 * sound driver, and clear the progress in the lessons after a cold start. */
static RecompReturn GameInitialize(CpuState *cpu) {
    Rep(cpu, 0xbf90, 0x20);
    /* Start values for the random numbers and for the repeat of held buttons. */
    StzAbs(cpu, 0xbf92, PALETTE_DIRTY);
    SetAbs(cpu, 0xbf95, RANDOM_SEED, 1);
    SetAbs(cpu, 0xbf9b, RANDOM_STATE, 0x701);
    SetAbs(cpu, 0xbfa1, REPEAT_DELAY, REPEAT_FRAMES);
    StaAbs(cpu, 0xbfa7, REPEAT_PERIOD);
    /* Start the sound driver, at full volume. */
    GUEST_CALL(JslBody(cpu, 0xbfaa, SoundDriverBoot));
    Sep(cpu, 0xbfae, 0x20);
    LdaImm(cpu, 0xbfb0, 0xff);
    StaAbs(cpu, 0xbfb2, VOLUME_FADE_TARGET);
    StzAbs(cpu, 0xbfb5, VOLUME_FADE_STEP);
    Rep(cpu, 0xbfb8, 0x20);
    /* The title starts with the first of its demos. */
    SetAbs(cpu, 0xbfba, OTHER_DEMO_NEXT, 1);
    StzAbs(cpu, 0xbfc0, DEMO_NEXT);
    StzAbs(cpu, 0xbfc3, TURN);
    StzAbs(cpu, 0xbfc6, TURN_PLAYER);
    /* Only the power switch loses the progress in the lessons. */
    LdaAbs(cpu, 0xbfc9, COLD_START);
    if (!Beq(cpu, 0xbfcc)) {
        GUEST_CALL(JslBody(cpu, 0xbfce, LessonProgressClear));
    }
    return Rtl(cpu, 0xbfd2);
}

/* $80:BFD3: After a soft reset: the same start values for random numbers and pads, no stars,
 * silence, full volume and sound bank 1. */
static RecompReturn GameInitializeAgain(CpuState *cpu) {
    StzAbs(cpu, 0xbfd3, PALETTE_DIRTY);
    SetAbs(cpu, 0xbfd6, RANDOM_SEED, 1);
    SetAbs(cpu, 0xbfdc, RANDOM_STATE, 0x701);
    SetAbs(cpu, 0xbfe2, REPEAT_DELAY, REPEAT_FRAMES);
    StaAbs(cpu, 0xbfe8, REPEAT_PERIOD);
    LdaImm(cpu, 0xbfeb, 1);
    StzAbs(cpu, 0xbfee, DEMO_NEXT);
    StzAbs(cpu, 0xbff1, TURN);
    StzAbs(cpu, 0xbff4, TURN_PLAYER);
    for (unsigned i = 0; i < 4; ++i)
        StzAbs(cpu, (uint16_t)(0xbff7 + 3 * i), (uint16_t)(TOTAL_SCORE + 2 * i));
    StzAbs(cpu, 0xc003, 0xbe);
    StzAbs(cpu, 0xc006, DEMO_RUNNING);
    GUEST_CALL(JslGuest(cpu, 0xc009, AT(KdcHleSoundSilence)));
    GUEST_CALL(JslGuest(cpu, 0xc00d, AT(KdcHleVolumeFull)));
    LdaImm(cpu, 0xc011, 1);
    GUEST_CALL(JslGuest(cpu, 0xc014, AT(KdcHleSoundBankLoad)));
    Sep(cpu, 0xc018, 0x20);
    LdaImm(cpu, 0xc01a, 0xff);
    StaAbs(cpu, 0xc01c, VOLUME_FADE_TARGET);
    StzAbs(cpu, 0xc01f, VOLUME_FADE_STEP);
    Rep(cpu, 0xc022, 0x20);
    return Rtl(cpu, 0xc024);
}

/* $80:F102: The rest of the boot, after $80:F0FF has loaded the address of the first
 * context. A long jump to that context comes back here and starts the game anew with a dark
 * screen; the second context, $16CF, leads to the title screen. Goes on at $80:F120. */
static RecompReturn MenuContextSave(CpuState *cpu) {
    /* Nonzero: a long jump came back here, from a soft reset. */
    GUEST_CALL(JslGuest(cpu, 0xf102, AT(KdcHleContextSave)));
    if (!Beq(cpu, 0xf106)) {
        StzAbs(cpu, 0xf108, RESET_ALLOWED);
        GUEST_CALL(JslBody(cpu, 0xf10b, ScreenBlank));
        GUEST_CALL(JslBody(cpu, 0xf10f, GameInitializeAgain));
    }
    /* The way back to the title screen. */
    LdaImm(cpu, 0xf113, CONTEXT_COURSE);
    GUEST_CALL(JslGuest(cpu, 0xf116, AT(KdcHleContextSave)));
    if (Beq(cpu, 0xf11a)) return JumpAway(cpu, AT(KdcFlowEnterTitle));
    GUEST_CALL(JslBody(cpu, 0xf11c, ScreenBlank));
    return JumpAway(cpu, AT(KdcFlowEnterTitle));
}

/* $80:F124: Check the save files, turn the NMI on, and allow the soft reset. Goes on with
 * the title screen at $80:F141. */
static RecompReturn TitlePrepare(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xf124, SaveFilesCheck));
    Sep(cpu, 0xf128, 0x20);
    Pha(cpu, 0xf12a);
    LdaAbs(cpu, 0xf12b, DISPLAY_SHADOW);
    OraImm(cpu, 0xf12e, NMI_AND_PADS_ON);
    StaAbs(cpu, 0xf130, DISPLAY_SHADOW);
    StaLong(cpu, 0xf133, NMITIMEN);
    Pla(cpu, 0xf137);
    Rep(cpu, 0xf138, 0x20);
    JSL_AWAY(0xf13a, AT(KdcHleBlankWaitLong));
    IncAbs(cpu, 0xf13e, RESET_ALLOWED);
    return JumpAway(cpu, AT(KdcFlowRunTitle));
    }
}

/* $80:F145: Do what was chosen at the title screen: a dance, a lesson, a demo, or a new
 * game. The lessons come back to their menu after each one. */
static RecompReturn TitleChoiceRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* A dance from the dance menu. */
    LdaAbs(cpu, 0xf145, DANCE_CHOSEN);
    if (!Beq(cpu, 0xf148)) {
        JSL_AWAY(0xf14a, AT(AwardSceneFromMenu));
        Bra(cpu, 0xf14e);
        return JumpAway(cpu, AT(KdcFlowEnterTitle));
    }
    /* Neither a lesson nor a demo: a new game. */
    LdaAbs(cpu, 0xf150, LESSON);
    if (!Bne(cpu, 0xf153)) {
        LdaAbs(cpu, 0xf155, DEMO_MODE);
        if (Bne(cpu, 0xf158)) return JumpAway(cpu, AT(KdcFlowEnterDemo));
        JmpAbs(cpu, 0xf15a);
        return GameStart(cpu);
    }
    /* A lesson that ends jumps back here, to the menu of the lessons. */
    LdaImm(cpu, 0xf16b, CONTEXT_COURSE);
    GUEST_CALL(JslGuest(cpu, 0xf16e, AT(KdcHleContextSave)));
    if (!Beq(cpu, 0xf172)) {
        GUEST_CALL(JslBody(cpu, 0xf174, ScreenBlank));
    }
    JSL_AWAY(0xf178, AT(LessonSelect));
    if (!Bcs(cpu, 0xf17c)) {
        JmpAbs(cpu, 0xf17e);
        return JumpAway(cpu, AT(KdcFlowBootReady));
    }
    /* A lesson plays like a demo, with its own recording. */
    IncAbs(cpu, 0xf181, DEMO_MODE);
    GUEST_CALL(JslBody(cpu, 0xf184, GameStateReset));
    GUEST_CALL(JslBody(cpu, 0xf188, DemoStartLesson));
    Bra(cpu, 0xf18c);
    return DemoHoleStart(cpu);
    }
}

/* $80:F18E: Start the next demo for a title screen that nobody touched. */
static RecompReturn DemoRun(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xf18e, GameStateReset));
    GUEST_CALL(JslBody(cpu, 0xf192, DemoStartNext));
    return DemoHoleStart(cpu);
}

/* $80:F196: Set up the hole of a demo or lesson, whose recording has been started, with a
 * built-in portrait and the DEMO sign or the task of the lesson's text. Goes on in HoleRun. */
static RecompReturn DemoHoleStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Portrait, order of play, floor, pictures, balls and objects, as for any hole. */
    LdaImm(cpu, 0xf196, 0);
    GUEST_CALL(JslBody(cpu, 0xf199, BuiltInPictureLoad));
    GUEST_CALL(JslBody(cpu, 0xf19d, TurnSetFirst));
    JSL_AWAY(0xf1a1, AT(HoleSetup));
    GUEST_CALL(JslBody(cpu, 0xf1a5, LastHoleCheck));
    JSL_AWAY(0xf1a9, AT(HoleGraphicsLoad));
    GUEST_CALL(JslBody(cpu, 0xf1ad, HoleBallsPlace));
    JSL_AWAY(0xf1b1, AT(HoleObjectsBuild));
    /* The sign DEMO, unless something suppresses it. */
    LdaAbs(cpu, 0xf1b5, DEMO_SIGN_OFF);
    if (!Bne(cpu, 0xf1b8)) {
        GUEST_CALL(CreateTask(cpu, 0xf1ba, TASK_DEMO_PAD));
        LdaImm(cpu, 0xf1c1, GRAPHICS_DEMO_SIGN);
        JSL_AWAY(0xf1c4, AT(GraphicsLoad));
    }
    /* A lesson has its text. */
    LdaAbs(cpu, 0xf1c8, LESSON);
    if (!Beq(cpu, 0xf1cb)) {
        GUEST_CALL(CreateTask(cpu, 0xf1cd, TASK_LESSON_SCRIPT));
    }
    JSL_AWAY(0xf1d4, AT(HoleViewOpen));
    JmpAbs(cpu, 0xf1d8);
    return HoleRun(cpu);
    }
}

/* $80:F1DB: Start a new game with one or two players. Goes on at $80:F1DF. */
static RecompReturn GameStart(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xf1db, GameStateReset));
    return JumpAway(cpu, AT(KdcFlowNewGameReady));
}

/* $80:F1E3: Let one player choose a file, then go on with the course selection. */
static RecompReturn GameFileChoose(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xf1e3, AT(FileScreen));
    return CourseChooseAndStart(cpu);
    }
}

/* $80:F1E7: The loop over courses: selection, order and handicap for two players, and the
 * intro of the course. The eighth place of one player's map is the final battle, with the
 * ending or the game over behind it. Goes on at $80:F256 with the first hole. */
static RecompReturn CourseChooseAndStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        /* The way back to the course selection, for a player who gives up a course. */
        LdaImm(cpu, 0xf1e7, CONTEXT_MAP_SELECT);
        GUEST_CALL(JslGuest(cpu, 0xf1ea, AT(KdcHleContextSave)));
        if (!Beq(cpu, 0xf1ee)) {
            GUEST_CALL(JslBody(cpu, 0xf1f0, PlayersRestock));
            GUEST_CALL(JslBody(cpu, 0xf1f4, ScreenBlank));
        }
        /* Erase damaged files, and reset the state of a course. */
        GUEST_CALL(JslBody(cpu, 0xf1f8, SaveChecksumsTest));
        GUEST_CALL(JslBody(cpu, 0xf1fc, CourseStateReset));
    choose_course:
        /* Choose the course. The player may go back to the start instead. */
        JSL_AWAY(0xf200, AT(KdcFlowCourseSelect));
        LdaAbs(cpu, 0xf204, COURSE_NOT_CHOSEN);
        if (Bne(cpu, 0xf207)) return GameStart(cpu);
        LdaAbs(cpu, 0xf209, TWO_PLAYER);
        if (Bne(cpu, 0xf20c)) break;
        /* One player at the eighth place: the final battle. After it the ending or the game
         * over screens have run. */
        LdaAbs(cpu, 0xf20e, COURSE_MAP_COURSE);
        CmpImm(cpu, 0xf211, FINAL_BATTLE_PLACE);
        if (Bne(cpu, 0xf214)) break;
        JSL_AWAY(0xf216, AT(BattleRun));
        KDC_FLOW_POINT(cpu, 0xf21a);
        JSL_AWAY(0xf21a, AT(GameOver));
        LdaAbs(cpu, 0xf21e, GAME_OVER_CHOICE);
        if (!Beq(cpu, 0xf221)) {
            JmpAbs(cpu, 0xf223);
            return JumpAway(cpu, AT(KdcFlowEnterTitle));
        }
        SetAbs(cpu, 0xf226, LIVES, NEW_LIVES);
        JmpAbs(cpu, 0xf22c);
    }
    /* One player always begins. Two choose order and handicap, or go back to the courses. */
    LdaAbs(cpu, 0xf22f, TWO_PLAYER);
    if (!Bne(cpu, 0xf232)) {
        StzAbs(cpu, 0xf234, FIRST_PLAYER);
        Bra(cpu, 0xf237);
    } else {
        JSL_AWAY(0xf239, AT(OrderAndHandicapScreen));
        if (Bcs(cpu, 0xf23d)) goto choose_course;
    }
    /* The intro of the course, and the portrait. */
    JSL_AWAY(0xf23f, AT(KdcFlowCourseIntro));
    GUEST_CALL(JslBody(cpu, 0xf243, MemberPictureLoad));
    LdaAbs(cpu, 0xf247, TWO_PLAYER);
    if (Bne(cpu, 0xf24a)) return JumpAway(cpu, AT(KdcFlowLoadHole));
    /* One more play of this course in the file. */
    GUEST_CALL(JslBody(cpu, 0xf24c, SaveChecksumsTest));
    GUEST_CALL(JslBody(cpu, 0xf250, SaveCountPlay));
    Bra(cpu, 0xf254);
    return JumpAway(cpu, AT(KdcFlowLoadHole));
    }
}

/* $80:F25A: Load the floor and the pictures of the hole. Goes on at $80:F266. */
static RecompReturn HoleLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xf25a, AT(HoleSetup));
    GUEST_CALL(JslBody(cpu, 0xf25e, LastHoleCheck));
    JSL_AWAY(0xf262, AT(HoleGraphicsLoad));
    return JumpAway(cpu, AT(KdcFlowHoleLoaded));
    }
}

/* $80:F26A: Build the objects of the hole and open the view, then go on in HoleRun. */
static RecompReturn HoleBuildAndRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xf26a, AT(HoleObjectsBuild));
    StzAbs(cpu, 0xf26e, 0x389a);
    StzAbs(cpu, 0xf271, 0x389c);
    JSL_AWAY(0xf274, AT(HoleViewOpen));
    return HoleRun(cpu);
    }
}

/* $80:F278: Play the hole, turn by turn, until a ball is in the cup ($80:F48C) or one player
 * has no lives left. After the game over screens, the player goes back to the title or to
 * the course selection with new lives. */
static RecompReturn HoleRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        LdaAbs(cpu, 0xf278, TWO_PLAYER);
        if (!Beq(cpu, 0xf27b)) {
            JmpAbs(cpu, 0xf27d);
        } else {
            /* One player. Show the hole. */
            JSL_AWAY(0xf280, AT(HoleOpen));
            JSL_AWAY(0xf284, AT(KdcHleFrameWaitLong));
            /* The ball fell off with the last shot: bring it back. It can land in the cup,
             * which ends the hole. */
            LdaAbs(cpu, 0xf288, PLAYER_FELL_OUT);
            AndImm(cpu, 0xf28b, 1);
            if (!Beq(cpu, 0xf28e)) {
                LdaImm(cpu, 0xf290, 0);
                JSL_AWAY(0xf293, AT(BallReturnRun));
                LdaAbs(cpu, 0xf297, SINKING);
                if (!Beq(cpu, 0xf29a)) {
                    LdaAbs(cpu, 0xf29c, TURN);
                    StaAbs(cpu, 0xf29f, HOLE_WINNER);
                    JmpAbs(cpu, 0xf2a2);
                    return JumpAway(cpu, AT(KdcFlowHoleFinished));
                }
            }
            /* The words before the first shot; then the turn. */
            JSL_AWAY(0xf2a5, AT(FirstShotIntro));
            StzAbs(cpu, 0xf2a9, SPRITES_HELD);
            JSL_AWAY(0xf2ac, AT(TurnStartTired));
            JmpAbs(cpu, 0xf2b0);
            goto take_shot;
        }
        /* Two players. Show the hole with the figure of the player who waits. */
        JSL_AWAY(0xf2b3, AT(HoleOpen));
        JSL_AWAY(0xf2b7, AT(KdcHleFrameWaitLong));
        GUEST_CALL(JslBody(cpu, 0xf2bb, WaitingPlayerReset));
        JSL_AWAY(0xf2bf, AT(FirstShotIntro));
        StzAbs(cpu, 0xf2c3, SPRITES_HELD);
        for (;;) {
            /* Can the player on turn play? */
            JSL_AWAY(0xf2c6, AT(TurnStart));
            if (Bcs(cpu, 0xf2ca)) break;
            /* No: the turn goes to the other one. */
            LdaAbs(cpu, 0xf2cc, WAITING_INDEX);
            LdxAbs(cpu, 0xf2cf, TURN);
            StaAbs(cpu, 0xf2d2, TURN);
            AslA(cpu, 0xf2d5);
            StaAbs(cpu, 0xf2d6, TURN_PLAYER);
            Txa(cpu, 0xf2d9);
            StaAbs(cpu, 0xf2da, WAITING_INDEX);
            AslA(cpu, 0xf2dd);
            StaAbs(cpu, 0xf2de, WAITING_PLAYER);
            /* The arrow in his colors, and the camera to his ball. */
            LdaImm(cpu, 0xf2e1, GRAPHICS_ARROW);
            JSL_AWAY(0xf2e4, AT(GraphicsLoad));
            do {
                JSL_AWAY(0xf2e8, AT(WaitForFrame));
                LdyAbs(cpu, 0xf2ec, TURN_PLAYER);
                LdaAbsY(cpu, 0xf2ef, PLAYER_VIEW_X);
                LdxAbsY(cpu, 0xf2f2, PLAYER_VIEW_Y);
                GUEST_CALL(JslGuest(cpu, 0xf2f5, AT(KdcHleCameraEase)));
            } while (Beq(cpu, 0xf2f9));
            GUEST_CALL(JslBody(cpu, 0xf2fb, TurnBallShow));
            Bra(cpu, 0xf2ff);
        }
        /* A ball that was brought back can have landed in the cup. */
        LdaAbs(cpu, 0xf301, SINKING);
        if (!Beq(cpu, 0xf304)) {
            LdaAbs(cpu, 0xf306, TURN);
            StaAbs(cpu, 0xf309, HOLE_WINNER);
            JmpAbs(cpu, 0xf30c);
            return JumpAway(cpu, AT(KdcFlowHoleFinished));
        }
    take_shot:
        /* The shot, for one and two players. Count it and clear the last one. */
        GUEST_CALL(JslBody(cpu, 0xf30f, TurnCountAndPrepare));
        StzAbs(cpu, 0xf313, SPIN_DELAY);
        for (;;) {
            /* Wait until nothing on the course holds up the shot. */
            LdaAbs(cpu, 0xf316, SHOT_HOLD);
            if (Beq(cpu, 0xf319)) break;
            JSL_AWAY(0xf31b, AT(WaitForFrame));
            Bra(cpu, 0xf31f);
        }
        do {
            /* Aim, then let the power meter run. A negative answer means back to aiming. */
            JSL_AWAY(0xf321, AT(TurnAimOpen));
            JSL_AWAY(0xf325, AT(KdcFlowTurnBegin));
            LdaImm(cpu, 0xf329, 2);
            JSL_AWAY(0xf32c, AT(WaitFrames));
            GUEST_CALL(JslGuest(cpu, 0xf330, AT(KdcHleAimShotStart)));
            do {
                JSL_AWAY(0xf334, AT(WaitForFrame));
                LdyAbs(cpu, 0xf338, SHOT_TASK);
                LdaAbsY(cpu, 0xf33b, TASK_WORD_B);
            } while (Beq(cpu, 0xf33e));
        } while (Bmi(cpu, 0xf340));
        /* Keep loft, aim and spin for the player's next turn. */
        LdxAbs(cpu, 0xf342, TURN_PLAYER);
        LdaAbs(cpu, 0xf345, LOFT);
        StaAbsX(cpu, 0xf348, PLAYER_LOFT);
        LdaAbs(cpu, 0xf34b, AIM_ANGLE);
        StaAbsX(cpu, 0xf34e, PLAYER_AIM);
        LdaAbs(cpu, 0xf351, CHOSEN_SPIN_SIDE);
        StaAbsX(cpu, 0xf354, PLAYER_SPIN_SIDE);
        LdaAbs(cpu, 0xf357, CHOSEN_SPIN_AHEAD);
        StaAbsX(cpu, 0xf35a, PLAYER_SPIN_AHEAD);
        LdaAbs(cpu, 0xf35d, TWO_PLAYER);
        if (!Beq(cpu, 0xf360)) {
            JmpAbs(cpu, 0xf362);
        } else {
            /* One player: note where to come back to, and let the ball run until it rests. */
            GUEST_CALL(JslBody(cpu, 0xf365, ReturnPointsSave));
            GUEST_CALL(JslBody(cpu, 0xf369, ShotBallPrepare));
            JSL_AWAY(0xf36d, AT(ShotRun));
            StzAbs(cpu, 0xf371, SHOT_STARTED);
            IncAbs(cpu, 0xf374, SHOT_COUNT);
            StzAbs(cpu, 0xf377, PLAYER_IN_VENT);
            /* In the cup: the hole is finished. */
            LdaAbs(cpu, 0xf37a, PLAYER_SINKING);
            if (!Bne(cpu, 0xf37d)) {
                /* Off the course: with no life left, the game is over; else all energy is
                 * gone and the ball comes back. */
                LdaAbs(cpu, 0xf37f, PLAYER_FELL_OUT);
                AndImm(cpu, 0xf382, 1);
                if (Beq(cpu, 0xf385)) goto ball_rests;
                LdaAbs(cpu, 0xf387, LIVES);
                if (!Bne(cpu, 0xf38a)) {
                    JmpAbs(cpu, 0xf38c);
                    break;
                }
                JSL_AWAY(0xf38f, AT(FallEnergyLost));
                LdxAbs(cpu, 0xf393, TURN_PLAYER);
                JSL_AWAY(0xf396, AT(FallScreenLeave));
                Bra(cpu, 0xf39a);
            } else {
                JmpAbs(cpu, 0xf39c);
                return JumpAway(cpu, AT(KdcFlowHoleFinished));
            ball_rests:
                /* The ball lies on the course. Without energy, a life is lost. */
                LdaImm(cpu, 0xf39f, 0x1e);
                JSL_AWAY(0xf3a2, AT(WaitFrames));
                SetAbs(cpu, 0xf3a6, PLAYER_LOFT, LOFT_NOT_CHOSEN);
                LdaAbs(cpu, 0xf3ac, PLAYER_ENERGY);
                if (!Bne(cpu, 0xf3af)) {
                    JSL_AWAY(0xf3b1, AT(LifeLost));
                    LdaAbs(cpu, 0xf3b5, LIVES);
                    if (!Bne(cpu, 0xf3b8)) {
                        JmpAbs(cpu, 0xf3ba);
                        break;
                    }
                    JSL_AWAY(0xf3bd, AT(LifeSpend));
                    StzAbs(cpu, 0xf3c1, PLAYER_ABILITY);
                }
            }
            /* The next turn does not start with the words of a first shot. */
            SetAbs(cpu, 0xf3c4, PLAYER_MISSES, 1);
            StzAbs(cpu, 0xf3ca, SHOT_STARTED);
            JSL_AWAY(0xf3cd, AT(KdcFlowFrameStep));
            JmpAbs(cpu, 0xf3d1);
            continue;
        }
        /* Two players: the same. */
        GUEST_CALL(JslBody(cpu, 0xf3d4, ReturnPointsSave));
        GUEST_CALL(JslBody(cpu, 0xf3d8, ShotBallPrepare));
        JSL_AWAY(0xf3dc, AT(ShotRun));
        StzAbs(cpu, 0xf3e0, SHOT_STARTED);
        IncAbs(cpu, 0xf3e3, SHOT_COUNT);
        StzAbs(cpu, 0xf3e6, PLAYER_IN_VENT);
        StzAbs(cpu, 0xf3e9, PLAYER_2_IN_VENT);
        /* Is a ball in the cup, or off the course? */
        LdaAbs(cpu, 0xf3ec, PLAYER_SINKING);
        OraAbs(cpu, 0xf3ef, PLAYER_2_SINKING);
        if (!Bne(cpu, 0xf3f2)) {
            LdaAbs(cpu, 0xf3f4, PLAYER_FELL_OUT);
            OraAbs(cpu, 0xf3f7, PLAYER_2_FELL_OUT);
            AndImm(cpu, 0xf3fa, 1);
            if (Beq(cpu, 0xf3fd)) goto both_balls_rest;
            JSL_AWAY(0xf3ff, AT(FallScreenLeave));
            Bra(cpu, 0xf403);
        } else {
            /* In the cup. If only one ball sank, show the figure of the other one, if it is
             * visible. */
            LdxAbs(cpu, 0xf405, WAITING_PLAYER);
            LdaAbsX(cpu, 0xf408, PLAYER_SINKING);
            if (!Beq(cpu, 0xf40b)) {
                LdxAbs(cpu, 0xf40d, TURN_PLAYER);
                LdaAbsX(cpu, 0xf410, PLAYER_SINKING);
                if (Bne(cpu, 0xf413)) {
                    JmpAbs(cpu, 0xf426);
                    return JumpAway(cpu, AT(KdcFlowHoleFinished));
                }
            }
            LdaAbsX(cpu, 0xf415, ACTOR_POSE);
            if (!Bmi(cpu, 0xf418)) {
                SetAbsX(cpu, 0xf41a, PLAYER_POSE, POSE_WAITING);
                SetAbsX(cpu, 0xf420, ACTOR_POSE, 0);
            }
            JmpAbs(cpu, 0xf426);
            return JumpAway(cpu, AT(KdcFlowHoleFinished));
        both_balls_rest:
            /* Both lie on the course: the next aim starts without a chosen loft. */
            LdaImm(cpu, 0xf429, 0x1e);
            JSL_AWAY(0xf42c, AT(WaitFrames));
            LdxAbs(cpu, 0xf430, TURN_PLAYER);
            SetAbsX(cpu, 0xf433, PLAYER_LOFT, LOFT_NOT_CHOSEN);
            LdxAbs(cpu, 0xf439, WAITING_PLAYER);
            SetAbsX(cpu, 0xf43c, PLAYER_LOFT, LOFT_NOT_CHOSEN);
        }
        /* The other player's turn. */
        LdxAbs(cpu, 0xf442, TURN_PLAYER);
        IncAbsX(cpu, 0xf445, PLAYER_MISSES);
        StzAbs(cpu, 0xf448, SHOT_STARTED);
        JSL_AWAY(0xf44b, AT(KdcFlowFrameStep));
        GUEST_CALL(JslBody(cpu, 0xf44f, TurnSwap));
        JmpAbs(cpu, 0xf453);
    }
    /* Game over. If the check of the program failed, erase the save memory. */
    LdxAbs(cpu, 0xf456, TURN_PLAYER);
    IncAbs(cpu, 0xf459, PLAYER_MISSES);
    LdaAbs(cpu, 0xf45c, ROM_CHECK);
    if (!Beq(cpu, 0xf45f)) {
        LdxImm(cpu, 0xf461, 0x1ffe);
        LdaImm(cpu, 0xf464, 0);
        do {
            StaLongX(cpu, 0xf467, SAVE_MEMORY);
            Dex(cpu, 0xf46b);
            Dex(cpu, 0xf46c);
        } while (Bpl(cpu, 0xf46d));
    }
    /* The screens of the game over: back to the title, or on with new lives. */
    JSL_AWAY(0xf46f, AT(CourseFadeOut));
    GUEST_CALL(JslGuest(cpu, 0xf473, AT(KdcHleSoundSilence)));
    JSL_AWAY(0xf477, AT(GameOver));
    LdaAbs(cpu, 0xf47b, GAME_OVER_CHOICE);
    if (!Beq(cpu, 0xf47e)) {
        JmpAbs(cpu, 0xf480);
        return JumpAway(cpu, AT(KdcFlowEnterTitle));
    }
    SetAbs(cpu, 0xf483, LIVES, NEW_LIVES);
    JmpAbs(cpu, 0xf489);
    return CourseChooseAndStart(cpu);
    }
}

/* $80:F495: A = number of a palette. The ball is in the cup. Ends a demo or lesson;
 * otherwise shows the cup scene and the rewards, stores the scores and starts the next hole.
 * After the last hole come the results and the ceremony, then the course selection. */
static RecompReturn HoleFinished(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The colors of the cup scene. */
    JSL_AWAY(0xf495, AT(PaletteLoad));
    /* A demo or a lesson: stop its recording, wait a moment and go back. */
    LdaAbs(cpu, 0xf499, DEMO_MODE);
    if (!Beq(cpu, 0xf49c)) {
        GUEST_CALL(JslBody(cpu, 0xf49e, DemoPause));
        IncAbs(cpu, 0xf4a2, CUP_OPEN);
        LdaAbs(cpu, 0xf4a5, LESSON);
        if (!Bne(cpu, 0xf4a8)) {
            LdaImm(cpu, 0xf4aa, 0x1e);
            JSL_AWAY(0xf4ad, AT(WaitFrames));
            return JmlTo(cpu, 0xf4b1, AT(DemoLeave));
        }
        LdaImm(cpu, 0xf4b5, 0xf);
        JSL_AWAY(0xf4b8, AT(WaitFrames));
        JSL_AWAY(0xf4bc, AT(ScreenFadeOut));
        return JmlTo(cpu, 0xf4c0, AT(DemoLeave));
    }
    /* Show the cup, store the score, and mark the course as finished in the file. */
    GUEST_CALL(JslBody(cpu, 0xf4c4, CupBallOrder));
    JSL_AWAY(0xf4c8, AT(CupCameraGoTo));
    GUEST_CALL(JslGuest(cpu, 0xf4cc, AT(KdcHleScoreStore)));
    GUEST_CALL(JslBody(cpu, 0xf4d0, SaveChecksumsTest));
    GUEST_CALL(JslBody(cpu, 0xf4d4, SaveCourseFinished));
    /* Stars, energy and lives that the hole gave. */
    JSR_AWAY(0xf4d8, AT(HoleRewardsCount));
    GUEST_CALL(JslGuest(cpu, 0xf4db, AT(KdcHleScoreStore)));
    LdaAbs(cpu, 0xf4df, ON_LAST_HOLE);
    if (!Bne(cpu, 0xf4e2)) {
        /* Not the last hole: the winner leaves, the score card appears, and the next hole is
         * loaded. */
        JSL_AWAY(0xf4e4, AT(CupSceneLeave));
        JSL_AWAY(0xf4e8, AT(ScreenLeave));
        JSL_AWAY(0xf4ec, AT(ScoreCardAfterHole));
        IncAbs(cpu, 0xf4f0, HOLE);
        LdaAbs(cpu, 0xf4f3, HOLE);
        AslA(cpu, 0xf4f6);
        StaAbs(cpu, 0xf4f7, HOLE_WORD);
        Sep(cpu, 0xf4fa, 0x20);
        LdaImm(cpu, 0xf4fc, 0);
        StaAbs(cpu, 0xf4fe, BG3HOFS);
        StaAbs(cpu, 0xf501, BG3HOFS);
        Rep(cpu, 0xf504, 0x20);
        JmpAbs(cpu, 0xf506);
        return JumpAway(cpu, AT(KdcFlowLoadHole));
    }
    /* The last hole: the card with the total. */
    JSL_AWAY(0xf509, AT(CupSceneLeaveCourse));
    JSL_AWAY(0xf50d, AT(ScoreCardAfterCourse));
    JSL_AWAY(0xf511, AT(ScreenFadeOut));
    /* One player: the ceremony, what the course unlocked, and the page of records. */
    LdaAbs(cpu, 0xf515, TWO_PLAYER);
    if (!Bne(cpu, 0xf518)) {
        SetAbs(cpu, 0xf51a, MATCH_LEAD, 0);
        AslA(cpu, 0xf520);
        StaAbs(cpu, 0xf521, MATCH_LEAD_WORD);
        JSL_AWAY(0xf524, AT(AwardScene));
        JSL_AWAY(0xf528, AT(UnlockMessageCheck));
        JSL_AWAY(0xf52c, AT(RecordScreenAfterCourse));
        JSL_AWAY(0xf530, AT(ScreenFadeOut));
        GUEST_CALL(PlayMusic(cpu, 0xf534, 0x0));
        JmpAbs(cpu, 0xf53b);
        return CourseChooseAndStart(cpu);
    }
    /* Two players: count the match, then the ceremony. */
    GUEST_CALL(JslBody(cpu, 0xf53e, MatchWinnerCount));
    StaAbs(cpu, 0xf542, MATCH_LEAD);
    AslA(cpu, 0xf545);
    StaAbs(cpu, 0xf546, MATCH_LEAD_WORD);
    JSL_AWAY(0xf549, AT(AwardScene));
    JSL_AWAY(0xf54d, AT(ScreenFadeOut));
    GUEST_CALL(PlayMusic(cpu, 0xf551, 0x0));
    JmpAbs(cpu, 0xf558);
    return CourseChooseAndStart(cpu);
    }
}

/* $80:F55B: Two players, one ball in the cup: put the other ball in front of the last foe's
 * place, which is now the cup, or behind it, whichever is nearer to the viewer. */
static RecompReturn CupBallOrder(CpuState *cpu) {
    LdaAbs(cpu, 0xf55b, TWO_PLAYER);
    if (!Beq(cpu, 0xf55e)) {
        /* Only if one of them is not in the cup: X is that one. */
        LdaAbs(cpu, 0xf560, PLAYER_SINKING);
        AndAbs(cpu, 0xf563, PLAYER_2_SINKING);
        if (!Bne(cpu, 0xf566)) {
            LdxImm(cpu, 0xf568, 0);
            LdaAbs(cpu, 0xf56b, PLAYER_2_SINKING);
            if (!Bne(cpu, 0xf56e)) LdxImm(cpu, 0xf570, 2);
            /* Compare the heights on the screen. The lower one is nearer. */
            LdyAbs(cpu, 0xf573, LAST_FOE_TASK);
            LdaAbsY(cpu, 0xf576, TASK_SCREEN_Y);
            CmpAbsX(cpu, 0xf579, ACTOR_Y);
            if (!Bpl(cpu, 0xf57c)) {
                LdaAbsX(cpu, 0xf57e, BALL_BUCKET);
                CmpImm(cpu, 0xf581, 1);
                if (Bne(cpu, 0xf584)) return Rtl(cpu, 0xf599);
                LdaImm(cpu, 0xf586, 0);
                Bra(cpu, 0xf589);
            } else {
                /* The ball is behind the cup. */
                LdaAbsX(cpu, 0xf58b, BALL_BUCKET);
                CmpImm(cpu, 0xf58e, 3);
                if (Bcs(cpu, 0xf591)) return Rtl(cpu, 0xf599);
                LdaImm(cpu, 0xf593, 3);
            }
            StaAbsX(cpu, 0xf596, BALL_BUCKET);
        }
    }
    return Rtl(cpu, 0xf599);
}

/* $80:F59A: A ball fell off the course: leave the screen, put each fallen ball back to its
 * return point, and hide the status bar. */
static RecompReturn FallScreenLeave(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xf59a, AT(ScreenLeave));
    LdxAbs(cpu, 0xf59e, TURN_PLAYER);
    GUEST_CALL(JsrBody(cpu, 0xf5a1, FallenBallRestore));
    LdxAbs(cpu, 0xf5a4, WAITING_PLAYER);
    GUEST_CALL(JsrBody(cpu, 0xf5a7, FallenBallRestore));
    GUEST_CALL(JslGuest(cpu, 0xf5aa, AT(KdcHleAimStatusHide)));
    return Rtl(cpu, 0xf5ae);
    }
}

/* $80:F5AF: X = player word. If this ball fell off, hide it, take away its ability and its
 * ice, and load its return point. Keeps X. */
static RecompReturn FallenBallRestore(CpuState *cpu) {
    LdaAbsX(cpu, 0xf5af, PLAYER_FELL_OUT);
    AndImm(cpu, 0xf5b2, 1);
    if (!Beq(cpu, 0xf5b5)) {
        /* It loses its ability and its ice. */
        StzAbsX(cpu, 0xf5b7, RETURN_ABILITY);
        StzAbsX(cpu, 0xf5ba, IN_ICE_BLOCK);
        SetAbsX(cpu, 0xf5bd, PLAYER_OCCLUSION, 3);
        /* Hidden and at rest, at the return point. */
        SetAbsX(cpu, 0xf5c3, PLAYER_LAYER, 0xffff);
        StaAbsX(cpu, 0xf5c9, ACTOR_POSE);
        StzAbsX(cpu, 0xf5cc, PLAYER_VELOCITY_X);
        StzAbsX(cpu, 0xf5cf, PLAYER_VELOCITY_Y);
        SetAbsX(cpu, 0xf5d2, PLAYER_POSE, 0);
        Phx(cpu, 0xf5d8);
        GUEST_CALL(JslBody(cpu, 0xf5d9, ReturnPointsLoad));
        Plx(cpu, 0xf5dd);
        LdaAbsX(cpu, 0xf5de, PLAYER_PRIORITY);
        StaAbsX(cpu, 0xf5e1, BALL_BUCKET);
    }
    return Rts(cpu, 0xf5e4);
}

/* $80:F5E5: Count what the hole gave. One player: the stars, a scene and a life for a hole
 * in one, and 1 energy. Two players: the stars of both, and 2 energy for the winner. Then
 * the portraits react. */
static RecompReturn HoleRewardsCount(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Abilities stay for the next hole. */
    LdaImm(cpu, 0xf5e5, 0x1e);
    JSL_AWAY(0xf5e8, AT(WaitFrames));
    StzAbs(cpu, 0xf5ec, CUP_OPEN);
    LdaAbs(cpu, 0xf5ef, PLAYER_ABILITY);
    StaAbs(cpu, 0xf5f2, RETURN_ABILITY);
    LdaAbs(cpu, 0xf5f5, PLAYER_2_ABILITY);
    StaAbs(cpu, 0xf5f8, RETURN_ABILITY_PLAYER_2);
    LdaAbs(cpu, 0xf5fb, TWO_PLAYER);
    if (!Beq(cpu, 0xf5fe)) {
        JmpAbs(cpu, 0xf600);
    } else {
        /* One player: the stars for the cup and, after a first shot, the scene of a hole in
         * one. */
        LdaAbs(cpu, 0xf603, ROM_CHECK);
        if (!Bne(cpu, 0xf606)) {
            GUEST_CALL(JslGuest(cpu, 0xf608, AT(KdcHleFloorTasks5E)));
        }
        JSL_AWAY(0xf60c, AT(HoleInOneScene));
        /* The counter starts at 1, so 2 means one shot: one more life, up to 99. */
        LdaAbs(cpu, 0xf610, ROM_CHECK);
        if (!Bne(cpu, 0xf613)) {
            LdaAbs(cpu, 0xf615, PLAYER_SHOT_NUMBER);
            CmpImm(cpu, 0xf618, SECOND_SHOT);
            if (!Bne(cpu, 0xf61b)) {
                GUEST_CALL(CreateTask(cpu, 0xf61d, TASK_ONE_UP_SIGN));
                LdaAbs(cpu, 0xf624, LIVES);
                IncA(cpu, 0xf627);
                CmpImm(cpu, 0xf628, LIVES_END);
                if (!Bcs(cpu, 0xf62b)) StaAbs(cpu, 0xf62d, LIVES);
            }
        }
        /* Update the status bar and wait a second. */
        JSL_AWAY(0xf630, AT(StatusBarText));
        GUEST_CALL(JslGuest(cpu, 0xf634, AT(KdcHleAimStatusShow)));
        GUEST_CALL(JslGuest(cpu, 0xf638, AT(KdcHleVolumeFull)));
        /* Numbers from 12 on are faces for the portrait, not abilities. */
        SetAbs(cpu, 0xf63c, PLAYER_ABILITY, FACE_HOLE_WON);
        LdaImm(cpu, 0xf642, 0x3c);
        JSL_AWAY(0xf645, AT(WaitFrames));
        LdaAbs(cpu, 0xf649, ROM_CHECK);
        if (!Beq(cpu, 0xf64c)) {
            JmpAbs(cpu, 0xf64e);
            goto portraits_react;
        }
        /* Energy for finishing the hole. If the check of the program failed, there is none. */
        LdxImm(cpu, 0xf651, 0);
        LdaLong(cpu, 0xf654, SOLO_REWARD_ENERGY);
        AndImm(cpu, 0xf658, 0xff);
        Bra(cpu, 0xf65b);
        goto give_energy;
    }
    /* Two players: music, and both totals count up. */
    JSL_AWAY(0xf65d, AT(StatusBarText));
    GUEST_CALL(JslGuest(cpu, 0xf661, AT(KdcHleAimStatusShow)));
    GUEST_CALL(PlayMusic(cpu, 0xf665, SONG_STARS_COUNT));
    GUEST_CALL(JslGuest(cpu, 0xf66c, AT(KdcHleVolumeFull)));
    LdaImm(cpu, 0xf670, 0x3c);
    JSL_AWAY(0xf673, AT(WaitFrames));
    SetAbs(cpu, 0xf677, PLAYER_ABILITY, FACE_HOLE_WON);
    StaAbs(cpu, 0xf67d, PLAYER_2_ABILITY);
    JSL_AWAY(0xf680, AT(StarsCount));
    LdaImm(cpu, 0xf684, 0xa);
    JSL_AWAY(0xf687, AT(WaitFrames));
    /* The winner gets energy. */
    LdaAbs(cpu, 0xf68b, HOLE_WINNER);
    AslA(cpu, 0xf68e);
    Tax(cpu, 0xf68f);
    LdaAbs(cpu, 0xf690, ROM_CHECK);
    if (!Bne(cpu, 0xf693)) {
        LdaLong(cpu, 0xf695, WINNER_REWARD_ENERGY);
        AndImm(cpu, 0xf699, 0xff);
        do {
        give_energy:
            /* Point by point, with a sound. */
            Pha(cpu, 0xf69c);
            Phx(cpu, 0xf69d);
            GUEST_CALL(JslBody(cpu, 0xf69e, EnergyGain));
            JSL_AWAY(0xf6a2, AT(StatusBarText));
            GUEST_CALL(JslGuest(cpu, 0xf6a6, AT(KdcHleAimStatusShow)));
            LdaImm(cpu, 0xf6aa, 0x10);
            JSL_AWAY(0xf6ad, AT(WaitFrames));
            Plx(cpu, 0xf6b1);
            Pla(cpu, 0xf6b2);
            DecA(cpu, 0xf6b3);
        } while (Bne(cpu, 0xf6b4));
    }
portraits_react:
    /* The portraits show joy or grief. */
    LdxImm(cpu, 0xf6b6, 0);
    JSL_AWAY(0xf6b9, AT(PortraitReactionsRun));
    return Rts(cpu, 0xf6bd);
    }
}

/* $80:F6BE: One player: expand the picture of the chosen file, which the player drew, and
 * reduce it to the four colors of the status bar. Two players have none. */
static RecompReturn MemberPictureLoad(CpuState *cpu) {
    LdaAbs(cpu, 0xf6be, TWO_PLAYER);
    if (!Beq(cpu, 0xf6c1)) return Rtl(cpu, 0xf6c3);
    /* Address of the picture in the save memory. */
    LdaAbs(cpu, 0xf6c4, SAVE_MEMBER);
    LdaWordTable(cpu, 0xf6c7, SAVED_MEMBER_PICTURES);
    StaDp(cpu, 0xf6cd, PICTURE_SOURCE);
    SetDp(cpu, 0xf6cf, PICTURE_SOURCE_BANK, SRAM_BANK);
    SetDp(cpu, 0xf6d4, PICTURE_TARGET, PICTURE_ADDRESS);
    SetDp(cpu, 0xf6d9, PICTURE_TARGET_BANK, 0x7e);
    /* Colors 0, 1 and 3 for drawn, empty and border. */
    LdaImm(cpu, 0xf6de, 0);
    LdxImm(cpu, 0xf6e1, 1);
    LdyImm(cpu, 0xf6e4, 3);
    GUEST_CALL(JslBody(cpu, 0xf6e7, PictureExpand));
    /* Reduce it in place. */
    SetDp(cpu, 0xf6eb, PICTURE_SOURCE, PICTURE_ADDRESS);
    StaDp(cpu, 0xf6f0, PICTURE_TARGET);
    SetDp(cpu, 0xf6f2, PICTURE_SOURCE_BANK, 0x7e);
    StaDp(cpu, 0xf6f7, PICTURE_TARGET_BANK);
    GUEST_CALL(JslBody(cpu, 0xf6f9, PictureToFourColors));
    return Rtl(cpu, 0xf6fd);
}

/* $80:F6FE: A = 0 for the picture of demos and lessons, else for that of a single practice
 * hole. Expand it and reduce it to the four colors of the status bar. */
RecompReturn BuiltInPictureLoad(CpuState *cpu) {
    LdxImm(cpu, 0xf6fe, BUILT_IN_PICTURE_DEMO);
    LdyImm(cpu, 0xf701, 0x81);
    /* Which of the two pictures? */
    IncA(cpu, 0xf704);
    DecA(cpu, 0xf705);
    if (!Beq(cpu, 0xf706)) {
        LdxImm(cpu, 0xf708, BUILT_IN_PICTURE_PRACTICE);
        LdyImm(cpu, 0xf70b, 0x81);
    }
    StxDp(cpu, 0xf70e, PICTURE_SOURCE);
    StyDp(cpu, 0xf710, PICTURE_SOURCE_BANK);
    SetDp(cpu, 0xf712, PICTURE_TARGET, PICTURE_ADDRESS);
    SetDp(cpu, 0xf717, PICTURE_TARGET_BANK, 0x7e);
    /* Colors 0, 1 and 3 for drawn, empty and border. */
    LdaImm(cpu, 0xf71c, 0);
    LdxImm(cpu, 0xf71f, 1);
    LdyImm(cpu, 0xf722, 3);
    GUEST_CALL(JslBody(cpu, 0xf725, PictureExpand));
    /* Reduce it in place. */
    SetDp(cpu, 0xf729, PICTURE_SOURCE, PICTURE_ADDRESS);
    StaDp(cpu, 0xf72e, PICTURE_TARGET);
    SetDp(cpu, 0xf730, PICTURE_SOURCE_BANK, 0x7e);
    StaDp(cpu, 0xf735, PICTURE_SOURCE_BANK);
    return JmlBody(cpu, 0xf737, PictureToFourColors);
}

/* $80:F73B: Copy the ball of the player on turn from the saved record to the live one:
 * place, picture, shadow, shot number, aim and ability. */
RecompReturn TurnBallLoad(CpuState *cpu) {
    LdxAbs(cpu, 0xf73b, TURN_PLAYER);
    /* Place of the ball in all three axes, whole and fraction. */
    for (unsigned i = 0; i < 6; ++i) {
        LdaAbsX(cpu, (uint16_t)(0xf73e + 6 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
        StaAbs(cpu, (uint16_t)(0xf741 + 6 * i), (uint16_t)(X_FRACTION + 2 * i));
    }
    /* Place in the picture, drawing order and shadow. */
    LdaAbsX(cpu, 0xf762, PLAYER_VIEW_X);
    StaAbs(cpu, 0xf765, BALL_PICTURE_X);
    LdaAbsX(cpu, 0xf768, PLAYER_VIEW_Y);
    StaAbs(cpu, 0xf76b, BALL_PICTURE_Y);
    LdaAbsX(cpu, 0xf76e, PLAYER_PRIORITY);
    StaAbs(cpu, 0xf771, BALL_PRIORITY);
    LdaAbsX(cpu, 0xf774, SHADOW_X);
    StaAbs(cpu, 0xf777, SHADOW_PICTURE_X);
    LdaAbsX(cpu, 0xf77a, SHADOW_Y);
    StaAbs(cpu, 0xf77d, SHADOW_PICTURE_Y);
    /* Shot number and the last aim. */
    LdaAbsX(cpu, 0xf780, PLAYER_SHOT_NUMBER);
    StaAbs(cpu, 0xf783, SHOT_NUMBER);
    LdaAbsX(cpu, 0xf786, PLAYER_FELL_OUT);
    StaAbs(cpu, 0xf789, FELL_OUT);
    LdaAbsX(cpu, 0xf78c, PLAYER_AIM);
    StaAbs(cpu, 0xf78f, AIM_ANGLE);
    LdaAbsX(cpu, 0xf792, PLAYER_LOFT);
    StaAbs(cpu, 0xf795, LOFT);
    LdaAbsX(cpu, 0xf798, PLAYER_ABILITY);
    StaAbs(cpu, 0xf79b, ABILITY);
    return Rtl(cpu, 0xf79e);
}

/* $80:F79F: Copy the live ball to the saved record of the player on turn: place, picture
 * place, shot number, aim, loft and ability. The reverse of TurnBallLoad, but without the
 * shadow. No caller was found. */
static RecompReturn TurnBallStore(CpuState *cpu) {
    LdxAbs(cpu, 0xf79f, TURN_PLAYER);
    for (unsigned i = 0; i < 6; ++i) {
        LdaAbs(cpu, (uint16_t)(0xf7a2 + 6 * i), (uint16_t)(X_FRACTION + 2 * i));
        StaAbsX(cpu, (uint16_t)(0xf7a5 + 6 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
    }
    LdaAbs(cpu, 0xf7c6, BALL_PICTURE_X);
    StaAbsX(cpu, 0xf7c9, PLAYER_VIEW_X);
    LdaAbs(cpu, 0xf7cc, BALL_PICTURE_Y);
    StaAbsX(cpu, 0xf7cf, PLAYER_VIEW_Y);
    LdaAbs(cpu, 0xf7d2, SHOT_NUMBER);
    StaAbsX(cpu, 0xf7d5, PLAYER_SHOT_NUMBER);
    LdaAbs(cpu, 0xf7d8, FELL_OUT);
    StaAbsX(cpu, 0xf7db, PLAYER_FELL_OUT);
    LdaAbs(cpu, 0xf7de, AIM_ANGLE);
    StaAbsX(cpu, 0xf7e1, PLAYER_AIM);
    LdaAbs(cpu, 0xf7e4, LOFT);
    StaAbsX(cpu, 0xf7e7, PLAYER_LOFT);
    LdaAbs(cpu, 0xf7ea, ABILITY);
    StaAbsX(cpu, 0xf7ed, PLAYER_ABILITY);
    return Rtl(cpu, 0xf7f0);
}

/* $80:F7F1: Two players: the other player is on turn. One player: no effect. */
static RecompReturn TurnSwap(CpuState *cpu) {
    LdaAbs(cpu, 0xf7f1, TWO_PLAYER);
    if (!Beq(cpu, 0xf7f4)) {
        /* This player waits now. */
        LdaAbs(cpu, 0xf7f6, TURN);
        StaAbs(cpu, 0xf7f9, WAITING_INDEX);
        LdaAbs(cpu, 0xf7fc, TURN_PLAYER);
        StaAbs(cpu, 0xf7ff, WAITING_PLAYER);
        /* The other one is on turn, and his ball becomes the live one. */
        LdaAbs(cpu, 0xf802, TURN);
        EorImm(cpu, 0xf805, 1);
        StaAbs(cpu, 0xf808, TURN);
        StaAbs(cpu, 0xf80b, LIVE_PLAYER_INDEX);
        AslA(cpu, 0xf80e);
        StaAbs(cpu, 0xf80f, TURN_PLAYER);
        StaAbs(cpu, 0xf812, LIVE_PLAYER);
    }
    return Rtl(cpu, 0xf815);
}

/* $80:F816: Compare the stars of both players and count the match. Returns A = 0 or 1 for
 * the winner, 2 for a draw. */
static RecompReturn MatchWinnerCount(CpuState *cpu) {
    LdxImm(cpu, 0xf816, 0);
    /* More stars win: 0 for player 1, 1 for player 2, 2 for a draw. */
    LdaAbs(cpu, 0xf819, TOTAL_SCORE);
    CmpAbs(cpu, 0xf81c, TOTAL_SCORE_PLAYER_2);
    if (!Beq(cpu, 0xf81f)) {
        if (Bcs(cpu, 0xf821)) goto count_win;
        Bra(cpu, 0xf823);
    } else {
        Inx(cpu, 0xf825);
    }
    Inx(cpu, 0xf826);
count_win:
    Txa(cpu, 0xf827);
    Pha(cpu, 0xf828);
    AslA(cpu, 0xf829);
    Tax(cpu, 0xf82a);
    IncAbsX(cpu, 0xf82b, MATCH_WINS);
    Pla(cpu, 0xf82e);
    return Rtl(cpu, 0xf82f);
}

/* $80:F830: One player's ball fell off the course: show the status bar and take away all
 * energy, with music and a sound. */
static RecompReturn FallEnergyLost(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslGuest(cpu, 0xf830, AT(KdcHleAimStatusShow)));
    LdaImm(cpu, 0xf834, 0x1e);
    JSL_AWAY(0xf837, AT(WaitFrames));
    /* All energy is gone. */
    KDC_FLOW_POINT(cpu, 0xf83b);
    StzAbs(cpu, 0xf83b, PLAYER_ENERGY);
    GUEST_CALL(PlayMusic(cpu, 0xf83e, SONG_FELL));
    GUEST_CALL(PlaySound(cpu, 0xf845, SOUND_ENERGY_GONE));
    JSL_AWAY(0xf84c, AT(StatusBarText));
    GUEST_CALL(JslGuest(cpu, 0xf850, AT(KdcHleAimStatusShow)));
    LdaImm(cpu, 0xf854, 0x1e);
    JSL_AWAY(0xf857, AT(WaitFrames));
    return Rtl(cpu, 0xf85b);
    }
}

/* $80:F85C: After the scene of a lost life: count one life down, let Kirby appear again in a
 * flash, and fill up his energy. */
static RecompReturn LifeSpend(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Show the lives before and after. */
    GUEST_CALL(JslGuest(cpu, 0xf85c, AT(KdcHleAimStatusShow)));
    LdaImm(cpu, 0xf860, 0x1e);
    JSL_AWAY(0xf863, AT(WaitFrames));
    JSL_AWAY(0xf867, AT(StatusBarNumbers));
    GUEST_CALL(JslGuest(cpu, 0xf86b, AT(KdcHleAimStatusShow)));
    LdaImm(cpu, 0xf86f, 0x1e);
    JSL_AWAY(0xf872, AT(WaitFrames));
    DecAbs(cpu, 0xf876, LIVES);
    GUEST_CALL(PlaySound(cpu, 0xf879, SOUND_LIFE_SPENT));
    LdaImm(cpu, 0xf880, GRAPHICS_KIRBY_APPEARS);
    JSL_AWAY(0xf883, AT(GraphicsLoad));
    /* Kirby appears again at his ball. */
    LdaImm(cpu, 0xf887, 0x1e);
    JSL_AWAY(0xf88a, AT(WaitFrames));
    LdaImm(cpu, 0xf88e, TASK_KIRBY_APPEARS);
    GUEST_CALL(JslGuest(cpu, 0xf891, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0xf895, TURN_PLAYER);
    StaAbsY(cpu, 0xf898, TASK_PLAYER);
    GUEST_CALL(PlaySound(cpu, 0xf89b, SOUND_KIRBY_APPEARS));
    LdaImm(cpu, 0xf8a2, 0x1a);
    JSL_AWAY(0xf8a5, AT(WaitFrames));
    /* Ball and shadow are visible again. */
    SetAbs(cpu, 0xf8a9, ACTOR_POSE, 0);
    SetAbs(cpu, 0xf8af, SHADOW_POSE, 0);
    JSL_AWAY(0xf8b5, AT(EnergyFill));
    LdaImm(cpu, 0xf8b9, 0x1e);
    JSL_AWAY(0xf8bc, AT(WaitFrames));
    GUEST_CALL(JslGuest(cpu, 0xf8c0, AT(KdcHleAimStatusHide)));
    return Rtl(cpu, 0xf8c4);
    }
}

/* $80:F8C5: Used while a fallen ball is brought back: count one life down with a sound and
 * go on in EnergyFill. */
static RecompReturn LifeSpendAtReturn(CpuState *cpu) {
    GUEST_RESUMABLE {
    KDC_FLOW_POINT(cpu, 0xf8c5);
    GUEST_CALL(JslGuest(cpu, 0xf8c5, AT(KdcHleAimStatusShow)));
    LdaImm(cpu, 0xf8c9, 0x1e);
    JSL_AWAY(0xf8cc, AT(WaitFrames));
    DecAbs(cpu, 0xf8d0, LIVES);
    GUEST_CALL(PlaySound(cpu, 0xf8d3, SOUND_LIFE_SPENT));
    return EnergyFill(cpu);
    }
}

/* $80:F8DA: Add energy for player 1 eight times, ten frames apart, with the status bar in
 * view. More than the most has no effect. */
static RecompReturn EnergyFill(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xf8da, FILL_STEPS);
    do {
        Pha(cpu, 0xf8dd);
        LdaImm(cpu, 0xf8de, 0xa);
        JSL_AWAY(0xf8e1, AT(WaitFrames));
        LdxImm(cpu, 0xf8e5, 0);
        GUEST_CALL(JslBody(cpu, 0xf8e8, EnergyGain));
        JSL_AWAY(0xf8ec, AT(StatusBarText));
        GUEST_CALL(JslGuest(cpu, 0xf8f0, AT(KdcHleAimStatusShow)));
        Pla(cpu, 0xf8f4);
        DecA(cpu, 0xf8f5);
    } while (Bne(cpu, 0xf8f6));
    return Rtl(cpu, 0xf8f8);
    }
}

/* $80:F8F9: Give each player without energy the mark that shows it, once. */
RecompReturn NoEnergyMarksUpdate(CpuState *cpu) {
    LdxAbs(cpu, 0xf8f9, TURN_PLAYER);
    GUEST_CALL(JsrBody(cpu, 0xf8fc, NoEnergyMarkUpdate));
    LdxAbs(cpu, 0xf8ff, WAITING_PLAYER);
    GUEST_CALL(JsrBody(cpu, 0xf902, NoEnergyMarkUpdate));
    return Rtl(cpu, 0xf905);
}

/* $80:F906: X = player word. Create the mark over the ball if this player has no energy, was
 * not knocked out and is on the course, and has no mark yet. With energy, forget the mark. */
static RecompReturn NoEnergyMarkUpdate(CpuState *cpu) {
    enum { MARKED_PLAYER = TASK_WORD_B };
    LdaAbsX(cpu, 0xf906, PLAYER_ENERGY);
    if (!Bne(cpu, 0xf909)) {
        /* Neither marked nor knocked out, and on the course: create the mark. */
        LdaAbsX(cpu, 0xf90b, NO_ENERGY_MARK);
        OraAbsX(cpu, 0xf90e, OUT_OF_ACTION);
        if (!Bne(cpu, 0xf911)) {
            LdaAbsX(cpu, 0xf913, PLAYER_FELL_OUT);
            AndImm(cpu, 0xf916, 1);
            if (!Bne(cpu, 0xf919)) {
                IncAbsX(cpu, 0xf91b, NO_ENERGY_MARK);
                Phx(cpu, 0xf91e);
                LdaImm(cpu, 0xf91f, TASK_NO_ENERGY_MARK);
                GUEST_CALL(JslGuest(cpu, 0xf922, AT(KdcHleTaskCreateWorld)));
                Pla(cpu, 0xf926);
                StaAbsY(cpu, 0xf927, MARKED_PLAYER);
            }
        }
        return Rts(cpu, 0xf92a);
    }
    StzAbsX(cpu, 0xf92b, NO_ENERGY_MARK);
    return Rts(cpu, 0xf92e);
}

/* $80:F92F: Vertical-blank callback of the course map, called in the NMI: write the place of
 * the background tiles, and redraw a panel of the map if one was requested. */
static RecompReturn CourseMapVblank(CpuState *cpu) {
    Sep(cpu, 0xf92f, 0x20);
    LdaAbs(cpu, 0xf931, BG12NBA_SHADOW);
    StaAbs(cpu, 0xf934, BG12NBA);
    Rep(cpu, 0xf937, 0x20);
    /* A negative number asks for a panel: redraw it once. */
    LdaAbs(cpu, 0xf939, COURSE_MAP_PANEL);
    if (!Bpl(cpu, 0xf93c)) {
        AndImm(cpu, 0xf93e, 1);
        StaAbs(cpu, 0xf941, COURSE_MAP_PANEL);
        GUEST_CALL(JslBody(cpu, 0xf944, CourseMapSkyCommit));
    }
    return Rts(cpu, 0xf948);
}

const KdcRoutine kdc_game_flow_routines[] = {
    { 0x80800b, 0, 0, ResetHandler, NULL },
    { 0x8081a1, 0, 0, NmiHandler, NULL },
    { 0x80bf90, 3, 0, GameInitialize, NULL },
    { 0x80bfd3, 3, 0, GameInitializeAgain, NULL },
    { 0x80f102, 0, 0, MenuContextSave, NULL },
    { 0x80f124, 0, 0, TitlePrepare, RESUMES(0xf13e) },
    { 0x80f145, 0, 0, TitleChoiceRun, RESUMES(0xf14e, 0xf17c) },
    { 0x80f18e, 0, 0, DemoRun, NULL },
    { 0x80f196, 0, 0, DemoHoleStart, RESUMES(0xf1a5, 0xf1ad, 0xf1b5, 0xf1c8, 0xf1d8) },
    { 0x80f1db, 0, 0, GameStart, NULL },
    { 0x80f1e3, 0, 0, GameFileChoose, NULL },
    { 0x80f1e7, 0, 0, CourseChooseAndStart, RESUMES(0xf204, 0xf21a, 0xf21e, 0xf23d, 0xf243) },
    { 0x80f25a, 0, 0, HoleLoad, RESUMES(0xf25e) },
    { 0x80f26a, 0, 0, HoleBuildAndRun, RESUMES(0xf26e) },
    { 0x80f278, 0, 0, HoleRun, RESUMES(0xf284, 0xf288, 0xf297, 0xf2a9, 0xf2b0, 0xf2b7, 0xf2bb,
        0xf2c3, 0xf2ca, 0xf2e8, 0xf2ec, 0xf31f, 0xf325, 0xf329, 0xf330, 0xf338, 0xf371, 0xf393,
        0xf39a, 0xf3a6, 0xf3b5, 0xf3c1, 0xf3d1, 0xf3e0, 0xf403, 0xf430, 0xf44f, 0xf473, 0xf47b) },
    { 0x80f495, 0, 0, HoleFinished, RESUMES(0xf499, 0xf4b1, 0xf4bc, 0xf4c0, 0xf4cc, 0xf4db, 0xf4e8,
        0xf4ec, 0xf4f0, 0xf50d, 0xf511, 0xf515, 0xf528, 0xf52c, 0xf530, 0xf534, 0xf54d, 0xf551) },
    { 0x80f55b, 3, 0, CupBallOrder, NULL },
    { 0x80f59a, 3, 0, FallScreenLeave, RESUMES(0xf59e) },
    { 0x80f5af, 2, 0, FallenBallRestore, NULL },
    { 0x80f5e5, 2, 0, HoleRewardsCount, RESUMES(0xf5ec, 0xf610, 0xf634, 0xf649, 0xf661, 0xf677,
        0xf684, 0xf68b, 0xf6a6, 0xf6b1, 0xf6bd) },
    { 0x80f6be, 3, 0, MemberPictureLoad, NULL },
    { 0x80f6fe, 3, 0, BuiltInPictureLoad, NULL },
    { 0x80f73b, 3, 0, TurnBallLoad, NULL },
    { 0x80f79f, 3, 0, TurnBallStore, NULL },
    { 0x80f7f1, 3, 0, TurnSwap, NULL },
    { 0x80f816, 3, 0, MatchWinnerCount, NULL },
    { 0x80f830, 3, 0, FallEnergyLost, RESUMES(0xf83b, 0xf850, 0xf85b) },
    { 0x80f85c, 3, 0, LifeSpend, RESUMES(0xf867, 0xf86b, 0xf876, 0xf887, 0xf88e, 0xf8a9, 0xf8b9,
        0xf8c0) },
    { 0x80f8c5, 3, 0, LifeSpendAtReturn, RESUMES(0xf8d0) },
    { 0x80f8da, 3, 0, EnergyFill, RESUMES(0xf8e5, 0xf8f0) },
    { 0x80f8f9, 3, 0, NoEnergyMarksUpdate, NULL },
    { 0x80f906, 2, 0, NoEnergyMarkUpdate, NULL },
    { 0x80f92f, 2, 0, CourseMapVblank, NULL },
};
const unsigned kdc_game_flow_routine_count =
    sizeof(kdc_game_flow_routines) / sizeof(kdc_game_flow_routines[0]);
