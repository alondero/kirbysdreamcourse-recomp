#include "decomp_sprite_submit.h"

#include <stdint.h>

#include "decomp_guest.h"
#include "course_sprites.h"
#include "decomp_sprite_queue.h"
#include "snes/snes.h"
#include "snes/snes_cycles.h"

extern Snes *g_snes;

static void SetNZ16(CpuState *cpu, uint16 value) {
    cpu->P = (uint8)((cpu->P & ~(CPU_P_N | CPU_P_Z)) |
                     (value == 0 ? CPU_P_Z : 0) |
                     (value & 0x8000 ? CPU_P_N : 0));
    cpu_p_to_mirrors(cpu);
}

#include "decomp_sprite_queue_ops.h"
#include "decomp_sprite_submit_support.h"
#include "decomp_scene_memory.h"

enum {
    LAYOUT_BANK = 0x9e,

    /* Direct page. */
    DP_LAYOUT = 0xc0, DP_SCREEN_X = 0xc2,         /* arguments of the sprite queue */
    DP_BUCKET = 0xdc, DP_PICTURES = 0xdc,
    DP_LAYOUT_POINTER = 0xde,
    DP_ACTOR_LAYOUT = 0xe6,
};

static int NativeBinary16(CpuState *cpu) {
    return !cpu->emulation && !cpu->_flag_D && !cpu->m_flag && !cpu->x_flag;
}

/* Yield first: a yield after observing would resume at this PC, whose recovered
 * entry observes again. Observe before choosing between C and the original. */
static void Observe(CpuState *cpu, uint16 pc) {
    SpriteSubmitInstructionBoundary(cpu, pc);
    KdcObserveSprites(cpu, 0x800000u | pc);
}

/* $80:E5E2. Entry frame is the 3-byte JSL return. */
static void PositionUpdateBody(CpuState *cpu) {
    OpSpriteLdxDp(cpu, 0xe5e2, DP_TASK);
    OpSpriteLdaAbsX(cpu, 0xe5e4, TASK_SCREEN_Y_FRACTION);
    OpSpriteClc(cpu, 0xe5e7);
    OpSpriteAdcAbsX(cpu, 0xe5e8, TASK_VELOCITY_Y_FRACTION);
    OpSpriteStaAbsX(cpu, 0xe5eb, TASK_SCREEN_Y_FRACTION);
    OpSpriteLdaAbsX(cpu, 0xe5ee, TASK_SCREEN_Y);
    OpSpriteAdcAbsX(cpu, 0xe5f1, TASK_VELOCITY_Y);
    OpSpriteStaAbsX(cpu, 0xe5f4, TASK_SCREEN_Y);
    OpSpriteLdaAbsX(cpu, 0xe5f7, TASK_SCREEN_X_FRACTION);
    OpSpriteClc(cpu, 0xe5fa);
    OpSpriteAdcAbsX(cpu, 0xe5fb, TASK_VELOCITY_X_FRACTION);
    OpSpriteStaAbsX(cpu, 0xe5fe, TASK_SCREEN_X_FRACTION);
    OpSpriteLdaAbsX(cpu, 0xe601, TASK_SCREEN_X);
    OpSpriteAdcAbsX(cpu, 0xe604, TASK_VELOCITY_X);
    OpSpriteStaAbsX(cpu, 0xe607, TASK_SCREEN_X);
    SpriteSubmitCharge(cpu, 0xe60a, 0x6b, 0);
    (void)Pop16(cpu);
    cpu->PB = Pop8(cpu);
    SpriteSubmitReturnBoundary(cpu);
}

