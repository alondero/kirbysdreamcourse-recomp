/* The status bar and the portraits of the players, $84:9867-$84:9D96 and $84:A27F-$84:A553.
 *
 * One task owns the bar at the bottom of the screen, on a course and on the two-player
 * course select. Its update callback takes events from the ring HUD_EVENTS: each one is a
 * change of the score or energy, which bank $83 enters into the bar as text. The bar appears
 * before the first event, waits 20 frames between two, stays for 90 frames after the last
 * one and is hidden again.
 *
 * Its draw callback blinks the frame and the light of a player who can use his ability, and
 * draws the portraits. A portrait is a picture in VRAM: the task remembers for which ability
 * it was loaded and queues an upload when that has changed, or when it has set its memory to
 * an impossible value. PLAYER_ABILITY holds an ability up to 11; from 12 on it is a face,
 * which the other tasks here use to show how a player feels about his result.
 *
 * docs/shot-panel-and-status-bar.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PALETTES_CHANGED = 0xa0,
    COLOR_87 = 0x050e, COLOR_97 = 0x052e,
    TASK_COLOR_STEP = 0x5a1c, TASK_COLOR_TIME = 0x5a9c, TASK_FRAME_STEP = 0x5b1c,
    HUD_EVENT_NEXT = 0x68f6,
    ABILITY_SPENT_2 = 0xd860,
    PLAYER_2_ABILITY_TIMER = 0xd864,
    STATUS_COLOR_LIST = 0x8499ec, STATUS_STEP_HANDLERS = 0x9913, REACTION_HANDLERS = 0xa2cf,
    LIGHT_STEPS = 0x849d97, LIGHT_STEPS_PLAYER_2 = 0x849db9, FRAME_STEPS = 0x849ddb,
    PORTRAIT_UPLOADS = 0x849e07, PORTRAIT_UPLOADS_PLAYER_2 = 0x84a043,
    EXCHANGE_UPLOADS = 0x84a3ee, EXCHANGE_TIMES = 0x84a3f0, COUNTDOWN_ABILITY_UPLOADS = 0x84a554,
    COUNTDOWN_NUMBER_UPLOADS = 0x84a584, COUNTDOWN_TIMES = 0x84a5ac, STATUS_SHADES = 0x98ce9c,
    STATUS_SHADES_COLOR_1F = 0x98ce9e, FRAME_SHADES = 0x98d4a8, FRAME_SHADES_PLAYER_2 = 0x98d4b0,
    LIGHT_SHADES = 0x98d4b8,

    /* The words of the status bar's task. What the portraits show, or an impossible value to
     * have them loaded again: */
    SHOWN_ABILITY = TASK_WORD_B, SHOWN_SPENT = TASK_WORD_I,
    SHOWN_ABILITY_PLAYER_2 = TASK_WORD_A, SHOWN_SPENT_PLAYER_2 = TASK_WORD_E,
    SHOWN_SHOT = TASK_WORD_F, SHOWN_STOPPED = TASK_WORD_J, SHOWN_STOPPED_PLAYER_2 = TASK_WORD_G,
    /* Step of the events (0-3), its countdown, step of the lights. */
    STATUS_STEP = TASK_WORD_C, STATUS_COUNTDOWN = TASK_WORD_D, LIGHT_STEP = TASK_WORD_H,

    /* The words of a reaction task: 1 until the face has settled, player offset, face. */
    REACTION_RUNS = TASK_WORD_A, REACTION_PLAYER = TASK_WORD_B, REACTION = TASK_WORD_C,

    /* The words of the UFO's task: frames to the next step, step, 1 shows the number. */
    COUNTDOWN_TIME = TASK_WORD_I, COUNTDOWN_STEP = TASK_WORD_H, COUNTDOWN_NUMBER = TASK_WORD_E,

    /* Values. */
    SECOND_HALF = 2, SHOT_RUNS = 2, REACTION_ALONE = 3, STATUS_STEPS = 4, POSE_A = 0xa,
    REACTIONS = 0xa, POSE_B = 0xb, FIRST_FACE = 0xc, EVENT_WAIT = 0x14, TIMER_HALF = 0x1e,
    EVENT_RING_BYTES = 0x1f, SOUND_EXCHANGE = 0x38, FRAMES_PER_SECOND = 0x3c,
    SOUND_COUNTDOWN = 0x42, LAST_EVENT_WAIT = 0x5a, LIGHT_COLOR = 0x132,
    LIGHT_COLOR_PLAYER_2 = 0x152, OUT_OF_PLAY = 0x8000, SELECT_PORTRAIT_LAYOUT = 0x89e3,
    SELECT_PORTRAIT_LAYOUT_PLAYER_2 = 0x89f7, SELECT_FACE_LAYOUT = 0x8a0b,
    SELECT_FACE_LAYOUT_PLAYER_2 = 0x8a1f, FACE_LAYOUT = 0x906a, FACE_LAYOUT_PLAYER_2 = 0x907e,
    PORTRAIT_LAYOUT = 0x9092, PORTRAIT_LAYOUT_PLAYER_2 = 0x90a6, SHOW_AGAIN = 0x9999,
    PORTRAIT_PLAIN = 0x9e67, PORTRAIT_TIMED = 0x9e78, PORTRAIT_PLAIN_PLAYER_2 = 0xa0a3,
    PORTRAIT_TIMED_PLAYER_2 = 0xa0b4,
};

static RecompReturn StatusBarStart(CpuState *cpu);
static RecompReturn StatusBarUpdate(CpuState *cpu);
static RecompReturn StatusBarTakeEvent(CpuState *cpu);
static RecompReturn StatusBarHold(CpuState *cpu);
static RecompReturn StatusBarColors(CpuState *cpu);
static RecompReturn StatusBarPortraitCheck(CpuState *cpu);
static RecompReturn StatusBarPortraitCheckPlayer2(CpuState *cpu);
static RecompReturn PortraitReactionJoy(CpuState *cpu);
static RecompReturn PortraitReactionDone(CpuState *cpu);

/* $84:9867: Task type $0F: the status bar on the two-player course select, without the
 * changing colors. */
static RecompReturn StatusBarCourseSelect(CpuState *cpu) {
    SetTaskUpdate(cpu, 0x9867, AT(StatusBarUpdate));
    Bra(cpu, 0x9873);
    return StatusBarStart(cpu);
}

/* $84:9875: Task type $0E: the status bar on a course. */
static RecompReturn StatusBarCourse(CpuState *cpu) {
    SetTaskUpdate(cpu, 0x9875, AT(StatusBarCourseUpdate));
    return StatusBarStart(cpu);
}

/* $84:9881: The start of both status bar tasks, X = Y = task: empty the event ring, remember
 * what the portraits show and leave the rest to the callbacks. */
