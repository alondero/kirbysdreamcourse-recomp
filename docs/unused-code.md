# Unused code

Call-following finds the code that the game runs. The ROM holds a little more: routines that no
call, jump, table or script is known to reach. They were found by reading every gap between the
known code and data of banks `$80` to `$87`, and are listed at the end of
`recomp/scene_entries.txt`. They are decompiled like the rest, so that no code is left out, and
the same oracle compares them with the original bytes.

`src/decomp_unused_code.c` holds those of banks `$81`-`$87` that lie between the units of the ball
physics, and a few loose ones. `src/decomp_engine_entries.c` holds those of the engine in bank
`$80`. Others are in the unit whose code surrounds them; their comments say
that no caller is known.

## What they show

- **Older ways to do things.** `$82:C852`, `$82:D965` and `$82:D981` are the tests for water, belts
  and spinners, but for the floor before the present one. `$82:E5B1` is another way to search the
  drawing order.
- **A switched-off effect.** `$81:93A5` changes the ball's velocity at random after 16 calls. An
  `RTS` in front of it keeps it from running. A gust of wind is a guess.
- **A test aid.** `$82:F302` fills the live ball's state with `$9999`.
- **A mistake of the original.** The random-order routine at `$80:8EDD` calls its helper with 8-bit
  index registers. The helper's `LDX` that returns to the first place has a 16-bit operand, so the
  CPU would take its second byte for a `BRK`. The game shuffles elsewhere, so it never shows.

## Limits

- "Unused" means that no reference was found. An address that is computed or stored in an unusual
  way could have been missed.
- Bytes that decode as code by chance were told apart by hand: from what surrounds them, and from
  whether their branches and calls lead to code. The gaps that remain hold tables, graphics
  layouts, scripts and text.
