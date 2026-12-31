#ifndef KDC_NETPLAY_H
#define KDC_NETPLAY_H

#include <stdbool.h>
#include <stddef.h>

/* True from the accepted netplay launch onward. Kirby uses this to keep
 * stateful host-side custom modes out of a networked session. */
bool KdcNetplayGated(void);

/* Validates the session before the ROM boots. Returns nonzero when allowed. A session that
 * began in the launcher tells the player when and why its match could not start. */
int KdcNetplayPrepare(bool from_launcher, char *reason, size_t reason_cap);

/* Installs the title's identity, mod-set gate, state digest and isolated
 * netplay save namespace immediately before the framework starts transport. */
int KdcNetplayReady(char *reason, size_t reason_cap);

/* Clears session-only gates and restores the ordinary save namespace when the
 * gameplay loop returns to the launcher or process shutdown. */
void KdcNetplayShutdown(void);

/* The seat of this side in a match: 0, 1, or -1 for a spectator. */
int KdcNetplaySeat(void);

/* The characters of the match, for the rules (casual_rules.c). Kirby until agreed. */
unsigned KdcNetplayCharacter(unsigned player);

/* For a screen where the player chooses a character before the match. Without one, the
 * choice for player 1 in the settings counts, in either seat.
 * Before the session starts: the match waits until the player chose. */
void KdcNetplayUseCharacterScreen(bool use);
/* True while the match waits for this player's choice. */
bool KdcNetplayAwaitsCharacter(void);
/* This player's choice, KDC_CHARACTER_*. It may change until the match is agreed; false when
 * it is too late or no character. */
bool KdcNetplayChooseCharacter(unsigned character);
/* What the other player has chosen so far. False while that is unknown. */
bool KdcNetplayPeerCharacter(unsigned *character);

#endif /* KDC_NETPLAY_H */
