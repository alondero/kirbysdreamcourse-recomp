/* A lost life and bubbles under water, $85:E08E-$85:EA2E.
 *
 * When a player loses a life his Kirby turns over twice, up and then down out of sight,
 * while eight stars fly off in all directions (task $BE). The code that lost the life waits
 * for LIFE_SCENE_DONE.
 *
 * A Kirby under water lets off air bubbles: task $43 follows a ball as long as it is in
 * water that is not frozen and makes one bubble at a time. Tasks $44 and $45 are single
 * bubbles, of a clash under water and of other splashes. All use the same small body, which
 * returns to TASK_RETURN_PC when the bubble has burst.
 *
 * docs/last-breath-and-bubbles.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    LAST_BREATH_ROUTINES = 0xe0a5,          /* by the clone number */
    LAST_BREATH_MOTIONS = 0x85e26b, BUBBLE_MOUTH_X = 0x85e845,
    BUBBLE_FACINGS = 0x85e855, BUBBLE_MOUTH_BUCKETS = 0x85e865, BUBBLE_PAUSE_KINDS = 0x85e875,
    BUBBLE_PAUSES = 0x85e87d, BUBBLE_SHIFT_X = 0x85ea2f, BUBBLE_SHIFT_Y = 0x85ea31,

    /* Values. */
    LAYOUTS_BUBBLE = 0x952b, LAYOUTS_LAST_BREATH = 0xb327, LAYOUTS_LAST_BREATH_STAR = 0xb32f,
    UPLOAD_KIRBY_TURN_A = 0xe1f8, UPLOAD_KIRBY_TURN_B = 0xe201, UPLOAD_KIRBY_TURN_C = 0xe20a,
    UPLOAD_LAST_BREATH_STARS = 0xe213, PICTURE_NONE = 0xffff,

    /* Direct page. */
    DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,

    /* Work words. */
    LAST_BREATH_MOTION = TASK_WORD_B,       /* entry in LAST_BREATH_MOTIONS */
    BUBBLES_PLAYER = TASK_WORD_B, BUBBLES_FIRST_DELAY = TASK_WORD_A,
    BUBBLES_PAUSE_HALF = TASK_WORD_C,       /* which half of the pauses is next */
    BUBBLES_LEFT_WATER = TASK_WORD_D,
    BUBBLE_DELAY = TASK_WORD_B,             /* of the two single bubbles */
};

static RecompReturn LastBreathMotionSet(CpuState *cpu);
static RecompReturn BubbleRise(CpuState *cpu);

/* $85:E08E: Task $BE, placed on the course; LAST_BREATH_MOTION is set. Jumps by
 * the clone number: 0 is Kirby himself, 1-8 are the stars. */
static RecompReturn LastBreathTask(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xe08e, TaskMotionClear));
    SetAbsY(cpu, 0xe092, TASK_SPRITE_BUCKET, 1);
    LdaAbsY(cpu, 0xe098, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0xe09b, 9);
    while (Bcs(cpu, 0xe09e)) {}
    AslA(cpu, 0xe0a0);
    Tax(cpu, 0xe0a1);
    return JmpTableAway(cpu, 0xe0a2, LAST_BREATH_ROUTINES);
}

/* $85:E0B7: Clone 0: send off the eight stars, turn over twice, first with the motion of
 * entry LAST_BREATH_MOTION and then with the one two entries on, stay hidden for 120
 * frames, and set LIFE_SCENE_DONE. */
