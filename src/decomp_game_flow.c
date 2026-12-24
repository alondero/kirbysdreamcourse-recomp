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

enum {
    /* Memory and tables. */
    WARM_BOOT_MARK_LOW = 0x00, WARM_BOOT_MARK_MIDDLE = 0x02, WARM_BOOT_MARK_THIRD = 0x04,
    COLD_START = 0x06, NMI_KEEPS_CALLBACK = 0x08, HDMA_ENABLE = 0x16, BUFFER_HEAD = 0x28,
    BUFFER_TAIL = 0x2a, FRAME_NOT_DONE = 0x4b, REPEAT_DELAY = 0x75, REPEAT_PERIOD = 0x77,
    RANDOM_STATE = 0x79, RANDOM_SEED = 0x7b, DISPLAY_SHADOW = 0x7d, BRIGHTNESS = 0x7e,
    BG12NBA_SHADOW = 0x84, PALETTE_DIRTY = 0xa0, DEMO_RUNNING = 0xc0, DEMO = 0xc2,
    ACTOR_Y = 0x093e, SHADOW_POSE = 0x0b82, COURSE_MAP_PANEL = 0x168d, WAITING_INDEX = 0x1805,
    PLAYER_INDEX = 0x1809, ROM_CHECK = 0x3798, TASK_WORD_B = 0x531c, TASK_PLAYER = 0x551c,
    NO_ENERGY_MARK = 0x692e, OUT_OF_ACTION = 0x6932, SHOT_HOLD = 0x697e,
    GAME_OVER_CHOICE = 0x6980, LAST_FOE_TASK = 0x69fe, CUP_OPEN = 0x6a02, PLAYER_IN_VENT = 0x6a1e,
    PLAYER_2_IN_VENT = 0x6a20, FIRST_PLAYER = 0x6a58, ON_LAST_HOLE = 0x6a62, SHOT_COUNT = 0x6a64,
    OTHER_DEMO_NEXT = 0x6a66, HOLE_WINNER = 0x6b84, PLAYER_MISSES = 0xd76c, IN_ICE_BLOCK = 0xd79a,
    COURSE_NOT_CHOSEN = 0xd7a2, COURSE_MAP_COURSE = 0xd7be, PLAYER_POSE = 0xd7d4,
    TOTAL_SCORE = 0xd7e0, TOTAL_SCORE_PLAYER_2 = 0xd7e2, PLAYER_ENERGY = 0xd7f0, LIVES = 0xd7f4,
    MATCH_LEAD_WORD = 0xd7fc, PLAYER_SHOT_NUMBER = 0xd82a, PLAYER_AIM = 0xd82e,
    PLAYER_LOFT = 0xd832, PLAYER_SPIN_SIDE = 0xd836, PLAYER_SPIN_AHEAD = 0xd83a,
    PLAYER_ABILITY = 0xd852, PLAYER_2_ABILITY = 0xd854, PLAYER_FELL_OUT = 0xd876,
    PLAYER_2_FELL_OUT = 0xd878, PLAYER_VELOCITY_X = 0xd87a, PLAYER_VELOCITY_Y = 0xd87e,
    PLAYER_SINKING = 0xd956, PLAYER_2_SINKING = 0xd958, PLAYER_LAYER = 0xd95e,
    PLAYER_PRIORITY = 0xd962, PLAYER_OCCLUSION = 0xd96a, SHADOW_X = 0xd98e, SHADOW_Y = 0xd992,
    SHOT_NUMBER = 0xd9b2, AIM_ANGLE = 0xd9b4, LOFT = 0xd9b6, CHOSEN_SPIN_SIDE = 0xd9b8,
    CHOSEN_SPIN_AHEAD = 0xd9ba, ABILITY = 0xd9c4, FELL_OUT = 0xd9d2, SINKING = 0xda4a,
    BALL_PICTURE_X = 0xda58, BALL_PICTURE_Y = 0xda5c, BALL_PRIORITY = 0xda6c,
    RETURN_ABILITY = 0xda90, RETURN_ABILITY_PLAYER_2 = 0xda92, SAVE_MEMBER = 0xeab7,
    DANCE_CHOSEN = 0xecb9, DEMO_NEXT = 0xece5, SRAM_SMALL = 0x701ff0, SRAM_LARGE = 0x703ff0,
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
    StzAbs(cpu, 0x8020, 0x80);
    LdaImm(cpu, 0x8023, 1);
    StaAbs(cpu, 0x8025, 0x81);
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
        JmpLong(cpu, 0x8131, 0x84);
        return JumpAway(cpu, 0x848000);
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
        JmpLong(cpu, 0x8146, 0x86);
        return JumpAway(cpu, 0x868000);
    }
    Rep(cpu, 0x814a, 0x20);
    /* Clear the rest of memory bank $7E. */
    Rep(cpu, 0x814c, 0x30);
    LdaImm(cpu, 0x814e, 0xdff7);
    Mvn(cpu, 0x8151, 0x7e, 0x7e);
    /* The upload lists start empty. */
    SetAbs(cpu, 0x8154, BUFFER_HEAD, UPLOAD_BUFFER_ONE);
    StaAbs(cpu, 0x815a, BUFFER_TAIL);
    SetAbs(cpu, 0x815d, SPRITES_HELD, 0xffff);
    StzAbs(cpu, 0x8163, FRAME_NOT_DONE);
    StzAbs(cpu, 0x8166, NMI_KEEPS_CALLBACK);
    StzAbs(cpu, 0x8169, 0x0c);
    SetAbs(cpu, 0x816c, 0x9e, 0x89);
    StaAbs(cpu, 0x8172, 0x41);
    /* The logo leaves check words in memory. If their sum is right, the console was only
     * reset. */
    StzAbs(cpu, 0x8175, COLD_START);
    LdaImm(cpu, 0x8178, 0);
    AddAbs(cpu, 0x817b, WARM_BOOT_MARK_LOW);
    AdcAbs(cpu, 0x817f, WARM_BOOT_MARK_MIDDLE);
    AdcAbs(cpu, 0x8182, WARM_BOOT_MARK_THIRD);
    AdcLong(cpu, 0x8185, 0x7efffa);
    AdcLong(cpu, 0x8189, 0x7efffc);
    AdcLong(cpu, 0x818d, 0x7efffe);
    CmpLong(cpu, 0x8191, WARM_BOOT_SUM);
    if (!Beq(cpu, 0x8195)) IncAbs(cpu, 0x8197, COLD_START);
    /* The game starts: no soft reset yet, then turn on the NMI and the automatic pad
     * reading. */
    JmpLong(cpu, 0x819a, 0x80);
    StzAbs(cpu, 0xf0e2, RESET_ALLOWED);
    GUEST_CALL(JslBody(cpu, 0xf0e5, 0x80, GameInitialize));
    Sep(cpu, 0xf0e9, 0x20);
    Pha(cpu, 0xf0eb);
    LdaAbs(cpu, 0xf0ec, DISPLAY_SHADOW);
    OraImm(cpu, 0xf0ef, NMI_AND_PADS_ON);
    StaAbs(cpu, 0xf0f1, DISPLAY_SHADOW);
    StaLong(cpu, 0xf0f4, NMITIMEN);
    Pla(cpu, 0xf0f8);
    Rep(cpu, 0xf0f9, 0x20);
    /* The first logo. */
    JSL_AWAY(0xf0fb, 0x83b4bc);   /* StartupScreen */
    return JumpAway(cpu, 0x80f0ff);
    }
}

