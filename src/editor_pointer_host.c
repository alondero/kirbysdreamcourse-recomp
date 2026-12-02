#include "editor_pointer_host.h"

#include "config.h"
#include "desktop/sdl_compat.h"
#include "editor_pointer.h"
#include "host_api.h"
#include "host_main.h"
#include "practice.h"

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
    bool primary_down = (buttons & SDL_BUTTON_MASK(SDL_BUTTON_LEFT)) != 0;
    bool inside = KdcEditorPointerFromWindow(
        x, y, window_width, window_height, frame_width, frame_height,
        g_config.display_aspect, g_config.ignore_aspect_ratio, &frame_x, &frame_y);
    /* A stationary mouse must not fight controller editing merely because it
     * happens to be over the board. */
    static KdcEditorPointerActivation activation;
    bool present = KdcEditorPointerOwnsFrame(&activation, x, y, inside, primary_down);
    KdcPracticePointerInput(frame_x, frame_y, present, primary_down, frame_width);
}
