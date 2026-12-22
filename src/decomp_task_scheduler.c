/* Cooperative task scheduler and lifecycle, $80:DFBA-$80:E67E.
 *
 * Up to 64 tasks live in parallel word arrays indexed by an even slot offset
 * (Y at every call boundary). Each has one of five priorities. Once per frame
 * the scheduler gathers the live slots into one list per priority, wakes tasks
 * whose delay has expired, runs per-task callbacks, and then repeats for tasks
 * created meanwhile until no list has grown.
 *
 * Tasks run on the caller's guest stack: the scheduler JSLs a dispatcher at
 * $80:E434, and the yield primitive at $80:E437 stores the task's resume PC and
 * returns to the scheduler. Both stay in the interpreter because a yield
 * discards the task's own return frame. */
#include "decomp_task_scheduler.h"

#include "course_sprites.h"
#include "decomp_65816.h"

enum { TASK_SLOT_END = 0x80, PRIORITY_COUNT = 5 };

/* Task arrays, one word per slot. */
enum {
    TASK_TYPE = 0x4e1c,              /* negative: free slot */
    TASK_PRIORITY = 0x4e9c,          /* 0,2,4,6,8; negative: not scheduled */
    TASK_LIST_INDEX = 0x4f1c,        /* position in its priority list */
    TASK_RESUME_PC = 0x4f9c,
    TASK_RESUME_BANK = 0x501c,
    TASK_CALLBACK_PC = 0x509c,       /* zero: none */
    TASK_CALLBACK_BANK = 0x511c,
    TASK_DRAW_PC = 0x519c,           /* zero: none */
    TASK_DRAW_BANK = 0x521c,
    TASK_DELAY = 0x529c,             /* frames until the task resumes */
    TASK_CLONE_PARENT = 0x581c,
    TASK_CLONE_NUMBER = 0x589c,
    TASK_ANIMATION = 0x5d9c,
    TASK_X = 0x5f1c,
    TASK_Y = 0x5f9c,
    TASK_X_FRACTION = 0x601c,
    TASK_Y_FRACTION = 0x609c,
    TASK_VELOCITY_X = 0x611c,
    TASK_VELOCITY_Y = 0x619c,
    TASK_VELOCITY_X_FRACTION = 0x621c,
    TASK_VELOCITY_Y_FRACTION = 0x629c,
    TASK_SUSPENDED_PRIORITY = 0x679c,
};

/* Scheduler globals. */
enum {
    SUSPENDED_COUNT = 0x681c,
    SCHEDULER_STATE = 0x681e,        /* negative outside the frame pass */
    ACTIVE_COUNT = 0x6820,
    NEXT_FREE_INDEX = 0x6822,
    NEXT_FREE_SLOT = 0x6824,
    SCREEN_FLIP_HEIGHT = 0x8b9a,
    TASK_TYPE_TABLE = 0x80ed3a,      /* {resume PC, bank | priority << 8} */
};

/* Direct page. */
enum {
    DP_CURRENT_SLOT = 0xd2,
    DP_REMAINING = 0xd4,
    DP_TARGET_PC = 0xde,
    DP_TARGET_BANK = 0xe0,
    DP_SCRATCH = 0xb6,
};

#define TASK_DISPATCHER 0x80e434u
#define DRAW_BANK 0x0080
#define DRAW_WORLD 0xe55a
#define DRAW_SCREEN 0xe5a2

typedef struct PriorityList {
    uint16_t slots;                  /* slot offsets; negative: removed */
    uint16_t scan_start;             /* first entry this pass must visit */
    uint8_t cursor;                  /* DP: entry being visited */
    uint8_t insert;                  /* DP: end including new tasks */
    uint8_t end;                     /* DP: end for this pass */
} PriorityList;

static const PriorityList kLists[PRIORITY_COUNT] = {
    { 0x651c, 0x6826, 0xe2, 0xec, 0xf6 },
    { 0x659c, 0x6828, 0xe4, 0xee, 0xf8 },
    { 0x661c, 0x682a, 0xe6, 0xf0, 0xfa },
    { 0x669c, 0x682c, 0xe8, 0xf2, 0xfc },
    { 0x671c, 0x682e, 0xea, 0xf4, 0xfe },
};

