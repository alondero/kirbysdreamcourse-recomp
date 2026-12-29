/* The actors of the course map, $83:8000-$83:93E0.
 *
 * Kirby stands in the middle of the screen and the map scrolls under him. His task ($A2)
 * picks an entrance by its clone number and then waits until a course is chosen. A journey
 * to another course is a task of its own ($A7): it has no picture, moves along a path, and
 * its place is the scroll goal of the map. The other tasks are his shadow, the medals, the
 * puffs around a course that grows, the last course that appears out of a flash, and the
 * stars of a hop.
 *
 * The screen itself is in src/decomp_course_map.c. It starts these tasks, counts
 * COURSE_MAP_BUSY up and runs frames until a task has cleared it.
 *
 * docs/course-map.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, BG12NBA_SHADOW = 0x84,
    COURSE_MAP_START_X = 0x698e, COURSE_MAP_START_Y = 0x6990,
    COURSE_MAP_SHADOW = 0xd7b6,
    COURSE_MAP_LINES_X = 0x838220, COURSE_MAP_LINES_Y = 0x838232, COURSE_MAP_JUMPS = 0x8382f1,
    COURSE_MAP_LOOKS = 0x838e59, COURSE_MAP_LOOK_SHADOWS = 0x838e63,
    COURSE_MAP_COLOR_STEPS = 0x838f20, COURSE_MAP_TRAIL_DELAYS = 0x8392f8,
    COURSE_MAP_TRAIL_STEPS = 0x839380, COURSE_MAP_TRAIL_SPEEDS = 0x839390,
    COURSE_MAP_MEDAL_PLACES_X = 0x839a24, COURSE_MAP_MEDAL_PLACES_Y = 0x839a36,

    /* Tables of routines, by the clone number, the course, or the word named here. */
    JOURNEY_KINDS = 0x8042, JOURNEY_PATHS = 0x8077, KIRBY_ENTRANCES = 0x8283,
    LAST_APPEAR_PARTS = 0x85cc, PUFF_TIMINGS = 0x901b, HOP_STAR_DIRECTIONS = 0x9188,
    TRAIL_STAR_KINDS = 0x9328,
    /* Lists of sprite layouts. */
    LAYOUTS_MEDALS = 0x8000, LAYOUTS_MEDAL_FLASH = 0x8008, LAYOUTS_MAP_KIRBY = 0x8012,
    LAYOUTS_MAP_STARS = 0x8034, LAYOUTS_MAP_SHADOW = 0x804e, LAYOUTS_PUFF = 0x8054,
    LAYOUTS_LAST_COURSE = 0x805e,
    /* Colors in bank $98: seven palettes of the last course, and the cycles of the scenery. */
    LAST_COURSE_COLORS = 0xdbd0, PALETTE_BYTES = 0x20, SCENERY_COLORS = 0xda70,
    SCENERY_COLORS_EXTRA = 0xdb20,
    /* Direct page: the address for the jump through TASK_ENTRY. */
    DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,
    /* Direct page: a velocity, and the middle of it in 1/256 pixel. */
    REVERSED_FRACTION = 0xb2, REVERSED_WHOLE = 0xb4, REVERSED_SPEED = 0xb3,

    /* Task words of the journey: the picture for Kirby's shadow, and the signal to start. */
    JOURNEY_SHADOW = TASK_WORD_A, JOURNEY_STARTED = TASK_WORD_B,
    /* Of Kirby: the task of the journey, 1 until he has landed, his looks around, his trail. */
    KIRBY_JOURNEY = TASK_WORD_A, KIRBY_TRAVELS = TASK_WORD_B, LOOK_COUNTDOWN = TASK_WORD_D,
    LOOK_STEP = TASK_WORD_H, TRAIL_KIND = TASK_WORD_I, TRAIL_COUNTDOWN = TASK_WORD_H,
    /* Of a star of the trail. */
    STAR_TRAIL_KIND = TASK_WORD_A, STAR_MAKER = TASK_WORD_B,
    /* Of the scenery, of a new medal and of a puff. */
    COLOR_STEP = TASK_WORD_A, COLOR_COUNTDOWN = TASK_WORD_B, NEW_MEDAL_COURSE = TASK_WORD_B,
    PUFF_TIMING = TASK_WORD_B,

    /* Values. */
    LAST_COURSE = 8, SCREEN_CENTER_Y = 0x70, SCREEN_CENTER_X = 0x80,
    TASK_COURSE_MAP_LAST_APPEAR = 0x9d, TASK_COURSE_MAP_WON_MEDAL = 0xa1,
    TASK_COURSE_MAP_HOP_BURST = 0xa3, TASK_COURSE_MAP_LEAVE_BURST = 0xa4,
    TASK_COURSE_MAP_TRAIL_STAR = 0xa5, TASK_COURSE_MAP_HOP_STAR = 0xa6,
    TASK_COURSE_MAP_JOURNEY = 0xa7, TASK_COURSE_MAP_SHADOW = 0xa8, NO_PICTURE = 0xffff,
};

static RecompReturn CourseMapJourneyLine(CpuState *cpu);
static RecompReturn CourseMapJourneyEnd(CpuState *cpu);
static RecompReturn CourseMapJourneyStop(CpuState *cpu);
static RecompReturn CourseMapKirbyWait(CpuState *cpu);
static RecompReturn CourseMapKirbyLeave(CpuState *cpu);
static RecompReturn CourseMapKirbyIdle(CpuState *cpu);
static RecompReturn CourseMapLastColorsPlain(CpuState *cpu);
static RecompReturn CourseMapLastColorsSecond(CpuState *cpu);
static RecompReturn CourseMapLastColorsThird(CpuState *cpu);
static RecompReturn CourseMapLastColorsFourth(CpuState *cpu);
static RecompReturn CourseMapLastColorsFifth(CpuState *cpu);
static RecompReturn CourseMapLastColorsSixth(CpuState *cpu);
static RecompReturn CourseMapLastColorsSeventh(CpuState *cpu);
static RecompReturn CourseMapLastColorsSet(CpuState *cpu);
static RecompReturn CourseMapKirbyHop(CpuState *cpu);
static RecompReturn CourseMapHopStarFlyLeft(CpuState *cpu);
static RecompReturn CourseMapHopStarFlyRight(CpuState *cpu);
static RecompReturn CourseMapHopStarEnd(CpuState *cpu);
static RecompReturn CourseMapTrailStart(CpuState *cpu);
static RecompReturn CourseMapTrailUpdate(CpuState *cpu);
static RecompReturn CourseMapTrailReverse(CpuState *cpu);

/* $83:8000: Task $A7, made without a picture: a journey between two courses. Remembers where
 * the map is and jumps by the clone number: 0 to a course that has just opened, 1 to the
 * next course, 2 back to the previous one. */
static RecompReturn CourseMapJourneyTask(CpuState *cpu) {
    SetTaskDraw(cpu, 0x8000, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0x800c, TASK_SPRITE_BUCKET, 3);
    SetAbsY(cpu, 0x8012, TASK_LAYOUTS, LAYOUTS_MAP_KIRBY);
    SetAbsY(cpu, 0x8018, TASK_ANIMATION, NO_PICTURE);
    TASK_PLACE(0x801e, 0, 0);
    /* The way is counted from where the map stands now. */
    LdaAbs(cpu, 0x8025, BG_SCROLL_X);
    StaAbs(cpu, 0x8028, COURSE_MAP_START_X);
    LdaAbs(cpu, 0x802b, BG_SCROLL_Y);
    StaAbs(cpu, 0x802e, COURSE_MAP_START_Y);
    GUEST_CALL(JslBody(cpu, 0x8031, TaskMotionClear));
    LdaAbsY(cpu, 0x8035, TASK_CLONE_NUMBER);
    /* The original hangs on a clone number out of range. */
    CmpImm(cpu, 0x8038, 3);
    while (Bcs(cpu, 0x803b)) {}
    AslA(cpu, 0x803d);
    Tax(cpu, 0x803e);
    return JmpTableAway(cpu, 0x803f, JOURNEY_KINDS);
}

/* $83:8048: Clone 0. Wait until Kirby's task sets JOURNEY_STARTED, then jump by the course shown
 * (1-8) to the path that leads there. */
static RecompReturn CourseMapJourneyOpened(CpuState *cpu) {
    GUEST_RESUMABLE {
    Tyx(cpu, 0x8048);
    StzAbsX(cpu, 0x8049, JOURNEY_STARTED);
    SetAbsX(cpu, 0x804c, JOURNEY_SHADOW, NO_PICTURE);
    do {
        /* Kirby's task starts the journey by setting the word. */
        SLEEP(0x8052, 0);
        LdaAbsY(cpu, 0x8059, JOURNEY_STARTED);
    } while (Beq(cpu, 0x805c));
    SetTaskUpdate(cpu, 0x805e, AT(CourseMapFollowBackward));
    LdaAbs(cpu, 0x806a, COURSE_MAP_COURSE);
    CmpImm(cpu, 0x806d, 9);
    while (Bcs(cpu, 0x8070)) {}
    AslA(cpu, 0x8072);
    Tax(cpu, 0x8073);
    return JmpTableAway(cpu, 0x8074, JOURNEY_PATHS);
    }
}

/* $83:8089: The curve from course 1 to course 2: heading and speed at the start and a
 * constant pull. 47 more frames, then the journey ends. */
static RecompReturn CourseMapPathSecond(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Start slowly down and to the left; the pull to the left bends the path. */
    TASK_MOVE_PULLED(0x8089, 0xc2, 0, 1, 0, 0x7c, 0x11);
    SLEEP(0x8095, 47);
    JmpAbs(cpu, 0x809c);
    return CourseMapJourneyEnd(cpu);
    }
}

/* $83:809F: The curve to course 3. */
static RecompReturn CourseMapPathThird(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_MOVE_PULLED(0x809f, 0x17, 0, 1, 0, 0xdd, 0x11);
    SLEEP(0x80ab, 48);
    JmpAbs(cpu, 0x80b2);
    return CourseMapJourneyEnd(cpu);
    }
}

/* $83:80B5: The curve to course 4. */
static RecompReturn CourseMapPathFourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_MOVE_PULLED(0x80b5, 0xf5, 0, 1, 0, 0x20, 0x11);
    SLEEP(0x80c1, 45);
    JmpAbs(cpu, 0x80c8);
    return CourseMapJourneyEnd(cpu);
    }
}

/* $83:80CB: The curve to course 5. */
static RecompReturn CourseMapPathFifth(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_MOVE_PULLED(0x80cb, 0x86, 0, 1, 0, 0xce, 0x11);
    SLEEP(0x80d7, 47);
    JmpAbs(cpu, 0x80de);
    return CourseMapJourneyEnd(cpu);
    }
}

/* $83:80E1: The curve to course 6, the longest one. */
static RecompReturn CourseMapPathSixth(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_MOVE_PULLED(0x80e1, 0x4e, 0, 1, 0, 0xa2, 0x11);
    SLEEP(0x80ed, 65);
    JmpAbs(cpu, 0x80f4);
    return CourseMapJourneyEnd(cpu);
    }
}

/* $83:80F7: The curve to course 7. */
static RecompReturn CourseMapPathSeventh(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_MOVE_PULLED(0x80f7, 5, 0, 1, 0, 0xe8, 0x11);
    SLEEP(0x8103, 45);
    JmpAbs(cpu, 0x810a);
    return CourseMapJourneyEnd(cpu);
    }
}

/* $83:810D: The curve to course 8. */
static RecompReturn CourseMapPathEighth(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_MOVE_PULLED(0x810d, 0x79, 0, 1, 0, 0xb9, 0x11);
    SLEEP(0x8119, 48);
    JmpAbs(cpu, 0x8120);
    return CourseMapJourneyEnd(cpu);
    }
}

/* $83:8123: The way to the last course: straight, without a shadow at the end. It frees
 * itself and leaves COURSE_MAP_BUSY to Kirby's task, whose jumps take longer. */
static RecompReturn CourseMapPathLast(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0x8123, 0, 0x114);
    SLEEP(0x812a, 63);
    /* No shadow under Kirby in the air above the last course. */
    SetAbsY(cpu, 0x8131, JOURNEY_SHADOW, NO_PICTURE);
    SLEEP(0x8137, 2);
    TASK_HALT(0x813e);
    TASK_DRIFT(0x8141, 0, 0);
    SLEEP(0x8148, 0);
    SetAbsY(cpu, 0x814f, TASK_CALLBACK_PC, 0);
    LdyDp(cpu, 0x8155, DP_TASK);
    return JmlBody(cpu, 0x8157, KdcHleTaskFree);
    }
}

/* $83:815B: Clone 1: to the next course, in a straight line. */
static RecompReturn CourseMapJourneyNext(CpuState *cpu) {
    SetTaskUpdate(cpu, 0x815b, AT(CourseMapFollowBackward));
    LdxAbs(cpu, 0x8167, COURSE_MAP_COURSE_WORD);
    Inx(cpu, 0x816a);
    Inx(cpu, 0x816b);
    Bra(cpu, 0x816c);
    return CourseMapJourneyLine(cpu);
}

/* $83:816E: Clone 2: the same line the other way. */
static RecompReturn CourseMapJourneyPrevious(CpuState *cpu) {
    SetTaskUpdate(cpu, 0x816e, AT(CourseMapFollowForward));
    LdxAbs(cpu, 0x817a, COURSE_MAP_COURSE_WORD);
    return CourseMapJourneyLine(cpu);
}

/* $83:817D: X = word offset of the line, that of the course at its far end. Take the drift
 * from the tables and travel for 18 frames, with a sound. Kirby's shadow shows for the first
 * five frames, is gone while he is in the air, and is back at the end except at the last
 * course. */