static RecompReturn LastBreathKirby(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The eight stars start from the same place. */
    TASK_CLONE(0xe0b7, 1);
    TASK_CLONE(0xe0bb, 2);
    TASK_CLONE(0xe0bf, 3);
    TASK_CLONE(0xe0c3, 4);
    TASK_CLONE(0xe0c7, 5);
    TASK_CLONE(0xe0cb, 6);
    TASK_CLONE(0xe0cf, 7);
    TASK_CLONE(0xe0d3, 8);
    SetTaskDraw(cpu, 0xe0d7, AT(TaskMotionDrawWorld));
    /* Shoot up; the pictures come from three uploads and their mirrored layouts. */
    LdyDp(cpu, 0xe0e3, DP_TASK);
    GUEST_CALL(JsrBody(cpu, 0xe0e5, LastBreathMotionSet));
    SetAbsY(cpu, 0xe0e8, TASK_LAYOUTS, LAYOUTS_LAST_BREATH);
    GUEST_CALL(QueueUpload(cpu, 0xe0ee, UPLOAD_LAST_BREATH_STARS));
    LdyDp(cpu, 0xe0f5, DP_TASK);
    GUEST_CALL(QueueUpload(cpu, 0xe0f7, UPLOAD_KIRBY_TURN_A));
    LdyDp(cpu, 0xe0fe, DP_TASK);
    /* Once round, four frames a picture. */
    SHOW_FRAME(0xe100, 0, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe105, UPLOAD_KIRBY_TURN_B));
    SLEEP(0xe10c, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe113, UPLOAD_KIRBY_TURN_C));
    SLEEP(0xe11a, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe121, UPLOAD_KIRBY_TURN_B));
    LdyDp(cpu, 0xe128, DP_TASK);
    SHOW_FRAME(0xe12a, 1, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe12f, UPLOAD_KIRBY_TURN_A));
    SLEEP(0xe136, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe13d, UPLOAD_KIRBY_TURN_B));
    LdyDp(cpu, 0xe144, DP_TASK);
    SHOW_FRAME(0xe146, 3, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe14b, UPLOAD_KIRBY_TURN_C));
    LdyDp(cpu, 0xe152, DP_TASK);
    SHOW_FRAME(0xe154, 2, 3);
    GUEST_CALL(QueueUpload(cpu, 0xe159, UPLOAD_KIRBY_TURN_B));
    SLEEP(0xe160, 3);
    /* Now the way down, a frame slower. */
    LdaAbsY(cpu, 0xe167, LAST_BREATH_MOTION);
    IncA(cpu, 0xe16a);
    IncA(cpu, 0xe16b);
    StaAbsY(cpu, 0xe16c, LAST_BREATH_MOTION);
    GUEST_CALL(JsrBody(cpu, 0xe16f, LastBreathMotionSet));
    GUEST_CALL(QueueUpload(cpu, 0xe172, UPLOAD_KIRBY_TURN_A));
    LdyDp(cpu, 0xe179, DP_TASK);
    SHOW_FRAME(0xe17b, 0, 4);
    GUEST_CALL(QueueUpload(cpu, 0xe180, UPLOAD_KIRBY_TURN_B));
    SLEEP(0xe187, 4);
    GUEST_CALL(QueueUpload(cpu, 0xe18e, UPLOAD_KIRBY_TURN_C));
    SLEEP(0xe195, 4);
    GUEST_CALL(QueueUpload(cpu, 0xe19c, UPLOAD_KIRBY_TURN_B));
    LdyDp(cpu, 0xe1a3, DP_TASK);
    SHOW_FRAME(0xe1a5, 1, 4);
    GUEST_CALL(QueueUpload(cpu, 0xe1aa, UPLOAD_KIRBY_TURN_A));
    SLEEP(0xe1b1, 4);
    GUEST_CALL(QueueUpload(cpu, 0xe1b8, UPLOAD_KIRBY_TURN_B));
    LdyDp(cpu, 0xe1bf, DP_TASK);
    SHOW_FRAME(0xe1c1, 3, 4);
    GUEST_CALL(QueueUpload(cpu, 0xe1c6, UPLOAD_KIRBY_TURN_C));
    LdyDp(cpu, 0xe1cd, DP_TASK);
    SHOW_FRAME(0xe1cf, 2, 4);
    GUEST_CALL(QueueUpload(cpu, 0xe1d4, UPLOAD_KIRBY_TURN_B));
    SLEEP(0xe1db, 4);
    /* Out of sight; wait two seconds. */
    SetAbsY(cpu, 0xe1e2, TASK_ANIMATION, PICTURE_NONE);
    SLEEP(0xe1e8, 119);
    /* Whoever waits for the lost life goes on. */
    IncAbs(cpu, 0xe1ef, LIFE_SCENE_DONE);
    LdyDp(cpu, 0xe1f2, DP_TASK);
    return JmlBody(cpu, 0xe1f4, KdcHleTaskFree);
    }
}

/* $85:E224: Y = task. Fill its motion words from entry LAST_BREATH_MOTION of the table of
 * motions, 16 bytes each: heading, turn, speed, acceleration, pull heading, pull, drift X
 * and drift Y. The pull starts at speed 0. */
static RecompReturn LastBreathMotionSet(CpuState *cpu) {
    LdaAbsY(cpu, 0xe224, LAST_BREATH_MOTION);
    AslA(cpu, 0xe227);
    AslA(cpu, 0xe228);
    AslA(cpu, 0xe229);
    LdaWordTable(cpu, 0xe22a, LAST_BREATH_MOTIONS);
    /* Five words to the first five motion words, which lie 128 bytes apart. */
    for (unsigned i = 0; i < 5; ++i) {
        StaAbsY(cpu, (uint16_t)(0xe230 + 7 * i), (uint16_t)(TASK_HEADING + 128 * i));
        LdaLongX(cpu, (uint16_t)(0xe233 + 7 * i), (uint32_t)(LAST_BREATH_MOTIONS + 2 + 2 * i));
    }
    StaAbsY(cpu, 0xe253, TASK_PULL);
    /* The pull starts from rest. */
    SetAbsY(cpu, 0xe256, TASK_PULL_SPEED, 0);
    LdaLongX(cpu, 0xe25c, LAST_BREATH_MOTIONS + 12);
    StaAbsY(cpu, 0xe260, TASK_DRIFT_X);
    LdaLongX(cpu, 0xe263, LAST_BREATH_MOTIONS + 14);
    StaAbsY(cpu, 0xe267, TASK_DRIFT_Y);
    return Rts(cpu, 0xe26a);
}

/* $85:E2AB: Clone 1: a turning star that shoots down, brakes, and drifts on slowly for about
 * two seconds. */
