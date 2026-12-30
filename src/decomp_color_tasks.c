/* Tasks that only animate colors, $84:8060-$84:8768 and $84:8BF4-$84:8E94.
 *
 * Water, belts, warps, boosters, vents, switches and the cup glow because a task writes
 * other colors into the palette, never because their tiles change. Each task keeps its step
 * and direction in its own work words, sleeps a few frames between two steps, and marks the
 * half of the palette that it has changed. Most live as long as the course is shown. The
 * title, the map screen and the screens for the two-player match and the medals have such
 * tasks too.
 *
 * The colors are in bank $98. CopyPalette takes a byte count, the source and the first
 * color; a step of a task is one copy, or for a single color one store into the palette in
 * memory.
 *
 * docs/color-tasks.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, PALETTES_CHANGED = 0xa0,
    COLOR_0B = 0x0416, COLOR_0F = 0x041e, COLOR_3B = 0x0476,
    COLOR_6A = 0x04d4, COLOR_71 = 0x04e2, COLOR_7F = 0x04fe,
    LAST_MATCH_WINNER = 0xd7fc,
    INTRO_COLOR_LISTS = 0x84809f, FLOOR_GLOW_STEPS = 0x84828b, WATER_RIPPLE_FRAMES = 0x848576,
    WATER_RIPPLE_STEPS = 0x84857e, LEADER_COLORS = 0x848dc5, LEADER_COLOR_A = 0x848dcb,
    LEADER_COLOR_B = 0x848dcd, MEDAL_COLOR_ORDER = 0x848e1e, TITLE_GLEAM = 0x98cc3e,
    VENT_SHADES = 0x98cd94, COLOR_7F_SHADES = 0x98d3e6, COLOR_71_SHADES = 0x98d4c8,
    COURSE_SELECT_GLOW = 0x98d6d0, MEDAL_SHADES = 0x98f840, MEDAL_SHADES_COLOR_0F = 0x98f842,
    MAP_SELECT_SHADES = 0x98f94a, MAP_SELECT_SHADES_COLOR_1F = 0x98f94c,

    /* Values. */
    FIRST_HALF = 1, FOUR_COLORS = 8, FIVE_COLORS = 0xa, SEVEN_COLORS = 0xe, BALL_FLASHES = 0xf,
    BALL_FLASH_PLAYER_2 = 0x14, WATER_COLOR = 0x41, SKY_SWITCH_COLOR = 0x48,
    SPINNER_SWITCH_COLOR = 0x4c, WATER_SWITCH_COLOR = 0x5c, FLOOR_GLOW_COLOR = 0x6b,
    BALL_COLOR = 0x82, BALL_2_COLOR = 0x92, CUP_COLOR = 0xfa, STEP_TWO_COLORS = 0x400,
    STEP_FIVE_COLORS = 0xa00, WHITE = 0x7fff, ICE_0 = 0xc22e, ICE_1 = 0xc23c, ICE_2 = 0xc24a,
    ICE_3 = 0xc258, ICE_4 = 0xc266, ICE_5 = 0xc274, ICE_6 = 0xc282, TITLE_COLORS_A = 0xcc66,
    TITLE_COLORS_B = 0xccc6, CUP_COLORS_LESSON = 0xcd26, CUP_COLORS = 0xcd4e,
    SKY_SWITCH_NIGHT = 0xd532, SKY_SWITCH_DAY = 0xd542, SKY_SWITCH_DEAD = 0xd552,
    SPINNERS_ON_COLORS = 0xd55a, SPINNERS_OFF_COLORS = 0xd56a, WATER_OFF_COLORS = 0xd57a,
    WATER_ON_COLORS = 0xd58a, COURSE_BLINK_A = 0xd59a, COURSE_BLINK_B = 0xd65a,
    COURSE_BLINK_A_EXTRA = 0xd720, COURSE_BLINK_B_EXTRA = 0xd748,   /* for the extra courses */
    BALL_FLASH_COLORS = 0xee00,
    BALL_FLASH_IN_WATER = 0x28,             /* bytes from there to the colors in water */
    PALETTE_BALL = 3, PALETTE_BALL_2 = 4, SPRITE_EXTRA_SIGN = 0x82f3,
    LESSON_WATER_DAY = 0xea50, LESSON_WATER_NIGHT = 0xea7a,
};

/* Work words. "Time" is in frames left. */
enum {
    COLOR_STEP = TASK_WORD_B,               /* in all tasks with one list of steps */
    /* The glow on every hole: shade and direction of colors $7F and $71. */
    GLOW_7F_SHADE = TASK_WORD_B, GLOW_7F_DIRECTION = TASK_WORD_A,
    GLOW_71_SHADE = TASK_WORD_D, GLOW_71_DIRECTION = TASK_WORD_H, GLOW_71_TIME = TASK_WORD_I,
    VENT_DIRECTION = TASK_WORD_B, VENT_SHADE = TASK_WORD_A,
    FLOOR_GLOW_FRAMES = TASK_WORD_A,        /* between two steps, less one */
    WATER_STEP_TIME = TASK_WORD_A,
    WATER_DAY_COLORS = TASK_WORD_C, WATER_NIGHT_COLORS = TASK_WORD_D,
    WATER_SHOWS_NIGHT = TASK_WORD_H,        /* IS_NIGHT that the colors belong to */
    /* The switches. */
    SWITCH_NEXT = TASK_WORD_B,              /* which of the two palettes is next */
    SWITCH_TIME = TASK_WORD_A,
    SWITCH_PALETTES = TASK_WORD_C, SWITCH_FIRST_COLOR = TASK_WORD_D,
    /* The flash of the ball. */
    FLASH_PLAYER = TASK_WORD_B,
    FLASH_NEXT = TASK_WORD_A,               /* which of the two palettes */
    FLASH_FIRST_COLOR = TASK_WORD_C, FLASH_PALETTES = TASK_WORD_D,
    /* The title. */
    FLICKER_NEXT = TASK_WORD_H, FLICKER_TIME = TASK_WORD_D,
    /* The course select. The colors are offsets in the palette. */
    LEADER_FIRST_COLOR = TASK_WORD_A,
    LEADER_SECOND_COLOR = TASK_WORD_C,      /* or negative */
    LEADER_BLINK_TIME = TASK_WORD_B, LEADER_BLINK_ON = TASK_WORD_D,
    SELECT_GLOW_TIME = TASK_WORD_H, SELECT_GLOW_STEP = TASK_WORD_I,
};

static RecompReturn CupGlowStep(CpuState *cpu);
static RecompReturn FloorGlowRun(CpuState *cpu);
static RecompReturn WaterColorsCopy(CpuState *cpu);
static RecompReturn WaterRippleDone(CpuState *cpu);
static RecompReturn BallFlashEnd(CpuState *cpu);
static RecompReturn TitleGleamStep(CpuState *cpu);
static RecompReturn CourseSelectColorsDone(CpuState *cpu);
static RecompReturn MapSelectGlowStep(CpuState *cpu);

/* $84:8060: Task type $02: brighten the opening screen of $83:B4BC in five steps of 4
 * frames, hold it for 90 frames, then tell the screen by SCREEN_TIMER that its time is
 * over. */
