/*
 * Kirby Dream Course — desktop host shim.
 *
 * Identity and hooks, nothing else. The host itself is the framework's
 * (snesrecomp/runner/src/desktop/host_main.h): the pre-boot launcher, ROM
 * resolution and digest checks, config.ini and keybinds.ini, the window and
 * the SDL / OpenGL presenters, audio, gamepads, the in-game save-state
 * browser and rewind filmstrip, the OSD, the pacing clock, crash handlers and
 * the post-mortem report, mod packages, Generate & rebuild, and the netplay
 * barrier when the project is built with it. A fix there reaches this
 * project on a submodule pull; nothing in this file needs to change for it.
 *
 * This file used to BE the host -- a ~700-line copy made at scaffold time --
 * so every project scaffolded before a fix kept the bug. Two ports of the
 * same game, a week apart, had different hosts.
 *
 * Nothing here ever ships a ROM. The player supplies one; the host makes
 * that easy (launcher, then positional argument, then a copy beside the
 * executable, then the rom.cfg cache, then a file picker) and checks what it
 * is handed against the digests in rom_identity.txt.
 *
 * Grow this file only with what is specific to THIS title: a custom
 * presenter (prepare_frame / draw_frame), an SPC player, a pacing rule
 * (keep_pacing_debt), a Mods provider. See SnesDesktopHostGame for the
 * complete list of hooks and what each is for.
 */

#include "aim_modern_input.h"
#include "host_main.h"
#include "common_rtl.h"
#include "game_rtl.h"
#include "launcher_settings.h"
#include "kdc_config.h"
#include "transitions.h"
#include "hole_retry.h"
#include "shot_preview.h"
#include "audio_tempo.h"
#include "dev_start.h"
#include "course_pack.h"
#include "course_view.h"
#include "portrait_layout.h"
#include "course_camera_host.h"
#include "game_audio.h"
#include "game_effects.h"
#include "game_models.h"
#include "game_haptics.h"
#include "course_orbit.h"
#include "host_clock.h"
#include "host_api.h"
#include "host_paths.h"
#include "hd_pack.h"
#include "hd_textures.h"
#ifndef __ANDROID__
#include "hd_gpu.h"
#include "gpu_overlay.h"
#include "desktop/opengl.h"
#include "snes/ppu_hd_gpu.h"
#include "course_orbit_raster.h"
#endif
#include "practice.h"
#include "replay.h"
#include "front_scenes.h"
#include "stage_scene.h"
#include "snes/snes.h"
#include "casual_rules.h"
#include "replay_draw.h"
#include "photo_mode.h"
#include "share_host.h"
#include "editor_pointer_host.h"
#include "editor_course.h"
#include "editor_ui.h"
#include "regional_scenes.h"
#include "netplay.h"
#include "netplay_script.h"
#include "widescreen.h"
#include "window_host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "snes/ppu.h"
#include "snesrecomp_rom_identity.h"  /* generated from rom_identity.txt */

#ifndef __ANDROID__
#define SDL_MAIN_HANDLED 1
#endif
#include "desktop/sdl_compat.h"
#include "config.h"
#include "recomp_launcher.h"

static const char *LauncherSavePath(const char *sha256)
{
    if (!strcmp(sha256, KDC_JAPAN_ROM_SHA256)) {
        if (!SDL_CreateDirectory("saves/japan")) return NULL;
        return "saves/japan/save.srm";
    }
    if (!strcmp(sha256, SNESRECOMP_ROM_EXPECTED_SHA256)) {
        if (!SDL_CreateDirectory("saves")) return NULL;
        return "saves/save.srm";
    }
    return NULL;
}

#if defined(__linux__) && !defined(__ANDROID__)
static char window_icon_path[1024];
#endif

static void ConfigureLauncher(struct RecompLauncherCGameInfo *info)
{
    KdcConfigureLauncher(info);
    info->region = NULL; /* The verified cartridge supplies the edition label. */
    if (!info->in_session) info->sram_path_for_rom = LauncherSavePath;
#if defined(__linux__) && !defined(__ANDROID__)
    info->window_icon_path = window_icon_path;
#endif
}

