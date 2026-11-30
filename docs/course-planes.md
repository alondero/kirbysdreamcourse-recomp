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