/* $80:E55E, also reached by fallthrough from $80:E55A. Ends in RTL. */
static RecompReturn TaskDrawWorldCullBody(CpuState *cpu) {
    Observe(cpu, 0xe55e);
    if (!NativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0xe55e, 3);
    OpSpriteLdxDp(cpu, 0xe55e, DP_TASK);
    OpSpriteLdaAbsX(cpu, 0xe560, TASK_SCREEN_Y);
    OpSpriteSec(cpu, 0xe563);
    OpSpriteSbcAbs(cpu, 0xe564, SCREEN_TOP);
    OpSpriteCmpImm(cpu, 0xe567, 0xffe0);
    int accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0xe56a, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0xe56c, 0x0118);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0xe56f, 0xb0, accept);
        if (accept)
            goto reject;
    }

    OpSpriteTay(cpu, 0xe571);
    OpSpriteLdaAbsX(cpu, 0xe572, TASK_SCREEN_X);
    OpSpriteSec(cpu, 0xe575);
    OpSpriteSbcAbs(cpu, 0xe576, SCREEN_LEFT);
    OpSpriteCmpImm(cpu, 0xe579, 0xffd0);
    accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0xe57c, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0xe57e, 0x0128);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0xe581, 0xb0, accept);
        if (accept)
            goto reject;
    }

    OpSpriteStaDp(cpu, 0xe583, DP_SCREEN_X);
    OpSpriteLdaAbsX(cpu, 0xe585, TASK_ANIMATION);
    int hidden = cpu->_flag_N;
    OpSpriteBranch(cpu, 0xe588, 0x30, hidden);
    if (hidden)
        goto reject;

    OpSpriteAslA(cpu, 0xe58a);
    OpSpriteClc(cpu, 0xe58b);
    OpSpriteAdcAbsX(cpu, 0xe58c, TASK_LAYOUTS);
    OpSpriteStaDp(cpu, 0xe58f, DP_LAYOUT_POINTER);
    OpSpriteLdaAbs(cpu, 0xe591, LAYOUT_BANK);
    OpSpriteStaDp(cpu, 0xe594, DP_LAYOUT_POINTER + 2);
    OpSpriteLdaLongIndirect(cpu, 0xe596, DP_LAYOUT_POINTER);
    OpSpriteStaDp(cpu, 0xe598, DP_LAYOUT);
    OpSpriteLdaAbsX(cpu, 0xe59a, TASK_SPRITE_BUCKET);
    SpriteSubmitCharge(cpu, 0xe59d, 0x5c, 0);
    cpu->PB = 0x80;
    return KdcSpriteQueueEnqueue(cpu);

reject:
    SpriteSubmitCharge(cpu, 0xe5a1, 0x6b, 0);
    (void)Pop16(cpu);
    cpu->PB = Pop8(cpu);
    SpriteSubmitReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

/* $80:E5A6, also reached by fallthrough from $80:E5A2. Ends in RTL. */
static RecompReturn TaskDrawScreenCullBody(CpuState *cpu) {
    Observe(cpu, 0xe5a6);
    if (!NativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0xe5a6, 3);
    OpSpriteLdxDp(cpu, 0xe5a6, DP_TASK);
    OpSpriteLdaAbsX(cpu, 0xe5a8, TASK_SCREEN_Y);
    OpSpriteCmpImm(cpu, 0xe5ab, 0xffe0);
    int accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0xe5ae, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0xe5b0, 0x0118);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0xe5b3, 0xb0, accept);
        if (accept)
            goto reject;
    }

    OpSpriteTay(cpu, 0xe5b5);
    OpSpriteLdaAbsX(cpu, 0xe5b6, TASK_SCREEN_X);
    OpSpriteCmpImm(cpu, 0xe5b9, 0xffd0);
    accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0xe5bc, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0xe5be, 0x0128);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0xe5c1, 0xb0, accept);
        if (accept)
            goto reject;
    }

    OpSpriteStaDp(cpu, 0xe5c3, DP_SCREEN_X);
    OpSpriteLdaAbsX(cpu, 0xe5c5, TASK_ANIMATION);
    int hidden = cpu->_flag_N;
    OpSpriteBranch(cpu, 0xe5c8, 0x30, hidden);
    if (hidden)
        goto reject;

    OpSpriteAslA(cpu, 0xe5ca);
    OpSpriteClc(cpu, 0xe5cb);
    OpSpriteAdcAbsX(cpu, 0xe5cc, TASK_LAYOUTS);
    OpSpriteStaDp(cpu, 0xe5cf, DP_LAYOUT_POINTER);
    OpSpriteLdaAbs(cpu, 0xe5d1, LAYOUT_BANK);
    OpSpriteStaDp(cpu, 0xe5d4, DP_LAYOUT_POINTER + 2);
    OpSpriteLdaLongIndirect(cpu, 0xe5d6, DP_LAYOUT_POINTER);
    OpSpriteStaDp(cpu, 0xe5d8, DP_LAYOUT);
    OpSpriteLdaAbsX(cpu, 0xe5da, TASK_SPRITE_BUCKET);
    SpriteSubmitCharge(cpu, 0xe5dd, 0x5c, 0);
    cpu->PB = 0x80;
    return KdcSpriteQueueEnqueue(cpu);

