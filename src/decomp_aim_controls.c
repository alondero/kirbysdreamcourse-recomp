/* The aiming controls, $81:A619-$81:A955 and $81:B555-$81:C1D4, with their windows in
 * bank $83: everything the player does from the start of a turn until the ball leaves.
 *
 * The aiming loop runs one frame at a time. It turns the shot, moves the camera, opens
 * the menu, the spin window and the score cards, and draws the preview
 * (decomp_aim_preview.c). When the player accepts, a task takes over: it moves the
 * camera, runs the spin mark and the power meter, and then sets the shot off.
 *
 * Every wait for a frame, and every call that may wait, goes back to the interpreter.
 * It enters this file again at the next instruction through kdc_aim_control_entries.
 * Five of the addresses are flow points; decomp_course_flow.c announces them and then
 * calls the KdcAim* functions at the end. */
#include "decomp_aim_controls.h"

#include "decomp_ball_state.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"

/* Bodies that this unit calls directly, for JslBody and JmlBody. */
enum {
    AT_StatusClear = AT(KdcHleAimStatusClear),
    AT_StatusHide = AT(KdcHleAimStatusHide),
    AT_WindowErase = AT(KdcHleAimWindowErase),
    AT_MenuUpload = AT(KdcHleAimMenuUpload),
    AT_StartSave = AT(KdcHleAimStartSave),
    AT_FaceAim = AT(KdcHleAimFaceAim),
    AT_SpinWindow = AT(KdcHleAimSpinWindow),
    AT_LookMove = AT(KdcHleAimLookMove),
    AT_StatusShow = AT(KdcHleAimStatusShow),
    AT_ArrowsDraw = AT(KdcHleAimArrowsDraw),
    AT_RomCheck = AT(KdcHleAimRomCheck),
};

enum {
    FADE_SPEED = 0x007f, TEMP = 0x00b0,

    /* Upload lists of bank $83 for the status bar. */
    STATUS_BAR_UPLOAD = 0xb096, STATUS_HIDE_UPLOAD = 0xb0a8, STATUS_CLEAR_UPLOAD = 0xb08d,
    /* Lists of bank $83 for the window that cuts the bar out of the scenery, by line. */
    STATUS_WINDOW_SOLO = 0xaf1b, STATUS_WINDOW_TWO_PLAYER = 0xaf28,
    MENU_TEXT_SINGLE_HOLE = 0xb052, MENU_TEXT_SOLO = 0xafe4, MENU_TEXT_TWO_PLAYER = 0xb01b,

    MENU_TILEMAP = 0x3c00,                  /* in video memory */
    TILE_BLANK = 0x3c1f, TILE_CURSOR = 0x3c40,

    /* Saved places of the mode loop, for ContextRestore. */
    CONTEXT_COURSE = 0x16cf, CONTEXT_MENU = 0x16d9, CONTEXT_MAP_SELECT = 0x16e3,

    ARROW_TOP = 0x8f07, ARROW_RIGHT = 0x8f11, ARROW_BOTTOM = 0x8ee9, ARROW_LEFT = 0x8ef3,

    BUTTON_R = 0x10, BUTTON_L = 0x20, BUTTONS_L_R = 0x30, BUTTON_A = 0x80, BUTTON_RIGHT = 0x100,
    BUTTON_LEFT = 0x200, BUTTON_DOWN = 0x400, BUTTON_UP = 0x800, PAD_CROSS = 0xf00,
    BUTTON_START = 0x1000, BUTTON_SELECT = 0x2000, BUTTON_Y = 0x4000, BUTTON_B = 0x8000,

    PATH_ROLLS = 0, PATH_FLIES = 1, PATH_BOUNCES = 2,     /* PREVIEW_KIND */
    POSE_STANCE = 4, POSE_TURNING = 5,                    /* PLAYER_POSE */
    MIDDLE_SPIN = 6, MOST_SPIN = 12,        /* CHOSEN_SPIN_SIDE, CHOSEN_SPIN_AHEAD */
    TASK_SHOT = 0x0d, TASK_SHOT_PANEL = 0x10, TASK_SHOT_NUMBER = 0x12, TASK_POWER_GLOW = 0x18,
    TASK_BALL_STANCE = 0x1a, TASK_SCENERY = 0x7e,
    VOLUME_BACK_TO_FULL = 0xfaff,           /* target $FF, step -6: full at once */
};

#define CHECKED_CODE 0x808117u
#define LOOK_SPEED_X 0x80dd07u
#define LOOK_SPEED_Y 0x80dd09u
#define CHECKED_SUM 0x81801au
#define SNAP_ANGLES 0x81b729u
#define MENU_CURSORS 0x81be74u
#define SHOT_CAMERA_DX 0x81c0f0u
#define SHOT_CAMERA_DY 0x81c0f8u
#define METER_PLACES 0x83b322u

static RecompReturn SpinWindowRight(CpuState *cpu);
static RecompReturn SpinWindowUp(CpuState *cpu);
static RecompReturn SpinWindowDown(CpuState *cpu);
static RecompReturn SpinWindowEnd(CpuState *cpu);
static RecompReturn TurnRightSnap(CpuState *cpu);
static RecompReturn TurnRightChanged(CpuState *cpu);
static RecompReturn TurnLeft(CpuState *cpu);
static RecompReturn TurnLeftSnap(CpuState *cpu);
static RecompReturn TurnLeftChanged(CpuState *cpu);
static RecompReturn LoftUp(CpuState *cpu);
static RecompReturn LoftUpFromFlight(CpuState *cpu);
static RecompReturn LoftUpFromRoll(CpuState *cpu);
static RecompReturn LoftUpToLoft(CpuState *cpu);
static RecompReturn LoftDown(CpuState *cpu);
static RecompReturn LoftDownFromRoll(CpuState *cpu);
static RecompReturn LoftDownFromFlight(CpuState *cpu);
static RecompReturn LoftDownFromLoft(CpuState *cpu);
static RecompReturn SnapAngle(CpuState *cpu);
static RecompReturn CardsEnter(CpuState *cpu);
static RecompReturn CardsFadeOut(CpuState *cpu);
static RecompReturn CardsSlideIn(CpuState *cpu);
static RecompReturn CardsSlideOut(CpuState *cpu);
static RecompReturn CardsFadeIn(CpuState *cpu);
static RecompReturn MenuClose(CpuState *cpu);
static RecompReturn MenuUp(CpuState *cpu);
static RecompReturn MenuDown(CpuState *cpu);
static RecompReturn MenuChoose(CpuState *cpu);
static RecompReturn MenuLeave(CpuState *cpu);
static RecompReturn MenuMove(CpuState *cpu);
static RecompReturn MenuCursor(CpuState *cpu);
static RecompReturn AimFrameMenu(CpuState *cpu);
static RecompReturn AimFrameMenuDone(CpuState *cpu);
static RecompReturn AimFrameLook(CpuState *cpu);
static RecompReturn AimFrameLooked(CpuState *cpu);
static RecompReturn AimFrameMenuOpened(CpuState *cpu);
static RecompReturn AimFrameCamera(CpuState *cpu);
static RecompReturn AimFrameStatus(CpuState *cpu);
static RecompReturn AimFrameEnd(CpuState *cpu);
static RecompReturn AimFramePoseTurning(CpuState *cpu);
static RecompReturn BossFrame(CpuState *cpu);
static RecompReturn BossFrameLook(CpuState *cpu);
static RecompReturn BossFrameCamera(CpuState *cpu);
static RecompReturn BossFrameEnd(CpuState *cpu);
static RecompReturn BossFramePoseTurning(CpuState *cpu);
static RecompReturn ShotTaskCamera(CpuState *cpu);
static RecompReturn PowerNext(CpuState *cpu);
static RecompReturn PowerStop(CpuState *cpu);
static RecompReturn ShotScene(CpuState *cpu);
static RecompReturn ShotTaskEnd(CpuState *cpu);
static RecompReturn SpinMove(CpuState *cpu);
static RecompReturn SpinMoved(CpuState *cpu);
static RecompReturn SpinSwing(CpuState *cpu);
static RecompReturn SpinSwingEnds(CpuState *cpu);
static RecompReturn SpinSwingBack(CpuState *cpu);
static RecompReturn SpinRepeat(CpuState *cpu);

/* JML to code that is not recovered; interpretation continues there. */
static RecompReturn JumpOut(CpuState *cpu, uint16_t pc, uint32_t target) {
    JmpLong(cpu, pc, (uint8_t)(target >> 16));
    return GuestResumeOriginal(cpu, (uint16_t)target);
}

/* ---- Status bar, menu and spin window ------------------------------------------------ */

/* $83:AEEB. Show the status bar. */
static RecompReturn StatusShow(CpuState *cpu) {
    LdaAbs(cpu, 0xaeeb, STATUS_HELD_BACK);
    if (!Beq(cpu, 0xaeee)) {
        return Rtl(cpu, 0xaef0);
    }
    LdaImm(cpu, 0xaef1, 1);
    StaAbs(cpu, 0xaef4, STATUS_SHOWN);
    StaAbs(cpu, 0xaef7, HUD_EVENTS_ON);
    LdaImm(cpu, 0xaefa, STATUS_BAR_UPLOAD);
    GUEST_CALL(JslGuest(cpu, 0xaefd, AT(KdcHleUploadListQueue)));
    LdaAbs(cpu, 0xaf01, TWO_PLAYER);
    if (!Bne(cpu, 0xaf04)) {
        LdyImm(cpu, 0xaf06, 0x0083);
        LdaImm(cpu, 0xaf09, STATUS_WINDOW_SOLO);
        Bra(cpu, 0xaf0c);
    } else {
        LdyImm(cpu, 0xaf0e, 0x0083);
        LdaImm(cpu, 0xaf11, STATUS_WINDOW_TWO_PLAYER);
    }
    StyAbs(cpu, 0xaf14, WINDOW_HDMA + 4);
    return JumpOut(cpu, 0xaf17, AT(KdcHleHdmaStageWindow1));
}

/* $83:AF82 */
static RecompReturn StatusHide(CpuState *cpu) {
    LdaImm(cpu, 0xaf82, 1);
    StaAbs(cpu, 0xaf85, HUD_EVENTS_ON);
    StzAbs(cpu, 0xaf88, STATUS_SHOWN);
    LdaImm(cpu, 0xaf8b, STATUS_HIDE_UPLOAD);
    GUEST_CALL(JslGuest(cpu, 0xaf8e, AT(KdcHleUploadListQueue)));
    return JumpOut(cpu, 0xaf92, AT(KdcHleHdmaDisableChannel4));
}

/* $83:AF96 */
static RecompReturn StatusClear(CpuState *cpu) {
    StzAbs(cpu, 0xaf96, STATUS_SHOWN);
    StzAbs(cpu, 0xaf99, HUD_EVENTS_ON);
    LdaImm(cpu, 0xaf9c, STATUS_CLEAR_UPLOAD);
    GUEST_CALL(JslGuest(cpu, 0xaf9f, AT(KdcHleUploadListQueue)));
    return JumpOut(cpu, 0xafa3, AT(KdcHleHdmaDisableChannel4));
}

/* $83:AFA7 */
static RecompReturn MenuOpen(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xafa7, StatusClear));
    IncAbs(cpu, 0xafab, MENU_OPEN);
    StzAbs(cpu, 0xafae, STATUS_SHOWN);
    StzAbs(cpu, 0xafb1, HUD_EVENTS_ON);
    LdaImm(cpu, 0xafb4, 0x000a);
    return GuestResumeOriginal(cpu, 0xafb7);  /* palettes */
}

/* $83:AFBB */
static RecompReturn MenuOpenText(CpuState *cpu) {
    LdaImm(cpu, 0xafbb, MENU_TEXT_SINGLE_HOLE);
    LdxAbs(cpu, 0xafbe, SINGLE_HOLE);
    if (!Bne(cpu, 0xafc1)) {
        LdaImm(cpu, 0xafc3, MENU_TEXT_SOLO);
        LdxAbs(cpu, 0xafc6, TWO_PLAYER);
        if (!Beq(cpu, 0xafc9)) {
            LdaImm(cpu, 0xafcb, MENU_TEXT_TWO_PLAYER);
        }
    }
    LdxImm(cpu, 0xafce, 0x0083);
    LdyImm(cpu, 0xafd1, 0x0011);
    return GuestResumeOriginal(cpu, 0xafd4);  /* menu window */
}

/* $83:AFD8 */
static RecompReturn MenuOpened(CpuState *cpu) {
    KDC_FLOW_POINT(cpu, 0xafd8);
    StzAbs(cpu, 0xafd8, MENU_CHOICE);
    return Rtl(cpu, 0xafdb);
}