static RecompReturn StatusBarStart(CpuState *cpu) {
    SetTaskDraw(cpu, 0x9881, AT(StatusBarDraw));
    StzAbsX(cpu, 0x988d, STATUS_STEP);
    StzAbsX(cpu, 0x9890, STATUS_COUNTDOWN);
    SetAbs(cpu, 0x9893, HUD_EVENTS_ON, 1);
    StzAbs(cpu, 0x9899, HUD_EVENT_NEXT);
    StzAbs(cpu, 0x989c, HUD_EVENT_CURSOR);
    StzAbs(cpu, 0x989f, LAST_SCENE_BUSY);
    /* What the portraits show now, plus one, so that both are loaded in the first frame. */
    LdaAbs(cpu, 0x98a2, PLAYER_ABILITY);
    IncA(cpu, 0x98a5);
    StaAbsX(cpu, 0x98a6, SHOWN_ABILITY);
    LdaAbs(cpu, 0x98a9, PLAYER_2_ABILITY);
    IncA(cpu, 0x98ac);
    StaAbsX(cpu, 0x98ad, SHOWN_ABILITY_PLAYER_2);
    LdaAbs(cpu, 0x98b0, PLAYER_ABILITY_SPENT);
    StaAbsX(cpu, 0x98b3, SHOWN_SPENT);
    LdaAbs(cpu, 0x98b6, ABILITY_SPENT_2);
    StaAbsX(cpu, 0x98b9, SHOWN_SPENT_PLAYER_2);
    StzAbsX(cpu, 0x98bc, LIGHT_STEP);
    /* The shot, and whether each ball lies still. */
    LdaAbs(cpu, 0x98bf, SHOT_STARTED);
    StaAbsX(cpu, 0x98c2, SHOWN_SHOT);
    LdaAbs(cpu, 0x98c5, PLAYER_STOPPED);
    StaAbsX(cpu, 0x98c8, SHOWN_STOPPED);
    LdaAbs(cpu, 0x98cb, PLAYER_2_STOPPED);
    StaAbsX(cpu, 0x98ce, SHOWN_STOPPED_PLAYER_2);
    StzAbsX(cpu, 0x98d1, TASK_COLOR_STEP);
    StzAbsX(cpu, 0x98d4, TASK_COLOR_TIME);
    /* The callbacks do the rest. */
    LdyDp(cpu, 0x98d7, DP_TASK);
    SetAbsY(cpu, 0x98d9, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0x98df, StatusBarStart);
    return Rtl(cpu, 0x98eb);
}

/* $84:98EC: Update callback of StatusBarCourse: the two colors, then the events. */
static RecompReturn StatusBarCourseUpdate(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x98ec, StatusBarColors));
    LdxDp(cpu, 0x98ef, DP_TASK);
    Txy(cpu, 0x98f1);
    return StatusBarUpdate(cpu);
}

/* $84:98F2: Update callback, X = Y = task: when an event waits or the bar is still up, do
 * the step STATUS_STEP, 0-3. Another value stops the machine. */
static RecompReturn StatusBarUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0x98f2, HUD_EVENTS_ON);
    if (!Bne(cpu, 0x98f5)) return Rtl(cpu, 0x98f7);
    /* The bar is hidden and no event waits. */
    LdaAbs(cpu, 0x98f8, LAST_SCENE_BUSY);
    if (!Bne(cpu, 0x98fb)) {
        LdaAbs(cpu, 0x98fd, HUD_EVENT_NEXT);
        CmpAbs(cpu, 0x9900, HUD_EVENT_CURSOR);
        if (!Bne(cpu, 0x9903)) return Rtl(cpu, 0x9905);
    }
    /* Do the step. */
    LdaAbsX(cpu, 0x9906, STATUS_STEP);
    CmpImm(cpu, 0x9909, STATUS_STEPS);
    while (Bcs(cpu, 0x990c)) {}
    AslA(cpu, 0x990e);
    Tax(cpu, 0x990f);
    return JmpTableAway(cpu, 0x9910, STATUS_STEP_HANDLERS);
}

/* $84:991B: Step 0: the first event has come. Show the bar and wait 20 frames. */
static RecompReturn StatusBarShow(CpuState *cpu) {
    IncTask(cpu, 0x991b, STATUS_STEP);
    SetAbsX(cpu, 0x991f, STATUS_COUNTDOWN, EVENT_WAIT);
    IncAbs(cpu, 0x9925, LAST_SCENE_BUSY);
    return JmlBody(cpu, 0x9928, StatusBarShowForEvent);
}

/* $84:992C: Step 1: count STATUS_COUNTDOWN down, then go to step 2 in the same frame. */
static RecompReturn StatusBarWait(CpuState *cpu) {
    DecTask(cpu, 0x992c, STATUS_COUNTDOWN);
    if (Bne(cpu, 0x9930)) return Rtl(cpu, 0x9905);
    IncAbsX(cpu, 0x9932, STATUS_STEP);
    return StatusBarTakeEvent(cpu);
}

/* $84:9935: Step 2: enter one event into the bar and show it. If more wait, go back to step
 * 1, else hold the bar for 90 frames. */
static RecompReturn StatusBarTakeEvent(CpuState *cpu) {
    /* Change the number, write it into the bar, show the bar. */
    LdxAbs(cpu, 0x9935, HUD_EVENT_NEXT);
    LdaAbsX(cpu, 0x9938, HUD_EVENTS);
    GUEST_CALL(JslBody(cpu, 0x993b, EnergyChange));
    GUEST_CALL(JslBody(cpu, 0x993f, StatusBarEnergy));
    GUEST_CALL(JslBody(cpu, 0x9943, StatusBarShowForEvent));
    LdxDp(cpu, 0x9947, DP_TASK);
    Txy(cpu, 0x9949);
    /* The next of 16 places in the ring. */
    LdaAbs(cpu, 0x994a, HUD_EVENT_NEXT);
    IncA(cpu, 0x994d);
    IncA(cpu, 0x994e);
    AndImm(cpu, 0x994f, EVENT_RING_BYTES);
    StaAbs(cpu, 0x9952, HUD_EVENT_NEXT);
    CmpAbs(cpu, 0x9955, HUD_EVENT_CURSOR);
    if (!Beq(cpu, 0x9958)) {
        SetAbsX(cpu, 0x995a, STATUS_COUNTDOWN, EVENT_WAIT);
        DecAbsX(cpu, 0x9960, STATUS_STEP);
        return Rtl(cpu, 0x9963);
    }
    SetAbsX(cpu, 0x9964, STATUS_COUNTDOWN, LAST_EVENT_WAIT);
    IncAbsX(cpu, 0x996a, STATUS_STEP);
    return StatusBarHold(cpu);
}

/* $84:996D: Step 3, Y = task: hide the bar when its time is over, but not while the
 * portraits change places. An event that comes earlier goes to step 1. */
static RecompReturn StatusBarHold(CpuState *cpu) {
    Tyx(cpu, 0x996d);
    /* Another event. */
    LdaAbs(cpu, 0x996e, HUD_EVENT_NEXT);
    CmpAbs(cpu, 0x9971, HUD_EVENT_CURSOR);
    if (!Beq(cpu, 0x9974)) {
        SetAbsX(cpu, 0x9976, STATUS_COUNTDOWN, EVENT_WAIT);
        SetAbsX(cpu, 0x997c, STATUS_STEP, 1);
        return Rtl(cpu, 0x9982);
    }
    LdaAbs(cpu, 0x9983, PORTRAIT_EXCHANGE);
    if (!Bne(cpu, 0x9986)) {
        /* The time is over. */
        DecAbsX(cpu, 0x9988, STATUS_COUNTDOWN);
        if (!Bne(cpu, 0x998b)) {
            StzAbsX(cpu, 0x998d, STATUS_STEP);
            StzAbs(cpu, 0x9990, LAST_SCENE_BUSY);
            return JmlBody(cpu, 0x9993, KdcHleAimStatusHide);
        }
    }
    return Rtl(cpu, 0x9997);
}

