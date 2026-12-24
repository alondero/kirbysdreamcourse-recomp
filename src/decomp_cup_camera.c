/* What happens at the cup when a hole is over, $83:C745-$83:C8DC and $83:D2AB-$83:D390.
 *
 * The camera first goes to the cup. After a hole in one the letters and fireworks of
 * src/decomp_hole_in_one.c play under a night sky. Then the winner's Kirby comes out of the
 * cup (task $80) and leaves upward, and the camera follows him, faster and faster. After the
 * last hole of a course a longer version runs, with a picture script and its own music. The
 * score card or the award ceremony follows.
 *
 * docs/score-cards.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, BALL_SCRIPT = 0x17fb, BALL_SCRIPT_PLAYER_2 = 0x17fd,
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, CUP_SCENE_KIND = 0x691e,
    HOLE_IN_ONE_STEPS = 0x692c, LAST_SKY = 0x6a56, CUP_SHAPE = 0x6b86, CUP_SCENE_DONE = 0xd7dc,
    PLAYER_SHOT_NUMBER = 0xd82a, CAMERA_GOAL_X = 0xecbb, CAMERA_GOAL_Y = 0xecbd,
    CUP_CAMERA_FRACTION = 0xecbf, CUP_CAMERA_ACCELERATION = 0xecc1,
    CUP_CAMERA_SPEED_FRACTION = 0xecc5, CUP_CAMERA_SPEED = 0xecc7, CUP_SCENE_STEP = 0xecc9,
    CUP_CAMERA_LIMIT = 0xeccd, CUP_FLIPPED_Y = 0xeccf, WINNER_TASK = 0xecd3,
    STATUS_BAR_DELAY = 0xecd5, LETTER_PLACES_X = 0x83d391, LETTER_PLACES_Y = 0x83d3a3,
    LETTER_DELAYS = 0x83d3b5, FIREWORK_PLACES_X = 0x83d3c7, FIREWORK_PLACES_Y = 0x83d3cd,
    FIREWORK_DELAYS = 0x83d3d3, LETTER_COLOR_STEPS = 0x83d3d9,

    /* Values. */
    SKY_NIGHT = 1, SCENE_AFTER_COURSE = 2, SHOTS_OF_HOLE_IN_ONE = 2, FIREWORKS = 3,
    LETTER_COLOR_FRAMES = 5, TASK_HOLE_IN_ONE_LETTER = 0x63, TASK_FIREWORK = 0x64,
    MUSIC_NONE = 0x7e, TASK_WINNER = 0x80, TASK_WINNER_COLORS = 0x82, TASK_WINNER_TRAIL = 0x83,
    MUSIC_COURSE_END = 0x91, MUSIC_LEAVE_CUP = 0x96, MUSIC_BALL_IN_CUP = 0x97,
    MUSIC_HOLE_IN_ONE = 0x98, SCRIPT_COURSE_END = 0xd7f7,
};

static RecompReturn CupCameraRise(CpuState *cpu);

/* $83:C745: The winner leaves the cup after any hole but the last. The camera starts to rise
 * when his task counts CUP_SCENE_STEP up; 15 frames later the status bar goes away. Returns
 * with the screen blank when his task has ended. */
static RecompReturn CupSceneLeave(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(PlayMusic(cpu, 0xc745, MUSIC_LEAVE_CUP));
    /* The camera gains a quarter of a pixel per frame, each frame. */
    SetAbs(cpu, 0xc74c, CUP_CAMERA_ACCELERATION, 0x4000);
    SetAbs(cpu, 0xc752, STATUS_BAR_DELAY, 0xf);
    /* A test without an effect: both ways lead here. */
    LdaAbs(cpu, 0xc758, TWO_PLAYER);
    if (Bne(cpu, 0xc75b)) goto at_c75d;
at_c75d:
    JSR_AWAY(0xc75d, 0x83c7cf);   /* CupSceneStart */
    do {
        /* Nothing moves before the winner's first step. */
        LdaAbs(cpu, 0xc760, CUP_SCENE_STEP);
        if (!Beq(cpu, 0xc763)) {
            /* Clear the status bar once, 15 frames later. */
            LdaAbs(cpu, 0xc765, STATUS_BAR_DELAY);
            if (!Bmi(cpu, 0xc768)) {
                DecAbs(cpu, 0xc76a, STATUS_BAR_DELAY);
                if (!Bne(cpu, 0xc76d)) {
                    GUEST_CALL(JslGuest(cpu, 0xc76f, 0x83af96));   /* KdcHleAimStatusClear */
                }
            }
            GUEST_CALL(JsrBody(cpu, 0xc773, CupCameraRise));
        }
        JSL_AWAY(0xc776, 0x808f78);   /* WaitForFrame */
        /* His task makes the word negative when it ends. */
        LdxAbs(cpu, 0xc77a, WINNER_TASK);
        LdaAbsX(cpu, 0xc77d, TASK_WORD_B);
    } while (Bpl(cpu, 0xc780));
    JSL_AWAY(0xc782, 0x808ffe);   /* CourseFadeOut */
    return Rtl(cpu, 0xc786);
    }
}

