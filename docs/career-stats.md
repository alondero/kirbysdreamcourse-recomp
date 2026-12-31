# Career statistics

`stats.json` in the data folder counts what you do in the USA game with this port. **Career**
in the in-game menu shows it. The game's own save is not read or changed for it, and nothing
is sent anywhere.

Counted are finished holes, shots, defeated enemies, holes-in-one, eagles, albatrosses, the
best combo, the longest shot, the most used ability, matches against the CPU and online, and
the best result of every hole and course. Results with other rules (casual, characters, tilt
steering) and results in a course pack are kept apart. A pack is known by the start of its
SHA-256. The best result of a course needs all of its holes in one go.

Not counted: replays, the demo, lessons, practice, the editor's test play, what the other
player does, and a hole after a save state was loaded or rewound in it.

## Feats

The game has no par, so this port defines one: the number of enemies plus 2. One shot can
clear one enemy, and the last enemy becomes the cup.

| Feat | |
| --- | --- |
| Hole-in-one | One stroke |
| Albatross | 3 or more below par |
| Eagle | 2 below par |
| Combo | 3 or more enemies with one shot |
| Comeback | Finished the hole after having one point of energy left, or won it after being 3 stars behind |

Medals come from the game's own table of limits.

## The file

Written to a temporary file and renamed. A file that cannot be read is kept as
`stats.json.bad`, and a new one begins. `src/career_stats.c` has the format and the rules,
`src/career_stats_host.c` watches the game, `src/career_stats_screen.c` is the page.

## Tests

`tests/test_career_stats.py`
