# Casual mode, abilities and quick retry

Three options of the [settings](settings.md), all off in **Classic 1994**. **Modern 2026** turns on
only quick retry. How a hole goes in the original is in [hole-flow](hole-flow.md).

## Casual mode

`casual_mode`, for one player. Strokes, energy and falls count as always, but the last point of
energy and the last life stay, so there is no Game Over, on a hole or in the last battle.

Progress goes to its own save, `saves/casual`, which starts as a copy of the ordinary one. If the
ordinary one cannot be written first, the game says so and keeps the original rules. The mode
changes at the title screen, never within a run.

## Hold to keep ability

`hold_to_keep_ability`. Hold L or R while hitting a foe and Kirby keeps the ability he carries. The foe still
becomes a star. It is fixed when a hole is loaded.

## Quick retry

`quick_retry`, for one player. RETRY HOLE appears in the menu that Start opens while aiming, and
`retry_key` does the same at once. When the first turn of a hole begins the whole console is copied
to memory; a retry puts it back, so strokes, energy, foes and random numbers are as they were.

## Replays and netplay

A [replay](replays.md) carries the rules it was played by, and that a hole was retried. In netplay
only hold to keep ability and [characters](players.md#characters) apply. Both players need the same
choice for the first; each brings a character of their own.

## Code and tests

`src/casual_rules.c` and `src/hole_retry.c` act at named points of the recovered routines; the
routines themselves are the original ones. `scenarios/casual-*.json`, `hold-ability.json` and
`quick-retry.json` are played by `tests/test_modern_feel_runtime.py`.
