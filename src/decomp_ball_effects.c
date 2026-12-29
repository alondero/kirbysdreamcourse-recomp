/* Tasks that accompany a ball during the shot, $84:876C-$84:8BE9 and $84:8E95-$84:8F7F.
 *
 * Sounds that last (a belt under the ball, the rise and fall over a vent, the alarm of a
 * player without energy, the spin of a shot), the changing colors of a player who is a UFO,
 * and the small picture where a ball has hit a fence or a bumper.
 *
 * The UFO task steps through one routine as if it were two: the test at its end is entered
 * by a jump after its return address has been stored in the task, and either returns there
 * or ends the task.
 *
 * docs/ball-effects.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PALETTES_CHANGED = 0xa0, DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,
    SPIN_SOUNDS = 0x84890c,
    SPIN_SOUND_PERIODS = 0x848913, ROLL_SOUNDS = 0x8489a6, ROLL_SOUND_PERIODS = 0x8489ad,
    SPIN_LANDING_SOUNDS = 0x8489d0, UFO_START_COLORS = 0x848af0, UFO_END_COLORS = 0x848af4,
    UFO_STAGE_FRAMES = 0x848af8, UFO_BLINK_FRAMES = 0x848b47, UFO_BLINK_STEPS = 0x848b4a,
    UFO_BLINK_COLORS = 0x848b4d, UFO_LIGHT_FRAMES = 0x848bea, UFO_FLASH_FRAMES = 0x848bec,
    BUMPER_SIDE_X = 0x848f1d, BUMPER_SIDE_Y = 0x848f29, UFO_LIGHT_SHADES = 0x98cb3e,
    UFO_LIGHT_SHADES_PLAYER_2 = 0x98cb44, UFO_FLASH_SHADES = 0x98cb4a,
    UFO_FLASH_SHADES_PLAYER_2 = 0x98cb58,
    BUMPER_MARKS = 0x8ebd,                  /* routines, by the side of the bumper */

    /* Values. */
    SOUND_NONE = 0, SECOND_HALF = 2, UFO_MODE_FLASH = 2, EFFECT_TORNADO = 5, BUMPER_SIDES = 6,
    FOUR_COLORS = 8, EFFECT_UFO = 0xa, SOUND_BELT = 0x15, SOUND_VENT_RISE = 0x24,
    SOUND_VENT_FALL = 0x25, BELT_FLOORS = 0x30, SOUND_NO_ENERGY = 0x30, BELT_FLOORS_END = 0x3c,
    BELT_COLOR = 0x41, HALF_VOLUME = 0x82, BALL_COLOR = 0x82, BALL_2_COLOR = 0x92,
    UFO_NEARLY_OVER = 0xef, FULL_VOLUME = 0xff, UFO_LIGHT_COLOR = 0x10c,
    UFO_LIGHT_COLOR_PLAYER_2 = 0x12c, BELT_COLORS_A = 0xc200, BELT_COLORS_B = 0xc208,
    BELT_COLORS_C = 0xc210, BELT_COLORS_D = 0xc218, HIT_MARKS = 0xc989, HIT_MARKS_OTHER = 0xcbc3,
    PALETTE_BALL = 3,                       /* the ball's own; one more for player 2 */
    SPIN_MIDDLE = 6,                        /* the chosen point in the middle of the ball */
};

/* Work words. */
enum {
    BELT_SOUND_TIME = TASK_WORD_B,          /* frames until the sound must start again */
    SOUND_PLAYER = TASK_WORD_B,             /* player offset, in the vent and alarm tasks */
    SPIN_SOUND = TASK_WORD_B, SPIN_SOUND_PERIOD = TASK_WORD_A, SPIN_SOUND_TIME = TASK_WORD_C,
    /* The colors of the UFO. */
    UFO_STAGE = TASK_WORD_G, UFO_STAGE_TIME = TASK_WORD_F,      /* of the end of the flight */
    UFO_BLINK_STEP = TASK_WORD_B, UFO_BLINK_TIME = TASK_WORD_A,
    UFO_BALL_COLOR = TASK_WORD_C,           /* first of the four colors of the ball */
    UFO_LIGHT = TASK_WORD_E,                /* the single color of the light */
    UFO_LIGHT_MODE = TASK_WORD_J,           /* ABILITY_MODE that its list belongs to */
    UFO_LIGHT_STEP = TASK_WORD_H, UFO_LIGHT_TIME = TASK_WORD_I,
    BUMPER_SIDE = TASK_WORD_B,
};

static RecompReturn HitMarkGrow(CpuState *cpu);

/* $84:876C: Task type $70, on a course with conveyor belts: the four colors from $41 step
 * through four palettes, 4 frames each, so that the belts seem to move. The callback plays
 * their sound. Never ends. */
