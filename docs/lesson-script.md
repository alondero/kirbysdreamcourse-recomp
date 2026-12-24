# Lesson texts, and the return of a lost ball

Two small files of bank `$83`.

## Texts of a lesson, `src/decomp_lesson_script.c`

The list of lessons and the windows are in `src/decomp_map_select.c`
([lessons-and-map-select.md](lessons-and-map-select.md)). Here are the cursor of that list and the task that brings up the
texts while a recorded lesson plays.

`$88:D8EC` has a long address for each lesson. It points to words:

| Word | Meaning |
| --- | --- |
| first | frames until the first text |
| others | address of a text in the same bank |
| zero | end |

A text starts with two words: how long it stays, and the frames until the next text. Zero in the second word
puts the next text into the same group. The characters follow.

`LessonScriptTask` waits until `HOLE_OPENED` is set, then collects a group: address, bank and time of each text,
and `$FFFF` behind the last. If no button of the first pad is down it sets `TEXT_WANTED`. `LessonText`
then stops the game and shows the windows. While the texts are up the status bar is off and palette
set 10 is loaded; `LessonScriptEnd` brings back the bar and set 9.

## Return of a lost ball, `src/decomp_ball_return.c`

`BallReturnRun` is called with a player word when a ball has left the course (`$80:C766`, `$80:F293`
and `SingleHolePlay`).

1. The ball stops, loses its effect and is not drawn.
2. If its last place lies in the cup, it takes the place of the camera's goal instead.
3. The camera moves there. A single player loses a life.
4. Tasks `$AA` and `$AC` (`src/decomp_fall_return.c`) fly in with Kirby and drop him.
5. When `RETURN_DONE` is set the ball is drawn again and the status bar goes away.

## Open question

- Why the second word of a group's last text is the wait, while that of the others is always zero, is
  only clear from the code; no lesson was checked entry by entry.
