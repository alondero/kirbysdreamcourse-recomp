#include "window_host.h"

#include "aim_modern_input.h"
#include "card_ride.h"
#include "front_scenes.h"
#include "stage_scene.h"
#include "config.h"
#include "course_view.h"
#include "decomp_scene_memory.h"
#include "desktop/sdl_compat.h"
#include "common_rtl.h"
#include "snes/ppu.h"
#include "launcher_settings.h"
#include "hole_retry.h"
#include "host_api.h"
#include "host_main.h"
#include "career_stats.h"
#include "character_select.h"
#include "community_host.h"
#include "course_flyover.h"
#include "course_orbit.h"
#include "daily_host.h"
#include "dev_start.h"
#include "editor_ui.h"
#include "share_host.h"
#include "ingame_overlay.h"
#include "game_effects.h"
#include "hd_textures.h"
#include "look_offer.h"
#include "photo_mode.h"
#include "kdc_config.h"
#include "keybinds.h"
#include "modern_hud.h"
#include "netplay.h"
#include "practice.h"
#include "regional_scenes.h"
#include "replay.h"
#include "rom_region.h"
#include "snes_overlay_draw.h"
#include "window_screens.h"
#ifndef __ANDROID__
#include "desktop/opengl.h"
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern bool g_config_dirty;

/* ---- What the player holds --------------------------------------------------------------- */

static float cursor_x, cursor_y;       /* parts of the window */
static bool pointer_last, touch_last, left_down, right_down, clicked, moved;
static float wheel, drag_x, drag_y;
static uint32_t latched;               /* actions of keys that came and went between two ticks */
static uint32_t latched_pad[2];
static int fingers;
static float ui_width, ui_height;
static void (*apply)(void);

void KdcWindowOnChange(void (*with)(void)) { apply = with; }

static KdcPadFamily FamilyOf(SDL_JoystickID id)
{
    static int deck = -1;
    if (deck < 0) {
        const char *value = SDL_getenv("SteamDeck");
        deck = value && !strcmp(value, "1");
    }
    if (deck || (SDL_GetGamepadVendorForID(id) == 0x28de && SDL_GetGamepadProductForID(id) == 0x1205))
        return KDC_PAD_DECK;
    switch (SDL_GetRealGamepadTypeForID(id)) {
    case SDL_GAMEPAD_TYPE_PS3: case SDL_GAMEPAD_TYPE_PS4: case SDL_GAMEPAD_TYPE_PS5: return KDC_PAD_PLAYSTATION;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
        return KDC_PAD_SWITCH;
    default: return KDC_PAD_XBOX;
    }
}

static uint32_t KeyAction(SDL_Scancode key, SDL_Keymod mod)
{
    switch (key) {
    case SDL_SCANCODE_UP: return KDC_UI_UP;
    case SDL_SCANCODE_DOWN: return KDC_UI_DOWN;
    case SDL_SCANCODE_LEFT: return KDC_UI_GO_LEFT;
    case SDL_SCANCODE_RIGHT: return KDC_UI_GO_RIGHT;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE:
        return mod & SDL_KMOD_ALT ? 0 : KDC_UI_CONFIRM;
    case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_AC_BACK: case SDL_SCANCODE_BACKSPACE: return KDC_UI_BACK;
    case SDL_SCANCODE_MENU: return KDC_UI_BACK;   /* Android's Back and Menu button: GameActivity.java */
    case SDL_SCANCODE_TAB: return mod & SDL_KMOD_SHIFT ? KDC_UI_PREVIOUS : KDC_UI_NEXT;
    case SDL_SCANCODE_PAGEUP: case SDL_SCANCODE_Q: return KDC_UI_PREVIOUS;
    case SDL_SCANCODE_PAGEDOWN: case SDL_SCANCODE_E: return KDC_UI_NEXT;
    case SDL_SCANCODE_F: return KDC_UI_EXTRA;
    case SDL_SCANCODE_R: return KDC_UI_OTHER;
    default: return 0;
    }
}

static uint32_t PadAction(KdcPadFamily family, int button)
{
    if (button == (int)KdcGlyphConfirm(family)) return KDC_UI_CONFIRM;
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_EAST: return KDC_UI_BACK;
    case SDL_GAMEPAD_BUTTON_WEST: return KDC_UI_OTHER;
    case SDL_GAMEPAD_BUTTON_NORTH: return KDC_UI_EXTRA;
    case SDL_GAMEPAD_BUTTON_START: return KDC_UI_MENU;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return KDC_UI_PREVIOUS;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return KDC_UI_NEXT;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return KDC_UI_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return KDC_UI_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return KDC_UI_GO_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return KDC_UI_GO_RIGHT;
    default: return 0;
    }
}

