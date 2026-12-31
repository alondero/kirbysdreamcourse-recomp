#ifndef KDC_NETPLAY_SCRIPT_H
#define KDC_NETPLAY_SCRIPT_H

#include <stdint.h>

/* Lets a test play a network match without a window, which the framework's input scripts may
 * not. Off unless KDC_NETPLAY_SCRIPT names a file:
 *     100 110 80      hold these pad bits (hex) from tick 100 to 110
 *     stop 1500       halt both players' games after this tick
 * The pads go the way of a player's. Halted, with nothing left to correct, the game writes
 * netplay-frames.txt (each frame's hash of the memory, course and hole) and
 * netplay-wram.bin, and quits. */

/* This player's pad for the coming tick. */
uint16_t KdcNetplayScriptPad(unsigned player, uint16_t pad);
/* After a frame of the match, played for the first time or again after a rollback. */
void KdcNetplayScriptFrame(uint32_t frame);

#endif
