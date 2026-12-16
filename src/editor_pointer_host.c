#include "editor_pointer_host.h"

#include "config.h"
#include "desktop/sdl_compat.h"
#include "editor_pointer.h"
#include "host_api.h"
#include "host_main.h"
#include "keybinds.h"
#include "portrait_layout.h"
#include "practice.h"

#if SNESRECOMP_SDL3
static bool SDLCALL EditorWheelWatch(void *unused, SDL_Event *event)
#else
static int SDLCALL EditorWheelWatch(void *unused, SDL_Event *event)
#endif
{
    if (event->type == SDL_MOUSEWHEEL) {
        float y = event->wheel.y;
        if (event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) y = -y;
        float *pending = (float *)unused;
        *pending += y;
    }
#if SNESRECOMP_SDL3
    return false;
#else
    return 0;
#endif
}

/* Modified editor chords are distinct commands even when the base key is a
 * SNES keyboard binding; practice suppresses the underlying pad bit while the
 * chord is held. Plain editor keys still yield to those bindings. */
static bool EditorCommandKey(const uint8_t *keys, SDL_Scancode scan, SDL_Keycode code)
{
    return keys[scan] && !FindCmdForSdlKey(code, SDL_GetModState());
}

static bool EditorKey(const uint8_t *keys, SDL_Scancode scan, SDL_Keycode code)
{
    if (!keys[scan] || FindCmdForSdlKey(code, SDL_GetModState())) return false;
    for (int player = 0; player < kSnesHostPadSeats; ++player) {
        if (g_config.player_src[player] != 1) continue;
        for (int button = 0; button < keybinds_button_count(); ++button)
            if (keybinds_get_button(player + 1, button) == scan) return false;
    }
    return true;
}