/* From the word of an SNES pad: directions, and the rest for what SDL does not know as a gamepad. */
static uint32_t WordAction(uint32_t word, bool all)
{
    uint32_t out = 0;
    if (word & SNES_PAD_UP) out |= KDC_UI_UP;
    if (word & SNES_PAD_DOWN) out |= KDC_UI_DOWN;
    if (word & SNES_PAD_LEFT) out |= KDC_UI_GO_LEFT;
    if (word & SNES_PAD_RIGHT) out |= KDC_UI_GO_RIGHT;
    if (!all) return out;
    if (word & SNES_PAD_A) out |= KDC_UI_CONFIRM;
    if (word & SNES_PAD_B) out |= KDC_UI_BACK;
    if (word & SNES_PAD_X) out |= KDC_UI_EXTRA;
    if (word & SNES_PAD_Y) out |= KDC_UI_OTHER;
    if (word & SNES_PAD_L) out |= KDC_UI_PREVIOUS;
    if (word & SNES_PAD_R) out |= KDC_UI_NEXT;
    return out;
}

bool KdcWindowSeatPresent(int seat)
{
    return snesrecomp_desktop_pad_id(seat) != 0 || g_config.player_src[seat] == 1;
}

/* ---- What the menu needs ------------------------------------------------------------------ */

static unsigned Word(unsigned address) { return g_ram[address] | (unsigned)g_ram[address + 1] << 8; }

static void Retry(void) { (void)KdcHoleRetryRequest(); }
static const char *RetryWhyNot(void)
{
    if (KdcHoleRetryAvailable()) return NULL;
    return KdcSettingsCurrent()->quick_retry ? "There is no hole to start again right now." :
                                               "Turn on Quick retry on the Play page first.";
}
static void Replays(void) { KdcReplayOpenBrowser(false); }
static const char *ReplaysWhyNot(void)
{
    return KdcUseUsEnhancements() ? NULL : "Replays need the USA game.";
}
static void States(void) { snesrecomp_desktop_request(kSnesDesktopRequest_StateMenu); }
static void Rewind(void) { snesrecomp_desktop_request(kSnesDesktopRequest_Rewind); }
static void Launcher(void) { snesrecomp_desktop_request(kSnesDesktopRequest_Launcher); }
static void Title(void) { snesrecomp_desktop_request(kSnesDesktopRequest_Reset); }
static void Quit(void) { snesrecomp_request_exit(); }
static bool Widescreen(void) { return g_config.widescreen; }
static void SetWidescreen(bool on) { g_config.widescreen = on; g_config_dirty = true; }
static int Volume(void) { return g_config.volume; }
static bool Fullscreen(void) { return snesrecomp_get_fullscreen() != 0; }
static void SetFullscreen(bool on) { snesrecomp_set_fullscreen(on ? 1 : 0); }
void KdcWindowApplySettings(void) { if (apply) apply(); }

/* ---- A restart for what the running presenter cannot draw -------------------------------- */

static const char kAppliedNote[] = "KDC_LOOK_APPLIED"; /* to the game that is started next */
static bool restart_due;               /* the menu says so, and it happens once play goes on */
static int restart_asked;              /* frames since; if play goes on for a while, it has failed */
static bool restart_failed;

static void Note(const char *name, bool on)
{
#ifdef _WIN32
    _putenv_s(name, on ? "1" : "");
#else
    if (on) setenv(name, "1", 1);
    else unsetenv(name);
#endif
}

bool KdcWindowWantsOpenGl(void)
{
    return KdcHdEnabled() && KdcOrbitEnabled() && KdcGameEffectsAny();
}

static bool Restarts(void) { return restart_due; }
static void Changed(void)
{
    KdcWindowApplySettings();
    restart_due = !restart_failed && snesrecomp_desktop_restart_gains_opengl();
}
static bool Save(void)
{
    if (!KdcSettingsSave(KdcSettingsSaved())) {
        /* A new process would not know of them. */
        restart_due = false;
        fputs("Settings: could not be saved; no restart for them\n", stderr);
        KdcToast(KDC_TOAST_WARNING, "The settings could not be saved. They hold until you quit.");
        return false;
    }
#ifndef __ANDROID__
    static bool told;
    if (!told && !restart_due && !restart_failed && KdcWindowWantsOpenGl() &&
        g_config.output_method != kOutputMethod_OpenGL) {
        told = true;
        fputs("Settings: this renderer cannot draw all that is on\n", stderr);
        const bool automatic = !g_config.renderer[0] || !strcmp(g_config.renderer, "auto");
        KdcToast(KDC_TOAST_WARNING, automatic ?
                 "3D shapes and light need a graphics card with OpenGL 3.3. The rest is on." :
                 "3D shapes and light need the renderer Auto or OpenGL. Choose it in the launcher before you play.");
    }
#endif
    return true;
}
static void SaveMenu(void) { (void)Save(); }

/* Before a frame of play. Anything else the player asked for on closing the menu comes first: the
 * host resets, and shows the rewind and the saved states until they close, before it gets here. */