/* $80:81A1: Once per frame: upload sprites, colors, tiles and scroll of the finished frame,
 * advance the fade, read the pads, and count the times of the sound channels. When the main
 * program is late, only the sound goes on, with the callback and the pads if
 * NMI_KEEPS_CALLBACK is set. */
static RecompReturn NmiHandler(CpuState *cpu) {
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
    IncDp(cpu, 0x81b4, 0x4d);
    IncDp(cpu, 0x81b6, 0x4e);
    /* Is the main program still busy with its frame? */
    LdaDp(cpu, 0x81b8, 0x4b);
    if (!Beq(cpu, 0x81ba)) {
        /* Yes: at most wait a little for the beam, run the callback and read the pads. */
        LdaDp(cpu, 0x81bc, 0x08);
        if (!Beq(cpu, 0x81be)) {
            LdaImm(cpu, 0x81c0, 0x9a);
            do {
                DecA(cpu, 0x81c2);
            } while (Bne(cpu, 0x81c3));
            GUEST_CALL(JsrGuest(cpu, 0x81c5, 0x80840c));   /* KdcHleVblankCallback */
            GUEST_CALL(JsrGuest(cpu, 0x81c8, 0x8082ce));   /* KdcHleJoypadRead */
            Sep(cpu, 0x81cb, 0x20);
        }
        StzDp(cpu, 0x81cd, 0x4d);
        Bra(cpu, 0x81cf);
    } else {
        /* No: upload everything, in the order of its urgency. */
        StzAbs(cpu, 0x81d1, HDMAEN);
        GUEST_CALL(JsrGuest(cpu, 0x81d4, 0x8082a8));   /* KdcHleOamUpload */
        GUEST_CALL(JsrGuest(cpu, 0x81d7, 0x808250));   /* KdcHlePaletteUpload */
        GUEST_CALL(JsrGuest(cpu, 0x81da, 0x808386));   /* KdcHleVramRequestsUpload */
        GUEST_CALL(JsrGuest(cpu, 0x81dd, 0x80840c));   /* KdcHleVblankCallback */
        GUEST_CALL(JsrGuest(cpu, 0x81e0, 0x808216));   /* KdcHleBrightnessFade */
        GUEST_CALL(JsrGuest(cpu, 0x81e3, 0x808347));   /* KdcHleScrollUpload */
        GUEST_CALL(JsrGuest(cpu, 0x81e6, 0x8083d2));   /* KdcHleHdmaCommit */
        GUEST_CALL(JsrGuest(cpu, 0x81e9, 0x8082ce));   /* KdcHleJoypadRead */
        /* Swap the two buffers for uploads. */
        Rep(cpu, 0x81ec, 0x30);
        LdaImm(cpu, 0x81ee, UPLOAD_BUFFER_ONE);
        CmpDp(cpu, 0x81f1, 0x2a);
        if (!Bne(cpu, 0x81f3)) LdaImm(cpu, 0x81f5, UPLOAD_BUFFER_TWO);
        StaDp(cpu, 0x81f8, 0x2a);
        StaDp(cpu, 0x81fa, 0x28);
    }
    /* A sound channel whose time is up accepts any effect again. */
    LdxImm(cpu, 0x81fc, 4);
    do {
        DecAbsX(cpu, 0x81ff, CHANNEL_TIMER);
        if (!Bne(cpu, 0x8202)) StzAbsX(cpu, 0x8204, CHANNEL_PRIORITY);
        Dex(cpu, 0x8207);
        Dex(cpu, 0x8208);
    } while (Bpl(cpu, 0x8209));
    GUEST_CALL(JslGuest(cpu, 0x820b, 0x80b620));   /* KdcHleVolumeFade */
    Plb(cpu, 0x820f);
    Pld(cpu, 0x8210);
    Ply(cpu, 0x8211);
    Plx(cpu, 0x8212);
    Pla(cpu, 0x8213);
    Plp(cpu, 0x8214);
    return JumpAway(cpu, 0x808215);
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
    GUEST_CALL(JslBody(cpu, 0xbfaa, 0x80, SoundDriverBoot));
    Sep(cpu, 0xbfae, 0x20);
    LdaImm(cpu, 0xbfb0, 0xff);
    StaAbs(cpu, 0xbfb2, FADE_TARGET);
    StzAbs(cpu, 0xbfb5, FADE_STEP);
    Rep(cpu, 0xbfb8, 0x20);
    /* The title starts with the first of its demos. */
    SetAbs(cpu, 0xbfba, OTHER_DEMO_NEXT, 1);
    StzAbs(cpu, 0xbfc0, DEMO_NEXT);
    StzAbs(cpu, 0xbfc3, TURN);
    StzAbs(cpu, 0xbfc6, PLAYER_WORD);
    /* Only the power switch loses the progress in the lessons. */
    LdaAbs(cpu, 0xbfc9, COLD_START);
    if (!Beq(cpu, 0xbfcc)) {
        GUEST_CALL(JslBody(cpu, 0xbfce, 0x82, LessonProgressClear));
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
    StzAbs(cpu, 0xbff4, PLAYER_WORD);
    for (unsigned i = 0; i < 4; ++i)
        StzAbs(cpu, (uint16_t)(0xbff7 + 3 * i), (uint16_t)(TOTAL_SCORE + 2 * i));
    StzAbs(cpu, 0xc003, 0xbe);
    StzAbs(cpu, 0xc006, DEMO_RUNNING);
    GUEST_CALL(JslGuest(cpu, 0xc009, 0x80b5d6));   /* KdcHleSoundSilence */
    GUEST_CALL(JslGuest(cpu, 0xc00d, 0x80b5f1));   /* KdcHleVolumeFull */
    LdaImm(cpu, 0xc011, 1);
    GUEST_CALL(JslGuest(cpu, 0xc014, 0x80b651));   /* KdcHleSoundBankLoad */
    Sep(cpu, 0xc018, 0x20);
    LdaImm(cpu, 0xc01a, 0xff);
    StaAbs(cpu, 0xc01c, FADE_TARGET);
    StzAbs(cpu, 0xc01f, FADE_STEP);
    Rep(cpu, 0xc022, 0x20);
    return Rtl(cpu, 0xc024);
}

/* $80:F102: The rest of the boot, after $80:F0FF has loaded the address of the first
 * context. A long jump to that context comes back here and starts the game anew with a dark
 * screen; the second context, $16CF, leads to the title screen. Goes on at $80:F120. */
static RecompReturn MenuContextSave(CpuState *cpu) {
    /* Nonzero: a long jump came back here, from a soft reset. */
    GUEST_CALL(JslGuest(cpu, 0xf102, 0x80841a));   /* KdcHleContextSave */
    if (!Beq(cpu, 0xf106)) {
        StzAbs(cpu, 0xf108, RESET_ALLOWED);
        GUEST_CALL(JslBody(cpu, 0xf10b, 0x80, ScreenBlank));
        GUEST_CALL(JslBody(cpu, 0xf10f, 0x80, GameInitializeAgain));
    }
    /* The way back to the title screen. */
    LdaImm(cpu, 0xf113, CONTEXT_COURSE);
    GUEST_CALL(JslGuest(cpu, 0xf116, 0x80841a));   /* KdcHleContextSave */
    if (Beq(cpu, 0xf11a)) return JumpAway(cpu, 0x80f120);
    GUEST_CALL(JslBody(cpu, 0xf11c, 0x80, ScreenBlank));
    return JumpAway(cpu, 0x80f120);
}

/* $80:F124: Check the save files, turn the NMI on, and allow the soft reset. Goes on with
 * the title screen at $80:F141. */
static RecompReturn TitlePrepare(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xf124, 0x81, SaveFilesCheck));
    Sep(cpu, 0xf128, 0x20);
    Pha(cpu, 0xf12a);
    LdaAbs(cpu, 0xf12b, DISPLAY_SHADOW);
    OraImm(cpu, 0xf12e, NMI_AND_PADS_ON);
    StaAbs(cpu, 0xf130, DISPLAY_SHADOW);
    StaLong(cpu, 0xf133, NMITIMEN);
    Pla(cpu, 0xf137);
    Rep(cpu, 0xf138, 0x20);
    JSL_AWAY(0xf13a, 0x8084ba);   /* KdcHleBlankWaitLong */
    IncAbs(cpu, 0xf13e, RESET_ALLOWED);
    return JumpAway(cpu, 0x80f141);
    }
}