/* $83:AFDC */
static RecompReturn MenuUpload(CpuState *cpu) {
    LdaImm(cpu, 0xafdc, WINDOW_UPLOAD);
    GUEST_CALL(JslGuest(cpu, 0xafdf, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xafe3);
}

/* $83:B214. B held: choose the spin before the shot. The path shows its effect. */
static RecompReturn SpinWindow(CpuState *cpu) {
    LdaAbs(cpu, 0xb214, SPIN_OPEN);
    if (!Bne(cpu, 0xb217)) {
        LdaImm(cpu, 0xb219, 1);
        StaAbs(cpu, 0xb21c, SPIN_OPEN);
        StzAbs(cpu, 0xb21f, SPIN_REPEAT);
        StzAbs(cpu, 0xb222, CURL_TIMER);
        LdaImm(cpu, 0xb225, 0xffff);
        StaAbs(cpu, 0xb228, POWER);
        LdxAbs(cpu, 0xb22b, TURN_PLAYER);
        LdaLongX(cpu, 0xb22e, METER_PLACES);
        Tax(cpu, 0xb232);
        StxAbs(cpu, 0xb233, METER_X);
        LdyImm(cpu, 0xb236, 0x00bf);
        StyAbs(cpu, 0xb239, METER_Y);
        LdaImm(cpu, 0xb23c, TASK_SHOT_PANEL);
        GUEST_CALL(JslGuest(cpu, 0xb23f, AT(KdcHleTaskCreateScreen)));
        StyAbs(cpu, 0xb243, SPIN_TASK);
        LdaAbs(cpu, 0xb246, STATUS_SHOWN);
        if (!Beq(cpu, 0xb249)) {
            GUEST_CALL(JslBody(cpu, 0xb24b, StatusHide));
        }
    }
    LdaImm(cpu, 0xb24f, 0x005a);
    StaAbs(cpu, 0xb252, STATUS_DELAY);
    StzAbs(cpu, 0xb255, HUD_EVENTS_ON);
    LdaAbs(cpu, 0xb258, PAD_HELD);
    AndImm(cpu, 0xb25b, PAD_CROSS);
    if (!Bne(cpu, 0xb25e)) {
        StzAbs(cpu, 0xb260, SPIN_REPEAT);
        JmpAbs(cpu, 0xb263);
        return SpinWindowEnd(cpu);
    }
    LdaAbs(cpu, 0xb266, PAD_HELD);
    AndImm(cpu, 0xb269, BUTTON_LEFT);
    if (Beq(cpu, 0xb26c)) return SpinWindowRight(cpu);
    LdaAbs(cpu, 0xb26e, SPIN_REPEAT);
    if (!Beq(cpu, 0xb271)) {
        IncAbs(cpu, 0xb273, SPIN_REPEAT);
        LdaAbs(cpu, 0xb276, SPIN_REPEAT);
        CmpImm(cpu, 0xb279, 0x000c);
        if (Bcc(cpu, 0xb27c)) return SpinWindowRight(cpu);
        StzAbs(cpu, 0xb27e, SPIN_REPEAT);
    }
    LdaAbs(cpu, 0xb281, CHOSEN_SPIN_SIDE);
    if (Beq(cpu, 0xb284)) return SpinWindowRight(cpu);
    DecAbs(cpu, 0xb286, CHOSEN_SPIN_SIDE);
    IncAbs(cpu, 0xb289, PREVIEW_STALE);
    IncAbs(cpu, 0xb28c, SPIN_REPEAT);
    return SpinWindowRight(cpu);
}

/* $83:B28F */
static RecompReturn SpinWindowRight(CpuState *cpu) {
    LdaAbs(cpu, 0xb28f, PAD_HELD);
    AndImm(cpu, 0xb292, BUTTON_RIGHT);
    if (Beq(cpu, 0xb295)) return SpinWindowUp(cpu);
    LdaAbs(cpu, 0xb297, SPIN_REPEAT);
    if (!Beq(cpu, 0xb29a)) {
        IncAbs(cpu, 0xb29c, SPIN_REPEAT);
        LdaAbs(cpu, 0xb29f, SPIN_REPEAT);
        CmpImm(cpu, 0xb2a2, 0x000c);
        if (Bcc(cpu, 0xb2a5)) return SpinWindowUp(cpu);
        StzAbs(cpu, 0xb2a7, SPIN_REPEAT);
    }
    LdaAbs(cpu, 0xb2aa, CHOSEN_SPIN_SIDE);
    CmpImm(cpu, 0xb2ad, MOST_SPIN);
    if (Bcs(cpu, 0xb2b0)) return SpinWindowUp(cpu);
    IncAbs(cpu, 0xb2b2, CHOSEN_SPIN_SIDE);
    IncAbs(cpu, 0xb2b5, PREVIEW_STALE);
    IncAbs(cpu, 0xb2b8, SPIN_REPEAT);
    return SpinWindowUp(cpu);
}

/* $83:B2BB */
static RecompReturn SpinWindowUp(CpuState *cpu) {
    LdaAbs(cpu, 0xb2bb, LOFT);
    if (Beq(cpu, 0xb2be)) return SpinWindowEnd(cpu);
    LdaAbs(cpu, 0xb2c0, PAD_HELD);
    AndImm(cpu, 0xb2c3, BUTTON_UP);
    if (Beq(cpu, 0xb2c6)) return SpinWindowDown(cpu);
    LdaAbs(cpu, 0xb2c8, SPIN_REPEAT);
    if (!Beq(cpu, 0xb2cb)) {
        IncAbs(cpu, 0xb2cd, SPIN_REPEAT);
        LdaAbs(cpu, 0xb2d0, SPIN_REPEAT);
        CmpImm(cpu, 0xb2d3, 0x000c);
        if (Bcc(cpu, 0xb2d6)) return SpinWindowDown(cpu);
        StzAbs(cpu, 0xb2d8, SPIN_REPEAT);
    }
    LdaAbs(cpu, 0xb2db, CHOSEN_SPIN_AHEAD);
    if (Beq(cpu, 0xb2de)) return SpinWindowDown(cpu);
    DecAbs(cpu, 0xb2e0, CHOSEN_SPIN_AHEAD);
    IncAbs(cpu, 0xb2e3, PREVIEW_STALE);
    IncAbs(cpu, 0xb2e6, SPIN_REPEAT);
    return SpinWindowDown(cpu);
}

/* $83:B2E9 */
static RecompReturn SpinWindowDown(CpuState *cpu) {
    LdaAbs(cpu, 0xb2e9, PAD_HELD);
    AndImm(cpu, 0xb2ec, BUTTON_DOWN);
    if (Beq(cpu, 0xb2ef)) return SpinWindowEnd(cpu);
    LdaAbs(cpu, 0xb2f1, SPIN_REPEAT);
    if (!Beq(cpu, 0xb2f4)) {
        IncAbs(cpu, 0xb2f6, SPIN_REPEAT);
        LdaAbs(cpu, 0xb2f9, SPIN_REPEAT);
        CmpImm(cpu, 0xb2fc, 0x000c);
        if (Bcc(cpu, 0xb2ff)) return SpinWindowEnd(cpu);
        StzAbs(cpu, 0xb301, SPIN_REPEAT);
    }
    LdaAbs(cpu, 0xb304, CHOSEN_SPIN_AHEAD);
    CmpImm(cpu, 0xb307, MOST_SPIN);
    if (Bcs(cpu, 0xb30a)) return SpinWindowEnd(cpu);
    IncAbs(cpu, 0xb30c, CHOSEN_SPIN_AHEAD);
    IncAbs(cpu, 0xb30f, PREVIEW_STALE);
    IncAbs(cpu, 0xb312, SPIN_REPEAT);
    return SpinWindowEnd(cpu);
}

/* $83:B315 */
static RecompReturn SpinWindowEnd(CpuState *cpu) {
    LdaAbs(cpu, 0xb315, CHOSEN_SPIN_SIDE);
    StaAbs(cpu, 0xb318, SPIN_SIDE);
    LdaAbs(cpu, 0xb31b, CHOSEN_SPIN_AHEAD);
    StaAbs(cpu, 0xb31e, SPIN_AHEAD);
    return Rtl(cpu, 0xb321);
}

/* $83:B326. Put back what was under the window. */
static RecompReturn WindowErase(CpuState *cpu) {
    LdaAbs(cpu, 0xb326, WINDOW_PLACE);
    Sec(cpu, 0xb329);
    SbcImm(cpu, 0xb32a, MENU_TILEMAP);
    AslA(cpu, 0xb32d);
    Clc(cpu, 0xb32e);
    AdcImm(cpu, 0xb32f, SCREEN_TILES);
    StaAbs(cpu, 0xb332, WINDOW_SOURCE);
    LdaImm(cpu, 0xb335, WINDOW_UPLOAD);
    GUEST_CALL(JslGuest(cpu, 0xb338, AT(KdcHleUploadListQueue)));
    return Rtl(cpu, 0xb33c);
}

/* ---- Turning the shot ---------------------------------------------------------------- */

/* $81:B555. Left and right turn the aim, one degree and then three a frame; L and R go to
 * the next multiple of 45 degrees. Up and down choose the kind of shot. */
static RecompReturn TurnShot(CpuState *cpu) {
    LdaAbs(cpu, 0xb555, PAD_HELD);
    AndImm(cpu, 0xb558, PAD_CROSS | BUTTONS_L_R);
    if (!Bne(cpu, 0xb55b)) {
        StzAbs(cpu, 0xb55d, TURN_REPEAT);
        return Rts(cpu, 0xb560);
    }
    LdaAbs(cpu, 0xb561, PAD_HELD);
    AndImm(cpu, 0xb564, BUTTON_RIGHT);
    if (!Bne(cpu, 0xb567)) {
        LdaAbs(cpu, 0xb569, PAD_PRESSED);
        AndImm(cpu, 0xb56c, BUTTON_R);
        if (Bne(cpu, 0xb56f)) return TurnRightSnap(cpu);
        Bra(cpu, 0xb571);
        return TurnLeft(cpu);
    }
    LdaAbs(cpu, 0xb573, TURN_REPEAT);
    if (!Beq(cpu, 0xb576)) {
        CmpImm(cpu, 0xb578, 0x000f);
        if (!Bcs(cpu, 0xb57b)) {
            IncAbs(cpu, 0xb57d, TURN_REPEAT);
            Bra(cpu, 0xb580);
            return TurnLeft(cpu);
        }
        LdaAbs(cpu, 0xb582, AIM_ANGLE);
        Sec(cpu, 0xb585);
        SbcImm(cpu, 0xb586, 3);
        Bra(cpu, 0xb589);
    } else {
        IncAbs(cpu, 0xb58b, TURN_REPEAT);
        LdaAbs(cpu, 0xb58e, AIM_ANGLE);
        DecA(cpu, 0xb591);
    }
    if (!Bpl(cpu, 0xb592)) {
        Clc(cpu, 0xb594);
        AdcImm(cpu, 0xb595, 0x0168);
    }
    StaAbs(cpu, 0xb598, AIM_ANGLE);
    Bra(cpu, 0xb59b);
    return TurnRightChanged(cpu);
}

/* $81:B59D */
static RecompReturn TurnRightSnap(CpuState *cpu) {
    StzAbs(cpu, 0xb59d, TURN_REPEAT);
    LdaImm(cpu, 0xb5a0, 0xffd3);
    GUEST_CALL(JsrBody(cpu, 0xb5a3, SnapAngle));
    StaAbs(cpu, 0xb5a6, AIM_ANGLE);
    return TurnRightChanged(cpu);
}

/* $81:B5A9 */
static RecompReturn TurnRightChanged(CpuState *cpu) {
    IncAbs(cpu, 0xb5a9, PREVIEW_STALE);
    return TurnLeft(cpu);
}

/* $81:B5AC */
static RecompReturn TurnLeft(CpuState *cpu) {
    LdaAbs(cpu, 0xb5ac, PAD_HELD);
    AndImm(cpu, 0xb5af, BUTTON_LEFT);
    if (!Bne(cpu, 0xb5b2)) {
        LdaAbs(cpu, 0xb5b4, PAD_PRESSED);
        AndImm(cpu, 0xb5b7, BUTTON_L);
        if (Bne(cpu, 0xb5ba)) return TurnLeftSnap(cpu);
        Bra(cpu, 0xb5bc);
        return LoftUp(cpu);
    }
    LdaAbs(cpu, 0xb5be, TURN_REPEAT);
    if (!Beq(cpu, 0xb5c1)) {
        CmpImm(cpu, 0xb5c3, 0x000f);
        if (!Bcs(cpu, 0xb5c6)) {
            IncAbs(cpu, 0xb5c8, TURN_REPEAT);
            Bra(cpu, 0xb5cb);
            return LoftUp(cpu);
        }
        LdaAbs(cpu, 0xb5cd, AIM_ANGLE);
        Clc(cpu, 0xb5d0);
        AdcImm(cpu, 0xb5d1, 3);
        Bra(cpu, 0xb5d4);
    } else {
        IncAbs(cpu, 0xb5d6, TURN_REPEAT);
        LdaAbs(cpu, 0xb5d9, AIM_ANGLE);
        IncA(cpu, 0xb5dc);
    }
    CmpImm(cpu, 0xb5dd, 0x0168);
    if (!Bcc(cpu, 0xb5e0)) {
        SbcImm(cpu, 0xb5e2, 0x0168);
    }
    StaAbs(cpu, 0xb5e5, AIM_ANGLE);
    Bra(cpu, 0xb5e8);
    return TurnLeftChanged(cpu);
}

/* $81:B5EA */
static RecompReturn TurnLeftSnap(CpuState *cpu) {
    StzAbs(cpu, 0xb5ea, TURN_REPEAT);
    LdaImm(cpu, 0xb5ed, 0x002d);
    GUEST_CALL(JsrBody(cpu, 0xb5f0, SnapAngle));
    StaAbs(cpu, 0xb5f3, AIM_ANGLE);
    return TurnLeftChanged(cpu);
}

/* $81:B5F6 */
static RecompReturn TurnLeftChanged(CpuState *cpu) {
    IncAbs(cpu, 0xb5f6, PREVIEW_STALE);
    return LoftUp(cpu);
}

/* $81:B5F9. From low to high PREVIEW_KIND is PATH_FLIES, PATH_ROLLS, PATH_BOUNCES: the pad
 * moves between them. */
static RecompReturn LoftUp(CpuState *cpu) {
    enum { UP_BY_KIND = 0xb611 };
    LdaAbs(cpu, 0xb5f9, PAD_HELD);
    AndImm(cpu, 0xb5fc, BUTTON_UP);
    if (!Bne(cpu, 0xb5ff)) {
        JmpAbs(cpu, 0xb601);
        return LoftDown(cpu);
    }
    LdaAbs(cpu, 0xb604, PREVIEW_KIND);
    CmpImm(cpu, 0xb607, 3);
    if (Bcs(cpu, 0xb60a)) return GuestResumeOriginal(cpu, 0xb60a);  /* hangs */
    AslA(cpu, 0xb60c);
    Tax(cpu, 0xb60d);
    switch (JmpTableX(cpu, 0xb60e, UP_BY_KIND)) {
    case 0xb62e: return LoftUpFromRoll(cpu);
    case 0xb617: return LoftUpFromFlight(cpu);
    default: return Rts(cpu, 0xb65c);
    }
}

/* $81:B617 */
static RecompReturn LoftUpFromFlight(CpuState *cpu) {
    LdaAbs(cpu, 0xb617, PAD_PRESSED);
    AndImm(cpu, 0xb61a, BUTTON_UP);
    if (!Bne(cpu, 0xb61d)) {
        JmpAbs(cpu, 0xb61f);
        return LoftDown(cpu);
    }
    LdaImm(cpu, 0xb622, PATH_ROLLS);
    StaAbs(cpu, 0xb625, PREVIEW_KIND);
    IncAbs(cpu, 0xb628, TURN_REPEAT);
    JmpAbs(cpu, 0xb62b);
    IncAbs(cpu, 0xb65d, PREVIEW_STALE);
    return Rts(cpu, 0xb660);
}

/* $81:B62E */
static RecompReturn LoftUpFromRoll(CpuState *cpu) {
    LdaAbs(cpu, 0xb62e, TURN_REPEAT);
    if (Beq(cpu, 0xb631)) return LoftUpToLoft(cpu);
    CmpImm(cpu, 0xb633, 0x001e);
    if (Bcs(cpu, 0xb636)) return LoftUpToLoft(cpu);
    IncAbs(cpu, 0xb638, TURN_REPEAT);
    JmpAbs(cpu, 0xb63b);
    return Rts(cpu, 0xb660);
}

/* $81:B63E */
static RecompReturn LoftUpToLoft(CpuState *cpu) {
    StzAbs(cpu, 0xb63e, SHOT_ROLLS);
    LdaImm(cpu, 0xb641, PATH_BOUNCES);
    StaAbs(cpu, 0xb644, PREVIEW_KIND);
    LdaImm(cpu, 0xb647, MIDDLE_SPIN);
    StaAbs(cpu, 0xb64a, CHOSEN_SPIN_SIDE);
    LdaImm(cpu, 0xb64d, MIDDLE_SPIN);
    StaAbs(cpu, 0xb650, CHOSEN_SPIN_AHEAD);
    LdaImm(cpu, 0xb653, 0x003c);
    StaAbs(cpu, 0xb656, LOFT);
    JmpAbs(cpu, 0xb659);
    IncAbs(cpu, 0xb65d, PREVIEW_STALE);
    return Rts(cpu, 0xb660);
}

/* $81:B661 */
static RecompReturn LoftDown(CpuState *cpu) {
    enum { DOWN_BY_KIND = 0xb679 };
    LdaAbs(cpu, 0xb661, PAD_HELD);
    AndImm(cpu, 0xb664, BUTTON_DOWN);
    if (!Bne(cpu, 0xb667)) {
        JmpAbs(cpu, 0xb669);
    } else {
        LdaAbs(cpu, 0xb66c, PREVIEW_KIND);
        CmpImm(cpu, 0xb66f, 3);
        if (Bcs(cpu, 0xb672)) return GuestResumeOriginal(cpu, 0xb672);  /* hangs */
        AslA(cpu, 0xb674);
        Tax(cpu, 0xb675);
        switch (JmpTableX(cpu, 0xb676, DOWN_BY_KIND)) {
        case 0xb67f: return LoftDownFromRoll(cpu);
        case 0xb696: return LoftDownFromFlight(cpu);
        default: return LoftDownFromLoft(cpu);
        }
    }
    return Rts(cpu, 0xb6c2);
}

/* $81:B67F */
static RecompReturn LoftDownFromRoll(CpuState *cpu) {
    LdaAbs(cpu, 0xb67f, PAD_PRESSED);
    AndImm(cpu, 0xb682, BUTTON_DOWN);
    if (!Bne(cpu, 0xb685)) {
        JmpAbs(cpu, 0xb687);
    } else {
        StzAbs(cpu, 0xb68a, TURN_REPEAT);
        LdaImm(cpu, 0xb68d, PATH_FLIES);
        StaAbs(cpu, 0xb690, PREVIEW_KIND);
        JmpAbs(cpu, 0xb693);
        IncAbs(cpu, 0xb6bf, PREVIEW_STALE);
    }
    return Rts(cpu, 0xb6c2);
}

/* $81:B696 */
static RecompReturn LoftDownFromFlight(CpuState *cpu) {
    LdaAbs(cpu, 0xb696, PREVIEW_STALE);
    if (!Beq(cpu, 0xb699)) {
        JmpAbs(cpu, 0xb69b);
    } else {
        StzAbs(cpu, 0xb69e, TURN_REPEAT);
        JmpAbs(cpu, 0xb6a1);
    }
    return Rts(cpu, 0xb6c2);
}

/* $81:B6A4 */
static RecompReturn LoftDownFromLoft(CpuState *cpu) {
    IncAbs(cpu, 0xb6a4, SHOT_ROLLS);
    LdaImm(cpu, 0xb6a7, PATH_ROLLS);
    StaAbs(cpu, 0xb6aa, PREVIEW_KIND);
    LdaImm(cpu, 0xb6ad, MIDDLE_SPIN);
    StaAbs(cpu, 0xb6b0, CHOSEN_SPIN_SIDE);
    LdaImm(cpu, 0xb6b3, MIDDLE_SPIN);
    StaAbs(cpu, 0xb6b6, CHOSEN_SPIN_AHEAD);
    LdaImm(cpu, 0xb6b9, 0);
    StaAbs(cpu, 0xb6bc, LOFT);
    IncAbs(cpu, 0xb6bf, PREVIEW_STALE);
    return Rts(cpu, 0xb6c2);
}

/* $81:B6C3. A = the next multiple of 45 degrees below the aim if A is negative, else above
 * it. */
static RecompReturn SnapAngle(CpuState *cpu) {
    StaDp(cpu, 0xb6c3, TEMP);
    LdxAbs(cpu, 0xb6c5, AIM_ANGLE);
    LdaLongX(cpu, 0xb6c8, SNAP_ANGLES);
    LdxDp(cpu, 0xb6cc, TEMP);
    if (!Bmi(cpu, 0xb6ce)) {
        AndImm(cpu, 0xb6d0, 0x000f);
        Bra(cpu, 0xb6d3);
    } else {
        AndImm(cpu, 0xb6d5, 0x00f0);
        LsrA(cpu, 0xb6d8);
        LsrA(cpu, 0xb6d9);
        LsrA(cpu, 0xb6da);
        LsrA(cpu, 0xb6db);
    }
    OraImm(cpu, 0xb6dc, 0x2d00);
    StaLong(cpu, 0xb6df, WRMPYA);
    Nop(cpu, 0xb6e3);
    Nop(cpu, 0xb6e4);
    Nop(cpu, 0xb6e5);
    Nop(cpu, 0xb6e6);
    LdaLong(cpu, 0xb6e7, RDMPYL);
    return Rts(cpu, 0xb6eb);
}

/* ---- Looking round ------------------------------------------------------------------- */

/* $81:B8EB. How far the camera may move from the course. */
static RecompReturn LookLimits(CpuState *cpu) {
    LdaImm(cpu, 0xb8eb, 0);
    StaAbs(cpu, 0xb8ee, LOOK_BOTTOM);
    LdaImm(cpu, 0xb8f1, 0xffe0);
    StaAbs(cpu, 0xb8f4, LOOK_LEFT);
    LdaAbs(cpu, 0xb8f7, COURSE_PIXEL_WIDTH);
    StaAbs(cpu, 0xb8fa, LOOK_RIGHT);
    LdaAbs(cpu, 0xb8fd, COURSE_PIXEL_HEIGHT);
    Clc(cpu, 0xb900);
    AdcImm(cpu, 0xb901, 0x00e0);
    StaAbs(cpu, 0xb904, LOOK_TOP);
    return Rtl(cpu, 0xb907);
}

/* $81:B908. The blinking arrows at the edges where the camera can still move. */
static RecompReturn ArrowsDraw(CpuState *cpu) {
    LdaAbs(cpu, 0xb908, ARROWS);
    if (!Bne(cpu, 0xb90b)) {
        return Rtl(cpu, 0xb90d);
    }
    AndImm(cpu, 0xb90e, 2);
    if (!Bne(cpu, 0xb911)) {
        OraImm(cpu, 0xb913, 2);
        StaAbs(cpu, 0xb916, ARROWS);
        StzAbs(cpu, 0xb919, ARROW_TIMER);
    }
    DecAbs(cpu, 0xb91c, ARROW_TIMER);
    if (!Bpl(cpu, 0xb91f)) {
        LdaAbs(cpu, 0xb921, ARROWS);
        EorImm(cpu, 0xb924, 4);
        StaAbs(cpu, 0xb927, ARROWS);
        LdxImm(cpu, 0xb92a, 0x0013);
        AndImm(cpu, 0xb92d, 4);
        if (!Bne(cpu, 0xb930)) {
            LdxImm(cpu, 0xb932, 9);
        }
        StxAbs(cpu, 0xb935, ARROW_TIMER);
    }
    LdaAbs(cpu, 0xb938, ARROWS);
    AndImm(cpu, 0xb93b, 4);
    if (!Bne(cpu, 0xb93e)) {
        JmpAbs(cpu, 0xb940);
    } else {
        LdaImm(cpu, 0xb943, 0);
        StaAbs(cpu, 0xb946, SPRITE_PRIORITY);
        LdaAbs(cpu, 0xb949, CAMERA_Y);
        Sec(cpu, 0xb94c);
        SbcAbs(cpu, 0xb94d, LOOK_TOP);
        if (!Bpl(cpu, 0xb950)) {
            LdaImm(cpu, 0xb952, ARROW_TOP);
            LdxImm(cpu, 0xb955, 0x0080);
            LdyImm(cpu, 0xb958, 8);
            GUEST_CALL(JslGuest(cpu, 0xb95b, AT(KdcSpriteQueueEnqueueStaged)));
        }
        LdaAbs(cpu, 0xb95f, CAMERA_X);
        Sec(cpu, 0xb962);
        SbcAbs(cpu, 0xb963, LOOK_RIGHT);
        if (!Bpl(cpu, 0xb966)) {
            LdaImm(cpu, 0xb968, ARROW_RIGHT);
            LdxImm(cpu, 0xb96b, 0x00e8);
            LdyImm(cpu, 0xb96e, 0x0050);
            GUEST_CALL(JslGuest(cpu, 0xb971, AT(KdcSpriteQueueEnqueueStaged)));
        }
        LdaAbs(cpu, 0xb975, CAMERA_Y);
        Sec(cpu, 0xb978);
        SbcAbs(cpu, 0xb979, LOOK_BOTTOM);
        if (!Bmi(cpu, 0xb97c)) {
            LdaImm(cpu, 0xb97e, ARROW_BOTTOM);
            LdxImm(cpu, 0xb981, 0x0080);
            LdyImm(cpu, 0xb984, 0x00a0);
            GUEST_CALL(JslGuest(cpu, 0xb987, AT(KdcSpriteQueueEnqueueStaged)));
        }
        LdaAbs(cpu, 0xb98b, CAMERA_X);
        Sec(cpu, 0xb98e);
        SbcAbs(cpu, 0xb98f, LOOK_LEFT);
        if (!Bmi(cpu, 0xb992)) {
            LdaImm(cpu, 0xb994, ARROW_LEFT);
            LdxImm(cpu, 0xb997, 0x0018);
            LdyImm(cpu, 0xb99a, 0x0050);
            GUEST_CALL(JslGuest(cpu, 0xb99d, AT(KdcSpriteQueueEnqueueStaged)));
        }
    }
    return Rtl(cpu, 0xb9a1);
}

/* $81:B9A2. Move the camera with the pad. */
static RecompReturn LookMove(CpuState *cpu) {
    LdaAbs(cpu, 0xb9a2, PAD_HELD);
    Tay(cpu, 0xb9a5);
    Tya(cpu, 0xb9a6);
    AndImm(cpu, 0xb9a7, BUTTON_RIGHT);
    if (!Beq(cpu, 0xb9aa)) {
        LdaAbs(cpu, 0xb9ac, CAMERA_X);
        Tax(cpu, 0xb9af);
        Sec(cpu, 0xb9b0);
        SbcAbs(cpu, 0xb9b1, LOOK_RIGHT);
        if (!Bpl(cpu, 0xb9b4)) {
            Txa(cpu, 0xb9b6);
            Clc(cpu, 0xb9b7);
            AdcLong(cpu, 0xb9b8, LOOK_SPEED_X);
            StaAbs(cpu, 0xb9bc, CAMERA_X);
        }
    }
    Tya(cpu, 0xb9bf);
    AndImm(cpu, 0xb9c0, BUTTON_LEFT);
    if (!Beq(cpu, 0xb9c3)) {
        LdaAbs(cpu, 0xb9c5, CAMERA_X);
        Tax(cpu, 0xb9c8);
        Sec(cpu, 0xb9c9);
        SbcAbs(cpu, 0xb9ca, LOOK_LEFT);
        if (!Bmi(cpu, 0xb9cd)) {
            Txa(cpu, 0xb9cf);
            Sec(cpu, 0xb9d0);
            SbcLong(cpu, 0xb9d1, LOOK_SPEED_X);
            StaAbs(cpu, 0xb9d5, CAMERA_X);
        }
    }
    Tya(cpu, 0xb9d8);
    AndImm(cpu, 0xb9d9, BUTTON_UP);
    if (!Beq(cpu, 0xb9dc)) {
        LdaAbs(cpu, 0xb9de, CAMERA_Y);
        Tax(cpu, 0xb9e1);
        Sec(cpu, 0xb9e2);
        SbcAbs(cpu, 0xb9e3, LOOK_TOP);
        if (!Bpl(cpu, 0xb9e6)) {
            Txa(cpu, 0xb9e8);
            Clc(cpu, 0xb9e9);
            AdcLong(cpu, 0xb9ea, LOOK_SPEED_Y);
            StaAbs(cpu, 0xb9ee, CAMERA_Y);
        }
    }
    Tya(cpu, 0xb9f1);
    AndImm(cpu, 0xb9f2, BUTTON_DOWN);
    if (!Beq(cpu, 0xb9f5)) {
        LdaAbs(cpu, 0xb9f7, CAMERA_Y);
        Tax(cpu, 0xb9fa);
        Sec(cpu, 0xb9fb);
        SbcAbs(cpu, 0xb9fc, LOOK_BOTTOM);
        if (!Bmi(cpu, 0xb9ff)) {
            Txa(cpu, 0xba01);
            Sec(cpu, 0xba02);
            SbcLong(cpu, 0xba03, LOOK_SPEED_Y);
            StaAbs(cpu, 0xba07, CAMERA_Y);
        }
    }
    return Rtl(cpu, 0xba0a);
}

/* $81:BAF3. The path starts where the ball is. */
static RecompReturn StartSave(CpuState *cpu) {
    LdaAbs(cpu, 0xbaf3, X_FRACTION);
    StaAbs(cpu, 0xbaf6, START_X_FRACTION);
    LdaAbs(cpu, 0xbaf9, X_CELL);
    StaAbs(cpu, 0xbafc, START_X);
    LdaAbs(cpu, 0xbaff, Y_FRACTION);
    StaAbs(cpu, 0xbb02, START_Y_FRACTION);
    LdaAbs(cpu, 0xbb05, Y_CELL);
    StaAbs(cpu, 0xbb08, START_Y);
    LdaAbs(cpu, 0xbb0b, Z_FRACTION);
    StaAbs(cpu, 0xbb0e, START_Z_FRACTION);
    LdaAbs(cpu, 0xbb11, Z_LEVEL);
    StaAbs(cpu, 0xbb14, START_Z);
    return Rtl(cpu, 0xbb17);
}

/* $81:BCA0. Kirby faces the way of the shot. */
static RecompReturn FaceAim(CpuState *cpu) {
    LdxAbs(cpu, 0xbca0, VIEW_ANGLE);
    LdaLongX(cpu, 0xbca3, HEADING_SIXTEENTHS);
    AndImm(cpu, 0xbca7, 0x00ff);
    LdxAbs(cpu, 0xbcaa, TURN_PLAYER);
    LsrA(cpu, 0xbcad);
    StaAbsX(cpu, 0xbcae, PLAYER_FACING_FINE);
    LsrA(cpu, 0xbcb1);
    StaAbsX(cpu, 0xbcb2, PLAYER_FACING);
    return Rtl(cpu, 0xbcb5);
}

/* ---- The score cards ----------------------------------------------------------------- */

/* $81:BCB6. Select shows the score cards until it is pressed again. */
static RecompReturn ScoreCardsLook(CpuState *cpu) {
    LdaAbs(cpu, 0xbcb6, SINGLE_HOLE);
    if (!Bne(cpu, 0xbcb9)) {
        LdaAbs(cpu, 0xbcbb, PAD_PRESSED);
        AndImm(cpu, 0xbcbe, BUTTON_SELECT);
        if (Bne(cpu, 0xbcc1)) return CardsEnter(cpu);
    }
    return Rts(cpu, 0xbcc3);
}

/* $81:BCC4 */
static RecompReturn CardsEnter(CpuState *cpu) {
    LdaImm(cpu, 0xbcc4, 0xff01);
    StaAbs(cpu, 0xbcc7, FADE_SPEED);
    return CardsFadeOut(cpu);
}

/* $81:BCCA */
static RecompReturn CardsFadeOut(CpuState *cpu) {
    GUEST_CALL(JsrGuest(cpu, 0xbcca, AT(KdcHleAimIdle)));
    return GuestResumeOriginal(cpu, 0xbccd);
}

/* $81:BCD1 */
static RecompReturn CardsFadedOut(CpuState *cpu) {
    LdaAbs(cpu, 0xbcd1, BRIGHTNESS - 1);  /* negative: the screen is blank */
    if (Bpl(cpu, 0xbcd4)) return CardsFadeOut(cpu);
    IncAbs(cpu, 0xbcd6, CARDS_LOADING);
    GUEST_CALL(JslGuest(cpu, 0xbcd9, AT(KdcHleTaskSuspendAll)));
    LdaImm(cpu, 0xbcdd, TASK_SCENERY);
    GUEST_CALL(JslGuest(cpu, 0xbce0, AT(KdcHleTaskFind)));
    GUEST_CALL(JslGuest(cpu, 0xbce4, AT(KdcHleTaskResumeOne)));
    LdaImm(cpu, 0xbce8, 0xffff);
    StaAbs(cpu, 0xbceb, SPRITES_HELD);
    GUEST_CALL(JslBody(cpu, 0xbcee, StatusClear));
    return GuestResumeOriginal(cpu, 0xbcf2);  /* score cards */
}

/* $81:BCF6. Only the cards and the text, without sprites. */
static RecompReturn CardsLayers(CpuState *cpu) {
    Sep(cpu, 0xbcf6, 0x20);
    LdaImm(cpu, 0xbcf8, 0x15);
    StaLong(cpu, 0xbcfa, TM);
    LdaImm(cpu, 0xbcfe, 0);
    StaLong(cpu, 0xbd00, BG12NBA);
    Rep(cpu, 0xbd04, 0x20);
    return GuestResumeOriginal(cpu, 0xbd06);  /* a frame */
}

/* $81:BD0A */
static RecompReturn CardsShow(CpuState *cpu) {
    LdaImm(cpu, 0xbd0a, 0x0101);
    StaAbs(cpu, 0xbd0d, FADE_SPEED);
    LdaImm(cpu, 0xbd10, 0x0010);
    return CardsSlideIn(cpu);
}

/* $81:BD13 */
static RecompReturn CardsSlideIn(CpuState *cpu) {
    Pha(cpu, 0xbd13);
    LdaImm(cpu, 0xbd14, 0xfff8);
    GUEST_CALL(JslGuest(cpu, 0xbd17, AT(KdcHleVolumeAdjust)));
    return GuestResumeOriginal(cpu, 0xbd1b);  /* a frame */
}

/* $81:BD1F */
static RecompReturn CardsSlidIn(CpuState *cpu) {
    Pla(cpu, 0xbd1f);
    DecA(cpu, 0xbd20);
    if (Bne(cpu, 0xbd21)) return CardsSlideIn(cpu);
    return GuestResumeOriginal(cpu, 0xbd23);  /* a frame */
}

/* $81:BD27 */
static RecompReturn CardsHeld(CpuState *cpu) {
    LdaAbs(cpu, 0xbd27, PAD_PRESSED);
    AndImm(cpu, 0xbd2a, BUTTON_SELECT);
    if (Beq(cpu, 0xbd2d)) return GuestResumeOriginal(cpu, 0xbd23);
    LdaImm(cpu, 0xbd2f, 0xff01);
    StaAbs(cpu, 0xbd32, FADE_SPEED);
    LdaImm(cpu, 0xbd35, 0x0010);
    return CardsSlideOut(cpu);
}

/* $81:BD38 */
static RecompReturn CardsSlideOut(CpuState *cpu) {
    Pha(cpu, 0xbd38);
    LdaImm(cpu, 0xbd39, 8);
    GUEST_CALL(JslGuest(cpu, 0xbd3c, AT(KdcHleVolumeAdjust)));
    return GuestResumeOriginal(cpu, 0xbd40);  /* a frame */
}

/* $81:BD44 */
static RecompReturn CardsSlidOut(CpuState *cpu) {
    Pla(cpu, 0xbd44);
    DecA(cpu, 0xbd45);
    if (Bne(cpu, 0xbd46)) return CardsSlideOut(cpu);
    Sep(cpu, 0xbd48, 0x20);
    LdaImm(cpu, 0xbd4a, 0x17);
    StaLong(cpu, 0xbd4c, TM);
    Rep(cpu, 0xbd50, 0x20);
    StzAbs(cpu, 0xbd52, SPRITES_HELD);
    LdaImm(cpu, 0xbd55, 1);
    return GuestResumeOriginal(cpu, 0xbd58);  /* palettes */
}

/* $81:BD5C */
static RecompReturn CardsScenery(CpuState *cpu) {
    LdaImm(cpu, 0xbd5c, 1);
    return GuestResumeOriginal(cpu, 0xbd5f);  /* scenery */
}

/* $81:BD63. Back to the course: tasks, tiles and brightness. */
static RecompReturn CardsRestore(CpuState *cpu) {
    LdaImm(cpu, 0xbd63, 0x008c);
    GUEST_CALL(JslGuest(cpu, 0xbd66, AT(KdcHleTaskFreeType)));
    GUEST_CALL(JslGuest(cpu, 0xbd6a, AT(KdcHleTilemapDrawAll)));
    GUEST_CALL(JslGuest(cpu, 0xbd6e, AT(KdcHleTaskResumeAll)));
    LdaImm(cpu, 0xbd72, 0x0101);
    StaAbs(cpu, 0xbd75, FADE_SPEED);
    GUEST_CALL(JslGuest(cpu, 0xbd78, AT(KdcHleCourseMusic)));
    LdaImm(cpu, 0xbd7c, 0x005a);
    StaAbs(cpu, 0xbd7f, STATUS_DELAY);
    LdaImm(cpu, 0xbd82, 1);
    StaAbs(cpu, 0xbd85, HUD_EVENTS_ON);
    LdaAbs(cpu, 0xbd88, MENU_OPEN);
    if (Beq(cpu, 0xbd8b)) return CardsFadeIn(cpu);
    StzAbs(cpu, 0xbd8d, MENU_OPEN);
    LdaImm(cpu, 0xbd90, 9);
    return GuestResumeOriginal(cpu, 0xbd93);  /* palettes */
}

/* $81:BD97 */
static RecompReturn CardsFadeIn(CpuState *cpu) {
    GUEST_CALL(JsrGuest(cpu, 0xbd97, AT(KdcHleAimIdle)));
    return GuestResumeOriginal(cpu, 0xbd9a);
}

/* $81:BD9E */
static RecompReturn CardsFadingIn(CpuState *cpu) {
    LdaAbs(cpu, 0xbd9e, BRIGHTNESS);
    AndImm(cpu, 0xbda1, 0x00ff);
    CmpImm(cpu, 0xbda4, 0x000f);
    if (Bne(cpu, 0xbda7)) return CardsFadeIn(cpu);
    StzAbs(cpu, 0xbda9, CARDS_LOADING);
    return Rts(cpu, 0xbdac);
}

/* ---- The menu ------------------------------------------------------------------------ */

/* $81:BDAD. One frame of the menu. The first choice goes back to aiming; the others leave
 * the hole. */
static RecompReturn MenuFrame(CpuState *cpu) {
    LdaAbs(cpu, 0xbdad, PAD_PRESSED);
    AndImm(cpu, 0xbdb0, BUTTON_B | BUTTON_START);
    if (Beq(cpu, 0xbdb3)) return MenuUp(cpu);
    return MenuClose(cpu);
}

/* $81:BDB5 */
static RecompReturn MenuClose(CpuState *cpu) {
    StzAbs(cpu, 0xbdb5, MENU_OPEN);
    LdaImm(cpu, 0xbdb8, 0x005a);
    StaAbs(cpu, 0xbdbb, STATUS_DELAY);
    LdaImm(cpu, 0xbdbe, 1);
    StaAbs(cpu, 0xbdc1, HUD_EVENTS_ON);
    LdaImm(cpu, 0xbdc4, 9);
    return GuestResumeOriginal(cpu, 0xbdc7);  /* palettes */
}

/* $81:BDCB */
static RecompReturn MenuClosed(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xbdcb, WindowErase));
    return Rts(cpu, 0xbdcf);
}