static RecompReturn IntroScreenColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Each step has two lists of colors for one palette and the next. */
    SetAbsY(cpu, 0x8060, COLOR_STEP, 0);
    SetAbsY(cpu, 0x8066, TASK_LOOPS, 5);
    for (;;) {
        LdaAbsY(cpu, 0x806c, COLOR_STEP);
        LdaWordTable(cpu, 0x806f, INTRO_COLOR_LISTS);
        GUEST_CALL(JslBody(cpu, 0x8075, CopyCoursePalette));
        LdxDp(cpu, 0x8079, DP_TASK);
        IncAbsX(cpu, 0x807b, COLOR_STEP);
        Txy(cpu, 0x807e);
        SLEEP(0x807f, 3);
        DecTask(cpu, 0x8086, TASK_LOOPS);
        if (Beq(cpu, 0x808a)) break;
        JmpAbs(cpu, 0x808c);
    }
    /* The finished picture stands for a second and a half. */
    SLEEP(0x808f, 89);
    IncAbs(cpu, 0x8096, SCREEN_TIMER);
    LdyDp(cpu, 0x8099, DP_TASK);
    return JmlBody(cpu, 0x809b, KdcHleTaskFree);
    }
}

/* $84:80EF: Task type $6E: cycle the five colors of the cup from $FA through four steps. In
 * a lesson that is about to end it uses other colors, at half the speed. Never ends by
 * itself. */
static RecompReturn CupGlow(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxDp(cpu, 0x80ef, DP_TASK);
    StzAbsX(cpu, 0x80f1, COLOR_STEP);
    for (;;) {
        /* A lesson that has reached its end shows its own colors. */
        LdaAbs(cpu, 0x80f4, CUP_OPEN);
        if (Beq(cpu, 0x80f7)) break;
        GUEST_CALL(JsrBody(cpu, 0x80f9, CupGlowStep));
        LdaAbsY(cpu, 0x80fc, COLOR_STEP);
        IncA(cpu, 0x80ff);
        AndImm(cpu, 0x8100, 3);
        StaAbsY(cpu, 0x8103, COLOR_STEP);
        LdaImm(cpu, 0x8106, CUP_COLORS_LESSON);
        AddLong(cpu, 0x8109, RDMPYL);
        Tax(cpu, 0x810e);
        LdyImm(cpu, 0x810f, CUP_COLOR);
        LdaImm(cpu, 0x8112, FIVE_COLORS);
        GUEST_CALL(JslGuest(cpu, 0x8115, AT(KdcHlePaletteCopy)));
        LdyDp(cpu, 0x8119, DP_TASK);
        SLEEP(0x811b, 7);
        Bra(cpu, 0x8122);
    }
    for (;;) {
        /* The ordinary colors. The kind of the last foe is loaded and never used. */
        GUEST_CALL(JsrBody(cpu, 0x8124, CupGlowStep));
        LdaAbsY(cpu, 0x8127, COLOR_STEP);
        IncA(cpu, 0x812a);
        AndImm(cpu, 0x812b, 3);
        StaAbsY(cpu, 0x812e, COLOR_STEP);
        LdxAbs(cpu, 0x8131, LAST_FOE_KIND);
        LdaImm(cpu, 0x8134, CUP_COLORS);
        AddLong(cpu, 0x8137, RDMPYL);
        Tax(cpu, 0x813c);
        LdyImm(cpu, 0x813d, CUP_COLOR);
        LdaImm(cpu, 0x8140, FIVE_COLORS);
        GUEST_CALL(JslGuest(cpu, 0x8143, AT(KdcHlePaletteCopy)));
        LdyDp(cpu, 0x8147, DP_TASK);
        SLEEP(0x8149, 3);
        Bra(cpu, 0x8150);
    }
    }
}

/* $84:8152: Write the task's step times the ten bytes of one step to the multiplier. Y =
 * task. */
static RecompReturn CupGlowStep(CpuState *cpu) {
    LdyDp(cpu, 0x8152, DP_TASK);
    LdaAbsY(cpu, 0x8154, COLOR_STEP);
    Xba(cpu, 0x8157);
    OraImm(cpu, 0x8158, 0xa);
    StaLong(cpu, 0x815b, WRMPYA);
    return Rts(cpu, 0x815f);
}

/* $84:8160: Task type $6F, on every hole: move color $7F up and down through 15 shades, 3
 * frames each. The update callback does the same for color $71. Which parts of the picture
 * use the two colors was not traced. */
static RecompReturn CourseGlow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8160, GLOW_7F_SHADE, 0);
    StaAbsY(cpu, 0x8166, GLOW_71_SHADE);
    IncA(cpu, 0x8169);
    StaAbsY(cpu, 0x816a, GLOW_7F_DIRECTION);
    StaAbsY(cpu, 0x816d, GLOW_71_DIRECTION);
    StaAbsY(cpu, 0x8170, GLOW_71_TIME);
    SetTaskUpdate(cpu, 0x8173, AT(CourseGlowSecondColor));
    for (;;) {
        Tyx(cpu, 0x817f);
        LdyImm(cpu, 0x8180, 1);
        LdaAbsX(cpu, 0x8183, GLOW_7F_SHADE);
        AddAbsX(cpu, 0x8186, GLOW_7F_DIRECTION);
        if (!Beq(cpu, 0x818a)) {
            LdyImm(cpu, 0x818c, 0xffff);
            CmpImm(cpu, 0x818f, 0xf);
            if (Bcc(cpu, 0x8192)) goto store_shade;
        }
        /* At either end of the scale the direction turns. */
        Pha(cpu, 0x8194);
        Tya(cpu, 0x8195);
        StaAbsX(cpu, 0x8196, GLOW_7F_DIRECTION);
        Pla(cpu, 0x8199);
    store_shade:
        StaAbsX(cpu, 0x819a, GLOW_7F_SHADE);
        LdaWordTable(cpu, 0x819d, COLOR_7F_SHADES);
        StaAbs(cpu, 0x81a3, COLOR_7F);
        LdaImm(cpu, 0x81a6, FIRST_HALF);
        TsbAbs(cpu, 0x81a9, PALETTES_CHANGED);
        LdyDp(cpu, 0x81ac, DP_TASK);
        SLEEP(0x81ae, 2);
        Bra(cpu, 0x81b5);
    }
    }
}

/* $84:81B7: Update callback of CourseGlow: every 6 frames move color $71 one shade up or
 * down of three. */
static RecompReturn CourseGlowSecondColor(CpuState *cpu) {
    DecTask(cpu, 0x81b7, GLOW_71_TIME);
    if (!Bne(cpu, 0x81bb)) {
        SetAbsY(cpu, 0x81bd, GLOW_71_TIME, 6);
        LdyImm(cpu, 0x81c3, 1);
        LdaAbsX(cpu, 0x81c6, GLOW_71_SHADE);
        AddAbsX(cpu, 0x81c9, GLOW_71_DIRECTION);
        if (!Beq(cpu, 0x81cd)) {
            LdyImm(cpu, 0x81cf, 0xffff);
            CmpImm(cpu, 0x81d2, 3);
            if (Bcc(cpu, 0x81d5)) goto store_shade;
        }
        /* Turn at either end. */
        Pha(cpu, 0x81d7);
        Tya(cpu, 0x81d8);
        StaAbsX(cpu, 0x81d9, GLOW_71_DIRECTION);
        Pla(cpu, 0x81dc);
    store_shade:
        StaAbsX(cpu, 0x81dd, GLOW_71_SHADE);
        LdaWordTable(cpu, 0x81e0, COLOR_71_SHADES);
        StaAbs(cpu, 0x81e6, COLOR_71);
        LdaImm(cpu, 0x81e9, FIRST_HALF);
        TsbAbs(cpu, 0x81ec, PALETTES_CHANGED);
    }
    return Rtl(cpu, 0x81ef);
}