#if defined(__linux__) && !defined(__ANDROID__)
static bool SDLCALL SetLinuxWindowIcon(void *unused, SDL_Event *event)
{
    (void)unused;
    if (event->type == SDL_EVENT_WINDOW_SHOWN) {
        SDL_Window *window = SDL_GetWindowFromID(event->window.windowID);
        SDL_Surface *icon = SDL_LoadPNG(window_icon_path);
        if (icon) {
            SDL_SetWindowIcon(window, icon);
            SDL_DestroySurface(icon);
        }
    }
    return true;
}
#endif
#ifdef __ANDROID__
#include <android/log.h>
#include <jni.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>
/* SDLActivity loads libmain.so and dlsyms its SDL_main. */
#define main SDL_main

/* Android discards a native app's stdout and stderr, which is where the host,
 * netplay, lobby and sign-in report. Forward each line to logcat instead. */
static int log_pipe[2];

static void *ForwardNativeLog(void *unused)
{
    char line[1024];
    size_t used = 0;
    ssize_t got;
    (void)unused;
    while ((got = read(log_pipe[0], line + used, sizeof(line) - 1 - used)) > 0) {
        char *start = line, *end;
        used += (size_t)got;
        line[used] = '\0';
        while ((end = strchr(start, '\n')) != NULL) {
            *end = '\0';
            __android_log_write(ANDROID_LOG_INFO, "KirbyDreamCourse", start);
            start = end + 1;
        }
        used = strlen(start);
        if (used == sizeof(line) - 1) {
            __android_log_write(ANDROID_LOG_INFO, "KirbyDreamCourse", start);
            used = 0;
        }
        memmove(line, start, used);
    }
    return NULL;
}

static void ForwardStdioToLogcat(void)
{
    pthread_t reader;
    if (pipe(log_pipe) != 0) return;
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    dup2(log_pipe[1], STDOUT_FILENO);
    dup2(log_pipe[1], STDERR_FILENO);
    if (pthread_create(&reader, NULL, ForwardNativeLog, NULL) == 0)
        pthread_detach(reader);
}

static void CallAndroidControls(const char *method, int visible)
{
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) return;
    jobject activity = SDL_GetAndroidActivity();
    if (!activity) return;
    jclass activity_class = (*env)->GetObjectClass(env, activity);
    jmethodID setter = (*env)->GetMethodID(env, activity_class, method, "(Z)V");
    if (setter) (*env)->CallVoidMethod(env, activity, setter, (jboolean)(visible != 0));
    (*env)->DeleteLocalRef(env, activity_class);
    (*env)->DeleteLocalRef(env, activity);
}

static void SetGameplayControlsVisible(int visible)
{
    CallAndroidControls("setGameplayControlsVisible", visible);
}

static void SetEditorDirectControls(int active)
{
    CallAndroidControls("setEditorDirectControls", active);
}

static int android_portrait_sent = -1;
static int android_controls_left, android_controls_top;
static int android_controls_right, android_controls_bottom;

static void SetAndroidGameplayLayout(int portrait, int left, int top, int right, int bottom)
{
    if (android_portrait_sent == (portrait != 0) &&
        android_controls_left == left && android_controls_top == top &&
        android_controls_right == right && android_controls_bottom == bottom)
        return;
    android_portrait_sent = portrait != 0;
    android_controls_left = left;
    android_controls_top = top;
    android_controls_right = right;
    android_controls_bottom = bottom;
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) return;
    jobject activity = SDL_GetAndroidActivity();
    if (!activity) return;
    jclass activity_class = (*env)->GetObjectClass(env, activity);
    jmethodID setter = (*env)->GetMethodID(env, activity_class, "setGameplayLayout", "(ZIIII)V");
    if (setter)
        (*env)->CallVoidMethod(env, activity, setter, (jboolean)(portrait != 0),
                               (jint)left, (jint)top, (jint)right, (jint)bottom);
    (*env)->DeleteLocalRef(env, activity_class);
    (*env)->DeleteLocalRef(env, activity);
}

/* Portrait Android play renders the game frame below the top safe inset and
 * tells the Java overlay where the remaining safe area for controls begins. */
static void ComputeAndroidViewport(int frame_w, int frame_h, int drawable_w, int drawable_h,
                                   SnesDisplayViewport *viewport)
{
    int safe_x = 0, safe_y = 0, safe_width = drawable_w, safe_height = drawable_h;
    SDL_Rect safe;
    if (g_window && SDL_GetWindowSafeArea(g_window, &safe) && safe.w > 0 && safe.h > 0) {
        safe_x = safe.x;
        safe_y = safe.y;
        safe_width = safe.w;
        safe_height = safe.h;
    }
    KdcPortraitLayout layout;
    if (KdcPortraitLayoutCompute(frame_w, frame_h, drawable_w, drawable_h,
                                 safe_x, safe_y, safe_width, safe_height,
                                 g_config.display_aspect, g_config.ignore_aspect_ratio,
                                 &layout)) {
        *viewport = layout.viewport;
        SetAndroidGameplayLayout(1, layout.controls_x, layout.controls_y,
                                 layout.controls_x + layout.controls_width,
                                 layout.controls_y + layout.controls_height);
    } else {
        SetAndroidGameplayLayout(0, 0, 0, 0, 0);
    }
}
#endif

