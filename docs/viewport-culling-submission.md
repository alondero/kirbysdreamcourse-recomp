# Viewport-culling draw callbacks and sprite producers

Evidence for issue [#207](https://github.com/alondero/kirbysdreamcourse-recomp/issues/207).
The target image is the headerless 1,048,576-byte USA ROM with SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.
This page records the behavioral contracts recovered in
`src/decomp_sprite_submit.c`.

The routines cover the task draw callbacks that update positions, subtract the
camera and test the retail viewport rectangle, the two long-call sprite submit
helpers, and the two actor sprite producers. They tail-call the behavioral
sprite queue/layout replacement in `src/decomp_sprite_queue.c`; this unit does
not duplicate queue grammar, allocation or layout expansion.

## Bounded units

| Inventory entry | Bytes | Boundary | Replacement |
| --- | ---: | --- | --- |
| `$80:E55A` | `$E55A..$E5A2` (72 bytes) | Complete, falls through into `$E55E` | `KdcHleSpriteDrawWorld` |
| `$80:E55E` | `$E55E..$E5A2` (68 bytes) | Complete, shared body with `$E55A` | `KdcHleSpriteDrawWorldCull` |
| `$80:E5A2` | `$E5A2..$E5E2` (64 bytes) | Complete, falls through into `$E5A6` | `KdcHleSpriteDrawScreen` |
| `$80:E5A6` | `$E5A6..$E5E2` (60 bytes) | Complete, shared body with `$E5A2` | `KdcHleSpriteDrawScreenCull` |
| `$80:E5E2` | `$E5E2..$E60B` (41 bytes) | Complete RTL helper | `KdcHleSpritePositionUpdate` |
| `$80:E60B` | `$E60B..$E635` (42 bytes) | Complete, tail JMP/RTL | `KdcHleSpriteSubmitWorld` |
| `$80:E635` | `$E635..$E654` (31 bytes) | Complete, tail JMP/RTL | `KdcHleSpriteSubmitScreen` |
| `$80:9E8E` | `$9E8E..$9EBD` (47 bytes) | Complete RTS actor callback | `KdcHleActorSpriteSubmit` |
| `$80:9EBD` | `$9EBD..$9F0B` (78 bytes) | Complete, tail JMP/RTL | `KdcHleCourseActorSubmit` |

`$80:E55A` and `$80:E55E` (and `$80:E5A2`/`$80:E5A6`) are overlapping public
entries: the former update the stateful position and then fall through into the
latter culling body, and the latter are also invoked directly as task callbacks
or long-tail helpers. Their byte coverage is unioned in the progress report.

## Contracts

All nine replacements require native mode, decimal clear, and 16-bit
accumulator and index widths at entry. Other processor states delegate to the
original interpreter with the matching frame size. Every instruction charges
the same CPU and master-clock cost as the original sequence, including
direct-page alignment penalties, FastROM/slow fetch speed, stack frame traffic
and `0x80`/`0x00` mirror execution. Every instruction boundary services crossed
HDMA events; an active frame-driver master deadline yields with the exact
original bank-qualified resume PC.

- **`$80:E55A` / `$80:E55E`** update through `$80:E5E2`, subtract camera words
  DB:`$0086`/`$0088`, test signed origins against X `[-48,296)` and Y
  `[-32,280)`, reject animation bit 15, resolve the layout pointer through
  DB:`$009E` and `[$DE]`, stage the layout at DP `$C0`, screen X at DP `$C2`,
  and tail-jump to `$80:8B09` with the bucket in A and screen Y in Y.
- **`$80:E5A2` / `$80:E5A6`** perform the same position update and layout
  lookup but test supplied screen coordinates directly, without camera
  subtraction.
- **`$80:E5E2`** adds the four low/high position-velocity pairs with exact
  carry chaining and wraps 16-bit words and absolute-indexed banks like the
  original instructions.
- **`$80:E60B`** subtracts camera words and tests supplied X/Y against X
  `[-48,296)` and Y `[-32,280)`; **`$80:E635`** tests supplied X/Y directly
  against the same rectangle. Both save the bucket through DP `$DC`, stage
  screen X at `$C2`, preserve the caller's layout at `$C0`, and tail-jump to
  `$80:8B09`. Rejected calls end in RTL.
- **`$80:9E8E`** multiplies A by two, reads the layout through the DP long
  pointer `$DC`, writes the bucket selector to DB:`$2880`, reads screen X/Y
  from DB:`$08DE/$08FE,X`, tests X `[-48,296)` and Y `[-32,280)`, and calls
  `$80:8B02` through a real JSL frame before returning with RTS.
- **`$80:9EBD`** checks hidden/busy flags, writes DB:`$2880` twice, builds the
  long pointer from DB:`$0B9E/$0BBE,X`, reads the layout at twice the
  DB:`$0B7E,X` selector, tests X `[-24,296)` and Y `[-24,280)`, and tail-jumps
  to `$80:8B02`.

Each replacement calls `KdcObserveSprites` at the same observation points
(`$E55E`, `$E5A6`, `$E60B`, `$E635`, `$9E9E`, `$9EEC`, and `$8B09` through the
queue replacement) with the same register, flag, stack and memory state as the
original instruction. An unsupported processor state reports first, then
delegates to the original bytes.

## Independent oracle evidence

`python -m unittest tests.test_decomp_sprite_submit -v` builds
`tests/decomp_sprite_submit_test.c` against the independent `interp816` core
from the pinned framework and executes the original ROM bytes and the C
replacement from identical trampoline states. It compares architectural
registers and flags, PB/DB/DP/stack, all 128 KiB of WRAM (including stack frame
residues and DP scratch writes), ordered sprite observer notifications, exact
final CPU bus-cycle and master-clock totals, and final emulation state.

The oracle currently passes 209 named checks: 109 directed cases, 88
deterministic randomized mixed-state cases across the entries, and 12
deadline/HDMA guard checks. The guard checks assert the exact bank-qualified
resume PC for each of the nine replacements and exercise crossed-event HDMA
service on a representative culling helper.

The oracle does not claim exhaustive qualification for malformed layout
pointer graphs, queue buckets outside the queue replacement contract, arbitrary
indirect producer tables, runtime mod packages at these addresses, or every
possible raster interleaving.

## Gameplay verification

The worktree Release build (`tools/setup.py --name gh207 --sdl-source ...`)
produced `KirbyDreamCourseRecomp.exe` with SHA-256
`a410d3d4b49c7c0a6c7ffcb72f4f8cc42664b5a193d48d338001b35062ca1cc7`. These
commands both passed all four Course 1 Hole 1 gameplay checks:

```sh
python tools/run_game_scenario.py scenarios/hole-shot.json --exe local/gh207-build/KirbyDreamCourseRecomp.exe --timeout 600
python tools/run_game_scenario.py scenarios/hole-shot.json --exe local/gh207-build/KirbyDreamCourseRecomp.exe --fallback --timeout 600
```

The ball moved from U cell 6 at frame 599 to U cell 8 at frame 810 in both
runs. Final WRAM SHA-256 was
`01f57a4bcada7e8ab206e0bd1ac8b68e9020b6f7564efa8916308e7dd232156f` and final
SRAM SHA-256 was
`d9d6eb0ca45be0b0aed06a3aa17616783c702a99ae7300c1a69f903db4aa416b` in both
runs. The composed 256x224 frame-899 screenshots were byte-identical, with PNG
SHA-256 `dbd66a1e37ae8fd49e1c811e4bd6158ba97be27f0c76eb2bf84d8987c277d97a`.
Both runs captured 301 WRAM dumps (frames 599-899); 241 matched byte-for-byte
and 60 early frames (602-661) differed in stack-residue/low-scratch bytes while
the runs later reconverged and matched at the final checkpoint and final SRAM.
The same final hashes match the earlier projection verification build; those
intermediate native/fallback differences remain unqualified by this unit's
per-call oracle contract.

Untested paths remain malformed or cyclic layout pointer graphs, direct
producers outside the traced callback tables, arbitrary runtime mod packages at
these addresses, other courses, camera rotations, two-player scenes and
interactive save-state/rewind at these boundaries.
