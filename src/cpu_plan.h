#ifndef KDC_CPU_PLAN_H
#define KDC_CPU_PLAN_H

/* How the CPU opponent chooses a shot: docs/cpu-opponent.md. */

#include <stdbool.h>
#include <stdint.h>

#include "cpu_seat.h"
#include "cpu_state.h"

/* What a shot led to: read from the work RAM when it is over. */
typedef struct {
    unsigned winner;                             /* word offset / 2, or $FFFF */
    unsigned stars[2];
    bool fell;
    uint8_t place[24];                           /* player two's saved position */
} KdcCpuOutcome;

typedef struct {
    KdcCpuShot shot;
    KdcCpuPress press;
    unsigned press_frame;
    double score;
    bool simulated;                              /* `outcome` was played off-screen */
    KdcCpuOutcome outcome;
    double without;                              /* the best score that leaves the ability */
    unsigned previews, rollouts, simulated_frames, frames;
} KdcCpuPlan;

/* The length of a turn's planning in frames of aiming. The search always fits. */
unsigned KdcCpuPlanFrames(unsigned difficulty);
/* `regs` and `ram`: the state at $81:A680, the turn's first frame of aiming, before the seat
 * has seen it. `abilities`: B may be pressed. */
void KdcCpuPlanBegin(unsigned difficulty, bool abilities, const CpuState *regs, const uint8_t *ram);
/* A fixed amount of work. The finished plan, or NULL. */
const KdcCpuPlan *KdcCpuPlanStep(void);

/* Between frames of the flight: is the shot over? `moved` starts false. */
bool KdcCpuShotOver(const KdcCpuSeat *seat, const uint8_t *ram, bool *moved);
KdcCpuOutcome KdcCpuReadOutcome(const uint8_t *ram);

#endif
