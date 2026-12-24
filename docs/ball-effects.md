# Sounds and marks that accompany a ball

`src/decomp_ball_effects.c`. See `docs/shot-and-abilities.md` for the shot and `docs/special-floors.md` for the floors.

## Lasting sounds

A sound effect plays once. A sound that must last is a task that starts it again before it ends.

| Task | Maker | Repeats | Ends |
| --- | --- | --- | --- |
| `BeltSound`, callback of type `$70` | the course | every 34 frames, at volume `$82` | when the ball leaves the belt |
| `VentSound`, `$7B` | the vent that catches a ball | rise once, fall once | when the ball begins to fall |
| `NoEnergyAlarm`, `$7D` | the mark for a player without energy | 3 times, 48 frames apart | early if the mark goes |
| `SpinSound`, `$7C` | the launch | by the amount of spin | see below |

`BeltSound` works only while `BELT_CARRIES` is set. The floor below the ball must be of kind `$30` to `$3B`. A tornado is
not carried and makes no belt sound. The task restores full volume when it stops.

`SpinSound` reads the point that the player chose on the ball. The middle is (6, 6).

- In a shot through the air the larger of the two distances selects the sound, its period and
  `LANDING_SOUND_OVERRIDE`, the sound of the landing. It repeats until the spin is gone, the ball stops or it leaves
  the course.
- In a rolling shot only the sideways distance counts, and the sound lasts 30 frames. Scenes and warps suspend
  that count.
- With no spin the task ends at once.

## Marks of a hit

`FenceHitMark` (type `$46`) appears where a ball hits the fence at the edge. `BumperHitMark` (type `$47`) appears on
one of six sides of a bumper. Its maker passes the side in word B; two tables give the offset, and a jump
table the set of pictures. All of them finish in `HitMarkGrow`: three pictures up, three down, within 14 frames.

## The UFO

`UfoColors` is described in `docs/color-tasks.md`. Its test at `$84:8AC2` is entered with a return address in
`$641C`/`$649C` of the task. It goes back there as long as the player's effect is 10 and his ball is in
play, and otherwise restores the palette and frees the task.

## Open questions

- Which bumper shapes the six sides belong to in pairs. Sides 2 and 4 share a routine, as do 3 and 5.