/* $80:F145: Do what was chosen at the title screen: a dance, a lesson, a demo, or a new
 * game. The lessons come back to their menu after each one. */
static RecompReturn TitleChoiceRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* A dance from the dance menu. */
    LdaAbs(cpu, 0xf145, DANCE_CHOSEN);
    if (!Beq(cpu, 0xf148)) {
        JSL_AWAY(0xf14a, 0x83befe);   /* AwardSceneFromMenu */
        Bra(cpu, 0xf14e);
        return JumpAway(cpu, 0x80f120);
    }
    /* Neither a lesson nor a demo: a new game. */
    LdaAbs(cpu, 0xf150, LESSON);
    if (!Bne(cpu, 0xf153)) {
        LdaAbs(cpu, 0xf155, DEMO);
        if (Bne(cpu, 0xf158)) return JumpAway(cpu, 0x80f15d);
        JmpAbs(cpu, 0xf15a);
        return GameStart(cpu);
    }
    /* A lesson that ends jumps back here, to the menu of the lessons. */
    LdaImm(cpu, 0xf16b, CONTEXT_COURSE);
    GUEST_CALL(JslGuest(cpu, 0xf16e, 0x80841a));   /* KdcHleContextSave */
    if (!Beq(cpu, 0xf172)) {
        GUEST_CALL(JslBody(cpu, 0xf174, 0x80, ScreenBlank));
    }
    JSL_AWAY(0xf178, 0x82f5ba);   /* LessonSelect */
    if (!Bcs(cpu, 0xf17c)) {
        JmpAbs(cpu, 0xf17e);
        return JumpAway(cpu, 0x80f0ff);
    }
    /* A lesson plays like a demo, with its own recording. */
    IncAbs(cpu, 0xf181, DEMO);
    GUEST_CALL(JslBody(cpu, 0xf184, 0x80, GameStateReset));
    GUEST_CALL(JslBody(cpu, 0xf188, 0x83, DemoStartLesson));
    Bra(cpu, 0xf18c);
    return DemoHoleStart(cpu);
    }
}

/* $80:F18E: Start the next demo for a title screen that nobody touched. */
static RecompReturn DemoRun(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xf18e, 0x80, GameStateReset));
    GUEST_CALL(JslBody(cpu, 0xf192, 0x83, DemoStartNext));
    return DemoHoleStart(cpu);
}

/* $80:F196: Set up the hole of a demo or lesson, whose recording has been started, with a
 * built-in portrait and the DEMO sign or the task of the lesson's text. Goes on in HoleRun. */
static RecompReturn DemoHoleStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Portrait, order of play, floor, pictures, balls and objects, as for any hole. */
    LdaImm(cpu, 0xf196, 0);
    GUEST_CALL(JslBody(cpu, 0xf199, 0x80, BuiltInPictureLoad));
    GUEST_CALL(JslBody(cpu, 0xf19d, 0x80, TurnSetFirst));
    JSL_AWAY(0xf1a1, 0x80c15f);   /* HoleSetup */
    GUEST_CALL(JslBody(cpu, 0xf1a5, 0x80, LastHoleCheck));
    JSL_AWAY(0xf1a9, 0x80c307);   /* HoleGraphicsLoad */
    GUEST_CALL(JslBody(cpu, 0xf1ad, 0x80, HoleBallsPlace));
    JSL_AWAY(0xf1b1, 0x80c459);   /* HoleObjectsBuild */
    /* The sign DEMO, unless something suppresses it. Nothing that was found writes this
     * word. */
    LdaAbs(cpu, 0xf1b5, 0xedef);
    if (!Bne(cpu, 0xf1b8)) {
        GUEST_CALL(CreateTask(cpu, 0xf1ba, TASK_DEMO_PAD));
        LdaImm(cpu, 0xf1c1, GRAPHICS_DEMO_SIGN);
        JSL_AWAY(0xf1c4, 0x80ce45);   /* GraphicsLoad */
    }
    /* A lesson has its text. */
    LdaAbs(cpu, 0xf1c8, LESSON);
    if (!Beq(cpu, 0xf1cb)) {
        GUEST_CALL(CreateTask(cpu, 0xf1cd, TASK_LESSON_SCRIPT));
    }
    JSL_AWAY(0xf1d4, 0x80c490);   /* HoleViewOpen */
    JmpAbs(cpu, 0xf1d8);
    return HoleRun(cpu);
    }
}

/* $80:F1DB: Start a new game with one or two players. Goes on at $80:F1DF. */
static RecompReturn GameStart(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xf1db, 0x80, GameStateReset));
    return JumpAway(cpu, 0x80f1df);
}