static RecompReturn LastBreathStarDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xe2ab, AT(TaskMotionDrawWorld));
    /* Off at full speed, braked by the pull. */
    TASK_DRIFT(0xe2b7, 0, 0x900);
    TASK_PULLED(0xe2be, 0x40, 0xc0);
    SetAbsY(cpu, 0xe2c4, TASK_LAYOUTS, LAYOUTS_LAST_BREATH_STAR);
    SetAbsY(cpu, 0xe2ca, TASK_SPRITE_BUCKET, 1);
    SHOW_FRAME(0xe2d0, 0, 5);
    IncTask(cpu, 0xe2d5, TASK_ANIMATION);
    SLEEP(0xe2d9, 5);
    /* Drift on slowly. */
    TASK_DRIFT(0xe2e0, 0, 0x100);
    TASK_PULLED(0xe2e7, 0, 0);
    IncTask(cpu, 0xe2ed, TASK_ANIMATION);
    SLEEP(0xe2f1, 5);
    IncTask(cpu, 0xe2f8, TASK_ANIMATION);
    SLEEP(0xe2fc, 5);
    for (;;) {
        /* Turn round a few times more, then vanish. */
        SHOW_FRAME(0xe303, 0, 5);
        IncTask(cpu, 0xe308, TASK_ANIMATION);
        SLEEP(0xe30c, 5);
        IncTask(cpu, 0xe313, TASK_ANIMATION);
        SLEEP(0xe317, 5);
        IncTask(cpu, 0xe31e, TASK_ANIMATION);
        SLEEP(0xe322, 5);
        LdaAbsY(cpu, 0xe329, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe32c)) SetAbsY(cpu, 0xe32e, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xe334, TASK_LOOPS_A);
        if (Beq(cpu, 0xe338)) break;
        JmpAbs(cpu, 0xe33a);
    }
    LdyDp(cpu, 0xe33d, DP_TASK);
    return JmlBody(cpu, 0xe33f, KdcHleTaskFree);
    }
}

/* $85:E343: Clone 2: the same down and to the right. */
static RecompReturn LastBreathStarDownRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xe343, AT(TaskMotionDrawWorld));
    /* Off at full speed, braked by the pull. */
    TASK_DRIFT(0xe34f, 0x600, 0x600);
    TASK_PULLED(0xe356, 0x60, 0xc0);
    SetAbsY(cpu, 0xe35c, TASK_LAYOUTS, LAYOUTS_LAST_BREATH_STAR);
    SetAbsY(cpu, 0xe362, TASK_SPRITE_BUCKET, 1);
    SHOW_FRAME(0xe368, 0, 5);
    /* Drift on slowly. */
    TASK_DRIFT(0xe36d, 0xd0, 0xd0);
    TASK_PULLED(0xe374, 0, 0);
    IncTask(cpu, 0xe37a, TASK_ANIMATION);
    SLEEP(0xe37e, 5);
    IncTask(cpu, 0xe385, TASK_ANIMATION);
    SLEEP(0xe389, 5);
    IncTask(cpu, 0xe390, TASK_ANIMATION);
    SLEEP(0xe394, 5);
    for (;;) {
        /* Turn round a few times more, then vanish. */
        SHOW_FRAME(0xe39b, 0, 5);
        IncTask(cpu, 0xe3a0, TASK_ANIMATION);
        SLEEP(0xe3a4, 5);
        IncTask(cpu, 0xe3ab, TASK_ANIMATION);
        SLEEP(0xe3af, 5);
        IncTask(cpu, 0xe3b6, TASK_ANIMATION);
        SLEEP(0xe3ba, 5);
        LdaAbsY(cpu, 0xe3c1, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe3c4)) SetAbsY(cpu, 0xe3c6, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xe3cc, TASK_LOOPS_A);
        if (Beq(cpu, 0xe3d0)) break;
        JmpAbs(cpu, 0xe3d2);
    }
    LdyDp(cpu, 0xe3d5, DP_TASK);
    return JmlBody(cpu, 0xe3d7, KdcHleTaskFree);
    }
}

/* $85:E3DB: Clone 3: the same to the right. */
static RecompReturn LastBreathStarRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xe3db, AT(TaskMotionDrawWorld));
    /* Off at full speed, braked by the pull. */
    TASK_DRIFT(0xe3e7, 0x7c0, 0);
    TASK_PULLED(0xe3ee, 0x80, 0xc0);
    SetAbsY(cpu, 0xe3f4, TASK_LAYOUTS, LAYOUTS_LAST_BREATH_STAR);
    SetAbsY(cpu, 0xe3fa, TASK_SPRITE_BUCKET, 1);
    SHOW_FRAME(0xe400, 0, 5);
    IncTask(cpu, 0xe405, TASK_ANIMATION);
    SLEEP(0xe409, 5);
    /* Drift on slowly. */
    TASK_DRIFT(0xe410, 0xf0, 0);
    TASK_PULLED(0xe417, 0, 0);
    IncTask(cpu, 0xe41d, TASK_ANIMATION);
    SLEEP(0xe421, 5);
    IncTask(cpu, 0xe428, TASK_ANIMATION);
    SLEEP(0xe42c, 5);
    for (;;) {
        /* Turn round a few times more, then vanish. */
        SHOW_FRAME(0xe433, 0, 5);
        IncTask(cpu, 0xe438, TASK_ANIMATION);
        SLEEP(0xe43c, 5);
        IncTask(cpu, 0xe443, TASK_ANIMATION);
        SLEEP(0xe447, 5);
        IncTask(cpu, 0xe44e, TASK_ANIMATION);
        SLEEP(0xe452, 5);
        LdaAbsY(cpu, 0xe459, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe45c)) SetAbsY(cpu, 0xe45e, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xe464, TASK_LOOPS_A);
        if (Beq(cpu, 0xe468)) break;
        JmpAbs(cpu, 0xe46a);
    }
    LdyDp(cpu, 0xe46d, DP_TASK);
    return JmlBody(cpu, 0xe46f, KdcHleTaskFree);
    }
}