/* $83:C787: The version after the last hole of a course: other music, 90 frames of waiting,
 * a palette and a picture script. The camera rises from step 2 on, at half the acceleration,
 * until the script sets CUP_SCENE_DONE. */
static RecompReturn CupSceneLeaveCourse(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(PlayMusic(cpu, 0xc787, MUSIC_COURSE_END));
    /* Let the music start, then set up the same scene. */
    LdaImm(cpu, 0xc78e, 0x5a);
    JSL_AWAY(0xc791, 0x808fb6);   /* WaitFrames */
    JSR_AWAY(0xc795, 0x83c7cf);   /* CupSceneStart */
    SetAbs(cpu, 0xc798, CUP_SCENE_KIND, SCENE_AFTER_COURSE);
    SetAbs(cpu, 0xc79e, CUP_CAMERA_ACCELERATION, 0x2000);
    /* The palette and the picture script of the end of a course. */
    LdaImm(cpu, 0xc7a4, 0xf);
    JSL_AWAY(0xc7a7, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0xc7ab, SCRIPT_COURSE_END);
    GUEST_CALL(JslGuest(cpu, 0xc7ae, 0x87804c));   /* KdcHleScriptStart */
    GUEST_CALL(JslGuest(cpu, 0xc7b2, 0x83af96));   /* KdcHleAimStatusClear */
    do {
        /* Wait until Kirby takes off. */
        JSL_AWAY(0xc7b6, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xc7ba, CUP_SCENE_STEP);
        CmpImm(cpu, 0xc7bd, 2);
    } while (Bne(cpu, 0xc7c0));
    do {
        /* The camera rises until the script is done. */
        GUEST_CALL(JsrBody(cpu, 0xc7c2, CupCameraRise));
        JSL_AWAY(0xc7c5, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xc7c9, CUP_SCENE_DONE);
    } while (Beq(cpu, 0xc7cc));
    return Rtl(cpu, 0xc7ce);
    }
}

/* $83:C7CF: Load the graphics, create the tasks, clear the state of the scene, stop the
 * scripts of both balls and set the camera's limit one screen above LOOK_TOP. */
static RecompReturn CupSceneStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xc7cf, 8);
    JSL_AWAY(0xc7d2, 0x80ce45);   /* GraphicsLoad */
    JSL_AWAY(0xc7d6, 0x83c81d);   /* CupSceneTasksCreate */
    /* Every word of the scene's state starts at zero. */
    LdxAbs(cpu, 0xc7da, WINNER_TASK);
    StzAbsX(cpu, 0xc7dd, TASK_WORD_B);
    IncAbs(cpu, 0xc7e0, 0x6974);
    StzAbs(cpu, 0xc7e3, CUP_SCENE_DONE);
    StzAbs(cpu, 0xc7e6, 0xd7de);
    StzAbs(cpu, 0xc7e9, 0xecd1);
    StzAbs(cpu, 0xc7ec, CUP_SCENE_KIND);
    StzAbs(cpu, 0xc7ef, 0x6920);
    StzAbs(cpu, 0xc7f2, 0xeccb);
    StzAbs(cpu, 0xc7f5, CUP_CAMERA_SPEED_FRACTION);
    StzAbs(cpu, 0xc7f8, 0xecc3);
    StzAbs(cpu, 0xc7fb, CUP_CAMERA_SPEED);
    StzAbs(cpu, 0xc7fe, CUP_CAMERA_FRACTION);
    StzAbs(cpu, 0xc801, CUP_SCENE_STEP);
    /* The balls are no longer drawn. */
    LdxAbs(cpu, 0xc804, BALL_SCRIPT);
    GUEST_CALL(JslGuest(cpu, 0xc807, 0x878087));   /* KdcHleScriptStop */
    LdxAbs(cpu, 0xc80b, BALL_SCRIPT_PLAYER_2);
    GUEST_CALL(JslGuest(cpu, 0xc80e, 0x878087));   /* KdcHleScriptStop */
    LdaAbs(cpu, 0xc812, LOOK_TOP);
    AddImm(cpu, 0xc815, 0x100);
    StaAbs(cpu, 0xc819, CUP_CAMERA_LIMIT);
    return Rts(cpu, 0xc81c);
    }
}

