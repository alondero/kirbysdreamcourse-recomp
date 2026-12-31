/* When the character screen opens in the running game: docs/players.md. */
#include "character_select.h"

#include "casual_rules.h"
#include "cpu_opponent.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include "netplay.h"
#include "window_host.h"

#include <stdio.h>
#include <stdlib.h>

/* The title was shown since the last choice, so a mode is chosen anew. */
static bool due;

static bool SecondPad(void) { return KdcWindowSeatPresent(1); }

static void Observe(CpuState *cpu, uint32_t pc)
{
    if ((pc & 0x7fffff) != KDC_SITE(KdcFlowCourseSelect)) {
        due = true;
        return;
    }
    if (!due) return;
    due = false;
    /* A replay brings its characters along, and online both sides agreed before. */
    if (!KdcRulesCharactersOpen()) return;
    const bool versus = (cpu->ram[TWO_PLAYER] | cpu->ram[TWO_PLAYER + 1]) != 0;
    const unsigned level = versus ? KdcCpuDifficulty() : 0;
    static const char *const levels[] = {NULL, "easy", "medium", "hard"};
    const KdcCast cast = {
        .mode = level ? KDC_CAST_CPU : versus ? KDC_CAST_VERSUS : KDC_CAST_SOLO,
        .cpu = levels[level & 3],
        .second_pad = SecondPad,
        .chosen = KdcRulesTakeCharacters,
    };
    KdcCharacterSelectOpen(&cast);
}

void KdcCharacterSelectInitialize(void)
{
    static const uint32_t sites[] = {AT(KdcFlowBootReady), AT(KdcFlowEnterTitle), AT(KdcFlowCourseSelect)};
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!KdcFlowOn(sites[i], Observe)) {
            fputs("Unable to register the character screen\n", stderr);
            abort();
        }
}
