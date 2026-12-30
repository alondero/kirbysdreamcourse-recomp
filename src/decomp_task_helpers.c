/* Helpers of the task scheduler and the mover of tasks, $80:DF81-$80:EA76.
 *
 * The scheduler itself is src/decomp_task_scheduler.c. Here are the reset of all slots, the
 * sleep that every task uses, the suspension of one task, and the copy of the twelve short
 * task services to work RAM.
 *
 * The mover gives a task a motion in polar form. A heading has 256 steps in a circle in its
 * high byte: 0 is right, $40 up, $80 left, $C0 down. Speeds are pixels per frame, 8.8. The
 * velocity of a frame is the speed along the heading, plus the drift, plus a pull that grows
 * each frame along a heading of its own, such as gravity. Then the heading turns and the
 * speed accelerates. The sprite routines add the velocity to the place.
 *
 * docs/screen-and-tasks.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    COSINES = 0x80eaba, SINES_DOWN = 0x80eb3a,

    /* Direct page. */
    VECTOR_X = 0x00, VECTOR_Y = 0x02, PRODUCT = 0x04, PRODUCT_HIGH = 0x05, FACTOR_ONE = 0x08,
    FACTOR_ONE_HIGH = 0x09, FACTOR_TWO = 0x0a, HEADING_OFFSET = 0x0c, QUARTER_SPEED = 0x0e,
    MOTION_X = 0x10, MOTION_Y = 0x12,

    /* Values. */
    SLOTS_END = 0x80, PRIORITY_SUSPENDED = 0x9999, SLOT_FREE = 0xffff,
};

static RecompReturn TaskSleep(CpuState *cpu);
static RecompReturn TaskServicesCopy(CpuState *cpu);
static RecompReturn TaskMotionVector(CpuState *cpu);
static RecompReturn MultiplyLowWord(CpuState *cpu);

/* $80:DF81: Free all 64 task slots, reset the lists of the scheduler and copy the task
 * services to work RAM. */
RecompReturn TasksReset(CpuState *cpu) {
    /* No active and no suspended task; the free list starts at slot 0. */
    LdxImm(cpu, 0xdf81, 0);
    StxAbs(cpu, 0xdf84, 0x1ed0);
    StxAbs(cpu, 0xdf87, 0x1ed2);
    StxAbs(cpu, 0xdf8a, NEXT_FREE_INDEX);
    StxAbs(cpu, 0xdf8d, NEXT_FREE_SLOT);
    StxAbs(cpu, 0xdf90, ACTIVE_COUNT);
    StxAbs(cpu, 0xdf93, SUSPENDED_COUNT);
    /* Free every slot, without callbacks. */
    SetAbs(cpu, 0xdf96, SCHEDULER_STATE, SLOT_FREE);
    do {
        StaAbsX(cpu, 0xdf9c, TASK_TYPE);
        StaAbsX(cpu, 0xdf9f, TASK_PRIORITY);
        StaAbsX(cpu, 0xdfa2, TASK_LIST_INDEX);
        StaAbsX(cpu, 0xdfa5, TASK_SUSPENDED_PRIORITY);
        StzAbsX(cpu, 0xdfa8, TASK_CALLBACK_PC);
        StzAbsX(cpu, 0xdfab, TASK_DRAW_PC);
        Inx(cpu, 0xdfae);
        Inx(cpu, 0xdfaf);
        CpxImm(cpu, 0xdfb0, SLOTS_END);
    } while (Bne(cpu, 0xdfb3));
    GUEST_CALL(JslBody(cpu, 0xdfb5, TaskServicesCopy));
    return Rtl(cpu, 0xdfb9);
}

/* $80:E05E: A = number of a task slot, 0 and up. Free it, as TaskFree does for a slot offset
 * in Y. No caller was found. */
static RecompReturn TaskFreeByNumber(CpuState *cpu) {
    AslA(cpu, 0xe05e);
    Tay(cpu, 0xe05f);
    return KdcHleTaskFree(cpu);
}

