/* Per-player state marshalling, $82:EFCF/$F15F/$F2EF and $81:8751/$87B2.
 *
 * The game keeps one live player record in WRAM and one saved word per player
 * for every field. Saved words sit in {player 1, player 2} pairs four bytes
 * apart, indexed by the word offset in $180B or $1807. A turn change stores
 * the outgoing player and loads the incoming one.
 *
 * The saved copy of a live word NAME is PLAYER_NAME, except that those of ACTIVE_EFFECT and
 * AIM_ANGLE are PLAYER_EFFECT and PLAYER_AIM, and those of the picture words PLAYER_VIEW. */
#include "decomp_player_state.h"

#include "decomp_65816.h"
#include "decomp_scene_memory.h"

enum {
    BALL_LIVE = 0xd9ec,            /* sixteen consecutive words */
    BALL_SNAPSHOT = 0xda0c,

    GRAVITY = 0xda38,
};

/* One word of the live record and where the players' copies of it are kept. */
typedef struct PlayerField {
    uint16_t live;
    uint16_t saved;
} PlayerField;

static const PlayerField kPlayerFields[] = {
    { STOPPED, PLAYER_STOPPED },
    { SLOW_FRAMES, PLAYER_SLOW_FRAMES },
    { HIT_EFFECT_OBJECT, PLAYER_HIT_EFFECT_OBJECT },
    { CUP_DEPTH, PLAYER_CUP_DEPTH },
    { ABILITY, PLAYER_ABILITY },
    { LAST_EFFECT, PLAYER_LAST_EFFECT },
    { ACTIVE_EFFECT, PLAYER_EFFECT },
    { ABILITY_SPENT, PLAYER_ABILITY_SPENT },  /* negative: activation spent */
    { AIM_ANGLE, PLAYER_AIM },
    { LOFT, PLAYER_LOFT },
    { SPIN_X, PLAYER_SPIN_X },
    { SPIN_Y, PLAYER_SPIN_Y },
    { SPINNING, PLAYER_SPINNING },
    { IN_WATER, PLAYER_IN_WATER },
    { FELL_OUT, PLAYER_FELL_OUT },
    { VELOCITY_X, PLAYER_VELOCITY_X },
    { VELOCITY_Y, PLAYER_VELOCITY_Y },
    { VELOCITY_Z, PLAYER_VELOCITY_Z },
    { WARP_HEADING_BASE, PLAYER_HEADING },  /* stored from HEADING */
    { LAST_HEADING, PLAYER_LAST_HEADING },
    { AIRBORNE, PLAYER_AIRBORNE },  /* the sixteen words of BALL_LIVE, but for IN_WATER */
    { X_FRACTION, PLAYER_X_FRACTION },
    { X_CELL, PLAYER_X_CELL },
    { Y_FRACTION, PLAYER_Y_FRACTION },
    { Y_CELL, PLAYER_Y_CELL },
    { Z_FRACTION, PLAYER_Z_FRACTION },
    { Z_LEVEL, PLAYER_Z_LEVEL },
    { CELL, PLAYER_CELL },  /* course cell index */
    { SHAPE, PLAYER_SHAPE },
    { ELEVATION, PLAYER_ELEVATION },
    { ORIENTATION, PLAYER_ORIENTATION },
    { SURFACE, PLAYER_SURFACE },  /* surface table selector */
    { FLOOR_FRACTION, PLAYER_FLOOR_FRACTION },
    { FLOOR_LEVEL, PLAYER_FLOOR_LEVEL },
    { FLOOR_KIND, PLAYER_FLOOR_KIND },
    { DEFAULT_FRICTION, PLAYER_DEFAULT_FRICTION },  /* what a shot starts with */
    { DEFAULT_BOUNCE_SPEED, PLAYER_DEFAULT_BOUNCE_SPEED },
    { DEFAULT_BOUNCE_HEIGHT, PLAYER_DEFAULT_BOUNCE_HEIGHT },
    { DEFAULT_WALL_RESTITUTION, PLAYER_DEFAULT_WALL_RESTITUTION },
    { DEFAULT_WALL_RESTITUTION_Z, PLAYER_DEFAULT_WALL_RESTITUTION_Z },
    { GRAVITY, PLAYER_GRAVITY },
    { FRICTION, PLAYER_FRICTION },  /* what the last floor or effect made of it */
    { BOUNCE_SPEED, PLAYER_BOUNCE_SPEED },
    { BOUNCE_HEIGHT, PLAYER_BOUNCE_HEIGHT },
    { WALL_RESTITUTION, PLAYER_WALL_RESTITUTION },
    { WALL_RESTITUTION_Z, PLAYER_WALL_RESTITUTION_Z },
    { STOP_SPEED, PLAYER_STOP_SPEED },
    { AIR_STEPS, PLAYER_AIR_STEPS },
    { SINKING, PLAYER_SINKING },
    { BALL_LAYER, PLAYER_LAYER },
    { BALL_PRIORITY, PLAYER_PRIORITY },
    { 0xda6e, 0xd966 },  /* 0 on the tee; no routine reads it for itself */
    { BALL_PICTURE_X_FRACTION, PLAYER_VIEW_X_FRACTION },
    { BALL_PICTURE_X, PLAYER_VIEW_X },
    { BALL_PICTURE_Y_FRACTION, PLAYER_VIEW_Y_FRACTION },
    { BALL_PICTURE_Y, PLAYER_VIEW_Y },
    { OLD_PICTURE_X_FRACTION, PLAYER_OLD_VIEW_X_FRACTION },
    { OLD_PICTURE_X, PLAYER_OLD_VIEW_X },
    { OLD_PICTURE_Y_FRACTION, PLAYER_OLD_VIEW_Y_FRACTION },
    { OLD_PICTURE_Y, PLAYER_OLD_VIEW_Y },
    { SHADOW_PICTURE_X, SHADOW_X },
    { SHADOW_PICTURE_Y, SHADOW_Y },
    { BEHIND_TERRAIN, PLAYER_BEHIND_TERRAIN },  /* the ball is hidden by terrain or below it */
    { ROLL_MODE, PLAYER_ROLL_MODE },
    { ROLL_MODE_WAIT, PLAYER_ROLL_MODE_WAIT },
    { ROLL_MODE_TIME, PLAYER_ROLL_MODE_TIME },
};
enum { PLAYER_FIELD_COUNT = sizeof(kPlayerFields) / sizeof(kPlayerFields[0]) };