/* $84:81F0: Task type $79, on every hole: color $6A brightens in eight steps while a ball is
 * in an air vent and flickers at the top, then fades when it has left. */
static RecompReturn VentGlow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x81f0, VENT_DIRECTION, 0xffff);
    StaAbsY(cpu, 0x81f6, VENT_SHADE);
    SetTaskUpdate(cpu, 0x81f9, AT(VentGlowDirection));
    for (;;) {
        SLEEP(0x8205, 1);
        LdaAbsY(cpu, 0x820c, VENT_DIRECTION);
        if (!Bmi(cpu, 0x820f)) {
            /* Up. At the top it alternates between the last two shades. */
            LdaAbsY(cpu, 0x8211, VENT_SHADE);
            IncA(cpu, 0x8214);
            CmpImm(cpu, 0x8215, 8);
            if (!Bcc(cpu, 0x8218)) {
                DecA(cpu, 0x821a);
                DecA(cpu, 0x821b);
                Bra(cpu, 0x821c);
            }
        } else {
            /* Down, and nothing to do at the bottom. */
            LdaAbsY(cpu, 0x821e, VENT_SHADE);
            DecA(cpu, 0x8221);
            if (!Bpl(cpu, 0x8222)) {
                SetAbsY(cpu, 0x8224, VENT_SHADE, 0xffff);
                Bra(cpu, 0x822a);
                continue;
            }
        }
        StaAbsY(cpu, 0x822c, VENT_SHADE);
        LdaWordTable(cpu, 0x822f, VENT_SHADES);
        StaAbs(cpu, 0x8235, COLOR_6A);
        LdaImm(cpu, 0x8238, FIRST_HALF);
        TsbAbs(cpu, 0x823b, PALETTES_CHANGED);
        Bra(cpu, 0x823e);
    }
    }
}

/* $84:8240: Update callback of VentGlow: VENT_DIRECTION = 1 if a player's ball is in a
 * vent, else -1. */
static RecompReturn VentGlowDirection(CpuState *cpu) {
    LdxImm(cpu, 0x8240, 0xffff);
    LdaAbs(cpu, 0x8243, PLAYER_IN_VENT);
    OraAbs(cpu, 0x8246, PLAYER_2_IN_VENT);
    if (!Beq(cpu, 0x8249)) LdxImm(cpu, 0x824b, 1);
    Txa(cpu, 0x824e);
    StaAbsY(cpu, 0x824f, VENT_DIRECTION);
    return Rtl(cpu, 0x8252);
}

/* $84:8253: Task type $73: the cycle of colors $6B-$6F with 4 frames for each step, for a
 * course with boosters. */
static RecompReturn BoosterGlow(CpuState *cpu) {
    LdaImm(cpu, 0x8253, 3);
    Bra(cpu, 0x8256);
    return FloorGlowRun(cpu);
}

/* $84:8258: Task type $72: the cycle of colors $6B-$6F with 8 frames for each step, for a
 * course with warps and no boosters. */
static RecompReturn WarpGlow(CpuState *cpu) {
    LdaImm(cpu, 0x8258, 7);
    return FloorGlowRun(cpu);
}

/* $84:825B: The loop of BoosterGlow and WarpGlow. A = frames between two of the four steps,
 * less one. */
static RecompReturn FloorGlowRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    StaAbsY(cpu, 0x825b, FLOOR_GLOW_FRAMES);
    SetAbsY(cpu, 0x825e, COLOR_STEP, 0);
    Tyx(cpu, 0x8264);
    for (;;) {
        LdaAbsY(cpu, 0x8265, COLOR_STEP);
        IncA(cpu, 0x8268);
        AndImm(cpu, 0x8269, 3);
        StaAbsY(cpu, 0x826c, COLOR_STEP);
        LdaWordTable(cpu, 0x826f, FLOOR_GLOW_STEPS);
        Tax(cpu, 0x8275);
        LdyImm(cpu, 0x8276, FLOOR_GLOW_COLOR);
        LdaImm(cpu, 0x8279, FIVE_COLORS);
        GUEST_CALL(JslGuest(cpu, 0x827c, AT(KdcHlePaletteCopy)));
        LdyDp(cpu, 0x8280, DP_TASK);
        LdaAbsY(cpu, 0x8282, FLOOR_GLOW_FRAMES);
        JSL_AWAY(0x8285, AT(TaskSleep));
        Bra(cpu, 0x8289);
    }
    }
}

/* $84:8293: Task type $71: the seven colors of the water, $41-$47. Ripples through the
 * callback, changes at once between day and night, turns to ice while the freeze ability
 * holds the water, and back. The choice of the palettes outside a lesson is in
 * src/decomp_course_flow.c. */