/* $84:9998: With two players and no menu open, cycle colors $1E and $1F by a list of times
 * and shades. */
static RecompReturn StatusBarColors(CpuState *cpu) {
    enum { COLOR_ENTRY = 0xb6 };
    LdxDp(cpu, 0x9998, DP_TASK);
    LdaAbs(cpu, 0x999a, TWO_PLAYER);
    if (!Beq(cpu, 0x999d)) {
        LdaAbs(cpu, 0x999f, MENU_OPEN);
        if (!Beq(cpu, 0x99a2)) {
            /* A menu is open: start from the beginning later. */
            StzAbsX(cpu, 0x99a4, TASK_COLOR_STEP);
            StzAbsX(cpu, 0x99a7, TASK_COLOR_TIME);
            return Rts(cpu, 0x99aa);
        }
        DecAbsX(cpu, 0x99ab, TASK_COLOR_TIME);
        if (!Bpl(cpu, 0x99ae)) {
            Txy(cpu, 0x99b0);
            /* The next entry of the list, or the first one after the last. */
            LdxAbsY(cpu, 0x99b1, TASK_COLOR_STEP);
            Inx(cpu, 0x99b4);
            Inx(cpu, 0x99b5);
            for (;;) {
                LdaLongX(cpu, 0x99b6, STATUS_COLOR_LIST);
                if (Bpl(cpu, 0x99ba)) break;
                LdxImm(cpu, 0x99bc, 0);
                Bra(cpu, 0x99bf);
            }
            StaDp(cpu, 0x99c1, COLOR_ENTRY);
            Txa(cpu, 0x99c3);
            StaAbsY(cpu, 0x99c4, TASK_COLOR_STEP);
            /* Low byte: frames. High byte: which two shades. */
            LdaDp(cpu, 0x99c7, COLOR_ENTRY);
            AndImm(cpu, 0x99c9, 0xff);
            DecA(cpu, 0x99cc);
            StaAbsY(cpu, 0x99cd, TASK_COLOR_TIME);
            LdaDp(cpu, 0x99d0, COLOR_ENTRY);
            Xba(cpu, 0x99d2);
            AndImm(cpu, 0x99d3, 0xff);
            Tax(cpu, 0x99d6);
            LdaLongX(cpu, 0x99d7, STATUS_SHADES);
            StaAbs(cpu, 0x99db, COLOR_1E);
            LdaLongX(cpu, 0x99de, STATUS_SHADES_COLOR_1F);
            StaAbs(cpu, 0x99e2, COLOR_1F);
            LdaImm(cpu, 0x99e5, 1);
            TsbAbs(cpu, 0x99e8, PALETTES_CHANGED);
        }
    }
    return Rts(cpu, 0x99eb);
}

/* $84:99FA: Draw callback of both tasks: the blinking frame and light of each player's
 * ability, the uploads for portraits that have changed, and the sprites of the portraits. */
