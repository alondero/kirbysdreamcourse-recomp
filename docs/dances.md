# The dances of the award ceremony

Code: `src/decomp_award_scene.c` (the stage), `src/decomp_award_dance.c` (dances and finales),
`src/decomp_award_tie_dance.c` (the dance after a draw). The actors that run them are in
`src/decomp_award_ceremony.c`; `docs/award-ceremony.md` tells how they appear.

## The stage

1. `AwardScene` loads the stage and, for one player, the pictures of the record's member and the current one.
2. A banner drops in (task `$90`), slower and slower, and shakes when it lands.
3. Five groups of colors cycle for the whole scene (task `$91`).
4. When the winner lands, task `$92` draws the scores and flashes at every digit (task `$93`).
5. The scene ends when a dancer makes `AWARD_DANCE_STATE` (`$698A`) negative.

The dance select menu starts the same scene with `AwardSceneFromMenu`, which invents matching totals and
leaves out the medal.

## How a dance is written

Each dance is a script for one task: set a motion, set a picture, sleep some frames, and so on. The pictures come
from short routines in bank `$85`, one per set. A picture word has the picture in the high byte and the
facing in the low byte: 0 to `$E` in steps of 2, `$E` towards the player.

A dancer and his shadow do not talk to each other. The shadow has a script of its own with the sideways part of
the motion, and both must take the same number of frames.

Dancers in a lower sprite bucket are drawn in front. The scripts change the bucket when dancers pass each other.

## Dances and finales

A show is a dance and a finale. A dance returns to the ceremony through the address in the task; a finale ends
in a long sleep. There are three dances and four finales:

| Dance | What happens |
| --- | --- |
| A | all hop, roll to the left and walk back |
| B | the middle one jumps high and turns twice; the others run in below him, crouch, and walk back |
| C | the others swap places while the middle one makes a somersault, then all turn |

| Finale | What happens |
| --- | --- |
| A | two rolling hops to the right, a long jump back |
| B | a rolling jump to the right, a walk back with turns |
| C | two turns with arms up, a dash to each side, a slow fall |
| D | the outer dancers jump around the middle one, who turns twice |

The number of the dance is the course for one player (0 to 7) and the course plus 8 for two (8 to 11):

| Number | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Dance | A | B | C | A | B | C | A | B | A | C | B | C |
| Finale | A | B | C | B | C | D | C | D | D | A | A | B |

In finale D the outer dancers have different steps. In number 5 the left and right dancers take them
the other way round than in 7 and 8.

## After a draw

Both Kirbys dance, each with one partner, and the two pairs mirror each other. All courses use this one dance. Player 1's
script is the one that ends the ceremony.

## Open question

- Nothing in this range explains why the first shadows of the tie dance move their Kirby down by one pixel for its first half.