/* $80:F1E3: Let one player choose a file, then go on with the course selection. */
static RecompReturn GameFileChoose(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xf1e3, 0x81fbf5);   /* FileScreen */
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
        GUEST_CALL(JslGuest(cpu, 0xf1ea, 0x80841a));   /* KdcHleContextSave */
        if (!Beq(cpu, 0xf1ee)) {
            GUEST_CALL(JslBody(cpu, 0xf1f0, 0x80, PlayersRestock));
            GUEST_CALL(JslBody(cpu, 0xf1f4, 0x80, ScreenBlank));
        }
        /* Erase damaged files, and reset the state of a course. */
        GUEST_CALL(JslBody(cpu, 0xf1f8, 0x81, SaveChecksumsTest));
        GUEST_CALL(JslBody(cpu, 0xf1fc, 0x80, CourseStateReset));
    at_f200:
        /* Choose the course. The player may go back to the start instead. */
        JSL_AWAY(0xf200, 0x83d518);
        LdaAbs(cpu, 0xf204, COURSE_NOT_CHOSEN);
        if (Bne(cpu, 0xf207)) return GameStart(cpu);
        LdaAbs(cpu, 0xf209, TWO_PLAYER);
        if (Bne(cpu, 0xf20c)) break;
        /* One player at the eighth place: the final battle. After it the ending or the game
         * over screens have run. */
        LdaAbs(cpu, 0xf20e, COURSE_MAP_COURSE);
        CmpImm(cpu, 0xf211, FINAL_BATTLE_PLACE);
        if (Bne(cpu, 0xf214)) break;
        JSL_AWAY(0xf216, 0x87e767);   /* BattleRun */
        JSL_AWAY(0xf21a, 0x83d856);   /* GameOver */
        LdaAbs(cpu, 0xf21e, GAME_OVER_CHOICE);
        if (!Beq(cpu, 0xf221)) {
            JmpAbs(cpu, 0xf223);
            return JumpAway(cpu, 0x80f120);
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
        JSL_AWAY(0xf239, 0x83db41);   /* OrderAndHandicapScreen */
        if (Bcs(cpu, 0xf23d)) goto at_f200;
    }
    /* The intro of the course, and the portrait. */
    JSL_AWAY(0xf23f, 0x86fc95);
    GUEST_CALL(JslBody(cpu, 0xf243, 0x80, MemberPictureLoad));
    LdaAbs(cpu, 0xf247, TWO_PLAYER);
    if (Bne(cpu, 0xf24a)) return JumpAway(cpu, 0x80f256);
    /* One more play of this course in the file. */
    GUEST_CALL(JslBody(cpu, 0xf24c, 0x81, SaveChecksumsTest));
    GUEST_CALL(JslBody(cpu, 0xf250, 0x81, SaveCountPlay));
    Bra(cpu, 0xf254);
    return JumpAway(cpu, 0x80f256);
    }
}

/* $80:F25A: Load the floor and the pictures of the hole. Goes on at $80:F266. */
static RecompReturn HoleLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xf25a, 0x80c15f);   /* HoleSetup */
    GUEST_CALL(JslBody(cpu, 0xf25e, 0x80, LastHoleCheck));
    JSL_AWAY(0xf262, 0x80c307);   /* HoleGraphicsLoad */
    return JumpAway(cpu, 0x80f266);
    }
}

