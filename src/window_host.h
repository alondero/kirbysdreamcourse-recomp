#ifndef KDC_WINDOW_HOST_H
#define KDC_WINDOW_HOST_H

#include "desktop/window_layer.h"

#include <stdbool.h>
#include <stdint.h>

/* The host's side of what lies over the window: hooks of SnesDesktopHostGame for the layer,
 * the events and the screens. See window_ui.h and window_screens.h. */

bool KdcWindowDraw(int width, int height, const SnesDisplayViewport *picture, double alpha,
                  SnesDesktopWindowLayer *out);
bool KdcWindowEvent(const void *sdl_event);
int KdcWindowOpenMenu(void);
bool KdcWindowScreenOpen(void);
void KdcWindowScreenTick(uint32_t pads, uint32_t keys, uint32_t milliseconds);
/* Once per simulated frame: test scripts, and files dropped since. */
void KdcWindowFrame(void);

void KdcWindowApplySettings(void);
/* Light, sky, particles, trails and solid shapes are drawn by the GPU course renderer alone. */
bool KdcWindowWantsOpenGl(void);
/* Width over height of the game's picture in the window. */
double KdcWindowPictureShape(void);
/* The depth of the course's last picture on the GPU, or 0. */
unsigned KdcWindowOrbitDepth(void);

/* Set by main.c: applies settings that changed while the game is frozen. */
void KdcWindowOnChange(void (*apply)(void));

/* Whether the player has a controller of their own, for screens that both use. */
bool KdcWindowSeatPresent(int seat);

#endif
