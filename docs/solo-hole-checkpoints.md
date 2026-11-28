# Solo Course 1 hole transition checkpoints

[Issue #84](https://github.com/alondero/kirbysdreamcourse-recomp/issues/84)
covers ordinary solo normal Course 1, Hole 1 to Hole 2. A later scorecard
acknowledgement leaves the same recorded score, progression, starting ball
and object registry, but advances the guest RNG nine more times. The RNG
difference survives into the next aiming loop in the stock reference and
both host execution modes. Its effect on subsequent shots remains unknown.

## Inputs and evidence

| Component | Identity |
| --- | --- |
| Project checkout | `0d947a98d3469f5302621dccdbd5d13c76ef04e0`. Issue discovery baseline `e18a4f753f54ed8bedf015f7bd634d26f6fc4241`. |
| Headerless USA ROM | 1,048,576 bytes, SHA-256 `0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`, verified before use. |
| Snes9x 1.63 | Source `fae2fea08f74180759ef540ee94259213f503480`, stock libretro DLL SHA-256 `72e0f16839c0298d8ce52eb2281e83feaede49af73936a39bb782b0f488e92e0`. |
| Traced Snes9x | Same pin with the [diagnostic patch](../tools/diagnostics/snes9x-solo-hole-checkpoints.patch), DLL SHA-256 `19820eea9d0bcbc79d918f0e68cc51a0bf85b9355056d3e6362014b43fdf48f9`. |
| Guarded Windows host | Framework `147b55e252dcb3e7680a99c7c2f50e7183891844`, executable SHA-256 `d5dab3346ef54e8e59b2f3ee9cdb607af8de097d5348b8f47cb15036391818bd`. |

Snes9x starts from ordinary boot with zero SRAM and zero WRAM. The host
starts with ordinary boot, an 8 KiB zero-filled save, and isolated config.
The shared recording reaches a visible scorecard at frame 12000 showing 12
for Hole 1 and 12 total. The branches hold A for ten frames at the times
below, then leave input idle through frame 14000. Both reference images at
14000 show Hole 2, Shot 01, and aiming guides.
[Prior experiment](faster-transitions.md#deterministic-reference-experiment),
[reference runner](../tools/reference_capture.py),
[host runner](../tools/run_game_scenario.py).

| Branch | First A input, one-based | Recording SHA-256 |
| --- | ---: | --- |
| Original wait | 12301 | `f7afa9599292ce8ad59e27716285ab2579114949d04d10ae21be31a9233f3634` |
| Earlier acknowledgement | 12001 | `5c8634692591884650063c80268702c35d8a7f498df9c791100223ae31eebf04` |

## Field map

Words are little-endian. At the tally, acknowledgement, progression, loader
and aiming sites, the guest is in native mode with 16-bit A and indexes,
`DB=$7E` and `D=$1E00`. The RNG temporarily selects an 8-bit accumulator
and restores P before returning. Its absolute low-WRAM accesses use `DB=$7E`
and its long accesses target bank `$00` I/O. The NMI queue sites use low-bank
mirrors of `$7E` with `D=$0000` for the consumer.

| WRAM address | Width, meaning and layout | Writer and reader evidence |
| --- | --- | --- |
| `$7E:D80A + 2*hole` | u16 strokes, P1 score table, zero-based hole. Static versus path has a second base `$D81A`, 16 bytes apart. | `$83:D4F6` loads the hole word offset. The solo path reads `$D82A` at `$83:D4FE`, subtracts one except when the word is 99, and stores at `$83:D507`. `$83:CF15` reads the entry for the scorecard. High confidence for the solo entry. The 99 and versus branches have static evidence only. |
| `$7E:D82A + 2*player` | u16 internal stroke counter. 13 at Hole 1 completion, 1 during Hole 2 load, 2 at first aiming while HUD shows 01. | `$80:C1DC/$C1DF` initialize the two words to 1. `$80:C502/$C50B` read and increment the active slot at turn setup. `$83:D4FE` consumes the P1 value. High. |
| `$7E:D7E0` | u16 scorecard running total in strokes in this solo path. Other seat layout unresolved. | `$83:CFF7` clears it. `$83:CF20/$CF23` add and store the drawn entry. `$83:CF3E` reads it for drawing. High. |
| `$7E:D76C + 2*player` | 16-bit per-player counter. Units and signedness unresolved. | `$80:F48C` loads the active word offset, `$F48F` increments that slot 1 → 2. `$80:C23A/$C23D` clear the pair. High for the accesses. No score dependency was established. |
| `$7E:6A5A/$6A5E/$6A60` | u16 zero-based course, zero-based hole and hole byte offset into word tables. | `$80:F4F0` increments the hole after the scorecard returns, then `$F4F7` stores twice the hole index. `$82:B0A4/$B0AC` read course/hole, and `$83:D4F6` reads the offset. Course initialization precedes this slice. High. |
| `$7E:ABB2/$ABB4/$ABB6` | u16 map ID and its byte offsets into two- and three-byte tables. | `$82:B0A4` computes `8*course + hole`. `$B0B2/$B0B6/$B0BD` store the ID and scaled values. At `$80:C168` they are 1, 2, 3. High for values and scaling. |
| `$7E:17FF/$EAB9` | Multiplayer and normal/extra context. Both zero in the observed words. | `$83:D4F9` reads the 16-bit multiplayer flag. The host guard reads the normal/extra flag as a word. Guest writes and the guest `$EAB9` read width remain open. [Host guard](../src/transitions.c). |
| `$7E:6A58/$1801/$1803` | u16 turn selection, active seat index and active seat word offset. All zero here. | `$80:C131` clears the solo selection, `$C14A` reads it, `$C14D` copies it, and `$C151` stores twice the index. `$80:F48C/$C4FF` read the offset. High for solo. |
| `$7E:004F + 2*seat` | u16 input bits consumed by the scorecard. A contributed `$0080`. | `$80:82ED` writes the seat 0 word. `$83:D490` reads `$6B84`, `$D495` reads the selected word, `$D498` masks `$9080`, and `$D49B` branches back on zero. `$D49D` is the accepted path. High for seat 0. The selector was 0 there and `$FFFF` at readiness. Its complete ownership and sentinel rules remain open. |
| `$7E:0079/$007B` | Two unsigned words in one RNG state. The low byte of the second word feeds the next call. | `$80:87DD` enters the routine. `$87E0/$8801` read the first word and `$87E6` reads the low byte of the second. `$87F3` writes the second word and `$880A` the first. `$8814` returns an 8-bit sample in A. High. |
| `$7E:D8AA/$D8AE`, `$D8B2/$D8B6`, `$D8BA/$D8BE` | Stored ball U/V/Z. Each pair is an unsigned fraction and signed integer word in 16.16 world units. Each component array has a two-byte player stride. | `$80:C3D0/$C3E3`, `$C3D8/$C3EE`, `$C415/$C421` store the pairs. `$80:C8D9` selects the active ball and reads U/V into the live fields. `$80:F756/$F75C` read Z. High. [Ball coordinate evidence](orbit-camera.md). |
| `$7E:D9F0–D9FA`, `$D9B4/$D9B6/$D9B8/$D9BA/$D9C4` | Live ball 16.16 position pairs, 16-bit aim angle, loft, spin selectors and ability ID. Shared active-player fields. | `$80:C3D3/$C3E6/$C3DB/$C3F1/$C418/$C424` initialize XYZ. `$81:BAF3` reads them at aiming entry and `$81:BB1B–BB39` restores position after preview. `$80:C954` sets the aim read by `$81:BA48`. `$C5CF/$C5D5/$C5DB` set loft/spin and `$F79B` copies ability. High for access sites and sampled values. [Shot and ability evidence](cpu-opponent.md#usa-integration-evidence). |
| `$7E:B4B8/$B4F8/$B538/$B578` | 32 u16 entries per array with two-byte stride. Kind, task offset and U/V tile cells. Kind `$FFFF` terminates the active list. | Block move `$82:B319` initializes registry storage. `$82:B40F/$B3CE/$B3FB/$B400` populate the columns. High for the initial registry. [Registry reader](../src/cpu_opponent.c). |
| `$7E:6B38` | u16 aiming start delay, in input-loop iterations. Zero at first Hole 2 aiming. | `$80:F313` initializes the word. The static post-boundary path at `$81:A691/$A696` reads and decrements it when nonzero. High for initialization and the observed zero. |
| `$7E:0022/$0024`, `$7E:004E` | u16 DMA queue consumer/producer byte offsets and u8 NMI counter. | `$80:872B` advances the producer by eight modulo `$200`. `$80:83CD` writes the consumer cursor after programming DMA. `$80:81B6` increments `$004E` in the NMI handler. High. |

## Events and measured state

Reference frames are one-based libretro calls. Each event is a pre-opcode
observation. An event following a store sees the new value. Multiple events
within one frame retain instruction order.

| Event | Site and qualification | Original | Earlier |
| --- | --- | ---: | ---: |
| HoleCompleted | `$80:F48C` on Course 1 Hole 1. Active slot 0, `$D82A=13`, score entry 0. | 11122 | 11122 |
| TallyEntered | First `$83:D4F6`, called by `$80:F4CC` after the completion animation begins. | 11128 | 11128 |
| ScoreCommitted | First `$83:D50A` after `$D507` stores 12 for Hole 1. The same store runs at 11276 and 11551 with no score change. | 11128 | 11128 |
| ScorecardTotalComputed | `$83:CF26` after the `$CF23` total store, reached via `$83:D432`. Total 12. | 11551 | 11551 |
| AcknowledgementAccepted | First `$83:D49D` after the A bit passes the gate. The wait starts polling at `$D495` at 11567. | 12301 | 12001 |
| ProgressionCommitted | `$80:F4FA` after `$F4F0/$F4F7` store hole 1 and offset 2. Map ID still 0. | 12318 | 12018 |
| LoaderEntered | `$80:F256` via `$F506` after the progression stores. | 12318 | 12018 |
| MapSelected | `$80:C168` after map ID becomes 1. Ball and registry setup follow. | 12318 | 12018 |
| AimingEntered | `$81:A619` via `$80:F325` before preview initialization. | 12535 | 12236 |
| NextHoleReady | First `$81:A680` in Hole 2 after the preview returns to `$A65B`. The start delay `$6B38` is 0, consistent with the input-loop path through `$A691`. | 12537 | 12238 |

At readiness the Hole 1 score and scorecard total are both 12. Both branches
have internal stroke count 2, active slot 0, aim `$005A`, flat shot, spin 6/6,
and ability 0. Stored U/V/Z is `6:8000 / 13:8000 / 0:B504` and live U/V/Z
is `6:8000 / 12:A9A7 / 0:B504` (integer and hex fraction). The four registry
arrays agree. Six active `(kind,task,U,V)` rows in hex precede the terminator.
The rows are `(02,00,04,0B)`,
`(4C,02,02,0F)`, `(4C,04,05,11)`, `(4C,06,03,11)`, `(02,08,07,13)`,
and `(02,0A,01,13)`.

The full 8 KiB SRAM image reconstructs identically at each event, SHA-256
`c00da21c076a025ddd7a1b5bad3a667de8e4769a222712e5b07950dad4ebb92e`.
The trace shows **zero SRAM writes** and 2,271 SRAM read transactions in
each slice, including reads at `$81:C49F/$C4C4/$C4D3/$C4DC/$C4EB/$D5C8`.
Replaying writes from the start snapshot reconstructs the full end snapshot
byte for byte. Save record and checksum field meanings remain unqualified.
[Pinned Snes9x memory map](https://github.com/libretro/snes9x/blob/fae2fea08f74180759ef540ee94259213f503480/memmap.cpp).

### RNG and first divergence

Both runs start the slice at `9157/AE55`. With `a=word($0079)` and
`b=low_byte(word($007B))`, the routine multiplies `low_byte(a) * b` via
`$00:4202–4203` and reads the product at `$00:4216`. The next `$007B`
is `((low_byte(a) << 8) | b) + $006D` modulo 65536. To update `$0079` it
adds bits 2–3 of the product to `a`, shifts the low 16 bits of the sum right
one and sets the top bit if the sum overflowed 16 bits or was odd. The
return value uses product bits 4–11. This matched every observed call.
Seeding occurs before the slice.

| Observation | Original | Earlier |
| --- | ---: | ---: |
| Calls from `$84:B119`, completion and scorecard animation | 79 | 70 |
| Calls from `$84:B86D`, next-hole intro animation | 10 | 10 |
| Total calls through NextHoleReady | 89 | 80 |
| Words at AcknowledgementAccepted | `6485/07F8` | `1A30/5F49` |
| Words at LoaderEntered | `6485/07F8` | `068C/1923` |
| Words at NextHoleReady | `7A5A/B33A` | `B243/8665` |

The two call sites use the return value to index tables for visual task
offsets and motion. `$84:B11D` masks four bits and `$B12A/$B136/$B143` write
task attributes. `$84:B871` masks three bits and `$B880/$B88C/$B899` write
intro-task attributes. The first 70 calls have identical input state,
output and caller. At equal reference frame 12019 the original wait makes
call 71 at `$84:B119`, writing `$007B=8C90` then `$0079=8346`. The earlier
branch stays at `068C/1923` until its intro makes call 71 at 12101 from
`$84:B86D`. The first intro sample from the matched caller is `0D` in the
original and `32` in the earlier branch. This establishes an unequal RNG
update and a difference at a matched consumer. Score and progression agree
at the corresponding events.

Stock Snes9x repeats show **no first divergence within either branch** in
per-frame video, audio, WRAM or SRAM. One run per branch also passed the
snapshot restore and replay from after frame 11999. The two traced repeats
per branch reproduce their instruction/access logs and snapshots byte for
byte. Each traced run matches stock per-frame records through frame 14000.
Between branches, the first fixed-index mismatch is WRAM at 12001, video at
12002 and audio at 12019. SRAM matches at each frame. Full WRAM differs in
474 bytes at 14000 and in 532 bytes between original 14000 and earlier
13700. The actual NextHoleReady states still differ in 473 bytes, beginning
at `$7E:0022`. DMA queue cursors and RNG explain specific differences.
Some scratch and task-state bytes remain unclassified.

### Host comparisons

The four guarded Windows runs used SDL-Software and all passed their
14,000-frame scenarios. Inspected captures show Hole 2, Shot 01 and aiming
guides. Within each branch the native and interpreter modes have identical
WRAM for all 2,900 captured frames, 11100–13999, and identical terminal PNGs.
Each final disk SRAM matches stock reference.

| Completed host-frame sample | Original | Earlier | Both dispatch modes |
| --- | ---: | ---: | --- |
| First completion counter increment | 11121 | 11121 | `$D76C=2`, RNG `9157/AE55`. |
| First recorded score | 11127 | 11127 | `$D80A=12`, `$D82A=13`. |
| First scorecard total | 11549 | 11549 | `$D7E0=12`. |
| First updated hole and map | 12317 | 12017 | Hole/offset/map `1/2/1`, `$D82A=1`. |
| Aiming setup visible in WRAM | 12534 | 12235 | `$D82A=2`, aim `$005A`. |
| Ready-state sample | 12536 | 12237 | Selected score, turn, ball, aim and registry data match the corresponding reference readiness values. RNG matches per branch. |

Earlier-branch fallback write logs independently confirm `$83:D507` stores
in completed-frame intervals 11127, 11274 and 11549, `$80:F4F0/$F4F7/$C1DC`
stores on 12017, and `$80:C50B` on 12235. These sites used `DB=$7E`,
`D=$1E00` and 16-bit A/X. Host readiness is a completed-frame field
comparison around the setup changes. The host `$81:A680` instruction was
outside the write probe.

Fixed-index host/reference full WRAM differs from the first sampled host
11100/reference 11101. At the final frame, 449 bytes differ in the original
branch and 465 in the earlier, both first at `$7E:0022`. The established
boot mismatch at host 15/reference 16 was outside this capture window. Use
one-based versus zero-based conversion to interpret frame labels, and
guest events when aligning state. [Compatibility baseline](compatibility.md),
[pinned framework write logger](https://github.com/RetroPortingToolKit/snesrecomp/blob/147b55e252dcb3e7680a99c7c2f50e7183891844/runner/src/cpu_state.c).

## Reproduction and regression checks

The two expanded recordings were unavailable. The main checkout's ignored
`local/course-completion-12000.json` matched the historical base hash. Copy
it to `local/gh84/course-completion-12000.json` and recreate both exact
recordings with this Python snippet. Without the base, record natural
first-hole completion through original menus from zero SRAM, confirm the
scorecard visually, then append a ten-frame A hold at two times during the
wait. Those fixtures get their own hashes and event frames.

```python
import hashlib
import json
from pathlib import Path

root = Path('local/gh84')
source = (root / 'course-completion-12000.json').read_bytes()
assert hashlib.sha256(source).hexdigest() == 'a665dc2e57adc58393053d315be3013970b2fe7da08ed22bb0a2c898e2dbe917'
base = json.loads(source)
for name, frame in (('original', 12301), ('earlier', 12001)):
    events = base['events'] + [{'frame': frame, 'count': 10, 'button': 'a'}]
    branch = json.dumps({'frames': 14000, 'events': events}, indent=2) + '\n'
    data = branch.replace('\n', '\r\n').encode('ascii')
    (root / f'score-{name}-exact.json').write_bytes(data)
    print(name, hashlib.sha256(data).hexdigest())
```

Run stock twice per branch. Reference frames are one-based. The first run
per branch also exercises snapshot restore and replay.

```powershell
$rom = "Kirby's Dream Course (USA).sfc"
Get-FileHash -LiteralPath $rom, 'local/reference/snes9x_libretro.dll'
foreach ($branch in 'original', 'earlier') {
    foreach ($repeat in 'a', 'b') {
        $extra = @()
        if ($repeat -eq 'a') { $extra = @('--roundtrip-frame', '11999') }
        $recording = "local/gh84/score-$branch-exact.json"
        $out = "local/gh84/stock-$branch-$repeat.json"
        python tools/reference_capture.py --rom $rom --core local/reference/snes9x_libretro.dll `
            --frames 14000 --input-recording $recording --output $out --wram-frame 13700 `
            --wram-frame 14000 --sram-frame 14000 --image-frame 12000 --image-frame 14000 @extra
    }
}
```

The tracing build used MinGW-w64 GCC 15.2.0 and GNU Make 4.4.1. The probe
records pre-opcode CPU state, CPU memory helper accesses and WMDATA
`$2180` accesses, including DMA writes through its register helper.
Direct fast-path DMA reads are outside the read log. The probe tags SRAM
from the actual LoROM memory map and marks accesses in DMA/HDMA. Each
snapshot is 128 KiB WRAM followed by 8 KiB SRAM. The binary trace contains
eight little-endian u32 fields per record. Allow about 1 GB per
original-wait trace.
[Pinned Snes9x source](https://github.com/libretro/snes9x/commit/fae2fea08f74180759ef540ee94259213f503480),
[probe patch](../tools/diagnostics/snes9x-solo-hole-checkpoints.patch).

```powershell
git clone https://github.com/libretro/snes9x.git local/gh84/snes9x
git -C local/gh84/snes9x checkout --detach fae2fea08f74180759ef540ee94259213f503480
$patch = (Resolve-Path tools/diagnostics/snes9x-solo-hole-checkpoints.patch).Path
git -C local/gh84/snes9x apply --check --unidiff-zero $patch
git -C local/gh84/snes9x apply --unidiff-zero $patch
mingw32-make -C local/gh84/snes9x/libretro platform=win -j8
Copy-Item (Join-Path (Split-Path (Get-Command gcc).Source) 'libwinpthread-1.dll') `
    local/gh84/snes9x/libretro
$core = 'local/gh84/snes9x/libretro/snes9x_libretro.dll'
$sha = (Get-FileHash $core).Hash.ToLowerInvariant()
$private = (Resolve-Path local/gh84).Path
foreach ($branch in 'original', 'earlier') {
    foreach ($repeat in 'a', 'b') {
        $prefix = Join-Path $private "probe-$branch-$repeat"
        $env:KDC_HOLE_TRACE = "$prefix.trace"
        $env:KDC_HOLE_MEMORY = "$prefix.memory"
        python tools/reference_capture.py --rom $rom --core $core --core-sha256 $sha `
            --frames 14000 --input-recording "local/gh84/score-$branch-exact.json" `
            --output "$prefix.json"
        python tools/diagnostics/read_solo_hole_checkpoints.py "$prefix.trace" "$prefix.memory" |
            Set-Content "$prefix.events.json" -Encoding ascii
    }
}
Remove-Item Env:KDC_HOLE_TRACE, Env:KDC_HOLE_MEMORY
```

Use the capture manifest for ROM, core, initial-state and input provenance.
The [event reader](../tools/diagnostics/read_solo_hole_checkpoints.py)
records event name, frame, guest PC, trace ordinal, score, progression, RNG
words and counts by caller, active player, ball, registry, SRAM digest and
the write set. It checks event order, score/progression invariants and exact
reconstruction of the ending snapshot. Compare records within each branch
across repeats and compare each traced `frames` array with its stock run.

For these fixtures, assert score stores `12,12,12` with only the first
changing the entry, map 0 at LoaderEntered and 1 at MapSelected, equal
selected player and registry fields at NextHoleReady, and an empty SRAM
write set. At NextHoleReady assert the branch-specific RNG pairs and call
counts `7A5A/B33A, 89` and `B243/8665, 80`. An equal-RNG assertion would
reject the observed stock behavior.

For the host runs, author `local/gh84/host-<branch>.json` with `frames=14000`,
`recording="score-<branch>-exact.json"`, `capture_from=11100`,
`capture_to=13999` and `screenshot=13999`. Check `$17FF/$EAB9/$6A5A` are
zero at 11999 and 13999, and `$6A5E/$ABB2` are zero at 11999 and one at
13999. Compare the named samples from the host table.
[Scenario check format](gameplay-verification.md#author-a-scenario).

```powershell
./tools/setup.ps1
foreach ($branch in 'original', 'earlier') {
    python tools/run_game_scenario.py "local/gh84/host-$branch.json" --renderer SDL-Software --timeout 240
    python tools/run_game_scenario.py "local/gh84/host-$branch.json" --renderer SDL-Software --timeout 240 --fallback
}
```

For the supplemental fallback write check, pass `SNESRECOMP_WLOG_ADDR=LO:HI:PATH`
with ranges `d80a:d82b` and `6a5e:6a61`, and `SNESRECOMP_WLOG_STATE=1` to
the staged executable after the scenario runner prepares its environment.
Both diagnostic runs preserved the uninstrumented final WRAM and SRAM
hashes. Keep recordings, images, saves, generated output and extracted
traces in ignored local storage.

## Coverage limits

Later RNG-dependent gameplay, unclassified readiness bytes, alternate
scores including the 99-stroke path, other holes, extra and multiplayer,
CPU and practice sessions, reset/load lifecycles, and save semantics remain
untested. A bounded follow-up for a gameplay claim would replay one controlled
Hole 2 shot from each ready state and trace any consumer of either RNG word
encountered during that shot.
