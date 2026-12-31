/* Plays the tracks of a soundtrack pack: see audio_pack.h.
 *
 * A deck is one playing file. The worker fills its ring with samples at the output's rate,
 * loops included, and the audio thread empties it. A song that ends early fades on its own deck
 * while the next one starts on another. Each field of a deck has one writer; `stage` hands the
 * deck from thread to thread. */
#include "audio_pack.h"
#include "audio_decoder.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DECKS = 4,
    RING = 1 << 15,             /* frames: 0.7 s at 48 kHz */
    CHUNK = 1024,
    TAPS = 48, HALF = TAPS / 2, PHASES_MAX = 1024,
    GLIDE_MS = 12,              /* a step of the volume */
    LEAVE_MS = 450              /* a song that gives way to another, or to silence */
};

typedef enum {
    FREE,       /* the game thread may take it */
    OPENING,    /* taken: the worker opens the file */
    PLAYING,    /* the worker writes the ring and the audio thread reads it */
    SPENT,      /* faded out: the worker closes the file */
} Stage;

typedef struct {
    int in, out;                /* steps of the rate: `in` samples become `out` */
    int phases;
    float *table;               /* phases x TAPS */
    double at;                  /* of the next output sample, in input samples */
    float input[(CHUNK + TAPS) * 2];
    int filled;                 /* frames in `input`; the first is input sample `first` */
    int64_t first;
    bool flushed;
} Resampler;

typedef struct {
    atomic_int stage;
    /* Set by the game thread while it owns the deck. */
    KdcPackTrack track;
    char path[KDC_SOUNDTRACK_PATH_MAX + KDC_TRACK_FILE_MAX];
    int rate;
    /* Orders of the game thread. */
    atomic_int level;           /* in 65536ths */
    atomic_bool leaving, held;
    /* The worker's. */
    KdcDecoder *decoder;
    Resampler resampler;
    int64_t position;           /* in the file */
    bool source_over;
    int16_t *ring;
    atomic_uint written;
    atomic_uint loops;
    atomic_bool over;           /* nothing more will be written */
    atomic_bool failed;
    /* The audio thread's. */
    atomic_uint taken;
    float now;                  /* the level as it glides */
    bool begun;
} Deck;

static KdcAudioPack pack;
static bool has_pack;
static bool broken[KDC_SONGS];
static Deck decks[DECKS];
static int16_t rings[DECKS][RING * 2];
static int playing = -1;        /* the game thread's: the deck of the song that plays */
static unsigned playing_song;
static atomic_uint starved;

/* ---- The worker ------------------------------------------------------------------------- */

static int Gcd(int a, int b) { return b ? Gcd(b, a % b) : a; }

static double Bessel(double x)
{
    double sum = 1, term = 1;
    for (int k = 1; k < 32; ++k) sum += term *= (x / (2 * k)) * (x / (2 * k));
    return sum;
}

/* A windowed sinc for each place between two input samples. */
static bool ResamplerOpen(Resampler *r, int in, int out)
{
    static const double kPi = 3.14159265358979323846, kBeta = 8.5;
    const int common = Gcd(in, out);
    r->in = in / common;
    r->out = out / common;
    r->phases = r->out < PHASES_MAX ? r->out : PHASES_MAX;
    r->at = 0;
    r->flushed = false;
    /* The file is taken to be silent before its first sample. */
    memset(r->input, 0, sizeof(r->input));
    r->filled = HALF;
    r->first = -HALF;
    r->table = NULL;
    if (in == out) return true;
    r->table = malloc((size_t)r->phases * TAPS * sizeof(float));
    if (!r->table) return false;
    const double pass = in > out ? (double)out / in * 0.95 : 0.97;
    for (int p = 0; p < r->phases; ++p) {
        double sum = 0, row[TAPS];
        for (int t = 0; t < TAPS; ++t) {
            const double x = t - (HALF - 1) - (double)p / r->phases;
            const double edge = x / HALF;
            const double window = fabs(edge) >= 1 ? 0 : Bessel(kBeta * sqrt(1 - edge * edge)) / Bessel(kBeta);
            sum += row[t] = (x == 0 ? pass : sin(kPi * pass * x) / (kPi * x)) * window;
        }
        for (int t = 0; t < TAPS; ++t) r->table[p * TAPS + t] = (float)(row[t] / sum);
    }
    return true;
}

