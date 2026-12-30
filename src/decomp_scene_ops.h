#ifndef KDC_DECOMP_SCENE_OPS_H
#define KDC_DECOMP_SCENE_OPS_H

/* Vocabulary for tasks and scenes: routines that wait, on top of the one-helper-
 * per-instruction layer in decomp_65816.h.
 *
 * A wait gives the processor to other tasks or to the next frame, which C below a
 * C caller cannot do. Such a call pushes the original return frame and leaves C;
 * the interpreter's scheduler takes over and enters the routine again at the
 * return address. GUEST_RESUMABLE opens a body that can start there: each wait
 * holds the `case` of its return address. The unit's KdcRoutine table lists them.
 *
 * Helpers for several instructions state the PC of the first one. All assume 16-bit
 * registers, as every caller has them. */

#include "decomp_65816.h"
#include "decomp_scene_memory.h"
#include "decomp_task_scheduler.h"

/* One routine that jumps, calls and resumes can enter. */
typedef struct KdcRoutine {
    uint32_t pc;
    uint8_t frame_size;          /* bytes its return pops; 0: the C always leaves before one */
    uint8_t status;              /* CPU_P_M and CPU_P_X as they are on entry */
    GuestBody body;
    const uint32_t *resume;      /* return addresses of its waits, 0 at the end */
} KdcRoutine;
/* A return address where M and X are both clear is written as it is. */
#define RESUMES(...) ((const uint32_t[]){ __VA_ARGS__, 0 })
#define WITH_STATUS(pc, status) ((uint32_t)(status) << 16 | (pc))
static inline uint16_t ResumePc(uint32_t resume) { return (uint16_t)resume; }
static inline uint8_t ResumeStatus(uint32_t resume) { return (uint8_t)(resume >> 16); }

static inline uint16_t GuestTakeResume(void) {
    uint16_t at = g_guest_resume_pc;
    g_guest_resume_pc = 0;
    return at;
}
#define GUEST_RESUMABLE switch (GuestTakeResume()) default:

/* ---- Leaving C ------------------------------------------------------------- */

/* Continue at `target` in the program bank, which a jump has set already. */
static inline RecompReturn JumpAway(CpuState *cpu, uint32_t target) {
    return GuestResumeOriginal(cpu, (uint16_t)target);
}
/* JMP long. `target` is used twice: pass a constant, as AT(Routine). */
#define JmlTo(cpu, pc, target) \
    (JmpLong(cpu, pc, (uint8_t)((uint32_t)(target) >> 16)), JumpAway(cpu, target))
#define JSL_AWAY(pc, target) \
    PushLongFrame(cpu, pc, (uint8_t)((uint32_t)(target) >> 16)); \
    return JumpAway(cpu, target); \
    case (uint16_t)((pc) + 4): (void)0
#define JSR_AWAY(pc, target) \
    PushNearFrame(cpu, pc); \
    return JumpAway(cpu, target); \
    case (uint16_t)((pc) + 3): (void)0

/* JSR (table,X) */
static inline uint16_t JsrTableTarget(CpuState *cpu, uint16_t pc, uint16_t table) {
    uint16_t target = 0;
    GUEST_OP(0xfc, uint32_t bank = (uint32_t)cpu->PB << 16;
             uint16_t slot = (uint16_t)(table + cpu->X);
             PushWord(cpu, (uint16_t)(pc + 2));
             target = BusRead(cpu, bank | slot);
             target |= (uint16_t)(BusRead(cpu, bank | (uint16_t)(slot + 1)) << 8));
    return target;
}
#define JSR_TABLE_AWAY(pc, table) \
    return GuestResumeOriginal(cpu, JsrTableTarget(cpu, pc, table)); \
    case (uint16_t)((pc) + 3): (void)0