/* $81:BDD0 */
static RecompReturn MenuUp(CpuState *cpu) {
    LdaAbs(cpu, 0xbdd0, PAD_PRESSED);
    AndImm(cpu, 0xbdd3, BUTTON_UP);
    if (Beq(cpu, 0xbdd6)) return MenuDown(cpu);
    LdaAbs(cpu, 0xbdd8, MENU_CHOICE);
    DecA(cpu, 0xbddb);
    if (Bmi(cpu, 0xbddc)) return MenuDown(cpu);
    Bra(cpu, 0xbdde);
    return MenuMove(cpu);
}

/* $81:BDE0 */
static RecompReturn MenuDown(CpuState *cpu) {
    LdaAbs(cpu, 0xbde0, PAD_PRESSED);
    AndImm(cpu, 0xbde3, BUTTON_DOWN);
    if (Beq(cpu, 0xbde6)) return MenuChoose(cpu);
    LdaAbs(cpu, 0xbde8, MENU_CHOICE);
    IncA(cpu, 0xbdeb);
    CmpImm(cpu, 0xbdec, 3);
    if (Bcs(cpu, 0xbdef)) return MenuChoose(cpu);
    Bra(cpu, 0xbdf1);
    return MenuMove(cpu);
}

/* $81:BDF3 */
static RecompReturn MenuChoose(CpuState *cpu) {
    LdaAbs(cpu, 0xbdf3, PAD_PRESSED);
    AndImm(cpu, 0xbdf6, BUTTON_A);
    if (!Bne(cpu, 0xbdf9)) {
        return Rts(cpu, 0xbdfb);
    }
    LdaAbs(cpu, 0xbdfc, SINGLE_HOLE);
    if (!Bne(cpu, 0xbdff)) {
        LdaAbs(cpu, 0xbe01, TWO_PLAYER);
        if (!Bne(cpu, 0xbe04)) {
            LdyAbs(cpu, 0xbe06, MENU_CHOICE);
            if (Beq(cpu, 0xbe09)) return MenuClose(cpu);
            LdaImm(cpu, 0xbe0b, CONTEXT_MAP_SELECT);
            Dey(cpu, 0xbe0e);
            if (Beq(cpu, 0xbe0f)) return MenuLeave(cpu);
            LdaImm(cpu, 0xbe11, CONTEXT_MENU);
            return MenuLeave(cpu);
        }
        LdyAbs(cpu, 0xbe19, MENU_CHOICE);
        if (Beq(cpu, 0xbe1c)) return MenuClose(cpu);
        LdaImm(cpu, 0xbe1e, CONTEXT_MENU);
        Dey(cpu, 0xbe21);
        if (Bne(cpu, 0xbe22)) return MenuLeave(cpu);
        LdaAbs(cpu, 0xbe24, TURN_PLAYER);
        EorImm(cpu, 0xbe27, 2);
        Tax(cpu, 0xbe2a);
        IncAbsX(cpu, 0xbe2b, MATCH_WINS);
        LdaAbs(cpu, 0xbe2e, TURN);
        EorImm(cpu, 0xbe31, 1);
        StaAbs(cpu, 0xbe34, MATCH_LEAD);
        LdaImm(cpu, 0xbe37, CONTEXT_MAP_SELECT);
        Bra(cpu, 0xbe3a);
        return MenuLeave(cpu);
    }
    LdyAbs(cpu, 0xbe3c, MENU_CHOICE);
    if (!Bne(cpu, 0xbe3f)) {
        JmpAbs(cpu, 0xbe41);
        return MenuClose(cpu);
    }
    LdaImm(cpu, 0xbe44, CONTEXT_COURSE);
    Dey(cpu, 0xbe47);
    if (Beq(cpu, 0xbe48)) return MenuLeave(cpu);
    LdaImm(cpu, 0xbe4a, CONTEXT_MAP_SELECT);
    Bra(cpu, 0xbe4d);
    return MenuLeave(cpu);
}