static RecompReturn StatusBarDraw(CpuState *cpu) {
    enum { PICTURE = 0xba };
    /* The frame of player 1's ability blinks if he has one that is not spent, is in play,
     * not in water, not in pose 10 or 11, and it is his turn. */
    LdyDp(cpu, 0x99fa, DP_TASK);
    LdxAbsY(cpu, 0x99fc, TASK_FRAME_STEP);
    LdaAbs(cpu, 0x99ff, PLAYER_ABILITY_SPENT);
    if (!Bmi(cpu, 0x9a02)) {
        LdaAbs(cpu, 0x9a04, PLAYER_ABILITY);
        if (!Beq(cpu, 0x9a07)) {
            LdaAbs(cpu, 0x9a09, PLAYER_FELL_OUT);
            CmpImm(cpu, 0x9a0c, OUT_OF_PLAY);
            if (!Beq(cpu, 0x9a0f)) {
                LdaAbs(cpu, 0x9a11, PLAYER_IN_WATER);
                if (!Bne(cpu, 0x9a14)) {
                    LdaAbs(cpu, 0x9a16, PLAYER_POSE);
                    CmpImm(cpu, 0x9a19, POSE_B);
                    if (!Beq(cpu, 0x9a1c)) {
                        CmpImm(cpu, 0x9a1e, POSE_A);
                        if (!Beq(cpu, 0x9a21)) {
                            LdaAbs(cpu, 0x9a23, TURN);
                            if (Beq(cpu, 0x9a26)) goto frame_first;
                        }
                    }
                }
            }
        }
    }
    LdxImm(cpu, 0x9a28, 0);
frame_first:
    LdaLongX(cpu, 0x9a2b, FRAME_STEPS);
    AndImm(cpu, 0x9a2f, 0xff);
    LdaWordTable(cpu, 0x9a32, FRAME_SHADES);
    StaAbs(cpu, 0x9a38, COLOR_87);
    /* The same for player 2. */
    LdxAbsY(cpu, 0x9a3b, TASK_FRAME_STEP);
    LdaAbs(cpu, 0x9a3e, ABILITY_SPENT_2);
    if (!Bmi(cpu, 0x9a41)) {
        LdaAbs(cpu, 0x9a43, PLAYER_2_ABILITY);
        if (!Beq(cpu, 0x9a46)) {
            LdaAbs(cpu, 0x9a48, PLAYER_2_FELL_OUT);
            CmpImm(cpu, 0x9a4b, OUT_OF_PLAY);
            if (!Beq(cpu, 0x9a4e)) {
                LdaAbs(cpu, 0x9a50, PLAYER_2_IN_WATER);
                if (!Bne(cpu, 0x9a53)) {
                    LdaAbs(cpu, 0x9a55, PLAYER_2_POSE);
                    CmpImm(cpu, 0x9a58, POSE_B);
                    if (!Beq(cpu, 0x9a5b)) {
                        CmpImm(cpu, 0x9a5d, POSE_A);
                        if (!Beq(cpu, 0x9a60)) {
                            LdaAbs(cpu, 0x9a62, TURN);
                            if (Bne(cpu, 0x9a65)) goto frame_second;
                        }
                    }
                }
            }
        }
    }
    LdxImm(cpu, 0x9a67, 0);
frame_second:
    LdaLongX(cpu, 0x9a6a, FRAME_STEPS);
    AndImm(cpu, 0x9a6e, 0xff);
    LdaWordTable(cpu, 0x9a71, FRAME_SHADES_PLAYER_2);
    StaAbs(cpu, 0x9a77, COLOR_97);
    /* The next step of the blink; a negative byte ends the list. */
    LdaAbsY(cpu, 0x9a7a, TASK_FRAME_STEP);
    IncA(cpu, 0x9a7d);
    StaAbsY(cpu, 0x9a7e, TASK_FRAME_STEP);
    Tax(cpu, 0x9a81);
    LdaLongX(cpu, 0x9a82, FRAME_STEPS);
    if (!Bpl(cpu, 0x9a86)) SetAbsY(cpu, 0x9a88, TASK_FRAME_STEP, 0);
    /* The light in the portrait, player 1. Only the ability and the turn count here. */
    LdxDp(cpu, 0x9a8e, DP_TASK);
    LdyAbsX(cpu, 0x9a90, LIGHT_STEP);
    LdaAbs(cpu, 0x9a93, PLAYER_ABILITY_SPENT);
    if (!Bmi(cpu, 0x9a96)) {
        LdaAbs(cpu, 0x9a98, PLAYER_ABILITY);
        if (!Beq(cpu, 0x9a9b)) {
            LdaAbs(cpu, 0x9a9d, TURN);
            if (Beq(cpu, 0x9aa0)) goto light_first;
        }
    }
    LdyImm(cpu, 0x9aa2, 0);
light_first:
    Tyx(cpu, 0x9aa5);
    LdaLongX(cpu, 0x9aa6, LIGHT_STEPS);
    AndImm(cpu, 0x9aaa, 0xff);
    LdaWordTable(cpu, 0x9aad, LIGHT_SHADES);
    LdyImm(cpu, 0x9ab3, LIGHT_COLOR);
    StaAbsY(cpu, 0x9ab6, PALETTE_COLORS);
    /* And player 2. */
    LdxDp(cpu, 0x9ab9, DP_TASK);
    LdyAbsX(cpu, 0x9abb, LIGHT_STEP);
    LdaAbs(cpu, 0x9abe, ABILITY_SPENT_2);
    if (!Bmi(cpu, 0x9ac1)) {
        LdaAbs(cpu, 0x9ac3, PLAYER_2_ABILITY);
        if (!Beq(cpu, 0x9ac6)) {
            LdaAbs(cpu, 0x9ac8, TURN);
            if (Bne(cpu, 0x9acb)) goto light_second;
        }
    }
    LdyImm(cpu, 0x9acd, 0);
light_second:
    Tyx(cpu, 0x9ad0);
    LdaLongX(cpu, 0x9ad1, LIGHT_STEPS_PLAYER_2);
    AndImm(cpu, 0x9ad5, 0xff);
    LdaWordTable(cpu, 0x9ad8, LIGHT_SHADES);
    LdyImm(cpu, 0x9ade, LIGHT_COLOR_PLAYER_2);
    StaAbsY(cpu, 0x9ae1, PALETTE_COLORS);
    LdaAbs(cpu, 0x9ae4, PALETTES_CHANGED);
    OraImm(cpu, 0x9ae7, SECOND_HALF);
    StaAbs(cpu, 0x9aea, PALETTES_CHANGED);
    /* The next step of the lights. */
    LdxDp(cpu, 0x9aed, DP_TASK);
    IncAbsX(cpu, 0x9aef, LIGHT_STEP);
    LdyAbsX(cpu, 0x9af2, LIGHT_STEP);
    Tyx(cpu, 0x9af5);
    LdaLongX(cpu, 0x9af6, LIGHT_STEPS);
    AndImm(cpu, 0x9afa, 0xff);
    CmpImm(cpu, 0x9afd, 0xff);
    if (!Bne(cpu, 0x9b00)) {
        LdxDp(cpu, 0x9b02, DP_TASK);
        StzAbsX(cpu, 0x9b04, LIGHT_STEP);
    }
    /* One player. */
    LdaAbs(cpu, 0x9b07, TWO_PLAYER);
    if (!Beq(cpu, 0x9b0a)) {
        JmpAbs(cpu, 0x9b0c);
    } else {
        LdxDp(cpu, 0x9b0f, DP_TASK);
        /* PLAYER_ABILITY_TIMER holds the portrait after a change; it gets another picture 30
         * frames before the end, then the usual one is loaded. */
        LdaAbs(cpu, 0x9b11, PLAYER_ABILITY_TIMER);
        if (!Beq(cpu, 0x9b14)) {
            CmpImm(cpu, 0x9b16, TIMER_HALF);
            if (!Bne(cpu, 0x9b19)) {
                GUEST_CALL(QueueUpload(cpu, 0x9b1b, PORTRAIT_TIMED));
            }
            DecAbs(cpu, 0x9b22, PLAYER_ABILITY_TIMER);
            if (Bne(cpu, 0x9b25)) goto draw_solo;
            LdxDp(cpu, 0x9b27, DP_TASK);
            SetAbsX(cpu, 0x9b29, SHOWN_ABILITY, SHOW_AGAIN);
            StaAbsX(cpu, 0x9b2f, SHOWN_SPENT);
        }
        LdxDp(cpu, 0x9b32, DP_TASK);
        /* The shot has begun or ended: load it again. */
        LdaAbs(cpu, 0x9b34, SHOT_STARTED);
        CmpAbsX(cpu, 0x9b37, SHOWN_SHOT);
        if (!Beq(cpu, 0x9b3a)) {
            StaAbsX(cpu, 0x9b3c, SHOWN_SHOT);
            SetAbsX(cpu, 0x9b3f, SHOWN_ABILITY, SHOW_AGAIN);
            StaAbsX(cpu, 0x9b45, SHOWN_SPENT);
        }
        /* Y counts what has changed since the last upload. PICTURE = twice the ability, plus
         * one when it is spent. */
        LdyImm(cpu, 0x9b48, 0);
        LdaAbs(cpu, 0x9b4b, PLAYER_ABILITY);
        CmpAbsX(cpu, 0x9b4e, SHOWN_ABILITY);
        if (!Beq(cpu, 0x9b51)) Iny(cpu, 0x9b53);
        StaAbsX(cpu, 0x9b54, SHOWN_ABILITY);
        AslA(cpu, 0x9b57);
        StaDp(cpu, 0x9b58, PICTURE);
        LdaAbs(cpu, 0x9b5a, PLAYER_ABILITY_SPENT);
        CmpAbsX(cpu, 0x9b5d, SHOWN_SPENT);
        if (!Beq(cpu, 0x9b60)) {
            Iny(cpu, 0x9b62);
            IncA(cpu, 0x9b63);
            DecA(cpu, 0x9b64);
            if (!Bpl(cpu, 0x9b65)) IncDp(cpu, 0x9b67, PICTURE);
        }
        StaAbsX(cpu, 0x9b69, SHOWN_SPENT);
        Tya(cpu, 0x9b6c);
        if (!Beq(cpu, 0x9b6d)) {
            /* Load the picture for it. Without an ability there is a plain one, except while
             * the shot runs. */
            LdaDp(cpu, 0x9b6f, PICTURE);
            AslA(cpu, 0x9b71);
            Tax(cpu, 0x9b72);
            if (!Bne(cpu, 0x9b73)) {
                LdyDp(cpu, 0x9b75, DP_TASK);
                LdaAbsY(cpu, 0x9b77, SHOWN_SHOT);
                CmpImm(cpu, 0x9b7a, SHOT_RUNS);
                if (Beq(cpu, 0x9b7d)) goto load_solo;
                LdaImm(cpu, 0x9b7f, PORTRAIT_PLAIN);
                Bra(cpu, 0x9b82);
            } else {
            load_solo:
                LdaLongX(cpu, 0x9b84, PORTRAIT_UPLOADS);
            }
            GUEST_CALL(JslGuest(cpu, 0x9b88, AT(KdcHleUploadListQueue)));
        }
    draw_solo:
        /* Is the bar on at all? */
        LdaAbs(cpu, 0x9b8c, HUD_EVENTS_ON);
        if (!Bne(cpu, 0x9b8f)) return Rtl(cpu, 0x9b91);
        SetAbs(cpu, 0x9b92, SPRITE_PRIORITY, 0);
        LdyImm(cpu, 0x9b98, PORTRAIT_LAYOUT);
        LdaAbs(cpu, 0x9b9b, IN_COURSE_SELECT);
        if (!Beq(cpu, 0x9b9e)) LdyImm(cpu, 0x9ba0, SELECT_PORTRAIT_LAYOUT);
        Tya(cpu, 0x9ba3);
        /* An ability, or a face? */
        LdxAbs(cpu, 0x9ba4, PLAYER_ABILITY);
        CpxImm(cpu, 0x9ba7, FIRST_FACE);
        if (!Bcc(cpu, 0x9baa)) {
            LdyImm(cpu, 0x9bac, FACE_LAYOUT);
            LdaAbs(cpu, 0x9baf, IN_COURSE_SELECT);
            if (!Beq(cpu, 0x9bb2)) LdyImm(cpu, 0x9bb4, SELECT_FACE_LAYOUT);
            Tya(cpu, 0x9bb7);
        }
        /* At the left, or further in on the course select. */
        LdxImm(cpu, 0x9bb8, 0x24);
        LdyAbs(cpu, 0x9bbb, IN_COURSE_SELECT);
        if (!Beq(cpu, 0x9bbe)) LdxImm(cpu, 0x9bc0, 0x50);
        LdyImm(cpu, 0x9bc3, 0xc3);
        return JmlBody(cpu, 0x9bc6, KdcSpriteQueueEnqueueStaged);
    }
    /* Two players. While the portraits change places, their pictures come from there; load
     * both again afterwards. */
    LdaAbs(cpu, 0x9bca, PORTRAIT_EXCHANGE);
    if (!Beq(cpu, 0x9bcd)) {
        LdxDp(cpu, 0x9bcf, DP_TASK);
        SetAbsX(cpu, 0x9bd1, SHOWN_ABILITY, SHOW_AGAIN);
        StaAbsX(cpu, 0x9bd7, SHOWN_SPENT);
        StaAbsX(cpu, 0x9bda, SHOWN_ABILITY_PLAYER_2);
        StaAbsX(cpu, 0x9bdd, SHOWN_SPENT_PLAYER_2);
        JmpAbs(cpu, 0x9be0);
    } else {
        LdxDp(cpu, 0x9be3, DP_TASK);
        /* Player 1's timer, as above. */
        LdaAbs(cpu, 0x9be5, PLAYER_ABILITY_TIMER);
        if (!Beq(cpu, 0x9be8)) {
            CmpImm(cpu, 0x9bea, TIMER_HALF);
            if (!Bne(cpu, 0x9bed)) {
                GUEST_CALL(QueueUpload(cpu, 0x9bef, PORTRAIT_TIMED));
            }
            DecAbs(cpu, 0x9bf6, PLAYER_ABILITY_TIMER);
            if (Bne(cpu, 0x9bf9)) goto second_player;
            LdxDp(cpu, 0x9bfb, DP_TASK);
            SetAbsX(cpu, 0x9bfd, SHOWN_ABILITY, SHOW_AGAIN);
            StaAbsX(cpu, 0x9c03, SHOWN_SPENT);
        }
        LdxDp(cpu, 0x9c06, DP_TASK);
        GUEST_CALL(JsrBody(cpu, 0x9c08, StatusBarPortraitCheck));
        /* Has his ability changed? */
        LdyImm(cpu, 0x9c0b, 0);
        LdaAbs(cpu, 0x9c0e, PLAYER_ABILITY);
        CmpAbsX(cpu, 0x9c11, SHOWN_ABILITY);
        if (!Beq(cpu, 0x9c14)) Iny(cpu, 0x9c16);
        StaAbsX(cpu, 0x9c17, SHOWN_ABILITY);
        AslA(cpu, 0x9c1a);
        StaDp(cpu, 0x9c1b, PICTURE);
        LdaAbs(cpu, 0x9c1d, PLAYER_ABILITY_SPENT);
        CmpAbsX(cpu, 0x9c20, SHOWN_SPENT);
        if (!Beq(cpu, 0x9c23)) {
            Iny(cpu, 0x9c25);
            IncA(cpu, 0x9c26);
            DecA(cpu, 0x9c27);
            if (!Bpl(cpu, 0x9c28)) IncDp(cpu, 0x9c2a, PICTURE);
        }
        StaAbsX(cpu, 0x9c2c, SHOWN_SPENT);
        Tya(cpu, 0x9c2f);
        if (!Beq(cpu, 0x9c30)) {
            /* Load the picture. Without an ability a ball at rest has the plain one. */
            LdaDp(cpu, 0x9c32, PICTURE);
            AslA(cpu, 0x9c34);
            Tax(cpu, 0x9c35);
            if (!Bne(cpu, 0x9c36)) {
                LdyDp(cpu, 0x9c38, DP_TASK);
                LdaAbs(cpu, 0x9c3a, SHOT_STARTED);
                CmpImm(cpu, 0x9c3d, SHOT_RUNS);
                if (Beq(cpu, 0x9c40)) goto load_first;
                LdaAbsY(cpu, 0x9c42, SHOWN_STOPPED);
                if (Beq(cpu, 0x9c45)) goto load_first;
                LdaImm(cpu, 0x9c47, PORTRAIT_PLAIN);
                Bra(cpu, 0x9c4a);
            } else {
            load_first:
                LdaLongX(cpu, 0x9c4c, PORTRAIT_UPLOADS);
            }
            GUEST_CALL(JslGuest(cpu, 0x9c50, AT(KdcHleUploadListQueue)));
        }
    second_player:
        LdxDp(cpu, 0x9c54, DP_TASK);
        /* Player 2's timer. */
        LdaAbs(cpu, 0x9c56, PLAYER_2_ABILITY_TIMER);
        if (!Beq(cpu, 0x9c59)) {
            CmpImm(cpu, 0x9c5b, TIMER_HALF);
            if (!Bne(cpu, 0x9c5e)) {
                GUEST_CALL(QueueUpload(cpu, 0x9c60, PORTRAIT_TIMED_PLAYER_2));
            }
            DecAbs(cpu, 0x9c67, PLAYER_2_ABILITY_TIMER);
            if (Bne(cpu, 0x9c6a)) goto draw_both;
            LdxDp(cpu, 0x9c6c, DP_TASK);
            SetAbsX(cpu, 0x9c6e, SHOWN_ABILITY_PLAYER_2, SHOW_AGAIN);
            StaAbsX(cpu, 0x9c74, SHOWN_SPENT_PLAYER_2);
        }
        LdxDp(cpu, 0x9c77, DP_TASK);
        GUEST_CALL(JsrBody(cpu, 0x9c79, StatusBarPortraitCheckPlayer2));
        /* Has his ability changed? */
        LdyImm(cpu, 0x9c7c, 0);
        LdaAbs(cpu, 0x9c7f, PLAYER_2_ABILITY);
        CmpAbsX(cpu, 0x9c82, SHOWN_ABILITY_PLAYER_2);
        if (!Beq(cpu, 0x9c85)) Iny(cpu, 0x9c87);
        StaAbsX(cpu, 0x9c88, SHOWN_ABILITY_PLAYER_2);
        AslA(cpu, 0x9c8b);
        StaDp(cpu, 0x9c8c, PICTURE);
        LdaAbs(cpu, 0x9c8e, ABILITY_SPENT_2);
        CmpAbsX(cpu, 0x9c91, SHOWN_SPENT_PLAYER_2);
        if (!Beq(cpu, 0x9c94)) {
            Iny(cpu, 0x9c96);
            IncA(cpu, 0x9c97);
            DecA(cpu, 0x9c98);
            if (!Bpl(cpu, 0x9c99)) IncDp(cpu, 0x9c9b, PICTURE);
        }
        StaAbsX(cpu, 0x9c9d, SHOWN_SPENT_PLAYER_2);
        Tya(cpu, 0x9ca0);
        if (!Beq(cpu, 0x9ca1)) {
            /* Load his picture. */
            LdaDp(cpu, 0x9ca3, PICTURE);
            AslA(cpu, 0x9ca5);
            Tax(cpu, 0x9ca6);
            if (!Bne(cpu, 0x9ca7)) {
                LdyDp(cpu, 0x9ca9, DP_TASK);
                LdaAbs(cpu, 0x9cab, SHOT_STARTED);
                CmpImm(cpu, 0x9cae, SHOT_RUNS);
                if (Beq(cpu, 0x9cb1)) goto load_second;
                LdaAbsY(cpu, 0x9cb3, SHOWN_STOPPED_PLAYER_2);
                if (Beq(cpu, 0x9cb6)) goto load_second;
                LdaImm(cpu, 0x9cb8, PORTRAIT_PLAIN_PLAYER_2);
                Bra(cpu, 0x9cbb);
            } else {
            load_second:
                LdaLongX(cpu, 0x9cbd, PORTRAIT_UPLOADS_PLAYER_2);
            }
            GUEST_CALL(JslGuest(cpu, 0x9cc1, AT(KdcHleUploadListQueue)));
        }
    draw_both:
        LdaAbs(cpu, 0x9cc5, HUD_EVENTS_ON);
        if (!Bne(cpu, 0x9cc8)) return Rtl(cpu, 0x9cca);
    }
    /* Draw player 1's portrait at the left, 4 pixels lower while a course is being chosen. */
    SetAbs(cpu, 0x9ccb, SPRITE_PRIORITY, 0);
    LdyImm(cpu, 0x9cd1, PORTRAIT_LAYOUT);
    LdaAbs(cpu, 0x9cd4, IN_COURSE_SELECT);
    if (!Beq(cpu, 0x9cd7)) LdyImm(cpu, 0x9cd9, SELECT_PORTRAIT_LAYOUT);
    Tya(cpu, 0x9cdc);
    LdxAbs(cpu, 0x9cdd, PLAYER_ABILITY);
    CpxImm(cpu, 0x9ce0, FIRST_FACE);
    if (!Bcc(cpu, 0x9ce3)) {
        LdyImm(cpu, 0x9ce5, FACE_LAYOUT);
        LdaAbs(cpu, 0x9ce8, IN_COURSE_SELECT);
        if (!Beq(cpu, 0x9ceb)) LdyImm(cpu, 0x9ced, SELECT_FACE_LAYOUT);
        Tya(cpu, 0x9cf0);
    }
    LdxImm(cpu, 0x9cf1, 0x20);
    LdyImm(cpu, 0x9cf4, 0xbb);
    Pha(cpu, 0x9cf7);
    LdaAbs(cpu, 0x9cf8, COURSE_NOT_CHOSEN);
    if (!Beq(cpu, 0x9cfb)) LdyImm(cpu, 0x9cfd, 0xbf);
    Pla(cpu, 0x9d00);
    GUEST_CALL(JslGuest(cpu, 0x9d01, AT(KdcSpriteQueueEnqueueStaged)));
    /* Player 2's at the right. */
    SetAbs(cpu, 0x9d05, SPRITE_PRIORITY, 0);
    LdyImm(cpu, 0x9d0b, PORTRAIT_LAYOUT_PLAYER_2);
    LdaAbs(cpu, 0x9d0e, IN_COURSE_SELECT);
    if (!Beq(cpu, 0x9d11)) LdyImm(cpu, 0x9d13, SELECT_PORTRAIT_LAYOUT_PLAYER_2);
    Tya(cpu, 0x9d16);
    LdxAbs(cpu, 0x9d17, PLAYER_2_ABILITY);
    CpxImm(cpu, 0x9d1a, FIRST_FACE);
    if (!Bcc(cpu, 0x9d1d)) {
        LdyImm(cpu, 0x9d1f, FACE_LAYOUT_PLAYER_2);
        LdaAbs(cpu, 0x9d22, IN_COURSE_SELECT);
        if (!Beq(cpu, 0x9d25)) LdyImm(cpu, 0x9d27, SELECT_FACE_LAYOUT_PLAYER_2);
        Tya(cpu, 0x9d2a);
    }
    LdxImm(cpu, 0x9d2b, 0xe0);
    LdyImm(cpu, 0x9d2e, 0xbb);
    Pha(cpu, 0x9d31);
    LdaAbs(cpu, 0x9d32, COURSE_NOT_CHOSEN);
    if (!Beq(cpu, 0x9d35)) LdyImm(cpu, 0x9d37, 0xbf);
    Pla(cpu, 0x9d3a);
    return JmlBody(cpu, 0x9d3b, KdcSpriteQueueEnqueueStaged);
}

