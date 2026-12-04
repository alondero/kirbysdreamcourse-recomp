#ifndef KDC_NETPLAY_H
#define KDC_NETPLAY_H

#include <stdbool.h>
#include <stddef.h>

/* True from the accepted netplay launch onward. Kirby uses this to keep
 * stateful host-side custom modes out of a networked session. */
bool KdcNetplayGated(void);

/* Validates the session before the ROM boots. Returns nonzero when allowed. */
int KdcNetplayPrepare(char *reason, size_t reason_cap);

/* Installs the title's identity, mod-set gate, state digest and isolated
 * netplay save namespace immediately before the framework starts transport. */
int KdcNetplayReady(char *reason, size_t reason_cap);

/* Clears session-only gates and restores the ordinary save namespace when the
 * gameplay loop returns to the launcher or process shutdown. */
void KdcNetplayShutdown(void);

#endif /* KDC_NETPLAY_H */