/* $81:BE14. Leave the hole through one of the saved jump records of the mode loop. */
static RecompReturn MenuLeave(CpuState *cpu) {
    Tax(cpu, 0xbe14);
    return JumpOut(cpu, 0xbe15, AT(KdcHleContextRestore));
}

/* $81:BE4F */
static RecompReturn MenuMove(CpuState *cpu) {
    Pha(cpu, 0xbe4f);
    LdaAbs(cpu, 0xbe50, MENU_CHOICE);
    LdyImm(cpu, 0xbe53, TILE_BLANK);
    GUEST_CALL(JsrBody(cpu, 0xbe56, MenuCursor));
    Pla(cpu, 0xbe59);
    StaAbs(cpu, 0xbe5a, MENU_CHOICE);
    LdyImm(cpu, 0xbe5d, TILE_CURSOR);
    GUEST_CALL(JsrBody(cpu, 0xbe60, MenuCursor));
    GUEST_CALL(JslBody(cpu, 0xbe63, MenuUpload));
    return Rts(cpu, 0xbe67);
}

/* $81:BE68. Write tile Y at the cursor place of choice A. */
static RecompReturn MenuCursor(CpuState *cpu) {
    AslA(cpu, 0xbe68);
    Tax(cpu, 0xbe69);
    LdaLongX(cpu, 0xbe6a, MENU_CURSORS);
    Tax(cpu, 0xbe6e);
    Tya(cpu, 0xbe6f);
    StaAbsX(cpu, 0xbe70, WINDOW_TILES);
    return Rts(cpu, 0xbe73);
}

