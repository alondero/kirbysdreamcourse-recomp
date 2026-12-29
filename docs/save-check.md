# The second check of the program

`src/decomp_award_code_check.c` is one routine, `$87:8000`, called by the draw routine of the award star at
the moment the star bursts.

## Order of events

1. When the game starts, `$81:8000` adds up the code that looks for copiers and other regions. The
   difference from the right sum goes to `ROM_CHECK` (`$3798`); zero is good.
2. At the first award `AwardCodeCheck` looks at `ROM_CHECK` again. If it is zero, it also adds up the
   routine in step 1, as 26 overlapping words, and compares the sum with the word at `$87:8039`.
3. If either test fails, it clears 8 KB of save memory from `$70:0000`, writes `$1234` to `$24` and `$0200`, clears `$9E` and
   `$4B`, and stops the processor.

So the check catches a copy whose first test was patched out. It also fires for other changes: the words
overlap, so the sum covers `$81:8000`-`$81:801A`. A hack or port that changes one of these bytes in the ROM
image has to correct the word at `$87:8039`.

## Other effects of `ROM_CHECK`

The value is also read in these places. If it is not zero:

| Place | Effect |
| --- | --- |
| `$80:C812` | a missed turn gives back one point of energy only |
| `$80:F45C` | save memory is erased at game over |
| `$80:F603` | no stars for the cup |
| `$80:F610` | no extra life for a hole in one |
| `$82:8B41` | no reward for a foe |
| `$85:9E75` | only Quit can be chosen after game over |

`$80:F649` and `$80:F690`, in the same routine as the stars for the cup, read it too.

## Open questions

- What the writes are meant to do. `$24` is `REQUEST_WRITE`, `$0200` the first of `VRAM_REQUESTS`, `$4B` `LAG` and
  `$9E` `LAYOUT_BANK`: words of the upload queue and the frame, but the processor stops right after them.
