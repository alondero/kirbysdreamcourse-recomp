#ifndef KDC_LOOK_OFFER_H
#define KDC_LOOK_OFFER_H

#include "window_screens.h"

/* The question whether a player who has never seen the 3D look wants it, over the frozen game.
 * The launcher asks it too (launcher_settings.c), but many players start past the launcher.
 * kdc_config.h says who is asked. */
extern const KdcScreen kKdcLookOffer;

/* Called once with the answer, after the screen has closed. */
void KdcLookOfferConnect(void (*answer)(bool modern));

#endif
