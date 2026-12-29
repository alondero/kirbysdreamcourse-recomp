/* The panel for spin and power, the pad of the demo and the shot number, $84:8F83-$84:94F3
 * and $84:9762-$84:9837.
 *
 * While the player chooses the spin, one task draws the panel at METER_X, METER_Y: the ball,
 * the point where it will be hit and the marks for the sides. When the shot starts, the same
 * kind of task draws the power meter, which slides in from the ball, fills by POWER and
 * changes its picture and three colors every eight steps of POWER. In a solo game it also
 * shows the energy that is left below the player.
 *
 * The attract demo shows a pad on the screen whose buttons follow the recorded input. The
 * number of the shot appears over the resting ball of a solo player.
 *
 * docs/shot-panel-and-status-bar.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_HELD = 0x67, PALETTES_CHANGED = 0xa0, COLOR_C6 = 0x058c,
    DIGIT_LAYOUTS = 0x83d212, ENERGY_MARK_X = 0x84919d, POWER_STEP_UPLOADS = 0x84924a,
    SPIN_SIDE_OFFSETS = 0x849291, SPIN_AHEAD_OFFSETS = 0x8492ab, POWER_BAR_LAYOUTS = 0x8492c5,
    POWER_FULL_LAYOUTS = 0x849343, METER_FRAME_LAYOUTS = 0x849349, SHOT_NUMBER_HEIGHTS = 0x84985f,
    POWER_COLORS = 0x98d36a,

    /* Direct page: arguments of the sprite queue. */
    DP_LAYOUT = 0xc0, DP_SCREEN_X = 0xc2,

    /* Task words of ShotPanel. */
    METER_FRAME = TASK_WORD_B,              /* its layout */
    ENERGY_MARKS = TASK_WORD_C,             /* a bit for each mark that is full */
    BLINK_FRAMES = TASK_WORD_D, POWER_STEP_SHOWN = TASK_WORD_H,

    /* Task words of ShotNumber. */
    SHOWN_NUMBER = TASK_WORD_B, ONES_DIGIT = TASK_WORD_A, TENS_DIGIT = TASK_WORD_C,
    BOB_FRAMES = TASK_WORD_D, BOB_STEP = TASK_WORD_H,

    /* Values. */
    SECOND_HALF = 2, BUTTON_R = 0x10, PANEL_COLOR_BYTES = 0x12, BUTTON_L = 0x20,
    POWER_LAST = 0x3f, BUTTON_X = 0x40, BUTTON_A = 0x80, PANEL_COLOR = 0xc6, BUTTON_RIGHT = 0x100,
    BUTTON_LEFT = 0x200, BUTTON_DOWN = 0x400, BUTTON_UP = 0x800, STEP_SIX_BYTES_TWICE = 0xc00,
    BUTTON_START = 0x1000, BUTTON_SELECT = 0x2000, BUTTON_Y = 0x4000, BUTTON_B = 0x8000,
    PANEL_LAYOUTS = 0x8d01, PANEL_BALL = 0x904c, PANEL_POINT = 0x9060, PANEL_AHEAD_MARK = 0x9065,
    PAD_BODY = 0x91f5, PAD_A_UP = 0x9245, PAD_B_UP = 0x924a, PAD_Y_UP = 0x924f, PAD_X_UP = 0x9254,
    PAD_L_DOWN = 0x9259, PAD_R_DOWN = 0x9263, PAD_UP_DOWN = 0x926d, PAD_DOWN_DOWN = 0x9272,
    PAD_LEFT_DOWN = 0x9277, PAD_RIGHT_DOWN = 0x927c, PAD_START_DOWN = 0x9281,
    PAD_SELECT_DOWN = 0x9286, ENERGY_FULL = 0x928b, ENERGY_EMPTY = 0x9290,
    SPIN_PICTURE_B = 0x9353, SPIN_PICTURE_A = 0x935c, METER_PICTURE = 0x9365,
    METER_PICTURE_FINAL_BATTLE = 0x940d, SPIN_COLORS = 0xd322, SPIN_COLORS_PLAYER_2 = 0xd334,
    METER_COLORS = 0xd346, METER_COLORS_PLAYER_2 = 0xd358, NUMBER_PUFF_A = 0xf193,
    NUMBER_PUFF_B = 0xf198,
};

static RecompReturn ShotPanelEnergyDraw(CpuState *cpu);
static RecompReturn ShotPanelPowerColors(CpuState *cpu);
static RecompReturn DemoPadPartDraw(CpuState *cpu);
static RecompReturn ShotNumberDigitDraw(CpuState *cpu);

/* $84:8F83: Task type $10 at the place of the ball: the panel for the spin when made with
 * SHOT_STARTED 0, the power meter otherwise. Runs until its maker ends it. */
