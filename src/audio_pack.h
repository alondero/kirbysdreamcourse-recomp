#ifndef KDC_AUDIO_PACK_H
#define KDC_AUDIO_PACK_H

/* Soundtracks that the player supplies: a folder with a pack.json that names an Ogg Vorbis,
 * FLAC or WAV file for the game's songs. Songs without one keep the original music.
 * docs/soundtracks.md. Nothing here knows the emulated machine; game_audio.c does. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The song numbers of the USA game that carry a tune. */
enum { KDC_SONG_FIRST = 0x7f, KDC_SONG_LAST = 0x9e, KDC_SONGS = KDC_SONG_LAST - KDC_SONG_FIRST + 1 };

/* The key of a song in pack.json, or NULL. Zero for an unknown key; "0x89" works too. */
const char *KdcSongName(unsigned song);
unsigned KdcSongFromName(const char *name);

enum { KDC_SOUNDTRACK_PATH_MAX = 1024, KDC_TRACK_FILE_MAX = 240 };

typedef struct KdcPackTrack {
    char file[KDC_TRACK_FILE_MAX];   /* empty: the original music */
    bool loop, loop_given;          /* and whether pack.json says so itself */
    int64_t loop_start, loop_end;   /* in samples of the file; -1 where not given */
    float gain;                     /* a factor */
} KdcPackTrack;

typedef struct KdcAudioPack {
    char folder[KDC_SOUNDTRACK_PATH_MAX];
    char name[96];
    unsigned tracks;                /* how many songs have a file */
    unsigned rejected;              /* how many were named but cannot be played */
    KdcPackTrack track[KDC_SONGS];
} KdcAudioPack;

/* Reads the text of a pack.json. */
bool KdcAudioPackParse(const char *json, size_t length, KdcAudioPack *pack, char *error, size_t size);
/* Reads `path`, a folder or the pack.json in it, and opens each file once. Files that cannot
 * be played are taken out and `error` says why; false when nothing is left. */
bool KdcAudioPackLoad(const char *path, KdcAudioPack *pack, char *error, size_t size);
/* The first folder of `folder` that holds a pack.json, by name. */
bool KdcAudioPackFind(const char *folder, char *path, size_t size);

/* ---- The player ----------------------------------------------------------------------
 * Three callers. The game thread says what should sound (Follow), a worker decodes ahead
 * (Pump), and the audio thread takes finished samples (Mix), without locks or allocation. */

/* Stops at once and forgets the old pack. No Pump or Mix may run meanwhile. NULL for none. */
void KdcMusicSetPack(const KdcAudioPack *pack);

typedef struct KdcMusicState {
    unsigned song;          /* what the game plays; 0 for none */
    bool paused;
    float level;            /* 0 to 1: the volume setting times the game's own fade */
    int rate;               /* of the output, in Hz */
} KdcMusicState;

/* Once per frame. True if the pack plays this song, so the original must be silent. */
bool KdcMusicFollow(const KdcMusicState *state);
/* Decodes until every playing track is some way ahead. True if there was work. */
bool KdcMusicPump(void);
/* Adds the music to `frames` stereo samples. */
void KdcMusicMix(int16_t *stereo, int frames);

typedef struct KdcMusicStatus {
    unsigned song;          /* that the pack plays now */
    unsigned loops;         /* how often it went back to its loop point, as decoded */
    unsigned starved;       /* output frames that came too early for the worker */
    bool failed;            /* the song's file broke after it was checked */
} KdcMusicStatus;
KdcMusicStatus KdcMusicStatusNow(void);

/* The levels of both sides for effects at `x`, from -1 at the left edge to 1 at the right:
 * the same power everywhere, and never silent on one side. */
void KdcEffectPlacement(double x, double *left, double *right);

#endif
