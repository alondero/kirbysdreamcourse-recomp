# The title, the course map and the score cards

With **Solid shapes** (`props_3d`, [models.md](models.md)) and the course in the modern look (`orbit`) the host
paints three screens anew, so that they go with the solids of the course. Without them, in practice, in a replay
browser or in a game with another title, the original pictures stay.

| Screen | Code | What is new |
| --- | --- | --- |
| Title and its menu | `src/front_title.c` | scenery, plaque, smooth lettering, solid Kirby and stars, menu panel |
| Course map | `src/front_map.c` | moving sky (a meadow for the extra courses), solid Kirby and star, panel below |
| Score cards | `src/front_card.c` | cards after a hole, after a course, for two players, at Game Over, in the ranking |
| all | `src/front_host.c` | when they show, and what of the game's picture stays out |
| all | `src/front_tools.c` | members' drawings, letters, easing, pictures that are kept |

The island of the map is the original one. The lists of members and of the ranking, the drawing of a name and the
introduction of a course are not touched.

## Nothing is written to the game

Each screen is known by its tile maps in video memory and not by the state of the game, so that a loaded state or
a rewind shows the right one, with no entrance played again (`KdcFrontStateLoaded`). What moves is read from the tasks: a score is a task `$8C`, Kirby on the map a task
`$A2`. Work RAM and the save are the same bytes with the option on and off (`tests/test_front_scenes.py`).

The sprites and layers that the new picture replaces are left out while the frame is drawn
(`KdcFrontFrame`, `KdcFrontRestore`):

- Sprites: `KdcHideSpriteTasks` asks `KdcFrontHides` for the type of each task.
- Layers: a mask of the renderer. The beam replays what the game wrote to the registers, so a change of the
  enabled layers in the PPU has no effect.
- The sky of the map: its layer is left out, and the backdrop gets a color that is nowhere in the palette.
  `KdcCourseMapSky` paints where it finds this color. It is only used while somebody paints the sky.

## Pictures from the cartridge

No artwork comes with this project. The shape of the title's lettering is read from video memory while the game runs:
the weight of each pixel by its word (palettes 1 and 3), made smooth, with a distance field for rim and
bevel. Its colors are fixed, because the game exchanges the palette in every other frame for a shimmer. Members'
drawings are decoded from the tiles of the card or panel. A member draws in white on black, and the members of the
cartridge are black on a filled sheet; both stay as they are, on a dark slate or on paper.

## Cost

The title covers the whole window. What does not move there is kept as finished pictures (`KdcFrontStill`),
freed when the title is left. A solid is drawn in parallel by `src/ball_figure.c`, which has one set of
buffers: never paint two solids at once.

## Tests

`tests/front_scenes_test.c` reads and paints from made-up memory. `KDC_TEST_GL=1 python -m unittest
tests.test_front_scenes` plays the title, the map and a card in the real game, in 4:3 and wide.