/* ---- The aiming loop ----------------------------------------------------------------- */

/* $81:A619. A turn begins: aim from where the ball lies. */
static RecompReturn TurnBegin(CpuState *cpu) {
    StzAbs(cpu, 0xa619, SHOT_STARTED);
    GUEST_CALL(JslBody(cpu, 0xa61c, StartSave));
    StzAbs(cpu, 0xa620, LOOKING);
    StzAbs(cpu, 0xa623, ARROWS);
    StzAbs(cpu, 0xa626, SPIN_OPEN);
    StzAbs(cpu, 0xa629, MENU_OPEN);
    LdaImm(cpu, 0xa62c, PATH_ROLLS);
    StaAbs(cpu, 0xa62f, PREVIEW_KIND);
    LdaImm(cpu, 0xa632, 1);
    StaAbs(cpu, 0xa635, SHOT_ROLLS);
    LdaAbs(cpu, 0xa638, LOFT);
    if (!Beq(cpu, 0xa63b)) {
        StzAbs(cpu, 0xa63d, SHOT_ROLLS);
        LdaImm(cpu, 0xa640, PATH_BOUNCES);
        StaAbs(cpu, 0xa643, PREVIEW_KIND);
    }
    return GuestResumeOriginal(cpu, 0xa646);  /* status bar */
}

/* $81:A64A */
static RecompReturn TurnBeginPath(CpuState *cpu) {
    LdaImm(cpu, 0xa64a, 0x005a);
    StaAbs(cpu, 0xa64d, STATUS_DELAY);
    StzAbs(cpu, 0xa650, PREVIEW_STALE);
    GUEST_CALL(JslGuest(cpu, 0xa653, AT(KdcHleAimLaunch)));
    GUEST_CALL(JslGuest(cpu, 0xa657, AT(KdcHleAimPath)));
    LdaImm(cpu, 0xa65b, 5);
    StaAbs(cpu, 0xa65e, TRAIL_TIMER);
    StzAbs(cpu, 0xa661, TRAIL_PHASE);
    GUEST_CALL(JslGuest(cpu, 0xa664, AT(KdcHleAimViewAngle)));
    GUEST_CALL(JslBody(cpu, 0xa668, FaceAim));
    LdaImm(cpu, 0xa66c, 0x0010);
    StaAbs(cpu, 0xa66f, EXTEND_DELAY);
    LdaAbs(cpu, 0xa672, PAD_HELD);
    AndImm(cpu, 0xa675, BUTTON_Y);
    if (Beq(cpu, 0xa678)) return GuestResumeOriginal(cpu, 0xa680);
    IncAbs(cpu, 0xa67a, LOOKING);
    IncAbs(cpu, 0xa67d, ARROWS);
    return GuestResumeOriginal(cpu, 0xa680);
}

/* $81:A680. One frame of aiming: the menu, spin, looking round, or turning the shot. */
static RecompReturn AimFrame(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa680, ScoreCardsLook));
    return AimFrameMenu(cpu);
}

/* $81:A683 */
static RecompReturn AimFrameMenu(CpuState *cpu) {
    LdaAbs(cpu, 0xa683, MENU_OPEN);
    if (!Bne(cpu, 0xa686)) {
        JmpAbs(cpu, 0xa688);
    } else {
        GUEST_CALL(JsrBody(cpu, 0xa68b, MenuFrame));
        return AimFrameMenuDone(cpu);
    }
    LdaAbs(cpu, 0xa691, SPIN_DELAY);
    if (!Beq(cpu, 0xa694)) {
        DecAbs(cpu, 0xa696, SPIN_DELAY);
        Bra(cpu, 0xa699);
        return AimFrameLook(cpu);
    }
    LdaAbs(cpu, 0xa69b, SPIN_OPEN);
    if (!Bne(cpu, 0xa69e)) {
        LdaAbs(cpu, 0xa6a0, PAD_HELD);
        AndImm(cpu, 0xa6a3, BUTTON_B);
        if (Beq(cpu, 0xa6a6)) return AimFrameLook(cpu);
    }
    LdaAbs(cpu, 0xa6a8, PAD_HELD);
    AndImm(cpu, 0xa6ab, BUTTON_B);
    if (!Beq(cpu, 0xa6ae)) {
        LdaAbs(cpu, 0xa6b0, PAD_HELD);
        AndImm(cpu, 0xa6b3, BUTTON_Y);
        if (!Beq(cpu, 0xa6b6)) {
            LdaAbs(cpu, 0xa6b8, LOOKING);
            if (!Bne(cpu, 0xa6bb)) {
                IncAbs(cpu, 0xa6bd, LOOKING);
                LdaAbs(cpu, 0xa6c0, ARROWS);
                if (!Bne(cpu, 0xa6c3)) {
                    IncAbs(cpu, 0xa6c5, ARROWS);
                }
            }
        }
        GUEST_CALL(JslBody(cpu, 0xa6c8, SpinWindow));
        LdaAbs(cpu, 0xa6cc, LOOKING);
        if (!Bne(cpu, 0xa6cf)) {
            StzAbs(cpu, 0xa6d1, ARROWS);
            JmpAbs(cpu, 0xa6d4);
            return AimFrameCamera(cpu);
        }
        JmpAbs(cpu, 0xa6d7);
        return AimFrameStatus(cpu);
    }
    LdyAbs(cpu, 0xa6da, SPIN_TASK);
    GUEST_CALL(JslGuest(cpu, 0xa6dd, AT(KdcHleTaskFree)));
    IncAbs(cpu, 0xa6e1, HUD_EVENTS_ON);
    StzAbs(cpu, 0xa6e4, SPIN_OPEN);
    return AimFrameLook(cpu);
}

/* $81:A68E */
static RecompReturn AimFrameMenuDone(CpuState *cpu) {
    JmpAbs(cpu, 0xa68e);
    return AimFrameEnd(cpu);
}

/* $81:A6E7. Y with the pad moves the camera; letting go sends it back to the ball. */
static RecompReturn AimFrameLook(CpuState *cpu) {
    LdaAbs(cpu, 0xa6e7, PAD_HELD);
    AndImm(cpu, 0xa6ea, BUTTON_Y);
    if (!Bne(cpu, 0xa6ed)) {
        JmpAbs(cpu, 0xa6ef);
    } else {
        LdaImm(cpu, 0xa6f2, 0x005a);
        StaAbs(cpu, 0xa6f5, STATUS_DELAY);
        LdaAbs(cpu, 0xa6f8, LOOKING);
        if (!Beq(cpu, 0xa6fb)) {
            LdaAbs(cpu, 0xa6fd, PAD_HELD);
            AndImm(cpu, 0xa700, PAD_CROSS);
            if (!Beq(cpu, 0xa703)) {
                GUEST_CALL(JslBody(cpu, 0xa705, LookMove));
            }
            JmpAbs(cpu, 0xa709);
            return AimFrameStatus(cpu);
        }
        LdaAbs(cpu, 0xa70c, PAD_HELD);
        AndImm(cpu, 0xa70f, PAD_CROSS);
        if (!Beq(cpu, 0xa712)) {
            IncAbs(cpu, 0xa714, LOOKING);
            LdaAbs(cpu, 0xa717, ARROWS);
            if (!Bne(cpu, 0xa71a)) {
                IncAbs(cpu, 0xa71c, ARROWS);
            }
            LdaAbs(cpu, 0xa71f, STATUS_SHOWN);
            if (Beq(cpu, 0xa722)) return AimFrameLooked(cpu);
            GUEST_CALL(JslBody(cpu, 0xa724, StatusHide));
            Bra(cpu, 0xa728);
            return AimFrameLooked(cpu);
        }
        LdaAbs(cpu, 0xa72a, ARROWS);
        if (!Bne(cpu, 0xa72d)) {
            IncAbs(cpu, 0xa72f, ARROWS);
        }
        LdaAbs(cpu, 0xa732, STATUS_SHOWN);
        if (Bne(cpu, 0xa735)) return AimFrameLooked(cpu);
        GUEST_CALL(JslBody(cpu, 0xa737, StatusShow));
        return AimFrameLooked(cpu);
    }
    LdaAbs(cpu, 0xa73e, STATUS_SHOWN);
    if (!Beq(cpu, 0xa741)) {
        LdaAbs(cpu, 0xa743, STATUS_DELAY);
        if (!Beq(cpu, 0xa746)) {
            LdaAbs(cpu, 0xa748, LOOKING);
            if (!Beq(cpu, 0xa74b)) {
                GUEST_CALL(JslBody(cpu, 0xa74d, StatusHide));
            }
        }
    }
    LdaAbs(cpu, 0xa751, LOOKING);
    if (!Beq(cpu, 0xa754)) {
        LdaAbs(cpu, 0xa756, FIRST_MARKER_SCREEN_X);
        LdxAbs(cpu, 0xa759, FIRST_MARKER_SCREEN_Y);
        GUEST_CALL(JslGuest(cpu, 0xa75c, AT(KdcHleCameraEase)));
        LdaAbs(cpu, 0xa760, CAMERA_ARRIVED);
        if (!Beq(cpu, 0xa763)) {
            StzAbs(cpu, 0xa765, ARROWS);
            StzAbs(cpu, 0xa768, LOOKING);
        }
        JmpAbs(cpu, 0xa76b);
        return AimFrameStatus(cpu);
    }
    StzAbs(cpu, 0xa76e, ARROWS);
    LdaAbs(cpu, 0xa771, PAD_PRESSED);
    AndImm(cpu, 0xa774, BUTTON_START);
    if (!Beq(cpu, 0xa777)) {
        GUEST_CALL(JslBody(cpu, 0xa779, MenuOpen));
        return AimFrameMenuOpened(cpu);
    }
    LdaAbs(cpu, 0xa780, PAD_PRESSED);
    AndImm(cpu, 0xa783, BUTTON_A);
    if (!Beq(cpu, 0xa786)) {
        LdaAbs(cpu, 0xa788, STATUS_SHOWN);
        if (!Beq(cpu, 0xa78b)) {
            GUEST_CALL(JslBody(cpu, 0xa78d, StatusHide));
        }
        LdaImm(cpu, 0xa791, 0x0034);
        GUEST_CALL(JslGuest(cpu, 0xa794, AT(KdcHleSoundEffectPlay)));
        LdxAbs(cpu, 0xa798, TURN_PLAYER);
        LdaImm(cpu, 0xa79b, POSE_STANCE);
        StaAbsX(cpu, 0xa79e, PLAYER_POSE);
        GUEST_CALL(JsrGuest(cpu, 0xa7a1, AT(KdcHleAimBallToStart)));
        return Rtl(cpu, 0xa7a4);
    }
    GUEST_CALL(JsrBody(cpu, 0xa7a5, TurnShot));
    LdaAbs(cpu, 0xa7a8, PREVIEW_STALE);
    if (Beq(cpu, 0xa7ab)) return AimFrameCamera(cpu);
    GUEST_CALL(JslGuest(cpu, 0xa7ad, AT(KdcHleAimViewAngle)));
    GUEST_CALL(JslBody(cpu, 0xa7b1, FaceAim));
    return AimFrameCamera(cpu);
}

/* $81:A73B */
static RecompReturn AimFrameLooked(CpuState *cpu) {
    JmpAbs(cpu, 0xa73b);
    return AimFrameStatus(cpu);
}

/* $81:A77D */
static RecompReturn AimFrameMenuOpened(CpuState *cpu) {
    JmpAbs(cpu, 0xa77d);
    return AimFrameEnd(cpu);
}

/* $81:A7B5 */
static RecompReturn AimFrameCamera(CpuState *cpu) {
    LdaAbs(cpu, 0xa7b5, FIRST_MARKER_SCREEN_X);
    LdxAbs(cpu, 0xa7b8, FIRST_MARKER_SCREEN_Y);
    GUEST_CALL(JslGuest(cpu, 0xa7bb, AT(KdcHleCameraEase)));
    return AimFrameStatus(cpu);
}

/* $81:A7BF. Ninety idle frames bring up the status bar. */
static RecompReturn AimFrameStatus(CpuState *cpu) {
    LdaAbs(cpu, 0xa7bf, LOOKING);
    OraAbs(cpu, 0xa7c2, PREVIEW_STALE);
    if (!Bne(cpu, 0xa7c5)) {
        LdaAbs(cpu, 0xa7c7, STATUS_DELAY);
        if (Beq(cpu, 0xa7ca)) return AimFrameEnd(cpu);
        DecAbs(cpu, 0xa7cc, STATUS_DELAY);
        if (Bne(cpu, 0xa7cf)) return AimFrameEnd(cpu);
        GUEST_CALL(JslBody(cpu, 0xa7d1, StatusShow));
        Bra(cpu, 0xa7d5);
        return AimFrameEnd(cpu);
    }
    LdaImm(cpu, 0xa7d7, 0x005a);
    StaAbs(cpu, 0xa7da, STATUS_DELAY);
    LdaAbs(cpu, 0xa7dd, STATUS_SHOWN);
    if (Beq(cpu, 0xa7e0)) return AimFrameEnd(cpu);
    GUEST_CALL(JslBody(cpu, 0xa7e2, StatusHide));
    return AimFrameEnd(cpu);
}

