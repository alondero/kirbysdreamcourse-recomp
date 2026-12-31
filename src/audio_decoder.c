/* See audio_decoder.h. The decoders are third_party/audio, unchanged. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700       /* fseeko */
#endif
#include "audio_decoder.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#endif

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpragmas"
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/audio/stb_vorbis.c"
#undef L
#undef C
#undef R
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include "../third_party/audio/dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include "../third_party/audio/dr_wav.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

struct KdcDecoder {
    FILE *file;
    stb_vorbis *vorbis;
    drflac *flac;
    drwav wav;
    bool has_wav;
    int rate, channels;
    int64_t length;
    int64_t loop_start, loop_end, loop_length;      /* -1: not in the file */
};

/* Files may be larger than a long says on Windows. */
#ifdef _WIN32
#define SeekFile _fseeki64
#define TellFile _ftelli64
#else
#define SeekFile fseeko
#define TellFile ftello
#endif

FILE *KdcOpenAudioFile(const char *path)
{
#ifdef _WIN32
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *wide = size > 0 ? malloc((size_t)size * sizeof(*wide)) : NULL;
    FILE *file = wide && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, size) ?
        _wfopen(wide, L"rb") : NULL;
    free(wide);
    return file;
#else
    return fopen(path, "rb");
#endif
}

static bool EndsWith(const char *path, const char *ending)
{
    const size_t length = strlen(path), tail = strlen(ending);
    if (length < tail) return false;
    for (size_t i = 0; i < tail; ++i)
        if (tolower((unsigned char)path[length - tail + i]) != ending[i]) return false;
    return true;
}

static void Comment(KdcDecoder *d, const char *text, size_t length)
{
    static const char *const kKeys[] = {"LOOPSTART=", "LOOPEND=", "LOOPLENGTH="};
    int64_t *const values[] = {&d->loop_start, &d->loop_end, &d->loop_length};
    for (unsigned k = 0; k < 3; ++k) {
        const size_t key = strlen(kKeys[k]);
        if (length <= key || length - key > 15) continue;
        size_t at = 0;
        while (at < key && toupper((unsigned char)text[at]) == kKeys[k][at]) ++at;
        if (at < key) continue;
        int64_t value = 0;
        for (; at < length && isdigit((unsigned char)text[at]); ++at) value = value * 10 + text[at] - '0';
        if (at == length) *values[k] = value;
    }
}

/* dr_flac gives one pointer to all of these, and the comments go to the decoder. */
static FILE *FileOf(void *user) { return ((KdcDecoder *)user)->file; }
static size_t FlacRead(void *user, void *out, size_t bytes) { return fread(out, 1, bytes, FileOf(user)); }
static drflac_bool32 FlacSeek(void *user, int offset, drflac_seek_origin origin)
{
    return !SeekFile(FileOf(user), offset, origin == DRFLAC_SEEK_CUR ? SEEK_CUR :
                  origin == DRFLAC_SEEK_END ? SEEK_END : SEEK_SET);
}
static drflac_bool32 FlacTell(void *user, drflac_int64 *at)
{
    *at = TellFile(FileOf(user));
    return *at >= 0;
}
static void FlacMeta(void *user, drflac_metadata *meta)
{
    if (meta->type != DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) return;
    drflac_vorbis_comment_iterator comments;
    drflac_init_vorbis_comment_iterator(&comments, meta->data.vorbis_comment.commentCount,
                                        meta->data.vorbis_comment.pComments);
    drflac_uint32 length;
    const char *text;
    while ((text = drflac_next_vorbis_comment(&comments, &length)) != NULL) Comment(user, text, length);
}

static size_t WavRead(void *user, void *out, size_t bytes) { return fread(out, 1, bytes, user); }
static drwav_bool32 WavSeek(void *user, int offset, drwav_seek_origin origin)
{
    return !SeekFile(user, offset, origin == DRWAV_SEEK_CUR ? SEEK_CUR :
                  origin == DRWAV_SEEK_END ? SEEK_END : SEEK_SET);
}
static drwav_bool32 WavTell(void *user, drwav_int64 *at)
{
    *at = TellFile(user);
    return *at >= 0;
}

