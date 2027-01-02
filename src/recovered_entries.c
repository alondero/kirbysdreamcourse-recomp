#include "recovered_entries.h"

#include <stdio.h>
#include <stdlib.h>

#include "decomp_aim_controls.h"
#include "decomp_ball_physics.h"
#include "decomp_course_flow.h"
#include "decomp_enemy_effects.h"
#include "decomp_frame_core.h"
#include "decomp_guest.h"
#include "decomp_projection.h"
#include "decomp_script_vm.h"
#include "decomp_sound.h"
#include "decomp_special_floors.h"
#include "decomp_sprite_finish.h"
#include "decomp_sprite_queue.h"
#include "decomp_sprite_submit.h"
#include "decomp_stage4_entries.h"
#include "decomp_task_scheduler.h"
#include "snes/interp_bridge.h"
#ifdef KDC_SCENES
#include "scene_entries.h"
#endif

/* {PC, bytes its routine's return pops, flags, body}, by PC. */
static const struct Entry {
    uint32_t pc;
    uint8_t frame_size;
    unsigned flags;
    InterpRecoveredBody body;
} entries[] = {
    /* Sprite submission: every PC the presentation observes. */
    { 0x8082a8, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHleOamUpload },
    { 0x8082ca, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHleOamUploadStart },
    { 0x808823, 3, 0, KdcSpriteQueueReset },
    { 0x808841, 3, 0, KdcSpriteQueueClearRtl },
    { 0x808a3d, 2, 0, KdcSpriteLayoutExpandDirectLoop },
    { 0x808ae1, 2, 0, KdcSpriteQueueClearNear },
    { 0x808b09, 3, 0, KdcSpriteQueueEnqueue },
    { 0x808c12, 2, 0, KdcSpriteQueueConsumeBuckets },
    { 0x809e9e, 2, 0, KdcHleActorSpriteCull },
    { 0x809eec, 3, 0, KdcHleCourseActorCull },
    { 0x80dfc0, 3, 0, KdcHleTaskCreateInSlot },
    { 0x80e525, 3, 0, KdcHleTaskCreateWorldReturn },
    { 0x80e55e, 3, 0, KdcHleSpriteDrawWorldCull },
    { 0x80e5a6, 3, 0, KdcHleSpriteDrawScreenCull },
    { 0x80e60b, 3, 0, KdcHleSpriteSubmitWorld },
    { 0x80e635, 3, 0, KdcHleSpriteSubmitScreen },
    { 0x80e74a, 3, 0, KdcHleTaskClone },
    { 0x80e776, 3, 0, KdcHleTaskCloneStop },
    { 0x81a5cc, 3, 0, KdcHleProjectPositionReturn },
    { 0x81ae70, 3, 0, KdcHleMarkerTerrain },
    { 0x81aea1, 3, 0, KdcHleMarkerOccluder },
    { 0x81aefc, 3, 0, KdcHleTrailTerrain },
    { 0x81af2d, 3, 0, KdcHleTrailOccluder },
    { 0x81af58, 3, 0, KdcHleTrailExtra },
    { 0x84efc1, 3, 0, KdcHleRewardRise },
    { 0x84f00c, 3, 0, KdcHleRewardSlow },
    { 0x84f01f, 3, 0, KdcHleRewardSettle },
    { 0x84f032, 3, 0, KdcHleRewardHold },
    { 0x84f045, 3, 0, KdcHleRewardEnd },
    { 0x859753, 3, 0, KdcHleEnemyShadow },
    { 0x85977a, 3, 0, KdcHleEnemyShadowSubmit },

    /* Routines the interrupt handler calls, and points that jumps, fall-through
     * and resumed waits enter. */
    { 0x808216, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHleBrightnessFade },
    { 0x808250, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHlePaletteUpload },
    { 0x8082ce, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHleJoypadRead },
    { 0x808347, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHleScrollUpload },
    { 0x808386, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHleVramRequestsUpload },
    { 0x8083d2, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHleHdmaCommit },
    { 0x8083e7, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHleHdmaChannelCommit },
    { 0x80840c, 2, INTERP_RECOVERED_IN_INTERRUPT, KdcHleVblankCallback },
    { 0x80843e, 3, 0, KdcHleContextRestore },
    { 0x808484, 2, 0, KdcHleFrameWaitDone },
    { 0x8084d1, 2, 0, KdcHleBlankWaitDone },
    { 0x80b620, 3, INTERP_RECOVERED_IN_INTERRUPT, KdcHleVolumeFade },
    { 0x80b6b8, 2, 0, KdcHleApuTransferNextBlock },
    { 0x80b6d0, 2, 0, KdcHleApuTransferNextWord },
    { 0x80b6d2, 2, 0, KdcHleApuTransferPollWord },
    { 0x80b702, 2, 0, KdcHleApuTransferPollIdle },
    { 0x80b718, 2, 0, KdcHleApuTransferPollReady },
    { 0x8188f9, 3, 0, KdcHleBallLandingPlain },
    { 0x818905, 3, 0, KdcHleBallLanding },
    { 0x81892b, 3, 0, KdcHleBallLandingContact },
    { 0x81899f, 3, 0, KdcHleBallGravityJump },
    { 0x818a47, 3, 0, KdcHleBallRollPlain },
    { 0x818a56, 3, 0, KdcHleBallRoll },
    { 0x818cb0, 2, 0, KdcHleBallHitStopFrameDone },
    { 0x818d17, 3, 0, KdcHleBallSpinCurve },
    { 0x878096, 3, 0, KdcHleScriptChannel },
    { 0x87809d, 3, 0, KdcHleScriptNextChannel },
    { 0x8780a7, 3, 0, KdcHleScriptCallbacks },
    { 0x8780e9, 3, 0, KdcHleScriptFetch },

    /* Game flow: every point an optional feature can act on. */
    { 0x808f5b, 3, 0, KdcFlowFrameStep },
    { 0x80c168, 3, 0, KdcFlowMapSelected },
    { 0x80c967, 3, 0, KdcHleCourseMusic },
    { 0x80c988, 3, 0, KdcFlowHoleMusic },
    { 0x80d4dd, 3, 0, KdcHleBackdropRamp },
    { 0x80d4fd, 3, 0, KdcFlowSceneryRamp },
    { 0x80d6e2, 3, 0, KdcHleSceneryLoadA },
    { 0x80d6e8, 3, 0, KdcFlowSceneryTilesA },
    { 0x80d703, 3, 0, KdcFlowSceneryMapA },
    { 0x80d712, 3, 0, KdcHleSceneryLoadB },
    { 0x80d718, 3, 0, KdcFlowSceneryTilesB },
    { 0x80d733, 3, 0, KdcFlowSceneryMapB },
    { 0x80d839, 3, 0, KdcHleCoursePaletteMain },
    { 0x80d843, 3, 0, KdcFlowPaletteMainSelect },
    { 0x80d851, 3, 0, KdcHleCoursePaletteAlt },
    { 0x80d85b, 3, 0, KdcFlowPaletteAltSelect },
    { 0x80f0ff, 3, 0, KdcFlowBootReady },
    { 0x80f120, 3, 0, KdcFlowEnterTitle },
    { 0x80f141, 3, 0, KdcFlowRunTitle },
    { 0x80f15d, 3, 0, KdcFlowEnterDemo },
    { 0x80f1df, 3, 0, KdcFlowNewGameReady },
    { 0x80f256, 3, 0, KdcFlowLoadHole },
    { 0x80f266, 3, 0, KdcFlowHoleLoaded },
    { 0x80f48c, 3, 0, KdcFlowHoleFinished },
    { 0x81a619, 3, 0, KdcFlowTurnBegin },
    { 0x81a680, 3, 0, KdcFlowAimFrame },
    { 0x81aa0e, 3, 0, KdcFlowPredictionLength },
    { 0x81bfa9, 3, 0, KdcFlowSpinFrame },
    { 0x81bfb5, 3, 0, KdcFlowSpinButtons },
    { 0x81c005, 3, 0, KdcFlowPowerFrame },
    { 0x81c04c, 3, 0, KdcFlowShotCommitted },
    { 0x82b14b, 3, 0, KdcFlowLoadMapGraphics },
    { 0x82b1ca, 3, 0, KdcFlowLoadMapCollision },
    { 0x83b647, 3, 0, KdcFlowTitleFrame },
    { 0x83b64b, 3, 0, KdcFlowTitlePoll },
    { 0x83b651, 3, 0, KdcFlowTitleInput },
    { 0x83b675, 3, 0, KdcFlowTitleAccepted },
    { 0x83b74e, 3, 0, KdcFlowRootMenuResult },
    { 0x83b836, 3, 0, KdcFlowTwoPlayerMenuResult },
    { 0x83b83e, 3, 0, KdcFlowTwoPlayerChosen },
    { 0x83bbd8, 2, 0, KdcFlowMenuLaidOut },
    { 0x83cf26, 3, 0, KdcFlowScorecardColumn },
    { 0x83d495, 3, 0, KdcFlowScorecardWait },
    { 0x83d4f6, 3, 0, KdcHleScoreStore },
    { 0x83d50a, 3, 0, KdcFlowScoreStored },
    { 0x83d518, 3, 0, KdcFlowCourseSelect },
    { 0x83dd22, 2, 0, KdcFlowHandicapGrid },
    { 0x83dfc0, 3, 0, KdcFlowHandicapApply },
    { 0x8482b2, 3, 0, KdcFlowPaletteScripts },
    { 0x84cd38, 3, 0, KdcFlowWeatherSelect },
    { 0x86fc95, 3, 0, KdcFlowCourseIntro },
};
enum { ENTRY_COUNT = sizeof(entries) / sizeof(entries[0]) };

