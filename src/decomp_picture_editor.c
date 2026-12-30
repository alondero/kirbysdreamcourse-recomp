/* The editor in which the player draws the picture of a save file, $81:D8E3-$81:E300 in
 * parts.
 *
 * The screen shows the picture enlarged, a circle of eight tools around it and two buttons
 * below. The tool at the top of the circle, the wheel, is in use. The first is a pen: A
 * draws and B erases. The other seven stamp a ready picture with A. L and R turn the wheel,
 * the direction pad moves the cursor, and with X held it moves the picture instead.
 *
 * CURSOR_X and CURSOR_Y count half pixels of the picture, that is pixels of the enlarged
 * one. EDITOR_REGION says what the cursor is on: 1 the picture, 2 the button for the whole
 * picture (A clears it, B inverts it), 3 the button to leave (A keeps the picture, B leaves
 * without it, or keeps it if Y is held). src/decomp_file_pictures.c has the picture formats.
 *
 * docs/file-pictures.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_NOW = 0x4f, BG_SCROLL_X = 0x86, WINDOW_TABLE_BANK = WINDOW_HDMA + 4,
    EDITOR_WINDOW_STEP = 0x4dda,
    EDITOR_WINDOW_TABLE = 0x4ddc, EDITOR_WINDOW_LINES = 0x4ddf, EDITOR_WINDOW_LEFT = 0x4de0,
    EDITOR_WINDOW_RIGHT = 0x4de1,
    EDITOR_REGION = 0xec7b, WHEEL_TASK = 0xec7d,
    DIRECTION_TIME = 0xec7f, WHEEL_TIME = 0xec85,
    EDITOR_WINDOW_START = 0x81d98f, COLOR_CYCLE_A = 0x81dade, COLOR_CYCLE_B = 0x81dae6,
    COLOR_CYCLE_C = 0x81daec, COLOR_CYCLE_D = 0x81daf2, COLOR_CYCLE_E = 0x81dafa,
    TOOL_CURSORS = 0x81dbf0, TOOL_ANGLES = 0x81dc00, TOOL_SPRITES = 0x81dc10,
    REGION_LEFT = 0x81e0c7, REGION_TOP = 0x81e0c9, REGION_RIGHT = 0x81e0cb,
    REGION_BOTTOM = 0x81e0cd, WHEEL_X = 0x81e3f6, WHEEL_Y = 0x81e476,
    EDITOR_A_ACTIONS = 0xe16e, EDITOR_B_ACTIONS = 0xe1fa,    /* by region */
    FILE_PICTURES_LIST = 0xcf56,            /* upload list */
    BUTTON_COLORS_LIT = 0xf278, BUTTON_COLORS = 0xf27e,

    /* Direct page. */
    PICTURE_SOURCE = 0x20, PICTURE_SOURCE_BANK = 0x22, PICTURE_TARGET = 0x24,
    PICTURE_TARGET_BANK = 0x26,
    ENLARGE_SOURCE = 0x10, ENLARGE_SOURCE_BANK = 0x12,       /* for PictureEnlarge */
    SPRITE_LAYOUT = 0xc0, SPRITE_X = 0xc2,                   /* for the sprite queue */

    /* Words of EditorWheelTask: the wheel, then timer and place in the list of each of the
     * five color cycles. */
    WHEEL_ANGLE = TASK_WORD_A, WHEEL_TURN = TASK_WORD_B,
    CYCLE_A_TIME = TASK_WORD_C, CYCLE_A_PLACE = TASK_WORD_D,
    CYCLE_B_TIME = TASK_WORD_H, CYCLE_B_PLACE = TASK_WORD_I,
    CYCLE_C_TIME = TASK_WORD_E, CYCLE_C_PLACE = TASK_WORD_F,
    CYCLE_D_TIME = TASK_WORD_J, CYCLE_D_PLACE = TASK_WORD_G,
    CYCLE_E_TIME = 0x581c, CYCLE_E_PLACE = 0x589c,

    /* Values. */
    UPLOAD_LOAD = 0, REGION_PICTURE = 1, COLOR_DRAWN = 1, UPLOAD_PICTURE = 1, REGION_WHOLE = 2,
    UPLOAD_ENLARGED = 2, REGION_LEAVE = 3, MOVE_AGAIN_AFTER = 6, MAPS_EDITOR = 7,
    COLOR_EMPTY = 0xa, COLOR_BORDER = 0xb, WHEEL_BETWEEN = 0xf, BUTTON_R = 0x10, BUTTON_L = 0x20,
    WHEEL_FAST_AFTER = 0x20, BUTTONS_L_R = 0x30, WINDOW_FRAMES = 0x38, BUTTON_X = 0x40,
    WHEEL_CIRCLE_MASK = 0x7f, BUTTON_A = 0x80, TASK_EDITOR_WHEEL = 0x9a, PAD_RIGHT = 0x100,
    PAD_LEFT = 0x200, PAD_DOWN = 0x400, PAD_UP = 0x800, PAD_ANY_DIRECTION = 0xf00,
    BLANK_PICTURE = 0x3bba, BUTTON_Y = 0x4000, BUTTON_B = 0x8000,
    BUTTONS_A_B = 0x8080,
    CURSOR_PEN = 0x8172, CURSOR_ERASER = 0x817c, WHEEL_MARK = 0x8186, CURSOR_HIDDEN = 0xff00,
};

static RecompReturn EditorShowChange(CpuState *cpu);
static RecompReturn EditorPressADone(CpuState *cpu);
static RecompReturn EditorPressBDone(CpuState *cpu);

/* $81:D8E3: A = 0: open the window with the editor from its middle; 1: close it, then hide
 * background 1 and stop the window's table. */
static RecompReturn EditorWindow(CpuState *cpu) {
    GUEST_RESUMABLE {
    DecA(cpu, 0xd8e3);
    if (!Bmi(cpu, 0xd8e4)) {
        /* Close it: run the table backwards, then show no window. */
        SetAbs(cpu, 0xd8e6, EDITOR_WINDOW_STEP, 0xffff);
        JSR_AWAY(0xd8ec, AT(EditorWindowGrow));
        Sep(cpu, 0xd8ef, 0x20);
        LdaImm(cpu, 0xd8f1, 0x16);
        StaLong(cpu, 0xd8f3, TM);
        LdaImm(cpu, 0xd8f7, 0);
        StaLong(cpu, 0xd8f9, W12SEL);
        StaLong(cpu, 0xd8fd, TMW);
        Rep(cpu, 0xd901, 0x20);
        GUEST_CALL(JslGuest(cpu, 0xd903, AT(KdcHleHdmaDisableChannel4)));
        return Rts(cpu, 0xd907);
    }
    /* Open it: background 1 is only seen in the window. */
    Sep(cpu, 0xd908, 0x20);
    LdaImm(cpu, 0xd90a, 0x17);
    StaLong(cpu, 0xd90c, TM);
    LdaImm(cpu, 0xd910, 3);
    StaLong(cpu, 0xd912, W12SEL);
    LdaImm(cpu, 0xd916, 1);
    StaLong(cpu, 0xd918, TMW);
    LdaImm(cpu, 0xd91c, 0);
    StaLong(cpu, 0xd91e, WH0);
    StaLong(cpu, 0xd922, WH1);
    /* Start with a table that opens nothing. */
    LdxImm(cpu, 0xd926, 0);
    do {
        LdaLongX(cpu, 0xd929, EDITOR_WINDOW_START);
        StaAbsX(cpu, 0xd92d, EDITOR_WINDOW_TABLE);
        Inx(cpu, 0xd930);
        CpxImm(cpu, 0xd931, 0xd);
    } while (Bcc(cpu, 0xd934));
    Rep(cpu, 0xd936, 0x20);
    SetAbs(cpu, 0xd938, WINDOW_TABLE_BANK, 0x7e);
    LdaImm(cpu, 0xd93e, EDITOR_WINDOW_TABLE);
    GUEST_CALL(JslGuest(cpu, 0xd941, AT(KdcHleHdmaStageWindow1)));
    SetAbs(cpu, 0xd945, EDITOR_WINDOW_STEP, 1);
    JSR_AWAY(0xd94b, AT(EditorWindowGrow));
    return Rts(cpu, 0xd94e);
    }
}