static RecompReturn WaterColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        /* Outside a lesson the palettes come from a table by course. */
        SetAbsY(cpu, 0x8293, COLOR_STEP, 0xffff);
        SetAbsY(cpu, 0x8299, WATER_STEP_TIME, 1);
        LdaAbs(cpu, 0x829f, LESSON);
        if (Beq(cpu, 0x82a2)) return JumpAway(cpu, AT(KdcFlowPaletteScripts));
        SetAbsY(cpu, 0x82a4, WATER_DAY_COLORS, LESSON_WATER_DAY);
        SetAbsY(cpu, 0x82aa, WATER_NIGHT_COLORS, LESSON_WATER_NIGHT);
        Bra(cpu, 0x82b0);
        /* Water that ripples. Remember the sky and look for a change every frame. */
    case 0x82c3:
        LdaAbs(cpu, 0x82c3, IS_NIGHT);
        StaAbsY(cpu, 0x82c6, WATER_SHOWS_NIGHT);
        SetTaskUpdate(cpu, 0x82c9, AT(WaterRipple));
        for (;;) {
            SLEEP(0x82d5, 0);
            LdaAbs(cpu, 0x82dc, WATER_FROZEN);
            if (Bne(cpu, 0x82df)) break;
            Tyx(cpu, 0x82e1);
            LdaAbs(cpu, 0x82e2, IS_NIGHT);
            CmpAbsX(cpu, 0x82e5, WATER_SHOWS_NIGHT);
            if (!Beq(cpu, 0x82e8)) {
                /* Day or night has just begun: show the palette now, not at the next ripple. */
                StaAbsY(cpu, 0x82ea, WATER_SHOWS_NIGHT);
                Tax(cpu, 0x82ed);
                if (!Bne(cpu, 0x82ee)) {
                    LdxAbsY(cpu, 0x82f0, WATER_DAY_COLORS);
                    Bra(cpu, 0x82f3);
                } else {
                    LdxAbsY(cpu, 0x82f5, WATER_NIGHT_COLORS);
                }
                LdaAbs(cpu, 0x82f8, WATER_OFF);
                if (!Bne(cpu, 0x82fb)) {
                    GUEST_CALL(JslBody(cpu, 0x82fd, WaterColorsCopy));
                    LdyDp(cpu, 0x8301, DP_TASK);
                    Bra(cpu, 0x8303);
                }
            }
        }
        /* The water freezes. Seven palettes lead to ice, and each pair flickers before the
         * next one. */
        SetAbsY(cpu, 0x8305, TASK_CALLBACK_PC, 0);
        SetAbsY(cpu, 0x830b, TASK_LOOPS, 2);
        for (;;) {
            GUEST_CALL(CopyPalette(cpu, 0x8311, SEVEN_COLORS, ICE_0, WATER_COLOR));
            SLEEP(0x831e, 0);
            GUEST_CALL(CopyPalette(cpu, 0x8325, SEVEN_COLORS, ICE_1, WATER_COLOR));
            SLEEP(0x8332, 0);
            DecTask(cpu, 0x8339, TASK_LOOPS);
            if (Beq(cpu, 0x833d)) break;
            JmpAbs(cpu, 0x833f);
        }
        /* The second pair. */
        GUEST_CALL(CopyPalette(cpu, 0x8342, SEVEN_COLORS, ICE_2, WATER_COLOR));
        SLEEP(0x834f, 0);
        GUEST_CALL(CopyPalette(cpu, 0x8356, SEVEN_COLORS, ICE_1, WATER_COLOR));
        SLEEP(0x8363, 0);
        SetAbsY(cpu, 0x836a, TASK_LOOPS, 2);
        for (;;) {
            GUEST_CALL(CopyPalette(cpu, 0x8370, SEVEN_COLORS, ICE_2, WATER_COLOR));
            SLEEP(0x837d, 0);
            GUEST_CALL(CopyPalette(cpu, 0x8384, SEVEN_COLORS, ICE_3, WATER_COLOR));
            SLEEP(0x8391, 0);
            DecTask(cpu, 0x8398, TASK_LOOPS);
            if (Beq(cpu, 0x839c)) break;
            JmpAbs(cpu, 0x839e);
        }
        /* The third pair. */
        GUEST_CALL(CopyPalette(cpu, 0x83a1, SEVEN_COLORS, ICE_4, WATER_COLOR));
        SLEEP(0x83ae, 0);
        GUEST_CALL(CopyPalette(cpu, 0x83b5, SEVEN_COLORS, ICE_3, WATER_COLOR));
        SLEEP(0x83c2, 0);
        SetAbsY(cpu, 0x83c9, TASK_LOOPS, 2);
        for (;;) {
            GUEST_CALL(CopyPalette(cpu, 0x83cf, SEVEN_COLORS, ICE_4, WATER_COLOR));
            SLEEP(0x83dc, 0);
            GUEST_CALL(CopyPalette(cpu, 0x83e3, SEVEN_COLORS, ICE_5, WATER_COLOR));
            SLEEP(0x83f0, 0);
            DecTask(cpu, 0x83f7, TASK_LOOPS);
            if (Beq(cpu, 0x83fb)) break;
            JmpAbs(cpu, 0x83fd);
        }
        /* Ice, for as long as it lasts. */
        GUEST_CALL(CopyPalette(cpu, 0x8400, SEVEN_COLORS, ICE_6, WATER_COLOR));
        SLEEP(0x840d, 0);
        do {
            SLEEP(0x8414, 0);
            LdaAbs(cpu, 0x841b, WATER_FROZEN);
        } while (Bne(cpu, 0x841e));
        /* It thaws the same way back, without the flicker, and the task starts over. */
        GUEST_CALL(CopyPalette(cpu, 0x8420, SEVEN_COLORS, ICE_6, WATER_COLOR));
        SLEEP(0x842d, 2);
        GUEST_CALL(CopyPalette(cpu, 0x8434, SEVEN_COLORS, ICE_5, WATER_COLOR));
        SLEEP(0x8441, 2);
        GUEST_CALL(CopyPalette(cpu, 0x8448, SEVEN_COLORS, ICE_4, WATER_COLOR));
        SLEEP(0x8455, 2);
        GUEST_CALL(CopyPalette(cpu, 0x845c, SEVEN_COLORS, ICE_3, WATER_COLOR));
        SLEEP(0x8469, 1);
        GUEST_CALL(CopyPalette(cpu, 0x8470, SEVEN_COLORS, ICE_2, WATER_COLOR));
        SLEEP(0x847d, 1);
        GUEST_CALL(CopyPalette(cpu, 0x8484, SEVEN_COLORS, ICE_1, WATER_COLOR));
        SLEEP(0x8491, 0);
        GUEST_CALL(CopyPalette(cpu, 0x8498, SEVEN_COLORS, ICE_0, WATER_COLOR));
        SLEEP(0x84a5, 0);
        JmpAbs(cpu, 0x84ac);
    }
    }
}

/* $84:8533: Update callback of WaterColors: after 8 frames show the next of four steps from
 * the palette for day or night. Rests while the water is drained. */
static RecompReturn WaterRipple(CpuState *cpu) {
    LdaAbs(cpu, 0x8533, WATER_OFF);
    if (Bne(cpu, 0x8536)) return WaterRippleDone(cpu);
    DecTask(cpu, 0x8538, WATER_STEP_TIME);
    if (Bne(cpu, 0x853c)) return WaterRippleDone(cpu);
    /* The next step, and how long it stays. */
    LdaAbsX(cpu, 0x853e, COLOR_STEP);
    IncA(cpu, 0x8541);
    AndImm(cpu, 0x8542, 3);
    StaAbsX(cpu, 0x8545, COLOR_STEP);
    LdaWordTable(cpu, 0x8548, WATER_RIPPLE_FRAMES);
    StaAbsY(cpu, 0x854e, WATER_STEP_TIME);
    /* Day or night. */
    LdxAbsY(cpu, 0x8551, WATER_DAY_COLORS);
    LdaAbs(cpu, 0x8554, IS_NIGHT);
    if (Beq(cpu, 0x8557)) return WaterColorsCopy(cpu);
    LdxAbsY(cpu, 0x8559, WATER_NIGHT_COLORS);
    return WaterColorsCopy(cpu);
}

/* $84:855C: X = palette for day or night, Y = task. Copy its COLOR_STEP to colors
 * $41-$47. */
static RecompReturn WaterColorsCopy(CpuState *cpu) {
    enum { PALETTE = 0xb0 };
    StxDp(cpu, 0x855c, PALETTE);
    LdaAbsY(cpu, 0x855e, COLOR_STEP);
    LdaWordTable(cpu, 0x8561, WATER_RIPPLE_STEPS);
    AddDp(cpu, 0x8567, PALETTE);
    Tax(cpu, 0x856a);
    LdaImm(cpu, 0x856b, SEVEN_COLORS);
    LdyImm(cpu, 0x856e, WATER_COLOR);
    GUEST_CALL(JslGuest(cpu, 0x8571, AT(KdcHlePaletteCopy)));
    return WaterRippleDone(cpu);
}

/* $84:8575: The return of WaterRipple and WaterColorsCopy. */
static RecompReturn WaterRippleDone(CpuState *cpu) {
    return Rtl(cpu, 0x8575);
}

/* $84:8586: Task type $74: blink the four colors of the sun and moon switch from $48, in one
 * pair of palettes by day and another by night. When the switch has no uses left, show its
 * dead colors and end. */
