/* The screen before a two-player match, $83:DB41-$83:DFBF: dice for who starts, then the
 * handicaps.
 *
 * Each player stops his die (task $B, src/decomp_order_roll.c) with START or A, or it stops
 * after five seconds; the higher number starts, a tie rolls again. Then both players set
 * their own column of three handicaps, 0 to 2, at the same time: power, guide and spin. The
 * text and number grid of the screen is drawn by the native routines around $83:DD22 and
 * $83:DE48 (src/kdc_gameflow_hle.c).
 *
 * docs/order-and-demo.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    FRAME_COUNTER = 0x4e, DISPLAY_SHADOW = 0x7d, FADE_REQUEST = 0x7f,
    BG2_SCROLL_X = 0x8a, BG2_SCROLL_Y = 0x8c, PALETTES_CHANGED = 0xa0, RANDOM_ORDER = 0x4dda,
    DRIFT_X_FRACTION = 0xecef, DRIFT_Y_FRACTION = 0xecf1, DIE_FACES = 0x83dcbc,
    DIE_TIME_VALUES = 0x83dcc2, HANDICAP_ADDRESSES = 0x83de42, HANDICAP_ROW_TILES = 0x83df06,

    /* Data without a bank: lists for the video memory and the window in $83, the tiles in
     * $8F, the tilemaps in $92, the palette in $98. */
    ORDER_TILES = 0x8000, ORDER_TILEMAPS = 0xbd26, ORDER_COLORS = 0xf2da,
    ORDER_TILE_UPLOADS = 0xdc82, ORDER_TILEMAP_UPLOADS = 0xdca3, GRID_AND_NAMES_UPLOAD = 0xdedf,
    GRID_UPLOAD = 0xdee7, ORDER_WINDOW_TABLE = 0xdfeb,

    /* Direct page. */
    CURSOR_ROW = 0x40, OLD_ROW = 0x42, STARTER_WORD = 0x44, GRID_CHANGED = 0x46,
    GRID_KEEP = 0xb8, TIMES_PLACED = 0xba,

    /* Task words. */
    DIE_PLAYER = TASK_WORD_B,       /* 0 or 2 */

    /* Values. */
    DICE = 2, ROW_EXIT = 3, HANDICAP_LEVELS = 3, HANDICAP_ROWS = 4, DIE_TIME_COUNT = 8,
    TASK_ORDER_RESULT = 0xa, TASK_ORDER_DIE = 0xb, SOUND_BACK = 0xb, ORDER_LAYOUT = 0xc,
    TASK_ORDER_PROMPT = 0xc, FULL_BRIGHTNESS = 0xf, FRAMES_BEFORE_ROLL = 0x2d,
    SOUND_CHOOSE = 0x34, FRAMES_AFTER_ORDER = 0x3c, SOUND_LEVEL = 0x46, FRAMES_AFTER_TIE = 0xb4,
    FADE_IN = 0x101, BUTTON_LEFT = 0x200, BUTTONS_LEFT_RIGHT = 0x300, BUTTON_UP = 0x800,
    PALETTE_PLAIN = 0xc00, BUTTON_START = 0x1000, BUTTONS_CONFIRM = 0x1080, PALETTE_LIT = 0x1c00,
    PALETTE_BITS_OFF = 0xe3ff,
    DRIFT_SPEED = 0x6000, BUTTON_BACK = 0x8000, BUTTONS_CONFIRM_OR_BACK = 0x9080,
    BUTTONS_CURSOR_OR_LEAVE = 0x9c80, FADE_OUT = 0xff01, NOT_YET = 0xffff,
};

static RecompReturn HandicapLevelChange(CpuState *cpu);
static RecompReturn HandicapRowHighlight(CpuState *cpu);
static RecompReturn HandicapRowPaint(CpuState *cpu);

/* $83:DB41: Build the screen, roll for the order, let the players set their handicaps and
 * fade out. Returns carry set if a player went back with B. Results: FIRST_PLAYER and the
 * six handicap levels. */