reject:
    SpriteSubmitCharge(cpu, 0xe5e1, 0x6b, 0);
    (void)Pop16(cpu);
    cpu->PB = Pop8(cpu);
    SpriteSubmitReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn TaskDrawWorldFullImpl(CpuState *cpu) {
    if (!NativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0xe55a, 3);

    uint8 old_pb = cpu->PB;
    SpriteSubmitCharge(cpu, 0xe55a, 0x22, 0);
    Push8(cpu, old_pb);
    Push16(cpu, (uint16)(0xe55a + 3));
    cpu->PB = 0x80;
    PositionUpdateBody(cpu);
    return TaskDrawWorldCullBody(cpu);
}

static RecompReturn TaskDrawWorldCullImpl(CpuState *cpu) {
    return TaskDrawWorldCullBody(cpu);
}

static RecompReturn TaskDrawScreenFullImpl(CpuState *cpu) {
    if (!NativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0xe5a2, 3);

    uint8 old_pb = cpu->PB;
    SpriteSubmitCharge(cpu, 0xe5a2, 0x22, 0);
    Push8(cpu, old_pb);
    Push16(cpu, (uint16)(0xe5a2 + 3));
    cpu->PB = 0x80;
    PositionUpdateBody(cpu);
    return TaskDrawScreenCullBody(cpu);
}

static RecompReturn TaskDrawScreenCullImpl(CpuState *cpu) {
    return TaskDrawScreenCullBody(cpu);
}

static RecompReturn PositionUpdateImpl(CpuState *cpu) {
    if (!NativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0xe5e2, 3);
    PositionUpdateBody(cpu);
    return RECOMP_RETURN_NORMAL;
}

/* $80:E60B. Long-call entry, world coordinates. Ends in RTL. */
static RecompReturn SubmitWorldImpl(CpuState *cpu) {
    Observe(cpu, 0xe60b);
    if (!NativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0xe60b, 3);

    OpSpriteStaDp(cpu, 0xe60b, DP_BUCKET);
    OpSpriteTya(cpu, 0xe60d);
    OpSpriteSec(cpu, 0xe60e);
    OpSpriteSbcAbs(cpu, 0xe60f, SCREEN_TOP);
    OpSpriteCmpImm(cpu, 0xe612, 0xffe0);
    int accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0xe615, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0xe617, 0x0118);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0xe61a, 0xb0, accept);
        if (accept)
            goto reject;
    }

    OpSpriteTay(cpu, 0xe61c);
    OpSpriteTxa(cpu, 0xe61d);
    OpSpriteSec(cpu, 0xe61e);
    OpSpriteSbcAbs(cpu, 0xe61f, SCREEN_LEFT);
    OpSpriteCmpImm(cpu, 0xe622, 0xffd0);
    accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0xe625, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0xe627, 0x0128);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0xe62a, 0xb0, accept);
        if (accept)
            goto reject;
    }

    OpSpriteStaDp(cpu, 0xe62c, DP_SCREEN_X);
    OpSpriteLdaDp(cpu, 0xe62e, DP_BUCKET);
    SpriteSubmitCharge(cpu, 0xe630, 0x5c, 0);
    cpu->PB = 0x80;
    return KdcSpriteQueueEnqueue(cpu);

reject:
    SpriteSubmitCharge(cpu, 0xe634, 0x6b, 0);
    (void)Pop16(cpu);
    cpu->PB = Pop8(cpu);
    SpriteSubmitReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

/* $80:E635. Long-call entry, screen coordinates. Ends in RTL. */
static RecompReturn SubmitScreenImpl(CpuState *cpu) {
    Observe(cpu, 0xe635);
    if (!NativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0xe635, 3);

    OpSpriteStaDp(cpu, 0xe635, DP_BUCKET);
    OpSpriteCpyImm(cpu, 0xe637, 0xffe0);
    int accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0xe63a, 0xb0, accept);
    if (!accept) {
        OpSpriteCpyImm(cpu, 0xe63c, 0x0118);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0xe63f, 0xb0, accept);
        if (accept)
            goto reject;
    }

    OpSpriteCpxImm(cpu, 0xe641, 0xffd0);
    accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0xe644, 0xb0, accept);
    if (!accept) {
        OpSpriteCpxImm(cpu, 0xe646, 0x0128);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0xe649, 0xb0, accept);
        if (accept)
            goto reject;
    }

    OpSpriteStxDp(cpu, 0xe64b, DP_SCREEN_X);
    OpSpriteLdaDp(cpu, 0xe64d, DP_BUCKET);
    SpriteSubmitCharge(cpu, 0xe64f, 0x5c, 0);
    cpu->PB = 0x80;
    return KdcSpriteQueueEnqueue(cpu);