/* The original unrolls each per-priority block at a fixed stride. */
static uint16_t Unrolled(uint16_t first, unsigned stride, unsigned index) {
    return (uint16_t)(first + stride * index);
}

/* Which unrolled block a jump-table target selects, or -1. */
static int BlockIndex(uint16_t target, uint16_t first, unsigned stride) {
    for (int i = 0; i < PRIORITY_COUNT; ++i)
        if (target == Unrolled(first, stride, (unsigned)i)) return i;
    return -1;
}

/* ---- Creation and removal ---------------------------------------------- */

static RecompReturn TaskCreateInSlot(CpuState *cpu);

/* $80:DFBA. A = task type; returns Y = new slot. Outside the frame pass the
 * next pass discovers the task by itself; during a pass it joins its list. */
static RecompReturn TaskCreate(CpuState *cpu) {
    IncAbs(cpu, 0xdfba, ACTIVE_COUNT);
    LdyAbs(cpu, 0xdfbd, NEXT_FREE_SLOT);
    return TaskCreateInSlot(cpu);
}

/* $80:DFC0. A = task type, Y = the free slot it takes. */
static RecompReturn TaskCreateInSlot(CpuState *cpu) {
    GuestBoundary(cpu, 0xdfc0);
    KdcObserveSprites(cpu, 0x80dfc0);
    if (!GuestNative16(cpu)) return GuestDecline(cpu, 0xdfc0);
    StaAbsY(cpu, 0xdfc0, TASK_TYPE);
    AslA(cpu, 0xdfc3);
    AslA(cpu, 0xdfc4);
    Tax(cpu, 0xdfc5);
    LdaLongX(cpu, 0xdfc6, TASK_TYPE_TABLE);
    StaAbsY(cpu, 0xdfca, TASK_RESUME_PC);
    LdaLongX(cpu, 0xdfcd, TASK_TYPE_TABLE + 2);
    StaAbsY(cpu, 0xdfd1, TASK_RESUME_BANK);
    AndImm(cpu, 0xdfd4, 0xff00);
    Xba(cpu, 0xdfd7);
    StaAbsY(cpu, 0xdfd8, TASK_PRIORITY);
    LdaImm(cpu, 0xdfdb, 0);
    StaAbsY(cpu, 0xdfde, TASK_DELAY);

    /* Find the next free slot after this one, wrapping at the end. */
    Tyx(cpu, 0xdfe1);
    Bra(cpu, 0xdfe2);
    do {
        Inx(cpu, 0xdfe9);
        Inx(cpu, 0xdfea);
        CpxImm(cpu, 0xdfeb, TASK_SLOT_END);
        if (!Bcc(cpu, 0xdfee)) {
            LdxImm(cpu, 0xdff0, 0);
            Bra(cpu, 0xdff3);
        }
        LdaAbsX(cpu, 0xdfe4, TASK_TYPE);
    } while (!Bmi(cpu, 0xdfe7));
    Txa(cpu, 0xdff5);
    StaAbs(cpu, 0xdff6, NEXT_FREE_SLOT);
    LsrA(cpu, 0xdff9);
    StaAbs(cpu, 0xdffa, NEXT_FREE_INDEX);

    LdaAbs(cpu, 0xdffd, SCHEDULER_STATE);
    if (!Bpl(cpu, 0xe000)) return Rtl(cpu, 0xe002);

    LdxAbsY(cpu, 0xe003, TASK_PRIORITY);
    uint16_t target = JmpTableX(cpu, 0xe006, 0xe009);
    int index = BlockIndex(target, 0xe013, 15);
    if (index < 0) return GuestResumeOriginal(cpu, target);
    const PriorityList *list = &kLists[index];
    LdxDp(cpu, target, list->insert);
    Tya(cpu, (uint16_t)(target + 0x2));
    StaAbsX(cpu, (uint16_t)(target + 0x3), list->slots);
    Txa(cpu, (uint16_t)(target + 0x6));
    StaAbsY(cpu, (uint16_t)(target + 0x7), TASK_LIST_INDEX);
    Inx(cpu, (uint16_t)(target + 0xa));
    Inx(cpu, (uint16_t)(target + 0xb));
    StxDp(cpu, (uint16_t)(target + 0xc), list->insert);
    return Rtl(cpu, (uint16_t)(target + 0xe));
}

