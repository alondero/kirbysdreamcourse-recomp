# One player versus CPU

Choose **1P VS CPU** on the title menu, below **1PLAY GAME**. The same menu then
offers **EASY**, **MEDIUM** and **HARD**; B returns to the title menu. After a
difficulty, the game's own two-player screens follow: **PLAY COURSE** (and
**EXTRA COURSE** once the ordinary save has unlocked it), course select, the
order roll and the handicap grid. Player 1 drives every menu. The CPU's
handicap column is fixed by its difficulty:

| Difficulty | Handicap column | Shot power cap | Lofted guide | Spin marker |
| --- | --- | --- | --- | --- |
| Easy | DIFFICULT end | 50 | 1 bounce | fastest |
| Medium | middle | 58 | 2 bounces | middle |
| Hard | EASY end | 63 | 3 bounces | slowest |

Choose **EXIT** on the handicap grid to see the course introduction and play.
The original game owns turns, collisions, scoring, hole progression, results
and the return to course select. In player 2's HUD name box the game's
"PLAYER 2" artwork is replaced with "CPU" over the difficulty, drawn with this
project's own lettering. The CPU acknowledges its winning hole scorecards after
two seconds; the human acknowledges their own.

Start opens **RESUME** and **EXIT MATCH** during a hole; in menus and results
Start keeps its original meaning. Backing out of the two-player menus to the
title menu also ends the match. Ordinary battery progress is retained in memory
and restored, byte for byte, when the match ends. The match starts from a copy
of the ordinary battery data, so unlocks match, and its own writes go to
`saves/cpu/save.srm`. The course-select win/loss tallies therefore start from
the ordinary save's two-player tallies in every new CPU session. Save states
and rewind are disabled during the match. Run-ahead remains unsupported.

## How the CPU plays

When the CPU's aiming turn starts it keeps still while it plans, then turns
the aim cursor with held and tapped Left/Right, waits briefly, and plays the
spin and power meters through the original controls.

Planning is off-screen. Once per frame, at the start of the frame, the CPU
takes a private rollback snapshot, copies a fixed planning image of work RAM
into place, writes one candidate shot's angle, loft, spin and power, runs the
game's own aiming preview (`$81:A9B8`) in the interpreter, reads the predicted
path and restores the snapshot. The frame then runs as if nothing happened:
end-of-turn work RAM, video RAM and audio RAM were byte-identical with and
without planning in the prototype comparison. The budget is a fixed count of
one preview per frame, never a clock, which keeps runs repeatable. Planning
latency therefore depends on the candidate count, not on host speed.

The planner's private snapshot is taken and restored in the same frame from
host memory, so it skips the snapshot guard's identity envelope and its
whole-snapshot CRC32. Other snapshots, such as save states, rewind and
netplay, keep the guard.

Measured on a Ryzen 9 3900X (Release build, Hard, course 1 hole 1,
77 previews; 2026-12-17):

