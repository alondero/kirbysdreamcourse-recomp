/* Drives the soundtrack player from the command line of tests/test_audio_pack.py. */
#include "audio_decoder.h"
#include "audio_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

enum { BLOCK = 256 };

static int Show(const char *path)
{
    static KdcAudioPack pack;
    char error[256] = "";
    const bool ok = KdcAudioPackLoad(path, &pack, error, sizeof(error));
    printf("%s|%s|%u|%u|%s\n", ok ? "ok" : "no", pack.name, pack.tracks, pack.rejected, error);
    for (unsigned i = 0; ok && i < KDC_SONGS; ++i) {
        const KdcPackTrack *track = &pack.track[i];
        if (track->file[0])
            printf("0x%02x|%s|%d|%lld|%lld|%.4f\n", KDC_SONG_FIRST + i, track->file, track->loop,
                   (long long)track->loop_start, (long long)track->loop_end, track->gain);
    }
    return 0;
}

/* Plays by a list of lines "block song level paused", each from that block on. */
static int Render(const char *path, int rate, int blocks, const char *orders, const char *out)
{
    static KdcAudioPack pack;
    char error[256] = "";
    if (!KdcAudioPackLoad(path, &pack, error, sizeof(error))) { fprintf(stderr, "%s\n", error); return 1; }
    KdcMusicSetPack(&pack);
    FILE *file = fopen(out, "wb");
    if (!file) return 1;
    KdcMusicState state = {.rate = rate};
    int next = -1;
    unsigned song = 0;
    float level = 0;
    int paused = 0, used = 0;
    for (int block = 0; block < blocks; ++block) {
        for (;;) {
            if (next < 0 && sscanf(orders, "%d %x %f %d;%n", &next, &song, &level, &paused, &used) == 4) orders += used;
            if (next < 0 || next > block) break;
            state.song = song;
            state.level = level;
            state.paused = paused != 0;
            next = -1;
        }
        const bool covered = KdcMusicFollow(&state);
        if (!block || covered != (state.song != 0)) printf("block %d covered %d\n", block, covered);
        while (KdcMusicPump()) {}
        int16_t mix[BLOCK * 2] = {0};
        KdcMusicMix(mix, BLOCK);
        fwrite(mix, sizeof(mix), 1, file);
    }
    const KdcMusicStatus status = KdcMusicStatusNow();
    printf("loops %u starved %u song 0x%02x\n", status.loops, status.starved, status.song);
    KdcMusicSetPack(NULL);
    return fclose(file) ? 1 : 0;
}

/* A read after a seek must give what a read from the start gives there. */
static int Seek(const char *path)
{
    KdcDecoder *decoder = KdcDecoderOpen(path);
    if (!decoder) return 1;
    const int64_t length = KdcDecoderLength(decoder);
    int16_t *all = malloc((size_t)length * 4), part[512];
    if (!all || KdcDecoderRead(decoder, all, (int)length) != length) return 2;
    if (KdcDecoderRead(decoder, part, 1)) return 3;
    for (int64_t at = 0; at < length - 256; at += 1777) {
        if (!KdcDecoderSeek(decoder, at) || KdcDecoderRead(decoder, part, 256) != 256) return 4;
        if (memcmp(part, all + at * 2, sizeof(part))) { fprintf(stderr, "seek to %lld differs\n", (long long)at); return 5; }
    }
    if (KdcDecoderSeek(decoder, length)) return 6;
    KdcDecoderClose(decoder);
    free(all);
    return 0;
}

#ifdef _WIN32
/* main's own arguments are in the system's code page, which has no room for every name. */
static char **Utf8Arguments(int *count)
{
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), count);
    char **out = wide ? calloc((size_t)*count + 1, sizeof(*out)) : NULL;
    for (int i = 0; out && i < *count; ++i) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, NULL, 0, NULL, NULL);
        out[i] = malloc((size_t)size);
        if (!out[i]) return NULL;
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, out[i], size, NULL, NULL);
    }
    return out;
}
#endif

int main(int argc, char **argv)
{
#ifdef _WIN32
    argv = Utf8Arguments(&argc);
    if (!argv) return 3;
#endif
    if (argc == 3 && !strcmp(argv[1], "show")) return Show(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "seek")) return Seek(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "find")) {
        char path[KDC_SOUNDTRACK_PATH_MAX];
        puts(KdcAudioPackFind(argv[2], path, sizeof(path)) ? path : "none");
        return 0;
    }
    if (argc == 7 && !strcmp(argv[1], "render"))
        return Render(argv[2], atoi(argv[3]), atoi(argv[4]), argv[5], argv[6]);
    return 2;
}
