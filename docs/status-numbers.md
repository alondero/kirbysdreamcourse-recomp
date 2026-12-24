# The contents of the status bar

`src/decomp_status_numbers.c` fills the status bar and the star columns. When the bar is shown and hidden
is decided in `src/decomp_status_bar.c`.

## What is drawn

| Players | Bar | Outside the bar |
| --- | --- | --- |
| one | energy (0-4), hole, number of the shot, lives | |
| two | energy of both (0-6), stars of the match | stars of the hole at both edges |

The bar is a block of tiles at `$E2DC`. `StatusBarOpen` decodes it at the start of a hole and fills its empty
tiles with the scenery behind it. `StatusBarText` draws everything anew.

The star columns are a copy of two times two tile columns, 20 rows high, at `$E9DC`. `StarColumnsClear` takes the
scenery, `BuildTwoPlayerStarColumns` draws a large star for each five stars and a small one for
each that is left, and `UploadTwoPlayerStarColumns` sends both to video memory.

## Numbers

`NumberToDigits` splits a number into five digits at `$40`-`$44`. `NumberDraw` draws them from right to
left with one of five styles. It pushes the address of its next step before it jumps to the style's
routine, so that routine returns to the next digit.

## Energy

`EnergyChange` takes a player word and, in bit 8, whether a point is lost. The status bar calls it when it takes
an event from its queue, so the number changes together with the picture and the sound.

## After a two-player hole

`StarsCount` adds the stars from the last foe to those collected, stores the lead in `STAR_LEAD` and moves
one star of each player to the totals every 20 frames. `PortraitReactionsRun` then lets the portraits react
by the size of the lead and waits for them.

## Open questions

- `$83:B0C6` was lifted as a routine, but it is the second half of the instruction at `$83:B0C4`. Nothing
  refers to it.
- The steps of `NumberDraw` for thousands and ten thousands (`$83:AB11`-`$83:AB4C`) were not lifted. All
  callers here ask for two digits at most, so they do not run.
