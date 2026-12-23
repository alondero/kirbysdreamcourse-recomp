# Engine services

The five units in this page are the routines most of the game stands on: tasks,
uploads, the end of the sprite path, the scrolling course picture and the
per-player record. The target is the headerless USA ROM, SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.

## Why these five

The ranking used two measurements:

- **Execution share.** 188,211,134 interpreted instructions were counted over
  `hole-shot`, `menu-to-hole`, `solo-finale` and four 4,000-frame runs (Course 4
  Hole 5, Course 8 Hole 3, Extra 3 Hole 7, and a two-player Course 2 Hole 3).
- **Static callers** in `recomp/symbols.toml`, which show how much other code
  becomes readable once the routine is.

| Unit | Why it ranks |
| --- | --- |
| Task scheduler | About 13% of instructions, the largest share without an owner; 110 callers create tasks and 90 yield |
| Upload queue | 572 callers of `$80:8696` and 260 of `$80:90C8`, the most of any routine here |
| Sprite finish | About 5%; closes the path from ball and course objects to OAM |
| Camera and tilemap | About 2%; everything that decides which part of the course is on screen |
| Player state | Small share, but it names 66 fields per player that practice, replay and CPU features read by address |

Larger shares were left out at the time: the frame wait at `$80:8463` (10.9%) is
idle time, and `$80:B6B4` (5.7%) is the APU upload handshake. Both now have owners in
[game core](game-core.md).

## Task scheduler

`src/decomp_task_scheduler.c`

| Entry | Bytes | Static callers | Replacement |
| --- | ---: | ---: | --- |
| `$80:DFBA` Task creation | 89 | 110 | `KdcHleTaskCreate` |
| `$80:E060` Task removal | 46 | 12 | `KdcHleTaskFree` |
| `$80:E0C0` Task frame pass | 64 | 2 | `KdcHleTaskRunFrame` |
| `$80:E46B` Suspend every task | 28 | 1 | `KdcHleTaskSuspendAll` |
| `$80:E487` Resume one task | 19 | 1 | `KdcHleTaskResumeOne` |
| `$80:E49A` Resume every task | 28 | 1 | `KdcHleTaskResumeAll` |
| `$80:E4B6` World sprite task, Y from course bottom | 60 | 15 | `KdcHleTaskCreateWorldFlipped` |
| `$80:E4F2` World sprite task | 52 | 50 | `KdcHleTaskCreateWorld` |
| `$80:E526` Screen sprite task | 52 | 22 | `KdcHleTaskCreateScreen` |
| `$80:E654` Find task by type | 19 | 1 | `KdcHleTaskFind` |
| `$80:E667` Remove tasks by type | 24 | 1 | `KdcHleTaskFreeType` |

Up to 64 tasks live in parallel word arrays, indexed by an even slot offset held
in Y. Each has one of five priorities. A frame pass gathers live slots into one
list per priority, resumes tasks whose delay expired, runs each task's update and
draw callbacks, and repeats for tasks created meanwhile. Suspension replaces the
priority with a negative placeholder, so a suspended task keeps its slot.

Tasks run on the caller's guest stack. The dispatcher `$80:E434` and the yield
primitive `$80:E437` stay interpreted, because a yield discards the task's own
return frame. Any C routine that owned such a frame would never be returned to.

## Upload queue

`src/decomp_upload_queue.c`

| Entry | Bytes | Static callers | Replacement |
| --- | ---: | ---: | --- |
| `$80:8696` Queue upload request list | 80 | 572 | `KdcHleUploadListQueue` |
| `$80:86E6` Queue one upload request | 130 | 13 | `KdcHleUploadQueue` |
| `$80:8768` Upload buffer reservation (RTL) | 4 | 2 | `KdcHleUploadBufferReserveLong` |
| `$80:876C` Upload buffer reservation | 45 | 1 | `KdcHleUploadBufferReserve` |
| `$80:8799` HDMA channel staging (RTL) | 4 | 7 | `KdcHleHdmaChannelStageLong` |
| `$80:879D` HDMA channel staging | 56 | 1 | `KdcHleHdmaChannelStage` |
| `$80:9091` Stage window 1 HDMA | 24 | 4 | `KdcHleHdmaStageWindow1` |
| `$80:90A9` Stage both-window HDMA | 24 | 1 | `KdcHleHdmaStageWindows` |
| `$80:90C1` Disable HDMA channel 4 | 7 | 17 | `KdcHleHdmaDisableChannel4` |
| `$80:90C8` Palette copy and dirty marking | 31 | 260 | `KdcHlePaletteCopy` |

VRAM transfers are eight-byte requests in a 512-byte ring at `$0200` that the NMI
handler drains. A second ring reserves space for transfer source data. The unit
also stages HDMA channel settings and marks palette halves dirty.

Three waits for the NMI handler (`$80:86FC`, `$80:8726`, `$80:878C`) and the
forced-blank branch at `$80:8730`, which starts DMA at once, are handed to the
interpreter at their original PC. It models the bus stall and idle polling.