static void RestartWhenDue(void)
{
    enum { GIVE_UP = 10 };             /* more than the host may run before it looks */
    if (restart_asked && ++restart_asked > GIVE_UP) {
        restart_asked = 0;
        restart_failed = true;
        Note(kAppliedNote, false);
        KdcToast(KDC_TOAST_INFO, "The new look shows the next time you start the game.");
    }
    if (!restart_due || KdcScreenCurrent() || KdcNetplayGated() || KdcPracticeVisible() || KdcReplayBrowserOpen())
        return;
    restart_due = false;
    restart_asked = 1;
    Note(kAppliedNote, true);
    snesrecomp_desktop_request(kSnesDesktopRequest_Restart);
}

/* ---- The 3D look, for those who have not seen it ------------------------------------------ */

static void SayApplied(void) { KdcToast(KDC_TOAST_GOOD, "The new look is on. The menu's Picture page has its options."); }

static void AnswerLook(bool modern)
{
    bool wide = g_config.widescreen;
    const bool was = wide;
    KdcSettingAnswerLook(modern, &wide);
    if (wide != was) SetWidescreen(wide);
    if (modern) Changed();
    const bool saved = Save();
    if (!modern) KdcToast(KDC_TOAST_INFO, "The new look waits on the menu's Picture page: Preset, Modern.");
    else if (saved && g_config.output_method == kOutputMethod_OpenGL) SayApplied();
}

/* Somebody has to be there to answer: no test, script or benchmark. */
static bool Attended(void)
{
    const char *driver = SDL_GetCurrentVideoDriver();
    return !getenv("KDC_SCREEN_SCRIPT") && !getenv("SNESRECOMP_RUN_FRAMES") && !KdcDevEnabled() &&
           driver && strcmp(driver, "dummy") && strcmp(driver, "offscreen");
}

static void OfferLook(bool now)
{
    enum { AFTER_FRAMES = 30 };        /* the window is up and the picture is not black */
    static int frames;
    static bool done;
    if (!now) {
        if (done || ++frames < AFTER_FRAMES) return;
        if (frames == AFTER_FRAMES) {
            const char *note = getenv(kAppliedNote);
            if (note && *note) SayApplied();
            Note(kAppliedNote, false);
            if (!KdcSettingsOfferLook() || !Attended()) done = true;
        }
        if (done || KdcScreenCurrent() || KdcNetplayGated() || KdcPracticeVisible() || KdcReplayBrowserOpen() ||
            KdcReplayIsPlaying()) return;
    }
    done = true;
    if (!KdcUseUsEnhancements()) return;
    KdcLookOfferConnect(AnswerLook);
    KdcScreenOpen(&kKdcLookOffer);
}

#ifndef __ANDROID__
enum { SHADERS_MAX = 40 };
static char shader_paths[SHADERS_MAX][160], shader_names[SHADERS_MAX][40];
static int shader_count;

/* The presets beside the game, named as their files are: "diorama-crisp" is Diorama Crisp. */
static int Shaders(void)
{
    if (shader_count) return shader_count;
    snprintf(shader_names[0], sizeof(shader_names[0]), "None");
    shader_count = 1;
    if (g_config.output_method != kOutputMethod_OpenGL) return shader_count;
    int found = 0;
    char **files = SDL_GlobDirectory("assets/shaders", "*.gls*", 0, &found);
    for (int i = 0; files && i < found && shader_count < SHADERS_MAX - 1; ++i) {
        if (files[i][0] == '_' || files[i][0] == '.' || strchr(files[i], '/')) continue;
        snprintf(shader_paths[shader_count], sizeof(shader_paths[0]), "assets/shaders/%s", files[i]);
        char *name = shader_names[shader_count];
        snprintf(name, sizeof(shader_names[0]), "%s", files[i]);
        name[strcspn(name, ".")] = '\0';
        bool start = true;
        for (char *c = name; *c; ++c) {
            if (*c == '-' || *c == '_') { *c = ' '; start = true; continue; }
            if (start) *c = (char)SDL_toupper(*c);
            start = false;
        }
        ++shader_count;
    }
    SDL_free(files);
    if (g_config.shader && *g_config.shader) {
        int i = 1;
        while (i < shader_count && strcmp(shader_paths[i], g_config.shader)) ++i;
        if (i == shader_count) {       /* a file of the player's own */
            snprintf(shader_paths[i], sizeof(shader_paths[0]), "%s", g_config.shader);
            snprintf(shader_names[i], sizeof(shader_names[0]), "Your own file");
            ++shader_count;
        }
    }
    return shader_count;
}
static const char *ShaderName(int index) { return shader_names[index]; }
static int Shader(void)
{
    if (g_config.shader && *g_config.shader)
        for (int i = 1; i < Shaders(); ++i) if (!strcmp(shader_paths[i], g_config.shader)) return i;
    return 0;
}
static void SetShader(int index)
{
    /* The configuration keeps the pointer. */
    g_config.shader = index ? shader_paths[index] : NULL;
    g_config_dirty = true;
    snesrecomp_desktop_reconfigure();
}
#endif