#ifndef SNES_GAME_VERSION
#define SNES_GAME_VERSION "dev"
#endif

/* Widen the raster, keeping the original pixel shape and camera centre. */
static void WideFrame(int drawable_w, int drawable_h, int *width, int *height)
{
    *height = 224;
    *width = 256;
    /* The hole editor is not a picture of the console's screen, so it takes
     * all the room the window has. */
    bool editor = KdcUseUsEnhancements() && KdcPracticeCurrentView()->screen >= KDC_EDITOR_BOARD;
    if (!editor && (!KdcSettingsWidescreen(g_config.widescreen) ||
        (!KdcUseUsEnhancements() && (!g_ppu || !KdcCanWidenMenu(g_ppu))))) return;
    int extra = PpuWsExtraOverride();
    if (extra >= 0) {
        *width += 2 * extra;
        return;
    }
    double aspect = drawable_h > 0 ? (double)drawable_w / drawable_h : 4.0 / 3.0;
    static const double ratios[] = {0.0, 16.0 / 9.0, 21.0 / 9.0, 32.0 / 9.0};
    int selected = KdcWidescreenAspect();
    if (selected && !editor) aspect = ratios[selected];
    *width = SnesDisplayAspect_ComputeAdaptiveFrame(
        256, 224, kPpuBufWidth, aspect,
        SnesDisplayAspect_Clamp(g_config.display_aspect)).width;
}

static void PrepareWideFrame(int drawable_w, int drawable_h, int *width, int *height)
{
    /* Behind a screen the last frame is shown again, and that one has the size it was drawn in. */
    static int drawn_width, drawn_height;
    if (!KdcWindowScreenOpen() || !drawn_width) {
        WideFrame(drawable_w, drawable_h, width, height);
        drawn_width = *width;
        drawn_height = *height;
    }
    *width = drawn_width;
    *height = drawn_height;
}

static const struct RecompLauncherCModProvider *LauncherSettings(void)
{
    return KdcLauncherSettings(&g_config.widescreen, SNESRECOMP_ROM_EXPECTED_SHA256);
}

static const char *ValidateRomPath(const char *path)
{
    return KdcValidateRomPath(path, SNESRECOMP_ROM_EXPECTED_SHA256);
}

static int AllowRomPlugins(void)
{
    return KdcActiveRegion() == KDC_ROM_USA && !KdcRegionalMixEnabled();
}

static int PrepareNetplay(int from_lobby, char *reason, size_t size)
{
    if (!AllowRomPlugins()) {
        snprintf(reason, size, "Netplay requires the USA ROM with regional scene mixing disabled.");
        return 0;
    }
    if (KdcDevEnabled() || KdcDevUsesCoursePack()) {
        snprintf(reason, size, "Netplay starts from the stock game boot, not a developer hole or course-pack start.");
        return 0;
    }
    return KdcNetplayPrepare(from_lobby != 0, reason, size);
}

static int NetplayReady(char *reason, size_t size)
{
    return KdcNetplayReady(reason, size);
}

static void Shutdown(void)
{
    KdcRulesLeaveForRestart();
    if (KdcPracticeCurrentView()->screen >= KDC_EDITOR_BOARD && !KdcEditorCourseSave())
        fputs("Editor: the open course could not be saved\n", stderr);
    KdcReplayShutdown();
    KdcNetplayShutdown();
    KdcGameAudioShutdown();
}

static void ApplySettings(void);

static void OnRomLoaded(const uint8_t *rom, size_t size)
{
#if defined(__linux__) && !defined(__ANDROID__)
    /* SDL video is initialized and the host is about to create its game window. */
    SDL_AddEventWatch(SetLinuxWindowIcon, NULL);
#endif
    KdcWindowOnChange(ApplySettings);
    if (KdcActiveRegion() == KDC_ROM_JAPAN) {
        RtlSetSaveRoot("saves/japan");
        RtlSetQuickSaveRoot(NULL);
        return;
    }
    KdcReplaySetRomInfo(SNESRECOMP_ROM_EXPECTED_SHA256);
    if (KdcHdEnabled()) KdcHdPackPrewarm();
    KdcCoursePackSetRom(rom, size);
    if (KdcDevUsesCoursePack()) {
        /* Isolate direct CLI custom-pack starts (--dev-hole pack:*) from the
         * ordinary battery image before RtlReadSram / RtlWriteSram run. */
        RtlSetSaveRoot("saves/custom");
        RtlSetQuickSaveRoot(NULL);
    }
}