/* $85:E473: Clone 4: the same up and to the right. */
static RecompReturn LastBreathStarUpRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xe473, AT(TaskMotionDrawWorld));
    /* Off at full speed, braked by the pull. */
    TASK_DRIFT(0xe47f, 0x600, -0x600);
    TASK_PULLED(0xe486, 0xa0, 0xc0);
    SetAbsY(cpu, 0xe48c, TASK_LAYOUTS, LAYOUTS_LAST_BREATH_STAR);
    SetAbsY(cpu, 0xe492, TASK_SPRITE_BUCKET, 1);
    SHOW_FRAME(0xe498, 0, 5);
    /* Drift on slowly. */
    TASK_DRIFT(0xe49d, 0xd0, -0xd0);
    TASK_PULLED(0xe4a4, 0, 0);
    IncTask(cpu, 0xe4aa, TASK_ANIMATION);
    SLEEP(0xe4ae, 5);
    IncTask(cpu, 0xe4b5, TASK_ANIMATION);
    SLEEP(0xe4b9, 5);
    IncTask(cpu, 0xe4c0, TASK_ANIMATION);
    SLEEP(0xe4c4, 5);
    for (;;) {
        /* Turn round a few times more, then vanish. */
        SHOW_FRAME(0xe4cb, 0, 5);
        IncTask(cpu, 0xe4d0, TASK_ANIMATION);
        SLEEP(0xe4d4, 5);
        IncTask(cpu, 0xe4db, TASK_ANIMATION);
        SLEEP(0xe4df, 5);
        IncTask(cpu, 0xe4e6, TASK_ANIMATION);
        SLEEP(0xe4ea, 5);
        LdaAbsY(cpu, 0xe4f1, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe4f4)) SetAbsY(cpu, 0xe4f6, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xe4fc, TASK_LOOPS_A);
        if (Beq(cpu, 0xe500)) break;
        JmpAbs(cpu, 0xe502);
    }
    LdyDp(cpu, 0xe505, DP_TASK);
    return JmlBody(cpu, 0xe507, KdcHleTaskFree);
    }
}

/* $85:E50B: Clone 5: the same upward. */
static RecompReturn LastBreathStarUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xe50b, AT(TaskMotionDrawWorld));
    /* Off at full speed, braked by the pull. */
    TASK_DRIFT(0xe517, 0, -0x900);
    TASK_PULLED(0xe51e, 0xc0, 0xc0);
    SetAbsY(cpu, 0xe524, TASK_LAYOUTS, LAYOUTS_LAST_BREATH_STAR);
    SetAbsY(cpu, 0xe52a, TASK_SPRITE_BUCKET, 1);
    SHOW_FRAME(0xe530, 0, 5);
    IncTask(cpu, 0xe535, TASK_ANIMATION);
    SLEEP(0xe539, 5);
    /* Drift on slowly. */
    TASK_DRIFT(0xe540, 0, -0x100);
    TASK_PULLED(0xe547, 0, 0);
    IncTask(cpu, 0xe54d, TASK_ANIMATION);
    SLEEP(0xe551, 5);
    IncTask(cpu, 0xe558, TASK_ANIMATION);
    SLEEP(0xe55c, 5);
    for (;;) {
        /* Turn round a few times more, then vanish. */
        SHOW_FRAME(0xe563, 0, 5);
        IncTask(cpu, 0xe568, TASK_ANIMATION);
        SLEEP(0xe56c, 5);
        IncTask(cpu, 0xe573, TASK_ANIMATION);
        SLEEP(0xe577, 5);
        IncTask(cpu, 0xe57e, TASK_ANIMATION);
        SLEEP(0xe582, 5);
        LdaAbsY(cpu, 0xe589, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe58c)) SetAbsY(cpu, 0xe58e, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xe594, TASK_LOOPS_A);
        if (Beq(cpu, 0xe598)) break;
        JmpAbs(cpu, 0xe59a);
    }
    LdyDp(cpu, 0xe59d, DP_TASK);
    return JmlBody(cpu, 0xe59f, KdcHleTaskFree);
    }
}

/* $85:E5A3: Clone 6: the same up and to the left. */
static RecompReturn LastBreathStarUpLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xe5a3, AT(TaskMotionDrawWorld));
    /* Off at full speed, braked by the pull. */
    TASK_DRIFT(0xe5af, -0x600, -0x600);
    TASK_PULLED(0xe5b6, 0xe0, 0xc0);
    SetAbsY(cpu, 0xe5bc, TASK_LAYOUTS, LAYOUTS_LAST_BREATH_STAR);
    SetAbsY(cpu, 0xe5c2, TASK_SPRITE_BUCKET, 1);
    SHOW_FRAME(0xe5c8, 0, 5);
    /* Drift on slowly. */
    TASK_DRIFT(0xe5cd, -0xd0, -0xd0);
    TASK_PULLED(0xe5d4, 0, 0);
    IncTask(cpu, 0xe5da, TASK_ANIMATION);
    SLEEP(0xe5de, 5);
    IncTask(cpu, 0xe5e5, TASK_ANIMATION);
    SLEEP(0xe5e9, 5);
    IncTask(cpu, 0xe5f0, TASK_ANIMATION);
    SLEEP(0xe5f4, 5);
    for (;;) {
        /* Turn round a few times more, then vanish. */
        SHOW_FRAME(0xe5fb, 0, 5);
        IncTask(cpu, 0xe600, TASK_ANIMATION);
        SLEEP(0xe604, 5);
        IncTask(cpu, 0xe60b, TASK_ANIMATION);
        SLEEP(0xe60f, 5);
        IncTask(cpu, 0xe616, TASK_ANIMATION);
        SLEEP(0xe61a, 5);
        LdaAbsY(cpu, 0xe621, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe624)) SetAbsY(cpu, 0xe626, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xe62c, TASK_LOOPS_A);
        if (Beq(cpu, 0xe630)) break;
        JmpAbs(cpu, 0xe632);
    }
    LdyDp(cpu, 0xe635, DP_TASK);
    return JmlBody(cpu, 0xe637, KdcHleTaskFree);
    }
}