static RecompReturn OrderAndHandicapScreen(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The graphics, tilemaps and palettes of the screen. */
    GUEST_CALL(JslBody(cpu, 0xdb41, SceneReset));
    LdaImm(cpu, 0xdb45, ORDER_LAYOUT);
    GUEST_CALL(JslBody(cpu, 0xdb48, DisplayLayoutLoad));
    LdaImm(cpu, 0xdb4c, 0x8f);
    LdxImm(cpu, 0xdb4f, ORDER_TILES);
    JSL_AWAY(0xdb52, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xdb56, ORDER_TILE_UPLOADS));
    LdaImm(cpu, 0xdb5d, 0x92);
    LdxImm(cpu, 0xdb60, ORDER_TILEMAPS);
    JSL_AWAY(0xdb63, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xdb67, ORDER_TILEMAP_UPLOADS));
    LdaImm(cpu, 0xdb6e, 0x160);
    LdxImm(cpu, 0xdb71, ORDER_COLORS);
    LdyImm(cpu, 0xdb74, PALETTE);
    Phb(cpu, 0xdb77);
    Mvn(cpu, 0xdb78, 0x98, 0x00);
    Plb(cpu, 0xdb7b);
    SetAbs(cpu, 0xdb7c, PALETTES_CHANGED, 3);
    /* A window from HDMA, and color math for the layer that drifts. */
    LdaImm(cpu, 0xdb82, ORDER_WINDOW_TABLE);
    GUEST_CALL(JslGuest(cpu, 0xdb85, AT(KdcHleHdmaStageWindow1)));
    Sep(cpu, 0xdb89, 0x20);
    LdaImm(cpu, 0xdb8b, 0x17);
    StaLong(cpu, 0xdb8d, TM);
    LdaImm(cpu, 0xdb91, 0xe0);
    StaLong(cpu, 0xdb93, COLDATA);
    LdaImm(cpu, 0xdb97, 0x10);
    StaLong(cpu, 0xdb99, CGWSEL);
    LdaImm(cpu, 0xdb9d, 0xe2);
    StaLong(cpu, 0xdb9f, CGADSUB);
    Rep(cpu, 0xdba3, 0x20);
    /* Shuffle eight times for the dice into RANDOM_ORDER. */
    SetAbs(cpu, 0xdba5, RANDOM_ORDER, 0xffff);
    for (unsigned i = 0; i < 7; ++i)
        StaAbs(cpu, (uint16_t)(0xdbab + 3 * i), (uint16_t)(RANDOM_ORDER + 2 + 2 * i));
    StzDp(cpu, 0xdbc0, TIMES_PLACED);
    /* Some random numbers are skipped, by the frame counter. */
    LdaAbs(cpu, 0xdbc2, FRAME_COUNTER);
    AndImm(cpu, 0xdbc5, 0xf);
    do {
        Pha(cpu, 0xdbc8);
        GUEST_CALL(JslGuest(cpu, 0xdbc9, AT(KdcHleRandom)));
        Pla(cpu, 0xdbcd);
        DecA(cpu, 0xdbce);
    } while (Bpl(cpu, 0xdbcf));
    for (;;) {
        /* Take a random place; if it is free, put the next time there. */
        GUEST_CALL(JslGuest(cpu, 0xdbd1, AT(KdcHleRandom)));
        AndImm(cpu, 0xdbd5, 7);
        AslA(cpu, 0xdbd8);
        Tay(cpu, 0xdbd9);
        LdaAbsY(cpu, 0xdbda, RANDOM_ORDER);
        if (!Bpl(cpu, 0xdbdd)) {
            LdxDp(cpu, 0xdbdf, TIMES_PLACED);
            LdaLongX(cpu, 0xdbe1, DIE_TIME_VALUES);
            AndImm(cpu, 0xdbe5, 0xff);
            StaAbsY(cpu, 0xdbe8, RANDOM_ORDER);
            LdaDp(cpu, 0xdbeb, TIMES_PLACED);
            IncA(cpu, 0xdbed);
            StaDp(cpu, 0xdbee, TIMES_PLACED);
            CmpImm(cpu, 0xdbf0, DIE_TIME_COUNT);
            if (!Bcc(cpu, 0xdbf3)) break;
        }
    }
    /* Both dice start with the same random picture. */
    GUEST_CALL(JslGuest(cpu, 0xdbf5, AT(KdcHleRandom)));
    AndImm(cpu, 0xdbf9, 7);
    Tax(cpu, 0xdbfc);
    LdaLongX(cpu, 0xdbfd, DIE_FACES);
    AndImm(cpu, 0xdc01, 0xff);
    StaAbs(cpu, 0xdc04, DIE_RESULT);
    /* The task that shows the order, and one die for each player. */
    GUEST_CALL(CreateTask(cpu, 0xdc07, TASK_ORDER_RESULT));
    LdaImm(cpu, 0xdc0e, TASK_ORDER_DIE);
    GUEST_CALL(JslGuest(cpu, 0xdc11, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xdc15, DIE_PLAYER, 0);
    LdaAbs(cpu, 0xdc1b, DIE_RESULT);
    StaAbsY(cpu, 0xdc1e, TASK_ANIMATION);
    LdaImm(cpu, 0xdc21, TASK_ORDER_DIE);
    GUEST_CALL(JslGuest(cpu, 0xdc24, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xdc28, DIE_PLAYER, PLAYER_2);
    LdaAbs(cpu, 0xdc2e, DIE_RESULT);
    StaAbsY(cpu, 0xdc31, TASK_ANIMATION);
    /* Both dice still roll; there is no result yet. */
    SetAbs(cpu, 0xdc34, DICE_ROLLING, DICE);
    StzAbs(cpu, 0xdc3a, DRIFT_X_FRACTION);
    StzAbs(cpu, 0xdc3d, DRIFT_Y_FRACTION);
    SetAbs(cpu, 0xdc40, FIRST_PLAYER, NOT_YET);
    StaAbs(cpu, 0xdc46, DIE_RESULT);
    StaAbs(cpu, 0xdc49, DIE_2_RESULT);
    /* Draw the names and levels of the handicaps, then fade in. */
    GUEST_CALL(JsrGuest(cpu, 0xdc4c, AT(KdcFlowHandicapGrid)));
    SetAbs(cpu, 0xdc4f, FADE_REQUEST, FADE_IN);
    do {
        JSR_AWAY(0xdc55, AT(OrderScreenFrame));
        LdaAbs(cpu, 0xdc58, BRIGHTNESS);
        AndImm(cpu, 0xdc5b, 0xff);
        CmpImm(cpu, 0xdc5e, FULL_BRIGHTNESS);
    } while (Bne(cpu, 0xdc61));
    /* Who starts? Then, a second later, the handicaps. */
    JSR_AWAY(0xdc63, AT(OrderRoll));
    if (!Bcs(cpu, 0xdc66)) {
        LdaImm(cpu, 0xdc68, FRAMES_AFTER_ORDER);
        JSR_AWAY(0xdc6b, AT(OrderScreenWait));
        JSR_AWAY(0xdc6e, AT(HandicapMenu));
    }
    /* Keep the carry for the caller and fade out. */
    Php(cpu, 0xdc71);
    SetAbs(cpu, 0xdc72, FADE_REQUEST, FADE_OUT);
    do {
        JSR_AWAY(0xdc78, AT(OrderScreenFrame));
        LdaAbs(cpu, 0xdc7b, DISPLAY_SHADOW);
    } while (Bpl(cpu, 0xdc7e));
    Plp(cpu, 0xdc80);
    return Rtl(cpu, 0xdc81);
    }
}

