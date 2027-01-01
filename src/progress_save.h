#ifndef KDC_PROGRESS_SAVE_H
#define KDC_PROGRESS_SAVE_H

#include <stdbool.h>

/* The game keeps its progress in battery memory, and the host writes that to disk when it
 * closes. This writes it soon after the game has changed it, so a crash or a lost battery
 * charge costs nothing that was already won. Only the player's own progress: the saves of
 * practice, replays and matches are written by whoever opened them. */

/* After each frame. `own` is whether battery memory now holds the player's progress. */
void KdcProgressFrame(bool own);
/* Another state took the place of the game: what it holds is not written until the game
 * itself changes it. */
void KdcProgressStateLoaded(void);

#endif
