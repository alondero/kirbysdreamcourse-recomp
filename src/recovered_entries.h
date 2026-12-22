#ifndef KDC_RECOVERED_ENTRIES_H
#define KDC_RECOVERED_ENTRIES_H

/* Recovered C that owns its PC on every interpreted arrival, not only on calls:
 * routines the game jumps to, continuations a deadline can resume at, and
 * blocks of game flow (docs/decompilation.md, "Recovered entries"). */

#include <stdbool.h>
#include <stdint.h>

/* USA ROM only. Under SNESRECOMP_LLE_BOUNCE=0 nothing recovered runs, so
 * nothing is registered and observers fall back to interpreter hooks. */
void KdcRecoveredEntriesInstall(void);
void KdcRecoveredEntriesClear(void);
bool KdcRecoveredEntryActive(uint32_t pc);

#endif
