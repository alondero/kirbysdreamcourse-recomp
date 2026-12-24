# The final battle

| File | Content |
| --- | --- |
| `src/decomp_final_battle.c` | set-up, the loop of shots, contact with the boss, victory scene |
| `src/decomp_battle_boss.c` | the boss, his entrance, defeat and pictures |
| `src/decomp_battle_minions.c` | the small machines he sends out |

The boss is a large machine in the shape of King Dedede, who gets into it before the battle and out of it
after a defeat. The small machines look like him too. This was seen in screenshots of the running game.

## Order of events

`BattleRun` (`$87:E767`) is called when the last course was chosen on the [map](course-map.md).

1. Load map `$B8`. A cell with floor kind `$0D` marks the place of the boss. The player gets at least two lives.
2. Ready sign, camera to the boss, his entrance (task `$DF`). Then the boss task `$D9` starts.
3. Aim and shoot. The boss walks on meanwhile.
4. The shot ends:

| How | Then |
| --- | --- |
| ball at rest on the course | back to the tee, no life lost |
| ball off the course | one life less |
| a small machine touched the waiting ball | one life less |
| the boss is at the tee | defeat, all lives gone |
| the boss has no strength left | victory |

5. After a defeat the routine returns. After a victory Dedede flies away, the scene with the loser and
   `LastScreenShow` follow, which never ends.

## The boss

- His strength starts at `$18`. A hit takes 0, 2, 4 or 6 points by the height of the ball above the floor
  (limits `$87:EF88`, a quarter of a cell, 1, 1 3/8 and his top), half of that on the extra courses. A ball on the ground knocks him
  back without harm.
- He walks in steps, a number of slow ones and then of quick ones. `BATTLE_STAGE` goes from 0 to 3 after
  2,400, 1,800 and 1,200 frames. It selects speeds, the length of the gaits, the knock-back and the path of the small machines.
- A hit throws him back, but not over the edge of the floor.
- His front three rows from the tee starts the urgent music, six rows the normal one.
- `BOSS_PART_A` to `BOSS_PART_C` are the pictures of his moving parts. An odd number is not uploaded yet; task `$DB` uploads
  one part a frame.

## The small machines

Tasks `$DC` and `$DD`, at most one of each. One comes about every 360 frames. It lands beside the boss, walks to the
row of the tee, in later stages with a step to the side, and waits there for up to 60 frames. When the ball
lies in that row it runs at it and falls off the course. A ball in motion knocks it away.

## Open questions

- `$87:94EC`-`$87:950A`, what a machine does when it was knocked away, was not lifted: it is entered only through a stored
  address. It moves for 32 frames at the speed of the collision and then vanishes at `$87:950B`. Its address belongs in
  `recomp/scene_entries.txt`.
- The table of intervals for the small machines has an entry for each stage, but the index stays zero, so
  only the first is used. Probably a mistake.
- X on the second pad flips a switch (`TASK_SPEED` of the boss task) that nothing reads.
