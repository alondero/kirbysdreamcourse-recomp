# Tasks that animate colors

`src/decomp_color_tasks.c`, with the belts and the UFO in `src/decomp_ball_effects.c`.

The game animates large areas by changing colors, not tiles. Each animation is a task that keeps its
step in its own work words, writes one or more colors into the palette in memory at `$0400`, and sets a bit of
`$A0`: 1 for colors 0-127, 2 for 128-255. The NMI uploads the marked half. All source colors are in
bank `$98`.

## On a course

The course setup starts the tasks that the hole needs (`src/decomp_course_objects.c` and `$80:C459`).

| Type | Routine | Colors | What drives it |
| --- | --- | --- | --- |
| `$6E` | `CupGlow` | `$FA`-`$FE` | time; other colors once `LESSON_END` is set |
| `$6F` | `CourseGlow` | `$7F`, `$71` | time, two scales that go back and forth |
| `$70` | `BeltColors` | `$41`-`$44` | time |
| `$71` | `WaterColors` | `$41`-`$47` | time, day or night, `WATER_OFF`, `WATER_FROZEN` |
| `$72`, `$73` | `WarpGlow`, `BoosterGlow` | `$6B`-`$6F` | time, 8 or 4 frames a step |
| `$74` | `SkySwitchColors` | `$48`-`$4B` | day or night, `SKY_SWITCH_USES` |
| `$75` | `SpinnerSwitchColors` | `$4C`-`$4F` | `SPINNERS_ON` |
| `$76` | `WaterSwitchColors` | `$5C`-`$5F` | `WATER_OFF` |
| `$79` | `VentGlow` | `$6A` | a ball in a vent |

- Belts and water share colors `$41`-`$44`.
- Warps and boosters share all of theirs.
- The three switch tasks only select a pair of palettes. `SwitchBlink`, their common callback, swaps the pair every
  4 frames. The sky switch ends its task with dead colors when its uses are gone.
- Water has two palettes with four steps each, for day and night. A lesson uses a fixed pair; otherwise the code at
  `$84:82B2` in `src/decomp_course_flow.c` selects it by course. Freezing plays seven palettes toward ice, each
  pair flickering, and waits; thawing plays them back without the flicker and restarts the task.

## On a ball

- `BallFlash` (type `$78`) answers a press of A during the shot: 15 swaps of five colors, 2 frames each. The palettes
  depend on the player and on whether the ball is in water. An ability or the end of the press's time stops it.
- `UfoColors` (type `$32`) replaces the ball's colors during a UFO flight. When `ABILITY_COUNT` is below 239 it
  blinks in three stages. A separate color, `$10C` or `$12C`, follows `ABILITY_MODE`.

Both give the ball its own palette back, set 3 or 4.

## On other screens

- Type `$02`, `IntroScreenColors`: brightens the opening screen of `$83:B4BC`, then sets `SCREEN_TIMER` after 90 frames.
- Type `$05`, `TitleColors`: a gleam three times in a row, every 5 seconds, over a constant flicker.
- Type `$07`, `MapSelectGlow`: two colors up and down on the map screen.
- Type `$A9`, `CourseSelectColors`: the arrow on the two-player course select, the leader's wins when the result
  is new, and the blinking name of the chosen course.
- Type `$7A`, `MedalScreenColors`: the screen of `$83:F9EA` whose text announces a medal for all courses.

## Open questions

- Which parts of the picture use colors `$71` and `$7F` of `CourseGlow`.
- `CupGlow` loads the kind of the last enemy and ignores it. An index for a palette by enemy was probably dropped.