#ifndef __ANDROID__
static int OrbitGpuEnabled(void);
#endif

/* What the settings say about the picture: each frame, and when the menu changes one while the
 * game is frozen. */
static void ApplySettings(void)
{
    KdcOrbitConfigure(KdcHighRefreshEnabled(), KdcOrbitEnabled());
    const bool ribbon = KdcSettingsCurrent()->trajectory_ribbon || KdcShotPreviewEnabled();
    KdcOrbitConfigureRibbon(ribbon, KdcShotPreviewTrajectory);
    KdcGameHapticsConfigure();
    bool depth = false;
#ifndef __ANDROID__
    depth = g_config.output_method == kOutputMethod_OpenGL && KdcHdScale() > 1 && OrbitGpuEnabled() &&
            snesrecomp_opengl_shader_uses_depth();
    depth |= KdcPhotoWantsDepth();
#endif
    KdcGameEffectsConfigure(depth);
    KdcOrbitConfigureCentering(KdcAimInputCenters(), KdcAimInputPointing());
    const bool orbit = KdcOrbitEnabled();
    KdcOrbitConfigureCamera(orbit ? KdcOrbitFieldOfView(KdcSettingsCurrent()->camera_perspective) : 0,
                            orbit && KdcSettingsCurrent()->camera_shot);
    KdcOrbitConfigureSpeed(KdcSettingsCurrent()->camera_sensitivity / 100.0);
}

static void BeforePresentationFrame(void)
{
    if (snesrecomp_host_frame_is_live()) KdcWindowFrame();
    if (!KdcUseUsEnhancements()) return;
    if (!snesrecomp_host_frame_is_live()) return;
    KdcEditorPointerSample();
    KdcReplayHostSample();
    KdcHoleRetryHostSample();
    KdcAimInputSample();
#ifdef __ANDROID__
    /* Direct editor touches need the SDL surface unobstructed; ordinary play
     * keeps the virtual controller. */
    static int direct_controls = -1;
    int direct = KdcPracticeCurrentView()->screen >= KDC_EDITOR_BOARD;
    if (direct != direct_controls) {
        SetEditorDirectControls(direct);
        direct_controls = direct;
    }
#endif
    ApplySettings();
    const bool ribbon = KdcSettingsCurrent()->trajectory_ribbon || KdcShotPreviewEnabled();
    if (KdcOrbitEnabled()) KdcOrbitBeforeFrame(KdcSettingsCurrent()->right_stick == KDC_STICK_TILTS);
    else if (KdcHighRefreshEnabled() || ribbon || KdcSettingsCurrent()->screen_shake ||
             KdcAimInputCenters() || KdcGameEffectsAny())
        KdcOrbitInput(0, 0, false);
    else KdcOrbitReset();
}

static void CapturePresentation(const uint8_t *field, unsigned frame)
{
    (void)field;
    if (snesrecomp_host_frame_is_live()) KdcGameAudioFrame();
    if (!KdcUseUsEnhancements()) return;
    const int width = snesrecomp_desktop_frame_width(), height = snesrecomp_desktop_frame_height();
    if (snesrecomp_host_frame_is_live()) {
        bool cpu_depth = true;
#ifndef __ANDROID__
        cpu_depth = g_config.output_method != kOutputMethod_OpenGL ||
            !OrbitGpuEnabled();
#endif
        KdcOrbitPrewarm(width, height, cpu_depth);
        KdcGameEffectsFrameEnd();
    }
    KdcOrbitCapture(frame, width, height);
}

static double PresentationHz(double refresh)
{
    return KdcUseUsEnhancements() && KdcHighRefreshEnabled() ?
        snes_host_presentation_hz(KdcPresentationFps(), refresh) : 0;
}

static int FrameSpeed(void)
{
    if (!KdcUseUsEnhancements()) return 1;
    int replay = KdcReplayPlaybackSpeed();
    int transitions = KdcTransitionsSpeed();
    return replay > transitions ? replay : transitions;
}