/* $80:E434: Jump to the long address in TASK_ENTRY: a task that starts or wakes, or one of
 * its callbacks. It returns to the caller of this routine. */
static RecompReturn TaskDispatch(CpuState *cpu) {
    return JmlAway(cpu, 0xe434, TASK_ENTRY);
}

/* $80:E437: A, low byte = value for TASK_ANIMATION of the running task; high byte = extra
 * frames to wait. Goes on in TaskSleep. No caller was found. */
static RecompReturn TaskPictureAndSleep(CpuState *cpu) {
    LdxDp(cpu, 0xe437, DP_TASK);
    Tay(cpu, 0xe439);
    AndImm(cpu, 0xe43a, 0xff);
    StaAbsX(cpu, 0xe43d, TASK_ANIMATION);
    Tya(cpu, 0xe440);
    AndImm(cpu, 0xe441, 0xff00);
    Xba(cpu, 0xe444);
    return TaskSleep(cpu);
}

/* $80:E445: A = extra frames to wait. The running task goes on after this call in the next
 * frame, or that many frames later. Takes the return address off the stack, so that this
 * returns to the scheduler. */
static RecompReturn TaskSleep(CpuState *cpu) {
    LdxDp(cpu, 0xe445, DP_TASK);
    StaAbsX(cpu, 0xe447, TASK_DELAY);
    /* The return address, plus 1, is where the task goes on. */
    Pla(cpu, 0xe44a);
    IncA(cpu, 0xe44b);
    StaAbsX(cpu, 0xe44c, TASK_RESUME_PC);
    Sep(cpu, 0xe44f, 0x20);
    Pla(cpu, 0xe451);
    StaAbsX(cpu, 0xe452, TASK_RESUME_BANK);
    Rep(cpu, 0xe455, 0x20);
    return Rtl(cpu, 0xe457);
}

/* $80:E458: Y = task. Take it out of the frame until it is resumed: keep its priority and
 * give it the mark of a suspended task. */
RecompReturn TaskSuspend(CpuState *cpu) {
    DecAbs(cpu, 0xe458, ACTIVE_COUNT);
    IncAbs(cpu, 0xe45b, SUSPENDED_COUNT);
    LdaAbsY(cpu, 0xe45e, TASK_PRIORITY);
    StaAbsY(cpu, 0xe461, TASK_SUSPENDED_PRIORITY);
    SetAbsY(cpu, 0xe464, TASK_PRIORITY, PRIORITY_SUSPENDED);
    return Rtl(cpu, 0xe46a);
}

/* $80:E67F: Copy the twelve short task services from $80:E732-$80:E96B to $1018, where every
 * bank can call them. */
