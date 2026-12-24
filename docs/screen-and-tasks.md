# Frames, screens and task helpers

Five units hold the services that every scene uses:

- `src/decomp_screen_services.c`: background setup, frame steps, fades, layout records
- `src/decomp_task_helpers.c`: reset of the task slots, sleep, suspension, and the mover
- `src/decomp_background_work.c`: dissolve, paced decoder tasks, divider, start of the sound driver
- `src/decomp_engine_entries.c`: small entries of the engine that nothing calls
- `src/decomp_camera_follow.c`: the camera behind a rolling ball (see `docs/hole-flow.md`)

`docs/engine-services.md` describes the scheduler, the sprite queue and the upload queue.

## A frame

`WaitForFrame` is one frame of a course. In order: commit the camera, scroll the tilemap, run the tasks, the picture
scripts and the actors, finish the sprite table, wait for the NMI, advance the text of a lesson, empty the sprite
queue, clear the flags of the frame (`$6942`-`$6959`). The menu step at `$80:8F5B` has only tasks, scripts, sprites
and the wait. `WaitFrames` and `MenuWaitFrames` repeat them.

A fade is a request in `FADE_REQUEST`: `$0101` in, `$FF01` out. The NMI changes `BRIGHTNESS`; the fade routines run
frames until it is 15, or until bit 15 of `DISPLAY_SHADOW` says that the screen is blank.

Registers that cannot be read have shadows: `BGMODE_SHADOW`, `OBSEL_SHADOW`, `BG12NBA_SHADOW`, `BG34NBA_SHADOW`, the
scrolls at `$86`-`$95`, and for each background its map size and the addresses of tiles and map at `$0820`-`$0833`.

## Sleeping

`TaskSleep` takes its own return address off the stack and stores it in the task, so the next return goes to the
scheduler. A = 0 means the next frame.

## The mover

Tasks with `TaskMotionDrawWorld` or `TaskMotionDrawScreen` as draw callback move in polar form. Headings have 256
steps in their high byte: 0 right, `$40` up, `$80` left, `$C0` down. Speeds are 8.8 pixels per frame, counted in
quarter pixels. Each frame:

    velocity = speed along heading + drift + pull speed along pull heading
    heading += turn; speed += acceleration; pull speed += pull

The result goes to the ordinary velocity words of the task. Tasks without the mover use these fields for other things.

## Dissolve

`DissolveStart` takes a record: bytes per tile, number of tiles (at most `$80`), long source, VRAM address. Two slots
exist. Each `DissolveStep` copies or removes one of the 64 pixels in every tile, in the order of `DISSOLVE_ORDER`, and
uploads the tiles. The water uses it when it drains or returns.

## Paced decoding

The decoder at `$80:A206` has one state in low memory, `$A2`-`$B2`. The two task types save and restore it around each
part, so several can run. Type 1 also moves its upload list on by the size of a part. `FADE_BUSY` is 0 at the end.

## Code without callers

`src/decomp_engine_entries.c` and a few routines of the other units have no known caller; the engine probably came as a
library. One has a fault of the original: `RandomOrderPlace` runs with 8-bit index registers, but the instruction that
goes back to the first cell was assembled with a 16-bit operand. Its last byte would run as BRK.

## Open questions

- `$1ED0` and `$1ED2` are cleared with the task slots; no reader was found.
