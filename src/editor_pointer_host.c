#include "editor_pointer_host.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "course_orbit.h"
#include "desktop/sdl_compat.h"
#include "editor_pointer.h"
#include "editor_ui.h"
#include "host_api.h"
#include "host_main.h"
#include "keybinds.h"
#include "launcher_settings.h"
#include "portrait_layout.h"
#include "practice.h"
#include "share_host.h"

/* What arrived since the last sample. SDL may deliver events and dialog
 * results from another thread. */
static struct {
    SDL_SpinLock lock;
    bool editor, typing;
    bool touch;
    unsigned buttons;
    uint8_t keys[SDL_NUM_SCANCODES];
    float wheel_x, wheel_y;
    char text[16];
    char path[1024];
    bool play;
    unsigned play_buttons;
    float play_wheel;
} pending;

static void Append(const char *text)
{
    size_t used = strlen(pending.text);
    for (; *text && used + 1 < sizeof(pending.text); ++text)
        if ((*text >= ' ' && *text <= '~') || *text == '\b') pending.text[used++] = *text;
    pending.text[used] = 0;
}

static void QueueFile(const char *path)
{
    if (!path || strlen(path) >= sizeof(pending.path)) return;
    strcpy(pending.path, path);
}

static unsigned ButtonBit(unsigned button)
{
    return button == SDL_BUTTON_LEFT ? KDC_EDITOR_MOUSE_PRIMARY :
        button == SDL_BUTTON_RIGHT ? KDC_EDITOR_MOUSE_SECONDARY :
        button == SDL_BUTTON_MIDDLE ? KDC_EDITOR_MOUSE_MIDDLE : 0;
}

static bool Receive(const SDL_Event *event)
{
    switch (event->type) {
    case SDL_MOUSEWHEEL: {
        float sign = event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
        pending.wheel_x += event->wheel.x * sign;
        pending.wheel_y += event->wheel.y * sign;
        /* The host would resize its window on Ctrl+wheel. */
        return false;
    }
    case SDL_MOUSEBUTTONDOWN:
        pending.buttons |= ButtonBit(event->button.button);
        pending.touch = event->button.which == SDL_TOUCH_MOUSEID;
        return true;
    case SDL_MOUSEMOTION:
        pending.touch = event->motion.which == SDL_TOUCH_MOUSEID;
        return true;
    case SDL_FINGERDOWN:
        pending.touch = true;
        return true;
    case SDL_TEXTINPUT:
        if (pending.typing) Append(event->text.text);
        return true;
    case SDL_DROPFILE:
#if SNESRECOMP_SDL3
        QueueFile(event->drop.data);
        return true;
#else
        QueueFile(event->drop.file);
        SDL_free(event->drop.file);
        return false;
#endif
    case SDL_KEYDOWN: {
#if SNESRECOMP_SDL3
        SDL_Scancode scan = event->key.scancode;
#else
        SDL_Scancode scan = event->key.keysym.scancode;
#endif
        if (scan < SDL_NUM_SCANCODES) pending.keys[scan] = 1;
        if (pending.typing && scan == SDL_SCANCODE_BACKSPACE) Append("\b");
        /* Letters of a name are not the host's shortcuts. */
        return !pending.typing;
    }
    default: return true;
    }
}

/* Clicks and the wheel while the mouse aims. A touch is for the controls on the screen. */
static bool ReceivePlay(const SDL_Event *event)
{
    if (event->type == SDL_MOUSEWHEEL && !(SDL_GetModState() & KMOD_CTRL)) {
        pending.play_wheel += event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event->wheel.y : event->wheel.y;
        return false;
    }
    if (event->type == SDL_MOUSEBUTTONDOWN && event->button.which != SDL_TOUCH_MOUSEID) {
        pending.play_buttons |= ButtonBit(event->button.button);
        return false;
    }
    return true;
}