static RecompReturn TaskServicesCopy(CpuState *cpu) {
    enum {
        /* Where each service lies in work RAM. */
        RAM_CLONE = 0x1018, RAM_SHOW_FRAME = 0x1030, RAM_PLACE = 0x105e, RAM_HEAD = 0x1084,
        RAM_RUN = 0x10a3, RAM_PULLED = 0x10c2, RAM_DRIFT = 0x10e7, RAM_MOVE_PULLED = 0x1104,
        RAM_HALT = 0x1151, RAM_MOVE = 0x116a, RAM_HEAD_PULLED = 0x119d, RAM_RUN_PULLED = 0x11d6,
    };
    /* Each service is copied by itself: length less 1, source, place. */
    LdaImm(cpu, 0xe67f, 0x17);
    LdxImm(cpu, 0xe682, (uint16_t)AT(ServiceClone));
    LdyImm(cpu, 0xe685, RAM_CLONE);
    Mvn(cpu, 0xe688, 0x80, 0x7e);
    LdaImm(cpu, 0xe68b, 0x2d);
    LdxImm(cpu, 0xe68e, (uint16_t)AT(ServiceShowFrame));
    LdyImm(cpu, 0xe691, RAM_SHOW_FRAME);
    Mvn(cpu, 0xe694, 0x80, 0x7e);
    LdaImm(cpu, 0xe697, 0x25);
    LdxImm(cpu, 0xe69a, (uint16_t)AT(ServicePlace));
    LdyImm(cpu, 0xe69d, RAM_PLACE);
    Mvn(cpu, 0xe6a0, 0x80, 0x7e);
    LdaImm(cpu, 0xe6a3, 0x1e);
    LdxImm(cpu, 0xe6a6, (uint16_t)AT(ServiceHead));
    LdyImm(cpu, 0xe6a9, RAM_HEAD);
    Mvn(cpu, 0xe6ac, 0x80, 0x7e);
    LdaImm(cpu, 0xe6af, 0x1e);
    LdxImm(cpu, 0xe6b2, (uint16_t)AT(ServiceRun));
    LdyImm(cpu, 0xe6b5, RAM_RUN);
    Mvn(cpu, 0xe6b8, 0x80, 0x7e);
    LdaImm(cpu, 0xe6bb, 0x24);
    LdxImm(cpu, 0xe6be, (uint16_t)AT(ServicePulled));
    LdyImm(cpu, 0xe6c1, RAM_PULLED);
    Mvn(cpu, 0xe6c4, 0x80, 0x7e);
    LdaImm(cpu, 0xe6c7, 0x1c);
    LdxImm(cpu, 0xe6ca, (uint16_t)AT(ServiceDrift));
    LdyImm(cpu, 0xe6cd, RAM_DRIFT);
    Mvn(cpu, 0xe6d0, 0x80, 0x7e);
    LdaImm(cpu, 0xe6d3, 0x4c);
    LdxImm(cpu, 0xe6d6, (uint16_t)AT(ServiceMovePulled));
    LdyImm(cpu, 0xe6d9, RAM_MOVE_PULLED);
    Mvn(cpu, 0xe6dc, 0x80, 0x7e);
    LdaImm(cpu, 0xe6df, 0x18);
    LdxImm(cpu, 0xe6e2, (uint16_t)AT(ServiceHalt));
    LdyImm(cpu, 0xe6e5, RAM_HALT);
    Mvn(cpu, 0xe6e8, 0x80, 0x7e);
    LdaImm(cpu, 0xe6eb, 0x32);
    LdxImm(cpu, 0xe6ee, (uint16_t)AT(ServiceMove));
    LdyImm(cpu, 0xe6f1, RAM_MOVE);
    Mvn(cpu, 0xe6f4, 0x80, 0x7e);
    LdaImm(cpu, 0xe6f7, 0x38);
    LdxImm(cpu, 0xe6fa, (uint16_t)AT(ServiceHeadPulled));
    LdyImm(cpu, 0xe6fd, RAM_HEAD_PULLED);
    Mvn(cpu, 0xe700, 0x80, 0x7e);
    LdaImm(cpu, 0xe703, 0x38);
    LdxImm(cpu, 0xe706, (uint16_t)AT(ServiceRunPulled));
    LdyImm(cpu, 0xe709, RAM_RUN_PULLED);
    Mvn(cpu, 0xe70c, 0x80, 0x7e);
    return Rtl(cpu, 0xe70f);
}

/* $80:E710: Y = task. Clear everything that the mover reads: heading, turn, speed,
 * acceleration, pull and drift; also TASK_LOOPS_A. */
RecompReturn TaskMotionClear(CpuState *cpu) {
    SetAbsY(cpu, 0xe710, TASK_DRIFT_X, 0);
    for (unsigned i = 0; i < 8; ++i)
        StaAbsY(cpu, (uint16_t)(0xe716 + 3 * i), (uint16_t)(TASK_DRIFT_Y + 128 * i));
    StaAbsY(cpu, 0xe72e, TASK_LOOPS_A);
    return Rtl(cpu, 0xe731);
}

/* $80:E96C: Y = task. Draw callback: take one step of the mover, then draw at a place on the
 * course. */
static RecompReturn TaskMotionDrawWorld(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xe96c, TaskMotionStep));
    return JmlBody(cpu, 0xe970, KdcHleSpriteDrawWorld);
}