/* Only with GuestStage4(). These are places inside routines that have their own rows
 * elsewhere, so they are not written as rows and the tools do not count them. No option
 * acts at one, so KdcRecoveredEntryActive does not know them. */
#define INSIDE(pc, frame_size, body) { pc, frame_size, 0, body }
static const struct Entry stage4_entries[] = {
    INSIDE(0x808471, 2, KdcHleFramePoll),
    INSIDE(0x808474, 2, KdcHleFramePoll),
    INSIDE(0x8084cc, 2, KdcHleBlankPoll),
    INSIDE(0x8084cf, 2, KdcHleBlankPoll),
    INSIDE(0x80e19f, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e1d0, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e201, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e232, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e263, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e291, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e2ab, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e2d9, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e2f3, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e321, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e33b, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e369, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e383, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e3b1, 3, KdcHleTaskFrameReturn),
    INSIDE(0x80e3cb, 3, KdcHleTaskFrameReturn),
};
#undef INSIDE
enum { STAGE4_ENTRY_COUNT = sizeof(stage4_entries) / sizeof(stage4_entries[0]) };
static bool installed;

static void Register(uint32_t pc, uint8_t frame_size, unsigned flags, InterpRecoveredBody body)
{
    if (interp_bridge_add_recovered_entry(pc, frame_size, flags, body)) return;
    fprintf(stderr, "Unable to register recovered entry $%06X\n", (unsigned)pc);
    abort();
}

