# Aiming preview

`src/decomp_aim_preview.c` is C for the dotted path that shows where a shot will go:
`$81:A956`-`$81:AE35`, `$81:AF82`-`$81:B454` and their helpers. It runs whenever the
player turns the aim, changes the loft or comes back from choosing spin.

## How the path is worked out

1. `$81:A956` runs every frame of aiming. If the aim changed, it works out the launch
   velocity (`$81:BA0B`) and the path (`$81:A9B8`). It then draws the markers and dots.
2. `$81:A9B8` puts the ball at the start of the shot and sets its spin
   (`$81:C1D5`) and strength (`$81:C2E9`). It moves the *live* ball record.
3. One of three loops steps the ball. Every third step leaves a dot, every fifth for a
   lofted shot (`$81:AC93`). The end of a leg leaves a marker (`$81:AD97`).
4. Each step is `$81:AF82`: a second, shorter copy of the
   [ball physics](game-core.md#ball-physics). It calls the same routines for cells,
   walls, edges and bounces.

| `$6AD6` | Path | Longest |
| --- | --- | --- |
| 0 | rolls | 40 steps |
| 1 | flies to the first change of ground and air | 80 steps |
| 2 | flies from bounce to bounce, then rolls | 496 steps, plus the roll |

A lofted shot shows one marker at first. After the aim has been still for 16 frames,
the path is worked out again with all the markers the player is allowed (`$6ACC`).

## Findings

- **Floors it knows.** A table at `$81:B455` gives each floor kind one of three
  classes: bumpers (`$28`-`$2D`), water (`$60`-`$6F`) and everything else. The step has
  no code for ice, belts, vents, sand, boosters, currents or warps, so the guide
  ignores them.
- **Rolling off the course** ends a rolling path at the border it crossed. A flying
  path goes on in case it lands again, and drops everything past the edge if it does
  not.
- **Order of the dots.** `$81:BB62` compares each dot with the player's ball to decide
  which is in front. It reads the ball's Y for the player in turn, but its X always
  from the first player: the register that held the player is reused before the read.
- **Objects.** `$82:E26B` hides a dot behind the first course object whose picture
  covers it. It takes the size from the kind of object. `$82:E5B1` is a second version
  of its last part that nothing reaches.

## In the port

A path can take several frames. When a frame ends inside it, the C code returns to the
interpreter at the exact instruction. The interpreter runs the outer loop from there and
enters C again at the next step, dot or marker.

The [aiming controls](aim-controls.md) around it are C too.

`$81:AA0E`, where the length of the path is known, stays a
[flow point](decompilation.md#recovered-entries). `KdcFlowPredictionLength` announces
it and goes on into `KdcAimPreviewFollow`. The [CPU opponent](cpu-opponent.md) plans
with a second copy of this code, compiled for
[off-screen runs](cpu-opponent.md#the-off-screen-course). There the length of the path is
the CPU's own, and `AddPoint` records where a point is but not how it looks.

### Calls to code that is not recovered

The first build matched the original in every unit test and failed in the game: frames
differed on most holes while the aim turned. The interpreter that runs *below* a C
function does not charge the bus time of HDMA, 18 to 26 clocks on each scanline, and
the C function called `$82:E26B` for every dot.

That routine is now C, and so are the two others that recovered code called in this
way: `$82:C85F`, whether a floor is water, and `$87:98C9`, the draw order around the
two moving objects of the final battle. `$80:90E7`, a palette copy during loading, is handed to
the outer interpreter.

The test that was added then read only calls to other banks (`JSL`) and missed four
places. The handicap menu's grid (`$83:DD22`) called `$83:DD4E` and `$83:DD5C`, and the
sprite queue called `$80:8ED8`; these and what they call are now C. The animation
scripts called native routines and channel callbacks in bank `$87` through a pointer;
they are now handed to the outer interpreter, which enters C again when they return.
`scenarios/handicap.json` opens the handicap menu and changes settings. WRAM matched
`--fallback` on all 1,900 frames from the menu to the course introduction. A callback in
bank `$87` ran in 369 frames of a two-player shot, which also matched on every frame.

The test now reads every call out of a recovered unit, near or far, and fails on a
target it cannot resolve to a replaced routine. The oracle also fails if C calls such a
routine while it runs. The task dispatcher is the one exception.

## Verification

```text
python -m unittest tests.test_decomp_guest_units -v
```

When this code was added, the test ran 85,370 cases over all recovered units, original
against replacement, with no difference. About 9,000 are for this code. Every reachable
original byte of it is executed.

In the game, WRAM was compared after each frame with the same build under
`--fallback`:

| Runs | Frames that match |
| --- | --- |
| 24 holes, turning, lofting and spinning the aim, frames 500-1399 | 21,598 of 21,600 |
| Final battle, aiming and two shots | 1,639 of 1,640 |
| The nine recordings of the [game core](game-core.md#verification) | all |

The three frames differ in one to three bytes of the stack or direct page, and later
frames match again. On Two players, Course 4 Hole 7, the frame interrupt arrives inside
`$81:9661`, a replacement in `src/course_collision.c` that charges its whole cost at
once. The same two frames differed before the preview was recovered. The one in the
final battle was not traced. Screenshots match in every run, and SRAM in every run but
the final battle, where it was not compared.

The final battle was reached with a private diagnostic build that selects it from the
course menu. That jump is not in the game.

## Limits

- The reference is this port's own interpreter, not an external emulator or hardware.
- Seven branches stop the original in a loop if a table index is out of range. They are
  handed to the interpreter and were not run.
- `src/decomp_aiming.c`, an earlier port of the same routines, is still not part of the
  game build. It has its own test.
- Audio output was not compared. Windows and Android builds were not run.
