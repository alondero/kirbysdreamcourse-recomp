#ifndef KDC_GAME_EFFECTS_H
#define KDC_GAME_EFFECTS_H

#include <stdbool.h>

/* Which particles the game's events make: docs/diorama.md. */
void KdcGameEffectsInitialize(void);
/* Before a live frame: takes the settings. */
void KdcGameEffectsConfigure(void);
/* Something of docs/diorama.md is on, so the course is always composed here. */
bool KdcGameEffectsAny(void);
/* After a live frame, before the view is captured. */
void KdcGameEffectsFrameEnd(void);

#endif
