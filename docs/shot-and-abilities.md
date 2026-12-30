# The shot, abilities and reactions

Three units run a shot from the launch until both balls lie still:

| Unit | Code | Content |
| --- | --- | --- |
| `src/decomp_shot.c` | `$82:BFBC-$82:C851`, `$82:E1EE`, `$82:F399-$82:F4FC` | the loop, contact between balls, a lost life, return after a fall |
| `src/decomp_abilities.c` | `$82:C875-$82:DB74` | the ten abilities and the bounce buttons |
| `src/decomp_reactions.c` | `$82:DB79-$82:E1ED` | what an ability does to the other ball |

`src/decomp_scene_memory.h` names the memory they share, `src/decomp_shot_state.h` the abilities, poses and
tasks. The physics of a step is in
[game-core.md](game-core.md), the floors in [special-floors.md](special-floors.md).

## One frame

`ShotRun` handles player 1's ball and then player 2's; a ball that lies still is skipped.
For each: load its record, one physics step, `AbilityUpdate`, `ReactionUpdate`, camera,
shadow and occlusion, `CheckAbilityActivation`, energy loss for a fall, store the record,
and start a reaction that a foe asked for. Then `BallsContact` tests the balls against each
other and the frame is shown.

## Effects

The same words hold an ability (1 to 10) or a reaction (12 to 21) of a ball. 11 is unused.

| Ability | Start and updates | Behavior in the code |
| --- | --- | --- |
| 1 stone | `Stone…` | Stops in the air and drops, slides on slopes. |
| 2 parasol | `Parasol…` | Half speed, sinks at an even rate, left and right steer. Closed near the ground. |
| 3 fireball | `Fireball…` | A fixed speed, then slows down. A wall ends it with a hop. |
| 4 needle | `Needle…` | Sticks where it touches the ground. Belts still carry it. |
| 5 tornado | `Tornado…` | A hop and an even speed, left and right curve it, bounces off walls. |
| 6 wheel | `Wheel…` | An even speed on the ground, slower on a current, crashes at a wall. |
| 7 spark | `Spark…` | Leaves the ball's motion alone. |
| 8 hi-jump | `HiJump…` | A new launch at 65 degrees. |
| 9 freeze | `Freeze…` | Freezes the water; ends when both balls lie still. |
| 10 UFO | `Ufo…` | Level flight for a limited time, turns by right angles. B ends it. |

`$80:DC1F` gives each ability its gravity.

| Reaction | Cause | Behavior in the code |
| --- | --- | --- |
| 12 burnt, 15 shocked | fireball, spark | Thrown up, lies for 40 frames after landing. |
| 13 whirled | tornado | Thrown highest. |
| 14 run over | wheel | Lies there. |
| 16 frozen | freeze | A small hop, then slides as a block of ice. |
| 17 flattened | stone from the air | Lies under the stone until that leaps off. |
| 18 | none | Nothing sets it. |
| 19 flung | a foe | Thrown along its heading. |
| 20 knocked | a ball without ability; a rolling stone | Shows the hit only. |
| 21 iced in | the water around it froze | Waits for the thaw. |

`$80:DF29` and `$80:DF55` give the reaction to an ability in the air and on the ground.

## Buttons during a shot

B starts the ability of the player on turn. `BounceControl` reads A and Y for the next
bounce: A adds 39/256 of the velocity, Y takes 25/256 away. A press counts for 15 frames in
the air or 3 on the ground, and another needs 22 frames. A ball above a speed limit ignores
both.

## Contact

Balls that touch at the start do not collide until they have parted. On contact the
collision routine gives both a new velocity. Three tables with a row for each effect of the
one ball and a byte for each effect of the other then choose who loses energy
(`ContactDamage`), what the ball on turn does and what the waiting ball does. Without an
ability on either side, the players exchange the abilities they hold.

## Oddities of the original

The units keep these:

- `NeedleStart` stores the floor's level into the ball's height fraction (`$82:CAD2`).
- `UfoFlies` subtracts the floor's fraction where its level belongs (`$82:D257`).
- `ContactStars` asks twice whether player 1's ball is under water (`$82:C349`), probably
  meant to ask for both balls.
- `BothStopped` starts with two tests without effect.

## Evidence

Names come from the code, from watching runs and from the ability numbers that the earlier
units and the computer player already use. `tests/test_scene_lifter.py` compares every
instruction with the original. That proves the behavior of the C, not the wording of a
comment.
