# Colors and characters

Two features of the [settings](settings.md), in the launcher's group **Players**. Both are off in
**Classic 1994** and in **Modern 2026**.

## Colors

`player_colors` gives each player a color: `player1_color` and `player2_color`. `original` leaves
that player alone. `custom` takes a hue from 0 to 359 degrees (`player1_hue`) and a strength from 0
to 100 percent (`player1_tint`). [Ball trails](diorama.md#trails) take the same color.

A ball is drawn in five shades. They change while a shot is charged and in water, so the shades are
recognised by their colors, wherever they stand, and replaced by a set that is as light at each step.
Outlines, eyes, foes and items use other entries and keep theirs, and so does Kirby in an ability
that has colors of its own, such as fire. The faces in the status bar follow. The pink of Kirby on
the title screen is part of a background and stays.

The colors are exchanged while a picture is drawn and put back after it, so the game's memory, saves,
replays and netplay do not know of them.

## Characters

`characters` changes how a ball plays, by who plays it: `player1_character` and `player2_character`.
The computer opponent is player 2. Korby, Kurvy and Kippy are made-up names for ways to play. In the
game's own pictures all of them look like Kirby. With [solid shapes](models.md) Korby wears a headband,
Kurvy a curl and Kippy two springs.

| | Shot | Side spin | Lift | Friction | Bounce, up | Bounce, along | Hits a ball |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `kirby` | the original | | | | | | |
| `korby` | +12% | | | | −30% | | +30% |
| `kurvy` | | +25% | +10% | +15% | | | |
| `kippy` | | | | −22% | +25% | +2% | |

These are factors on numbers that the game has just worked out, rounded towards zero and held within
16 bits, so the same shot always ends in the same place. The aiming guide, the simulated shot and the
plans of the computer use the same factors.

Progress goes to a save of its own, `saves/characters` (`saves/casual-characters` together with
[casual mode](casual-rules.md)), which starts as a copy of the ordinary one. The characters change
between the title and the first hole only. The demonstration and the lessons play recorded buttons, which
only fit the original ball, so Kirby plays them whoever is chosen. A [replay](replays.md) carries them. In netplay each player
brings a character of their own, and both games play that pair ([netplay](netplay.md#characters)).

### Choosing on the screen

With `characters` on, a screen asks who plays as whom, once a mode is chosen and before its first
hole. Left and right change the character, up and down the color. The stars come from the factors
above, and Kirby has three of five. The card looks like the original's score card, and the figures on it
are the solid ones of the course, drawn by `src/ball_figure.c` without a graphics card. With two controllers both players choose at the same time, otherwise one after the other, and
the player also chooses for the computer. A mouse or a finger works too.

The choice is written to `player1_character` and `player2_character`, which are also what the screen
starts with, so the launcher and the screen show the same. It is not asked in a replay, which brings
its characters, nor for a developer start or [practice](practice.md), which use the last choice.
Before an online match each player chooses their own character on it.

Every character has a color of its own on the course and in the portraits (coral, mint, ice), and
another one for player 2 when both play the same. The screen gives a color to one player only. With
the [modern HUD](modern-hud.md) the portraits also have what each wears.

The save does not depend on who is chosen. `saves/characters` is opened at the title because the rule
is on, before there is a choice to make. With Kirby for both, work RAM and that save are byte for
byte what the ordinary game would have.

## Code and tests

`src/player_cosmetics.c` and `src/character_archetypes.c`. The factors act at eight points inside
recovered routines, marked `KDC_TUNE_POINT`. `tests/test_player_cosmetics.py` checks both without a
ROM; `tests/test_modern_feel_runtime.py` plays them. The screen is `src/character_select.c`, opened by
`src/character_select_host.c`, and `tests/test_character_select.py` operates it alone and in the menus.
