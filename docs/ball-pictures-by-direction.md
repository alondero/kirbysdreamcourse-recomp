# Kirby's pictures by direction, and the script calls of the ball

## Script calls, `src/decomp_ball_script_calls.c`

The script machine (`src/decomp_script_vm.c`, [game-core.md](game-core.md)) poses the ball of each player.
Its scripts lie in bank `$87` between these routines and name them by address: command `$06` calls once, command `$22`
in every pass, and `$08` is used for the routines that sort the ball into the terrain (`src/decomp_battle_minions.c`).

There is one set of scripts per player, and most routines exist twice, for player words 0 and 2:

| Routine | Player 1 | Player 2 |
| --- | --- | --- |
| watch the other ball | `$87:9B85` | `$87:BA37` |
| turn to the other ball | `$87:9BAA` | `$87:BA5C` |
| bubbles in water | `$87:9C31` | `$87:BADE` |
| the ball has stopped | `$87:9E62` | `$87:BD03` |
| pressed flat, two pictures | `$87:9E75`, `$87:9E8D` | `$87:BD16`, `$87:BD2E` |
| direction to picture | `$87:A710` | `$87:C596` |

`BallDirectionShow` (`$87:AB28`) shows the ball while the player aims: `PLAYER_IMAGE` is the picture to upload and
`PLAYER_MIRROR` the direction, which selects the plain or the mirrored layout.

## Pictures for scenes, `src/decomp_kirby_pictures.c`

`KirbyPictureShow` takes a set, a direction and a picture. The sets are listed at `$87:DB32`:

| Bytes | Content |
| --- | --- |
| 1 | pictures per direction |
| 1 | bank of the sprite layouts |
| 1 | right shift of the direction: how many low bits the set ignores |
| rows | one per direction: layout address, then an upload list for each picture |

`PICTURE_PLAYER` picks one of four Kirbys. Each has 32 tiles and two buffers. The layout is copied with the tile
and palette put in, the upload list with its target moved.

## Open questions

- The test whether the other ball has left its cell compares X of one ball and Y of the other
  (`$87:9B9A` and `$87:BA4C`), probably a mistake in the original. The ball then turns a little early or late.
- The scripts themselves are data and have not been described.