static RecompReturn CourseMapJourneyLine(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* One velocity per pair of neighboring courses. */
    LdaLongX(cpu, 0x817d, COURSE_MAP_LINES_Y);
    StaAbsY(cpu, 0x8181, TASK_DRIFT_Y);
    LdaLongX(cpu, 0x8184, COURSE_MAP_LINES_X);
    StaAbsY(cpu, 0x8188, TASK_DRIFT_X);
    /* The shadow: picture 0 for five frames, then none. */
    SetAbsY(cpu, 0x818b, JOURNEY_SHADOW, 0);
    GUEST_CALL(PlaySound(cpu, 0x8191, 0x66));
    SLEEP(0x8198, 4);
    SetAbsY(cpu, 0x819f, JOURNEY_SHADOW, NO_PICTURE);
    SLEEP(0x81a5, 9);
    /* The last course has no ground for a shadow. */
    LdaAbs(cpu, 0x81ac, COURSE_MAP_COURSE);
    CmpImm(cpu, 0x81af, LAST_COURSE);
    if (Bne(cpu, 0x81b2)) return CourseMapJourneyEnd(cpu);
    LdaImm(cpu, 0x81b4, NO_PICTURE);
    Bra(cpu, 0x81b7);
    return CourseMapJourneyStop(cpu);
    }
}

/* $83:81B9: The end of a journey, with a shadow. */
static RecompReturn CourseMapJourneyEnd(CpuState *cpu) {
    LdaImm(cpu, 0x81b9, 0);
    return CourseMapJourneyStop(cpu);
}

/* $83:81BC: A = shadow picture for the last frames. Stop, clear COURSE_MAP_BUSY and free the
 * task. */
static RecompReturn CourseMapJourneyStop(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The shadow is back for the last three frames. */
    StaAbsY(cpu, 0x81bc, JOURNEY_SHADOW);
    SLEEP(0x81bf, 2);
    TASK_HALT(0x81c6);
    TASK_DRIFT(0x81c9, 0, 0);
    SLEEP(0x81d0, 0);
    SetAbsY(cpu, 0x81d7, TASK_CALLBACK_PC, 0);
    /* The screen may go on. */
    StzAbs(cpu, 0x81dd, COURSE_MAP_BUSY);
    Tyx(cpu, 0x81e0);
    StzAbsX(cpu, 0x81e1, JOURNEY_STARTED);
    LdyDp(cpu, 0x81e4, DP_TASK);
    return JmlBody(cpu, 0x81e6, KdcHleTaskFree);
    }
}

/* $83:81EA: Update routine: scroll goal = the place at the start plus the way travelled.
 * Hands the shadow picture on. */
static RecompReturn CourseMapFollowForward(CpuState *cpu) {
    LdaAbsY(cpu, 0x81ea, JOURNEY_SHADOW);
    StaAbs(cpu, 0x81ed, COURSE_MAP_SHADOW);
    LdaAbs(cpu, 0x81f0, COURSE_MAP_START_X);
    AddAbsX(cpu, 0x81f3, TASK_SCREEN_X);
    StaAbs(cpu, 0x81f7, COURSE_MAP_GOAL_X);
    LdaAbs(cpu, 0x81fa, COURSE_MAP_START_Y);
    AddAbsX(cpu, 0x81fd, TASK_SCREEN_Y);
    StaAbs(cpu, 0x8201, COURSE_MAP_GOAL_Y);
    return Rtl(cpu, 0x8204);
}

/* $83:8205: Update routine: scroll goal = the place at the start minus the way travelled.
 * Hands the shadow picture on. */
static RecompReturn CourseMapFollowBackward(CpuState *cpu) {
    LdaAbsY(cpu, 0x8205, JOURNEY_SHADOW);
    StaAbs(cpu, 0x8208, COURSE_MAP_SHADOW);
    LdaAbs(cpu, 0x820b, COURSE_MAP_START_X);
    SubAbsX(cpu, 0x820e, TASK_SCREEN_X);
    StaAbs(cpu, 0x8212, COURSE_MAP_GOAL_X);
    LdaAbs(cpu, 0x8215, COURSE_MAP_START_Y);
    SubAbsX(cpu, 0x8218, TASK_SCREEN_Y);
    StaAbs(cpu, 0x821c, COURSE_MAP_GOAL_Y);
    return Rtl(cpu, 0x821f);
}

/* $83:8244: Task $A2: Kirby in the middle of the course map. Makes his shadow and jumps by
 * the clone number: 0 a course has opened, 1 arrival without news, 2 the map is seen for the
 * first time, 3 the last course opens. */
static RecompReturn CourseMapKirbyTask(CpuState *cpu) {
    SetTaskDraw(cpu, 0x8244, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0x8250, TASK_LAYOUTS, LAYOUTS_MAP_KIRBY);
    SetAbsY(cpu, 0x8256, TASK_SPRITE_BUCKET, 1);
    TASK_PLACE(0x825c, 0x80, 0x70);
    LdxImm(cpu, 0x8263, SCREEN_CENTER_X);
    LdyImm(cpu, 0x8266, SCREEN_CENTER_Y);
    /* The shadow is a task of its own at the same place. */
    LdaImm(cpu, 0x8269, TASK_COURSE_MAP_SHADOW);
    GUEST_CALL(JslGuest(cpu, 0x826c, AT(KdcHleTaskCreateScreen)));
    LdyDp(cpu, 0x8270, DP_TASK);
    GUEST_CALL(JslBody(cpu, 0x8272, TaskMotionClear));
    LdaAbsY(cpu, 0x8276, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0x8279, 4);
    while (Bcs(cpu, 0x827c)) {}
    AslA(cpu, 0x827e);
    Tax(cpu, 0x827f);
    return JmpTableAway(cpu, 0x8280, KIRBY_ENTRANCES);
}

/* $83:828B: Clone 0: hop up in place, then take the jump that belongs to the new course
 * (COURSE_MAP_JUMPS), with a trail of stars, while the journey task scrolls the map. That jump
 * returns through TASK_RETURN_PC. */
static RecompReturn CourseMapKirbyOpened(CpuState *cpu) {
    enum { LANDED = 0x8309, TIMES_THREE = 0xde };
    GUEST_RESUMABLE {
    /* Picture 0 for a second; then the burst and the hop. */
    SHOW_FRAME(0x828b, 0, 59);
    GUEST_CALL(CreateTask(cpu, 0x8290, TASK_COURSE_MAP_HOP_BURST));
    LdyDp(cpu, 0x8297, DP_TASK);
    SetTaskReturnBehindJump(cpu, 0x8299, CourseMapKirbyOpened);
    return JmlBody(cpu, 0x82a5, CourseMapKirbyHop);
    /* Off to the new course, with stars blown back along the way. */
case 0x82a9:
    TASK_HALT(0x82a9);
    SetAbsY(cpu, 0x82ac, TASK_ANIMATION, 0xd);
    GUEST_CALL(PlaySound(cpu, 0x82b2, 0x36));
    LdyDp(cpu, 0x82b9, DP_TASK);
    SetTaskUpdate(cpu, 0x82bb, AT(CourseMapTrailBlown));
    /* Three bytes per course: the address of its jump, a task subroutine. */
    LdaAbs(cpu, 0x82c7, COURSE_MAP_COURSE);
    CmpImm(cpu, 0x82ca, 8);
    while (Bcs(cpu, 0x82cd)) {}
    StaDp(cpu, 0x82cf, TIMES_THREE);
    AslA(cpu, 0x82d1);
    AddDp(cpu, 0x82d2, TIMES_THREE);
    Tax(cpu, 0x82d5);
    LdaLongX(cpu, 0x82d6, COURSE_MAP_JUMPS);
    StaDp(cpu, 0x82da, DP_TASK_ENTRY);
    LdaLongX(cpu, 0x82dc, COURSE_MAP_JUMPS + 1);
    StaDp(cpu, 0x82e0, DP_TASK_ENTRY + 1);
    SetTaskReturn(cpu, 0x82e2, WITHIN(CourseMapKirbyOpened, LANDED));
    return JmlAway(cpu, 0x82ee, TASK_ENTRY);
    /* Landed: no more trail. */
case 0x8309:
    SetAbsY(cpu, 0x8309, TASK_CALLBACK_PC, 0);
    Tyx(cpu, 0x830f);
    StzAbsX(cpu, 0x8310, KIRBY_TRAVELS);
    SLEEP(0x8313, 5);
    return CourseMapKirbyWait(cpu);
    }
}

/* $83:831A: Stand on the map, tell the screen that it may go on, and look around until a
 * course is chosen. On the last course he stays, elsewhere he leaves. */
static RecompReturn CourseMapKirbyWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_HALT(0x831a);
    /* Whatever the jump did, he stands in the middle now. */
    TASK_PLACE(0x831d, 0x80, 0x70);
    SLEEP(0x8324, 11);
    /* The screen may take buttons again. */
    StzAbs(cpu, 0x832b, COURSE_MAP_BUSY);
    Tyx(cpu, 0x832e);
    StzAbsX(cpu, 0x832f, LOOK_COUNTDOWN);
    StzAbsX(cpu, 0x8332, LOOK_STEP);
    SetTaskUpdate(cpu, 0x8335, AT(CourseMapKirbyLook));
    do {
        /* Look around until COURSE_MAP_CHOSEN is set. */
        SLEEP(0x8341, 0);
        LdaAbs(cpu, 0x8348, COURSE_MAP_CHOSEN);
    } while (Beq(cpu, 0x834b));
    LdaAbs(cpu, 0x834d, COURSE_MAP_COURSE);
    CmpImm(cpu, 0x8350, LAST_COURSE);
    if (!Bne(cpu, 0x8353)) {
        JmpAbs(cpu, 0x8355);
        return CourseMapKirbyIdle(cpu);
    }
    SetAbsY(cpu, 0x8358, TASK_CALLBACK_PC, 0);
    return CourseMapKirbyLeave(cpu);
    }
}

/* $83:835E: Kirby has decided: a burst of stars and one high hop on the spot, then wait for
 * the screen to end. */
static RecompReturn CourseMapKirbyLeave(CpuState *cpu) {
    GUEST_RESUMABLE {
    IncAbs(cpu, 0x835e, COURSE_MAP_CHOSEN);
    /* The burst, then a hop straight up while he turns. */
    GUEST_CALL(CreateTask(cpu, 0x8361, TASK_COURSE_MAP_LEAVE_BURST));
    LdyDp(cpu, 0x8368, DP_TASK);
    TASK_PLACE(0x836a, 0x80, 0x62);
    TASK_MOVE_PULLED(0x8371, 0x40, 0, 4, 0, 0xc0, 0x51);
    SHOW_FRAME(0x837d, 6, 4);
    SHOW_FRAME(0x8382, 8, 3);
    SHOW_FRAME(0x8387, 9, 3);
    SHOW_FRAME(0x838c, 0xa, 3);
    SHOW_FRAME(0x8391, 0xb, 3);
    SHOW_FRAME(0x8396, 0xc, 8);
    /* Two stars from his feet. */
    GUEST_CALL(CreateTask(cpu, 0x839b, TASK_COURSE_MAP_HOP_STAR));
    SetAbsY(cpu, 0x83a2, TASK_CLONE_NUMBER, 4);
    GUEST_CALL(CreateTask(cpu, 0x83a8, TASK_COURSE_MAP_HOP_STAR));
    SetAbsY(cpu, 0x83af, TASK_CLONE_NUMBER, 5);
    LdyDp(cpu, 0x83b5, DP_TASK);
    /* Landed: pressed flat, then upright. */
    TASK_HALT(0x83b7);
    SHOW_FRAME(0x83ba, 7, 15);
    SHOW_FRAME(0x83bf, 0, 15);
    return CourseMapKirbyIdle(cpu);
    }
}

/* $83:83C4: Hold the last picture and keep COURSE_MAP_BUSY clear. */
static RecompReturn CourseMapKirbyIdle(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        StzAbs(cpu, 0x83c4, COURSE_MAP_BUSY);
        SLEEP(0x83c7, 0);
        Bra(cpu, 0x83ce);
    }
    }
}

/* $83:83D0: Clone 1: hop up in the burst, or stand at once on the last course, then wait for
 * a choice. */
static RecompReturn CourseMapKirbyArrive(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* On the last course there is no hop. */
    LdaAbs(cpu, 0x83d0, COURSE_MAP_COURSE);
    CmpImm(cpu, 0x83d3, LAST_COURSE);
    if (!Beq(cpu, 0x83d6)) {
        SHOW_FRAME(0x83d8, 0, 59);
        GUEST_CALL(CreateTask(cpu, 0x83dd, TASK_COURSE_MAP_HOP_BURST));
        LdyDp(cpu, 0x83e4, DP_TASK);
        SetTaskReturnBehindJump(cpu, 0x83e6, CourseMapKirbyArrive);
        return JmlBody(cpu, 0x83f2, CourseMapKirbyHop);
    }
case 0x83f6:
    StzAbs(cpu, 0x83f6, COURSE_MAP_BUSY);
    SetAbsY(cpu, 0x83f9, TASK_ANIMATION, 0xd);
    JmpAbs(cpu, 0x83ff);
    return CourseMapKirbyWait(cpu);
    }
}

/* $83:8402: Clone 2: fly in from below the screen in a wide curve, hang in the air, drop
 * onto course 1, and leave for it at once. */