| Planning cost per Hard turn | Median |
| --- | --- |
| One preview (fast runner, about 99,000 guest instructions) | about 2 ms |
| All previews | about 180-200 ms |
| Snapshot save, restore, planning-image copy and scoring | 17.6 ms (was 40.6 ms with the guard's CRC32) |
| The same previews through the bridge interpreter (`KDC_CPU_PREVIEW_BRIDGE=1`) | 12.7-18.7 s |

Inside a preview, the hardware multiply/divide registers the game uses take
about 2% of sampled time. The interpreter core and the preview's own memory
reads take the rest.

The handicap's guide level also sets how far ahead the CPU can judge a roll:
the whole roll (240 preview ticks) for Hard, about half (120) for Medium and
only the on-screen guide (40) for Easy. Past that point the CPU continues the
path in a straight line at the slowdown the guide shows. That guess cannot see
walls or slopes, which is what makes the shorter guides weaker. Lofted previews
stop after the handicap's bounce count, as the on-screen guide does.

| Difficulty | Candidates | Typical planning |
| --- | --- | --- |
| Easy | Direct ground shots at up to three nearest targets, neutral spin. Only the initial straight, forward part of a path counts. Coarse 4° refinement. | about 0.4 s |
| Medium | Up to four targets, ground and 30° loft, then side spin (and top/backspin for lofts). 2° refinement. | about 0.5-1 s |
| Hard | Up to four targets plus banks 45° either side, ground, 30° and 60° loft, spin. 1° refinement. | about 1-2 s |

Once a cup opens, the search and scoring focus exclusively on entering it;
nearby stars cannot displace it from the candidate budget or outweigh it with
multiple hits. Until then, enemies and opposing stars are targets. An unclaimed
enemy carrying an ability gets a small preference (8% in target ranking and
8 extra points on a 100-point hit), so it wins close choices without encouraging
large detours. Already-collected stars do not receive that bonus. Fast cup
passes and paths ending outside the map are penalized, and modest power wins ties. Five powers between a fifth
of the live cap and the cap are tried for each direction and loft, then the
best is refined over angle and power.

There is no random aim error. The CPU's execution slips by at most one frame:
the power meter moves one unit a frame, so the shot's power can be one unit
off; on lofted shots the vertical spin marker can stop one step off, more often
with the faster marker of a more handicapped column. Slips come from a
deterministic host generator, independent of the game's generator and the
clock, so restarting repeats them.

### Ability controls

During flight the CPU supplies ordinary player-two controller input. The game
still owns activation, consumption and ability physics. A deterministic choice
once per shot permits ability use on 1/8 of Easy shots, 3/4 of Medium shots and
all Hard shots; these are opportunities, not guaranteed activations. Easy tries
B once at a random time. Medium and Hard wait for a useful situation:

- Stone drops over a target; Needle stops a ground overshoot.
- Parasol brakes a descending overshoot. Fireball and Wheel extend a short roll
  only when the objective is ahead and sufficiently far away.
- Tornado and Hi-Jump help toward higher targets; Hard also tries them to extend
  short rolls.
- Spark and Freeze activate near collectibles, not as a way to enter the cup.
- UFO extends a short approach and ends flight over the target.

Medium makes intermittent Wheel/Parasol steering corrections. Hard reacts every
frame with a tighter tolerance, allowing more demanding curved approaches and
glides. The target list refreshes during flight, including when a new cup opens.
B is released between attempts, and unavailable abilities, finished shots,
demos and the human's turn are excluded.

Hard also plans Stone drops: when carrying usable Stone, it can choose a
lofted guide that passes directly above the cup and activate over it. This
opportunity scores below a predicted ordinary entry; extrapolated guide points
do not qualify. A synthetic regression requires Hard to choose this otherwise
poor loft only when it has Stone, then request the drop over the objective.

The aiming preview does **not** simulate ability effects. Stone planning and
live position/velocity feedback are heuristics, not a search of complete
ability-assisted trajectories. Terrain-specific tactics and measured success
rates remain unqualified.

## USA integration evidence

ROM identity was checked before investigation: SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.
Addresses were inspected with the local 65816 disassembler, then exercised in
the guarded runtime. ROM-derived disassembly, captures and recordings remain
under ignored `local/`.

- [Root menu](root-mode-menu.md): `$83:B71C` recomputes unlock flags
  `$EAA9..$EAB3` and builds the menu; `$83:B720` rebuilds it without that;
  `$83:BB44` is the shared menu routine and `$83:BBD8` runs after its entries
  are laid out, before the tilemap upload. The extension appends PRACTICE (6)
  and 1P VS CPU (7) there, or, after 1P VS CPU, relabels the entries
  EASY/MEDIUM/HARD (8..10) and sets `$EA8A` so B cancels as it does in the
  guest's submenus. At `$83:B74E` a difficulty is turned into result 1, the
  original two-player entry.
- `$83:B824` is the two-player submenu (EXTRA COURSE only when `$EAA9`);
  `$83:B83E` stores `$17FF = 1` after a choice. The CPU save session starts
  there. The next root-menu build ends it.
- Handicap words (0 = EASY end, 2 = DIFFICULT end): power `$ECFB/$ECFD`,
  guide `$ECFF/$ED01`, marker `$ED03/$ED05` (player 1/player 2). `$83:DD22`
  first draws the grid; the CPU's column is set there and again at `$83:DFC0`,
  which copies the active player's column into play each turn: power cap
  `$6B3C` (63/58/50), guide `$6ACC` (3/2/1 lofted bounces), marker `$6B5E`
  (3/2/1 frames per step).
- The two-player order roll sets `$23`/`$25` when its dice settle, before
  the screen accepts the press that confirms the order. The live fixture
  waits on that flag rather than on a frame offset.
- `$81:A619/$A680` delimit aiming entry and its input loop. `$1803 = 2` is the
  second player's word offset; `$17FF = 1` gates multiplayer; demo `$ED07` is
  excluded. `$D9B4/$D9B6` are aim and loft; `$D9B8/$D9BA` are spin selectors.
  `$81:B555` turns the aim: `$0067` bit `$0200` (Left) raises the angle,
  `$0100` (Right) lowers it.
- `$81:A9B8` computes the preview; `$81:AA0E` follows initialization of its
  tick limit `$6AD2`, where planning previews set the look-ahead. The path is
  `$6AEE` points in the `$B746..$CB46` arrays.
- Registry `$B4B8` identifies the cup as 8 and collectible enemies/stars in
  `$40..$57`; `$B4F8` maps them to type-$49 tasks. `$539C + task` records star
  ownership (0/1 = player star, 2 = unclaimed enemy). `$531C + task` is the
  enemy's ability (1..10, or 11 for roulette), cleared on collection at
  `$82:8AA8`. `$B538/$B578` hold cell coordinates. `$82:8B7A` changes the
  last enemy's registry ID to 8; cup recognition does not require its previous
  collectible task type to survive.
- `$82:C875` checks ability activation through tapped B (`$006B & $8000`).
  `$D9C4` is the current ability, `$D9C8` the active effect, and a negative
  `$D9CA` means activation is spent. `$DA4A`, `$D9EE` and `$D9D2 & 1`
  block activation. `$180B = 2` identifies player two's live physics state.
  `$D9F0/$D9F2`, `$D9F4/$D9F6`, `$D9F8/$D9FA` hold 16.16 XYZ;
  `$81:8805` adds signed `$D9D4/$D9D6/$D9D8` velocities to those coordinates.
  `$82:CF23` and `$82:D674` consume Left/Right for Parasol and Wheel;
  `$82:D515` handles ending UFO flight with B after activation.
  These addresses were rechecked against the supported ROM for this change.
- `$81:BFA9/$BFB5` handle spin input and confirmation; `$81:C005` handles
  power confirmation. `$81:C04C` starts shot conversion.
- `$83:D495` reads the hole winner's controller at `$004F + 2*$6B84`. CPU wins
  need an acknowledgement in `$0051`.
- Player 2's HUD name box is BG3 tiles `$108..$10F` (player 1's `$100..$107`).
  When player 2's top row matches player 1's (the game has just uploaded its
  own artwork), the host replaces the eight tiles once.

