#ifndef KDC_OFFSCREEN_H
#define KDC_OFFSCREEN_H

/* The course, run out of sight.
 *
 * A KdcOffscreen is a private console: its own work RAM, registers, multiplier and pads.
 * It runs the game's code from any point of a hole without a picture, sound or clock, and
 * touches nothing of the running game. The CPU opponent plans with it.
 *
 * Code runs from the recovered units, compiled a second time against the untimed layer in
 * offscreen_guest.h. What they leave out is interpreted from the ROM. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cpu_state.h"

enum { KDC_OFFSCREEN_RAM = 0x20000 };

struct KdcOffscreen;
/* Called before the instruction at a watched PC; may change work RAM. */
typedef void (*KdcOffscreenWatcher)(void *context, struct KdcOffscreen *console, uint32_t pc);

typedef struct KdcOffscreen {
    CpuState cpu;                 /* cpu.ram is the private work RAM */
    uint32_t pc;                  /* the next instruction */
    uint16_t pads[2];             /* as the joypad registers read */
    bool interpret;               /* leave the recovered code out, to check it */
    uint16_t horizon;             /* steps a level aiming guide looks ahead; 0: the game's own */
    uint8_t factor;               /* the multiplier and divider at $4202 */
    uint16_t dividend, quotient, product;
    uint16_t matrix_a;            /* the picture processor's signed multiplier */
    uint8_t matrix_b, matrix_latch;
    uint8_t ports[4];             /* the sound processor repeats what it is told */
    uint8_t blanking;             /* $4212 alternates: nothing waits for a scanline */
    bool stuck;                   /* the code has stopped or lost its way */
    uint32_t steps;               /* left before a run counts as stuck */
    KdcOffscreenWatcher watcher;  /* of the run in progress */
    void *context;
    uint64_t instructions;        /* interpreted, for the profile */
} KdcOffscreen;

/* The ROM image, a power of two in size. Returns false if off-screen runs are unavailable. */
bool KdcOffscreenSetRom(const uint8_t *rom, size_t size);
/* Watch these PCs, in banks $00-$07 or their mirrors, after KdcOffscreenSetRom. Only
 * interpreted code is watched: recovered units call each other in C, unseen. False, and
 * nothing is watched, if a PC is an entry of recovered code. */
bool KdcOffscreenWatch(const uint32_t *pcs, unsigned count);

/* Start from a processor state and its work RAM. `ram` is the private copy's storage. */
void KdcOffscreenBegin(KdcOffscreen *console, uint8_t *ram, const CpuState *cpu,
                       const uint8_t *work_ram, uint32_t pc);
/* `to` keeps its own storage. */
void KdcOffscreenCopy(KdcOffscreen *to, const KdcOffscreen *from);

/* Run a subroutine whose return frame is on the stack. False: it did not return. */
bool KdcOffscreenCall(KdcOffscreen *console);
/* Run to where the main program waits for the next frame. False: it never got there. */
bool KdcOffscreenFinishFrame(KdcOffscreen *console, KdcOffscreenWatcher watcher, void *context);
/* From that wait, take the vertical blank with these pads and run the next frame. */
bool KdcOffscreenFrame(KdcOffscreen *console, KdcOffscreenWatcher watcher, void *context);

#endif
