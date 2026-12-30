# From reset to the end of a course

`src/decomp_game_flow.c` is the main program, `src/decomp_hole_setup.c` prepares holes and turns, and
`src/decomp_camera_follow.c` moves the camera behind a ball. Small steps between them are in
`src/decomp_course_flow.c`.

## Before a course

1. `ResetHandler`: clear memory, test the save memory and the console's region, compare the check words that tell a soft
   reset from power-on, start the sound driver, show the first logo.
2. `MenuContextSave` saves two contexts. A long jump to `$16D9` restarts the game, one to `$16CF` returns to the title.
3. `TitleChoiceRun`: dance, lesson, demo or new game. Demos and lessons play a recording on a hole (`DemoHoleStart`).
4. `GameStart` resets the players; one player then chooses a file.
5. `CourseChooseAndStart` saves the context `$16E3`, then: course selection, order and handicap for two players,
   intro of the course. The eighth place on one player's map is the final battle.

## A hole

`HoleSetup` (state and floor), `HoleGraphicsLoad`, `HoleBallsPlace`, `HoleObjectsBuild` and `HoleViewOpen`, in this
order. Then `HoleRun` repeats:

1. Show the hole. One player: bring back a fallen ball. Two players: `TurnStart` decides whether the player on turn
   can play; carry clear gives the turn to the other.
2. `TurnCountAndPrepare` counts the shot, resets the ball's physics and aims at the cup.
3. `TurnAimOpen`, the aiming, and the task of the power meter. Its word is 0 while busy, positive when the shot goes,
   negative when it was cancelled.
4. Save the return points, `ShotBallPrepare`, and run the shot.
5. A ball in the cup ends the hole. A ball off the course goes back to its return point; one player loses all energy
   and a life. No energy costs a life for one player and a turn for two. [Casual mode](casual-rules.md) can
   keep the last of both.

`HoleFinished` shows the cup, stores the score in the file, counts rewards (`HoleRewardsCount`) and loads the next
hole. After the eighth come the card with the total, the ceremony and the records.

## State worth knowing

- `TURN` is 0 or 1; `TURN_PLAYER` is twice that, the offset into words per player. `WAITING_INDEX` and `WAITING_PLAYER`
  are the same for the player who waits.
- `PLAYER_SHOT_NUMBER` starts at 1 and counts up when a turn begins, so 2 in the cup means a hole in one.
- `PLAYER_FELL_OUT`: bit 15 before the first shot, bit 0 after falling off.
- `LIVES` holds the lives left after the current one. Energy: at most 4 for one player, 6 for two.
- `ROM_CHECK` not 0 means that a check of the program failed. Then there are no rewards, energy comes back slowly,
  and the game over erases the save memory.

## The camera

`CameraFollowBall` follows the ball of the player on turn, or the other one if only that moves. State per ball: 0 not
moving yet, 1 approaching by at most 4 pixels per frame, 2 locked. In both, the camera trails the motion by up to 24
times the distance of a frame, at most `$70` across and `$60` down, and eases to it.

## The NMI

While `FRAME_NOT_DONE` is set the NMI uploads nothing. Otherwise: sprites, colors, tiles, callback, fade, scroll,
HDMA, pads, then it swaps the two upload buffers. The sound timers run in every frame.

## Open questions

- `$EDEF` suppresses the DEMO sign; nothing that writes it was found.
- `$DA44` gets a default value with the ball's physics; no reader was found.