/* $81:D94F: Change the window's height and width for 56 frames. EDITOR_WINDOW_STEP is 1 to
 * open and -1 to close. */
static RecompReturn EditorWindowGrow(CpuState *cpu) {
    GUEST_RESUMABLE {
    Sep(cpu, 0xd94f, 0x20);
    LdxImm(cpu, 0xd951, 0);
    do {
        /* The part above shrinks, the open part grows by two lines, and its sides move
         * apart. */
        LdaAbs(cpu, 0xd954, EDITOR_WINDOW_TABLE);
        Sec(cpu, 0xd957);
        SbcAbs(cpu, 0xd958, EDITOR_WINDOW_STEP);
        StaAbs(cpu, 0xd95b, EDITOR_WINDOW_TABLE);
        LdaAbs(cpu, 0xd95e, EDITOR_WINDOW_LINES);
        Clc(cpu, 0xd961);
        AdcAbs(cpu, 0xd962, EDITOR_WINDOW_STEP);
        Clc(cpu, 0xd965);
        AdcAbs(cpu, 0xd966, EDITOR_WINDOW_STEP);
        StaAbs(cpu, 0xd969, EDITOR_WINDOW_LINES);
        LdaAbs(cpu, 0xd96c, EDITOR_WINDOW_LEFT);
        Sec(cpu, 0xd96f);
        SbcAbs(cpu, 0xd970, EDITOR_WINDOW_STEP);
        StaAbs(cpu, 0xd973, EDITOR_WINDOW_LEFT);
        LdaAbs(cpu, 0xd976, EDITOR_WINDOW_RIGHT);
        Clc(cpu, 0xd979);
        AdcAbs(cpu, 0xd97a, EDITOR_WINDOW_STEP);
        StaAbs(cpu, 0xd97d, EDITOR_WINDOW_RIGHT);
        /* One frame. */
        Phx(cpu, 0xd980);
        JSL_AWAY(0xd981, AT(KdcFlowFrameStep));
        Plx(cpu, 0xd985);
        Inx(cpu, 0xd986);
        CpxImm(cpu, 0xd987, WINDOW_FRAMES);
    } while (Bcc(cpu, 0xd98a));
    Rep(cpu, 0xd98c, 0x20);
    return Rts(cpu, 0xd98e);
    }
}

/* $81:D999: Task type $9A, the sprites of the editor. WHEEL_ANGLE is the angle of the wheel,
 * $80 in a circle and $10 per tool; WHEEL_TURN is added to it in each frame. */
static RecompReturn EditorWheelTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The wheel stands still with the pen on top. The color timers run out in the first
     * frame. */
    SetAbsX(cpu, 0xd999, WHEEL_TURN, 0);
    StaAbsX(cpu, 0xd99f, WHEEL_ANGLE);
    SetAbsX(cpu, 0xd9a2, CYCLE_A_TIME, 1);
    for (unsigned i = 0; i < 4; ++i)
        StaAbsX(cpu, (uint16_t)(0xd9a8 + 3 * i), (uint16_t)(CYCLE_B_TIME + 256 * i));
    SetAbsX(cpu, 0xd9b4, CYCLE_A_PLACE, 0xfffe);
    for (unsigned i = 0; i < 4; ++i)
        StaAbsX(cpu, (uint16_t)(0xd9ba + 3 * i), (uint16_t)(CYCLE_B_PLACE + 256 * i));
    StzAbs(cpu, 0xd9c6, EDITOR_REGION);
    /* The routines for each frame. */
    SetTaskUpdate(cpu, 0xd9c9, AT(EditorColorsUpdate));
    SetTaskDraw(cpu, 0xd9d5, AT(EditorSpritesDraw));
    SLEEP(0xd9e1, 2);
    /* Prepare the blank picture for the button that clears. */
    GUEST_CALL(JslBody(cpu, 0xd9e8, EditorBlankPicture));
    /* Nothing else to do; the task sleeps. */
    LdyDp(cpu, 0xd9ec, DP_TASK);
    SetAbsY(cpu, 0xd9ee, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xd9f4, EditorWheelTask);
    return Rtl(cpu, 0xda00);
    }
}

/* $81:DA01: Each frame of EditorWheelTask: run five color cycles, each with a timer and a
 * place in its list. */
