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
 * Characters: the balls play in ways of their own (character_archetypes.h), with a save
 * of its own too, saves/characters, or saves/casual-characters with both.
 *
 * The rules are fixed where they could split a run: casual mode and characters at the title
 * screen (who is who before the first hole), the ability rule when a hole is loaded. A replay carries its own. */

#include <stdbool.h>
#include <stdint.h>

/* Bits. The last two are who each player plays as, KDC_CHARACTER_* of character_archetypes.h,
 * which counts while KDC_RULE_CHARACTERS is set. replay_format.h has flags for all of them. */
enum { KDC_RULE_CASUAL = 1, KDC_RULE_HOLD_ABILITY = 2, KDC_RULE_CHARACTERS = 4,
       KDC_RULE_CHARACTER_SHIFT = 4, KDC_RULE_CHARACTER_BITS = 2,
       KDC_RULE_CHARACTER_MASK = 0xf0 };

void KdcRulesInitialize(void);
/* The rules in force for this hole, as bits. */
unsigned KdcRules(void);
/* A replay's rules replace the player's until `playing` is false. */
void KdcRulesPlayback(bool playing, unsigned rules);
/* Is this where the player's progress is kept, by the ordinary rules or by others? */
bool KdcRulesSaveRoot(const char *root);
/* Does battery memory hold the player's progress now? Not before a save was chosen at boot: the
 * ordinary file stays untouched when the rules then want another. */
bool KdcRulesProgressOpen(void);
/* May the characters still be chosen? Only while their rule is in force, and by the player:
 * not in a replay and not online. Their save was opened at the title and does not depend on
 * who is chosen. */
bool KdcRulesCharactersOpen(void);
/* Play on with the characters of the settings. Between holes only. */
void KdcRulesTakeCharacters(void);
/* The game restarts itself to apply some settings, and goes on from a state of that moment.
 * The state holds battery memory but not whose save it is, so the one that closes leaves that
 * in its environment for the next. Call the first before anything that is open closes. */
void KdcRulesLeaveForRestart(void);
/* A state was loaded, other than by a rollback: if it is the one the last run left, go on in
 * the save and by the rules it was played with. */
void KdcRulesStateLoaded(void);
/* Before each frame. True once if that run was watching a replay or the like, which is not the
 * player's to go on with: the game must start from its title instead. */
bool KdcRulesResumeRefused(void);
/* How the netplay identity names the rules: both players must agree. */
const char *KdcRulesNetplayIdentity(void);

/* Does this player's ability stay when their ball hits a foe that has one? */
bool KdcRulesKeepAbility(unsigned rules, unsigned held_buttons, unsigned current, unsigned offered);

#endif
