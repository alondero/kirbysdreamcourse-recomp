# A lost life, and bubbles

Code: `src/decomp_last_breath_and_bubbles.c`.

## Losing a life

`LifeLost` in the shot code makes task `$BE` at the player's place, and a second place in bank `$87` does so too.
They wait for `LIFE_SCENE_DONE`.

Clone 0 is Kirby. He makes clones 1 to 8, the stars, and then turns over twice. A turn is eight pictures: four
layouts, two of them upside down, with three sets of tiles that are uploaded in turn. The first turn takes
four frames a picture and goes up against a pull; the second takes five and goes straight down. After that he is
hidden, and 120 frames later the word is set.

His motion comes from `LAST_BREATH_MOTIONS`, eight words an entry: heading, turn, speed, acceleration,
pull heading, pull, drift X, drift Y. The entry is `$531C`, and `$531C` + 2 for the second turn, so there are two
versions with a slightly different height and fall.

Each star has a drift in one of eight directions and a pull against it. After about 12 frames the pull is
switched off and a slow drift remains, while the star turns.

Drift is in pixels / 256 per frame, and a positive Y goes down, as on the screen. Headings turn the other way:
`$40` is up.

## Bubbles

| Task | Use | Arguments |
| --- | --- | --- |
| `$43` | bubbles of a ball under water | `$531C` player word, `$539C` first delay |
| `$44` | a bubble of a clash under water | `$531C` delay, place in the task |
| `$45` | a single bubble | `$531C` delay, place in the task |

Task `$43` runs as long as `PLAYER_IN_WATER` is set. In every round it needs water that is not frozen and a player
with energy. A Kirby at rest gets the bubble at his mouth: `BUBBLE_FACINGS` turns `PLAYER_FACING` into one of eight
offsets, and a bucket in front of him or not. A ball that rolls gets it at its middle; one in the air gets none.
Then a random pause follows.

`BUBBLE_PAUSES` has six bytes, meant as two lists of three that take turns. The code doubles the index and adds six for
the second list, as for a table of words, but reads a byte. So the first list gives 120, 60 or 30 frames, and the second
lies past the table, in the code of task `$44`: 185, 83 or 69 frames. This is a slip in the original game.

`BubbleRise` is the body of all three. It is a task subroutine: the caller stores the address to go on at in
`$641C`/`$649C`. The bubble wobbles, rises faster and faster, grows and bursts after about 30 frames. Eight
random shifts of a few pixels (`BUBBLE_SHIFT_X`, `BUBBLE_SHIFT_Y`) keep bubbles apart.

## Open questions

- When the motion entry 1 is used instead of entry 0.
- `$45` is also a sound or type number elsewhere; its creators were not all followed.