void KdcEditorPointerSample(void)
{
    if (!g_window) return;
    static bool editor_cursor;
    bool editor = KdcPracticeCurrentView()->screen >= KDC_EDITOR_BOARD;
    if (editor != editor_cursor) {
        if (editor) snesrecomp_sdl_show_cursor(true);
        else {
            Uint32 flags = SDL_GetWindowFlags(g_window);
            snesrecomp_sdl_show_cursor((flags & SDL_WINDOW_FULLSCREEN) == 0);
        }
        editor_cursor = editor;
    }
    int window_width = 0, window_height = 0;
    SDL_GetWindowSize(g_window, &window_width, &window_height);
    float x, y;
#if SNESRECOMP_SDL3
    SDL_MouseButtonFlags buttons = SDL_GetMouseState(&x, &y);
#else
    int ix = 0, iy = 0;
    Uint32 buttons = SDL_GetMouseState(&ix, &iy);
    x = (float)ix;
    y = (float)iy;
#endif
    int frame_width = snesrecomp_desktop_frame_width();
    int frame_height = snesrecomp_desktop_frame_height();
    float frame_x = 0, frame_y = 0;
    unsigned mouse_buttons = 0;
    if (buttons & SDL_BUTTON_MASK(SDL_BUTTON_LEFT)) mouse_buttons |= KDC_EDITOR_MOUSE_PRIMARY;
    if (buttons & SDL_BUTTON_MASK(SDL_BUTTON_RIGHT)) mouse_buttons |= KDC_EDITOR_MOUSE_SECONDARY;
    if (buttons & SDL_BUTTON_MASK(SDL_BUTTON_MIDDLE)) mouse_buttons |= KDC_EDITOR_MOUSE_MIDDLE;
    SnesDisplayViewport viewport;
    SnesDisplayAspect_ComputeViewport(frame_width, frame_height, window_width, window_height,
                                      SnesDisplayAspect_Clamp(g_config.display_aspect),
                                      g_config.ignore_aspect_ratio, false, &viewport);
#ifdef __ANDROID__
    {
        int safe_x = 0, safe_y = 0, safe_width = window_width, safe_height = window_height;
        SDL_Rect safe;
        if (SDL_GetWindowSafeArea(g_window, &safe) && safe.w > 0 && safe.h > 0) {
            safe_x = safe.x;
            safe_y = safe.y;
            safe_width = safe.w;
            safe_height = safe.h;
        }
        KdcPortraitLayout layout;
        if (KdcPortraitLayoutCompute(frame_width, frame_height, window_width, window_height,
                                     safe_x, safe_y, safe_width, safe_height,
                                     g_config.display_aspect, g_config.ignore_aspect_ratio,
                                     &layout))
            viewport = layout.viewport;
    }
#endif
    bool inside = KdcEditorPointerFromViewport(
        x, y, frame_width, frame_height, &viewport, &frame_x, &frame_y);
    /* A stationary mouse must not fight controller editing merely because it
     * happens to be over the board. Any editor button wakes pointer ownership. */
    static KdcEditorPointerActivation activation;
    bool present = KdcEditorPointerOwnsFrame(&activation, x, y, inside, mouse_buttons != 0);

    static float wheel_events;
    static bool wheel_watch_added;
    if (!wheel_watch_added) {
        SDL_AddEventWatch(EditorWheelWatch, &wheel_events);
        wheel_watch_added = true;
    }
    float wheel_y = wheel_events;
    wheel_events = 0;

    uint32_t editor_keys = 0;
    const uint8_t *keys = snesrecomp_sdl_get_keyboard_state();
    if (keys && editor) {
        SDL_Keymod mod = SDL_GetModState();
        bool plain = !(mod & (KMOD_CTRL | KMOD_ALT | KMOD_SHIFT | KMOD_GUI));
        bool ctrl = (mod & KMOD_CTRL) && !(mod & (KMOD_ALT | KMOD_GUI));
        if (plain && EditorKey(keys, SDL_SCANCODE_O, SDLK_o)) editor_keys |= KDC_EDITOR_KEY_TOGGLE_ORBIT;
        if (ctrl && EditorCommandKey(keys, SDL_SCANCODE_Z, SDLK_z)) editor_keys |= KDC_EDITOR_KEY_UNDO;
        if (ctrl && EditorCommandKey(keys, SDL_SCANCODE_Y, SDLK_y)) editor_keys |= KDC_EDITOR_KEY_REDO;
        if (ctrl && (mod & KMOD_SHIFT) && EditorCommandKey(keys, SDL_SCANCODE_Z, SDLK_z))
            editor_keys = (editor_keys & ~KDC_EDITOR_KEY_UNDO) | KDC_EDITOR_KEY_REDO;
        if (ctrl && EditorCommandKey(keys, SDL_SCANCODE_S, SDLK_s)) editor_keys |= KDC_EDITOR_KEY_SAVE;
        if (plain && EditorKey(keys, SDL_SCANCODE_SPACE, SDLK_SPACE))
            editor_keys |= KDC_EDITOR_KEY_PLAYTEST;
        if (plain && EditorKey(keys, SDL_SCANCODE_LEFTBRACKET, SDLK_LEFTBRACKET)) editor_keys |= KDC_EDITOR_KEY_BRUSH_PREVIOUS;
        if (plain && EditorKey(keys, SDL_SCANCODE_RIGHTBRACKET, SDLK_RIGHTBRACKET)) editor_keys |= KDC_EDITOR_KEY_BRUSH_NEXT;
        if (plain && EditorKey(keys, SDL_SCANCODE_COMMA, SDLK_COMMA)) editor_keys |= KDC_EDITOR_KEY_GROUP_PREVIOUS;
        if (plain && EditorKey(keys, SDL_SCANCODE_PERIOD, SDLK_PERIOD)) editor_keys |= KDC_EDITOR_KEY_GROUP_NEXT;
        if (plain && EditorKey(keys, SDL_SCANCODE_PAGEUP, SDLK_PAGEUP)) editor_keys |= KDC_EDITOR_KEY_RAISE;
        if (plain && EditorKey(keys, SDL_SCANCODE_PAGEDOWN, SDLK_PAGEDOWN)) editor_keys |= KDC_EDITOR_KEY_LOWER;
        if (plain && EditorKey(keys, SDL_SCANCODE_1, SDLK_1)) editor_keys |= KDC_EDITOR_KEY_CATEGORY_TERRAIN;
        if (plain && EditorKey(keys, SDL_SCANCODE_2, SDLK_2)) editor_keys |= KDC_EDITOR_KEY_CATEGORY_TEE;
        if (plain && EditorKey(keys, SDL_SCANCODE_3, SDLK_3)) editor_keys |= KDC_EDITOR_KEY_CATEGORY_ENEMIES;
        if (plain && EditorKey(keys, SDL_SCANCODE_4, SDLK_4)) editor_keys |= KDC_EDITOR_KEY_CATEGORY_OBSTACLES;
        if (plain && EditorKey(keys, SDL_SCANCODE_5, SDLK_5)) editor_keys |= KDC_EDITOR_KEY_CATEGORY_CLEAR;
        if (plain && EditorKey(keys, SDL_SCANCODE_KP_4, SDLK_KP_4)) editor_keys |= KDC_EDITOR_KEY_CAMERA_LEFT;
        if (plain && EditorKey(keys, SDL_SCANCODE_KP_6, SDLK_KP_6)) editor_keys |= KDC_EDITOR_KEY_CAMERA_RIGHT;
        if (plain && EditorKey(keys, SDL_SCANCODE_KP_8, SDLK_KP_8)) editor_keys |= KDC_EDITOR_KEY_CAMERA_IN;
        if (plain && EditorKey(keys, SDL_SCANCODE_KP_2, SDLK_KP_2)) editor_keys |= KDC_EDITOR_KEY_CAMERA_OUT;
        if (plain && EditorKey(keys, SDL_SCANCODE_KP_5, SDLK_KP_5)) editor_keys |= KDC_EDITOR_KEY_CAMERA_RESET;
    }
    KdcEditorInput input = {
        .x = frame_x, .y = frame_y, .frame_width = frame_width,
        .present = present, .buttons = mouse_buttons,
        .wheel_y = wheel_y, .keys = editor_keys
    };
    KdcPracticeEditorInput(&input);
}
