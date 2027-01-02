# Guest runtime profiling

The [current guarded-build replay](#guarded-build-replay-for-issue-63) measures
bounce timing and counts translated instructions in the issue's shot window.

The [issue #89 follow-up](#remaining-overhead-issue-89) measures the remaining
observer, bus and policy costs after the diagnostic cache. The older results
below remain historical observations.

The [issue #105 trial](#bounded-aot-trial-issue-105) adds instruction-level
execution evidence and tests one candidate against the promotion gates.

Issue [#63](https://github.com/alondero/kirbysdreamcourse-recomp/issues/63),
2026-11-15. Source baseline: `18bd9ed`. Framework:
`147b55e252dcb3e7680a99c7c2f50e7183891844` with the guarded patch stack.
The verified 1 MiB USA ROM has SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.

## Scope and method

The host's `stage=guest` timer includes `before_run_frame`, `RtlRunFrame`,
and frame bookkeeping. `RtlRunFrame` contains the beam driver, interpreted
and bounced 65816 execution, and APU synchronization, including a final
APU catch-up **after** `GameRunOneFrame` returns. Sampling only the beam
driver would omit that tail. Raster capture, composition and presentation
have separate host timers.

Tests use Windows x64, Ryzen 9 3900X, GCC 15.2.0 MinGW (POSIX/SEH), SDL dummy video/audio,
HD off, widescreen on, one rendering worker, audio output disabled,
unpaced fresh processes, zero initial SRAM and developer start `normal:1:1`.
Disabling host audio output does not disable guest APU/SPC/DSP execution.
The `shot` input from `benchmark_hd.py` runs through frame 1100; the timed
window is frames 350–1100 inclusive (751 frames). All three guarded APU
switches are explicitly enabled. The harness removes inherited game/SDL
environment settings and creates a new config and save directory per run.

Timing runs have host profiling enabled, with no sampler, state tracing,
screenshots or bounce logging. Three repetitions alternate build and
bounce-policy order. Sampling and validation use separate processes;
sampled-run times are not performance measurements. The executable's
SHA-256, source revision, platform, scenario, window, individual means,
maxima and counts are recorded in local `results.json` files.

WPR failed with error `0xc5585011` (system performance profiling policy).
The fallback, `tools/windows_guest_sampler.c`, attaches to the host's
oldest/main thread, suspends it, obtains its x64 context, unwinds through
`StackWalk64`, and resumes it before writing output. The sampling interval
jitters from 1 to 3 ms. PE unwind tables and the executable's retained COFF
symbols resolve game/framework frames; DbgHelp resolves external exports.
Baseline flags are `-O3 -DNDEBUG`; candidate C flags add `-g` without changing
optimization. No source or generated-code instrumentation is used for samples.

These are **main-thread wall-occupancy samples**, not ETW on-CPU events or
hardware counters. They can include descheduling or waits. The unpaced,
dummy-backend workload bounds that limitation but does not remove it.
Percentages are statistical observations, not exact CPU percentages.
Inline functions remain attributed to their containing function. A stack
counts as guest work only if it contains `RtlRunFrame`; percentages use that
denominator. The first recognized subsystem from leaf toward root owns the
sample, so APU/DMA/beam work nested in the interpreter is not counted twice.
Inclusive function counts overlap and must not be added.

## Results

Each cell lists the three unsampled run means, followed by their mean.

| Build | Bounce off (ms/frame) | Bounce on (ms/frame) |
| --- | --- | --- |
| Baseline | 5.442, 5.430, 5.151 → **5.341** | 5.300, 5.786, 5.540 → **5.542** |
| Diagnostic cache | 4.777, 5.445, 4.904 → **5.042** | 4.832, 4.963, 5.044 → **4.946** |

That is a 5.6% reduction in interpreter mode and 10.8% with bouncing enabled.
One interpreter pair regressed slightly; these three-run observations are
not a confidence interval or a portable speed guarantee. Individual-frame
maxima were noisy: baseline off/on 16.774/45.751 ms, candidate off/on
12.276/9.542 ms. No tail-latency improvement is established by those maxima.
The issue's earlier 5.6–5.9 ms figure is historical, not an invariant target.

The following mutually exclusive groups aggregate all three sampled runs per
build/policy. Beam clock/refresh helpers are separated even when called from
the bridge. All samples use the same host-frame window as the timing runs.

| Build/policy | Guest samples | 65816/bridge | APU/SPC/DSP | Beam/bus/other | DMA/HDMA | Generated entry/body |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Baseline, off | 4,748 | 80.67% | 12.83% | 5.98% | 0.53% | 0% |
| Baseline, on | 4,826 | 80.85% | 12.99% | 5.26% | 0.79% | 0.10% |
| Cache, off | 4,275 | 79.56% | 13.85% | 5.92% | 0.68% | 0% |
| Cache, on | 4,308 | 78.46% | 14.62% | 6.04% | 0.72% | 0.16% |

Baseline interpreter leaf samples include `_interp_run_core` (25.1%),
`getenv` (11.4%), `bridge_bus_read` (8.7%), `cpu_read8` (7.4%) and
`cart_getRomPtr` (5.6%). `interp816_runOpcode` is 29.6% **inclusive**, which
also includes memory/hardware work. With bouncing enabled, baseline `getenv`
leaf occupancy is 14.1%. After caching, it is 0% with bouncing off and 3.7%
with bouncing on. At that point the remaining bounce-time lookup included the
separate `SNESRECOMP_APU_HANDOFF` option; it was not yet cached because the
existing bridge tests changed that timing policy within one process. See the
later process-configuration cache result below.

The generated bucket includes entry guards and bookkeeping; its handful of
samples cannot establish how many translated game instructions executed.
The before/after data supports removing repeated diagnostic lookups, not a
claim that new AOT roots would recover the entire bridge share.

## Findings and bounded change

The baseline is dominated by the 65816 bridge and its memory-access/runtime
work, rather than SPC/DSP execution. Opcode execution alone is a smaller
part of that broad bucket: `_interp_run_core`, bridge bus reads,
`cpu_read8`, ROM mapping and runtime helpers also consume time.

An unexpected hot path is the CRT's `getenv`. Its sampled caller is the
`SNESRECOMP_WLOG_STATE` lookup at `_interp_run_core` entry. Beam scheduling
reenters the bridge many times per guest frame, so even a disabled diagnostic
repeatedly scans the Windows environment.

`patches/snesrecomp-bridge-diagnostic-cache.patch` caches this diagnostic
on first use, following the other cached bridge diagnostics. Both absence
and presence retain their meaning; an empty value still enables register
synchronization before interpreted instructions. This is process-scoped
configuration: changing this environment variable after the first bridge
entry is no longer supported. The game host has no live toggle for it.
The patch changes no guest instruction, timing, mapper, APU policy or
pre-opcode observer, and applies directly to the pinned framework revision.
Both ordinary setup and the native-experiment builder apply it.

## Interpreter versus AOT

`SNESRECOMP_LLE_BOUNCE=0` and `1` select policies in the same executable;
dispatch attempts do not measure translated instructions. Generated entry
guards can return to interpretation, and directly called generated routines
may also tier down. The current 52 dispatch entries and 49 compiled variants
therefore do not establish runtime coverage.

The current configuration still forces reset and NMI into LLE and leaves
the three indirect dispatch sites unresolved. Larger native roots might
avoid opcode dispatch, but would still need the mapped bus, beam deadlines,
interrupt timing, APU synchronization and game observers. The sampled bridge
share is not an estimate of removable AOT overhead. In particular,
`interp816_runOpcode` inclusive time includes bus and hardware calls.

This investigation takes the cheaper measured bridge optimization first.
There is no evidence here to remove guards or promote reset/NMI/indirect
dispatchers. Any later promotion needs instruction-level coverage, retained
`interp_bridge_add_pre_opcode_hook` observers from `course_sprites.c`,
`cpu_opponent.c` and `dev_start.c`, and deterministic parity before claiming
a speedup. Do not hand-edit generated code.

## Reproduction

Build with `tools/setup.ps1 -ReleaseDefaults` (or `tools/setup.py` with a
native Windows CMake). To retain line information with the same Release
optimization, reconfigure the build with
`-DCMAKE_C_FLAGS_RELEASE="-O3 -DNDEBUG -g"`, then rebuild. Preserve a baseline
executable from before the cache patch in a separate local directory.

```powershell
gcc -O2 -Wall -Wextra -Werror tools/windows_guest_sampler.c -o local/guest-sampler.exe -ldbghelp -lwinmm
python tools/profile_guest.py --executable local/guarded-build/KirbyDreamCourseRecomp.exe --baseline local/guest-baseline-build/KirbyDreamCourseRecomp.exe --repeat 3 --sampler local/guest-sampler.exe --validate
```

The `nm` and `objdump` tools must match the target; use `--nm` and
`--objdump` to select the MinGW binaries if MSYS tools shadow them.
Omit `--sampler` for portable timing/state comparisons. `--scenario still`
or `orbit` reuses the other deterministic benchmark workloads. A budget such
as `--max-guest-ms 5` makes the benchmark fail if any unsampled guest mean
exceeds that threshold; this is hardware-specific, not a universal CI gate.
All raw stacks, generated inputs, recordings, logs, saves and traces stay
under ignored `local/`.

```powershell
$env:SNESRECOMP_ROOT = (Resolve-Path local/guarded-framework).Path
python -m unittest discover -s tests -p test_bridge_diagnostic_cache.py -v
python -m unittest discover -s tests -p test_profile_guest.py -v
python tools/validate_high_refresh.py --rom "Kirby's Dream Course (USA).sfc" --executable local/guarded-build/KirbyDreamCourseRecomp.exe --baseline local/guest-baseline-build/KirbyDreamCourseRecomp.exe --baseline-bounce 0 --rates 120
```

The bridge regression links the framework's real bridge suite with a counter
around `getenv`. Against the original framework it fails on the second bridge
entry (exit 91); with the cache it passes for an absent, empty and enabled
flag. That suite also exercises nested interpreter/AOT transitions and
composed observers/redirects.

The private measurement directory is `local/guest-profile-id3_n0l3`.
An earlier sampler smoke test (`local/guest-profile-7hcq2rft`) established
CPU/WRAM/SRAM parity with and without sampling. Raw stack files are sufficient
to recompute the attribution with `summarize_samples`; no ROM or generated
source is needed for that step, but the matching local executable and its
symbols are required. The public report contains only aggregate timings,
counts and function names.

## Validation results

- Project suite: 104 tests, 22 skipped (opt-in ROM/device/runtime suites).
  The separate real-ROM replays below were actually run.
- Framework suite: 89/89 interpreter checks and 449/449 bridge checks pass,
  along with its tier-2 capture tests. The lookup-counter regression passes
  all three diagnostic settings against the patched real bridge suite.
- Three repetitions for each build and bounce policy: all 12 sampled runs
  covered frames 350–1100, with no truncated stacks or sampler failures.
- Eight separate validation processes (two repetitions × two builds × two
  policies) and all 12 sampled runs match the original bounce-off reference:
  per-frame WRAM CRC and CPU-register trace, CPU clocks/resume-PC frame log,
  and final SRAM. There is no first divergence in these recorded fields.
  These are frame checkpoints, not instruction-by-instruction traces or full
  hardware snapshots.
- `validate_high_refresh.py --baseline-bounce 0 --rates 120` passes on a fresh
  repeat (`local/high-refresh-validation-vduoxpcq`). Default and repeated
  120 Hz runs match CPU logs, CRCs, full WRAM dumps and SRAM against the
  original interpreter executable; default frame images also match. The two
  120 Hz runs have 56/57 camera frames and 45/33 object frames with distinct
  intermediate images, plus 108/99 interpolated object draws.

The first high-refresh attempt (`local/high-refresh-validation-5udfyvst`)
passed state/SRAM/WRAM comparisons but failed the intermediate object-image
assertion: zero frames in the checked interval had multiple distinct images.
The original baseline then passed the same validator against itself, and the
candidate repeat passed without a code change. These wall-scheduled image
counts depend on capture/presentation headroom; they are not deterministic
timing metrics. The initial failure remains recorded rather than being
treated as a clean first-pass presentation qualification.

Independent standards review found no findings. Spec review found no
implementation blocker, but identified the on-CPU and Steam Deck evidence
below as incomplete. This PR addresses the measured local overhead and
leaves issue #63 open for that remaining qualification.

## Limits

The parity reference for this change is the existing guarded interpreter,
not a new independent-emulator capture. Known reference discrepancies remain
as recorded in [compatibility](compatibility.md). No new reference-emulator
correctness, audio fidelity or full-game compatibility is claimed. Steam
Deck, Linux sampling, CPU-opponent previews, all holes and long recordings
remain unmeasured by this experiment. The Windows sampler is optional and
is not part of a release build or package.

API references: Microsoft's [thread context requirements](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getthreadcontext)
and [StackWalk64 contract](https://learn.microsoft.com/windows/win32/api/dbghelp/nf-dbghelp-stackwalk64).

## Remaining overhead: issue #89

Investigation date: 2026-11-17. Source is the issue's audit baseline
`e18a4f753f54ed8bedf015f7bd634d26f6fc4241`, freshly built in the issue worktree.
Production game source, generated code, bus behavior and policy settings were
unchanged during discovery. The framework pin and guarded patch order are those
in `tools/setup.py`; this includes the diagnostic cache and transition patch.
The supplied USA ROM was rehashed and matched the SHA-256 above.

### Build and measurement identities

The control executable SHA-256 is
`4f89b91ef6677503b88e66528fca54602ef96340dda3c065f11b68883cf59c1a`.
The discarded observer-filter executable is
`588c50d0ad5b57dab3e0516928b3bd3f607fe93d41ab70e12dbfb2d3ed1ac6f7`.
Both use GCC 15.2.0 MinGW x64, C Release flags `-O3 -DNDEBUG -g`, C++ Release
flags `-O3 -DNDEBUG`, static SDL 3.4.10 and the pinned launcher UI
`3f1d6f122a58823614abce14f5b86f4d165a629c`. `KDC_RELEASE_DEFAULTS=ON`;
the guarded experimental state options are enabled, APU-boundary-sync is off.
The control was preserved before changing the local framework. The candidate
recompiled only its bridge and relinked the same build. Local build sidecars
record executable, game source, patch, framework diff, CMake cache and Ninja
file hashes. Harness revision metadata is explicitly separate from binary
provenance; a retained executable without a sidecar is marked unknown.

Hardware is the Ryzen 9 3900X, 12 cores/24 logical processors, on Windows
build 28120 (`platform.platform(): Windows-10-10.0.28120-SP0`). No affinity was
imposed. The shot script, zero initial SRAM, developer start, HD/widescreen,
worker count, audio and dummy SDL settings match the method above. Guest APU
execution remains enabled. All campaigns use host frames 350–1100, including
the APU tail in `RtlRunFrame`, and separate fresh processes. No instruction
tracing, sampling, captures or concurrent benchmarks run during timings.

WPR again failed with `0xc5585011`; these are not ETW/on-CPU measurements.
The available Ubuntu WSL kernel is `6.6.87.2-microsoft-standard-WSL2`, has no
`perf` executable, and a direct userspace `perf_event_open` task-clock probe
returned `EINVAL`. Native Linux and Steam Deck on-CPU evidence remains open.
The Windows sampler was built with `gcc -O2 -Wall -Wextra -Werror` and the
libraries in the reproduction command above. It retains the wall-occupancy
limitation described there.

### Attribution after the diagnostic cache

Three separate sampled processes per bounce policy produced these exclusive
subsystem groups. These percentages partition the guest stacks, not CPU time.

| Policy | Guest samples | 65816/bridge | APU/SPC/DSP | Beam/bus/other | DMA/HDMA | Generated |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Bounce off | 4,467 | 77.48% | 16.12% | 5.44% | 0.96% | 0% |
| Bounce on | 4,736 | 79.01% | 14.63% | 5.66% | 0.51% | 0.19% |

No stacks reached the 96-frame truncation limit. All six processes sampled the
requested window. Optimized DWARF attribution resolves the suspended leaf
instruction as-is, and external-leaf callers at their return address minus one.
Inline chains remain visible. Source lines in optimized code are approximate;
the observer loop was also checked against the matching disassembly.

| Leaf or source region | Bounce off | Bounce on |
| --- | ---: | ---: |
| `_interp_run_core`, including its inline helpers and observer scan | 29.57% | 29.54% |
| Observer scan within that core (lines 2252–2256) | 4.45% | 3.95% |
| `bridge_bus_read` | 8.84% | 8.61% |
| `cpu_read8` | 7.75% | 7.69% |
| `cart_getRomPtr` | 6.81% | 6.14% |
| `RomPtr` | 3.83% | 3.61% |
| `cpu_sram_offset` | 2.31% | 2.07% |
| `interp816_doOpcode` + `interp816_runOpcode` leaves | 5.48% | 5.47% |
| CRT `getenv` leaves | 0.31% | 3.25% |

The observer row is a subset of the core row. The five mapped-read rows total
29.53%/28.12% in disjoint leaves, including inlined checks. They do not measure
removable memory-map overhead: the bridge charges bus timing and read epochs,
handles APU-port synchronization, and preserves cartridge/open-bus behavior.
Writes did not rank among these leading leaves. No bus fast path was promoted
from this evidence.

Inclusive counts overlap: `interp816_runOpcode` is 32.62%/30.45%, `cpu_read8`
18.18%/17.53%, and `bridge_bus_read` 15.31%/14.93%. These include callees and
must not be summed with each other or with their leaf counts. Beam, DMA and
APU samples nested under the interpreter belong to their innermost recognized
subsystem. Twenty/eight guest samples were outside the beam driver; the frame
boundary APU synchronization and its inlined diagnostic/policy calls remain
in the denominator. Inlining can leave that boundary work in the “other” group.

The bounce-on `getenv` samples split into 75 at `SNESRECOMP_APU_HANDOFF`
(1.58% of guest samples), 74 at `SNESRECOMP_YIELD_STACK_DIAG` (1.56%), and five
in frame-boundary APU configuration. Bounce-off has 14 frame-boundary samples.
There are no remaining sampled `SNESRECOMP_WLOG_STATE` lookups. Thus the
remaining CRT cost is not solely the handoff setting. The yield diagnostic
is now queried after its frame-5390 gate. Handoff then still changed within
one process in the real bridge suite, so static caching required an explicit
probe path rather than changing that suite's contract.

Synchronization appears in source-attributed SDL/APU lock/unlock leaves;
these are nested work, not an additional subsystem percentage. The samples
do not establish contention or a synchronization bottleneck with audio output
off. Generated entries remain too sparse to infer translated-instruction
coverage. There is no justification here for recovering or promoting guest roots.

### Observer candidate and retention decision

Before implementation, the target was declared as at least 5% lower mean guest
time with consistent paired results. The local candidate adds an 8 KiB bitmap
indexed by the low 16 bits of the guest PC. Negative lookups skip the scan;
possible matches still use the original ordered 256-slot table and full
normalized key. Bank collisions produce extra scans, never skipped callbacks.
Registration, replacement and clearing maintain the bitmap. All existing
observers and CPU synchronization/redirect handling remain in place.

Two discarded warmups per build/policy preceded six AB/BA pairs per policy.
Each number below is an individual unsampled process mean, in ms/update.

| Policy/build | Individual means | Mean | Sample SD |
| --- | --- | ---: | ---: |
| Off/control | 6.926, 6.220, 6.232, 6.859, 8.081, 7.748 | 7.011 | 0.768 |
| Off/filter | 7.326, 5.229, 6.464, 6.620, 5.499, 6.950 | 6.348 | 0.822 |
| On/control | 7.398, 6.051, 5.575, 7.189, 6.292, 8.243 | 6.791 | 0.991 |
| On/filter | 6.866, 5.399, 6.634, 6.587, 7.154, 7.452 | 6.682 | 0.708 |

The ratio of means suggests 9.46% off and 1.61% on, but both policies lose two
of six pairs. Paired changes range from a 5.78% regression to a 31.95% reduction
off, and a 19.00% regression to a 10.78% reduction on. Run-mean coefficients of
variation are 10.6–14.6%. This fails the retention gate: the observer bitmap is
**not retained**, and no production runtime patch or native-promotion change
is part of this work.

An earlier six-run control-only campaign measured 5.113–5.677 ms off and
5.525–6.042 ms on (means 5.408/5.678). Its lower values, despite the identical
executable and settings, further rule out a historical-regression claim.
Separate sampler-only control runs measured 6.051–6.156/6.394–6.694 ms;
their aggregate means are approximately 13.1%/15.6% above that earlier timing
campaign. This is a sampler-perturbation check confounded by between-campaign
variation, not a calibrated overhead correction. Sampled times are never used
to accept the candidate.

`process.json` records Windows `GetProcessTimes` CPU seconds separately from
elapsed process seconds. Those cover startup and all host stages through exit,
not just the guest window. They are not substitutes for on-CPU sampling or
guest-stage CPU time. The paired campaign's whole-process means are:

| Policy/build | CPU seconds | Elapsed seconds |
| --- | ---: | ---: |
| Off/control | 10.635 | 12.818 |
| Off/filter | 9.846 | 11.830 |
| On/control | 10.482 | 12.496 |
| On/filter | 10.234 | 12.447 |

Deadline-wait counts were zero. SDL dummy, HD off and one
worker control the renderer for these guest-stage measurements; no display,
GPU, audio-output or end-to-end speedup is claimed.

### Repeating the follow-up

Build a fresh guarded executable using `tools/setup.py --release-defaults`
with a native Windows CMake and, optionally, `--sdl-source` pointing at an
existing SDL 3.4.10 source tree. Reconfigure C Release flags to
`-O3 -DNDEBUG -g`, rebuild, then preserve the control executable before a
candidate rebuild. Do not label old binaries with the harness checkout's revision.
An optional `<executable-stem>.build.json` alongside each executable records
build provenance and must include a matching `sha256`; mismatches fail.
Without it the report labels build provenance unknown.

```powershell
# Unsampled acceptance campaign: two warmups, six AB/BA pairs per policy.
python tools/profile_guest.py --executable <candidate.exe> --baseline <control.exe> --repeat 6 --modes timing
# Separate occupancy/source attribution; use matching MinGW tools.
python tools/profile_guest.py --executable <control.exe> --repeat 3 --modes sample --sampler local/guest-sampler.exe --nm <mingw-nm.exe> --objdump <mingw-objdump.exe> --addr2line <mingw-addr2line.exe>
# Separate regression campaign, optionally including sampled state checks.
python tools/profile_guest.py --executable <candidate.exe> --baseline <control.exe> --modes sample validate --sampler local/guest-sampler.exe --nm <mingw-nm.exe> --objdump <mingw-objdump.exe> --repeat 1 --validate --full-state
python tools/profile_guest.py --executable <candidate.exe> --baseline <control.exe> --scenario orbit --modes validate --validate --full-state
```

`--bounce 0` or `--bounce 1` restricts a campaign. `--warmup` changes the
discarded count. Full-state validation adds one save command in the existing
idle tail, compares its serialized state byte-for-byte against the same bounce
policy, and compares every full WRAM dump in the timed frame interval across
all policies separately from CPU/CRC/SRAM traces.
Framedump indices are one lower than host timer indices. This validates the
serialized state format, not every unsaved internal runtime field. No snapshots
or frame dumps are produced by timing or attribution-only processes.

Local evidence directories: control timing `local/guest-profile-wuzyhgm_`,
control attribution `local/guest-profile-gdwdc30x`, paired candidate timing
`local/guest-profile-qspwndux`. Local experiment scripts, binaries and raw
captures remain ignored. The public changes improve reproducibility and
attribution; they do not claim a runtime performance improvement.

### Follow-up validation and limits

- Nine profiling-tool tests pass, including incomplete evidence, source/inline
  attribution, CPU accounting after process exit, executable provenance and
  policy-specific snapshot comparisons. The project suite ran 118 tests with
  47 optional checks skipped (including checks requiring the default local
  framework path or opt-in ROM/device settings). The real framework checks
  below were run separately with an explicit framework path.
- Framework interpreter: 89/89; bridge: 449/449; tier-2 capture: disabled,
  lifecycle and normal modes pass. The local observer-contract wrapper passes
  723 total checks before and after the filter: the existing bridge checks
  plus null/duplicate/mirrored registration, distinct-bank collisions,
  replacement, clearing and capacity checks. Existing bridge cases cover
  composed observers, CPU synchronization, redirects, nested AOT/LLE,
  interrupts and mutable handoff/APU accounting. The diagnostic-cache probe
  also passes for absent, empty and enabled `SNESRECOMP_WLOG_STATE`.
  Redirecting the upstream PowerShell runner's output caused that shell to
  stop on its expected BRK diagnostic; equivalent GCC commands were run via
  Python subprocesses with exit codes checked instead.
- Shot and orbit each pass eight separate validation processes: two builds,
  two policies and two repetitions. Per-frame CPU/WRAM CRC traces, CPU-clock
  frame logs, all 751 full WRAM dumps and final SRAM agree across policies.
  Each complete serialized checkpoint matches the control for its own policy.
  Four additional sampled shot processes match the unsampled CPU/WRAM/SRAM
  reference, establishing sampler determinism in these recorded fields.
- The first attempt to compare entire snapshots **across** policies failed
  for the unchanged control in both shot and orbit at byte 305947. In the
  shot checkpoint that is `RtlRollbackResidue.cpu.host_return_valid` (0 vs 2).
  All other differing payload bytes are also within the execution residue;
  the hardware-state bytes before it match. The trailing checksum differs as
  expected. The tool now keeps per-policy snapshot references while retaining
  cross-policy CPU/WRAM/SRAM comparisons; it does not normalize away differences
  within a policy or claim raw cross-policy snapshot equality.
- `validate_high_refresh.py --baseline-bounce 0 --rates 120` passes against
  the preserved control: CPU/CRC/frame logs, SRAM and full WRAM agree;
  default images match. The two 120 Hz runs produced 54/55 camera frames and
  29/25 object frames with distinct intermediate images, with 95/98
  interpolated object draws. These wall-scheduled image counts qualify the
  path exercised, not its performance. A later repeat in
  `local/high-refresh-validation-dhfvmlxt` passed state/SRAM/full-WRAM
  comparisons through `hz-120`, but failed that case's intermediate
  object-image assertion (zero distinct intermediate object-motion frames).
  It did not reach the second 120 Hz case. This is the same class of
  wall-scheduled presentation failure recorded in the earlier investigation;
  the passing run does not establish a consistently passing image gate.

Passing shot and orbit full-state evidence is in `local/guest-profile-cgxyyv82`
and `local/guest-profile-120wzokr`; the initial snapshot-comparison failures are
preserved in `local/guest-profile-tqb_9b13` and `local/guest-profile-hjgvi92y`.
The high-refresh result is `local/high-refresh-validation-unayjfj7`.
There is no candidate-induced first divergence in the compared fields.
This remains host-to-host regression evidence. The existing host-15/reference-16
compatibility mismatch is separate; no new independent emulator equivalence,
audio fidelity, all-hole/CPU-preview coverage, native Linux or Steam Deck
performance is established. Those paths and on-CPU qualification remain open.
The rejected candidate is preserved only under ignored `local/observer-filter`
with its local patch and contract probe. The local framework was restored by
reapplying the guarded bridge patches at the pin; its complete diff SHA-256
matches the pre-experiment control, and its build was restored as well.


## Process-configuration cache measurement

The follow-up candidate caches the process-scope `SNESRECOMP_APU_HANDOFF`
lookup for production bridge builds and caches the game-side `KDC_HD`,
`KDC_HD_SOURCE` and `KDC_HD_STATS` settings. The ordinary tier-2 bridge test
build retains live handoff lookup because that suite deliberately changes the
variable within one process; `SNESRECOMP_APU_HANDOFF_CACHE_PROBE` selects the
production caching behavior for the regression probe. The probe passes only
when `SNESRECOMP_WLOG_STATE` and `SNESRECOMP_APU_HANDOFF` are each read once,
and the HD policy probe passes only when each HD process setting is read once.
Both probes failed before the change and pass after it.

A paired bounce-on shot campaign compared the preserved pre-change executable
with the candidate using one discarded warmup, two timed repetitions and two
sampled repetitions per build. Individual unsampled guest means were
3.977/3.248 ms for the control and 3.559/3.311 ms for the candidate; process
CPU medians were 6.977 s and 6.820 s. The ordering effect is large enough
that these four runs do not establish a whole-frame timing improvement. The
attribution result is direct: guest `external:getenv` leaves fell from
61/1974 samples (3.09%) to 6/1846 samples (0.325%). Caller attribution over
all sampled stacks removed the 59 `_interp_run_core` handoff lookups and the
three `KdcHdScale` lookups seen in the control. The candidate's few remaining
samples were frame-boundary/configuration or startup diagnostic lookups, not
the repeated bridge-entry handoff scan.

All four validation processes and all four sampled processes matched CPU/WRAM
traces, frame logs and final SRAM. Raw evidence remains in ignored
`local/guest-profile-slc9fk_b`. This measurement supports removing the hot
lookup; it does not prove a statistically significant mean-frame improvement
from two repetitions.

## Bounded AOT trial (issue #105)

The first trial added the USA routine `$80:C2D0`, entry mode M0X0, to a local
copy of the symbol map. It clears WRAM with twelve absolute stores and returns
with `RTL`. The pinned analyzer increased from 49 to 50 compiled variants.
The interpreter coverage capture for the 1,100-frame shot saw 905 calls to
that routine. The two most frequently interpreted PCs in that capture were
the `$2140` APU handshake, at 584,412 executions each. The existing
interrupt-driven wait at `$80:8471` and its branch were also near the top.
Those polls require live device or interrupt timing.

The trace build logged 708 executions at each of the routine's 13 instruction
addresses during the 900-frame `hole-shot` scenario. The first was on guest
frame 114, and all were M0X0. The interpreter replay produced zero AOT trace
rows. Both runs passed the four gameplay checks and produced identical final
WRAM, SRAM and screenshots. The baseline and uninstrumented trial images
also matched.

In the shot benchmark, the trial matched the baseline's per-frame CPU and
WRAM traces, clock and resume-PC log, all 751 WRAM dumps and SRAM on the
first bounce-on replay. The complete save-state differed at byte 322503
(zero-based), in `InterpBridgeRbState.write_epoch`. The baseline counted
21,552 more writes, 2,694 more continuous reads and 898 more dynamic progress
events. These account for 898 completed invocations by the checkpoint, with
24 WRAM byte writes and three stack reads per invocation. The serialized
bridge counters feed the interpreter's polling and progress detection.
Fallback matched the baseline checkpoint byte for byte. The snapshot mismatch
disqualified this root for promotion. A shorter replay saved after a
114-frame wait and on the two following host frames. The first snapshot
matched, and the next showed the same counter divergence.

Six paired Windows x64 Release runs (MinGW GCC 15.2) timed guest frames
350–1100 with bounce enabled. The median guest frame cost was 3.277 ms for
the baseline and 3.122 ms for the trial. The ranges were 3.094–3.953 ms and
2.949–3.261 ms respectively. The trial was faster in four pairs and slower in
two. The ranges overlap, so these runs do not establish a speedup. Timing
used two uninstrumented executables and one discarded warmup per build.
The paired timing and repeated validation reports are under
`local/guest-profile-7kd2bebi` and `local/guest-profile-w4ovozwa`.

Both uninstrumented builds passed `menu-to-hole`. At host frame 3100, all four
gameplay checks and final SRAM matched Snes9x 1.63 at frame 3101. Full WRAM
differed in ten bytes for both builds at that checkpoint. An early boot
capture reproduced the first full-WRAM mismatch at host frame 15 versus
reference frame 16. Untested paths include intermediate open-bus values,
interrupt arrivals between instructions, state reload, other course routes,
Linux, Android and Steam Deck. See
[reference identity and compatibility](compatibility.md).

### Reproduce the trial

Copy `recomp/symbols.toml` to `local/aot-trial.toml` and append this root.

```toml
[[func]]
name = "TrialClearWram"
bank = 0x80
addr = "c2d0"
entry_m = 0
entry_x = 0
emit = true
```

Use fresh build names and the same compiler and Release options for the
baseline and trial. On Windows, use a native CMake as in the ordinary setup.

```powershell
. ./tools/find_native_cmake.ps1
$cmake = Find-NativeCMake
python tools/setup.py --cmake $cmake --release-defaults --name aot-base
python tools/setup.py --cmake $cmake --release-defaults --name aot-trial --symbols local/aot-trial.toml
python tools/setup.py --cmake $cmake --release-defaults --name aot-trace --symbols local/aot-trial.toml --trace-aot
```

Run the instrumented build once per bounce policy. The local `stderr.log`
records `[aot]` rows with guest frame, live program-bank address and M/X
variant after deadline and interpreter guards. These rows mark individual
instructions in the guarded profile. Function entry and bounce logs measure
dispatch activity and can count calls that tier down before executing any
translated instruction.

```powershell
python tools/run_game_scenario.py scenarios/hole-shot.json --exe local/aot-trace-build/KirbyDreamCourseRecomp.exe
python tools/run_game_scenario.py scenarios/hole-shot.json --exe local/aot-trace-build/KirbyDreamCourseRecomp.exe --fallback
python tools/profile_guest.py --baseline local/aot-base-build/KirbyDreamCourseRecomp.exe --executable local/aot-trial-build/KirbyDreamCourseRecomp.exe --scenario shot --modes validate --validate --full-state
python tools/profile_guest.py --baseline local/aot-base-build/KirbyDreamCourseRecomp.exe --executable local/aot-trial-build/KirbyDreamCourseRecomp.exe --scenario shot --bounce 1 --repeat 6 --warmup 1 --modes timing
```

Compare full snapshots within the same bounce policy and the CPU, WRAM and
SRAM evidence across policies. The profiler requires complete frame traces,
128 KiB WRAM dumps, a full-sized SRAM and a checkpoint with a valid length
and CRC when `--full-state` is set. Benchmark timing requires uninstrumented
builds. Keep the traces, generated sources, executables and snapshots under
`local/`.

## Guarded-build replay for issue #63

On 2026-11-30, the current guarded Release build at `92dbc09` replayed the
verified USA ROM with the framework pin above, MinGW GCC 15.2.0 (`-O3 -DNDEBUG`)
and SDL 3.4.10 on Windows 11 x64 and Ryzen 9 3900X. The same executable ran both
bounce policies. The workload used `normal:1:1`, the fixed `shot` input,
SDL dummy video and audio, HD off, one renderer worker, zero starting SRAM and
unpaced execution. The measured interval is host frames 350–1100 inclusive.

### Unsampled guest timing

After one discarded warmup per policy, six repetitions alternated which
policy ran first. Each value is the mean of 751 guest frames in one fresh
process, in milliseconds per frame.

| Policy | Run means | Median run mean |
| --- | --- | ---: |
| Bounce off | 3.012, 3.091, 3.063, 3.461, 3.524, 3.269 | 3.180 |
| Bounce on | 2.999, 3.100, 3.708, 3.522, 3.370, 3.364 | 3.367 |

Within each repetition, the median of bounce-on minus bounce-off was
**+0.035 ms/frame**, with deltas from −0.154 to +0.645 ms/frame. Bounce-on
was faster in two of six pairs. The current policy has no repeatable speedup
on this route. The run means were below the issue's historical 5.6–5.9 ms/frame.
A matched build comparison would be needed to attribute that difference.
`profile_guest.py` now reports within-build bounce deltas in the console and
in `timing_summary.bounce_comparisons` in `results.json`.

### Guest stack samples

WPR could not enable system performance profiling (`0xc5585011`). The
Windows sampler collected main-thread wall-occupancy stacks in six separate
processes per policy. In this build, `RtlRunFrame` tail-calls the internal
`RunFrame` implementation. Both symbols now identify guest stacks, including
APU synchronization that runs after the beam driver returns.

| Policy | Guest samples | 65816/bridge | APU/SPC/DSP | Beam/bus/other | DMA/HDMA | Generated |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Bounce off | 5,518 | 69.21% | 23.96% | 5.78% | 1.05% | 0.00% |
| Bounce on | 5,496 | 69.23% | 23.53% | 5.77% | 1.24% | 0.24% |

The percentages use mutually exclusive groups. The largest leaf was
`_interp_run_core` (28.43% off, 29.40% on). The `bridge_bus_read`, `cpu_read8`
and `cart_getRomPtr` leaves together contributed about 18% under either
policy. The 65816/bridge bucket includes mapped bus and timing work that
generated code also needs. All sampled processes reached frame 1100. Eleven
began sampling at frame 350 and one at 351. No stacks reached the depth limit.

### Executed 65816 instructions

Separate diagnostic runs used the same defaults and symbol map with
`--trace-aot`. The interpreter counts subtract a complete coverage checkpoint
after 349 frames from one after 1,100 frames. Both checkpoints recorded zero
dropped instruction samples. Generated instruction and bounce records use
zero-based guest frame labels, so the window is 349–1099 in those logs. The
349-frame runs matched the corresponding prefixes of the 1,100-frame runs.

| Policy | Interpreted instructions | Translated instructions | Bounce attempts |
| --- | ---: | ---: | ---: |
| Bounce off | 5,827,008 | 0 | 0 |
| Bounce on | 5,772,205 | 54,803 | 25,402 |

Both policies executed 5,827,008 counted instructions. Bouncing moved 0.94%
of them into generated code. The translated instructions at `$80:8D89`,
`$80:8D8B` and `$80:8D8D` account for 66.4% of the generated count. The two
hottest interpreted PCs, `$80:8471` and `$80:8474`, are the existing
interrupt-driven wait and its branch. They contribute 478,557 interpreted
instructions under either policy and depend on live interrupt timing.
The three unresolved dispatch PCs (`$80:C025`, `$80:F0E2`, `$83:B4BC`) and
their LoROM mirrors recorded zero executions in this window. This workload
offers no measured case for promoting those dispatchers. The earlier
`$80:C2D0` promotion trial remains blocked by its bridge-state divergence.
[Bounded AOT trial](#bounded-aot-trial-issue-105)

### Replay validation

Four full-state replays matched the interpreter reference on per-frame CPU
registers, WRAM CRCs, clock and resume-PC logs, all 751 full WRAM dumps and
final SRAM. Repeated serialized snapshots matched byte for byte within each
bounce policy. All twelve sampled replays and both complete instruction-count
replays also matched the unsampled CPU/WRAM traces, clock logs and SRAM.

The 120 Hz validator passed against the same executable with bouncing off.
All cases matched CPU/WRAM traces, clock logs, full WRAM dumps and SRAM.
The default-rate frames matched pixel for pixel. The two 120 Hz runs had
59/37 camera frames and 45/42 object frames with distinct intermediate images.
These were host-to-host checks. The pinned Snes9x comparison and Steam Deck
timing were outside this replay.

Local results are in `local/guest-profile-ctcn23ss` (timing),
`local/guest-profile-6kvvqnd9` (sampling), `local/guest-profile-fkjdp4vx`
(full-state validation), `local/gh63-coverage-r93haq9k` (instruction counts)
and `local/high-refresh-validation-cf1j4lh2` (120 Hz).

### Reproduce this replay

Build the ordinary guarded Release executable and the trace build from the
same source revision. Run the timing, stack sampling and state validation
campaigns in separate processes. Use the `nm` and `objdump` next to the MinGW
compiler for the Windows sampler.

```powershell
. ./tools/find_native_cmake.ps1
$cmake = Find-NativeCMake
$mingw = Split-Path (Get-Command gcc).Source
python tools/setup.py --cmake $cmake --release-defaults
python tools/setup.py --cmake $cmake --release-defaults --name gh63-trace --trace-aot
gcc -O2 -Wall -Wextra -Werror tools/windows_guest_sampler.c -o local/guest-sampler.exe -ldbghelp -lwinmm
$guestHost = 'local/guarded-build/KirbyDreamCourseRecomp.exe'
python tools/profile_guest.py --executable $guestHost --scenario shot --repeat 6 --warmup 1 --modes timing
python tools/profile_guest.py --executable $guestHost --scenario shot --repeat 6 --modes sample validate --sampler local/guest-sampler.exe --nm "$mingw/nm.exe" --objdump "$mingw/objdump.exe" --validate
python tools/profile_guest.py --executable $guestHost --scenario shot --modes validate --validate --full-state
python tools/validate_high_refresh.py --rom "Kirby's Dream Course (USA).sfc" --executable $guestHost --baseline $guestHost --baseline-bounce 0 --rates 120
```

For instruction counts, replay the `shot.script` and `config.ini` from a timing
case with the trace build, using a fresh case directory for each combination
of `SNESRECOMP_LLE_BOUNCE=0` or `1` and `SNESRECOMP_RUN_FRAMES=349` or `1100`.
Use the same dummy backends and runtime settings recorded in `results.json`.
Launch with `--no-launcher --rom <verified-rom> --dev-hole normal:1:1` and
`--script <case-shot.script>`. Set `SNESRECOMP_TIER2_CAPTURE=1` and give
`SNESRECOMP_TIER2_MANIFEST`, `SNESRECOMP_TIER2_JOURNAL` and `KDC_BOUNCE_LOG`
fresh paths under the case directory. Sum `interpreted_instructions` from
the `snes_cpu` cost rows for each endpoint and subtract the shorter run's
total. Count `[aot]` output and bounce-log rows in guest frames 349–1099.

## Interrupt wait attribution (issue #197)

The Windows guest sampler now reads `g_interp_wlog_pc24` together with
`g_profile_frame` and records the logical guest program counter on every
sample. `tools/profile_guest.py` treats low-ROM mirrors as the same location,
reports `$80:8471` and `$80:8474` separately, and scales the sampled wall-clock
occupancy by the median guest-frame time from unsampled timing runs. It also
splits the wait-attributed samples by exclusive host subsystem. The sampler
retries module enumeration briefly because a newly spawned process can accept
`OpenProcess` before its module list is visible.

This measurement compared the current executable with a temporary control
executable whose only difference was that the existing idle-poll declarations
in `game_rtl.c` were compiled out. The control was diagnostic only and was not
retained in source. Both executables were measured on the `shot` scenario,
frames 350–1100, with one warmup and two timing, sampling and validation runs
for each bounce policy. The candidate was SHA-256
`32b95f76513352278a89741b00699e66679011702201da1ddebd06a05613fa66`; the control
was `135925b52c814b2fe18734f22bb43782c92078560211298747249f98ff68c92b`. The
sampler was SHA-256 `2c9f0b3490123bcfc64289135b056a78d6dfdc94de3c69273ed3fad7130ca756`.

| build | bounce | wait samples | inclusive estimate | 65816/bridge estimate |
| --- | ---: | ---: | ---: | ---: |
| control, no idle polls | off | 1349/3148 (42.85%) | 2.520 ms/frame | 2.087 ms/frame |
| control, no idle polls | on | 1371/3079 (44.53%) | 2.634 ms/frame | 2.202 ms/frame |
| current idle replay | off | 298/2060 (14.47%) | 0.542 ms/frame | 0.225 ms/frame |
| current idle replay | on | 290/1959 (14.80%) | 0.530 ms/frame | 0.241 ms/frame |

The unsampled guest medians dropped from 5.8815 ms to 3.7455 ms with bouncing
off (−2.136 ms, −36.3%) and from 5.9150 ms to 3.5805 ms with bouncing on
(−2.3345 ms, −39.5%). The control and current run ranges did not overlap in
either policy. All eight dedicated validation runs and all eight sampled runs
matched the reference CPU/WRAM trace and SRAM; the sampled runs also matched
their clock logs.

The important conclusion is that issue #197's premise is partly stale:
`$80:8471` is already declared as an idle poll in the current tree, so the
measured current-build cost is residual wait-attributed work with replay
active, not the original unskipped interpretation cost. The control shows that
the existing replay already removes about 2.1–2.3 ms of median guest time per
frame in this workload. The remaining 0.53–0.54 ms/frame inclusive attribution
is not a removable-cost upper bound: while replay is active the logical program
counter intentionally remains in the wait loop, so necessary audio processing
unit catch-up, DRAM refresh accounting, open-bus accounting and beam/bus work
are also attributed to those program counters. The narrower residual
`65816/bridge` slice is 0.225–0.241 ms/frame and is the number to use when
judging any future replay-batch host optimization. This issue measurement did
not change guest timing behavior.

Raw results are in `local/guest-profile-7b6d_f8j/results.json`; per-run stacks
and logs are in the case directories below it.

## Recovered C on the bridge (issue #223)

With the USA game recovered as C, hot routines should no longer be interpreted.
In the `shot` benchmark they still were, for one reason that had nothing to do
with the routines themselves.

### What the profile showed

The beam reaches an HDMA slot on every visible line, and the frame driver's
deadline is never later than the next slot. A recovered body therefore unwound
at almost every slot, and the interpreter finished the routine until it reached
the next recovered entry. That happened about 127 times a frame. Of the roughly
4,800 instructions interpreted per frame (frames 350–1100):

| Code | Share |
| --- | ---: |
| `$80:8D89` sprite layout expander | 50.4% |
| `$80:8463` frame wait | 13.3% |
| `$80:E150` task dispatcher | 12.5% |
| `$80:8C08` sprite queue consumer | 5.9% |
| `$80:9F18` decoder | 4.4% |

The math, ball physics, projection and aim preview units, which the issue
suggests to migrate first, are negligible here. Projection is under 1% of the
instruction boundaries in recovered C.

### What changed

- **Bodies continue past a slot.** `GuestDeadlineDue` asks the frame driver to
  service the slot and move the deadline, and unwinds only at the end of the
  field, for an interrupt, or after a DMA that passed a slot. The driver side is
  `patches/snesrecomp-hdma-slot-continue.patch`. Every recovered unit benefits.
- **The sprite expander has a Stage 4 form**, `src/decomp_sprite_queue_native.h`.
  The pattern is described in [decompilation.md](decompilation.md#stage-4-spans).

### Results

Intel Xeon at 2.30 GHz (4 virtual cores), Linux 6.18, GCC 13.3, ordinary release
flags with `-g`. Baseline is `64a02a8`. Medians of four paired runs, frames
350–1100, milliseconds of guest time per frame:

| Scenario | Policy | Baseline | Changed | Paired difference |
| --- | --- | ---: | ---: | ---: |
| shot | recovered C | 1.488 | 1.014 | −31.9% |
| still | recovered C | 1.401 | 0.968 | −30.8% |
| orbit | recovered C | 1.602 | 1.049 | −34.5%, ranges overlap |
| shot | fallback | 1.968 | 1.972 | +0.2%, ranges overlap |
| still | fallback | 1.848 | 1.962 | +6.1%, ranges overlap |

Host instructions per guest frame in `shot`, frames 380–500, from Callgrind:

| Build | Total | Audio processor | Everything else | Interpreted 65816 instructions |
| --- | ---: | ---: | ---: | ---: |
| Baseline | 17.20 M | 4.06 M | 13.13 M | 4,394 |
| Bodies continue past slots | 12.15 M | | | 1,342 |
| And the Stage 4 expander | 11.23 M | 4.02 M | 7.21 M | 1,342 |

With the fallback policy the count goes from 24,334,518 to 24,338,184
(+0.02%), so its timing differences above are noise.

Most of the gain comes from continuing past slots; the expander adds 7.6%. Four
in five of its spans run natively. The rest contain a slot and run instruction
by instruction.

### Validation

- `shot`, `still` and `orbit`: per-frame CPU registers and WRAM CRC, clock and
  resume-PC logs and final SRAM equal the baseline, with recovered C and with
  the interpreter. For `shot`, all 751 full WRAM dumps are equal too.
- `aim-controls`, `gordo-reload`, `handicap`, `hole-shot`, `leave-hole`,
  `menu-to-hole` and `solo-finale`: the same per-frame traces equal the baseline
  over all 20,903 frames, under both policies.
- `tests/test_beam_slot.py`, without a ROM: random programs with DMA, raster IRQs,
  late NMIs and HDMA produce the same hardware timeline, clock for clock, whether
  they unwind at each slot, continue past it, or also use Stage 4 spans.
- `validate_high_refresh.py --rates 120` against the baseline: state is equal.
- `--full-state` against an older build reports `checkpoint.sav` at byte 305947.
  162 bytes differ: the host return-frame marker, the block-count estimate, the
  interpreter's poll-detection counters and the CRC. They record how the frame
  was executed, so they change whenever less of it is interpreted. The game,
  PPU, DMA and audio sections are equal.

Not measured: Windows, Android arm64, Steam Deck, and the cost of rollback
resimulation. Resimulation runs the same guest frame, but nobody has timed it.

### Reproduce

Build each revision with `CFLAGS=-g python tools/setup.py --release-defaults
--name <name>`, then:

```bash
python tools/profile_guest.py --baseline <old> --executable <new> --scenario shot --repeat 4 --modes timing
python tools/profile_guest.py --baseline <old> --executable <new> --scenario shot --modes validate --validate
python tools/count_guest_instructions.py --jobs 4 <old> <new>
```

`count_guest_instructions.py` needs Valgrind. Its counts repeat to within a few
instructions, which makes it the better judge of a small change. It also shows
whether a new path runs at all; equal state does not.

## Quiet windows and direct memory (issue #223)

The change above removed most of the interpreting. This one removes most of what
recovered C still did before each instruction.

### What the profile showed

Of 7.29 million host instructions outside the audio processor in a `shot` frame
(frames 380–500), `GuestDeadlineDue` took 2.3 million in about 4,000 calls, nearly
all of which found nothing to do. The interpreter still ran 1,342 instructions: about
700 in the wait for a frame and 640 in the task scheduler, which it had to finish after
each task. The units that the issue names were negligible again, so the change is in
the layer that they all share.

### What changed

- **Quiet windows** skip the boundary between two instructions while nothing is due.
- **Direct memory** keeps work RAM and ROM accesses out of the runtime's bus.
- **The waits and the scheduler's pass** stay in C after an interrupt or a task.

[decompilation.md](decompilation.md#quiet-windows-and-direct-memory) describes them.
`KDC_STAGE4_NATIVE=0` turns them off, along with the spans of the sprite expander.

### Results

Intel Xeon at 2.10 GHz (4 virtual cores), Linux 6.18, GCC 13.3, ordinary release flags
with `-g`. Baseline is `34d3b5c`. Milliseconds of guest time per frame, frames 350–1100,
pinned to one core, median and range of the paired runs:

| Scenario | Policy | Runs | Baseline | Changed | Difference |
| --- | --- | ---: | ---: | ---: | ---: |
| shot | recovered C | 15 | 1.250 (1.017–1.332) | 0.854 (0.733–0.911) | −31.7% |
| still | recovered C | 6 | 1.262 (0.988–1.286) | 0.807 (0.800–0.816) | −36.1% |
| orbit | recovered C | 6 | 1.315 (1.175–1.352) | 0.874 (0.868–0.894) | −33.6% |
| shot | fallback | 5 | 2.341 (2.283–2.579) | 2.340 (1.848–2.372) | 0.0%, ranges overlap |

The machine is shared. Two more pinned campaigns of 15 `shot` runs, on builds that
differ only in details, gave −34.1% and −33.4% without overlap. Six runs without pinning
gave −39.7%, but their ranges overlapped (1.308–1.980 and 0.877–1.330).

Host instructions per guest frame in `shot`, frames 380–500, from Callgrind:

| Build | Total | Audio processor | Everything else | Interpreted 65816 instructions |
| --- | ---: | ---: | ---: | ---: |
| Baseline | 11.31 M | 4.02 M | 7.29 M | 1,342 |
| Changed | 6.64 M | 3.99 M | 2.64 M | 37 |

The audio processor is now 60% of a guest frame, so recovered C has little left to
give. About 0.39 million of the rest is the host's copy of work RAM for the sprites.

### Validation

- `tests/test_stage4_oracles.py` runs every recovered unit from random states with
  interrupts at random clocks: the original bytes, C with Stage 4 off and C with it on.
  Registers, flags, WRAM and clocks are equal at each interrupt and at the end, and so
  is the value on the bus at each register access and yield. The test uses a quarter of
  the cases; all 96,669 passed once. It fails if the shortcuts are not taken. Boundaries
  settled fall from 59.5 to 6.0 million and bus calls from 67.6 to 5.3 million.
- `tests/test_beam_slot.py` checks with the real frame driver that none of 4.9 million
  skipped boundaries had a refresh, slot, interrupt or deadline to meet.
- `tools/validate_stage4.py` compares Stage 4 on, off and fallback. `hole-shot`,
  `menu-to-hole`, `solo-finale`, `gordo-reload` and `handicap`: registers, clocks and
  WRAM checksum of all 15,501 frames, captured WRAM, final SRAM and screenshot are equal.
  Seven more scenarios with 17,802 frames are equal too.
- `shot` with `--full-state`: all 751 WRAM dumps equal the baseline. `checkpoint.sav`
  first differs at byte 305983, the clock of a coprocessor that this cartridge does not
  have. The other differences are the interpreter's own counters and the CRC.
- `validate_high_refresh.py --rates 120` against the baseline: state is equal.

The spans of the sprite expander do not note the address of their last access, which the
cartridge keeps for an SA-1. The oracle of the lifted scenes has no beam, so it runs them
without quiet windows; only the scenarios cover them with windows.

Not measured: Windows, Android arm64, Steam Deck, and the cost of rollback resimulation.

### Reproduce

```bash
python tools/profile_guest.py --baseline <old> --executable <new> --scenario shot --repeat 15 --warmup 1 --modes timing --bounce 1
python tools/count_guest_instructions.py --jobs 4 <old> <new>
python tools/validate_stage4.py --exe <new>
python -m unittest tests.test_stage4_oracles tests.test_beam_slot
```

On Linux, `taskset -c 2` before the first command pins it to one core.
