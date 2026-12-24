# Special floors

`src/decomp_special_floors.c` is C for `$82:8000`-`$82:B0A3`: what the ball does on
water, belts, warps, bumpers and every other floor that is not plain ground.
`src/decomp_obstacle.c` holds the geometry they share, `$82:E6B4`-`$82:EFC9`.
With [ball physics](game-core.md#ball-physics), the rules of a shot are now in C.

## How a floor takes over

One physics step finds the floor kind of the cell under the ball and jumps through
one of two tables, `$81:8451` for a rolling ball and `$81:8136` for one in the air.
A handler ends in one of these ways:

| Exit | Meaning |
| --- | --- |
| return | the step is over |
| `$81:8A56` | roll as on plain ground |
| `$81:8905` | land if the ball has reached the floor |
| `$81:892B` | land without testing the height |
| `$81:899F` | stay in the air |

Most handlers first change friction, bounce or velocity, then take a plain exit.

## Floor kinds

| Kinds | Floor | Entry, rolling | Entry, in the air |
| --- | --- | --- | --- |
| `$02` | Whispy Woods | `$957C` | `$94D3` |
| `$04` | Sand | `$8F30` | `$8EFB` |
| `$05` | Spikes | `$A576` | `$A55E` |
| `$08` | The cup | `$AD36` | `$AD8E` |
| `$10`-`$13` | Currents | `$A88C` | `$A7DD` |
| `$14`-`$17` | Arrows | `$A74F`, `$A783` | `$A6C7`, `$A70B` |
| `$18`-`$1B` | Boosters | `$A5E6` | `$A5B1` |
| `$1C`, `$1D` | Air vents | `$9356`, `$93A2` | `$9342`, `$938E` |
| `$20`-`$24` | Bounce pads | `$8F9D` | `$8F77` |
| `$28`-`$2D` | Bumpers | `$8FE3` | `$8FF1` |
| `$30`-`$3B` | Conveyor belts | from `$9CBF` | from `$9DB3` |
| `$40`-`$52`, `$57` | Foes, stars, Transformer | `$8967`, `$8963` | `$8967` |
| `$58`, `$59` | Sun and moon switch | `$A2F5` | `$A25D` |
| `$5A`, `$5B` | Spinner switch | `$A175` | `$A1B1` |
| `$5C`, `$5D` | Water switch | `$A43E` | `$A3EB` |
| `$60`-`$6F` | Water | `$8000` | `$80F6` |
| `$70`-`$7B` | Spinners | from `$9EF9` | from `$9FD1` |
| `$80`-`$8F`, `$98`-`$A1` | Gordos on a path | `$9940` | `$98F8` |
| `$90`-`$97` | Bobbing Gordos | `$9693` | `$9653` |
| `$A2` | Gordos that stay | `$987B` | `$9858` |
| `$AC`-`$AE` | Kracko | `$8656` | `$86B9` |
| `$B0`-`$B9` | Warps | `$A9DB` | `$A980` |

The names follow the hole editor (`src/editor_parts.c`). Findings from the code:

- **Sand.** A test meant to halve the friction for one ability compares the wrong
  register, so it never does. `$82:8F5B` cannot run.
- **Water** of kind `$60`, `$62` or `$63` stops the game in a loop at `$82:840E`.
  No course uses them.
- **Spinners** `$72`, `$73` and `$76`-`$7B` are in no course.
- **Sun and moon switches** and the **Transformer** are only in two-player courses.
- Task type `$5E`, started by `$82:AF90`, is the mark that rises from the cup; see
  [course-actors.md](course-actors.md).

## Waiting inside a handler

Collecting the last foe, changing the sky, draining a pool and warping run the game
for many frames from inside the step. C cannot wait for a frame below the interpreter
(see [the timing rules](game-core.md#what-the-port-required)). A function therefore
ends at each such call with `GuestResumeOriginal`, the interpreter runs the wait, and
another function goes on at the next address. It is named after the routine with the
address appended, for example `CupAppear_8be1`.

`src/recovered_entries.c` registers all 76 handlers and 50 of these points from the
table `kdc_special_floor_entries`. Points that only return are left to the
interpreter. Sixteen routines that other code calls are `hle_func`s in
`recomp/bank*.cfg`.

## Verification

```text
python -m unittest tests.test_decomp_guest_units -v
```

The unit test compares 75,544 cases, original against replacement, with no
difference. Every floor kind is run from randomized balls, courses, objects, latches
and pads, with frames passing during the waits. Every original byte of the block runs,
except:

- `$82:840E`, the loop above;
- `$82:8F5B`, the sand test above;
- `$82:A979`, a cap in the currents that its angle range never reaches.

In the game, WRAM was compared after each frame with the same build under
`--fallback`. The nine windows listed under
[game core](game-core.md#verification) match again. They touch few special floors, so
24 more runs used a private test build that sets the ball down on chosen cells during
a shot. All 44,800 frames compared match, and so do the final screenshots:

| Floors aimed at | Holes |
| --- | --- |
| Water, water switch | 1-8, 3-8 |
| Belts | 6-2, 7-4, 5-8 |
| Spinners and their switch | 3-4, two players 2-7 (two runs) |
| Sun and moon switch, Transformer | two players 1-5 (two runs), 1-8, 3-3 |
| Warps, boosters | 3-2, 8-1, 8-7 |
| Gordos, Kracko, Whispy Woods | 1-4, 2-7, 3-3, 4-6, 7-7 |
| Sand, vents, bumpers | 3-6 |
| Currents, bounce pads | 8-3 |
| Foes and the cup | 1-1, 1-5 |

Between them, 106 of the 126 registered entries ran. Sixteen of the other 20 are the
spinner kinds that no course uses. The last four are `$82:A2E3`, `$82:A432`,
`$82:A4E2` and `$82:ABAD`: points after a wait, covered by the unit test only.

## Limits

- The reference is this port's own interpreter, not an external emulator or hardware.
- The placed-ball runs used states a player might not reach. They compare the two
  implementations; they do not show that a hole plays as on the console.
- The static inventory does not list the handlers, because they are reached through
  tables, so [the progress report](decompilation-progress/index.html) counts only the
  routines that other code calls.
- Audio output was not compared. Windows and Android builds were not run.