static bool OnCourse(void)
{
    return g_ppu && KdcIsCourse(g_ppu);
}

static bool OnHole(void)
{
    return KdcUseUsEnhancements() && !KdcPracticeVisible() && !KdcReplayBrowserOpen();
}

static void Where(char *text, int size)
{
    if (!OnHole()) return;
    const unsigned course = Word(COURSE), hole = Word(HOLE);
    if (course < 64 && hole < 8 && OnCourse())
        snprintf(text, (size_t)size, "Course %u, hole %u", course % 8 + 1, hole + 1);
}

static void Connect(void)
{
    static bool done;
    if (done) return;
    done = true;
    const KdcOverlayGame game = {
        .retry = Retry, .retry_why_not = RetryWhyNot,
        .replays = Replays, .replays_why_not = ReplaysWhyNot,
        .photo = KdcPhotoOpen, .photo_why_not = KdcPhotoWhyNot,
        .career = KdcUseUsEnhancements() ? KdcCareerOpen : NULL,
        .daily = KdcUseUsEnhancements() ? KdcDailyOpen : NULL, .daily_why_not = KdcDailyWhyNot,
#ifndef __ANDROID__                    /* no curl there */
        .community = KdcUseUsEnhancements() ? KdcCommunityOpen : NULL, .community_why_not = KdcCommunityWhyNot,
#endif
        .states = States, .rewind = Rewind, .launcher = Launcher, .title = Title, .quit = Quit,
        .widescreen = Widescreen, .set_widescreen = SetWidescreen,
        .volume = Volume, .set_volume = snesrecomp_desktop_set_volume,
#ifndef __ANDROID__
        .fullscreen = Fullscreen, .set_fullscreen = SetFullscreen,
        .shaders = Shaders, .shader_name = ShaderName, .shader = Shader, .set_shader = SetShader,
#endif
        .changed = Changed, .save = SaveMenu, .restarts = Restarts, .where = Where,
    };
    KdcOverlayConnect(&game);
}

int KdcWindowOpenMenu(void)
{
    if (KdcNetplayGated()) return 0;
    Connect();
    if (!KdcScreenCurrent()) KdcScreenOpen(&kKdcOverlay);
    return 1;
}

bool KdcWindowScreenOpen(void) { return KdcScreenCurrent() != NULL; }

/* ---- Bindings, for the pictures of buttons ----------------------------------------------- */

static KdcPadButton PadBinding(int snes)
{
    const int button = snesrecomp_desktop_pad_button(0, snes);
    return button < 0 ? KDC_BUTTON_NONE : (KdcPadButton)button;
}

static const char *KeyBinding(int snes)
{
    /* keybinds.h counts A B X Y L R Start Select and the directions. */
    static const signed char order[12] = {1, 3, 7, 6, 8, 9, 10, 11, 0, 2, 4, 5};
    static char name[12][24];
    const SDL_Scancode key = keybinds_get_button(1, order[snes]);
    if (key == SDL_SCANCODE_UNKNOWN) return NULL;
    snprintf(name[snes], sizeof(name[snes]), "%s", SDL_GetScancodeName(key));
    return name[snes];
}

/* ---- Events ------------------------------------------------------------------------------- */

static bool KeyIsBound(SDL_Scancode scan, SDL_Keycode key, SDL_Keymod mod)
{
    if (FindCmdForSdlKey(key, mod)) return true;
    for (int player = 0; player < 2; ++player) {
        if (g_config.player_src[player] != 1) continue;
        for (int i = 0; i < keybinds_button_count(); ++i)
            if (keybinds_get_button(player + 1, i) == scan) return true;
    }
    return false;
}