/* $80:F26A: Build the objects of the hole and open the view, then go on in HoleRun. */
static RecompReturn HoleBuildAndRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xf26a, 0x80c459);   /* HoleObjectsBuild */
    StzAbs(cpu, 0xf26e, 0x389a);
    StzAbs(cpu, 0xf271, 0x389c);
    JSL_AWAY(0xf274, 0x80c490);   /* HoleViewOpen */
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
            JSL_AWAY(0xf280, 0x82b0c1);   /* HoleOpen */
            JSL_AWAY(0xf284, 0x80845f);   /* KdcHleFrameWaitLong */
            /* The ball fell off with the last shot: bring it back. It can land in the cup,
             * which ends the hole. */
            LdaAbs(cpu, 0xf288, PLAYER_FELL_OUT);
            AndImm(cpu, 0xf28b, 1);
            if (!Beq(cpu, 0xf28e)) {
                LdaImm(cpu, 0xf290, 0);
                JSL_AWAY(0xf293, 0x839589);   /* BallReturnRun */
                LdaAbs(cpu, 0xf297, SINKING);
                if (!Beq(cpu, 0xf29a)) {
                    LdaAbs(cpu, 0xf29c, TURN);
                    StaAbs(cpu, 0xf29f, HOLE_WINNER);
                    JmpAbs(cpu, 0xf2a2);
                    return JumpAway(cpu, 0x80f48c);
                }
            }
            /* The words before the first shot; then the turn. */
            JSL_AWAY(0xf2a5, 0x82b271);   /* FirstShotIntro */
            StzAbs(cpu, 0xf2a9, SPRITES_HELD);
            JSL_AWAY(0xf2ac, 0x80c79a);   /* TurnStartTired */
            JmpAbs(cpu, 0xf2b0);
            goto at_f30f;
        }
        /* Two players. Show the hole with the figure of the player who waits. */
        JSL_AWAY(0xf2b3, 0x82b0c1);   /* HoleOpen */
        JSL_AWAY(0xf2b7, 0x80845f);   /* KdcHleFrameWaitLong */
        GUEST_CALL(JslBody(cpu, 0xf2bb, 0x80, WaitingPlayerReset));
        JSL_AWAY(0xf2bf, 0x82b271);   /* FirstShotIntro */
        StzAbs(cpu, 0xf2c3, SPRITES_HELD);
        for (;;) {
            /* Can the player on turn play? */
            JSL_AWAY(0xf2c6, 0x80c75a);   /* TurnStart */
            if (Bcs(cpu, 0xf2ca)) break;
            /* No: the turn goes to the other one. */
            LdaAbs(cpu, 0xf2cc, WAITING_INDEX);
            LdxAbs(cpu, 0xf2cf, TURN);
            StaAbs(cpu, 0xf2d2, TURN);
            AslA(cpu, 0xf2d5);
            StaAbs(cpu, 0xf2d6, PLAYER_WORD);
            Txa(cpu, 0xf2d9);
            StaAbs(cpu, 0xf2da, WAITING_INDEX);
            AslA(cpu, 0xf2dd);
            StaAbs(cpu, 0xf2de, ACTIVE_PLAYER);
            /* The arrow in his colors, and the camera to his ball. */
            LdaImm(cpu, 0xf2e1, GRAPHICS_ARROW);
            JSL_AWAY(0xf2e4, 0x80ce45);   /* GraphicsLoad */
            do {
                JSL_AWAY(0xf2e8, 0x808f78);   /* WaitForFrame */
                LdyAbs(cpu, 0xf2ec, PLAYER_WORD);
                LdaAbsY(cpu, 0xf2ef, BALL_COURSE_X);
                LdxAbsY(cpu, 0xf2f2, BALL_COURSE_Y);
                GUEST_CALL(JslGuest(cpu, 0xf2f5, 0x81ba8a));   /* KdcHleCameraEase */
            } while (Beq(cpu, 0xf2f9));
            GUEST_CALL(JslBody(cpu, 0xf2fb, 0x82, TurnBallShow));
            Bra(cpu, 0xf2ff);
        }
        /* A ball that was brought back can have landed in the cup. */
        LdaAbs(cpu, 0xf301, SINKING);
        if (!Beq(cpu, 0xf304)) {
            LdaAbs(cpu, 0xf306, TURN);
            StaAbs(cpu, 0xf309, HOLE_WINNER);
            JmpAbs(cpu, 0xf30c);
            return JumpAway(cpu, 0x80f48c);
        }
    at_f30f:
        /* The shot, for one and two players. Count it and clear the last one. */
        GUEST_CALL(JslBody(cpu, 0xf30f, 0x80, TurnCountAndPrepare));
        StzAbs(cpu, 0xf313, SPIN_DELAY);
        for (;;) {
            /* Wait until nothing on the course holds up the shot. */
            LdaAbs(cpu, 0xf316, SHOT_HOLD);
            if (Beq(cpu, 0xf319)) break;
            JSL_AWAY(0xf31b, 0x808f78);   /* WaitForFrame */
            Bra(cpu, 0xf31f);
        }
        do {
            /* Aim, then let the power meter run. A negative answer means back to aiming. */
            JSL_AWAY(0xf321, 0x80c5f1);   /* TurnAimOpen */
            JSL_AWAY(0xf325, 0x81a619);
            LdaImm(cpu, 0xf329, 2);
            JSL_AWAY(0xf32c, 0x808fb6);   /* WaitFrames */
            GUEST_CALL(JslGuest(cpu, 0xf330, 0x81be7a));   /* KdcHleAimShotStart */
            do {
                JSL_AWAY(0xf334, 0x808f78);   /* WaitForFrame */
                LdyAbs(cpu, 0xf338, SHOT_TASK);
                LdaAbsY(cpu, 0xf33b, TASK_WORD_B);
            } while (Beq(cpu, 0xf33e));
        } while (Bmi(cpu, 0xf340));
        /* Keep loft, aim and spin for the player's next turn. */
        LdxAbs(cpu, 0xf342, PLAYER_WORD);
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
            GUEST_CALL(JslBody(cpu, 0xf365, 0x82, ReturnPointsSave));
            GUEST_CALL(JslBody(cpu, 0xf369, 0x80, ShotBallPrepare));
            JSL_AWAY(0xf36d, 0x82bfbc);   /* ShotRun */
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
                if (Beq(cpu, 0xf385)) goto at_f39f;
                LdaAbs(cpu, 0xf387, LIVES);
                if (!Bne(cpu, 0xf38a)) {
                    JmpAbs(cpu, 0xf38c);
                    break;
                }
                JSL_AWAY(0xf38f, 0x80f830);   /* FallEnergyLost */
                LdxAbs(cpu, 0xf393, PLAYER_WORD);
                JSL_AWAY(0xf396, 0x80f59a);   /* FallScreenLeave */
                Bra(cpu, 0xf39a);
            } else {
                JmpAbs(cpu, 0xf39c);
                return JumpAway(cpu, 0x80f48c);
            at_f39f:
                /* The ball lies on the course. Without energy, a life is lost. */
                LdaImm(cpu, 0xf39f, 0x1e);
                JSL_AWAY(0xf3a2, 0x808fb6);   /* WaitFrames */
                SetAbs(cpu, 0xf3a6, PLAYER_LOFT, LOFT_NOT_CHOSEN);
                LdaAbs(cpu, 0xf3ac, PLAYER_ENERGY);
                if (!Bne(cpu, 0xf3af)) {
                    JSL_AWAY(0xf3b1, 0x82e1ee);   /* LifeLost */
                    LdaAbs(cpu, 0xf3b5, LIVES);
                    if (!Bne(cpu, 0xf3b8)) {
                        JmpAbs(cpu, 0xf3ba);
                        break;
                    }
                    JSL_AWAY(0xf3bd, 0x80f85c);   /* LifeSpend */
                    StzAbs(cpu, 0xf3c1, PLAYER_ABILITY);
                }
            }
            /* The next turn does not start with the words of a first shot. */
            SetAbs(cpu, 0xf3c4, PLAYER_MISSES, 1);
            StzAbs(cpu, 0xf3ca, SHOT_STARTED);
            JSL_AWAY(0xf3cd, 0x808f5b);
            JmpAbs(cpu, 0xf3d1);
            continue;
        }
        /* Two players: the same. */
        GUEST_CALL(JslBody(cpu, 0xf3d4, 0x82, ReturnPointsSave));
        GUEST_CALL(JslBody(cpu, 0xf3d8, 0x80, ShotBallPrepare));
        JSL_AWAY(0xf3dc, 0x82bfbc);   /* ShotRun */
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
            if (Beq(cpu, 0xf3fd)) goto at_f429;
            JSL_AWAY(0xf3ff, 0x80f59a);   /* FallScreenLeave */
            Bra(cpu, 0xf403);
        } else {
            /* In the cup. If only one ball sank, show the figure of the other one, if it is
             * visible. */
            LdxAbs(cpu, 0xf405, ACTIVE_PLAYER);
            LdaAbsX(cpu, 0xf408, PLAYER_SINKING);
            if (!Beq(cpu, 0xf40b)) {
                LdxAbs(cpu, 0xf40d, PLAYER_WORD);
                LdaAbsX(cpu, 0xf410, PLAYER_SINKING);
                if (Bne(cpu, 0xf413)) {
                    JmpAbs(cpu, 0xf426);
                    return JumpAway(cpu, 0x80f48c);
                }
            }
            LdaAbsX(cpu, 0xf415, ACTOR_POSE);
            if (!Bmi(cpu, 0xf418)) {
                SetAbsX(cpu, 0xf41a, PLAYER_POSE, POSE_WAITING);
                SetAbsX(cpu, 0xf420, ACTOR_POSE, 0);
            }
            JmpAbs(cpu, 0xf426);
            return JumpAway(cpu, 0x80f48c);
        at_f429:
            /* Both lie on the course: the next aim starts without a chosen loft. */
            LdaImm(cpu, 0xf429, 0x1e);
            JSL_AWAY(0xf42c, 0x808fb6);   /* WaitFrames */
            LdxAbs(cpu, 0xf430, PLAYER_WORD);
            SetAbsX(cpu, 0xf433, PLAYER_LOFT, LOFT_NOT_CHOSEN);
            LdxAbs(cpu, 0xf439, ACTIVE_PLAYER);
            SetAbsX(cpu, 0xf43c, PLAYER_LOFT, LOFT_NOT_CHOSEN);
        }
        /* The other player's turn. */
        LdxAbs(cpu, 0xf442, PLAYER_WORD);
        IncAbsX(cpu, 0xf445, PLAYER_MISSES);
        StzAbs(cpu, 0xf448, SHOT_STARTED);
        JSL_AWAY(0xf44b, 0x808f5b);
        GUEST_CALL(JslBody(cpu, 0xf44f, 0x80, TurnSwap));
        JmpAbs(cpu, 0xf453);
    }
    /* Game over. If the check of the program failed, erase the save memory. */
    LdxAbs(cpu, 0xf456, PLAYER_WORD);
    IncAbs(cpu, 0xf459, PLAYER_MISSES);
    LdaAbs(cpu, 0xf45c, ROM_CHECK);
    if (!Beq(cpu, 0xf45f)) {
        LdxImm(cpu, 0xf461, 0x1ffe);
        LdaImm(cpu, 0xf464, 0);
        do {
            StaLongX(cpu, 0xf467, 0x700000);
            Dex(cpu, 0xf46b);
            Dex(cpu, 0xf46c);
        } while (Bpl(cpu, 0xf46d));
    }
    /* The screens of the game over: back to the title, or on with new lives. */
    JSL_AWAY(0xf46f, 0x808ffe);   /* CourseFadeOut */
    GUEST_CALL(JslGuest(cpu, 0xf473, 0x80b5d6));   /* KdcHleSoundSilence */
    JSL_AWAY(0xf477, 0x83d856);   /* GameOver */
    LdaAbs(cpu, 0xf47b, GAME_OVER_CHOICE);
    if (!Beq(cpu, 0xf47e)) {
        JmpAbs(cpu, 0xf480);
        return JumpAway(cpu, 0x80f120);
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
    JSL_AWAY(0xf495, 0x80d2fe);   /* PaletteLoad */
    /* A demo or a lesson: stop its recording, wait a moment and go back. */
    LdaAbs(cpu, 0xf499, DEMO);
    if (!Beq(cpu, 0xf49c)) {
        GUEST_CALL(JslBody(cpu, 0xf49e, 0x83, DemoPause));
        IncAbs(cpu, 0xf4a2, CUP_OPEN);
        LdaAbs(cpu, 0xf4a5, LESSON);
        if (!Bne(cpu, 0xf4a8)) {
            LdaImm(cpu, 0xf4aa, 0x1e);
            JSL_AWAY(0xf4ad, 0x808fb6);   /* WaitFrames */
            JmpLong(cpu, 0xf4b1, 0x83);
            return JumpAway(cpu, 0x83db02);
        }
        LdaImm(cpu, 0xf4b5, 0xf);
        JSL_AWAY(0xf4b8, 0x808fb6);   /* WaitFrames */
        JSL_AWAY(0xf4bc, 0x808fd8);   /* ScreenFadeOut */
        JmpLong(cpu, 0xf4c0, 0x83);
        return JumpAway(cpu, 0x83db02);
    }
    /* Show the cup, store the score, and mark the course as finished in the file. */
    GUEST_CALL(JslBody(cpu, 0xf4c4, 0x80, CupBallOrder));
    JSL_AWAY(0xf4c8, 0x83c8a0);   /* CupCameraGoTo */
    GUEST_CALL(JslGuest(cpu, 0xf4cc, 0x83d4f6));   /* KdcHleScoreStore */
    GUEST_CALL(JslBody(cpu, 0xf4d0, 0x81, SaveChecksumsTest));
    GUEST_CALL(JslBody(cpu, 0xf4d4, 0x81, SaveCourseFinished));
    /* Stars, energy and lives that the hole gave. */
    JSR_AWAY(0xf4d8, 0x80f5e5);   /* HoleRewardsCount */
    GUEST_CALL(JslGuest(cpu, 0xf4db, 0x83d4f6));   /* KdcHleScoreStore */
    LdaAbs(cpu, 0xf4df, ON_LAST_HOLE);
    if (!Bne(cpu, 0xf4e2)) {
        /* Not the last hole: the winner leaves, the score card appears, and the next hole is
         * loaded. */
        JSL_AWAY(0xf4e4, 0x83c745);   /* CupSceneLeave */
        JSL_AWAY(0xf4e8, 0x82b141);   /* ScreenLeave */
        JSL_AWAY(0xf4ec, 0x83d3ed);   /* ScoreCardAfterHole */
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
        return JumpAway(cpu, 0x80f256);
    }
    /* The last hole: the card with the total. */
    JSL_AWAY(0xf509, 0x83c787);   /* CupSceneLeaveCourse */
    JSL_AWAY(0xf50d, 0x83c9ff);   /* ScoreCardAfterCourse */
    JSL_AWAY(0xf511, 0x808fd8);   /* ScreenFadeOut */
    /* One player: the ceremony, what the course unlocked, and the page of records. */
    LdaAbs(cpu, 0xf515, TWO_PLAYER);
    if (!Bne(cpu, 0xf518)) {
        SetAbs(cpu, 0xf51a, MATCH_LEAD, 0);
        AslA(cpu, 0xf520);
        StaAbs(cpu, 0xf521, MATCH_LEAD_WORD);
        JSL_AWAY(0xf524, 0x83bf57);   /* AwardScene */
        JSL_AWAY(0xf528, 0x83f985);   /* UnlockMessageCheck */
        JSL_AWAY(0xf52c, 0x81fc45);   /* RecordScreenAfterCourse */
        JSL_AWAY(0xf530, 0x808fd8);   /* ScreenFadeOut */
        GUEST_CALL(PlayMusic(cpu, 0xf534, 0x0));
        JmpAbs(cpu, 0xf53b);
        return CourseChooseAndStart(cpu);
    }
    /* Two players: count the match, then the ceremony. */
    GUEST_CALL(JslBody(cpu, 0xf53e, 0x80, MatchWinnerCount));
    StaAbs(cpu, 0xf542, MATCH_LEAD);
    AslA(cpu, 0xf545);
    StaAbs(cpu, 0xf546, MATCH_LEAD_WORD);
    JSL_AWAY(0xf549, 0x83bf57);   /* AwardScene */
    JSL_AWAY(0xf54d, 0x808fd8);   /* ScreenFadeOut */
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
            LdaAbsY(cpu, 0xf576, TASK_Y);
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
    JSL_AWAY(0xf59a, 0x82b141);   /* ScreenLeave */
    LdxAbs(cpu, 0xf59e, PLAYER_WORD);
    GUEST_CALL(JsrBody(cpu, 0xf5a1, FallenBallRestore));
    LdxAbs(cpu, 0xf5a4, ACTIVE_PLAYER);
    GUEST_CALL(JsrBody(cpu, 0xf5a7, FallenBallRestore));
    GUEST_CALL(JslGuest(cpu, 0xf5aa, 0x83af82));   /* KdcHleAimStatusHide */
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
        GUEST_CALL(JslBody(cpu, 0xf5d9, 0x82, ReturnPointsLoad));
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
    JSL_AWAY(0xf5e8, 0x808fb6);   /* WaitFrames */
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
            GUEST_CALL(JslGuest(cpu, 0xf608, 0x82af90));   /* KdcHleFloorTasks5E */
        }
        JSL_AWAY(0xf60c, 0x83d2ab);   /* HoleInOneScene */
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
        JSL_AWAY(0xf630, 0x83ae80);   /* StatusBarText */
        GUEST_CALL(JslGuest(cpu, 0xf634, 0x83aeeb));   /* KdcHleAimStatusShow */
        GUEST_CALL(JslGuest(cpu, 0xf638, 0x80b5f1));   /* KdcHleVolumeFull */
        /* Numbers from 12 on are faces for the portrait, not abilities. */
        SetAbs(cpu, 0xf63c, PLAYER_ABILITY, FACE_HOLE_WON);
        LdaImm(cpu, 0xf642, 0x3c);
        JSL_AWAY(0xf645, 0x808fb6);   /* WaitFrames */
        LdaAbs(cpu, 0xf649, ROM_CHECK);
        if (!Beq(cpu, 0xf64c)) {
            JmpAbs(cpu, 0xf64e);
            goto at_f6b6;
        }
        /* Energy for finishing the hole. If the check of the program failed, there is none. */
        LdxImm(cpu, 0xf651, 0);
        LdaLong(cpu, 0xf654, SOLO_REWARD_ENERGY);
        AndImm(cpu, 0xf658, 0xff);
        Bra(cpu, 0xf65b);
        goto at_f69c;
    }
    /* Two players: music, and both totals count up. */
    JSL_AWAY(0xf65d, 0x83ae80);   /* StatusBarText */
    GUEST_CALL(JslGuest(cpu, 0xf661, 0x83aeeb));   /* KdcHleAimStatusShow */
    GUEST_CALL(PlayMusic(cpu, 0xf665, SONG_STARS_COUNT));
    GUEST_CALL(JslGuest(cpu, 0xf66c, 0x80b5f1));   /* KdcHleVolumeFull */
    LdaImm(cpu, 0xf670, 0x3c);
    JSL_AWAY(0xf673, 0x808fb6);   /* WaitFrames */
    SetAbs(cpu, 0xf677, PLAYER_ABILITY, FACE_HOLE_WON);
    StaAbs(cpu, 0xf67d, PLAYER_2_ABILITY);
    JSL_AWAY(0xf680, 0x83b0b1);   /* StarsCount */
    LdaImm(cpu, 0xf684, 0xa);
    JSL_AWAY(0xf687, 0x808fb6);   /* WaitFrames */
    /* The winner gets energy. */
    LdaAbs(cpu, 0xf68b, HOLE_WINNER);
    AslA(cpu, 0xf68e);
    Tax(cpu, 0xf68f);
    LdaAbs(cpu, 0xf690, ROM_CHECK);
    if (!Bne(cpu, 0xf693)) {
        LdaLong(cpu, 0xf695, WINNER_REWARD_ENERGY);
        AndImm(cpu, 0xf699, 0xff);
        do {
        at_f69c:
            /* Point by point, with a sound. */
            Pha(cpu, 0xf69c);
            Phx(cpu, 0xf69d);
            GUEST_CALL(JslBody(cpu, 0xf69e, 0x83, EnergyGain));
            JSL_AWAY(0xf6a2, 0x83ae80);   /* StatusBarText */
            GUEST_CALL(JslGuest(cpu, 0xf6a6, 0x83aeeb));   /* KdcHleAimStatusShow */
            LdaImm(cpu, 0xf6aa, 0x10);
            JSL_AWAY(0xf6ad, 0x808fb6);   /* WaitFrames */
            Plx(cpu, 0xf6b1);
            Pla(cpu, 0xf6b2);
            DecA(cpu, 0xf6b3);
        } while (Bne(cpu, 0xf6b4));
    }
