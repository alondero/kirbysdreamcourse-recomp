#ifndef KDC_NETPLAY_MATCH_H
#define KDC_NETPLAY_MATCH_H

#include <stdbool.h>
#include <stdint.h>

/* The course and characters of a network match, once both players agree on them
 * (netplay_setup.h), and their part in the game. See docs/netplay.md. */

/* From KdcNetplayReady, before the transport starts. `mods` is the enabled gameplay set. */
void KdcNetplayMatchPrepare(const char *version, const char *build, const char *mods);
void KdcNetplayMatchEnd(void);
/* Why the players could not agree, or "". */
const char *KdcNetplayMatchRefusal(void);

/* Registers the points where an agreed course starts. */
void KdcNetplayMatchInitialize(void);

/* After every frame of a network match, also one played again after a rollback. */
void KdcNetplayMatchFrame(void);
uint32_t KdcNetplayMatchFrames(void);  /* since it began; goes back with a rollback */

/* The part of a rollback snapshot and of the digest that the game's memory does not hold:
 * whether the agreed course is in use, a hash of the agreement and the number of frames. */
enum { KDC_NETPLAY_MATCH_WORDS = 4 };
void KdcNetplayMatchWrite(uint32_t out[KDC_NETPLAY_MATCH_WORDS]);
bool KdcNetplayMatchValid(const uint32_t in[KDC_NETPLAY_MATCH_WORDS]);
void KdcNetplayMatchRestore(const uint32_t in[KDC_NETPLAY_MATCH_WORDS]);

#endif