/* $83:DCCA: Let both dice roll until both players have stopped them; after a tie wait three
 * seconds and roll again. The higher number goes to FIRST_PLAYER. Returns carry set if B was
 * pressed. */
static RecompReturn OrderRoll(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        /* The task that asks to stop the dice, or tells of a tie. */
        GUEST_CALL(CreateTask(cpu, 0xdcca, TASK_ORDER_PROMPT));
        LdaImm(cpu, 0xdcd1, FRAMES_BEFORE_ROLL);
        JSR_AWAY(0xdcd4, AT(OrderScreenWait));
        /* A result of zero lets a die roll. */
        StzAbs(cpu, 0xdcd7, DIE_RESULT);
        StzAbs(cpu, 0xdcda, DIE_2_RESULT);
        do {
            /* Until both have stopped, or B. */
            JSR_AWAY(0xdcdd, AT(OrderScreenFrame));
            LdaAbs(cpu, 0xdce0, PAD_PRESSED);
            AndImm(cpu, 0xdce3, BUTTON_BACK);
            if (Bne(cpu, 0xdce6)) goto back;
            LdaAbs(cpu, 0xdce8, DICE_ROLLING);
        } while (Bne(cpu, 0xdceb));
        /* The higher number starts: 0 = player 1. */
        LdaImm(cpu, 0xdced, 0);
        LdxAbs(cpu, 0xdcf0, DIE_RESULT);
        CpxAbs(cpu, 0xdcf3, DIE_2_RESULT);
        if (!Beq(cpu, 0xdcf6)) {
            if (!Bcs(cpu, 0xdcf8)) LdaImm(cpu, 0xdcfa, 1);
            StaAbs(cpu, 0xdcfd, FIRST_PLAYER);
            Clc(cpu, 0xdd00);
            return Rts(cpu, 0xdd01);
        }
        /* A tie: after three seconds both again. */
        LdaImm(cpu, 0xdd02, FRAMES_AFTER_TIE);
        JSR_AWAY(0xdd05, AT(OrderScreenWait));
        SetAbs(cpu, 0xdd08, DIE_RESULT, NOT_YET);
        StaAbs(cpu, 0xdd0e, DIE_2_RESULT);
        SetAbs(cpu, 0xdd11, DICE_ROLLING, DICE);
        Bra(cpu, 0xdd17);
    }