static RecompReturn CourseMapKirbyFirstVisit(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Up from the lower left corner, slowed by a pull to the ground. */
    GUEST_CALL(PlaySound(cpu, 0x8402, 0x67));
    LdyDp(cpu, 0x8409, DP_TASK);
    SetAbsY(cpu, 0x840b, TASK_ANIMATION, 0x10);
    SetTaskUpdate(cpu, 0x8411, AT(CourseMapTrailStill));
    TASK_PLACE(0x841d, 0x5e, 0xff);
    TASK_MOVE_PULLED(0x8424, 0x3e, 0, 0xc, 0, 0xc2, 0x42);
    SLEEP(0x8430, 35);
    /* At the top: hang and drift to the right. */
    SetAbsY(cpu, 0x8437, TASK_CALLBACK_PC, 0);
    TASK_MOVE_PULLED(0x843d, 0, 0, 0, 0, 0, 2);
    SLEEP(0x8449, 47);
    /* Gather way upward, turn over, and drop. */
    TASK_MOVE_PULLED(0x8450, 0x38, 0, 1, 0, 0xc8, 0x3c);
    SLEEP(0x845c, 11);
    SetAbsY(cpu, 0x8463, TASK_ANIMATION, 0xd);
    SLEEP(0x8469, 5);
    /* Down onto the first course with a trail of rising stars. */
    GUEST_CALL(PlaySound(cpu, 0x8470, 0x64));
    LdyDp(cpu, 0x8477, DP_TASK);
    SetTaskUpdate(cpu, 0x8479, AT(CourseMapTrailRising));
    TASK_MOVE_PULLED(0x8485, 0xc1, 0, 2, 0, 0, 0);
    SLEEP(0x8491, 39);
    SetAbsY(cpu, 0x8498, TASK_CALLBACK_PC, 0);
    /* The screen fades while he goes on. */
    StzAbs(cpu, 0x849e, COURSE_MAP_BUSY);
    SLEEP(0x84a1, 17);
    TASK_HALT(0x84a8);
    SetAbs(cpu, 0x84ab, COURSE_MAP_SHADOW, 0);
    JmpAbs(cpu, 0x84b1);
    return CourseMapKirbyLeave(cpu);
    }
}

/* $83:84B4: Clone 3: hop, wait 352 frames while task $9D shows the last course, then make
 * course 9 the course shown and jump to it in five arcs. */
static RecompReturn CourseMapKirbyLastOpened(CpuState *cpu) {
    enum { NEW_JOURNEY = TASK_WORD_B };
    GUEST_RESUMABLE {
    /* The same entrance as for any other course. */
    SHOW_FRAME(0x84b4, 0, 59);
    GUEST_CALL(CreateTask(cpu, 0x84b9, TASK_COURSE_MAP_HOP_BURST));
    LdyDp(cpu, 0x84c0, DP_TASK);
    SetTaskReturnBehindJump(cpu, 0x84c2, CourseMapKirbyLastOpened);
    return JmlBody(cpu, 0x84ce, CourseMapKirbyHop);
case 0x84d2:
    SetAbsY(cpu, 0x84d2, TASK_ANIMATION, 0xd);
    TASK_HALT(0x84d8);
    TASK_PLACE(0x84db, 0x80, 0x70);
    SLEEP(0x84e2, 11);
    Tyx(cpu, 0x84e9);
    StzAbsX(cpu, 0x84ea, LOOK_COUNTDOWN);
    StzAbsX(cpu, 0x84ed, LOOK_STEP);
    SetTaskUpdate(cpu, 0x84f0, AT(CourseMapKirbyLook));
    /* The last course appears; he watches. */
    GUEST_CALL(CreateTask(cpu, 0x84fc, TASK_COURSE_MAP_LAST_APPEAR));
    SetAbsY(cpu, 0x8503, TASK_CLONE_NUMBER, 0);
    SLEEP(0x8509, 351);
    SetAbsY(cpu, 0x8510, TASK_CALLBACK_PC, 0);
    /* Now the last course is the one shown. */
    IncAbs(cpu, 0x8516, COURSE_MAP_COURSE);
    /* Tell the journey task whose signal it waits for, and give it. */
    GUEST_CALL(CreateTask(cpu, 0x8519, TASK_COURSE_MAP_JOURNEY));
    SetAbsY(cpu, 0x8520, TASK_CLONE_NUMBER, 0);
    LdxDp(cpu, 0x8526, DP_TASK);
    Tya(cpu, 0x8528);
    StaAbsX(cpu, 0x8529, NEW_JOURNEY);
    SLEEP(0x852c, 0);
    LdxAbsY(cpu, 0x8533, NEW_JOURNEY);
    IncAbsX(cpu, 0x8536, JOURNEY_STARTED);
    /* Five arcs in the air: up, down, up, down, and the landing. */
    TASK_MOVE_PULLED(0x8539, 0x34, 0, 6, 0, 0xc0, 0x80);
    SLEEP(0x8545, 19);
    TASK_MOVE_PULLED(0x854c, 0xd0, 0, 3, 0, 0x40, 0x20);
    SLEEP(0x8558, 7);
    TASK_MOVE_PULLED(0x855f, 0x58, 0, 4, 0, 0xc0, 0x34);
    SLEEP(0x856b, 27);
    TASK_MOVE_PULLED(0x8572, 0xa8, 0, 3, 0, 0x40, 0x20);
    SLEEP(0x857e, 7);
    TASK_MOVE_PULLED(0x8585, 0x36, 0, 4, 0, 0xc0, 0x36);
    SLEEP(0x8591, 38);
    TASK_HALT(0x8598);
    JmpAbs(cpu, 0x859b);
    return CourseMapKirbyWait(cpu);
    }
}

/* $83:859E: Task $9D: the last course appears on the map. Clone 0 is the course itself, 1 a
 * spark behind it, 2-5 the sparks when it is done. */
static RecompReturn CourseMapLastAppearTask(CpuState *cpu) {
    SetTaskDraw(cpu, 0x859e, AT(TaskMotionDrawWorld));
    SetAbsY(cpu, 0x85aa, TASK_LAYOUTS, LAYOUTS_LAST_COURSE);
    SetAbsY(cpu, 0x85b0, TASK_SPRITE_BUCKET, 2);
    SetAbsY(cpu, 0x85b6, TASK_ANIMATION, NO_PICTURE);
    TASK_HALT(0x85bc);
    LdaAbsY(cpu, 0x85bf, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0x85c2, 6);
    while (Bcs(cpu, 0x85c5)) {}
    AslA(cpu, 0x85c7);
    Tax(cpu, 0x85c8);
    return JmpTableAway(cpu, 0x85c9, LAST_APPEAR_PARTS);
}

/* $83:85D8: Clone 0: flicker between places around ($17C,$9C), ever nearer and with ever
 * shorter gaps, in changing colors. At the end the backdrop turns white, all layers go off
 * for two frames, and the course stays with a ring of sparks. Never ends. */