/* $81:A7E6. Kirby's pose, the preview and the arrows, then wait for the next frame. */
static RecompReturn AimFrameEnd(CpuState *cpu) {
    LdaAbs(cpu, 0xa7e6, PAD_PRESSED);
    AndImm(cpu, 0xa7e9, BUTTONS_L_R);
    if (Bne(cpu, 0xa7ec)) return AimFramePoseTurning(cpu);
    LdaAbs(cpu, 0xa7ee, PAD_HELD);
    AndImm(cpu, 0xa7f1, PAD_CROSS);
    if (Bne(cpu, 0xa7f4)) return AimFramePoseTurning(cpu);
    LdxAbs(cpu, 0xa7f6, TURN_PLAYER);
    LdaImm(cpu, 0xa7f9, POSE_STANCE);
    Bra(cpu, 0xa7fc);
    StaAbsX(cpu, 0xa804, PLAYER_POSE);
    GUEST_CALL(JsrGuest(cpu, 0xa807, AT(KdcHleAimRefresh)));
    GUEST_CALL(JslBody(cpu, 0xa80a, ArrowsDraw));
    return GuestResumeOriginal(cpu, 0xa80e);
}

/* $81:A7FE */
static RecompReturn AimFramePoseTurning(CpuState *cpu) {
    LdxAbs(cpu, 0xa7fe, TURN_PLAYER);
    LdaImm(cpu, 0xa801, POSE_TURNING);
    StaAbsX(cpu, 0xa804, PLAYER_POSE);
    GUEST_CALL(JsrGuest(cpu, 0xa807, AT(KdcHleAimRefresh)));
    GUEST_CALL(JslBody(cpu, 0xa80a, ArrowsDraw));
    return GuestResumeOriginal(cpu, 0xa80e);
}

/* $81:A812 */
static RecompReturn AimFrameNext(CpuState *cpu) {
    JmpAbs(cpu, 0xa812);
    return GuestResumeOriginal(cpu, 0xa680);
}

/* ---- The aiming loop of the final battle --------------------------------------------- */

/* $81:A815. The same for the final battle, which runs its own loop and has no menu. */
static RecompReturn BossTurn(CpuState *cpu) {
    StzAbs(cpu, 0xa815, SHOT_STARTED);
    GUEST_CALL(JslBody(cpu, 0xa818, StartSave));
    StzAbs(cpu, 0xa81c, LOOKING);
    StzAbs(cpu, 0xa81f, STATUS_SHOWN);
    StzAbs(cpu, 0xa822, SPIN_OPEN);
    StzAbs(cpu, 0xa825, MENU_OPEN);
    LdaImm(cpu, 0xa828, PATH_ROLLS);
    StaAbs(cpu, 0xa82b, PREVIEW_KIND);
    LdaImm(cpu, 0xa82e, 1);
    StaAbs(cpu, 0xa831, SHOT_ROLLS);
    LdaAbs(cpu, 0xa834, LOFT);
    if (!Beq(cpu, 0xa837)) {
        StzAbs(cpu, 0xa839, SHOT_ROLLS);
        LdaImm(cpu, 0xa83c, PATH_BOUNCES);
        StaAbs(cpu, 0xa83f, PREVIEW_KIND);
    }
    StzAbs(cpu, 0xa842, PREVIEW_STALE);
    GUEST_CALL(JslGuest(cpu, 0xa845, AT(KdcHleAimLaunch)));
    GUEST_CALL(JslGuest(cpu, 0xa849, AT(KdcHleAimPath)));
    LdaImm(cpu, 0xa84d, 5);
    StaAbs(cpu, 0xa850, TRAIL_TIMER);
    StzAbs(cpu, 0xa853, TRAIL_PHASE);
    GUEST_CALL(JslGuest(cpu, 0xa856, AT(KdcHleAimViewAngle)));
    GUEST_CALL(JslBody(cpu, 0xa85a, FaceAim));
    LdaImm(cpu, 0xa85e, POSE_STANCE);
    StaAbsX(cpu, 0xa861, PLAYER_POSE);
    LdaImm(cpu, 0xa864, 0x0010);
    StaAbs(cpu, 0xa867, EXTEND_DELAY);
    LdaAbs(cpu, 0xa86a, PAD_HELD);
    AndImm(cpu, 0xa86d, BUTTON_Y);
    if (Beq(cpu, 0xa870)) return BossFrame(cpu);
    IncAbs(cpu, 0xa872, LOOKING);
    return BossFrame(cpu);
}

/* $81:A875 */
static RecompReturn BossFrame(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xa875, AT(KdcHleRandom)));
    LdaAbs(cpu, 0xa879, SPIN_DELAY);
    if (!Beq(cpu, 0xa87c)) {
        DecAbs(cpu, 0xa87e, SPIN_DELAY);
        Bra(cpu, 0xa881);
        return BossFrameLook(cpu);
    }
    LdaAbs(cpu, 0xa883, SPIN_OPEN);
    if (!Bne(cpu, 0xa886)) {
        LdaAbs(cpu, 0xa888, PAD_HELD);
        AndImm(cpu, 0xa88b, BUTTON_B);
        if (Beq(cpu, 0xa88e)) return BossFrameLook(cpu);
    }
    LdaAbs(cpu, 0xa890, PAD_HELD);
    AndImm(cpu, 0xa893, BUTTON_B);
    if (!Beq(cpu, 0xa896)) {
        LdaAbs(cpu, 0xa898, PAD_HELD);
        AndImm(cpu, 0xa89b, BUTTON_Y);
        if (!Beq(cpu, 0xa89e)) {
            LdaAbs(cpu, 0xa8a0, LOOKING);
            if (!Bne(cpu, 0xa8a3)) {
                IncAbs(cpu, 0xa8a5, LOOKING);
            }
        }
        GUEST_CALL(JslBody(cpu, 0xa8a8, SpinWindow));
        LdaAbs(cpu, 0xa8ac, LOOKING);
        if (!Bne(cpu, 0xa8af)) {
            JmpAbs(cpu, 0xa8b1);
            return BossFrameCamera(cpu);
        }
        JmpAbs(cpu, 0xa8b4);
        return BossFrameEnd(cpu);
    }
    LdyAbs(cpu, 0xa8b7, SPIN_TASK);
    GUEST_CALL(JslGuest(cpu, 0xa8ba, AT(KdcHleTaskFree)));
    StzAbs(cpu, 0xa8be, SPIN_OPEN);
    return BossFrameLook(cpu);
}

/* $81:A8C1 */
static RecompReturn BossFrameLook(CpuState *cpu) {
    LdaAbs(cpu, 0xa8c1, LOOKING);
    if (!Beq(cpu, 0xa8c4)) {
        LdaAbs(cpu, 0xa8c6, FIRST_MARKER_SCREEN_X);
        LdxAbs(cpu, 0xa8c9, FIRST_MARKER_SCREEN_Y);
        GUEST_CALL(JslGuest(cpu, 0xa8cc, AT(KdcHleCameraEase)));
        LdaAbs(cpu, 0xa8d0, CAMERA_ARRIVED);
        if (!Beq(cpu, 0xa8d3)) {
            StzAbs(cpu, 0xa8d5, LOOKING);
        }
        JmpAbs(cpu, 0xa8d8);
        return BossFrameEnd(cpu);
    }
    LdaAbs(cpu, 0xa8db, PAD_PRESSED);
    AndImm(cpu, 0xa8de, BUTTON_A);
    if (!Beq(cpu, 0xa8e1)) {
        LdaImm(cpu, 0xa8e3, 0x0034);
        GUEST_CALL(JslGuest(cpu, 0xa8e6, AT(KdcHleSoundEffectPlay)));
        LdxAbs(cpu, 0xa8ea, TURN_PLAYER);
        LdaImm(cpu, 0xa8ed, POSE_STANCE);
        StaAbsX(cpu, 0xa8f0, PLAYER_POSE);
        GUEST_CALL(JsrGuest(cpu, 0xa8f3, AT(KdcHleAimBallToStart)));
        Clc(cpu, 0xa8f6);
        return Rtl(cpu, 0xa8f7);
    }
    GUEST_CALL(JsrBody(cpu, 0xa8f8, TurnShot));
    LdaAbs(cpu, 0xa8fb, PREVIEW_STALE);
    if (Beq(cpu, 0xa8fe)) return BossFrameCamera(cpu);
    GUEST_CALL(JslGuest(cpu, 0xa900, AT(KdcHleAimViewAngle)));
    GUEST_CALL(JslBody(cpu, 0xa904, FaceAim));
    return BossFrameCamera(cpu);
}

/* $81:A908 */
static RecompReturn BossFrameCamera(CpuState *cpu) {
    LdaAbs(cpu, 0xa908, FIRST_MARKER_SCREEN_X);
    LdxAbs(cpu, 0xa90b, FIRST_MARKER_SCREEN_Y);
    GUEST_CALL(JslGuest(cpu, 0xa90e, AT(KdcHleCameraEase)));
    return BossFrameEnd(cpu);
}

/* $81:A912. Ends with carry set when the battle is over. */
static RecompReturn BossFrameEnd(CpuState *cpu) {
    LdaAbs(cpu, 0xa912, PAD_PRESSED);
    AndImm(cpu, 0xa915, BUTTONS_L_R);
    if (Bne(cpu, 0xa918)) return BossFramePoseTurning(cpu);
    LdaAbs(cpu, 0xa91a, PAD_HELD);
    AndImm(cpu, 0xa91d, PAD_CROSS);
    if (Bne(cpu, 0xa920)) return BossFramePoseTurning(cpu);
    LdxAbs(cpu, 0xa922, TURN_PLAYER);
    LdaImm(cpu, 0xa925, POSE_STANCE);
    Bra(cpu, 0xa928);
    StaAbsX(cpu, 0xa930, PLAYER_POSE);
    GUEST_CALL(JsrGuest(cpu, 0xa933, AT(KdcHleAimRefresh)));
    return GuestResumeOriginal(cpu, 0xa936);
}

/* $81:A92A */
static RecompReturn BossFramePoseTurning(CpuState *cpu) {
    LdxAbs(cpu, 0xa92a, TURN_PLAYER);
    LdaImm(cpu, 0xa92d, POSE_TURNING);
    StaAbsX(cpu, 0xa930, PLAYER_POSE);
    GUEST_CALL(JsrGuest(cpu, 0xa933, AT(KdcHleAimRefresh)));
    return GuestResumeOriginal(cpu, 0xa936);
}

/* $81:A93A */
static RecompReturn BossFrameNext(CpuState *cpu) {
    KDC_FLOW_POINT(cpu, 0xa93a);
    LdaAbs(cpu, 0xa93a, MINION_HIT_BALL);
    OraAbs(cpu, 0xa93d, MINION_HIT_BALL_SECOND);
    OraAbs(cpu, 0xa940, BOSS_WON);
    if (!Bne(cpu, 0xa943)) {
        JmpAbs(cpu, 0xa945);
        return BossFrame(cpu);
    }
    LdaAbs(cpu, 0xa948, SPIN_OPEN);
    if (!Beq(cpu, 0xa94b)) {
        LdyAbs(cpu, 0xa94d, SPIN_TASK);
        GUEST_CALL(JslGuest(cpu, 0xa950, AT(KdcHleTaskFree)));
    }
    Sec(cpu, 0xa954);
    return Rtl(cpu, 0xa955);
}

/* ---- The shot task ------------------------------------------------------------------- */

/* $81:8000. Add up the start-up code that looks for copiers and other regions. A changed
 * sum makes the game erase its saves. */
static RecompReturn RomCheck(CpuState *cpu) {
    LdxImm(cpu, 0x8000, 0x0033);
    LdaImm(cpu, 0x8003, 0);
    StaAbs(cpu, 0x8006, ROM_CHECK);
    do {
        Clc(cpu, 0x8009);
        AdcLongX(cpu, 0x800a, CHECKED_CODE);
        Dex(cpu, 0x800e);
    } while (Bpl(cpu, 0x800f));
    Sec(cpu, 0x8011);
    SbcLong(cpu, 0x8012, CHECKED_SUM);
    StaAbs(cpu, 0x8016, ROM_CHECK);
    return Rtl(cpu, 0x8019);
}

/* $81:BE7A. Create the task that runs the meters. */
static RecompReturn ShotStart(CpuState *cpu) {
    LdaImm(cpu, 0xbe7a, TASK_SHOT);
    GUEST_CALL(JslGuest(cpu, 0xbe7d, AT(KdcHleTaskCreate)));
    StyAbs(cpu, 0xbe81, SHOT_TASK);
    LdaImm(cpu, 0xbe84, 0xffff);
    StaAbs(cpu, 0xbe87, SPIN_TASK);
    StaAbs(cpu, 0xbe8a, SOLO_TASK);
    StaAbs(cpu, 0xbe8d, METER_TASK);
    return Rtl(cpu, 0xbe90);
}

/* $81:BE91. The task: move the camera to the side of the shot, choose spin, then power,
 * and set the shot off. */
static RecompReturn ShotTask(CpuState *cpu) {
    StzAbsX(cpu, 0xbe91, TASK_SIGNAL);
    LdaImm(cpu, 0xbe94, 1);
    StaAbs(cpu, 0xbe97, SHOT_STARTED);
    LdaImm(cpu, 0xbe9a, 0);
    LdxAbs(cpu, 0xbe9d, AIM_ANGLE);
    CpxImm(cpu, 0xbea0, 0x005a);
    if (!Bcc(cpu, 0xbea3)) {
        IncA(cpu, 0xbea5);
        CpxImm(cpu, 0xbea6, 0x00b4);
        if (!Bcc(cpu, 0xbea9)) {
            IncA(cpu, 0xbeab);
            CpxImm(cpu, 0xbeac, 0x010e);
            if (!Bcc(cpu, 0xbeaf)) {
                IncA(cpu, 0xbeb1);
            }
        }
    }
    AslA(cpu, 0xbeb2);
    Tax(cpu, 0xbeb3);
    LdaAbs(cpu, 0xbeb4, BALL_PICTURE_X);
    Clc(cpu, 0xbeb7);
    AdcLongX(cpu, 0xbeb8, SHOT_CAMERA_DX);
    StaAbs(cpu, 0xbebc, SHOT_CAMERA_X);
    LdaAbs(cpu, 0xbebf, BALL_PICTURE_Y);
    Clc(cpu, 0xbec2);
    AdcLongX(cpu, 0xbec3, SHOT_CAMERA_DY);
    StaAbs(cpu, 0xbec7, SHOT_CAMERA_Y);
    LdaImm(cpu, 0xbeca, 0x0017);
    return GuestResumeOriginal(cpu, 0xbecd);  /* scene change */
}