/* $80:E060. Y = slot. During a pass the list entry is marked removed. */
static RecompReturn TaskFree(CpuState *cpu) {
    DecAbs(cpu, 0xe060, ACTIVE_COUNT);
    LdaImm(cpu, 0xe063, 0xffff);
    StaAbsY(cpu, 0xe066, TASK_TYPE);
    LdxAbsY(cpu, 0xe069, TASK_PRIORITY);
    StaAbsY(cpu, 0xe06c, TASK_PRIORITY);
    IncA(cpu, 0xe06f);
    StaAbsY(cpu, 0xe070, TASK_CALLBACK_PC);
    StaAbsY(cpu, 0xe073, TASK_DRAW_PC);
    LdaAbs(cpu, 0xe076, SCHEDULER_STATE);
    if (!Bpl(cpu, 0xe079)) return Rtl(cpu, 0xe07b);

    CpxImm(cpu, 0xe07c, 2 * PRIORITY_COUNT - 1);
    if (Bcs(cpu, 0xe07f)) return GuestResumeOriginal(cpu, 0xe07f); /* hangs */
    uint16_t target = JmpTableX(cpu, 0xe081, 0xe084);
    int index = BlockIndex(target, 0xe08e, 10);
    if (index < 0) return GuestResumeOriginal(cpu, target);
    LdxAbsY(cpu, target, TASK_LIST_INDEX);
    LdaImm(cpu, (uint16_t)(target + 3), 0xffff);
    StaAbsX(cpu, (uint16_t)(target + 6), kLists[index].slots);
    return Rtl(cpu, (uint16_t)(target + 9));
}

/* ---- Frame pass --------------------------------------------------------- */

/* Run the 24-bit routine staged at DP $DE for the slot in X. */
static RecompReturn DispatchTask(CpuState *cpu, uint16_t pc) {
    StxDp(cpu, pc, DP_CURRENT_SLOT);
    Txy(cpu, (uint16_t)(pc + 2));
    return JslGuest(cpu, (uint16_t)(pc + 3), TASK_DISPATCHER);
}

/* Call an optional per-task routine; X = slot. */
static RecompReturn RunOptional(CpuState *cpu, uint16_t pc, uint16_t routine_pc,
                                uint16_t routine_bank) {
    LdaAbsX(cpu, pc, routine_pc);
    if (Beq(cpu, (uint16_t)(pc + 0x3))) return RECOMP_RETURN_NORMAL;
    StaDp(cpu, (uint16_t)(pc + 0x5), DP_TARGET_PC);
    LdaAbsX(cpu, (uint16_t)(pc + 0x7), routine_bank);
    StaDp(cpu, (uint16_t)(pc + 0xa), DP_TARGET_BANK);
    return DispatchTask(cpu, (uint16_t)(pc + 0xc));
}

/* Load the scan range; false when this list has nothing new. */
static bool BeginList(CpuState *cpu, uint16_t pc, const PriorityList *list) {
    LdaDp(cpu, pc, list->end);
    CmpAbs(cpu, (uint16_t)(pc + 0x2), list->scan_start);
    if (Beq(cpu, (uint16_t)(pc + 0x5))) return false;
    LdyAbs(cpu, (uint16_t)(pc + 0x7), list->scan_start);
    StyDp(cpu, (uint16_t)(pc + 0xa), list->cursor);
    return true;
}

/* Advance the cursor; true while entries remain. */
static bool NextEntry(CpuState *cpu, uint16_t pc, const PriorityList *list) {
    LdyDp(cpu, pc, list->cursor);
    Iny(cpu, (uint16_t)(pc + 0x2));
    Iny(cpu, (uint16_t)(pc + 0x3));
    StyDp(cpu, (uint16_t)(pc + 0x4), list->cursor);
    CpyDp(cpu, (uint16_t)(pc + 0x6), list->end);
    return Bne(cpu, (uint16_t)(pc + 0x8));
}

