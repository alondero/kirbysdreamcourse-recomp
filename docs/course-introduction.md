# The course introduction

Before the first hole of a course the game shows a short scene: Kirby, the course's foes
and its special features, with the name of the course. All of it is C lifted from bank `$86`.
With solid shapes on, [stage-actors.md](stage-actors.md) tells how it is drawn.

| File | Contents |
| --- | --- |
| `src/decomp_course_intro.c` | loading, title, main loop, shadows, region message |
| `src/decomp_intro_actors.c` | foes, Gordos, Whispy Woods, Kracko, King Dedede, small effects |
| `src/decomp_intro_solo_a.c` | the first Kirby in solo courses 3, 4, 7 and 8 |
| `src/decomp_intro_solo_b.c` | solo courses 1, 2, 5 and 6, and the start of the abilities |
| `src/decomp_intro_versus_first.c` | the first Kirby in the two-player courses |
| `src/decomp_intro_versus_second.c` | the second Kirby in the two-player courses |

## Order of events

1. `CourseIntroLoad` decodes the tiles, sets the screen and marks the scene as running.
2. `CourseIntroRun` writes the title (solo only) and builds the foes from the list of the
   course, through `IntroFoesBuild` in `src/decomp_course_objects.c`.
3. It starts the first Kirby. His task jumps to the scene of `COURSE` and starts all others.
4. The loop runs until `INTRO_DONE` is set or a button of `INTRO_SKIP_BUTTONS` is pressed.
5. Fade out. The caller, `KdcFlowCourseIntro`, goes on with the hole.

`COURSE` 0-7 are the solo courses and 16-19 the two-player courses. 8-15 and 24-31 (the extra
courses) repeat the same scenes. 20-23 have entries in the tables but no known use.

## Solo scenes

| Course | What Kirby does |
| --- | --- |
| 1 | high jump onto the foe, then floats down with a parasol |
| 2 | meets Kracko and takes the spark while the screen scrolls |
| 3 | watches a small object in the air and jumps after it |
| 4 | crosses twice as a tornado and ends dizzy |
| 5 | hops, is hit by a Gordo and sticks in the ground |
| 6 | crosses twice as a fireball |
| 7 | falls into the cup and comes back as a UFO |
| 8 | meets King Dedede |

In the two-player scenes the Kirbys show the fireball and the needles (1), roll and enter the
cup (2), show the wheel (3) and the stone (4).

## How a scene is written

A scene is one long task: upload a pose, choose its layout, set a movement, sleep, and go on.
Nothing is simulated. The Kirbys, the shadows and the foes each count their own frames, so
they meet only because their waits add up. The shadow scripts repeat Kirby's track without
his height.

- Parts used more than once (the spins of the tornado, the bounces of course 2) are called
  by `SetTaskReturn` and return through `TASK_RETURN_PC`.
- `TASK_LOOPS` and `TASK_LOOPS_A` count repeats. A task with nothing left to do sleeps for
  `$7FFF` frames and starts that sleep again.
- To get an ability, `IntroAbilityStart` plays the star, the palette flashes three times, and
  the round Kirby and the new shape alternate. The effects are those of the real game.
  `IntroAbilityUpdate` gives them Kirby's place as if he were the ball.
- Kirby hits the last foe by setting its `TASK_WORD_E`. The foe then becomes the cup, with
  the same tasks as in a hole. Other foes are knocked away through their `TASK_WORD_A`.

## Data

- `$86:FE75`: for each course, a pointer to its foes: kind and variant, frames, X, Y; ended by `$FFFF`.
- `$86:93B0`, `$86:C499`, `$86:F1B7`, `$86:BBEA`: scene, second Kirby, shadow and rider by `COURSE`.
- Upload lists: flag, size, source, video memory address; ended by `$FF`. One list is one pose.
- `$86:88B2`: Whispy's faces: picture, frames, next step.
- `$86:8E1A`: three paths of 12 points for the specks of solo course 3.

## Other finds

- Task `$C4` is the logo of the game in the corner. It is the only actor outside the framed picture: everything else
  is cut off at its edges, which are at 24 and 232 across and at 23 and 159 down.
- The small object of solo course 3 is the dots and the arrow of the aim.
- Task `$4B` shows nothing. Its sprites have the lowest priority and come first, so they hide the Kirby behind them: that is how he sinks into the cup.

- `$86:8000` shows the message for a console of the wrong region. Only reset jumps to it.
- `IntroRiderFallsOff` is the entry of all courses that never create a rider: probably unused.
- Entries 0-15 of the second Kirby's table lead back to its own start; no solo scene creates him.

## Open questions

- The flickering shapes and colors of the second Kirby in the first and third scene.
- Names of poses come from sprites drawn from the ROM, not from a comparison with the running game.