/* The next samples of the track: over the loop and on, or to the end. */
static int Source(Deck *deck, int16_t *out, int frames)
{
    const KdcPackTrack *track = &deck->track;
    int done = 0;
    bool wrapped = false;
    while (done < frames && !deck->source_over) {
        const int64_t end = track->loop ? track->loop_end : KdcDecoderLength(deck->decoder);
        int want = frames - done;
        if (want > end - deck->position) want = (int)(end - deck->position);
        const int got = want > 0 ? KdcDecoderRead(deck->decoder, out + done * 2, want) : 0;
        done += got;
        deck->position += got;
        if (got) wrapped = false;
        if (got == want && deck->position < end) continue;
        /* The end, or a file that is shorter than it said. */
        if (!track->loop || wrapped || !KdcDecoderSeek(deck->decoder, track->loop_start)) {
            deck->source_over = true;
            break;
        }
        wrapped = true;         /* going back twice without a sample would never end */
        deck->position = track->loop_start;
        atomic_fetch_add_explicit(&deck->loops, 1, memory_order_relaxed);
    }
    return done;
}

static int16_t Clip(float value)
{
    return (int16_t)(value >= 32767 ? 32767 : value <= -32768 ? -32768 : lrintf(value));
}

/* Input for the filter: moves what is still needed to the front and reads on. */
static bool Refill(Deck *deck)
{
    Resampler *r = &deck->resampler;
    const int64_t keep = (int64_t)floor(r->at) - (HALF - 1);
    int drop = keep > r->first ? (int)(keep - r->first) : 0;
    if (drop > r->filled) drop = r->filled;
    r->filled -= drop;
    memmove(r->input, r->input + drop * 2, (size_t)r->filled * 2 * sizeof(float));
    r->first += drop;
    int16_t raw[CHUNK * 2];
    int got = Source(deck, raw, CHUNK);
    if (!got) {
        if (r->flushed) return false;
        r->flushed = true;      /* silence behind the last sample, for the filter */
        memset(raw, 0, sizeof(raw));
        got = HALF + 1;
    }
    for (int i = 0; i < got * 2; ++i) r->input[r->filled * 2 + i] = raw[i];
    r->filled += got;
    return true;
}

static int Resample(Deck *deck, int16_t *out, int frames)
{
    Resampler *r = &deck->resampler;
    int done = 0;
    while (done < frames) {
        const int64_t base = (int64_t)floor(r->at);
        while (base + HALF + 1 >= r->first + r->filled)     /* a phase may round up to the next */
            if (!Refill(deck)) return done;
        const int phase = (int)((r->at - (double)base) * r->phases + 0.5);
        const float *row = r->table + (phase == r->phases ? 0 : phase) * TAPS;
        const float *in = r->input + (base + (phase == r->phases) - (HALF - 1) - r->first) * 2;
        float left = 0, right = 0;
        for (int t = 0; t < TAPS; ++t) {
            left += row[t] * in[t * 2];
            right += row[t] * in[t * 2 + 1];
        }
        out[done * 2] = Clip(left);
        out[done * 2 + 1] = Clip(right);
        ++done;
        r->at += (double)r->in / r->out;
    }
    return done;
}

static void Open(Deck *deck)
{
    deck->position = 0;
    deck->source_over = false;
    deck->decoder = KdcDecoderOpen(deck->path);
    const bool ok = deck->decoder && KdcDecoderLength(deck->decoder) >= deck->track.loop_end &&
                    ResamplerOpen(&deck->resampler, KdcDecoderRate(deck->decoder), deck->rate);
    if (!ok) {
        atomic_store(&deck->failed, true);
        atomic_store(&deck->over, true);
    }
}

