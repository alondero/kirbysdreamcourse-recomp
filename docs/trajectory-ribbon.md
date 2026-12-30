# The trajectory ribbon and the simulated shot

Two options of the [settings](settings.md). They are independent: the simulated shot uses the
ribbon to show itself.

## The ribbon

`trajectory_ribbon` draws the game's own guide as a smooth ribbon in the course, instead of its
dots: a white core with a cyan edge, highlights that run along it, lines down to the ground from
a flight, and a ring where the ball lands. It shows what the dots show and no more. The end is
gold when it meets the cup and red when it meets water or the edge of the course.

`KdcTrajectoryFromGuide` in `src/course_trajectory.c` reads the points from the game's memory and
never writes to it. `KdcTrajectoryBuild` makes screen segments; the CPU and the GPU renderer draw the
same ones, behind whatever is nearer. Between two frames of the game the ribbon is interpolated.
How the game computes the guide is in [aim-preview](aim-preview.md).

## The simulated shot

`true_physics_preview` is an assist, off in every preset. While a person aims, `src/shot_preview.c`
plays the shot in a copy of the console with the game's own code (`src/offscreen.c`, as the
[computer opponent](cpu-opponent.md) does) and the ribbon shows the whole way, with bounces, hits
and where it ends.

- A shot is played when the aim has rested for 8 frames, 100 off-screen frames in each frame of the
  game, and only once: the last 96 are remembered. A resting aim costs nothing.
- While the spin marker or the power meter moves, the shot of that moment is shown.
- A flight is followed for up to 900 frames.
- The copy cannot change the running game.
- It is off in netplay, in lessons, in the last battle and on the computer's turn. A
  [replay](replays.md) says that it was on.

`KDC_TRAJECTORY_DUMP=<file>`, or `trajectory_dump` in a scenario, writes each simulated shot and
what the played one came to.

## Tests

`tests/test_course_trajectory.py` checks the shapes without a ROM.
`tests/test_modern_feel_runtime.py` checks that only the picture of the guide changes, and that the
simulated shot ends where the played one does (`scenarios/trajectory-*.json`).
