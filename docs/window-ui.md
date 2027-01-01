# Window UI and the in-game menu

Screens that belong to this port are drawn over the finished picture, after display
shaders, at the window's own resolution. The game's 256x224 picture is not touched.

## The in-game menu

`Esc`, `Ctrl+L`, or Select with the left stick pressed opens it over the running game.
`menu_on_escape = off` leaves `Esc` to quitting. The game stands still behind blurred
glass, and the course shows at once what a setting changes. Two things wait until the menu
closes: widescreen, and what only OpenGL can draw while the game runs on SDL. For the latter the
game restarts where it was (`patches/snesrecomp-restart-request.patch`). Pad, keyboard, mouse and touch work; the hints below show the buttons of the
device used last.

On Android, Back, the touch Menu button, Guide and Select with the left stick on any pad
open it; the [shared launcher](android.md) is one of its rows. The touch controls are hidden
while a screen is open, and Back goes back like `Esc`. A finger scrolls the rows by swiping,
and a row acts when the finger leaves it. Held upright, the menu takes the whole width.

| Tab | What is there |
| --- | --- |
| Quick actions | Resume, quick retry, [photo mode](photo-and-flyover.md), replays, [career](career-stats.md), [daily challenge](daily-challenge.md), [community courses](community-courses.md), save states and rewind, the full launcher, title, quit |
| Live visuals | Shape of the picture, HUD, light, particles, camera, shaders |
| Audio and feel | Volumes, rumble, shake |
| Controls and assists | Aiming, camera and gameplay options |

What is not possible at the moment says why. Changes are saved when the menu closes.
Gameplay options take effect where they did before, usually at the next title screen or
hole. The menu does not open during an online match.

## Drawing

`src/window_ui.c` keeps a list of parts per frame. `KdcUiAdd` takes a box, a painting
function and a small block of values. A part whose box and values are the same as in the
last frame is not painted again, and only changed rectangles go to the display. So
contexts must be zeroed before they are filled, and must hold no pointers to things that
change. `ui->unit` is the size of one unit on a window 720 high.

The patch `patches/snesrecomp-window-layer.patch` adds the layer to the framework for SDL,
OpenGL and Vulkan output: one texture over the picture, and a blur and dim for the
backdrop. Screenshots of the window include it.

`src/window_screens.c` has the stack of screens, notices, and the hints at the bottom.
`src/window_host.c` connects them to input and the game. A screen is a `KdcScreen`: open,
tick, draw, close, and how much of the game shows behind it.

`src/input_glyphs.c` draws the buttons of Xbox, PlayStation, Switch and Steam Deck pads
and keys. They are plain shapes with letters, and no maker's artwork.

## Tests

`tests/test_ingame_overlay.py` goes through every row with every device and compares
work RAM and save with a run without the menu. It also closes the menu and photo mode
with the key that Android's Back sends. `KDC_SCREEN_SCRIPT=<file>` operates
screens without anybody at the controls; `src/window_host.c` describes its lines.
