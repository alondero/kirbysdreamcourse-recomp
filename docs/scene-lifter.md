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
| `ownership.py` | Reads which code hand-written units recover: the `KdcRoutine` tables in `src/`, the ranges in `tests/decomp_guest_units_test.c`, `decompilation.toml` and the `hle_func` rows. |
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

A row of a `KdcRoutine` table states what the interpreter needs to enter the C and to go on
behind it:

- **The frame size:** the bytes that the return pops, 2 for `RTS` and 3 for `RTL`. If the C
  ends in a hand-written unit, this is that unit's size. 0 means that the C never returns:
  it always leaves for the interpreter first. The lifter stops if it cannot tell the size,
  or if a row in `src/` states another one.
- **The status:** M and X as they are at the routine's top. A resume point where one of them
  is set has its own, `WITH_STATUS(pc, status)`. An entry reached in another state declines,
  and the interpreter runs the original.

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
2. Write `src/decomp_<unit>.c` from them. Name routines, memory and constants that the
   evidence supports, explain what is not obvious, and document the unit. Replace
   instruction sequences by what they compute only where the exact timing survives.
3. End the file with the `KdcRoutine` table of its routines, `kdc_<unit>_routines`, in the
   format of the generated files. Add the file to `KDC_MAINTAINED_SCENES` in
   `CMakeLists.txt` and declare what other files call in a header.
4. Remove the routines' names from `recomp/scene_names.toml`, add rows to
   `decompilation.toml`, and update the coverage and the report.

The lifter reads the tables. It writes no C for those routines, calls them by their names
and registers their entries, but still follows their code. So the test below compares a
maintained scene unit with the original like lifted code, and it also fails if a table lists
an address that is not code.

The units of bank `$82` were made this way: `course_entry`, `course_objects`, `shot`,
`abilities`, `reactions` and `map_select`. A private script drafted them from the lifted C
with the names and comments that were written for each routine. It put in names of memory,
calls and poses, and folded repeated stores into loops. The files are now the source;
nothing generates them again.

Names for routines and memory that stay lifted go to `recomp/scene_names.toml`, with their
source.

## Evidence

`tests/test_scene_lifter.py` lifts the ROM, compiles the C and runs it against the
original bytes on `interp816`, from random machines that start at every routine and resume
point. Registers, flags, CPU cycles and master clocks must agree before every instruction,
and memory and hardware writes at the end. Branches go random ways and calls that leave the
lifted code return random registers, so the test reaches every lifted instruction and fails
if one is missed.

The C is entered through the entries that `src/scene_entries.c` installs. When it returns,
the frame size has to lead to the PC at which the original continues. Where the C ends in a
hand-written unit, the target must be the original's too, and the original runs on to its
return to check the size. `tests/scene_arrivals_test.c` runs a few of these cases on the
framework's real interpreter bridge with all units, once for every instruction at which a
frame's deadline can interrupt them.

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
