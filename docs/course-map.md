# The course map

The screen on which the player chooses a course. `src/decomp_course_map.c` has the screen,
`src/decomp_course_map_actors.c` the tasks that move on it. With solid shapes
Kirby, the sky and the panel are painted by the host: `docs/front-scenes.md`.

## Order of events

`CourseMapRun` is reached from the course select state (`$83:D518`).

1. `CourseMapSetup` loads everything and draws the scenery of each open course into the map.
2. The entrance depends on the save and on what the last course brought (`COURSE_NEWS`, `$EC4B`):

| Case | Test | Clone of Kirby's task |
| --- | --- | --- |
| map never seen | save flag | 2: flies in, course 1 grows, he leaves for it at once |
| last course opened | bit 2 | 3: watches it appear, then jumps there |
| next course opened | bit 1 | 0: jumps there, its scenery grows |
| nothing new | | 1: hops and waits |

   Bit 0 shows the new medal, in any case but the first.
3. Up goes to the next open course, Down to the previous one. Start or A plays, B returns to the menu and
   resets energy and lives.
4. The result is `COURSE` (8 more for the extra courses) and `COURSE_NOT_CHOSEN`.

The number 8 in `COURSE_MAP_COURSE` is the last course, the [final battle](final-battle.md).

## How screen and tasks work together

`CourseMapWait` counts `COURSE_MAP_BUSY` up and runs frames until a task clears it. Kirby never moves on the
screen between neighboring courses: the journey task moves, and its place is the scroll goal of the map. The scenery task
animates tiles and colors.

| Task | Number |
| --- | --- |
| scenery | `$9B` |
| puff where a course grows | `$9C` |
| last course: appears, stands | `$9D`, `$9E` |
| medal: old, flash, new | `$9F`, `$A0`, `$A1` |
| Kirby, his shadow | `$A2`, `$A8` |
| bursts, stars, trail | `$A3`-`$A6` |
| journey | `$A7` |

## The map

Two layers of tile numbers lie at `$7F:0000` and `$7F:5000`, each in pages of 32 by 32 tiles, three pages to a row. Backgrounds 1
and 2 hold only the part around the screen. `CourseMapScrollDraw` copies every row and column that comes
into sight: one column of 32 tiles or two half rows, for both layers.

A list of scenery steps starts with column, row, width and height of a block. Pairs of a picture and a
number of frames follow. Picture 0 clears the block, `$0FFF` ends the list. A course that is open already
has a list with only its last picture.

The sky is background 3. A table for HDMA has one entry for each line with a vertical scroll of its own;
all entries move half a pixel a frame. From line 175 on one entry without scroll shows the panel.

## Open questions

- The jumps to a new course at `$83:8C2B`-`$83:8E20` are reached through the pointers at `$83:82F1`
  and have not been lifted. They are not in `recomp/scene_entries.txt` either. The entries are `$83:8C2B`,
  `$83:8C6B`, `$83:8CF7`, `$83:8D8A` and `$83:8DED`.
- The first call of `CourseMapRowBeginBack` has no effect: the next calls write the same words.