/* $80:E974: Y = task. Draw callback: take one step of the mover, then draw at a place on the
 * screen. */
static RecompReturn TaskMotionDrawScreen(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xe974, TaskMotionStep));
    return JmlBody(cpu, 0xe978, KdcHleSpriteDrawScreen);
}

/* $80:E97C: Y = task. Make the task's velocity from heading and speed, drift and pull; then
 * turn, accelerate and pull harder for the next frame. Keeps Y. */
RecompReturn TaskMotionStep(CpuState *cpu) {
    /* Start with the speed along the heading. */
    StzDp(cpu, 0xe97c, MOTION_X);
    StzDp(cpu, 0xe97e, MOTION_Y);
    LdaAbsY(cpu, 0xe980, TASK_HEADING);
    Xba(cpu, 0xe983);
    AndImm(cpu, 0xe984, 0xff);
    Tax(cpu, 0xe987);
    LdaAbsY(cpu, 0xe988, TASK_SPEED);
    if (!Beq(cpu, 0xe98b)) {
        GUEST_CALL(JsrBody(cpu, 0xe98d, TaskMotionVector));
        LdaDp(cpu, 0xe990, VECTOR_X);
        StaDp(cpu, 0xe992, MOTION_X);
        LdaDp(cpu, 0xe994, VECTOR_Y);
        StaDp(cpu, 0xe996, MOTION_Y);
    }
    /* Turn and accelerate for the next frame. */
    LdaAbsY(cpu, 0xe998, TASK_HEADING);
    OraAbsY(cpu, 0xe99b, TASK_SPEED);
    if (!Beq(cpu, 0xe99e)) {
        LdaAbsY(cpu, 0xe9a0, TASK_HEADING);
        AddAbsY(cpu, 0xe9a3, TASK_TURN);
        StaAbsY(cpu, 0xe9a7, TASK_HEADING);
        LdaAbsY(cpu, 0xe9aa, TASK_SPEED);
        AddAbsY(cpu, 0xe9ad, TASK_ACCELERATION);
        StaAbsY(cpu, 0xe9b1, TASK_SPEED);
    }
    /* Add the drift. */
    LdaAbsY(cpu, 0xe9b4, TASK_DRIFT_X);
    OraAbsY(cpu, 0xe9b7, TASK_DRIFT_Y);
    if (!Beq(cpu, 0xe9ba)) {
        LdaAbsY(cpu, 0xe9bc, TASK_DRIFT_X);
        AddDp(cpu, 0xe9bf, MOTION_X);
        StaDp(cpu, 0xe9c2, MOTION_X);
        LdaAbsY(cpu, 0xe9c4, TASK_DRIFT_Y);
        AddDp(cpu, 0xe9c7, MOTION_Y);
        StaDp(cpu, 0xe9ca, MOTION_Y);
    }
    /* Add the pull, which grows by TASK_PULL each frame. */
    LdaAbsY(cpu, 0xe9cc, TASK_PULL);
    if (!Beq(cpu, 0xe9cf)) {
        LdaAbsY(cpu, 0xe9d1, TASK_PULL_HEADING);
        Xba(cpu, 0xe9d4);
        AndImm(cpu, 0xe9d5, 0xff);
        Tax(cpu, 0xe9d8);
        LdaAbsY(cpu, 0xe9d9, TASK_PULL_SPEED);
        GUEST_CALL(JsrBody(cpu, 0xe9dc, TaskMotionVector));
        LdaDp(cpu, 0xe9df, VECTOR_X);
        AddDp(cpu, 0xe9e1, MOTION_X);
        StaDp(cpu, 0xe9e4, MOTION_X);
        LdaDp(cpu, 0xe9e6, VECTOR_Y);
        AddDp(cpu, 0xe9e8, MOTION_Y);
        StaDp(cpu, 0xe9eb, MOTION_Y);
        LdaAbsY(cpu, 0xe9ed, TASK_PULL_SPEED);
        AddAbsY(cpu, 0xe9f0, TASK_PULL);
        StaAbsY(cpu, 0xe9f4, TASK_PULL_SPEED);
    }
    /* 8.8 to a word of whole pixels, with its sign, and a word of fraction. */
    LdaDp(cpu, 0xe9f7, MOTION_X);
    AndImm(cpu, 0xe9f9, 0xff);
    Xba(cpu, 0xe9fc);
    StaAbsY(cpu, 0xe9fd, TASK_VELOCITY_X_FRACTION);
    LdaDp(cpu, 0xea00, MOTION_X);
    AndImm(cpu, 0xea02, 0xff00);
    if (!Bpl(cpu, 0xea05)) OraImm(cpu, 0xea07, 0xff);
    Xba(cpu, 0xea0a);
    StaAbsY(cpu, 0xea0b, TASK_VELOCITY_X);
    /* The same down. */
    LdaDp(cpu, 0xea0e, MOTION_Y);
    AndImm(cpu, 0xea10, 0xff);
    Xba(cpu, 0xea13);
    StaAbsY(cpu, 0xea14, TASK_VELOCITY_Y_FRACTION);
    LdaDp(cpu, 0xea17, MOTION_Y);
    AndImm(cpu, 0xea19, 0xff00);
    if (!Bpl(cpu, 0xea1c)) OraImm(cpu, 0xea1e, 0xff);
    Xba(cpu, 0xea21);
    StaAbsY(cpu, 0xea22, TASK_VELOCITY_Y);
    return Rtl(cpu, 0xea25);
}