/* $84:9D3F: X = task. When player 1's ball has stopped or started, make StatusBarDraw load
 * his portrait again. While the shot runs only a start counts. */
static RecompReturn StatusBarPortraitCheck(CpuState *cpu) {
    LdaAbs(cpu, 0x9d3f, SHOT_STARTED);
    CmpImm(cpu, 0x9d42, SHOT_RUNS);
    if (!Beq(cpu, 0x9d45)) {
        LdaAbs(cpu, 0x9d47, PLAYER_STOPPED);
        CmpAbsX(cpu, 0x9d4a, SHOWN_STOPPED);
        if (Beq(cpu, 0x9d4d)) return Rts(cpu, 0x9d6a);
        StaAbsX(cpu, 0x9d4f, SHOWN_STOPPED);
        Bra(cpu, 0x9d52);
    } else {
        /* The shot runs: only when the ball starts to move. */
        LdaAbs(cpu, 0x9d54, PLAYER_STOPPED);
        if (Bne(cpu, 0x9d57)) return Rts(cpu, 0x9d6a);
        CmpAbsX(cpu, 0x9d59, SHOWN_STOPPED);
        if (Beq(cpu, 0x9d5c)) return Rts(cpu, 0x9d6a);
        StaAbsX(cpu, 0x9d5e, SHOWN_STOPPED);
    }
    SetAbsX(cpu, 0x9d61, SHOWN_ABILITY, SHOW_AGAIN);
    StaAbsX(cpu, 0x9d67, SHOWN_SPENT);
    return Rts(cpu, 0x9d6a);
}

