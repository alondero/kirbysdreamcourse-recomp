# Reading and changing recovered code

The files `src/decomp_*.c` are the game's own code as C. This page is what you need to know to
change one without looking up what an address means.

## One line

```c
    LdxAbs(cpu, 0xc676, WAITING_PLAYER);
    LdaAbsX(cpu, 0xc679, PLAYER_GRAVITY);
    GUEST_CALL(JslBody(cpu, 0xc67c, CupBallTask));
    SetTaskUpdate(cpu, 0xc680, AT(StarRideUpdate));
```

(An illustration, not a quotation.) Each helper stands for one instruction of the original, or a
frequent group of them, and is explained where it is defined: `src/decomp_65816.h` for
instructions, `src/decomp_scene_ops.h` for tasks, waits, pictures and sound.

| Part | Meaning | Do you need it? |
| --- | --- | --- |
| `LdxAbs` | the operation: load X from memory | yes |
| `0xc676` | the **PC tag**: where the original instruction is | no, see below |
| `WAITING_PLAYER` | what the operand is | yes; this is what a change is about |

**PC tags are the one kind of address left in the code, on purpose.** Each instruction can be
the one where a frame ends, and the game then goes on from exactly there. A tag also leads from
a line to the original and to a trace. You never have to work one out to understand a line.

## Where names live

| What | Where |
| --- | --- |
| Work RAM and tables that several units use | `src/decomp_scene_memory.h`, the memory map, by address |
| Hardware registers | `snes/snes_regs.h` of the framework, which `src/decomp_65816.h` includes |
| Those of one unit | the enums at the top of the unit |
| Scratch words of one routine (direct page `$00-$7F`) | an enum inside the routine: they are its local variables |
| Words of a task (`TASK_WORD_A` ... `TASK_WORD_J`) | an enum next to the task's routine, because each kind of task uses them its own way |
| Addresses of routines | `AT(Routine)`, from `src/decomp_routines.h`, which `tools/build_routine_addresses.py` writes |
| Places inside a routine | `WITHIN(Routine, NAME)`, `SetTaskReturnBehindJump`, `SetTaskResumeHere` |
| Functions of the inventory (`recomp/symbols.toml`) | the names of the C functions; `tools/name_inventory.py` puts them there |

- A name records what the code does with a word, not what we suppose. If evidence is missing,
  the address stays and `recomp/readability_exceptions.toml` says what is unknown and why.
- A word "per player" has player 2's copy two bytes on: `PLAYER_X_CELL + PLAYER_2`. The ball in
  play has a live record (`X_CELL`); `src/decomp_player_state.c` copies it from and to the saved
  one (`PLAYER_X_CELL`) of `LIVE_PLAYER`.
- One word can have two names where the game uses it for two things. Use the one that fits.

## Changing something

1. Find the system by its page in `docs/` or by a name: `grep -rn PLAYER_GRAVITY src`.
2. Changing a value, a condition or an operand keeps its line and its tag.
3. **New instructions** take the tag of the original instruction they stand before. They never
   get an invented one: a tag tells the game where to go on.
4. A frame can end at any tag. The rest of that routine then runs **from the ROM's bytes** up to
   the next entry or resume point that the C owns. A change inside a long routine can therefore
   be skipped in some frames. Put new behavior at a routine's start or at a
   [flow point](decompilation.md#recovered-entries), or make the change hold whichever version
   finishes the routine.
5. A change of behavior makes the oracles fail (`tests/test_scene_lifter.py`,
   `tests/test_decomp_guest_units.py`): they compare with the original. That is their purpose; an
   intended difference belongs behind an option, see
   [the rules of the approach](decompilation.md#rules-of-the-approach).
6. A pure renaming must leave the compiled objects as they were. That is a quicker and stricter
   check than any test.

Mistakes of the original game are kept. They are collected in the
[issue on original bugs](https://github.com/alondero/kirbysdreamcourse-recomp/issues/238).

After adding, moving or renaming a routine:

```text
python tools/build_routine_addresses.py
python tools/name_inventory.py
python tools/build_offscreen_names.py
python tools/build_decompilation_progress.py
```

## What the lint checks

```text
python tools/check_readability.py                    # everything that is not excused
python tools/check_readability.py src/decomp_shot.c  # one unit
```

It finds routines and labels named after an address, raw addresses in statements, and memory
accesses whose operand is a bare number. `tests/test_readability.py` runs it, so new code has to
name what it uses or add an exception **with a reason**. An exception that matches nothing any
more is an error too. PC tags, resume labels and the tables that tie a routine to its place in
the ROM do not count.