/* $80:E178 + $31*n: count down delays and resume the tasks that expired. */
static RecompReturn ResumeExpired(CpuState *cpu, uint16_t pc,
                                  const PriorityList *list) {
    if (!BeginList(cpu, pc, list)) return RECOMP_RETURN_NORMAL;
    do {
        LdxAbsY(cpu, (uint16_t)(pc + 0x0c), list->slots);
        if (Bmi(cpu, (uint16_t)(pc + 0x0f))) continue;
        DecAbsX(cpu, (uint16_t)(pc + 0x11), TASK_DELAY);
        if (Bpl(cpu, (uint16_t)(pc + 0x14))) continue;
        LdaAbsX(cpu, (uint16_t)(pc + 0x16), TASK_RESUME_PC);
        StaDp(cpu, (uint16_t)(pc + 0x19), DP_TARGET_PC);
        LdaAbsX(cpu, (uint16_t)(pc + 0x1b), TASK_RESUME_BANK);
        StaDp(cpu, (uint16_t)(pc + 0x1e), DP_TARGET_BANK);
        GUEST_STEP(DispatchTask(cpu, (uint16_t)(pc + 0x20)));
    } while (NextEntry(cpu, (uint16_t)(pc + 0x27), list));
    return RECOMP_RETURN_NORMAL;
}

/* $80:E26D + $48*n: per-frame callback, then draw callback. The entry is read
 * again in between because the first callback may free the task. */
static RecompReturn RunCallbacks(CpuState *cpu, uint16_t pc,
                                 const PriorityList *list) {
    if (!BeginList(cpu, pc, list)) return RECOMP_RETURN_NORMAL;
    do {
        LdxAbsY(cpu, (uint16_t)(pc + 0x0c), list->slots);
        if (!Bmi(cpu, (uint16_t)(pc + 0x0f)))
            GUEST_STEP(RunOptional(cpu, (uint16_t)(pc + 0x11),
                                   TASK_CALLBACK_PC, TASK_CALLBACK_BANK));
        LdyDp(cpu, (uint16_t)(pc + 0x24), list->cursor);
        LdxAbsY(cpu, (uint16_t)(pc + 0x26), list->slots);
        if (!Bmi(cpu, (uint16_t)(pc + 0x29)))
            GUEST_STEP(RunOptional(cpu, (uint16_t)(pc + 0x2b),
                                   TASK_DRAW_PC, TASK_DRAW_BANK));
    } while (NextEntry(cpu, (uint16_t)(pc + 0x3e), list));
    return RECOMP_RETURN_NORMAL;
}

/* $80:E3D5: mark everything visited. True when tasks were created during the
 * pass, in which case the next pass covers exactly those. */
static bool AdvanceLists(CpuState *cpu) {
    unsigned i;
    for (i = 0; i < PRIORITY_COUNT; ++i) {
        uint16_t pc = Unrolled(0xe3d5, 9, i);
        LdaDp(cpu, pc, kLists[i].end);
        StaAbs(cpu, (uint16_t)(pc + 2), kLists[i].scan_start);
        CmpDp(cpu, (uint16_t)(pc + 5), kLists[i].insert);
        if (Bne(cpu, (uint16_t)(pc + 7))) break;
    }
    if (i == PRIORITY_COUNT) return false;
    for (++i; i < PRIORITY_COUNT; ++i) {
        uint16_t pc = Unrolled(0xe409, 5, i - 1);
        LdaDp(cpu, pc, kLists[i].end);
        StaAbs(cpu, (uint16_t)(pc + 2), kLists[i].scan_start);
    }
    for (i = 0; i < PRIORITY_COUNT; ++i) {
        uint16_t pc = Unrolled(0xe41d, 4, i);
        LdaDp(cpu, pc, kLists[i].insert);
        StaDp(cpu, (uint16_t)(pc + 2), kLists[i].end);
    }
    JmpAbs(cpu, 0xe431);
    return true;
}