static RecompReturn EditorColorsUpdate(CpuState *cpu) {
    enum { COLORS = 0xb6 };
    /* First cycle, 8 frames per step. A zero in the list means its start again. */
    LdxDp(cpu, 0xda01, DP_TASK);
    DecAbsX(cpu, 0xda03, CYCLE_A_TIME);
    if (!Bne(cpu, 0xda06)) {
        Txy(cpu, 0xda08);
        SetAbsY(cpu, 0xda09, CYCLE_A_TIME, 8);
        LdaAbsY(cpu, 0xda0f, CYCLE_A_PLACE);
        IncA(cpu, 0xda12);
        IncA(cpu, 0xda13);
        do {
            Tax(cpu, 0xda14);
            LdaLongX(cpu, 0xda15, COLOR_CYCLE_A);
        } while (Beq(cpu, 0xda19));
        StaDp(cpu, 0xda1b, COLORS);
        Txa(cpu, 0xda1d);
        StaAbsY(cpu, 0xda1e, CYCLE_A_PLACE);
        LdaImm(cpu, 0xda21, 6);
        LdxDp(cpu, 0xda24, COLORS);
        LdyImm(cpu, 0xda26, 0xb1);
        GUEST_CALL(JslGuest(cpu, 0xda29, AT(KdcHlePaletteCopy)));
    }
    /* Second cycle, 10 frames. */
    LdxDp(cpu, 0xda2d, DP_TASK);
    DecAbsX(cpu, 0xda2f, CYCLE_B_TIME);
    if (!Bne(cpu, 0xda32)) {
        Txy(cpu, 0xda34);
        SetAbsY(cpu, 0xda35, CYCLE_B_TIME, 0xa);
        LdaAbsY(cpu, 0xda3b, CYCLE_B_PLACE);
        IncA(cpu, 0xda3e);
        IncA(cpu, 0xda3f);
        do {
            Tax(cpu, 0xda40);
            LdaLongX(cpu, 0xda41, COLOR_CYCLE_B);
        } while (Beq(cpu, 0xda45));
        StaDp(cpu, 0xda47, COLORS);
        Txa(cpu, 0xda49);
        StaAbsY(cpu, 0xda4a, CYCLE_B_PLACE);
        LdaImm(cpu, 0xda4d, 0xa);
        LdxDp(cpu, 0xda50, COLORS);
        LdyImm(cpu, 0xda52, 0xa4);
        GUEST_CALL(JslGuest(cpu, 0xda55, AT(KdcHlePaletteCopy)));
    }
    /* Third cycle, 10 frames. */
    LdxDp(cpu, 0xda59, DP_TASK);
    DecAbsX(cpu, 0xda5b, CYCLE_C_TIME);
    if (!Bne(cpu, 0xda5e)) {
        Txy(cpu, 0xda60);
        SetAbsY(cpu, 0xda61, CYCLE_C_TIME, 0xa);
        LdaAbsY(cpu, 0xda67, CYCLE_C_PLACE);
        IncA(cpu, 0xda6a);
        IncA(cpu, 0xda6b);
        do {
            Tax(cpu, 0xda6c);
            LdaLongX(cpu, 0xda6d, COLOR_CYCLE_C);
        } while (Beq(cpu, 0xda71));
        StaDp(cpu, 0xda73, COLORS);
        Txa(cpu, 0xda75);
        StaAbsY(cpu, 0xda76, CYCLE_C_PLACE);
        LdaImm(cpu, 0xda79, 0xc);
        LdxDp(cpu, 0xda7c, COLORS);
        LdyImm(cpu, 0xda7e, 0xb4);
        GUEST_CALL(JslGuest(cpu, 0xda81, AT(KdcHlePaletteCopy)));
    }
    /* Fourth cycle, 8 frames. */
    LdxDp(cpu, 0xda85, DP_TASK);
    DecAbsX(cpu, 0xda87, CYCLE_D_TIME);
    if (!Bne(cpu, 0xda8a)) {
        Txy(cpu, 0xda8c);
        SetAbsY(cpu, 0xda8d, CYCLE_D_TIME, 8);
        LdaAbsY(cpu, 0xda93, CYCLE_D_PLACE);
        IncA(cpu, 0xda96);
        IncA(cpu, 0xda97);
        do {
            Tax(cpu, 0xda98);
            LdaLongX(cpu, 0xda99, COLOR_CYCLE_D);
        } while (Beq(cpu, 0xda9d));
        StaDp(cpu, 0xda9f, COLORS);
        Txa(cpu, 0xdaa1);
        StaAbsY(cpu, 0xdaa2, CYCLE_D_PLACE);
        LdaImm(cpu, 0xdaa5, 6);
        LdxDp(cpu, 0xdaa8, COLORS);
        LdyImm(cpu, 0xdaaa, 0xbb);
        GUEST_CALL(JslGuest(cpu, 0xdaad, AT(KdcHlePaletteCopy)));
    }
    /* Fifth cycle, 8 frames. */
    LdxDp(cpu, 0xdab1, DP_TASK);
    DecAbsX(cpu, 0xdab3, CYCLE_E_TIME);
    if (!Bne(cpu, 0xdab6)) {
        Txy(cpu, 0xdab8);
        SetAbsY(cpu, 0xdab9, CYCLE_E_TIME, 8);
        LdaAbsY(cpu, 0xdabf, CYCLE_E_PLACE);
        IncA(cpu, 0xdac2);
        IncA(cpu, 0xdac3);
        do {
            Tax(cpu, 0xdac4);
            LdaLongX(cpu, 0xdac5, COLOR_CYCLE_E);
        } while (Beq(cpu, 0xdac9));
        StaDp(cpu, 0xdacb, COLORS);
        Txa(cpu, 0xdacd);
        StaAbsY(cpu, 0xdace, CYCLE_E_PLACE);
        LdaImm(cpu, 0xdad1, 2);
        LdxDp(cpu, 0xdad4, COLORS);
        LdyImm(cpu, 0xdad6, 0xbe);
        GUEST_CALL(JslGuest(cpu, 0xdad9, AT(KdcHlePaletteCopy)));
    }
    return Rtl(cpu, 0xdadd);
}

/* $81:DB02: Draw EditorWheelTask: turn the wheel, show its mark and the eight tools, light
 * the button under the cursor, and show the cursor or the stamp in use. */
static RecompReturn EditorSpritesDraw(CpuState *cpu) {
    enum { ANGLE = 0xb6, TOOL_WORD = 0xba };
    /* Turn the wheel. */
    LdaAbsX(cpu, 0xdb02, WHEEL_TURN);
    AddAbsX(cpu, 0xdb05, WHEEL_ANGLE);
    StaAbsX(cpu, 0xdb09, WHEEL_ANGLE);
    /* The mark of the tool in use, at the top of the wheel. */
    SetDp(cpu, 0xdb0c, SPRITE_LAYOUT, WHEEL_MARK);
    LdaLong(cpu, 0xdb11, WHEEL_X);
    AndImm(cpu, 0xdb15, 0xff);
    SubImm(cpu, 0xdb18, 0x100);
    SubAbs(cpu, 0xdb1c, BG_SCROLL_X);
    StaDp(cpu, 0xdb20, SPRITE_X);
    LdaLong(cpu, 0xdb22, WHEEL_Y);
    AndImm(cpu, 0xdb26, 0xff);
    Tay(cpu, 0xdb29);
    LdaImm(cpu, 0xdb2a, 1);
    GUEST_CALL(JslGuest(cpu, 0xdb2d, AT(KdcSpriteQueueEnqueue)));
    /* The eight tools, each an eighth of the circle on. */
    LdyDp(cpu, 0xdb31, DP_TASK);
    LdaAbsY(cpu, 0xdb33, WHEEL_ANGLE);
    AndImm(cpu, 0xdb36, WHEEL_CIRCLE_MASK);
    StaDp(cpu, 0xdb39, ANGLE);
    StaAbsY(cpu, 0xdb3b, WHEEL_ANGLE);
    StzDp(cpu, 0xdb3e, TOOL_WORD);
    do {
        LdxDp(cpu, 0xdb40, TOOL_WORD);
        LdaLongX(cpu, 0xdb42, TOOL_SPRITES);
        StaDp(cpu, 0xdb46, SPRITE_LAYOUT);
        LdaLongX(cpu, 0xdb48, TOOL_ANGLES);
        AddDp(cpu, 0xdb4c, ANGLE);
        AndImm(cpu, 0xdb4f, 0x7f);
        Tax(cpu, 0xdb52);
        LdaLongX(cpu, 0xdb53, WHEEL_X);
        AndImm(cpu, 0xdb57, 0xff);
        SubImm(cpu, 0xdb5a, 0x100);
        SubAbs(cpu, 0xdb5e, BG_SCROLL_X);
        StaDp(cpu, 0xdb62, SPRITE_X);
        LdaLongX(cpu, 0xdb64, WHEEL_Y);
        AndImm(cpu, 0xdb68, 0xff);
        Tay(cpu, 0xdb6b);
        LdaImm(cpu, 0xdb6c, 2);
        GUEST_CALL(JslGuest(cpu, 0xdb6f, AT(KdcSpriteQueueEnqueue)));
        LdaDp(cpu, 0xdb73, TOOL_WORD);
        IncA(cpu, 0xdb75);
        IncA(cpu, 0xdb76);
        StaDp(cpu, 0xdb77, TOOL_WORD);
        CmpImm(cpu, 0xdb79, 0x10);
    } while (Bne(cpu, 0xdb7c));
    /* Light the button for the whole picture, and the one to leave, if the cursor is on it. */
    LdxImm(cpu, 0xdb7e, BUTTON_COLORS);
    LdaAbs(cpu, 0xdb81, EDITOR_REGION);
    CmpImm(cpu, 0xdb84, REGION_WHOLE);
    if (!Bne(cpu, 0xdb87)) LdxImm(cpu, 0xdb89, BUTTON_COLORS_LIT);
    LdaImm(cpu, 0xdb8c, 6);
    LdyImm(cpu, 0xdb8f, 0x34);
    GUEST_CALL(JslGuest(cpu, 0xdb92, AT(KdcHlePaletteCopy)));
    LdxImm(cpu, 0xdb96, BUTTON_COLORS);
    LdaAbs(cpu, 0xdb99, EDITOR_REGION);
    CmpImm(cpu, 0xdb9c, REGION_LEAVE);
    if (!Bne(cpu, 0xdb9f)) LdxImm(cpu, 0xdba1, BUTTON_COLORS_LIT);
    LdaImm(cpu, 0xdba4, 6);
    LdyImm(cpu, 0xdba7, 0x37);
    GUEST_CALL(JslGuest(cpu, 0xdbaa, AT(KdcHlePaletteCopy)));
    /* The cursor: the stamp of the tool when it is on the picture; elsewhere the pen. */
    LdaAbs(cpu, 0xdbae, TOOL);
    LdaWordTable(cpu, 0xdbb1, TOOL_CURSORS);
    Tay(cpu, 0xdbb7);
    LdaAbs(cpu, 0xdbb8, EDITOR_REGION);
    CmpImm(cpu, 0xdbbb, REGION_PICTURE);
    if (!Bne(cpu, 0xdbbe)) {
        CpyImm(cpu, 0xdbc0, CURSOR_PEN);
        if (Bne(cpu, 0xdbc3)) goto draw_cursor;
    }
    /* The pen is an eraser while B is held. */
    LdyImm(cpu, 0xdbc5, CURSOR_PEN);
    LdaAbs(cpu, 0xdbc8, PAD_NOW);
    AndImm(cpu, 0xdbcb, BUTTONS_A_B);
    CmpImm(cpu, 0xdbce, BUTTON_B);
    if (!Bne(cpu, 0xdbd1)) LdyImm(cpu, 0xdbd3, CURSOR_ERASER);
draw_cursor:
    /* Draw it at the cursor. */
    StyDp(cpu, 0xdbd6, SPRITE_LAYOUT);
    LdaImm(cpu, 0xdbd8, 0x39);
    AddAbs(cpu, 0xdbdb, CURSOR_X);
    StaDp(cpu, 0xdbdf, SPRITE_X);
    LdaImm(cpu, 0xdbe1, 0x58);
    AddAbs(cpu, 0xdbe4, CURSOR_Y);
    Tay(cpu, 0xdbe8);
    LdaImm(cpu, 0xdbe9, 0);
    return JmlBody(cpu, 0xdbec, KdcSpriteQueueEnqueue);
}