bool KdcWindowEvent(const void *sdl_event)
{
    const SDL_Event *event = sdl_event;
    const bool open = KdcScreenCurrent() != NULL;
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN: {
        /* Android's Back is no keyboard: the hints keep the buttons of the pad in hand.
         * GameActivity.java sends Menu during play and Escape while the touch controls are hidden. */
        bool back = event->key.scancode == SDL_SCANCODE_MENU;
#ifdef __ANDROID__
        back = back || event->key.scancode == SDL_SCANCODE_ESCAPE;
#endif
        if (!back) KdcGlyphUse(KDC_PAD_KEYBOARD);
        if (open) {
            pointer_last = false;
            if (!event->key.repeat) latched |= KeyAction(event->key.scancode, event->key.mod);
            /* Alt+Enter and the like keep working. */
            return !(event->key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI));
        }
        const bool menu = event->key.scancode == SDL_SCANCODE_ESCAPE || event->key.scancode == SDL_SCANCODE_AC_BACK;
        if (menu && !event->key.repeat && KdcSettingsCurrent()->menu_key && !KdcPracticeVisible() &&
            !KdcReplayBrowserOpen() && !KdcNetplayGated() &&
            !KeyIsBound(event->key.scancode, event->key.key, event->key.mod))
            return KdcWindowOpenMenu();
        if (event->key.scancode == SDL_SCANCODE_F9 && !(event->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_SHIFT | SDL_KMOD_GUI)) &&
            !event->key.repeat && !KdcPhotoWhyNot() &&
            !KeyIsBound(event->key.scancode, event->key.key, event->key.mod)) {
            KdcPhotoOpen();
            return true;
        }
        return false;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
        const KdcPadFamily family = FamilyOf(event->gbutton.which);
        KdcGlyphUse(family);
        pointer_last = false;
        if (open) latched_pad[event->gbutton.which == snesrecomp_desktop_pad_id(1)] |= PadAction(family, event->gbutton.button);
        return false;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (abs(event->gaxis.value) > 16000) {
            KdcGlyphUse(FamilyOf(event->gaxis.which));
            pointer_last = false;
        }
        return false;
    case SDL_EVENT_MOUSE_MOTION: {
        int w = 0, h = 0;
        SDL_GetWindowSize(SDL_GetWindowFromID(event->motion.windowID), &w, &h);
        if (w < 1 || h < 1) return open;
        const float x = event->motion.x / (float)w, y = event->motion.y / (float)h;
        if (fabsf(x - cursor_x) + fabsf(y - cursor_y) > 0.002f || left_down) {
            pointer_last = moved = true;
            touch_last = event->motion.which == SDL_TOUCH_MOUSEID;
            if (open && !touch_last) KdcGlyphUse(KDC_PAD_KEYBOARD);
        }
        if (left_down || right_down) {
            drag_x += event->motion.xrel / (float)w;
            drag_y += event->motion.yrel / (float)h;
        }
        cursor_x = x;
        cursor_y = y;
        return open;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        const bool down = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        int w = 0, h = 0;
        SDL_GetWindowSize(SDL_GetWindowFromID(event->button.windowID), &w, &h);
        if (w > 0 && h > 0) {
            cursor_x = event->button.x / (float)w;
            cursor_y = event->button.y / (float)h;
        }
        if (down) pointer_last = true;
        touch_last = event->button.which == SDL_TOUCH_MOUSEID;
        if (event->button.button == SDL_BUTTON_LEFT) {
            left_down = down;
            if (down && open) clicked = true;
        }
        if (event->button.button == SDL_BUTTON_RIGHT) right_down = down;
        return open;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        if (!open) return false;
        wheel += event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event->wheel.y : event->wheel.y;
        return true;
    case SDL_EVENT_DROP_FILE:              /* the editor has its own way with them */
        if (KdcPracticeCurrentView()->screen >= KDC_EDITOR_BOARD && !open) return false;
        if (event->drop.data) KdcShareFile(event->drop.data);
        return true;
    case SDL_EVENT_FINGER_DOWN: ++fingers; return false;
    case SDL_EVENT_FINGER_UP: case SDL_EVENT_FINGER_CANCELED: if (fingers) --fingers; return false;
    default: return false;
    }
}

/* ---- Test scripts ------------------------------------------------------------------------- */

/* KDC_SCREEN_SCRIPT=<file>: "600 menu" opens the menu before frame 600, "600 photo" photo mode,
 * "600 replays", "600 daily" and "600 community" those, "600 offer" the question about the look; "600 drop <file>" drops a file; "+12 down" presses a
 * button 12 ticks after a screen opened, "+20 at 300 410" puts the pointer there, in thousandths
 * of the window, and "+21 click" clicks; "+22 key Menu" sends a real key, by SDL's name for it.
 * For tests without anybody at the controls. */
typedef struct { int at; bool after_open; char what[16]; float x, y; char path[256]; } ScriptLine;
static ScriptLine *script;
static int script_lines, open_ticks;
static bool script_read;

static void ReadScript(void)
{
    script_read = true;
    const char *path = getenv("KDC_SCREEN_SCRIPT");
    FILE *file = path && *path ? fopen(path, "r") : NULL;
    if (path && *path && !file) fprintf(stderr, "Screen script: cannot read %s\n", path);
    char line[400];
    while (file && fgets(line, sizeof(line), file)) {
        ScriptLine entry = {0};
        const char *text = line;
        while (*text == ' ') ++text;
        if (*text == '#' || *text == '\n' || !*text) continue;
        entry.after_open = *text == '+';
        if (sscanf(text + entry.after_open, "%d %15s %f %f", &entry.at, entry.what, &entry.x, &entry.y) < 2) {
            fprintf(stderr, "Screen script: what is \"%s\"?\n", text);
            continue;
        }
        if (!strcmp(entry.what, "drop")) (void)sscanf(strstr(text, "drop") + 4, " %255[^\n]", entry.path);
        if (!strcmp(entry.what, "key")) (void)sscanf(strstr(text, "key") + 3, " %255[^\n]", entry.path);
        ScriptLine *grown = realloc(script, (size_t)(script_lines + 1) * sizeof(*script));
        if (!grown) break;
        script = grown;
        script[script_lines++] = entry;
    }
    if (file) fclose(file);
}