static RecompReturn SkySwitchColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x8586, AT(SwitchBlink));
    SetAbsY(cpu, 0x8592, SWITCH_FIRST_COLOR, SKY_SWITCH_COLOR);
    /* Night first, if the course starts dark. */
    LdaAbs(cpu, 0x8598, IS_NIGHT);
    if (Beq(cpu, 0x859b)) goto day;
    for (;;) {
        SetAbsY(cpu, 0x859d, SWITCH_NEXT, 0);
        IncA(cpu, 0x85a3);
        StaAbsY(cpu, 0x85a4, SWITCH_TIME);
        SetAbsY(cpu, 0x85a7, SWITCH_PALETTES, SKY_SWITCH_NIGHT);
        do {
            SLEEP(0x85ad, 0);
            LdaAbs(cpu, 0x85b4, SKY_SWITCH_USES);
            if (Beq(cpu, 0x85b7)) goto no_uses_left;
            LdaAbs(cpu, 0x85b9, IS_NIGHT);
        } while (Bne(cpu, 0x85bc));
    day:
        /* Day. */
        SetAbsY(cpu, 0x85be, SWITCH_NEXT, 0);
        IncA(cpu, 0x85c4);
        StaAbsY(cpu, 0x85c5, SWITCH_TIME);
        SetAbsY(cpu, 0x85c8, SWITCH_PALETTES, SKY_SWITCH_DAY);
        do {
            SLEEP(0x85ce, 0);
            LdaAbs(cpu, 0x85d5, SKY_SWITCH_USES);
            if (Beq(cpu, 0x85d8)) goto no_uses_left;
            LdaAbs(cpu, 0x85da, IS_NIGHT);
        } while (Beq(cpu, 0x85dd));
        Bra(cpu, 0x85df);
    }
no_uses_left:
    /* No uses left: the switch stays dark. */
    SetAbsY(cpu, 0x85e1, TASK_CALLBACK_PC, 0);
    LdxAbsY(cpu, 0x85e7, SWITCH_FIRST_COLOR);
    Txy(cpu, 0x85ea);
    LdxImm(cpu, 0x85eb, SKY_SWITCH_DEAD);
    LdaImm(cpu, 0x85ee, FOUR_COLORS);
    GUEST_CALL(JslGuest(cpu, 0x85f1, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0x85f5, DP_TASK);
    return JmlBody(cpu, 0x85f7, KdcHleTaskFree);
    }
}

/* $84:85FB: Task type $75: the same for the spinner switch at colors $4C-$4F, by whether the
 * spinners turn. Never ends. */
static RecompReturn SpinnerSwitchColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x85fb, AT(SwitchBlink));
    SetAbsY(cpu, 0x8607, SWITCH_FIRST_COLOR, SPINNER_SWITCH_COLOR);
    /* The spinners may turn from the start. */
    LdaAbs(cpu, 0x860d, SPINNERS_ON);
    if (Beq(cpu, 0x8610)) goto spinners_rest;
    for (;;) {
        SetAbsY(cpu, 0x8612, SWITCH_NEXT, 0);
        IncA(cpu, 0x8618);
        StaAbsY(cpu, 0x8619, SWITCH_TIME);
        SetAbsY(cpu, 0x861c, SWITCH_PALETTES, SPINNERS_ON_COLORS);
        do {
            SLEEP(0x8622, 0);
            LdaAbs(cpu, 0x8629, SPINNERS_ON);
        } while (Bne(cpu, 0x862c));
    spinners_rest:
        /* Spinners at rest. */
        SetAbsY(cpu, 0x862e, SWITCH_NEXT, 0);
        IncA(cpu, 0x8634);
        StaAbsY(cpu, 0x8635, SWITCH_TIME);
        SetAbsY(cpu, 0x8638, SWITCH_PALETTES, SPINNERS_OFF_COLORS);
        do {
            SLEEP(0x863e, 0);
            LdaAbs(cpu, 0x8645, SPINNERS_ON);
        } while (Beq(cpu, 0x8648));
        Bra(cpu, 0x864a);
    }
    }
}

/* $84:864C: Task type $76: the same for the water switch at colors $5C-$5F, by whether the
 * water is drained. Never ends. */
static RecompReturn WaterSwitchColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x864c, AT(SwitchBlink));
    SetAbsY(cpu, 0x8658, SWITCH_FIRST_COLOR, WATER_SWITCH_COLOR);
    /* The water may be drained from the start. */
    LdaAbs(cpu, 0x865e, WATER_OFF);
    if (Beq(cpu, 0x8661)) goto water_in_pool;
    for (;;) {
        SetAbsY(cpu, 0x8663, SWITCH_NEXT, 0);
        IncA(cpu, 0x8669);
        StaAbsY(cpu, 0x866a, SWITCH_TIME);
        SetAbsY(cpu, 0x866d, SWITCH_PALETTES, WATER_OFF_COLORS);
        do {
            SLEEP(0x8673, 0);
            LdaAbs(cpu, 0x867a, WATER_OFF);
        } while (Bne(cpu, 0x867d));
    water_in_pool:
        /* Water in the pool. */
        SetAbsY(cpu, 0x867f, SWITCH_NEXT, 0);
        IncA(cpu, 0x8685);
        StaAbsY(cpu, 0x8686, SWITCH_TIME);
        SetAbsY(cpu, 0x8689, SWITCH_PALETTES, WATER_ON_COLORS);
        do {
            SLEEP(0x868f, 0);
            LdaAbs(cpu, 0x8696, WATER_OFF);
        } while (Beq(cpu, 0x8699));
        Bra(cpu, 0x869b);
    }
    }
}

/* $84:869D: Update callback of the switch tasks: every 4 frames copy the other of two
 * palettes. */
static RecompReturn SwitchBlink(CpuState *cpu) {
    DecTask(cpu, 0x869d, SWITCH_TIME);
    if (!Bne(cpu, 0x86a1)) {
        SetAbsX(cpu, 0x86a3, SWITCH_TIME, 4);
        LdaAbsX(cpu, 0x86a9, SWITCH_NEXT);
        Tay(cpu, 0x86ac);
        IncA(cpu, 0x86ad);
        AndImm(cpu, 0x86ae, 1);
        StaAbsX(cpu, 0x86b1, SWITCH_NEXT);
        Tya(cpu, 0x86b4);
        AslA(cpu, 0x86b5);
        AslA(cpu, 0x86b6);
        AslA(cpu, 0x86b7);
        AddAbsX(cpu, 0x86b8, SWITCH_PALETTES);
        LdyAbsX(cpu, 0x86bc, SWITCH_FIRST_COLOR);
        Tax(cpu, 0x86bf);
        LdaImm(cpu, 0x86c0, FOUR_COLORS);
        return JmlBody(cpu, 0x86c3, KdcHlePaletteCopy);
    }
    return Rtl(cpu, 0x86c7);
}

/* $84:86C8: Task type $78, for the player in FLASH_PLAYER: after a press of A during the
 * shot, swap five colors of the ball between two palettes 15 times, every 2 frames. In
 * water the pair is another. Ends early when an ability starts or the press no longer
 * counts. */
