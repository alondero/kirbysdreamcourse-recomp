# The Order Roll

`src/decomp_order_roll.c`. The screen itself is in bank `$83`; it goes on to the Handicap Grid.

## The three actors

| Type | Routine | Part |
| --- | --- | --- |
| `$0B` | `OrderDie` | one die for each player, word B = 0 or 2 |
| `$0C` | `OrderRollPrompt` | the blinking text and the sound of the roll |
| `$0A` | `OrderRollFigures` | the pictures of both players |

## State

- `DIE_RESULT` (`$ECF5`, `$ECF7`): negative before the roll, zero or more to start it, then the face from 1 to 6.
- `DICE_ROLLING` (`$ECF3`): the number of dice that have not stopped.
- `FIRST_PLAYER` (`$6A58`): negative until the screen has compared the faces, then 0 or 1.

## A round

1. The screen sets the results to zero and `DICE_ROLLING` to 2.
2. Each die turns through 24 pictures, one every 2 frames. It cannot be stopped for a random time of at least 30
   frames. The two dice take different entries of a shuffled list of times.
3. A or Start on the player's own pad stops his die; after 300 more frames it stops by itself.
4. Every fourth picture is a whole face. The die turns on to the next one, so the button selects the face by its timing.
   Of these six pictures, numbers 0, 12, 4, 16, 8 and 20 are the faces 1 to 6.
5. When both have stopped, the prompt compares them. Different faces: the text goes, the task ends. Equal
   faces: the text for a tie stays and the task ends as well; the screen starts another round.
6. `FIRST_PLAYER` makes the figures change through three pictures to a winner and a loser.

## Notes on the code

- `OrderRollPrompt` tests for a tie after each half second of its blinking. The test at `$84:96C1` is a subroutine
  within the task: the task stores a return address in `$641C`/`$649C`, jumps to it, and the test jumps back
  through `$DE`/`$E0`.
- Its callback runs in every frame and removes the text as soon as the faces are known to differ.

## Open question

- The words of the two texts are uploads and were not decoded.