static uint32_t ScriptAction(const char *what)
{
    static const struct { const char *name; uint32_t action; } names[] = {
        {"up", KDC_UI_UP}, {"down", KDC_UI_DOWN}, {"left", KDC_UI_GO_LEFT}, {"right", KDC_UI_GO_RIGHT},
        {"confirm", KDC_UI_CONFIRM}, {"back", KDC_UI_BACK}, {"previous", KDC_UI_PREVIOUS}, {"next", KDC_UI_NEXT},
        {"extra", KDC_UI_EXTRA}, {"other", KDC_UI_OTHER}, {"menu", KDC_UI_MENU},
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        if (!strcmp(names[i].name, what)) return names[i].action;
    return 0;
}

/* Down and up at once, as GameActivity.java sends Android's Back. */
static void PressKey(const char *name)
{
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_GetScancodeFromName(name);
    event.key.key = SDL_GetKeyFromScancode(event.key.scancode, SDL_KMOD_NONE, false);
    event.key.down = true;
    if (event.key.scancode == SDL_SCANCODE_UNKNOWN) fprintf(stderr, "Screen script: no key \"%s\"\n", name);
    SDL_PushEvent(&event);
    event.type = SDL_EVENT_KEY_UP;
    event.key.down = false;
    SDL_PushEvent(&event);
}

void KdcWindowFrame(void)
{
    if (!script_read) ReadScript();
    KdcPhotoFrame(snes_frame_counter);
    KdcCommunityPoll();
    KdcDailyReturn();
    RestartWhenDue();
    OfferLook(false);
    for (int i = 0; i < script_lines; ++i)
        if (!script[i].after_open && script[i].at == snes_frame_counter) {
            script[i].at = -1; /* once: a frozen game stays at its frame */
            if (!strcmp(script[i].what, "menu")) (void)KdcWindowOpenMenu();
            if (!strcmp(script[i].what, "offer")) OfferLook(true);
            if (!strcmp(script[i].what, "photo")) KdcPhotoOpen();
            if (!strcmp(script[i].what, "replays")) KdcReplayOpenBrowser(false);
            if (!strcmp(script[i].what, "daily") && !KdcDailyWhyNot()) KdcDailyOpen();
            if (!strcmp(script[i].what, "community") && !KdcCommunityWhyNot()) KdcCommunityOpen();
            if (!strcmp(script[i].what, "drop")) KdcShareFile(script[i].path);
        }
}

/* ---- One tick of a screen ----------------------------------------------------------------- */

void KdcWindowScreenTick(uint32_t pads, uint32_t keys, uint32_t now)
{
    if (!script_read) ReadScript();
    static const KdcScreen *was_open;
    static uint32_t was[2], repeat[2], before;
    const bool fresh = was_open != KdcScreenCurrent();
    KdcUiInput in;
    memset(&in, 0, sizeof(in));
    in.milliseconds = now;
    in.seconds = fresh ? 0 : fminf(0.1f, (float)(now - before) / 1000);
    before = now;

    const uint8_t *state = (const uint8_t *)SDL_GetKeyboardState(NULL);
    const SDL_Keymod mod = SDL_GetModState();
    for (int key = 0; state && key < SDL_SCANCODE_COUNT; ++key)
        if (state[key]) in.held[0] |= KeyAction((SDL_Scancode)key, mod);
    /* The keys that play the game work too, but never against what they do here. */
    for (int seat = 0; seat < 2; ++seat) {
        const uint32_t word = keys >> (12 * seat) & 0xfff;
        if (!in.held[0] || seat) in.held[seat] |= WordAction(word, true);
        const SDL_JoystickID id = snesrecomp_desktop_pad_id(seat);
        SDL_Gamepad *pad = id ? SDL_GetGamepadFromID(id) : NULL;
        in.held[seat] |= WordAction(pads >> (12 * seat) & 0xfff, !pad);
        if (!pad) continue;
        const KdcPadFamily family = FamilyOf(id);
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
            if (SDL_GetGamepadButton(pad, (SDL_GamepadButton)b)) in.held[seat] |= PadAction(family, b);
        const float scale = 1 / 32767.0f;
        const float axes[4] = {SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) * scale,
                               SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) * scale,
                               SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) * scale,
                               SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY) * scale};
        if (hypotf(axes[0], axes[1]) > 0.2f) { in.left_x += axes[0]; in.left_y += axes[1]; }
        if (hypotf(axes[2], axes[3]) > 0.2f) { in.right_x += axes[2]; in.right_y += axes[3]; }
        in.lower = fmaxf(in.lower, SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) * scale);
        in.raise = fmaxf(in.raise, SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) * scale);
    }
    in.held[0] |= latched | latched_pad[0];
    in.held[1] |= latched_pad[1];
    latched = latched_pad[0] = latched_pad[1] = 0;
    if (fresh) open_ticks = 0;
    else ++open_ticks;
    for (int i = 0; i < script_lines; ++i) {
        if (!script[i].after_open || script[i].at != open_ticks) continue;
        in.held[0] |= ScriptAction(script[i].what);
        if (!strcmp(script[i].what, "at")) {
            cursor_x = script[i].x / 1000;
            cursor_y = script[i].y / 1000;
            pointer_last = moved = true;
        }
        if (!strcmp(script[i].what, "shot")) {
            const char *dir = getenv("SNESRECOMP_PRESENTED_DIR");
            char path[1024];
            snprintf(path, sizeof(path), "%s/screen_%04d.ppm", dir ? dir : ".", open_ticks);
            snesrecomp_desktop_save_window(path);
        }
        if (!strcmp(script[i].what, "click")) clicked = pointer_last = true;
        if (!strcmp(script[i].what, "key")) PressKey(script[i].path);
    }
    if (fresh) {               /* what opened the screen is not for it */
        memcpy(was, in.held, sizeof(was));
        repeat[0] = repeat[1] = 0;
        clicked = moved = false;
        wheel = drag_x = drag_y = 0;
    }
    for (int seat = 0; seat < 2; ++seat) {
        in.pressed[seat] = KdcUiPresses(in.held[seat], was[seat], now, &repeat[seat]);
        was[seat] = in.held[seat];
        in.any |= in.pressed[seat];
    }
    in.pointer = pointer_last;
    in.touch = touch_last;
    in.x = cursor_x * ui_width;
    in.y = cursor_y * ui_height;
    in.moved = moved;
    in.click = clicked;
    in.down = left_down || clicked;
    in.drag_right = right_down || fingers > 1;
    in.drag_x = drag_x * ui_width;
    in.drag_y = drag_y * ui_height;
    in.wheel = wheel;
    clicked = moved = false;
    wheel = drag_x = drag_y = 0;
    static bool pointer_shown, cursor_was;
    if (fresh) {
        cursor_was = SDL_CursorVisible();
        pointer_shown = cursor_was;
    }
    if (in.pointer != pointer_shown) {
        pointer_shown = in.pointer;
        if (pointer_shown) SDL_ShowCursor(); else SDL_HideCursor();
    }
    was_open = KdcScreenCurrent();
    KdcScreensTick(&in);
    if (!KdcScreenCurrent()) {
        was_open = NULL;
        if (cursor_was) SDL_ShowCursor(); else SDL_HideCursor();
        latched = 0;
        clicked = false;
    }
}