/* $85:E63B: Clone 7: the same to the left. */
static RecompReturn LastBreathStarLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xe63b, AT(TaskMotionDrawWorld));
    /* Off at full speed, braked by the pull. */
    TASK_DRIFT(0xe647, -0x7c0, 0);
    TASK_PULLED(0xe64e, 0, 0xc0);
    SetAbsY(cpu, 0xe654, TASK_LAYOUTS, LAYOUTS_LAST_BREATH_STAR);
    SetAbsY(cpu, 0xe65a, TASK_SPRITE_BUCKET, 1);
    SHOW_FRAME(0xe660, 0, 5);
    IncTask(cpu, 0xe665, TASK_ANIMATION);
    SLEEP(0xe669, 5);
    /* Drift on slowly. */
    TASK_DRIFT(0xe670, -0xf0, 0);
    TASK_PULLED(0xe677, 0, 0);
    IncTask(cpu, 0xe67d, TASK_ANIMATION);
    SLEEP(0xe681, 5);
    IncTask(cpu, 0xe688, TASK_ANIMATION);
    SLEEP(0xe68c, 5);
    for (;;) {
        /* Turn round a few times more, then vanish. */
        SHOW_FRAME(0xe693, 0, 5);
        IncTask(cpu, 0xe698, TASK_ANIMATION);
        SLEEP(0xe69c, 5);
        IncTask(cpu, 0xe6a3, TASK_ANIMATION);
        SLEEP(0xe6a7, 5);
        IncTask(cpu, 0xe6ae, TASK_ANIMATION);
        SLEEP(0xe6b2, 5);
        LdaAbsY(cpu, 0xe6b9, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe6bc)) SetAbsY(cpu, 0xe6be, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xe6c4, TASK_LOOPS_A);
        if (Beq(cpu, 0xe6c8)) break;
        JmpAbs(cpu, 0xe6ca);
    }
    LdyDp(cpu, 0xe6cd, DP_TASK);
    return JmlBody(cpu, 0xe6cf, KdcHleTaskFree);
    }
}

/* $85:E6D3: Clone 8: the same down and to the left. */
static RecompReturn LastBreathStarDownLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xe6d3, AT(TaskMotionDrawWorld));
    /* Off at full speed, braked by the pull. */
    TASK_DRIFT(0xe6df, -0x600, 0x600);
    TASK_PULLED(0xe6e6, 0x20, 0xc0);
    SetAbsY(cpu, 0xe6ec, TASK_LAYOUTS, LAYOUTS_LAST_BREATH_STAR);
    SetAbsY(cpu, 0xe6f2, TASK_SPRITE_BUCKET, 1);
    SHOW_FRAME(0xe6f8, 0, 5);
    /* Drift on slowly. */
    TASK_DRIFT(0xe6fd, -0xd0, 0xd0);
    TASK_PULLED(0xe704, 0, 0);
    IncTask(cpu, 0xe70a, TASK_ANIMATION);
    SLEEP(0xe70e, 5);
    IncTask(cpu, 0xe715, TASK_ANIMATION);
    SLEEP(0xe719, 5);
    IncTask(cpu, 0xe720, TASK_ANIMATION);
    SLEEP(0xe724, 5);
    for (;;) {
        /* Turn round a few times more, then vanish. */
        SHOW_FRAME(0xe72b, 0, 5);
        IncTask(cpu, 0xe730, TASK_ANIMATION);
        SLEEP(0xe734, 5);
        IncTask(cpu, 0xe73b, TASK_ANIMATION);
        SLEEP(0xe73f, 5);
        IncTask(cpu, 0xe746, TASK_ANIMATION);
        SLEEP(0xe74a, 5);
        LdaAbsY(cpu, 0xe751, TASK_LOOPS_A);
        if (!Bne(cpu, 0xe754)) SetAbsY(cpu, 0xe756, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xe75c, TASK_LOOPS_A);
        if (Beq(cpu, 0xe760)) break;
        JmpAbs(cpu, 0xe762);
    }
    LdyDp(cpu, 0xe765, DP_TASK);
    return JmlBody(cpu, 0xe767, KdcHleTaskFree);
    }
}

/* $85:E76B: Task $43, of the player in BUBBLES_PLAYER. While the player is in water: a
 * bubble, a random pause, and the next, but none over frozen water, without energy or in
 * the air. The end of the routine is a piece of its own: A = sprite bucket, X and Y =
 * offset; it puts the task there with a small random shift and lets the bubble rise. */
