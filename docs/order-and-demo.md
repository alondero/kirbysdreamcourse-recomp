# Order and handicap screen, recorded demos

Code: `src/decomp_order_handicap.c` (the screen before a match), `src/decomp_demo_playback.c` (recorded button
presses). The dice are described in `docs/order-roll.md`.

## Who starts

`OrderAndHandicapScreen` creates one die for each player and a prompt. The word `DIE_RESULT` of a player is negative
before the roll and zero while the die rolls. Then it holds the number from 1 to 6. `OrderRoll` waits until
both have stopped; the higher number is written to `FIRST_PLAYER` (`$6A58`): 0 for player 1, 1 for player 2. After
a tie the screen waits three seconds and both dice roll again.

The times for which a die cannot be stopped are shuffled into `RANDOM_ORDER` beforehand: take a random place, and if
it is free, put the next time there.

## Handicaps

A second later `HandicapMenu` takes over. The rows are power, guide, spin and EXIT; each level is 0 to 2.

- LEFT and RIGHT change the level of the player who holds the pad, in the row of the cursor. Both can do it at
  the same time.
- Only the player whose turn it is moves the cursor with UP and DOWN. It does not wrap.
- START ends in any row, A only on EXIT. B goes back; the routines report that with the carry flag.

The levels are in the words from `$ECFB` to `$ED05`, a pair for each row.

## Recorded demos

A recording has two parts:

1. One word for each address in the list at `$83:DA7C`. `DemoStart` writes them, so that a demo always starts from
   the same state: players, course, hole, random numbers, abilities, lives, energy, totals and handicaps.
2. Pairs of words: buttons and the number of frames to hold them. Zero frames end the recording.

`DemoPadRead` runs once a frame. It sets `PAD_HELD` to the buttons of the current pair and
`PAD_PRESSED` to those that were not held in the frame before.

| Word | Meaning |
| --- | --- |
| `DEMO_MODE` (`$C2`) | a recording takes the place of the pad |
| `DEMO_RUNNING` (`$C0`) | zero: the recording pauses and no button is held |
| `DEMO_FRAMES` (`$C6`) | frames left for the current pair |
| `DEMO_OFFSET` (`$C8`) | place in the recording |
| `DEMO_NEXT` (`$ECE5`) | which of the four attract demos comes next |
| `LESSON_NUMBER` (`$ED5D`) | which lesson to play |

A player can leave: in the attract demo with START, A or B on either pad, in a lesson with B or SELECT.
`DemoLeave` then jumps to the context saved at `$16CF`, which leaves the course for the title screen.

`DemoPause` clears `DEMO_RUNNING`. Its only known caller is at `$80:F49E`.

## Open question

- The recordings themselves, in bank `$88`, were not decoded.
