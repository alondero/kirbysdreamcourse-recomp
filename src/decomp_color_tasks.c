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
    BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, PALETTES_CHANGED = 0xa0, PALETTE_COLORS = 0x0400,
    COLOR_0B = 0x0416, COLOR_0F = 0x041e, COLOR_1E = 0x043c, COLOR_1F = 0x043e, COLOR_3B = 0x0476,
    COLOR_6A = 0x04d4, COLOR_71 = 0x04e2, COLOR_7F = 0x04fe, TASK_WORD_B = 0x531c,
    TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c, TASK_WORD_H = 0x551c,
    TASK_WORD_I = 0x559c, TASK_LOOPS = 0x631c, TASK_LOOPS_A = 0x639c, WATER_OFF = 0x69ca,
    WATER_FROZEN = 0x69da, LAST_FOE_KIND = 0x6a00, CUP_OPEN = 0x6a02, PLAYER_IN_VENT = 0x6a1e,
    PLAYER_2_IN_VENT = 0x6a20, SPINNERS_ON = 0x6a2a, SKY_SWITCH_USES = 0x6a3a,
    LAST_MATCH_WINNER = 0xd7fc, MATCH_WINS_PLAYER_2 = 0xd800, MATCH_TIES = 0xd802,
    MATCH_WINS_SHOWN = 0xd804, MATCH_WINS_PLAYER_2_SHOWN = 0xd806, MATCH_TIES_SHOWN = 0xd808,
    PLAYER_EFFECT = 0xd85a, PLAYER_IN_WATER = 0xd872, PLAYER_BRAKE_TIME = 0xd9aa,
    SCREEN_TIMER = 0xea82, EXTRA_COURSES = 0xeab9, COURSE_CHOSEN = 0xecdf,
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
    LESSON_WATER_DAY = 0xea50, LESSON_WATER_NIGHT = 0xea7a,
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
 * frames, hold it for 90 frames, then tell the screen by SCREEN_TIMER that its time is over. */
