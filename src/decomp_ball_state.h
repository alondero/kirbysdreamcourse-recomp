/* Memory names and small instruction sequences shared by the ball physics
 * (decomp_ball_physics.c), the obstacle collisions (decomp_obstacle.c) and the
 * special floors (decomp_special_floors.c). Names record observed use. */
#ifndef DECOMP_BALL_STATE_H
#define DECOMP_BALL_STATE_H

#include "decomp_65816.h"
#include "decomp_scene_memory.h"

enum {
    /* The ball's record. A step first copies $D9EC-$DA0B to $DA0C-$DA2B. */
   GRAVITY = 0xda38, 

    /* Latches per player: standing on a floor that acts once per visit. */

    PAD_HELD = 0x0067, PAD_PRESSED = 0x006b,
   PRODUCT = 0x389e, PRODUCT_HIGH = 0x38a0,

    FIRST_WALL_SURFACE = 9, WALL_SOUND = 4,

    /* Players, by word offset, and the turn. */

    /* The ball's record, continued. */

    /* Water, frozen or drained. */

    /* Foes, stars and the ability roulette. */

    /* The other floors. */

    /* The cup and its scene. */

    /* Aiming. */

    /* Screen, camera and scene. */

    /* Course objects: a registry of 32 words per field, and the cells they are in. */

    /* Task records, by task slot. */

    /* Sprites of the two balls. */
};

/* A = -A; EOR and INC. */
static inline void NegateA(CpuState *cpu, uint16_t pc) {
    EorImm(cpu, pc, 0xffff);
    IncA(cpu, (uint16_t)(pc + 0x03));
}
static inline void NegateIfMinus(CpuState *cpu, uint16_t pc) {
    if (!Bpl(cpu, pc)) NegateA(cpu, (uint16_t)(pc + 0x02));
}
/* The 32-bit value at direct-page address d, negated. */
static inline void NegateLong(CpuState *cpu, uint16_t pc, uint8_t d) {
    LdaDp(cpu, pc, (uint8_t)(d + 2));
    EorImm(cpu, (uint16_t)(pc + 0x02), 0xffff);
    StaDp(cpu, (uint16_t)(pc + 0x05), (uint8_t)(d + 2));
    LdaDp(cpu, (uint16_t)(pc + 0x07), d);
    EorImm(cpu, (uint16_t)(pc + 0x09), 0xffff);
    Clc(cpu, (uint16_t)(pc + 0x0c));
    AdcImm(cpu, (uint16_t)(pc + 0x0d), 1);
    StaDp(cpu, (uint16_t)(pc + 0x10), d);
    LdaDp(cpu, (uint16_t)(pc + 0x12), (uint8_t)(d + 2));
    AdcImm(cpu, (uint16_t)(pc + 0x14), 0);
    StaDp(cpu, (uint16_t)(pc + 0x17), (uint8_t)(d + 2));
}
/* Flags of the 32-bit comparison of A and B, high words first: carry set if A >= B. */
static inline void CompareLong(CpuState *cpu, uint16_t pc, uint16_t a_high, uint16_t b_high,
                               uint16_t a_low, uint16_t b_low) {
    LdaAbs(cpu, pc, a_high);
    CmpAbs(cpu, (uint16_t)(pc + 0x03), b_high);
    if (!Bne(cpu, (uint16_t)(pc + 0x06))) {
        LdaAbs(cpu, (uint16_t)(pc + 0x08), a_low);
        CmpAbs(cpu, (uint16_t)(pc + 0x0b), b_low);
    }
}
/* Carry set: the ball is at the floor or below it. */
static inline void CompareFloorToBall(CpuState *cpu, uint16_t pc) {
    CompareLong(cpu, pc, FLOOR_LEVEL, Z_LEVEL, FLOOR_FRACTION, Z_FRACTION);
}
/* Whether the ball is in the given part of its cell, limits as fractions. */
static inline bool WithinCell(CpuState *cpu, uint16_t pc, uint16_t x_low, uint16_t x_high,
                              uint16_t y_low, uint16_t y_high) {
    LdaAbs(cpu, pc, X_FRACTION);
    CmpImm(cpu, (uint16_t)(pc + 0x03), x_low);
    if (Bcc(cpu, (uint16_t)(pc + 0x06))) return false;
    CmpImm(cpu, (uint16_t)(pc + 0x08), x_high);
    if (Bcs(cpu, (uint16_t)(pc + 0x0b))) return false;
    LdaAbs(cpu, (uint16_t)(pc + 0x0d), Y_FRACTION);
    CmpImm(cpu, (uint16_t)(pc + 0x10), y_low);
    if (Bcc(cpu, (uint16_t)(pc + 0x13))) return false;
    CmpImm(cpu, (uint16_t)(pc + 0x15), y_high);
    return !Bcs(cpu, (uint16_t)(pc + 0x18));
}
static inline void StopSpin(CpuState *cpu, uint16_t pc) {
    StzAbs(cpu, pc, SPIN_X);
    StzAbs(cpu, (uint16_t)(pc + 0x03), SPIN_Y);
    StzAbs(cpu, (uint16_t)(pc + 0x06), SPINNING);
}
/* X = registry offset of the object in the ball's cell. */
static inline void LoadCellObject(CpuState *cpu, uint16_t pc) {
    LdxAbs(cpu, pc, CELL);
    LdaAbsX(cpu, (uint16_t)(pc + 0x03), CELL_OBJECT);
    AndImm(cpu, (uint16_t)(pc + 0x06), 0x00ff);
    Tax(cpu, (uint16_t)(pc + 0x09));
}

#endif
