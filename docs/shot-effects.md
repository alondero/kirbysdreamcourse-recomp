# Effects of a shot, the UFO and the parasol

Bank $85, $8000 to $90AC and $ADA0 to $B80C. Three files:

- `src/decomp_ability_effects.c`: dust, smoke, flames, tornado, freeze rays, stars, sparks, sand, and the flat ball that pops up.
- `src/decomp_impact_effects.c`: the star of a hit, the water, the wheel on ice.
- `src/decomp_ufo_and_parasol.c`: the two abilities that draw something with the ball.

## How an effect works

The shot code creates a task and gives it a player word (0 or 2) in TASK_PLAYER or TASK_WORD_B, and sometimes a delay or a velocity. The task then falls in one of three groups:

1. It takes the ball's place once, shows a fixed row of pictures and ends: water, puffs, hit stars.
2. It repeats its pictures while an update callback keeps it on the ball: tornado, freeze rays, sparks, flames, the trail on ice.
3. It draws nothing and creates smaller tasks at intervals: smoke, scattered sparks, sand clouds.

Tasks of groups 2 and 3 end by themselves. The tests are always some of these: PLAYER_EFFECT is another ability, the ball stopped, it sinks into the cup, or PLAYER_MISSES is set, which means that the shot is over because the ball was lost. The spark ability runs until both balls have stopped. While a ball is hidden or warps, its effects pause.

Drawing order comes from BALL_BUCKET. One bucket more is behind the ball; bucket 9 is the last one. Random places come from two tables of 16 offsets, one for y and one for x.

## Colors

Two tasks change the ball's palette, which starts at color $80 for the first player and $90 for the second. BallCoolDownTask goes through six sets after fire. SparkColorsTask cycles through four sets of seven colors every 2 frames, and at the end through a second group that leads back. Both load the normal palette if the shot ends early.

## The star of a hit

IMPACT_STAR_REPEATS is negative while no star runs. A hit makes it 0 and starts one. A hit while a star runs makes it 1: the star shows once more, at a random place near the first. More hits are not counted.

## The UFO

The UFO is the ball's overlay; the ball itself has no picture of its own then. UFO_CONTACT is 0 in flight, 1 when it sinks or leaves, 2 after a crash. It chooses the time of an animation step, and each change has a sound. Lists by the ball's direction hold the pictures and the uploads of the steps. The countdown of the last seconds is in `src/decomp_status_bar.c` and uses words of the same task.

## The parasol

ABILITY_PHASE is 0 while the ball rolls, 1 while it hangs below the parasol, 2 when it stands. Each phase has a head (callbacks, pose), a loop and a draw callback; the loop goes to another head as soon as the phase changes. ParasolEndTest runs in every loop. When the ability or the shot is over, it shows the plain ball and creates a loose parasol (task $34), which disappears in three pictures.

If the ball falls out of the course in phase 1, the ability ends at once: the ball falls with rolling gravity and turns every 6 frames, still with the parasol.

Task $34 with TASK_WORD_B = 0 is something else: the parasol over the ball when the ability is announced.

## Open questions

- Nothing was found that creates tasks $29 (RisingPuffTask) and $2B (SandPuffTask). They are probably left over.
- `src/decomp_shot_state.h` has three names that do not match the tasks: TASK_LANDING_STARS ($1D) is the fading of the ball's colors, TASK_STONE_FALLS ($34) the loose parasol, TASK_UFO_BEAM ($31) the UFO itself.
- ParasolLose tests PLAYER_STOPPED of the player whose turn it is, but PLAYER_MISSES without the player's offset, so always for the first player. This is in the original. With two players the first picture of the lost parasol can therefore be wrong.
- The effects from number 12 on, for which the parasol sets no pose, were not followed.
