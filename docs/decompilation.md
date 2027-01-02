# Decompilation approach

Status: **Stage 1 is complete for the code of the USA game.** Maintained C in `src/` covers
all code that is known in the ROM, [unused routines](unused-code.md) included. The interpreter
still runs 13 instructions: twelve depend on processor modes, namely the first ones of reset and
the shell of the NMI, and one is a `BRK` that an unused routine runs into by mistake
(`recomp/code_coverage.toml`). Every scene unit is compared with the original bytes
instruction by instruction. See [What is not finished](#what-is-not-finished) for the limits
of that statement.

This page adapts the shared approach from
[automobililamborghini-recomp](https://github.com/alondero/automobililamborghini-recomp/blob/main/docs/decompilation.md).
The first part is project-neutral. The second records how this repository applies it
to a 65816 / SNES recompilation. The current generated report is the
[decompilation progress map](decompilation-progress/index.html).

## Why decompile when static recompilation already runs?

Static recompilation answers an execution question: it translates original
machine code into native code (or runs it through an interpreter fallback).
Decompilation answers an ownership question: it recovers what the program means.
The important product is not merely another way to run the game. It is readable
logic, named data, explicit invariants, and behavior that can be changed safely.

The practical benefits are:

- fewer fixed bank/address assumptions, processor-width assumptions, stack offsets,
  and instruction hooks;
- safer gameplay, rendering, input, and content enhancements;
- stable mod seams that can be documented without exposing raw WRAM addresses;
- better debugging because knowledge lives in types, names, tests, and invariants;
- deterministic comparison against the original program instead of repeated
  rediscovery;
- a cleaner preservation record for future ports, regional comparison (USA vs
  *Kirby Bowl* Japan), and research;
- eventually, the option to compile more of the game as ordinary native source
  rather than as machine-translated or interpreted 65816 output.

These benefits arrive incrementally. A project does not need to wait for 100%
coverage before a migrated system becomes easier to maintain.

## What 100% means

Three different measurements must not be conflated:

1. **Coverage:** every original code body, data layout, and asset reference has
   a readable owner.
2. **Assurance:** the reconstruction is verified. Behavioral equivalence
   (`behavioral`) is a useful intermediate stage. Byte-identical preservation
   (`matching`) is the stronger final evidence for code where the original bytes
   and build process are known.
3. **Execution architecture:** the game may still run through the `snesrecomp`
   pipeline and hardware runtime even after a function is reconstructed. Moving
   to a natively compiled decompilation runtime is a separate migration.

A clean 100% target therefore means more than translating every function once.
It means a coherent source baseline, correct data ownership, a reproducible
preservation check, and a clear separation between retail behavior and port
enhancements. Enhancements should layer on top of that baseline rather than
being hidden inside it.

Data and assets are part of the complete preservation target, but the progress
report measures declared code entries and (once bounded) code bytes first. Data
coverage should be added only after data ownership is defined well enough to
measure honestly.

## Rules of the approach

1. **Migrate complete behavioral units.** Do not call a convenient block a
   function when the original boundary is unknown. Shared tails, alternate
   entries, and fall-through paths belong to the same analysis until their
   relationship is proven.
2. **Evidence precedes names.** Unknown fields remain unnamed. Generated C,
   disassembler output, and AI-assisted analysis are leads, not proof.
3. **Use an independent oracle.** Compare persistent memory (WRAM/SRAM),
   registers/flags, and ordered service/hardware calls against the original
   65816 body or a pinned reference emulator. The oracle must not reuse the
   production reconstruction as its own evidence.
4. **Preserve original entry behavior.** Entry bank/address, `$00`/`$80` mirror
   behavior, accumulator/index widths (`M`/`X` flags), data bank (`DBR`), direct
   page (`DP`), byte order, field widths, units, timing, and failure behavior
   remain compatibility requirements.
5. **Separate retail behavior from enhancements.** A behavior-preserving core
   comes first. Port settings and enhancements enter through explicit,
   documented seams.
6. **Keep host services outside gameplay.** Devices, files, windows, renderer
   backends, Android lifecycle, netplay transport, and frontend policy remain
   host-owned. Guest source owns game rules and game state.
7. **Treat regions as separate until proven.** *Kirby's Dream Course* (USA) and
   *Kirby Bowl* (Japan) are distinct ROMs with different sizes and layouts. A
   matching name or instruction sequence does not authorize installing one
   region's replacement at another region's address.
8. **Move settled knowledge into durable form.** The result belongs in source,
   tests, symbol data, and stable documentation rather than only in a pull
   request or investigation note.

## Stages

### Stage 0: inventory and boundaries

Build a trustworthy symbol table in [recomp/symbols.toml](../recomp/symbols.toml),
correct split or merged functions, identify alternate entries, and record bank,
`M`/`X` width assumptions, and static callers. Classify stubs, native runtime
replacements, overlaps, and unclassified bytes. This stage is not optional:
bad boundaries make later percentages meaningless.

### Stage 1: behavioral source ownership

Recover a complete unit in readable C source. Preserve unknowns explicitly.
Compile it against the existing runtime/harness without hiding retail behavior
behind enhancement flags. Mark it `status = "behavioral"` in
[decompilation.toml](../decompilation.toml).

### Stage 2: independent equivalence

Build a deterministic oracle that executes the original 65816 body (via the
interpreter or pinned reference emulator) and compares persistent state,
register/flag outputs, and ordered hardware/service calls across broad inputs.

### Stage 3: byte-matched preservation

Where a reproducible 65816 build target exists, verify that the reconstructed
source compiles back to identical original bytes for the verified USA ROM. Only
then promote the entry to `status = "matching"`.

### Stage 4: native integration

Decide whether the executable still needs machine-translated or interpreted
runtime plumbing. A complete decompilation can initially continue through
`snesrecomp` for compatibility. Replacing emulated memory and register state
with native objects is a separate architectural migration and should not be
pretended to happen automatically at 100% source coverage.

Recovered C charges and checks the clock before each instruction, because an HDMA
slot, NMI or IRQ may fall between any two. Stage 4 drops that work where the beam has
nothing to say. `KDC_STAGE4_NATIVE=0` turns all of it off for a comparison; recovered C
then settles every instruction and uses the runtime's bus. Interpreter fallback runs no
recovered C, so nothing here affects it.

#### Quiet windows and direct memory

These apply to every unit on `src/decomp_65816.h` without a change to the unit:

- **Quiet window.** When `GuestDeadlineDue` finds nothing due, it notes the clock of
  the next DRAM refresh, HDMA slot or end of the field. Until then `GuestBoundary`
  returns at once. There is no window in an interrupt handler or while an IRQ is armed
  or an NMI is queued. An access to `$2000`-`$5FFF` ends the window, because it may
  change any of that, after it has brought the beam up to the instruction.
- **Direct memory.** `BusRead` and `BusWrite` access work RAM and LoROM ROM themselves.
  They charge the same clocks and leave the same value on the bus. Registers, cartridge
  RAM and unmapped addresses still go to the runtime, and so does everything in a trace
  build or with a memory log on.

A body may not carry a window across the interpreter: `GuestEnter` starts without one,
and `GuestRunOriginal` drops it. A unit with its own yield stack calls `GuestBeginBody`.

`src/decomp_stage4_entries.c` adds entries inside two routines that the interpreter
otherwise finishes: the waits for a frame, and the scheduler's pass after each task.

#### Stage 4 spans

A hot loop can go further. `src/decomp_sprite_queue_native.h` is the example:

1. **Cut the loop into spans** well below a scanline (1,364 master clocks). A span
   may touch only WRAM and ROM, never a register.
2. **Compute first.** Work out the result and the exact cost in fetched bytes,
   internal cycles and data bytes. Refuse any case the span does not model.
3. **Reserve.** `GuestQuietUntil` gives the clock up to which nothing can observe
   or interrupt the CPU. It leaves room for one DRAM refresh, and is zero in
   interrupt handlers and while an IRQ is armed.
4. **Commit everything at once**: memory, registers, flags, open bus and clocks.
   Memory accesses keep their original order, so aliasing behaves the same.
5. **Otherwise change nothing** and let the instruction-level body run the span.

The instruction-level body stays as the reference. The oracle compares it with the
original code, then compares both forms on random input interrupted at random
clocks: they must stop before the same instruction in the same state. It also
checks that the spans really ran. `tests/test_stage4_oracles.py` does the same for
quiet windows, direct memory and the added entries, over every recovered unit.

Profile before choosing a loop: [guest-performance.md](guest-performance.md#recovered-c-on-the-bridge-issue-223)
shows that the busiest code was not the code we expected.

## Measurement contract

The checked-in [decompilation registry](../decompilation.toml) is the source of
truth for complete source replacements. The generated report reads that registry,
[recomp/symbols.toml](../recomp/symbols.toml), and the `recomp/bank*.cfg` files.
It reports:

- **function entries:** complete source-owned entries divided by independent
  declared entries. A replacement can list non-independent split fragments in
  its `absorbs` field; those fragments are excluded from the denominator instead
  of being counted as remaining work;
- **code bytes:** ranges covered by complete source replacements divided by
  declared function ranges (unioned within each bank/section so overlaps are not
  counted twice). The Stage 0 inventory supplies the bounded denominator; bytes
  outside inventoried ranges remain unclassified rather than guessed;
- **byte-matched bytes:** the subset with byte-identical preservation evidence;
- **overlapping declarations:** bytes named by more than one entry, reported
  separately rather than counted twice in the headline percentage;
- **mixed-source bytes:** source coverage that also has a non-source
  declaration, kept visible instead of silently claimed as exclusive ownership;
- **all game code:** every instruction the [scene lifter](scene-lifter.md) reaches,
  split into maintained, lifted and interpreted code by bank
  (`recomp/code_coverage.toml`). This is the honest denominator for "how much is
  decompiled": the symbol inventory above lists only 60,554 of about 179,000 code bytes;
- **unclassified bytes:** bytes inside a bounded code section but outside every
  declared function range;
- **observer hooks (`entry_hook`):** presentation observers declared in
  `recomp/bank*.cfg`. There are none; recovered C reports to the presentation
  itself. Any that return are listed and **never** counted as decompilation
  replacements;
- **recovered entries:** PCs in `src/recovered_entries.c` where the interpreter
  runs recovered C. Many are single blocks, so this is not a replacement count
  either. See [Recovered entries](#recovered-entries).

A percentage is evidence about declared code only. It is not a claim that data,
assets, regional builds, or native runtime integration are complete.

## Kirby's Dream Course application

Current honest status:

- **Verified primary target:** `Kirby's Dream Course (USA).sfc` (1,048,576 bytes,
  Fast LoROM, SHA-256 `0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`).
  *Kirby Bowl* (Japan) is a separate 1,310,720-byte ROM
  (`6c59767463e3d210dc24b5b341cc13b4972b07cec6ba70863b9a5c0af3b3b40a`) and runs
  through the interpreter in its own namespace.
- **Declared symbols:** [recomp/symbols.toml](../recomp/symbols.toml) is a
  generated Stage 0 whole-ROM inventory with 1,178 non-emitting function entries,
  1,193 entry-width variants, 32 physical LoROM banks, 82 declared overlap
  groups, 22 unresolved transfer records, and 60,554 unioned attributed ROM
  bytes. 986 entries currently have statically complete boundaries and 192 are
  partial; 988,022 bytes remain
  unclassified. Rows record bank-local range kinds, entry/exit width evidence,
  terminal control-flow exits, static callers, evidence, and caveats. `complete`
  is only a static boundary claim, not behavioral ownership or oracle evidence.
  `partial` marks unresolved/dynamic control transfers or unproven callee-exit
  widths. Terminal mnemonics describe decoded control-flow exits; in partial rows
  they can include call or branch truncation sites, and `INFINITE-LOOP` marks a
  closed decoded control-flow cycle.
- **Complete behavioral replacements:** see the [progress map](decompilation-progress/index.html)
  for the count. Nine inventory entries are not counted. The vectors `I_RESET` and `I_NMI`, and
  `ResetStart` and `NmiStart` behind them, begin with the processor-mode instructions of reset and the NMI. `KdcFn_80D8A6`,
  `KdcFn_81CD9C`, `KdcFn_81D29C`, `KdcFn_82A96B` and `KdcFn_82AD6B` are not functions: the
  static scan read past the ends of jump tables, and the addresses hold data or the middle of
  an instruction.
- **Hooks:** the USA game runs with no instruction hooks. The recompiler
  configuration has no `entry_hook` lines, and the host stops at startup if a
  feature subscribes to a PC outside recovered code. Two cases still use
  interpreter hooks: the interpret-everything reference (`--fallback`), which
  runs no recovered code, and the *Kirby Bowl* ROM, which has none.
- **Enhancements:** optional features in `src/` (widescreen, HD textures, orbit
  camera, practice, replays, CPU opponent, extra courses, regional scenes,
  faster transitions) are port enhancements and host integrations, not retail
  65816 function replacements.

### Two kinds of units

| | Older units | Scene units |
| --- | --- | --- |
| Recognized by | rows in `src/recovered_entries.c` and `recomp/bank*.cfg` | a `KdcRoutine` table at the end of the file |
| Covers | sprites, projection, physics, aiming, sound, math, special floors | everything else: boot, game flow, menus, screens, actors, abilities |
| Proof | `tests/test_decomp_guest_units.py` | `tests/test_scene_lifter.py` |

Both are committed, named and maintained by hand. The scene units were drafted from lifted C:
a private tool put in the names, notes, comments and constants that were written for each
routine after reading it, and folded repeated instructions into loops. The files are now the
source; nothing generates them again. [Reading and changing recovered code](reading-recovered-code.md)
explains a line of it, where its names live and how to change it.

### What is not finished

- **The C is written at the level of the processor.** One call stands for one instruction, so
  that registers, cycles and frame deadlines stay exact. Names, comments and control flow
  explain the logic, but it has no types of its own yet. That is Stage 4. The place of each
  original instruction is still in the code, as its [PC tag](reading-recovered-code.md#one-line).
- **Some words have no name.** `recomp/readability_exceptions.toml` lists each with the reason.
- **Names rest on reading.** The oracle proves what the code does, not what we call it. Each
  page in `docs/` lists its open questions, such as actors whose picture was never identified.
- **No byte match.** No entry is `matching`; there is no 65816 build of the source.
- **Unreached code was found by hand.** The gaps between the known routines were read; a small
  routine could still hide among data. See [unused-code.md](unused-code.md).
- **Data is not decompiled.** Graphics, maps, music and scripts are read from the ROM.
- **Kirby Bowl** (Japan) runs through the interpreter.

### Recovered entries

`hle_func` in `recomp/bank*.cfg` replaces a routine for callers. The interpreter
drives this game's tasks and also reaches code by jumps, fall-through and
resuming after a frame deadline, and those arrivals ran the ROM's bytes. That is
why instruction hooks were needed. `src/recovered_entries.c` lists PCs that
recovered C owns however the interpreter arrives:

- the body runs from that PC to the routine's return, or to a call or wait where
  it hands back to the interpreter;
- a body can decline, for example in an unsupported processor state. The
  interpreter then runs the original instruction;
- one owner per PC. Registration failure stops the host. `src/scene_entries.c` adds the
  entries of the scene units, which skip every PC that an older unit owns.

The seam is `patches/snesrecomp-recovered-entry.patch`; the framework's HLE
function guide, which it extends, specifies it.

Optional features act at **flow points**: places in the game's own flow, named by
original PC, such as "a hole is loaded" or "the root menu returned a choice".
A feature subscribes with `KdcFlowOn()`. Recovered C announces the point with
`KdcFlowReach()`, and a handler can edit guest state or call `KdcFlowRedirect()`
to continue elsewhere. `KdcFlowOnInside()` subscribes to a point in the middle of a
recovered routine; it hooks the interpreter too, so it is only for options in use. To add a point, recover its block in
`src/decomp_course_flow.c`, list it in `src/recovered_entries.c`, and add an
oracle unit.

A block must hand a call to the stream decoder at `$80:9F18` to the interpreter.
Below a compiled caller the decoder runs as one step and passes the frame
deadline. The oracle rejects a body that calls it directly. The same holds for any
routine that may wait for a frame.

## Adding a replacement in this repository

1. Select a complete unit using maintenance impact, feature value, behavior risk,
   and oracle feasibility.
2. Prove its bank/address, `$00`/`$80` mirror exposure, boundaries, `M`/`X`
   widths, `DBR`/`DP` assumptions, incoming edges, outgoing calls, data
   references, and failure behavior against the verified USA ROM.
3. Add or update its symbol entry (and verified `size`, if known) in
   [recomp/symbols.toml](../recomp/symbols.toml). `python tools/name_inventory.py` names it after
   its C function.
4. Add or update its `[[replacement]]` entry in
   [decompilation.toml](../decompilation.toml) with `symbol`, `label`, `unit`,
   `status`, `source`, `documentation`, and `verification`. Use `behavioral`
   until a byte-matched preservation check exists; reserve `matching` for that
   stronger state.
5. Implement the complete replacement in readable C guest source. Keep host
   settings and diagnostics behind narrow value-returning queries.
6. Build an independent oracle against the original 65816 body (interpreter or
   pinned reference emulator) and compare persistent memory, flags/registers,
   and ordered hardware/service calls.
7. Run the focused test first, then the normal build and scenario checks (see
   [gameplay verification](gameplay-verification.md)) when the change can affect
   the running game.
8. Regenerate and verify the progress report:

```text
python tools/build_decompilation_progress.py
python tools/build_decompilation_progress.py --check
python -m unittest tests.test_decompilation_progress -v
```

The generated HTML report is checked in so a reader can inspect the current map
without Python, a ROM, or a build tree. It contains no ROM bytes.

## Regenerating the Stage 0 inventory

The inventory generator needs the verified USA ROM locally; the ROM is not stored
in this repository. Prepare the pinned patched framework once, then regenerate
and audit the checked-in metadata:

```text
python tools/setup.py --framework-only
python tools/generate_decompilation_inventory.py --rom "Kirby's Dream Course (USA).sfc"
python tools/generate_decompilation_inventory.py --rom "Kirby's Dream Course (USA).sfc" --check
python tools/audit_decompilation_inventory.py
python -m unittest tests.test_decompilation_inventory -v
```

The generator enforces the target SHA-256, writes non-emitting metadata, and
records unresolved transfers instead of guessing targets. Discovered rows use
`inventory = true` so they do not change the execution tier. `I_NMI` keeps the
pre-inventory `force_lle` behavior by using `inventory = false`; as before, the
build promotes only `I_RESET` in its local copy. The audit command is ROM-free
and validates the schema, range sizes, width variants, physical LoROM aliasing,
and explicit overlap groups.

## Shared portable interface contract

This repository uses the same registry shape and semantics as
`automobililamborghini-recomp`:

- a versioned `decompilation.toml` registry at the project root
  (`schema_version = 1`);
- complete replacement entries with `symbol`, `label`, `unit`, `status`,
  `source`, `documentation`, and `verification` (plus optional `absorbs` and
  `notes`);
- identical `behavioral` and `matching` status meanings;
- a deterministic, self-contained HTML report generated by
  `tools/build_decompilation_progress.py`;
- overlap-aware byte measurement and explicitly reported unclassified bytes;
- no hand-edited percentages.

The generator supports both the SNES `[[func]]` layout in
[recomp/symbols.toml](../recomp/symbols.toml) and the portable `[[section]]`
symbol table layout used by `automobililamborghini-recomp`.