back:
    GUEST_CALL(PlaySound(cpu, 0xdd19, SOUND_BACK));
    Sec(cpu, 0xdd20);
    return Rts(cpu, 0xdd21);
    }
}

/* $83:DD62: UP and DOWN move the cursor over three handicaps and EXIT, LEFT and RIGHT change
 * the pad owner's level. START, or A on EXIT, ends with carry clear, B with carry set. */
static RecompReturn HandicapMenu(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Both pads change levels, but only the pad of the player whose turn it is moves the
     * cursor. Light the first row. */
    LdaAbs(cpu, 0xdd62, FIRST_PLAYER);
    AslA(cpu, 0xdd65);
    StaDp(cpu, 0xdd66, STARTER_WORD);
    StzDp(cpu, 0xdd68, CURSOR_ROW);
    StzDp(cpu, 0xdd6a, OLD_ROW);
    GUEST_CALL(JsrBody(cpu, 0xdd6c, HandicapRowHighlight));
    for (;;) {
        JSR_AWAY(0xdd6f, AT(OrderScreenFrame));
        LdaAbs(cpu, 0xdd72, PAD_PRESSED);
        AndImm(cpu, 0xdd75, BUTTONS_CURSOR_OR_LEAVE);
        if (!Bne(cpu, 0xdd78)) {
            /* No cursor button: player 1's LEFT and RIGHT. */
            StzDp(cpu, 0xdd7a, GRID_CHANGED);
            LdaAbs(cpu, 0xdd7c, PAD_BUTTONS);
            AndImm(cpu, 0xdd7f, BUTTONS_LEFT_RIGHT);
            if (!Beq(cpu, 0xdd82)) {
                LdxImm(cpu, 0xdd84, 0);
                LdyImm(cpu, 0xdd87, 1);
                AndImm(cpu, 0xdd8a, BUTTON_LEFT);
                if (!Beq(cpu, 0xdd8d)) LdyImm(cpu, 0xdd8f, 0xffff);
                GUEST_CALL(JsrBody(cpu, 0xdd92, HandicapLevelChange));
            }
            /* Player 2's LEFT and RIGHT. */
            LdaAbs(cpu, 0xdd95, PAD_BUTTONS_PLAYER_2);
            AndImm(cpu, 0xdd98, BUTTONS_LEFT_RIGHT);
            if (!Beq(cpu, 0xdd9b)) {
                LdxImm(cpu, 0xdd9d, 2);
                LdyImm(cpu, 0xdda0, 1);
                AndImm(cpu, 0xdda3, BUTTON_LEFT);
                if (!Beq(cpu, 0xdda6)) LdyImm(cpu, 0xdda8, 0xffff);
                GUEST_CALL(JsrBody(cpu, 0xddab, HandicapLevelChange));
            }
            /* Upload the grid once if anything changed. */
            LdaDp(cpu, 0xddae, GRID_CHANGED);
            if (Beq(cpu, 0xddb0)) continue;
            GUEST_CALL(QueueUpload(cpu, 0xddb2, GRID_UPLOAD));
            Bra(cpu, 0xddb9);
            continue;
        }
        /* The cursor moves one row, without wrapping. */
        AndImm(cpu, 0xddbb, BUTTONS_CONFIRM_OR_BACK);
        if (!Bne(cpu, 0xddbe)) {
            LdaAbs(cpu, 0xddc0, PAD_PRESSED);
            AndImm(cpu, 0xddc3, BUTTON_UP);
            if (!Beq(cpu, 0xddc6)) {
                LdaDp(cpu, 0xddc8, CURSOR_ROW);
                StaDp(cpu, 0xddca, OLD_ROW);
                DecA(cpu, 0xddcc);
                if (Bmi(cpu, 0xddcd)) continue;
                Bra(cpu, 0xddcf);
            } else {
                LdaDp(cpu, 0xddd1, CURSOR_ROW);
                StaDp(cpu, 0xddd3, OLD_ROW);
                IncA(cpu, 0xddd5);
                CmpImm(cpu, 0xddd6, HANDICAP_ROWS);
                if (Bcs(cpu, 0xddd9)) continue;
            }
            StaDp(cpu, 0xdddb, CURSOR_ROW);
            GUEST_CALL(JsrBody(cpu, 0xdddd, HandicapRowHighlight));
            GUEST_CALL(PlaySound(cpu, 0xdde0, SOUND_LEVEL));
            JmpAbs(cpu, 0xdde7);
            continue;
        }
        /* START always ends; A only on EXIT. */
        AndImm(cpu, 0xddea, BUTTONS_CONFIRM);
        if (Beq(cpu, 0xdded)) goto back;
        AndImm(cpu, 0xddef, BUTTON_START);
        if (Bne(cpu, 0xddf2)) break;
        LdaDp(cpu, 0xddf4, CURSOR_ROW);
        CmpImm(cpu, 0xddf6, ROW_EXIT);
        if (Beq(cpu, 0xddf9)) break;
        JmpAbs(cpu, 0xddfb);
    }
    GUEST_CALL(PlaySound(cpu, 0xddfe, SOUND_CHOOSE));
    Clc(cpu, 0xde05);
    return Rts(cpu, 0xde06);
back:
    GUEST_CALL(PlaySound(cpu, 0xde07, SOUND_BACK));
    Sec(cpu, 0xde0e);
    return Rts(cpu, 0xde0f);
    }
}