static inline RecompReturn JmpTableAway(CpuState *cpu, uint16_t pc, uint16_t table) {
    return GuestResumeOriginal(cpu, JmpTableX(cpu, pc, table));
}
static inline RecompReturn JmpAway(CpuState *cpu, uint16_t pc, uint16_t pointer) {
    return GuestResumeOriginal(cpu, JmpInd(cpu, pc, pointer));
}
static inline RecompReturn JmlAway(CpuState *cpu, uint16_t pc, uint16_t pointer) {
    uint32_t target = JmlInd(cpu, pc, pointer);
    cpu->PB = (uint8_t)(target >> 16);
    return GuestResumeOriginal(cpu, (uint16_t)target);
}

/* A branch to itself, where the program has met a state it does not expect. */
static inline RecompReturn Halt(CpuState *cpu, uint16_t pc) {
    for (;;) Bra(cpu, pc);           /* left at the next frame's deadline */
    return RECOMP_RETURN_NORMAL;
}

/* ---- Frequent pairs --------------------------------------------------------- */

#define SCENE_SET(Name) \
    static inline void Set##Name(CpuState *cpu, uint16_t pc, uint16_t a, uint16_t v) { \
        LdaImm(cpu, pc, v); \
        Sta##Name(cpu, (uint16_t)(pc + 3), a); }
SCENE_SET(Abs)
SCENE_SET(AbsX)
SCENE_SET(AbsY)
static inline void SetDp(CpuState *cpu, uint16_t pc, uint8_t d, uint16_t v) {
    LdaImm(cpu, pc, v);
    StaDp(cpu, (uint16_t)(pc + 3), d);
}

/* CLC, ADC and SEC, SBC */
#define SCENE_SUM(Mode, type) \
    static inline void Add##Mode(CpuState *cpu, uint16_t pc, type v) { \
        Clc(cpu, pc); \
        Adc##Mode(cpu, (uint16_t)(pc + 1), v); } \
    static inline void Sub##Mode(CpuState *cpu, uint16_t pc, type v) { \
        Sec(cpu, pc); \
        Sbc##Mode(cpu, (uint16_t)(pc + 1), v); }
SCENE_SUM(Imm, uint16_t)
SCENE_SUM(Dp, uint8_t)
SCENE_SUM(Abs, uint16_t)
SCENE_SUM(AbsX, uint16_t)
SCENE_SUM(AbsY, uint16_t)
SCENE_SUM(Long, uint32_t)
SCENE_SUM(LongX, uint32_t)

/* A = table[A], words */
static inline void LdaWordTable(CpuState *cpu, uint16_t pc, uint32_t table) {
    AslA(cpu, pc);
    Tax(cpu, (uint16_t)(pc + 1));
    LdaLongX(cpu, (uint16_t)(pc + 2), table);
}

/* ---- Tasks ------------------------------------------------------------------ */

/* Y (and X, where a helper says so) is the task's slot. */
static inline void SceneSetPointer(CpuState *cpu, uint16_t pc, uint32_t target,
                                   uint16_t word, uint16_t bank) {
    SetAbsY(cpu, pc, word, (uint16_t)target);
    SetAbsY(cpu, (uint16_t)(pc + 6), bank, (uint16_t)(target >> 16));
}
static inline void SceneSetPointerX(CpuState *cpu, uint16_t pc, uint32_t target,
                                    uint16_t word, uint16_t bank) {
    SetAbsX(cpu, pc, word, (uint16_t)target);
    SetAbsX(cpu, (uint16_t)(pc + 6), bank, (uint16_t)(target >> 16));
}
#define SetTaskUpdate(cpu, pc, target) SceneSetPointer(cpu, pc, target, TASK_CALLBACK_PC, TASK_CALLBACK_BANK)
#define SetTaskDraw(cpu, pc, target) SceneSetPointer(cpu, pc, target, TASK_DRAW_PC, TASK_DRAW_BANK)
#define SetTaskReturn(cpu, pc, target) SceneSetPointer(cpu, pc, target, TASK_RETURN_PC, TASK_RETURN_BANK)
#define SetTaskResume(cpu, pc, target) SceneSetPointer(cpu, pc, target, TASK_RESUME_PC, TASK_RESUME_BANK)
#define SetTaskUpdateX(cpu, pc, target) SceneSetPointerX(cpu, pc, target, TASK_CALLBACK_PC, TASK_CALLBACK_BANK)
#define SetTaskDrawX(cpu, pc, target) SceneSetPointerX(cpu, pc, target, TASK_DRAW_PC, TASK_DRAW_BANK)
#define SetTaskReturnX(cpu, pc, target) SceneSetPointerX(cpu, pc, target, TASK_RETURN_PC, TASK_RETURN_BANK)
#define SetTaskResumeX(cpu, pc, target) SceneSetPointerX(cpu, pc, target, TASK_RESUME_PC, TASK_RESUME_BANK)

