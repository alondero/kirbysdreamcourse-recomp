# Modern HUD

**HUD style: Modern** replaces the status bar, the shot panel and the number over the
ball with parts drawn at the window's resolution: a card per player, the hole and the
shot, a meter for spin and power and, with **Course minimap**, a map of the hole. It is
part of the Modern preset. Classic leaves the picture of the game as it was.

| Setting | Key | Values |
| --- | --- | --- |
| HUD style | `hud_style` | `classic`, `modern` |
| HUD scale | `hud_scale` | `75` to `150` percent |
| Course minimap | `minimap` | `off`, `on` |
| Power in percent | `hud_numbers` | `on`, `off` |

## What it shows

- **Cards.** The game's own portrait of Kirby, as large as it deserves: with an ability it
  shows him in it, as the original status bar does, pale once it was used, and otherwise how
  he feels. Below are his energy in tomatoes, and lives or stars. The tomato that the shot
  being aimed costs is hollow, and an eaten one leaves its leaves. The portraits are decoded
  from the player's cartridge while the game runs (`src/portrait_art.c`), enlarged and dyed in
  the player's colour; nothing of them is in this repository. Without them the card has a
  drawn face with the ability's sign. While the UFO flies, the seconds it has left stand over
  the portrait, red for the last three, and go when it touches something; the original shows
  them there in turn with the picture. In a
  match the card on turn is lit and `+2` tells the stars won on this hole so far.
- **Meter.** Where the ball is hit, with a yellow mark for the chosen point, and the
  power with a tick every quarter. The blue mark is the power of the player's last shot.
  A red end is what a [handicap](order-roll.md) takes away.
- **Map.** Ground by material and height, seen from the original side whatever the
  camera does: foes in orange, stars where they were hit, the flag at the open cup.

Power and spin move between two frames of the game at the display's rate, like
everything else with [smooth motion](high-refresh-presentation.md).

## When it steps aside

The original screens always win. The HUD shows only on a course, and not in the
demonstration, the lessons, the last battle, the [practice picker](practice.md) or the
replay browser. `KdcNativePanelOf` compares the BG3 map in VRAM with the clean copy of
the scenery that the game keeps: cells of the status bar and the star columns are what
the HUD replaces, anything else of size is a window of the game (the pause menu, say),
and then both HUDs trade places in that frame. It fades with the screen's brightness, and leaves when the star
flies off with the player, as the original's bar does.

## How the original is left out

Nothing is written to the console's memory.

- `KdcHideHud` (`src/course_hud.c`) samples the clean scenery for BG3 and drops the
  white window behind the bar.
- `KdcHideSprites` (`src/course_sprites.c`) knows the sprites by the code or the task
  that asked for them, and moves their OAM slots out of the picture at presentation. The
  list for the wide margins and the orbit view skips them.
- `src/course_orbit.c` skips its HUD layers, in software and on the GPU.

## Layout

`KdcHudArrange` works in units of the window's height, stays inside the game's picture
and the display's safe area, and makes everything smaller until no part overlaps
another and all together cover less than 18 percent of the picture. The meter moves
above the cards where there is no room between them, as on a phone held upright.

A red light beside the number of the hole shows that a [replay](replays.md) is being recorded.

## Code and tests

`src/modern_hud_state.c` reads work RAM, `src/modern_hud_draw.c` lays out and paints,
`src/modern_hud_host.c` connects both to the game, and `src/ball_art.c` draws the balls,
badges and stars. All of it is original vector art; no picture comes from the ROM.
Drawing is described in [window UI](window-ui.md).

`tests/test_modern_hud.py` checks values, the layout at ten window shapes and four
scales, and that the meter moves with every step between frames. With a ROM it plays a
solo hole, the turned camera, two players and a CPU match with both styles: work RAM
and save are the same byte for byte, and the scorecards are the same picture.
`KDC_HUD_LOG=<file>` writes the number of parts shown at each frame.