/* $84:9D6B: X = task. The same for player 2. */
static RecompReturn StatusBarPortraitCheckPlayer2(CpuState *cpu) {
    LdaAbs(cpu, 0x9d6b, SHOT_STARTED);
    CmpImm(cpu, 0x9d6e, SHOT_RUNS);
    if (!Beq(cpu, 0x9d71)) {
        LdaAbs(cpu, 0x9d73, PLAYER_2_STOPPED);
        CmpAbsX(cpu, 0x9d76, SHOWN_STOPPED_PLAYER_2);
        if (Beq(cpu, 0x9d79)) return Rts(cpu, 0x9d96);
        StaAbsX(cpu, 0x9d7b, SHOWN_STOPPED_PLAYER_2);
        Bra(cpu, 0x9d7e);
    } else {
        LdaAbs(cpu, 0x9d80, PLAYER_2_STOPPED);
        if (Bne(cpu, 0x9d83)) return Rts(cpu, 0x9d96);
        CmpAbsX(cpu, 0x9d85, SHOWN_STOPPED_PLAYER_2);
        if (Beq(cpu, 0x9d88)) return Rts(cpu, 0x9d96);
        StaAbsX(cpu, 0x9d8a, SHOWN_STOPPED_PLAYER_2);
    }
    SetAbsX(cpu, 0x9d8d, SHOWN_ABILITY_PLAYER_2, SHOW_AGAIN);
    StaAbsX(cpu, 0x9d93, SHOWN_SPENT_PLAYER_2);
    return Rts(cpu, 0x9d96);
}

