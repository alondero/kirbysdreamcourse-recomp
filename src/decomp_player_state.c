/* Per-player state marshalling, $82:EFCF/$F15F/$F2EF and $81:8751/$87B2.
 *
 * The game keeps one live player record in WRAM and one saved word per player
 * for every field. Saved words sit in {player 1, player 2} pairs four bytes
 * apart, indexed by the word offset in $180B or $1807. A turn change stores
 * the outgoing player and loads the incoming one. */
#include "decomp_player_state.h"

#include "decomp_65816.h"

enum {
    ACTIVE_PLAYER = 0x1807,        /* word offset of the player on turn */
    MARSHALLED_PLAYER = 0x180b,    /* word offset used by load and store */
    LIVE_REST_WORD = 0xda2c,
    STORED_REST_SOURCE = 0xd9da,
    BALL_LIVE = 0xd9ec,            /* sixteen consecutive words */
    BALL_SNAPSHOT = 0xda0c,
};

/* Saved words are named by address only where their live twin is unproven. */
typedef struct PlayerField {
    uint16_t live;
    uint16_t saved;
} PlayerField;

static const PlayerField kPlayerFields[] = {
    { 0xd9be, 0xd842 },
    { 0xd9c0, 0xd846 },
    { 0xd9c2, 0xd84a },
    { 0x6b7e, 0xd84e },
    { 0xd9c4, 0xd852 },  /* current ability */
    { 0xd9c6, 0xd856 },
    { 0xd9c8, 0xd85a },  /* active effect */
    { 0xd9ca, 0xd85e },  /* negative: activation spent */
    { 0xd9b4, 0xd82e },  /* aim angle */
    { 0xd9b6, 0xd832 },  /* loft */
    { 0xd9cc, 0xd866 },
    { 0xd9ce, 0xd86a },
    { 0xd9d0, 0xd86e },
    { 0xd9ee, 0xd872 },
    { 0xd9d2, 0xd876 },
    { 0xd9d4, 0xd87a },  /* velocity X */
    { 0xd9d6, 0xd87e },  /* velocity Y */
    { 0xd9d8, 0xd882 },  /* velocity Z */
    { 0xda2c, 0xd886 },  /* stored from $D9DA */
    { 0xd9e2, 0xd892 },
    { 0xd9ec, 0xd8a6 },  /* airborne */
    { 0xd9f0, 0xd8aa },  /* X fraction */
    { 0xd9f2, 0xd8ae },  /* X */
    { 0xd9f4, 0xd8b2 },  /* Y fraction */
    { 0xd9f6, 0xd8b6 },  /* Y */
    { 0xd9f8, 0xd8ba },  /* Z fraction */
    { 0xd9fa, 0xd8be },  /* Z */
    { 0xd9fc, 0xd8c2 },  /* course cell index */
    { 0xd9fe, 0xd8c6 },  /* cell shape */
    { 0xda00, 0xd8ca },  /* cell elevation */
    { 0xda02, 0xd8ce },
    { 0xda04, 0xd8d2 },  /* surface table selector */
    { 0xda06, 0xd8d6 },  /* surface height fraction */
    { 0xda08, 0xd8da },  /* surface height */
    { 0xda0a, 0xd8de },
    { 0xda2e, 0xd91e },
    { 0xda30, 0xd922 },
    { 0xda32, 0xd926 },
    { 0xda34, 0xd92a },
    { 0xda36, 0xd92e },
    { 0xda38, 0xd932 },
    { 0xda3a, 0xd936 },
    { 0xda3c, 0xd93a },
    { 0xda3e, 0xd93e },
    { 0xda40, 0xd942 },
    { 0xda42, 0xd946 },
    { 0xda46, 0xd94e },
    { 0xda48, 0xd952 },
    { 0xda4a, 0xd956 },
    { 0xda6a, 0xd95e },
    { 0xda6c, 0xd962 },
    { 0xda6e, 0xd966 },
    { 0xda56, 0xd96e },
    { 0xda58, 0xd972 },
    { 0xda5a, 0xd976 },
    { 0xda5c, 0xd97a },
    { 0xda5e, 0xd97e },
    { 0xda60, 0xd982 },
    { 0xda62, 0xd986 },
    { 0xda64, 0xd98a },
    { 0xda66, 0xd98e },
    { 0xda68, 0xd992 },
    { 0xecdd, 0xd9a2 },
    { 0xda76, 0xd9a6 },
    { 0xda78, 0xd9aa },
    { 0xda7a, 0xd9ae },
};
enum { PLAYER_FIELD_COUNT = sizeof(kPlayerFields) / sizeof(kPlayerFields[0]) };

/* $82:EFCF: saved words of the marshalled player into the live record. */
static RecompReturn PlayerStateLoad(CpuState *cpu) {
    uint16_t pc = 0xefd2;
    LdxAbs(cpu, 0xefcf, MARSHALLED_PLAYER);
    for (unsigned i = 0; i < PLAYER_FIELD_COUNT; ++i, pc += 6) {
        LdaAbsX(cpu, pc, kPlayerFields[i].saved);
        StaAbs(cpu, (uint16_t)(pc + 3), kPlayerFields[i].live);
    }
    return Rtl(cpu, pc);
}

/* $82:F15F: the inverse copy, except that the word loaded into $DA2C is
 * stored back from $D9DA. That is how the original behaves. */
static RecompReturn PlayerStateStore(CpuState *cpu) {
    uint16_t pc = 0xf162;
    LdxAbs(cpu, 0xf15f, MARSHALLED_PLAYER);
    for (unsigned i = 0; i < PLAYER_FIELD_COUNT; ++i, pc += 6) {
        uint16_t live = kPlayerFields[i].live;
        LdaAbs(cpu, pc, live == LIVE_REST_WORD ? STORED_REST_SOURCE : live);
        StaAbsX(cpu, (uint16_t)(pc + 3), kPlayerFields[i].saved);
    }
    return Rtl(cpu, pc);
}

/* $82:F2EF: clear the saved velocity, airborne flag and $D86E word. */
static RecompReturn PlayerMotionClear(CpuState *cpu) {
    static const uint16_t kCleared[] = { 0xd87a, 0xd87e, 0xd882, 0xd8a6, 0xd86e };
    uint16_t pc = 0xf2f2;
    LdxAbs(cpu, 0xf2ef, ACTIVE_PLAYER);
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
