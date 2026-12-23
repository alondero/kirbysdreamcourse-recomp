#ifndef KDC_DECOMP_COURSE_FLOW_H
#define KDC_DECOMP_COURSE_FLOW_H

#include "cpu_state.h"

RecompReturn KdcFlowBootReady(CpuState *cpu);
RecompReturn KdcFlowEnterTitle(CpuState *cpu);
RecompReturn KdcFlowRunTitle(CpuState *cpu);
RecompReturn KdcFlowEnterDemo(CpuState *cpu);
RecompReturn KdcFlowNewGameReady(CpuState *cpu);
RecompReturn KdcFlowLoadHole(CpuState *cpu);
RecompReturn KdcFlowHoleLoaded(CpuState *cpu);
RecompReturn KdcFlowHoleFinished(CpuState *cpu);
RecompReturn KdcFlowFrameStep(CpuState *cpu);
RecompReturn KdcFlowMapSelected(CpuState *cpu);
RecompReturn KdcFlowHoleMusic(CpuState *cpu);
RecompReturn KdcFlowSceneryRamp(CpuState *cpu);
RecompReturn KdcFlowSceneryTilesA(CpuState *cpu);
RecompReturn KdcFlowSceneryTilesB(CpuState *cpu);
RecompReturn KdcFlowSceneryMapA(CpuState *cpu);
RecompReturn KdcFlowSceneryMapB(CpuState *cpu);
RecompReturn KdcFlowPaletteMainSelect(CpuState *cpu);
RecompReturn KdcFlowPaletteAltSelect(CpuState *cpu);
RecompReturn KdcFlowTurnBegin(CpuState *cpu);
RecompReturn KdcFlowAimFrame(CpuState *cpu);
RecompReturn KdcFlowPredictionLength(CpuState *cpu);
RecompReturn KdcFlowSpinFrame(CpuState *cpu);
RecompReturn KdcFlowSpinButtons(CpuState *cpu);
RecompReturn KdcFlowPowerFrame(CpuState *cpu);
RecompReturn KdcFlowShotCommitted(CpuState *cpu);
RecompReturn KdcFlowLoadMapGraphics(CpuState *cpu);
RecompReturn KdcFlowLoadMapCollision(CpuState *cpu);
RecompReturn KdcFlowTitleInput(CpuState *cpu);
RecompReturn KdcFlowTitlePoll(CpuState *cpu);
RecompReturn KdcFlowTitleFrame(CpuState *cpu);
RecompReturn KdcFlowTitleAccepted(CpuState *cpu);
RecompReturn KdcFlowRootMenuResult(CpuState *cpu);
RecompReturn KdcFlowTwoPlayerChosen(CpuState *cpu);
RecompReturn KdcFlowTwoPlayerMenuResult(CpuState *cpu);
RecompReturn KdcFlowMenuLaidOut(CpuState *cpu);
RecompReturn KdcFlowCourseSelect(CpuState *cpu);
RecompReturn KdcFlowHandicapGrid(CpuState *cpu);
RecompReturn KdcHleGridRowSettings(CpuState *cpu);
RecompReturn KdcHleGridRowMark(CpuState *cpu);
RecompReturn KdcHleGridSetting(CpuState *cpu);
RecompReturn KdcHleGridMark(CpuState *cpu);
RecompReturn KdcHleGridPaint(CpuState *cpu);
RecompReturn KdcFlowHandicapApply(CpuState *cpu);
RecompReturn KdcFlowScorecardColumn(CpuState *cpu);
RecompReturn KdcFlowScorecardWait(CpuState *cpu);
RecompReturn KdcFlowScoreStored(CpuState *cpu);
RecompReturn KdcFlowPaletteScripts(CpuState *cpu);
RecompReturn KdcFlowWeatherSelect(CpuState *cpu);
RecompReturn KdcFlowCourseIntro(CpuState *cpu);
RecompReturn KdcHleCourseMusic(CpuState *cpu);
RecompReturn KdcHleBackdropRamp(CpuState *cpu);
RecompReturn KdcHleSceneryLoadA(CpuState *cpu);
RecompReturn KdcHleSceneryLoadB(CpuState *cpu);
RecompReturn KdcHleCoursePaletteMain(CpuState *cpu);
RecompReturn KdcHleCoursePaletteAlt(CpuState *cpu);
RecompReturn KdcHleScoreStore(CpuState *cpu);

#endif