static RecompReturn CourseMapLastAppear(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Each step: a place, a spark there, a palette, one frame visible, then hidden. */
    GUEST_CALL(PlaySound(cpu, 0x85d8, 0x1e));
    LdyDp(cpu, 0x85df, DP_TASK);
    TASK_PLACE(0x85e1, 0x18c, 0x9c);
    TASK_CLONE(0x85e8, 1);
    GUEST_CALL(JsrBody(cpu, 0x85ec, CourseMapLastColorsSixth));
    SLEEP(0x85ef, 0);
    SHOW_FRAME(0x85f6, 0xff, 15);
    /* Second place, a little nearer in time. */
    TASK_PLACE(0x85fb, 0x174, 0xac);
    TASK_CLONE(0x8602, 1);
    GUEST_CALL(JsrBody(cpu, 0x8606, CourseMapLastColorsSecond));
    SLEEP(0x8609, 0);
    SHOW_FRAME(0x8610, 0xff, 11);
    TASK_PLACE(0x8615, 0x194, 0x94);
    TASK_CLONE(0x861c, 1);
    GUEST_CALL(JsrBody(cpu, 0x8620, CourseMapLastColorsThird));
    SLEEP(0x8623, 0);
    SHOW_FRAME(0x862a, 0xff, 11);
    TASK_PLACE(0x862f, 0x174, 0xa4);
    TASK_CLONE(0x8636, 1);
    GUEST_CALL(JsrBody(cpu, 0x863a, CourseMapLastColorsFourth));
    SLEEP(0x863d, 0);
    SHOW_FRAME(0x8644, 0xff, 11);
    for (;;) {
        /* Twice around four places, hidden for 8 frames each time. */
        TASK_PLACE(0x8649, 0x18c, 0x9c);
        TASK_CLONE(0x8650, 1);
        GUEST_CALL(JsrBody(cpu, 0x8654, CourseMapLastColorsFourth));
        SLEEP(0x8657, 0);
        SHOW_FRAME(0x865e, 0xff, 7);
        TASK_PLACE(0x8663, 0x17c, 0xac);
        TASK_CLONE(0x866a, 1);
        GUEST_CALL(JsrBody(cpu, 0x866e, CourseMapLastColorsFifth));
        SLEEP(0x8671, 0);
        SHOW_FRAME(0x8678, 0xff, 7);
        /* Third and fourth place of the round. */
        TASK_PLACE(0x867d, 0x18c, 0x9c);
        TASK_CLONE(0x8684, 1);
        GUEST_CALL(JsrBody(cpu, 0x8688, CourseMapLastColorsSixth));
        SLEEP(0x868b, 0);
        SHOW_FRAME(0x8692, 0xff, 7);
        TASK_PLACE(0x8697, 0x16c, 0x8c);
        TASK_CLONE(0x869e, 1);
        GUEST_CALL(JsrBody(cpu, 0x86a2, CourseMapLastColorsSecond));
        SLEEP(0x86a5, 0);
        SHOW_FRAME(0x86ac, 0xff, 7);
        /* TASK_LOOPS_A counts the rounds; zero means that it has not been set. */
        LdaAbsY(cpu, 0x86b1, TASK_LOOPS_A);
        if (!Bne(cpu, 0x86b4)) SetAbsY(cpu, 0x86b6, TASK_LOOPS_A, 2);
        DecTask(cpu, 0x86bc, TASK_LOOPS_A);
        if (Beq(cpu, 0x86c0)) break;
        JmpAbs(cpu, 0x86c2);
    }
    for (;;) {
        /* Twice around with gaps of 4 frames, closer to the center. */
        TASK_PLACE(0x86c5, 0x184, 0x9c);
        TASK_CLONE(0x86cc, 1);
        GUEST_CALL(JsrBody(cpu, 0x86d0, CourseMapLastColorsThird));
        SLEEP(0x86d3, 0);
        SHOW_FRAME(0x86da, 0xff, 3);
        TASK_PLACE(0x86df, 0x174, 0xa4);
        TASK_CLONE(0x86e6, 1);
        GUEST_CALL(JsrBody(cpu, 0x86ea, CourseMapLastColorsFourth));
        SLEEP(0x86ed, 0);
        SHOW_FRAME(0x86f4, 0xff, 3);
        /* Third and fourth place of the round. */
        TASK_PLACE(0x86f9, 0x184, 0x9c);
        TASK_CLONE(0x8700, 1);
        GUEST_CALL(JsrBody(cpu, 0x8704, CourseMapLastColorsFifth));
        SLEEP(0x8707, 0);
        SHOW_FRAME(0x870e, 0xff, 3);
        TASK_PLACE(0x8713, 0x17c, 0x94);
        TASK_CLONE(0x871a, 1);
        GUEST_CALL(JsrBody(cpu, 0x871e, CourseMapLastColorsSixth));
        SLEEP(0x8721, 0);
        SHOW_FRAME(0x8728, 0xff, 3);
        /* Twice in all. */
        LdaAbsY(cpu, 0x872d, TASK_LOOPS_A);
        if (!Bne(cpu, 0x8730)) SetAbsY(cpu, 0x8732, TASK_LOOPS_A, 2);
        DecTask(cpu, 0x8738, TASK_LOOPS_A);
        if (Beq(cpu, 0x873c)) break;
        JmpAbs(cpu, 0x873e);
    }
    for (;;) {
        /* Twice around with gaps of 2 frames. */
        TASK_PLACE(0x8741, 0x178, 0xa0);
        TASK_CLONE(0x8748, 1);
        GUEST_CALL(JsrBody(cpu, 0x874c, CourseMapLastColorsSecond));
        SLEEP(0x874f, 0);
        SHOW_FRAME(0x8756, 0xff, 1);
        TASK_PLACE(0x875b, 0x180, 0x98);
        TASK_CLONE(0x8762, 1);
        GUEST_CALL(JsrBody(cpu, 0x8766, CourseMapLastColorsThird));
        SLEEP(0x8769, 0);
        SHOW_FRAME(0x8770, 0xff, 1);
        /* Third and fourth place of the round. */
        TASK_PLACE(0x8775, 0x180, 0x9c);
        TASK_CLONE(0x877c, 1);
        GUEST_CALL(JsrBody(cpu, 0x8780, CourseMapLastColorsFourth));
        SLEEP(0x8783, 0);
        SHOW_FRAME(0x878a, 0xff, 1);
        TASK_PLACE(0x878f, 0x178, 0x98);
        TASK_CLONE(0x8796, 1);
        GUEST_CALL(JsrBody(cpu, 0x879a, CourseMapLastColorsFifth));
        SLEEP(0x879d, 0);
        SHOW_FRAME(0x87a4, 0xff, 1);
        /* Twice in all. */
        LdaAbsY(cpu, 0x87a9, TASK_LOOPS_A);
        if (!Bne(cpu, 0x87ac)) SetAbsY(cpu, 0x87ae, TASK_LOOPS_A, 2);
        DecTask(cpu, 0x87b4, TASK_LOOPS_A);
        if (Beq(cpu, 0x87b8)) break;
        JmpAbs(cpu, 0x87ba);
    }
    for (;;) {
        /* Twice around with gaps of a single frame. */
        TASK_PLACE(0x87bd, 0x17a, 0x9e);
        TASK_CLONE(0x87c4, 1);
        GUEST_CALL(JsrBody(cpu, 0x87c8, CourseMapLastColorsSixth));
        SLEEP(0x87cb, 0);
        SHOW_FRAME(0x87d2, 0xff, 0);
        TASK_PLACE(0x87d7, 0x17e, 0x9c);
        GUEST_CALL(JsrBody(cpu, 0x87de, CourseMapLastColorsSecond));
        SLEEP(0x87e1, 0);
        SHOW_FRAME(0x87e8, 0xff, 0);
        /* Third and fourth place of the round. */
        TASK_PLACE(0x87ed, 0x17c, 0x9a);
        TASK_CLONE(0x87f4, 1);
        GUEST_CALL(JsrBody(cpu, 0x87f8, CourseMapLastColorsThird));
        SLEEP(0x87fb, 0);
        SHOW_FRAME(0x8802, 0xff, 0);
        TASK_PLACE(0x8807, 0x17e, 0x9c);
        GUEST_CALL(JsrBody(cpu, 0x880e, CourseMapLastColorsFourth));
        SLEEP(0x8811, 0);
        SHOW_FRAME(0x8818, 0xff, 0);
        /* Twice in all. */
        LdaAbsY(cpu, 0x881d, TASK_LOOPS_A);
        if (!Bne(cpu, 0x8820)) SetAbsY(cpu, 0x8822, TASK_LOOPS_A, 2);
        DecTask(cpu, 0x8828, TASK_LOOPS_A);
        if (Beq(cpu, 0x882c)) break;
        JmpAbs(cpu, 0x882e);
    }
    for (;;) {
        /* Twice around without a gap: it now only trembles and changes color. */
        TASK_PLACE(0x8831, 0x17a, 0x9e);
        TASK_CLONE(0x8838, 1);
        GUEST_CALL(JsrBody(cpu, 0x883c, CourseMapLastColorsFifth));
        SLEEP(0x883f, 0);
        TASK_PLACE(0x8846, 0x17c, 0x9c);
        GUEST_CALL(JsrBody(cpu, 0x884d, CourseMapLastColorsSixth));
        SLEEP(0x8850, 0);
        TASK_PLACE(0x8857, 0x17c, 0x9a);
        GUEST_CALL(JsrBody(cpu, 0x885e, CourseMapLastColorsThird));
        SLEEP(0x8861, 0);
        TASK_PLACE(0x8868, 0x17e, 0x9c);
        GUEST_CALL(JsrBody(cpu, 0x886f, CourseMapLastColorsFourth));
        SLEEP(0x8872, 0);
        /* Twice in all. */
        LdaAbsY(cpu, 0x8879, TASK_LOOPS_A);
        if (!Bne(cpu, 0x887c)) SetAbsY(cpu, 0x887e, TASK_LOOPS_A, 2);
        DecTask(cpu, 0x8884, TASK_LOOPS_A);
        if (Beq(cpu, 0x8888)) break;
        JmpAbs(cpu, 0x888a);
    }
    /* One pixel to either side, plain colors between the others. */
    TASK_PLACE(0x888d, 0x17d, 0x9b);
    GUEST_CALL(JsrBody(cpu, 0x8894, CourseMapLastColorsFifth));
    SLEEP(0x8897, 0);
    GUEST_CALL(JsrBody(cpu, 0x889e, CourseMapLastColorsPlain));
    SLEEP(0x88a1, 0);
    TASK_PLACE(0x88a8, 0x17b, 0x9d);
    GUEST_CALL(JsrBody(cpu, 0x88af, CourseMapLastColorsSixth));
    SLEEP(0x88b2, 0);
    GUEST_CALL(JsrBody(cpu, 0x88b9, CourseMapLastColorsPlain));
    SLEEP(0x88bc, 0);
    /* Once more to both sides. */
    TASK_PLACE(0x88c3, 0x17d, 0x9b);
    GUEST_CALL(JsrBody(cpu, 0x88ca, CourseMapLastColorsThird));
    SLEEP(0x88cd, 0);
    GUEST_CALL(JsrBody(cpu, 0x88d4, CourseMapLastColorsPlain));
    SLEEP(0x88d7, 0);
    TASK_PLACE(0x88de, 0x17b, 0x9d);
    GUEST_CALL(JsrBody(cpu, 0x88e5, CourseMapLastColorsFourth));
    SLEEP(0x88e8, 0);
    GUEST_CALL(JsrBody(cpu, 0x88ef, CourseMapLastColorsPlain));
    SLEEP(0x88f2, 0);
    /* In place. Go through all palettes twice. */
    TASK_PLACE(0x88f9, 0x17c, 0x9c);
    for (;;) {
        TASK_CLONE(0x8900, 1);
        GUEST_CALL(JsrBody(cpu, 0x8904, CourseMapLastColorsSixth));
        SLEEP(0x8907, 0);
        GUEST_CALL(JsrBody(cpu, 0x890e, CourseMapLastColorsPlain));
        SLEEP(0x8911, 0);
        GUEST_CALL(JsrBody(cpu, 0x8918, CourseMapLastColorsSecond));
        SLEEP(0x891b, 0);
        GUEST_CALL(JsrBody(cpu, 0x8922, CourseMapLastColorsPlain));
        SLEEP(0x8925, 0);
        GUEST_CALL(JsrBody(cpu, 0x892c, CourseMapLastColorsThird));
        SLEEP(0x892f, 0);
        GUEST_CALL(JsrBody(cpu, 0x8936, CourseMapLastColorsPlain));
        SLEEP(0x8939, 0);
        /* The last two palettes of the round. */
        GUEST_CALL(JsrBody(cpu, 0x8940, CourseMapLastColorsFourth));
        SLEEP(0x8943, 0);
        GUEST_CALL(JsrBody(cpu, 0x894a, CourseMapLastColorsPlain));
        SLEEP(0x894d, 0);
        GUEST_CALL(JsrBody(cpu, 0x8954, CourseMapLastColorsFifth));
        SLEEP(0x8957, 0);
        GUEST_CALL(JsrBody(cpu, 0x895e, CourseMapLastColorsPlain));
        SLEEP(0x8961, 0);
        LdaAbsY(cpu, 0x8968, TASK_LOOPS_A);
        if (!Bne(cpu, 0x896b)) SetAbsY(cpu, 0x896d, TASK_LOOPS_A, 2);
        DecTask(cpu, 0x8973, TASK_LOOPS_A);
        if (Beq(cpu, 0x8977)) break;
        JmpAbs(cpu, 0x8979);
    }
    TASK_HALT(0x897c);
    /* White backdrop for 16 frames. */
    LdaImm(cpu, 0x897f, 0x7fff);
    StaLong(cpu, 0x8982, PALETTE_COLORS);
    GUEST_CALL(JsrBody(cpu, 0x8986, CourseMapLastColorsSixth));
    SLEEP(0x8989, 15);
    /* Turn every layer off for two frames, then on again. */
    Sep(cpu, 0x8990, 0x20);
    LdaImm(cpu, 0x8992, 0);
    StaLong(cpu, 0x8994, TM);
    Rep(cpu, 0x8998, 0x20);
    SLEEP(0x899a, 1);
    Sep(cpu, 0x89a1, 0x20);
    LdaImm(cpu, 0x89a3, 0x17);
    StaLong(cpu, 0x89a5, TM);
    Rep(cpu, 0x89a9, 0x20);
    /* The seventh palette, one step down, and the plain one to stay. */
    GUEST_CALL(JsrBody(cpu, 0x89ab, CourseMapLastColorsSeventh));
    SLEEP(0x89ae, 3);
    GUEST_CALL(JsrBody(cpu, 0x89b5, CourseMapLastColorsSixth));
    SLEEP(0x89b8, 1);
    GUEST_CALL(JsrBody(cpu, 0x89bf, CourseMapLastColorsPlain));
    /* Eight sparks in all directions. */
    TASK_CLONE(0x89c2, 2);
    TASK_CLONE(0x89c6, 3);
    TASK_CLONE(0x89ca, 4);
    TASK_CLONE(0x89ce, 5);
    for (;;) {
        TASK_DRIFT(0x89d2, 0, 0);
        TASK_HALT(0x89d9);
        SLEEP(0x89dc, 0);
        Bra(cpu, 0x89e3);
    }
    }
}

/* $83:89E5: Clone 1: a star that turns in a small circle for 16 frames and is gone. */
static RecompReturn CourseMapLastSpark(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x89e5, TASK_SPRITE_BUCKET, 1);
    /* A turn of 16 steps a frame: once round in 16 frames. */
    TASK_MOVE(0x89eb, 0, 0x1000, 2, 0);
    SLEEP(0x89f4, 0);
    SHOW_FRAME(0x89fb, 1, 1);
    SHOW_FRAME(0x8a00, 2, 1);
    SHOW_FRAME(0x8a05, 3, 1);
    SHOW_FRAME(0x8a0a, 4, 1);
    SHOW_FRAME(0x8a0f, 5, 1);
    SHOW_FRAME(0x8a14, 6, 1);
    SHOW_FRAME(0x8a19, 7, 1);
    SHOW_FRAME(0x8a1e, 8, 1);
    LdyDp(cpu, 0x8a23, DP_TASK);
    return JmlBody(cpu, 0x8a25, KdcHleTaskFree);
    }
}

/* $83:8A29: Clone 2: two sparks one after the other, up and up left. Each slows down as it
 * flies. */
static RecompReturn CourseMapLastSparksUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8a29, TASK_SPRITE_BUCKET, 1);
    TASK_PLACE(0x8a2f, 0x17c, 0x94);
    /* The pull works against the flight and stops the spark. */
    TASK_MOVE_PULLED(0x8a36, 0x40, 0, 6, 0, 0xc0, 0x138);
    SHOW_FRAME(0x8a42, 1, 1);
    SHOW_FRAME(0x8a47, 3, 1);
    SHOW_FRAME(0x8a4c, 5, 1);
    TASK_PLACE(0x8a51, 0x174, 0x94);
    TASK_MOVE_PULLED(0x8a58, 0x60, 0, 6, 0, 0xe0, 0x138);
    SHOW_FRAME(0x8a64, 2, 1);
    SHOW_FRAME(0x8a69, 4, 1);
    SHOW_FRAME(0x8a6e, 6, 1);
    LdyDp(cpu, 0x8a73, DP_TASK);
    return JmlBody(cpu, 0x8a75, KdcHleTaskFree);
    }
}

/* $83:8A79: Clone 3: left and down left. */
static RecompReturn CourseMapLastSparksLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8a79, TASK_SPRITE_BUCKET, 1);
    TASK_PLACE(0x8a7f, 0x174, 0x9c);
    TASK_MOVE_PULLED(0x8a86, 0x80, 0, 6, 0, 0, 0x138);
    SHOW_FRAME(0x8a92, 1, 1);
    SHOW_FRAME(0x8a97, 3, 1);
    SHOW_FRAME(0x8a9c, 5, 1);
    TASK_PLACE(0x8aa1, 0x174, 0xa4);
    TASK_MOVE_PULLED(0x8aa8, 0xa0, 0, 6, 0, 0x20, 0x138);
    SHOW_FRAME(0x8ab4, 2, 1);
    SHOW_FRAME(0x8ab9, 4, 1);
    SHOW_FRAME(0x8abe, 6, 1);
    LdyDp(cpu, 0x8ac3, DP_TASK);
    return JmlBody(cpu, 0x8ac5, KdcHleTaskFree);
    }
}

/* $83:8AC9: Clone 4: down and down right. */
static RecompReturn CourseMapLastSparksDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8ac9, TASK_SPRITE_BUCKET, 1);
    TASK_PLACE(0x8acf, 0x17c, 0xa4);
    TASK_MOVE_PULLED(0x8ad6, 0xc0, 0, 6, 0, 0x40, 0x138);
    SHOW_FRAME(0x8ae2, 1, 1);
    SHOW_FRAME(0x8ae7, 3, 1);
    SHOW_FRAME(0x8aec, 5, 1);
    TASK_PLACE(0x8af1, 0x184, 0xa4);
    TASK_MOVE_PULLED(0x8af8, 0xe0, 0, 6, 0, 0x60, 0x138);
    SHOW_FRAME(0x8b04, 2, 1);
    SHOW_FRAME(0x8b09, 4, 1);
    SHOW_FRAME(0x8b0e, 6, 1);
    LdyDp(cpu, 0x8b13, DP_TASK);
    return JmlBody(cpu, 0x8b15, KdcHleTaskFree);
    }
}

/* $83:8B19: Clone 5: right and up right. */
static RecompReturn CourseMapLastSparksRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8b19, TASK_SPRITE_BUCKET, 1);
    TASK_PLACE(0x8b1f, 0x184, 0x9c);
    TASK_MOVE_PULLED(0x8b26, 0, 0, 6, 0, 0x80, 0x138);
    SHOW_FRAME(0x8b32, 1, 1);
    SHOW_FRAME(0x8b37, 3, 1);
    SHOW_FRAME(0x8b3c, 5, 1);
    TASK_PLACE(0x8b41, 0x184, 0x94);
    TASK_MOVE_PULLED(0x8b48, 0x20, 0, 6, 0, 0xa0, 0x138);
    SHOW_FRAME(0x8b54, 2, 1);
    SHOW_FRAME(0x8b59, 4, 1);
    SHOW_FRAME(0x8b5e, 6, 1);
    LdyDp(cpu, 0x8b63, DP_TASK);
    return JmlBody(cpu, 0x8b65, KdcHleTaskFree);
    }
}