static RecompReturn BallFlash(CpuState *cpu) {
    enum { COLORS = 0xb0 };
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x86c8, FLASH_NEXT, 0);
    /* Colors and palettes of player 1's ball, or of player 2's. */
    SetAbsY(cpu, 0x86ce, FLASH_FIRST_COLOR, BALL_COLOR);
    LdaImm(cpu, 0x86d4, 0);
    LdxAbsY(cpu, 0x86d7, FLASH_PLAYER);
    if (!Beq(cpu, 0x86da)) {
        SetAbsY(cpu, 0x86dc, FLASH_FIRST_COLOR, BALL_2_COLOR);
        LdaImm(cpu, 0x86e2, BALL_FLASH_PLAYER_2);
    }
    AddImm(cpu, 0x86e5, BALL_FLASH_COLORS);
    StaAbsY(cpu, 0x86e9, FLASH_PALETTES);
    SetTaskUpdate(cpu, 0x86ec, AT(BallFlashTest));
    SetAbsY(cpu, 0x86f8, TASK_LOOPS, BALL_FLASHES);
    for (;;) {
        SLEEP(0x86fe, 1);
        /* The other of the two palettes, ten bytes each. */
        LdaAbsY(cpu, 0x8705, FLASH_NEXT);
        EorImm(cpu, 0x8708, 1);
        StaAbsY(cpu, 0x870b, FLASH_NEXT);
        OraImm(cpu, 0x870e, STEP_FIVE_COLORS);
        StaLong(cpu, 0x8711, WRMPYA);
        LdaAbsY(cpu, 0x8715, FLASH_PALETTES);
        AddLong(cpu, 0x8718, RDMPYL);
        StaDp(cpu, 0x871d, COLORS);
        LdxAbsY(cpu, 0x871f, FLASH_PLAYER);
        LdaAbsX(cpu, 0x8722, PLAYER_IN_WATER);
        if (!Beq(cpu, 0x8725)) {
            /* In water the ball has other colors. */
            LdaDp(cpu, 0x8727, COLORS);
            AddImm(cpu, 0x8729, BALL_FLASH_IN_WATER);
            StaDp(cpu, 0x872d, COLORS);
        }
        LdaAbsY(cpu, 0x872f, FLASH_FIRST_COLOR);
        Tay(cpu, 0x8732);
        LdxDp(cpu, 0x8733, COLORS);
        LdaImm(cpu, 0x8735, FIVE_COLORS);
        GUEST_CALL(JslGuest(cpu, 0x8738, AT(KdcHlePaletteCopy)));
        LdyDp(cpu, 0x873c, DP_TASK);
        DecTask(cpu, 0x873e, TASK_LOOPS);
        if (Beq(cpu, 0x8742)) break;
        JmpAbs(cpu, 0x8744);
    }
    Bra(cpu, 0x8747);
    return BallFlashEnd(cpu);
    }
}

/* $84:8749: Update callback of BallFlash: go on only while the ball has no effect and
 * ROLL_MODE_WAIT of its player runs. */
static RecompReturn BallFlashTest(CpuState *cpu) {
    LdxAbsY(cpu, 0x8749, FLASH_PLAYER);
    LdaAbsX(cpu, 0x874c, PLAYER_EFFECT);
    if (Bne(cpu, 0x874f)) return BallFlashEnd(cpu);
    LdaAbsX(cpu, 0x8751, PLAYER_ROLL_MODE_WAIT);
    if (Beq(cpu, 0x8754)) return BallFlashEnd(cpu);
    return Rtl(cpu, 0x8756);
}

/* $84:8757: Load the ball's own palette again and end the task. */
static RecompReturn BallFlashEnd(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x8757, PALETTE_BALL);
    LdxAbsY(cpu, 0x875a, FLASH_PLAYER);
    if (!Beq(cpu, 0x875d)) LdaImm(cpu, 0x875f, PALETTE_BALL_2);
    JSL_AWAY(0x8762, AT(PaletteLoad));
    LdyDp(cpu, 0x8766, DP_TASK);
    return JmlBody(cpu, 0x8768, KdcHleTaskFree);
    }
}

/* $84:8BF4: Task type $05, on the title screen: a gleam over colors $71-$75 in four steps,
 * three times in a row, first after 2 seconds and then every 5. The callback animates the
 * colors from $10. */
static RecompReturn TitleColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8bf4, FLICKER_NEXT, 0);
    SetAbsY(cpu, 0x8bfa, FLICKER_TIME, 2);
    SetTaskUpdate(cpu, 0x8c00, AT(TitleFlicker));
    SLEEP(0x8c0c, 119);
    for (;;) {
        /* Three gleams in a row, then a rest. */
        SetAbsY(cpu, 0x8c13, TASK_LOOPS, 3);
        for (;;) {
            SetAbsY(cpu, 0x8c19, COLOR_STEP, 0);
            SetAbsY(cpu, 0x8c1f, TASK_LOOPS_A, 4);
            for (;;) {
                GUEST_CALL(JsrBody(cpu, 0x8c25, TitleGleamStep));
                IncTask(cpu, 0x8c28, COLOR_STEP);
                SLEEP(0x8c2c, 5);
                DecTask(cpu, 0x8c33, TASK_LOOPS_A);
                if (Beq(cpu, 0x8c37)) break;
                JmpAbs(cpu, 0x8c39);
            }
            DecTask(cpu, 0x8c3c, TASK_LOOPS);
            if (Beq(cpu, 0x8c40)) break;
            JmpAbs(cpu, 0x8c42);
        }
        SLEEP(0x8c45, 299);
        Bra(cpu, 0x8c4c);
    }
    }
}

/* $84:8C4E: Copy the five colors of COLOR_STEP to $71-$75. Y = task. */
static RecompReturn TitleGleamStep(CpuState *cpu) {
    LdaAbsY(cpu, 0x8c4e, COLOR_STEP);
    OraImm(cpu, 0x8c51, STEP_FIVE_COLORS);
    StaLong(cpu, 0x8c54, WRMPYA);
    LdaImm(cpu, 0x8c58, FIRST_HALF);
    TsbAbs(cpu, 0x8c5b, PALETTES_CHANGED);
    LdaLong(cpu, 0x8c5e, RDMPYL);
    Tax(cpu, 0x8c62);
    for (unsigned i = 0; i < 5; ++i) {
        LdaLongX(cpu, (uint16_t)(0x8c63 + 7 * i), (uint32_t)(TITLE_GLEAM + 2 * i));
        StaAbs(cpu, (uint16_t)(0x8c67 + 7 * i), (uint16_t)(COLOR_71 + 2 * i));
    }
    return Rts(cpu, 0x8c86);
}

/* $84:8C87: Update callback of TitleColors: every 2 frames switch colors $10-$3F between two
 * palettes. */
static RecompReturn TitleFlicker(CpuState *cpu) {
    enum { FIRST_COLOR = 0x10, COLORS_SIZE = 2 * 48 };
    DecTask(cpu, 0x8c87, FLICKER_TIME);
    if (!Bne(cpu, 0x8c8b)) {
        SetAbsY(cpu, 0x8c8d, FLICKER_TIME, 2);
        LdxImm(cpu, 0x8c93, TITLE_COLORS_A);
        LdaAbsY(cpu, 0x8c96, FLICKER_NEXT);
        EorImm(cpu, 0x8c99, 1);
        StaAbsY(cpu, 0x8c9c, FLICKER_NEXT);
        if (!Beq(cpu, 0x8c9f)) LdxImm(cpu, 0x8ca1, TITLE_COLORS_B);
        LdyImm(cpu, 0x8ca4, FIRST_COLOR);
        LdaImm(cpu, 0x8ca7, COLORS_SIZE);
        GUEST_CALL(JslGuest(cpu, 0x8caa, AT(KdcHlePaletteCopy)));
    }
    return Rtl(cpu, 0x8cae);
}

/* $84:8CAF: Task type $A9, on the two-player course select. The callbacks animate the arrow
 * and, after a match with a new result, the leader's wins. When a course is chosen, it
 * blinks until the screen closes. */
