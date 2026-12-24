/* Routines of the maintained scene units that other files call directly: lifted code, or
 * another of these units. Every routine is also in its unit's KdcRoutine table. */
#ifndef DECOMP_COURSE_SCENES_H
#define DECOMP_COURSE_SCENES_H

#include "cpu_state.h"

RecompReturn PausedTaskPush(CpuState *cpu);                   /* $82:AC94 */
RecompReturn ComputeMapNumber(CpuState *cpu);                 /* $82:B0A4 */
RecompReturn TurnBallShow(CpuState *cpu);                     /* $82:B103 */
RecompReturn ObjectsBuild(CpuState *cpu);                     /* $82:B2EB */
RecompReturn IntroFoesBuild(CpuState *cpu);                   /* $82:B497 */
RecompReturn SpinnersBuild(CpuState *cpu);                    /* $82:BBAE */
RecompReturn RollingPose(CpuState *cpu);                      /* $82:C808 */
RecompReturn CheckAbilityActivation(CpuState *cpu);           /* $82:C875 */
RecompReturn AirbornePlain(CpuState *cpu);                    /* $82:CDFF */
RecompReturn IceMelts(CpuState *cpu);                         /* $82:D9C2 */
RecompReturn FindFloorKind(CpuState *cpu);                    /* $82:EEED */
RecompReturn ReturnPointsSave(CpuState *cpu);                 /* $82:F399 */
RecompReturn ReturnPointsLoad(CpuState *cpu);                 /* $82:F43D */
RecompReturn LessonProgressClear(CpuState *cpu);              /* $82:F8E4 */

/* decomp_actor_engine.c */
RecompReturn ActorsReset(CpuState *cpu);                      /* $80:933C */
RecompReturn ActorCreate(CpuState *cpu);                      /* $80:93DD */

/* decomp_award_ceremony.c */
RecompReturn AwardPoseSet(CpuState *cpu);                     /* $85:CD38 */
RecompReturn AwardPoseLand(CpuState *cpu);                    /* $85:CDD1 */
RecompReturn AwardPoseRollFacing(CpuState *cpu);              /* $85:CDD4 */
RecompReturn AwardPoseWalk(CpuState *cpu);                    /* $85:CDDC */
RecompReturn AwardPoseReady(CpuState *cpu);                   /* $85:CDE4 */
RecompReturn AwardPoseStand(CpuState *cpu);                   /* $85:CDEC */
RecompReturn AwardPoseGesture(CpuState *cpu);                 /* $85:CDEF */
RecompReturn AwardPoseCrouch(CpuState *cpu);                  /* $85:CDF7 */
RecompReturn AwardPoseArmsUp(CpuState *cpu);                  /* $85:CDFF */
RecompReturn AwardPoseKick(CpuState *cpu);                    /* $85:CE07 */
RecompReturn AwardPoseDizzy(CpuState *cpu);                   /* $85:CE0F */

/* decomp_award_code_check.c */
RecompReturn AwardCodeCheck(CpuState *cpu);                   /* $87:8000 */

/* decomp_background_work.c */
RecompReturn PacedUploadStart(CpuState *cpu);                 /* $80:A032 */
RecompReturn PacedDecodeStart(CpuState *cpu);                 /* $80:A144 */
RecompReturn PacedDecodeStartAt(CpuState *cpu);               /* $80:A14E */
RecompReturn Divide(CpuState *cpu);                           /* $80:A481 */
RecompReturn SoundDriverBoot(CpuState *cpu);                  /* $80:AA28 */

/* decomp_ball_picture.c */
RecompReturn BallPictureUpdate(CpuState *cpu);                /* $81:A121 */
RecompReturn BallShadowUpdate(CpuState *cpu);                 /* $81:A23E */
RecompReturn BallEdgeStar(CpuState *cpu);                     /* $81:A406 */
RecompReturn BallPictureKeepOld(CpuState *cpu);               /* $81:A449 */
RecompReturn BallStopTest(CpuState *cpu);                     /* $81:A5CD */
RecompReturn WaitingBallFaceOther(CpuState *cpu);             /* $81:BBC5 */

/* decomp_ball_return.c */
RecompReturn BallReturnOrderSet(CpuState *cpu);               /* $83:963E */

/* decomp_ball_script_calls.c */
RecompReturn BallDirectionShow(CpuState *cpu);                /* $87:AB28 */

/* decomp_battle_boss.c */
RecompReturn BattleBossPartQueue(CpuState *cpu);              /* $87:EA11 */
RecompReturn BattleDededePoseLoad(CpuState *cpu);             /* $87:EB86 */