/* $81:BED1 */
static RecompReturn ShotTaskCheck(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xbed1, RomCheck));
    return ShotTaskCamera(cpu);
}

/* $81:BED5 */
static RecompReturn ShotTaskCamera(CpuState *cpu) {
    LdaAbs(cpu, 0xbed5, SHOT_CAMERA_X);
    LdxAbs(cpu, 0xbed8, SHOT_CAMERA_Y);
    GUEST_CALL(JslGuest(cpu, 0xbedb, AT(KdcHleCameraEase)));
    LdaImm(cpu, 0xbedf, 0);
    return GuestResumeOriginal(cpu, 0xbee2);  /* sleep */
}

/* $81:BEE6 */
static RecompReturn ShotTaskArrived(CpuState *cpu) {
    LdaAbs(cpu, 0xbee6, CAMERA_ARRIVED);
    if (Beq(cpu, 0xbee9)) return ShotTaskCamera(cpu);
    LdxAbs(cpu, 0xbeeb, TURN_PLAYER);
    LdaImm(cpu, 0xbeee, 6);
    StaAbsX(cpu, 0xbef1, PLAYER_POSE);
    LdaImm(cpu, 0xbef4, TASK_BALL_STANCE);
    GUEST_CALL(JslGuest(cpu, 0xbef7, AT(KdcHleTaskCreateWorld)));
    StyAbs(cpu, 0xbefb, METER_TASK);
    Tyx(cpu, 0xbefe);
    StzAbsX(cpu, 0xbeff, TASK_SIGNAL);
    LdaAbs(cpu, 0xbf02, DEMO_MODE);
    if (!Bne(cpu, 0xbf05)) {
        LdaAbs(cpu, 0xbf07, TWO_PLAYER);
        if (!Bne(cpu, 0xbf0a)) {
            LdaAbs(cpu, 0xbf0c, FINAL_BATTLE);
            if (!Bne(cpu, 0xbf0f)) {
                LdaImm(cpu, 0xbf11, TASK_SHOT_NUMBER);
                GUEST_CALL(JslGuest(cpu, 0xbf14, AT(KdcHleTaskCreate)));
                LdaAbs(cpu, 0xbf18, ACTOR_SCREEN_X);
                StaAbsY(cpu, 0xbf1b, TASK_SCREEN_X);
                LdaAbs(cpu, 0xbf1e, ACTOR_SCREEN_Y);
                StaAbsY(cpu, 0xbf21, TASK_SCREEN_Y);
                LdaAbs(cpu, 0xbf24, SHOT_NUMBER);
                StaAbsY(cpu, 0xbf27, TASK_SIGNAL);
                StyAbs(cpu, 0xbf2a, SOLO_TASK);
            }
        }
    }
    LdaImm(cpu, 0xbf2d, 0x001d);
    return GuestResumeOriginal(cpu, 0xbf30);  /* sleep */
}

/* $81:BF34 */
static RecompReturn ShotTaskDim(CpuState *cpu) {
    LdaImm(cpu, 0xbf34, 0x0680);
    StaAbs(cpu, 0xbf37, VOLUME_FADE_TARGET);
    LdaImm(cpu, 0xbf3a, 4);
    return GuestResumeOriginal(cpu, 0xbf3d);  /* scene change */
}

/* $81:BF41 */
static RecompReturn ShotTaskSpin(CpuState *cpu) {
    LdaImm(cpu, 0xbf41, 0x0014);
    StaAbs(cpu, 0xbf44, SPIN_DELAY);
    LdaAbs(cpu, 0xbf47, CURL_PERIOD);
    StaAbs(cpu, 0xbf4a, CURL_TIMER);
    StzAbs(cpu, 0xbf4d, POWER);
    LdaImm(cpu, 0xbf50, 1);
    StaAbs(cpu, 0xbf53, POWER_STEP);
    LdaImm(cpu, 0xbf56, MIDDLE_SPIN);
    StaAbs(cpu, 0xbf59, SPIN_AHEAD);
    LdaImm(cpu, 0xbf5c, 1);
    StaAbs(cpu, 0xbf5f, SPIN_REPEAT);
    LdaImm(cpu, 0xbf62, 0xffff);
    StaAbs(cpu, 0xbf65, CURL_STEP);
    LdxAbs(cpu, 0xbf68, TURN_PLAYER);
    LdaAbsX(cpu, 0xbf6b, PLAYER_VIEW_X);
    Sec(cpu, 0xbf6e);
    SbcAbs(cpu, 0xbf6f, SCREEN_LEFT);
    StaAbs(cpu, 0xbf72, METER_X);
    Pha(cpu, 0xbf75);
    LdaAbs(cpu, 0xbf76, COURSE_PIXEL_HEIGHT);
    Sec(cpu, 0xbf79);
    SbcAbsX(cpu, 0xbf7a, PLAYER_VIEW_Y);
    Sec(cpu, 0xbf7d);
    SbcAbs(cpu, 0xbf7e, SCREEN_TOP);
    Clc(cpu, 0xbf81);
    AdcImm(cpu, 0xbf82, 0x001c);
    StaAbs(cpu, 0xbf85, METER_Y);
    Tay(cpu, 0xbf88);
    Plx(cpu, 0xbf89);
    LdaImm(cpu, 0xbf8a, TASK_SHOT_PANEL);
    GUEST_CALL(JslGuest(cpu, 0xbf8d, AT(KdcHleTaskCreateScreen)));
    StyAbs(cpu, 0xbf91, SPIN_TASK);
    LdaAbs(cpu, 0xbf94, FINAL_BATTLE);
    if (Bne(cpu, 0xbf97)) return GuestResumeOriginal(cpu, 0xbfa9);
    LdaImm(cpu, 0xbf99, 0x0019);
    return GuestResumeOriginal(cpu, 0xbf9c);  /* scene change */
}

/* $81:BFA0 */
static RecompReturn ShotTaskSpinReady(CpuState *cpu) {
    LdyDp(cpu, 0xbfa0, DP_TASK);
    LdaImm(cpu, 0xbfa2, 3);
    return GuestResumeOriginal(cpu, 0xbfa5);  /* sleep */
}

/* $81:BFA9. One frame of choosing spin. */
static RecompReturn SpinFrame(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xbfa9, SpinMove));
    LdyDp(cpu, 0xbfac, DP_TASK);
    LdaImm(cpu, 0xbfae, 0);
    return GuestResumeOriginal(cpu, 0xbfb1);  /* sleep */
}

/* $81:BFB5. Act on the buttons one frame later. */
static RecompReturn SpinButtons(CpuState *cpu) {
    LdaAbs(cpu, 0xbfb5, SPIN_SIDE);
    StaAbs(cpu, 0xbfb8, CHOSEN_SPIN_SIDE);
    LdaAbs(cpu, 0xbfbb, PAD_PRESSED);
    AndImm(cpu, 0xbfbe, BUTTON_B);
    if (!Beq(cpu, 0xbfc1)) {
        JmpAbs(cpu, 0xbfc3);
    } else {
        LdaAbs(cpu, 0xbfc6, PAD_PRESSED);
        AndImm(cpu, 0xbfc9, BUTTON_A);
        if (Beq(cpu, 0xbfcc)) return GuestResumeOriginal(cpu, 0xbfa9);
        LdaAbs(cpu, 0xbfce, FINAL_BATTLE);
        if (!Beq(cpu, 0xbfd1)) {
            LdaImm(cpu, 0xbfd3, 0x003f);
            StaAbs(cpu, 0xbfd6, POWER);
            JmpAbs(cpu, 0xbfd9);
            return GuestResumeOriginal(cpu, 0xc04c);
        }
        LdyDp(cpu, 0xbfdc, DP_TASK);
        LdaImm(cpu, 0xbfde, 3);
        return GuestResumeOriginal(cpu, 0xbfe1);  /* sleep */
    }
    LdxAbs(cpu, 0xc089, TURN_PLAYER);
    LdaImm(cpu, 0xc08c, 7);
    StaAbsX(cpu, 0xc08f, PLAYER_POSE);
    LdaImm(cpu, 0xc092, TASK_BALL_STANCE);
    GUEST_CALL(JslGuest(cpu, 0xc095, AT(KdcHleTaskCreateWorld)));
    StyAbs(cpu, 0xc099, METER_TASK);
    LdaImm(cpu, 0xc09c, 1);
    StaAbsY(cpu, 0xc09f, TASK_SIGNAL);
    StzAbs(cpu, 0xc0a2, SHOT_STARTED);
    LdaImm(cpu, 0xc0a5, 0x0022);
    return GuestResumeOriginal(cpu, 0xc0a8);  /* sleep */
}

/* $81:BFE5 */
static RecompReturn PowerBegin(CpuState *cpu) {
    LdaImm(cpu, 0xbfe5, 0x0057);
    LdxAbs(cpu, 0xbfe8, SHOT_POWER_LEVEL);
    if (!Beq(cpu, 0xbfeb)) {
        LdaImm(cpu, 0xbfed, 0x0058);
    }
    GUEST_CALL(JslGuest(cpu, 0xbff0, AT(KdcHleSoundEffectPlay)));
    LdaImm(cpu, 0xbff4, TASK_POWER_GLOW);
    GUEST_CALL(JslGuest(cpu, 0xbff7, AT(KdcHleTaskCreate)));
    StyAbs(cpu, 0xbffb, METER_TASK);
    return PowerNext(cpu);
}

/* $81:BFFE */
static RecompReturn PowerNext(CpuState *cpu) {
    LdaImm(cpu, 0xbffe, 0);
    return GuestResumeOriginal(cpu, 0xc001);  /* sleep */
}

/* $81:C005. One frame of the power meter: up to the maximum, then down. */
static RecompReturn PowerFrame(CpuState *cpu) {
    LdaAbs(cpu, 0xc005, PAD_PRESSED);
    AndImm(cpu, 0xc008, BUTTON_A);
    if (Bne(cpu, 0xc00b)) return PowerStop(cpu);
    LdaAbs(cpu, 0xc00d, POWER);
    Clc(cpu, 0xc010);
    AdcAbs(cpu, 0xc011, POWER_STEP);
    if (!Bmi(cpu, 0xc014)) {
        if (!Beq(cpu, 0xc016)) {
            StaAbs(cpu, 0xc018, POWER);
            CmpAbs(cpu, 0xc01b, POWER_MAX);
            if (Bcc(cpu, 0xc01e)) return PowerNext(cpu);
            LdaAbs(cpu, 0xc020, POWER_MAX);
            StaAbs(cpu, 0xc023, POWER);
            LdaAbs(cpu, 0xc026, POWER_STEP);
            NegateA(cpu, 0xc029);
            StaAbs(cpu, 0xc02d, POWER_STEP);
            Bra(cpu, 0xc030);
            return PowerNext(cpu);
        }
    }
    StzAbs(cpu, 0xc032, POWER);
    return PowerStop(cpu);
}

/* $81:C035 */
static RecompReturn PowerStop(CpuState *cpu) {
    LdaImm(cpu, 0xc035, 0);
    GUEST_CALL(JslGuest(cpu, 0xc038, AT(KdcHleSoundEffectPlay)));
    LdaImm(cpu, 0xc03c, 0);
    return GuestResumeOriginal(cpu, 0xc03f);  /* sleep */
}

/* $81:C043 */
static RecompReturn PowerStopped(CpuState *cpu) {
    LdaImm(cpu, 0xc043, 0);
    GUEST_CALL(JslGuest(cpu, 0xc046, AT(KdcHleSoundEffectPlay)));
    LdyDp(cpu, 0xc04a, DP_TASK);
    return GuestResumeOriginal(cpu, 0xc04c);
}

/* $81:C050 */
static RecompReturn ShotSpin(CpuState *cpu) {
    GUEST_CALL(JsrGuest(cpu, 0xc050, AT(KdcHleAimSpin)));
    LdyDp(cpu, 0xc053, DP_TASK);
    LdaAbs(cpu, 0xc055, FINAL_BATTLE);
    if (!Beq(cpu, 0xc058)) {
        LdaImm(cpu, 0xc05a, 0);
        return GuestResumeOriginal(cpu, 0xc05d);  /* sleep */
    }
    LdaImm(cpu, 0xc063, 0x0013);
    return GuestResumeOriginal(cpu, 0xc066);  /* sleep */
}

/* $81:C061 */
static RecompReturn ShotSceneNear(CpuState *cpu) {
    Bra(cpu, 0xc061);
    return ShotScene(cpu);
}

/* $81:C06A */
static RecompReturn ShotScene(CpuState *cpu) {
    LdaImm(cpu, 0xc06a, 1);
    return GuestResumeOriginal(cpu, 0xc06d);  /* scene change */
}

/* $81:C071 */
static RecompReturn ShotSceneNext(CpuState *cpu) {
    LdaImm(cpu, 0xc071, 2);
    return GuestResumeOriginal(cpu, 0xc074);  /* scene change */
}

/* $81:C078 */
static RecompReturn ShotPalettes(CpuState *cpu) {
    LdaImm(cpu, 0xc078, 0x0014);
    return GuestResumeOriginal(cpu, 0xc07b);  /* palettes */
}

/* $81:C07F */
static RecompReturn ShotDone(CpuState *cpu) {
    LdyDp(cpu, 0xc07f, DP_TASK);
    LdaImm(cpu, 0xc081, 1);
    StaAbsY(cpu, 0xc084, TASK_SIGNAL);
    Bra(cpu, 0xc087);
    return ShotTaskEnd(cpu);
}

/* $81:C0AC */
static RecompReturn ShotCancelled(CpuState *cpu) {
    LdyDp(cpu, 0xc0ac, DP_TASK);
    LdaImm(cpu, 0xc0ae, 0xffff);
    StaAbsY(cpu, 0xc0b1, TASK_SIGNAL);
    return ShotTaskEnd(cpu);
}

