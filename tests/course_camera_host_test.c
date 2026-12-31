#include "course_camera_host.h"
#include "course_camera.h"
#include "host_main.h"
#include "config.h"
#include "desktop/sdl_compat.h"
#include <assert.h>
#include <stdbool.h>
#include <string.h>

Config g_config = {.gamepad_deadzone = 8000, .player_src = {2, 0}};
static bool enabled = true;
static bool live = true;
int snes_frame_counter;
static int active = 1, connected = 1, modifiers;
static int calls, resets, horizontal, vertical, reset, tilt, moves;
static KdcCameraMove move;
static double pitch;
static int bound_scan = -1, system_code = -1;
static uint8_t keys[32];
static SnesDesktopAnalogInput pad;

bool KdcOrbitEnabled(void) { return enabled; }
bool snesrecomp_host_frame_is_live(void) { return live; }
void KdcOrbitReset(void) { ++resets; }
void KdcOrbitInput(int x, int y, bool r)
{
    ++calls; horizontal = x; vertical = y; reset = r;
}
void KdcOrbitTilt(int axis) { tilt = axis; }
void KdcOrbitMove(KdcCameraMove m) { move = m; ++moves; }
void KdcOrbitSetPitch(double radians) { pitch = radians; }
int snesrecomp_desktop_input_active(void) { return active; }
int snesrecomp_desktop_analog_input(int seat, SnesDesktopAnalogInput *out)
{
    assert(seat == 0);
    *out = pad;
    return connected;
}
const uint8_t *snesrecomp_sdl_get_keyboard_state(void) { return keys; }
SDL_Keymod SDL_GetModState(void) { return modifiers; }
int FindCmdForSdlKey(SDL_Keycode code, SDL_Keymod mod)
{
    (void)mod;
    return code == system_code;
}
int keybinds_button_count(void) { return 12; }
SDL_Scancode keybinds_get_button(int player, int button)
{
    return player == 1 && button == 0 ? bound_scan : -1;
}

int main(int argc, char **argv)
{
    if (argc > 1) {
        active = 0; /* Explicit playback works without keyboard focus. */
        pad = (SnesDesktopAnalogInput){.right_x = 32767, .right_y = -32768, .right_stick = 1};
        KdcOrbitBeforeFrame(false);
        assert(!horizontal && !vertical && !reset);
        if (!strcmp(argv[1], "invalid")) {
            active = 1;
            snes_frame_counter = 2;
            KdcOrbitBeforeFrame(false);
            assert(!horizontal && !vertical && !reset);
            return 0;
        }
        snes_frame_counter = 2;
        KdcOrbitBeforeFrame(false);
        assert(horizontal == 32767 && vertical == -32768 && reset);
        int old_calls = calls;
        KdcOrbitBeforeFrame(false);
        assert(calls == old_calls);
        snes_frame_counter = 3;
        KdcOrbitBeforeFrame(false);
        assert(horizontal == 32767 && vertical == -32768 && !reset);
        snes_frame_counter = 5;
        KdcOrbitBeforeFrame(false);
        assert(horizontal == -12000 && vertical == 6000 && !reset);
        snes_frame_counter = 1;
        KdcOrbitBeforeFrame(false);
        assert(!horizontal && !vertical && !reset);
        snes_frame_counter = 2;
        KdcOrbitBeforeFrame(false);
        assert(horizontal == 32767 && vertical == -32768 && reset);
        /* The later columns: pitch and field of view, and the smooth moves. */
        assert(KdcOrbitFieldOfView(0) == 0 && !moves && !pitch);
        snes_frame_counter = 7;
        KdcOrbitBeforeFrame(false);
        assert(move == KDC_MOVE_HOME && moves == 1 && !reset);
        assert(pitch > 1.396 && pitch < 1.397);                     /* 80 degrees */
        assert(KdcOrbitFieldOfView(30) > 0.349 && KdcOrbitFieldOfView(30) < 0.3491);
        snes_frame_counter = 8;
        KdcOrbitBeforeFrame(false);
        assert(move == KDC_MOVE_PLAN && moves == 2);
        snes_frame_counter = 1;
        KdcOrbitBeforeFrame(false);
        assert(KdcOrbitFieldOfView(0) == 0);
        live = false;
        old_calls = calls;
        snes_frame_counter = 5;
        KdcOrbitBeforeFrame(false);
        assert(calls == old_calls);
        return 0;
    }
    pad = (SnesDesktopAnalogInput){.right_x = 32767, .right_y = -32768, .right_stick = 1};
    KdcOrbitBeforeFrame(false);
    assert(horizontal == 32767 && vertical == -32768 && move == KDC_MOVE_HOME && moves == 1);
    KdcOrbitBeforeFrame(false);
    assert(moves == 1);                    /* once for a click */
    pad = (SnesDesktopAnalogInput){.right_y = -20000, .left_stick = 1, .left_trigger = 30000};
    KdcOrbitBeforeFrame(false);
    assert(tilt == 20000 && !vertical && move == KDC_MOVE_PLAN && moves == 2);
    KdcOrbitBeforeFrame(true);
    assert(vertical == -20000);            /* the trigger swaps it back to zoom */
    pad.left_trigger = tilt = 0;
    KdcOrbitBeforeFrame(true);
    assert(tilt == 20000 && !vertical && moves == 2);
    pad = (SnesDesktopAnalogInput){.right_x = 8000, .right_y = -7999};
    KdcOrbitBeforeFrame(false);
    assert(horizontal == 8000 && vertical == -7999 && !reset);

    connected = 0;
    keys[SDL_SCANCODE_KP_6] = keys[SDL_SCANCODE_KP_8] = 1;
    keys[SDL_SCANCODE_KP_5] = 1;
    KdcOrbitBeforeFrame(false);
    assert(horizontal == 32767 && vertical == -32767 && move == KDC_MOVE_HOME && moves == 3);
    keys[SDL_SCANCODE_KP_4] = 1;
    KdcOrbitBeforeFrame(false);
    assert(!horizontal);
    keys[SDL_SCANCODE_KP_4] = keys[SDL_SCANCODE_KP_8] = 0;
    keys[SDL_SCANCODE_KP_5] = 0;
    g_config.player_src[0] = 1;
    bound_scan = SDL_SCANCODE_KP_6;
    KdcOrbitBeforeFrame(false);
    assert(!horizontal); /* Rebound SNES controls win. */
    bound_scan = -1;
    system_code = SDLK_KP_6;
    KdcOrbitBeforeFrame(false);
    assert(!horizontal); /* Rebound system hotkeys win too. */
    system_code = -1;
    modifiers = KMOD_CTRL;
    KdcOrbitBeforeFrame(false);
    assert(!horizontal);
    modifiers = 0;
    int old_calls = calls;
    active = 0;
    KdcOrbitBeforeFrame(false);
    assert(calls == old_calls); /* No movement behind modal/focus/pause gate. */
    active = 1;
    enabled = false;
    KdcOrbitBeforeFrame(false);
    assert(calls == old_calls && resets == 1);
    return 0;
}
