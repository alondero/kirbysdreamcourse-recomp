# Aiming controls

`src/decomp_aim_controls.c` is C for everything the player does between the start of a
turn and the shot: turning, loft and spin, the menu, looking round, the score cards, the
spin mark and the power meter. It covers `$81:A619`-`$81:A955`, `$81:B555`-`$81:C1D4`
except the [preview](aim-preview.md) helpers and tables among them, the window routines
of bank `$83`, and the start-up check at `$81:8000`.

## What runs

| Address | Routine |
| --- | --- |
| `$81:A619` | A turn begins, then one pass of `$81:A680` for each frame of aiming |
| `$81:A815` | The same loop for the final battle, without the menu and score cards |
| `$81:B555` | Turn, loft and spin of the aim |
| `$81:B8EB`, `$81:B9A2`, `$81:B908` | Look round with Y: limits, camera, arrows |
| `$81:BCB6` | Select: the score cards |
| `$81:BDAD` | Start: the menu (`$83:AFA7` opens it) |
| `$83:B214` | The window for setting spin while B is held |
| `$83:AEEB`, `$83:AF82` | The status bar appears after 90 idle frames, and goes away |
| `$81:BE91` | The task that takes over when the player accepts the aim |
| `$81:C12E` | The spin mark |

The shot task moves the camera to the side of the ball, lets the player choose spin,
runs the power meter and sets the shot off. B goes back to aiming until the shot is made.

## Findings

- **Turning.** The first frame turns the aim by one degree. After 15 frames it turns by
  three degrees a frame. L and R go to the next multiple of 45 degrees.
- **Loft** has two values, 0 and 60 degrees. Up and down go through three paths: rolling,
  flying to the first bounce, and flying through all of them.
- **Spin** goes from 0 to 12 in each direction, with 6 in the middle. For a lofted shot
  the mark also swings by itself between back and forward, and rests twice as long at
  both ends and in the middle.
- **Power** starts at 0, rises to the maximum and falls. If the player does not press A,
  it stops at 0 and the shot is made with that.
- **Leaving from the menu** drops the whole call stack and continues at one of three
  saved places in the mode loop (`$16CF`, `$16D9`, `$16E3`).
- **`$81:8000` checks for tampering.** It adds up the 52 bytes at `$80:8117`, the code
  that looks for copiers and other regions, and compares the sum with a stored one.
  `$3798` keeps the result. By reading, a changed sum makes `$80:F456` erase the saves.
  That path was not run.

## In the port

Nearly every step here waits for a frame, or calls something that may. Those calls go
back to the interpreter, which enters C again at the next instruction. The table
`kdc_aim_control_entries` lists the 39 places where that happens.

Six addresses stay [flow points](decompilation.md#recovered-entries), owned by
`src/decomp_course_flow.c`: `$81:A619`, `$81:A680`, `$81:BFA9`, `$81:BFB5`, `$81:C005`
and `$81:C04C`. Five announce the point and go on into this file. The last is only a
call, which it hands over.

Five routines remain interpreted because they wait or belong to other parts: the status
bar text (`$83:AE80`), the menu window (`$83:B33D`), the score cards (`$83:C8DD`), the
scenery reload (`$80:CC81`) and the shot strength with its wait (`$81:C2E6`).

## Verification

```text
python -m unittest tests.test_decomp_guest_units -v
python tools/run_game_scenario.py scenarios/aim-controls.json
python tools/run_game_scenario.py scenarios/leave-hole.json
```

The test runs 95,876 cases over all recovered units, original against replacement, with
no difference. It enters this code at every address in the table and runs up to five
waits from there, with random buttons. Every reachable original byte is executed.

In the game, WRAM was compared after each frame with the same build under
`--fallback`:

| Runs | Frames that match |
| --- | --- |
| 11 scripts that use each control on different holes, frames 500-1399 | 9,900 of 9,900 |
| From power-on: *Continue*, *Course select screen* and *Quit*, frames 3101-4299 | 3,597 of 3,597 |
| 24 holes, turning, lofting and spinning the aim, frames 500-1399 | 21,598 of 21,600 |
| Final battle, aiming and two shots | 1,639 of 1,640 |
| The nine recordings of the [game core](game-core.md#verification) | all |

The three frames that differ are the ones described for the
[preview](aim-preview.md#verification), and later frames match again.

Screenshots of the menu, score cards, spin window, power meter, idle status bar, and the
screens after both ways of leaving were inspected.

## Limits

- The reference is this port's own interpreter, not an external emulator or hardware.
- **Leaving from the menu needs a normal start.** With `--dev-hole`, *Quit*
  crashes: the developer start skips the title menus, which save the place that
  *Quit* goes back to. It crashes in the original code under `--fallback` too, and it
  did before this change. From the title screen it works.
- Two branches stop the original in a loop if a table index is out of range. They are
  handed to the interpreter and were not run.
- Audio output was not compared. Windows and Android builds were not run.