static RecompReturn IntroScreenColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Word B counts the steps; each has two lists of colors for one palette and the next. */
    SetAbsY(cpu, 0x8060, TASK_WORD_B, 0);
    SetAbsY(cpu, 0x8066, TASK_LOOPS, 5);
    for (;;) {
        LdaAbsY(cpu, 0x806c, TASK_WORD_B);
        LdaWordTable(cpu, 0x806f, INTRO_COLOR_LISTS);
        GUEST_CALL(JslBody(cpu, 0x8075, 0x80, CopyCoursePalette));
        LdxDp(cpu, 0x8079, DP_TASK);
        IncAbsX(cpu, 0x807b, TASK_WORD_B);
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
    JmpLong(cpu, 0x809b, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:80EF: Task type $6E: cycle the five colors of the cup from $FA through four steps. In
 * a lesson that is about to end it uses other colors, at half the speed. Never ends by
 * itself. */
static RecompReturn CupGlow(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxDp(cpu, 0x80ef, DP_TASK);
    StzAbsX(cpu, 0x80f1, TASK_WORD_B);
    for (;;) {
        /* A lesson that has reached its end shows its own colors. */
        LdaAbs(cpu, 0x80f4, CUP_OPEN);
        if (Beq(cpu, 0x80f7)) break;
        GUEST_CALL(JsrBody(cpu, 0x80f9, CupGlowStep));
        LdaAbsY(cpu, 0x80fc, TASK_WORD_B);
        IncA(cpu, 0x80ff);
        AndImm(cpu, 0x8100, 3);
        StaAbsY(cpu, 0x8103, TASK_WORD_B);
        LdaImm(cpu, 0x8106, CUP_COLORS_LESSON);
        AddLong(cpu, 0x8109, RDMPYL);
        Tax(cpu, 0x810e);
        LdyImm(cpu, 0x810f, CUP_COLOR);
        LdaImm(cpu, 0x8112, FIVE_COLORS);
        GUEST_CALL(JslGuest(cpu, 0x8115, 0x8090c8));   /* KdcHlePaletteCopy */
        LdyDp(cpu, 0x8119, DP_TASK);
        SLEEP(0x811b, 7);
        Bra(cpu, 0x8122);
    }
    for (;;) {
        /* The ordinary colors. The kind of the last foe is loaded and never used. */
        GUEST_CALL(JsrBody(cpu, 0x8124, CupGlowStep));
        LdaAbsY(cpu, 0x8127, TASK_WORD_B);
        IncA(cpu, 0x812a);
        AndImm(cpu, 0x812b, 3);
        StaAbsY(cpu, 0x812e, TASK_WORD_B);
        LdxAbs(cpu, 0x8131, LAST_FOE_KIND);
        LdaImm(cpu, 0x8134, CUP_COLORS);
        AddLong(cpu, 0x8137, RDMPYL);
        Tax(cpu, 0x813c);
        LdyImm(cpu, 0x813d, CUP_COLOR);
        LdaImm(cpu, 0x8140, FIVE_COLORS);
        GUEST_CALL(JslGuest(cpu, 0x8143, 0x8090c8));   /* KdcHlePaletteCopy */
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
    LdaAbsY(cpu, 0x8154, TASK_WORD_B);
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
    /* Words B and A: shade and direction of color $7F. Words D and H: the same for color
     * $71. */
    SetAbsY(cpu, 0x8160, TASK_WORD_B, 0);
    StaAbsY(cpu, 0x8166, TASK_WORD_D);
    IncA(cpu, 0x8169);
    StaAbsY(cpu, 0x816a, TASK_WORD_A);
    StaAbsY(cpu, 0x816d, TASK_WORD_H);
    StaAbsY(cpu, 0x8170, TASK_WORD_I);
    SetTaskUpdate(cpu, 0x8173, 0x8481b7);   /* CourseGlowSecondColor */
    for (;;) {
        Tyx(cpu, 0x817f);
        LdyImm(cpu, 0x8180, 1);
        LdaAbsX(cpu, 0x8183, TASK_WORD_B);
        AddAbsX(cpu, 0x8186, TASK_WORD_A);
        if (!Beq(cpu, 0x818a)) {
            LdyImm(cpu, 0x818c, 0xffff);
            CmpImm(cpu, 0x818f, 0xf);
            if (Bcc(cpu, 0x8192)) goto at_819a;
        }
        /* At either end of the scale the direction turns. */
        Pha(cpu, 0x8194);
        Tya(cpu, 0x8195);
        StaAbsX(cpu, 0x8196, TASK_WORD_A);
        Pla(cpu, 0x8199);
    at_819a:
        StaAbsX(cpu, 0x819a, TASK_WORD_B);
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
    DecTask(cpu, 0x81b7, TASK_WORD_I);
    if (!Bne(cpu, 0x81bb)) {
        SetAbsY(cpu, 0x81bd, TASK_WORD_I, 6);
        LdyImm(cpu, 0x81c3, 1);
        LdaAbsX(cpu, 0x81c6, TASK_WORD_D);
        AddAbsX(cpu, 0x81c9, TASK_WORD_H);
        if (!Beq(cpu, 0x81cd)) {
            LdyImm(cpu, 0x81cf, 0xffff);
            CmpImm(cpu, 0x81d2, 3);
            if (Bcc(cpu, 0x81d5)) goto at_81dd;
        }
        /* Turn at either end. */
        Pha(cpu, 0x81d7);
        Tya(cpu, 0x81d8);
        StaAbsX(cpu, 0x81d9, TASK_WORD_H);
        Pla(cpu, 0x81dc);
    at_81dd:
        StaAbsX(cpu, 0x81dd, TASK_WORD_D);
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
    SetAbsY(cpu, 0x81f0, TASK_WORD_B, 0xffff);
    StaAbsY(cpu, 0x81f6, TASK_WORD_A);
    SetTaskUpdate(cpu, 0x81f9, 0x848240);   /* VentGlowDirection */
    for (;;) {
        SLEEP(0x8205, 1);
        LdaAbsY(cpu, 0x820c, TASK_WORD_B);
        if (!Bmi(cpu, 0x820f)) {
            /* Up. At the top it alternates between the last two shades. */
            LdaAbsY(cpu, 0x8211, TASK_WORD_A);
            IncA(cpu, 0x8214);
            CmpImm(cpu, 0x8215, 8);
            if (!Bcc(cpu, 0x8218)) {
                DecA(cpu, 0x821a);
                DecA(cpu, 0x821b);
                Bra(cpu, 0x821c);
            }
        } else {
            /* Down, and nothing to do at the bottom. */
            LdaAbsY(cpu, 0x821e, TASK_WORD_A);
            DecA(cpu, 0x8221);
            if (!Bpl(cpu, 0x8222)) {
                SetAbsY(cpu, 0x8224, TASK_WORD_A, 0xffff);
                Bra(cpu, 0x822a);
                continue;
            }
        }
        StaAbsY(cpu, 0x822c, TASK_WORD_A);
        LdaWordTable(cpu, 0x822f, VENT_SHADES);
        StaAbs(cpu, 0x8235, COLOR_6A);
        LdaImm(cpu, 0x8238, FIRST_HALF);
        TsbAbs(cpu, 0x823b, PALETTES_CHANGED);
        Bra(cpu, 0x823e);
    }
    }
}

/* $84:8240: Update callback of VentGlow: word B = 1 if a player's ball is in a vent, else
 * -1. */
static RecompReturn VentGlowDirection(CpuState *cpu) {
    LdxImm(cpu, 0x8240, 0xffff);
    LdaAbs(cpu, 0x8243, PLAYER_IN_VENT);
    OraAbs(cpu, 0x8246, PLAYER_2_IN_VENT);
    if (!Beq(cpu, 0x8249)) LdxImm(cpu, 0x824b, 1);
    Txa(cpu, 0x824e);
    StaAbsY(cpu, 0x824f, TASK_WORD_B);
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
    StaAbsY(cpu, 0x825b, TASK_WORD_A);
    SetAbsY(cpu, 0x825e, TASK_WORD_B, 0);
    Tyx(cpu, 0x8264);
    for (;;) {
        LdaAbsY(cpu, 0x8265, TASK_WORD_B);
        IncA(cpu, 0x8268);
        AndImm(cpu, 0x8269, 3);
        StaAbsY(cpu, 0x826c, TASK_WORD_B);
        LdaWordTable(cpu, 0x826f, FLOOR_GLOW_STEPS);
        Tax(cpu, 0x8275);
        LdyImm(cpu, 0x8276, FLOOR_GLOW_COLOR);
        LdaImm(cpu, 0x8279, FIVE_COLORS);
        GUEST_CALL(JslGuest(cpu, 0x827c, 0x8090c8));   /* KdcHlePaletteCopy */
        LdyDp(cpu, 0x8280, DP_TASK);
        LdaAbsY(cpu, 0x8282, TASK_WORD_A);
        JSL_AWAY(0x8285, 0x80e445);   /* TaskSleep */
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
        /* Outside a lesson the palettes come from a table by course, chosen at $84:82B2. */
        SetAbsY(cpu, 0x8293, TASK_WORD_B, 0xffff);
        SetAbsY(cpu, 0x8299, TASK_WORD_A, 1);
        LdaAbs(cpu, 0x829f, LESSON);
        if (Beq(cpu, 0x82a2)) return JumpAway(cpu, 0x8482b2);
        SetAbsY(cpu, 0x82a4, TASK_WORD_C, LESSON_WATER_DAY);
        SetAbsY(cpu, 0x82aa, TASK_WORD_D, LESSON_WATER_NIGHT);
        Bra(cpu, 0x82b0);
        /* Water that ripples. Remember the sky and look for a change every frame. */
    case 0x82c3:
        LdaAbs(cpu, 0x82c3, ALTERNATE_COLORS);
        StaAbsY(cpu, 0x82c6, TASK_WORD_H);
        SetTaskUpdate(cpu, 0x82c9, 0x848533);   /* WaterRipple */
        for (;;) {
            SLEEP(0x82d5, 0);
            LdaAbs(cpu, 0x82dc, WATER_FROZEN);
            if (Bne(cpu, 0x82df)) break;
            Tyx(cpu, 0x82e1);
            LdaAbs(cpu, 0x82e2, ALTERNATE_COLORS);
            CmpAbsX(cpu, 0x82e5, TASK_WORD_H);
            if (!Beq(cpu, 0x82e8)) {
                /* Day or night has just begun: show the palette now, not at the next ripple. */
                StaAbsY(cpu, 0x82ea, TASK_WORD_H);
                Tax(cpu, 0x82ed);
                if (!Bne(cpu, 0x82ee)) {
                    LdxAbsY(cpu, 0x82f0, TASK_WORD_C);
                    Bra(cpu, 0x82f3);
                } else {
                    LdxAbsY(cpu, 0x82f5, TASK_WORD_D);
                }
                LdaAbs(cpu, 0x82f8, WATER_OFF);
                if (!Bne(cpu, 0x82fb)) {
                    GUEST_CALL(JslBody(cpu, 0x82fd, 0x84, WaterColorsCopy));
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
    DecTask(cpu, 0x8538, TASK_WORD_A);
    if (Bne(cpu, 0x853c)) return WaterRippleDone(cpu);
    /* The next step, and how long it stays. */
    LdaAbsX(cpu, 0x853e, TASK_WORD_B);
    IncA(cpu, 0x8541);
    AndImm(cpu, 0x8542, 3);
    StaAbsX(cpu, 0x8545, TASK_WORD_B);
    LdaWordTable(cpu, 0x8548, WATER_RIPPLE_FRAMES);
    StaAbsY(cpu, 0x854e, TASK_WORD_A);
    /* Day or night. */
    LdxAbsY(cpu, 0x8551, TASK_WORD_C);
    LdaAbs(cpu, 0x8554, ALTERNATE_COLORS);
    if (Beq(cpu, 0x8557)) return WaterColorsCopy(cpu);
    LdxAbsY(cpu, 0x8559, TASK_WORD_D);
    return WaterColorsCopy(cpu);
}

/* $84:855C: X = palette for day or night, Y = task. Copy the step in its word B to colors
 * $41-$47. */
static RecompReturn WaterColorsCopy(CpuState *cpu) {
    StxDp(cpu, 0x855c, 0xb0);
    LdaAbsY(cpu, 0x855e, TASK_WORD_B);
    LdaWordTable(cpu, 0x8561, WATER_RIPPLE_STEPS);
    AddDp(cpu, 0x8567, 0xb0);
    Tax(cpu, 0x856a);
    LdaImm(cpu, 0x856b, SEVEN_COLORS);
    LdyImm(cpu, 0x856e, WATER_COLOR);
    GUEST_CALL(JslGuest(cpu, 0x8571, 0x8090c8));   /* KdcHlePaletteCopy */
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
    SetTaskUpdate(cpu, 0x8586, 0x84869d);   /* SwitchBlink */
    SetAbsY(cpu, 0x8592, TASK_WORD_D, SKY_SWITCH_COLOR);
    /* Night first, if the course starts dark. */
    LdaAbs(cpu, 0x8598, ALTERNATE_COLORS);
    if (Beq(cpu, 0x859b)) goto at_85be;
    for (;;) {
        SetAbsY(cpu, 0x859d, TASK_WORD_B, 0);
        IncA(cpu, 0x85a3);
        StaAbsY(cpu, 0x85a4, TASK_WORD_A);
        SetAbsY(cpu, 0x85a7, TASK_WORD_C, SKY_SWITCH_NIGHT);
        do {
            SLEEP(0x85ad, 0);
            LdaAbs(cpu, 0x85b4, SKY_SWITCH_USES);
            if (Beq(cpu, 0x85b7)) goto at_85e1;
            LdaAbs(cpu, 0x85b9, ALTERNATE_COLORS);
        } while (Bne(cpu, 0x85bc));
    at_85be:
        /* Day. */
        SetAbsY(cpu, 0x85be, TASK_WORD_B, 0);
        IncA(cpu, 0x85c4);
        StaAbsY(cpu, 0x85c5, TASK_WORD_A);
        SetAbsY(cpu, 0x85c8, TASK_WORD_C, SKY_SWITCH_DAY);
        do {
            SLEEP(0x85ce, 0);
            LdaAbs(cpu, 0x85d5, SKY_SWITCH_USES);
            if (Beq(cpu, 0x85d8)) goto at_85e1;
            LdaAbs(cpu, 0x85da, ALTERNATE_COLORS);
        } while (Beq(cpu, 0x85dd));
        Bra(cpu, 0x85df);
    }
at_85e1:
    /* No uses left: the switch stays dark. */
    SetAbsY(cpu, 0x85e1, TASK_CALLBACK_PC, 0);
    LdxAbsY(cpu, 0x85e7, TASK_WORD_D);
    Txy(cpu, 0x85ea);
    LdxImm(cpu, 0x85eb, SKY_SWITCH_DEAD);
    LdaImm(cpu, 0x85ee, FOUR_COLORS);
    GUEST_CALL(JslGuest(cpu, 0x85f1, 0x8090c8));   /* KdcHlePaletteCopy */
    LdyDp(cpu, 0x85f5, DP_TASK);
    JmpLong(cpu, 0x85f7, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:85FB: Task type $75: the same for the spinner switch at colors $4C-$4F, by whether the
 * spinners turn. Never ends. */
static RecompReturn SpinnerSwitchColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x85fb, 0x84869d);   /* SwitchBlink */
    SetAbsY(cpu, 0x8607, TASK_WORD_D, SPINNER_SWITCH_COLOR);
    /* The spinners may turn from the start. */
    LdaAbs(cpu, 0x860d, SPINNERS_ON);
    if (Beq(cpu, 0x8610)) goto at_862e;
    for (;;) {
        SetAbsY(cpu, 0x8612, TASK_WORD_B, 0);
        IncA(cpu, 0x8618);
        StaAbsY(cpu, 0x8619, TASK_WORD_A);
        SetAbsY(cpu, 0x861c, TASK_WORD_C, SPINNERS_ON_COLORS);
        do {
            SLEEP(0x8622, 0);
            LdaAbs(cpu, 0x8629, SPINNERS_ON);
        } while (Bne(cpu, 0x862c));
    at_862e:
        /* Spinners at rest. */
        SetAbsY(cpu, 0x862e, TASK_WORD_B, 0);
        IncA(cpu, 0x8634);
        StaAbsY(cpu, 0x8635, TASK_WORD_A);
        SetAbsY(cpu, 0x8638, TASK_WORD_C, SPINNERS_OFF_COLORS);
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
    SetTaskUpdate(cpu, 0x864c, 0x84869d);   /* SwitchBlink */
    SetAbsY(cpu, 0x8658, TASK_WORD_D, WATER_SWITCH_COLOR);
    /* The water may be drained from the start. */
    LdaAbs(cpu, 0x865e, WATER_OFF);
    if (Beq(cpu, 0x8661)) goto at_867f;
    for (;;) {
        SetAbsY(cpu, 0x8663, TASK_WORD_B, 0);
        IncA(cpu, 0x8669);
        StaAbsY(cpu, 0x866a, TASK_WORD_A);
        SetAbsY(cpu, 0x866d, TASK_WORD_C, WATER_OFF_COLORS);
        do {
            SLEEP(0x8673, 0);
            LdaAbs(cpu, 0x867a, WATER_OFF);
        } while (Bne(cpu, 0x867d));
    at_867f:
        /* Water in the pool. */
        SetAbsY(cpu, 0x867f, TASK_WORD_B, 0);
        IncA(cpu, 0x8685);
        StaAbsY(cpu, 0x8686, TASK_WORD_A);
        SetAbsY(cpu, 0x8689, TASK_WORD_C, WATER_ON_COLORS);
        do {
            SLEEP(0x868f, 0);
            LdaAbs(cpu, 0x8696, WATER_OFF);
        } while (Beq(cpu, 0x8699));
        Bra(cpu, 0x869b);
    }
    }
}

/* $84:869D: Update callback of the switch tasks: every 4 frames copy the other of two
 * palettes. Word C = the first palette, word D = first color, word B = which one is next. */
static RecompReturn SwitchBlink(CpuState *cpu) {
    DecTask(cpu, 0x869d, TASK_WORD_A);
    if (!Bne(cpu, 0x86a1)) {
        SetAbsX(cpu, 0x86a3, TASK_WORD_A, 4);
        LdaAbsX(cpu, 0x86a9, TASK_WORD_B);
        Tay(cpu, 0x86ac);
        IncA(cpu, 0x86ad);
        AndImm(cpu, 0x86ae, 1);
        StaAbsX(cpu, 0x86b1, TASK_WORD_B);
        Tya(cpu, 0x86b4);
        AslA(cpu, 0x86b5);
        AslA(cpu, 0x86b6);
        AslA(cpu, 0x86b7);
        AddAbsX(cpu, 0x86b8, TASK_WORD_C);
        LdyAbsX(cpu, 0x86bc, TASK_WORD_D);
        Tax(cpu, 0x86bf);
        LdaImm(cpu, 0x86c0, FOUR_COLORS);
        JmpLong(cpu, 0x86c3, 0x80);
        return KdcHlePaletteCopy(cpu);
    }
    return Rtl(cpu, 0x86c7);
}

/* $84:86C8: Task type $78, for the player in word B: after a press of A during the shot,
 * swap five colors of the ball between two palettes 15 times, every 2 frames. In water the
 * pair is another. Ends early when an ability starts or the press no longer counts. */
static RecompReturn BallFlash(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x86c8, TASK_WORD_A, 0);
    /* Colors and palettes of player 1's ball, or of player 2's. */
    SetAbsY(cpu, 0x86ce, TASK_WORD_C, BALL_COLOR);
    LdaImm(cpu, 0x86d4, 0);
    LdxAbsY(cpu, 0x86d7, TASK_WORD_B);
    if (!Beq(cpu, 0x86da)) {
        SetAbsY(cpu, 0x86dc, TASK_WORD_C, BALL_2_COLOR);
        LdaImm(cpu, 0x86e2, BALL_FLASH_PLAYER_2);
    }
    AddImm(cpu, 0x86e5, 0xee00);
    StaAbsY(cpu, 0x86e9, TASK_WORD_D);
    SetTaskUpdate(cpu, 0x86ec, 0x848749);   /* BallFlashTest */
    SetAbsY(cpu, 0x86f8, TASK_LOOPS, BALL_FLASHES);
    for (;;) {
        SLEEP(0x86fe, 1);
        /* The other of the two palettes, ten bytes each. */
        LdaAbsY(cpu, 0x8705, TASK_WORD_A);
        EorImm(cpu, 0x8708, 1);
        StaAbsY(cpu, 0x870b, TASK_WORD_A);
        OraImm(cpu, 0x870e, STEP_FIVE_COLORS);
        StaLong(cpu, 0x8711, WRMPYA);
        LdaAbsY(cpu, 0x8715, TASK_WORD_D);
        AddLong(cpu, 0x8718, RDMPYL);
        StaDp(cpu, 0x871d, 0xb0);
        LdxAbsY(cpu, 0x871f, TASK_WORD_B);
        LdaAbsX(cpu, 0x8722, PLAYER_IN_WATER);
        if (!Beq(cpu, 0x8725)) {
            /* In water the ball has other colors, $28 bytes further on. */
            LdaDp(cpu, 0x8727, 0xb0);
            AddImm(cpu, 0x8729, 0x28);
            StaDp(cpu, 0x872d, 0xb0);
        }
        LdaAbsY(cpu, 0x872f, TASK_WORD_C);
        Tay(cpu, 0x8732);
        LdxDp(cpu, 0x8733, 0xb0);
        LdaImm(cpu, 0x8735, FIVE_COLORS);
        GUEST_CALL(JslGuest(cpu, 0x8738, 0x8090c8));   /* KdcHlePaletteCopy */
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
 * BRAKE_TIME of its player runs. */
static RecompReturn BallFlashTest(CpuState *cpu) {
    LdxAbsY(cpu, 0x8749, TASK_WORD_B);
    LdaAbsX(cpu, 0x874c, PLAYER_EFFECT);
    if (Bne(cpu, 0x874f)) return BallFlashEnd(cpu);
    LdaAbsX(cpu, 0x8751, PLAYER_BRAKE_TIME);
    if (Beq(cpu, 0x8754)) return BallFlashEnd(cpu);
    return Rtl(cpu, 0x8756);
}

/* $84:8757: Load the ball's own palette again, set 3 or 4 by player, and end the task. */
static RecompReturn BallFlashEnd(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x8757, 3);
    LdxAbsY(cpu, 0x875a, TASK_WORD_B);
    if (!Beq(cpu, 0x875d)) LdaImm(cpu, 0x875f, 4);
    JSL_AWAY(0x8762, 0x80d2fe);   /* PaletteLoad */
    LdyDp(cpu, 0x8766, DP_TASK);
    JmpLong(cpu, 0x8768, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:8BF4: Task type $05, on the title screen: a gleam over colors $71-$75 in four steps,
 * three times in a row, first after 2 seconds and then every 5. The callback animates the
 * colors from $10. */
static RecompReturn TitleColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8bf4, TASK_WORD_H, 0);
    SetAbsY(cpu, 0x8bfa, TASK_WORD_D, 2);
    SetTaskUpdate(cpu, 0x8c00, 0x848c87);   /* TitleFlicker */
    SLEEP(0x8c0c, 119);
    for (;;) {
        /* Three gleams in a row, then a rest. */
        SetAbsY(cpu, 0x8c13, TASK_LOOPS, 3);
        for (;;) {
            SetAbsY(cpu, 0x8c19, TASK_WORD_B, 0);
            SetAbsY(cpu, 0x8c1f, TASK_LOOPS_A, 4);
            for (;;) {
                GUEST_CALL(JsrBody(cpu, 0x8c25, TitleGleamStep));
                IncTask(cpu, 0x8c28, TASK_WORD_B);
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

/* $84:8C4E: Copy the five colors of the step in word B to $71-$75. Y = task. */
static RecompReturn TitleGleamStep(CpuState *cpu) {
    LdaAbsY(cpu, 0x8c4e, TASK_WORD_B);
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
    DecTask(cpu, 0x8c87, TASK_WORD_D);
    if (!Bne(cpu, 0x8c8b)) {
        SetAbsY(cpu, 0x8c8d, TASK_WORD_D, 2);
        LdxImm(cpu, 0x8c93, TITLE_COLORS_A);
        LdaAbsY(cpu, 0x8c96, TASK_WORD_H);
        EorImm(cpu, 0x8c99, 1);
        StaAbsY(cpu, 0x8c9c, TASK_WORD_H);
        if (!Beq(cpu, 0x8c9f)) LdxImm(cpu, 0x8ca1, TITLE_COLORS_B);
        LdyImm(cpu, 0x8ca4, 0x10);
        LdaImm(cpu, 0x8ca7, 0x60);
        GUEST_CALL(JslGuest(cpu, 0x8caa, 0x8090c8));   /* KdcHlePaletteCopy */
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
    StaAbsY(cpu, 0x8cb9, TASK_WORD_A);
    LdaLongX(cpu, 0x8cbc, LEADER_COLOR_B);
    StaAbsY(cpu, 0x8cc0, TASK_WORD_C);
    SetAbsY(cpu, 0x8cc3, TASK_WORD_B, 1);
    StaAbsY(cpu, 0x8cc9, TASK_WORD_D);
    StaAbsY(cpu, 0x8ccc, TASK_WORD_H);
    DecA(cpu, 0x8ccf);
    StaAbsY(cpu, 0x8cd0, TASK_WORD_I);
    SetTaskUpdate(cpu, 0x8cd3, 0x848d37);   /* CourseSelectGlow */
    /* Has the match changed the results since they were last shown here? */
    LdaAbs(cpu, 0x8cdf, MATCH_WINS);
    CmpAbs(cpu, 0x8ce2, MATCH_WINS_SHOWN);
    if (!Bne(cpu, 0x8ce5)) {
        LdaAbs(cpu, 0x8ce7, MATCH_WINS_PLAYER_2);
        CmpAbs(cpu, 0x8cea, MATCH_WINS_PLAYER_2_SHOWN);
        if (!Bne(cpu, 0x8ced)) {
            LdaAbs(cpu, 0x8cef, MATCH_TIES);
            CmpAbs(cpu, 0x8cf2, MATCH_TIES_SHOWN);
            if (Beq(cpu, 0x8cf5)) goto at_8d03;
        }
    }
    /* Yes: blink. */
    SetTaskDraw(cpu, 0x8cf7, 0x848d8f);   /* CourseSelectLeaderBlink */
    do {
    at_8d03:
        /* Wait for the choice. */
        SLEEP(0x8d03, 0);
        LdaAbs(cpu, 0x8d0a, COURSE_CHOSEN);
    } while (Beq(cpu, 0x8d0d));
    for (;;) {
        /* The chosen course flashes between its two palettes. */
        LdxImm(cpu, 0x8d0f, COURSE_BLINK_A);
        LdyImm(cpu, 0x8d12, 0xd720);
        GUEST_CALL(JslBody(cpu, 0x8d15, 0x83, MatchCourseColors));
        LdyDp(cpu, 0x8d19, DP_TASK);
        SLEEP(0x8d1b, 1);
        LdxImm(cpu, 0x8d22, COURSE_BLINK_B);
        LdyImm(cpu, 0x8d25, 0xd748);
        GUEST_CALL(JslBody(cpu, 0x8d28, 0x83, MatchCourseColors));
        LdyDp(cpu, 0x8d2c, DP_TASK);
        SLEEP(0x8d2e, 1);
        Bra(cpu, 0x8d35);
    }
    }
}

/* $84:8D37: Update callback of CourseSelectColors: every 4 frames the next of four steps for
 * colors $3B-$3F, and the sprite for the extra courses if they are open. */
static RecompReturn CourseSelectGlow(CpuState *cpu) {
    DecTask(cpu, 0x8d37, TASK_WORD_H);
    if (!Bne(cpu, 0x8d3b)) {
        LdaAbsY(cpu, 0x8d3d, TASK_WORD_I);
        IncA(cpu, 0x8d40);
        AndImm(cpu, 0x8d41, 3);
        StaAbsY(cpu, 0x8d44, TASK_WORD_I);
        OraImm(cpu, 0x8d47, STEP_FIVE_COLORS);
        StaLong(cpu, 0x8d4a, WRMPYA);
        SetAbsY(cpu, 0x8d4e, TASK_WORD_H, 4);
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
    SetDp(cpu, 0x8d7a, 0xc0, 0x82f3);
    SetDp(cpu, 0x8d7f, 0xc2, 0x36);
    LdyImm(cpu, 0x8d84, 0x1b);
    LdaImm(cpu, 0x8d87, 1);
    JmpLong(cpu, 0x8d8a, 0x80);
    return KdcSpriteQueueEnqueue(cpu);
}

/* $84:8D8E: An RTL behind a jump, never reached. */
static RecompReturn ColorTaskLeftoverReturn(CpuState *cpu) {
    return Rtl(cpu, 0x8d8e);
}

/* $84:8D8F: Draw callback of CourseSelectColors: every 8 frames switch the leader's number,
 * one or two colors, between white and the color of the leader. */
static RecompReturn CourseSelectLeaderBlink(CpuState *cpu) {
    DecTask(cpu, 0x8d8f, TASK_WORD_B);
    if (Bne(cpu, 0x8d93)) return CourseSelectColorsDone(cpu);
    SetAbsY(cpu, 0x8d95, TASK_WORD_B, 8);
    LdaImm(cpu, 0x8d9b, FIRST_HALF);
    TsbAbs(cpu, 0x8d9e, PALETTES_CHANGED);
    EorAbsX(cpu, 0x8da1, TASK_WORD_D);
    StaAbsX(cpu, 0x8da4, TASK_WORD_D);
    LdaImm(cpu, 0x8da7, WHITE);
    LdxAbsY(cpu, 0x8daa, TASK_WORD_D);
    if (!Beq(cpu, 0x8dad)) {
        /* The color of the last match's winner, or of a tie. */
        LdxAbs(cpu, 0x8daf, LAST_MATCH_WINNER);
        LdaLongX(cpu, 0x8db2, LEADER_COLORS);
    }
    LdxAbsY(cpu, 0x8db6, TASK_WORD_A);
    StaAbsX(cpu, 0x8db9, PALETTE_COLORS);
    LdxAbsY(cpu, 0x8dbc, TASK_WORD_C);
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
    SetTaskUpdate(cpu, 0x8dd7, 0x848e24);   /* MedalScreenScroll */
    SetAbsY(cpu, 0x8de3, TASK_WORD_B, 0);
    for (;;) {
        LdaAbsY(cpu, 0x8de9, TASK_WORD_B);
        /* Six steps lead through four shades and back. */
        IncA(cpu, 0x8dec);
        CmpImm(cpu, 0x8ded, 6);
        if (!Bcc(cpu, 0x8df0)) LdaImm(cpu, 0x8df2, 0);
        StaAbsY(cpu, 0x8df5, TASK_WORD_B);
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
        SetAbsY(cpu, 0x8e2b, TASK_WORD_B, 0);
        SetAbsY(cpu, 0x8e31, TASK_LOOPS, 6);
        for (;;) {
            GUEST_CALL(JsrBody(cpu, 0x8e37, MapSelectGlowStep));
            IncTask(cpu, 0x8e3a, TASK_WORD_B);
            SLEEP(0x8e3e, 7);
            DecTask(cpu, 0x8e45, TASK_LOOPS);
            if (Beq(cpu, 0x8e49)) break;
            JmpAbs(cpu, 0x8e4b);
        }
        /* And down. */
        SetAbsY(cpu, 0x8e4e, TASK_LOOPS, 6);
        for (;;) {
            DecTask(cpu, 0x8e54, TASK_WORD_B);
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

/* $84:8E6D: Copy the two colors of the step in word B. Y = task. */
static RecompReturn MapSelectGlowStep(CpuState *cpu) {
    LdaAbsY(cpu, 0x8e6d, TASK_WORD_B);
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