/* $81:DCB2: While X is held, move the picture with the direction pad, at once and then again
 * after six frames. Return when X is not held. */
static RecompReturn EditorMovePicture(CpuState *cpu) {
    enum { STEP_X = 0xb6 };
    GUEST_RESUMABLE {
    Nop(cpu, 0xdcb2);
    for (;;) {
        LdaAbs(cpu, 0xdcb3, PAD_NOW);
        AndImm(cpu, 0xdcb6, BUTTON_X);
        if (!Bne(cpu, 0xdcb9)) return Rts(cpu, 0xdcbb);
        /* A new direction acts at once, a held one after six frames. */
        LdaAbs(cpu, 0xdcbc, PAD_BUTTONS);
        AndImm(cpu, 0xdcbf, PAD_ANY_DIRECTION);
        if (!Bne(cpu, 0xdcc2)) {
            LdaAbs(cpu, 0xdcc4, PAD_NOW);
            AndImm(cpu, 0xdcc7, PAD_ANY_DIRECTION);
            if (!Beq(cpu, 0xdcca)) {
                IncAbs(cpu, 0xdccc, DIRECTION_TIME);
                LdaAbs(cpu, 0xdccf, DIRECTION_TIME);
                CmpImm(cpu, 0xdcd2, MOVE_AGAIN_AFTER);
                if (Bcc(cpu, 0xdcd5)) goto next_frame;
                SetAbs(cpu, 0xdcd7, DIRECTION_TIME, MOVE_AGAIN_AFTER);
                Bra(cpu, 0xdcdd);
                goto move;
            }
            StzAbs(cpu, 0xdcdf, DIRECTION_TIME);
            Bra(cpu, 0xdce2);
        } else {
        move:
            /* X = step to the side, Y = step up or down. */
            LdxImm(cpu, 0xdce4, 0);
            LdaAbs(cpu, 0xdce7, PAD_NOW);
            Tay(cpu, 0xdcea);
            AndImm(cpu, 0xdceb, PAD_LEFT);
            if (!Beq(cpu, 0xdcee)) LdxImm(cpu, 0xdcf0, 0xffff);
            Tya(cpu, 0xdcf3);
            AndImm(cpu, 0xdcf4, PAD_RIGHT);
            if (!Beq(cpu, 0xdcf7)) LdxImm(cpu, 0xdcf9, 1);
            LdyImm(cpu, 0xdcfc, 0);
            LdaAbs(cpu, 0xdcff, PAD_NOW);
            AndImm(cpu, 0xdd02, PAD_UP);
            if (!Beq(cpu, 0xdd05)) LdyImm(cpu, 0xdd07, 0xffff);
            LdaAbs(cpu, 0xdd0a, PAD_NOW);
            AndImm(cpu, 0xdd0d, PAD_DOWN);
            if (!Beq(cpu, 0xdd10)) LdyImm(cpu, 0xdd12, 1);
            /* Move the picture and show it. */
            StxDp(cpu, 0xdd15, STEP_X);
            Tya(cpu, 0xdd17);
            OraDp(cpu, 0xdd18, STEP_X);
            if (!Beq(cpu, 0xdd1a)) {
                GUEST_CALL(JsrBody(cpu, 0xdd1c, PictureMove));
                GUEST_CALL(JsrBody(cpu, 0xdd1f, EditorSoundMove));
                JSL_AWAY(0xdd22, AT(KdcFlowFrameStep));
                GUEST_CALL(JsrBody(cpu, 0xdd26, EditedPictureEnlarge));
                LdaImm(cpu, 0xdd29, UPLOAD_ENLARGED);
                JSL_AWAY(0xdd2c, AT(EditorUpload));
            }
        }
    next_frame:
        JSL_AWAY(0xdd30, AT(KdcFlowFrameStep));
        JmpAbs(cpu, 0xdd34);
    }
    }
}

/* $81:DFD9: Move the cursor by a pixel of the picture for each direction pressed, repeating
 * after eight frames, and set EDITOR_REGION. Return carry set if the cursor is on a region. */
