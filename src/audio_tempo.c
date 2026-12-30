/* See audio_tempo.h. */
#include "audio_tempo.h"

#include <math.h>
#include <string.h>

enum {
    /* In frames of the sound processor's 32 kHz. */
    STRETCH = 1280,          /* played in one piece, 40 ms */
    OVERLAP = 256,           /* the crossfade at its start */
    SEARCH = 480,            /* how far the next piece may move to fit */
    PLAYED = STRETCH - OVERLAP,
    NEEDED = SEARCH + STRETCH,
    HELD = 16384,
    /* With this much waiting to be played, exactly three of three frames' samples fit. */
    QUEUE_WANTED = 2800, QUEUE_STEP = 1000,
};
static int16_t held[HELD * 2];
static int held_frames;
static int16_t tail[OVERLAP * 2];    /* what would have followed the last piece */
static bool have_tail;
static double skip;                  /* frames of input still to pass over */

void KdcAudioTempoReset(void)
{
    held_frames = 0;
    have_tail = false;
    skip = 0;
}

static void Drop(int frames)
{
    if (frames > held_frames) frames = held_frames;
    held_frames -= frames;
    memmove(held, held + frames * 2, (size_t)held_frames * 2 * sizeof(int16_t));
}

/* Where within `range` the held sound continues the tail best. */
static int BestFit(int range)
{
    int best = 0;
    double best_score = -2;
    for (int at = 0; at <= range; at += 4) {
        double product = 0, energy = 1;
        for (int i = 0; i < OVERLAP; i += 4) {
            const double a = tail[i * 2] + tail[i * 2 + 1];
            const double b = held[(at + i) * 2] + held[(at + i) * 2 + 1];
            product += a * b;
            energy += b * b;
        }
        const double score = product / sqrt(energy);
        if (score > best_score || !at) {
            best_score = score;
            best = at;
        }
    }
    return best;
}

static void Join(int16_t *out, const int16_t *next)
{
    for (int i = 0; i < OVERLAP; ++i)
        for (int c = 0; c < 2; ++c)
            out[i * 2 + c] = (int16_t)((tail[i * 2 + c] * (OVERLAP - i) + next[i * 2 + c] * i) /
                                       OVERLAP);
}

int KdcAudioTempo(const int16_t *in, int frames, int queued, bool finish,
                  int16_t *out, int capacity)
{
    int written = 0;
    if (frames > HELD - held_frames) frames = HELD - held_frames;
    if (frames > 0) {
        memcpy(held + held_frames * 2, in, (size_t)frames * 2 * sizeof(int16_t));
        held_frames += frames;
    }
    for (;;) {
        const int pass = skip < held_frames ? (int)skip : held_frames;
        Drop(pass);
        skip -= pass;
        if (skip >= 1 || held_frames < NEEDED || capacity - written < PLAYED) break;
        const int at = have_tail ? BestFit(SEARCH) : 0;
        const int16_t *piece = held + at * 2;
        int16_t *to = out + written * 2;
        memcpy(to, piece, PLAYED * 2 * sizeof(int16_t));
        if (have_tail) Join(to, piece);
        memcpy(tail, piece + PLAYED * 2, sizeof(tail));
        have_tail = true;
        double speed = 3 + (double)(queued + written - QUEUE_WANTED) / QUEUE_STEP;
        speed = speed < 1 ? 1 : speed > 6 ? 6 : speed;
        /* At normal speed the next piece starts where this one's crossfade does. */
        skip = speed == 1 ? at + PLAYED : speed * PLAYED;
        written += PLAYED;
    }
    if (!finish) return written;
    /* The rest runs on into the sound after it: only its start can move. */
    skip = 0;
    int left = held_frames;
    if (left > capacity - written) {
        Drop(left - (capacity - written));
        left = held_frames;
    }
    if (left >= OVERLAP) {
        const int range = left - OVERLAP < SEARCH ? left - OVERLAP : SEARCH;
        const int at = have_tail ? BestFit(range) : 0;
        left -= at;
        memcpy(out + written * 2, held + at * 2, (size_t)left * 2 * sizeof(int16_t));
        if (have_tail) Join(out + written * 2, held + at * 2);
        written += left;
    } else if (left > 0) {
        memcpy(out + written * 2, held, (size_t)left * 2 * sizeof(int16_t));
        written += left;
    }
    KdcAudioTempoReset();
    return written;
}
