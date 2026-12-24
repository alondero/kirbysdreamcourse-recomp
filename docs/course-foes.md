# The foes on the course

`src/decomp_course_foes.c`, bank $85 from $90AD to $9A63. `src/decomp_course_objects.c` creates one task $49 for each foe object of a hole, and one task $77 for the colors that all foes share.

## Life of a foe

1. **Start.** The creator has set FOE_KIND (0 to 23), FOE_CELL_SHAPE and FOE_HEIGHT. The task keeps its place for the cup, moves up or down for a slope, shows the first layout of its kind and waits FOE_ART_NUMBER frames. Because of that wait, the kinds change their pictures on different frames.
2. **Rise.** A foe with a height waits until the READY sign is gone. On the screen it rises half a pixel a frame, off the screen it is up at once. SHOT_HOLD counts the foes that still rise.
3. **Idle.** The update of its kind animates it; the task looks at TASK_WORD_C and TASK_WORD_E once a frame.
4. **Star.** The shot code writes the player to TASK_WORD_A and a negative number to TASK_WORD_E. The foe becomes a spinning star of that player. A later hit comes the same way and changes the owner.
5. **Cup.** The last foe does not become a star. TASK_WORD_C = 1 hides it, with only its shadow left, while the cup scene runs. Any other value makes it the cup, in one of three shapes (CUP_SHAPE), at its first place on the ground.

While SCENE_HOLD_B is set, idle foes show only their shadow and stars stand still.

## Shared pictures

Foes of one kind share their tiles in video memory. FOE_IMAGES_QUEUED has a byte for each kind. The first foe of a kind that reaches a new step in a frame queues the two uploads and sets the byte; the others find it set.

Most kinds have four steps. FOE_STEP_LISTS points to pairs of bytes (layout, frames), FOE_IMAGE_LISTS to pairs of words (the sources of the two uploads). Kinds 0, 8, 9 and 12 have updates of their own with 5, 4, 4 and 8 steps. The upload records of kind k are at $154D + 16 k; only the two source addresses in them change.

## The star

The larger part of the ball's speed gives a level from 0 (fast) to 4. The star turns at that level, then goes one level slower, up to 6. Levels are times for one of eight pictures. FoeStarSpinDirection chooses the direction from the quarter of the cell the ball is in and the direction it moves. The clone words are used for other things here: TASK_CLONE_PARENT is the direction, TASK_CLONE_NUMBER the owner, 2 for none.

STAR_COLORS_SWAPPED alternates while all stars change their owner; the star then shows the other player's color.

## Open questions

- In the test whether a rising foe is on the screen, a place 1 to 3 pixels above the top edge repeats the test without giving up the frame. The view does not move meanwhile, so the game would probably hang. It is the same in the ROM; no hole was looked for where it can happen.
- The table of kinds has 24 entries, but the updates of the last ones have no lists. No foe seems to use them.
- Which enemy a kind number is was not matched here.
