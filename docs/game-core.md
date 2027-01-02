# Frame core, math, sound, scripts and ball physics

The five units here run every frame of every scene, or decide where the ball goes.
They use the instruction layer and rules described in
[engine services](engine-services.md#shared-instruction-layer). The target is the
headerless USA ROM, SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.

## Why these five

Candidates were ranked by execution share, static callers and code size among code
that had no owner. The nine runs under [Verification](#verification) executed 195,994,448
instructions in the interpreter-only build, of which 12.9% are the two idle polls.
Shares below leave the polls out.

| Unit | Share | Original bytes | Why it ranks |
| --- | ---: | ---: | --- |
| Sound interface | 9.4% | 625 | Largest share without an owner; 241 callers play effects, 102 play music |
| Frame core | 3.6% | 605 | Every frame of the game ends and starts in it |
| Script machine | 2.8% | 1,318 | Runs the game's animation scripts |
| Ball physics | 1.2% | 3,711 | Small share, but it is the game's rules; the largest unit so far |
| Math library | 1.1% | 873 | 70 callers of the signed multiply, 64 of sine and cosine |

Together they add 18.2% of the executed instructions and 7,132 bytes.

## Frame core

`src/decomp_frame_core.c`, `$80:8216`-`$80:84D6`

| Entry | Static callers | Replacement |
| --- | ---: | --- |
| `$80:8216` Brightness fade | 1 | `KdcHleBrightnessFade` |
| `$80:8250` Palette upload | 1 | `KdcHlePaletteUpload` |
| `$80:82CE` Joypad read | 2 | `KdcHleJoypadRead` |
| `$80:8347` Scroll upload | 1 | `KdcHleScrollUpload` |
| `$80:8386` VRAM requests upload | 1 | `KdcHleVramRequestsUpload` |
| `$80:83D2` HDMA commit | 1 | `KdcHleHdmaCommit` |
| `$80:83E7` HDMA channel commit | 2 | `KdcHleHdmaChannelCommit` |
| `$80:83FC` HDMA channel commit (RTL) | 2 | `KdcHleHdmaChannelCommitLong` |
| `$80:840C` Vblank callback | 2 | `KdcHleVblankCallback` |
| `$80:841A` Context save | 14 | `KdcHleContextSave` |
| `$80:845F` Frame wait (RTL) | 6 | `KdcHleFrameWaitLong` |
| `$80:8463` Frame wait | 1 | `KdcHleFrameWait` |
| `$80:84BA` Blank wait (RTL) | 5 | `KdcHleBlankWaitLong` |
| `$80:84BE` Blank wait | 1 | `KdcHleBlankWait` |

The main program does a frame's work and calls `$80:8463`, which clears a lag flag
and waits. The NMI handler does its uploads only if that flag is clear. A frame
that takes too long therefore keeps the last picture, with no half-made updates.

The handler shell at `$80:819E` stays original because it ends in RTI, which a C
body cannot do. The services it calls are registered with
`INTERP_RECOVERED_IN_INTERRUPT`. The waits hand the idle polls at `$80:8471` and
`$80:84CC` to the interpreter, which enters them again in
`src/decomp_stage4_entries.c`; that charges the turns up to the next event in one
step. With `KDC_STAGE4_NATIVE=0` they stay original and the framework replays them.
`$80:841A` and `$80:843E` save and restore a stack
context, like `setjmp` and `longjmp`; the soft reset is one user of the second.

## Math library

`src/decomp_math.c`, `$80:A206`-`$80:A5A2`

| Entry | Static callers | Replacement |
| --- | ---: | --- |
| `$80:A342` Multiply signed by byte | 15 | `KdcHleMultiplySignedByByte` |
| `$80:A367` Multiply mixed | 1 | `KdcHleMultiplyMixed` |
| `$80:A378` Multiply signed | 70 | `KdcHleMultiplySigned` |
| `$80:A3E2` Multiply bytes | 1 | `KdcHleMultiplyBytes` |
| `$80:A3F5` Multiply unsigned | 4 | `KdcHleMultiplyUnsigned` |
| `$80:A4B3` Cosine | 32 | `KdcHleCosine` |
| `$80:A4BA` Sine | 32 | `KdcHleSine` |
| `$80:A4C1` Direction | 9 | `KdcHleDirection` |
| `$80:A594` Round to byte | 4 | `KdcHleRoundToByte` |

Two entries have no symbol of their own: `$80:A206`, a stream decoder that gives up
the frame when it has used its time, and `$80:A453`, a 16-by-8 multiply. Angles are
whole degrees. `$80:A546` is the division step of `$80:A4C1`, not a random number
generator as an earlier list of candidates here had it.

## Sound interface

`src/decomp_sound.c`, `$80:B4AC`-`$80:B729`

| Entry | Static callers | Replacement |
| --- | ---: | --- |
| `$80:B4AC` Music play | 102 | `KdcHleMusicPlay` |
| `$80:B4F1` Music start | 2 | `KdcHleMusicStart` |
| `$80:B521` Music load | 2 | `KdcHleMusicLoad` |
| `$80:B542` Sound effect play | 241 | `KdcHleSoundEffectPlay` |
| `$80:B5A4` Sound effect claim | 3 | `KdcHleSoundEffectClaim` |
| `$80:B5B1` Sound effect reserve | 3 | `KdcHleSoundEffectReserve` |
| `$80:B5D6` Sound silence | 21 | `KdcHleSoundSilence` |
| `$80:B5F1` Volume full | 20 | `KdcHleVolumeFull` |
| `$80:B600` Volume adjust | 2 | `KdcHleVolumeAdjust` |
| `$80:B620` Volume fade | 1 | `KdcHleVolumeFade` |
| `$80:B651` Sound bank load | 5 | `KdcHleSoundBankLoad` |
| `$80:B69B` Song load | 2 | `KdcHleSongLoad` |
| `$80:B6B4` APU transfer send | 2 | `KdcHleApuTransferSend` |
| `$80:B6F1` APU transfer end | 2 | `KdcHleApuTransferEnd` |
| `$80:B70A` APU transfer begin | 2 | `KdcHleApuTransferBegin` |

Commands go to the sound CPU through its four ports. Effects claim up to three
channels by priority. Channels claimed before a later one refuses stay reserved,
although the effect is dropped; the replacement keeps that. `$80:B5F4` sets the
volume and has no symbol. `$80:B5CA` looks like a second entry, but nothing found
calls it, so it was not recovered.

## Script machine

`src/decomp_script_vm.c`, `$87:803B`-`$87:85BD`

| Entry | Static callers | Replacement |
| --- | ---: | --- |
| `$87:803B` Script clear all | 2 | `KdcHleScriptClearAll` |
| `$87:804C` Script start | 4 | `KdcHleScriptStart` |
| `$87:8087` Script stop | 4 | `KdcHleScriptStop` |
| `$87:808E` Script run | 2 | `KdcHleScriptRun` |

Eight channels interpret byte-coded scripts that pose actors, queue uploads, copy
palettes and play sounds. A channel follows a state variable in WRAM and restarts
with another script when it changes. The opcode handlers are one C function each and
count as fragments of `$87:808E`.

A script can call a native routine in bank `$87`, and a channel can have a callback there
that runs every pass. Those routines are not recovered: C hands over to the interpreter,
which enters C again at the next opcode (`$87:80E9`) or channel (`$87:80A7`).

## Ball physics

`src/decomp_ball_physics.c`, `$81:801C`-`$81:9C23`

| Entry | Static callers | Replacement |
| --- | ---: | --- |
| `$81:801C` Physics step | 2 | `KdcHleBallStep` |
| `$81:811B` Airborne floor | 7 | `KdcHleBallAirborneFloor` |
| `$81:8436` Ground floor | 1 | `KdcHleBallGroundFloor` |
| `$81:87FB` Water maintain | 3 | `KdcHleBallWaterMaintain` |
| `$81:8805` Air move | 1 | `KdcHleBallAirMove` |
| `$81:88AF` Air collide | 7 | `KdcHleBallAirCollide` |
| `$81:899F` Gravity | 2 | `KdcHleBallGravity` |
| `$81:89AA` Fall out | 1 | `KdcHleBallFallOut` |
| `$81:89C2` Ground move | 1 | `KdcHleBallGroundMove` |
| `$81:8A03` Ground collide | 1 | `KdcHleBallGroundCollide` |
| `$81:8C48` Wall hit stop | 2 | `KdcHleBallWallHitStop` |
| `$81:8CE2` Spin release | 1 | `KdcHleBallSpinRelease` |
| `$81:8D21` Spin curve turn | 3 | `KdcHleBallSpinCurveTurn` |
| `$81:8D52` Ground step end | 2 | `KdcHleBallGroundStepEnd` |
| `$81:8DAF` Velocity transform | 1 | `KdcHleBallVelocityTransform` |
| `$81:8E60` Heading update | 12 | `KdcHleBallHeadingUpdate` |
| `$81:92AC` Course fence test | 4 | `KdcHleBallFenceTest` |
| `$81:9479` Course cell and floor height | 8 | `KdcHleBallCellUpdate` |
| `$81:9001` Cell crossing | 4 | `KdcHleBallCellCrossing` |
| `$81:925E` Edge height difference | 3 | `KdcHleBallEdgeHeightDifference` |
| `$81:9286` Corner compare | 4 | `KdcHleBallCornerCompare` |
| `$81:9390` Edge bounce | 4 | `KdcHleBallEdgeBounce` |
| `$81:93D1` Wall bounce | 4 | `KdcHleBallWallBounce` |
| `$81:9444` Surface reflect | 7 | `KdcHleBallSurfaceReflect` |
| `$81:9793` Fixed multiply rounded | 5 | `KdcHleBallFixedMultiplyRounded` |
| `$81:97A9` Fixed multiply | 75 | `KdcHleBallFixedMultiply` |
| `$81:980B` Seam test | 2 | `KdcHleBallSeamTest` |
| `$81:9B61` Spin marks spawn | 1 | `KdcHleBallSpinMarksSpawn` |
| `$81:9BD5` Spin trail kind | 2 | `KdcHleBallSpinTrailKind` |
| `$81:9BE5` Contact sound | 16 | `KdcHleBallContactSound` |

One call to `$81:801C` is one step of one ball. Positions are 16.16 fixed point in
course cells, velocities 16-bit fractions of a cell per step:

1. Move. In the air, each horizontal velocity loses 1/256 per step.
2. Read the cell: shape, elevation, floor kind, and the height under the ball.
3. Compare it with the cell left behind. A diagonal move passes through a third
   cell, chosen by which border the path meets first.
4. Answer a fence with a reflection. A step up is a wall, with loss of speed. A step
   down lets a rolling ball fly off.
5. Otherwise run the floor's handler, by floor kind, from a table of 256 for the air
   and one for the ground.

The default handlers are here. In the air: bounce, or start to roll after a flight
of fewer than 16 steps. On the ground: friction along the heading, the pull of the
slope, spin, and a test for crests that throw the ball off. Reflections multiply
the velocity by one of 13 symmetric matrices, nine floors and four walls.

Floors with special effects have handlers in bank `$82`, now also in C; see
[special floors](special-floors.md). The step hands over to them completely, because
some hold the ball for many frames and run the game from inside. Hit stops
(`$81:8C95`) wait for frames in the same way.

`$81:8BE1` and `$81:8D53` have no callers and were not recovered.
The aiming preview has its own copy of these rules, recovered in
[`src/decomp_aim_preview.c`](aim-preview.md). `src/decomp_aiming.c` is an earlier port
of it. The game build does not use that one, and it was left alone.

`$81:9479` and `$81:92AC` had replacements in `src/course_collision.c` that charged
their whole cost at once, so an interrupt in the middle came late. The versions
here are timed by instruction. The old ones remain for their own oracle and the
aiming port.

## What the port required

Running these units in the game found four timing rules the unit test does not
model. All are now in the shared layer or in the unit:

- **Audio ports.** The interpreter makes a 16-bit port access in one go, and brings
  the audio processor to the clock at which the instruction *started*. Other
  registers are read at the clock before the access. `GuestRegisterRead` and
  `GuestRegisterWrite` do the same. Before that, transfers took a few clocks more or
  less, and frames drifted.
- **Calls to older replacements.** They do not check for a due interrupt before their
  first instruction, so `JslGuest` and `JsrGuest` now do.
- **Waiting below C.** An interpreter run started from C does not see the frame's
  deadline. A routine that may wait for a frame must be handed over with
  `GuestResumeOriginal`, not called.
- **HDMA below C.** That interpreter run does not charge HDMA's bus time either, so
  recovered code may call only recovered routines. A test checks this; see the
  [aiming preview](aim-preview.md#calls-to-code-that-is-not-recovered).

## Verification

```text
python -m unittest tests.test_decomp_guest_units -v
```

For these units the test runs 46,764 cases, original against replacement. It gained models
of the multipliers and divider, joypads, the blanking status and a scripted sound CPU.
Every reachable original byte of these units is executed. Bytes `$81:9597-$9599` are
unreachable: no part of a course shape selects them.

In the game, WRAM was compared after each frame with the same build under `--fallback`:

| Run | Frames | Matching |
| --- | --- | ---: |
| `scenarios/hole-shot.json` | 0-899 | 900 / 900 |
| `scenarios/menu-to-hole.json` | 0-3100 | 3,101 / 3,101 |
| `scenarios/solo-finale.json` | 5300-7808 | 2,509 / 2,509 |
| Course 4 Hole 5 | 500-3999 | 3,500 / 3,500 |
| Course 6 Hole 5 | 500-3999 | 3,500 / 3,500 |
| Course 8 Hole 3 | 500-3999 | 3,500 / 3,500 |
| Extra 3 Hole 7 | 500-3999 | 3,500 / 3,500 |
| Extra 7 Hole 2 | 500-3999 | 3,500 / 3,500 |
| Two players, Course 2 Hole 3 | 500-3999 | 3,500 / 3,500 |

SRAM and the final screenshot match in all nine. The build before this change
matched all but 1 to 9 frames in most of these windows, but in Extra 3 Hole 7 it left
the reference at frame 2602 and did not return: a frame's work ended just after
vertical blank instead of just before, which costs a frame. Timing `$81:9479` and
`$81:92AC` by instruction removed that and every other difference.

The opt-in real-ROM suites for replay, practice, dev start, CPU opponent, HD
textures, extra courses and camera pass, apart from cases that need a file not
available here (the *Kirby Bowl* ROM, the course patch, an HD pack). The paced
transitions route needs a private recording and was not run.

## Limits

- The reference is this port's own interpreter, not an external emulator or hardware.
- The nine runs are scripted. Most abilities, bosses, the demo, the
  ending and other holes were not compared.
- Audio output was not compared, only the memory and timing the CPU sees.
- Script opcodes are tested with generated scripts. Some were not seen in the runs.
- Windows and Android builds were not run.
