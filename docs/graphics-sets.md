# Graphics and palette sets

`src/decomp_graphics_sets.c` ($80:CA3D-$80:D2F4 and $80:D618-$80:D82A) and `src/decomp_palette_sets.c`
($80:D2FE-$80:D617 and $80:D82B) load tiles, screen layouts and colors. Scenes name what they want by a number.

## How a set is loaded

1. The caller puts the number in A and calls the entry of the family. A number past the table hangs the game.
2. Compressed streams are decoded to `$7F:0000` by the decoder at `$80:9F18` (`GraphicsDecode`).
3. An upload list is queued. Each entry has a kind (byte), a size (word), a long source address and a VRAM word
   address; `$FF` ends the list. Kind 0 copies, kind 3 repeats one word.
4. The NMI uploads the queue. With the screen on, the transfers are spread over frames by the upload queue.

Colors go to the palette in memory at `$0400`, from bank `$98`. `PALETTE_DIRTY` makes the NMI upload it.

`BackdropDecodeStart` is the paced version for scenes over a running course: tasks decode a little per frame to
`$7E:39DA` and `$7F:0000` (`src/decomp_background_work.c`), and sprite sets 11-14 and 16 later upload from there.

## Layouts (`DisplayLayoutLoad`)

0 course, 1 title, 2 file screen, 3 its records, 4 records after a course, 5 course map, 6 course selection of two
players, 8 award scene, 9 game over, 11 course intro, 12 order and handicap, 13 lesson selection, 15 unlock message,
16 first logo, 17 map selection, 18 scene after the final battle, 19 last screen. A record has the screen mode, the
sprite setting, and two words for each background: tilemap address, tile address with the map size.

## Sprite sets (`GraphicsLoad`)

| Set | Contents | Set | Contents |
| --- | --- | --- | --- |
| 0 | all sprites of a course | 14 | cup scene |
| 1, 2 | parts of set 0, put back after a scene | 15 | part of 24, no caller found |
| 3 | aiming arrow by player and handicap | 16 | carrier of a fallen ball |
| 4 | power bar | 17 | Kracko |
| 5 | file screen | 18 | figure before the first shot, picture Y |
| 6 | ready sign | 19 | figure by player, no caller found |
| 7, 10 | figures in the cup scene and on the card | 20 | demo sign |
| 8 | winner leaves the cup | 21 | Kirby appears with a new life |
| 9 | large digits | 22 | final battle |
| 11 | hole in one | 23 | glow of the power |
| 12 | change of the sky | 24 | course map |
| 13 | light of the cup scene | 25, 26 | shot panel; winner of the hole |

## Palette sets (`PaletteLoad`)

0 course, 1 course after the score cards, 2 both balls, 3 and 4 one ball, 5 fireball, 7 file screen, 8 picture
editor, 9 status bar, 10 status bar during an event, 11 aiming, 12 cup scene, 13 and 14 award scene, 15 end of a
course, 16 score card, 17 the `BackdropRamp` in `src/decomp_course_flow.c`, 19 sky change, 20 borrowed row put back,
21 and 22 course map, 23 game over, 24 Kracko, 25 return of a ball, 26 player 1's ball, 27-29 final battle, 30 first
logo, 31 map selection.

## Color math

`ColorMathForCourse` and the two window setups leave window 1 empty, with its left edge right of its right edge.
White is added only inside the window, so nothing shows until HDMA opens it.

## Open questions

- Sprite sets 15 and 19, palette sets 6 and 18, window set 3 and card set 2 have no caller that was found.
- The contents of sprite set 19 were not identified beyond a small figure per player.
