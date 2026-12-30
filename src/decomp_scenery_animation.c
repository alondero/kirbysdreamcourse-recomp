/* Moving parts of the scenery behind a course, $84:CD2A-$84:D160.
 *
 * One task animates the background of a hole. It replaces tiles in video memory through the
 * upload queue, or colors in the palette, so it draws no sprites and moves nothing.
 *
 * docs/course-actors.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PALETTES_CHANGED = 0xa0,
    THREE_LOOPS_UPLOADS_A = 0x84cde7,
    THREE_LOOPS_UPLOADS_B = 0x84cdef, THREE_LOOPS_UPLOADS_C = 0x84cdf7,
    THREE_LOOPS_UPLOADS_D = 0x84cdfd, FOUR_PICTURES_UPLOADS = 0x84cebd,
    COLOR_CYCLE_TIMES = 0x84cf83, COLOR_CYCLE_TARGETS = 0x84cf93, COLOR_CYCLE_UPLOADS = 0x84cfa1,
    THREE_PICTURES_UPLOADS = 0x84cff1, SWEEP_TIMES = 0x84d0c9, SWEEP_UPLOADS = 0x84d0ce,
    SWEEP_UPLOADS_B = 0x84d12b, COLOR_CYCLE_ROWS = 0x98c420,

    /* Values. */
    BACKGROUND_COLORS = 1, COLORS_IN_ROW = 7, NIGHT_ROWS = 0xe0, SLEEP_LONG = 0x7fff,
    SWEEP_COLORS_DAY = 0xc630, SWEEP_COLORS_NIGHT = 0xc690,
    SWEEP_COLORS_IN_STEP = 6,               /* bytes */
    COLOR_SWEEP = 9,                        /* first of the three colors */
};

/* Work words: a time, in frames left, and a step for each animation. */
enum {
    /* Scenery 0. */
    LOOP_1_TIME = TASK_WORD_A, LOOP_1_STEP = TASK_WORD_B,
    LOOP_2_TIME = TASK_WORD_D, LOOP_2_STEP = TASK_WORD_C,
    LOOP_3_TIME = TASK_WORD_I, LOOP_3_STEP = TASK_WORD_H,
    /* Sceneries 2, 5 and 6. */
    PICTURE_STEP = TASK_WORD_B,
    /* Sceneries 1 and 4. */
    CYCLE_ROW = TASK_WORD_C, CYCLE_TILES_STEP = TASK_WORD_B, CYCLE_TILES_TIME = TASK_WORD_A,
    /* Scenery 7. The place in the ramp and the way it moves are byte offsets. */
    SWEEP_PLACE = TASK_WORD_B, SWEEP_DIRECTION = TASK_WORD_A, SWEEP_RAMP = TASK_CLONE_PARENT,
    SWEEP_TILES_STEP = TASK_WORD_C, SWEEP_TILES_TIME = TASK_WORD_D,
    SWEEP_TILES_B_STEP = TASK_WORD_H, SWEEP_TILES_B_TIME = TASK_WORD_I,
};

/* $84:CD2A: Task $7E: moving parts of the scenery behind the course. Outside the lessons the
 * scenery number COURSE & 7 picks one of six routines, which never end; in a lesson the task
 * only sleeps. */
static RecompReturn SceneryAnimationTask(CpuState *cpu) {
    LdaAbs(cpu, 0xcd2a, LESSON);
    if (!Beq(cpu, 0xcd2d)) {
        JmpAbs(cpu, 0xcd2f);
    } else {
        /* The scenery repeats every eight courses. */
        LdaAbs(cpu, 0xcd32, COURSE);
        AndImm(cpu, 0xcd35, 7);
        return JumpAway(cpu, AT(KdcFlowWeatherSelect));
    }
    LdyDp(cpu, 0xd14c, DP_TASK);
    SetAbsY(cpu, 0xd14e, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xd154, SceneryAnimationTask);
    return Rtl(cpu, 0xd160);
}

/* $84:CD52: Scenery 0. Three tile animations at different rates: four steps of two uploads
 * every 10 frames, three pictures every 12 frames and four pictures every 2 frames. */