static unsigned HdScale(void)
{
    if (!KdcUseUsEnhancements()) return 0;
    unsigned scale = KdcHdScale();
    /* The hole editor has its own full-resolution artwork and interface. */
    return KdcPracticeCurrentView()->screen >= KDC_EDITOR_BOARD ? KDC_EDITOR_UI_SCALE : scale;
}

static int DrawFrame(uint8_t *dst, size_t pitch, const uint8_t *field,
                     int width, int height, double alpha)
{
    if (!KdcUseUsEnhancements()) return 0;
    KdcPhotoDrawn(field, width, height, false);
    int drawn = KdcOrbitDraw(dst, pitch, field, width, height, alpha);
    if (!KdcPracticeVisible() && !KdcReplayOverlayVisible()) return drawn;
    if (!drawn) RtlWidescreenPresent(dst, pitch, field, width, height);
    if (KdcPracticeVisible()) KdcPracticeDraw(dst, pitch, width, height);
    KdcReplayDrawGhost(dst, pitch, width, height, alpha);
    KdcReplayCaptureStillIfPending(dst, pitch, width, height, 1);
    KdcReplayDrawOverlay(dst, pitch, width, height);
    return 1;
}

static int DrawHdFrame(uint8_t *dst, size_t pitch, const uint8_t *field,
                       int width, int height, double alpha, unsigned scale)
{
    KdcPhotoDrawn(field, width, height, false);
    int drawn = KdcOrbitDrawHd(dst, pitch, field, width, height, alpha, scale);
    /* The interface pack has a stage of its own for the dances, and nothing but the title for an introduction. */
    if (!drawn && KdcStageShows() && (!KdcHdPackAvailable() || KdcIsCourseIntro(g_snes->ppu))) drawn = KdcStageBackdrop(dst, pitch, field, width, height, scale);
    if (!drawn) drawn = KdcFrontBackdrop(dst, pitch, field, width, height, alpha, scale);
    if (!KdcPracticeVisible() && !KdcReplayOverlayVisible()) return drawn;
    /* The host supplies the already rendered HD PPU field when the orbit
     * compositor declines. Overlay without discarding its higher resolution. */
    if (KdcPracticeVisible()) KdcPracticeDrawHd(dst, pitch, width, height, scale);
    KdcReplayDrawGhostHd(dst, pitch, width, height, alpha, scale);
    KdcReplayCaptureStillIfPending(dst, pitch, width, height, scale);
    KdcReplayDrawOverlayHd(dst, pitch, width, height, scale);
    return 1;
}

#ifndef __ANDROID__
/* The course renderers of the GPU, the preferred one first: the GPU's own rasterizer, and exact
 * double precision for graphics cards that have it. KDC_ORBIT_RENDERER=hw or fp64 allows only one. */
static const struct OrbitRenderer {
    const char *name;
    void (*prewarm)(int width, int height);
    KdcOrbitGpuBeginFn *begin;
    KdcOrbitGpuComposeFn *compose;
    unsigned (*depth)(void);
} kOrbitRenderers[] = {
    {"hw", KdcOrbitHwPrewarm, KdcOrbitHwBegin, KdcOrbitHwCompose, KdcOrbitHwDepth},
    {"fp64", KdcOrbitGlPrewarm, KdcOrbitGlBegin, KdcOrbitGlCompose, KdcOrbitGlDepth},
}, *orbit_renderer;

static const KdcOrbitGpuAtlas *OrbitGpuBegin(void)
{
    if (orbit_renderer) return orbit_renderer->begin();
    const char *only = getenv("KDC_ORBIT_RENDERER");
    for (unsigned i = 0; i < sizeof(kOrbitRenderers) / sizeof(kOrbitRenderers[0]); ++i) {
        if (only && *only && strcmp(only, kOrbitRenderers[i].name)) continue;
        const KdcOrbitGpuAtlas *atlas = kOrbitRenderers[i].begin();
        if (atlas) {
            orbit_renderer = &kOrbitRenderers[i];
            return atlas;
        }
    }
    return NULL;
}

static unsigned OrbitGpuCompose(const KdcOrbitGpuScene *scene)
{
    KdcOrbitHwSetSamples(KdcSettingsCurrent()->smooth_edges);
    return orbit_renderer->compose(scene);
}