void KdcRecoveredEntriesInstall(void)
{
    KdcRecoveredEntriesClear();
    if (!interp_bridge_recovered_code_enabled()) return;
    for (unsigned i = 0; i < ENTRY_COUNT; ++i)
        Register(entries[i].pc, entries[i].frame_size, entries[i].flags, entries[i].body);
    for (unsigned i = 0; GuestStage4() && i < STAGE4_ENTRY_COUNT; ++i)
        Register(stage4_entries[i].pc, stage4_entries[i].frame_size, stage4_entries[i].flags,
                 stage4_entries[i].body);
    for (unsigned i = 0; i < kdc_special_floor_entry_count; ++i) {
        const KdcFloorEntry *floor = &kdc_special_floor_entries[i];
        Register(floor->pc, floor->frame_size, 0, floor->body);
    }
    for (unsigned i = 0; i < kdc_aim_control_entry_count; ++i) {
        const KdcAimEntry *aim = &kdc_aim_control_entries[i];
        Register(aim->pc, aim->frame_size, 0, aim->body);
    }
#ifdef KDC_SCENES
    KdcSceneEntriesInstall(Register);
#endif
    installed = true;
}

void KdcRecoveredEntriesClear(void)
{
    interp_bridge_clear_recovered_entries();
    installed = false;
}

bool KdcRecoveredEntryActive(uint32_t pc)
{
    for (unsigned i = 0; installed && i < ENTRY_COUNT; ++i)
        if (((entries[i].pc ^ pc) & 0x7fffffu) == 0) return true;
    for (unsigned i = 0; installed && i < kdc_special_floor_entry_count; ++i)
        if (((kdc_special_floor_entries[i].pc ^ pc) & 0x7fffffu) == 0) return true;
    for (unsigned i = 0; installed && i < kdc_aim_control_entry_count; ++i)
        if (((kdc_aim_control_entries[i].pc ^ pc) & 0x7fffffu) == 0) return true;
#ifdef KDC_SCENES
    if (installed && KdcSceneEntryActive(pc)) return true;
#endif
    return false;
}