static RecompReturn SceneryThreeLoops(CpuState *cpu) {
    enum { STEP_OFFSET = 0xd6 };
    GUEST_RESUMABLE {
    /* Times of the three animations, then their steps. */
    SetAbsY(cpu, 0xcd52, LOOP_1_TIME, 1);
    StaAbsY(cpu, 0xcd58, LOOP_2_TIME);
    StaAbsY(cpu, 0xcd5b, LOOP_3_TIME);
    IncA(cpu, 0xcd5e);
    StaAbsY(cpu, 0xcd5f, LOOP_1_STEP);
    StaAbsY(cpu, 0xcd62, LOOP_2_STEP);
    StaAbsY(cpu, 0xcd65, LOOP_3_STEP);
    Tyx(cpu, 0xcd68);
    for (;;) {
        SLEEP(0xcd69, 0);
        DecAbsX(cpu, 0xcd70, LOOP_1_TIME);
        if (!Bne(cpu, 0xcd73)) {
            /* Every 10 frames: two uploads of the first animation. */
            SetAbsX(cpu, 0xcd75, LOOP_1_TIME, 0xa);
            LdaAbsX(cpu, 0xcd7b, LOOP_1_STEP);
            IncA(cpu, 0xcd7e);
            AndImm(cpu, 0xcd7f, 3);
            StaAbsX(cpu, 0xcd82, LOOP_1_STEP);
            AslA(cpu, 0xcd85);
            Tax(cpu, 0xcd86);
            StxDp(cpu, 0xcd87, STEP_OFFSET);
            LdaLongX(cpu, 0xcd89, THREE_LOOPS_UPLOADS_A);
            GUEST_CALL(JslGuest(cpu, 0xcd8d, AT(KdcHleUploadListQueue)));
            LdxDp(cpu, 0xcd91, STEP_OFFSET);
            LdaLongX(cpu, 0xcd93, THREE_LOOPS_UPLOADS_B);
            GUEST_CALL(JslGuest(cpu, 0xcd97, AT(KdcHleUploadListQueue)));
            LdxDp(cpu, 0xcd9b, DP_TASK);
        }
        DecAbsX(cpu, 0xcd9d, LOOP_2_TIME);
        if (!Bne(cpu, 0xcda0)) {
            /* Every 12 frames: three pictures. */
            SetAbsX(cpu, 0xcda2, LOOP_2_TIME, 0xc);
            LdaAbsX(cpu, 0xcda8, LOOP_2_STEP);
            IncA(cpu, 0xcdab);
            CmpImm(cpu, 0xcdac, 3);
            if (!Bcc(cpu, 0xcdaf)) LdaImm(cpu, 0xcdb1, 0);
            StaAbsX(cpu, 0xcdb4, LOOP_2_STEP);
            LdaWordTable(cpu, 0xcdb7, THREE_LOOPS_UPLOADS_C);
            GUEST_CALL(JslGuest(cpu, 0xcdbd, AT(KdcHleUploadListQueue)));
            LdxDp(cpu, 0xcdc1, DP_TASK);
        }
        DecAbsX(cpu, 0xcdc3, LOOP_3_TIME);
        if (!Bne(cpu, 0xcdc6)) {
            /* Every 2 frames: four pictures. */
            SetAbsX(cpu, 0xcdc8, LOOP_3_TIME, 2);
            LdaAbsX(cpu, 0xcdce, LOOP_3_STEP);
            IncA(cpu, 0xcdd1);
            AndImm(cpu, 0xcdd2, 3);
            StaAbsX(cpu, 0xcdd5, LOOP_3_STEP);
            LdaWordTable(cpu, 0xcdd8, THREE_LOOPS_UPLOADS_D);
            GUEST_CALL(JslGuest(cpu, 0xcdde, AT(KdcHleUploadListQueue)));
            LdxDp(cpu, 0xcde2, DP_TASK);
            JmpAbs(cpu, 0xcde4);
        }
    }
    }
}

/* $84:CE83: Scenery 3: nothing moves. The task sleeps for ever. */
static RecompReturn SceneryStill(CpuState *cpu) {
    LdyDp(cpu, 0xce83, DP_TASK);
    SetAbsY(cpu, 0xce85, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xce8b, SceneryStill);
    return Rtl(cpu, 0xce97);
}

