#ifndef KDC_CASUAL_RULES_H
#define KDC_CASUAL_RULES_H

/* Optional rules for playing without the game's life system. Both are off by default.
 *
 * Casual mode, one player: strokes and falls are counted as always, but the last point of
 * energy and the last life stay, so no hole ends in Game Over. Progress goes to its own save,
 * saves/casual, which starts as a copy of the ordinary one.
 *
 * Hold to keep ability: a player who holds L or R while hitting a foe keeps the ability
 * they carry. The foe still becomes a star.
 *
 * The rules are fixed where they could split a run: casual mode at the title screen, the
 * ability rule when a hole is loaded. A replay carries its own. */

#include <stdbool.h>
#include <stdint.h>

#define KDC_CASUAL_SAVE_ROOT "saves/casual"

/* As KDC_REPLAY_FLAG_CASUAL and KDC_REPLAY_FLAG_HOLD_ABILITY. */
enum { KDC_RULE_CASUAL = 1, KDC_RULE_HOLD_ABILITY = 2 };

void KdcRulesInitialize(void);
/* The rules in force for this hole, as bits. */
unsigned KdcRules(void);
/* A replay's rules replace the player's until `playing` is false. */
void KdcRulesPlayback(bool playing, unsigned rules);
/* How the netplay identity names the rules: both players must agree. */
const char *KdcRulesNetplayIdentity(void);

/* Does this player's ability stay when their ball hits a foe that has one? */
bool KdcRulesKeepAbility(unsigned rules, unsigned held_buttons, unsigned current, unsigned offered);

#endif
