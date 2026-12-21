# USA course collision planes

The USA loader places four byte planes in WRAM. On flat terrain, the four low
bits of the edge plane select which departures from a cell can trigger an edge
response. The inspector reports those bits alongside the raw bytes.
[Inspector](../tools/inspect_course_planes.py)
[Issue #85](https://github.com/alondero/kirbysdreamcourse-recomp/issues/85)

## Decoded layout and lifetime

The addresses below are in bank `$7E`. The 32-byte header begins at `$8B90`.
The width and height at `$8B92/$8B94` are unsigned little-endian words in
cells. `$8B90` equaled `width × height` in the four captures and bounds a
forward row neighbor in the dispatch scan at `$82:BB2C`. Cell coordinates are
zero-based, with a width-byte stride in each plane.

| Range, inclusive | ROM pointer table | Loader call | Use and confidence |
| --- | --- | --- | --- |
| `$6B90–$738F` | `$88:AA70` | `$82:B21C` | Unsigned shape index. Zero is void. `$81:94D1` and `$81:969B` read it to select the surface. |
| `$7390–$7B8F` | `$88:B070` | `$82:B244` | Unsigned base-elevation index. `$81:94C7` and `$81:9693` read it. `$81:9561/$956B` add the indexed low/high base words to the local surface. The resulting 16.16 height uses the same units as the ball's Z. |
| `$7B90–$838F` | `$88:B370` | `$82:B258` | Low four bits control the tested edge response at `$81:92B0`. The upper nibble is unresolved. |
| `$8390–$8B8F` | `$88:AD70` | `$82:B230` | Unsigned, context-dependent dispatch byte. `$82:B338` scans it during setup. The collision query at `$81:94F0` exposes it to live dispatch only for a nonvoid cell. The schema retains the whole byte. |

At `$82:B0A4` the guest computes the map ID as `8 × course + hole`, then
stores the ID, twice the ID, and three times the ID at `$ABB2/$ABB4/$ABB6`.
The collision loader at `$82:B1CA` uses `$ABB6` for three-byte pointer
entries. It reads each pointer as a little-endian 16-bit address followed by a
bank byte. The four plane tables and the header table at `$88:A770` are
spaced `$300` bytes apart, giving 256 entries per table.

With 16-bit registers, `$82:B1D0` seeds zero at `$7E:6B90` and the overlapping
`MVN` at `$82:B1D6` propagates it through `$7E:8B91`. A new load overwrites the
header at `$82:B1ED`. It also zeros `$8B9C` and shifts `$8B98/$8B9A` left
three bits in place. Each plane gets its own call to the original `$80:9F18`
decoder. The loader passes the source address in X, bank in the low byte of A,
and the destination in Y with DB set to `$7E`. The decoder switches the
accumulator to 8-bit stores, advances a 16-bit destination index, and ends
at a `$FF` command boundary. No plane size or decoded length is passed.
The additional stream from `$88:C570` goes to `$7E:A3B2` and is outside the
four planes. The shape, elevation and edge readers above were recovered from
the ROM. The comparison below covers their loaded values through the chosen
checkpoints. Other writers across play remain unqualified.

The dispatch plane is live state. Last-enemy conversion writes 8 at
`$82:8BC0` to activate the cup path, which uses the current subcell coordinates
and height. A texture lookup cannot account for that change. The dispatch
values and object registries have their own limits and lifetimes.
[Cup-entry audit](cpu-cup-entry.md)

## Original routine contracts recovered for replacement

These contracts describe the verified USA ROM behavior now reconstructed in
`src/course_collision.c`. They are behavioral contracts, not claims that the
host source is byte-identical 65816 assembly. Unless noted otherwise the
inventory entry and replacement entry are 16-bit accumulator and 16-bit index
(M=0, X=0), and the return is the original routine's RTL unless stated
otherwise.

### Shared compressed-stream decoder, `$80:9F18`

Entry passes the compressed source offset in X, the source bank in the low
byte of A, and the destination offset in Y. The destination bank is DB; the
course loader therefore relies on DB `$7E`. The routine temporarily sets D to
zero, uses direct-page scratch `$A2/$A4/$A5/$A7/$A8/$A9`, restores the
caller-visible D, and returns with X one past the last output byte and Y at
the terminating `$FF` command. PHP runs after D is temporarily zeroed, so
the stacked status byte has N clear and Z set. At return PLP restores that
status frame, after which PLD restores the caller-visible D and updates the
final N/Z bits from that value; the other final status bits come from the
restored frame. The accumulator's low byte is data-dependent; its high byte
follows the original width transitions rather than being reset.

The stream has no output-length operand. A command byte of `$FF` terminates
at a command boundary. Other commands use bits 7-5 as the operation. When
those bits are not `%111`, bits 4-0 plus one are the count. When they are
`%111`, bits 4-2 instead select the operation (shifted into bits 7-5), bits
1-0 are the high count bits, the next stream byte is the low count byte, and
the stored count is that value plus one. The operations are:

| Operation | Meaning |
| --- | --- |
| `$00` | Copy `count` literal stream bytes. |
| `$20` | Repeat one stream byte `count` times. |
| `$40` | Repeat one little-endian stream word `count` times, advancing the output by two bytes per repetition. |
| `$60` | Write one starting byte and increment it modulo 256 after each write. |
| `$80` | Copy forward from already-produced output. |
| `$A0` | Copy forward from already-produced output, reversing the bit order of each byte. |
| `$C0` | Copy from already-produced output while decrementing the reference offset. |
| `$E0` | Copy forward from already-produced output. This operation is reachable only through the extended command encoding, whose comparison chain falls through to the forward-copy handler. |

Reference commands carry a two-byte offset in big-endian order. The offset is
added to the original destination base, not to the current output position.
The decoder does not bounds-check the reference or the output. The extended
`$E0` fallthrough also traverses all three reference-operation comparisons,
adding seven instruction cycles relative to a direct `$80` match.

### Course collision-plane loader, `$82:B1CA`

The loader's fixed prologue zeroes `$7E:6B90-8B91` by seeding zero and using
an overlapping forward block move. It copies 32 header bytes through the
three-byte table entry at `$88:A770 + 3 x map`, stores zero at `$8B9C`, and
shifts `$8B98` and `$8B9A` left three bits in place. It then decodes, in
order, the shape stream from `$88:AA70` to `$6B90`, the dispatch stream from
`$88:AD70` to `$8390`, the elevation stream from `$88:B070` to `$7390`, the
edge stream from `$88:B370` to `$7B90`, and the occlusion stream from
`$88:C570` to `$A3B2`. Every pointer index is the 16-bit value at `$ABB6`,
which is three times the map ID. Each table item is a little-endian 16-bit
offset followed by a bank byte. The final A/X/Y are those left by the last
decoder call. The final carry is the last shift-out bit from `$8B9A`; N is
clear and Z is set.

### Main surface-height query, `$81:9479`

Input is a 16.16 position split across `$D9F0/$D9F2` for X and `$D9F4/$D9F6`
for Y. The fractional words first produce a subcell selector in `$DA02`:
both fractional words are added; carry and their unsigned ordering select
values zero through three. The integer coordinates then use the hardware
multiplier through the byte-pollution arrangement described above. The low
16-bit cell index is written to `$D9FC` before validation, including for
positions later rejected.

A negative signed integer coordinate, an unsigned integer coordinate equal
to or above the width/height word, or shape zero clears `$D9FE`, `$DA00`,
`$DA0A`, `$DA04`, and the 16.16 height at `$DA06/$DA08`. A valid nonvoid
cell writes its shape to `$D9FE`, elevation index to `$DA00`, dispatch byte
to `$DA0A`, surface-table selector to `$DA04`, and the height to
`$DA06/$DA08`. Shape bit `$10` selects the diagonal family. The per-shape
word at `$81:9629 + 2 x shape` is subtracted in diagonal forms. Elevation
is added afterwards as the 16.16 word pair indexed by `2 x elevation` from
`$88:8000` (low) and `$88:80C8` (high).

Simple forms use the constant `$5A82`, the X fraction, the Y fraction, or a
bitwise complement of one fraction. The fraction is masked with `$FF80`,
byte-swapped, shifted with carry propagation, and used as a word index into
the ramp table at `$88:8190`. Diagonal forms sum fractions, using a bitwise
complement rather than two's-complement negation for inverse axes. The sum is
rotated through carry and shifted to a masked even ramp index before the
per-shape subtraction. Direct entry points `$9534/$9539/$953E/$9543/$954B`
are the five simple forms and `$9597/$959A/$95A3/$95AF/$95BB` are the five
terminating diagonal forms. They expect the fractional inputs in the same
absolute memory locations, the elevation byte offset in Y, and `2 x shape`
at direct-page `$BA`.

### Direct-page surface sampler, `$81:9661`

The sampler is a separate long-called implementation. Its input is a 16.16
position in direct-page `$00/$02` (X) and `$04/$06` (Y). It writes the
quarter selector to DP `$10`, the unvalidated cell index to DP `$16`, the
elevation index to DP `$12`, shape to DP `$0C`, dispatch byte to DP `$14`,
the surface-table selector to DP `$0E`, and the 16.16 height to DP
`$08/$0A`. Shape zero clears those outputs after the index calculation.
Unlike the main query, this sampler performs no coordinate bounds checks.
Its indexed plane reads use normal absolute indexed addressing and therefore
may cross from bank `$7E` into `$7F` for large unchecked indices.

The sampler shares the main query's shape tables, ramp table, and elevation
base arrays. Its diagonal inverse forms use two's-complement negation
(`EOR #$FFFF` followed by `INC A`) where the main query uses only bitwise
inversion. Its direct entry points `$96EE/$96F3/$96F7/$96FB/$9702` are the
simple forms and `$974A/$974D/$9754/$975F/$976A` are the terminating
diagonal forms. Dispatch-table selectors one through four transfer to
`$9748`, a two-byte branch-to-self guard rather than a returning service.

### Edge query, `$81:92AC`

This is a short-called (RTS) helper. X selects a 16-bit mask from
`$80:8815`; Y is the source-cell index. The helper intersects that mask with
the edge-plane byte at `$7B90,Y`, keeps only bits `$0F`, and returns without
other writes when the result is zero. On a hit it copies direct-page `$48`
into `$D9E6`, computes `4 x $DA1E + $48` in X, reads a byte at
`$81:92D0,X`, and writes it to `$D9E8`.

### Replacement oracle boundary

`tests/test_course_collision_replacement.py` executes the original ROM
bytes with the vendored 65816 interpreter and compares the C replacement's
final architectural registers, processor flags, hardware multiplier state,
and the flat WRAM image outside a small call-frame window. Coverage includes
loaded map indices 0, 1, 2, 127, 128, 184, and 255, synthetic decoder
streams for every command family, extended lengths, and extended reference
directions; a nonzero-entry-D decoder case; shapes 1-27, simple and diagonal
orientations, direct fragment entries, boundary and invalid positions,
unchecked sampler indices, and edge hit/miss combinations. The oracle also
compares exact final instruction-cycle totals and exact final master-clock
totals under the SNES bus-speed model. It is still a final-state
behavioral oracle: it does not establish ordered per-instruction bus access
timing or byte-matching host assembly.

### Runtime timing handoff

The compressed-stream decoder and collision-plane loader are long enough
that running their complete C bodies atomically inside one recompiled call
can cross a frame deadline at a different point from the original
interpreter. When either helper is entered as the direct paired bounce from
the interpreter, it therefore yields back to the original ROM entry before
doing any work. The interpreter then executes the original bytes with its
normal per-instruction deadline and interrupt sampling. Outside that direct
handoff, the recovered C body remains the behavioral replacement and is the
implementation checked by the oracle. The short surface and edge queries do
remain native in gameplay.

This policy was validated with the deterministic `hole-shot` route
(`normal:1:1`, 900 frames). With the surface and edge replacements active
and the loader/decoder handoff enabled, final WRAM SHA-256
`01f57a4bcada7e8ab206e0bd1ac8b68e9020b6f7564efa8916308e7dd232156f`
and screenshot PPM SHA-256
`c5340e2b13460e434d3a57d8a2be9d092cd15a0075a0e68a9a2f872f8bd6251f`
matched the otherwise identical no-HLE control exactly. Before the handoff,
the same route diverged in ball cell timing and ended at WRAM SHA-256
`7792b35d8eb0772a5d10806bddad0f83c05be9dd07ddfd932c1fda45eeea1957`.

A same-executable host-cost comparison forced the course-collision entries
back to the byte interpreter with the runtime deny list. After one warm-up in
each mode, six order-balanced pairs of the 900-frame workload above produced
median process CPU times of 3.914 seconds with the replacements active and
4.008 seconds in the forced-interpreter control. Positive paired deltas mean
the replacement build was faster; they ranged from -0.125 to +0.406 seconds,
with a +0.055 second (+1.4%) median. Treat that as neutral or inconclusive,
not a demonstrated performance win. Every measured run ended at the same WRAM
hash above. Wall-clock frame rates had host-scheduling outliers and were
rejected. This Windows desktop measurement does not qualify lower-power
targets.

## Bounds for inspection and authoring

| Constraint | Evidence |
| --- | --- |
| 2,048 bytes per plane | The four destinations are spaced `$800` bytes apart and the next region is the header. A non-overlapping layout requires `width × height ≤ 2048`; each stream must fit in its plane independently. The original decoder has no per-plane cap. |
| Positive width and height | The dispatch scan at `$82:B32D–$B379` starts at `width − 1`, decrements within a row, and advances rows until the row count equals height. Zero underflows the width-derived starting index or makes the row termination wrap. |
| Width at most 255 for the collision index | `$81:949C–$94B2` byte-swaps the width, ORs in the integer Y word, and stores both bytes at `$4202/$4203`. The hardware multiplies the two unsigned bytes. It adds integer X to the product and retains the low 16 bits in `$D9FC` and X. For widths 1–255 and rows 0–255 this is `y × width + x`. A high width byte can pollute the row operand. A high row byte can pollute the width operand and the row operand retains only eight bits. A height of 256 fits this arithmetic, but compatibility across the rest of the guest has not been verified. |
| Coordinate rejection | `$81:94B3–$94C5` rejects a negative signed integer coordinate, then compares the nonnegative coordinate against the corresponding full dimension word using unsigned carry. It rejects equality and above. Invalid coordinates and shape zero reach `$81:94DA`, which clears the surface and dispatch outputs. `$D9FC` was already calculated and can hold an out-of-range index. There is no modulo wrap into the grid. The separate sampler at `$81:9661` computes the product too, and its shown plane reads proceed without these checks. |
| Shapes and elevations | The shape query indexes `$81:9D81` with `shape × 8 + quarter × 2`, and the diagonal path addresses the per-shape word at `$81:9629 + shape × 2`. The latter's 28 entries end where the code at `$81:9661` starts. Elevation arrays begin at `$88:8000` and `$88:80C8`, followed by the ramp table at `$88:8190`. Each base array has 100 words. The reader does not clamp before indexing; 28 and 100 are the first indices beyond the respective supported tables. |

`KdcCourseGeometryInit` and the inspector apply the current host admission
policy of dimensions 1–255 with area at most `$800`, shapes 0–27, and
elevation indices 0–99. That policy checks every active cell, including void,
and ignores plane padding. The existing Hole Editor has a 40×40 canvas, a
height cap of 4, and its own brush, projection and object checks. Those are
limits on that editor's authored format. Guest capacity for actors, tasks,
visual maps, other streams, and combinations of fields remains open. The
inspector accepts no edits or raw record inputs. The orbit mesh continues to
use continuous heights for presentation. [Orbit camera](orbit-camera.md)

## Edge response experiment

At `$81:9001` the edge check compares the old and new cells. In an axis-only
crossing it calls `$81:92AC` with the old cell index from `$DA1C` in Y. The
test at `$81:92B0` intersects the indexed mask from `$80:8815` with the edge
plane, then keeps only bits `$0F`. On a match it stores an edge direction in
`$D9E6` and a response-table byte in `$D9E8`. The rolling caller at `$81:80F0`
then takes the path through `$81:8A03`, which runs the response at `$81:9390`,
restores the previous sampled position through `$81:87B2`, and increments
`$DA52`. With no mask match, the flat control crossing stays at the new
position and `$DA52` stays zero.

| Source-to-destination move | Matching source-cell bit | `$D9E6` on match |
| --- | --- | --- |
| `(6, 2)` → `(7, 2)` | `$02` | `$0003` |
| `(7, 2)` → `(6, 2)` | `$08` | `$0001` |
| `(7, 2)` → `(7, 3)` | `$04` | `$0000` |
| `(7, 3)` → `(7, 2)` | `$01` | `$0002` |

Each case began from a fresh loaded map 0. Both cells were flat, at equal
elevation, with zero dispatch and edge bytes. The diagnostic called the guest
surface routine at `$81:9479` to sample positions 1/256 cell either side of the
boundary, at the midpoint along the other axis. It held shape, elevation,
position samples, and the proposed roll velocity fixed while writing one edge
byte immediately before the second sample and the stock roll path.

For each direction, only the matching low bit on the source cell produced an
edge hit and restored the ball to the source cell. The stock value, opposite
bit, `$80`, and the matching bit placed on the destination instead all let the
crossing proceed. The host trace showed the old-cell read at `$81:92B0` and its
masked result at `$81:92B6`. The perturbed byte was still present at the
pre-consumer checkpoint and after the response in both engines. This rejects
an art-only flag, a symmetric blocker, and a destination-cell interpretation
for these crossings. Airborne, diagonal, unequal-height, and multiplayer
responses to edits still need their own coverage.

## Reproduce and inspect

The build used checkout `0ecb891263eda55bd65ffd0138996c1834b6170f`, SNESRecomp
`147b55e252dcb3e7680a99c7c2f50e7183891844` with the repository's guarded
preparation, and the 1 MiB USA ROM SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.
The reference was Snes9x 1.63 at
`fae2fea08f74180759ef540ee94259213f503480` with DLL SHA-256
`72e0f16839c0298d8ce52eb2281e83feaede49af73936a39bb782b0f488e92e0`.

Build with `./tools/setup.ps1`. The recorded build passed `-SdlSource` to
reuse a local checkout of SDL 3.4.10. The temporary patch builds an interpreter
diagnostic which delivers a WRAM probe at the loader's return and captures it
after the guest response. Use it from a clean copy of `src/dev_start.c`.

```powershell
New-Item -ItemType Directory -Force local/course-plane-build | Out-Null
Copy-Item local/guarded-build/KirbyDreamCourseRecomp.exe local/course-plane-build/stock.exe
git apply tools/diagnostics/course-planes-host.patch
try {
    ninja -C local/guarded-build KirbyDreamCourseRecomp
    if ($LASTEXITCODE) { throw 'Probe build failed' }
    Copy-Item local/guarded-build/KirbyDreamCourseRecomp.exe local/course-plane-build/probe.exe
} finally {
    git apply -R tools/diagnostics/course-planes-host.patch
}
ninja -C local/guarded-build KirbyDreamCourseRecomp
python -B tools/diagnostics/verify_course_planes.py `
    --stock-exe local/course-plane-build/stock.exe --probe-exe local/course-plane-build/probe.exe
```

The reference starts with zero WRAM and zero 8 KiB SRAM. After 260 no-input
frames the diagnostic restores the same in-memory boot snapshot for each map,
sets the three indices, and calls `$82:B1CA`. The stock host uses the existing
developer start with separate zeroed SRAM, no input, and `--fallback`. It
captures zero-based frame 599. The interpreter probe uses its own isolated
start on map 0 and intercepts the original loader's return at `$82:B270`.

| Slot | Host context | Grid | Matching host/reference bytes |
| --- | --- | --- | --- |
| 0 | `normal:1:1` | 12×12 | 8,192 plane bytes and 32 header bytes |
| 128 | `multi:1:1` | 12×12 | 8,192 plane bytes and 32 header bytes |
| 184 | `map:184` | 16×16 | 8,192 plane bytes and 32 header bytes |
| 255 | `map:255` | 16×16 | 8,192 plane bytes and 32 header bytes |

All four planes matched over `$7E:6B90–$7E:8B8F`, including their padding.
The twenty isolated edge cases matched on sampled X/Y and velocity, edge
direction and response, height-step result, collision counters, and the
compared plane bytes. A second run reproduced the four reference snapshots
and all twenty measured outcomes. The
known first full-WRAM difference on ordinary boot remains host frame 15 vs
reference frame 16 at `$7E:00A7`. [Compatibility](compatibility.md)

Slots 184 and 255 resolve to identical pointers in all six tables used by
`$82:B1CA`. They also produced the same compared WRAM. Raw selectors use the
single-player context here. Slot 184's opening-sequence use needs cinematic
initialization evidence. Other normal maps, all extra maps, other multiplayer
maps, multiplayer turn transitions, raw slots outside this pair, and all
cinematic routes were outside this experiment. [Slot reference](hole-ids.md)

The diagnostic prints a private `local/course-planes-*` directory containing
`manifest.json`, the boot log and the case captures. Its manifest points to
the corresponding host scenario manifests. Inspect a local capture with
`python -B tools/inspect_course_planes.py CAPTURE --cell 6 2`. Omit `--cell`
to validate the active region and print its dimensions. Supply a complete
128 KiB capture from the verified USA loader. Schema version 1 prints the raw
edge byte, axis directions for the proven low bits, upper bits as unresolved,
and the raw dispatch byte. The tool opens the capture read-only and reports
malformed input and out-of-bounds coordinates as errors. Keep the dumps and
diagnostic executable under `local/`.
