/* Task services, $80:E732-$80:E749 and $80:E78D-$80:E96B.
 *
 * The boot code copies them to $1018-$120E, where a JSR reaches them from every bank with
 * task code. Each takes its operands from the bytes behind the call and returns behind
 * those, so a script of movements reads like a table. The PCs are those in RAM, where the
 * processor fetches the code. Y is the slot of the task that is set up.
 *
 * ShowFrame and Clone act on the running task. Place sets a position. The others set what
 * TaskMotionStep ($80:E97C) makes a velocity of each frame: a heading that turns, a speed
 * that accelerates, a pull and a drift. docs/screen-and-tasks.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum { OPERANDS = 0xbc, OPERANDS_BANK = 0xbe, NO_PICTURE = 0xff };

#define TASK_CLONE_CREATE 0x80e74au

/* 14 bytes at the start of a service: point $BC at the operands and move the return address
 * behind them. An RTS adds one, so `last` is the number of operand bytes less one. */
static void OperandsOpen(CpuState *cpu, uint16_t pc, uint16_t last) {
    Pla(cpu, pc);
    IncA(cpu, (uint16_t)(pc + 1));
    StaDp(cpu, (uint16_t)(pc + 2), OPERANDS);
    AddImm(cpu, (uint16_t)(pc + 4), last);
    Pha(cpu, (uint16_t)(pc + 8));
    Phk(cpu, (uint16_t)(pc + 9));
    Phk(cpu, (uint16_t)(pc + 10));
    Pla(cpu, (uint16_t)(pc + 11));
    StaDp(cpu, (uint16_t)(pc + 12), OPERANDS_BANK);
}

/* 4 bytes: step over a word. */
static void OperandSkip(CpuState *cpu, uint16_t pc) {
    IncDp(cpu, pc, OPERANDS);
    IncDp(cpu, (uint16_t)(pc + 2), OPERANDS);
}

/* 5 bytes: a word operand to `field`. */
static void OperandWord(CpuState *cpu, uint16_t pc, uint16_t field) {
    LdaDpLong(cpu, pc, OPERANDS);
    StaAbsY(cpu, (uint16_t)(pc + 2), field);
}

/* 16 bytes: a byte operand to the high byte of `field`, then a word that is added to it
 * each frame to `step`. */
static void OperandPair(CpuState *cpu, uint16_t pc, uint16_t field, uint16_t step) {
    LdaDpLong(cpu, pc, OPERANDS);
    AndImm(cpu, (uint16_t)(pc + 2), 0xff);
    Xba(cpu, (uint16_t)(pc + 5));
    StaAbsY(cpu, (uint16_t)(pc + 6), field);
    IncDp(cpu, (uint16_t)(pc + 9), OPERANDS);
    OperandWord(cpu, (uint16_t)(pc + 11), step);
}
#define HEADING_PAIR(pc) OperandPair(cpu, pc, TASK_HEADING, TASK_TURN)
#define SPEED_PAIR(pc) OperandPair(cpu, pc, TASK_SPEED, TASK_ACCELERATION)
#define PULL_PAIR(pc) OperandPair(cpu, pc, TASK_PULL_HEADING, TASK_PULL)

/* 6 bytes: a pull starts from rest. */
static void PullFromRest(CpuState *cpu, uint16_t pc) { SetAbsY(cpu, pc, TASK_PULL_SPEED, 0); }

/* $80:E732, at $1018. Clone the running task. Operand: the clone's number. */
static RecompReturn ServiceClone(CpuState *cpu) {
    OperandsOpen(cpu, 0x1018, 0);
    LdaDpLong(cpu, 0x1026, OPERANDS);
    AndImm(cpu, 0x1028, 0xff);
    GUEST_CALL(JslGuest(cpu, 0x102b, TASK_CLONE_CREATE));
    return Rts(cpu, 0x102f);
}

/* $80:E78D, at $1030. Show a picture ($FF: none), then sleep. Operands: picture, frames.
 * The task continues behind them; the RTL returns to the scheduler that ran it. */