/* $84:A27F: Task type $11, for REACTION_PLAYER: the face of a player when the hole or
 * match has been counted. Alone he is always pleased. With two players the lead in stars
 * selects it: 0-3 ahead, 6-9 behind. */
static RecompReturn PortraitReaction(CpuState *cpu) {
    SetAbsY(cpu, 0xa27f, REACTION_RUNS, 1);
    LdaAbs(cpu, 0xa285, TWO_PLAYER);
    if (!Bne(cpu, 0xa288)) {
        SetAbsY(cpu, 0xa28a, REACTION_PLAYER, 0);
        SetAbsY(cpu, 0xa290, REACTION, REACTION_ALONE);
        JmpAbs(cpu, 0xa296);
        return PortraitReactionJoy(cpu);
    }
    /* The lead in stars, 3 at most. */
    LdaAbs(cpu, 0xa299, STAR_LEAD_SIZE);
    CmpImm(cpu, 0xa29c, 4);
    if (!Bcc(cpu, 0xa29f)) LdaImm(cpu, 0xa2a1, 3);
    StaAbsY(cpu, 0xa2a4, REACTION);
    /* Is this player behind? STAR_LEAD is negative when player 1 is. */
    LdaAbsY(cpu, 0xa2a7, REACTION_PLAYER);
    if (!Bne(cpu, 0xa2aa)) {
        LdaAbs(cpu, 0xa2ac, STAR_LEAD);
        if (Bmi(cpu, 0xa2af)) goto behind;
        Bra(cpu, 0xa2b1);
    } else {
        LdaAbs(cpu, 0xa2b3, STAR_LEAD);
        if (!Bmi(cpu, 0xa2b6)) {
        behind:
            /* Yes: the second half of the table. */
            LdaAbsY(cpu, 0xa2b8, REACTION);
            AddImm(cpu, 0xa2bb, 6);
            StaAbsY(cpu, 0xa2bf, REACTION);
        }
    }
    LdaAbsY(cpu, 0xa2c2, REACTION);
    CmpImm(cpu, 0xa2c5, REACTIONS);
    while (Bcs(cpu, 0xa2c8)) {}
    AslA(cpu, 0xa2ca);
    Tax(cpu, 0xa2cb);
    return JmpTableAway(cpu, 0xa2cc, REACTION_HANDLERS);
}

/* $84:A2E7: One face for the lead in REACTION, held for 32 frames. */
static RecompReturn PortraitReactionStill(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xa2e7, REACTION);
    AddImm(cpu, 0xa2ea, 0xc);
    LdxAbsY(cpu, 0xa2ee, REACTION_PLAYER);
    StaAbsX(cpu, 0xa2f1, PLAYER_ABILITY);
    SLEEP(0xa2f4, 31);
    JmpAbs(cpu, 0xa2fb);
    return PortraitReactionDone(cpu);
    }
}

/* $84:A2FE: The face for a lead of three or more, and for a single player: four pictures,
 * the last of which stays. */
static RecompReturn PortraitReactionJoy(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xa2fe, FIRST_FACE);
    LdxAbsY(cpu, 0xa301, REACTION_PLAYER);
    StaAbsX(cpu, 0xa304, PLAYER_ABILITY);
    SLEEP(0xa307, 15);
    LdaAbsY(cpu, 0xa30e, REACTION);
    AddImm(cpu, 0xa311, 0xc);
    LdxAbsY(cpu, 0xa315, REACTION_PLAYER);
    StaAbsX(cpu, 0xa318, PLAYER_ABILITY);
    SLEEP(0xa31b, 3);
    LdxAbsY(cpu, 0xa322, REACTION_PLAYER);
    IncAbsX(cpu, 0xa325, PLAYER_ABILITY);
    SLEEP(0xa328, 15);
    LdxAbsY(cpu, 0xa32f, REACTION_PLAYER);
    IncAbsX(cpu, 0xa332, PLAYER_ABILITY);
    JmpAbs(cpu, 0xa335);
    return PortraitReactionDone(cpu);
    }
}

/* $84:A338: The face for three or more behind: three pictures back and forth, four times. */
static RecompReturn PortraitReactionGrief(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xa338, REACTION);
    AddImm(cpu, 0xa33b, 0xc);
    LdxAbsY(cpu, 0xa33f, REACTION_PLAYER);
    StaAbsX(cpu, 0xa342, PLAYER_ABILITY);
    /* Four times back and forth. */
    SetAbsY(cpu, 0xa345, TASK_LOOPS, 4);
    for (;;) {
        SLEEP(0xa34b, 7);
        LdxAbsY(cpu, 0xa352, REACTION_PLAYER);
        IncAbsX(cpu, 0xa355, PLAYER_ABILITY);
        SLEEP(0xa358, 3);
        LdxAbsY(cpu, 0xa35f, REACTION_PLAYER);
        IncAbsX(cpu, 0xa362, PLAYER_ABILITY);
        SLEEP(0xa365, 7);
        LdxAbsY(cpu, 0xa36c, REACTION_PLAYER);
        DecAbsX(cpu, 0xa36f, PLAYER_ABILITY);
        SLEEP(0xa372, 3);
        LdxAbsY(cpu, 0xa379, REACTION_PLAYER);
        DecAbsX(cpu, 0xa37c, PLAYER_ABILITY);
        DecTask(cpu, 0xa37f, TASK_LOOPS);
        if (Beq(cpu, 0xa383)) return PortraitReactionDone(cpu);
        JmpAbs(cpu, 0xa385);
    }
    }
}

/* $84:A388: Clear REACTION_RUNS, which the maker waits for; then rest for ever with the last
 * face. */
static RecompReturn PortraitReactionDone(CpuState *cpu) {
    SetAbsY(cpu, 0xa388, REACTION_RUNS, 0);
    LdyDp(cpu, 0xa38e, DP_TASK);
    SetAbsY(cpu, 0xa390, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xa396, PortraitReactionDone);
    return Rtl(cpu, 0xa3a2);
}