static bool Fill(Deck *deck)
{
    if (!deck->decoder || atomic_load_explicit(&deck->over, memory_order_relaxed)) return false;
    bool worked = false;
    for (;;) {
        const unsigned at = atomic_load_explicit(&deck->written, memory_order_relaxed);
        const unsigned room = RING - (at - atomic_load_explicit(&deck->taken, memory_order_acquire));
        if (room < CHUNK) return worked;
        /* `written` only grows by whole chunks until the end, so a chunk never wraps. */
        int16_t *out = deck->ring + (at % RING) * 2;
        const int got = deck->resampler.table ? Resample(deck, out, CHUNK) : Source(deck, out, CHUNK);
        atomic_store_explicit(&deck->written, at + (unsigned)got, memory_order_release);
        worked = true;
        if (got < CHUNK) {
            atomic_store_explicit(&deck->over, true, memory_order_release);
            return true;
        }
    }
}

static void Close(Deck *deck)
{
    KdcDecoderClose(deck->decoder);
    deck->decoder = NULL;
    free(deck->resampler.table);
    deck->resampler.table = NULL;
}

bool KdcMusicPump(void)
{
    bool worked = false;
    for (unsigned i = 0; i < DECKS; ++i) {
        Deck *deck = &decks[i];
        switch (atomic_load_explicit(&deck->stage, memory_order_acquire)) {
        case OPENING:
            Open(deck);
            Fill(deck);
            atomic_store_explicit(&deck->stage, PLAYING, memory_order_release);
            worked = true;
            break;
        case PLAYING:
            worked |= Fill(deck);
            break;
        case SPENT:
            Close(deck);
            atomic_store_explicit(&deck->stage, FREE, memory_order_release);
            worked = true;
            break;
        default:
            break;
        }
    }
    return worked;
}

/* ---- The audio thread ------------------------------------------------------------------- */

static void MixDeck(Deck *deck, int16_t *stereo, int frames)
{
    const bool leaving = atomic_load_explicit(&deck->leaving, memory_order_relaxed);
    const bool held = atomic_load_explicit(&deck->held, memory_order_relaxed);
    const float level = atomic_load_explicit(&deck->level, memory_order_relaxed) / 65536.0f;
    if (!deck->begun) {
        /* The first note comes at full level, not faded in. */
        deck->now = leaving || held ? 0 : level;
        deck->begun = true;
    }
    const float goal = leaving || held ? 0 : level;
    const float step = 1000.0f / (deck->rate * (float)(leaving ? LEAVE_MS : GLIDE_MS));
    const bool over = atomic_load_explicit(&deck->over, memory_order_acquire);
    unsigned at = atomic_load_explicit(&deck->taken, memory_order_relaxed);
    const unsigned ready = atomic_load_explicit(&deck->written, memory_order_acquire) - at;
    int i = 0;
    for (; i < frames; ++i) {
        if (deck->now != goal) {
            const float gap = goal - deck->now;
            deck->now = fabsf(gap) <= step ? goal : deck->now + (gap > 0 ? step : -step);
        }
        if (held && deck->now == 0) break;
        if ((unsigned)i >= ready) break;
        const int16_t *in = deck->ring + (at++ % RING) * 2;
        stereo[i * 2] = Clip(stereo[i * 2] + in[0] * deck->now);
        stereo[i * 2 + 1] = Clip(stereo[i * 2 + 1] + in[1] * deck->now);
        if (leaving && deck->now == 0) break;
    }
    if (i < frames && (unsigned)i >= ready && !over && !held && !leaving)
        atomic_fetch_add_explicit(&starved, (unsigned)(frames - i), memory_order_relaxed);
    atomic_store_explicit(&deck->taken, at, memory_order_release);
    if (leaving && (deck->now == 0 || (over && (unsigned)i >= ready)))
        atomic_store_explicit(&deck->stage, SPENT, memory_order_release);
}

