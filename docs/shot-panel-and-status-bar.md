# The shot panel, the shot number and the status bar

`src/decomp_shot_panel.c` and `src/decomp_status_bar.c`. The choices themselves are in `src/decomp_aim_controls.c`.

## The panel

`ShotPanel` (task type `$10`) stands at `METER_X`, `METER_Y`. It is created twice in a shot:

1. With `SHOT_STARTED` 0 it shows the spin: the ball, a point at `SPIN_SIDE` and `SPIN_AHEAD`, and a mark for the
   chosen point ahead. Two pictures alternate every 16 frames.
2. With `SHOT_STARTED` set it is the power meter. `POWER` is negative for the three frames in which the frame slides in.
   Then every eight steps of `POWER` select another picture and three other colors; `$3F` is a ninth step.

`ShotPanelDraw`, the update callback, draws all sprites of both. The bar comes from a table by `POWER`, or from another
one when `POWER` equals `POWER_MAX`. In the final battle the bar and frame are left out and the panel uses other tiles.

A solo player also sees four energy marks during the shot. One bit of the task's word C stands for each; the bit of the
last full one is switched every 8 frames.

`ShotNumber` (type `$12`) shows the number of the shot above the ball of a solo player until he goes on.
`DemoPad` (type `$06`) shows the recorded buttons during the attract demo.

## Events of the status bar

`StatusBarCourse` (type `$0E`) and `StatusBarCourseSelect` (type `$0F`) are one task with different update callbacks.
Any code can add an event to the ring `HUD_EVENTS`: 16 words, `HUD_EVENT_CURSOR` is the place to write and
`HUD_EVENT_NEXT` the place to read. Word C of the task is the step:

| Step | Routine | What happens |
| --- | --- | --- |
| 0 | `StatusBarShow` | the bar appears; wait 20 frames |
| 1 | `StatusBarWait` | wait |
| 2 | `StatusBarTakeEvent` | apply one event; to 1 if more wait, else to 3 |
| 3 | `StatusBarHold` | after 90 frames hide the bar; a new event goes to 1 |

`$68F4` is set as long as the bar is up. Nothing happens while `HUD_EVENTS_ON` is 0.

## Portraits

`StatusBarDraw` loads a portrait only when something has changed. The task remembers the ability that it has loaded
(words B and A for players 1 and 2) and whether it was spent (words I and E). The value `$9999` in both forces another
upload. The upload tables have two entries for each value of `PLAYER_ABILITY`: ready and spent.

- Values up to 11 are abilities. From 12 on they are faces, and the sprites use another layout.
- `PLAYER_ABILITY_TIMER` holds the picture after a change and swaps it 30 frames before the end.
- The frame and light of the portrait blink only for the player on turn, with an ability that is not spent. The frame
  also needs the ball in play, out of water and not in pose 10 or 11.

Three routines use the portraits for effects:

- `PortraitReaction` (type `$11`), after a hole or match: 0-3 for a lead of that many stars, 6-9 behind.
- `PortraitsExchange`, when two balls swap abilities: a list of uploads and times, with the scene held.
- `PortraitUfoCountdown`: the ability and the seconds left in turn, near the end of a UFO flight.

## Open questions

- What poses 10 and 11 look like.
- The meaning of the two shades that `StatusBarColors` cycles in a two-player game.
