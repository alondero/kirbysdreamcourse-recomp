# Actors of a course: tasks of bank $84, $BA95-$FFFF

Most routines here are task types from the task table: a creator elsewhere calls a create service with
a type and a place, and the task animates itself by sleeping between pictures. The files:

| File | Contents |
| --- | --- |
| `src/decomp_ball_marks.c` | tee marker, stance hop, power glow, stars and puff of a shot, marks over a ball without energy |
| `src/decomp_hole_in_one.c` | letters, fireworks and the 1UP sign |
| `src/decomp_scenery_animation.c` | moving background tiles and colors |
| `src/decomp_gordos.c` | Whispy Woods, spinners, Gordos |
| `src/decomp_kracko.c` | Kracko, lightning, sparks |
| `src/decomp_cup_scene.c` | the cup replaces the last enemy; the goal star; small enemy effects |
| `src/decomp_sky_switch.c` | the figure that changes day and night; the swap of the stars |
| `src/decomp_title_sprites.c` | menu pointer, title screen sprites, a last screen |

The tests of the ball against these actors are in `src/decomp_special_floors.c`; see `special-floors.md`.

## Words of a task

A task has general words that each type uses in its own way (`TASK_WORD_A` to `TASK_WORD_J`). `TASK_LAYOUTS`
($5E1C) is the address of a table of sprite layouts in the layout bank, `TASK_ANIMATION` the index in it; $FFFF
hides the sprite. `TASK_LOOPS` counts repeats. A creator passes arguments, and other code gives orders, through
the same words. Some tasks have no draw callback of the engine and submit layouts themselves; then the update
or draw callback does the work and the task's own code sleeps with a delay of $7FFF.

A routine of a task that sleeps cannot use the stack for its return address. The caller stores it with
`SetTaskReturn`, and the routine ends with a jump to it. Kracko's rests and the star's leaps work so.

## A shot

1. `BallStanceTask` hides the ball and lets the character hop into the stance. Calling the shot off plays it backwards.
2. `PowerGlowTask` colors the ball by POWER / 4. Both tasks report their end by setting `METER_TASK` to $FFFF.
3. `ShotPuffTask`, and at full power `FullPowerStarsTask`: clone 0 creates eight clones, the clone number is the direction.
4. When the energy is gone, `NoEnergyMarkTask` or `KnockedOutMarkTask` follow the ball until it recovers or sinks.

## Kracko

Three task types share setup, update and draw; they differ in the list of rests. An attack has a warning, in
which the pictures get slower, and 96 frames of lightning. Only the lightning hurts. It creates seven sparks,
one for each direction except down. No attack starts right after a ball has hit the cloud, or when a ball that waits
for its shot lies under it. One destroyed flag in the cloud's task ends cloud, lightning and sparks.

## Gordos

A bobbing Gordo steps through a table of picture, shadow, time and direction; the picture contains the height, and
the ball test looks the height up by the step. A Gordo on a path moves 1/64 cell in a frame. In the middle of a cell the
kind of the floor cell and the old direction give the new one, four bytes for each kind. It writes its place on the
screen to the object table.

## The cup appears

When one enemy is left, $82:8B5C creates the scene's tasks. Four counters order them:

1. `CUP_SCENE_C`: the enemy has gone and the figure of `CupMakerTask` may start.
2. `CUP_SCENE_B`: the figure has done its work; `CupRimTask` opens the cup with four tile uploads.
3. `CUP_SCENE_D`: the figure has sunk into the cup; its helpers end.
4. `CUP_SCENE_A`: play goes on. Alone this is a delay of 90 frames; with two players the goal star has landed.

With two players the goal star counts for two stars. A ball that touches it takes it for its player, and its speed gives
the rate of the turn and the sound. At the end of the hole it leaps away, and the reward marks (`CupRewardTask`)
rise from the cup. They look like the marks of a beaten enemy in `src/decomp_enemy_effects.c`.

## Day and night

`IS_NIGHT` changes before the figure comes. The figure flies in, loads the new palette, flashes, and flies out;
`SKY_CHANGE_STEP` holds the course until then. With two players `StarsSwapTask` shows the stars in the other player's colors
16 times and then really swaps every star that has an owner, the goal star too.

## Hole in one

`HOLE_IN_ONE_STEPS` starts at 3. Each firework takes one off when it bursts, and at 0 the nine letters fly off and take one off
each, until $83:D2AB finds it negative. The extra life and `OneUpSignTask` come from $80:F5E5.

## Open questions

- The figure of the cup and that of the sky switch are not identified; their names say only what they do.
- `LastScreenShow` is probably the last screen of the ending. Its four tasks are in bank $85.
- `FireworkTask` has entries for clones 1 to 3 that nothing here creates; the core runs through the same code.
- Spinners exist in six pairs of kinds, but no course uses the kinds from $74 on.