/* $82:EFCF: saved words of the marshalled player into the live record. */
static RecompReturn PlayerStateLoad(CpuState *cpu) {
    uint16_t pc = 0xefd2;
    LdxAbs(cpu, 0xefcf, LIVE_PLAYER);
    for (unsigned i = 0; i < PLAYER_FIELD_COUNT; ++i, pc += 6) {
        LdaAbsX(cpu, pc, kPlayerFields[i].saved);
        StaAbs(cpu, (uint16_t)(pc + 3), kPlayerFields[i].live);
    }
    return Rtl(cpu, pc);
}

/* $82:F15F: the inverse copy, except that PLAYER_HEADING, which is loaded into
 * WARP_HEADING_BASE, is stored back from HEADING. That is how the original behaves. */
static RecompReturn PlayerStateStore(CpuState *cpu) {
    uint16_t pc = 0xf162;
    LdxAbs(cpu, 0xf15f, LIVE_PLAYER);
    for (unsigned i = 0; i < PLAYER_FIELD_COUNT; ++i, pc += 6) {
        uint16_t live = kPlayerFields[i].live;
        LdaAbs(cpu, pc, live == WARP_HEADING_BASE ? HEADING : live);
        StaAbsX(cpu, (uint16_t)(pc + 3), kPlayerFields[i].saved);
    }
    return Rtl(cpu, pc);
}

/* $82:F2EF: clear the waiting player's saved velocity, airborne flag and
 * spin flag. */
static RecompReturn PlayerMotionClear(CpuState *cpu) {
    static const uint16_t kCleared[] = {
        PLAYER_VELOCITY_X, PLAYER_VELOCITY_Y, PLAYER_VELOCITY_Z, PLAYER_AIRBORNE, PLAYER_SPINNING,
    };
    uint16_t pc = 0xf2f2;
    LdxAbs(cpu, 0xf2ef, WAITING_PLAYER);
    for (unsigned i = 0; i < 5; ++i, pc += 3) StzAbsX(cpu, pc, kCleared[i]);
    return Rtl(cpu, pc);
}

static uint16_t CopyWords(CpuState *cpu, uint16_t pc, uint16_t source,
                          uint16_t dest, unsigned count) {
    for (unsigned i = 0; i < count; ++i, pc += 6) {
        LdaAbs(cpu, pc, (uint16_t)(source + 2 * i));
        StaAbs(cpu, (uint16_t)(pc + 3), (uint16_t)(dest + 2 * i));
    }
    return pc;
}

/* $81:8751: remember the ball before a trial step. */
static RecompReturn BallStateSnapshot(CpuState *cpu) {
    return Rtl(cpu, CopyWords(cpu, 0x8751, BALL_LIVE, BALL_SNAPSHOT, 16));
}

/* $81:87CA: restore the terrain words only. */
static RecompReturn BallTerrainRestore(CpuState *cpu) {
    return Rtl(cpu, CopyWords(cpu, 0x87ca, BALL_SNAPSHOT + 16, BALL_LIVE + 16, 8));
}

/* $81:87B2: restore X/Y, then fall into the terrain words. The snapshot's
 * airborne words and Z are deliberately left alone. */
static RecompReturn BallStateRestore(CpuState *cpu) {
    CopyWords(cpu, 0x87b2, BALL_SNAPSHOT + 4, BALL_LIVE + 4, 4);
    return BallTerrainRestore(cpu);
}

RecompReturn KdcHlePlayerStateLoad(CpuState *cpu) {
    return GuestEnter(cpu, 0xefcf, 3, GuestNative16(cpu), PlayerStateLoad);
}

RecompReturn KdcHlePlayerStateStore(CpuState *cpu) {
    return GuestEnter(cpu, 0xf15f, 3, GuestNative16(cpu), PlayerStateStore);
}

RecompReturn KdcHlePlayerMotionClear(CpuState *cpu) {
    return GuestEnter(cpu, 0xf2ef, 3, GuestNative16(cpu), PlayerMotionClear);
}

RecompReturn KdcHleBallStateSnapshot(CpuState *cpu) {
    return GuestEnter(cpu, 0x8751, 3, GuestNative16(cpu), BallStateSnapshot);
}

RecompReturn KdcHleBallStateRestore(CpuState *cpu) {
    return GuestEnter(cpu, 0x87b2, 3, GuestNative16(cpu), BallStateRestore);
}

RecompReturn KdcHleBallTerrainRestore(CpuState *cpu) {
    return GuestEnter(cpu, 0x87ca, 3, GuestNative16(cpu), BallTerrainRestore);
}
