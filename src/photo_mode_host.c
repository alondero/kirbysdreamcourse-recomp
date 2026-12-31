/* Photo mode in the running game: when it opens, and how a picture becomes a file.
 * docs/photo-and-flyover.md. */
#include "photo_mode.h"

#include "config.h"
#include "course_effects.h"
#include "course_flyover.h"
#include "course_orbit.h"
#include "course_view.h"
#include "desktop/sdl_compat.h"
#include "game_effects.h"
#include "gpu_overlay.h"
#include "hd_textures.h"
#include "host_main.h"
#include "kdc_config.h"
#include "launcher_settings.h"
#include "modern_hud.h"
#include "netplay.h"
#include "practice.h"
#include "regional_scenes.h"
#include "replay.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "window_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern Snes *g_snes;
extern int snes_frame_counter;

static bool wanted, depth_wanted;
static int test_wait;                  /* KDC_PHOTO_SHOT_FRAME: draws until the picture */

bool KdcPhotoOpened(void) { return KdcScreenCurrent() == &kKdcPhotoMode; }
bool KdcPhotoWantsDepth(void) { return KdcPhotoOpened() && KdcPhotoCurrentView()->blur > 0; }

const char *KdcPhotoWhyNot(void)
{
    if (!KdcUseUsEnhancements()) return "Photo mode needs the USA game.";
    if (KdcNetplayGated()) return "Not while playing with others.";
    if (KdcPracticeCurrentView()->screen || KdcReplayBrowserOpen()) return "Photos are taken on a course.";
    const Ppu *ppu = g_snes ? g_snes->ppu : NULL;
    if (!ppu || !KdcIsCourse(ppu) || PPU_forcedBlank(ppu) || PPU_brightness(ppu) != 15) return "Photos are taken on a course.";
    return NULL;
}

static void Direct(KdcCourseCamera *view, int width, int height, double ahead)
{
    (void)ahead;
    KdcPhotoApply(KdcPhotoCurrentView(), view, width, height);
}

static bool Lens(void)
{
#ifndef __ANDROID__
    return g_config.output_method == kOutputMethod_OpenGL && KdcHdEnabled() && KdcHdScale() > 1;
#else
    return false;
#endif
}

static void Changed(void)
{
    KdcOrbitTurnSun(KdcPhotoCurrentView()->sun * KDC_CAMERA_PI / 180);
    const bool depth = KdcPhotoWantsDepth();
    if (depth != depth_wanted) KdcWindowApplySettings();
    depth_wanted = depth;
}

static void Take(void) { wanted = true; }

static void Closed(void)
{
    KdcOrbitTurnSun(0);
    KdcOrbitDirect(NULL);
    wanted = depth_wanted = false;
    KdcWindowApplySettings();
}

void KdcPhotoOpen(void)
{
    if (KdcPhotoWhyNot()) return;
    KdcFlyoverCancel();
    KdcOrbitDirect(Direct);
    const KdcSettings *settings = KdcSettingsCurrent();
    const KdcPhotoGame game = {
        .lens = Lens(), .light = settings->lighting != KDC_LIGHT_OFF && Lens(),
        .fov = Lens() && KdcOrbitEnabled() ? settings->camera_perspective : 0,
        .changed = Changed, .take = Take, .closed = Closed,
    };
    KdcPhotoConnect(&game);
    KdcScreenOpen(&kKdcPhotoMode);
    if (!KdcOrbitWatch((unsigned)snes_frame_counter, snesrecomp_desktop_frame_width(), snesrecomp_desktop_frame_height())) {
        KdcScreenClose();
        KdcToast(KDC_TOAST_WARNING, "There is no course to photograph here.");
    }
}

static void Report(void);
void KdcPhotoFrame(int frame)
{
    Report();
    static int at = -2;
    if (at == -2) {
        const char *text = getenv("KDC_PHOTO_SHOT_FRAME");
        at = text && *text ? atoi(text) : -1;
    }
    if (frame != at) return;
    KdcPhotoOpen();
    if (KdcPhotoOpened()) test_wait = 4;
    else fprintf(stderr, "Photo: %s\n", KdcPhotoWhyNot() ? KdcPhotoWhyNot() : "no course");
}

/* ---- Files ---- */

typedef struct { SDL_Surface *picture; char path[128]; } Job;
static SDL_AtomicInt saved, failed;
static SDL_Thread *writer;
static char last_path[128];

static int SDLCALL Write(void *data)
{
    Job *job = data;
    const bool done = SDL_SavePNG(job->picture, job->path);
    if (!done) fprintf(stderr, "Photo: %s: %s\n", job->path, SDL_GetError());
    SDL_DestroySurface(job->picture);
    SDL_free(job);
    SDL_AddAtomicInt(done ? &saved : &failed, 1);
    return 0;
}