static RecompReturn CourseSelectColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The colors of the leader's number: the first belongs to the leader, the second is
     * negative for one of them. */
    LdaAbs(cpu, 0x8caf, MATCH_LEAD);
    AslA(cpu, 0x8cb2);
    LdaWordTable(cpu, 0x8cb3, LEADER_COLOR_A);
    StaAbsY(cpu, 0x8cb9, LEADER_FIRST_COLOR);
    LdaLongX(cpu, 0x8cbc, LEADER_COLOR_B);
    StaAbsY(cpu, 0x8cc0, LEADER_SECOND_COLOR);
    SetAbsY(cpu, 0x8cc3, LEADER_BLINK_TIME, 1);
    StaAbsY(cpu, 0x8cc9, LEADER_BLINK_ON);
    StaAbsY(cpu, 0x8ccc, SELECT_GLOW_TIME);
    DecA(cpu, 0x8ccf);
    StaAbsY(cpu, 0x8cd0, SELECT_GLOW_STEP);
    SetTaskUpdate(cpu, 0x8cd3, AT(CourseSelectGlow));
    /* Has the match changed the results since they were last shown here? */
    LdaAbs(cpu, 0x8cdf, MATCH_WINS);
    CmpAbs(cpu, 0x8ce2, MATCH_WINS_SHOWN);
    if (!Bne(cpu, 0x8ce5)) {
        LdaAbs(cpu, 0x8ce7, MATCH_WINS_PLAYER_2);
        CmpAbs(cpu, 0x8cea, MATCH_WINS_PLAYER_2_SHOWN);
        if (!Bne(cpu, 0x8ced)) {
            LdaAbs(cpu, 0x8cef, MATCH_TIES);
            CmpAbs(cpu, 0x8cf2, MATCH_TIES_SHOWN);
            if (Beq(cpu, 0x8cf5)) goto wait_for_choice;
        }
    }
    /* Yes: blink. */
    SetTaskDraw(cpu, 0x8cf7, AT(CourseSelectLeaderBlink));
    do {
    wait_for_choice:
        SLEEP(0x8d03, 0);
        LdaAbs(cpu, 0x8d0a, COURSE_CHOSEN);
    } while (Beq(cpu, 0x8d0d));
    for (;;) {
        /* The chosen course flashes between its two palettes. */
        LdxImm(cpu, 0x8d0f, COURSE_BLINK_A);
        LdyImm(cpu, 0x8d12, COURSE_BLINK_A_EXTRA);
        GUEST_CALL(JslBody(cpu, 0x8d15, MatchCourseColors));
        LdyDp(cpu, 0x8d19, DP_TASK);
        SLEEP(0x8d1b, 1);
        LdxImm(cpu, 0x8d22, COURSE_BLINK_B);
        LdyImm(cpu, 0x8d25, COURSE_BLINK_B_EXTRA);
        GUEST_CALL(JslBody(cpu, 0x8d28, MatchCourseColors));
        LdyDp(cpu, 0x8d2c, DP_TASK);
        SLEEP(0x8d2e, 1);
        Bra(cpu, 0x8d35);
    }
    }
}

/* $84:8D37: Update callback of CourseSelectColors: every 4 frames the next of four steps for
 * colors $3B-$3F, and the sprite for the extra courses if they are open. */
static RecompReturn CourseSelectGlow(CpuState *cpu) {
    enum { SPRITE_LAYOUT = 0xc0, SPRITE_X = 0xc2 };
    DecTask(cpu, 0x8d37, SELECT_GLOW_TIME);
    if (!Bne(cpu, 0x8d3b)) {
        LdaAbsY(cpu, 0x8d3d, SELECT_GLOW_STEP);
        IncA(cpu, 0x8d40);
        AndImm(cpu, 0x8d41, 3);
        StaAbsY(cpu, 0x8d44, SELECT_GLOW_STEP);
        OraImm(cpu, 0x8d47, STEP_FIVE_COLORS);
        StaLong(cpu, 0x8d4a, WRMPYA);
        SetAbsY(cpu, 0x8d4e, SELECT_GLOW_TIME, 4);
        LdaLong(cpu, 0x8d54, RDMPYL);
        Tax(cpu, 0x8d58);
        LdyImm(cpu, 0x8d59, 0);
        LdaImm(cpu, 0x8d5c, 5);
        do {
            Pha(cpu, 0x8d5f);
            LdaLongX(cpu, 0x8d60, COURSE_SELECT_GLOW);
            StaAbsY(cpu, 0x8d64, COLOR_3B);
            Inx(cpu, 0x8d67);
            Inx(cpu, 0x8d68);
            Iny(cpu, 0x8d69);
            Iny(cpu, 0x8d6a);
            Pla(cpu, 0x8d6b);
            DecA(cpu, 0x8d6c);
        } while (Bne(cpu, 0x8d6d));
        LdaImm(cpu, 0x8d6f, FIRST_HALF);
        TsbAbs(cpu, 0x8d72, PALETTES_CHANGED);
    }
    /* Extra courses are open: show the picture for them at (54, 27). */
    LdaAbs(cpu, 0x8d75, EXTRA_COURSES);
    if (Beq(cpu, 0x8d78)) return CourseSelectColorsDone(cpu);
    SetDp(cpu, 0x8d7a, SPRITE_LAYOUT, SPRITE_EXTRA_SIGN);
    SetDp(cpu, 0x8d7f, SPRITE_X, 0x36);
    LdyImm(cpu, 0x8d84, 0x1b);
    LdaImm(cpu, 0x8d87, 1);
    return JmlBody(cpu, 0x8d8a, KdcSpriteQueueEnqueue);
}

/* $84:8D8E: An RTL behind a jump, never reached. */
static RecompReturn ColorTaskLeftoverReturn(CpuState *cpu) {
    return Rtl(cpu, 0x8d8e);
}

/* $84:8D8F: Draw callback of CourseSelectColors: every 8 frames switch the leader's number,
 * one or two colors, between white and the color of the leader. */
static RecompReturn CourseSelectLeaderBlink(CpuState *cpu) {
    DecTask(cpu, 0x8d8f, LEADER_BLINK_TIME);
    if (Bne(cpu, 0x8d93)) return CourseSelectColorsDone(cpu);
    SetAbsY(cpu, 0x8d95, LEADER_BLINK_TIME, 8);
    LdaImm(cpu, 0x8d9b, FIRST_HALF);
    TsbAbs(cpu, 0x8d9e, PALETTES_CHANGED);
    EorAbsX(cpu, 0x8da1, LEADER_BLINK_ON);
    StaAbsX(cpu, 0x8da4, LEADER_BLINK_ON);
    LdaImm(cpu, 0x8da7, WHITE);
    LdxAbsY(cpu, 0x8daa, LEADER_BLINK_ON);
    if (!Beq(cpu, 0x8dad)) {
        /* The color of the last match's winner, or of a tie. */
        LdxAbs(cpu, 0x8daf, LAST_MATCH_WINNER);
        LdaLongX(cpu, 0x8db2, LEADER_COLORS);
    }
    LdxAbsY(cpu, 0x8db6, LEADER_FIRST_COLOR);
    StaAbsX(cpu, 0x8db9, PALETTE_COLORS);
    LdxAbsY(cpu, 0x8dbc, LEADER_SECOND_COLOR);
    if (Bmi(cpu, 0x8dbf)) return CourseSelectColorsDone(cpu);
    StaAbsX(cpu, 0x8dc1, PALETTE_COLORS);
    return CourseSelectColorsDone(cpu);
}

/* $84:8DC4: The return of the two callbacks of CourseSelectColors. */
static RecompReturn CourseSelectColorsDone(CpuState *cpu) {
    return Rtl(cpu, 0x8dc4);
}

/* $84:8DD7: Task type $7A, on the screen that announces a medal: move colors $0B and $0F up
 * and down through four shades, 10 frames each. The callback scrolls the background. */
