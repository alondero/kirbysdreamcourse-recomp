/* Entering a hole, and leaving it to lose or resume, $82:B0A4-$82:B2EA. With them the
 * four routines of the special floors' range that decomp_special_floors.c could not own,
 * because they wait or continue at an instruction inside another routine.
 *
 * docs/course-setup.md describes the order of events. */
#include "decomp_course_scenes.h"
#include "decomp_shot_state.h"

enum {
    DEMO_PADS = 0x00c0, DEMO = 0x00c2,           /* a recorded shot plays, or a lesson */
    DISPLAY = 0x007d,                            /* the display register; negative: blank */
    BRIGHTNESS = 0x007e, FADE_REQUEST = 0x007f,  /* wanted direction and speed */
    COURSE = 0x6a5a, HOLE = 0x6a5e,
    SIGN_VARIANT = 0x6928,                     /* 0 for the hole's first shot, else 1 */
    READY_SIGN_DONE = 0x692a, NO_ENERGY_MARK = 0x692e, SHOT_HOLD = 0x697e, LESSON_TEXT_DUE = 0x699e,
    TASK_READY_SIGN = 0x68,
};

/* Tables of 24-bit stream addresses, three bytes a map: four layers of a course's picture. */
#define LAYER_1_STREAMS 0x88b970u
#define LAYER_1_BANKS 0x88b972u
#define LAYER_2_STREAMS 0x88bc70u
#define LAYER_2_BANKS 0x88bc72u
#define LAYER_3_STREAMS 0x88bf70u
#define LAYER_3_BANKS 0x88bf72u
#define LAYER_4_STREAMS 0x88c270u
#define LAYER_4_BANKS 0x88c272u

/* Still lifted, or in another unit without a header for it. */
RecompReturn Routine_80e458(CpuState *cpu);
RecompReturn Routine_80f73b(CpuState *cpu);

/* $82:8F5B: the end of a test in the sand handler that always branches over it. Nothing can
 * reach it; docs/special-floors.md. */
static RecompReturn SandClassLeftover(CpuState *cpu) {
    LsrA(cpu, 0x8f5b);
    return JumpAway(cpu, 0x828f5c);
}

/* $82:A3A5: the palettes of day or night, after the sun and moon switch has turned. */
static RecompReturn SkyPaletteLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xa3a5, 0x11);
    JSL_AWAY(0xa3a8, PALETTE_LOAD);
    LdaAbs(cpu, 0xa3ac, IS_NIGHT);
    StaAbs(cpu, 0xa3af, LAST_SKY);
    Tay(cpu, 0xa3b2);
    LdaImm(cpu, 0xa3b3, 0);
    Tyx(cpu, 0xa3b6);
    if (!Beq(cpu, 0xa3b7)) LdaImm(cpu, 0xa3b9, 1);
    JmpLong(cpu, 0xa3bc, 0x80);
    return JumpAway(cpu, SKY_PALETTE);
    }
}

/* $82:A979: a speed limit for currents that no jump reaches. */
static RecompReturn CurrentCapLeftover(CpuState *cpu) {
    LdaImm(cpu, 0xa979, 0x70);
    return JumpAway(cpu, 0x82a97c);
}

/* $82:AC94: remember the task in Y and suspend it. $6A54 is the top of a stack of three; a
 * fourth task would stop the game here. */
RecompReturn PausedTaskPush(CpuState *cpu) {
    IncAbs(cpu, 0xac94, PAUSED_TASKS_TOP);
    IncAbs(cpu, 0xac97, PAUSED_TASKS_TOP);
    LdxAbs(cpu, 0xac9a, PAUSED_TASKS_TOP);
    CpxImm(cpu, 0xac9d, 8);
    while (Beq(cpu, 0xaca0)) {}
    Tya(cpu, 0xaca2);
    StaAbsX(cpu, 0xaca3, PAUSED_TASKS);
    JmpLong(cpu, 0xaca6, 0x80);
    return Routine_80e458(cpu);
}

/* $82:B0A4: the number of the current hole among all maps, eight to a course, with its double
 * and triple for word and long tables. */
RecompReturn ComputeMapNumber(CpuState *cpu) {
    LdaAbs(cpu, 0xb0a4, COURSE);
    AslA(cpu, 0xb0a7);
    AslA(cpu, 0xb0a8);
    AslA(cpu, 0xb0a9);
    StaDp(cpu, 0xb0aa, 0xb0);
    LdaAbs(cpu, 0xb0ac, HOLE);
    AddDp(cpu, 0xb0af, 0xb0);
    StaAbs(cpu, 0xb0b2, MAP_ID);
    AslA(cpu, 0xb0b5);
    StaAbs(cpu, 0xb0b6, MAP_WORD);
    AddAbs(cpu, 0xb0b9, MAP_ID);
    StaAbs(cpu, 0xb0bd, MAP_LONG);
    return Rtl(cpu, 0xb0c0);
}

/* $82:B0C1: put the balls and the camera in place, draw the course if the screen is dark, fade
 * in, and load the pictures of a ball that waits for its shot. */