/* $80:EA26: X = heading (0-255), A = signed speed, 8.8. Returns VECTOR_X and VECTOR_Y, 8.8,
 * with Y down as on the screen. The speed counts in quarter pixels; the rest is dropped.
 * Keeps Y. */
static RecompReturn TaskMotionVector(CpuState *cpu) {
    Phy(cpu, 0xea26);
    StaDp(cpu, 0xea27, QUARTER_SPEED);
    /* Offset into the tables, and the speed in quarter pixels, with its sign. */
    Txa(cpu, 0xea29);
    AslA(cpu, 0xea2a);
    StaDp(cpu, 0xea2b, HEADING_OFFSET);
    LdaDp(cpu, 0xea2d, QUARTER_SPEED);
    if (!Bmi(cpu, 0xea2f)) {
        for (unsigned i = 0; i < 6; ++i)
            LsrA(cpu, (uint16_t)(0xea31 + i));
        Bra(cpu, 0xea37);
    } else {
        for (unsigned i = 0; i < 6; ++i) {
            Sec(cpu, (uint16_t)(0xea39 + 2 * i));
            RorA(cpu, (uint16_t)(0xea3a + 2 * i));
        }
    }
    StaDp(cpu, 0xea45, QUARTER_SPEED);
    /* Across: speed times cosine, back to 8.8. */
    Tay(cpu, 0xea47);
    LdxDp(cpu, 0xea48, HEADING_OFFSET);
    LdaLongX(cpu, 0xea4a, COSINES);
    GUEST_CALL(JsrBody(cpu, 0xea4e, MultiplyLowWord));
    if (!Bmi(cpu, 0xea51)) {
        LsrA(cpu, 0xea53);
        LsrA(cpu, 0xea54);
        Bra(cpu, 0xea55);
    } else {
        Sec(cpu, 0xea57);
        RorA(cpu, 0xea58);
        Sec(cpu, 0xea59);
        RorA(cpu, 0xea5a);
    }
    StaDp(cpu, 0xea5b, VECTOR_X);
    /* Down: the sine is negative for a heading that points up. */
    LdxDp(cpu, 0xea5d, HEADING_OFFSET);
    LdaLongX(cpu, 0xea5f, SINES_DOWN);
    LdyDp(cpu, 0xea63, QUARTER_SPEED);
    GUEST_CALL(JsrBody(cpu, 0xea65, MultiplyLowWord));
    if (!Bmi(cpu, 0xea68)) {
        LsrA(cpu, 0xea6a);
        LsrA(cpu, 0xea6b);
        Bra(cpu, 0xea6c);
    } else {
        Sec(cpu, 0xea6e);
        RorA(cpu, 0xea6f);
        Sec(cpu, 0xea70);
        RorA(cpu, 0xea71);
    }
    StaDp(cpu, 0xea72, VECTOR_Y);
    Ply(cpu, 0xea74);
    return Rts(cpu, 0xea75);
}

