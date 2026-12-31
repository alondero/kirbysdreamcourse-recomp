#ifndef KDC_GAME_EFFECTS_H
#define KDC_GAME_EFFECTS_H

#include <stdbool.h>

/* Which particles the game's events make: docs/diorama.md. */
void KdcGameEffectsInitialize(void);
/* Before a live frame: takes the settings. `depth`: a display shader reads the course's depth. */
void KdcGameEffectsConfigure(bool depth);
/* Something of docs/diorama.md is on, so the course is always composed here. */
bool KdcGameEffectsAny(void);
/* After a live frame, before the view is captured. */
void KdcGameEffectsFrameEnd(void);

/* The ball of a seat, in cells and elevation steps. */
void KdcGameBall(unsigned seat, double at[3]);
/* Where such a point appears in the picture that is presented now, orbited or original. */
bool KdcProjectToPicture(double u, double v, double z, int width, int height,
                         double alpha, double *sx, double *sy);

#endif
