# Scene lifter

`tools/scene_lifter` follows the game's code through the verified ROM. It has two jobs:

- **Check.** It knows every routine, its register widths, its return frame and where it waits.
  From that, `tests/test_scene_lifter.py` proves that the maintained scene units in
  `src/decomp_*.c` behave like the original and leave nothing out, and
  `recomp/code_coverage.toml` counts who owns each instruction.
- **Fill in.** Code that no unit owns is translated to structured C in
  `local/<name>/generated/scenes/`. Today no such code is left, and `tools/setup.py` gets only
  the index of the units from it. If a unit is taken out of `src/`, the build still works. Such
  C is generated game source: it stays private and is never committed or uploaded.

The whole game runs from C, except 13 instructions: the reset code up to its `REP #$30`, the
`JMP`, `PHP`, `REP` and `RTI` of the NMI, which depend on processor modes, and a `BRK` in a
routine that is never used. The interpreter runs those. It also finishes a routine that a frame's end interrupts, up to the
next PC where C can be entered.

## Stages

| Module | What it does |
| --- | --- |
| `rom.py` | Decodes instructions of the verified image. |
| `ownership.py` | Reads which code hand-written units recover: the `KdcRoutine` tables in `src/`, the ranges in `tests/decomp_guest_units_test.c`, `decompilation.toml` and the `hle_func` rows. |
| `code_map.py` | Follows control flow from the task table, calls, jump tables, callbacks and `recomp/scene_entries.txt`, with the register widths of each instruction. |
| `routines.py` | Divides the unowned instructions into routines and finds those that wait or leave through a pointer. |
| `structure.py` | Writes one routine as C. |
| `emit.py` | Writes the files, their tables of entry points and the index of all scene units. |

`src/decomp_65816.h` and `src/decomp_scene_ops.h` hold the helpers that the C uses.
`src/scene_entries.c` registers every routine and resume point as a recovered entry.

A routine that waits cannot return to its C caller: another task runs, or the frame ends,
first. Its caller pushes the original return frame, hands over to the interpreter
(`JSL_AWAY`, `SLEEP`, `SHOW_FRAME`) and is entered again at the return address, a `case`
label in `GUEST_RESUMABLE`.

A row of a `KdcRoutine` table states what the interpreter needs to enter the C and to go on
behind it:

- **The frame size:** the bytes that the return pops, 2 for `RTS` and 3 for `RTL`. If the C
  ends in a hand-written unit, this is that unit's size. 0 means that the C never returns:
  it always leaves for the interpreter first. The lifter stops if it cannot tell the size,
  or if a row in `src/` states another one.
- **The status:** M and X as they are at the routine's top. A resume point where one of them
  is set has its own, `WITH_STATUS(pc, status)`. An entry reached in another state declines,
  and the interpreter runs the original.

## Commands

```bash
python -m tools.scene_lifter --rom "Kirby's Dream Course (USA).sfc" --out local/scenes
```

```bash
python -m tools.scene_lifter --rom "Kirby's Dream Course (USA).sfc" --coverage
```

The second updates `recomp/code_coverage.toml`, which the progress report reads. It holds
counts only. Run it, and then `tools/build_decompilation_progress.py`, after moving code to
a hand-written unit.

## Turning lifted code into a unit

1. Generate the C and pick routines that belong together.
2. Write `src/decomp_<unit>.c` from them. Name routines, memory and constants that the
   evidence supports, explain what is not obvious, and document the unit. Replace
   instruction sequences by what they compute only where the exact timing survives.
   `python tools/check_readability.py` lists what still needs a name; see
   [reading-recovered-code.md](reading-recovered-code.md).
3. End the file with the `KdcRoutine` table of its routines, `kdc_<unit>_routines`, in the
   format of the generated files. `CMakeLists.txt` finds the file by
   that table. Declare what other files call in `src/decomp_course_scenes.h`.
4. Remove the routines' names from `recomp/scene_names.toml`, add rows to
   `decompilation.toml`, and update the coverage and the report.

The lifter reads the tables. It writes no C for those routines, calls them by their names
and registers their entries, but still follows their code. So the test below compares a
maintained scene unit with the original like lifted code, and it also fails if a table lists
an address that is not code.

All scene units were made this way. A private script drafted them from the lifted C with the
names, notes, comments and constants that were written for each routine, and folded repeated
stores into loops. The files are now the source; nothing generates them again.

`src/decomp_scene_memory.h` names the memory that many scene units share. What one unit owns
is named in that unit. The words `TASK_WORD_A` to `TASK_WORD_J` belong to the running task,
and the comments of a unit say what they hold.

`src/decomp_task_services.c` is special: the game copies those routines to RAM, so its table
lists them once for every bank that calls them.

## Scene units by topic

Each unit `<name>` is `src/decomp_<name>.c`. Its page tells what the code does, how sure the
names are and what is still open.