/* $84:CE98: Sceneries 2 and 6: the next of four pictures every 8 frames. */
static RecompReturn SceneryFourPictures(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xce98, PICTURE_STEP, 0);
    for (;;) {
        LdaAbsY(cpu, 0xce9e, PICTURE_STEP);
        IncA(cpu, 0xcea1);
        AndImm(cpu, 0xcea2, 3);
        StaAbsY(cpu, 0xcea5, PICTURE_STEP);
        LdaWordTable(cpu, 0xcea8, FOUR_PICTURES_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xceae, AT(KdcHleUploadListQueue)));
        LdyDp(cpu, 0xceb2, DP_TASK);
        SLEEP(0xceb4, 7);
        Bra(cpu, 0xcebb);
    }
    }
}

/* $84:CEE9: Sceneries 1 and 4. Seven background colors run through 16 rows of a palette;
 * each row has its own time, and at night the rows come from a second palette. Its update
 * animates tiles as well. */
static RecompReturn SceneryColorCycle(CpuState *cpu) {
    enum { COLOR = 0xba, ROW_COLOR_OFFSET = 0xbc };
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xcee9, CYCLE_TILES_STEP, 0xffff);
    IncA(cpu, 0xceef);
    StaAbsY(cpu, 0xcef0, CYCLE_ROW);
    IncA(cpu, 0xcef3);
    StaAbsY(cpu, 0xcef4, CYCLE_TILES_TIME);
    SetTaskUpdate(cpu, 0xcef7, AT(SceneryColorCycleTiles));
    for (;;) {
        /* A row has 14 bytes; the night rows follow the day rows. */
        LdaAbsY(cpu, 0xcf03, CYCLE_ROW);
        Xba(cpu, 0xcf06);
        OraImm(cpu, 0xcf07, 0xe);
        StaLong(cpu, 0xcf0a, WRMPYA);
        LdaImm(cpu, 0xcf0e, 0);
        LdxAbs(cpu, 0xcf11, LAST_SKY);
        if (!Beq(cpu, 0xcf14)) LdaImm(cpu, 0xcf16, NIGHT_ROWS);
        AddLong(cpu, 0xcf19, RDMPYL);
        StaDp(cpu, 0xcf1e, ROW_COLOR_OFFSET);
        StzDp(cpu, 0xcf20, COLOR);
        LdaDp(cpu, 0xcf22, COLOR);
        do {
            /* Its seven colors go to places that are not adjacent. */
            LdaWordTable(cpu, 0xcf24, COLOR_CYCLE_TARGETS);
            Tay(cpu, 0xcf2a);
            LdxDp(cpu, 0xcf2b, ROW_COLOR_OFFSET);
            LdaLongX(cpu, 0xcf2d, COLOR_CYCLE_ROWS);
            StaAbsY(cpu, 0xcf31, PALETTE_COLORS);
            IncDp(cpu, 0xcf34, ROW_COLOR_OFFSET);
            IncDp(cpu, 0xcf36, ROW_COLOR_OFFSET);
            IncDp(cpu, 0xcf38, COLOR);
            LdaDp(cpu, 0xcf3a, COLOR);
            CmpImm(cpu, 0xcf3c, COLORS_IN_ROW);
        } while (Bne(cpu, 0xcf3f));
        LdaImm(cpu, 0xcf41, BACKGROUND_COLORS);
        TsbAbs(cpu, 0xcf44, PALETTES_CHANGED);
        /* The next row, after the time of this one. */
        LdyDp(cpu, 0xcf47, DP_TASK);
        LdaAbsY(cpu, 0xcf49, CYCLE_ROW);
        Tax(cpu, 0xcf4c);
        IncA(cpu, 0xcf4d);
        AndImm(cpu, 0xcf4e, 0xf);
        StaAbsY(cpu, 0xcf51, CYCLE_ROW);
        LdaLongX(cpu, 0xcf54, COLOR_CYCLE_TIMES);
        AndImm(cpu, 0xcf58, 0xff);
        DecA(cpu, 0xcf5b);
        JSL_AWAY(0xcf5c, AT(TaskSleep));
        Bra(cpu, 0xcf60);
    }
    }
}

