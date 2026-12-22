/* Two sprites attached to an enemy: the reward that rises from it
 * ($84:EFC1-$84:F04A) and its ground shadow ($85:9753-$85:977D). */
#include "decomp_enemy_effects.h"

#include "course_sprites.h"
#include "decomp_65816.h"
#include "decomp_sprite_submit.h"
#include "decomp_task_scheduler.h"

enum {
    TASK_DRAW_PC = 0x519c, TASK_DRAW_BANK = 0x521c,
    TASK_ENEMY = 0x531c,             /* slot offset of the enemy */
    SHADOW_SCREEN_BIAS = 0x5b9c, SHADOW_FACING = 0x591c, SHADOW_SIZE = 0x599c,
    TASK_SPRITE_BUCKET = 0x5e9c,
    TASK_X = 0x5f1c, TASK_Y = 0x5f9c,
    TASK_VELOCITY_X = 0x611c, TASK_VELOCITY_Y = 0x619c,
    TASK_VELOCITY_X_FRACTION = 0x621c, TASK_VELOCITY_Y_FRACTION = 0x629c,
    DP_CURRENT_SLOT = 0xd2, DP_LAYOUT = 0xc0,
};

/* ---- Reward -------------------------------------------------------------- */

/* Y = the task's slot at every step. Each step sets a vertical speed and ends at
 * its call to the wait primitive $80:E445 with A = frames to wait. That call
 * stays interpreted, because it discards the task's return address; the
 * scheduler later resumes the task at the next step. */
static RecompReturn SetSpeedAndWait(CpuState *cpu, uint16_t pc, uint16_t speed,
                                    uint16_t frames) {
    LdaImm(cpu, pc, 0);
    StaAbsY(cpu, (uint16_t)(pc + 0x3), TASK_VELOCITY_Y_FRACTION);
    LdaImm(cpu, (uint16_t)(pc + 0x6), speed);
    StaAbsY(cpu, (uint16_t)(pc + 0x9), TASK_VELOCITY_Y);
    LdaImm(cpu, (uint16_t)(pc + 0xc), frames);
    return GuestResumeOriginal(cpu, (uint16_t)(pc + 0xf));
}

/* $84:EFC1. Task entry: appear beside the enemy. */
static RecompReturn RewardRise(CpuState *cpu) {
    static const uint16_t kCleared[] = {
        TASK_VELOCITY_X, TASK_VELOCITY_Y, TASK_VELOCITY_X_FRACTION, TASK_VELOCITY_Y_FRACTION,
    };
    GuestBoundary(cpu, 0xefc1);
    KdcObserveSprites(cpu, 0x84efc1);
    if (!GuestNative16(cpu)) return GuestDecline(cpu, 0xefc1);
    LdaImm(cpu, 0xefc1, 0);
    for (unsigned i = 0; i < 4; ++i)
        StaAbsY(cpu, (uint16_t)(0xefc4 + 3 * i), kCleared[i]);
    LdxAbsY(cpu, 0xefd0, TASK_ENEMY);
    LdaAbsX(cpu, 0xefd3, TASK_X);
    Clc(cpu, 0xefd6);
    AdcImm(cpu, 0xefd7, 0x21);
    StaAbsY(cpu, 0xefda, TASK_X);
    LdaAbsX(cpu, 0xefdd, TASK_Y);
    Clc(cpu, 0xefe0);
    AdcImm(cpu, 0xefe1, (uint16_t)-10);
    StaAbsY(cpu, 0xefe4, TASK_Y);
    LdaImm(cpu, 0xefe7, 0);
    StaAbsY(cpu, 0xefea, TASK_SPRITE_BUCKET);
    LdaImm(cpu, 0xefed, 0xf04b);
    StaAbsY(cpu, 0xeff0, TASK_DRAW_PC);
    LdaImm(cpu, 0xeff3, 0x84);
    StaAbsY(cpu, 0xeff6, TASK_DRAW_BANK);
    return SetSpeedAndWait(cpu, 0xeff9, (uint16_t)-3, 3);
}

