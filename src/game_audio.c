/* See game_audio.h. */
#include "game_audio.h"

#include "audio_pack.h"
#include "common_rtl.h"
#include "desktop/sdl_compat.h"
#include "course_orbit.h"
#include "decomp_scene_memory.h"
#include "decomp_shot_state.h"
#include "course_view.h"
#include "game_effects.h"
#include "host_main.h"
#include "kdc_config.h"
#include "rom_region.h"
#include "snes/apu.h"
#include "snes/dsp.h"
#include "snes/ppu.h"
#include "snes/snes.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int snes_frame_counter;

/* The sound driver's own memory. An effect takes whole voices from the music: the driver marks
 * them, and scales only the others by the volume that $80:B620 sends for fades. */
enum {
    DRIVER_VOLUME = 0x02,           /* as last read from port 2 */
    DRIVER_COMMAND = 0x08,          /* as last obeyed from port 0 */
    DRIVER_EFFECT_VOICES = 0x22,
    DRIVER_PLAY = 0x7e, DRIVER_PAUSE = 0xf0, DRIVER_RESUME = 0xf1
};

/* The two routines that show all of this. Another driver, or none yet, is left alone. */
static const struct { uint16_t address; uint8_t size, code[9]; } kDriver[] = {
    {0x0a22, 6, {0xeb, 0x08, 0xe4, 0x00, 0xc4, 0x08}},                      /* the song command */
    {0x0b9f, 9, {0x2d, 0xe4, 0x22, 0x24, 0x47, 0xd0, 0x03, 0xe4, 0x02}},    /* a voice's volume */
};

enum { NATIVE_RATE = 32040, PATIENCE = 60, DUMP_FRAMES = 4096 };

static char default_folder[KDC_SOUNDTRACK_PATH_MAX];
static char loaded_path[KDC_SETTINGS_PATH_MAX];
static bool loaded_on, have_pack;
static KdcAudioPack pack;
static SDL_Thread *worker;
static atomic_bool worker_stops;

static bool commanded;              /* the driver was told to play, as of the last frame */
static unsigned song, waited;
static bool mixing;
static double placement;            /* of the effects, smoothed */

/* ---- For the tests: docs/soundtracks.md -------------------------------------------------- */

static FILE *log_file, *dump_file;

static void OpenDiagnostics(void)
{
    static bool asked;
    if (asked) return;
    asked = true;
    const char *path = getenv("KDC_AUDIO_LOG");
    if (path && *path) log_file = fopen(path, "w");
    path = getenv("KDC_AUDIO_DUMP");
    if (path && *path) dump_file = fopen(path, "wb");
}

static void Log(bool covered, unsigned level)
{
    static double last_place;
    static unsigned last_song, last_level = 256, last_loops;
    static bool last_covered;
    if (!log_file) return;
    const KdcMusicStatus status = KdcMusicStatusNow();
    if (song != last_song || covered != last_covered) {
        if (song)
            fprintf(log_file, "{\"frame\": %d, \"event\": \"song\", \"song\": \"0x%02x\", \"name\": \"%s\", \"from\": \"%s\"}\n",
                    snes_frame_counter, song, KdcSongName(song) ? KdcSongName(song) : "none", covered ? "pack" : "game");
        else fprintf(log_file, "{\"frame\": %d, \"event\": \"stop\"}\n", snes_frame_counter);
        last_loops = 0;
    }
    if (level != last_level)
        fprintf(log_file, "{\"frame\": %d, \"event\": \"volume\", \"level\": %u}\n", snes_frame_counter, level);
    if (status.loops != last_loops && covered)
        fprintf(log_file, "{\"frame\": %d, \"event\": \"loop\", \"count\": %u}\n", snes_frame_counter, status.loops);
    static unsigned last_starved;
    if (status.starved != last_starved)
        fprintf(log_file, "{\"frame\": %d, \"event\": \"late\", \"samples\": %u}\n", snes_frame_counter,
                last_starved = status.starved);
    if (fabs(placement - last_place) >= 0.05) {
        fprintf(log_file, "{\"frame\": %d, \"event\": \"place\", \"x\": %.2f}\n", snes_frame_counter, placement);
        last_place = placement;
    }
    last_song = song;
    last_covered = covered;
    last_level = level;
    last_loops = status.loops;
    fflush(log_file);
}

/* With KDC_AUDIO_DUMP the music follows the game's clock instead of the speakers', and the
 * finished mix goes to a file: the same run writes the same bytes. */