/* decomp_camera_follow.c */
RecompReturn CameraFollowBall(CpuState *cpu);                 /* $80:B943 */

/* decomp_course_foes.c */
RecompReturn FoeImageUpload(CpuState *cpu);                   /* $85:97BA */

/* decomp_course_map.c */
RecompReturn SkyScrollTableStart(CpuState *cpu);              /* $83:A6B6 */
RecompReturn CourseMapSkyCommit(CpuState *cpu);               /* $83:A6CF */

/* decomp_demo_playback.c */
RecompReturn DemoPause(CpuState *cpu);                        /* $83:DAA6 */
RecompReturn DemoStartNext(CpuState *cpu);                    /* $83:DB10 */
RecompReturn DemoStartLesson(CpuState *cpu);                  /* $83:DB2D */

/* decomp_fall_return.c */
RecompReturn ReturnAtCupCheck(CpuState *cpu);                 /* $85:F169 */

/* decomp_file_pictures.c */
RecompReturn MemberPicturesUpload(CpuState *cpu);             /* $81:CF37 */
RecompReturn MemberPictureExpand(CpuState *cpu);              /* $81:CF68 */
RecompReturn MemberPicturePointers(CpuState *cpu);            /* $81:CF7A */
RecompReturn PictureToFourColors(CpuState *cpu);              /* $81:D538 */
RecompReturn PictureExpand(CpuState *cpu);                    /* $81:D55A */
RecompReturn PictureSave(CpuState *cpu);                      /* $81:D7AE */
RecompReturn PictureReduce(CpuState *cpu);                    /* $81:D7C2 */
RecompReturn EditedPictureEnlarge(CpuState *cpu);             /* $81:D7EA */
RecompReturn PictureEnlarge(CpuState *cpu);                   /* $81:D7F4 */
RecompReturn EditorBlankPicture(CpuState *cpu);               /* $81:DC82 */
RecompReturn PictureMove(CpuState *cpu);                      /* $81:DD37 */
RecompReturn PictureDrawPixel(CpuState *cpu);                 /* $81:DF46 */

/* decomp_file_screen.c */
RecompReturn FileMenuColors(CpuState *cpu);                   /* $81:FB3A */

/* decomp_file_window.c */
RecompReturn FileSoundChoose(CpuState *cpu);                  /* $81:C854 */
RecompReturn FileSoundAccept(CpuState *cpu);                  /* $81:C859 */
RecompReturn FileSoundBack(CpuState *cpu);                    /* $81:C85E */
RecompReturn FileSoundCursor(CpuState *cpu);                  /* $81:C863 */
RecompReturn FileSoundRefuse(CpuState *cpu);                  /* $81:C868 */
RecompReturn EditorSoundOpen(CpuState *cpu);                  /* $81:C86D */
RecompReturn EditorSoundClear(CpuState *cpu);                 /* $81:C872 */
RecompReturn EditorSoundStamp(CpuState *cpu);                 /* $81:C877 */
RecompReturn EditorSoundDraw(CpuState *cpu);                  /* $81:C87C */
RecompReturn EditorSoundErase(CpuState *cpu);                 /* $81:C881 */
RecompReturn EditorSoundMove(CpuState *cpu);                  /* $81:C886 */
RecompReturn RecordSoundPage(CpuState *cpu);                  /* $81:C88B */
RecompReturn FileScreenLayers(CpuState *cpu);                 /* $81:EDE6 */
RecompReturn EditorScreenLayers(CpuState *cpu);               /* $81:EE0F */
RecompReturn WindowPlacePointer(CpuState *cpu);               /* $81:EFE0 */
RecompReturn WindowTextLight(CpuState *cpu);                  /* $81:EFF9 */
RecompReturn WindowTextPlain(CpuState *cpu);                  /* $81:F03D */
RecompReturn WindowNumberBlanks(CpuState *cpu);               /* $81:F081 */
RecompReturn WindowNumberZeros(CpuState *cpu);                /* $81:F08B */
RecompReturn WindowPictureDraw(CpuState *cpu);                /* $81:F0D0 */
RecompReturn WindowCourseTitle(CpuState *cpu);                /* $81:F171 */
RecompReturn FileListDraw(CpuState *cpu);                     /* $81:F213 */
RecompReturn FileLineDraw(CpuState *cpu);                     /* $81:F263 */
RecompReturn FileMedalsRemoveAll(CpuState *cpu);              /* $81:F2A8 */
RecompReturn FileMedalsRemoveUpper(CpuState *cpu);            /* $81:F2B4 */
RecompReturn FileMedalsRemove(CpuState *cpu);                 /* $81:F2C3 */