## Sprite finish

`src/decomp_sprite_finish.c`

| Entry | Bytes | Static callers | Replacement |
| --- | ---: | ---: | --- |
| `$80:8866` OAM finish | 436 | 2 | `KdcHleOamFinish` |
| `$81:9FC3` Ball sprite submission | 199 | 1 | `KdcHleBallsSubmit` |
| `$80:8ED8` The same, called from the queue's consumer | 5 | 1 | `KdcHleBallsSubmitNear` |
| `$81:A08A` Ball overlay, before balls | 11 | 2 | `KdcHleBallOverlayBefore` |
| `$81:A095` Ball overlay, after balls | 11 | 2 | `KdcHleBallOverlayAfter` |
| `$81:A0A0` Ball overlay submission | 27 | 2 | `KdcHleBallOverlaySubmit` |
| `$81:A0C7` Ball draw order | 90 | 1 | `KdcHleBallDrawOrder` |
| `$81:AE36` Course marker submission | 121 | 2 | `KdcHleCourseMarkersSubmit` |
| `$81:AEAF` Trail point submission | 211 | 2 | `KdcHleTrailSubmit` |
| `$82:E608` Occluder box test | 80 | 1 | `KdcHleOccluderTest` |
| `$82:E658` Occluder bucket lookup | 72 | 4 | `KdcHleOccluderBucket` |

`$80:8866` drains the sprite queue, parks unused OAM entries at Y=`$E0` and
flushes the high table. The ball routines order two balls by course Y - X, and
force a shared bucket when the balls are close enough to interact. The occluder
lookup returns the bucket of the first box holding a point.

The recovered C calls `KdcObserveSprites` at the original observation points, so
widescreen presentation needs no hook. `$80:82A8` (OAM upload) is recovered too.
It runs inside the NMI handler, where it never yields.

## Camera and tilemap

`src/decomp_camera_scroll.c`

| Entry | Bytes | Static callers | Replacement |
| --- | ---: | ---: | --- |
| `$80:BB8B` Draw the visible course tilemap | 31 | 4 | `KdcHleTilemapDrawAll` |
| `$80:BBAE` Camera X to tile column | 17 | 3 | `KdcHleTilemapCameraColumn` |
| `$80:BBC3` Camera Y to tile row | 17 | 3 | `KdcHleTilemapCameraRow` |
| `$80:BBD8` Tilemap row upload | 431 | 3 | `KdcHleTilemapDrawRow` |
| `$80:BD87` Tilemap column upload | 363 | 2 | `KdcHleTilemapDrawColumn` |
| `$80:BEF2` Tilemap follow camera | 91 | 1 | `KdcHleTilemapScroll` |
| `$80:BF4D` Camera scroll commit | 67 | 2 | `KdcHleCameraCommit` |
| `$81:BA8A` Camera easing | 105 | 12 | `KdcHleCameraEase` |

The course picture is wider than the 64x32 hardware tilemap. Each tile row has a
first column, a last column, and an offset into two decompressed tile streams at
`$7F:3000` and `$7F:9800`. Crossing a tile edge assembles the exposed row or
column and queues it for both maps, at VRAM words `$5000` and `$5800`.
`$80:BF4D` publishes the camera with NMI held off, so the handler never sees half
an update.

## Player state

`src/decomp_player_state.c`

| Entry | Bytes | Static callers | Replacement |
| --- | ---: | ---: | --- |
| `$81:8751` Ball state snapshot | 97 | 4 | `KdcHleBallStateSnapshot` |
| `$81:87B2` Ball state restore | 73 | 9 | `KdcHleBallStateRestore` |
| `$81:87CA` Ball terrain restore | 49 | 7 | `KdcHleBallTerrainRestore` |
| `$82:EFCF` Player record load | 400 | 2 | `KdcHlePlayerStateLoad` |
| `$82:F15F` Player record store | 400 | 3 | `KdcHlePlayerStateStore` |
| `$82:F2EF` Clear saved player motion | 19 | 1 | `KdcHlePlayerMotionClear` |

One live record is swapped with a saved word per player on a turn change. The
field table is `kPlayerFields` in the source. Fields whose meaning is unproven are
left as addresses. Load writes `$DA2C`, but store reads `$D9DA` for the same
saved word; the replacement keeps that asymmetry.

## Course flow

`src/decomp_course_flow.c`

| Entry | Bytes | Replacement |
| --- | ---: | --- |
| `$80:C967` Course music selection | 54 | `KdcHleCourseMusic` |
| `$80:D4DD` Backdrop color ramp | 58 | `KdcHleBackdropRamp` |
| `$80:D839` Course palette | 24 | `KdcHleCoursePaletteMain` |
| `$80:D851` Alternate course palette | 24 | `KdcHleCoursePaletteAlt` |
| `$83:D4F6` Hole score store | 34 | `KdcHleScoreStore` |
| `$83:DD22` Handicap grid layout | 44 | `KdcFlowHandicapGrid` |
| `$83:DD4E` Handicap grid row settings | 14 | `KdcHleGridRowSettings` |
| `$83:DD5C` Handicap grid row mark | 6 | `KdcHleGridRowMark` |
| `$83:DE48` Handicap grid player setting | 89 | `KdcHleGridSetting` |
| `$83:DF0E` Handicap grid mark | 39 | `KdcHleGridMark` |
| `$83:DF35` Handicap grid tile palette | 47 | `KdcHleGridPaint` |
| `$83:DFC0` Handicap apply | 43 | `KdcFlowHandicapApply` |