#if SNESRECOMP_SDL3
static bool SDLCALL EditorEventFilter(void *unused, SDL_Event *event)
#else
static int SDLCALL EditorEventFilter(void *unused, SDL_Event *event)
#endif
{
    (void)unused;
    SDL_AtomicLock(&pending.lock);
    bool keep = pending.editor ? Receive(event) : !pending.play || ReceivePlay(event);
    SDL_AtomicUnlock(&pending.lock);
    return keep;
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

static uint32_t EditorKeys(const uint8_t *keys, bool typing)
{
    uint32_t bits = 0;
    if (typing) {
        if (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER]) bits |= KDC_EDITOR_KEY_SUBMIT;
        if (keys[SDL_SCANCODE_ESCAPE]) bits |= KDC_EDITOR_KEY_BACK;
        return bits;
    }
    SDL_Keymod mod = SDL_GetModState();
    bool plain = !(mod & (KMOD_CTRL | KMOD_ALT | KMOD_SHIFT | KMOD_GUI));
    bool ctrl = (mod & KMOD_CTRL) && !(mod & (KMOD_ALT | KMOD_GUI));
    if (mod & KMOD_SHIFT) bits |= KDC_EDITOR_KEY_SHIFT;
    if (ctrl) {
        if (EditorCommandKey(keys, SDL_SCANCODE_Z, SDLK_z))
            bits |= mod & KMOD_SHIFT ? KDC_EDITOR_KEY_REDO : KDC_EDITOR_KEY_UNDO;
        if (EditorCommandKey(keys, SDL_SCANCODE_Y, SDLK_y)) bits |= KDC_EDITOR_KEY_REDO;
        if (EditorCommandKey(keys, SDL_SCANCODE_S, SDLK_s)) bits |= KDC_EDITOR_KEY_SAVE;
    }
    if (!plain) return bits;
    if (EditorKey(keys, SDL_SCANCODE_ESCAPE, SDLK_ESCAPE)) bits |= KDC_EDITOR_KEY_BACK;
    if (EditorKey(keys, SDL_SCANCODE_SPACE, SDLK_SPACE)) bits |= KDC_EDITOR_KEY_PLAYTEST;
    if (EditorKey(keys, SDL_SCANCODE_O, SDLK_o)) bits |= KDC_EDITOR_KEY_TOGGLE_ORBIT;
    if (EditorKey(keys, SDL_SCANCODE_E, SDLK_e)) bits |= KDC_EDITOR_KEY_ERASE;
    if (EditorKey(keys, SDL_SCANCODE_H, SDLK_h)) bits |= KDC_EDITOR_KEY_HAND;
    if (EditorKey(keys, SDL_SCANCODE_HOME, SDLK_HOME)) bits |= KDC_EDITOR_KEY_FIT;
    if (EditorKey(keys, SDL_SCANCODE_LEFTBRACKET, SDLK_LEFTBRACKET)) bits |= KDC_EDITOR_KEY_PART_PREVIOUS;
    if (EditorKey(keys, SDL_SCANCODE_RIGHTBRACKET, SDLK_RIGHTBRACKET)) bits |= KDC_EDITOR_KEY_PART_NEXT;
    if (EditorKey(keys, SDL_SCANCODE_COMMA, SDLK_COMMA)) bits |= KDC_EDITOR_KEY_ROTATE_BACK;
    if (EditorKey(keys, SDL_SCANCODE_PERIOD, SDLK_PERIOD)) bits |= KDC_EDITOR_KEY_ROTATE;
    if (EditorKey(keys, SDL_SCANCODE_PAGEUP, SDLK_PAGEUP)) bits |= KDC_EDITOR_KEY_RAISE;
    if (EditorKey(keys, SDL_SCANCODE_PAGEDOWN, SDLK_PAGEDOWN)) bits |= KDC_EDITOR_KEY_LOWER;
    if (EditorKey(keys, SDL_SCANCODE_1, SDLK_1)) bits |= KDC_EDITOR_KEY_TAB_1;
    if (EditorKey(keys, SDL_SCANCODE_2, SDLK_2)) bits |= KDC_EDITOR_KEY_TAB_1 << 1;
    if (EditorKey(keys, SDL_SCANCODE_3, SDLK_3)) bits |= KDC_EDITOR_KEY_TAB_1 << 2;
    if (EditorKey(keys, SDL_SCANCODE_4, SDLK_4)) bits |= KDC_EDITOR_KEY_TAB_1 << 3;
    if (EditorKey(keys, SDL_SCANCODE_5, SDLK_5)) bits |= KDC_EDITOR_KEY_TAB_1 << 4;
    if (EditorKey(keys, SDL_SCANCODE_J, SDLK_j) || EditorKey(keys, SDL_SCANCODE_KP_4, SDLK_KP_4))
        bits |= KDC_EDITOR_KEY_CAMERA_LEFT;
    if (EditorKey(keys, SDL_SCANCODE_L, SDLK_l) || EditorKey(keys, SDL_SCANCODE_KP_6, SDLK_KP_6))
        bits |= KDC_EDITOR_KEY_CAMERA_RIGHT;
    if (EditorKey(keys, SDL_SCANCODE_I, SDLK_i) || EditorKey(keys, SDL_SCANCODE_KP_8, SDLK_KP_8))
        bits |= KDC_EDITOR_KEY_CAMERA_UP;
    if (EditorKey(keys, SDL_SCANCODE_K, SDLK_k) || EditorKey(keys, SDL_SCANCODE_KP_2, SDLK_KP_2))
        bits |= KDC_EDITOR_KEY_CAMERA_DOWN;
    return bits;
}

