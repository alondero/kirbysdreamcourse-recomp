#ifndef KDC_AIM_MODERN_INPUT_H
#define KDC_AIM_MODERN_INPUT_H

/* Modern aiming: the left stick and the mouse point the shot. Off by default.
 *
 * They become ordinary buttons before the frame's input is recorded or sent, so a replay or
 * a netplay session needs nothing of this. See docs/modern-aiming.md. */

#include <stdbool.h>
#include <stdint.h>

void KdcAimInputInitialize(void);
void KdcAimInputReset(void);
/* Reads the stick, the trigger and the mouse, or KDC_AIM_INPUT_SCRIPT. Once per live frame,
 * before it runs. */
void KdcAimInputSample(void);
/* Before the frame runs, on the inputs of both pads. */
void KdcAimInputFrame(uint32_t *inputs);
/* Netplay: on the local player's buttons, before they are sent. */
uint16_t KdcAimInputNetplay(unsigned player, uint16_t pad);
bool KdcAimInputEnabled(void);
/* The pointer aims, so the view keeps the ball in the middle (now, or ever). */
bool KdcAimInputCenters(void);
bool KdcAimInputPointing(void);
#endif