at_f6b6:
    /* The portraits show joy or grief. */
    LdxImm(cpu, 0xf6b6, 0);
    JSL_AWAY(0xf6b9, 0x83b12a);   /* PortraitReactionsRun */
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
    GUEST_CALL(JslBody(cpu, 0xf6e7, 0x81, PictureExpand));
    /* Reduce it in place. */
    SetDp(cpu, 0xf6eb, PICTURE_SOURCE, PICTURE_ADDRESS);
    StaDp(cpu, 0xf6f0, PICTURE_TARGET);
    SetDp(cpu, 0xf6f2, PICTURE_SOURCE_BANK, 0x7e);
    StaDp(cpu, 0xf6f7, PICTURE_TARGET_BANK);
    GUEST_CALL(JslBody(cpu, 0xf6f9, 0x81, PictureToFourColors));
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
    GUEST_CALL(JslBody(cpu, 0xf725, 0x81, PictureExpand));
    /* Reduce it in place. */
    SetDp(cpu, 0xf729, PICTURE_SOURCE, PICTURE_ADDRESS);
    StaDp(cpu, 0xf72e, PICTURE_TARGET);
    SetDp(cpu, 0xf730, PICTURE_SOURCE_BANK, 0x7e);
    StaDp(cpu, 0xf735, PICTURE_SOURCE_BANK);
    JmpLong(cpu, 0xf737, 0x81);
    return PictureToFourColors(cpu);
}