/* ---- Services for the interface ------------------------------------- */

static void TextInput(bool on)
{
    SDL_AtomicLock(&pending.lock);
    pending.typing = on;
    pending.text[0] = 0;
    SDL_AtomicUnlock(&pending.lock);
#if SNESRECOMP_SDL3
    if (on) SDL_StartTextInput(g_window);
    else SDL_StopTextInput(g_window);
#else
    if (on) SDL_StartTextInput();
    else SDL_StopTextInput();
#endif
}

static bool Percent(const char *path, char *out, size_t size)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0;
    for (; *path; ++path) {
        unsigned char c = (unsigned char)(*path == '\\' ? '/' : *path);
        if (used + 4 > size) return false;
        if (SDL_isalnum(c) || strchr("/:-_.~", c)) out[used++] = (char)c;
        else {
            out[used++] = '%';
            out[used++] = hex[c >> 4];
            out[used++] = hex[c & 15];
        }
    }
    out[used] = 0;
    return true;
}

#ifndef __ANDROID__
/* Shows the folder a finished file is in. */
static bool HandOver(const char *path)
{
    char folder[1024], escaped[3 * 1024 + 8], url[3 * 1024 + 16];
    snprintf(folder, sizeof(folder), "%s", path);
    char *slash = strrchr(folder, '/'), *other = strrchr(folder, '\\');
    if (other && (!slash || other > slash)) slash = other;
    if (!slash) return false;
    *slash = 0;
    if (!Percent(folder, escaped, sizeof(escaped))) return false;
    snprintf(url, sizeof(url), "file://%s%s", escaped[0] == '/' ? "" : "/", escaped);
#if SNESRECOMP_SDL3
    return SDL_OpenURL(url);
#else
    return SDL_OpenURL(url) == 0;
#endif
}
#endif

#if SNESRECOMP_SDL3
static void SDLCALL FileChosen(void *unused, const char *const *files, int filter)
{
    (void)unused, (void)filter;
    SDL_AtomicLock(&pending.lock);
    if (files && files[0]) QueueFile(files[0]);
    SDL_AtomicUnlock(&pending.lock);
}

static bool OpenFile(void)
{
#ifdef __ANDROID__
    /* The system picker filters by file type, and these have none. */
    SDL_ShowOpenFileDialog(FileChosen, NULL, g_window, NULL, 0, NULL, false);
#else
    static const SDL_DialogFileFilter filters[] = {
        {"Courses", "ips;kdccourse;kdchole"}, {"All files", "*"}
    };
    SDL_ShowOpenFileDialog(FileChosen, NULL, g_window, filters, 2, NULL, false);
#endif
    return true;
}

#ifdef __ANDROID__
static char handed_over[1024];

static void SDLCALL PlaceChosen(void *unused, const char *const *files, int filter)
{
    (void)unused, (void)filter;
    if (!files || !files[0]) return;
    size_t size = 0;
    void *bytes = SDL_LoadFile(handed_over, &size);
    if (bytes && !SDL_SaveFile(files[0], bytes, size))
        fprintf(stderr, "Editor: could not save a copy: %s\n", SDL_GetError());
    SDL_free(bytes);
}

static bool HandOver(const char *path)
{
    snprintf(handed_over, sizeof(handed_over), "%s", path);
    const char *leaf = strrchr(handed_over, '/');
    SDL_ShowSaveFileDialog(PlaceChosen, NULL, g_window, NULL, 0, leaf ? leaf + 1 : handed_over);
    return true;
}
#endif
#endif

static void LoadPending(const char *path)
{
    size_t size = 0;
    void *bytes = SDL_LoadFile(path, &size);
    const char *leaf = path;
    for (const char *c = path; *c; ++c)
        if (*c == '/' || *c == '\\') leaf = c + 1;
    if (bytes) KdcEditorUiFile(bytes, size, leaf);
    else KdcEditorUiNotice("That file couldn't be opened");
    SDL_free(bytes);
}

/* ---- Sampling ------------------------------------------------------- */