static RecompReturn MedalScreenColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x8dd7, AT(MedalScreenScroll));
    SetAbsY(cpu, 0x8de3, COLOR_STEP, 0);
    for (;;) {
        LdaAbsY(cpu, 0x8de9, COLOR_STEP);
        /* Six steps lead through four shades and back. */
        IncA(cpu, 0x8dec);
        CmpImm(cpu, 0x8ded, 6);
        if (!Bcc(cpu, 0x8df0)) LdaImm(cpu, 0x8df2, 0);
        StaAbsY(cpu, 0x8df5, COLOR_STEP);
        Tax(cpu, 0x8df8);
        LdaLongX(cpu, 0x8df9, MEDAL_COLOR_ORDER);
        AndImm(cpu, 0x8dfd, 0xff);
        Tax(cpu, 0x8e00);
        LdaLongX(cpu, 0x8e01, MEDAL_SHADES);
        StaAbs(cpu, 0x8e05, COLOR_0B);
        LdaLongX(cpu, 0x8e08, MEDAL_SHADES_COLOR_0F);
        StaAbs(cpu, 0x8e0c, COLOR_0F);
        LdaImm(cpu, 0x8e0f, FIRST_HALF);
        TsbAbs(cpu, 0x8e12, PALETTES_CHANGED);
        SLEEP(0x8e15, 9);
        Bra(cpu, 0x8e1c);
    }
    }
}

/* $84:8E24: Update callback of MedalScreenColors: move background 1 one pixel diagonally. */
static RecompReturn MedalScreenScroll(CpuState *cpu) {
    IncAbs(cpu, 0x8e24, BG_SCROLL_X);
    DecAbs(cpu, 0x8e27, BG_SCROLL_Y);
    return Rtl(cpu, 0x8e2a);
}

/* $84:8E2B: Task type $07, on the map screen: move colors $1E and $1F through six steps and
 * back, 8 frames each. */
static RecompReturn MapSelectGlow(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        /* Up. */
        SetAbsY(cpu, 0x8e2b, COLOR_STEP, 0);
        SetAbsY(cpu, 0x8e31, TASK_LOOPS, 6);
        for (;;) {
            GUEST_CALL(JsrBody(cpu, 0x8e37, MapSelectGlowStep));
            IncTask(cpu, 0x8e3a, COLOR_STEP);
            SLEEP(0x8e3e, 7);
            DecTask(cpu, 0x8e45, TASK_LOOPS);
            if (Beq(cpu, 0x8e49)) break;
            JmpAbs(cpu, 0x8e4b);
        }
        /* And down. */
        SetAbsY(cpu, 0x8e4e, TASK_LOOPS, 6);
        for (;;) {
            DecTask(cpu, 0x8e54, COLOR_STEP);
            GUEST_CALL(JsrBody(cpu, 0x8e58, MapSelectGlowStep));
            SLEEP(0x8e5b, 7);
            DecTask(cpu, 0x8e62, TASK_LOOPS);
            if (Beq(cpu, 0x8e66)) break;
            JmpAbs(cpu, 0x8e68);
        }
        Bra(cpu, 0x8e6b);
    }
    }
}

/* $84:8E6D: Copy the two colors of COLOR_STEP. Y = task. */
static RecompReturn MapSelectGlowStep(CpuState *cpu) {
    LdaAbsY(cpu, 0x8e6d, COLOR_STEP);
    OraImm(cpu, 0x8e70, STEP_TWO_COLORS);
    StaLong(cpu, 0x8e73, WRMPYA);
    LdaImm(cpu, 0x8e77, 0);
    AddLong(cpu, 0x8e7a, RDMPYL);
    Tax(cpu, 0x8e7f);
    LdaLongX(cpu, 0x8e80, MAP_SELECT_SHADES);
    StaAbs(cpu, 0x8e84, COLOR_1E);
    LdaLongX(cpu, 0x8e87, MAP_SELECT_SHADES_COLOR_1F);
    StaAbs(cpu, 0x8e8b, COLOR_1F);
    LdaImm(cpu, 0x8e8e, FIRST_HALF);
    TsbAbs(cpu, 0x8e91, PALETTES_CHANGED);
    return Rts(cpu, 0x8e94);
}

const KdcRoutine kdc_color_tasks_routines[] = {
    { 0x848060, 3, 0, IntroScreenColors, RESUMES(0x8086, 0x8096) },
    { 0x8480ef, 0, 0, CupGlow, RESUMES(0x8122, 0x8150) },
    { 0x848152, 2, 0, CupGlowStep, NULL },
    { 0x848160, 0, 0, CourseGlow, RESUMES(0x81b5) },
    { 0x8481b7, 3, 0, CourseGlowSecondColor, NULL },
    { 0x8481f0, 0, 0, VentGlow, RESUMES(0x820c) },
    { 0x848240, 3, 0, VentGlowDirection, NULL },
    { 0x848253, 0, 0, BoosterGlow, NULL },
    { 0x848258, 0, 0, WarpGlow, NULL },
    { 0x84825b, 0, 0, FloorGlowRun, RESUMES(0x8289) },
    { 0x848293, 0, 0, WaterColors, RESUMES(0x82c3, 0x82dc, 0x8325, 0x8339, 0x8356, 0x836a, 0x8384,
        0x8398, 0x83b5, 0x83c9, 0x83e3, 0x83f7, 0x8414, 0x841b, 0x8434, 0x8448, 0x845c, 0x8470,
        0x8484, 0x8498, 0x84ac) },
    { 0x848533, 3, 0, WaterRipple, NULL },
    { 0x84855c, 3, 0, WaterColorsCopy, NULL },
    { 0x848575, 3, 0, WaterRippleDone, NULL },
    { 0x848586, 3, 0, SkySwitchColors, RESUMES(0x85b4, 0x85d5) },
    { 0x8485fb, 0, 0, SpinnerSwitchColors, RESUMES(0x8629, 0x8645) },
    { 0x84864c, 0, 0, WaterSwitchColors, RESUMES(0x867a, 0x8696) },
    { 0x84869d, 3, 0, SwitchBlink, NULL },
    { 0x8486c8, 3, 0, BallFlash, RESUMES(0x8705) },
    { 0x848749, 3, 0, BallFlashTest, NULL },
    { 0x848757, 3, 0, BallFlashEnd, RESUMES(0x8766) },
    { 0x848bf4, 0, 0, TitleColors, RESUMES(0x8c13, 0x8c33, 0x8c4c) },
    { 0x848c4e, 2, 0, TitleGleamStep, NULL },
    { 0x848c87, 3, 0, TitleFlicker, NULL },
    { 0x848caf, 0, 0, CourseSelectColors, RESUMES(0x8d0a, 0x8d22, 0x8d35) },
    { 0x848d37, 3, 0, CourseSelectGlow, NULL },
    { 0x848d8e, 3, 0, ColorTaskLeftoverReturn, NULL },
    { 0x848d8f, 3, 0, CourseSelectLeaderBlink, NULL },
    { 0x848dc4, 3, 0, CourseSelectColorsDone, NULL },
    { 0x848dd7, 0, 0, MedalScreenColors, RESUMES(0x8e1c) },
    { 0x848e24, 3, 0, MedalScreenScroll, NULL },
    { 0x848e2b, 0, 0, MapSelectGlow, RESUMES(0x8e45, 0x8e62) },
    { 0x848e6d, 2, 0, MapSelectGlowStep, NULL },
};
const unsigned kdc_color_tasks_routine_count =
    sizeof(kdc_color_tasks_routines) / sizeof(kdc_color_tasks_routines[0]);
