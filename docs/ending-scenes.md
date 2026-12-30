# The ending scenes

Code: `src/decomp_ending_scenes.c` (the actors). `$87:E767` starts the scenes after the last battle, `$87:F020`
is the first and `$84:FB26` the second.

## First scene

| Task | Actor |
| --- | --- |
| `$E2` | the loser of the battle in his basket, 181 frames |
| `$E3` | the course of the scene |
| `$E5` | flicker of the light |
| `$E4` | 16 emitters (clone 0) and their stars (clone 1) |

Task `$E3` waits a second and copies 25 palettes of 15 colors, each for its own time (`ENDING_FADE_TIMES`). Then a layer
with the light is switched on, and three stars fly off in each of 16 directions, 24 frames apart. The odd
directions begin 16 frames later. After 66 frames the light goes out, seven last palettes follow, and after another
90 frames the task clears its `$531C`, which ends the scene.

## Second scene

It never ends.

| Task | Actor |
| --- | --- |
| `$E6` | colors: sprites, twinkling stars, and the drift of a layer |
| `$E7` | Kirby on his star |
| `$E8` | Kirby from behind, who sets the stars |
| `$E9` | captions |

`$E7` and `$E8` take turns through `SKY_STATE`:

| Value | Meaning |
| --- | --- |
| 1 | the page is done: the flyer leaves, the sky scrolls by 256 pixels, he comes in again (also at the start) |
| 0 | the flyer has arrived; then: stars are being set, and his star hovers without him |
| `$FFFF` | he hovers with Kirby on it, before the stars and after them |
| `$FFFE` | the last page is done: he hovers 15 times more and leaves |

## Pages of stars

`SKY_STAR_PLACES` has the addresses of eight lists. An entry is two bytes, X and Y in cells of 8 pixels; `$FFFF` ends a
list. For each entry the setter shows three pictures of eight frames, then the star is written to the tilemap as two
rows of two tiles (upload list `SKY_STAR_UPLOADS`; the place is Y * 32 + X in the half `SKY_HALF`). The lists make
pictures of 9 to 23 stars.

After a page the finished picture (`SKY_PAGES`, a tilemap of `$800` bytes for each) replaces the stars, the other half of
the tilemap is cleared, and `SKY_HALF` changes to it. The scroll then brings the empty half into view.

## Captions

`CAPTION_TIMES` holds pairs of words: frames on, frames off; `$FFFF` ends the list. Each caption is four rows of tiles in
bank `$7F` from `$4000`, `$140` bytes apart from the next. It is uploaded while its layer is off, then the
layer is switched on for the time. Probably this is the staff list; the texts have not been read.

## Open questions

- The text of the captions, and what the eight pictures of stars show.