static RecompReturn BeltColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x876c, AT(BeltSound));
    SetAbsY(cpu, 0x8778, BELT_SOUND_TIME, 0);
    StaAbs(cpu, 0x877e, BELT_CARRIES);
    for (;;) {
        GUEST_CALL(CopyPalette(cpu, 0x8781, FOUR_COLORS, BELT_COLORS_A, BELT_COLOR));
        SLEEP(0x878e, 3);
        GUEST_CALL(CopyPalette(cpu, 0x8795, FOUR_COLORS, BELT_COLORS_B, BELT_COLOR));
        SLEEP(0x87a2, 3);
        GUEST_CALL(CopyPalette(cpu, 0x87a9, FOUR_COLORS, BELT_COLORS_C, BELT_COLOR));
        SLEEP(0x87b6, 3);
        GUEST_CALL(CopyPalette(cpu, 0x87bd, FOUR_COLORS, BELT_COLORS_D, BELT_COLOR));
        SLEEP(0x87ca, 3);
        JmpAbs(cpu, 0x87d1);
    }
    }
}

/* $84:87D4: Update callback of BeltColors. While a belt carries the ball of the player on
 * turn, play the belt sound every 34 frames at half volume; when the ball leaves the belt,
 * or a tornado crosses it, stop the sound and restore the volume. */
static RecompReturn BeltSound(CpuState *cpu) {
    LdaAbs(cpu, 0x87d4, BELT_CARRIES);
    if (!Beq(cpu, 0x87d7)) {
        /* Is the ball on a belt still? */
        LdaAbs(cpu, 0x87d9, FLOOR_KIND);
        CmpImm(cpu, 0x87dc, BELT_FLOORS);
        if (!Bcc(cpu, 0x87df)) {
            CmpImm(cpu, 0x87e1, BELT_FLOORS_END);
            if (Bcs(cpu, 0x87e4)) goto off_the_belt;
            LdaAbs(cpu, 0x87e6, ACTIVE_EFFECT);
            CmpImm(cpu, 0x87e9, EFFECT_TORNADO);
            if (Beq(cpu, 0x87ec)) goto off_the_belt;
            LdaAbsX(cpu, 0x87ee, BELT_SOUND_TIME);
            if (!Bne(cpu, 0x87f1)) {
                /* Start the sound, more quietly than the others. */
                LdaImm(cpu, 0x87f3, HALF_VOLUME);
                GUEST_CALL(JslGuest(cpu, 0x87f6, AT(KdcHleVolumeSet)));
                GUEST_CALL(PlaySound(cpu, 0x87fa, SOUND_BELT));
                LdxDp(cpu, 0x8801, DP_TASK);
                SetAbsX(cpu, 0x8803, BELT_SOUND_TIME, 0x22);
            }
            DecAbsX(cpu, 0x8809, BELT_SOUND_TIME);
            Bra(cpu, 0x880c);
        } else {
        off_the_belt:
            LdaImm(cpu, 0x880e, FULL_VOLUME);
            GUEST_CALL(JslGuest(cpu, 0x8811, AT(KdcHleVolumeSet)));
            GUEST_CALL(PlaySound(cpu, 0x8815, SOUND_NONE));
            StzAbs(cpu, 0x881c, BELT_CARRIES);
            LdxDp(cpu, 0x881f, DP_TASK);
            StzAbsX(cpu, 0x8821, BELT_SOUND_TIME);
        }
    }
    return Rtl(cpu, 0x8824);
}

/* $84:8825: Task type $7B, for SOUND_PLAYER: 15 frames after a vent has caught the
 * ball play its rising sound; when the ball begins to fall clear PLAYER_VENT_EFFECT, play
 * the falling sound and end. */
static RecompReturn VentSound(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0x8825, 14);
    GUEST_CALL(PlaySound(cpu, 0x882c, SOUND_VENT_RISE));
    do {
        /* Wait until the ball no longer rises. */
        SLEEP(0x8833, 0);
        LdaAbsY(cpu, 0x883a, SOUND_PLAYER);
        Tax(cpu, 0x883d);
        LdaAbsX(cpu, 0x883e, PLAYER_VELOCITY_Z);
    } while (Bpl(cpu, 0x8841));
    StzAbsX(cpu, 0x8843, PLAYER_VENT_EFFECT);
    GUEST_CALL(PlaySound(cpu, 0x8846, SOUND_VENT_FALL));
    LdyDp(cpu, 0x884d, DP_TASK);
    return JmlBody(cpu, 0x884f, KdcHleTaskFree);
    }
}

/* $84:8853: Task type $7D, for SOUND_PLAYER: three alarm sounds, 48 frames apart, for
 * a player whose mark says that he has no energy left. */
static RecompReturn NoEnergyAlarm(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x8853, AT(NoEnergyAlarmTest));
    SetAbsY(cpu, 0x885f, TASK_LOOPS, 3);
    for (;;) {
        GUEST_CALL(PlaySound(cpu, 0x8865, SOUND_NO_ENERGY));
        SLEEP(0x886c, 47);
        DecTask(cpu, 0x8873, TASK_LOOPS);
        if (Beq(cpu, 0x8877)) break;
        JmpAbs(cpu, 0x8879);
    }
    LdyDp(cpu, 0x887c, DP_TASK);
    return JmlBody(cpu, 0x887e, KdcHleTaskFree);
    }
}

