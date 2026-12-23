# Lessons and MAP SELECT

`src/decomp_map_select.c` holds two screens of bank `$82`.

## Lessons, `$82:F5BA-$82:F902`

`LessonSelect` shows 20 recorded lessons in five columns and four rows, and a row to leave.
Start or A plays, B leaves. L and R move the cursor like left and right.

Save memory keeps the screen's state:

| Address | Content |
| --- | --- |
| `$70:1B3E` | 20 bytes, 1 for each lesson that was played |
| `$70:1B52`, `$70:1B54` | column and row of the cursor |
| `$70:1B56` | sum of the words above, XOR `$EEFE` |

A wrong sum clears all of it. The sum adds the carry of each word to the next.

`LessonText` runs in every frame of a lesson. When text is due it keeps the recorded pad
state, stops the game and shows up to four windows, each for its own time. The player's own
pad works meanwhile: B or select skip the rest, start or A do so after 45 frames.

## MAP SELECT, `$82:F903-$82:FD72`

[root-mode-menu.md](root-mode-menu.md) tells how to reach it. Four rows choose the set of
courses, the course, the hole and start. The second set of courses needs `$EAB3`.

`SingleHolePlay` then runs one hole for one player: set up, aim, shot, until the ball is in
the cup or a life is lost. It repeats the main loop at `$80:F278` without turns and
scores, and its callers save a context first, so that a player who gives up jumps back
here. `$ED9B` tells the rest of the game that a single hole is being played.