static RecompReturn ShotPanel(CpuState *cpu) {
    GUEST_RESUMABLE {
    enum { ENERGY_BITS = 0xb0 };
    /* The frame of the meter depends on the level of power that the course allows. */
    LdaAbs(cpu, 0x8f83, SHOT_POWER_LEVEL);
    LdaWordTable(cpu, 0x8f86, METER_FRAME_LAYOUTS);
    StaAbsY(cpu, 0x8f8c, METER_FRAME);
    /* One bit for each full energy mark. */
    StzDp(cpu, 0x8f8f, ENERGY_BITS);
    Sep(cpu, 0x8f91, 0x20);
    LdyAbs(cpu, 0x8f93, PLAYER_ENERGY);
    LdxImm(cpu, 0x8f96, 0);
    do {
        Dey(cpu, 0x8f99);
        if (!Bmi(cpu, 0x8f9a)) {
            LdaLongX(cpu, 0x8f9c, BIT_MASKS);
            OraDp(cpu, 0x8fa0, ENERGY_BITS);
            StaDp(cpu, 0x8fa2, ENERGY_BITS);
        }
        Inx(cpu, 0x8fa4);
        CpxImm(cpu, 0x8fa5, 3);
    } while (Bcc(cpu, 0x8fa8));
    Rep(cpu, 0x8faa, 0x20);
    LdyDp(cpu, 0x8fac, DP_TASK);
    LdaDp(cpu, 0x8fae, ENERGY_BITS);
    StaAbsY(cpu, 0x8fb0, ENERGY_MARKS);
    SetAbsY(cpu, 0x8fb3, BLINK_FRAMES, 1);
    SetAbsY(cpu, 0x8fb9, TASK_LAYOUTS, PANEL_LAYOUTS);
    SetAbsY(cpu, 0x8fbf, TASK_SPRITE_BUCKET, 0);
    SetTaskUpdate(cpu, 0x8fc5, AT(ShotPanelDraw));
    /* Before the shot: only the spin. */
    LdaAbs(cpu, 0x8fd1, SHOT_STARTED);
    if (!Bne(cpu, 0x8fd4)) {
        JmpAbs(cpu, 0x8fd6);
    } else {
        /* The meter. POWER is negative while it slides in, so the callback leaves its bar
         * and frame out. */
        DecAbs(cpu, 0x8fd9, POWER);
        Tyx(cpu, 0x8fdc);
        StzAbsX(cpu, 0x8fdd, POWER_STEP_SHOWN);
        LdxImm(cpu, 0x8fe0, METER_COLORS);
        LdaAbs(cpu, 0x8fe3, TURN);
        if (!Beq(cpu, 0x8fe6)) LdxImm(cpu, 0x8fe8, METER_COLORS_PLAYER_2);
        LdaImm(cpu, 0x8feb, PANEL_COLOR_BYTES);
        LdyImm(cpu, 0x8fee, PANEL_COLOR);
        GUEST_CALL(JslGuest(cpu, 0x8ff1, AT(KdcHlePaletteCopy)));
        LdyDp(cpu, 0x8ff5, DP_TASK);
        GUEST_CALL(JsrBody(cpu, 0x8ff7, ShotPanelPowerColors));
        /* Its picture. In the final battle it has one of its own. */
        LdaImm(cpu, 0x8ffa, METER_PICTURE);
        LdxAbs(cpu, 0x8ffd, FINAL_BATTLE);
        if (!Beq(cpu, 0x9000)) LdaImm(cpu, 0x9002, METER_PICTURE_FINAL_BATTLE);
        GUEST_CALL(JslGuest(cpu, 0x9005, AT(KdcHleUploadListQueue)));
        LdyDp(cpu, 0x9009, DP_TASK);
        SetAbsY(cpu, 0x900b, TASK_ANIMATION, 0);
        LdaAbs(cpu, 0x9011, FINAL_BATTLE);
        if (!Bne(cpu, 0x9014)) {
            /* Three frames, 4 pixels further each time. The callback draws the frame at its
             * last place, 31. */
            LdaAbs(cpu, 0x9016, METER_X);
            AddImm(cpu, 0x9019, 0x14);
            StaDp(cpu, 0x901d, DP_SCREEN_X);
            LdaAbsY(cpu, 0x901f, METER_FRAME);
            StaDp(cpu, 0x9022, DP_LAYOUT);
            LdaImm(cpu, 0x9024, 1);
            LdyAbs(cpu, 0x9027, METER_Y);
            GUEST_CALL(JslGuest(cpu, 0x902a, AT(KdcSpriteQueueEnqueue)));
            SLEEP(0x902e, 0);
            LdaAbs(cpu, 0x9035, METER_X);
            AddImm(cpu, 0x9038, 0x18);
            StaDp(cpu, 0x903c, DP_SCREEN_X);
            LdaAbsY(cpu, 0x903e, METER_FRAME);
            StaDp(cpu, 0x9041, DP_LAYOUT);
            LdaImm(cpu, 0x9043, 1);
            LdyAbs(cpu, 0x9046, METER_Y);
            GUEST_CALL(JslGuest(cpu, 0x9049, AT(KdcSpriteQueueEnqueue)));
            SLEEP(0x904d, 0);
            LdaAbs(cpu, 0x9054, METER_X);
            AddImm(cpu, 0x9057, 0x1c);
            StaDp(cpu, 0x905b, DP_SCREEN_X);
            LdaAbsY(cpu, 0x905d, METER_FRAME);
            StaDp(cpu, 0x9060, DP_LAYOUT);
            LdaImm(cpu, 0x9062, 1);
            LdyAbs(cpu, 0x9065, METER_Y);
            GUEST_CALL(JslGuest(cpu, 0x9068, AT(KdcSpriteQueueEnqueue)));
            SLEEP(0x906c, 0);
        }
        /* In place: from here the bar shows POWER. */
        IncAbs(cpu, 0x9073, POWER);
        JmpAbs(cpu, 0x9076);
        goto show_power;
    }
    for (;;) {
        /* The colors of the player on turn, then two pictures in turn, 16 frames each. */
        LdxImm(cpu, 0x91a5, SPIN_COLORS);
        LdaAbs(cpu, 0x91a8, TURN);
        if (!Beq(cpu, 0x91ab)) LdxImm(cpu, 0x91ad, SPIN_COLORS_PLAYER_2);
        LdaImm(cpu, 0x91b0, PANEL_COLOR_BYTES);
        LdyImm(cpu, 0x91b3, PANEL_COLOR);
        GUEST_CALL(JslGuest(cpu, 0x91b6, AT(KdcHlePaletteCopy)));
        LdyDp(cpu, 0x91ba, DP_TASK);
        GUEST_CALL(QueueUpload(cpu, 0x91bc, SPIN_PICTURE_A));
        LdyDp(cpu, 0x91c3, DP_TASK);
        SetAbsY(cpu, 0x91c5, TASK_ANIMATION, 0);
        SLEEP(0x91cb, 15);
        GUEST_CALL(QueueUpload(cpu, 0x91d2, SPIN_PICTURE_B));
        LdyDp(cpu, 0x91d9, DP_TASK);
        SetAbsY(cpu, 0x91db, TASK_ANIMATION, 0);
        SLEEP(0x91e1, 15);
        GUEST_CALL(QueueUpload(cpu, 0x91e8, SPIN_PICTURE_A));
        LdyDp(cpu, 0x91ef, DP_TASK);
        SetAbsY(cpu, 0x91f1, TASK_ANIMATION, 1);
        SLEEP(0x91f7, 15);
        GUEST_CALL(QueueUpload(cpu, 0x91fe, SPIN_PICTURE_B));
        LdyDp(cpu, 0x9205, DP_TASK);
        SetAbsY(cpu, 0x9207, TASK_ANIMATION, 0);
        SLEEP(0x920d, 15);
        Bra(cpu, 0x9214);
    }
show_power:
    /* Follow the power. */
    SetAbsY(cpu, 0x9216, TASK_ANIMATION, 0);
    for (;;) {
        LdaAbs(cpu, 0x921c, POWER);
        CmpImm(cpu, 0x921f, POWER_LAST);
        if (!Bne(cpu, 0x9222)) {
            /* Full power is a step of its own, the ninth. */
            LdaImm(cpu, 0x9224, 8);
            Bra(cpu, 0x9227);
        } else {
            LsrA(cpu, 0x9229);
            LsrA(cpu, 0x922a);
            LsrA(cpu, 0x922b);
        }
        CmpAbsY(cpu, 0x922c, POWER_STEP_SHOWN);
        if (!Beq(cpu, 0x922f)) {
            /* Another step: its picture and its colors. */
            StaAbsY(cpu, 0x9231, POWER_STEP_SHOWN);
            LdaWordTable(cpu, 0x9234, POWER_STEP_UPLOADS);
            GUEST_CALL(JslGuest(cpu, 0x923a, AT(KdcHleUploadListQueue)));
            GUEST_CALL(JsrBody(cpu, 0x923e, ShotPanelPowerColors));
        }
        SLEEP(0x9241, 0);
        Bra(cpu, 0x9248);
    }
    }
}

