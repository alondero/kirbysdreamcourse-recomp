# Scene lifter

`tools/scene_lifter` translates the game code that no hand-written unit owns into
structured C. `tools/setup.py` runs it during every build with a ROM, writes the result
to `local/<name>/generated/scenes/` and compiles it into the game. The output is
generated game source: it stays private and is never committed or uploaded.

With it the whole game runs from C, except twelve instructions that depend on processor
modes: the reset code up to its `REP #$30`, and the `JMP`, `PHP`, `REP` and `RTI` of the NMI.
The interpreter runs those. It also finishes a routine that a frame's end interrupts, up
to the next PC where C can be entered, as it does for hand-written units.

This is a step towards decompilation, not the end of it. Lifted C has the original's
control flow as loops and conditions and uses named helpers for waits, tasks, uploads and
sounds, but most routines and fields still have addresses for names. A unit counts as
decompiled once it is maintained source in `src/`; see [decompilation.md](decompilation.md).
The [progress report](decompilation-progress/index.html) shows both shares.

## Stages

| Module | What it does |
| --- | --- |
| `rom.py` | Decodes instructions of the verified image. |
| `ownership.py` | Reads which code hand-written units recover: the ranges in `tests/decomp_guest_units_test.c`, `decompilation.toml` and the `hle_func` rows. |
| `code_map.py` | Follows control flow from the task table, calls, jump tables, callbacks and `recomp/scene_entries.txt`, with the register widths of each instruction. |
| `routines.py` | Divides the unowned instructions into routines and finds those that wait or leave through a pointer. |
| `structure.py` | Writes one routine as C. |
| `emit.py` | Writes the files, their tables of entry points and the task services that the game copies to RAM. |

`src/decomp_65816.h` and `src/decomp_scene_ops.h` hold the helpers that the C uses.
`src/scene_entries.c` registers every routine and resume point as a recovered entry.

A routine that waits cannot return to its C caller: another task runs, or the frame ends,
first. Its caller pushes the original return frame, hands over to the interpreter
(`JSL_AWAY`, `SLEEP`, `SHOW_FRAME`) and is entered again at the return address, a `case`
label in `GUEST_RESUMABLE`.

## Commands

```bash
python -m tools.scene_lifter --rom "Kirby's Dream Course (USA).sfc" --out local/scenes
```

```bash
python -m tools.scene_lifter --rom "Kirby's Dream Course (USA).sfc" --coverage
```

The second updates `recomp/code_coverage.toml`, which the progress report reads. It holds
counts only. Run it, and then `tools/build_decompilation_progress.py`, after moving code to
a hand-written unit.

## Turning lifted code into a unit

1. Generate the C and pick routines that belong together.
2. Move them to `src/decomp_<unit>.c`. Name what the evidence supports, replace
   instruction sequences by what they compute only where the exact timing survives, and
   document the unit.
3. Declare its ranges in `tests/decomp_guest_units_test.c`, register its entries and add
   its rows to `decompilation.toml`. The lifter then leaves that code alone.

Names for routines and memory that stay lifted go to `recomp/scene_names.toml`, with their
source.

## Evidence

`tests/test_scene_lifter.py` lifts the ROM, compiles the C and runs it against the
original bytes on `interp816`, from random machines that start at every routine and resume
point. Registers, flags, CPU cycles and master clocks must agree before every instruction,
and memory and hardware writes at the end. Branches go random ways and calls that leave the
lifted code return random registers, so the test reaches every lifted instruction and fails
if one is missed.

What it does not show:

- Reads of hardware registers return the same random values to both sides, so the sound
  chip's answers are not compared here. The test does require the SPC to have run up to the
  start of an instruction that writes one of its ports. Compare whole runs with
  `KDC_FRAME_LOG` (CPU clocks, registers and position after each frame) and
  `SNESRECOMP_LLE_BOUNCE=0`, which interprets everything. Include a game that is restarted
  in the same process: `test_editor_shared_two_enemy_hole` in `tests/test_practice.py`.
- Code that nothing reaches statically and `recomp/scene_entries.txt` does not list would
  stay interpreted. Recorded runs of all courses, both player modes and the attract mode
  executed no such code.