/* $83:DE10: X = player as a word offset, Y = 1 or -1. Change the player's level in the
 * cursor's row, if it stays between 0 and 2; draw it, play the sound and set GRID_CHANGED. */
static RecompReturn HandicapLevelChange(CpuState *cpu) {
    enum { LEVEL_PLAYER = 0x00, LEVEL_CHANGE = 0xb0, LEVELS = 0xbc };
    StxDp(cpu, 0xde10, LEVEL_PLAYER);
    StyDp(cpu, 0xde12, LEVEL_CHANGE);
    /* Pointer to the pair of levels of this row. */
    SetDp(cpu, 0xde14, LEVELS + 2, 0x7e);
    LdaDp(cpu, 0xde19, CURSOR_ROW);
    LdaWordTable(cpu, 0xde1b, HANDICAP_ADDRESSES);
    StaDp(cpu, 0xde21, LEVELS);
    /* The new level, unless it leaves 0-2. */
    LdyDp(cpu, 0xde23, LEVEL_PLAYER);
    LdaDpLongY(cpu, 0xde25, LEVELS);
    AddDp(cpu, 0xde27, LEVEL_CHANGE);
    if (!Bmi(cpu, 0xde2a)) {
        CmpImm(cpu, 0xde2c, HANDICAP_LEVELS);
        if (!Bcs(cpu, 0xde2f)) {
            /* Store and draw it. */
            StaDpLongY(cpu, 0xde31, LEVELS);
            LdxDp(cpu, 0xde33, LEVEL_PLAYER);
            GUEST_CALL(JsrGuest(cpu, 0xde35, AT(KdcHleGridSetting)));
            IncDp(cpu, 0xde38, GRID_CHANGED);
            GUEST_CALL(PlaySound(cpu, 0xde3a, SOUND_LEVEL));
        }
    }
    return Rts(cpu, 0xde41);
}