void KdcMusicMix(int16_t *stereo, int frames)
{
    for (unsigned i = 0; i < DECKS; ++i)
        if (atomic_load_explicit(&decks[i].stage, memory_order_acquire) == PLAYING) MixDeck(&decks[i], stereo, frames);
}

/* ---- The game thread -------------------------------------------------------------------- */

void KdcMusicSetPack(const KdcAudioPack *next)
{
    for (unsigned i = 0; i < DECKS; ++i) {
        Close(&decks[i]);
        atomic_store(&decks[i].stage, FREE);
    }
    has_pack = next != NULL;
    if (next) pack = *next;
    memset(broken, 0, sizeof(broken));
    playing = -1;
    playing_song = 0;
    atomic_store(&starved, 0);
}

static void Leave(void)
{
    if (playing >= 0) atomic_store_explicit(&decks[playing].leaving, true, memory_order_relaxed);
    playing = -1;
    playing_song = 0;
}

static void Start(unsigned song, int rate, int level)
{
    for (int i = 0; i < DECKS; ++i) {
        Deck *deck = &decks[i];
        if (atomic_load_explicit(&deck->stage, memory_order_acquire) != FREE) continue;
        deck->track = pack.track[song - KDC_SONG_FIRST];
        snprintf(deck->path, sizeof(deck->path), "%s/%s", pack.folder, pack.track[song - KDC_SONG_FIRST].file);
        deck->rate = rate;
        deck->ring = rings[i];
        deck->begun = false;
        atomic_store(&deck->written, 0);
        atomic_store(&deck->taken, 0);
        atomic_store(&deck->loops, 0);
        atomic_store(&deck->over, false);
        atomic_store(&deck->failed, false);
        atomic_store(&deck->leaving, false);
        atomic_store(&deck->held, false);
        atomic_store(&deck->level, level);
        atomic_store_explicit(&deck->stage, OPENING, memory_order_release);
        playing = i;
        playing_song = song;
        return;
    }
    /* All decks are still fading: the next frame tries again. KdcMusicFollow says that the pack
     * plays the song all the same, as a moment of silence is better than one of the other version. */
}

bool KdcMusicFollow(const KdcMusicState *state)
{
    unsigned song = state->song;
    if (playing >= 0 && atomic_load(&decks[playing].failed)) {
        broken[playing_song - KDC_SONG_FIRST] = true;
        Leave();
    }
    if (!has_pack || !KdcSongName(song) || !pack.track[song - KDC_SONG_FIRST].file[0] ||
        broken[song - KDC_SONG_FIRST] || state->rate < 8000) song = 0;
    const float gain = song ? pack.track[song - KDC_SONG_FIRST].gain : 0;
    const float wanted = state->level * gain;
    const int level = (int)(65536 * (wanted < 0 ? 0 : wanted > 4 ? 4 : wanted) + 0.5f);
    if (song != playing_song || (playing >= 0 && decks[playing].rate != state->rate)) {
        Leave();
        if (song) Start(song, state->rate, level);
    }
    if (playing >= 0) {
        atomic_store_explicit(&decks[playing].level, level, memory_order_relaxed);
        atomic_store_explicit(&decks[playing].held, state->paused, memory_order_relaxed);
    }
    return song != 0;
}

KdcMusicStatus KdcMusicStatusNow(void)
{
    KdcMusicStatus status = {.song = playing_song, .starved = atomic_load(&starved)};
    if (playing >= 0) {
        status.loops = atomic_load(&decks[playing].loops);
        status.failed = atomic_load(&decks[playing].failed);
    }
    return status;
}

void KdcEffectPlacement(double x, double *left, double *right)
{
    /* At the very edge the far side still has two fifths of its level. */
    const double angle = (1 + fmax(-1, fmin(1, x)) * 0.5) * 0.78539816339744831;
    *left = cos(angle) * 1.4142135623730951;
    *right = sin(angle) * 1.4142135623730951;
}