static RecompReturn EditorCursorMove(CpuState *cpu) {
    /* A new direction acts at once, a held one after eight frames, then every second frame. */
    LdaAbs(cpu, 0xdfd9, PAD_BUTTONS);
    AndImm(cpu, 0xdfdc, PAD_ANY_DIRECTION);
    if (!Bne(cpu, 0xdfdf)) {
        LdaAbs(cpu, 0xdfe1, PAD_NOW);
        AndImm(cpu, 0xdfe4, PAD_ANY_DIRECTION);
        if (!Beq(cpu, 0xdfe7)) {
            IncAbs(cpu, 0xdfe9, DIRECTION_TIME);
            LdaAbs(cpu, 0xdfec, DIRECTION_TIME);
            CmpImm(cpu, 0xdfef, 8);
            if (!Bcs(cpu, 0xdff2)) {
                JmpAbs(cpu, 0xdff4);
                goto find_region;
            }
            CmpImm(cpu, 0xdff7, 0xa);
            if (!Bcs(cpu, 0xdffa)) {
                JmpAbs(cpu, 0xdffc);
                goto find_region;
            }
            SetAbs(cpu, 0xdfff, DIRECTION_TIME, 8);
            Bra(cpu, 0xe005);
            goto move;
        }
        StzAbs(cpu, 0xe007, DIRECTION_TIME);
        JmpAbs(cpu, 0xe00a);
    } else {
    move:
        /* X counts the directions in which the cursor could move. */
        LdxImm(cpu, 0xe00d, 0);
        LdaAbs(cpu, 0xe010, PAD_NOW);
        Tay(cpu, 0xe013);
        AndImm(cpu, 0xe014, PAD_UP);
        if (!Beq(cpu, 0xe017)) {
            LdaAbs(cpu, 0xe019, CURSOR_Y);
            DecA(cpu, 0xe01c);
            DecA(cpu, 0xe01d);
            CmpImm(cpu, 0xe01e, 4);
            if (!Bcc(cpu, 0xe021)) {
                Inx(cpu, 0xe023);
                StaAbs(cpu, 0xe024, CURSOR_Y);
            }
        }
        /* Down. */
        Tya(cpu, 0xe027);
        AndImm(cpu, 0xe028, PAD_DOWN);
        if (!Beq(cpu, 0xe02b)) {
            LdaAbs(cpu, 0xe02d, CURSOR_Y);
            IncA(cpu, 0xe030);
            IncA(cpu, 0xe031);
            CmpImm(cpu, 0xe032, 0x45);
            if (!Bcs(cpu, 0xe035)) {
                Inx(cpu, 0xe037);
                StaAbs(cpu, 0xe038, CURSOR_Y);
            }
        }
        /* Right. */
        Tya(cpu, 0xe03b);
        AndImm(cpu, 0xe03c, PAD_RIGHT);
        if (!Beq(cpu, 0xe03f)) {
            LdaAbs(cpu, 0xe041, CURSOR_X);
            IncA(cpu, 0xe044);
            IncA(cpu, 0xe045);
            CmpImm(cpu, 0xe046, 0x3b);
            if (!Bcs(cpu, 0xe049)) {
                Inx(cpu, 0xe04b);
                StaAbs(cpu, 0xe04c, CURSOR_X);
            }
        }
        /* Left. */
        Tya(cpu, 0xe04f);
        AndImm(cpu, 0xe050, PAD_LEFT);
        if (!Beq(cpu, 0xe053)) {
            LdaAbs(cpu, 0xe055, CURSOR_X);
            DecA(cpu, 0xe058);
            DecA(cpu, 0xe059);
            CmpImm(cpu, 0xe05a, 4);
            if (!Bcc(cpu, 0xe05d)) {
                Inx(cpu, 0xe05f);
                StaAbs(cpu, 0xe060, CURSOR_X);
            }
        }
        /* Sound of drawing or erasing on the way, with the pen. */
        Txy(cpu, 0xe063);
        if (!Beq(cpu, 0xe064)) {
            LdaAbs(cpu, 0xe066, EDITOR_REGION);
            CmpImm(cpu, 0xe069, REGION_PICTURE);
            if (!Bne(cpu, 0xe06c)) {
                LdaAbs(cpu, 0xe06e, TOOL);
                if (!Bne(cpu, 0xe071)) {
                    LdaAbs(cpu, 0xe073, PAD_NOW);
                    Tay(cpu, 0xe076);
                    AndImm(cpu, 0xe077, BUTTON_A);
                    if (!Beq(cpu, 0xe07a)) {
                        GUEST_CALL(JsrBody(cpu, 0xe07c, EditorSoundDraw));
                        Bra(cpu, 0xe07f);
                    } else {
                        Tya(cpu, 0xe081);
                        AndImm(cpu, 0xe082, BUTTON_B);
                        if (!Beq(cpu, 0xe085)) {
                            GUEST_CALL(JsrBody(cpu, 0xe087, EditorSoundErase));
                        }
                    }
                }
            }
        }
    }
find_region:
    /* Find the region with the cursor in it. */
    LdxImm(cpu, 0xe08a, 0);
    LdyImm(cpu, 0xe08d, 1);
    for (;;) {
        LdaLongX(cpu, 0xe090, REGION_LEFT);
        if (Bmi(cpu, 0xe094)) break;
        LdaAbs(cpu, 0xe096, CURSOR_X);
        CmpLongX(cpu, 0xe099, REGION_LEFT);
        if (!Bcc(cpu, 0xe09d)) {
            CmpLongX(cpu, 0xe09f, REGION_RIGHT);
            if (!Bcs(cpu, 0xe0a3)) {
                LdaAbs(cpu, 0xe0a5, CURSOR_Y);
                CmpLongX(cpu, 0xe0a8, REGION_TOP);
                if (!Bcc(cpu, 0xe0ac)) {
                    CmpLongX(cpu, 0xe0ae, REGION_BOTTOM);
                    if (!Bcs(cpu, 0xe0b2)) {
                        StyAbs(cpu, 0xe0b4, EDITOR_REGION);
                        Sec(cpu, 0xe0b7);
                        return Rts(cpu, 0xe0b8);
                    }
                }
            }
        }
        /* The next one. */
        Iny(cpu, 0xe0b9);
        Txa(cpu, 0xe0ba);
        AddImm(cpu, 0xe0bb, 8);
        Tax(cpu, 0xe0bf);
        Bra(cpu, 0xe0c0);
    }
    /* None. */
    StzAbs(cpu, 0xe0c2, EDITOR_REGION);
    Clc(cpu, 0xe0c5);
    return Rts(cpu, 0xe0c6);
}

/* $81:E0E1: Edit the picture of the file in use until the player leaves. Return carry set if
 * the picture was kept, clear if the player left with B; KEPT_AND_BACK tells whether it was
 * kept all the same. */
static RecompReturn PictureEditor(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The screen of the editor and the picture as it was saved. */
    GUEST_CALL(JsrBody(cpu, 0xe0e1, EditorScreenLayers));
    LdaImm(cpu, 0xe0e4, 8);
    JSL_AWAY(0xe0e7, AT(PaletteLoad));
    LdaImm(cpu, 0xe0eb, MAPS_EDITOR);
    JSR_AWAY(0xe0ee, AT(ScreenMapsUpload));
    LdaImm(cpu, 0xe0f1, UPLOAD_LOAD);
    JSL_AWAY(0xe0f4, AT(EditorUpload));
    GUEST_CALL(JsrBody(cpu, 0xe0f8, EditedPictureEnlarge));
    LdaImm(cpu, 0xe0fb, UPLOAD_ENLARGED);
    JSL_AWAY(0xe0fe, AT(EditorUpload));
    /* The cursor is hidden until the window is open. */
    SetAbs(cpu, 0xe102, CURSOR_X, CURSOR_HIDDEN);
    GUEST_CALL(CreateTask(cpu, 0xe108, TASK_EDITOR_WHEEL));
    StyAbs(cpu, 0xe10f, WHEEL_TASK);
    JSR_AWAY(0xe112, AT(ScreenSlideLeft));
    GUEST_CALL(JsrBody(cpu, 0xe115, EditorSoundOpen));
    LdaImm(cpu, 0xe118, 0);
    JSR_AWAY(0xe11b, AT(EditorWindow));
    /* It starts in the middle of the picture, with the pen. */
    SetAbs(cpu, 0xe11e, CURSOR_X, 0x1e);
    SetAbs(cpu, 0xe124, CURSOR_Y, 0x20);
    StzAbs(cpu, 0xe12a, DIRECTION_TIME);
    StzAbs(cpu, 0xe12d, TOOL);
    for (;;) {
        /* The wheel, and everything the stamps do. */
        JSR_AWAY(0xe130, AT(EditorWheel));
        if (!Beq(cpu, 0xe133)) return Rts(cpu, 0xe135);
        /* The pen: moving the picture, A, B and the cursor. */
        JSR_AWAY(0xe136, AT(EditorMovePicture));
        LdaAbs(cpu, 0xe139, PAD_NOW);
        AndImm(cpu, 0xe13c, BUTTON_A);
        if (!Beq(cpu, 0xe13f)) {
            JSR_AWAY(0xe141, AT(EditorPressA));
            if (Bcc(cpu, 0xe144)) goto stay;
            Sec(cpu, 0xe146);
            return Rts(cpu, 0xe147);
        }
        LdaAbs(cpu, 0xe148, PAD_NOW);
        AndImm(cpu, 0xe14b, BUTTON_B);
        if (!Beq(cpu, 0xe14e)) {
            JSR_AWAY(0xe150, AT(EditorPressB));
            if (!Bcc(cpu, 0xe153)) {
                Clc(cpu, 0xe155);
                return Rts(cpu, 0xe156);
            }
        }
    stay:
        GUEST_CALL(JsrBody(cpu, 0xe157, EditorCursorMove));
        JSL_AWAY(0xe15a, AT(KdcFlowFrameStep));
        JmpAbs(cpu, 0xe15e);
    }
    }
}