/* $84:8882: Update callback of NoEnergyAlarm: end the task as soon as the player's mark is
 * gone. */
static RecompReturn NoEnergyAlarmTest(CpuState *cpu) {
    LdxAbsY(cpu, 0x8882, SOUND_PLAYER);
    LdaAbsX(cpu, 0x8885, NO_ENERGY_MARK);
    if (!Bne(cpu, 0x8888)) {
        LdyDp(cpu, 0x888a, DP_TASK);
        return JmlBody(cpu, 0x888c, KdcHleTaskFree);
    }
    return Rtl(cpu, 0x8890);
}

/* $84:8891: Task type $7C, made at the launch: the sound of the ball's spin, by how far the
 * chosen point is from the middle of the ball. In a shot through the air it repeats until
 * the spin is used up; in a rolling shot it lasts 30 frames. It also sets the sound for the
 * ball's landing. */
static RecompReturn SpinSound(CpuState *cpu) {
    enum { OTHER_DISTANCE = 0xb0 };
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x8891, AT(SpinSoundTest));
    LdaAbs(cpu, 0x889d, SHOT_ROLLS);
    if (!Beq(cpu, 0x88a0)) {
        JmpAbs(cpu, 0x88a2);
    } else {
        /* Through the air. The larger of the two distances from the middle, 0-6, selects the
         * sound. */
        LdxAbs(cpu, 0x88a5, TURN_PLAYER);
        LdaAbsX(cpu, 0x88a8, PLAYER_SPIN_B);
        SubImm(cpu, 0x88ab, SPIN_MIDDLE);
        if (!Bpl(cpu, 0x88af)) {
            EorImm(cpu, 0x88b1, 0xffff);
            IncA(cpu, 0x88b4);
        }
        StaDp(cpu, 0x88b5, OTHER_DISTANCE);
        LdaAbsX(cpu, 0x88b7, PLAYER_SPIN_A);
        SubImm(cpu, 0x88ba, SPIN_MIDDLE);
        if (!Bpl(cpu, 0x88be)) {
            EorImm(cpu, 0x88c0, 0xffff);
            IncA(cpu, 0x88c3);
        }
        CmpDp(cpu, 0x88c4, OTHER_DISTANCE);
        if (!Bcs(cpu, 0x88c6)) LdaDp(cpu, 0x88c8, OTHER_DISTANCE);
        Tax(cpu, 0x88ca);
        /* The landing sounds different with spin. */
        LdaLongX(cpu, 0x88cb, SPIN_LANDING_SOUNDS);
        AndImm(cpu, 0x88cf, 0xff);
        StaAbs(cpu, 0x88d2, LANDING_SOUND_OVERRIDE);
        Txa(cpu, 0x88d5);
        if (!Beq(cpu, 0x88d6)) {
            /* Repeat it; the callback ends the task. Hold the sound back during a scene. */
            LdaLongX(cpu, 0x88d8, SPIN_SOUNDS);
            AndImm(cpu, 0x88dc, 0xff);
            StaAbsY(cpu, 0x88df, SPIN_SOUND);
            LdaLongX(cpu, 0x88e2, SPIN_SOUND_PERIODS);
            AndImm(cpu, 0x88e6, 0xff);
            StaAbsY(cpu, 0x88e9, SPIN_SOUND_PERIOD);
            for (;;) {
                LdaAbs(cpu, 0x88ec, SCENE_HOLD_C);
                if (!Bne(cpu, 0x88ef)) {
                    LdaAbsY(cpu, 0x88f1, SPIN_SOUND);
                    GUEST_CALL(JslGuest(cpu, 0x88f4, AT(KdcHleSoundEffectPlay)));
                }
                LdyDp(cpu, 0x88f8, DP_TASK);
                LdaAbsY(cpu, 0x88fa, SPIN_SOUND_PERIOD);
                JSL_AWAY(0x88fd, AT(TaskSleep));
                Bra(cpu, 0x8901);
            }
        }
        /* A shot without spin makes no such sound. */
        StzAbs(cpu, 0x8903, LANDING_SOUND_OVERRIDE);
        LdyDp(cpu, 0x8906, DP_TASK);
        return JmlBody(cpu, 0x8908, KdcHleTaskFree);
    }
    /* Along the ground. Only the sideways distance counts. */
    StzAbs(cpu, 0x8933, LANDING_SOUND_OVERRIDE);
    LdxAbs(cpu, 0x8936, TURN_PLAYER);
    LdaAbsX(cpu, 0x8939, PLAYER_SPIN_A);
    SubImm(cpu, 0x893c, SPIN_MIDDLE);
    if (!Bpl(cpu, 0x8940)) {
        EorImm(cpu, 0x8942, 0xffff);
        IncA(cpu, 0x8945);
    }
    if (!Beq(cpu, 0x8946)) {
        Tax(cpu, 0x8948);
        /* The draw callback repeats the sound. */
        LdaLongX(cpu, 0x8949, ROLL_SOUNDS);
        AndImm(cpu, 0x894d, 0xff);
        StaAbsY(cpu, 0x8950, SPIN_SOUND);
        LdaLongX(cpu, 0x8953, ROLL_SOUND_PERIODS);
        AndImm(cpu, 0x8957, 0xff);
        StaAbsY(cpu, 0x895a, SPIN_SOUND_PERIOD);
        SetAbsY(cpu, 0x895d, SPIN_SOUND_TIME, 1);
        SetTaskDraw(cpu, 0x8963, AT(SpinSoundRollRepeat));
        SetAbsY(cpu, 0x896f, TASK_LOOPS, 0x1e);
        for (;;) {
            /* For 30 frames, not counting those in a scene or a warp. */
            SLEEP(0x8975, 0);
            LdaAbs(cpu, 0x897c, SCENE_HOLD_C);
            OraAbs(cpu, 0x897f, WARPING);
            if (!Bne(cpu, 0x8982)) {
                LdxAbs(cpu, 0x8984, TURN_PLAYER);
                LdaAbsX(cpu, 0x8987, PLAYER_FELL_OUT);
                AndImm(cpu, 0x898a, 1);
                if (Bne(cpu, 0x898d)) break;
                LdaAbsX(cpu, 0x898f, PLAYER_STOPPED);
                if (Bne(cpu, 0x8992)) break;
                DecTask(cpu, 0x8994, TASK_LOOPS);
                if (Beq(cpu, 0x8998)) break;
                JmpAbs(cpu, 0x899a);
            }
        }
    }
    StzAbs(cpu, 0x899d, LANDING_SOUND_OVERRIDE);
    LdyDp(cpu, 0x89a0, DP_TASK);
    return JmlBody(cpu, 0x89a2, KdcHleTaskFree);
    }
}