/* $80:F73B: Copy the ball of the player on turn from the saved record to the live one:
 * place, picture, shadow, shot number, aim and ability. */
RecompReturn TurnBallLoad(CpuState *cpu) {
    LdxAbs(cpu, 0xf73b, PLAYER_WORD);
    /* Place of the ball in all three axes, whole and fraction. */
    for (unsigned i = 0; i < 6; ++i) {
        LdaAbsX(cpu, (uint16_t)(0xf73e + 6 * i), (uint16_t)(0xd8aa + 4 * i));
        StaAbs(cpu, (uint16_t)(0xf741 + 6 * i), (uint16_t)(0xd9f0 + 2 * i));
    }
    /* Place in the picture, drawing order and shadow. */
    LdaAbsX(cpu, 0xf762, BALL_COURSE_X);
    StaAbs(cpu, 0xf765, BALL_PICTURE_X);
    LdaAbsX(cpu, 0xf768, BALL_COURSE_Y);
    StaAbs(cpu, 0xf76b, BALL_PICTURE_Y);
    LdaAbsX(cpu, 0xf76e, PLAYER_PRIORITY);
    StaAbs(cpu, 0xf771, BALL_PRIORITY);
    LdaAbsX(cpu, 0xf774, SHADOW_X);
    StaAbs(cpu, 0xf777, 0xda66);
    LdaAbsX(cpu, 0xf77a, SHADOW_Y);
    StaAbs(cpu, 0xf77d, 0xda68);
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
    LdxAbs(cpu, 0xf79f, PLAYER_WORD);
    for (unsigned i = 0; i < 6; ++i) {
        LdaAbs(cpu, (uint16_t)(0xf7a2 + 6 * i), (uint16_t)(0xd9f0 + 2 * i));
        StaAbsX(cpu, (uint16_t)(0xf7a5 + 6 * i), (uint16_t)(0xd8aa + 4 * i));
    }
    LdaAbs(cpu, 0xf7c6, BALL_PICTURE_X);
    StaAbsX(cpu, 0xf7c9, BALL_COURSE_X);
    LdaAbs(cpu, 0xf7cc, BALL_PICTURE_Y);
    StaAbsX(cpu, 0xf7cf, BALL_COURSE_Y);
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
        LdaAbs(cpu, 0xf7fc, PLAYER_WORD);
        StaAbs(cpu, 0xf7ff, ACTIVE_PLAYER);
        /* The other one is on turn, and his ball becomes the live one. */
        LdaAbs(cpu, 0xf802, TURN);
        EorImm(cpu, 0xf805, 1);
        StaAbs(cpu, 0xf808, TURN);
        StaAbs(cpu, 0xf80b, PLAYER_INDEX);
        AslA(cpu, 0xf80e);
        StaAbs(cpu, 0xf80f, PLAYER_WORD);
        StaAbs(cpu, 0xf812, MARSHALLED_PLAYER);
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
        if (Bcs(cpu, 0xf821)) goto at_f827;
        Bra(cpu, 0xf823);
    } else {
        Inx(cpu, 0xf825);
    }
    Inx(cpu, 0xf826);