/* $84:9079: Update callback of ShotPanel: draw the energy, the bar of the power, the chosen
 * point, the ball and the frame of the meter. In the final battle the bar and frame are not
 * sprites and are left out. */
static RecompReturn ShotPanelDraw(CpuState *cpu) {
    enum { POINT_X = 0xb6 };                 /* of the point where the ball is hit */
    GUEST_CALL(JsrBody(cpu, 0x9079, ShotPanelEnergyDraw));
    /* The bar, if there is any power. */
    SetAbs(cpu, 0x907c, SPRITE_PRIORITY, 0);
    LdaAbs(cpu, 0x9082, FINAL_BATTLE);
    if (!Bne(cpu, 0x9085)) {
        LdaAbs(cpu, 0x9087, POWER);
        if (!Beq(cpu, 0x908a)) {
            if (!Bmi(cpu, 0x908c)) {
                CmpAbs(cpu, 0x908e, POWER_MAX);
                if (!Bne(cpu, 0x9091)) {
                    /* Full. */
                    LdaAbs(cpu, 0x9093, SHOT_POWER_LEVEL);
                    LdaWordTable(cpu, 0x9096, POWER_FULL_LAYOUTS);
                    Bra(cpu, 0x909c);
                } else {
                    LdaWordTable(cpu, 0x909e, POWER_BAR_LAYOUTS);
                }
                /* 33 pixels right of the panel and 8 above its middle. */
                Pha(cpu, 0x90a4);
                LdaAbs(cpu, 0x90a5, METER_X);
                AddImm(cpu, 0x90a8, 0x21);
                Tax(cpu, 0x90ac);
                LdaAbs(cpu, 0x90ad, METER_Y);
                AddImm(cpu, 0x90b0, 0xfff8);
                Tay(cpu, 0x90b4);
                Pla(cpu, 0x90b5);
                GUEST_CALL(JslGuest(cpu, 0x90b6, AT(KdcSpriteQueueEnqueueStaged)));
            }
        }
    }
    /* The point where the ball is hit. X from the chosen side. */
    LdaAbs(cpu, 0x90ba, SPIN_SIDE);
    AslA(cpu, 0x90bd);
    Tax(cpu, 0x90be);
    LdaAbs(cpu, 0x90bf, METER_X);
    AddLongX(cpu, 0x90c2, SPIN_SIDE_OFFSETS);
    StaDp(cpu, 0x90c7, POINT_X);
    /* While the meter slides in, the point is hidden. */
    LdaAbs(cpu, 0x90c9, SHOT_STARTED);
    CmpImm(cpu, 0x90cc, 1);
    if (!Beq(cpu, 0x90cf)) {
        LdaAbs(cpu, 0x90d1, POWER);
        if (Bmi(cpu, 0x90d4)) goto draw_mark;
    }
    LdaAbs(cpu, 0x90d6, SPIN_AHEAD);
    AslA(cpu, 0x90d9);
    Tax(cpu, 0x90da);
    LdaAbs(cpu, 0x90db, METER_Y);
    AdcLongX(cpu, 0x90de, SPIN_AHEAD_OFFSETS);
    Tay(cpu, 0x90e2);
    LdxDp(cpu, 0x90e3, POINT_X);
    LdaImm(cpu, 0x90e5, PANEL_POINT);
    GUEST_CALL(JslGuest(cpu, 0x90e8, AT(KdcSpriteQueueEnqueueStaged)));
draw_mark:
    /* The mark for the chosen point ahead, at the same X. */
    LdaAbs(cpu, 0x90ec, CHOSEN_SPIN_AHEAD);
    AslA(cpu, 0x90ef);
    Tax(cpu, 0x90f0);
    LdaAbs(cpu, 0x90f1, METER_Y);
    AddLongX(cpu, 0x90f4, SPIN_AHEAD_OFFSETS);
    Tay(cpu, 0x90f9);
    LdxDp(cpu, 0x90fa, POINT_X);
    LdaImm(cpu, 0x90fc, PANEL_AHEAD_MARK);
    GUEST_CALL(JslGuest(cpu, 0x90ff, AT(KdcSpriteQueueEnqueueStaged)));
    /* The ball. */
    LdxDp(cpu, 0x9103, POINT_X);
    LdyAbs(cpu, 0x9105, METER_Y);
    LdaImm(cpu, 0x9108, PANEL_BALL);
    GUEST_CALL(JslGuest(cpu, 0x910b, AT(KdcSpriteQueueEnqueueStaged)));
    /* The frame of the meter, once it is in place. */
    LdaAbs(cpu, 0x910f, POWER);
    if (!Bmi(cpu, 0x9112)) {
        LdaAbs(cpu, 0x9114, FINAL_BATTLE);
        if (!Bne(cpu, 0x9117)) {
            LdaAbs(cpu, 0x9119, METER_X);
            AddImm(cpu, 0x911c, 0x1f);
            Tax(cpu, 0x9120);
            LdyDp(cpu, 0x9121, DP_TASK);
            LdaAbsY(cpu, 0x9123, METER_FRAME);
            LdyAbs(cpu, 0x9126, METER_Y);
            GUEST_CALL(JslGuest(cpu, 0x9129, AT(KdcSpriteQueueEnqueueStaged)));
        }
    }
    return Rtl(cpu, 0x912d);
}

