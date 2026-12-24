# The actor engine

`src/decomp_actor_engine.c` ($80:933C-$80:9F0B) runs small scripts that move and draw actors. The course uses it for
the balls and their shadows: slots 0 and 2 are the balls, 4 and 6 the shadows. The pictures of a ball are chosen by
another engine, the picture scripts in bank `$87`; the game writes place, pose and drawing order into the actor.

## Data

- 16 actors in one linked list of active and one of free slots. Slots and links are even; negative ends a list.
- 32 threads. Each actor has a list of them, at least one. A thread has a script address, a delay, a result word
  and a stack of 16 bytes for loops and calls.
- An actor has a place in X, Y and Z, a velocity in each (word and fraction), a pose, a drawing order, a table of
  pictures, four variables, and callbacks to move, to place on the screen, to update and to draw.
- Four backgrounds have a place and a velocity too. The default background callback returns at once, and the code
  behind it is never reached, so they stay still.

## Creating

`ActorCreate` takes the script number in A and the place in X and Y. Z, drawing order and the four variables are in
`$085C`-`$0867`. `ACTOR_SLOT_FIRST` and `ACTOR_SLOT_LIMIT` restrict the slots; the balls use this to get fixed ones.
The scripts are in a table of long addresses at `$80:9F0C`.

## A frame

`ActorsRun`, once per frame of a course:

1. Run the threads of every actor. A thread reads opcodes until one sets a delay.
2. Call the background callback and the frame callback.
3. For each actor: move, place, update, draw. While `SPRITES_HELD` is not negative, slots below `$14` are not drawn.

The walk through the lists keeps the successor in `ACTOR_NEXT_TO_RUN` and `THREAD_NEXT_TO_RUN`, and the routines that
free something correct it.

## Script format

An opcode below `$70` is a byte, followed by its operands. From `$70` on, bits 4-6 pick one of eight opcodes, the pose
and velocity group, and bits 0-3 are the delay after it.

| Opcodes | Group |
| --- | --- |
| `$00`, `$07`, `$09`, `$0C`, `$13` | end actor, start, halt and end threads |
| `$01`, `$02`, `$16`, `$17`, `$24` | loops |
| `$03`-`$05`, `$0A`, `$0B`, `$10`, `$11`, `$19`-`$1B` | jumps, calls, returns, conditions, tables |
| `$06`, `$21` | delays |
| `$0D`, `$0E`, `$12`, `$14`, `$15`, `$18`, `$1D`-`$20`, `$27` | memory, variables and the result word |
| `$08`, `$0F`, `$1C`, `$22`, `$23`, `$25` | callbacks and pictures |
| `$26`, `$3C`-`$40` | pose and drawing order |
| `$28`-`$30`, `$39`, `$3B`, `$41`-`$43` | place and velocity |
| `$31`-`$38`, `$3A` | backgrounds |
| `$44` | call machine code; A is the result word, in and out |

Velocities are signed 8.8 words. The change operators are 0 and, 1 or, 2 add, 3 exclusive or.

## Open questions

- The default draw callback, `$80:9E8E`, is in `src/decomp_sprite_submit.c`.
- Machine code called by a script can read more operands with `ActorScriptByte` and `ActorScriptWord`. No caller was
  found, nor one for the restart routines, `ActorPlaceFixed` and `ActorBackgroundsMove`.
- No use of more than the four actors of the course was found.
