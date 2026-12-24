# Ball picture and the end of a shot

`src/decomp_ball_picture.c`, `$81:A121`-`$81:A618` and `$81:BBC5`.

`ShotRun` in `src/decomp_shot.c` runs these for each ball in every step, on the live ball record:

1. the physics, abilities and reactions;
2. `BallPictureUpdate`: project the ball and write its sprite;
3. `BallShadowUpdate`: the same for its shadow;
4. the occlusion test, then `BallStopTest`;
5. `BallEdgeStar`: a star and a sound if a fence or edge was touched.

## Sprites

The records of both balls and both shadows are neighbors. The word offset of the player selects the ball; the
shadow is four bytes further. Names with `_B` in the code are the shadow's.

- The Y axis of the projection points up, so the screen line is the flip height minus it.
- The shadow shows the slope of the floor under the ball. Over open water it lies on the bed.
- `BALL_LAYER` = `$FFFF` and a shadow shape of `$FFFF` mean that nothing is drawn.
- The ball's drawing order comes from the objects near it and from scenery that covers it.

## End of a shot

| Case | When `STOPPED` is set |
| --- | --- |
| Rolling | 30 frames in a row with both speeds together below `STOP_SPEED` |
| Rolling, final battle | the first such frame |
| In the cup | sinking state 2 or higher |
| Fallen off the course | 24 levels down, or the timer at `$6A88` runs out |
| Fallen off, final battle | after 60 frames |

`$6A88` is `$F0` before a fall. That value in the first frame starts the tune (or only a sound for the ball
that is not on turn).

## Open questions

- `BallShotStageNothing` (`$81:A2BB`) has no known caller and does nothing.
- `$81:9595` and `$81:9748` stop the game if a floor has a surface outside the table. No course is known to
  reach them.
