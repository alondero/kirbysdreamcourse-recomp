#ifndef KDC_GAME_AUDIO_H
#define KDC_GAME_AUDIO_H

/* The game's sound as the player wants it: volumes for music and effects, effects placed from
 * left to right, and a soundtrack of the player's own. docs/soundtracks.md. It listens to the
 * sound processor and never writes to it. */

#include <stdbool.h>
#include <stddef.h>

/* Where packs are looked for when none is chosen. */
void KdcGameAudioSetFolder(const char *folder);
/* Once after each live frame. */
void KdcGameAudioFrame(void);
/* Another state was loaded, not by a rollback. */
void KdcGameAudioLoaded(void);
void KdcGameAudioShutdown(void);

/* For the launcher: checks the pack that would play. `path` may be empty. */
bool KdcGameAudioInspect(const char *path, char *status, size_t size);

#endif