static RecompReturn ServiceShowFrame(CpuState *cpu) {
    LdxDp(cpu, 0x1030, DP_TASK);
    Pla(cpu, 0x1032);
    IncA(cpu, 0x1033);
    StaDp(cpu, 0x1034, OPERANDS);
    IncA(cpu, 0x1036);
    IncA(cpu, 0x1037);
    StaAbsX(cpu, 0x1038, TASK_RESUME_PC);
    Phk(cpu, 0x103b);
    Phk(cpu, 0x103c);
    Pla(cpu, 0x103d);
    StaDp(cpu, 0x103e, OPERANDS_BANK);
    StaAbsX(cpu, 0x1040, TASK_RESUME_BANK);
    LdaDpLong(cpu, 0x1043, OPERANDS);
    AndImm(cpu, 0x1045, 0xff);
    CmpImm(cpu, 0x1048, NO_PICTURE);
    if (!Bne(cpu, 0x104b)) LdaImm(cpu, 0x104d, 0xffff);
    StaAbsX(cpu, 0x1050, TASK_ANIMATION);
    IncDp(cpu, 0x1053, OPERANDS);
    LdaDpLong(cpu, 0x1055, OPERANDS);
    AndImm(cpu, 0x1057, 0xff);
    StaAbsX(cpu, 0x105a, TASK_DELAY);
    return Rtl(cpu, 0x105d);
}

/* $80:E7BB, at $105E. Operands: X, Y. Clears the fractions. */
static RecompReturn ServicePlace(CpuState *cpu) {
    OperandsOpen(cpu, 0x105e, 3);
    OperandWord(cpu, 0x106c, TASK_X);
    OperandSkip(cpu, 0x1071);
    OperandWord(cpu, 0x1075, TASK_Y);
    SetAbsY(cpu, 0x107a, TASK_X_FRACTION, 0);
    StaAbsY(cpu, 0x1080, TASK_Y_FRACTION);
    return Rts(cpu, 0x1083);
}

/* $80:E7E1, at $1084. Operands: heading, turn. */
static RecompReturn ServiceHead(CpuState *cpu) {
    OperandsOpen(cpu, 0x1084, 2);
    HEADING_PAIR(0x1092);
    return Rts(cpu, 0x10a2);
}

/* $80:E800, at $10A3. Operands: speed, acceleration. */
static RecompReturn ServiceRun(CpuState *cpu) {
    OperandsOpen(cpu, 0x10a3, 2);
    SPEED_PAIR(0x10b1);
    return Rts(cpu, 0x10c1);
}

/* $80:E81F, at $10C2. Operands: heading of the pull, pull. */
static RecompReturn ServicePulled(CpuState *cpu) {
    OperandsOpen(cpu, 0x10c2, 2);
    PULL_PAIR(0x10d0);
    PullFromRest(cpu, 0x10e0);
    return Rts(cpu, 0x10e6);
}

/* $80:E844, at $10E7. Operands: X and Y of a constant velocity. Some task types keep words
 * of their own there. */
static RecompReturn ServiceDrift(CpuState *cpu) {
    OperandsOpen(cpu, 0x10e7, 3);
    OperandWord(cpu, 0x10f5, TASK_DRIFT_X);
    OperandSkip(cpu, 0x10fa);
    OperandWord(cpu, 0x10fe, TASK_DRIFT_Y);
    return Rts(cpu, 0x1103);
}

/* $80:E861, at $1104. Operands: those of Head, Run and Pulled. */
static RecompReturn ServiceMovePulled(CpuState *cpu) {
    OperandsOpen(cpu, 0x1104, 8);
    HEADING_PAIR(0x1112);
    OperandSkip(cpu, 0x1122);
    SPEED_PAIR(0x1126);
    OperandSkip(cpu, 0x1136);
    PULL_PAIR(0x113a);
    PullFromRest(cpu, 0x114a);
    return Rts(cpu, 0x1150);
}