/* $84:A3A3: Two balls have touched and their abilities change places: stop the scene, play
 * the pictures and pauses of a list on both portraits, and go on. Called from the shot,
 * whose direct page is kept at $1F00 meanwhile. */
static RecompReturn PortraitsExchange(CpuState *cpu) {
    GUEST_RESUMABLE {
    IncAbs(cpu, 0xa3a3, PORTRAIT_EXCHANGE);
    IncAbs(cpu, 0xa3a6, SCENE_HOLD_A);
    /* Keep the direct page of the shot, 96 bytes. */
    LdaImm(cpu, 0xa3a9, 0x5f);
    LdxImm(cpu, 0xa3ac, 0x1e00);
    LdyImm(cpu, 0xa3af, 0x1f00);
    Mvn(cpu, 0xa3b2, 0x7e, 0x7e);
    GUEST_CALL(PlaySound(cpu, 0xa3b5, SOUND_EXCHANGE));
    for (;;) {
        /* The list: an upload and the frames that it is shown; zero ends it. */
        LdaAbs(cpu, 0xa3bc, PORTRAIT_EXCHANGE);
        AslA(cpu, 0xa3bf);
        LdaWordTable(cpu, 0xa3c0, EXCHANGE_UPLOADS);
        if (Beq(cpu, 0xa3c6)) break;
        Phx(cpu, 0xa3c8);
        GUEST_CALL(JslGuest(cpu, 0xa3c9, AT(KdcHleUploadListQueue)));
        Plx(cpu, 0xa3cd);
        LdaLongX(cpu, 0xa3ce, EXCHANGE_TIMES);
        JSL_AWAY(0xa3d2, AT(WaitFrames));
        IncAbs(cpu, 0xa3d6, PORTRAIT_EXCHANGE);
        Bra(cpu, 0xa3d9);
    }
    /* Everything as before. */
    LdaImm(cpu, 0xa3db, 0x5f);
    LdxImm(cpu, 0xa3de, 0x1f00);
    LdyImm(cpu, 0xa3e1, 0x1e00);
    Mvn(cpu, 0xa3e4, 0x7e, 0x7e);
    StzAbs(cpu, 0xa3e7, PORTRAIT_EXCHANGE);
    StzAbs(cpu, 0xa3ea, SCENE_HOLD_A);
    return Rtl(cpu, 0xa3ed);
    }
}

/* $84:A4E6: Update callback of the UFO's task near the end of the flight, Y = task: show the
 * ability and the seconds that are left in turn, faster and faster, with a sound for each
 * number. At the end of the list, or when the UFO has touched something, show the ability
 * and take itself out. */
RecompReturn PortraitUfoCountdown(CpuState *cpu) {
    /* The UFO has touched something: no countdown. */
    LdaAbs(cpu, 0xa4e6, ABILITY_MODE);
    if (!Bne(cpu, 0xa4e9)) {
        DecTask(cpu, 0xa4eb, COUNTDOWN_TIME);
        if (Bne(cpu, 0xa4ef)) return Rtl(cpu, 0xa553);
        /* The next time; zero ends the list. */
        IncAbsX(cpu, 0xa4f1, COUNTDOWN_STEP);
        LdxAbsY(cpu, 0xa4f4, COUNTDOWN_STEP);
        LdaLongX(cpu, 0xa4f7, COUNTDOWN_TIMES);
        AndImm(cpu, 0xa4fb, 0xff);
        if (Bne(cpu, 0xa4fe)) goto next_step;
    }
    SetTaskUpdate(cpu, 0xa500, AT(UfoFollow));
    Bra(cpu, 0xa50c);
    goto show_ability;
next_step:
    /* Swap between the ability and the number. */
    StaAbsY(cpu, 0xa50e, COUNTDOWN_TIME);
    LdaAbsY(cpu, 0xa511, COUNTDOWN_NUMBER);
    EorImm(cpu, 0xa514, 1);
    StaAbsY(cpu, 0xa517, COUNTDOWN_NUMBER);
    if (!Bne(cpu, 0xa51a)) {
    show_ability:
        LdxAbs(cpu, 0xa51c, TURN_PLAYER);
        LdaAbsX(cpu, 0xa51f, PLAYER_ABILITY);
        AslA(cpu, 0xa522);
        AslA(cpu, 0xa523);
        AddAbs(cpu, 0xa524, TURN_PLAYER);
        Tax(cpu, 0xa528);
        LdaLongX(cpu, 0xa529, COUNTDOWN_ABILITY_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xa52d, AT(KdcHleUploadListQueue)));
        Bra(cpu, 0xa531);
    } else {
        /* The number of seconds. */
        LdaAbs(cpu, 0xa533, ABILITY_COUNT);
        LdxImm(cpu, 0xa536, FRAMES_PER_SECOND);
        GUEST_CALL(JslBody(cpu, 0xa539, Divide));
        AslA(cpu, 0xa53d);
        AslA(cpu, 0xa53e);
        AddAbs(cpu, 0xa53f, TURN_PLAYER);
        Tax(cpu, 0xa543);
        LdaLongX(cpu, 0xa544, COUNTDOWN_NUMBER_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xa548, AT(KdcHleUploadListQueue)));
        GUEST_CALL(PlaySound(cpu, 0xa54c, SOUND_COUNTDOWN));
    }
    return Rtl(cpu, 0xa553);
}

const KdcRoutine kdc_status_bar_routines[] = {
    { 0x849867, 3, 0, StatusBarCourseSelect, NULL },
    { 0x849875, 3, 0, StatusBarCourse, NULL },
    { 0x849881, 3, 0, StatusBarStart, NULL },
    { 0x8498ec, 3, 0, StatusBarCourseUpdate, NULL },
    { 0x8498f2, 3, 0, StatusBarUpdate, NULL },
    { 0x84991b, 3, 0, StatusBarShow, NULL },
    { 0x84992c, 3, 0, StatusBarWait, NULL },
    { 0x849935, 3, 0, StatusBarTakeEvent, NULL },
    { 0x84996d, 3, 0, StatusBarHold, NULL },
    { 0x849998, 2, 0, StatusBarColors, NULL },
    { 0x8499fa, 3, 0, StatusBarDraw, NULL },
    { 0x849d3f, 2, 0, StatusBarPortraitCheck, NULL },
    { 0x849d6b, 2, 0, StatusBarPortraitCheckPlayer2, NULL },
    { 0x84a27f, 3, 0, PortraitReaction, NULL },
    { 0x84a2e7, 3, 0, PortraitReactionStill, RESUMES(0xa2fb) },
    { 0x84a2fe, 3, 0, PortraitReactionJoy, RESUMES(0xa30e, 0xa322, 0xa32f) },
    { 0x84a338, 3, 0, PortraitReactionGrief, RESUMES(0xa352, 0xa35f, 0xa36c, 0xa379) },
    { 0x84a388, 3, 0, PortraitReactionDone, NULL },
    { 0x84a3a3, 3, 0, PortraitsExchange, RESUMES(0xa3d6) },
    { 0x84a4e6, 3, 0, PortraitUfoCountdown, NULL },
};
const unsigned kdc_status_bar_routine_count =
    sizeof(kdc_status_bar_routines) / sizeof(kdc_status_bar_routines[0]);