/* $83:8B69: Show the last course in the first of its seven palettes, the one it keeps. */
static RecompReturn CourseMapLastColorsPlain(CpuState *cpu) {
    LdxImm(cpu, 0x8b69, LAST_COURSE_COLORS);
    Bra(cpu, 0x8b6c);
    return CourseMapLastColorsSet(cpu);
}

/* $83:8B6E: The same in the second palette. */
static RecompReturn CourseMapLastColorsSecond(CpuState *cpu) {
    LdxImm(cpu, 0x8b6e, LAST_COURSE_COLORS + PALETTE_BYTES);
    Bra(cpu, 0x8b71);
    return CourseMapLastColorsSet(cpu);
}

/* $83:8B73: The same in the third palette. */
static RecompReturn CourseMapLastColorsThird(CpuState *cpu) {
    LdxImm(cpu, 0x8b73, LAST_COURSE_COLORS + 2 * PALETTE_BYTES);
    Bra(cpu, 0x8b76);
    return CourseMapLastColorsSet(cpu);
}

/* $83:8B78: The same in the fourth palette. */
static RecompReturn CourseMapLastColorsFourth(CpuState *cpu) {
    LdxImm(cpu, 0x8b78, LAST_COURSE_COLORS + 3 * PALETTE_BYTES);
    Bra(cpu, 0x8b7b);
    return CourseMapLastColorsSet(cpu);
}

/* $83:8B7D: The same in the fifth palette. */
static RecompReturn CourseMapLastColorsFifth(CpuState *cpu) {
    LdxImm(cpu, 0x8b7d, LAST_COURSE_COLORS + 4 * PALETTE_BYTES);
    Bra(cpu, 0x8b80);
    return CourseMapLastColorsSet(cpu);
}

/* $83:8B82: The same in the sixth palette. */
static RecompReturn CourseMapLastColorsSixth(CpuState *cpu) {
    LdxImm(cpu, 0x8b82, LAST_COURSE_COLORS + 5 * PALETTE_BYTES);
    Bra(cpu, 0x8b85);
    return CourseMapLastColorsSet(cpu);
}

/* $83:8B87: The same in the seventh palette, used once after the flash. */
static RecompReturn CourseMapLastColorsSeventh(CpuState *cpu) {
    LdxImm(cpu, 0x8b87, LAST_COURSE_COLORS + 6 * PALETTE_BYTES);
    return CourseMapLastColorsSet(cpu);
}

/* $83:8B8A: X = palette in bank $98. Copy 16 colors to the sprite palette of the last
 * course, show its picture and stop the task. Returns Y = task. */
static RecompReturn CourseMapLastColorsSet(CpuState *cpu) {
    LdaImm(cpu, 0x8b8a, 0x20);
    LdyImm(cpu, 0x8b8d, 0xd0);
    GUEST_CALL(JslGuest(cpu, 0x8b90, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0x8b94, DP_TASK);
    Tyx(cpu, 0x8b96);
    SetAbsY(cpu, 0x8b97, TASK_ANIMATION, 0);
    TASK_DRIFT(0x8b9d, 0, 0);
    TASK_HALT(0x8ba4);
    return Rts(cpu, 0x8ba7);
}

/* $83:8BA8: Task $9E: the last course on the map, once it has been opened. Stands still. */
static RecompReturn CourseMapLastTask(CpuState *cpu) {
    SetAbsY(cpu, 0x8ba8, TASK_LAYOUTS, LAYOUTS_LAST_COURSE);
    SetAbsY(cpu, 0x8bae, TASK_SCREEN_X, 0x17c);
    Tyx(cpu, 0x8bb4);
    StzAbsX(cpu, 0x8bb5, TASK_SCREEN_X_FRACTION);
    SetAbsY(cpu, 0x8bb8, TASK_SCREEN_Y, 0x9c);
    Tyx(cpu, 0x8bbe);
    StzAbsX(cpu, 0x8bbf, TASK_SCREEN_Y_FRACTION);
    SetAbsY(cpu, 0x8bc2, TASK_SPRITE_BUCKET, 2);
    SetAbsY(cpu, 0x8bc8, TASK_ANIMATION, 0);
    LdyDp(cpu, 0x8bce, DP_TASK);
    SetAbsY(cpu, 0x8bd0, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0x8bd6, CourseMapLastTask);
    return Rtl(cpu, 0x8be2);
}

/* $83:8BE3: Task subroutine, returns to TASK_RETURN_PC: Kirby hops up while he turns, about
 * 25 frames, and lands on the same spot. */
static RecompReturn CourseMapKirbyHop(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_MOVE_PULLED(0x8be3, 0x40, 0, 4, 0, 0xc0, 0x51);
    SHOW_FRAME(0x8bef, 6, 3);
    SHOW_FRAME(0x8bf4, 6, 3);
    SHOW_FRAME(0x8bf9, 6, 3);
    SHOW_FRAME(0x8bfe, 8, 1);
    SHOW_FRAME(0x8c03, 9, 1);
    SHOW_FRAME(0x8c08, 0xa, 1);
    SHOW_FRAME(0x8c0d, 0xb, 1);
    SHOW_FRAME(0x8c12, 0xc, 1);
    TASK_PLACE(0x8c17, 0x80, 0x70);
    /* Return to the caller's address. */
    LdaAbsY(cpu, 0x8c1e, TASK_RETURN_PC);
    StaDp(cpu, 0x8c21, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x8c23, TASK_RETURN_BANK);
    StaDp(cpu, 0x8c26, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x8c28, TASK_ENTRY);
    }
}

/* $83:8C2B: The jump to course 2 or 5: let the journey begin, wait, one high arc up and
 * down, then return through TASK_RETURN_PC. */
static RecompReturn CourseMapKirbyJumpHigh(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbsY(cpu, 0x8c2b, KIRBY_JOURNEY);
    IncAbsX(cpu, 0x8c2e, JOURNEY_STARTED);
    SLEEP(0x8c31, 19);
    TASK_MOVE_PULLED(0x8c38, 0x40, 0, 9, 0, 0xc4, 0x78);
    SLEEP(0x8c44, 24);
    TASK_MOVE_PULLED(0x8c4b, 0xc0, 0, 9, 0, 0x44, 0x78);
    SLEEP(0x8c57, 18);
    LdaAbsY(cpu, 0x8c5e, TASK_RETURN_PC);
    StaDp(cpu, 0x8c61, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x8c63, TASK_RETURN_BANK);
    StaDp(cpu, 0x8c66, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x8c68, TASK_ENTRY);
    }
}

/* $83:8C6B: The jump to course 3 or 8: a loop in six curves. The journey begins in the
 * middle of it. */
static RecompReturn CourseMapKirbyJumpLoop(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0x8c6b, 19);
    TASK_MOVE_PULLED(0x8c72, 0x44, 0, 8, 0, 0xc0, 0x40);
    SLEEP(0x8c7e, 7);
    TASK_MOVE_PULLED(0x8c85, 0x58, 0, 7, 0, 0xc0, 0xd0);
    SLEEP(0x8c91, 6);
    TASK_MOVE_PULLED(0x8c98, 0x98, 0, 6, 0, 0, 0xe0);
    SLEEP(0x8ca4, 6);
    LdxAbsY(cpu, 0x8cab, KIRBY_JOURNEY);
    IncAbsX(cpu, 0x8cae, JOURNEY_STARTED);
    TASK_MOVE_PULLED(0x8cb1, 0xd8, 0, 6, 0, 0x40, 0xc0);
    SLEEP(0x8cbd, 6);
    TASK_MOVE_PULLED(0x8cc4, 0x10, 0, 5, 0, 0x75, 0x80);
    SLEEP(0x8cd0, 11);
    TASK_MOVE_PULLED(0x8cd7, 0x40, 0, 4, 0, 0xc1, 0x52);
    SLEEP(0x8ce3, 31);
    LdaAbsY(cpu, 0x8cea, TASK_RETURN_PC);
    StaDp(cpu, 0x8ced, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x8cef, TASK_RETURN_BANK);
    StaDp(cpu, 0x8cf2, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x8cf4, TASK_ENTRY);
    }
}

/* $83:8CF7: The jump to course 4: up, then down in small swings to both sides. */
static RecompReturn CourseMapKirbyJumpDrift(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0x8cf7, 19);
    TASK_MOVE_PULLED(0x8cfe, 0x40, 0, 7, 0, 0xc0, 0x4a);
    SLEEP(0x8d0a, 17);
    LdxAbsY(cpu, 0x8d11, KIRBY_JOURNEY);
    IncAbsX(cpu, 0x8d14, JOURNEY_STARTED);
    SLEEP(0x8d17, 2);
    TASK_MOVE_PULLED(0x8d1e, 0x40, 0, 2, 0, 0xbc, 0x4a);
    SLEEP(0x8d2a, 20);
    TASK_MOVE_PULLED(0x8d31, 0xbb, 0, 2, 0, 0xc0, 0x4c);
    SLEEP(0x8d3d, 6);
    TASK_MOVE_PULLED(0x8d44, 0xbb, 0, 2, 0, 0xc4, 0x4c);
    SLEEP(0x8d50, 6);
    TASK_MOVE_PULLED(0x8d57, 0xc6, 0, 2, 0, 0xc6, 0x21);
    SLEEP(0x8d63, 6);
    TASK_MOVE_PULLED(0x8d6a, 0xca, 0, 2, 0, 0xc8, 0x41);
    SLEEP(0x8d76, 0);
    LdaAbsY(cpu, 0x8d7d, TASK_RETURN_PC);
    StaDp(cpu, 0x8d80, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x8d82, TASK_RETURN_BANK);
    StaDp(cpu, 0x8d85, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x8d87, TASK_ENTRY);
    }
}

/* $83:8D8A: The jump to course 6: the high arc of $83:8C2B, then a slow end. */
static RecompReturn CourseMapKirbyJumpSoft(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0x8d8a, 19);
    LdxAbsY(cpu, 0x8d91, KIRBY_JOURNEY);
    IncAbsX(cpu, 0x8d94, JOURNEY_STARTED);
    TASK_MOVE_PULLED(0x8d97, 0x40, 0, 9, 0, 0xc4, 0x78);
    SLEEP(0x8da3, 24);
    TASK_MOVE_PULLED(0x8daa, 0xc0, 0, 9, 0, 0x44, 0x78);
    SLEEP(0x8db6, 24);
    TASK_MOVE_PULLED(0x8dbd, 0x3f, 0, 4, 0, 0xc0, 0x24);
    SLEEP(0x8dc9, 18);
    TASK_MOVE(0x8dd0, 0x40, 0, 1, 0);
    SLEEP(0x8dd9, 12);
    LdaAbsY(cpu, 0x8de0, TASK_RETURN_PC);
    StaDp(cpu, 0x8de3, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x8de5, TASK_RETURN_BANK);
    StaDp(cpu, 0x8de8, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x8dea, TASK_ENTRY);
    }
}

/* $83:8DED: The jump to course 7: one wide arc for 43 frames. */
static RecompReturn CourseMapKirbyJumpLong(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0x8ded, 16);
    LdxAbsY(cpu, 0x8df4, KIRBY_JOURNEY);
    IncAbsX(cpu, 0x8df7, JOURNEY_STARTED);
    SLEEP(0x8dfa, 2);
    TASK_MOVE_PULLED(0x8e01, 0x40, 0, 7, 0, 0xc0, 0x4c);
    SLEEP(0x8e0d, 42);
    LdaAbsY(cpu, 0x8e14, TASK_RETURN_PC);
    StaDp(cpu, 0x8e17, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x8e19, TASK_RETURN_BANK);
    StaDp(cpu, 0x8e1c, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x8e1e, TASK_ENTRY);
    }
}

/* $83:8E21: Update routine while he stands: four pictures of twelve frames, with the shadow
 * picture that belongs to each. No shadow on the last course. */
static RecompReturn CourseMapKirbyLook(CpuState *cpu) {
    LdaAbs(cpu, 0x8e21, COURSE_MAP_COURSE);
    CmpImm(cpu, 0x8e24, LAST_COURSE);
    if (!Bne(cpu, 0x8e27)) SetAbs(cpu, 0x8e29, COURSE_MAP_SHADOW, NO_PICTURE);
    DecAbsX(cpu, 0x8e2f, LOOK_COUNTDOWN);
    if (!Bpl(cpu, 0x8e32)) {
        /* The next picture; a negative entry starts over. */
        LdxAbsY(cpu, 0x8e34, LOOK_STEP);
        Inx(cpu, 0x8e37);
        Inx(cpu, 0x8e38);
        for (;;) {
            LdaLongX(cpu, 0x8e39, COURSE_MAP_LOOKS);
            if (Bpl(cpu, 0x8e3d)) break;
            LdxImm(cpu, 0x8e3f, 0);
            Bra(cpu, 0x8e42);
        }
        StaAbsY(cpu, 0x8e44, TASK_ANIMATION);
        Txa(cpu, 0x8e47);
        StaAbsY(cpu, 0x8e48, LOOK_STEP);
        SetAbsY(cpu, 0x8e4b, LOOK_COUNTDOWN, 0xb);
        LdaLongX(cpu, 0x8e51, COURSE_MAP_LOOK_SHADOWS);
        StaAbs(cpu, 0x8e55, COURSE_MAP_SHADOW);
    }
    return Rtl(cpu, 0x8e58);
}