static RecompReturn BallBubblesTask(CpuState *cpu) {
    enum {
        BUBBLE_DONE = 0xe7ef,               /* where the bubble returns to */
        BALLS_BUCKET = 0xb0, SHIFT_Y = 0xb6, BUBBLE_BUCKET = 0x00, OFFSET_X = 0x02, OFFSET_Y = 0x04,
    };
    GUEST_RESUMABLE {
    /* Wait before the first bubble. */
    LdaAbsY(cpu, 0xe76b, BUBBLES_FIRST_DELAY);
    JSL_AWAY(0xe76e, AT(TaskSleep));
    SetTaskUpdate(cpu, 0xe772, AT(BallBubblesWaterCheck));
    SetAbsY(cpu, 0xe77e, TASK_LAYOUTS, LAYOUTS_BUBBLE);
    SetAbsY(cpu, 0xe784, BUBBLES_PAUSE_HALF, 0);
    StaAbsY(cpu, 0xe78a, BUBBLES_LEFT_WATER);
    for (;;) {
        /* Out of the water: end. */
        LdaAbsY(cpu, 0xe78d, BUBBLES_LEFT_WATER);
        if (!Bne(cpu, 0xe790)) {
            /* No bubbles below ice, or from a player without energy. */
            LdxAbsY(cpu, 0xe792, BUBBLES_PLAYER);
            LdaAbs(cpu, 0xe795, WATER_FROZEN);
            AndAbsX(cpu, 0xe798, PLAYER_IN_WATER);
            if (!Bne(cpu, 0xe79b)) {
                LdaAbsX(cpu, 0xe79d, PLAYER_ENERGY);
                if (!Beq(cpu, 0xe7a0)) {
                    LdaAbsX(cpu, 0xe7a2, PLAYER_STOPPED);
                    if (!Beq(cpu, 0xe7a5)) {
                        /* A Kirby at rest breathes out in the direction he faces. */
                        SetTaskReturn(cpu, 0xe7a7, WITHIN(BallBubblesTask, BUBBLE_DONE));
                        LdaAbsX(cpu, 0xe7b3, BALL_BUCKET);
                        StaDp(cpu, 0xe7b6, BALLS_BUCKET);
                        LdaAbsX(cpu, 0xe7b8, PLAYER_FACING);
                        LdaWordTable(cpu, 0xe7bb, BUBBLE_FACINGS);
                        Tay(cpu, 0xe7c1);
                        LdaLongX(cpu, 0xe7c2, BUBBLE_MOUTH_X);
                        Pha(cpu, 0xe7c6);
                        LdaLongX(cpu, 0xe7c7, BUBBLE_MOUTH_BUCKETS);
                        AddDp(cpu, 0xe7cb, BALLS_BUCKET);
                        Plx(cpu, 0xe7ce);
                        JmpLong(cpu, 0xe7cf, BANK_OF(BallBubblesTask));
                        break;
                    }
                    /* A moving ball bubbles too, unless it is in the air. */
                    LdaAbsX(cpu, 0xe7d3, PLAYER_AIRBORNE);
                    if (!Bne(cpu, 0xe7d6)) {
                        SetTaskReturn(cpu, 0xe7d8, WITHIN(BallBubblesTask, BUBBLE_DONE));
                        LdaAbsX(cpu, 0xe7e4, BALL_BUCKET);
                        LdxImm(cpu, 0xe7e7, 0);
                        Txy(cpu, 0xe7ea);
                        JmpLong(cpu, 0xe7eb, BANK_OF(BallBubblesTask));
                        break;
                    case 0xe7ef:
                        Bra(cpu, 0xe7ef);
                        goto pause;
                    }
                }
            }
            /* Look again in the next frame. */
            SLEEP(0xe7f1, 0);
            Bra(cpu, 0xe7f8);
            continue;
        }
        LdyDp(cpu, 0xe7fa, DP_TASK);
        return JmlBody(cpu, 0xe7fc, KdcHleTaskFree);
    pause:
        /* A random pause. Every other one takes six bytes on, which is past the table: the
         * first bytes of task $44 are read as the pause. */
        GUEST_CALL(JslGuest(cpu, 0xe800, AT(KdcHleRandom)));
        AndImm(cpu, 0xe804, 7);
        Tax(cpu, 0xe807);
        LdyDp(cpu, 0xe808, DP_TASK);
        LdaAbsY(cpu, 0xe80a, BUBBLES_PAUSE_HALF);
        EorImm(cpu, 0xe80d, 1);
        StaAbsY(cpu, 0xe810, BUBBLES_PAUSE_HALF);
        OraImm(cpu, 0xe813, 0x600);
        StaLong(cpu, 0xe816, WRMPYA);
        LdaLongX(cpu, 0xe81a, BUBBLE_PAUSE_KINDS);
        AndImm(cpu, 0xe81e, 0xff);
        AslA(cpu, 0xe821);
        AddLong(cpu, 0xe822, RDMPYL);
        Tax(cpu, 0xe827);
        LdaLongX(cpu, 0xe828, BUBBLE_PAUSES);
        AndImm(cpu, 0xe82c, 0xff);
        JSL_AWAY(0xe82f, AT(TaskSleep));
        JmpAbs(cpu, 0xe833);
    }
    /* Put the bubble at the ball, with the offset and a random shift. */
    StaDp(cpu, 0xe8fc, BUBBLE_BUCKET);
    StxDp(cpu, 0xe8fe, OFFSET_X);
    StyDp(cpu, 0xe900, OFFSET_Y);
    GUEST_CALL(JslGuest(cpu, 0xe902, AT(KdcHleRandom)));
    LdyDp(cpu, 0xe906, DP_TASK);
    AndImm(cpu, 0xe908, 7);
    AslA(cpu, 0xe90b);
    LdaWordTable(cpu, 0xe90c, BUBBLE_SHIFT_Y);
    StaDp(cpu, 0xe912, SHIFT_Y);
    LdaLongX(cpu, 0xe914, BUBBLE_SHIFT_X);
    LdxAbsY(cpu, 0xe918, BUBBLES_PLAYER);
    AddAbsX(cpu, 0xe91b, BALL_SPRITE_X);
    AdcDp(cpu, 0xe91f, OFFSET_X);
    StaAbsY(cpu, 0xe921, TASK_SCREEN_X);
    LdaDp(cpu, 0xe924, SHIFT_Y);
    AddAbsX(cpu, 0xe926, BALL_SPRITE_Y);
    AdcDp(cpu, 0xe92a, OFFSET_Y);
    StaAbsY(cpu, 0xe92c, TASK_SCREEN_Y);
    /* In the bucket that was asked for. */
    LdaDp(cpu, 0xe92f, BUBBLE_BUCKET);
    StaAbsY(cpu, 0xe931, TASK_SPRITE_BUCKET);
    return BubbleRise(cpu);
    }
}