static bool OpenStream(KdcDecoder *d, const char *path)
{
    if (EndsWith(path, ".ogg")) {
        int error = 0;
        d->vorbis = stb_vorbis_open_file(d->file, 0, &error, NULL);
        if (!d->vorbis) return false;
        const stb_vorbis_info info = stb_vorbis_get_info(d->vorbis);
        d->rate = (int)info.sample_rate;
        d->channels = info.channels;
        d->length = stb_vorbis_stream_length_in_samples(d->vorbis);
        const stb_vorbis_comment comments = stb_vorbis_get_comment(d->vorbis);
        for (int i = 0; i < comments.comment_list_length; ++i)
            Comment(d, comments.comment_list[i], strlen(comments.comment_list[i]));
        return d->length > 0;
    }
    if (EndsWith(path, ".flac")) {
        d->flac = drflac_open_with_metadata(FlacRead, FlacSeek, FlacTell, FlacMeta, d, NULL);
        if (!d->flac) return false;
        d->rate = (int)d->flac->sampleRate;
        d->channels = d->flac->channels;
        d->length = (int64_t)d->flac->totalPCMFrameCount;
        return true;
    }
    if (EndsWith(path, ".wav")) {
        d->has_wav = drwav_init(&d->wav, WavRead, WavSeek, WavTell, d->file, NULL);
        if (!d->has_wav) return false;
        d->rate = (int)d->wav.sampleRate;
        d->channels = d->wav.channels;
        d->length = (int64_t)d->wav.totalPCMFrameCount;
        return true;
    }
    return false;
}

KdcDecoder *KdcDecoderOpen(const char *path)
{
    KdcDecoder *d = calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->loop_start = d->loop_end = d->loop_length = -1;
    d->file = KdcOpenAudioFile(path);
    if (!d->file || !OpenStream(d, path) || d->channels < 1 || d->channels > 2 ||
        d->rate < 8000 || d->rate > 192000 || d->length < 1 || d->length > INT64_MAX / 8) {
        KdcDecoderClose(d);
        return NULL;
    }
    return d;
}

void KdcDecoderClose(KdcDecoder *d)
{
    if (!d) return;
    if (d->vorbis) stb_vorbis_close(d->vorbis);
    if (d->flac) drflac_close(d->flac);
    if (d->has_wav) drwav_uninit(&d->wav);
    if (d->file) fclose(d->file);
    free(d);
}

int KdcDecoderRate(const KdcDecoder *d) { return d->rate; }
int64_t KdcDecoderLength(const KdcDecoder *d) { return d->length; }

bool KdcDecoderLoop(const KdcDecoder *d, int64_t *start, int64_t *end)
{
    if (d->loop_start < 0) return false;
    *start = d->loop_start;
    *end = d->loop_end >= 0 ? d->loop_end : d->loop_length > 0 ? d->loop_start + d->loop_length : -1;
    return true;
}

int KdcDecoderRead(KdcDecoder *d, int16_t *stereo, int frames)
{
    int done = 0;
    while (done < frames) {
        int16_t *out = stereo + done * 2;
        const int want = frames - done;
        int got = 0;
        if (d->vorbis) got = stb_vorbis_get_samples_short_interleaved(d->vorbis, 2, out, want * 2);
        else if (d->flac) got = (int)drflac_read_pcm_frames_s16(d->flac, (drflac_uint64)want, out);
        else got = (int)drwav_read_pcm_frames_s16(&d->wav, (drwav_uint64)want, out);
        if (got <= 0) break;
        if (d->channels == 1 && !d->vorbis)
            for (int i = got; i-- > 0;) out[i * 2] = out[i * 2 + 1] = out[i];
        done += got;
    }
    return done;
}

bool KdcDecoderSeek(KdcDecoder *d, int64_t frame)
{
    if (frame < 0 || frame >= d->length) return false;
    if (d->vorbis) return frame <= UINT_MAX && stb_vorbis_seek(d->vorbis, (unsigned)frame) != 0;
    if (d->flac) return drflac_seek_to_pcm_frame(d->flac, (drflac_uint64)frame) != 0;
    return drwav_seek_to_pcm_frame(&d->wav, (drwav_uint64)frame) != 0;
}