/* $81:E161: A is held: act on the region under the cursor. Return carry set to leave the
 * editor. */
static RecompReturn EditorPressA(CpuState *cpu) {
    LdaAbs(cpu, 0xe161, EDITOR_REGION);
    CmpImm(cpu, 0xe164, 4);
    while (Bcs(cpu, 0xe167)) {}
    AslA(cpu, 0xe169);
    Tax(cpu, 0xe16a);
    return JmpTableAway(cpu, 0xe16b, EDITOR_A_ACTIONS);
}

/* $81:E176: A on the button to leave: save the picture, upload it and close the window.
 * Return carry set. */
static RecompReturn EditorKeep(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xe176, PAD_BUTTONS);
    AndImm(cpu, 0xe179, BUTTON_A);
    if (Beq(cpu, 0xe17c)) return EditorPressADone(cpu);
    /* Save, hide the cursor, show the picture in its small form and close the window. */
    GUEST_CALL(JsrBody(cpu, 0xe17e, FileSoundAccept));
    GUEST_CALL(JsrBody(cpu, 0xe181, PictureSave));
    SetAbs(cpu, 0xe184, CURSOR_X, CURSOR_HIDDEN);
    LdaImm(cpu, 0xe18a, UPLOAD_PICTURE);
    JSL_AWAY(0xe18d, AT(EditorUpload));
    LdaImm(cpu, 0xe191, 1);
    JSR_AWAY(0xe194, AT(EditorWindow));
    Sec(cpu, 0xe197);
    return Rts(cpu, 0xe198);
    }
}

/* $81:E199: A on the button for the whole picture: copy the blank picture over it. */
static RecompReturn EditorClear(CpuState *cpu) {
    LdaAbs(cpu, 0xe199, PAD_BUTTONS);
    AndImm(cpu, 0xe19c, BUTTON_A);
    if (Beq(cpu, 0xe19f)) return EditorPressADone(cpu);
    GUEST_CALL(JsrBody(cpu, 0xe1a1, EditorSoundClear));
    LdxImm(cpu, 0xe1a4, BLANK_PICTURE - EDITED_PICTURE);
    LdyImm(cpu, 0xe1a7, 0);
    do {
        LdaAbsX(cpu, 0xe1aa, EDITED_PICTURE);
        StaAbsY(cpu, 0xe1ad, EDITED_PICTURE);
        Inx(cpu, 0xe1b0);
        Inx(cpu, 0xe1b1);
        Iny(cpu, 0xe1b2);
        Iny(cpu, 0xe1b3);
        CpyImm(cpu, 0xe1b4, 0x180);
    } while (Bcc(cpu, 0xe1b7));
    return EditorShowChange(cpu);
}

/* $81:E1B9: Enlarge and upload the changed picture, and stay in the editor. */
static RecompReturn EditorShowChange(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0xe1b9, EditedPictureEnlarge));
    LdaImm(cpu, 0xe1bc, UPLOAD_ENLARGED);
    JSL_AWAY(0xe1bf, AT(EditorUpload));
    return EditorPressADone(cpu);
    }
}

/* $81:E1C3: Return carry clear: stay in the editor. */
static RecompReturn EditorPressADone(CpuState *cpu) {
    Clc(cpu, 0xe1c3);
    return Rts(cpu, 0xe1c4);
}

/* $81:E1C5: A on the picture: draw a pixel as long as it is held, or stamp once with one of
 * the other tools. */
static RecompReturn EditorDraw(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xe1c5, TOOL);
    if (!Bne(cpu, 0xe1c8)) {
        /* The pen. */
        LdaImm(cpu, 0xe1ca, COLOR_DRAWN);
        GUEST_CALL(JsrBody(cpu, 0xe1cd, PictureDrawPixel));
        LdaAbs(cpu, 0xe1d0, PAD_BUTTONS);
        AndImm(cpu, 0xe1d3, BUTTON_A);
        if (Beq(cpu, 0xe1d6)) return EditorShowChange(cpu);
        GUEST_CALL(JsrBody(cpu, 0xe1d8, EditorSoundDraw));
        Bra(cpu, 0xe1db);
        return EditorShowChange(cpu);
    }
    /* A stamp, once per press. */
    LdaAbs(cpu, 0xe1dd, PAD_BUTTONS);
    AndImm(cpu, 0xe1e0, BUTTON_A);
    if (Beq(cpu, 0xe1e3)) return EditorPressADone(cpu);
    GUEST_CALL(JsrBody(cpu, 0xe1e5, EditorSoundStamp));
    JSR_AWAY(0xe1e8, AT(PictureStamp));
    Clc(cpu, 0xe1eb);
    return Rts(cpu, 0xe1ec);
    }
}

/* $81:E1ED: B is held: act on the region under the cursor. Return carry set to leave the
 * editor. */
static RecompReturn EditorPressB(CpuState *cpu) {
    LdaAbs(cpu, 0xe1ed, EDITOR_REGION);
    CmpImm(cpu, 0xe1f0, 4);
    while (Bcs(cpu, 0xe1f3)) {}
    AslA(cpu, 0xe1f5);
    Tax(cpu, 0xe1f6);
    return JmpTableAway(cpu, 0xe1f7, EDITOR_B_ACTIONS);
}

/* $81:E202: B on the button to leave: close the editor without saving. With Y held, save the
 * picture first and count KEPT_AND_BACK. Return carry set. */