/* $84:891A: Update callback of SpinSound: end the task when no spin is left, or when the
 * ball has left the course or stopped. */
static RecompReturn SpinSoundTest(CpuState *cpu) {
    LdxAbs(cpu, 0x891a, TURN_PLAYER);
    LdaAbsX(cpu, 0x891d, PLAYER_SPIN_X);
    OraAbsX(cpu, 0x8920, PLAYER_SPIN_Y);
    if (Beq(cpu, 0x8923)) {
        StzAbs(cpu, 0x8903, LANDING_SOUND_OVERRIDE);
        LdyDp(cpu, 0x8906, DP_TASK);
        return JmlBody(cpu, 0x8908, KdcHleTaskFree);
    }
    LdaAbsX(cpu, 0x8925, PLAYER_FELL_OUT);
    AndImm(cpu, 0x8928, 1);
    if (Bne(cpu, 0x892b)) {
        StzAbs(cpu, 0x8903, LANDING_SOUND_OVERRIDE);
        LdyDp(cpu, 0x8906, DP_TASK);
        return JmlBody(cpu, 0x8908, KdcHleTaskFree);
    }
    LdaAbsX(cpu, 0x892d, PLAYER_STOPPED);
    if (Bne(cpu, 0x8930)) {
        StzAbs(cpu, 0x8903, LANDING_SOUND_OVERRIDE);
        LdyDp(cpu, 0x8906, DP_TASK);
        return JmlBody(cpu, 0x8908, KdcHleTaskFree);
    }
    return Rtl(cpu, 0x8932);
}

/* $84:89B4: Draw callback of SpinSound for a rolling shot: play SPIN_SOUND every
 * SPIN_SOUND_PERIOD frames, silent while a scene has stopped the ball or it is in a warp. */
static RecompReturn SpinSoundRollRepeat(CpuState *cpu) {
    LdaAbs(cpu, 0x89b4, SCENE_HOLD_C);
    OraAbs(cpu, 0x89b7, WARPING);
    if (!Bne(cpu, 0x89ba)) {
        DecTask(cpu, 0x89bc, SPIN_SOUND_TIME);
        if (!Bne(cpu, 0x89c0)) {
            LdaAbsY(cpu, 0x89c2, SPIN_SOUND_PERIOD);
            StaAbsY(cpu, 0x89c5, SPIN_SOUND_TIME);
            LdaAbsY(cpu, 0x89c8, SPIN_SOUND);
            GUEST_CALL(JslGuest(cpu, 0x89cb, AT(KdcHleSoundEffectPlay)));
        }
    }
    return Rtl(cpu, 0x89cf);
}

/* $84:89D7: Task type $32: the colors of the player on turn while he is a UFO. He blinks
 * faster in three stages when the flight is nearly over. Ends, with the ball's own palette
 * restored, when the ability ends or the ball is out of play. */