/* $81:C0B4 */
static RecompReturn ShotTaskEnd(CpuState *cpu) {
    LdaImm(cpu, 0xc0b4, VOLUME_BACK_TO_FULL);
    StaAbs(cpu, 0xc0b7, VOLUME_FADE_TARGET);
    LdyAbs(cpu, 0xc0ba, SPIN_TASK);
    GUEST_CALL(JslGuest(cpu, 0xc0bd, AT(KdcHleTaskFree)));
    LdaImm(cpu, 0xc0c1, 0xffff);
    StaAbs(cpu, 0xc0c4, SPIN_TASK);
    LdxAbs(cpu, 0xc0c7, TURN_PLAYER);
    LdaAbs(cpu, 0xc0ca, SPIN_SIDE);
    StaAbsX(cpu, 0xc0cd, PLAYER_SPIN_A);
    LdaAbs(cpu, 0xc0d0, SPIN_AHEAD);
    StaAbsX(cpu, 0xc0d3, PLAYER_SPIN_B);
    LdxAbs(cpu, 0xc0d6, WAITING_PLAYER);
    StzAbsX(cpu, 0xc0d9, PLAYER_SPIN_A);
    StzAbsX(cpu, 0xc0dc, PLAYER_SPIN_B);
    GUEST_CALL(JslGuest(cpu, 0xc0df, AT(KdcHleAimLaunch)));
    LdaImm(cpu, 0xc0e3, 1);
    return GuestResumeOriginal(cpu, 0xc0e6);  /* sleep */
}

/* $81:C0EA */
static RecompReturn ShotTaskLeave(CpuState *cpu) {
    LdyDp(cpu, 0xc0ea, DP_TASK);
    return JumpOut(cpu, 0xc0ec, AT(KdcHleTaskFree));
}

/* $81:C100 */
static RecompReturn ShotTasksRemove(CpuState *cpu) {
    LdyAbs(cpu, 0xc100, SPIN_TASK);
    if (!Bmi(cpu, 0xc103)) {
        GUEST_CALL(JslGuest(cpu, 0xc105, AT(KdcHleTaskFree)));
        LdaImm(cpu, 0xc109, 0xffff);
        StaAbs(cpu, 0xc10c, SPIN_TASK);
    }
    LdyAbs(cpu, 0xc10f, SOLO_TASK);
    if (!Bmi(cpu, 0xc112)) {
        GUEST_CALL(JslGuest(cpu, 0xc114, AT(KdcHleTaskFree)));
        LdaImm(cpu, 0xc118, 0xffff);
        StaAbs(cpu, 0xc11b, SOLO_TASK);
    }
    LdyAbs(cpu, 0xc11e, METER_TASK);
    if (!Bmi(cpu, 0xc121)) {
        GUEST_CALL(JslGuest(cpu, 0xc123, AT(KdcHleTaskFree)));
        LdaImm(cpu, 0xc127, 0xffff);
        StaAbs(cpu, 0xc12a, METER_TASK);
    }
    return Rtl(cpu, 0xc12d);
}

/* $81:C12E. Left and right move the mark sideways. */
static RecompReturn SpinMove(CpuState *cpu) {
    LdaAbs(cpu, 0xc12e, PAD_HELD);
    Tax(cpu, 0xc131);
    AndImm(cpu, 0xc132, BUTTON_RIGHT);
    if (!Bne(cpu, 0xc135)) {
        Txa(cpu, 0xc137);
        AndImm(cpu, 0xc138, BUTTON_LEFT);
        if (!Bne(cpu, 0xc13b)) {
            LdaImm(cpu, 0xc13d, 1);
            StaAbs(cpu, 0xc140, SPIN_REPEAT);
            Bra(cpu, 0xc143);
            return SpinSwing(cpu);
        }
        GUEST_CALL(JsrBody(cpu, 0xc145, SpinRepeat));
        if (Bne(cpu, 0xc148)) return SpinSwing(cpu);
        DecAbs(cpu, 0xc14a, SPIN_SIDE);
        if (Bpl(cpu, 0xc14d)) return SpinMoved(cpu);
        StzAbs(cpu, 0xc14f, SPIN_SIDE);
        Bra(cpu, 0xc152);
        return SpinSwing(cpu);
    }
    GUEST_CALL(JsrBody(cpu, 0xc154, SpinRepeat));
    if (Bne(cpu, 0xc157)) return SpinSwing(cpu);
    IncAbs(cpu, 0xc159, SPIN_SIDE);
    LdaImm(cpu, 0xc15c, MOST_SPIN);
    CmpAbs(cpu, 0xc15f, SPIN_SIDE);
    if (Bcs(cpu, 0xc162)) return SpinMoved(cpu);
    StaAbs(cpu, 0xc164, SPIN_SIDE);
    Bra(cpu, 0xc167);
    return SpinSwing(cpu);
}

/* $81:C169 */
static RecompReturn SpinMoved(CpuState *cpu) {
    LdaImm(cpu, 0xc169, 0x0046);
    GUEST_CALL(JslGuest(cpu, 0xc16c, AT(KdcHleSoundEffectPlay)));
    return SpinSwing(cpu);
}

/* $81:C170. A lofted shot: the mark also swings between back and forward, and rests twice
 * as long at the ends and in the middle. */
static RecompReturn SpinSwing(CpuState *cpu) {
    LdaAbs(cpu, 0xc170, LOFT);
    if (!Beq(cpu, 0xc173)) {
        DecAbs(cpu, 0xc175, CURL_TIMER);
        if (!Beq(cpu, 0xc178)) {
            Bra(cpu, 0xc17a);
        } else {
            LdaAbs(cpu, 0xc17c, CURL_PERIOD);
            StaAbs(cpu, 0xc17f, CURL_TIMER);
            LdaAbs(cpu, 0xc182, SPIN_AHEAD);
            Clc(cpu, 0xc185);
            AdcAbs(cpu, 0xc186, CURL_STEP);
            StaAbs(cpu, 0xc189, SPIN_AHEAD);
            Php(cpu, 0xc18c);
            if (!Beq(cpu, 0xc18d)) {
                CmpImm(cpu, 0xc18f, MOST_SPIN);
                if (!Beq(cpu, 0xc192)) {
                    CmpImm(cpu, 0xc194, MIDDLE_SPIN);
                    if (Bne(cpu, 0xc197)) return SpinSwingEnds(cpu);
                }
            }
            Pha(cpu, 0xc199);
            CmpImm(cpu, 0xc19a, MIDDLE_SPIN);
            if (!Bne(cpu, 0xc19d)) {
                LdaImm(cpu, 0xc19f, 0x0042);
                Bra(cpu, 0xc1a2);
            } else {
                LdaImm(cpu, 0xc1a4, 0x003d);
            }
            GUEST_CALL(JslGuest(cpu, 0xc1a7, AT(KdcHleSoundEffectPlay)));
            Pla(cpu, 0xc1ab);
            AslAbs(cpu, 0xc1ac, CURL_TIMER);
            return SpinSwingEnds(cpu);
        }
    }
    return Rts(cpu, 0xc1c6);
}

/* $81:C1AF */
static RecompReturn SpinSwingEnds(CpuState *cpu) {
    Plp(cpu, 0xc1af);
    if (!Beq(cpu, 0xc1b0)) {
        CmpImm(cpu, 0xc1b2, MOST_SPIN);
        if (Beq(cpu, 0xc1b5)) return SpinSwingBack(cpu);
        Bra(cpu, 0xc1b7);
    } else {
        StzAbs(cpu, 0xc1b9, SPIN_AHEAD);
        return SpinSwingBack(cpu);
    }
    return Rts(cpu, 0xc1c6);
}

/* $81:C1BC */
static RecompReturn SpinSwingBack(CpuState *cpu) {
    LdaAbs(cpu, 0xc1bc, CURL_STEP);
    NegateA(cpu, 0xc1bf);
    StaAbs(cpu, 0xc1c3, CURL_STEP);
    return Rts(cpu, 0xc1c6);
}

/* $81:C1C7. Z set: move now. Every eighth frame while the pad is held. */
static RecompReturn SpinRepeat(CpuState *cpu) {
    DecAbs(cpu, 0xc1c7, SPIN_REPEAT);
    if (!Bne(cpu, 0xc1ca)) {
        Php(cpu, 0xc1cc);
        LdaImm(cpu, 0xc1cd, 8);
        StaAbs(cpu, 0xc1d0, SPIN_REPEAT);
        Plp(cpu, 0xc1d3);
    }
    return Rts(cpu, 0xc1d4);
}

/* ---- Entries ------------------------------------------------------------------ */

/* {PC, bytes the routine's return pops, body}: where the interpreter hands over. */
#define ENTRIES(X) \
    X(0x81a64a, 3, TurnBeginPath) \
    X(0x81a683, 3, AimFrameMenu) \
    X(0x81a68e, 3, AimFrameMenuDone) \
    X(0x81a77d, 3, AimFrameMenuOpened) \
    X(0x81a812, 3, AimFrameNext) \
    X(0x81a815, 3, BossTurn) \
    X(0x81a93a, 3, BossFrameNext) \
    X(0x81bcb6, 2, ScoreCardsLook) \
    X(0x81bcd1, 2, CardsFadedOut) \
    X(0x81bcf6, 2, CardsLayers) \
    X(0x81bd0a, 2, CardsShow) \
    X(0x81bd1f, 2, CardsSlidIn) \
    X(0x81bd27, 2, CardsHeld) \
    X(0x81bd44, 2, CardsSlidOut) \
    X(0x81bd5c, 2, CardsScenery) \
    X(0x81bd63, 2, CardsRestore) \
    X(0x81bd97, 2, CardsFadeIn) \
    X(0x81bd9e, 2, CardsFadingIn) \
    X(0x81bdad, 2, MenuFrame) \
    X(0x81bdcb, 2, MenuClosed) \
    X(0x81be91, 3, ShotTask) \
    X(0x81bed1, 3, ShotTaskCheck) \
    X(0x81bee6, 3, ShotTaskArrived) \
    X(0x81bf34, 3, ShotTaskDim) \
    X(0x81bf41, 3, ShotTaskSpin) \
    X(0x81bfa0, 3, ShotTaskSpinReady) \
    X(0x81bfe5, 3, PowerBegin) \
    X(0x81c043, 3, PowerStopped) \
    X(0x81c050, 3, ShotSpin) \
    X(0x81c061, 3, ShotSceneNear) \
    X(0x81c06a, 3, ShotScene) \
    X(0x81c071, 3, ShotSceneNext) \
    X(0x81c078, 3, ShotPalettes) \
    X(0x81c07f, 3, ShotDone) \
    X(0x81c0ac, 3, ShotCancelled) \
    X(0x81c0ea, 3, ShotTaskLeave) \
    X(0x83afa7, 3, MenuOpen) \
    X(0x83afbb, 3, MenuOpenText) \
    X(0x83afd8, 3, MenuOpened)

#define WRAPPER(pc, frame, name) \
    static RecompReturn name##Entry(CpuState *cpu) { \
        return GuestNative16(cpu) ? GuestContinue(cpu, (uint16_t)pc, name) \
                                  : GuestDecline(cpu, (uint16_t)pc); \
    }
ENTRIES(WRAPPER)
#define ROW(pc, frame, name) { pc, frame, name##Entry },
const KdcAimEntry kdc_aim_control_entries[] = { ENTRIES(ROW) };
const unsigned kdc_aim_control_entry_count =
    sizeof(kdc_aim_control_entries) / sizeof(*kdc_aim_control_entries);

RecompReturn KdcHleAimRomCheck(CpuState *cpu) {
    return GuestEnter(cpu, 0x8000, 3, GuestNative16(cpu), RomCheck);
}
RecompReturn KdcHleAimTurnShot(CpuState *cpu) {
    return GuestEnter(cpu, 0xb555, 2, GuestNative16(cpu), TurnShot);
}
RecompReturn KdcHleAimSnapAngle(CpuState *cpu) {
    return GuestEnter(cpu, 0xb6c3, 2, GuestNative16(cpu), SnapAngle);
}
RecompReturn KdcHleAimLookLimits(CpuState *cpu) {
    return GuestEnter(cpu, 0xb8eb, 3, GuestNative16(cpu), LookLimits);
}
RecompReturn KdcHleAimArrowsDraw(CpuState *cpu) {
    return GuestEnter(cpu, 0xb908, 3, GuestNative16(cpu), ArrowsDraw);
}
RecompReturn KdcHleAimLookMove(CpuState *cpu) {
    return GuestEnter(cpu, 0xb9a2, 3, GuestNative16(cpu), LookMove);
}
RecompReturn KdcHleAimStartSave(CpuState *cpu) {
    return GuestEnter(cpu, 0xbaf3, 3, GuestNative16(cpu), StartSave);
}
RecompReturn KdcHleAimFaceAim(CpuState *cpu) {
    return GuestEnter(cpu, 0xbca0, 3, GuestNative16(cpu), FaceAim);
}
RecompReturn KdcHleAimShotStart(CpuState *cpu) {
    return GuestEnter(cpu, 0xbe7a, 3, GuestNative16(cpu), ShotStart);
}
RecompReturn KdcHleAimShotTasksRemove(CpuState *cpu) {
    return GuestEnter(cpu, 0xc100, 3, GuestNative16(cpu), ShotTasksRemove);
}
RecompReturn KdcHleAimSpinMove(CpuState *cpu) {
    return GuestEnter(cpu, 0xc12e, 2, GuestNative16(cpu), SpinMove);
}
RecompReturn KdcHleAimStatusShow(CpuState *cpu) {
    return GuestEnter(cpu, 0xaeeb, 3, GuestNative16(cpu), StatusShow);
}
RecompReturn KdcHleAimStatusHide(CpuState *cpu) {
    return GuestEnter(cpu, 0xaf82, 3, GuestNative16(cpu), StatusHide);
}
RecompReturn KdcHleAimStatusClear(CpuState *cpu) {
    return GuestEnter(cpu, 0xaf96, 3, GuestNative16(cpu), StatusClear);
}
RecompReturn KdcHleAimMenuUpload(CpuState *cpu) {
    return GuestEnter(cpu, 0xafdc, 3, GuestNative16(cpu), MenuUpload);
}
RecompReturn KdcHleAimSpinWindow(CpuState *cpu) {
    return GuestEnter(cpu, 0xb214, 3, GuestNative16(cpu), SpinWindow);
}
RecompReturn KdcHleAimWindowErase(CpuState *cpu) {
    return GuestEnter(cpu, 0xb326, 3, GuestNative16(cpu), WindowErase);
}

RecompReturn KdcAimTurnBegin(CpuState *cpu) { return TurnBegin(cpu); }
RecompReturn KdcAimAimFrame(CpuState *cpu) { return AimFrame(cpu); }
RecompReturn KdcAimSpinFrame(CpuState *cpu) { return SpinFrame(cpu); }
RecompReturn KdcAimSpinButtons(CpuState *cpu) { return SpinButtons(cpu); }
RecompReturn KdcAimPowerFrame(CpuState *cpu) { return PowerFrame(cpu); }
