# The warning screen at reset

`src/decomp_copy_warning.c` covers `$84:8000`-`$84:804E`.

## When it appears

The reset code at `$80:800B` tests the machine before the game starts:

1. It writes `$70` to `$70:1FF0` and `$71` to `$70:3FF0`, then reads the first address again. The cartridge
   has 8 KB of SRAM, so both addresses are the same byte and the second value must be there.
   If it is not, the memory is larger than on the cartridge. That is how a copier or an emulator
   with a wrong SRAM size looks. The code jumps to `CopyWarningScreen` at `$84:8000`.
2. It reads the region bit of `STAT78`. On a PAL console it jumps to `$86:8000`, which loads
   another picture and then enters `BootWarningShow` at `$84:8031`.

Both jumps come with a new stack and direct page, 1024 bytes below the old stack.

## What it does

Both screens use background 3 alone, in mode 1:

| Step | Copy check | Region check |
| --- | --- | --- |
| Picture, compressed | `$93:CB31` | `$93:EACA` |
| Upload list | `$84:804F` | `$86:8035` |
| Five colors | `$98:F850` | `$98:F858` |

`BootWarningShow` turns the NMI on, starts a fade-in and stays in a loop of one instruction.
The NMI finishes the uploads and the fade. Nothing leads out of the loop but a reset.

## Oddities of the original

- The loop that copies the colors pushes the accumulator each time and never pulls it. As nothing returns,
  it does no harm.

## Open questions

- The texts of the two pictures. They are compressed graphics, and no recorded run shows them.
