# The end of a hole: cup scene, score card, game over

Code: `src/decomp_cup_camera.c` (camera and winner at the cup), `src/decomp_score_card.c` (the card),
`src/decomp_game_over.c` (game over and the question to continue). The star that carries the winner away is in
`docs/star-ride.md`. With solid shapes the window paints the cards: `docs/front-scenes.md`.

## Order of events after a hole

1. `CupCameraGoTo` eases the camera to a point above the cup and turns the cup's place into screen coordinates.
2. If the first shot of player 1 went in, `HoleInOneScene` shows nine letters and three fireworks under a night
   sky. Otherwise it only starts the usual music.
3. `CupSceneLeave` creates the winner's Kirby at the cup (task `$80`). When he leaves, the camera rises after him.
4. `ScoreCardAfterHole` shows the card with the new score, and the Kirbys fly past.

After the last hole of a course, `CupSceneLeaveCourse` takes the place of step 3. It waits longer, runs a
picture script, and lifts the camera at half the acceleration. `ScoreCardAfterCourse` then slides the card in
over the running scene and shows the holes one by one. The award ceremony follows (`docs/dances.md`).

## State of the cup scene

| Word | Meaning |
| --- | --- |
| `CUP_SCENE_KIND` (`$691E`) | which variant of the star runs |
| `CUP_SCENE_STEP` (`$ECC9`) | counted up by the winner's task; the camera waits for it |
| `CUP_CAMERA_SPEED` (`$ECC7`) | speed of the camera, with its fraction in `$ECC5` |
| `CUP_CAMERA_ACCELERATION` (`$ECC1`) | added to the speed in each frame |
| `CUP_CAMERA_LIMIT` (`$ECCD`) | where the camera stops |
| `WINNER_TASK` (`$ECD3`) | the task that the colors and the trail follow |

## The card

There are four ways to show it: at once with all finished holes, with one new hole, after a course hole by hole,
and from the records screen. One player sees his own scores and the best record of the course, with the pictures
of both members. Two players see both of their scores. A record comes from the save memory or, for member numbers
from `$19`, from the game's own list in the ROM.

Every number is a task (`$8C`). `ScoreNumberCreate` packs its data into three registers:

| Register | Low byte | High byte |
| --- | --- | --- |
| A | the number (12 bits) | the top four bits are the sound: 0 none, 1 hole, 2 total |
| X | x of the last digit | frames to wait |
| Y | y | 1 for the mark of a hole in one |

After its wait a number makes its sound and a flash (task `$8D`) at each digit, and its digits appear eight frames
later. The sound of the total also sets `TOTAL_SHOWN`, which lets the A button work. The routines that draw the
holes add up `TOTAL_SCORE` on the way.

## Game over

`GameOver` shows a picture, the score card (not after the final battle) and the choice to continue. The tasks
of the screens end them through `GAME_OVER_STATE` (`$ECE3`). Then the players get fresh energy: 4 for one player, 6
for each of two. The caller reads the answer in `$6980`: not zero means the title screen.

## Notes on the code

- The branch at `$83:C75B` has no effect: both ways lead to the next instruction.
- The test for a hole in one looks only at player 1's shot counter.
