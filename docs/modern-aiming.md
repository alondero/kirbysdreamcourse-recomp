# Modern aiming

`modern_aim` in the [settings](settings.md); off in **Classic 1994**. The left stick and the mouse
point the shot on the screen, whatever the camera does. The original buttons work at all times.

| | |
|---|---|
| Left stick | The shot goes where the stick points, as seen from the camera. A flick is enough: the aim finishes the turn after the stick is let go |
| L2, or Shift | Fine: one degree every 8 frames, half the game's own slowest rate, and only while the stick is held |
| Mouse, `mouse_aim = point` | The shot goes to the pointer. The left button confirms once the aim has arrived |
| Mouse, `mouse_aim = slingshot` | Hold the left button, pull back and let go |
| Left button, later | Confirms the spin and stops the power meter |
| Right button | Drag: turn and tilt the camera (with `orbit_camera`). Double-click: the original view. Click: back, while choosing spin |
| Wheel | Loft, or zoom with `mouse_wheel = zoom`; side spin while choosing spin |
| Middle button | The original view |

Any button of the pad except A takes over at once and drops the target of the stick or mouse. A
Shift key that is bound to a pad button stays that button. Touches do not aim.

While the mouse aims, the view eases to put the ball in the middle. The original view looks ahead
to where the shot goes; with a pointer at rest that would move the target, and the aim with it.

## How it works

Nothing is written to the game. `src/aim_controller.c` turns stick and mouse into the buttons
of the original pad, and `src/aim_modern_input.c` puts them into the input of the frame before it is
recorded. A replay holds ordinary buttons, and plays in a game without the option. In netplay the
same happens to the local player's buttons before they are sent (`netplay_local_pad` in the host).

`src/aim_steer.c` finds the buttons. The angle goes from 0 to 359, 0 along +U and 90 along +V, and
Left raises it. `TurnShot` ($81:B555) gives these moves:

- Left or Right turns one degree, and three once the repeat counter `TURN_REPEAT` has reached 15.
  Any held turning button keeps the counter; with none it is cleared.
- L or R, newly pressed, turns to the next multiple of 45 degrees.
- A pass that turns takes 3 frames, because the guide is computed again; the pad is not read in
  between. Other passes take 1.

A turn is therefore a few snaps and then single or triple steps from the nearest side. From any
angle to any other it takes 36 frames on average and 58 at most. A direction is never sent
together with its opposite.

In netplay the buttons take effect some frames later. `KdcAimModel` runs the same rules on what was
sent, and the steering looks at that instead of at the game until all of it has arrived.

## A script instead of hands

`KDC_AIM_INPUT_SCRIPT=<file>`, or `aim_script` in a scenario, replaces the stick and the mouse.
One line for each event, in the order of the zero-based frames; `#` starts a comment:

```
700 stick 1 0            # -1 to 1, right and down; held until the next one
700 fine 1
705 mouse 131 60         # pixels of the picture
730 button left 1        # left, right or middle; 1 down, 0 up
733 button left 0
740 wheel -1             # notches, up positive
```

## Tests

- `tests/test_aim_modern_input.py`, without a ROM: headings from the stick and the pointer at
  many yaws, zooms and widths; all 129,600 turns; the mouse; answers up to 12 frames late.
- `scenarios/aim-stick.json`: right on the stick is 135 degrees after a quarter turn of the camera.
- `scenarios/aim-mouse.json`: point, click, spin and power in a turned 16:9 view.
- `tests/test_modern_feel_runtime.py`: both sessions recorded and played back in a new process without
  the option, every digest equal; and `aim-controls` unchanged with the option off, or on and idle.

Not tested: a real pad and mouse, and a netplay session between two machines.