static RecompReturn EditorLeave(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xe202, PAD_BUTTONS);
    AndImm(cpu, 0xe205, BUTTON_B);
    if (Beq(cpu, 0xe208)) return EditorPressBDone(cpu);
    /* Y held: save it and show it on the file screen. */
    LdaAbs(cpu, 0xe20a, PAD_NOW);
    AndImm(cpu, 0xe20d, BUTTON_Y);
    if (!Beq(cpu, 0xe210)) {
        IncAbs(cpu, 0xe212, KEPT_AND_BACK);
        GUEST_CALL(JsrBody(cpu, 0xe215, FileSoundAccept));
        GUEST_CALL(JsrBody(cpu, 0xe218, PictureSave));
        JSL_AWAY(0xe21b, AT(KdcFlowFrameStep));
        LdaAbs(cpu, 0xe21f, SAVE_MEMBER);
        GUEST_CALL(JsrBody(cpu, 0xe222, MemberPictureExpand));
        JSL_AWAY(0xe225, AT(KdcFlowFrameStep));
        GUEST_CALL(QueueUpload(cpu, 0xe229, FILE_PICTURES_LIST));
        JSL_AWAY(0xe230, AT(KdcFlowFrameStep));
        Bra(cpu, 0xe234);
    } else {
        /* Leave without saving. */
        GUEST_CALL(JsrBody(cpu, 0xe236, FileSoundBack));
    }
    /* Hide the cursor and close the window. */
    SetAbs(cpu, 0xe239, CURSOR_X, CURSOR_HIDDEN);
    LdaImm(cpu, 0xe23f, UPLOAD_PICTURE);
    JSL_AWAY(0xe242, AT(EditorUpload));
    LdaImm(cpu, 0xe246, 1);
    JSR_AWAY(0xe249, AT(EditorWindow));
    /* Back to the screen with the files: slide, remove the sprites, restore colors and
     * display. */
    JSR_AWAY(0xe24c, AT(ScreenSlideRight));
    LdyAbs(cpu, 0xe24f, WHEEL_TASK);
    GUEST_CALL(JslGuest(cpu, 0xe252, AT(KdcHleTaskFree)));
    LdaImm(cpu, 0xe256, 7);
    JSL_AWAY(0xe259, AT(PaletteLoad));
    GUEST_CALL(JsrBody(cpu, 0xe25d, FileMenuColors));
    GUEST_CALL(JsrBody(cpu, 0xe260, FileScreenLayers));
    Sec(cpu, 0xe263);
    return Rts(cpu, 0xe264);
    }
}

/* $81:E265: B on the button for the whole picture: invert it. */
static RecompReturn EditorInvertPress(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xe265, PAD_BUTTONS);
    AndImm(cpu, 0xe268, BUTTON_B);
    if (Beq(cpu, 0xe26b)) return EditorPressBDone(cpu);
    GUEST_CALL(JsrBody(cpu, 0xe26d, FileSoundChoose));
    JSR_AWAY(0xe270, AT(PictureInvert));
    return EditorPressBDone(cpu);
    }
}

/* $81:E273: Return carry clear: stay in the editor. */
static RecompReturn EditorPressBDone(CpuState *cpu) {
    Clc(cpu, 0xe273);
    return Rts(cpu, 0xe274);
}

/* $81:E275: B on the picture: erase a pixel as long as it is held. The stamps cannot erase.
 * With the pen the carry is what the calls before left. */
static RecompReturn EditorErase(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xe275, TOOL);
    if (!Bne(cpu, 0xe278)) {
        /* The pen erases. */
        LdaAbs(cpu, 0xe27a, PAD_BUTTONS);
        AndImm(cpu, 0xe27d, BUTTON_B);
        if (!Beq(cpu, 0xe280)) {
            GUEST_CALL(JsrBody(cpu, 0xe282, EditorSoundErase));
        }
        LdaImm(cpu, 0xe285, COLOR_EMPTY);
        GUEST_CALL(JsrBody(cpu, 0xe288, PictureDrawPixel));
        GUEST_CALL(JsrBody(cpu, 0xe28b, EditedPictureEnlarge));
        LdaImm(cpu, 0xe28e, UPLOAD_ENLARGED);
        JSL_AWAY(0xe291, AT(EditorUpload));
        return Rts(cpu, 0xe295);
    }
    Clc(cpu, 0xe296);
    return Rts(cpu, 0xe297);
    }
}

/* $81:E298: Exchange drawn and empty pixels inside the border and show the result. */
static RecompReturn PictureInvert(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Reduce the picture to one bit per pixel. */
    SetDp(cpu, 0xe298, PICTURE_TARGET, STAMP_BUFFER);
    SetDp(cpu, 0xe29d, PICTURE_TARGET_BANK, 0x7e);
    GUEST_CALL(JsrBody(cpu, 0xe2a2, PictureReduce));
    /* Invert the 20 inner rows without the border at the sides. */
    LdxImm(cpu, 0xe2a5, 8);
    do {
        LdaAbsX(cpu, 0xe2a8, STAMP_BUFFER);
        EorImm(cpu, 0xe2ab, 0xffff);
        AndImm(cpu, 0xe2ae, 0xff3f);
        StaAbsX(cpu, 0xe2b1, STAMP_BUFFER);
        LdaAbsX(cpu, 0xe2b4, STAMP_BUFFER + 2);
        EorImm(cpu, 0xe2b7, 0xffff);
        AndImm(cpu, 0xe2ba, 0xfcff);
        StaAbsX(cpu, 0xe2bd, STAMP_BUFFER + 2);
        for (unsigned i = 0; i < 4; ++i)
            Inx(cpu, (uint16_t)(0xe2c0 + i));
        CpxImm(cpu, 0xe2c4, 0x58);
    } while (Bcc(cpu, 0xe2c7));
    /* Expand it again and show it. */
    SetDp(cpu, 0xe2c9, PICTURE_SOURCE, STAMP_BUFFER);
    SetDp(cpu, 0xe2ce, PICTURE_TARGET, EDITED_PICTURE);
    SetDp(cpu, 0xe2d3, PICTURE_TARGET_BANK, 0x7e);
    StaDp(cpu, 0xe2d8, PICTURE_SOURCE_BANK);
    LdaImm(cpu, 0xe2da, COLOR_DRAWN);
    LdxImm(cpu, 0xe2dd, COLOR_EMPTY);
    LdyImm(cpu, 0xe2e0, COLOR_BORDER);
    GUEST_CALL(JslBody(cpu, 0xe2e3, PictureExpand));
    JSL_AWAY(0xe2e7, AT(KdcFlowFrameStep));
    SetDp(cpu, 0xe2eb, ENLARGE_SOURCE, EDITED_PICTURE);
    SetDp(cpu, 0xe2f0, ENLARGE_SOURCE_BANK, 0x7e);
    GUEST_CALL(JsrBody(cpu, 0xe2f5, PictureEnlarge));
    LdaImm(cpu, 0xe2f8, UPLOAD_ENLARGED);
    JSL_AWAY(0xe2fb, AT(EditorUpload));
    return Rts(cpu, 0xe2ff);
    }
}

/* $81:E300: Turn the wheel while L or R is held, and run the editor for the stamps: this
 * only returns with the pen on top or when the editor ends. Return A = 0 to go on with the
 * pen; otherwise the carry is the result of PictureEditor. */