/* $84:912E: Y = task. In a solo shot outside the demo and the final battle, draw four energy
 * marks below the player. The last full one blinks every 8 frames, as this shot will cost
 * it. */
static RecompReturn ShotPanelEnergyDraw(CpuState *cpu) {
    LdaAbs(cpu, 0x912e, DEMO_MODE);
    OraAbs(cpu, 0x9131, TWO_PLAYER);
    if (!Bne(cpu, 0x9134)) {
        LdaAbs(cpu, 0x9136, FINAL_BATTLE);
        if (!Bne(cpu, 0x9139)) {
            LdaAbs(cpu, 0x913b, SHOT_STARTED);
            if (Bne(cpu, 0x913e)) goto draw;
            (void)Beq(cpu, 0x9140);
        }
    }
    return Rts(cpu, 0x9142);
draw:
    /* Every 8 frames the last mark goes on or off. */
    DecTask(cpu, 0x9143, BLINK_FRAMES);
    if (!Bne(cpu, 0x9147)) {
        SetAbsY(cpu, 0x9149, BLINK_FRAMES, 8);
        LdaAbs(cpu, 0x914f, PLAYER_ENERGY);
        DecA(cpu, 0x9152);
        AndImm(cpu, 0x9153, 3);
        Tax(cpu, 0x9156);
        LdaLongX(cpu, 0x9157, BIT_MASKS);
        EorAbsY(cpu, 0x915b, ENERGY_MARKS);
        StaAbsY(cpu, 0x915e, ENERGY_MARKS);
    }
    /* Four marks in a row, 16 pixels apart, 32 pixels below the player. */
    LdxImm(cpu, 0x9161, 3);
    do {
        Phx(cpu, 0x9164);
        Phx(cpu, 0x9165);
        LdaLongX(cpu, 0x9166, BIT_MASKS);
        AndImm(cpu, 0x916a, 0xff);
        LdxImm(cpu, 0x916d, ENERGY_FULL);
        AndAbsY(cpu, 0x9170, ENERGY_MARKS);
        if (!Bne(cpu, 0x9173)) LdxImm(cpu, 0x9175, ENERGY_EMPTY);
        StxDp(cpu, 0x9178, DP_LAYOUT);
        Pla(cpu, 0x917a);
        AslA(cpu, 0x917b);
        Tax(cpu, 0x917c);
        LdaAbsY(cpu, 0x917d, TASK_SCREEN_X);
        AddLongX(cpu, 0x9180, ENERGY_MARK_X);
        StaDp(cpu, 0x9185, DP_SCREEN_X);
        LdaAbsY(cpu, 0x9187, TASK_SCREEN_Y);
        AddImm(cpu, 0x918a, 0x20);
        Tay(cpu, 0x918e);
        LdaImm(cpu, 0x918f, 0);
        GUEST_CALL(JslGuest(cpu, 0x9192, AT(KdcSpriteQueueEnqueue)));
        LdyDp(cpu, 0x9196, DP_TASK);
        Plx(cpu, 0x9198);
        Dex(cpu, 0x9199);
    } while (Bpl(cpu, 0x919a));
    return Rts(cpu, 0x919c);
}