/* $83:C81D: Load graphics 7 and palette $C and create the winner's Kirby at the cup, with
 * the tasks for his colors and his trail. The place is 8 or 16 pixels lower by the shape of
 * the cup. */
static RecompReturn CupSceneTasksCreate(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xc81d, 7);
    JSL_AWAY(0xc820, 0x80ce45);   /* GraphicsLoad */
    StzAbs(cpu, 0xc824, 0xeccb);
    LdaImm(cpu, 0xc827, 0xc);
    JSL_AWAY(0xc82a, 0x80d2fe);   /* PaletteLoad */
    /* Shape 2 is as it is; shape 0 is 8 pixels lower, the others 16. */
    LdaAbs(cpu, 0xc82e, CUP_SHAPE);
    CmpImm(cpu, 0xc831, 2);
    if (!Beq(cpu, 0xc834)) {
        LdaAbs(cpu, 0xc836, CAMERA_GOAL_Y);
        AddImm(cpu, 0xc839, 8);
        StaAbs(cpu, 0xc83d, CAMERA_GOAL_Y);
        LdaAbs(cpu, 0xc840, CUP_SHAPE);
        if (!Beq(cpu, 0xc843)) {
            LdaAbs(cpu, 0xc845, CAMERA_GOAL_Y);
            AddImm(cpu, 0xc848, 8);
            StaAbs(cpu, 0xc84c, CAMERA_GOAL_Y);
        }
    }
    /* His colors and his trail follow the task in WINNER_TASK. */
    LdaImm(cpu, 0xc84f, TASK_WINNER);
    LdxAbs(cpu, 0xc852, CAMERA_GOAL_X);
    LdyAbs(cpu, 0xc855, CAMERA_GOAL_Y);
    GUEST_CALL(JslGuest(cpu, 0xc858, 0x80e526));   /* KdcHleTaskCreateScreen */
    StyAbs(cpu, 0xc85c, WINNER_TASK);
    GUEST_CALL(CreateTask(cpu, 0xc85f, TASK_WINNER_COLORS));
    GUEST_CALL(CreateTask(cpu, 0xc866, TASK_WINNER_TRAIL));
    LdaAbs(cpu, 0xc86d, WINNER_TASK);
    StaAbsY(cpu, 0xc870, TASK_WORD_B);
    return Rtl(cpu, 0xc873);
    }
}

/* $83:C874: One frame of the camera: add CUP_CAMERA_ACCELERATION to the 16.16 speed and the
 * speed to CAMERA_Y, up to CUP_CAMERA_LIMIT. */
static RecompReturn CupCameraRise(CpuState *cpu) {
    /* Speed += acceleration. */
    LdaAbs(cpu, 0xc874, CUP_CAMERA_SPEED_FRACTION);
    AddAbs(cpu, 0xc877, CUP_CAMERA_ACCELERATION);
    StaAbs(cpu, 0xc87b, CUP_CAMERA_SPEED_FRACTION);
    LdaAbs(cpu, 0xc87e, CUP_CAMERA_SPEED);
    AdcImm(cpu, 0xc881, 0);
    StaAbs(cpu, 0xc884, CUP_CAMERA_SPEED);
    /* Camera += speed, unless it is past the limit. */
    LdaAbs(cpu, 0xc887, CUP_CAMERA_SPEED_FRACTION);
    AddAbs(cpu, 0xc88a, CUP_CAMERA_FRACTION);
    StaAbs(cpu, 0xc88e, CUP_CAMERA_FRACTION);
    LdaAbs(cpu, 0xc891, CUP_CAMERA_SPEED);
    AdcAbs(cpu, 0xc894, CAMERA_Y);
    CmpAbs(cpu, 0xc897, CUP_CAMERA_LIMIT);
    if (!Bcs(cpu, 0xc89a)) StaAbs(cpu, 0xc89c, CAMERA_Y);
    return Rts(cpu, 0xc89f);
}

/* $83:C8A0: Ease the camera to a point 18 pixels above the cup and wait for it. Then turn
 * CAMERA_GOAL_X and CAMERA_GOAL_Y into the cup's place on the screen. */
