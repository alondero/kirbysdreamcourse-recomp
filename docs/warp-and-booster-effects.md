# Stars at warps and boosters

Code: `src/decomp_warp_and_booster_effects.c`.

## Warps

The warp code makes task `$3F` when a ball enters and task `$40` when it comes out. Both take the player word in
`$551C` and copy the ball's place on the screen and its sprite bucket.

- **In** (`WarpVanishTask`): `WARP_READY` = 0, a flash in the shape of the ball (one set of layouts per
  player), a white star, ten pictures of stars that scatter, `WARP_READY` = 1.
- **Out** (`WarpAppearTask`): stars gather, the white star flashes, `WARP_READY` = 0.

The caller hides the ball, waits for the word and moves the ball in between.

## Boosters

A boost makes task `$3D`. The task sets `BOOST_TIMER` to `$FFFF` and looks at it eight frames later. The booster
clears the word in every step in which it pushes the ball, so a word that is still set means that the ball
has left: the task ends.

Every eight frames it throws four stars, if the ball is on floor `$18` to `$1B` and moves the way of the
booster:

| Floor | Condition |
| --- | --- |
| `$18` | Y velocity negative |
| `$19` | X velocity not negative |
| `$1A` | Y velocity not negative |
| `$1B` | X velocity negative |

A star is task `$3E`. Its clone number is `HEADING_HALF_STEP`, the heading of the ball in sixteenths of a circle,
and `$531C` its number in the group. Two jump tables lead to one of 64 scripts, named
`BoosterStarStep<heading><number>`.

All scripts have the same form:

- the first two stars start at once and have two moves, the second usually slower;
- the last two are hidden for a few frames and have one move;
- every move has a pull, mostly downward, which bends the way;
- the pictures are three stars and two glints, mostly one to five frames each, 8 to 21 frames in all.

For headings 3 to 10 the stars are in the bucket of the ball, else in the next one.

## Open questions

- The scripts show no formula. They look tuned by hand, and some of them differ for no visible reason
  (heading step 7 begins with a move to the right and a little down).
