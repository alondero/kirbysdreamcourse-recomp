# 3D projection and terrain occlusion

Evidence for issue [#206](https://github.com/alondero/kirbysdreamcourse-recomp/issues/206).
The target image is the headerless 1,048,576-byte USA ROM with SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.
This page records the original routine contracts now reconstructed in
`src/decomp_projection.c`. It is a behavioral contract, not a claim that the
host source compiles back to byte-identical 65816 assembly.

The presentation loops and call sites around `$81:AE36/$AEAF` are outside this
replacement unit. So are the producers that consume the projected coordinates
for sprites and ground shadows.

## Bounded units

| Inventory entry | Bytes | Boundary | Replacement |
| --- | ---: | --- | --- |
| `$81:A4C6` | `$A4C6..$A5CD` (263 bytes) | Complete RTL, entry/exit M=X=0 | `KdcHleProjectPosition` |
| `$82:F4FD` | `$F4FD..$F571` (116 bytes) | Complete RTL, entry/exit M=X=0 | `KdcHleTerrainOcclusionClassify` |
| `$82:F571` | `$F571..$F593` (34 bytes) | Complete RTS helper | Absorbed by the occlusion replacement |
| `$82:F593` | `$F593..$F5BA` (39 bytes) | Complete RTS helper | Absorbed by the occlusion replacement |

The projection routine has many direct callers across banks `$80/$81/$82/$87`.
The occlusion classifier is called directly only inside `$82:BFBC`. Its two
small helpers have no other static callers and are not independent replacement
entries.

Both replacements require native mode, decimal clear, 16-bit accumulator and
16-bit indexes at entry. Other states delegate to the original interpreter path
before the C body performs guest work.

## Core projection, `$81:A4C6`

Entry uses direct-page fixed-point coordinate words at `$40/$42` (U fraction
and integer), `$44/$46` (V), and `$48/$4A` (Z). The exact byte overlap matters:
the sign test begins with a 16-bit direct-page load at odd address `$49`, then
switches the accumulator to eight bits. The low sign-test byte is therefore the
high byte of the word stored at `$48`, not simply a separate byte field. The
routine preserves the initial status with PHP and much later uses PLP to select
the positive-Z or negative-Z final accumulation path.

The X coordinate forms `(U + V)` and then applies five paired `ROL $50`/`ROL A`
steps. The low and high output words go to `$6A80` and `$6A82`; DB:`$8B9C` is
added into the high half. The Y-side base forms `(V - U)` and applies four
paired rotates, leaving a 32-bit intermediate in `$52:$50`.

Negative Z sets bit zero of DB:`$D9D2` with an eight-bit TSB and negates the
overlapping `$48/$49` quantity. Existing bits in `$D9D2` are preserved.
Positive Z leaves that flag byte unchanged apart from the ordinary reads.

The `$2D42` factor is decomposed through the PPU mode-7 matrix registers at
`$211B/$211C`. The replacement preserves the exact write order and the shared
mode-7 previous-write byte. Reads of `$2134/$2135/$2136` are live hardware
reads: the product is recomputed from the current signed matrix state as
`m7matrix[0] * (m7matrix[1] >> 8)` on every byte read. A separate term uses
the CPU multiplier. In particular the 16-bit store to `$4202` writes `$2D` to
`$4202` and the Z low byte to `$4203`; the `$4203` write triggers the unsigned
8-by-8 product later read at `$4216/$4217`.

The apparent correction gate at `$A57C` (`TXA; AND #$0080`) is preserved even
though X still contains `$2D42` in the normal width state, making the branch
effectively dead. The final Y path combines the base, mode-7 product and CPU
multiplier product with opposite signs according to the preserved Z-sign
status, then performs the original `SBC $8B9E`/`ADC $8B9A` origin adjustment.
It writes low and high output words to `$6A84` and `$6A86`. The final `TYX` is
architecturally visible, so X returns as a copy of Y. The presentation
observer normally hooked at `$81:A5CC` is invoked at the equivalent point
before the long return.

## Terrain occlusion classifier, `$82:F4FD`

The classifier clears DB:`$ECDD` with a 16-bit store and keeps its current
class in direct-page `$0C`; class 3 is the default. Position inputs are the
16.16 words at DB:`$D9F0/$D9F2` (X), `$D9F4/$D9F6` (Y), and `$D9F8/$D9FA` (Z).
DB:`$D9FE` is a nonzero-shape skip gate, DB:`$8B94` is the unsigned course
height, and DB:`$180B` supplies the final player/object index.

The outer branches are:

1. negative Z high word: class 1, then the occluded side effects;
2. nonzero `$D9FE`: finish with the current/default class;
3. negative X high word: class 1, then the occluded side effects;
4. negative Y high word: finish with the current/default class;
5. unsigned Y high word below `$8B94`: scan for an occlusion record;
6. otherwise class 1, then the occluded side effects.

The absorbed `$F571` helper adds the low and high coordinate words separately,
including the carry from the low-word addition in the high-word sum, then
shifts the result once. That value indexes the signed stream-pointer word at
DB:`$A3B2,X`. A negative pointer leaves DP `$08` zero. A positive pointer is
taken as an offset from `$A3B2` into a count-prefixed record stream.

The absorbed `$F593` helper reads the count, then scans five-byte records. It
switches only the accumulator to eight bits; indexes remain 16 bits. For each
record it compares the low byte of the X integer coordinate with byte zero
using a signed negative skip, then with byte one using an unsigned carry-clear
accept test. Consequently byte zero is an inclusive signed lower gate in
ordinary positive data, byte one is an exclusive upper gate, and high-bit lower
bounds have the original signed-comparison quirk. A match returns X pointing
at the record start. Exhausting the count returns X=0. Malformed zero-count
or unterminated streams are not given a recovery contract.

When a record is found, the low byte at `$A3B4,Y` becomes the candidate class
and the 16-bit value at `$A3B5,Y` indexes the elevation plane at DB:`$7390,X`.
The elevation byte is incremented and doubled to index the long ROM tables
`$88:80C8,X` and `$88:8000,X`. The high base word is compared with the Z high
word first. Only on equality is the low base word compared with the Z low
word. Carry clear after that comparison means visible and resets class 3;
otherwise the candidate class survives, class 9 is stored to DB:`$DA6C`, and
DB:`$ECDD` is incremented. Every path finally writes the class to
`$D96A,X`, where X is the value loaded from DB:`$180B`.

## Independent oracle evidence

`python -m unittest tests.test_decomp_projection -v` compiles
`tests/decomp_projection_test.c` against the independent `interp816` core. It
runs the original byte sequence and the C replacement from identical harness
state and compares all 128 KiB of harness WRAM, architectural registers and
flags, final CPU instruction-cycle and master-clock totals, mode-7 matrix and
previous-write state, CPU multiplier state, final open-bus value, the
projection observer count, exact deadline resume PCs (including the observer-at-RTL boundary), and crossed-HDMA service.

The projection matrix has seven directed cases plus a 24-case deterministic
sweep. It covers positive, negative and zero Z sign bytes, carry and wrap in
U/V addition and subtraction, varied entry registers/status bits, varied origins, pre-existing `$D9D2` bits,
zero/nonzero and wrapping direct pages, DB `$7E/$7F`, FastROM and slow mirror
fetch timing, and live mode-7/multiplier state. One additional case enters
with M=1 and verifies that the replacement delegates to the original
interpreter path.

The occlusion matrix covers every outer branch, visible and occluded high-word
outcomes, equal-high low-word visible/occluded boundaries, first- and
second-record matches, count exhaustion, negative stream pointers, inclusive
lower and exclusive upper scan boundaries, the signed lower-bound quirk, a
nonzero high byte in the cell index, player index 2, nonzero direct page, DB
`$7F`, fractional-coordinate carry into the stream index, varied entry registers/status bits, and class-9/`$ECDD`
side effects.

Timing is exact for the complete executed instruction sequences in these
cases, including fetch region speed and data-access pacing. The production
body also checks beam/master-clock deadlines at instruction boundaries and
services crossed HDMA events. For the scheduler handoff, the oracle advances
the deadline one instruction boundary at a time through representative
projection and occlusion executions. At each yield it resumes the original ROM
bytes from the reported PC and verifies that the composed partial-C plus
interpreted-remainder run is indistinguishable from the uninterrupted original
in WRAM, registers, open bus, observer count and final timing. These entries
therefore do not need the conservative whole-body direct-paired-bounce bailout
used by replacements that cannot resume inside their own C body. The oracle is
still a state-and-final-timing oracle over qualified inputs; it does not claim
proof for every possible beam interleaving, malformed stream, or hardware
effect outside the modeled mode-7/multiplier/WRAM/ROM window.

## Gameplay verification

After the normal Windows build produced `KirbyDreamCourseRecomp.exe`, these
commands both passed all four Course 1 Hole 1 gameplay checks:

```sh
python tools/run_game_scenario.py scenarios/hole-shot.json --timeout 600
python tools/run_game_scenario.py scenarios/hole-shot.json --fallback --timeout 600
```

The ball moved from U cell 6 at frame 599 to U cell 8 at frame 810 in both
runs. Final WRAM SHA-256 was
`01f57a4bcada7e8ab206e0bd1ac8b68e9020b6f7564efa8916308e7dd232156f` and final
SRAM SHA-256 was
`d9d6eb0ca45be0b0aed06a3aa17616783c702a99ae7300c1a69f903db4aa416b` in both
runs. The composed 256x224 frame-899 screenshots were also byte-identical,
with PNG SHA-256
`dbd66a1e37ae8fd49e1c811e4bd6158ba97be27f0c76eb2bf84d8987c277d97a`; the image
shows the expected isometric first-hole terrain, Kirby in flight, enemies and
HUD.