reject:
    SpriteSubmitCharge(cpu, 0xe653, 0x6b, 0);
    (void)Pop16(cpu);
    cpu->PB = Pop8(cpu);
    SpriteSubmitReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

/* $80:9E9E. A = Y = the actor's screen Y, layout in DP_ACTOR_LAYOUT. Ends in RTS. */
static RecompReturn ActorSpriteCull(CpuState *cpu) {
    Observe(cpu, 0x9e9e);
    if (!NativeBinary16(cpu))
        return GuestDecline(cpu, 0x9e9e);
    OpSpriteCmpImm(cpu, 0x9e9e, 0xffe0);
    int accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0x9ea1, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0x9ea3, 0x0118);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0x9ea6, 0xb0, accept);
        if (accept)
            goto rts;
    }

    OpSpriteLdaAbsX(cpu, 0x9ea8, ACTOR_SCREEN_X);
    OpSpriteTax(cpu, 0x9eab);
    OpSpriteCmpImm(cpu, 0x9eac, 0xffd0);
    accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0x9eaf, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0x9eb1, 0x0128);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0x9eb4, 0xb0, accept);
        if (accept)
            goto rts;
    }

    OpSpriteLdaDp(cpu, 0x9eb6, DP_ACTOR_LAYOUT);
    SpriteSubmitCharge(cpu, 0x9eb8, 0x22, 0);
    uint8 old_pb = cpu->PB;
    Push8(cpu, old_pb);
    Push16(cpu, 0x9ebb);
    cpu->PB = 0x80;
    RecompReturn r = KdcSpriteQueueEnqueueStaged(cpu);
    if (r != RECOMP_RETURN_NORMAL)
        return (RecompReturn)((int)r - 1);
    cpu->PB = old_pb;

rts:
    SpriteSubmitCharge(cpu, 0x9ebc, 0x60, 0);
    (void)Pop16(cpu);
    SpriteSubmitReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

/* $80:9E8E. Actor callback entered by JSR (2-byte frame). */
static RecompReturn ActorSpriteSubmitImpl(CpuState *cpu) {
    if (!NativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0x9e8e, 2);

    OpSpriteAslA(cpu, 0x9e8e);
    OpSpriteTay(cpu, 0x9e8f);
    OpSpriteLdaLongIndirectY(cpu, 0x9e90, DP_PICTURES);
    OpSpriteStaDp(cpu, 0x9e92, DP_ACTOR_LAYOUT);
    OpSpriteLdaAbsX(cpu, 0x9e94, SPRITE_BUCKET);
    OpSpriteStaAbs(cpu, 0x9e97, SPRITE_PRIORITY);
    OpSpriteLdaAbsX(cpu, 0x9e9a, ACTOR_SCREEN_Y);
    OpSpriteTay(cpu, 0x9e9d);
    return ActorSpriteCull(cpu);
}

static RecompReturn CourseActorReturn(CpuState *cpu) {
    SpriteSubmitCharge(cpu, 0x9f0a, 0x6b, 0);
    (void)Pop16(cpu);
    cpu->PB = Pop8(cpu);
    SpriteSubmitReturnBoundary(cpu);
    return RECOMP_RETURN_NORMAL;
}