static RecompReturn UfoColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x89d7, UFO_LIGHT_MODE, 0xffff);
    LdaImm(cpu, 0x89dd, UFO_LIGHT_COLOR);
    LdxImm(cpu, 0x89e0, BALL_COLOR);
    LdyAbs(cpu, 0x89e3, TURN);
    if (!Beq(cpu, 0x89e6)) {
        LdaImm(cpu, 0x89e8, UFO_LIGHT_COLOR_PLAYER_2);
        LdxImm(cpu, 0x89eb, BALL_2_COLOR);
    }
    LdyDp(cpu, 0x89ee, DP_TASK);
    StaAbsY(cpu, 0x89f0, UFO_LIGHT);
    Txa(cpu, 0x89f3);
    StaAbsY(cpu, 0x89f4, UFO_BALL_COLOR);
    Tay(cpu, 0x89f7);
    /* The UFO's own colors in place of the ball's. */
    LdxAbs(cpu, 0x89f8, TURN_PLAYER);
    LdaLongX(cpu, 0x89fb, UFO_START_COLORS);
    Tax(cpu, 0x89ff);
    LdaImm(cpu, 0x8a00, FOUR_COLORS);
    GUEST_CALL(JslGuest(cpu, 0x8a03, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0x8a07, DP_TASK);
    SetTaskDraw(cpu, 0x8a09, AT(UfoLightColor));
    do {
        /* Go on only while he is a UFO. */
        SetTaskReturnBehindJump(cpu, 0x8a15, UfoColors);
        JmpLong(cpu, 0x8a21, BANK_OF(UfoColors));
        goto test_still_ufo;
    case 0x8a25:
        SLEEP(0x8a25, 0);
        LdaAbs(cpu, 0x8a2c, ABILITY_MODE);
        if (Bne(cpu, 0x8a2f)) goto wait_for_the_end;
        /* Out of time soon? */
        LdaAbs(cpu, 0x8a31, ABILITY_COUNT);
        CmpImm(cpu, 0x8a34, UFO_NEARLY_OVER);
    } while (Bcs(cpu, 0x8a37));
    /* Yes. Three stages, the last one the shortest. */
    SetAbsY(cpu, 0x8a39, UFO_STAGE, 2);
    SetTaskUpdate(cpu, 0x8a3f, AT(UfoBlink));
    for (;;) {
        LdxAbsY(cpu, 0x8a4b, UFO_STAGE);
        LdaLongX(cpu, 0x8a4e, UFO_STAGE_FRAMES);
        AndImm(cpu, 0x8a52, 0xff);
        StaAbsY(cpu, 0x8a55, UFO_STAGE_TIME);
        SetAbsY(cpu, 0x8a58, UFO_BLINK_TIME, 1);
        DecA(cpu, 0x8a5e);
        StaAbsY(cpu, 0x8a5f, UFO_BLINK_STEP);
        for (;;) {
            SetTaskReturnBehindJump(cpu, 0x8a62, UfoColors);
            JmpLong(cpu, 0x8a6e, BANK_OF(UfoColors));
            goto test_still_ufo;
        case 0x8a72:
            SLEEP(0x8a72, 0);
            LdaAbs(cpu, 0x8a79, SCENE_HOLD_A);
            if (!Bne(cpu, 0x8a7c)) {
                DecTask(cpu, 0x8a7e, UFO_STAGE_TIME);
                if (!Bne(cpu, 0x8a82)) break;
            }
        }
        /* Once the UFO has touched something, the last stage lasts until the end. */
        LdaAbs(cpu, 0x8a84, ABILITY_MODE);
        if (!Bne(cpu, 0x8a87)) {
            DecAbsX(cpu, 0x8a89, UFO_STAGE);
            if (!Bpl(cpu, 0x8a8c)) break;
        }
    }
    /* The last colors, until the ability is over. */
    SetAbsY(cpu, 0x8a8e, TASK_CALLBACK_PC, 0);
    LdxAbs(cpu, 0x8a94, TURN_PLAYER);
    LdaLongX(cpu, 0x8a97, UFO_END_COLORS);
    Tax(cpu, 0x8a9b);
    LdaAbsY(cpu, 0x8a9c, UFO_BALL_COLOR);
    Tay(cpu, 0x8a9f);
    LdaImm(cpu, 0x8aa0, FOUR_COLORS);
    GUEST_CALL(JslGuest(cpu, 0x8aa3, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0x8aa7, DP_TASK);
    for (;;) {
    wait_for_the_end:
        SetTaskReturnBehindJump(cpu, 0x8aa9, UfoColors);
        JmpLong(cpu, 0x8ab5, BANK_OF(UfoColors));
        break;
    case 0x8ab9:
        SLEEP(0x8ab9, 0);
        Bra(cpu, 0x8ac0);
    }
test_still_ufo:
    /* The test. The player is still a UFO and in play: go back to the address in the task. */
    LdxAbs(cpu, 0x8ac2, TURN_PLAYER);
    LdaAbsX(cpu, 0x8ac5, PLAYER_EFFECT);
    CmpImm(cpu, 0x8ac8, EFFECT_UFO);
    if (!Bne(cpu, 0x8acb)) {
        LdaAbsX(cpu, 0x8acd, PLAYER_MISSES);
        if (!Bne(cpu, 0x8ad0)) {
            LdaAbsY(cpu, 0x8ad2, TASK_RETURN_PC);
            StaDp(cpu, 0x8ad5, DP_TASK_ENTRY);
            LdaAbsY(cpu, 0x8ad7, TASK_RETURN_BANK);
            StaDp(cpu, 0x8ada, DP_TASK_ENTRY_BANK);
            return JmlAway(cpu, 0x8adc, TASK_ENTRY);
        }
    }
    /* It is over: the ball's own palette. */
    LdaAbs(cpu, 0x8adf, TURN);
    AddImm(cpu, 0x8ae2, PALETTE_BALL);
    JSL_AWAY(0x8ae6, AT(PaletteLoad));
    LdyDp(cpu, 0x8aea, DP_TASK);
    return JmlBody(cpu, 0x8aec, KdcHleTaskFree);
    }
}

