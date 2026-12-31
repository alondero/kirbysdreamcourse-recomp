#ifndef KDC_CHARACTER_ARCHETYPES_H
#define KDC_CHARACTER_ARCHETYPES_H

/* An optional rule for fun: a ball that plays in a way of its own, under a made-up name. Off by
 * default, with progress in a save of its own: docs/players.md.
 *
 * It scales numbers that the ball's physics have just read or worked out, at a few points of
 * the recovered routines: the strength of a shot, its spin and its lift, friction, bounces and
 * how hard it knocks the other ball. Kirby leaves every one as it is. The same function runs in
 * the aiming guide, the true physics preview and the plans of the CPU opponent. */

#include <stdbool.h>
#include <stdint.h>

struct CpuState;

typedef enum {
    KDC_CHARACTER_KIRBY,  /* the original */
    KDC_CHARACTER_KORBY,  /* strong and heavy, hardly bounces */
    KDC_CHARACTER_KURVY,  /* curves and lifts more, rolls less far */
    KDC_CHARACTER_KIPPY,  /* bounces high and rolls on */
    KDC_CHARACTER_COUNT
} KdcCharacter;

/* Factors in 1/256. */
typedef struct {
    uint16_t speed, spin, lift, friction, bounce_height, bounce_speed, knock;
} KdcCharacterTuning;
enum { KDC_TUNE_ONE = 256 };

const KdcCharacterTuning *KdcCharacterTuningOf(unsigned character);
/* The name in the settings file and in the netplay identity. */
const char *KdcCharacterId(unsigned character);
/* A signed 16-bit value times a factor, rounded towards zero, never beyond its range. */
uint16_t KdcCharacterScale(uint16_t value, unsigned factor);

/* Who plays, by the rules in force (casual_rules.h). */
unsigned KdcCharacterOf(unsigned player);
/* The same, but Kirby while recorded buttons play: the attract demos and the lessons. */
unsigned KdcCharacterShown(const uint8_t *ram, unsigned player);
/* At a point: `pc` says which. */
void KdcCharacterTune(struct CpuState *cpu, uint32_t pc);
/* The points are registered when the rule is first in force. */
void KdcCharactersInitialize(void);
void KdcCharactersUse(void);

/* Announce a point in recovered C. The off-screen copies have no flow points, but the same
 * ball. */
#ifdef KDC_OFFSCREEN
#define KDC_TUNE_POINT(cpu, pc) KdcCharacterTune((cpu), (uint32_t)(cpu)->PB << 16 | (pc))
#else
#include "flow_points.h"
#define KDC_TUNE_POINT(cpu, pc) KDC_FLOW_POINT(cpu, pc)
#endif

#endif