static void Dump(void)
{
    static int16_t block[DUMP_FRAMES * 2];
    Dsp *dsp = g_snes->apu->dsp;
    for (;;) {
        RtlApuLock();
        uint32_t frames = dsp_available(dsp);
        if (frames > DUMP_FRAMES) frames = DUMP_FRAMES;
        for (uint32_t i = 0; i < frames; ++i) dsp_peek(dsp, i, &block[i * 2], &block[i * 2 + 1]);
        dsp_advance(dsp, frames);
        RtlApuUnlock();
        if (!frames) return;
        while (KdcMusicPump()) {}
        KdcMusicMix(block, (int)frames);
        if (dump_file && fwrite(block, 2 * sizeof(int16_t), frames, dump_file) != frames) {
            fputs("KDC_AUDIO_DUMP: the file is not complete\n", stderr);
            fclose(dump_file);
            dump_file = NULL;
        }
    }
}

/* ---- The pack ---------------------------------------------------------------------------- */

static void Mixer(int16 *stereo, int frames, int rate)
{
    (void)rate;                     /* the game thread tells the player */
    KdcMusicMix(stereo, frames);
}

static int SDLCALL Work(void *unused)
{
    (void)unused;
    while (!atomic_load(&worker_stops))
        if (!KdcMusicPump()) SDL_Delay(8);
    return 0;
}

static void StopWorker(void)
{
    if (!worker) return;
    atomic_store(&worker_stops, true);
    SDL_WaitThread(worker, NULL);
    worker = NULL;
}

/* The player's thread stands still and the audio thread waits while packs change. */
static void UsePack(const KdcAudioPack *next)
{
    StopWorker();
    RtlApuLock();
    KdcMusicSetPack(next);
    RtlSetAudioMixer(next && !dump_file ? Mixer : NULL);
    RtlApuUnlock();
    if (!next || dump_file) return;
    atomic_store(&worker_stops, false);
    worker = SDL_CreateThread(Work, "kdc-music", NULL);
    if (worker) return;
    fputs("Soundtrack: no thread to decode with\n", stderr);
    have_pack = false;
    RtlApuLock();
    RtlSetAudioMixer(NULL);
    KdcMusicSetPack(NULL);
    RtlApuUnlock();
}

/* KDC_SOUNDTRACK, the chosen pack, or the first in the folder. Empty if there is none. */
static void Resolve(const char *chosen, char *path, size_t size)
{
    const char *forced = getenv("KDC_SOUNDTRACK");
    if (forced && *forced) snprintf(path, size, "%s", forced);
    else if (*chosen) snprintf(path, size, "%s", chosen);
    else if (!KdcAudioPackFind(default_folder, path, size)) *path = '\0';
}

static void FollowSettings(const KdcSettings *settings)
{
    const char *forced = getenv("KDC_SOUNDTRACK");
    const bool on = settings->soundtrack || (forced && *forced);
    if (on == loaded_on && !strcmp(loaded_path, settings->soundtrack_path)) return;
    loaded_on = on;
    snprintf(loaded_path, sizeof(loaded_path), "%s", settings->soundtrack_path);
    char path[KDC_SOUNDTRACK_PATH_MAX] = "", error[256] = "";
    have_pack = false;
    if (on) Resolve(settings->soundtrack_path, path, sizeof(path));
    if (*path) {
        have_pack = KdcAudioPackLoad(path, &pack, error, sizeof(error));
        if (*error) fprintf(stderr, "Soundtrack: %s\n", error);
        if (have_pack) fprintf(stderr, "Soundtrack: %s, %u songs\n", pack.name, pack.tracks);
    }
    UsePack(have_pack ? &pack : NULL);
}

bool KdcGameAudioInspect(const char *chosen, char *status, size_t size)
{
    char path[KDC_SOUNDTRACK_PATH_MAX] = "", error[256] = "";
    static KdcAudioPack found;
    Resolve(chosen, path, sizeof(path));
    if (!*path) {
        snprintf(status, size, "Choose a pack.json, or put a pack into the soundtracks folder.");
        return false;
    }
    if (!KdcAudioPackLoad(path, &found, error, sizeof(error))) {
        snprintf(status, size, "%s", *error ? error : "No song of this pack can be played.");
        return false;
    }
    if (found.rejected)
        snprintf(status, size, "%.60s: %u songs, %u left out. %s", found.name, found.tracks, found.rejected, error);
    else snprintf(status, size, "%.60s: %u of %d songs.", found.name, found.tracks, KDC_SONGS);
    return true;
}

/* ---- Every frame ------------------------------------------------------------------------- */

