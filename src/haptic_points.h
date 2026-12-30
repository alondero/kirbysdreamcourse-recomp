#ifndef KDC_HAPTIC_POINTS_H
#define KDC_HAPTIC_POINTS_H

/* Marks in recovered C where something happens to the ball that can be felt. They only read
 * the game's memory, and take no time in it. The off-screen copies of the units have none, so
 * a simulated or planned shot makes no rumble. See src/game_haptics.c. */

#include "host_haptics.h"

struct CpuState;
#ifdef KDC_OFFSCREEN
#define KDC_HAPTIC(cpu, event) ((void)0)
#else
void KdcHapticsObserve(const struct CpuState *cpu, KdcHapticEvent event);
#define KDC_HAPTIC(cpu, event) KdcHapticsObserve((cpu), (event))
#endif

#endif