/* ---- The picture -------------------------------------------------------------------------- */

static double picture_shape = 4.0 / 3;
double KdcWindowPictureShape(void) { return picture_shape; }

/* The buttons of the menus that the game's own picture holds. */
static void MenuHints(const KdcUi *ui)
{
    enum { B = KDC_GLYPH_SNES, Y, SELECT, START, UP, RIGHT = B + 7, A, X, L, R };
    const KdcPracticeView *view = KdcPracticeCurrentView();
    KdcHint hints[9] = {{0, NULL}};
    int count = 0, action;
    float middle = ui->safe.x + ui->safe.w / 2, bottom = ui->safe.y + ui->safe.h - 10 * ui->unit;
    #define HINT(button, text) (hints[count++] = (KdcHint){(KdcGlyph)(button), (text)})
    if (!KdcUseUsEnhancements() || KdcScreenCurrent()) return;
    if (KdcReplayBrowserConfirming(&action)) {
        HINT(A, "Replace"); HINT(B, "Keep");
    } else if (KdcReplayBrowserOpen()) {
        if (KdcReplayBrowserImporting()) { HINT(A, "Import"); HINT(B, "Back"); }
        else { HINT(A, "Play"); HINT(X, "Export"); HINT(Y, "Use as proof"); HINT(L, "Import"); HINT(B, "Close"); }
    } else if (KdcReplayIsPlaying()) {
        bottom = ui->picture.y + ui->picture.h * (224 - 27) / 224;
        const int state = KdcReplayPlaybackState();
        if (state == PLAYBACK_ACTIVE || state == PLAYBACK_PAUSED) HINT(A, state == PLAYBACK_PAUSED ? "Go on" : "Pause");
        if (state == PLAYBACK_PAUSED) HINT(X, "Next frame");
        if (state == PLAYBACK_ACTIVE) { HINT(L, "Slower"); HINT(R, "Faster"); }
        if (state == PLAYBACK_FINISHED || state == PLAYBACK_MISMATCH) { HINT(A, "Watch again"); HINT(B, "Done"); }
        else { HINT(Y, "Picture"); HINT(B, "Stop"); }
    } else if (view->screen >= KDC_EDITOR_BOARD) {
        KdcEditorUiHelpAt(&middle, &bottom);
        middle = ui->picture.x + ui->picture.w * middle;
        bottom = ui->picture.y + ui->picture.h * bottom;
        switch (KdcEditorUiHelp()) {
        case KDC_EDITOR_HELP_TYPING: HINT(UP, "Letter"); HINT(RIGHT, "Next"); HINT(B, "Delete"); HINT(A, "Done"); break;
        case KDC_EDITOR_HELP_DRAWER: HINT(A, "Choose"); HINT(R, "Page"); HINT(B, "Close"); break;
        case KDC_EDITOR_HELP_CONTROLS: HINT(A, "Use"); HINT(X, "Turn"); HINT(R, "Tab"); HINT(B, "Board"); break;
        case KDC_EDITOR_HELP_BOARD:
            HINT(A, "Place"); HINT(B, "Erase"); HINT(X, "Turn"); HINT(R, "Part"); HINT(Y, "Shelf"); HINT(SELECT, "Menu"); HINT(START, "Play");
            break;
        default: break;
        }
    } else if (view->screen == 1) {
        HINT(A, "Choose"); HINT(SELECT, "Replays"); HINT(Y, KdcReplaysPracticeGhostEnabled() ? "Ghost on" : "Ghost off");
        if (view->mode >= 4) HINT(L, "Copy code");
        HINT(R, "Paste code"); HINT(B, "Back");
    } else if (view->screen == 2) {
        HINT(A, "Choose"); HINT(X, "Record"); HINT(Y, "Ghost"); HINT(SELECT, "Replays"); HINT(B, "Back");
    } else if (view->screen == 3) {
        HINT(A, "Choose"); HINT(L, "Copy code"); HINT(R, "Paste code"); HINT(B, view->active ? "Exit" : "Back");
    }
    #undef HINT
    if (count) KdcUiHintBar(ui, middle, bottom, hints);
}