/* $84:8AFB: Update callback of UfoColors near the end of the flight: step the four colors of
 * the ball through the palettes of UFO_STAGE. X = task. */
static RecompReturn UfoBlink(CpuState *cpu) {
    enum { STEPS_OF_STAGE = 0xb6 };
    LdaAbs(cpu, 0x8afb, SCENE_HOLD_A);
    if (!Bne(cpu, 0x8afe)) {
        Txy(cpu, 0x8b00);
        DecAbsX(cpu, 0x8b01, UFO_BLINK_TIME);
        if (!Bne(cpu, 0x8b04)) {
            /* Frames and number of steps of this stage. */
            LdxAbsY(cpu, 0x8b06, UFO_STAGE);
            LdaLongX(cpu, 0x8b09, UFO_BLINK_FRAMES);
            AndImm(cpu, 0x8b0d, 0xff);
            StaAbsY(cpu, 0x8b10, UFO_BLINK_TIME);
            LdaLongX(cpu, 0x8b13, UFO_BLINK_STEPS);
            AndImm(cpu, 0x8b17, 0xff);
            StaDp(cpu, 0x8b1a, STEPS_OF_STAGE);
            Txa(cpu, 0x8b1c);
            AslA(cpu, 0x8b1d);
            AslA(cpu, 0x8b1e);
            AddAbs(cpu, 0x8b1f, TURN_PLAYER);
            Tax(cpu, 0x8b23);
            LdaAbsY(cpu, 0x8b24, UFO_BLINK_STEP);
            IncA(cpu, 0x8b27);
            CmpDp(cpu, 0x8b28, STEPS_OF_STAGE);
            if (!Bcc(cpu, 0x8b2a)) LdaImm(cpu, 0x8b2c, 0);
            StaAbsY(cpu, 0x8b2f, UFO_BLINK_STEP);
            /* Eight bytes for each step, after the first palette of the stage and player. */
            AslA(cpu, 0x8b32);
            AslA(cpu, 0x8b33);
            AslA(cpu, 0x8b34);
            AddLongX(cpu, 0x8b35, UFO_BLINK_COLORS);
            Tax(cpu, 0x8b3a);
            LdaAbsY(cpu, 0x8b3b, UFO_BALL_COLOR);
            Tay(cpu, 0x8b3e);
            LdaImm(cpu, 0x8b3f, FOUR_COLORS);
            GUEST_CALL(JslGuest(cpu, 0x8b42, AT(KdcHlePaletteCopy)));
        }
    }
    return Rtl(cpu, 0x8b46);
}

/* $84:8B59: Draw callback of UfoColors: one color cycles through three shades by the mode of
 * the UFO, faster in mode 1; in mode 2 it runs once through a list of seven. Y = task. */
