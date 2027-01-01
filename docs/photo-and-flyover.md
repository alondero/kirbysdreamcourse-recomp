# Flyover and photo mode

Both move only the camera of the presented picture. The game, its RAM and its save are the
same with and without them.

## Flyover

`hole_flyover = on` (part of the Modern preset) flies from the cup over the enemies to the
ball when a hole begins, in 1.8 seconds, while the game plays its own entrance. Any button
ends it early, and the camera settles from where it is; the game does not get that button.
A restart of the same hole does not fly again. There is none in the demo, lessons, replays
and online matches.

The way is a pure function of the hole and the tick (`src/course_flyover.c`). Its position
and speed never jump, and its last view is exactly the player's. `src/course_flyover_host.c`
finds the cup or the enemies and connects it to the game.

## Photo mode

`F9`, or **Photo mode** in the in-game menu, freezes the game and hides the HUD.

| | Pad | Keyboard and mouse |
| --- | --- | --- |
| Turn and tilt | right stick | drag |
| Move | left stick | drag with the right button |
| Zoom | triggers | wheel |
| Options | D-pad, A | arrows, Enter |
| Hide the list | X | F |
| Reset the view | Y | R |
| Leave | B | Esc |

| Option | Effect |
| --- | --- |
| Lens | Flat, or a field of view in degrees |
| Blur, Focus | Depth of field, and what is sharp |
| Sun | Turns the light |
| Size | The window's, or a multiple up to 2240 lines (4K) |

Lens, blur, sun and the large sizes need OpenGL output with HD textures or the lighting; the
list shows what is not available as gray. Photos go to `screenshots/kirby-<date>-<time>.png` in the
data folder. When photo mode closes, the camera is where it was.

`F9` was the key of save state 9. That state is in the state picker of the in-game menu, and
`Load` in `config.ini` can give it another key. A `config.ini` that still has `F9` there keeps it:
photo mode then opens from the menu only.

`KDC_PHOTO_SHOT_FRAME=<frame>` takes a photo at that frame without anybody at the controls.

## Tests

`tests/test_photo_and_flyover.py`