/* The code of a part of `Routine` other than its start. */
#define WITHIN(Routine, place) SAME_BANK(AT_##Routine, place)
#define SAME_BANK(address, place) (((uint32_t)(address) & 0xff0000u) | (uint16_t)(place))
/* The task goes on, when the pictures it plays are over, behind the jump to the player that
 * follows this pair of stores: the next lines of `Routine`, with that jump's address plus 4. */
#define SetTaskReturnBehindJump(cpu, pc, Routine) \
    SetTaskReturn(cpu, pc, SAME_BANK(AT_##Routine, (pc) + 16))
#define SetTaskReturnBehindJumpX(cpu, pc, Routine) \
    SetTaskReturnX(cpu, pc, SAME_BANK(AT_##Routine, (pc) + 16))
/* The task has no more to do of its own: whenever it wakes it goes back to the sleep in
 * front of these stores. Its picture, movement and callback go on. */
#define SetTaskResumeHere(cpu, pc, Routine) \
    SetTaskResume(cpu, pc, SAME_BANK(AT_##Routine, (pc) - 8))
#define SetTaskResumeHereX(cpu, pc, Routine) \
    SetTaskResumeX(cpu, pc, SAME_BANK(AT_##Routine, (pc) - 8))

/* Let the other tasks run and continue after `frames` frames (0: the next one). */
#define SLEEP(pc, frames) \
    LdaImm(cpu, pc, frames); \
    JSL_AWAY((pc) + 3, AT(TaskSleep))

/* TYX, INC or DEC field,X */
static inline void IncTask(CpuState *cpu, uint16_t pc, uint16_t field) {
    Tyx(cpu, pc);
    IncAbsX(cpu, (uint16_t)(pc + 1), field);
}
static inline void DecTask(CpuState *cpu, uint16_t pc, uint16_t field) {
    Tyx(cpu, pc);
    DecAbsX(cpu, (uint16_t)(pc + 1), field);
}

/* The return value is that of the call at the end. */
static inline RecompReturn CreateTask(CpuState *cpu, uint16_t pc, uint16_t type) {
    LdaImm(cpu, pc, type);
    return JslGuest(cpu, (uint16_t)(pc + 3), AT(KdcHleTaskCreate));
}
#define SCENE_CALL3(Name, target) \
    static inline RecompReturn Name(CpuState *cpu, uint16_t pc, uint16_t a, uint16_t x, \
                                    uint16_t y) { \
        LdaImm(cpu, pc, a); \
        LdxImm(cpu, (uint16_t)(pc + 3), x); \
        LdyImm(cpu, (uint16_t)(pc + 6), y); \
        return JslGuest(cpu, (uint16_t)(pc + 9), target); }
SCENE_CALL3(CreateTaskAt, AT(KdcHleTaskCreateWorld))                 /* type, course X, course Y */
SCENE_CALL3(CreateFlippedTask, AT(KdcHleTaskCreateWorldFlipped))
SCENE_CALL3(CreateScreenTask, AT(KdcHleTaskCreateScreen))             /* type, screen X, screen Y */
SCENE_CALL3(CopyPalette, AT(KdcHlePaletteCopy))                  /* source, first color, bytes */

/* ---- Graphics and sound ------------------------------------------------------ */

static inline RecompReturn QueueUpload(CpuState *cpu, uint16_t pc, uint16_t list) {
    LdaImm(cpu, pc, list);
    return JslGuest(cpu, (uint16_t)(pc + 3), AT(KdcHleUploadListQueue));
}
static inline RecompReturn PlaySound(CpuState *cpu, uint16_t pc, uint16_t effect) {
    LdaImm(cpu, pc, effect);
    return JslGuest(cpu, (uint16_t)(pc + 3), AT(KdcHleSoundEffectPlay));
}
static inline RecompReturn PlayMusic(CpuState *cpu, uint16_t pc, uint16_t song) {
    LdaImm(cpu, pc, song);
    return JslGuest(cpu, (uint16_t)(pc + 3), AT(KdcHleMusicPlay));
}

/* ---- Task services ------------------------------------------------------------ */

/* The boot code copies $80:E732-$E96B to $1018, so that every bank can call these
 * with JSR. Their operands follow the call in the ROM; each service reads them and
 * returns behind them. The arguments here document those bytes, C does not use them.
 *
 * Most set how the mover ($80:E97C) makes the task's velocity each frame: a heading (256
 * steps in a circle, 0 right, $40 up) that turns, a speed along it that accelerates, a pull
 * such as gravity that adds up in a direction of its own, and a constant drift. */
extern GuestBody const kdc_task_service_bodies[];
enum { SERVICE_CLONE, SERVICE_SHOW_FRAME, SERVICE_PLACE, SERVICE_HEAD, SERVICE_RUN,
       SERVICE_PULLED, SERVICE_DRIFT, SERVICE_MOVE_PULLED, SERVICE_HALT,
       SERVICE_MOVE, SERVICE_HEAD_PULLED, SERVICE_RUN_PULLED };
#define TASK_SERVICE(pc, service) \
    GUEST_CALL(JsrBody(cpu, pc, kdc_task_service_bodies[service]))
#define TASK_CLONE(pc, number)          TASK_SERVICE(pc, SERVICE_CLONE)
#define TASK_PLACE(pc, x, y)            TASK_SERVICE(pc, SERVICE_PLACE)
#define TASK_HEAD(pc, heading, turn)    TASK_SERVICE(pc, SERVICE_HEAD)
#define TASK_RUN(pc, speed, acceleration) TASK_SERVICE(pc, SERVICE_RUN)
#define TASK_PULLED(pc, heading, pull)  TASK_SERVICE(pc, SERVICE_PULLED)
#define TASK_DRIFT(pc, x, y)            TASK_SERVICE(pc, SERVICE_DRIFT)
#define TASK_MOVE(pc, heading, turn, speed, acceleration) TASK_SERVICE(pc, SERVICE_MOVE)
#define TASK_MOVE_PULLED(pc, heading, turn, speed, acceleration, pull_heading, pull) \
    TASK_SERVICE(pc, SERVICE_MOVE_PULLED)
#define TASK_HEAD_PULLED(pc, heading, turn, pull_heading, pull) \
    TASK_SERVICE(pc, SERVICE_HEAD_PULLED)
#define TASK_RUN_PULLED(pc, speed, acceleration, pull_heading, pull) \
    TASK_SERVICE(pc, SERVICE_RUN_PULLED)
/* Heading, speed and pull off; a drift stays. */
#define TASK_HALT(pc)                   TASK_SERVICE(pc, SERVICE_HALT)
/* Show one picture for `frames` frames, while other tasks run. */
#define SHOW_FRAME(pc, picture, frames) \
    PushNearFrame(cpu, pc); \
    return GuestResumeOriginal(cpu, 0x1030); \
    case (uint16_t)((pc) + 5): (void)0

#endif