/* $80:E0E4: append every scheduled slot to the list of its priority. */
static RecompReturn GatherTasks(CpuState *cpu) {
    LdyImm(cpu, 0xe0e4, 0xfffe);
    for (;;) {
        do {
            Iny(cpu, 0xe0e7);
            Iny(cpu, 0xe0e8);
            LdxAbsY(cpu, 0xe0e9, TASK_PRIORITY);
        } while (Bmi(cpu, 0xe0ec));
        CpxImm(cpu, 0xe0ee, 2 * PRIORITY_COUNT - 1);
        if (Bcs(cpu, 0xe0f1)) return GuestResumeOriginal(cpu, 0xe0f1); /* hangs */
        uint16_t pc = JmpTableX(cpu, 0xe0f3, 0xe0f6);
        int index = BlockIndex(pc, 0xe100, 20);
        if (index < 0) return GuestResumeOriginal(cpu, pc);
        const PriorityList *list = &kLists[index];
        LdxDp(cpu, pc, list->end);
        Txa(cpu, (uint16_t)(pc + 0x2));
        StaAbsY(cpu, (uint16_t)(pc + 0x3), TASK_LIST_INDEX);
        Tya(cpu, (uint16_t)(pc + 0x6));
        StaAbsX(cpu, (uint16_t)(pc + 0x7), list->slots);
        Inx(cpu, (uint16_t)(pc + 0xa));
        Inx(cpu, (uint16_t)(pc + 0xb));
        StxDp(cpu, (uint16_t)(pc + 0xc), list->end);
        DecDp(cpu, (uint16_t)(pc + 0xe), DP_REMAINING);
        if (Bne(cpu, (uint16_t)(pc + 0x10))) continue;
        Bra(cpu, (uint16_t)(pc + 0x12));
        return RECOMP_RETURN_NORMAL;
    }
}

/* $80:E0C0: one frame of every scheduled task, highest priority first. */
static RecompReturn TaskRunFrame(CpuState *cpu) {
    LdaAbs(cpu, 0xe0c0, ACTIVE_COUNT);
    if (!Bne(cpu, 0xe0c3)) return Rtl(cpu, 0xe0c5);
    StaDp(cpu, 0xe0c6, DP_REMAINING);
    IncAbs(cpu, 0xe0c8, SCHEDULER_STATE);
    for (unsigned i = 0; i < PRIORITY_COUNT; ++i)
        StzDp(cpu, Unrolled(0xe0cb, 2, i), kLists[i].end);
    for (unsigned i = 0; i < PRIORITY_COUNT; ++i)
        StzAbs(cpu, Unrolled(0xe0d5, 3, i), kLists[i].scan_start);
    GUEST_CALL(GatherTasks(cpu));
    for (unsigned i = 0; i < PRIORITY_COUNT; ++i) {
        LdaDp(cpu, Unrolled(0xe164, 4, i), kLists[i].end);
        StaDp(cpu, Unrolled(0xe166, 4, i), kLists[i].insert);
    }
    do {
        for (unsigned i = 0; i < PRIORITY_COUNT; ++i)
            GUEST_CALL(ResumeExpired(cpu, Unrolled(0xe178, 0x31, i), &kLists[i]));
        for (unsigned i = 0; i < PRIORITY_COUNT; ++i)
            GUEST_CALL(RunCallbacks(cpu, Unrolled(0xe26d, 0x48, i), &kLists[i]));
    } while (AdvanceLists(cpu));
    LdaImm(cpu, 0xe402, 0xffff);
    StaAbs(cpu, 0xe405, SCHEDULER_STATE);
    return Rtl(cpu, 0xe408);
}

/* ---- Suspension --------------------------------------------------------- */

/* $80:E46B. The placeholder priority $9999 is negative, so suspended tasks
 * keep their slot but are skipped by the frame pass. */