/* The writing takes a moment: the game goes on, and says when it is done. */
static void Report(void)
{
    if (SDL_GetAtomicInt(&saved) || SDL_GetAtomicInt(&failed)) {
        SDL_WaitThread(writer, NULL);
        writer = NULL;
        if (SDL_SetAtomicInt(&saved, 0)) KdcToast(KDC_TOAST_GOOD, "Saved %s", last_path);
        if (SDL_SetAtomicInt(&failed, 0)) KdcToast(KDC_TOAST_WARNING, "The photo could not be saved.");
    }
}

/* Averages `reduce` rows, and gives the picture the shape that it has in the window: the
 * console's pixels are not square. */
static bool Save(const uint32_t *pixels, int width, int height, int reduce)
{
    if (writer) { SDL_WaitThread(writer, NULL); writer = NULL; }
    const int h = height / reduce, w = (int)(h * KdcWindowPictureShape() + 0.5);
    SDL_Surface *picture = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGB24);
    Job *job = SDL_calloc(1, sizeof(*job));
    if (!picture || !job || !SDL_CreateDirectory("screenshots")) {
        SDL_DestroySurface(picture);
        SDL_free(job);
        return false;
    }
    const float across = (float)width / (float)w;
    for (int y = 0; y < h; ++y) {
        uint8_t *out = (uint8_t *)picture->pixels + y * picture->pitch;
        for (int x = 0; x < w; ++x, out += 3) {
            /* Every source pixel by the share of it that lies in this one. */
            const float from = (float)x * across, to = from + across;
            float r = 0, g = 0, b = 0, all = 0;
            for (int i = (int)from; i < width && (float)i < to; ++i) {
                const float left = from > (float)i ? from : (float)i, right = to < (float)(i + 1) ? to : (float)(i + 1);
                const float share = right - left;
                if (share <= 0) continue;
                for (int j = 0; j < reduce; ++j) {
                    const uint32_t c = pixels[(size_t)(y * reduce + j) * width + i];
                    r += share * (float)(c >> 16 & 255); g += share * (float)(c >> 8 & 255); b += share * (float)(c & 255);
                }
                all += share * (float)reduce;
            }
            if (all <= 0) all = 1;
            out[0] = (uint8_t)(r / all + 0.5f); out[1] = (uint8_t)(g / all + 0.5f); out[2] = (uint8_t)(b / all + 0.5f);
        }
    }
    const time_t clock = time(NULL);
    char stamp[32] = "photo";
    const struct tm *local = localtime(&clock);
    if (local) strftime(stamp, sizeof(stamp), "%Y-%m-%d-%H%M%S", local);
    snprintf(job->path, sizeof(job->path), "screenshots/kirby-%s.png", stamp);
    for (int i = 2; SDL_GetPathInfo(job->path, NULL) && i < 1000; ++i)
        snprintf(job->path, sizeof(job->path), "screenshots/kirby-%s-%d.png", stamp, i);
    job->picture = picture;
    snprintf(last_path, sizeof(last_path), "%s", job->path);
    writer = SDL_CreateThread(Write, "photo", job);
    if (!writer) Write(job);
    return true;
}

/* A picture larger than the window's, by the same renderer. */
static uint32_t *Large(const uint8_t *field, int width, int height, int scale)
{
#ifndef __ANDROID__
    unsigned texture = KdcOrbitDrawHdGpu(field, width, height, 1, (unsigned)scale);
    if (!texture) return NULL;
    texture = KdcPhotoLens(texture, KdcPhotoWantsDepth() ? KdcWindowOrbitDepth() : 0, width * scale, height * scale);
    uint32_t *pixels = malloc((size_t)width * height * scale * scale * sizeof(*pixels));
    if (pixels && KdcGpuRead(texture, width * scale, height * scale, pixels)) return pixels;
    free(pixels);
#else
    (void)field; (void)width; (void)height; (void)scale;
#endif
    return NULL;
}

void KdcPhotoDrawn(const uint8_t *field, int width, int height, bool gpu)
{
    Report();
    static bool leave;
    if (leave && !writer) { leave = false; KdcScreenClose(); }
    if (test_wait && !--test_wait) wanted = leave = true;
    if (!wanted || !KdcPhotoOpened()) return;
    wanted = false;
    const KdcPhotoSize *size = &kKdcPhotoSizes[KdcPhotoCurrentView()->size];
    int scale = size->scale, reduce = size->reduce;
    uint32_t *pixels = gpu ? Large(field, width, height, scale) : NULL;
    if (!pixels) {                     /* an older GPU, or none: what the CPU draws */
        scale = kKdcHdScale;
        reduce = 1;
        pixels = malloc((size_t)width * height * scale * scale * sizeof(*pixels));
        if (pixels && !KdcOrbitDrawHd((uint8_t *)pixels, (size_t)width * scale * sizeof(*pixels), field, width, height, 1,
                                      (unsigned)scale)) {
            free(pixels);
            pixels = NULL;
        }
    }
    if (!pixels || !Save(pixels, width * scale, height * scale, reduce))
        KdcToast(KDC_TOAST_WARNING, "The photo could not be taken.");
    free(pixels);
}
