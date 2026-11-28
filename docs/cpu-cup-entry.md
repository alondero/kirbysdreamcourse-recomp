# CPU cup-entry audit

The live guest uses a cup surface lookup and a height check. On Course 1
Hole 1, a slow roll sank and a faster roll along the same line crossed the
center too high to enter. The CPU scorer awarded its 100-point bonus to both
previews and ranked the slow roll higher. The fast pass exposed a limitation
in the preview, which stayed at the undepressed terrain height. Keep the
current scorer until there is evidence of a planner choice that a change
would improve. [Issue #86](https://github.com/alondero/kirbysdreamcourse-recomp/issues/86)

## Guest rule for the observed shots

- Last-enemy conversion writes registry kind 8 at `$82:8B7A`. The write at
  `$82:8BC0` makes the terrain interaction byte `$8390 + y * width + x` equal
  8. The live tile dispatches at `$81:844E` and `$81:8133` select
  `$82:AD36` for rolling and `$82:AD8E` for airborne motion, respectively.
- `$82:AFE9` looks up a depression in the word table at `$88:8990` using
  fractions of the live X and Y coordinates. It complements the fraction if
  bit 15 is set, then uses bits 10 through 14 of each folded coordinate as
  the column and row of a 32 by 32 table. It subtracts the depression from
  the current surface height. Both live paths save the lookup result in
  `$6B7E`. Zero falls through to ordinary terrain handling. In the rolling
  handler, a nonzero lookup enters the falling path at `$82:AD7A` if the
  lookup is `$5000` or the horizontal speed sum `abs(vx) + abs(vy)` is at
  least `$0300` (768 fixed-point units, or 0.01171875 cells per physics
  tick). Below that speed on the sloped part of the cup, `$82:AD87` applies
  the inward response at `$82:AF51`. The speed comparison selects a
  response to the lip.
- With `$DA4A = 0` and the ability inactive, the airborne handler at
  `$82:AD91` also uses the lookup. A nonzero value other than `$5000`
  uses the sloped surface and can bounce the ball. A `$5000` lookup
  selects the center path at `$82:AE08`. It compares the current Z to
  the depressed height plus `$4000`. In this case that is the original
  surface minus `$1000` (1/16 cell). Carry set at `$82:AE26` takes the
  branch to `$82:AE2B` on equality or below. Carry clear goes through
  `$82:AE28` and continues ordinary motion. There is no horizontal speed
  comparison on this center branch.
- `$82:AE2B` starts the sink by setting `$DA4A = 1`, preserving the
  depressed height in `$6B80/$6B82`, and zeroing horizontal velocity.
  `$82:AEAF` completes the sink, increments `$DA4A` to 2 on this path,
  and records the winner in `$6B84` if it was unset. The center-square
  test at `$82:B048` is shared cup-tile bookkeeping. Its position
  window and separate height test belong to that bookkeeping.

| Field | Ownership and representation |
| --- | --- |
| `$D9F0/$D9F2`, `$D9F4/$D9F6`, `$D9F8/$D9FA` | Active player's X, Y, Z. Low and high 16-bit words form each 16.16 cell coordinate. The acceptance path compares the Z words unsigned, high word first. |
| `$D9D4/$D9D6/$D9D8` | Active player's signed 16-bit velocity components. `$81:8805` adds them to the coordinate pairs, so one unit is 1/65536 cell per guest physics tick. |
| `$DA06/$DA08`, `$6B80/$6B82` | Current terrain height and latched sink floor, respectively. Each uses low and high words in the same units as Z. |
| `$D9EC`, `$DA4A`, `$D9C8`, `$6B7E`, `$6B84` | Live roll or airborne state, sink state, ability effect, latest cup depression, and winner. Each is a word. `$6B84 = $FFFF` is unset. |
| `$1803`, `$180B` | Turn owner and active physics player. The observed value 0 is P1. The player word offset for P2 is 2. |
| `$B4B8`, `$B538/$B578`, `$B5B8/$B5F8` | Registry kind, integer cell coordinates and 16.16 surface height. These feed the planner target. |

All words here are little-endian. The live decision sites in the traces had
16-bit accumulator and index registers, `D = $1E00` and `DB = $7E`.
The terrain activation write had an 8-bit accumulator. Both contact
handlers use the terrain dispatch and current surface height initialized
by the live update for that tick. The sink continuation uses the state and
floor latched at entry. A registry kind alone cannot establish that a
particular tick reached either handler.

## Matched controller replays

The audit used checkout `0d947a98d3469f5302621dccdbd5d13c76ef04e0`,
framework `147b55e252dcb3e7680a99c7c2f50e7183891844`, and the verified 1 MiB
USA ROM with SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.
The reference was Snes9x 1.63 at
`fae2fea08f74180759ef540ee94259213f503480`, DLL SHA-256
`72e0f16839c0298d8ce52eb2281e83feaede49af73936a39bb782b0f488e92e0`.

All cases booted from zeroed WRAM and 8192 bytes of zeroed SRAM, through the
ordinary solo menu, with default settings. On map 0 (Course 1 Hole 1,
12 × 12 cells), the last enemy opened the cup at host frame 9614 in cell
(6, 5). The flat surface there was `$0000:5A82`. The saved tee for all three
test shots was X `$0008:8B70`, Y `$0005:8B70`, Z `$0000:5A82`. P1 had the
solo defaults of power cap 63, guide 3 and spin marker 3. The shots used no
abilities. A reference-only scout sampled five aim sequences across seven
power timings from the same ordinary setup. The table shows the three
selected shots that were replayed from reset.

| Shot | Requested and executed at `$81:C04C` | First nonzero cup lookup | First center-height decision | Shot outcome |
| --- | --- | --- | --- | --- |
| Slow roll | 180°, ground, spin 6/6, power 19 at frame 10564 | 10665, `$01AC`. Speed sum `$042C`, takes falling path. | 10670, Z `$56C2` is above `$4A82`. At 10676, Z `$4A02` passes on the same roll. | Sink starts 10676, finishes 10690. Hole completion at `$80:F48C` on 10695. |
| Fast roll | 180°, ground, spin 6/6, power 39 at frame 10584 | 10644, `$039E`. Speed sum `$0BE4`, takes falling path. | 10646, Z `$59C2` is above `$4A82`. All three center ticks fail the check through 10648. | Continues past center and returns to aim at 10819. |
| Glancing roll | 177°, ground, spin 6/6, power 24 at frame 10569 | 10652, `$001C`. Speed sum `$06F6`, takes falling path. | No center branch. It registers lip contact and leaves the cup. | Returns to aim at 10798. |

The preview was run on the saved aiming image with the executed angle, loft,
spin and power, then rolled back. The deliberate controller timing produced
exactly the measured power in each case. These were manually selected
candidates, so there is no CPU meter slip or claim about which shot the
planner would choose on its own. Live contacts were observed at guest
branches with the preview inactive.

## What the scorer saw

The ground preview loop at `$81:AA46` stores a point on the first tick and
every third tick thereafter. In this approach it follows its own ground
step at `$81:B1F2`, using the terrain height without the live cup response.
The slow and fast previews both passed the scoring target at Z 0.353546.
In live play, the first nonzero lookup sent both rolls into the falling
path. The faster roll crossed the center before it had fallen far enough.
This is the first cup-related divergence that explains the fast pass. The
three-sample height failure is visible in the live branch even where the
preview's horizontal samples are close enough to earn a bonus.

| Shot | 240-tick guest minimum of scorer distance | Host extrapolated minimum | Final score |
| --- | --- | --- | --- |
| Slow roll | 0.00985529, sample 29 of 80 (zero-based) | No tail | 98.81726 |
| Fast roll | 0.08129593, sample 13 of 80 | 9.69245610, sample 92 | 96.75876 |
| Glancing roll | 0.04455187, sample 21 of 80 | No tail | 97.64927 |

These are the unrestricted ground scores with the planner's 240-tick
look-ahead. All three guest minima are below the 0.20 cup bonus cutoff.
The 120-tick preview also contained each of those minima. At 40 ticks
(14 samples), the fast roll qualified on a guest sample. The slow and
glancing rolls only reached the cutoff on the extrapolated tail (0.00985529
and 0.04452861 respectively, before applying Easy's corridor restriction).
The full preview shows that extrapolation was unnecessary to reward the
fast and glancing passes. The slow roll still led the full comparison.

The squared XY displacement in the score spans consecutive preview
samples. The live `$0300` comparison uses a sum of absolute per-tick
velocities at a particular point on the lip. Replacing the scorer's
penalty with that threshold would model the wrong branch. Reading the
preview's Z as the live height would also reject the observed slow entry.
This sample establishes a bonus on passes that fail to sink. It supplies
no observed worse CPU selection caused by that bonus, which is why the
scorer is deferred.

## Reproduction and observation

Build with `./tools/setup.ps1`. Generate the three local scenario recipes
with the following Python using the repository root as cwd. All input
frames are one-based. The captured state and host trace frames are
zero-based.

```python
from pathlib import Path
import json

out = Path("local/cup-audit")
out.mkdir(parents=True, exist_ok=True)
prefix = [(frame, 10, "start") for frame in (301, 451, 651)]
prefix += [(851, 10, "a"), (1051, 10, "a"), (1100, 45, "down"), (1155, 30, "right")]
prefix += [(frame, 10, "a") for frame in (1251, 1551, 1801, 2551, 3001, 3201)]
prefix += [(frame, 10, "a") for frame in range(4051, 9602, 150)]
for name, power_frame, aim in (
    ("slow", 10564, []),
    ("fast", 10584, []),
    ("off-fast", 10569, [(frame, 1, "right") for frame in range(10401, 10417, 3)]),
):
    events = prefix + aim + [(frame, 1, "a") for frame in (10445, 10540, power_frame)]
    scenario = dict(frames=10859, capture_from=10600, capture_to=10855, screenshot=10677,
                    events=[dict(frame=f, count=n, button=b) for f, n, b in events])
    (out / f"{name}.json").write_text(json.dumps(scenario), encoding="ascii")
```

Run `python tools/run_game_scenario.py local/cup-audit/slow.json --timeout 360`
and the other two recipes, then repeat with `--fallback`. The slow case has
`$DA4A = 1` at host frame 10677 and `$6B84 = 0` at 10695. The other two
have `$DA4A = 0` and `$6B84 = $FFFF` through frame 10855.

For each shot, two fresh native runs and one fresh interpreter-only run of
the probe produced identical guest branch and preview observations.
Full WRAM for frames 10600–10855, final SRAM and the screenshot also
matched an uninstrumented native run. The uninstrumented executable
SHA-256 was `a6cbd5b0382682fbde79f456802252a2cb4438c2d4e9fef6583b289c5260c9af`.
The probe executable SHA-256 was
`cabdb3a8597a507cc634aafdfa5d9792a9fa0523766fb93a1aca79164b69f0b7`.
The three ROM-free CPU checks and the opt-in Hard open-cup progression
test passed on the uninstrumented build.

Replay each run's `input.json` and `initial.srm` on the pinned core as in
[gameplay verification](gameplay-verification.md#reference-comparison).
Compare host frame N to Snes9x frame N + 1. Full WRAM first differs at host
frame 15 versus Snes9x frame 16. All 47 watched guest words matched frame by
frame for the selected 10600–10855 window on all three shots, including XYZ,
velocity, cup depression, sink state and winner. The pinned reference
reproduced the ordinary-input outcomes. The branch observations came from
the host.

For instruction evidence, the local probe used read-only pre-opcode hooks
during live play and the existing private rollback path for previews. Record
`$82:8BC0` for terrain activation, `$81:C04C` for the executed shot
(`$D9B4/$D9B6`, `$6B50/$6B52`, `$6B3A`), `$82:AD56` or `$82:ADB9`
for a nonzero lookup, and `$82:AE26` with carry for the actual height
comparison. Confirm entry at `$82:AE2B` and completion at `$82:AEAF`
or the return to aiming at `$81:A619`. The dispatched code for these sites
was interpreted in both guarded modes, as confirmed by hook hits in each.
If later promoted, the equivalent hook must fire at the actual decision in
compiled execution too. Keep raw logs, RAM dumps and captures local.

A reusable `CupAttempt` observation has the following fields.

- Replay identity, map, cup cell, active player, handicap and start state,
  plus chosen and executed shot parameters where both are available.
- First evidenced contact with frame, PC, XYZ, velocity, raw depression,
  adjusted surface height and shot state. Record a center decision and
  its carry separately so a tick that fails the gate can be followed
  through to a later successful tick.
- Final status of accepted, rejected, or unclassified. Entry requires
  the observed sink branch. A completed pass with the center branch and
  only failed height checks can record the height reason. A lip-only pass
  can record the observed contacts with the reason unset. Use unclassified
  when contact or shot completion evidence is missing.
- Optional preview evidence with look-ahead, guest sample count, sample
  provenance at the best distance and host score. Keep these away from
  guest contact and outcomes.

The scope was one ordinary solo map and ability-free ground rolls. Lofted
entry, abilities, multiplayer contact paths, slope variants and the complete
cup surface table were outside the live qualification.