/* decomp_final_battle.c */
RecompReturn BattleBallHitsBoss(CpuState *cpu);               /* $87:EEEE */
RecompReturn BattleInsideBoss(CpuState *cpu);                 /* $87:EF98 */

/* decomp_game_flow.c */
RecompReturn BuiltInPictureLoad(CpuState *cpu);               /* $80:F6FE */
RecompReturn TurnBallLoad(CpuState *cpu);                     /* $80:F73B */
RecompReturn NoEnergyMarksUpdate(CpuState *cpu);              /* $80:F8F9 */

/* decomp_gordos.c */
RecompReturn GordoSetup(CpuState *cpu);                       /* $84:DD34 */

/* decomp_graphics_sets.c */
RecompReturn ColorMathForCourse(CpuState *cpu);               /* $80:CA3D */
RecompReturn WindowsForTitle(CpuState *cpu);                  /* $80:CA5A */
RecompReturn WindowsForCourse(CpuState *cpu);                 /* $80:CA70 */
RecompReturn DisplayLayoutLoad(CpuState *cpu);                /* $80:CABC */

/* decomp_hole_setup.c */
RecompReturn SceneReset(CpuState *cpu);                       /* $80:C025 */
RecompReturn GameStateReset(CpuState *cpu);                   /* $80:C036 */
RecompReturn PlayersRestock(CpuState *cpu);                   /* $80:C0A1 */
RecompReturn CourseStateReset(CpuState *cpu);                 /* $80:C0C5 */
RecompReturn HoleOrderChoose(CpuState *cpu);                  /* $80:C12C */
RecompReturn TurnSetFirst(CpuState *cpu);                     /* $80:C14A */
RecompReturn FrameFlagsClear(CpuState *cpu);                  /* $80:C2D0 */
RecompReturn LastHoleCheck(CpuState *cpu);                    /* $80:C2F5 */
RecompReturn HoleBallsPlace(CpuState *cpu);                   /* $80:C342 */
RecompReturn SceneryTaskStart(CpuState *cpu);                 /* $80:C4EC */
RecompReturn SceneryTaskStop(CpuState *cpu);                  /* $80:C4F7 */
RecompReturn TurnCountAndPrepare(CpuState *cpu);              /* $80:C4FF */
RecompReturn TurnPrepare(CpuState *cpu);                      /* $80:C50E */
RecompReturn ShotBallPrepare(CpuState *cpu);                  /* $80:C611 */
RecompReturn WaitingPlayerReset(CpuState *cpu);               /* $80:C71E */
RecompReturn BallPictureShow(CpuState *cpu);                  /* $80:C8C0 */

/* decomp_intro_solo_b.c */
RecompReturn IntroAbilityStartFar(CpuState *cpu);             /* $86:B3E0 */
RecompReturn IntroAbilityStart(CpuState *cpu);                /* $86:B3E4 */

/* decomp_kirby_pictures.c */
RecompReturn KirbyPictureShow(CpuState *cpu);                 /* $87:DA00 */
RecompReturn KirbyPictureBuild(CpuState *cpu);                /* $87:DA0C */

/* decomp_match_course_select.c */
RecompReturn MatchCourseColors(CpuState *cpu);                /* $83:D7E1 */

/* decomp_mode_menu.c */
RecompReturn MenuTextDraw(CpuState *cpu);                     /* $83:BAD7 */

/* decomp_save_files.c */
RecompReturn SaveFilesCheck(CpuState *cpu);                   /* $81:C310 */
RecompReturn SaveFilesCount(CpuState *cpu);                   /* $81:C369 */
RecompReturn SaveChecksumsTest(CpuState *cpu);                /* $81:C494 */
RecompReturn SaveChecksum(CpuState *cpu);                     /* $81:C4B7 */
RecompReturn SaveCountPlay(CpuState *cpu);                    /* $81:C52D */
RecompReturn SaveFileErase(CpuState *cpu);                    /* $81:C562 */
RecompReturn SaveCourseFinished(CpuState *cpu);               /* $81:C65B */
RecompReturn RebuildUnlocks(CpuState *cpu);                   /* $81:C7AF */
RecompReturn UnlocksOfFileInUse(CpuState *cpu);               /* $81:C7E5 */
RecompReturn RecordsSortSet(CpuState *cpu);                   /* $81:C8A8 */
RecompReturn RecordOrderCompact(CpuState *cpu);               /* $81:F4DB */
RecompReturn SaveCourseLoad(CpuState *cpu);                   /* $81:FB84 */
RecompReturn SavedMedalsLoad(CpuState *cpu);                  /* $81:FBD5 */