bool KdcWindowDraw(int width, int height, const SnesDisplayViewport *picture, double alpha,
                  SnesDesktopWindowLayer *out)
{
    static bool bound;
    if (!bound) {
        bound = true;
        KdcGlyphBindings(PadBinding, KeyBinding);
        if (SDL_HasGamepad()) {
            const SDL_JoystickID id = snesrecomp_desktop_pad_id(0);
            if (id) KdcGlyphUse(FamilyOf(id));
        }
    }
    if (picture->width > 0 && picture->height > 0) picture_shape = (double)picture->width / picture->height;
    KdcUiBox safe = {0, 0, (float)width, (float)height};
    int w = 0, h = 0;
    SDL_Rect area;
    if (g_window && SDL_GetWindowSize(g_window, &w, &h) && w > 0 && h > 0 &&
        SDL_GetWindowSafeArea(g_window, &area) && area.w > 0 && area.h > 0) {
        const float sx = (float)width / (float)w, sy = (float)height / (float)h;
        safe = (KdcUiBox){(float)area.x * sx, (float)area.y * sy, (float)area.w * sx, (float)area.h * sy};
    }
    KdcUi ui;
    KdcUiBegin(&ui, width, height, safe,
               (KdcUiBox){(float)picture->x, (float)picture->y, (float)picture->width, (float)picture->height},
               alpha, (uint32_t)SDL_GetTicks());
    ui_width = (float)ui.width;
    ui_height = (float)ui.height;
    float blur, dim;
    KdcStageDraw(&ui);
    KdcFrontDraw(&ui);
    KdcCardRideDraw(&ui);
    KdcModernHudDraw(&ui);
    KdcFlyoverDraw(&ui);
    MenuHints(&ui);
    KdcCharacterSelectOnline();
    KdcScreensDraw(&ui, &blur, &dim);
    float front_blur, front_dim;
    KdcFrontBehind(&front_blur, &front_dim);
    blur = fmaxf(blur, front_blur);
    dim = 1 - (1 - dim) * (1 - front_dim);
    dim = (float)(1 - (1 - dim) * (1 - KdcOrbitDarkness()));
    KdcUiPicture done;
    const bool any = KdcUiEnd(&done);
    if (!done.pixels || (!any && blur <= 0 && dim <= 0 && !done.changed_count)) return false;
    out->pixels = done.pixels;
    out->width = done.width;
    out->height = done.height;
    out->used = (SnesDesktopWindowPart){done.used[0], done.used[1], done.used[2], done.used[3]};
    out->revision = done.revision;
    out->changed_count = done.changed_count;
    for (int i = 0; i < done.changed_count; ++i)
        out->changed[i] = (SnesDesktopWindowPart){done.changed[i][0], done.changed[i][1], done.changed[i][2], done.changed[i][3]};
    out->blur = blur;
    out->dim = dim;
    return true;
}
