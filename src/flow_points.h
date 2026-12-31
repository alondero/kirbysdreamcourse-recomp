#ifndef KDC_FLOW_POINTS_H
#define KDC_FLOW_POINTS_H

/* Points in the game's own flow where optional features act: a menu is laid out,
 * a hole starts, a palette is chosen. A point is named by its original PC.
 *
 * Recovered C that contains a point calls KdcFlowReach() there, before the
 * instruction at that PC. A point no recovered code contains (the Japanese ROM,
 * or the interpret-everything reference) is reported by an interpreter hook. */

#include <stdbool.h>
#include <stdint.h>

#include "decomp_routines.h"

/* The address of a routine or point without the FastROM bit, as a handler compares it with
 * `pc & 0x7fffff`. AT(Routine) is the whole address, as KdcFlowOn takes it. */
#define KDC_SITE(Routine) (AT(Routine) & 0x7fffff)

struct CpuState;
typedef void (*KdcFlowHandler)(struct CpuState *cpu, uint32_t pc);

/* Handlers of one point run in registration order. */
bool KdcFlowOn(uint32_t pc, KdcFlowHandler handler);
/* The same for a point in the middle of a recovered routine, which is no entry of its own. When
 * a frame ends inside the routine, the interpreter goes on with it, so the point is hooked
 * there as well. That costs time on every interpreted instruction: register these only when a
 * feature is in use. */
bool KdcFlowOnInside(uint32_t pc, KdcFlowHandler handler);
/* From a handler: continue at another PC. Later handlers do not run. */
void KdcFlowRedirect(uint32_t pc);
/* Run the handlers for pc. Returns the PC to continue at, or zero. */
uint32_t KdcFlowReach(struct CpuState *cpu, uint32_t pc);
/* How many points depend on an interpreter hook. */
unsigned KdcFlowInterpreterHooks(void);
void KdcFlowClear(void);

/* Announce a point inside a recovered routine, before the instruction at pc. For units on
 * decomp_65816.h. The off-screen copies of the units have no optional features. */
#ifdef KDC_OFFSCREEN
#define KDC_FLOW_POINT(cpu, pc) ((void)0)
#else
#define KDC_FLOW_POINT(cpu, pc) do { \
        GuestBoundary((cpu), (pc)); \
        const uint32_t kdc_flow_next = KdcFlowReach((cpu), (uint32_t)(cpu)->PB << 16 | (pc)); \
        if (kdc_flow_next) return interp_bridge_lle_yield_unwind((cpu), kdc_flow_next); \
    } while (0)
#endif

#endif