/* decomp_score_card.c */
RecompReturn ScoreCardHolesDraw(CpuState *cpu);               /* $83:CFB6 */

/* decomp_screen_services.c */
RecompReturn Layer3Setup(CpuState *cpu);                      /* $80:85EC */
RecompReturn SpritesClear(CpuState *cpu);                     /* $80:8860 */
RecompReturn WarmBootMarkWrite(CpuState *cpu);                /* $80:8EAC */
RecompReturn ScreenBlank(CpuState *cpu);                      /* $80:902C */
RecompReturn DisplayLayoutApply(CpuState *cpu);               /* $80:903A */
RecompReturn CopyCoursePalette(CpuState *cpu);                /* $80:90E7 */

/* decomp_status_bar.c */
RecompReturn PortraitUfoCountdown(CpuState *cpu);             /* $84:A4E6 */

/* decomp_status_numbers.c */
RecompReturn NumberToDigits(CpuState *cpu);                   /* $83:AA57 */
RecompReturn NumberBlankZeros(CpuState *cpu);                 /* $83:AA9A */
RecompReturn EnergyChange(CpuState *cpu);                     /* $83:ABDD */
RecompReturn EnergyGain(CpuState *cpu);                       /* $83:ABEC */
RecompReturn BuildTwoPlayerStarColumns(CpuState *cpu);        /* $83:AD71 */
RecompReturn StatusBarEnergy(CpuState *cpu);                  /* $83:AE88 */
RecompReturn UploadTwoPlayerStarColumns(CpuState *cpu);       /* $83:AE8C */
RecompReturn StatusBarShowForEvent(CpuState *cpu);            /* $83:AF44 */

/* decomp_task_helpers.c */
RecompReturn TasksReset(CpuState *cpu);                       /* $80:DF81 */
RecompReturn TaskSuspend(CpuState *cpu);                      /* $80:E458 */
RecompReturn TaskMotionClear(CpuState *cpu);                  /* $80:E710 */
RecompReturn TaskMotionStep(CpuState *cpu);                   /* $80:E97C */

/* Older units that these routines continue in. */
RecompReturn KdcHleOamFinish(CpuState *cpu);                  /* $80:8866 */
RecompReturn KdcSpriteQueueEnqueueStaged(CpuState *cpu);      /* $80:8B02 */
RecompReturn KdcSpriteQueueEnqueue(CpuState *cpu);            /* $80:8B09 */
RecompReturn KdcHleHdmaStageWindow1(CpuState *cpu);           /* $80:9091 */
RecompReturn KdcHleHdmaDisableChannel4(CpuState *cpu);        /* $80:90C1 */
RecompReturn KdcHlePaletteCopy(CpuState *cpu);                /* $80:90C8 */
RecompReturn KdcHlePacedStreamDecode(CpuState *cpu);          /* $80:A206 */
RecompReturn KdcHleMultiplyBytes(CpuState *cpu);              /* $80:A3E2 */
RecompReturn KdcHleSoundEffectPlay(CpuState *cpu);            /* $80:B542 */
RecompReturn KdcHleTaskFree(CpuState *cpu);                   /* $80:E060 */
RecompReturn KdcHleSpriteDrawWorld(CpuState *cpu);            /* $80:E55A */
RecompReturn KdcHleSpriteDrawScreen(CpuState *cpu);           /* $80:E5A2 */
RecompReturn KdcHleSpriteDrawScreenCull(CpuState *cpu);       /* $80:E5A6 */
RecompReturn KdcHleSpriteSubmitWorld(CpuState *cpu);          /* $80:E60B */
RecompReturn KdcHleSpriteSubmitScreen(CpuState *cpu);         /* $80:E635 */
RecompReturn KdcHleBallHeadingUpdate(CpuState *cpu);          /* $81:8E60 */
RecompReturn KdcHleAimShotSpeed(CpuState *cpu);               /* $81:C2E9 */
RecompReturn KdcHleObstaclePositionRestore(CpuState *cpu);    /* $82:ECD7 */
RecompReturn KdcHleObstacleVelocityRotate(CpuState *cpu);     /* $82:ED3B */
RecompReturn KdcHleAimStatusShow(CpuState *cpu);              /* $83:AEEB */
RecompReturn KdcHleAimStatusHide(CpuState *cpu);              /* $83:AF82 */
RecompReturn KdcHleGridPaint(CpuState *cpu);                  /* $83:DF35 */
RecompReturn KdcHleEnemyShadow(CpuState *cpu);                /* $85:9753 */

#endif