static RecompReturn CupCameraGoTo(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xc8a0, 0x12);
    AddAbs(cpu, 0xc8a3, CAMERA_GOAL_Y);
    StaAbs(cpu, 0xc8a7, CAMERA_GOAL_Y);
    do {
        /* One frame at a time until the camera is there. */
        JSL_AWAY(0xc8aa, 0x808f78);   /* WaitForFrame */
        LdaAbs(cpu, 0xc8ae, CAMERA_GOAL_X);
        LdxAbs(cpu, 0xc8b1, CAMERA_GOAL_Y);
        GUEST_CALL(JslGuest(cpu, 0xc8b4, 0x81ba8a));   /* KdcHleCameraEase */
        LdaAbs(cpu, 0xc8b8, CAMERA_ARRIVED);
    } while (Beq(cpu, 0xc8bb));
    /* World to screen: X minus the left edge; Y counts down from the top of the course. */
    LdaAbs(cpu, 0xc8bd, CAMERA_GOAL_X);
    SubAbs(cpu, 0xc8c0, BG_SCROLL_X);
    StaAbs(cpu, 0xc8c4, CAMERA_GOAL_X);
    LdaAbs(cpu, 0xc8c7, SCREEN_FLIP_HEIGHT);
    SubAbs(cpu, 0xc8ca, CAMERA_GOAL_Y);
    StaAbs(cpu, 0xc8ce, CUP_FLIPPED_Y);
    SubAbs(cpu, 0xc8d1, BG_SCROLL_Y);
    AddImm(cpu, 0xc8d5, 8);
    StaAbs(cpu, 0xc8d9, CAMERA_GOAL_Y);
    return Rtl(cpu, 0xc8dc);
    }
}

/* $83:D2AB: If the shot counter of player 1 says that his first shot went in (it starts at
 * 1), show the letters HOLE IN ONE and three fireworks under a night sky until
 * HOLE_IN_ONE_STEPS is negative. Else only start the usual music. */
