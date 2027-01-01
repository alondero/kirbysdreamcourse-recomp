#ifndef KDC_CHARACTER_SELECT_H
#define KDC_CHARACTER_SELECT_H

#include "character_archetypes.h"
#include "kdc_config.h"
#include "player_cosmetics.h"
#include "window_screens.h"

#include <stdbool.h>

/* Who plays as whom, asked once a mode is chosen and before its first hole: docs/players.md.
 * Only with the characters rule on. */
extern const KdcScreen kKdcCharacterSelect;

typedef enum {
    KDC_CAST_SOLO,        /* one player */
    KDC_CAST_VERSUS,      /* each chooses; with one pad, one after the other */
    KDC_CAST_CPU,         /* the player chooses for the computer too */
    KDC_CAST_ONLINE,      /* this side's own player only: see `seat` */
} KdcCastMode;

typedef struct {
    KdcCastMode mode;
    int seat;                            /* KDC_CAST_ONLINE: whose choice, 0 or 1 */
    const char *cpu;                     /* the computer's level, or NULL */
    bool (*second_pad)(void);            /* can player 2 choose with their own hands? */
    void (*chosen)(void);                /* the settings hold the choice now */
    const uint8_t *rom;                  /* the verified cartridge, for the face, or NULL */
    size_t rom_size;
} KdcCast;
void KdcCharacterSelectOpen(const KdcCast *cast);
/* Each picture: the screen before a network match opens and closes with the wait for a choice. */
void KdcCharacterSelectOnline(void);

const char *KdcCharacterName(unsigned character);
const char *KdcCharacterLine(unsigned character);
typedef enum { KDC_TRAIT_POWER, KDC_TRAIT_CURVE, KDC_TRAIT_BOUNCE, KDC_TRAIT_ROLL, KDC_TRAITS } KdcTrait;
/* How a character differs from Kirby, in percent, from the factors that the ball uses. */
int KdcCharacterTrait(unsigned character, KdcTrait trait);

/* The colors to draw the players with. A character has one of its own, and another for the
 * second player when both play the same; a color that a player chose goes first. */
void KdcCharacterLooks(const KdcSettings *settings, bool characters, const unsigned character[2], KdcPlayerLook out[2]);

/* The game's side (character_select_host.c): opens the screen when the time comes. */
void KdcCharacterSelectInitialize(void);

/* For tests. */
typedef struct { int seats, focus, character[2], color[2]; bool ready[2]; } KdcCastView;
KdcCastView KdcCharacterSelectView(void);

#endif