at_f827:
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
    GUEST_CALL(JslGuest(cpu, 0xf830, 0x83aeeb));   /* KdcHleAimStatusShow */
    LdaImm(cpu, 0xf834, 0x1e);
    JSL_AWAY(0xf837, 0x808fb6);   /* WaitFrames */
    /* All energy is gone. */
    StzAbs(cpu, 0xf83b, PLAYER_ENERGY);
    GUEST_CALL(PlayMusic(cpu, 0xf83e, SONG_FELL));
    GUEST_CALL(PlaySound(cpu, 0xf845, SOUND_ENERGY_GONE));
    JSL_AWAY(0xf84c, 0x83ae80);   /* StatusBarText */
    GUEST_CALL(JslGuest(cpu, 0xf850, 0x83aeeb));   /* KdcHleAimStatusShow */
    LdaImm(cpu, 0xf854, 0x1e);
    JSL_AWAY(0xf857, 0x808fb6);   /* WaitFrames */
    return Rtl(cpu, 0xf85b);
    }
}

/* $80:F85C: After the scene of a lost life: count one life down, let Kirby appear again in a
 * flash, and fill up his energy. */
static RecompReturn LifeSpend(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Show the lives before and after. */
    GUEST_CALL(JslGuest(cpu, 0xf85c, 0x83aeeb));   /* KdcHleAimStatusShow */
    LdaImm(cpu, 0xf860, 0x1e);
    JSL_AWAY(0xf863, 0x808fb6);   /* WaitFrames */
    JSL_AWAY(0xf867, 0x83ad0a);   /* StatusBarNumbers */
    GUEST_CALL(JslGuest(cpu, 0xf86b, 0x83aeeb));   /* KdcHleAimStatusShow */
    LdaImm(cpu, 0xf86f, 0x1e);
    JSL_AWAY(0xf872, 0x808fb6);   /* WaitFrames */
    DecAbs(cpu, 0xf876, LIVES);
    GUEST_CALL(PlaySound(cpu, 0xf879, SOUND_LIFE_SPENT));
    LdaImm(cpu, 0xf880, GRAPHICS_KIRBY_APPEARS);
    JSL_AWAY(0xf883, 0x80ce45);   /* GraphicsLoad */
    /* Kirby appears again at his ball. */
    LdaImm(cpu, 0xf887, 0x1e);
    JSL_AWAY(0xf88a, 0x808fb6);   /* WaitFrames */
    LdaImm(cpu, 0xf88e, TASK_KIRBY_APPEARS);
    GUEST_CALL(JslGuest(cpu, 0xf891, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdaAbs(cpu, 0xf895, PLAYER_WORD);
    StaAbsY(cpu, 0xf898, TASK_PLAYER);
    GUEST_CALL(PlaySound(cpu, 0xf89b, SOUND_KIRBY_APPEARS));
    LdaImm(cpu, 0xf8a2, 0x1a);
    JSL_AWAY(0xf8a5, 0x808fb6);   /* WaitFrames */
    /* Ball and shadow are visible again. */
    SetAbs(cpu, 0xf8a9, ACTOR_POSE, 0);
    SetAbs(cpu, 0xf8af, SHADOW_POSE, 0);
    JSL_AWAY(0xf8b5, 0x80f8da);   /* EnergyFill */
    LdaImm(cpu, 0xf8b9, 0x1e);
    JSL_AWAY(0xf8bc, 0x808fb6);   /* WaitFrames */
    GUEST_CALL(JslGuest(cpu, 0xf8c0, 0x83af82));   /* KdcHleAimStatusHide */
    return Rtl(cpu, 0xf8c4);
    }
}

/* $80:F8C5: Used while a fallen ball is brought back: count one life down with a sound and
 * go on in EnergyFill. */
static RecompReturn LifeSpendAtReturn(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslGuest(cpu, 0xf8c5, 0x83aeeb));   /* KdcHleAimStatusShow */
    LdaImm(cpu, 0xf8c9, 0x1e);
    JSL_AWAY(0xf8cc, 0x808fb6);   /* WaitFrames */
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
        JSL_AWAY(0xf8e1, 0x808fb6);   /* WaitFrames */
        LdxImm(cpu, 0xf8e5, 0);
        GUEST_CALL(JslBody(cpu, 0xf8e8, 0x83, EnergyGain));
        JSL_AWAY(0xf8ec, 0x83ae80);   /* StatusBarText */
        GUEST_CALL(JslGuest(cpu, 0xf8f0, 0x83aeeb));   /* KdcHleAimStatusShow */
        Pla(cpu, 0xf8f4);
        DecA(cpu, 0xf8f5);
    } while (Bne(cpu, 0xf8f6));
    return Rtl(cpu, 0xf8f8);
    }
}

/* $80:F8F9: Give each player without energy the mark that shows it, once. */
RecompReturn NoEnergyMarksUpdate(CpuState *cpu) {
    LdxAbs(cpu, 0xf8f9, PLAYER_WORD);
    GUEST_CALL(JsrBody(cpu, 0xf8fc, NoEnergyMarkUpdate));
    LdxAbs(cpu, 0xf8ff, ACTIVE_PLAYER);
    GUEST_CALL(JsrBody(cpu, 0xf902, NoEnergyMarkUpdate));
    return Rtl(cpu, 0xf905);
}

/* $80:F906: X = player word. Create the mark over the ball if this player has no energy, was
 * not knocked out and is on the course, and has no mark yet. With energy, forget the mark. */
static RecompReturn NoEnergyMarkUpdate(CpuState *cpu) {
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
                GUEST_CALL(JslGuest(cpu, 0xf922, 0x80e4f2));   /* KdcHleTaskCreateWorld */
                Pla(cpu, 0xf926);
                StaAbsY(cpu, 0xf927, TASK_WORD_B);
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
        GUEST_CALL(JslBody(cpu, 0xf944, 0x83, CourseMapSkyCommit));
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