/* $84:925C: Set colors $C6-$C8 for the player on turn and the step of the power. */
static RecompReturn ShotPanelPowerColors(CpuState *cpu) {
    LdyDp(cpu, 0x925c, DP_TASK);
    LdaAbsY(cpu, 0x925e, POWER_STEP_SHOWN);
    OraImm(cpu, 0x9261, STEP_SIX_BYTES_TWICE);
    StaLong(cpu, 0x9264, WRMPYA);
    /* The step times 12, and six bytes further for player 2. */
    LdaAbs(cpu, 0x9268, TURN_PLAYER);
    AslA(cpu, 0x926b);
    AddAbs(cpu, 0x926c, TURN_PLAYER);
    AdcLong(cpu, 0x9270, RDMPYL);
    Tax(cpu, 0x9274);
    for (unsigned i = 0; i < 3; ++i) {
        LdaLongX(cpu, (uint16_t)(0x9275 + 7 * i), (uint32_t)(POWER_COLORS + 2 * i));
        StaAbs(cpu, (uint16_t)(0x9279 + 7 * i), (uint16_t)(COLOR_C6 + 2 * i));
    }
    LdaImm(cpu, 0x928a, SECOND_HALF);
    TsbAbs(cpu, 0x928d, PALETTES_CHANGED);
    return Rts(cpu, 0x9290);
}