/* $83:DEB7: Move the highlight from row OLD_ROW to row CURSOR_ROW and queue the upload. */
static RecompReturn HandicapRowHighlight(CpuState *cpu) {
    /* Colors of the names. */
    LdaDp(cpu, 0xdeb7, OLD_ROW);
    LdxImm(cpu, 0xdeb9, PALETTE_PLAIN);
    GUEST_CALL(JsrBody(cpu, 0xdebc, HandicapRowPaint));
    LdaDp(cpu, 0xdebf, CURSOR_ROW);
    LdxImm(cpu, 0xdec1, PALETTE_LIT);
    GUEST_CALL(JsrBody(cpu, 0xdec4, HandicapRowPaint));
    /* The mark beside the row: clear the old one, draw the new one. */
    LdaDp(cpu, 0xdec7, OLD_ROW);
    LdxImm(cpu, 0xdec9, 0x800);
    GUEST_CALL(JsrGuest(cpu, 0xdecc, AT(KdcHleGridMark)));
    LdaDp(cpu, 0xdecf, CURSOR_ROW);
    LdxImm(cpu, 0xded1, 0);
    GUEST_CALL(JsrGuest(cpu, 0xded4, AT(KdcHleGridMark)));
    GUEST_CALL(QueueUpload(cpu, 0xded7, GRID_AND_NAMES_UPLOAD));
    return Rts(cpu, 0xdede);
}

/* $83:DEF0: A = row, X = palette bits. Give the six tiles of a row's name that palette. */
static RecompReturn HandicapRowPaint(CpuState *cpu) {
    enum { ROW_PALETTE = 0x00 };
    StxDp(cpu, 0xdef0, ROW_PALETTE);
    LdaWordTable(cpu, 0xdef2, HANDICAP_ROW_TILES);
    Tay(cpu, 0xdef8);
    SetDp(cpu, 0xdef9, GRID_KEEP, PALETTE_BITS_OFF);
    LdxDp(cpu, 0xdefe, ROW_PALETTE);
    LdaImm(cpu, 0xdf00, 6);
    JmpAbs(cpu, 0xdf03);
    return KdcHleGridPaint(cpu);
}