static RecompReturn UfoLightColor(CpuState *cpu) {
    LdaAbs(cpu, 0x8b59, SCENE_HOLD_A);
    if (!Bne(cpu, 0x8b5c)) {
        Tyx(cpu, 0x8b5e);
        LdaAbs(cpu, 0x8b5f, ABILITY_MODE);
        CmpAbsX(cpu, 0x8b62, UFO_LIGHT_MODE);
        if (!Beq(cpu, 0x8b65)) {
            /* The mode has changed: start its list from the beginning. */
            StaAbsY(cpu, 0x8b67, UFO_LIGHT_MODE);
            Pha(cpu, 0x8b6a);
            SetAbsY(cpu, 0x8b6b, UFO_LIGHT_TIME, 1);
            DecA(cpu, 0x8b71);
            StaAbsY(cpu, 0x8b72, UFO_LIGHT_STEP);
            Pla(cpu, 0x8b75);
        }
        CmpImm(cpu, 0x8b76, UFO_MODE_FLASH);
        if (Beq(cpu, 0x8b79)) goto flash_once;
        DecAbsX(cpu, 0x8b7b, UFO_LIGHT_TIME);
        if (Bne(cpu, 0x8b7e)) return Rtl(cpu, 0x8bad);
        /* Modes 0 and 1: three shades in a circle. */
        LdxAbs(cpu, 0x8b80, ABILITY_MODE);
        LdaLongX(cpu, 0x8b83, UFO_LIGHT_FRAMES);
        AndImm(cpu, 0x8b87, 0xff);
        StaAbsY(cpu, 0x8b8a, UFO_LIGHT_TIME);
        LdaAbsY(cpu, 0x8b8d, UFO_LIGHT_STEP);
        IncA(cpu, 0x8b90);
        CmpImm(cpu, 0x8b91, 3);
        if (!Bcc(cpu, 0x8b94)) LdaImm(cpu, 0x8b96, 0);
        StaAbsY(cpu, 0x8b99, UFO_LIGHT_STEP);
        LdaWordTable(cpu, 0x8b9c, UFO_LIGHT_SHADES);
        LdyAbs(cpu, 0x8ba2, TURN);
        if (!Beq(cpu, 0x8ba5)) {
            LdaLongX(cpu, 0x8ba7, UFO_LIGHT_SHADES_PLAYER_2);
            Bra(cpu, 0x8bab);
        }
    } else {
        return Rtl(cpu, 0x8bad);
    flash_once:
        /* Mode 2: seven shades once, each for a time of its own; zero ends the list. */
        LdaAbsY(cpu, 0x8bae, UFO_LIGHT_TIME);
        if (Bmi(cpu, 0x8bb1)) return Rtl(cpu, 0x8be9);
        DecAbsX(cpu, 0x8bb3, UFO_LIGHT_TIME);
        if (Bne(cpu, 0x8bb6)) return Rtl(cpu, 0x8be9);
        LdaAbsY(cpu, 0x8bb8, UFO_LIGHT_STEP);
        IncAbsX(cpu, 0x8bbb, UFO_LIGHT_STEP);
        Tax(cpu, 0x8bbe);
        LdaLongX(cpu, 0x8bbf, UFO_FLASH_FRAMES);
        AndImm(cpu, 0x8bc3, 0xff);
        if (Beq(cpu, 0x8bc6)) return Rtl(cpu, 0x8be9);
        StaAbsY(cpu, 0x8bc8, UFO_LIGHT_TIME);
        Txa(cpu, 0x8bcb);
        LdaWordTable(cpu, 0x8bcc, UFO_FLASH_SHADES);
        LdyAbs(cpu, 0x8bd2, TURN);
        if (!Beq(cpu, 0x8bd5)) LdaLongX(cpu, 0x8bd7, UFO_FLASH_SHADES_PLAYER_2);
    }
    /* Store the shade in the light's color. */
    LdyDp(cpu, 0x8bdb, DP_TASK);
    LdxAbsY(cpu, 0x8bdd, UFO_LIGHT);
    StaAbsX(cpu, 0x8be0, PALETTE_COLORS);
    LdaImm(cpu, 0x8be3, SECOND_HALF);
    TsbAbs(cpu, 0x8be6, PALETTES_CHANGED);
    return Rtl(cpu, 0x8be9);
}

/* $84:8E95: Task type $47, with BUMPER_SIDE 0-5: move the mark to that side and
 * jump to its picture. An invalid side stops the machine. */
static RecompReturn BumperHitMark(CpuState *cpu) {
    LdaAbsY(cpu, 0x8e95, BUMPER_SIDE);
    LdaWordTable(cpu, 0x8e98, BUMPER_SIDE_X);
    AddAbsY(cpu, 0x8e9e, TASK_SCREEN_X);
    StaAbsY(cpu, 0x8ea2, TASK_SCREEN_X);
    LdaLongX(cpu, 0x8ea5, BUMPER_SIDE_Y);
    AddAbsY(cpu, 0x8ea9, TASK_SCREEN_Y);
    StaAbsY(cpu, 0x8ead, TASK_SCREEN_Y);
    /* One picture list for each side. */
    LdaAbsY(cpu, 0x8eb0, BUMPER_SIDE);
    CmpImm(cpu, 0x8eb3, BUMPER_SIDES);
    while (Bcs(cpu, 0x8eb6)) {}
    AslA(cpu, 0x8eb8);
    Tax(cpu, 0x8eb9);
    return JmpTableAway(cpu, 0x8eba, BUMPER_MARKS);
}

/* $84:8EC9: The mark of BumperHitMark in its second set of pictures. */
static RecompReturn BumperHitSecond(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8ec9, TASK_LAYOUTS, HIT_MARKS);
    SetAbsY(cpu, 0x8ecf, TASK_ANIMATION, 4);
    SLEEP(0x8ed5, 0);
    Bra(cpu, 0x8edc);
    return HitMarkGrow(cpu);
    }
}