/* $84:CF62: Update of SceneryColorCycle: the next of four pictures every 10 frames. */
static RecompReturn SceneryColorCycleTiles(CpuState *cpu) {
    DecTask(cpu, 0xcf62, CYCLE_TILES_TIME);
    if (!Bne(cpu, 0xcf66)) {
        SetAbsY(cpu, 0xcf68, CYCLE_TILES_TIME, 0xa);
        LdaAbsY(cpu, 0xcf6e, CYCLE_TILES_STEP);
        IncA(cpu, 0xcf71);
        AndImm(cpu, 0xcf72, 3);
        StaAbsY(cpu, 0xcf75, CYCLE_TILES_STEP);
        LdaWordTable(cpu, 0xcf78, COLOR_CYCLE_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xcf7e, AT(KdcHleUploadListQueue)));
    }
    return Rtl(cpu, 0xcf82);
}

/* $84:CFCD: Scenery 5: the next of three pictures every 21 frames. */
static RecompReturn SceneryThreePictures(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        LdaImm(cpu, 0xcfcd, 0);
        do {
            StaAbsY(cpu, 0xcfd0, PICTURE_STEP);
            LdaWordTable(cpu, 0xcfd3, THREE_PICTURES_UPLOADS);
            GUEST_CALL(JslGuest(cpu, 0xcfd9, AT(KdcHleUploadListQueue)));
            LdyDp(cpu, 0xcfdd, DP_TASK);
            SLEEP(0xcfdf, 20);
            LdaAbsY(cpu, 0xcfe6, PICTURE_STEP);
            IncA(cpu, 0xcfe9);
            CmpImm(cpu, 0xcfea, 3);
        } while (Bcc(cpu, 0xcfed));
        Bra(cpu, 0xcfef);
    }
    }
}

/* $84:D012: Scenery 7. Three background colors move through a color ramp and back, a step
 * every 6 frames; at night the ramp is another one. The update and draw callbacks animate
 * two groups of tiles. */
static RecompReturn SceneryPaletteSweep(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Steps, times, and 6 bytes for each step of the ramp. */
    SetAbsY(cpu, 0xd012, SWEEP_TILES_STEP, 0xffff);
    StaAbsY(cpu, 0xd018, SWEEP_TILES_B_STEP);
    IncA(cpu, 0xd01b);
    StaAbsY(cpu, 0xd01c, SWEEP_PLACE);
    IncA(cpu, 0xd01f);
    StaAbsY(cpu, 0xd020, SWEEP_TILES_TIME);
    StaAbsY(cpu, 0xd023, SWEEP_TILES_B_TIME);
    SetAbsY(cpu, 0xd026, SWEEP_DIRECTION, SWEEP_COLORS_IN_STEP);
    SetTaskUpdate(cpu, 0xd02c, AT(SceneryPaletteSweepTiles));
    SetTaskDraw(cpu, 0xd038, AT(SceneryPaletteSweepTilesB));
    for (;;) {
        /* 16 steps in one direction. */
        SetAbsY(cpu, 0xd044, TASK_LOOPS, 0x10);
        for (;;) {
            SLEEP(0xd04a, 5);
            /* Copy three colors from the place in the ramp. */
            LdaImm(cpu, 0xd051, SWEEP_COLORS_DAY);
            LdxAbs(cpu, 0xd054, LAST_SKY);
            if (!Beq(cpu, 0xd057)) LdaImm(cpu, 0xd059, SWEEP_COLORS_NIGHT);
            StaAbsY(cpu, 0xd05c, SWEEP_RAMP);
            Tyx(cpu, 0xd05f);
            LdaAbsY(cpu, 0xd060, SWEEP_PLACE);
            AddAbsX(cpu, 0xd063, SWEEP_RAMP);
            Tax(cpu, 0xd067);
            LdaImm(cpu, 0xd068, SWEEP_COLORS_IN_STEP);
            LdyImm(cpu, 0xd06b, COLOR_SWEEP);
            GUEST_CALL(JslGuest(cpu, 0xd06e, AT(KdcHlePaletteCopy)));
            LdyDp(cpu, 0xd072, DP_TASK);
            LdaAbsY(cpu, 0xd074, SWEEP_PLACE);
            AddAbsY(cpu, 0xd077, SWEEP_DIRECTION);
            StaAbsY(cpu, 0xd07b, SWEEP_PLACE);
            DecTask(cpu, 0xd07e, TASK_LOOPS);
            if (Beq(cpu, 0xd082)) break;
            JmpAbs(cpu, 0xd084);
        }
        /* Turn round. */
        LdaAbsY(cpu, 0xd087, SWEEP_DIRECTION);
        EorImm(cpu, 0xd08a, 0xffff);
        IncA(cpu, 0xd08d);
        StaAbsY(cpu, 0xd08e, SWEEP_DIRECTION);
        LdaAbsY(cpu, 0xd091, SWEEP_PLACE);
        AddAbsY(cpu, 0xd094, SWEEP_DIRECTION);
        StaAbsY(cpu, 0xd098, SWEEP_PLACE);
        Bra(cpu, 0xd09b);
    }
    }
}