static RecompReturn RewardSlow(CpuState *cpu) {
    return SetSpeedAndWait(cpu, 0xf00c, (uint16_t)-2, 3);
}
static RecompReturn RewardSettle(CpuState *cpu) {
    return SetSpeedAndWait(cpu, 0xf01f, (uint16_t)-1, 3);
}
static RecompReturn RewardHold(CpuState *cpu) {
    return SetSpeedAndWait(cpu, 0xf032, 0, 55);
}
static RecompReturn RewardEnd(CpuState *cpu) {
    LdyDp(cpu, 0xf045, DP_CURRENT_SLOT);
    JmpLong(cpu, 0xf047, 0x80);
    return KdcHleTaskFree(cpu);
}

/* ---- Shadow -------------------------------------------------------------- */

/* $85:977A. A = queue bucket, X/Y = course position, layout in $C0. */
static RecompReturn EnemyShadowSubmit(CpuState *cpu) {
    GuestBoundary(cpu, 0x977a);
    KdcObserveProjection(cpu, 0x85977a);
    if (!GuestNative16(cpu)) return GuestDecline(cpu, 0x977a);
    JmpLong(cpu, 0x977a, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $85:9753. X = the size's layout, Y = the biased screen row. */
static RecompReturn EnemyShadow(CpuState *cpu) {
    enum { SHADOW_LAYOUTS = 0x8597ae, SHADOW_OFFSETS = 0x85977e };
    LdyDp(cpu, 0x9753, DP_CURRENT_SLOT);
    LdaAbsY(cpu, 0x9755, SHADOW_SIZE);
    AslA(cpu, 0x9758);
    Tax(cpu, 0x9759);
    LdaLongX(cpu, 0x975a, SHADOW_LAYOUTS);
    StaDp(cpu, 0x975e, DP_LAYOUT);
    LdaAbsY(cpu, 0x9760, SHADOW_FACING);
    AslA(cpu, 0x9763);
    Tax(cpu, 0x9764);
    LdaAbsY(cpu, 0x9765, SHADOW_SCREEN_BIAS);
    Clc(cpu, 0x9768);
    AdcLongX(cpu, 0x9769, SHADOW_OFFSETS);
    Tax(cpu, 0x976d);
    LdaAbsY(cpu, 0x976e, TASK_X);
    Clc(cpu, 0x9771);
    AdcImm(cpu, 0x9772, 0x20);
    Txy(cpu, 0x9775);
    Tax(cpu, 0x9776);
    LdaImm(cpu, 0x9777, 8);
    return EnemyShadowSubmit(cpu);
}

RecompReturn KdcHleRewardRise(CpuState *cpu) {
    return GuestContinue(cpu, 0xefc1, RewardRise);
}
RecompReturn KdcHleRewardSlow(CpuState *cpu) {
    if (!GuestNative16(cpu)) return GuestDecline(cpu, 0xf00c);
    return GuestContinue(cpu, 0xf00c, RewardSlow);
}
RecompReturn KdcHleRewardSettle(CpuState *cpu) {
    if (!GuestNative16(cpu)) return GuestDecline(cpu, 0xf01f);
    return GuestContinue(cpu, 0xf01f, RewardSettle);
}
RecompReturn KdcHleRewardHold(CpuState *cpu) {
    if (!GuestNative16(cpu)) return GuestDecline(cpu, 0xf032);
    return GuestContinue(cpu, 0xf032, RewardHold);
}
RecompReturn KdcHleRewardEnd(CpuState *cpu) {
    if (!GuestNative16(cpu)) return GuestDecline(cpu, 0xf045);
    return GuestContinue(cpu, 0xf045, RewardEnd);
}

RecompReturn KdcHleEnemyShadow(CpuState *cpu) {
    return GuestEnter(cpu, 0x9753, 3, GuestNative16(cpu), EnemyShadow);
}
RecompReturn KdcHleEnemyShadowSubmit(CpuState *cpu) {
    return GuestContinue(cpu, 0x977a, EnemyShadowSubmit);
}
