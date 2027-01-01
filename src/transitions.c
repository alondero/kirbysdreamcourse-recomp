#include "transitions.h"
#include "launcher_settings.h"
#include "netplay.h"
#include "practice.h"
#include "replay.h"
#include "dev_start.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include <stdio.h>
#include <stdlib.h>

static bool session;
static bool guarded_timing;
static bool finished;               /* a hole is over and its score card is still to come */
static unsigned remaining;

static unsigned Word(const uint8_t *ram, unsigned address)
{
    return ram[address] | (unsigned)ram[address + 1] << 8;
}

void KdcTransitionsReset(void)
{
    session = finished = false;
    remaining = 0;
}

/* A game against anyone, or alone, on any course; not practice or a developer start. */
static bool OrdinarySession(void)
{
    const KdcPracticeView *view = KdcPracticeCurrentView();
    return (!view->active || view->cpu || view->custom_match) && !view->screen && !KdcDevEnabled();
}

static void Observe(CpuState *cpu, uint32_t pc)
{
    if (KdcReplayIsPlaying()) return;  /* at the viewer's speed, and the session goes on after it */
    switch (pc & 0x7fffff) {
    case KDC_SITE(KdcFlowEnterTitle): /* Return to title. */
        KdcTransitionsReset();
        break;
    case KDC_SITE(KdcFlowNewGameReady): /* Ordinary new-game initialization has completed. */
        session = OrdinarySession();
        finished = false;
        remaining = 0;
        break;
    case KDC_SITE(KdcFlowCourseSelect): /* After the last hole: the map is played, not shown. */
    case KDC_SITE(KdcFlowLoadHole): /* Stop before the next hole's loader. */
        finished = false;
        remaining = 0;
        break;
    case KDC_SITE(KdcFlowHoleFinished):
        /* What follows is the player's moment: the cheer, a hole in one, the ride on the star. Only
         * the score card after it goes faster, and never the ceremony after the last hole. */
        finished = Word(cpu->ram, HOLE) < 7;
        remaining = 0;
        break;
    case KDC_SITE(KdcFlowScorecardColumn): /* The score card is up and counts. */
        if (finished && guarded_timing && session && OrdinarySession() && KdcFasterTransitionsEnabled() &&
            !KdcNetplayGated())
            remaining = 1800; /* Fail closed after 30 guest seconds, even at a prompt. */
        finished = false;
        break;
    }
}

void KdcTransitionsInitialize(void)
{
    /* Legacy APU scheduling can depend on host audio consumption/wall time.
     * Qualify only the guest-clock profile used by releases and play_experimental. */
    static const char *const timing[] = {
        "SNESRECOMP_APU_BEAM_ELAPSED", "SNESRECOMP_APU_HANDOFF",
        "SNESRECOMP_APU_ABSOLUTE_PREANCHOR"
    };
    guarded_timing = true;
    for (unsigned i = 0; i < sizeof(timing) / sizeof(timing[0]); ++i) {
        const char *value = getenv(timing[i]);
        if (!value || !*value || *value == '0') guarded_timing = false;
    }
    static const uint32_t sites[] = {AT(KdcFlowEnterTitle), AT(KdcFlowNewGameReady),
                                     AT(KdcFlowLoadHole), AT(KdcFlowHoleFinished),
                                     AT(KdcFlowScorecardColumn),
                                     AT(KdcFlowCourseSelect)};
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i) {
        if (!KdcFlowOn(sites[i], Observe)) {
            fputs("Unable to register transition pacing\n", stderr);
            abort();
        }
    }
}

/* A replay in between has its own speed, and takes nothing from the time that is left. */
void KdcTransitionsFrame(void)
{
    if (KdcReplayIsPlaying()) return;
    if (!KdcFasterTransitionsEnabled() || !OrdinarySession()) remaining = 0;
    if (remaining) --remaining;
}

int KdcTransitionsSpeed(void)
{
    return remaining && !KdcReplayIsPlaying() && KdcFasterTransitionsEnabled() && OrdinarySession() ? KDC_TRANSITION_SPEED : 1;
}