static RecompReturn HoleOpen(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xb0c1, 0x82, TurnBallShow));
    LdaAbs(cpu, 0xb0c5, DISPLAY);
    if (!Bpl(cpu, 0xb0c8)) {
        /* The camera looks at the ball, whose place on the course is kept as a point from the
         * top left. */
        LdaAbs(cpu, 0xb0ca, CAMERA_X);
        SubImm(cpu, 0xb0cd, 0x80);
        StaAbs(cpu, 0xb0d1, CAMERA_CENTER_X);
        LdaAbs(cpu, 0xb0d4, CAMERA_Y);
        AddImm(cpu, 0xb0d7, 0x70);
        StaAbs(cpu, 0xb0db, CAMERA_CENTER_Y);
        GUEST_CALL(JslGuest(cpu, 0xb0de, TILEMAP_DRAW_ALL));
        /* Fade in, and wait for full brightness. */
        SetAbs(cpu, 0xb0e2, FADE_REQUEST, 0x101);
        GUEST_CALL(JslGuest(cpu, 0xb0e8, COURSE_MUSIC));
        do {
            JSL_AWAY(0xb0ec, FRAME_WAIT);
            LdaAbs(cpu, 0xb0f0, BRIGHTNESS);
            AndImm(cpu, 0xb0f3, 0xff);
            CmpImm(cpu, 0xb0f6, 0xf);
        } while (Bne(cpu, 0xb0f9));
    }
    LdaImm(cpu, 0xb0fb, 3);
    JSL_AWAY(0xb0fe, GRAPHICS_LOAD);
    return Rtl(cpu, 0xb102);
    }
}

/* $82:B103: place the sprites of the player on turn at the ball. One that fell off the course
 * stays hidden. */
RecompReturn TurnBallShow(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xb103, 0x80, Routine_80f73b));
    LdxAbs(cpu, 0xb107, TURN_PLAYER);
    LdaAbs(cpu, 0xb10a, CAMERA_X);
    StaAbsX(cpu, 0xb10d, SPRITE_X_A);
    StaAbsX(cpu, 0xb110, SPRITE_X_B);
    LdaAbs(cpu, 0xb113, COURSE_PIXEL_HEIGHT);
    SubAbs(cpu, 0xb116, CAMERA_Y);
    StaAbsX(cpu, 0xb11a, SPRITE_Y_A);
    StaAbsX(cpu, 0xb11d, SPRITE_Y_B);
    LdaAbs(cpu, 0xb120, BALL_PRIORITY);
    StaAbsX(cpu, 0xb123, SPRITE_BUCKET);
    SetAbsX(cpu, 0xb126, SHADOW_BUCKET, 6);
    LdaAbs(cpu, 0xb12c, FELL_OUT);
    AndImm(cpu, 0xb12f, 1);
    if (!Beq(cpu, 0xb132)) {
        SetAbsX(cpu, 0xb134, SPRITE_FRAME_A, 0xffff);
        StaAbsX(cpu, 0xb13a, SPRITE_FRAME_B);
        StzAbsX(cpu, 0xb13d, NO_ENERGY_MARK);
    }
    return Rtl(cpu, 0xb140);
}

/* $82:B141: fade out unless the screen is dark already. */
static RecompReturn ScreenLeave(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xb141, DISPLAY);
    if (!Bmi(cpu, 0xb144)) {
        JSL_AWAY(0xb146, FADE_OUT);
    }
    return Rtl(cpu, 0xb14a);
    }
}

/* $82:B16F: unpack the four layers of the current map: two into bank $7E, two into $7F. */
static RecompReturn CoursePictureDecode(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xb16f, MAP_LONG);
    LdaLongX(cpu, 0xb172, LAYER_1_STREAMS);
    Tay(cpu, 0xb176);
    LdaLongX(cpu, 0xb177, LAYER_1_BANKS);
    Tyx(cpu, 0xb17b);
    LdyImm(cpu, 0xb17c, 0x9bb0);
    JSL_AWAY(0xb17f, STREAM_DECODE);
    LdxAbs(cpu, 0xb183, MAP_LONG);
    LdaLongX(cpu, 0xb186, LAYER_2_STREAMS);
    Tay(cpu, 0xb18a);
    LdaLongX(cpu, 0xb18b, LAYER_2_BANKS);
    Tyx(cpu, 0xb18f);
    LdyImm(cpu, 0xb190, 0x8bb0);
    JSL_AWAY(0xb193, STREAM_DECODE);
    Pea(cpu, 0xb197, 0x7f7f);
    Plb(cpu, 0xb19a);
    Plb(cpu, 0xb19b);
    LdaLong(cpu, 0xb19c, 0x7e0000 + MAP_LONG);
    Tax(cpu, 0xb1a0);
    LdaLongX(cpu, 0xb1a1, LAYER_3_STREAMS);
    Tay(cpu, 0xb1a5);
    LdaLongX(cpu, 0xb1a6, LAYER_3_BANKS);
    Tyx(cpu, 0xb1aa);
    LdyImm(cpu, 0xb1ab, 0x3000);
    JSL_AWAY(0xb1ae, STREAM_DECODE);
    LdaLong(cpu, 0xb1b2, 0x7e0000 + MAP_LONG);
    Tax(cpu, 0xb1b6);
    LdaLongX(cpu, 0xb1b7, LAYER_4_STREAMS);
    Tay(cpu, 0xb1bb);
    LdaLongX(cpu, 0xb1bc, LAYER_4_BANKS);
    Tyx(cpu, 0xb1c0);
    LdyImm(cpu, 0xb1c1, 0x9800);
    JSL_AWAY(0xb1c4, STREAM_DECODE);
    Plb(cpu, 0xb1c8);
    return Rtl(cpu, 0xb1c9);
    }
}