/* KDC_ORBIT_GPU: 0 never; a number above 1 from that frame on, for tests on a slow GPU. */
static int orbit_gpu_from;
static int OrbitGpuEnabled(void)
{
    static int orbit_gpu = -1;
    if (orbit_gpu < 0) {
        const char *orbit = getenv("KDC_ORBIT_GPU");
        orbit_gpu = !orbit || strcmp(orbit, "0") != 0;
        orbit_gpu_from = orbit && orbit_gpu ? atoi(orbit) : 0;
        if (orbit_gpu) KdcOrbitSetGpuCompositor(OrbitGpuBegin, OrbitGpuCompose);
    }
    return orbit_gpu;
}

/* The practice panels, ghosts and replay marks of DrawHdFrame, for a frame that is on the GPU. */
static unsigned GpuOverlays(unsigned texture, unsigned depth, int width, int height, double alpha,
                            unsigned scale)
{
    if (!texture || (!KdcPracticeVisible() && !KdcReplayOverlayVisible())) return texture;
    static uint32_t *layer;
    static size_t room;
    const int w = width * (int)scale, h = height * (int)scale;
    const size_t bytes = (size_t)w * h * sizeof(*layer), pitch = (size_t)w * sizeof(*layer);
    if (bytes > room) {
        uint32_t *grown = realloc(layer, bytes);
        if (!grown) return 0;
        layer = grown;
        room = bytes;
    }
    const bool still = KdcReplayStillDue();
    if (!KdcPracticeVisible() && KdcReplayOnlyRecording() && !still) {
        /* The usual case: a small badge that never changes. */
        enum { BADGE_WIDTH = 60, BADGE_HEIGHT = 20 };
        static int drawn_width, drawn_scale;
        static uint64_t revision;
        const int x = ((width - 256) / 2 + 256 - BADGE_WIDTH) * (int)scale;
        if (drawn_width != w || drawn_scale != (int)scale) ++revision;
        drawn_width = w;
        drawn_scale = (int)scale;
        memset(layer, 0, pitch * BADGE_HEIGHT * scale);
        KdcReplayDrawOverlayHd((uint8_t *)layer, pitch, width, height, scale);
        return KdcGpuOverlay(texture, depth, w, h, layer, x, 0, BADGE_WIDTH * (int)scale,
                             BADGE_HEIGHT * (int)scale, revision) ? texture : 0;
    }
    memset(layer, 0, bytes);
    if (KdcPracticeVisible()) KdcPracticeDrawHd((uint8_t *)layer, pitch, width, height, scale);
    KdcReplayDrawGhostHd((uint8_t *)layer, pitch, width, height, alpha, scale);
    if (still) {
        if (!KdcGpuOverlay(texture, depth, w, h, layer, 0, 0, w, h, 0) ||
            !KdcGpuRead(texture, w, h, layer)) return 0;
        KdcReplayCaptureStillIfPending((uint8_t *)layer, pitch, width, height, scale);
        memset(layer, 0, bytes);
    }
    KdcReplayDrawOverlayHd((uint8_t *)layer, pitch, width, height, scale);
    return KdcGpuOverlay(texture, depth, w, h, layer, 0, 0, w, h, 0) ? texture : 0;
}

static struct PpuHdGpuFrame *BeginGpuHd(unsigned width, unsigned height, unsigned scale)
{
    if (!KdcUseUsEnhancements()) return NULL;
    static int normal_gpu = -1;
    if (normal_gpu < 0) {
        const char *normal = getenv("KDC_HD_GPU");
        normal_gpu = !normal || strcmp(normal, "0") != 0;
        KdcOrbitHwSetSamples(KdcSettingsCurrent()->smooth_edges);
        if (OrbitGpuEnabled() && OrbitGpuBegin())
            orbit_renderer->prewarm((int)(width * scale), (int)(height * scale));
    }
    if (!normal_gpu || KdcPracticeCurrentView()->screen >= KDC_EDITOR_BOARD) return NULL;
    return KdcHdGpuBegin(width, height, scale);
}

static unsigned DrawGpuHdFrame(const uint8_t *field, int width, int height,
                               double alpha, unsigned scale)
{
    if (!OrbitGpuEnabled() || snes_frame_counter < orbit_gpu_from || KdcPracticeCurrentView()->screen >= KDC_EDITOR_BOARD) return 0;
    KdcPhotoDrawn(field, width, height, true);     /* it draws at another size first */
    unsigned texture = KdcOrbitDrawHdGpu(field, width, height, alpha, scale), depth = 0;
    texture = KdcPhotoLens(texture, texture && KdcPhotoWantsDepth() ? orbit_renderer->depth() : 0,
                           width * (int)scale, height * (int)scale);
    if (texture && snesrecomp_opengl_shader_uses_depth()) {
        double focus, across;
        KdcOrbitFocus(&focus, &across);
        depth = orbit_renderer->depth();
        snesrecomp_opengl_set_scene_depth(depth, (float)focus, (float)across);
    }
    return GpuOverlays(texture, depth, width, height, alpha, scale);
}