| Page | Units |
| --- | --- |
| [The actor engine](actor-engine.md) | `actor_engine` |
| [The award ceremony](award-ceremony.md) | `award_ceremony` |
| [Sounds and marks that accompany a ball](ball-effects.md) | `ball_effects` |
| [Ball picture and the end of a shot](ball-picture.md) | `ball_picture` |
| [Kirby's pictures by direction, and the script calls of the ball](ball-pictures-by-direction.md) | `ball_script_calls`, `kirby_pictures` |
| [The warning screen at reset](boot-warning.md) | `copy_warning` |
| [Tasks that animate colors](color-tasks.md) | `color_tasks` |
| [Actors of a course: tasks of bank $84, $BA95-$FFFF](course-actors.md) | `ball_marks`, `cup_scene`, `gordos`, `hole_in_one`, `kracko`, `scenery_animation`, `sky_switch`, `title_sprites` |
| [The foes on the course](course-foes.md) | `course_foes` |
| [The course introduction](course-introduction.md) | `course_intro`, `intro_actors`, `intro_solo_a`, `intro_solo_b`, `intro_versus_first`, `intro_versus_second` |
| [The course map](course-map.md) | `course_map`, `course_map_actors` |
| [Entering a hole and building its objects](course-setup.md) | `course_entry` |
| [The dances of the award ceremony](dances.md) | `award_dance`, `award_scene`, `award_tie_dance` |
| [The ending scenes](ending-scenes.md) | `ending_scenes` |
| [The way back after a fall](fall-return.md) | `fall_return` |
| [Pictures of the save files and their editor](file-pictures.md) | `file_pictures`, `picture_editor` |
| [The final battle](final-battle.md) | `battle_boss`, `battle_minions`, `final_battle` |
| [Game over: the title and the choice](game-over.md) | `game_over_choice`, `game_over_scenes` |
| [Graphics and palette sets](graphics-sets.md) | `graphics_sets`, `palette_sets` |
| [From reset to the end of a course](hole-flow.md) | `camera_follow`, `game_flow`, `hole_setup` |
| [A lost life, and bubbles](last-breath-and-bubbles.md) | `last_breath_and_bubbles` |
| [Lesson texts, and the return of a lost ball](lesson-script.md) | `ball_return`, `lesson_script` |
| [Lessons and MAP SELECT](lessons-and-map-select.md) | `map_select` |
| [Title screen, menus and course select](menus.md) | `course_result_message`, `match_course_select`, `menu_window`, `mode_menu` |
| [Order and handicap screen, recorded demos](order-and-demo.md) | `demo_playback`, `order_handicap` |
| [The Order Roll](order-roll.md) | `order_roll` |
| [The second check of the program](save-check.md) | `award_code_check` |
| [Save files, score records and their screens](save-files.md) | `file_screen`, `file_window`, `save_files`, `score_records` |
| [The end of a hole: cup scene, score card, game over](score-cards.md) | `cup_camera`, `game_over`, `score_card` |
| [Frames, screens and task helpers](screen-and-tasks.md) | `background_work`, `engine_entries`, `screen_services`, `task_helpers`, `task_services` |
| [The shot, abilities and reactions](shot-and-abilities.md) | `abilities`, `reactions`, `shot` |
| [Effects of a shot, the UFO and the parasol](shot-effects.md) | `ability_effects`, `impact_effects`, `ufo_and_parasol` |
| [The shot panel, the shot number and the status bar](shot-panel-and-status-bar.md) | `shot_panel`, `status_bar` |
| [Special floors](special-floors.md) | `course_objects` |
| [The ride on a star](star-ride.md) | `ready_sign`, `star_ride` |
| [The contents of the status bar](status-numbers.md) | `status_numbers` |
| [Unused code](unused-code.md) | `unused_code` |
| [Stars at warps and boosters](warp-and-booster-effects.md) | `warp_and_booster_effects` |

## Evidence

`tests/test_scene_lifter.py` lifts the ROM, compiles the C and runs it against the
original bytes on `interp816`, from random machines that start at every routine and resume
point. Registers, flags, CPU cycles and master clocks must agree before every instruction,
and memory and hardware writes at the end. Branches go random ways and calls that leave the
lifted code return random registers, so the test reaches every lifted instruction and fails
if one is missed.

The C is entered through the entries that `src/scene_entries.c` installs. When it returns,
the frame size has to lead to the PC at which the original continues. Where the C ends in a
hand-written unit, the target must be the original's too, and the original runs on to its
return to check the size. `tests/scene_arrivals_test.c` runs a few of these cases on the
framework's real interpreter bridge with all units, once for every instruction at which a
frame's deadline can interrupt them.

What it does not show:

- Reads of hardware registers return the same random values to both sides, so the sound
  chip's answers are not compared here. The test does require the SPC to have run up to the
  start of an instruction that writes one of its ports. Compare whole runs with
  `KDC_FRAME_LOG` (CPU clocks, registers and position after each frame) and
  `SNESRECOMP_LLE_BOUNCE=0`, which interprets everything. Include a game that is restarted
  in the same process: `test_editor_shared_two_enemy_hole` in `tests/test_practice.py`.
- Code that nothing reaches statically and `recomp/scene_entries.txt` does not list would
  stay interpreted. Recorded runs of all courses, both player modes and the attract mode
  executed no such code.
