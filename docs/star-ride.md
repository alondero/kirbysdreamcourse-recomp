# The ride on a star

Two scenes use the same pictures: the arrival before the first shot, `src/decomp_ready_sign.c`, and the
departure after a hole, `src/decomp_star_ride.c`.

## Arrival

`ReadyFigure` (type `$68`) starts at the top left corner.

1. The figure of the player on turn moves right and falls faster. `ReadyStar` (`$69`) stays under it and ten sparks
   (`$6A`) trail behind.
2. After 40 frames it jumps off. The star stays, breaks up and creates `ReadySign` (`$6B`) in the middle.
3. The figure rolls up into a ball: seven more uploads of set `$12`, by step.
4. It lands, the real ball takes its place, and `READY_SIGN_DONE` lets the maker go on.
5. Near its end the sign creates the marker on the tee. There is no sign in the final battle or when
   `SIGN_VARIANT` is set.

## Departure

`CUP_SCENE_KIND` selects the variant.

| Kind | Scene | The star |
| --- | --- | --- |
| 0 | after a hole | rises from the cup, takes the figure, flies off |
| 1 | the score card | one star for each player; the winner's is faster |
| 2 | after the last hole | swells in a flash, shakes with flames, flies off |
| 3 | the award stage | `src/decomp_award_ceremony.c`; only the flames are from here |

The tasks share these words:

- `CUP_SCENE_STEP` counts the star's steps. Sparks and flames start at 1; flames come faster at 2.
- `STAR_FLASH` makes `StarColors` play the flash instead of its flicker.
- `STAR_GONE` ends the figure, the sparks and the flames.
- Word B of `GoalStarRide` or `CardStar` becomes negative at the end; the maker of the scene waits for that.
- `CUP_SCENE_GROUND` is the height of the cup. Flames bounce off the ground there.

As soon as the last hole is won, the game reads the score records into the memory that held the shapes
of the course's cells (`CELL_SHAPES`, also `RECORD_BUFFER`), although the course stays on the screen.
`KdcCourseGeometryPlayed` keeps them for the views that need the ground.

`GoalStarRide` (type `$80`) creates the figure (`$81`) and, after the last hole, the flame on the star (`$85`). The figure
hops across in 16 frames and then copies the star's place with `StarRideFollow`. Its tiles come by pose and winner.

## As solids

With solid shapes and the modern camera on, both rides are solids. On the course they are props (`src/course_props.c`, "The
ride on a star"). The score card has no course for them, so `src/card_ride.c` draws them over the window at its own
resolution, with the painter of the character screen (`src/ball_figure.c`). Places come from the tasks `$88` and `$84` and lie
between two frames of the game; the sway, the bobbing and the turn towards the card are made from how far a star has
risen, so a rollback or a replay shows the same. `KdcHideSprites` takes out the sprites of `$88`, `$89` and `$84`. The
pose is the same in both scenes: `KdcRiderParts`, at `KDC_RIDER_ACROSS`, `_OUT` and `_UP` of the star.

## Particles

`StarSparks` (`$83`) selects a maker by the kind of scene. A maker puts a type into `STAR_PARTICLE` and calls
`StarParticleCreate`. `StarParticlesRepeat` (`$C0`) is a general one: type in word H, frames in word D. The types are
`StarSpark` (`$84`), `StarFlame` (`$86`) and `StarGlitter` (`$BF`). Each takes one of 16 places and sideways speeds.
The speeds are words with 8 binary places, which the code splits into pixels and fraction.

## In the course introduction

`StarBurst` (`$C1`) and `IntroUfoColors` (`$C2`) belong to the introduction of solo course 7.

## Open questions

- Nothing reads `STAR_LEFT` (`$ECD1`), which counts up when the last star leaves.
- `IntroUfoColors` has two branches for a scene outside the introduction. No maker for them was found.