unsigned KdcWindowOrbitDepth(void) { return orbit_renderer ? orbit_renderer->depth() : 0; }

static unsigned DrawGpuHd(const struct PpuHdGpuFrame *frame, const uint8_t *native, const uint32_t *cpu)
{
    const unsigned width = frame->width, height = frame->height, scale = frame->scale;
    /* A flat picture, menus above all: nothing in it is out of focus. */
    if (snesrecomp_opengl_shader_uses_depth()) snesrecomp_opengl_set_scene_depth(KdcGpuFlatDepth(), 0, 1);
    return GpuOverlays(KdcHdGpuDraw(frame, native, cpu), 0, (int)width, (int)height, 1, scale);
}
#endif

static const SnesRomRevision kJapaneseRevision = {
    .label = "Kirby Bowl (Japan)",
    .sha256_hex = KDC_JAPAN_ROM_SHA256,
    .crc32_hex = "2a24fc9b",
};

static const SnesDesktopHostGame kGameHost = {
    .display_name        = "Kirby's Dream Course",
    .window_title        = "Kirby's Dream Course",
    .region              = SNESRECOMP_ROM_REGION,
    .rom_file            = SNESRECOMP_ROM_FILE,
    .expected_sha256_hex = SNESRECOMP_ROM_EXPECTED_SHA256,
    .expected_crc32_hex  = SNESRECOMP_ROM_EXPECTED_CRC32,
    .alternate_sha256_hex = KDC_JAPAN_ROM_SHA256,
    .alternate_rom_file  = KDC_JAPAN_ROM_FILE,
    .rom_revisions       = &kJapaneseRevision,
    .num_rom_revisions   = 1,
    .rom_help           = "Use an unmodified headerless Kirby's Dream Course (USA) or Kirby Bowl (Japan) ROM.",
    .game_id             = SNESRECOMP_ROM_GAME_ID,
    .build_version       = SNES_GAME_VERSION,
    .game_info           = &kGameInfo,
    .num_players         = 2,
    .widescreen_supported = 1,
    .native_widescreen    = 1,
    .in_game_launcher   = 1,
#ifdef __ANDROID__
    .set_gameplay_controls_visible = SetGameplayControlsVisible,
#endif
    .launcher_with_rom  = 1,
    .validate_rom_path  = ValidateRomPath,
    .prepare_rom       = KdcPrepareRegionalScenes,
    .allow_rom_plugins = AllowRomPlugins,
    .prepare_netplay   = PrepareNetplay,
    .netplay_ready     = NetplayReady,
    .on_shutdown       = Shutdown,
    .on_rom_loaded      = OnRomLoaded,
    .display_aspect_supported = 1,
#ifndef __ANDROID__
    .shader_supported   = 1,
#endif
    .mods_provider      = LauncherSettings,
    .configure_launcher = ConfigureLauncher,
    .prepare_frame       = PrepareWideFrame,
#ifdef __ANDROID__
    .compute_viewport    = ComputeAndroidViewport,
#endif
    .before_run_frame    = BeforePresentationFrame,
    .netplay_local_pad   = KdcNetplayScriptPad,
    .end_sim_frame       = CapturePresentation,
    .presentation_hz     = PresentationHz,
    .frame_speed         = FrameSpeed,
    .fast_audio          = KdcAudioTempo,
    .on_reset            = KdcOrbitReset,
    .draw_frame          = DrawFrame,
    .hd_scale            = HdScale,
    .wants_opengl        = KdcWindowWantsOpenGl,
    .draw_hd_frame       = DrawHdFrame,
#ifndef __ANDROID__
    .begin_gpu_hd       = BeginGpuHd,
    .draw_gpu_hd        = DrawGpuHd,
    .draw_gpu_hd_frame  = DrawGpuHdFrame,
#endif
    .draw_window        = KdcWindowDraw,
    .window_event       = KdcWindowEvent,
    .open_menu          = KdcWindowOpenMenu,
    .screen_open        = KdcWindowScreenOpen,
    .screen_tick        = KdcWindowScreenTick,
    /* Match SNES sprite evaluation by default; users may override this in
     * their existing config.ini. Other values mirror the framework template. */
    .default_config_ini =
        "[General]\nAutosave = 0\nDisableFrameDelay = 0\n"
        "[Graphics]\nWindowSize = Auto\nFullscreen = 0\nWindowScale = 3\n"
        "NewRenderer = 1\nIgnoreAspectRatio = 0\nNoSpriteLimits = 0\nWidescreen = 0\n"
        "[Sound]\nEnableAudio = 1\nVolume = 100\nAudioFreq = 32000\n"
        "AudioChannels = 2\nAudioSamples = 512\n"
        "[KeyMap]\nFullscreen = Alt+Return\nReset = Ctrl+r\nPause = Shift+p\n"
        "PauseDimmed = p\nTurbo = Tab\nWindowBigger = Ctrl+Up\n"
        "WindowSmaller = Ctrl+Down\nVolumeUp = Keypad +\nVolumeDown = Keypad -\n"
        "DisplayPerf = f\nToggleRenderer = r\nSaveStateMenu = F11\nRewind = F12\n"
        "Load = F1,F2,F3,F4,F5,F6,F7,F8,,F10\n"
        "Save = Shift+F1,Shift+F2,Shift+F3,Shift+F4,Shift+F5,Shift+F6,Shift+F7,Shift+F8,Shift+F9,Shift+F10\n"
        "[Controller]\nSourceP1 = 1\nSourceP2 = 0\n"
        "[GamepadMap]\nEnableGamepad1 = true\nEnableGamepad2 = true\n"
        "Controls = DpadUp,DpadDown,DpadLeft,DpadRight,Back,Start,B,A,Y,X,Lb,Rb\n"
        "ControlsP2 = DpadUp,DpadDown,DpadLeft,DpadRight,Back,Start,B,A,Y,X,Lb,Rb\n",
    /* Battery-backed SRAM shows the launcher's SAVES panel. Leave NULL for a
     * title without one. The path is exe-relative. */
    .sram_path           = "saves/save.srm",
};