/* $85:E836: Update of the bubbles: BUBBLES_LEFT_WATER = 1 as soon as the player has left
 * the water; the task then ends after the bubble that is on its way. */
static RecompReturn BallBubblesWaterCheck(CpuState *cpu) {
    LdxAbsY(cpu, 0xe836, BUBBLES_PLAYER);
    LdaAbsX(cpu, 0xe839, PLAYER_IN_WATER);
    if (!Bne(cpu, 0xe83c)) SetAbsY(cpu, 0xe83e, BUBBLES_LEFT_WATER, 1);
    return Rtl(cpu, 0xe844);
}

/* $85:E883: Task $44, after BUBBLE_DELAY. One bubble at the task's place with a random
 * shift, in front of both balls. */
static RecompReturn ClashBubbleTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xe883, BUBBLE_DELAY);
    JSL_AWAY(0xe886, AT(TaskSleep));
    SetAbsY(cpu, 0xe88a, TASK_LAYOUTS, LAYOUTS_BUBBLE);
    /* A random shift of a few pixels. */
    GUEST_CALL(JslGuest(cpu, 0xe890, AT(KdcHleRandom)));
    AndImm(cpu, 0xe894, 7);
    AslA(cpu, 0xe897);
    LdaWordTable(cpu, 0xe898, BUBBLE_SHIFT_Y);
    Pha(cpu, 0xe89e);
    LdaLongX(cpu, 0xe89f, BUBBLE_SHIFT_X);
    LdxDp(cpu, 0xe8a3, DP_TASK);
    AddAbsX(cpu, 0xe8a5, TASK_SCREEN_X);
    StaAbsX(cpu, 0xe8a9, TASK_SCREEN_X);
    Pla(cpu, 0xe8ac);
    AddAbsX(cpu, 0xe8ad, TASK_SCREEN_Y);
    StaAbsX(cpu, 0xe8b1, TASK_SCREEN_Y);
    /* In front of both balls. */
    LdaAbs(cpu, 0xe8b4, BALL_BUCKET);
    CmpAbs(cpu, 0xe8b7, BALL_BUCKET_TWO);
    if (!Bcs(cpu, 0xe8ba)) LdaAbs(cpu, 0xe8bc, BALL_BUCKET_TWO);
    StaAbsX(cpu, 0xe8bf, TASK_SPRITE_BUCKET);
    Txy(cpu, 0xe8c2);
    /* One bubble, then end. */
    SetTaskReturnBehindJump(cpu, 0xe8c3, ClashBubbleTask);
    return JmlBody(cpu, 0xe8cf, BubbleRise);
case 0xe8d3:
    LdyDp(cpu, 0xe8d3, DP_TASK);
    return JmlBody(cpu, 0xe8d5, KdcHleTaskFree);
    }
}

/* $85:E8D9: Task $45, after BUBBLE_DELAY. One bubble at the task's place. */
static RecompReturn SingleBubbleTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xe8d9, BUBBLE_DELAY);
    JSL_AWAY(0xe8dc, AT(TaskSleep));
    SetAbsY(cpu, 0xe8e0, TASK_LAYOUTS, LAYOUTS_BUBBLE);
    /* One bubble, then end. */
    SetTaskReturnBehindJump(cpu, 0xe8e6, SingleBubbleTask);
    return JmlBody(cpu, 0xe8f2, BubbleRise);
case 0xe8f6:
    LdyDp(cpu, 0xe8f6, DP_TASK);
    return JmlBody(cpu, 0xe8f8, KdcHleTaskFree);
    }
}

/* $85:E934: Task subroutine, returns to TASK_RETURN_PC: a small bubble rises for 27
 * frames, wobbling and ever faster, grows, and bursts. */
