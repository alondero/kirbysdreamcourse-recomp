# Daily challenge

**Daily challenge** in the in-game menu, from the title, offers one hole of the game a day. The
date alone chooses it, so everybody has the same one without any server. The day changes at
midnight UTC, and a hole that was started before midnight still counts for its day.

One round goes through all 128 holes of the normal and extra courses, each with an ability to
start with (or none), before a hole comes back. At least 64 days lie between two visits. The
choice is part of `src/daily_challenge.c` and must not change between versions: two players with
different versions would get different holes.

You can try as often as you like. The best try stays in `replays/daily-<date>.kdcreplay`, and
**Watch my best** plays it and [verifies](replays.md) every part of it. A result can be shared as
that file: [drop it](sharing.md) on the window of somebody with the same ROM.

## Medals and days in a row

The game has no par. This port counts the enemies plus 2, as in the
[career](career-stats.md#feats): on par is bronze, one below silver, two or more below gold.
Medals need the original rules. Casual rules and character differences still count for the days in a row.

A day counts when its hole was finished. Today does not break the row until it is over.

## Files

`daily.txt` in the data folder has a line per day: date, best strokes, medal (0 to 3), tries.
Nothing is sent anywhere, and the ordinary save is not touched: the hole runs as
[practice](practice.md). `KDC_DAILY_DATE=2026-05-17` sets the date, for tests.