static RecompReturn HoleInOneScene(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xd2ab, PLAYER_SHOT_NUMBER);
    CmpImm(cpu, 0xd2ae, SHOTS_OF_HOLE_IN_ONE);
    if (!Beq(cpu, 0xd2b1)) {
        /* Not a hole in one. */
        GUEST_CALL(PlayMusic(cpu, 0xd2b3, MUSIC_BALL_IN_CUP));
        GUEST_CALL(JslGuest(cpu, 0xd2ba, 0x80b5f1));   /* KdcHleVolumeFull */
        return Rtl(cpu, 0xd2be);
    }
    /* Decode the night sky while the music stops. */
    LdaImm(cpu, 0xd2bf, SKY_NIGHT);
    JSL_AWAY(0xd2c2, 0x80cbf9);   /* BackdropDecodeStart */
    GUEST_CALL(PlayMusic(cpu, 0xd2c6, MUSIC_NONE));
    LdaImm(cpu, 0xd2cd, 0x18);
    JSL_AWAY(0xd2d0, 0x808fb6);   /* WaitFrames */
    /* Each firework counts this down; the letters go after the third. */
    SetAbs(cpu, 0xd2d4, HOLE_IN_ONE_STEPS, FIREWORKS);
    GUEST_CALL(PlayMusic(cpu, 0xd2da, MUSIC_HOLE_IN_ONE));
    GUEST_CALL(JslGuest(cpu, 0xd2e1, 0x80b5f1));   /* KdcHleVolumeFull */
    /* Graphics and colors of the letters, and the night palette of the course. */
    LdaImm(cpu, 0xd2e5, 0xb);
    JSL_AWAY(0xd2e8, 0x80ce45);   /* GraphicsLoad */
    LdxImm(cpu, 0xd2ec, 0xd406);
    LdaImm(cpu, 0xd2ef, 0x12);
    LdyImm(cpu, 0xd2f2, 0xc6);
    GUEST_CALL(JslGuest(cpu, 0xd2f5, 0x8090c8));   /* KdcHlePaletteCopy */
    SetAbs(cpu, 0xd2f9, ALTERNATE_COLORS, 1);
    StaAbs(cpu, 0xd2ff, LAST_SKY);
    LdaImm(cpu, 0xd302, 0x11);
    JSL_AWAY(0xd305, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0xd309, 1);
    JSL_AWAY(0xd30c, 0x80d82b);   /* CourseSkyPaletteLoad */
    /* Nine letters, from the last to the first, each with its place and delay. */
    LdxImm(cpu, 0xd310, 0x10);
    do {
        Phx(cpu, 0xd313);
        LdaLongX(cpu, 0xd314, LETTER_PLACES_Y);
        Tay(cpu, 0xd318);
        LdaLongX(cpu, 0xd319, LETTER_PLACES_X);
        Tax(cpu, 0xd31d);
        LdaImm(cpu, 0xd31e, TASK_HOLE_IN_ONE_LETTER);
        GUEST_CALL(JslGuest(cpu, 0xd321, 0x80e526));   /* KdcHleTaskCreateScreen */
        Plx(cpu, 0xd325);
        LdaLongX(cpu, 0xd326, LETTER_DELAYS);
        StaAbsY(cpu, 0xd32a, TASK_WORD_A);
        Txa(cpu, 0xd32d);
        LsrA(cpu, 0xd32e);
        StaAbsY(cpu, 0xd32f, TASK_WORD_B);
        Dex(cpu, 0xd332);
        Dex(cpu, 0xd333);
    } while (Bpl(cpu, 0xd334));
    /* Three fireworks with their place and delay. */
    LdxImm(cpu, 0xd336, 4);
    do {
        Phx(cpu, 0xd339);
        GUEST_CALL(CreateTask(cpu, 0xd33a, TASK_FIREWORK));
        Tyx(cpu, 0xd341);
        StzAbsX(cpu, 0xd342, TASK_CLONE_NUMBER);
        Plx(cpu, 0xd345);
        LdaLongX(cpu, 0xd346, FIREWORK_PLACES_X);
        StaAbsY(cpu, 0xd34a, TASK_X);
        LdaLongX(cpu, 0xd34d, FIREWORK_PLACES_Y);
        StaAbsY(cpu, 0xd351, TASK_Y);
        LdaLongX(cpu, 0xd354, FIREWORK_DELAYS);
        StaAbsY(cpu, 0xd358, TASK_WORD_B);
        Dex(cpu, 0xd35b);
        Dex(cpu, 0xd35c);
    } while (Bpl(cpu, 0xd35d));
    /* Until it is over, new letter colors every six frames; a zero starts the list again. */
    LdyImm(cpu, 0xd35f, 0);
    Tyx(cpu, 0xd362);
    do {
        Dey(cpu, 0xd363);
        if (!Bpl(cpu, 0xd364)) {
            for (;;) {
                LdaLongX(cpu, 0xd366, LETTER_COLOR_STEPS);
                if (Bne(cpu, 0xd36a)) break;
                LdxImm(cpu, 0xd36c, 0);
                Bra(cpu, 0xd36f);
            }
            Phx(cpu, 0xd371);
            Tax(cpu, 0xd372);
            LdaImm(cpu, 0xd373, 0x12);
            LdyImm(cpu, 0xd376, 0xc6);
            GUEST_CALL(JslGuest(cpu, 0xd379, 0x8090c8));   /* KdcHlePaletteCopy */
            Plx(cpu, 0xd37d);
            LdyImm(cpu, 0xd37e, LETTER_COLOR_FRAMES);
            Inx(cpu, 0xd381);
            Inx(cpu, 0xd382);
        }
        Phx(cpu, 0xd383);
        Phy(cpu, 0xd384);
        JSL_AWAY(0xd385, 0x808f78);   /* WaitForFrame */
        Ply(cpu, 0xd389);
        Plx(cpu, 0xd38a);
        LdaAbs(cpu, 0xd38b, HOLE_IN_ONE_STEPS);
    } while (Bpl(cpu, 0xd38e));
    return Rtl(cpu, 0xd390);
    }
}

const KdcRoutine kdc_cup_camera_routines[] = {
    { 0x83c745, 3, 0, CupSceneLeave, RESUMES(0xc760, 0xc77a, 0xc786) },
    { 0x83c787, 3, 0, CupSceneLeaveCourse, RESUMES(0xc795, 0xc798, 0xc7ab, 0xc7ba, 0xc7c9) },
    { 0x83c7cf, 2, 0, CupSceneStart, RESUMES(0xc7d6, 0xc7da) },
    { 0x83c81d, 3, 0, CupSceneTasksCreate, RESUMES(0xc824, 0xc82e) },
    { 0x83c874, 2, 0, CupCameraRise, NULL },
    { 0x83c8a0, 3, 0, CupCameraGoTo, RESUMES(0xc8ae) },
    { 0x83d2ab, 3, 0, HoleInOneScene, RESUMES(0xd2c6, 0xd2d4, 0xd2ec, 0xd309, 0xd310, 0xd389) },
};
const unsigned kdc_cup_camera_routine_count =
    sizeof(kdc_cup_camera_routines) / sizeof(kdc_cup_camera_routines[0]);