static void Viewport(int frame_width, int frame_height, int window_width, int window_height,
                     SnesDisplayViewport *viewport)
{
    SnesDisplayAspect_ComputeViewport(frame_width, frame_height, window_width, window_height,
                                      SnesDisplayAspect_Clamp(g_config.display_aspect),
                                      g_config.ignore_aspect_ratio, false, viewport);
#ifdef __ANDROID__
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
                                 g_config.display_aspect, g_config.ignore_aspect_ratio, &layout))
        *viewport = layout.viewport;
#endif
}

#if SNESRECOMP_SDL3
/* Two fingers on a screen move and pinch the view. */
static void SampleGesture(KdcEditorInput *input, const SnesDisplayViewport *viewport,
                          int window_width, int window_height)
{
    static bool active;
    static float last_x, last_y, last_spread;
    int device_count = 0;
    bool found = false;
    SDL_TouchID *devices = SDL_GetTouchDevices(&device_count);
    for (int i = 0; devices && i < device_count && !found; ++i) {
        if (SDL_GetTouchDeviceType(devices[i]) != SDL_TOUCH_DEVICE_DIRECT) continue;
        int count = 0;
        SDL_Finger **fingers = SDL_GetTouchFingers(devices[i], &count);
        if (fingers && count >= 2 && viewport->width > 0 && viewport->height > 0) {
            float x0 = fingers[0]->x * window_width, y0 = fingers[0]->y * window_height;
            float x1 = fingers[1]->x * window_width, y1 = fingers[1]->y * window_height;
            float spread = hypotf(x1 - x0, y1 - y0);
            float x = ((x0 + x1) / 2 - viewport->x) * input->frame_width / viewport->width;
            float y = ((y0 + y1) / 2 - viewport->y) * 224 / viewport->height;
            input->gesture = input->touch = true;
            input->x = x;
            input->y = y;
            if (active) {
                input->gesture_dx = x - last_x;
                input->gesture_dy = y - last_y;
                if (last_spread > 1 && spread > 1) input->gesture_zoom = spread / last_spread;
            }
            last_x = x;
            last_y = y;
            last_spread = spread;
            found = true;
        }
        SDL_free(fingers);
    }
    SDL_free(devices);
    active = found;
}

/* The same two fingers on the course turn, tilt and zoom its camera. */
static void PlayGesture(void)
{
    static bool camera;
    const bool wanted = KdcOrbitEnabled() && KdcPracticeCurrentView()->screen == 0 &&
                        snesrecomp_desktop_input_active();
    if (!wanted && !camera) return;
    int window_width = 0, window_height = 0;
    SDL_GetWindowSize(g_window, &window_width, &window_height);
    const int width = snesrecomp_desktop_frame_width(), height = snesrecomp_desktop_frame_height();
    SnesDisplayViewport viewport;
    Viewport(width, height, window_width, window_height, &viewport);
    KdcEditorInput input = {.frame_width = width, .gesture_zoom = 1};
    SampleGesture(&input, &viewport, window_width, window_height);
    /* The first sample is where the fingers landed. */
    if (wanted && camera && input.gesture) {
        KdcOrbitDrag(input.gesture_dx, input.gesture_dy, width, height, 0);
        KdcOrbitPinch(input.gesture_zoom);
    }
    camera = wanted && input.gesture;
}
#endif

static float Stick(int value)
{
    float amount = (fabsf(value / 32767.0f) - 0.2f) / 0.8f;
    return amount <= 0 ? 0 : value < 0 ? -fminf(amount, 1) : fminf(amount, 1);
}