/* $83:8E6B: Task $A8: Kirby's shadow, behind him at the same place. */
static RecompReturn CourseMapShadowTask(CpuState *cpu) {
    SetAbs(cpu, 0x8e6b, COURSE_MAP_SHADOW, NO_PICTURE);
    SetAbsY(cpu, 0x8e71, TASK_SPRITE_BUCKET, 8);
    SetAbsY(cpu, 0x8e77, TASK_LAYOUTS, LAYOUTS_MAP_SHADOW);
    SetTaskUpdate(cpu, 0x8e7d, AT(CourseMapShadowUpdate));
    LdyDp(cpu, 0x8e89, DP_TASK);
    SetAbsY(cpu, 0x8e8b, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0x8e91, CourseMapShadowTask);
    return Rtl(cpu, 0x8e9d);
}

/* $83:8E9E: Update routine: show the picture in COURSE_MAP_SHADOW; $FFFF is none. */
static RecompReturn CourseMapShadowUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0x8e9e, COURSE_MAP_SHADOW);
    StaAbsY(cpu, 0x8ea1, TASK_ANIMATION);
    return Rtl(cpu, 0x8ea4);
}

/* $83:8EA5: Task $9B: move the scenery. The tiles of background 1 alternate between two sets
 * every 30 frames; the update routine turns the colors. */
static RecompReturn CourseMapSceneryTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbsX(cpu, 0x8ea5, COLOR_COUNTDOWN);
    StzAbsX(cpu, 0x8ea8, COLOR_STEP);
    SetTaskUpdate(cpu, 0x8eab, AT(CourseMapSceneryColors));
    for (;;) {
        /* Character base 3 for background 1, for 30 frames. */
        Sep(cpu, 0x8eb7, 0x20);
        LdaAbs(cpu, 0x8eb9, BG12NBA_SHADOW);
        AndImm(cpu, 0x8ebc, 0xf);
        OraImm(cpu, 0x8ebe, 0x30);
        StaAbs(cpu, 0x8ec0, BG12NBA_SHADOW);
        Rep(cpu, 0x8ec3, 0x20);
        SLEEP(0x8ec5, 29);
        /* Character base 4, for 30 frames. */
        Sep(cpu, 0x8ecc, 0x20);
        LdaAbs(cpu, 0x8ece, BG12NBA_SHADOW);
        AndImm(cpu, 0x8ed1, 0xf);
        OraImm(cpu, 0x8ed3, 0x40);
        StaAbs(cpu, 0x8ed5, BG12NBA_SHADOW);
        Rep(cpu, 0x8ed8, 0x20);
        SLEEP(0x8eda, 29);
        Bra(cpu, 0x8ee1);
    }
    }
}

/* $83:8EE3: Update routine: every 16 frames copy the next 11 colors of a cycle, from a list
 * of its own for the extra courses. */
static RecompReturn CourseMapSceneryColors(CpuState *cpu) {
    enum { STEP_OFFSET = 0xb0 };
    DecAbsX(cpu, 0x8ee3, COLOR_COUNTDOWN);
    if (!Bpl(cpu, 0x8ee6)) {
        /* The next step of the cycle; a negative entry starts over. */
        LdaAbsY(cpu, 0x8ee8, COLOR_STEP);
        IncA(cpu, 0x8eeb);
        IncA(cpu, 0x8eec);
        for (;;) {
            StaAbsY(cpu, 0x8eed, COLOR_STEP);
            Tax(cpu, 0x8ef0);
            LdaLongX(cpu, 0x8ef1, COURSE_MAP_COLOR_STEPS);
            if (Bpl(cpu, 0x8ef5)) break;
            LdaImm(cpu, 0x8ef7, 0);
            Bra(cpu, 0x8efa);
        }
        StaDp(cpu, 0x8efc, STEP_OFFSET);
        /* One list of colors for the normal courses, one for the extra courses. */
        LdaImm(cpu, 0x8efe, SCENERY_COLORS);
        LdxAbs(cpu, 0x8f01, EXTRA_COURSES);
        if (!Beq(cpu, 0x8f04)) LdaImm(cpu, 0x8f06, SCENERY_COLORS_EXTRA);
        AddDp(cpu, 0x8f09, STEP_OFFSET);
        Tax(cpu, 0x8f0c);
        LdaImm(cpu, 0x8f0d, 0x16);
        LdyImm(cpu, 0x8f10, 0x41);
        GUEST_CALL(JslGuest(cpu, 0x8f13, AT(KdcHlePaletteCopy)));
        LdyDp(cpu, 0x8f17, DP_TASK);
        SetAbsY(cpu, 0x8f19, COLOR_COUNTDOWN, 0xf);
    }
    return Rtl(cpu, 0x8f1f);
}

/* $83:8F32: Task $9F: a medal won earlier beside its course. Its picture was set by the
 * creator. */
static RecompReturn CourseMapMedalTask(CpuState *cpu) {
    SetAbsY(cpu, 0x8f32, TASK_LAYOUTS, LAYOUTS_MEDALS);
    SetAbsY(cpu, 0x8f38, TASK_SPRITE_BUCKET, 9);
    LdyDp(cpu, 0x8f3e, DP_TASK);
    SetAbsY(cpu, 0x8f40, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0x8f46, CourseMapMedalTask);
    return Rtl(cpu, 0x8f52);
}

/* $83:8F53: Task $A0: the medal just won appears at its course, NEW_MEDAL_COURSE. A
 * flash of four pictures, then task $A1 stays there. Nothing if no medal was won. */
static RecompReturn CourseMapNewMedalTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0x8f53, MEDAL_KIND);
    if (!Bne(cpu, 0x8f56)) {
        JmpAbs(cpu, 0x8f58);
    } else {
        /* The place of the medal is that of the course plus the middle of the screen. */
        LdaAbsY(cpu, 0x8f5b, NEW_MEDAL_COURSE);
        AndImm(cpu, 0x8f5e, 7);
        LdaWordTable(cpu, 0x8f61, COURSE_MAP_MEDAL_PLACES_X);
        AddImm(cpu, 0x8f67, 0x80);
        StaAbsY(cpu, 0x8f6b, TASK_SCREEN_X);
        LdaLongX(cpu, 0x8f6e, COURSE_MAP_MEDAL_PLACES_Y);
        AddImm(cpu, 0x8f72, 0x70);
        StaAbsY(cpu, 0x8f76, TASK_SCREEN_Y);
        SetAbsY(cpu, 0x8f79, TASK_LAYOUTS, LAYOUTS_MEDAL_FLASH);
        SetAbsY(cpu, 0x8f7f, TASK_SPRITE_BUCKET, 8);
        /* Wait half a second, then the flash. */
        SLEEP(0x8f85, 31);
        SetAbsY(cpu, 0x8f8c, TASK_ANIMATION, 0);
        SLEEP(0x8f92, 3);
        IncTask(cpu, 0x8f99, TASK_ANIMATION);
        SLEEP(0x8f9d, 3);
        IncTask(cpu, 0x8fa4, TASK_ANIMATION);
        SLEEP(0x8fa8, 3);
        IncTask(cpu, 0x8faf, TASK_ANIMATION);
        SLEEP(0x8fb3, 3);
        /* The medal itself is another task, so that the flash can end in front of it. */
        LdxAbsY(cpu, 0x8fba, TASK_SCREEN_X);
        LdaAbsY(cpu, 0x8fbd, TASK_SCREEN_Y);
        Tay(cpu, 0x8fc0);
        LdaImm(cpu, 0x8fc1, TASK_COURSE_MAP_WON_MEDAL);
        GUEST_CALL(JslGuest(cpu, 0x8fc4, AT(KdcHleTaskCreateWorld)));
        LdaAbs(cpu, 0x8fc8, MEDAL_KIND);
        StaAbsY(cpu, 0x8fcb, TASK_ANIMATION);
        LdyDp(cpu, 0x8fce, DP_TASK);
        IncTask(cpu, 0x8fd0, TASK_ANIMATION);
        SLEEP(0x8fd4, 3);
    }
    LdyDp(cpu, 0x8fdb, DP_TASK);
    return JmlBody(cpu, 0x8fdd, KdcHleTaskFree);
    }
}

/* $83:8FE1: Task $A1: the medal that has just appeared, in front of the others. */
static RecompReturn CourseMapWonMedalTask(CpuState *cpu) {
    SetAbsY(cpu, 0x8fe1, TASK_LAYOUTS, LAYOUTS_MEDALS);
    SetAbsY(cpu, 0x8fe7, TASK_SPRITE_BUCKET, 8);
    LdyDp(cpu, 0x8fed, DP_TASK);
    SetAbsY(cpu, 0x8fef, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0x8ff5, CourseMapWonMedalTask);
    return Rtl(cpu, 0x9001);
}

/* $83:9002: Task $9C: a puff of smoke where a course grows. PUFF_TIMING = 0-3 picks one of
 * four timings, so that puffs made together differ. */
static RecompReturn CourseMapPuffTask(CpuState *cpu) {
    SetAbsY(cpu, 0x9002, TASK_LAYOUTS, LAYOUTS_PUFF);
    SetAbsY(cpu, 0x9008, TASK_SPRITE_BUCKET, 3);
    LdaAbsY(cpu, 0x900e, PUFF_TIMING);
    CmpImm(cpu, 0x9011, 4);
    while (Bcs(cpu, 0x9014)) {}
    AslA(cpu, 0x9016);
    Tax(cpu, 0x9017);
    return JmpTableAway(cpu, 0x9018, PUFF_TIMINGS);
}

/* $83:9023: First timing: starts at once. */
static RecompReturn CourseMapPuffFirst(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x9023, TASK_ANIMATION, 0);
    SLEEP(0x9029, 0);
    SetAbsY(cpu, 0x9030, TASK_ANIMATION, 2);
    SLEEP(0x9036, 7);
    SetAbsY(cpu, 0x903d, TASK_ANIMATION, 1);
    SLEEP(0x9043, 5);
    SetAbsY(cpu, 0x904a, TASK_ANIMATION, 0);
    SLEEP(0x9050, 3);
    SetAbsY(cpu, 0x9057, TASK_ANIMATION, 3);
    SLEEP(0x905d, 1);
    SetAbsY(cpu, 0x9064, TASK_ANIMATION, 4);
    SLEEP(0x906a, 0);
    LdyDp(cpu, 0x9071, DP_TASK);
    return JmlBody(cpu, 0x9073, KdcHleTaskFree);
    }
}

/* $83:9077: Second timing: starts after 24 frames. */
static RecompReturn CourseMapPuffSecond(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x9077, TASK_ANIMATION, NO_PICTURE);
    SLEEP(0x907d, 23);
    SetAbsY(cpu, 0x9084, TASK_ANIMATION, 4);
    SLEEP(0x908a, 0);
    SetAbsY(cpu, 0x9091, TASK_ANIMATION, 0);
    SLEEP(0x9097, 3);
    SetAbsY(cpu, 0x909e, TASK_ANIMATION, 3);
    SLEEP(0x90a4, 4);
    SetAbsY(cpu, 0x90ab, TASK_ANIMATION, 4);
    SLEEP(0x90b1, 1);
    LdyDp(cpu, 0x90b8, DP_TASK);
    return JmlBody(cpu, 0x90ba, KdcHleTaskFree);
    }
}

/* $83:90BE: Third timing: starts after 16 frames. */
static RecompReturn CourseMapPuffThird(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x90be, TASK_ANIMATION, NO_PICTURE);
    SLEEP(0x90c4, 15);
    SetAbsY(cpu, 0x90cb, TASK_ANIMATION, 1);
    SLEEP(0x90d1, 1);
    SetAbsY(cpu, 0x90d8, TASK_ANIMATION, 3);
    SLEEP(0x90de, 3);
    SetAbsY(cpu, 0x90e5, TASK_ANIMATION, 0);
    SLEEP(0x90eb, 5);
    SetAbsY(cpu, 0x90f2, TASK_ANIMATION, 3);
    SLEEP(0x90f8, 3);
    LdyDp(cpu, 0x90ff, DP_TASK);
    return JmlBody(cpu, 0x9101, KdcHleTaskFree);
    }
}

/* $83:9105: Fourth timing: starts at once, in another order. */
static RecompReturn CourseMapPuffFourth(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x9105, TASK_ANIMATION, 0);
    SLEEP(0x910b, 1);
    SetAbsY(cpu, 0x9112, TASK_ANIMATION, 2);
    SLEEP(0x9118, 5);
    SetAbsY(cpu, 0x911f, TASK_ANIMATION, 1);
    SLEEP(0x9125, 7);
    SetAbsY(cpu, 0x912c, TASK_ANIMATION, 0);
    SLEEP(0x9132, 1);
    SetAbsY(cpu, 0x9139, TASK_ANIMATION, 3);
    SLEEP(0x913f, 3);
    SetAbsY(cpu, 0x9146, TASK_ANIMATION, 4);
    SLEEP(0x914c, 1);
    LdyDp(cpu, 0x9153, DP_TASK);
    return JmlBody(cpu, 0x9155, KdcHleTaskFree);
    }
}

/* $83:9159: Task $A6: a star thrown off by a hop. The clone number is its place and
 * direction: 0-3 around Kirby, 4 and 5 from his feet when he leaves. */
static RecompReturn CourseMapHopStarTask(CpuState *cpu) {
    SetTaskDraw(cpu, 0x9159, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0x9165, TASK_SPRITE_BUCKET, 2);
    SetAbsY(cpu, 0x916b, TASK_LAYOUTS, LAYOUTS_MAP_STARS);
    SetAbsY(cpu, 0x9171, TASK_ANIMATION, 0xa);
    GUEST_CALL(JslBody(cpu, 0x9177, TaskMotionClear));
    LdaAbsY(cpu, 0x917b, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0x917e, 6);
    while (Bcs(cpu, 0x9181)) {}
    AslA(cpu, 0x9183);
    Tax(cpu, 0x9184);
    return JmpTableAway(cpu, 0x9185, HOP_STAR_DIRECTIONS);
}