static RecompReturn TaskSuspendAll(CpuState *cpu) {
    LdyImm(cpu, 0xe46b, 0xfffe);
    do {
        do {
            Iny(cpu, 0xe46e);
            Iny(cpu, 0xe46f);
            LdaAbsY(cpu, 0xe470, TASK_PRIORITY);
        } while (Bmi(cpu, 0xe473));
        StaAbsY(cpu, 0xe475, TASK_SUSPENDED_PRIORITY);
        LdaImm(cpu, 0xe478, 0x9999);
        StaAbsY(cpu, 0xe47b, TASK_PRIORITY);
        IncAbs(cpu, 0xe47e, SUSPENDED_COUNT);
        DecAbs(cpu, 0xe481, ACTIVE_COUNT);
    } while (Bne(cpu, 0xe484));
    return Rtl(cpu, 0xe486);
}

/* $80:E487. Y = suspended slot. */
static RecompReturn TaskResumeOne(CpuState *cpu) {
    IncAbs(cpu, 0xe487, ACTIVE_COUNT);
    DecAbs(cpu, 0xe48a, SUSPENDED_COUNT);
    LdaAbsY(cpu, 0xe48d, TASK_SUSPENDED_PRIORITY);
    StaAbsY(cpu, 0xe490, TASK_PRIORITY);
    LdaImm(cpu, 0xe493, 0xffff);
    StaAbsY(cpu, 0xe496, TASK_SUSPENDED_PRIORITY);
    return Rtl(cpu, 0xe499);
}

/* $80:E49A */
static RecompReturn TaskResumeAll(CpuState *cpu) {
    LdyImm(cpu, 0xe49a, 0xfffe);
    do {
        do {
            Iny(cpu, 0xe49d);
            Iny(cpu, 0xe49e);
            LdaAbsY(cpu, 0xe49f, TASK_SUSPENDED_PRIORITY);
        } while (Bmi(cpu, 0xe4a2));
        StaAbsY(cpu, 0xe4a4, TASK_PRIORITY);
        LdaImm(cpu, 0xe4a7, 0xffff);
        StaAbsY(cpu, 0xe4aa, TASK_SUSPENDED_PRIORITY);
        IncAbs(cpu, 0xe4ad, ACTIVE_COUNT);
        DecAbs(cpu, 0xe4b0, SUSPENDED_COUNT);
    } while (Bne(cpu, 0xe4b3));
    return Rtl(cpu, 0xe4b5);
}

/* ---- Sprite tasks -------------------------------------------------------- */

/* Common prefix: create the task and install its draw routine. A = type; the
 * position in X/Y waits on the stack. */
static RecompReturn BeginSpriteTask(CpuState *cpu, uint16_t pc, uint16_t draw) {
    Phx(cpu, pc);
    Phy(cpu, (uint16_t)(pc + 0x1));
    GUEST_STEP(JslBody(cpu, (uint16_t)(pc + 0x2), 0x80, TaskCreate));
    LdaImm(cpu, (uint16_t)(pc + 0x6), draw);
    StaAbsY(cpu, (uint16_t)(pc + 0x9), TASK_DRAW_PC);
    LdaImm(cpu, (uint16_t)(pc + 0xc), DRAW_BANK);
    StaAbsY(cpu, (uint16_t)(pc + 0xf), TASK_DRAW_BANK);
    Pla(cpu, (uint16_t)(pc + 0x12));
    return RECOMP_RETURN_NORMAL;
}

/* Common suffix: store the position, stop the sprite, hide its animation. */
static void FinishSpriteTask(CpuState *cpu, uint16_t pc) {
    static const uint16_t kCleared[] = {
        TASK_X_FRACTION, TASK_Y_FRACTION, TASK_VELOCITY_X, TASK_VELOCITY_Y,
        TASK_VELOCITY_X_FRACTION, TASK_VELOCITY_Y_FRACTION,
    };
    StaAbsY(cpu, pc, TASK_Y);
    Pla(cpu, (uint16_t)(pc + 0x3));
    StaAbsY(cpu, (uint16_t)(pc + 0x4), TASK_X);
    LdaImm(cpu, (uint16_t)(pc + 0x7), 0);
    for (unsigned i = 0; i < 6; ++i)
        StaAbsY(cpu, (uint16_t)(pc + 0xa + 3 * i), kCleared[i]);
    DecA(cpu, (uint16_t)(pc + 0x1c));
    StaAbsY(cpu, (uint16_t)(pc + 0x1d), TASK_ANIMATION);
}

