# Rumble and screen shake

Two settings, both off in **Classic 1994** and on in the modern presets
([settings](settings.md)):

| Key | Values | Effect |
|---|---|---|
| `rumble` | 0, 25, 50, 75, 100 | Strength of the pad's motors and impulse triggers, percent |
| `screen_shake` | `off`, `subtle`, `standard` | How far the course moves on an impact: up to 2 or 4 native pixels |

Neither writes to the game's memory. The same frames, memory and save come out with them on.

## Events

`src/haptic_points.h` puts a mark (`KDC_HAPTIC`) in the recovered routine where the thing
happens. `src/game_haptics.c` reads the ball's speed and player there and turns it into an event
with a strength from 0 to 1. `src/host_haptics.c` has the table of motor strengths, and knows
nothing of the game.

| Event | When | Strength |
|---|---|---|
| `PUTT_LAUNCH` | the power meter is stopped | the shot's power |
| `WALL_BOUNCE`, `LANDING` | the ball meets a wall or the floor | its speed; slow ones are not felt |
| `BUMPER_BOUNCE` | a bumper | its speed |
| `BALL_HIT` | the balls of two players meet | full, on both pads |
| `ENEMY_HIT`, `STAR_COLLECT` | a foe is hit, or its star taken | full |
| `ABILITY`, `ABILITY_SPARK`, `ABILITY_FIREBALL` | an ability starts | full |
| `ABILITY_STONE_SLAM` | the stone lands | its speed |
| `ABILITY_TORNADO_TICK` | every 8 frames of a tornado | full |
| `WATER_SPLASH`, `OOB_FALL` | the ball enters water, or falls off the course | full |
| `CUP_SINK`, `HOLE_IN_ONE` | the cup; two pulses | full |

A stronger pulse takes over from a weaker one, which returns for what is left of its time. The
shake falls every frame and is exactly zero within half a second. It moves the course and what
stands on it, not the interface, and works with and without `smooth_presentation`.

## When nothing is felt

- Off-screen shots: the marks are empty in the copies of the routines that the shot preview and
  the computer opponent run. The aiming guide, which uses the real routines, is told apart by
  `SHOT_STARTED`.
- Frames that rollback or run-ahead repeat (`snesrecomp_host_frame_is_live()`).
- Sped-up transitions and fast replays. A replay at normal speed shakes the picture but not the
  pad.
- While paused, in a menu of the host, or without focus.
- The computer's shots do not rumble. In netplay the local pad has only the local player's.

## Tests

- `tests/test_host_haptics.py`: every event's motor strengths for both seats and at 0, 50 and 100
  percent; overlap; suppression; the shake's envelope.
- `tests/test_course_camera_sdl.py` (`KDC_TEST_SDL_CAMERA=1`): SDL virtual pads receive it.
- `tests/test_modern_feel_runtime.py` (`KDC_TEST_MODERN=1`): the frame of each event in recorded
  holes, and identical memory and saves with it on and off, native and `--fallback`.

`KDC_HAPTICS_LOG=<file>`, or `"haptics_log": true` in a scenario, writes one JSON line per event:
frame, event, seat, strength, both motors, duration and shake.