static bool KnownDriver(const uint8_t *ram)
{
    for (unsigned i = 0; i < sizeof(kDriver) / sizeof(kDriver[0]); ++i)
        if (memcmp(ram + kDriver[i].address, kDriver[i].code, kDriver[i].size)) return false;
    return true;
}

/* The song that the driver plays. The game notes the number of a song before it has sent it,
 * so the note counts only when the driver starts. */
static void FollowSong(uint8_t command)
{
    const bool plays = command == DRIVER_PLAY || command == DRIVER_PAUSE || command == DRIVER_RESUME;
    const unsigned noted = KdcReadWord(g_ram, CURRENT_SONG);
    waited = plays && commanded && noted != song ? waited + 1 : 0;
    if (!plays) song = 0;
    else if (!commanded || waited > PATIENCE) song = noted;
    commanded = plays;
}

/* Where the ball of the player whose turn it is appears, from -1 to 1. The middle without one. */
static double BallPlace(void)
{
    if (!g_snes || !g_snes->ppu || !KdcIsCourse(g_snes->ppu)) return 0;
    const unsigned player = KdcReadWord(g_ram, TURN_PLAYER);
    if (player > 2 || (player & 1)) return 0;
    double at[3], x, y;
    KdcGameBall(player / 2, at);
    const int width = snesrecomp_desktop_frame_width(), height = snesrecomp_desktop_frame_height();
    if (width < 1 || !KdcProjectToPicture(at[0], at[1], at[2], width, height, 1, &x, &y)) return 0;
    x = x / width * 2 - 1;
    return fabs(x) <= 1 ? x : 0;        /* the view is somewhere else, as when a hole is shown */
}

static uint16_t Unity(double level) { return (uint16_t)lrint(level * DSP_MIX_UNITY); }

void KdcGameAudioFrame(void)
{
    if (!g_snes || !g_snes->apu || !g_snes->apu->dsp) return;
    OpenDiagnostics();
    const KdcSettings *settings = KdcSettingsCurrent();
    const bool usa = KdcActiveRegion() == KDC_ROM_USA;
    if (usa) FollowSettings(settings);

    uint8_t command = 0, volume = 255;
    RtlApuLock();
    const uint8_t *ram = g_snes->apu->ram;
    const bool known = KnownDriver(ram);
    if (known) {
        command = ram[DRIVER_COMMAND];
        volume = ram[DRIVER_VOLUME];
    }
    RtlApuUnlock();

    FollowSong(command);
    const double music = settings->volumes ? settings->music_volume / 100.0 : 1;
    const double effects = settings->volumes ? settings->effects_volume / 100.0 : 1;
    bool covered = false;
    if (usa) {
        covered = KdcMusicFollow(&(KdcMusicState){
            .song = song,
            .paused = command == DRIVER_PAUSE,
            .level = (float)(music * volume / 255),
            .rate = dump_file ? NATIVE_RATE : (int)(RtlAudioOutputRate() + 0.5),
        });
        Log(covered, volume);
    }

    double left = 1, right = 1;
    if (settings->spatial_effects) {
        placement += (BallPlace() - placement) * 0.35;
        if (fabs(placement) < 1e-3) placement = 0;
        KdcEffectPlacement(placement, &left, &right);
    }
    /* Untouched output until something asks for more; then the filter stays, so that its echo
     * never starts again in the middle of a sound. */
    if (known && (mixing || have_pack || settings->spatial_effects || music != 1 || effects != 1)) {
        const DspVoiceMix mix = {
            .borrowed = DRIVER_EFFECT_VOICES,
            .rest_level = covered ? 0 : Unity(music),
            .borrowed_level = Unity(effects),
            .borrowed_left = Unity(left),
            .borrowed_right = Unity(right),
        };
        RtlApuLock();
        mixing = dsp_set_voice_mix(g_snes->apu->dsp, &mix);
        RtlApuUnlock();
    }
    if (dump_file) Dump();
}

void KdcGameAudioLoaded(void)
{
    commanded = false;              /* take the song from the state as it is */
    waited = 0;
    placement = 0;
    if (!mixing || !g_snes || !g_snes->apu) return;
    RtlApuLock();
    dsp_voice_mix_loaded(g_snes->apu->dsp);
    RtlApuUnlock();
}

void KdcGameAudioSetFolder(const char *folder) { snprintf(default_folder, sizeof(default_folder), "%s", folder); }

void KdcGameAudioShutdown(void)
{
    UsePack(NULL);
    loaded_on = have_pack = false;
    if (dump_file) fclose(dump_file);
    if (log_file) fclose(log_file);
    dump_file = log_file = NULL;
}