/* $83:9194: Clone 4: from Kirby's place up to the left. */
static RecompReturn CourseMapHopStarLeaveLeft(CpuState *cpu) {
    TASK_PLACE(0x9194, 0x80, 0x70);
    Bra(cpu, 0x919b);
    return CourseMapHopStarFlyLeft(cpu);
}

/* $83:919D: Clone 0: up and to the left. */
static RecompReturn CourseMapHopStarUpLeft(CpuState *cpu) {
    TASK_PLACE(0x919d, 0x78, 0x5c);
    return CourseMapHopStarFlyLeft(cpu);
}

/* $83:91A4: The rest of the two stars that fly up to the left. */
static RecompReturn CourseMapHopStarFlyLeft(CpuState *cpu) {
    TASK_MOVE_PULLED(0x91a4, 0x54, 0, 2, 0, 0xc0, 0x24);
    Bra(cpu, 0x91b0);
    return CourseMapHopStarEnd(cpu);
}

/* $83:91B2: Clone 5: from Kirby's place up to the right. */
static RecompReturn CourseMapHopStarLeaveRight(CpuState *cpu) {
    TASK_PLACE(0x91b2, 0x80, 0x70);
    Bra(cpu, 0x91b9);
    return CourseMapHopStarFlyRight(cpu);
}

/* $83:91BB: Clone 1: up and to the right. */
static RecompReturn CourseMapHopStarUpRight(CpuState *cpu) {
    TASK_PLACE(0x91bb, 0x88, 0x5c);
    return CourseMapHopStarFlyRight(cpu);
}

/* $83:91C2: The rest of the two stars that fly up to the right. */
static RecompReturn CourseMapHopStarFlyRight(CpuState *cpu) {
    TASK_MOVE_PULLED(0x91c2, 0x24, 0, 2, 0, 0xc0, 0x24);
    Bra(cpu, 0x91ce);
    return CourseMapHopStarEnd(cpu);
}

/* $83:91D0: Clone 2: down and to the left. */
static RecompReturn CourseMapHopStarDownLeft(CpuState *cpu) {
    TASK_PLACE(0x91d0, 0x78, 0x68);
    TASK_MOVE_PULLED(0x91d7, 0xac, 0, 2, 0, 0x40, 0x24);
    Bra(cpu, 0x91e3);
    return CourseMapHopStarEnd(cpu);
}

/* $83:91E5: Clone 3: down and to the right. */
static RecompReturn CourseMapHopStarDownRight(CpuState *cpu) {
    TASK_PLACE(0x91e5, 0x88, 0x68);
    TASK_MOVE_PULLED(0x91ec, 0xd4, 0, 2, 0, 0x40, 0x24);
    return CourseMapHopStarEnd(cpu);
}

/* $83:91F8: The rest of all six: fly for 8 frames, hang for 10, end. */
static RecompReturn CourseMapHopStarEnd(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0x91f8, 7);
    TASK_HALT(0x91ff);
    SLEEP(0x9202, 9);
    LdyDp(cpu, 0x9209, DP_TASK);
    return JmlBody(cpu, 0x920b, KdcHleTaskFree);
    }
}

/* $83:920F: A = sound effect. Play it and set up the current task as a burst at Kirby's
 * place. Returns Y = task. */
static RecompReturn CourseMapBurstStart(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0x920f, AT(KdcHleSoundEffectPlay)));
    LdyDp(cpu, 0x9213, DP_TASK);
    SetTaskDraw(cpu, 0x9215, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0x9221, TASK_SPRITE_BUCKET, 2);
    SetAbsY(cpu, 0x9227, TASK_LAYOUTS, LAYOUTS_MAP_STARS);
    TASK_PLACE(0x922d, 0x80, 0x70);
    SetAbsY(cpu, 0x9234, TASK_ANIMATION, 0);
    GUEST_CALL(JslBody(cpu, 0x923a, TaskMotionClear));
    return Rts(cpu, 0x923e);
}

/* $83:923F: Task $A3: the burst around Kirby as he hops, then four stars. */
static RecompReturn CourseMapHopBurstTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x923f, 0x1d);
    GUEST_CALL(JsrBody(cpu, 0x9242, CourseMapBurstStart));
    TASK_PLACE(0x9245, 0x80, 0x70);
    SHOW_FRAME(0x924c, 0xff, 11);
    SHOW_FRAME(0x9251, 4, 3);
    SHOW_FRAME(0x9256, 3, 3);
    SHOW_FRAME(0x925b, 0, 1);
    /* One star in each direction. */
    LdaImm(cpu, 0x9260, 3);
    do {
        Pha(cpu, 0x9263);
        GUEST_CALL(CreateTask(cpu, 0x9264, TASK_COURSE_MAP_HOP_STAR));
        Pla(cpu, 0x926b);
        StaAbsY(cpu, 0x926c, TASK_CLONE_NUMBER);
        DecA(cpu, 0x926f);
    } while (Bpl(cpu, 0x9270));
    LdyDp(cpu, 0x9272, DP_TASK);
    return JmlBody(cpu, 0x9274, KdcHleTaskFree);
    }
}

/* $83:9278: Task $A4: the burst when Kirby leaves for a course, eight pictures of four
 * frames. */
static RecompReturn CourseMapLeaveBurstTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x9278, 0x62);
    GUEST_CALL(JsrBody(cpu, 0x927b, CourseMapBurstStart));
    SHOW_FRAME(0x927e, 0, 3);
    SHOW_FRAME(0x9283, 3, 3);
    SHOW_FRAME(0x9288, 4, 3);
    SHOW_FRAME(0x928d, 5, 3);
    SHOW_FRAME(0x9292, 6, 3);
    SHOW_FRAME(0x9297, 7, 3);
    SHOW_FRAME(0x929c, 8, 3);
    SHOW_FRAME(0x92a1, 9, 3);
    LdyDp(cpu, 0x92a6, DP_TASK);
    return JmlBody(cpu, 0x92a8, KdcHleTaskFree);
    }
}

/* $83:92AC: Update routine: leave a trail of stars that stay where they are. */
static RecompReturn CourseMapTrailStill(CpuState *cpu) {
    LdaImm(cpu, 0x92ac, 0);
    Bra(cpu, 0x92af);
    return CourseMapTrailStart(cpu);
}

/* $83:92B1: Update routine: leave a trail of stars that scatter and rise. */
static RecompReturn CourseMapTrailRising(CpuState *cpu) {
    LdaImm(cpu, 0x92b1, 2);
    Bra(cpu, 0x92b4);
    return CourseMapTrailStart(cpu);
}

/* $83:92B6: Update routine: leave a trail of stars that drift back against Kirby's own
 * movement. */
static RecompReturn CourseMapTrailBlown(CpuState *cpu) {
    LdaImm(cpu, 0x92b6, 4);
    return CourseMapTrailStart(cpu);
}

/* $83:92B9: A = kind of trail, 0, 2 or 4. Store it, make CourseMapTrailUpdate the update
 * routine and run it. */
static RecompReturn CourseMapTrailStart(CpuState *cpu) {
    StaAbsY(cpu, 0x92b9, TRAIL_KIND);
    SetAbsY(cpu, 0x92bc, TASK_CALLBACK_PC, (uint16_t)AT(CourseMapTrailUpdate));
    StzAbsX(cpu, 0x92c2, TRAIL_COUNTDOWN);
    return CourseMapTrailUpdate(cpu);
}

/* $83:92C5: Update routine: every few frames, by the kind of trail, make a star (task $A5)
 * at the place on the map where Kirby is. */
static RecompReturn CourseMapTrailUpdate(CpuState *cpu) {
    DecAbsX(cpu, 0x92c5, TRAIL_COUNTDOWN);
    if (!Bpl(cpu, 0x92c8)) {
        /* One interval per kind of trail. */
        LdxAbsY(cpu, 0x92ca, TRAIL_KIND);
        LdaLongX(cpu, 0x92cd, COURSE_MAP_TRAIL_DELAYS);
        StaAbsY(cpu, 0x92d1, TRAIL_COUNTDOWN);
        /* From the place on the screen to the place on the map. */
        LdaAbsY(cpu, 0x92d4, TASK_SCREEN_X);
        AddAbs(cpu, 0x92d7, COURSE_MAP_GOAL_X);
        Tax(cpu, 0x92db);
        LdaAbsY(cpu, 0x92dc, TASK_SCREEN_Y);
        AddAbs(cpu, 0x92df, COURSE_MAP_GOAL_Y);
        Tay(cpu, 0x92e3);
        LdaImm(cpu, 0x92e4, TASK_COURSE_MAP_TRAIL_STAR);
        GUEST_CALL(JslGuest(cpu, 0x92e7, AT(KdcHleTaskCreateWorld)));
        /* The star looks up its maker's velocity later. */
        LdaDp(cpu, 0x92eb, DP_TASK);
        StaAbsY(cpu, 0x92ed, STAR_MAKER);
        Tax(cpu, 0x92f0);
        LdaAbsX(cpu, 0x92f1, TRAIL_KIND);
        StaAbsY(cpu, 0x92f4, STAR_TRAIL_KIND);
    }
    return Rtl(cpu, 0x92f7);
}

/* $83:92FE: Task $A5: one star of a trail, eight lines above its maker. STAR_MAKER = its
 * maker's task, STAR_TRAIL_KIND = kind of trail. */
static RecompReturn CourseMapTrailStarTask(CpuState *cpu) {
    SetAbsY(cpu, 0x92fe, TASK_LAYOUTS, LAYOUTS_MAP_STARS);
    SetAbsY(cpu, 0x9304, TASK_ANIMATION, 0xc);
    SetAbsY(cpu, 0x930a, TASK_SPRITE_BUCKET, 2);
    LdaAbsY(cpu, 0x9310, TASK_SCREEN_Y);
    SubImm(cpu, 0x9313, 8);
    StaAbsY(cpu, 0x9317, TASK_SCREEN_Y);
    LdaAbsY(cpu, 0x931a, STAR_TRAIL_KIND);
    LsrA(cpu, 0x931d);
    CmpImm(cpu, 0x931e, 3);
    while (Bcs(cpu, 0x9321)) {}
    AslA(cpu, 0x9323);
    Tax(cpu, 0x9324);
    return JmpTableAway(cpu, 0x9325, TRAIL_STAR_KINDS);
}

/* $83:932E: Kind 0: goes on in $84:B0FC, which is shared with other stars. */
static RecompReturn CourseMapTrailStarStill(CpuState *cpu) {
    SetAbsY(cpu, 0x932e, TASK_ANIMATION, 0xb);
    return JmlTo(cpu, 0x9334, AT(StarSparkFall));
}

/* $83:9338: Kind 2: a random step to the side and a random sideways speed, rising 1.5 pixels
 * a frame for 40 frames. */
static RecompReturn CourseMapTrailStarRising(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* One of eight steps to the side, and the speed that goes with it. */
    GUEST_CALL(JslGuest(cpu, 0x9338, AT(KdcHleRandom)));
    AndImm(cpu, 0x933c, 7);
    AslA(cpu, 0x933f);
    Tax(cpu, 0x9340);
    LdyDp(cpu, 0x9341, DP_TASK);
    LdaLongX(cpu, 0x9343, COURSE_MAP_TRAIL_STEPS);
    AddAbsY(cpu, 0x9347, TASK_SCREEN_X);
    StaAbsY(cpu, 0x934b, TASK_SCREEN_X);
    LdaLongX(cpu, 0x934e, COURSE_MAP_TRAIL_SPEEDS);
    Tax(cpu, 0x9352);
    AndImm(cpu, 0x9353, 0xff);
    Xba(cpu, 0x9356);
    StaAbsY(cpu, 0x9357, TASK_VELOCITY_X_FRACTION);
    Txa(cpu, 0x935a);
    AndImm(cpu, 0x935b, 0xff00);
    if (!Bpl(cpu, 0x935e)) OraImm(cpu, 0x9360, 0xff);
    Xba(cpu, 0x9363);
    StaAbsY(cpu, 0x9364, TASK_VELOCITY_X);
    SetAbsY(cpu, 0x9367, TASK_VELOCITY_Y_FRACTION, LAYOUTS_MEDALS);
    SetAbsY(cpu, 0x936d, TASK_VELOCITY_Y, 0xfffe);
    SLEEP(0x9373, 39);
    LdyDp(cpu, 0x937a, DP_TASK);
    return JmlBody(cpu, 0x937c, KdcHleTaskFree);
    }
}

