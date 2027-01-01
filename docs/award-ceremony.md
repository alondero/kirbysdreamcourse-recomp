# The award ceremony

Code: `src/decomp_award_ceremony.c` (the actors), `src/decomp_award_scene.c` (the stage that starts them).
The dance steps are in bank `$83`, from `$83:DFFE`.
With solid shapes on, [stage-actors.md](stage-actors.md) tells how they are drawn.

## Order of events

1. The scene makes one star (task `$8E`) per player. Kirby's face shows in its window. It stands for ten
   frames and rises at 1.75 pixels a frame.
2. Above line `$20` a star bursts: `STAR_GONE` goes up by one, player 1's star makes the shower of 15
   sparks (task `$8A`, then `$8B` for each), and every star makes its player's Kirby (task `$94` or `$95`).
3. Kirby falls to the stage in a roll. How far he drifts depends on `MATCH_LEAD`: the winner to the middle,
   both players of a tie to places beside it, the loser only a short way from the edge. When the winner
   lands, task `$92` writes the scores on the screen.
4. One player with a new medal (`COURSE_NEWS` bit 0): the medal (task `$97`) spins down and bursts, glints
   appear on the medal of the stage, and Kirby jumps for joy.
5. The winner splits into three dancers, after a tie each Kirby into two. A new dancer whirls as a star with
   two others (task `$96`), four more stars burst, and he stands in his place.
6. After 60 frames the left dancer raises `AWARD_DANCE_STATE`; ten frames later the music starts. Each
   dancer runs the dance of the course, then its finale. The last step makes the state negative and the
   scene ends. The loser stays on his head at the back and kicks now and then.

## Clone numbers

| Clone | Actor |
| --- | --- |
| 0 | Kirby who falls in; the middle dancer after a win |
| 1 | his shadow |
| 2 / 3 | dancer to the right / left |
| 4 / 5 | their shadows |

Player 2's type `$95` has only the clones 0 to 3: the shadows 4 and 5 are always of type `$94`.

## State of a dancer

- `$531C`: player word (0 or 2); for a shadow the task of its dancer.
- `$539C`: the way he faces, added to the picture word; for the first shadow the line of the floor.
- `$541C`: not zero when the shadow may follow its own list.
- `$579C`: number of the dancer, 0 to 3. It selects a place for pictures in video memory
  (`DANCER_PICTURE_PLAYERS`), so that four Kirbys can have different pictures at once.
- `$641C`/`$649C`: return address of a task subroutine. `SetTaskReturn`, a jump, and `JML ($1EDE)` at the end
  of the subroutine are the call and the return.

## Dances

`AWARD_COURSE` is twice the number of the dance: the course, plus 8 for two players. Every actor has two
tables of 24-bit addresses with 12 entries, one for the dance and one for the finale. A tie takes one fixed
dance for each actor instead. A shadow has a list of moves of its own that must match the dancer's: nothing
couples them while they dance except one meeting before the finale, where the shadow takes its dancer's place.

## Pictures

`AwardPoseSet` takes a picture set and a word with the picture in the high byte and the facing in the
low byte. The dances call the short routines from `$85:CDD1` on, one per set: standing, rolling, single
poses, walking and others.

## Notes

- Every star that bursts runs the check at `$87:8000`. When it fails, it wipes the save memory and halts.
- A dance number of 12 or more would hang the game: the bounds checks loop for ever.

## Open questions

- What the background layer shows that the burst moves to its place (`$8A` = 0, `$8C` = `$100`).
- `$17F9` selects the place of the pictures in the service at `$87:DA0C`. Only 0 to 6 are used here.