/* $84:8EDE: The mark of BumperHitMark in its first set of pictures, the one that a fence
 * uses too. */
static RecompReturn BumperHitFirst(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8ede, TASK_LAYOUTS, HIT_MARKS);
    SetAbsY(cpu, 0x8ee4, TASK_ANIMATION, 0);
    SLEEP(0x8eea, 0);
    Bra(cpu, 0x8ef1);
    return HitMarkGrow(cpu);
    }
}

/* $84:8EF3: The mark of BumperHitMark from another list of pictures. */
static RecompReturn BumperHitOtherList(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8ef3, TASK_LAYOUTS, HIT_MARKS_OTHER);
    SetAbsY(cpu, 0x8ef9, TASK_ANIMATION, 0);
    SLEEP(0x8eff, 0);
    Bra(cpu, 0x8f06);
    return HitMarkGrow(cpu);
    }
}

/* $84:8F08: The mark of BumperHitMark in its fifth set of pictures. */
static RecompReturn BumperHitFifth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8f08, TASK_LAYOUTS, HIT_MARKS);
    SetAbsY(cpu, 0x8f0e, TASK_ANIMATION, 0x10);
    SLEEP(0x8f14, 0);
    Bra(cpu, 0x8f1b);
    return HitMarkGrow(cpu);
    }
}

/* $84:8F35: Task type $46: the mark where a ball has hit the fence at the edge of the
 * course. */
static RecompReturn FenceHitMark(CpuState *cpu) {
    SetAbsY(cpu, 0x8f35, TASK_LAYOUTS, HIT_MARKS);
    return HitMarkGrow(cpu);
}

/* $84:8F3B: The rest of all hit marks: three pictures up, three down, then end the task. */
static RecompReturn HitMarkGrow(CpuState *cpu) {
    GUEST_RESUMABLE {
    IncTask(cpu, 0x8f3b, TASK_ANIMATION);
    SLEEP(0x8f3f, 0);
    IncTask(cpu, 0x8f46, TASK_ANIMATION);
    SLEEP(0x8f4a, 0);
    IncTask(cpu, 0x8f51, TASK_ANIMATION);
    SLEEP(0x8f55, 4);
    DecTask(cpu, 0x8f5c, TASK_ANIMATION);
    SLEEP(0x8f60, 2);
    DecTask(cpu, 0x8f67, TASK_ANIMATION);
    SLEEP(0x8f6b, 1);
    DecTask(cpu, 0x8f72, TASK_ANIMATION);
    SLEEP(0x8f76, 0);
    LdyDp(cpu, 0x8f7d, DP_TASK);
    return JmlBody(cpu, 0x8f7f, KdcHleTaskFree);
    }
}

const KdcRoutine kdc_ball_effects_routines[] = {
    { 0x84876c, 0, 0, BeltColors, RESUMES(0x8795, 0x87a9, 0x87bd, 0x87d1) },
    { 0x8487d4, 3, 0, BeltSound, NULL },
    { 0x848825, 3, 0, VentSound, RESUMES(0x882c, 0x883a) },
    { 0x848853, 3, 0, NoEnergyAlarm, RESUMES(0x8873) },
    { 0x848882, 3, 0, NoEnergyAlarmTest, NULL },
    { 0x848891, 3, 0, SpinSound, RESUMES(0x8901, 0x897c) },
    { 0x84891a, 3, 0, SpinSoundTest, NULL },
    { 0x8489b4, 3, 0, SpinSoundRollRepeat, NULL },
    { 0x8489d7, 3, 0, UfoColors, RESUMES(0x8a25, 0x8a2c, 0x8a72, 0x8a79, 0x8ab9, 0x8ac0, 0x8aea) },
    { 0x848afb, 3, 0, UfoBlink, NULL },
    { 0x848b59, 3, 0, UfoLightColor, NULL },
    { 0x848e95, 0, 0, BumperHitMark, NULL },
    { 0x848ec9, 3, 0, BumperHitSecond, RESUMES(0x8edc) },
    { 0x848ede, 3, 0, BumperHitFirst, RESUMES(0x8ef1) },
    { 0x848ef3, 3, 0, BumperHitOtherList, RESUMES(0x8f06) },
    { 0x848f08, 3, 0, BumperHitFifth, RESUMES(0x8f1b) },
    { 0x848f35, 3, 0, FenceHitMark, NULL },
    { 0x848f3b, 3, 0, HitMarkGrow, RESUMES(0x8f46, 0x8f51, 0x8f5c, 0x8f67, 0x8f72, 0x8f7d) },
};
const unsigned kdc_ball_effects_routine_count =
    sizeof(kdc_ball_effects_routines) / sizeof(kdc_ball_effects_routines[0]);