These hooks are game-owned and disabled outside CPU matches. Hardware
behavior, generated source and the interpreter fallback are unchanged. Future
native translation of these sites must preserve equivalent interception.

## Validation and limits

The [cup-entry audit](cpu-cup-entry.md) traces the guest's sink decision for
ordinary slow and fast rolls and compares it with the planner's scoring.

ROM-free tests cover the difficulty menu, entry into the original two-player
path, save isolation and both ways of ending a match, the planner's
one-preview-per-frame budget and invisibility, look-ahead per guide level,
the candidates each difficulty considers, the aim glide through Left/Right,
spin and power confirmation, scorecard ownership and the HUD name box. Target
regressions cover a cup competing with four closer stars, a cup whose previous
task is gone, and ability enemies versus ordinary enemies and collected stars.
Flight fixtures exercise all ten abilities, ownership and activation guards,
steering, mid-shot cup conversion, input-only mutation and repeatable difficulty
frequencies across 128 shots per difficulty.
Real-ROM checks are opt-in:

```powershell
$env:SNESRECOMP_ROOT = '<patched pinned framework>'
$env:KDC_TEST_CPU = '1'
$env:KDC_PRACTICE_ROM = '<verified USA ROM>'
$env:KDC_PRACTICE_EXECUTABLE = '<new executable>'
python -m unittest discover -s tests -p test_cpu_opponent.py -v
```

The live checks start through the new menu and the original two-player
screens, then require the CPU to collect a star naturally, the handicap to be
in play, and control to return to player 1. They compare repeated final work
RAM for all difficulties and native/interpreter work RAM for Hard. The
two-player screens are driven by frame offsets, but the order roll rolls its
dice before it accepts the press that confirms it, so the fixture waits for
the guest's settle flag (`$23`/`$25`) instead of guessing an offset. A natural
Hard match now continues through the open-cup second turn and advances to the
next map. A separate controlled fixture grants Fireball during that first shot
without changing its position, velocity, cup or activation fields; the game
must activate and consume it through CPU controller input. Its resulting WRAM
must match a repeat and an interpreter-only run.

On Windows, the Release build and the CPU ROM-free, natural-turn, preview-oracle,
Fireball activation and open-hole progression checks were exercised against the
verified USA ROM for this change. The practice menu/save lifecycle fixture also
passes. CPU-controlled play has no equivalent reference-emulator opponent;
comparisons here use this project's interpreter as the preview/execution oracle.
Stone-drop selection and timing are covered synthetically; a successful live
Stone landing and general ability success rates are not established.

This is a heuristic opponent. Real-course ability success rates, moving-target
prediction, water-specific strategy and measured win rates are not qualified.
The preview does not model all effects of hitting an enemy or the other
player. CPU planning state is host-owned, which is why ordinary snapshots stay
disabled during a match.

CPU behavior intentionally differs from the reference game, which has no CPU
opponent. No reference-emulator equivalence claim is made for CPU-controlled
shots.