#ifndef __ANDROID__
#undef main   /* desktop: keep plain main() even if SDL_main.h remapped it */
#endif
int main(int argc, char **argv)
{
#ifdef __ANDROID__
    ForwardStdioToLogcat();
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "Portrait LandscapeLeft LandscapeRight");
#endif
#ifdef KDC_RELEASE_DEFAULTS
    /* Match play_experimental.ps1 for direct release launches. Explicit
     * environment settings, including interpreter fallback, still win. */
    const char *names[] = {"SNESRECOMP_APU_BEAM_ELAPSED", "SNESRECOMP_APU_HANDOFF",
                          "SNESRECOMP_APU_ABSOLUTE_PREANCHOR", "SNESRECOMP_LLE_BOUNCE"};
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (!getenv(names[i])) {
#ifdef _WIN32
            _putenv_s(names[i], "1");
#else
            setenv(names[i], "1", 0);
#endif
        }
    }
#endif
#ifndef __ANDROID__
    {
        char courses_dir[1024];
        if (snesrecomp_exe_dir_path("courses", courses_dir, sizeof(courses_dir)))
            (void)KdcCoursePacksSetDropinDir(courses_dir);
        char music_dir[1024];
        if (snesrecomp_exe_dir_path("soundtracks", music_dir, sizeof(music_dir)))
            KdcGameAudioSetFolder(music_dir);
        char models_dir[1024];
        if (snesrecomp_exe_dir_path("models", models_dir, sizeof(models_dir)))
            KdcGameModelsSetFolder(models_dir);
    }
#endif
#if defined(__linux__) && !defined(__ANDROID__)
    snesrecomp_exe_dir_path("assets/img/course-hole.png", window_icon_path, sizeof(window_icon_path));
#endif
    int dev = KdcDevParseArgs(&argc, argv);
    if (dev) return dev < 0 ? 2 : 0;
    if (!KdcSettingsParseArgs(&argc, argv)) return 2;
    if (!KdcParseRegionalArgs(&argc, argv)) return 2;
    const int share = KdcShareParseArgs(&argc, argv);
    if (share) return share < 0 ? 2 : 0;
    int replay_args = KdcReplayParseArgs(&argc, argv);
    if (replay_args) return replay_args < 0 ? 2 : 0;
    int result = snesrecomp_desktop_main(&kGameHost, argc, argv);
#ifdef __ANDROID__
    /* SDL_main returns to Java rather than exiting through the C runtime. */
    fflush(NULL);
#endif
    return result;
}