/* $84:9426: Task type $06: show the pad while the attract demo runs, then end. */
static RecompReturn DemoPad(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x9426, AT(DemoPadDraw));
    do {
        SLEEP(0x9432, 0);
        LdaAbs(cpu, 0x9439, DEMO_MODE);
    } while (Bne(cpu, 0x943c));
    LdyDp(cpu, 0x943e, DP_TASK);
    return JmlBody(cpu, 0x9440, KdcHleTaskFree);
    }
}

/* $84:9444: Update callback of DemoPad: draw the buttons that the demo holds, then the pad.
 * A, B, X and Y have a picture for the released button, the others for the pressed one. */
static RecompReturn DemoPadDraw(CpuState *cpu) {
    /* Released buttons. */
    LdaAbs(cpu, 0x9444, PAD_HELD);
    AndImm(cpu, 0x9447, BUTTON_A);
    if (!Bne(cpu, 0x944a)) {
        LdaImm(cpu, 0x944c, PAD_A_UP);
        GUEST_CALL(JsrBody(cpu, 0x944f, DemoPadPartDraw));
    }
    LdaAbs(cpu, 0x9452, PAD_HELD);
    AndImm(cpu, 0x9455, BUTTON_B);
    if (!Bne(cpu, 0x9458)) {
        LdaImm(cpu, 0x945a, PAD_B_UP);
        GUEST_CALL(JsrBody(cpu, 0x945d, DemoPadPartDraw));
    }
    LdaAbs(cpu, 0x9460, PAD_HELD);
    AndImm(cpu, 0x9463, BUTTON_Y);
    if (!Bne(cpu, 0x9466)) {
        LdaImm(cpu, 0x9468, PAD_Y_UP);
        GUEST_CALL(JsrBody(cpu, 0x946b, DemoPadPartDraw));
    }
    LdaAbs(cpu, 0x946e, PAD_HELD);
    AndImm(cpu, 0x9471, BUTTON_X);
    if (!Bne(cpu, 0x9474)) {
        LdaImm(cpu, 0x9476, PAD_X_UP);
        GUEST_CALL(JsrBody(cpu, 0x9479, DemoPadPartDraw));
    }
    /* Pressed ones: the shoulders. */
    LdaAbs(cpu, 0x947c, PAD_HELD);
    AndImm(cpu, 0x947f, BUTTON_L);
    if (!Beq(cpu, 0x9482)) {
        LdaImm(cpu, 0x9484, PAD_L_DOWN);
        GUEST_CALL(JsrBody(cpu, 0x9487, DemoPadPartDraw));
    }
    LdaAbs(cpu, 0x948a, PAD_HELD);
    AndImm(cpu, 0x948d, BUTTON_R);
    if (!Beq(cpu, 0x9490)) {
        LdaImm(cpu, 0x9492, PAD_R_DOWN);
        GUEST_CALL(JsrBody(cpu, 0x9495, DemoPadPartDraw));
    }
    /* The cross. */
    LdaAbs(cpu, 0x9498, PAD_HELD);
    AndImm(cpu, 0x949b, BUTTON_UP);
    if (!Beq(cpu, 0x949e)) {
        LdaImm(cpu, 0x94a0, PAD_UP_DOWN);
        GUEST_CALL(JsrBody(cpu, 0x94a3, DemoPadPartDraw));
    }
    LdaAbs(cpu, 0x94a6, PAD_HELD);
    AndImm(cpu, 0x94a9, BUTTON_DOWN);
    if (!Beq(cpu, 0x94ac)) {
        LdaImm(cpu, 0x94ae, PAD_DOWN_DOWN);
        GUEST_CALL(JsrBody(cpu, 0x94b1, DemoPadPartDraw));
    }
    LdaAbs(cpu, 0x94b4, PAD_HELD);
    AndImm(cpu, 0x94b7, BUTTON_LEFT);
    if (!Beq(cpu, 0x94ba)) {
        LdaImm(cpu, 0x94bc, PAD_LEFT_DOWN);
        GUEST_CALL(JsrBody(cpu, 0x94bf, DemoPadPartDraw));
    }
    LdaAbs(cpu, 0x94c2, PAD_HELD);
    AndImm(cpu, 0x94c5, BUTTON_RIGHT);
    if (!Beq(cpu, 0x94c8)) {
        LdaImm(cpu, 0x94ca, PAD_RIGHT_DOWN);
        GUEST_CALL(JsrBody(cpu, 0x94cd, DemoPadPartDraw));
    }
    /* Start and Select, then the pad itself. */
    LdaAbs(cpu, 0x94d0, PAD_HELD);
    AndImm(cpu, 0x94d3, BUTTON_START);
    if (!Beq(cpu, 0x94d6)) {
        LdaImm(cpu, 0x94d8, PAD_START_DOWN);
        GUEST_CALL(JsrBody(cpu, 0x94db, DemoPadPartDraw));
    }
    LdaAbs(cpu, 0x94de, PAD_HELD);
    AndImm(cpu, 0x94e1, BUTTON_SELECT);
    if (!Beq(cpu, 0x94e4)) {
        LdaImm(cpu, 0x94e6, PAD_SELECT_DOWN);
        GUEST_CALL(JsrBody(cpu, 0x94e9, DemoPadPartDraw));
    }
    LdaImm(cpu, 0x94ec, PAD_BODY);
    GUEST_CALL(JsrBody(cpu, 0x94ef, DemoPadPartDraw));
    return Rtl(cpu, 0x94f2);
}