static RecompReturn EditorWheel(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Nothing to do for the pen. */
    LdaAbs(cpu, 0xe300, PAD_NOW);
    AndImm(cpu, 0xe303, BUTTONS_L_R);
    if (!Bne(cpu, 0xe306)) {
        LdaImm(cpu, 0xe308, 0);
        Clc(cpu, 0xe30b);
        return Rts(cpu, 0xe30c);
    }
    StzAbs(cpu, 0xe30d, WHEEL_TIME);
    for (;;) {
        /* At a full step the angle gives the tool. */
        LdyAbs(cpu, 0xe310, WHEEL_TASK);
        LdaAbsY(cpu, 0xe313, WHEEL_ANGLE);
        AndImm(cpu, 0xe316, WHEEL_BETWEEN);
        if (!Bne(cpu, 0xe319)) {
            LdaAbsY(cpu, 0xe31b, WHEEL_ANGLE);
            for (unsigned i = 0; i < 4; ++i)
                LsrA(cpu, (uint16_t)(0xe31e + i));
            StaAbs(cpu, 0xe322, TOOL);
        }
        /* Neither L nor R: stop at a full step. With the pen on top, go back to
         * PictureEditor. */
        LdyAbs(cpu, 0xe325, WHEEL_TASK);
        LdaAbs(cpu, 0xe328, PAD_NOW);
        AndImm(cpu, 0xe32b, BUTTONS_L_R);
        if (!Bne(cpu, 0xe32e)) {
            StzAbs(cpu, 0xe330, WHEEL_TIME);
            LdaAbsY(cpu, 0xe333, WHEEL_ANGLE);
            AndImm(cpu, 0xe336, WHEEL_BETWEEN);
            if (!Bne(cpu, 0xe339)) {
                SetAbsY(cpu, 0xe33b, WHEEL_TURN, 0);
                LdaAbs(cpu, 0xe341, TOOL);
                if (!Bne(cpu, 0xe344)) {
                    LdaImm(cpu, 0xe346, 0);
                    Clc(cpu, 0xe349);
                    return Rts(cpu, 0xe34a);
                }
            }
        }
        /* L turns back. After 32 frames the wheel turns twice as fast, from an even angle. */
        LdaAbs(cpu, 0xe34b, PAD_NOW);
        AndImm(cpu, 0xe34e, BUTTON_L);
        if (!Beq(cpu, 0xe351)) {
            LdxImm(cpu, 0xe353, 0xffff);
            IncAbs(cpu, 0xe356, WHEEL_TIME);
            LdaAbs(cpu, 0xe359, WHEEL_TIME);
            CmpImm(cpu, 0xe35c, WHEEL_FAST_AFTER);
            if (!Bcc(cpu, 0xe35f)) {
                SetAbs(cpu, 0xe361, WHEEL_TIME, WHEEL_FAST_AFTER);
                LdaAbsY(cpu, 0xe367, WHEEL_ANGLE);
                AndImm(cpu, 0xe36a, 0x7e);
                StaAbsY(cpu, 0xe36d, WHEEL_ANGLE);
                LdxImm(cpu, 0xe370, 0xfffe);
            }
            Txa(cpu, 0xe373);
            StaAbsY(cpu, 0xe374, WHEEL_TURN);
            LdaAbsY(cpu, 0xe377, WHEEL_ANGLE);
            AndImm(cpu, 0xe37a, WHEEL_BETWEEN);
            if (!Beq(cpu, 0xe37d)) {
                JmpAbs(cpu, 0xe37f);
            } else {
                GUEST_CALL(JsrBody(cpu, 0xe382, FileSoundCursor));
                JmpAbs(cpu, 0xe385);
            }
        } else {
            /* R turns on, in the same way. */
            LdaAbs(cpu, 0xe388, PAD_NOW);
            AndImm(cpu, 0xe38b, BUTTON_R);
            if (!Beq(cpu, 0xe38e)) {
                LdxImm(cpu, 0xe390, 1);
                IncAbs(cpu, 0xe393, WHEEL_TIME);
                LdaAbs(cpu, 0xe396, WHEEL_TIME);
                CmpImm(cpu, 0xe399, WHEEL_FAST_AFTER);
                if (!Bcc(cpu, 0xe39c)) {
                    SetAbs(cpu, 0xe39e, WHEEL_TIME, WHEEL_FAST_AFTER);
                    LdaAbsY(cpu, 0xe3a4, WHEEL_ANGLE);
                    AndImm(cpu, 0xe3a7, 0x7e);
                    StaAbsY(cpu, 0xe3aa, WHEEL_ANGLE);
                    LdxImm(cpu, 0xe3ad, 2);
                }
                Txa(cpu, 0xe3b0);
                StaAbsY(cpu, 0xe3b1, WHEEL_TURN);
                LdaAbsY(cpu, 0xe3b4, WHEEL_ANGLE);
                AndImm(cpu, 0xe3b7, WHEEL_BETWEEN);
                if (!Beq(cpu, 0xe3ba)) {
                    JmpAbs(cpu, 0xe3bc);
                } else {
                    GUEST_CALL(JsrBody(cpu, 0xe3bf, FileSoundCursor));
                    JmpAbs(cpu, 0xe3c2);
                }
            } else {
                /* Neither: A and B for the tool in use, or moving the picture. */
                LdaAbs(cpu, 0xe3c5, PAD_NOW);
                AndImm(cpu, 0xe3c8, BUTTON_A);
                if (!Beq(cpu, 0xe3cb)) {
                    JSR_AWAY(0xe3cd, AT(EditorPressA));
                    if (Bcc(cpu, 0xe3d0)) goto move_cursor;
                    LdaImm(cpu, 0xe3d2, 1);
                    Sec(cpu, 0xe3d5);
                    return Rts(cpu, 0xe3d6);
                }
                LdaAbs(cpu, 0xe3d7, PAD_NOW);
                AndImm(cpu, 0xe3da, BUTTON_B);
                if (!Beq(cpu, 0xe3dd)) {
                    JSR_AWAY(0xe3df, AT(EditorPressB));
                    if (Bcc(cpu, 0xe3e2)) goto move_cursor;
                    LdaImm(cpu, 0xe3e4, 1);
                    Clc(cpu, 0xe3e7);
                    return Rts(cpu, 0xe3e8);
                }
                JSR_AWAY(0xe3e9, AT(EditorMovePicture));
            }
        }
    move_cursor:
        /* The cursor moves while the wheel turns, too. */
        GUEST_CALL(JsrBody(cpu, 0xe3ec, EditorCursorMove));
        JSL_AWAY(0xe3ef, AT(KdcFlowFrameStep));
        JmpAbs(cpu, 0xe3f3);
    }
    }
}

const KdcRoutine kdc_picture_editor_routines[] = {
    { 0x81d8e3, 2, 0, EditorWindow, RESUMES(0xd8ef, 0xd94e) },
    { 0x81d94f, 2, 0, EditorWindowGrow, RESUMES(WITH_STATUS(0xd985, 0x20)) },
    { 0x81d999, 3, 0, EditorWheelTask, RESUMES(0xd9e8) },
    { 0x81da01, 3, 0, EditorColorsUpdate, NULL },
    { 0x81db02, 3, 0, EditorSpritesDraw, NULL },
    { 0x81dcb2, 2, 0, EditorMovePicture, RESUMES(0xdd26, 0xdd30, 0xdd34) },
    { 0x81dfd9, 2, 0, EditorCursorMove, NULL },
    { 0x81e0e1, 2, 0, PictureEditor, RESUMES(0xe0eb, 0xe0f1, 0xe0f8, 0xe102, 0xe115, 0xe11e,
        0xe133, 0xe139, 0xe144, 0xe153, 0xe15e) },
    { 0x81e161, 0, 0, EditorPressA, NULL },
    { 0x81e176, 2, 0, EditorKeep, RESUMES(0xe191, 0xe197) },
    { 0x81e199, 2, 0, EditorClear, NULL },
    { 0x81e1b9, 2, 0, EditorShowChange, NULL },
    { 0x81e1c3, 2, 0, EditorPressADone, NULL },
    { 0x81e1c5, 2, 0, EditorDraw, RESUMES(0xe1eb) },
    { 0x81e1ed, 0, 0, EditorPressB, NULL },
    { 0x81e202, 2, 0, EditorLeave, RESUMES(0xe21f, 0xe229, 0xe234, 0xe246, 0xe24c, 0xe24f,
        0xe25d) },
    { 0x81e265, 2, 0, EditorInvertPress, NULL },
    { 0x81e273, 2, 0, EditorPressBDone, NULL },
    { 0x81e275, 2, 0, EditorErase, RESUMES(0xe295) },
    { 0x81e298, 2, 0, PictureInvert, RESUMES(0xe2eb, 0xe2ff) },
    { 0x81e300, 2, 0, EditorWheel, RESUMES(0xe3d0, 0xe3e2, 0xe3ec, 0xe3f3) },
};
const unsigned kdc_picture_editor_routine_count =
    sizeof(kdc_picture_editor_routines) / sizeof(kdc_picture_editor_routines[0]);
