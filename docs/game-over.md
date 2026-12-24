# Game over: the title and the choice

`src/decomp_game_over.c` shows three screens: the title, the score cards, and the choice between Continue and Quit. This page is about the tasks on the first and the last one, in `src/decomp_game_over_choice.c` ($85:9A68 to $A1F0) and `src/decomp_game_over_scenes.c` ($85:A225 to $AD9A).

## The title

- Task $B1 cycles two groups of three colors, one step in 16 frames and one in 12.
- Task $B0 ends the title after 600 frames by setting GAME_OVER_STATE. Once a second it creates a shooting star (task $B2) with an even chance. The star leaves trail pieces (task $B3).

## The choice

GAME_OVER_STATE is $FFFF while the player chooses, 0 when the choice is made and 1 when the screen may end. Four tasks start with the screen:

| Task | Part |
| --- | --- |
| $B4 | the cursor; also starts what comes after the choice |
| $B5 | a still picture at the right |
| $B8 | the character on the ground, probably asleep |
| $B9 | small pictures (task $BA) that rise from the character |

Select, Up and Down change GAME_OVER_CHOICE (0 continue, 1 quit), A takes it. After a failed ROM check (ROM_CHECK) only Quit is possible. The chosen row flashes (task $B7), half a second passes, and task $BB starts with clone number 0 or 3. From then on A ends the scene early.

## The closing scenes

All parts are clones of task $BB; the clone number picks the routine.

**Continue.** GAME_OVER_SLEEP becomes 0, which ends the character of task $B8 and its small pictures. Clone 1 is the character in motion: it leaps, falls out of view and comes back on the star. Clone 2 is the star, which flies curves over the screen and ends the scene. Clones 17 to 20 are sparks. The burst (tasks $BC and $BD) marks the moment when the two meet.

**Quit.** Clone 4 is a figure with the cursor's layouts. It leaves its row, shakes, trembles and waits. Clone 6 comes down from the top after 403 frames and drops after some more; its landing sets GAME_OVER_FALL to 0. Then the update of task $B4 moves the background picture down by 8 pixels a frame. Just before it lands GAME_OVER_SLEEP becomes 0 and the character disappears; when it lands GAME_OVER_FALL becomes 1, and the dust (clones 7 and 21) and six sparks (11 to 16) start. After about 15 seconds clone 10 makes GAME_OVER_SLEEP negative again and plays the sleep sound until the end. Clone 4 ends the scene.

The parts do not wait for each other apart from the landing. Everything else fits together by counted frames.

## State

| Address | Name | Meaning |
| --- | --- | --- |
| $ECE3 | GAME_OVER_STATE | see above |
| $6980 | GAME_OVER_CHOICE | 0 continue, 1 quit; the caller of the game over reads it |
| $6982 | GAME_OVER_LAST_CHOICE | choice of the frame before; later a loop counter |
| $6984 | GAME_OVER_SLEEP | negative while the character sleeps |
| $6986 | GAME_OVER_STAR_TASK | task of the star |
| $6988 | GAME_OVER_FALL | $FFFF not yet, 0 falling, 1 landed |

## Open questions

The figures were read from the code and not checked on the screen. What the cursor's figure, the falling thing of clone 6 and the still pictures of tasks $B5 and $B6 show is therefore unknown, and "asleep" is a guess from the rhythm, the rising pictures and the sound.