/* $80:E4B6: world sprite whose Y counts upward from the course bottom. */
static RecompReturn TaskCreateWorldFlipped(CpuState *cpu) {
    GUEST_CALL(BeginSpriteTask(cpu, 0xe4b6, DRAW_WORLD));
    StaDp(cpu, 0xe4c9, DP_SCRATCH);
    LdaAbs(cpu, 0xe4cb, SCREEN_FLIP_HEIGHT);
    Sec(cpu, 0xe4ce);
    SbcDp(cpu, 0xe4cf, DP_SCRATCH);
    FinishSpriteTask(cpu, 0xe4d1);
    return Rtl(cpu, 0xe4f1);
}

/* $80:E525. Y = the finished sprite task. */
static RecompReturn TaskCreateWorldReturn(CpuState *cpu) {
    GuestBoundary(cpu, 0xe525);
    KdcObserveSprites(cpu, 0x80e525);
    return Rtl(cpu, 0xe525);
}

/* $80:E4F2: world sprite. */
static RecompReturn TaskCreateWorld(CpuState *cpu) {
    GUEST_CALL(BeginSpriteTask(cpu, 0xe4f2, DRAW_WORLD));
    FinishSpriteTask(cpu, 0xe505);
    return TaskCreateWorldReturn(cpu);
}

/* $80:E526: screen-space sprite. */
static RecompReturn TaskCreateScreen(CpuState *cpu) {
    GUEST_CALL(BeginSpriteTask(cpu, 0xe526, DRAW_SCREEN));
    FinishSpriteTask(cpu, 0xe539);
    return Rtl(cpu, 0xe559);
}

/* ---- Lookup by type ------------------------------------------------------ */

/* $80:E654. A = type; returns Y = first slot, or $FFFF. */
static RecompReturn TaskFind(CpuState *cpu) {
    LdyImm(cpu, 0xe654, 0);
    do {
        CmpAbsY(cpu, 0xe657, TASK_TYPE);
        if (Beq(cpu, 0xe65a)) return Rtl(cpu, 0xe666);
        Iny(cpu, 0xe65c);
        Iny(cpu, 0xe65d);
        CpyImm(cpu, 0xe65e, TASK_SLOT_END);
    } while (Bne(cpu, 0xe661));
    LdyImm(cpu, 0xe663, 0xffff);
    return Rtl(cpu, 0xe666);
}

/* $80:E667. A = type; frees every task of that type. */
static RecompReturn TaskFreeType(CpuState *cpu) {
    LdyImm(cpu, 0xe667, 0);
    do {
        CmpAbsY(cpu, 0xe66a, TASK_TYPE);
        if (!Bne(cpu, 0xe66d)) {
            Pha(cpu, 0xe66f);
            Phy(cpu, 0xe670);
            GUEST_CALL(JslBody(cpu, 0xe671, 0x80, TaskFree));
            Ply(cpu, 0xe675);
            Pla(cpu, 0xe676);
        }
        Iny(cpu, 0xe677);
        Iny(cpu, 0xe678);
        CpyImm(cpu, 0xe679, TASK_SLOT_END);
    } while (Bne(cpu, 0xe67c));
    return Rtl(cpu, 0xe67e);
}

RecompReturn KdcHleTaskCreate(CpuState *cpu) {
    return GuestEnter(cpu, 0xdfba, 3, GuestNative16(cpu), TaskCreate);
}

RecompReturn KdcHleTaskFree(CpuState *cpu) {
    return GuestEnter(cpu, 0xe060, 3, GuestNative16(cpu), TaskFree);
}

RecompReturn KdcHleTaskRunFrame(CpuState *cpu) {
    return GuestEnter(cpu, 0xe0c0, 3, GuestNative16(cpu), TaskRunFrame);
}

RecompReturn KdcHleTaskSuspendAll(CpuState *cpu) {
    return GuestEnter(cpu, 0xe46b, 3, GuestNative16(cpu), TaskSuspendAll);
}

RecompReturn KdcHleTaskResumeOne(CpuState *cpu) {
    return GuestEnter(cpu, 0xe487, 3, GuestNative16(cpu), TaskResumeOne);
}