/* $80:EA76: Returns A = the low word of A times Y, from three products of the hardware
 * multiplier. Right for signed words too when the result fits. */
static RecompReturn MultiplyLowWord(CpuState *cpu) {
    /* Low byte times low byte. */
    StyDp(cpu, 0xea76, FACTOR_ONE);
    StaDp(cpu, 0xea78, FACTOR_TWO);
    StzDp(cpu, 0xea7a, PRODUCT + 2);
    LdaDp(cpu, 0xea7c, FACTOR_ONE_HIGH);
    Sep(cpu, 0xea7e, 0x20);
    Tya(cpu, 0xea80);
    Rep(cpu, 0xea81, 0x20);
    StaLong(cpu, 0xea83, WRMPYA);
    LdyDp(cpu, 0xea87, FACTOR_ONE_HIGH);
    Rep(cpu, 0xea89, 0x20);
    LdaLong(cpu, 0xea8b, RDMPYL);
    StaDp(cpu, 0xea8f, PRODUCT);
    /* High byte of the first times low byte of the second. */
    Tya(cpu, 0xea91);
    StaLong(cpu, 0xea92, WRMPYA);
    LdaDp(cpu, 0xea96, FACTOR_TWO);
    Sep(cpu, 0xea98, 0x20);
    LdaDp(cpu, 0xea9a, FACTOR_ONE);
    Rep(cpu, 0xea9c, 0x20);
    Tay(cpu, 0xea9e);
    LdaLong(cpu, 0xea9f, RDMPYL);
    AddDp(cpu, 0xeaa3, PRODUCT_HIGH);
    StaDp(cpu, 0xeaa6, PRODUCT_HIGH);
    /* Low byte of the first times high byte of the second. The product of the high bytes
     * does not reach the low word. */
    Tya(cpu, 0xeaa8);
    StaLong(cpu, 0xeaa9, WRMPYA);
    Nop(cpu, 0xeaad);
    LdaDp(cpu, 0xeaae, PRODUCT_HIGH);
    AddLong(cpu, 0xeab0, RDMPYL);
    StaDp(cpu, 0xeab5, PRODUCT_HIGH);
    LdaDp(cpu, 0xeab7, PRODUCT);
    return Rts(cpu, 0xeab9);
}

const KdcRoutine kdc_task_helpers_routines[] = {
    { 0x80df81, 3, 0, TasksReset, NULL },
    { 0x80e05e, 3, 0, TaskFreeByNumber, NULL },
    { 0x80e434, 0, 0, TaskDispatch, NULL },
    { 0x80e437, 3, 0, TaskPictureAndSleep, NULL },
    { 0x80e445, 3, 0, TaskSleep, NULL },
    { 0x80e458, 3, 0, TaskSuspend, NULL },
    { 0x80e67f, 3, 0, TaskServicesCopy, NULL },
    { 0x80e710, 3, 0, TaskMotionClear, NULL },
    { 0x80e96c, 3, 0, TaskMotionDrawWorld, NULL },
    { 0x80e974, 3, 0, TaskMotionDrawScreen, NULL },
    { 0x80e97c, 3, 0, TaskMotionStep, NULL },
    { 0x80ea26, 2, 0, TaskMotionVector, NULL },
    { 0x80ea76, 2, 0, MultiplyLowWord, NULL },
};
const unsigned kdc_task_helpers_routine_count =
    sizeof(kdc_task_helpers_routines) / sizeof(kdc_task_helpers_routines[0]);