/* $84:94F3: A = layout. Draw one part of the pad at (28, 28). */
static RecompReturn DemoPadPartDraw(CpuState *cpu) {
    StaDp(cpu, 0x94f3, DP_LAYOUT);
    LdaImm(cpu, 0x94f5, 0);
    LdxImm(cpu, 0x94f8, 0x1c);
    LdyImm(cpu, 0x94fb, 0x1c);
    GUEST_CALL(JslGuest(cpu, 0x94fe, AT(KdcHleSpriteSubmitScreen)));
    return Rts(cpu, 0x9502);
}

/* $84:9762: Task type $12 at the resting ball of a solo player, SHOWN_NUMBER = the shot:
 * after 12 frames two small pictures rise from the ball, then the number floats above it
 * until the shot starts. */
static RecompReturn ShotNumber(CpuState *cpu) {
    GUEST_RESUMABLE {
    enum { TENS = 0x43, ONES = 0x44 };       /* from NumberToDigits */
    /* Split the number into its digits. */
    LdaAbsY(cpu, 0x9762, SHOWN_NUMBER);
    GUEST_CALL(JslBody(cpu, 0x9765, NumberToDigits));
    GUEST_CALL(JslBody(cpu, 0x9769, NumberBlankZeros));
    LdyDp(cpu, 0x976d, DP_TASK);
    LdaDp(cpu, 0x976f, ONES);
    AndImm(cpu, 0x9771, 0xff);
    StaAbsY(cpu, 0x9774, ONES_DIGIT);
    LdaDp(cpu, 0x9777, TENS);
    AndImm(cpu, 0x9779, 0xff);
    StaAbsY(cpu, 0x977c, TENS_DIGIT);
    SetAbsY(cpu, 0x977f, BOB_STEP, 0);
    IncA(cpu, 0x9785);
    StaAbsY(cpu, 0x9786, BOB_FRAMES);
    SLEEP(0x9789, 11);
    /* Start 26 pixels above the ball. */
    LdaAbsY(cpu, 0x9790, TASK_SCREEN_Y);
    SubImm(cpu, 0x9793, 0x1a);
    StaAbsY(cpu, 0x9797, TASK_SCREEN_Y);
    SetTaskDraw(cpu, 0x979a, AT(ShotNumberRiseDraw));
    SetAbsY(cpu, 0x97a6, TASK_ANIMATION, NUMBER_PUFF_A);
    SLEEP(0x97ac, 2);
    SetAbsY(cpu, 0x97b3, TASK_ANIMATION, NUMBER_PUFF_B);
    SLEEP(0x97b9, 2);
    /* The number itself. */
    SetTaskDraw(cpu, 0x97c0, AT(ShotNumberDraw));
    SetTaskUpdate(cpu, 0x97cc, AT(ShotNumberBob));
    do {
        /* Until the player goes on from the first step of the shot. */
        SLEEP(0x97d8, 0);
        LdaAbs(cpu, 0x97df, SHOT_STARTED);
        DecA(cpu, 0x97e2);
    } while (Beq(cpu, 0x97e3));
    LdyDp(cpu, 0x97e5, DP_TASK);
    return JmlBody(cpu, 0x97e7, KdcHleTaskFree);
    }
}

/* $84:97EB: Draw callback of ShotNumber at first: draw the picture in TASK_ANIMATION, one
 * pixel higher every frame. */