/* $83:93A0: Kind 4: a slow movement opposite to that of Kirby, for 40 frames. */
static RecompReturn CourseMapTrailStarBlown(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Each axis on its own. */
    LdxAbsY(cpu, 0x93a0, STAR_MAKER);
    LdaAbsX(cpu, 0x93a3, TASK_VELOCITY_X_FRACTION);
    StaDp(cpu, 0x93a6, REVERSED_FRACTION);
    LdaAbsX(cpu, 0x93a8, TASK_VELOCITY_X);
    StaDp(cpu, 0x93ab, REVERSED_WHOLE);
    GUEST_CALL(JsrBody(cpu, 0x93ad, CourseMapTrailReverse));
    LdaDp(cpu, 0x93b0, REVERSED_FRACTION);
    StaAbsY(cpu, 0x93b2, TASK_VELOCITY_X_FRACTION);
    LdaDp(cpu, 0x93b5, REVERSED_WHOLE);
    StaAbsY(cpu, 0x93b7, TASK_VELOCITY_X);
    LdaAbsX(cpu, 0x93ba, TASK_VELOCITY_Y_FRACTION);
    StaDp(cpu, 0x93bd, REVERSED_FRACTION);
    LdaAbsX(cpu, 0x93bf, TASK_VELOCITY_Y);
    StaDp(cpu, 0x93c2, REVERSED_WHOLE);
    GUEST_CALL(JsrBody(cpu, 0x93c4, CourseMapTrailReverse));
    LdaDp(cpu, 0x93c7, REVERSED_FRACTION);
    StaAbsY(cpu, 0x93c9, TASK_VELOCITY_Y_FRACTION);
    LdaDp(cpu, 0x93cc, REVERSED_WHOLE);
    StaAbsY(cpu, 0x93ce, TASK_VELOCITY_Y);
    LdyDp(cpu, 0x93d1, DP_TASK);
    SLEEP(0x93d3, 39);
    LdyDp(cpu, 0x93da, DP_TASK);
    return JmlBody(cpu, 0x93dc, KdcHleTaskFree);
    }
}

/* $83:93E0: REVERSED_FRACTION and REVERSED_WHOLE = a velocity. Turn it round and halve it
 * until its size is below $30 (3/16 pixel a frame). */
static RecompReturn CourseMapTrailReverse(CpuState *cpu) {
    LdaDp(cpu, 0x93e0, REVERSED_FRACTION);
    EorImm(cpu, 0x93e2, 0xffff);
    IncA(cpu, 0x93e5);
    StaDp(cpu, 0x93e6, REVERSED_FRACTION);
    LdaDp(cpu, 0x93e8, REVERSED_WHOLE);
    EorImm(cpu, 0x93ea, 0xffff);
    IncA(cpu, 0x93ed);
    StaDp(cpu, 0x93ee, REVERSED_WHOLE);
    LdaDp(cpu, 0x93f0, REVERSED_SPEED);
    Php(cpu, 0x93f2);
    if (!Bpl(cpu, 0x93f3)) {
        EorImm(cpu, 0x93f5, 0xffff);
        IncA(cpu, 0x93f8);
    }
    do {
        LsrA(cpu, 0x93f9);
        CmpImm(cpu, 0x93fa, 0x30);
    } while (Bcs(cpu, 0x93fd));
    Plp(cpu, 0x93ff);
    if (!Bpl(cpu, 0x9400)) {
        EorImm(cpu, 0x9402, 0xffff);
        IncA(cpu, 0x9405);
    }
    StaDp(cpu, 0x9406, REVERSED_SPEED);
    return Rts(cpu, 0x9408);
}

const KdcRoutine kdc_course_map_actors_routines[] = {
    { 0x838000, 0, 0, CourseMapJourneyTask, NULL },
    { 0x838048, 0, 0, CourseMapJourneyOpened, RESUMES(0x8059) },
    { 0x838089, 3, 0, CourseMapPathSecond, RESUMES(0x809c) },
    { 0x83809f, 3, 0, CourseMapPathThird, RESUMES(0x80b2) },
    { 0x8380b5, 3, 0, CourseMapPathFourth, RESUMES(0x80c8) },
    { 0x8380cb, 3, 0, CourseMapPathFifth, RESUMES(0x80de) },
    { 0x8380e1, 3, 0, CourseMapPathSixth, RESUMES(0x80f4) },
    { 0x8380f7, 3, 0, CourseMapPathSeventh, RESUMES(0x810a) },
    { 0x83810d, 3, 0, CourseMapPathEighth, RESUMES(0x8120) },
    { 0x838123, 3, 0, CourseMapPathLast, RESUMES(0x8131, 0x813e, 0x814f) },
    { 0x83815b, 3, 0, CourseMapJourneyNext, NULL },
    { 0x83816e, 3, 0, CourseMapJourneyPrevious, NULL },
    { 0x83817d, 3, 0, CourseMapJourneyLine, RESUMES(0x819f, 0x81ac) },
    { 0x8381b9, 3, 0, CourseMapJourneyEnd, NULL },
    { 0x8381bc, 3, 0, CourseMapJourneyStop, RESUMES(0x81c6, 0x81d7) },
    { 0x8381ea, 3, 0, CourseMapFollowForward, NULL },
    { 0x838205, 3, 0, CourseMapFollowBackward, NULL },
    { 0x838244, 0, 0, CourseMapKirbyTask, NULL },
    { 0x83828b, 0, 0, CourseMapKirbyOpened, RESUMES(0x8290, 0x82a9, 0x8309) },
    { 0x83831a, 0, 0, CourseMapKirbyWait, RESUMES(0x832b, 0x8348) },
    { 0x83835e, 0, 0, CourseMapKirbyLeave, RESUMES(0x8382, 0x8387, 0x838c, 0x8391, 0x8396, 0x839b,
        0x83bf) },
    { 0x8383c4, 0, 0, CourseMapKirbyIdle, RESUMES(0x83ce) },
    { 0x8383d0, 0, 0, CourseMapKirbyArrive, RESUMES(0x83dd, 0x83f6) },
    { 0x838402, 0, 0, CourseMapKirbyFirstVisit, RESUMES(0x8437, 0x8450, 0x8463, 0x8470, 0x8498,
        0x84a8) },
    { 0x8384b4, 0, 0, CourseMapKirbyLastOpened, RESUMES(0x84b9, 0x84d2, 0x84e9, 0x8510, 0x8533,
        0x854c, 0x855f, 0x8572, 0x8585, 0x8598) },
    { 0x83859e, 0, 0, CourseMapLastAppearTask, NULL },
    { 0x8385d8, 0, 0, CourseMapLastAppear, RESUMES(0x85f6, 0x85fb, 0x8610, 0x8615, 0x862a, 0x862f,
        0x8644, 0x8649, 0x865e, 0x8663, 0x8678, 0x867d, 0x8692, 0x8697, 0x86ac, 0x86b1, 0x86da,
        0x86df, 0x86f4, 0x86f9, 0x870e, 0x8713, 0x8728, 0x872d, 0x8756, 0x875b, 0x8770, 0x8775,
        0x878a, 0x878f, 0x87a4, 0x87a9, 0x87d2, 0x87d7, 0x87e8, 0x87ed, 0x8802, 0x8807, 0x8818,
        0x881d, 0x8846, 0x8857, 0x8868, 0x8879, 0x889e, 0x88a8, 0x88b9, 0x88c3, 0x88d4, 0x88de,
        0x88ef, 0x88f9, 0x890e, 0x8918, 0x8922, 0x892c, 0x8936, 0x8940, 0x894a, 0x8954, 0x895e,
        0x8968, 0x8990, 0x89a1, 0x89b5, 0x89bf, 0x89e3) },
    { 0x8389e5, 3, 0, CourseMapLastSpark, RESUMES(0x89fb, 0x8a00, 0x8a05, 0x8a0a, 0x8a0f, 0x8a14,
        0x8a19, 0x8a1e, 0x8a23) },
    { 0x838a29, 3, 0, CourseMapLastSparksUp, RESUMES(0x8a47, 0x8a4c, 0x8a51, 0x8a69, 0x8a6e,
        0x8a73) },
    { 0x838a79, 3, 0, CourseMapLastSparksLeft, RESUMES(0x8a97, 0x8a9c, 0x8aa1, 0x8ab9, 0x8abe,
        0x8ac3) },
    { 0x838ac9, 3, 0, CourseMapLastSparksDown, RESUMES(0x8ae7, 0x8aec, 0x8af1, 0x8b09, 0x8b0e,
        0x8b13) },
    { 0x838b19, 3, 0, CourseMapLastSparksRight, RESUMES(0x8b37, 0x8b3c, 0x8b41, 0x8b59, 0x8b5e,
        0x8b63) },
    { 0x838b69, 2, 0, CourseMapLastColorsPlain, NULL },
    { 0x838b6e, 2, 0, CourseMapLastColorsSecond, NULL },
    { 0x838b73, 2, 0, CourseMapLastColorsThird, NULL },
    { 0x838b78, 2, 0, CourseMapLastColorsFourth, NULL },
    { 0x838b7d, 2, 0, CourseMapLastColorsFifth, NULL },
    { 0x838b82, 2, 0, CourseMapLastColorsSixth, NULL },
    { 0x838b87, 2, 0, CourseMapLastColorsSeventh, NULL },
    { 0x838b8a, 2, 0, CourseMapLastColorsSet, NULL },
    { 0x838ba8, 3, 0, CourseMapLastTask, NULL },
    { 0x838be3, 0, 0, CourseMapKirbyHop, RESUMES(0x8bf4, 0x8bf9, 0x8bfe, 0x8c03, 0x8c08, 0x8c0d,
        0x8c12, 0x8c17) },
    { 0x838c2b, 0, 0, CourseMapKirbyJumpHigh, RESUMES(0x8c38, 0x8c4b, 0x8c5e) },
    { 0x838c6b, 0, 0, CourseMapKirbyJumpLoop, RESUMES(0x8c72, 0x8c85, 0x8c98, 0x8cab, 0x8cc4,
        0x8cd7, 0x8cea) },
    { 0x838cf7, 0, 0, CourseMapKirbyJumpDrift, RESUMES(0x8cfe, 0x8d11, 0x8d1e, 0x8d31, 0x8d44,
        0x8d57, 0x8d6a, 0x8d7d) },
    { 0x838d8a, 0, 0, CourseMapKirbyJumpSoft, RESUMES(0x8d91, 0x8daa, 0x8dbd, 0x8dd0, 0x8de0) },
    { 0x838ded, 0, 0, CourseMapKirbyJumpLong, RESUMES(0x8df4, 0x8e01, 0x8e14) },
    { 0x838e21, 3, 0, CourseMapKirbyLook, NULL },
    { 0x838e6b, 3, 0, CourseMapShadowTask, NULL },
    { 0x838e9e, 3, 0, CourseMapShadowUpdate, NULL },
    { 0x838ea5, 0, 0, CourseMapSceneryTask, RESUMES(0x8ecc, 0x8ee1) },
    { 0x838ee3, 3, 0, CourseMapSceneryColors, NULL },
    { 0x838f32, 3, 0, CourseMapMedalTask, NULL },
    { 0x838f53, 3, 0, CourseMapNewMedalTask, RESUMES(0x8f8c, 0x8f99, 0x8fa4, 0x8faf, 0x8fba,
        0x8fdb) },
    { 0x838fe1, 3, 0, CourseMapWonMedalTask, NULL },
    { 0x839002, 0, 0, CourseMapPuffTask, NULL },
    { 0x839023, 3, 0, CourseMapPuffFirst, RESUMES(0x9030, 0x903d, 0x904a, 0x9057, 0x9064, 0x9071) },
    { 0x839077, 3, 0, CourseMapPuffSecond, RESUMES(0x9084, 0x9091, 0x909e, 0x90ab, 0x90b8) },
    { 0x8390be, 3, 0, CourseMapPuffThird, RESUMES(0x90cb, 0x90d8, 0x90e5, 0x90f2, 0x90ff) },
    { 0x839105, 3, 0, CourseMapPuffFourth, RESUMES(0x9112, 0x911f, 0x912c, 0x9139, 0x9146,
        0x9153) },
    { 0x839159, 0, 0, CourseMapHopStarTask, NULL },
    { 0x839194, 3, 0, CourseMapHopStarLeaveLeft, NULL },
    { 0x83919d, 3, 0, CourseMapHopStarUpLeft, NULL },
    { 0x8391a4, 3, 0, CourseMapHopStarFlyLeft, NULL },
    { 0x8391b2, 3, 0, CourseMapHopStarLeaveRight, NULL },
    { 0x8391bb, 3, 0, CourseMapHopStarUpRight, NULL },
    { 0x8391c2, 3, 0, CourseMapHopStarFlyRight, NULL },
    { 0x8391d0, 3, 0, CourseMapHopStarDownLeft, NULL },
    { 0x8391e5, 3, 0, CourseMapHopStarDownRight, NULL },
    { 0x8391f8, 3, 0, CourseMapHopStarEnd, RESUMES(0x91ff, 0x9209) },
    { 0x83920f, 2, 0, CourseMapBurstStart, NULL },
    { 0x83923f, 3, 0, CourseMapHopBurstTask, RESUMES(0x9251, 0x9256, 0x925b, 0x9260) },
    { 0x839278, 3, 0, CourseMapLeaveBurstTask, RESUMES(0x9283, 0x9288, 0x928d, 0x9292, 0x9297,
        0x929c, 0x92a1, 0x92a6) },
    { 0x8392ac, 3, 0, CourseMapTrailStill, NULL },
    { 0x8392b1, 3, 0, CourseMapTrailRising, NULL },
    { 0x8392b6, 3, 0, CourseMapTrailBlown, NULL },
    { 0x8392b9, 3, 0, CourseMapTrailStart, NULL },
    { 0x8392c5, 3, 0, CourseMapTrailUpdate, NULL },
    { 0x8392fe, 0, 0, CourseMapTrailStarTask, NULL },
    { 0x83932e, 3, 0, CourseMapTrailStarStill, NULL },
    { 0x839338, 3, 0, CourseMapTrailStarRising, RESUMES(0x937a) },
    { 0x8393a0, 3, 0, CourseMapTrailStarBlown, RESUMES(0x93da) },
    { 0x8393e0, 2, 0, CourseMapTrailReverse, NULL },
};
const unsigned kdc_course_map_actors_routine_count =
    sizeof(kdc_course_map_actors_routines) / sizeof(kdc_course_map_actors_routines[0]);