/* $82:B271: before the first shot of a hole the camera moves to the ball and a sign appears.
 * Later shots skip it. */
static RecompReturn FirstShotIntro(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxImm(cpu, 0xb271, 0);
    LdaAbs(cpu, 0xb274, PLAYER_SHOT_NUMBER);
    OraAbs(cpu, 0xb277, 0xd82c);
    DecA(cpu, 0xb27a);
    /* After the first shot of the hole only a player's own first shot gets the sign. */
    if (!Beq(cpu, 0xb27b)) {
        Inx(cpu, 0xb27d);
        LdaAbs(cpu, 0xb27e, SHOT_NUMBER);
        DecA(cpu, 0xb281);
        if (Beq(cpu, 0xb282)) goto at_b287;
        JmpAbs(cpu, 0xb284);
    } else {
    at_b287:
        StxAbs(cpu, 0xb287, SIGN_VARIANT);
        do {
            LdaAbs(cpu, 0xb28a, CAMERA_X);
            LdxAbs(cpu, 0xb28d, CAMERA_Y);
            GUEST_CALL(JslGuest(cpu, 0xb290, CAMERA_EASE));
            JSL_AWAY(0xb294, FRAME_WAIT);
            LdaAbs(cpu, 0xb298, CAMERA_ARRIVED);
        } while (Beq(cpu, 0xb29b));
        LdxAbs(cpu, 0xb29d, TURN_PLAYER);
        SetAbsX(cpu, 0xb2a0, PLAYER_POSE, POSE_HIDDEN);
        LdaImm(cpu, 0xb2a6, 6);
        JSL_AWAY(0xb2a9, GRAPHICS_LOAD);
        StzAbs(cpu, 0xb2ad, READY_SIGN_DONE);
        LdxImm(cpu, 0xb2b0, 8);
        LdyImm(cpu, 0xb2b3, 0);
        LdaImm(cpu, 0xb2b6, 0x68);
        GUEST_CALL(JslGuest(cpu, 0xb2b9, TASK_CREATE_SCREEN));
        do {
            JSL_AWAY(0xb2bd, FRAME_WAIT);
            LdaAbs(cpu, 0xb2c1, READY_SIGN_DONE);
        } while (Beq(cpu, 0xb2c4));
        LdaImm(cpu, 0xb2c6, 3);
        JSL_AWAY(0xb2c9, GRAPHICS_LOAD);
        LdaAbs(cpu, 0xb2cd, SHOT_HOLD);
        if (!Beq(cpu, 0xb2d0)) {
            GUEST_CALL(PlaySound(cpu, 0xb2d2, 0x37));
        }
        IncAbs(cpu, 0xb2d9, LESSON_TEXT_DUE);
        /* A demonstration: the recorded pads take over from here. */
        LdaAbs(cpu, 0xb2dc, DEMO);
        if (!Beq(cpu, 0xb2df)) {
            StzAbs(cpu, 0xb2e1, PAD_HELD);
            StzAbs(cpu, 0xb2e4, PAD_PRESSED);
            IncAbs(cpu, 0xb2e7, DEMO_PADS);
        }
    }
    return Rtl(cpu, 0xb2ea);
    }
}

const KdcRoutine kdc_course_entry_routines[] = {
    { 0x828f5b, 0, 0, SandClassLeftover, NULL },
    { 0x82a3a5, 0, 0, SkyPaletteLoad, RESUMES(0xa3ac) },
    { 0x82a979, 0, 0, CurrentCapLeftover, NULL },
    { 0x82ac94, 3, 0, PausedTaskPush, NULL },
    { 0x82b0a4, 3, 0, ComputeMapNumber, NULL },
    { 0x82b0c1, 3, 0, HoleOpen, RESUMES(0xb0f0, 0xb102) },
    { 0x82b103, 3, 0, TurnBallShow, NULL },
    { 0x82b141, 3, 0, ScreenLeave, RESUMES(0xb14a) },
    { 0x82b16f, 3, 0, CoursePictureDecode, RESUMES(0xb183, 0xb197, 0xb1b2, 0xb1c8) },
    { 0x82b271, 3, 0, FirstShotIntro, RESUMES(0xb298, 0xb2ad, 0xb2c1, 0xb2cd) },
};
const unsigned kdc_course_entry_routine_count =
    sizeof(kdc_course_entry_routines) / sizeof(kdc_course_entry_routines[0]);