/* $80:9EEC. A = Y = the actor's screen Y, layout in DP_ACTOR_LAYOUT. Ends in RTL. */
static RecompReturn CourseActorCull(CpuState *cpu) {
    Observe(cpu, 0x9eec);
    if (!NativeBinary16(cpu))
        return GuestDecline(cpu, 0x9eec);
    OpSpriteCmpImm(cpu, 0x9eec, 0xffe8);
    int accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0x9eef, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0x9ef1, 0x0118);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0x9ef4, 0xb0, accept);
        if (accept)
            goto rtl;
    }

    OpSpriteLdaAbsX(cpu, 0x9ef6, ACTOR_SCREEN_X);
    OpSpriteTax(cpu, 0x9ef9);
    OpSpriteCmpImm(cpu, 0x9efa, 0xffe8);
    accept = cpu->_flag_C;
    OpSpriteBranch(cpu, 0x9efd, 0xb0, accept);
    if (!accept) {
        OpSpriteCmpImm(cpu, 0x9eff, 0x0128);
        accept = cpu->_flag_C;
        OpSpriteBranch(cpu, 0x9f02, 0xb0, accept);
        if (accept)
            goto rtl;
    }

    OpSpriteLdaDp(cpu, 0x9f04, DP_ACTOR_LAYOUT);
    SpriteSubmitCharge(cpu, 0x9f06, 0x5c, 0);
    cpu->PB = 0x80;
    return KdcSpriteQueueEnqueueStaged(cpu);

rtl:
    return CourseActorReturn(cpu);
}

/* $80:9EBD. Actor callback entered by JSL (3-byte frame), ends in RTL. */
static RecompReturn CourseActorSubmitImpl(CpuState *cpu) {
    if (!NativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0x9ebd, 3);

    OpSpriteLdaAbsX(cpu, 0x9ebd, ACTOR_SCRIPT);
    int reject = cpu->_flag_N;
    OpSpriteBranch(cpu, 0x9ec0, 0x30, reject);
    if (reject)
        goto rtl;

    OpSpriteLdaAbsX(cpu, 0x9ec2, PLAYER_HIDDEN);
    reject = !cpu->_flag_Z;
    OpSpriteBranch(cpu, 0x9ec5, 0xd0, reject);
    if (reject)
        goto rtl;

    OpSpriteLdaAbsX(cpu, 0x9ec7, SPRITE_BUCKET);
    OpSpriteStaAbs(cpu, 0x9eca, SPRITE_PRIORITY);
    OpSpriteLdaAbsX(cpu, 0x9ecd, ACTOR_POSE);
    reject = cpu->_flag_N;
    OpSpriteBranch(cpu, 0x9ed0, 0x30, reject);
    if (reject)
        goto rtl;

    OpSpriteAslA(cpu, 0x9ed2);
    OpSpriteTay(cpu, 0x9ed3);
    OpSpriteLdaAbsX(cpu, 0x9ed4, ACTOR_PICTURES);
    OpSpriteStaDp(cpu, 0x9ed7, DP_PICTURES);
    OpSpriteLdaAbsX(cpu, 0x9ed9, ACTOR_PICTURES_BANK);
    OpSpriteStaDp(cpu, 0x9edc, DP_PICTURES + 2);
    OpSpriteLdaLongIndirectY(cpu, 0x9ede, DP_PICTURES);
    OpSpriteStaDp(cpu, 0x9ee0, DP_ACTOR_LAYOUT);
    OpSpriteLdaAbsX(cpu, 0x9ee2, SPRITE_BUCKET);
    OpSpriteStaAbs(cpu, 0x9ee5, SPRITE_PRIORITY);
    OpSpriteLdaAbsX(cpu, 0x9ee8, ACTOR_SCREEN_Y);
    OpSpriteTay(cpu, 0x9eeb);
    return CourseActorCull(cpu);

rtl:
    return CourseActorReturn(cpu);
}

RecompReturn KdcHleSpriteDrawWorld(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, TaskDrawWorldFullImpl);
}

RecompReturn KdcHleSpriteDrawWorldCull(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, TaskDrawWorldCullImpl);
}

RecompReturn KdcHleSpriteDrawScreen(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, TaskDrawScreenFullImpl);
}

RecompReturn KdcHleSpriteDrawScreenCull(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, TaskDrawScreenCullImpl);
}

RecompReturn KdcHleSpritePositionUpdate(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, PositionUpdateImpl);
}

RecompReturn KdcHleSpriteSubmitWorld(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, SubmitWorldImpl);
}

RecompReturn KdcHleSpriteSubmitScreen(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, SubmitScreenImpl);
}

RecompReturn KdcHleActorSpriteSubmit(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, ActorSpriteSubmitImpl);
}

RecompReturn KdcHleCourseActorSubmit(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, CourseActorSubmitImpl);
}

RecompReturn KdcHleActorSpriteCull(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, ActorSpriteCull);
}

RecompReturn KdcHleCourseActorCull(CpuState *cpu) {
    return SpriteSubmitRunProtected(cpu, CourseActorCull);
}
