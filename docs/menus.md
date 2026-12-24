# Title screen, menus and course select

Code: `src/decomp_menu_window.c` (text windows of the lessons), `src/decomp_mode_menu.c` (startup, title,
menus), `src/decomp_match_course_select.c` (course select of a match), `src/decomp_course_result_message.c`
(the message about new menu entries). The hooks of the port are described in `docs/root-mode-menu.md`.

## Order of events

1. `StartupScreen` runs once after a reset. If the word at `$06` is zero it only loads two sound banks. Else it
   shows a picture while they load.
2. `TitleScreen` clears the state of menus and matches, builds the title and waits for START or A. After 1200
   frames without a button, the next attract demo starts (`docs/order-and-demo.md`).
3. `TitleMenuOpen` darkens the picture, creates the pointer and shows the root menu.
4. Each entry of the root menu has its own routine. B returns from there to the root menu.
5. A choice that starts something sets the words below, plays a sound, waits 20 frames and fades out.

| Word | Meaning |
| --- | --- |
| `TWO_PLAYER` | one or two players |
| `LESSON` | the lessons were chosen |
| `EXTRA_COURSES` (`$EAB9`) | the extra courses were chosen |
| `COURSE` | the course; the dance select menu uses it for the dance |
| `DANCE_CHOSEN` (`$ECB9`) | show only an award ceremony (`docs/dances.md`) |

## Menu format

A menu is a string of commands in the ROM.

| Byte | Data | Effect |
| --- | --- | --- |
| 0 | column, row | place of the next text |
| 1 | 24-bit address | draw a text |
| 2 | word address or `$FFFF`, result, 24-bit address of a text | draw an entry that can be chosen |
| `$FF` | none | end of the menu |

An entry with the address of an unlock word appears only if the word is not zero; `$FFFF` means always.
`MenuBuild` stores the row, the column and the result of each entry in tables, `RunMenu` moves the pointer
through them and returns the result. If `MENU_CAN_CANCEL` is set, B returns `$FFFF`.

## Texts

A text is a string of tile numbers. `$FE` starts a new line at the same column. `$7E` and `$7F` are marks
that go above the character before them. In a menu text `$FF` is the end. In the windows of the lessons
`$F6`-`$FD` choose a palette as well, and `$F0`-`$F5` also end the text.

## Course select of a match

`MatchCourseSelect` shows four courses. The result is `$10`-`$13`, or `$18`-`$1B` for the extra courses. The
tally of the match is kept twice: the real numbers and the ones on the screen. If they differ,
`MatchTallyUpdate` waits a second and draws the new ones, so that the players see the change.

LEFT and RIGHT repeat after 30 frames and then every 8. START or A chooses.

## New entries

After a one-player course with a new medal, `UnlockMessageCheck` adds up three unlock words, recomputes them
and adds them up again. If the sum went up, it shows the text for the new sum: one of three for the normal
courses, or one of three for the extra courses. The texts congratulate the player on his gold medals and
send him to the title screen.

## Open questions

- What the word at `$06` stands for; only its test in `StartupScreen` is known.
- `MatchCourseSelect` gives both players ability `$C`. The status bar reads it; the purpose is not known.
- The course select starts at `$83:D518`, before the lifted code.