The other functions there, and in `src/decomp_enemy_effects.c`, recover single
blocks of larger routines, so they are not counted as replacements. They contain
the points where menus, practice, replays and the CPU opponent act.

## Shared instruction layer

`src/decomp_65816.h` supplies one helper per 65816 instruction, named with its
original PC. `src/decomp_guest.c` holds the one yield stack these five units
share, and the instruction boundary that every timed unit uses. The older sprite
queue, submission and projection units use that boundary but keep their own yield
stacks. Between instructions it does what the interpreter does:

1. charge DRAM refresh (40 clocks per scanline);
2. read the next HDMA slot, then advance the beam;
3. if a frame deadline is due, yield with the exact original PC;
4. otherwise service the slot if it was crossed, and sample again.

The order matters. A due HDMA slot belongs to the frame driver. Servicing it
first and then yielding made the driver move the guest clock backwards. The
driver derives the slot from the beam, so advancing the beam first skips it.
Charging refresh only on return made long C bodies sample deadlines early.

A boundary must also come before each presentation observer. Yielding after
observing resumes at the same PC, whose [recovered
entry](decompilation.md#recovered-entries) observes again. The older units did
this until they were run through the oracle below.

This style is a deliberate trade. Each C line stands for one original
instruction and keeps its ROM address, which is what makes timing and resume
points exact. It is not yet the address-free source that
[decompilation.md](decompilation.md) aims for. Data layouts and control flow are
named; registers, direct-page scratch and bank assumptions remain. Removing them
needs timing that no longer depends on individual instructions.

## Verification

```text
python -m unittest tests.test_decomp_guest_units -v
```

The test runs the original ROM bytes in `interp816` and the C replacement from
the same randomized state. When these units were added it had 147 entries and 21,087
completed cases, covering the routines above, the 20 older entries that share the
boundary, and every recovered block. The test compares all of WRAM, registers and
flags, CPU cycles, master clocks including refresh, the order of observers and flow points, I/O writes, the
instruction trace, and the state at each simulated NMI. Routines that compiled
code calls are entered both ways, from the interpreter and from a compiled caller.
Every reachable original byte is executed; `$81:A582-$A590` is dead code behind a
constant. Two directed checks cover the page-crossing cost of 8-bit indexing,
which no recovered routine uses yet, and an HDMA event that crosses a deadline.

In the running game, `--fallback` (everything interpreted, no replacements) was
the reference. WRAM was compared twice per frame:

| Run | Frames | Matching before | Matching now |
| --- | --- | ---: | ---: |
| `scenarios/hole-shot.json` | 0-899 | 1,532 / 1,800 | 1,800 / 1,800 |
| `scenarios/menu-to-hole.json` | 1600-3100 | 0 / 3,002 | 3,002 / 3,002 |
| `scenarios/solo-finale.json` | 6309-7808 | 2,536 / 3,000 | 2,998 / 3,000 |
| Course 4 Hole 5 | 900-2400 | 328 / 3,002 | 3,002 / 3,002 |
| Course 8 Hole 3 | 2400-3900 | 0 / 3,002 | 2,998 / 3,002 |
| Extra 3 Hole 7 | 900-2400 | 2,352 / 3,002 | 2,994 / 3,002 |
| Two players, Course 2 Hole 3 | 500-2000 | 816 / 3,002 | 3,002 / 3,002 |

SRAM and the final screenshot match in all seven.

The remaining differences came from the older collision queries `$81:9479` and
`$81:92AC`, which charged their cost in one step. They are now timed by instruction,
and the differences are gone; see [game core](game-core.md#verification).

The opt-in real-ROM suites for replay, practice, dev start, CPU opponent, HD
textures, extra courses and camera give the same results as the build before this
change. Two tests that failed on both builds then,
`test_solo_course_in_1p_vs_cpu` and
`test_kracko_gordo_and_lightning_stay_anchored_during_rotation`, now pass.

## Limits

- The reference is this port's own interpreter, not an external emulator.
- The unit test models HDMA in one directed case; otherwise only the gameplay
  runs cover it.
- Emulation mode, decimal mode and unexpected register widths go to the
  interpreter.
- Menus, demos, the ending, and holes other than those above were not compared.

## Next candidates

1. The windows and screens that the [aiming controls](aim-controls.md) hand over:
   the status bar (`$83:AE80`), menu (`$83:B33D`) and score cards (`$83:C8DD`).
2. The NMI handler shell `$80:819E`, which needs RTI support in recovered bodies.
