#ifndef KDC_AUDIO_TEMPO_H
#define KDC_AUDIO_TEMPO_H

/* Music at its own pitch while the game runs faster than real time.
 *
 * The sound processor makes two or three times the samples that the speakers can play. This
 * plays short stretches of them and skips what lies between, joined where the waves fit
 * (overlap-add with a similarity search). The first stretch continues the sound before it,
 * and the end of a fast part runs into the ordinary sound after it, so nothing clicks. */

#include <stdbool.h>
#include <stdint.h>

/* Take `frames` new stereo samples and write what should be played to `out` (`capacity`
 * frames). `queued` is how many frames still wait to be played: it sets how much is skipped.
 * `finish` ends the fast part and gives out all that is left. Returns the frames written. */
int KdcAudioTempo(const int16_t *in, int frames, int queued, bool finish,
                  int16_t *out, int capacity);
void KdcAudioTempoReset(void);

#endif