static RecompReturn BubbleRise(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Hardly moving for six frames, small. */
    SetAbsY(cpu, 0xe934, TASK_VELOCITY_Y_FRACTION, 0xf000);
    SetAbsY(cpu, 0xe93a, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xe940, TASK_ANIMATION, 0);
    SLEEP(0xe946, 5);
    /* To the right and up. */
    SetAbsY(cpu, 0xe94d, TASK_VELOCITY_X_FRACTION, 0x8000);
    SetAbsY(cpu, 0xe953, TASK_VELOCITY_X, 0);
    SetAbsY(cpu, 0xe959, TASK_VELOCITY_Y_FRACTION, 0xc000);
    SetAbsY(cpu, 0xe95f, TASK_VELOCITY_Y, 0xffff);
    SLEEP(0xe965, 4);
    /* To the left, and larger. */
    SetAbsY(cpu, 0xe96c, TASK_VELOCITY_X_FRACTION, 0x8000);
    SetAbsY(cpu, 0xe972, TASK_VELOCITY_X, 0xffff);
    SetAbsY(cpu, 0xe978, TASK_VELOCITY_Y_FRACTION, 0xa000);
    SetAbsY(cpu, 0xe97e, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xe984, TASK_ANIMATION, 1);
    SLEEP(0xe98a, 3);
    SetAbsY(cpu, 0xe991, TASK_VELOCITY_X_FRACTION, 0x8000);
    SetAbsY(cpu, 0xe997, TASK_VELOCITY_X, 0xffff);
    SetAbsY(cpu, 0xe99d, TASK_VELOCITY_Y_FRACTION, 0x8000);
    SetAbsY(cpu, 0xe9a3, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xe9a9, TASK_ANIMATION, 2);
    SLEEP(0xe9af, 3);
    /* To the right again, faster upward. */
    SetAbsY(cpu, 0xe9b6, TASK_VELOCITY_X_FRACTION, 0x8000);
    SetAbsY(cpu, 0xe9bc, TASK_VELOCITY_X, 0);
    SetAbsY(cpu, 0xe9c2, TASK_VELOCITY_Y_FRACTION, 0x6000);
    SetAbsY(cpu, 0xe9c8, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xe9ce, TASK_ANIMATION, 1);
    SLEEP(0xe9d4, 3);
    SetAbsY(cpu, 0xe9db, TASK_VELOCITY_X_FRACTION, 0x8000);
    SetAbsY(cpu, 0xe9e1, TASK_VELOCITY_X, 0);
    SetAbsY(cpu, 0xe9e7, TASK_VELOCITY_Y_FRACTION, 0x4000);
    SetAbsY(cpu, 0xe9ed, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xe9f3, TASK_ANIMATION, 2);
    SLEEP(0xe9f9, 3);
    /* Stop and burst. */
    SetAbsY(cpu, 0xea00, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xea06, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xea09, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xea0c, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xea0f, TASK_ANIMATION, 3);
    SLEEP(0xea15, 3);
    SetAbsY(cpu, 0xea1c, TASK_ANIMATION, PICTURE_NONE);
    LdaAbsY(cpu, 0xea22, TASK_RETURN_PC);
    StaDp(cpu, 0xea25, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0xea27, TASK_RETURN_BANK);
    StaDp(cpu, 0xea2a, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0xea2c, TASK_ENTRY);
    }
}

const KdcRoutine kdc_last_breath_and_bubbles_routines[] = {
    { 0x85e08e, 0, 0, LastBreathTask, NULL },
    { 0x85e0b7, 3, 0, LastBreathKirby, RESUMES(0xe105, 0xe113, 0xe121, 0xe12f, 0xe13d, 0xe14b,
        0xe159, 0xe167, 0xe180, 0xe18e, 0xe19c, 0xe1aa, 0xe1b8, 0xe1c6, 0xe1d4, 0xe1e2, 0xe1ef) },
    { 0x85e224, 2, 0, LastBreathMotionSet, NULL },
    { 0x85e2ab, 3, 0, LastBreathStarDown, RESUMES(0xe2d5, 0xe2e0, 0xe2f8, 0xe303, 0xe308, 0xe313,
        0xe31e, 0xe329) },
    { 0x85e343, 3, 0, LastBreathStarDownRight, RESUMES(0xe36d, 0xe385, 0xe390, 0xe39b, 0xe3a0,
        0xe3ab, 0xe3b6, 0xe3c1) },
    { 0x85e3db, 3, 0, LastBreathStarRight, RESUMES(0xe405, 0xe410, 0xe428, 0xe433, 0xe438, 0xe443,
        0xe44e, 0xe459) },
    { 0x85e473, 3, 0, LastBreathStarUpRight, RESUMES(0xe49d, 0xe4b5, 0xe4c0, 0xe4cb, 0xe4d0,
        0xe4db, 0xe4e6, 0xe4f1) },
    { 0x85e50b, 3, 0, LastBreathStarUp, RESUMES(0xe535, 0xe540, 0xe558, 0xe563, 0xe568, 0xe573,
        0xe57e, 0xe589) },
    { 0x85e5a3, 3, 0, LastBreathStarUpLeft, RESUMES(0xe5cd, 0xe5e5, 0xe5f0, 0xe5fb, 0xe600, 0xe60b,
        0xe616, 0xe621) },
    { 0x85e63b, 3, 0, LastBreathStarLeft, RESUMES(0xe665, 0xe670, 0xe688, 0xe693, 0xe698, 0xe6a3,
        0xe6ae, 0xe6b9) },
    { 0x85e6d3, 3, 0, LastBreathStarDownLeft, RESUMES(0xe6fd, 0xe715, 0xe720, 0xe72b, 0xe730,
        0xe73b, 0xe746, 0xe751) },
    { 0x85e76b, 3, 0, BallBubblesTask, RESUMES(0xe772, 0xe7ef, 0xe7f8, 0xe833) },
    { 0x85e836, 3, 0, BallBubblesWaterCheck, NULL },
    { 0x85e883, 3, 0, ClashBubbleTask, RESUMES(0xe88a, 0xe8d3) },
    { 0x85e8d9, 3, 0, SingleBubbleTask, RESUMES(0xe8e0, 0xe8f6) },
    { 0x85e934, 0, 0, BubbleRise, RESUMES(0xe94d, 0xe96c, 0xe991, 0xe9b6, 0xe9db, 0xea00, 0xea1c) },
};
const unsigned kdc_last_breath_and_bubbles_routine_count =
    sizeof(kdc_last_breath_and_bubbles_routines) / sizeof(kdc_last_breath_and_bubbles_routines[0]);