RecompReturn KdcHleTaskResumeAll(CpuState *cpu) {
    return GuestEnter(cpu, 0xe49a, 3, GuestNative16(cpu), TaskResumeAll);
}

/* $80:E776. X = the current task, Y = its clone at the same position. */
static RecompReturn TaskCloneStop(CpuState *cpu) {
    static const uint16_t kCleared[] = {
        TASK_VELOCITY_X, TASK_VELOCITY_Y, TASK_VELOCITY_X_FRACTION, TASK_VELOCITY_Y_FRACTION,
    };
    GuestBoundary(cpu, 0xe776);
    KdcObserveSprites(cpu, 0x80e776);
    if (!GuestNative16(cpu)) return GuestDecline(cpu, 0xe776);
    LdaImm(cpu, 0xe776, 0);
    for (unsigned i = 0; i < 4; ++i)
        StaAbsY(cpu, (uint16_t)(0xe779 + 3 * i), kCleared[i]);
    DecA(cpu, 0xe785);
    StaAbsY(cpu, 0xe786, TASK_ANIMATION);
    Tyx(cpu, 0xe789);
    LdyDp(cpu, 0xe78a, DP_CURRENT_SLOT);
    return Rtl(cpu, 0xe78c);
}

/* $80:E74A. Create another task of the current one's type at its position, with
 * A as its clone number. Returns X = the clone, Y = the current task. */
static RecompReturn TaskClone(CpuState *cpu) {
    static const uint16_t kCopied[] = { TASK_X, TASK_Y, TASK_X_FRACTION, TASK_Y_FRACTION };
    Pha(cpu, 0xe74a);
    LdyDp(cpu, 0xe74b, DP_CURRENT_SLOT);
    LdaAbsY(cpu, 0xe74d, TASK_TYPE);
    GUEST_CALL(JslBody(cpu, 0xe750, 0x80, TaskCreate));
    Pla(cpu, 0xe754);
    StaAbsY(cpu, 0xe755, TASK_CLONE_NUMBER);
    LdxDp(cpu, 0xe758, DP_CURRENT_SLOT);
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsX(cpu, (uint16_t)(0xe75a + 6 * i), kCopied[i]);
        StaAbsY(cpu, (uint16_t)(0xe75d + 6 * i), kCopied[i]);
    }
    Txa(cpu, 0xe772);
    StaAbsY(cpu, 0xe773, TASK_CLONE_PARENT);
    return TaskCloneStop(cpu);
}

RecompReturn KdcHleTaskClone(CpuState *cpu) {
    return GuestEnter(cpu, 0xe74a, 3, GuestNative16(cpu), TaskClone);
}

RecompReturn KdcHleTaskCloneStop(CpuState *cpu) {
    return GuestContinue(cpu, 0xe776, TaskCloneStop);
}

RecompReturn KdcHleTaskCreateInSlot(CpuState *cpu) {
    return GuestContinue(cpu, 0xdfc0, TaskCreateInSlot);
}

RecompReturn KdcHleTaskCreateWorldReturn(CpuState *cpu) {
    return GuestContinue(cpu, 0xe525, TaskCreateWorldReturn);
}

RecompReturn KdcHleTaskCreateWorldFlipped(CpuState *cpu) {
    return GuestEnter(cpu, 0xe4b6, 3, GuestNative16(cpu), TaskCreateWorldFlipped);
}

RecompReturn KdcHleTaskCreateWorld(CpuState *cpu) {
    return GuestEnter(cpu, 0xe4f2, 3, GuestNative16(cpu), TaskCreateWorld);
}

RecompReturn KdcHleTaskCreateScreen(CpuState *cpu) {
    return GuestEnter(cpu, 0xe526, 3, GuestNative16(cpu), TaskCreateScreen);
}

RecompReturn KdcHleTaskFind(CpuState *cpu) {
    return GuestEnter(cpu, 0xe654, 3, GuestNative16(cpu), TaskFind);
}

RecompReturn KdcHleTaskFreeType(CpuState *cpu) {
    return GuestEnter(cpu, 0xe667, 3, GuestNative16(cpu), TaskFreeType);
}