/* $80:E8AE, at $1151. No heading, speed or pull. A drift stays. */
static RecompReturn ServiceHalt(CpuState *cpu) {
    SetAbsY(cpu, 0x1151, TASK_HEADING, 0);
    StaAbsY(cpu, 0x1157, TASK_TURN);
    StaAbsY(cpu, 0x115a, TASK_SPEED);
    StaAbsY(cpu, 0x115d, TASK_ACCELERATION);
    StaAbsY(cpu, 0x1160, TASK_PULL_HEADING);
    StaAbsY(cpu, 0x1163, TASK_PULL);
    StaAbsY(cpu, 0x1166, TASK_PULL_SPEED);
    return Rts(cpu, 0x1169);
}

/* $80:E8C7, at $116A. Operands: those of Head and Run. */
static RecompReturn ServiceMove(CpuState *cpu) {
    OperandsOpen(cpu, 0x116a, 5);
    HEADING_PAIR(0x1178);
    OperandSkip(cpu, 0x1188);
    SPEED_PAIR(0x118c);
    return Rts(cpu, 0x119c);
}

/* $80:E8FA, at $119D. Operands: those of Head and Pulled. */
static RecompReturn ServiceHeadPulled(CpuState *cpu) {
    OperandsOpen(cpu, 0x119d, 5);
    HEADING_PAIR(0x11ab);
    OperandSkip(cpu, 0x11bb);
    PULL_PAIR(0x11bf);
    PullFromRest(cpu, 0x11cf);
    return Rts(cpu, 0x11d5);
}

/* $80:E933, at $11D6. Operands: those of Run and Pulled. */
static RecompReturn ServiceRunPulled(CpuState *cpu) {
    OperandsOpen(cpu, 0x11d6, 5);
    SPEED_PAIR(0x11e4);
    OperandSkip(cpu, 0x11f4);
    PULL_PAIR(0x11f8);
    PullFromRest(cpu, 0x1208);
    return Rts(cpu, 0x120e);
}

/* In the order of the SERVICE_ constants in decomp_scene_ops.h: PC in ROM, PC in RAM, bytes
 * that the return pops, routine. tools/scene_lifter reads this list. */
#define SERVICES(SERVICE, bank) \
    SERVICE(bank, 0x80e732, 0x1018, 2, ServiceClone) \
    SERVICE(bank, 0x80e78d, 0x1030, 3, ServiceShowFrame) \
    SERVICE(bank, 0x80e7bb, 0x105e, 2, ServicePlace) \
    SERVICE(bank, 0x80e7e1, 0x1084, 2, ServiceHead) \
    SERVICE(bank, 0x80e800, 0x10a3, 2, ServiceRun) \
    SERVICE(bank, 0x80e81f, 0x10c2, 2, ServicePulled) \
    SERVICE(bank, 0x80e844, 0x10e7, 2, ServiceDrift) \
    SERVICE(bank, 0x80e861, 0x1104, 2, ServiceMovePulled) \
    SERVICE(bank, 0x80e8ae, 0x1151, 2, ServiceHalt) \
    SERVICE(bank, 0x80e8c7, 0x116a, 2, ServiceMove) \
    SERVICE(bank, 0x80e8fa, 0x119d, 2, ServiceHeadPulled) \
    SERVICE(bank, 0x80e933, 0x11d6, 2, ServiceRunPulled)

#define SERVICE_BODY(bank, rom, ram, frame, body) body,
GuestBody const kdc_task_service_bodies[] = { SERVICES(SERVICE_BODY, 0) };

/* RAM is visible in every bank; tasks run in these four. */
#define SERVICE_ROW(bank, rom, ram, frame, body) { (bank) << 16 | (ram), frame, 0, body, NULL },
const KdcRoutine kdc_task_services_routines[] = {
    SERVICES(SERVICE_ROW, 0x83u) SERVICES(SERVICE_ROW, 0x84u)
    SERVICES(SERVICE_ROW, 0x85u) SERVICES(SERVICE_ROW, 0x86u)
};
const unsigned kdc_task_services_routine_count =
    sizeof(kdc_task_services_routines) / sizeof(kdc_task_services_routines[0]);