void KdcEditorPointerSample(void)
{
    if (!g_window) return;
    static bool ready;
    if (!ready) {
        KdcEditorHost host = {.text_input = TextInput};
#if SNESRECOMP_SDL3
        host.copy_text = KdcShareCopyText;
        host.paste_text = KdcSharePasteText;
#endif
#if SNESRECOMP_SDL3
        host.open_file = OpenFile;
#endif
#ifndef __ANDROID__
        host.hand_over = HandOver;
        host.hand_over_label = "Show in folder";
#elif SNESRECOMP_SDL3
        host.hand_over = HandOver;
        host.hand_over_label = "Save a copy";
#endif
        KdcEditorUiSetHost(&host);
        SDL_SetEventFilter(EditorEventFilter, NULL);
        ready = true;
    }
    static bool was_editor;
    bool editor = KdcPracticeCurrentView()->screen >= KDC_EDITOR_BOARD;
    SDL_AtomicLock(&pending.lock);
    unsigned pressed = pending.buttons;
    uint8_t keys[SDL_NUM_SCANCODES];
    memcpy(keys, pending.keys, sizeof(keys));
    KdcEditorInput input = {.wheel_x = pending.wheel_x, .wheel_y = pending.wheel_y,
                            .touch = pending.touch};
    memcpy(input.text, pending.text, sizeof(input.text));
    char path[sizeof(pending.path)];
    memcpy(path, pending.path, sizeof(path));
    bool typing = pending.typing;
    pending.editor = editor;
    pending.buttons = 0;
    pending.wheel_x = pending.wheel_y = 0;
    pending.text[0] = pending.path[0] = 0;
    memset(pending.keys, 0, sizeof(pending.keys));
    SDL_AtomicUnlock(&pending.lock);
    if (editor != was_editor) {
        if (editor) snesrecomp_sdl_show_cursor(true);
        else {
            Uint32 flags = SDL_GetWindowFlags(g_window);
            snesrecomp_sdl_show_cursor((flags & SDL_WINDOW_FULLSCREEN) == 0);
            if (typing) TextInput(false);
        }
        was_editor = editor;
    }
    if (!editor) {
#if SNESRECOMP_SDL3
        PlayGesture();
#endif
        return;
    }
    if (path[0]) LoadPending(path);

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
    for (unsigned button = 1; button <= 3; ++button)
        if (buttons & SDL_BUTTON_MASK(button)) pressed |= ButtonBit(button);
    input.buttons = pressed;
    input.frame_width = snesrecomp_desktop_frame_width();
    int frame_height = snesrecomp_desktop_frame_height();
    SnesDisplayViewport viewport;
    Viewport(input.frame_width, frame_height, window_width, window_height, &viewport);
    if (viewport.width > 0 && viewport.height > 0)
        input.pixel_aspect = (float)viewport.width / input.frame_width /
            ((float)viewport.height / frame_height);
    /* A pointer that left the window is nowhere, unless it is dragging. */
    input.present = KdcEditorPointerFromViewport(x, y, input.frame_width, frame_height,
                                                 &viewport, &input.x, &input.y) &&
        (pressed || input.touch || SDL_GetMouseFocus() == g_window);
#if SNESRECOMP_SDL3
    SampleGesture(&input, &viewport, window_width, window_height);
#endif

    const uint8_t *state = snesrecomp_sdl_get_keyboard_state();
    for (int i = 0; i < SDL_NUM_SCANCODES; ++i) {
        if (state && state[i]) keys[i] = 1;
        if (keys[i]) input.keyboard = true;
    }
    input.keys = EditorKeys(keys, typing);
    SnesDesktopAnalogInput pad;
    if (snesrecomp_desktop_analog_input(0, &pad)) {
        input.stick_x = Stick(pad.right_x);
        input.stick_y = Stick(pad.right_y);
    }
    KdcPracticeEditorInput(&input);
}

bool KdcPlayPointerSample(bool wanted, KdcPlayPointer *pointer)
{
    static float wheel;            /* part of a notch, from a smooth wheel */
    static bool cursor;
    static KdcPointerPress press;
    *pointer = (KdcPlayPointer){0};
    if (!g_window) return false;
    SDL_AtomicLock(&pending.lock);
    pending.play = wanted;
    pointer->buttons = pending.play_buttons;
    wheel += pending.play_wheel;
    pending.play_buttons = 0;
    pending.play_wheel = 0;
    SDL_AtomicUnlock(&pending.lock);
    if (wanted != cursor) {
        /* A full screen hides the cursor; a mouse that aims needs it. */
        snesrecomp_sdl_show_cursor(wanted || !(SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN));
        cursor = wanted;
    }
    if (!wanted) { wheel = 0; press = (KdcPointerPress){0}; return false; }
    pointer->wheel = (int)wheel;
    wheel -= (float)pointer->wheel;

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
    for (unsigned button = 1; button <= 3; ++button)
        if (buttons & SDL_BUTTON_MASK(button)) pointer->buttons |= ButtonBit(button);
    const int width = snesrecomp_desktop_frame_width(), height = snesrecomp_desktop_frame_height();
    SnesDisplayViewport viewport;
    Viewport(width, height, window_width, window_height, &viewport);
    const bool counts = KdcPointerFollow(&press, x, y, width, height, &viewport, pointer->buttons,
                                         &pointer->x, &pointer->y);
    pointer->buttons = press.held;
    pointer->present = counts && (pointer->buttons || SDL_GetMouseFocus() == g_window);
    return true;
}