/* $84:D09D: Update of SceneryPaletteSweep: a loop of five pictures, each with a time of its
 * own. */
static RecompReturn SceneryPaletteSweepTiles(CpuState *cpu) {
    DecTask(cpu, 0xd09d, SWEEP_TILES_TIME);
    if (!Bne(cpu, 0xd0a1)) {
        LdaAbsY(cpu, 0xd0a3, SWEEP_TILES_STEP);
        IncA(cpu, 0xd0a6);
        CmpImm(cpu, 0xd0a7, 5);
        if (!Bcc(cpu, 0xd0aa)) LdaImm(cpu, 0xd0ac, 0);
        StaAbsY(cpu, 0xd0af, SWEEP_TILES_STEP);
        Tax(cpu, 0xd0b2);
        LdaLongX(cpu, 0xd0b3, SWEEP_TIMES);
        AndImm(cpu, 0xd0b7, 0xff);
        StaAbsY(cpu, 0xd0ba, SWEEP_TILES_TIME);
        Txa(cpu, 0xd0bd);
        LdaWordTable(cpu, 0xd0be, SWEEP_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xd0c4, AT(KdcHleUploadListQueue)));
    }
    return Rtl(cpu, 0xd0c8);
}

/* $84:D105: Draw callback of SceneryPaletteSweep, used as a second update: a loop of three
 * pictures, 15 frames each. */
static RecompReturn SceneryPaletteSweepTilesB(CpuState *cpu) {
    DecTask(cpu, 0xd105, SWEEP_TILES_B_TIME);
    if (!Bne(cpu, 0xd109)) {
        SetAbsY(cpu, 0xd10b, SWEEP_TILES_B_TIME, 0xf);
        LdaAbsY(cpu, 0xd111, SWEEP_TILES_B_STEP);
        IncA(cpu, 0xd114);
        CmpImm(cpu, 0xd115, 3);
        if (!Bcc(cpu, 0xd118)) LdaImm(cpu, 0xd11a, 0);
        StaAbsY(cpu, 0xd11d, SWEEP_TILES_B_STEP);
        LdaWordTable(cpu, 0xd120, SWEEP_UPLOADS_B);
        GUEST_CALL(JslGuest(cpu, 0xd126, AT(KdcHleUploadListQueue)));
    }
    return Rtl(cpu, 0xd12a);
}

const KdcRoutine kdc_scenery_animation_routines[] = {
    { 0x84cd2a, 3, 0, SceneryAnimationTask, NULL },
    { 0x84cd52, 0, 0, SceneryThreeLoops, RESUMES(0xcd70) },
    { 0x84ce83, 3, 0, SceneryStill, NULL },
    { 0x84ce98, 0, 0, SceneryFourPictures, RESUMES(0xcebb) },
    { 0x84cee9, 0, 0, SceneryColorCycle, RESUMES(0xcf60) },
    { 0x84cf62, 3, 0, SceneryColorCycleTiles, NULL },
    { 0x84cfcd, 0, 0, SceneryThreePictures, RESUMES(0xcfe6) },
    { 0x84d012, 0, 0, SceneryPaletteSweep, RESUMES(0xd051) },
    { 0x84d09d, 3, 0, SceneryPaletteSweepTiles, NULL },
    { 0x84d105, 3, 0, SceneryPaletteSweepTilesB, NULL },
};
const unsigned kdc_scenery_animation_routine_count =
    sizeof(kdc_scenery_animation_routines) / sizeof(kdc_scenery_animation_routines[0]);