static RecompReturn ShotNumberRiseDraw(CpuState *cpu) {
    LdaAbsY(cpu, 0x97eb, TASK_ANIMATION);
    StaDp(cpu, 0x97ee, DP_LAYOUT);
    LdaAbsY(cpu, 0x97f0, TASK_SCREEN_X);
    StaDp(cpu, 0x97f3, DP_SCREEN_X);
    LdaAbsY(cpu, 0x97f5, TASK_SCREEN_Y);
    Tay(cpu, 0x97f8);
    LdaImm(cpu, 0x97f9, 0);
    GUEST_CALL(JslGuest(cpu, 0x97fc, AT(KdcSpriteQueueEnqueue)));
    LdxDp(cpu, 0x9800, DP_TASK);
    DecAbsX(cpu, 0x9802, TASK_SCREEN_Y);
    return Rtl(cpu, 0x9805);
}

/* $84:9806: Update callback of ShotNumber: every 8 frames the next of four heights. */
static RecompReturn ShotNumberBob(CpuState *cpu) {
    DecTask(cpu, 0x9806, BOB_FRAMES);
    if (!Bne(cpu, 0x980a)) {
        SetAbsY(cpu, 0x980c, BOB_FRAMES, 8);
        LdaAbsY(cpu, 0x9812, BOB_STEP);
        IncA(cpu, 0x9815);
        AndImm(cpu, 0x9816, 3);
        StaAbsY(cpu, 0x9819, BOB_STEP);
    }
    return Rtl(cpu, 0x981c);
}

/* $84:981D: Draw callback of ShotNumber: one digit in the middle, or two digits 4 pixels to
 * each side. TENS_DIGIT is 10 or more for none. */
static RecompReturn ShotNumberDraw(CpuState *cpu) {
    LdxImm(cpu, 0x981d, 0);
    LdaAbsY(cpu, 0x9820, TENS_DIGIT);
    CmpImm(cpu, 0x9823, 0xa);
    if (!Bcs(cpu, 0x9826)) {
        LdxImm(cpu, 0x9828, 0xfffc);
        GUEST_CALL(JslBody(cpu, 0x982b, ShotNumberDigitDraw));
        LdyDp(cpu, 0x982f, DP_TASK);
        LdxImm(cpu, 0x9831, 4);
    }
    LdaAbsY(cpu, 0x9834, ONES_DIGIT);
    return ShotNumberDigitDraw(cpu);
}

/* $84:9837: A = digit, X = distance from the middle, Y = task. Draw a digit at the current
 * height. */
static RecompReturn ShotNumberDigitDraw(CpuState *cpu) {
    enum { FROM_MIDDLE = 0xb0 };
    StxDp(cpu, 0x9837, FROM_MIDDLE);
    LdaWordTable(cpu, 0x9839, DIGIT_LAYOUTS);
    StaDp(cpu, 0x983f, DP_LAYOUT);
    LdaAbsY(cpu, 0x9841, TASK_SCREEN_X);
    AddDp(cpu, 0x9844, FROM_MIDDLE);
    StaDp(cpu, 0x9847, DP_SCREEN_X);
    LdaAbsY(cpu, 0x9849, BOB_STEP);
    LdaWordTable(cpu, 0x984c, SHOT_NUMBER_HEIGHTS);
    Tyx(cpu, 0x9852);
    AddAbsX(cpu, 0x9853, TASK_SCREEN_Y);
    Tay(cpu, 0x9857);
    LdaImm(cpu, 0x9858, 0);
    return JmlBody(cpu, 0x985b, KdcSpriteQueueEnqueue);
}

const KdcRoutine kdc_shot_panel_routines[] = {
    { 0x848f83, 0, 0, ShotPanel, RESUMES(0x9035, 0x9054, 0x9073, 0x91d2, 0x91e8, 0x91fe, 0x9214,
        0x9248) },
    { 0x849079, 3, 0, ShotPanelDraw, NULL },
    { 0x84912e, 2, 0, ShotPanelEnergyDraw, NULL },
    { 0x84925c, 2, 0, ShotPanelPowerColors, NULL },
    { 0x849426, 3, 0, DemoPad, RESUMES(0x9439) },
    { 0x849444, 3, 0, DemoPadDraw, NULL },
    { 0x8494f3, 2, 0, DemoPadPartDraw, NULL },
    { 0x849762, 3, 0, ShotNumber, RESUMES(0x9790, 0x97b3, 0x97c0, 0x97df) },
    { 0x8497eb, 3, 0, ShotNumberRiseDraw, NULL },
    { 0x849806, 3, 0, ShotNumberBob, NULL },
    { 0x84981d, 3, 0, ShotNumberDraw, NULL },
    { 0x849837, 3, 0, ShotNumberDigitDraw, NULL },
};
const unsigned kdc_shot_panel_routine_count =
    sizeof(kdc_shot_panel_routines) / sizeof(kdc_shot_panel_routines[0]);