/* $83:DF6A: A = frames. Run that many frames of the screen and draw a random number in each. */
static RecompReturn OrderScreenWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        Pha(cpu, 0xdf6a);
        JSR_AWAY(0xdf6b, AT(OrderScreenFrame));
        GUEST_CALL(JslGuest(cpu, 0xdf6e, AT(KdcHleRandom)));
        Pla(cpu, 0xdf72);
        DecA(cpu, 0xdf73);
    } while (Bne(cpu, 0xdf74));
    return Rts(cpu, 0xdf76);
    }
}

/* $83:DF77: One frame of the screen: let background 2 drift by 3/8 of a pixel to the left
 * and down, and run the menu frame. */
static RecompReturn OrderScreenFrame(CpuState *cpu) {
    enum { DRIFT_PIXELS = 0xb0 };
    GUEST_RESUMABLE {
    /* X grows by 3/8 of a pixel. */
    LdaImm(cpu, 0xdf77, DRIFT_SPEED);
    AddAbs(cpu, 0xdf7a, DRIFT_X_FRACTION);
    StaAbs(cpu, 0xdf7e, DRIFT_X_FRACTION);
    LdaAbs(cpu, 0xdf81, BG2_SCROLL_X);
    AdcImm(cpu, 0xdf84, 0);
    StaAbs(cpu, 0xdf87, BG2_SCROLL_X);
    /* Y shrinks by as much. */
    LdaImm(cpu, 0xdf8a, DRIFT_SPEED);
    AddAbs(cpu, 0xdf8d, DRIFT_Y_FRACTION);
    StaAbs(cpu, 0xdf91, DRIFT_Y_FRACTION);
    LdaImm(cpu, 0xdf94, 0);
    AdcImm(cpu, 0xdf97, 0);
    StaDp(cpu, 0xdf9a, DRIFT_PIXELS);
    LdaAbs(cpu, 0xdf9c, BG2_SCROLL_Y);
    SubDp(cpu, 0xdf9f, DRIFT_PIXELS);
    StaAbs(cpu, 0xdfa2, BG2_SCROLL_Y);
    JSL_AWAY(0xdfa5, AT(KdcFlowFrameStep));
    return Rts(cpu, 0xdfa9);
    }
}

/* $83:DFAA: Set the three handicaps of both players to 0. */
static RecompReturn HandicapClear(CpuState *cpu) {
    SetAbs(cpu, 0xdfaa, POWER_LEVEL, 0);
    for (unsigned i = 0; i < 5; ++i)
        StaAbs(cpu, (uint16_t)(0xdfb0 + 3 * i), (uint16_t)(POWER_LEVEL + 2 + 2 * i));
    return Rtl(cpu, 0xdfbf);
}

const KdcRoutine kdc_order_handicap_routines[] = {
    { 0x83db41, 3, 0, OrderAndHandicapScreen, RESUMES(0xdb56, 0xdb67, 0xdc58, 0xdc66, 0xdc6e,
        0xdc71, 0xdc7b) },
    { 0x83dcca, 2, 0, OrderRoll, RESUMES(0xdcd7, 0xdce0, 0xdd08) },
    { 0x83dd62, 2, 0, HandicapMenu, RESUMES(0xdd72) },
    { 0x83de10, 2, 0, HandicapLevelChange, NULL },
    { 0x83deb7, 2, 0, HandicapRowHighlight, NULL },
    { 0x83def0, 2, 0, HandicapRowPaint, NULL },
    { 0x83df6a, 2, 0, OrderScreenWait, RESUMES(0xdf6e) },
    { 0x83df77, 2, 0, OrderScreenFrame, RESUMES(0xdfa9) },
    { 0x83dfaa, 3, 0, HandicapClear, NULL },
};
const unsigned kdc_order_handicap_routine_count =
    sizeof(kdc_order_handicap_routines) / sizeof(kdc_order_handicap_routines[0]);
