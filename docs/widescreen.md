# Widescreen course view

Widescreen is an optional presentation enhancement. Enable `[Graphics] Widescreen = 1` or the launcher's Mods > Widescreen setting. It defaults to off. The Widescreen ratio option fits the window (the drawable) by default, or selects a fixed 16:9, 21:9 or 32:9 view; fixed views are letterboxed as needed. The pinned host sizes an even-width raster using the selected view and configured SNES pixel shape (Settings > Display > Pixel shape). With the default pixel shape, 16:9 uses 342 columns, 21:9 uses 448, and 32:9 uses 682. The existing runtime capacity is 800 columns; ratios beyond that capacity are letterboxed rather than stretched. Portrait/narrow windows retain the original field in automatic mode.

`src/main.c` supplies adaptive geometry. `src/course_view.c` supplies presentation-only terrain through a direct tile-provider callback. `src/course_sprites.c` recovers presentation draw requests before viewport rejection and supplies horizontal-margin sprites through the PPU's extra-object compositor. Guest sprite emission/culling, collision and camera simulation retain their original behavior. The PPU owns priority, windows, palettes and color math. Course BG3 scenery fills the sides from its clean source map; the tile-based HUD and its object elements default to centered. Mods > Widescreen > HUD placement offers an opt-in Edges layout; see the implementation and evidence below. Bounded menu foregrounds remain centered while BG2/backdrop can fill the sides. See [sprite implementation and validation](widescreen-sprites.md) for the additional hook configuration, runtime patch and remaining coverage limits.

## Game Over wallpaper (2026-11-16)

The USA Game Over screen uses Mode 1, maps `$52/$58/$3C` and character
bases `$0400`. BG1 contains both the star wallpaper and the Game Over
lettering. The generic menu policy clamped that entire plane to the native
field. `course_view.c` now widens BG1 for this layout and supplies only clean
wallpaper to its margins. The pattern repeats every 16 tile columns; live
VRAM columns 0..7 and 24..31 contain both halves without the central text.
The original field retains the real display map. Palette animation, tile
attributes and raster scroll remain under the PPU's control. Mosaic keeps
its native tile source. This is a game-specific presentation rule; no guest
resources, generated code or generic hardware behavior change.

The ROM-free real-PPU regression fails against the old policy and passes
with the extension. It compares every margin pixel to an unobstructed
wallpaper plane, with distinct synthetic lettering in the center. It covers
margin widths 0/1/43/96/213/272, all eight fine-scroll phases, all 224 lines,
main/sub-screen drawing, unchanged center pixels, mosaic fallback, other
layers, disabling widescreen and leaving the scene. Run it with
`SNESRECOMP_ROOT` pointing to the existing patched framework:
`python -m unittest discover -s tests -p test_course_view.py -v`.

Verified the supported ROM SHA-256 before investigation. A deterministic
14,000-frame input replay reaches Game Over using initial SRAM SHA-256
`76d8e2632bc089894097fe06ce75426dc2a01c6221bfcbd063a47952437e8a59`
and recording SHA-256
`3bc6942fc266236b100ff65a28bdb749854d0af77a19f13326e7d31c654f72e4`.
Compared the pre-change 342-column host with corrected 342/800-column
interpreter-fallback runs and a repeated 342-column native-dispatch run.
All ten sampled original-center images and WRAM/VRAM/CGRAM dumps at frames
13990..13999 match. Complete repeated 342-column images and their shared
region at 800 columns also match. Every margin pixel matches the appropriate
clean wallpaper column; visual inspection confirms full-width stars and one
centered label. No first divergence occurs in these sampled comparisons.

A fresh pinned Snes9x 1.63 replay with identical input and SRAM reaches the
same screen. Host 13990/reference 13991 differ by at most one channel level;
full WRAM differs at 80 bytes, first address `$06D8`. This does not resolve
the documented first baseline mismatch at host 15/reference 16. Snes9x
supplies no widescreen oracle.

Windows Release compilation passed with native CMake/MinGW/Ninja, the
existing patched framework pin and nine guarded state options:
`cmake --build local/game-over-native -j 8`. With `SNESRECOMP_ROOT` pointing
to that framework, `python -m unittest discover -s tests -v` runs 113 tests
with 23 optional checks skipped. Both review axes found no actionable issues.
Captures, recordings and builds remain ignored under `local/`. Entrance/exit
animation, other loss routes, save/load, live resizing, HD and Linux were not
newly qualified by the final-screen replay.

## Two-player course picker (2026-11-15)

The USA 2P picker uses Mode 1, maps `$20/$28/$50` and character bases
`$0400`. BG1 contains the card frames and decorations; BG2 contains the
course artwork and lettering. The generic menu policy centered only BG1,
so BG2 wrapped those labels and characters into the margins. BG3 remained
centered, leaving its peach-to-cream gradient confined to the native field.
BG3 also contains the score panel, so widening its whole map would repeat
that panel. `course_view.c` now centers both foreground planes and extends
BG3 from its clean first column. Decorative BG1 motifs remain centered.
This is a game-specific presentation policy; no guest resources, generated
code or generic hardware behavior change. Mosaic retains the native source.

Verified the supported ROM SHA-256 before investigating. Deterministic
zero-SRAM input enters 2P, opens the picker, moves right twice and confirms
the course. The ROM-free real-PPU regression fails on the old source at
the first repeated-artwork margin pixel, then passes with the correction.
It covers margins 0/1/43/96/213/272, every horizontal fine-scroll phase,
all 224 lines, unchanged center pixels, absence of foreground repeats,
clean gradient pixels, scene exit and disabling widescreen.

Windows Release compilation passed with native CMake/MinGW/Ninja, the
existing patched framework pin and nine guarded state options:
`cmake --build local/select-build -j 8`. With `SNESRECOMP_ROOT` pointing to
that framework, `python -m unittest discover -s tests -v` passes 112 tests
with 23 optional checks skipped. The focused fixture runs with
`python -m unittest discover -s tests -p test_course_view.py -v`.

Old 342-column, corrected 256/342-column, repeated 342-column and
800-column interpreter-fallback replays preserve all 254 original-center
images and WRAM dumps at frames 1048..1301. WRAM, VRAM, CGRAM and OAM also
match at each of the three milestones (1050, 1170 and 1305). Repeated complete 342-column images
and the common region of the 800-column images match at all 254 frames.
No first divergence occurs in these comparisons. Visual inspection confirms
the full-width gradient and absence of repeated course artwork.

A fresh pinned Snes9x 1.63 replay with the same inputs and zero SRAM reaches
the same picker, selected course and order screen. Reference frames
1051/1171/1306 versus host 1050/1170/1305 differ by at most 2/2/3 channel
levels in the center images. Full WRAM differs at 93/74/22 bytes, first
addresses `$0015/$0014/$0029` respectively; these observations do not resolve
the earlier baseline mismatch at host 15/reference 16. Snes9x supplies no
widescreen oracle. Captures and recordings stay in ignored `local/`.
Extra-mode variants, save/load, live resizing, HD presentation and Linux
were not newly qualified by this replay.

## Source evidence

The local USA ROM was verified against SHA-256 `0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b` before investigation. The supported identity is maintained in `rom_identity.txt`.

The inspected runtime is the existing pin `147b55e252dcb3e7680a99c7c2f50e7183891844`, under the repository's existing PolyForm Noncommercial terms. `patches/snesrecomp-widescreen-tile-provider.patch` adds a generic raster-time source callback for 8x8 background margins. It contains no game addresses or content. Setup applies it automatically; CMake rejects a runtime lacking the API. The patch was checked against the clean pin. No dependency version or generated code changes are required.

Simply extending VRAM repeats stale terrain: gameplay uses circular 64x32 maps at word addresses `$5000` and `$5800`. The ROM's row streamer at `$80:BC3E` and column streamer at `$80:BE17` resolve their source from WRAM:

| WRAM address | Meaning |
| --- | --- |
| `$7E:0086`, `$7E:0088` | Signed horizontal/vertical map scroll used by the streamers |
| `$7E:8BB0 + 2*y` | Packed row offset, in words |
| `$7E:93B0 + 2*y` | Inclusive left tile column |
| `$7E:9BB0 + 2*y` | Inclusive right tile column; equal bounds denote an empty row |
| `$7F:3000`, `$7F:9800` | Parallel packed BG1/BG2 tile entries |

For an in-bounds tile, the word index is `row_offset + x - left`. Each source allocation is bounded to `$6800` bytes; invalid rows, columns and offsets yield the blank entry. The course path is selected only for Mode 1, BG maps `$51/$59`, and the course's shared character base. The `$50/$58` course preview is a bounded screen, not a streaming course.

At host frame 8199 of the recorded course-three route below, all 1,914 native entries (33 columns by 29 rows, two layers) matched this source lookup exactly. Local ROM disassembly, WRAM, VRAM, images and recordings remain ignored inputs, not repository content.

Margin tiles are resolved directly from source data at raster time using that line's horizontal scroll and scrolled Y. PPU scroll registers retain only ten bits. The signed WRAM camera selects the nearest 1,024-pixel world period, while all ten scroll bits come from the live raster. This recovers negative camera positions without using the pending camera's fine scroll. WRAM camera staging can already contain the next frame's scroll: using it directly caused the first center-pixel divergence at moving-camera frame 3923 in an earlier implementation. The direct provider avoids that mismatch and the shadow store's smaller coordinate capacity. Tiles overlapping either native edge always retain real VRAM, including the 33rd tile exposed by fine scrolling. No captured history supplies margins. Session reset clears the provider; each draw registers it again. Mosaic effects retain their native tile source, so their margins may temporarily repeat. The full margin is reapplied before drawing because the pinned desktop host narrows it to eight bits.

The game still emits ordinary signed 9-bit sprite coordinates. Zero right-margin hints preserve their original signed interpretation even above 256 added columns per side. Zero left-margin hints with motion grace disabled keep wholly hidden objects out of the sprite budget, while retaining sprites crossing the native edge. The renderer fixture checks both cases at maximum width; earlier unrestricted decoding displaced a left-edge sprite in the moving-camera test beginning at frame 3900.

## Validation (2026-11-01)

Release compilation succeeded with native CMake, MinGW GCC and Ninja, using the guarded framework configuration, existing generated source, and SDL 3.4.10. The isolated build was configured with the nine `KDC_EXPERIMENTAL_*_STATE` options used by `tools/prepare_guarded.ps1`, including autojoy and SPC D4, and without SPC C4. Verified build command: `cmake --build local/wide-native -j 8`. Standard fresh setup remains `./tools/setup.ps1 -CMake <native-cmake.exe>`.

`python -m unittest discover -s tests -p 'test_*.py' -q` passes 16 tests with the patched runtime. The integration fixtures default to `local/guarded-framework`, or use `SNESRECOMP_ROOT`; they skip if that checkout/API is unavailable. The packed-map fixture only needs GCC. Synthetic tests cover both layers, inclusive bounds, invalid offsets, the final valid WRAM word, fine-scroll overlap without history, clipped margin tiles, live per-line scroll, high map coordinates, negative rows, mosaic fallback and disabling/resetting the provider. A real 16x16 PPU drawer fixture checks non-course BG2 pixel phase at all seven nonzero fine-scroll offsets; the 8x8 provider does not activate the separate world-history path.

For a custom experiment name, set `SNESRECOMP_ROOT` to that experiment's patched framework checkout before running the tests, for example `$env:SNESRECOMP_ROOT = (Resolve-Path local/wide-framework).Path`.

The local 8,200-frame course-three recording has SHA-256 `50b521dbdf8ce53e62d9db37a5a73a079f683163838ba977cb51ce55560e5a1b`. Initial SRAM must have SHA-256 `278e7bb6bc4c789319fe7b4d8202102c88971e28258be23610fb0c500b44c354`; blank SRAM follows a different menu route. With the three APU options from `tools/play.ps1` and native bounce enabled, baseline, 342-column and 800-column runs reached the same checkpoint. All 100 retained WRAM frames 8100-8199 and all corresponding original-center images matched byte for byte. No divergence was found in those comparisons. The earlier baseline's final ten WRAM/BMP frames also matched the disabled enhancement. A fallback replay matched the final ten native WRAM and complete 342-column images. These are sampled comparisons, not proof of every earlier frame.

A fresh Snes9x 1.63 capture used the pin and DLL hash in `docs/compatibility.md`, the same recording and SRAM, and reference frame 8200 against host 8199. No center pixel differed by more than eight channel levels; maximum channel difference was two, mean absolute difference approximately 0.315. Full WRAM differed at 108 bytes, first address `$0022` at this checkpoint. This enhancement does not fix the previously documented first overall mismatch at host 15/reference 16. Snes9x supplies no widescreen oracle; margin evidence comes from the streamer's source lookup and visual checks for repetition/seams.

The final raster-time implementation also passed the moving-camera comparison at frames 3900-3999: 100 WRAM frames and original-center images matched baseline, covering horizontal fine-scroll phases 0, 2, 3, 4, 5, 6 and 7. The final 800-column native and 342-column fallback runs pass this comparison after the sprite policy correction. The old frame-3923 divergence is absent. Headless drawable-size checks at 640x360, 840x360 and 1280x360, with no fixed-width override, produced 342-, 448- and 682-column fields respectively.

To repeat a fixed-width host capture, use the usual timing switches, `SNESRECOMP_FRAMEDUMP_PIXELS=1`, an explicit dump range, and:

```powershell
./tools/headless.ps1 -Rom "Kirby's Dream Course (USA).sfc" `
  -Executable local/guarded-build/KirbyDreamCourseRecomp.exe `
  -Output local/wide-check -InputRecording <local-recording.json> `
  -InitialSram <matching-initial.srm> -Frames 8200 -ExpectedUniqueFrames 100 `
  -Unpaced -Widescreen -WideExtra 43
```

Use dump range 8100-8199, `-WideExtra 272` for the capacity test, and omit `-Widescreen` for baseline. The tool records the fixed margin in its manifest and restores the caller's prior `SNESRECOMP_WS_EXTRA`. For interactive adaptive sizing, leave that diagnostic variable unset.

Coverage does not establish every course, camera rotation, transition, two-player layout, save/load history, physical monitor/DPI configuration, audio, or sprites outside the original viewport. The rendering signature and source layout are USA-ROM-specific assumptions, separate from the generic PPU implementation.

## Hole 1-2 scenery correction (2026-11-02)

The margin provider previously treated the PPU's ten-bit scroll as a signed
16-bit world coordinate. On the local 17,000-frame hole 1-2 route (recording
SHA-256 `537d4c7c310d82ca3353d35fe78442698107b56f51d004d94242e962ac6d18fa`,
zero initial SRAM), the first negative vertical scroll in the examined
14450-14650 interval occurs at host frame 14546. The PPU stores -1 as 1023,
while the pending WRAM camera is already -2. Looking up rows using 1023
misidentifies 402 of 630 sampled native BG1 entries. Recovering the signed
period while preserving the live raster bits matches all 630. This explains
why the terrain margins fail temporarily and recover when the camera returns
to nonnegative Y. Horizontal scroll needs the same period recovery; blindly
sign-extending ten bits would incorrectly negate valid coordinates above 511.

A separate persistent cutoff came from the runtime's default centered BG3
policy. In the captured streamed course, the BG3 tilemap contains decorative
islands and windmills. The original investigation incorrectly classified the
HUD as object-only; its panel is also composited into BG3 (see below). Course preparation now
widens BG3 from visible scanline 1 and explicitly disables that policy when
leaving the course or disabling widescreen. BG3 uses its native circular
tilemap; the packed terrain provider remains restricted to BG1/BG2.

ROM-free regressions exercise negative X/Y scroll, a pending camera across
zero, positive coordinates above 511 and beyond one PPU period, plus the real
2bpp scenery drawer at 342 and 800 columns with unchanged center pixels.

Release compilation passed with native CMake, MinGW GCC and Ninja using
`cmake --build local/diagnostic-build -j 4`, the existing guarded framework
at the documented pin, and the same nine state options listed above. The
27-test Python suite passed with six optional checks skipped and
`SNESRECOMP_ROOT` pointing to the patched guarded framework. Both new
regressions fail against the pre-fix source and pass with the correction.

Two fresh native 342-column runs and an interpreter-fallback 800-column run
completed the same 17,000-frame route. All 701 retained frames 14400-15100
have identical WRAM and original-center pixels to the pre-fix capture.
The two native complete images match each other, and the shared 342-column
region matches the 800-column fallback images for all 701 frames. No first
divergence occurs in these state/center comparisons. Visual inspection at
14546 confirms continuous terrain margins across the wrapped scroll and
background scenery outside both original edges.

A fresh pinned Snes9x 1.63 run with the same ROM, recording and zero SRAM
completed 17,000 frames. At host 14546/reference 14547, 408 center pixels
exceed eight channel levels (maximum 34, mean absolute channel difference
0.473); at host 15100/reference 15101, 573 do (maximum 58, mean 0.418).
These center images are byte-identical before and after the change; the
reference differences are not fixed here. The earlier first overall
host/reference mismatch remains the one documented at host 15/reference 16.
Snes9x does not supply a widescreen oracle.

Period recovery assumes the staged camera is within 512 pixels of the
raster camera. Abrupt larger jumps, other courses' BG3 usage, all menu and
save/rewind transitions, and unsampled frames remain unqualified by this
replay. The existing moving-camera center comparison above remains relevant
because the correction retains the live raster's complete ten-bit phase.


## Clean scenery extension (2026-11-04)

The USA ROM retains a complete 32x32 scenery tilemap at WRAM `$7E:DADC`
through `$7E:E2DB`. The display tilemap at VRAM word `$3C00` combines this
scenery with the HUD panel. Widening that display map repeated the panel in
both margins. The source buffer contains the actual scenery underneath it:
no extracted asset pack is needed. The initial implementation repeated this
clean map, preserving its tiles and palette but exposing mismatched artwork
edges. The reflected extension below supersedes that repetition.

`CourseTile` now supplies BG3 from this clean buffer when the live course
signature, map `$3C` and character base `$4000` match. BG1/BG2 retain their
world-data provider; non-course screens keep their existing presentation.
The source is read from current WRAM, so there is no captured-frame history
or persistent scenery cache to invalidate on load/reset. The 8x8 chunks that
overlap the original 256 columns still use real VRAM. Both main and sub screen
rendering retain the PPU's palette, window and color-math composition.

`patches/snesrecomp-scenery-provider.patch` extends the existing generic
margin callback to the third layer and the normal 2bpp drawer. It does not
expand the terrain-history store or add game addresses to the runtime.
Apply it after `snesrecomp-widescreen-tile-provider.patch`; the setup sequence
includes it and CMake rejects older provider APIs. Both patches apply to the
clean existing framework pin, without changing its license or revision.

Source evidence: after verifying the architecture's ROM SHA-256, deterministic
developer starts `normal:1:1` through `normal:8:1` were captured at frame 599.
All eight scenery maps occupy the same WRAM address. In seven captures, the
VRAM and WRAM maps differ only in rows 22-26, which contain the HUD panel;
course two had not yet displayed that panel at this checkpoint. Decoding the
source maps confirms complete scenery rather than blank HUD-sized holes.
All dumps and decoded artwork remain under ignored `local/`.

ROM-free tests exercise the real 2bpp drawer at margins 1, 43, 96, 213 and
272 with every fine-scroll phase, including chunks crossing the original
viewport boundaries. The provider fixture covers wrapped rows, negative X,
source tile attributes, unsupported signatures and the separate terrain path.

The initial version reused a 256-pixel motif rather than inventing unique
panoramic landmarks; its edge mismatch prompted the correction below. Automatic sizing accepts arbitrary
window ratios within the existing 800-column raster capacity; larger ratios
are letterboxed, and narrow windows retain the native field. Mosaic effects
still use the native tile source, including its HUD, during the effect.
Menu/title artwork and unsupported rendering signatures are not reauthored.


Validation: the Release build passes with native CMake 4.3.1, MinGW GCC 15.2,
Ninja, the existing guarded generated source and nine guarded state options.
Use the native MinGW resource compiler as well as its C/C++ compilers; an
MSYS `windres` earlier failed preprocessing the Windows manifest. The final
build command was `cmake --build local/bg-build -j 8`. The Python suite passes
46 tests with seven optional checks skipped and `SNESRECOMP_ROOT` pointing
to `local/bg-framework`. The new renderer fixture fails against the old
provider and passes with this patch. `git diff --check` and patch application
against the clean pin plus the preceding provider patch pass.

Fresh deterministic developer starts used `SNESRECOMP_APU_BEAM_ELAPSED=1`,
`SNESRECOMP_APU_HANDOFF=1`, `SNESRECOMP_APU_ABSOLUTE_PREANCHOR=1` and
`SNESRECOMP_LLE_BOUNCE=1`, zero SRAM and no controller input. Each ran 600
frames, retaining frames 590-599. For each of eight normal courses' first
holes, native 256-column, 342-column, 800-column and repeated 800-column runs
have byte-identical WRAM and original-center images. The complete repeated
800-column images match, and their shared 342-column region matches the
342-column run. No first divergence occurs in these 80 sampled checkpoints.
The initial cross-build exploratory runs used mismatched timing defaults and
are not used as state-equivalence evidence.

Native-versus-800-column checks also match at all ten retained checkpoints
for `extra:1:1`, `extra:8:1`, `multi:1:1`, `multi:4:1`, and ordinary boot to
the title screen. Interpreter fallback (`SNESRECOMP_LLE_BOUNCE=0`) matches
normal course 1's complete 800-column image and WRAM at frame 599. Visual
inspection confirms that course margins contain scenery rather than HUD
panels, including the two-player layout. The title retains its existing
repeating framed/stars background; it has not received new artwork.

No fresh Snes9x comparison was run for this presentation-only change; the
unchanged centers and WRAM do not resolve the previously documented first
reference divergence at host 15/reference 16. These samples do not establish
all holes, course changes, menu/ending scenes, mosaic effects, live resizing,
or save/load transitions. The clean map's address and scene signature remain
USA-game-specific assumptions, not generic SNES hardware behavior.


## Continuous reflected scenery (2026-11-04)

The clean map is a complete image, not a seamless texture. The first version's
modulo-32 lookup joined unrelated left/right edges, cutting through clouds and
cliffs. A user screenshot exposed the mistake that center-preservation tests
could not catch. Decoded source-map previews reproduce the same discontinuity
without the PPU; this identifies the artwork boundary rather than scroll math
or HUD reconstruction as the cause.

The margin lookup now reflects the visible clean tile strip back and forth.
At a reflection boundary, the adjoining pixels come from the same edge of the
same source tile, in opposite directions. Existing horizontal flips are XORed
with the reflection flip; palette, priority and vertical-flip bits survive.
There is no filtering, color blending, stretched edge column or generated art.
The map is still read live from WRAM and the usual PPU renders the tiles.

The protected strip comprises 32 tiles at aligned horizontal scroll, or all
33 partially visible tiles under fine scroll. Reflection starts beyond those
complete tiles. This keeps the authentic native-edge chunks untouched while
joining their adjacent clean scenery with matching pixels. The strip follows
the live scroll and its period is independent of viewport width, so resizing
does not choose a different panorama. With aligned scroll the period is 512
pixels; fine-scroll phases use 528 pixels. This is a presentation choice for
this game's scenery, not an emulated SNES wrap rule.

Reflection removes the hard cuts but can create symmetric or paired landmarks.
It is not a uniquely painted panorama. Large course motifs in particular can
make that symmetry apparent. A future art-directed extension would need newly
authored scenery and a suitable local asset pipeline; this change deliberately
uses only the player's original tiles. The existing menu, mosaic, raster-width
and unqualified-transition limits still apply.

A new real-PPU regression uses asymmetric, non-tileable synthetic artwork with
palette and both tile-flip attributes. It compares every output pixel across
800 columns to the reflected original strip, sampling the complete ten-bit
scroll domain in steps of 17 (all fine-scroll phases). The test fails with the
old wrapping lookup and passes with reflection. Separate assertions preserve
the native HUD map and check explicit left/right reflection boundary entries.
This seam-continuity check complements, rather than replaces, center/state
comparisons and visual inspection.


Follow-up validation: Release compilation and the 46-test suite pass (seven
optional skips). Fresh native, 342-column, 800-column and repeated 800-column
runs of all eight normal-course first-hole starts match WRAM and center
pixels at frames 590-599; repeated full images and shared-width regions also
match. All 80 native captures are byte-identical to the previous build. No
first state/center divergence was found in these samples. Visual checks of
the cloud/cliff, geometric and cake themes show continuous reflected joins.
A fresh two-player first-hole sample preserves center/state across the ten
checkpoints, and interpreter fallback matches the full normal-course-1 image
and WRAM at frame 599. Reference-emulator coverage remains unchanged.

All captured course BG3 horizontal scroll values are zero. This policy is
qualified for that stationary scenery, not smooth horizontal BG3 animation:
changing between aligned/fine-scroll phases changes the protected strip's
width, which can move reflected motifs discontinuously (for example source
X=111 becomes X=127 at screen X=400 when scroll changes 0 to 1). Static
fine-scroll correctness is tested, but that does not prove temporal continuity.
If a scene animates BG3 horizontal scroll, it needs separate qualification or
a pixel-level extension policy before claiming smooth scrolling support.


## Course-select island and sky (2026-11-04)

The course-select screen uses three planes: a large island on BG1, a cloud
plane on BG2, and sky plus a raster-switched course label on BG3. The previous
non-course policy clipped BG1 and BG3 to the native field. The resulting
margins showed the green backdrop and occasional wrapped cloud fragments.
Removing the clamp alone is insufficient: the VRAM maps contain only the
currently streamed portion of the island/cloud planes.

The verified USA source maps are retained in WRAM:

| Plane | Source | Layout |
| --- | --- | --- |
| BG1 island | `$7F:0000` | Nine 32x32-tile pages, three pages across |
| BG2 clouds | `$7F:5000` | Same page layout, separate allocation |
| BG3 clean sky | Render VRAM word `$6000` | First 32x32 tilemap page |

Each complete world plane is 96x96 tiles (768x768 pixels). For `(x,y)` in tile
coordinates, the page is `(y/32)*3+x/32`; its entry is `(y%32)*32+x%32`.
Coordinates outside the nine-page plane return the transparent tile instead
of wrapping into another island. At the inspected selection checkpoint all
1,518 sampled native BG1/BG2 entries matched these source maps (759 per layer).
Decoded local previews show one intact island and its complete cloud plane.
These previews and all extracted data stay under ignored `local/`.

The presentation opts in only with Mode 1, 8x8 BG tiles, BG maps `$51/$59/$61`
and character-base register `$0230` or `$0240` (the cloud animation swaps
character banks). The callback checks the live raster
signature. BG1/BG2 use the existing live-scroll/WRAM-period reconstruction and
read the complete maps; native-edge chunks retain real VRAM. BG3 reflects the
clean sky page into the margins, using the existing scenery policy. The native
field keeps the raster's switch to the second page for the bottom course label,
so the label stays centered. Palette, priority, transparency, windows and color
math remain with the PPU. No camera, selection state or generated code changes.

The layer clamp is now assigned explicitly for every prepared frame: clear
for course/select world scenes and disabled widescreen, set for bounded menus.
This also prevents a menu clamp from persisting when changing scene. The
source layout and selection signature are game-specific assumptions, kept out
of the generic runtime. No additional framework patch or dependency is needed.

ROM-free regressions check every source page's corners in both planes, negative
and out-of-bounds coordinates, independent layer data, selection dispatch,
clean sky versus the course-label map, and policy reset when leaving selection,
disabling widescreen or returning to gameplay. The selection regression fails
against the preceding implementation and passes after this change.


Release compilation passes with `cmake --build local/bg-build -j 8` using the
same native CMake/MinGW/Ninja setup as above. The 46-test Python suite passes
with seven optional skips and `SNESRECOMP_ROOT` set to `local/bg-framework`.
The navigation recording starts from the completed-course SRAM used below,
presses Start at frames 301/451/651 and A at 851/1051 (ten frames each), then
Down at 1801 and Up at 1901 (ten frames each). It runs 2,000 frames and retains
1780-1999. The timing options are the four documented guarded defaults.

- Initial SRAM SHA-256: `60a2567bfa895abd404fef9c1c25eac5a9e9c9f9a2715b2b56245d4595b52511`.
- Recording SHA-256: `3606de88b1c2740c2db753ca8bd28b5fd92f24bc25daadfe16f2d1c5d4c06744`.

All 220 checkpoints match WRAM and native-center pixels between the previous
build, disabled widescreen, 342-column, 800-column, repeated 800-column and
interpreter-fallback runs. Complete 800-column repeat/fallback images match,
as do the 342-column regions shared with the wider output. There is no first
state/center divergence in this interval. The replay covers 35 distinct camera
positions, selects courses 1 and 2, and exercises both cloud character banks.
Visual inspection shows the formerly clipped island edges and complete clouds
against sky, with one centered course label and no green side borders.

The original fixed `$0230` prototype re-clipped when the cloud animation
switched to `$0240`; the longer replay caught this and the final signature and
regression cover both. No fresh Snes9x comparison was run: the unchanged center
and state do not resolve the existing baseline reference divergences. Extra
and two-player selection layouts, other menu/ending screens, mosaic effects,
all course unlock states and unsampled scene transitions remain unqualified.


## Course-select sky beneath the label (2026-11-12)

The selection's bottom course-label panel spans exactly the native 256 pixels.
Beside it, the margins previously showed a frozen strip of sky while the sky
above drifted. BG3's sky is a perspective effect, not a static picture: an HDMA
table writes BG3 vertical scroll on every scanline, and the game advances the
whole table by one pixel each frame. On the label's scanlines the game replaces
the remaining entries with one that selects the label page (horizontal scroll
256, vertical scroll 0), so the reflected margins read a fixed sky row.

| Data | Location | Layout |
| --- | --- | --- |
| Complete sky table | USA ROM `$83:A75C` | 224 one-line HDMA entries: count `1`, then a word |
| Live table | WRAM `$7E:120F` | ROM entries minus the frame's phase for scanlines 1-175, then a 72-line label entry |

HDMA entry `n` is visible on scanline `n + 1`. In a captured selection every
live entry 0-174 equalled the ROM entry minus a single phase (58 at one frame,
59 the next and 88 sixty frames later); the ROM table continues 233, 233, 234
... beneath the split. The margins therefore use the ROM entry for the drawn
scanline plus the live phase (live entry 0 minus ROM entry 0). Entries 0 and 1
must both be one-line entries with the same phase, or the sky is not extended.

A tile provider chooses only tiles: the PPU takes the row inside each tile from
the native scanline's scroll, which differs from the sky's. The selection
therefore installs the PPU's per-pixel background sampler, only on scanlines
where the native field shows the label page without fine scroll, and only for
BG3 margin pixels. Other layers, the native panel and every other scanline use
the ordinary path. Margin columns are the existing reflected sky columns: the
label's horizontal scroll is exactly one page. The sampler is enabled per line
by the PPU's line-preparation hook, which the edge HUD owns during gameplay; on
course select that hook is inert and the selection replaces it for the frame.
HD textures do not apply to course select.

The ROM-free regression `tests/course_select_sky_test.c` covers every label
scanline at both margins, frame-to-frame phase changes, the native panel,
other layers, sky scanlines, the end of the table, mosaic, mismatched live or
ROM entries, a mid-frame scene change, disabled widescreen, a missing or
wrong-size ROM, both cloud character banks, and leaving another owner's
per-line hook in place. Before the implementation it failed at its first check.

Real-ROM capture: the completed-course save, Start at frames 301/451/651 and A
at 851/1051 (ten frames each), 43 extra columns. Across frames 1300-1399 the
native 256 columns are pixel-identical to the previous build on every frame;
all differences are in margin pixels of scanlines 176-224. Margin pixels on
those scanlines changed during the interval (previously none did), matching
the drift above the panel without a seam at the panel's top edge. An 800-column
capture shows continuous sky beneath the panel to both edges.

Not qualified: extra and two-player selection layouts, transitions into and out
of selection, and the interpreter fallback. Any layout whose live table differs
keeps the previous reflected strip.


## Between-hole scorecard classification (2026-11-04)

The scorecard reuses the gameplay map registers `$51/$59/$3C` and character
base `$0400`. It replaces BG1's character graphics with scorecard graphics
while disabling terrain BG2 on both main and sub screens. The earlier
map-only gameplay predicate therefore continued reading packed terrain entries
for the margins and decoding them with scorecard graphics, producing the
reported green/red garbage tiles. Recovered gameplay margin sprites were also
still eligible under that predicate.

`HasCourseLayout` now identifies the shared background layout separately from
`KdcIsCourse`, which additionally requires BG2 to be enabled on at least one
screen. Only live terrain authorizes the packed-map source and recovered
sprites. A scorecard retains the clean reflected BG3 scenery but clamps its
BG1 foreground to the original field. The tile callback checks the live layer
enables before resolving terrain; no guest RAM, VRAM, palette or generated code
is changed. Course-select classification and its full-map sources are unchanged.

A synthetic transition regression fails against the former predicate and passes
with the correction. It covers the shared map signature with BG2 disabled,
centered foreground plus widened scenery, terrain-provider fallback, return to
gameplay, and a terrain plane enabled only on the subscreen. Sprite fixtures
now explicitly enable their terrain plane instead of relying on a map-only
scene assumption.


The deterministic course-2 first-hole route reproduced the screenshot's
corruption. The main-screen enable changed from `$17` to `$15` at frame 5431
while the maps and character-base register remained unchanged. That frame is
black during the transition; the first visible corrected margin is frame 5433.
At frame 5549 the scorecard is surrounded by clean scenery rather than terrain
indices decoded as scorecard tiles.

Release compilation succeeds in `local/score-fixed/` (a separate output path
because Windows had the previous executable locked). The 46-test suite passes
with seven optional skips. All 200 retained frames 5350-5549 match native-center
pixels and WRAM between the previous build, disabled widescreen, 342-column and
800-column runs. Their shared 342-column region matches exactly. Repeated and
interpreter-fallback 800-column images and states also match all 200 frames.
There is no first state/center divergence in these sampled comparisons.

This replay runs 5,550 frames with the four guarded timing options documented
above, initial SRAM SHA-256 `60a2567bfa895abd404fef9c1c25eac5a9e9c9f9a2715b2b56245d4595b52511`,
and input-recording SHA-256 `9a30298f51e855cbd64fd5224f165eb20d91ad1cfca026638aeeb89c5fafd78d`.
The original route remains private under `local/`; no recordings or extracted
content are committed. No fresh reference-emulator comparison was run. Other
scorecard layouts and unobserved cases where gameplay temporarily hides BG2
remain unqualified; the conservative fallback keeps the native field intact.

A separate 12,000-frame zero-SRAM course-1 replay reached the matching cloud/
cliff scorecard at frame 11999. Visual inspection confirms clean margins in
that theme as well; this additional capture is visual coverage, not a separate
reference/state-equivalence claim.


## Title, members and course-introduction backgrounds (2026-11-04)

Three bounded scenes now have separate presentation policies in
`src/course_view.c`. The supported USA ROM hash was verified before capture.
The live Mode-1 signature requires 8x8 tiles and these registers:

| Scene | BG1/BG2/BG3 maps | Character-base register | Margin policy |
| --- | --- | --- | --- |
| Title | `$40/$48/$58` | `$0500` | One centered checkerboard panel; BG2 stars fill the sides |
| Members/name editor | `$43/$53/$2C` | `$0200` or `$0233` | Center both foreground planes, widen scrolling BG3 |
| Course introduction | `$50/$58/$3C` | `$0400` | One centered video frame; clean BG2 star wallpaper fills the sides |

The title's BG2 map combines its checkerboard frame with the stars below it.
Margins reflect the visible star strip (tile rows 17-27) vertically above its
top edge and reflect the native-width strip horizontally. The native title,
checkerboard frame, menu lettering and copyright text retain their sources.
Members and name entry use the native circular BG3 map with live horizontal
and vertical scroll, avoiding the reflected-strip phase changes documented
above. Both foreground planes stay bounded so the members popup's subscreen
rectangle cannot repeat over the extended wallpaper.

The introduction's BG2 map includes a baked-in video aperture and border.
Its margin source retains the outer wallpaper, completes stars partly hidden
by that border, and fills the aperture with wallpaper and complete star motifs
read from the same live VRAM map. The clean large motif is at map column 1,
row 23 (3x3 tiles); the small motif is at column 6, row 25 (2x2 tiles).
Only map-coordinate metadata is compiled into the integration. The PPU still
reads the player's tile graphics and palettes; no extracted artwork, captured
background or generated source is committed. The resulting clean strip is
reflected horizontally, so there are no repeated empty video frames. This
art direction can produce symmetric or paired stars.

The callback rechecks the live signature, preserves native-edge chunks, and
uses the existing provider API. No new framework patch or dependency is needed.
Unsupported signatures keep the existing conservative menu policy. Widescreen
off unregisters the provider and clears the menu policies. Mosaic retains its
native source during the effect and can temporarily repeat framed artwork.
Title/introduction BG2 horizontal scroll was zero throughout these captures;
their reflected artwork is qualified for that stationary case, not animated
horizontal scrolling or arbitrary scene layouts.

Release compilation passed with native CMake 4.3.1, MinGW GCC 15.2 and Ninja:
`cmake --build local/menu-build -j 8`. This isolated worktree build reuses the
previous worktree's patched `local/bg-framework`, the existing guarded generated
source, SDL/UI sources, and the nine guarded state options documented above.
The 46-test Python suite passes with seven optional skips and `SNESRECOMP_ROOT`
pointing to that framework. Extended ROM-free fixtures fail against the previous
game integration and pass after this change. They cover scene exit/disable,
live source updates, mosaic fallback, both member character-bank signatures,
and actual 4bpp rendering at margins 1/43/96/213/272, all eight fine-scroll
phases and every visible scanline, with unchanged native-center pixels.

Two deterministic routes used the four guarded timing options documented above:

- Registered member: 2,300 frames, retaining 650-2110. Initial SRAM SHA-256
  `7b73a96f30d67ede6d0b0118618c095df1602bfee6bffd18802cce76c91c88bb`;
  recording SHA-256 `00cdf646dd828323e73580977bacb4e930aec4c7cd175c50b319caf890b99cc9`.
  Start at 301/451/651, A at 851/1051/1801/2001, ten frames per hold.
- New member: 1,100 frames, retaining 290-1099, zero initial SRAM;
  recording SHA-256 `0802dc54d411b36c914ce75415c443d221b178f2d3b1ea042993e25b331948a2`.
  Same inputs through frame 1051, reaching name entry rather than selection.

All 2,271 sampled checkpoints have byte-identical WRAM and original-center
images between the previous build, new disabled-widescreen, 342-column and
800-column outputs. Native and interpreter-fallback complete 800-column images
match, and all shared 342-column regions match. A second native 800-column
registered-member run also matches all 1,461 retained complete images and WRAM.
There is no first state/center divergence in these comparisons. Visual checks
confirm the three requested backgrounds and name entry, including animated
member scroll and transitions through course selection into gameplay. All 860
complete images sampled during course selection (1122-1888) and gameplay
(2018-2110) also match the previous 800-column build byte for byte.

No fresh Snes9x comparison was run; the unchanged centers and WRAM do not
resolve the existing first reference divergence at host 15/reference 16.
Other member actions, all course-introduction variants, mosaic appearance,
live resizing, save/load and unsampled frames remain unqualified by these routes.

## Kirby Bowl title, story and menus

The Widescreen setting covers Kirby Bowl's title and mode menus, idle story,
member and name-entry screens, solo and versus course pickers, and course
introduction. Regional handoffs use the policy for the artwork being drawn.
Kirby Bowl's playable courses use the native field.

Both titles share the same PPU layout. Kirby Bowl reflects its BG1 stars
and extends the plain outer column from BG2, which also contains the
centered logo. The idle story uses maps `$21/$29/$53` and character-base
register `$1400`. Its checkerboard repeats every four tiles. BG3 columns
0, 1, 30 and 31 supply all four phases on each row, leaving the picture
planes centered.

The member screens, course pickers and course introduction share their
widescreen policies with the USA edition. The solo course picker uses
the same island, cloud and live sky buffers. Its complete HDMA sky
table starts at `$83:A5DC` in the verified Japan ROM.

Run the regional screenshot regressions after building. The cases compare
the original center and WRAM with widescreen off and check both margins
at 16:9.

```powershell
$env:KDC_TEST_JAPAN_ROM = 'C:/path/to/Kirby Bowl (Japan).sfc'
python -m unittest discover -s tests -p test_regional_widescreen.py -v
```


## Edge HUD: quiet badge with distributed expanded status (#31)

The selected quiet/expanded option C is implemented using the live original
artwork. The earlier schematic studies remain separately reviewable in
[prototype PR #36](https://github.com/alondero/kirbysdreamcourse-recomp/pull/36).
No new counters, ability names, timers or turn indicators are inferred.

| Element | Edge presentation |
| --- | --- |
| Solo ability/conditions portrait | Lower left; exactly the same position in quiet and expanded states |
| Solo energy | Extends inward from the portrait only when the original expanded panel is visible |
| Registered name/drawn symbol, HOLE/SHOT, reserve stock | Separate lower-right card using the original live tiles |
| Versus portraits, star stacks and six-slot energy gauges | Mirrored left/right groups; portraits and stars remain when expanded status hides |
| Versus PLAYER labels and POINT totals | Compact upper-center strip, visible with the original expanded panel |
| Shot power/spin/aim instrument and its companions | Original coordinates, visibility and timing |
| World guideline, trajectory, course sprites | Original world relationship |
| Menus, scorecards, unsupported scene signatures | Original layout |

Select **Mods > Widescreen > HUD placement > Edges**, then PLAY/RESUME.
Centered remains the default. The existing launcher staging rules apply:
dismissing edits does not apply them, and a failed ROM validation cannot commit
them. `hud` in `kdc-settings.ini` persists `centered`/`edges` beside the executable; missing or
unrecognized values choose centered. Widescreen remains a separate switch.

The minimum supported raster is 342 columns (43 extra per side). Narrower
windows retain the original layout. At 448 columns and beyond, the anchors
stop at a centered 448-column comfort span rather than following arbitrarily
wide physical corners. Pixel proportions and HUD scale are unchanged.

### Implementation boundaries

`src/course_hud.c` owns the USA layout. The expanded state comes from the live
BG3 border, not a host timer or a guessed gameplay phase. Each portrait must
match its complete four-piece OAM quartet, size, palette and original position;
only those slots receive an OBJ presentation shift. The versus BG3 star columns
follow the same player offsets in both quiet and expanded states. The tile glyphs,
custom player drawing, counters, stock and energy still come directly from the
game's current VRAM. The clean scenery map at WRAM `$7E:DADC` restores the old
panel area. No ROM artwork is copied into source or packages.

`patches/snesrecomp-hud-presentation.patch` adds host-only 2bpp sample remapping,
qualified window spans and per-slot OBJ shifts. Original hardware evaluation
still owns sprite limits; palette, priority and color composition remain in
the PPU. Native OAM order also protects relocated portraits from recovered
margin sprites. All new fields are outside guest snapshot spans and reset
with the PPU. `tools/setup.py` applies the patch after the existing guarded
stack; CMake checks for its API.

The white panel backing is a raster HDMA window/color-math effect, not part of
the tile artwork. The implementation qualifies its complete known selector,
logic, color policy and per-line edge profile before moving it. Unknown window
effects, forced blank, mosaic, unsupported scroll/layout/OBJ modes, missing portraits,
and non-course screens retain native presentation. Solo window 1 covers
x=56..235 on zero-based lines 179..210. Versus uses its measured rounded profile
on lines 171..212. Other lines use the disabled 128..127 range. Window 2 is
unused; its bounds do not qualify the layout because the checked selector
never enables it. Normal menu entry leaves those bounds at 255..0, while
developer starts leave 0..0. These are title-specific observations, not new
hardware rules.

The edge layout also applies during brightness fades. Waiting for full
brightness made the quiet portraits appear centered on hole entry, then snap
outward. Brightness remains the PPU's responsibility; the same live layout,
portrait and window checks qualify relocation throughout the fade.

Validated on Windows (2026-11-15) with the supported USA ROM hash above,
the existing guarded framework pin/state profile, and native CMake/MinGW/Ninja:
`cmake --build local/hud-build -j 6`. Two identical-input `multi:1:1` developer
starts reproduced the issue deterministically. At 448 columns, portraits were
centered on frames 304..317 (brightness 1..14), then relocated at frame 318.
After correction both portraits start at the edges on frame 304. All 300
captured checkpoints (300..599) retain identical WRAM, VRAM, CGRAM and PPU
registers; complete images differ only on 304..317. Interpreter fallback
matches the fixed native run's complete images and guest resources throughout.
A 4x HD replay of frames 300..319 likewise changes only the fade-in frames,
with both edge portraits correctly placed and identical guest resources.
The real-PPU regression fails with the old brightness guard and passes without
it, covering all brightness levels, fresh draws, quiet/full panels, both player
modes and supported widths. Forced blank, mosaic and unknown-window rejection
remain covered. The full suite passes 111 tests with 23 optional checks skipped.
No new reference-emulator comparison was made: the reference has no edge-HUD
layout, and guest resources match the baseline. The earlier baseline/reference
divergence remains unresolved. Ordinary menu entry, later hole transitions,
orbit/high-refresh presentation and Linux were not replayed for this change.

Versus also restores an energy-only panel during a shot, before the score/name
rows return. Its live signature is the pair of energy corners at `(6,24)` and
`(25,24)` (`$3916/$7516`) plus the bottom caps at `(5,26)` and `(26,26)`
(`$34FC/$74FC`). Its native backing runs on prepared lines 195..211: 48..207
through line 200, 47..208 at 201, 46..209 at 202, then 44..212. Edges moves
these energy rows and their white backing to the same cards as the full panel,
without showing the absent upper score strip. The erased score row no longer
supplies its top caps; those cards sample the still-resident `$0E7` corner
character directly. CPU matches share this multiplayer HUD path.

The orbit renderer shares the portrait placement and restores the relocated
HUD's opaque tiles/backing from the native field. It does not copy full old HUD
row spans over the rotated world when Edges is active. The shot instrument
continues to use the original screen-space path.

### Validation (Windows, 2026-11-07)

Verified the supplied USA SHA-256 above before captures. Built with native
CMake, MinGW GCC and Ninja using the existing guarded nine-state profile:
`cmake --build local/hud-build -j 8`. The isolated framework is pinned to
`147b55e252dcb3e7680a99c7c2f50e7183891844`; the complete setup patch stack was
checked against that pin. No dependency/license pin changes.

The ROM-free suite passes 62 tests with eight optional dependency/environment
skips. The new real-PPU fixture checks no-op sampling against the original
2bpp drawer, flips/palettes, exact energy/counter/stock/versus-strip sources,
quiet/expanded portrait stability, untouched shot samples, widths
0/42/43/96/213/272, fade/unknown-window/missing-quartet/scene fallback, and
unchanged RAM/VRAM/OAM. Launcher tests check default, staging, dismissal,
invalid values, commit and process-reload persistence.

Deterministic local captures use SDL dummy video/audio, `NewRenderer=1`,
`NoSpriteLimits=0`, `SNESRECOMP_FRAMEDUMP_PIXELS=1`,
`SNESRECOMP_FRAMEDUMP_VIDEO=1` and explicit `SNESRECOMP_WS_EXTRA`. The release
build supplies the documented guarded timing defaults. The comparison binary
is the pre-change baseline at `0ce99d3b461063560fed885bfa3fe1aad7c9eb32`.

- Solo and versus: `--dev-hole normal:1:1` / `multi:1:1`, 1,000 frames,
  retained 600..999. Script: wait 649, press A 1, wait 118, press A 1,
  wait 118, press A 1, wait 110. Centered and edge layouts have identical
  WRAM, VRAM and CGRAM at all 400 checkpoints in each mode. Solo centered
  also matches the previous binary's complete BMPs at every checkpoint.
  The unoccupied playfield region (rows 31..158) is pixel-identical between layouts
  in both modes at all checkpoints. Visual checks include expanded, quiet,
  shot timing, ball motion and the returning panel after energy changes.
- Menu route: 1,100 frames, retained 290..1099, Start at 301/451/651 and A at
  851/1051, ten-frame holds. All 810 complete BMPs and WRAM/VRAM/CGRAM
  checkpoints match the previous binary with Edges selected. This covers
  title/member/name-entry progression and its fades, not all menu actions.
- Widths 256/342/448/682/800: inspected solo hole-one frames 590..599.
  Narrow output falls back; supported widths retain readable separated
  panels and the comfort-span behavior.
- Orbit: scripted right-stick horizontal 32767 from frame 550 to 579, then
  zero, inspected frames 630..639. The rotated course retains the relocated
  portrait, panels and clean old-panel area.

There is no first guest-state divergence in these edge/center comparisons.
A fresh 30-frame zero-SRAM Snes9x 1.63 `fae2fea` check (core SHA-256
`72e0f16839c0298d8ce52eb2281e83feaede49af73936a39bb782b0f488e92e0`)
reproduces the existing first WRAM mismatch at host 15/reference 16. This HUD
work does not resolve that baseline timing divergence.

Captures, logs and the runnable preview are private under ignored `local/`.
Full-game coverage is not claimed: rare abilities, all courses/bosses/endings,
all scorecards and pause/continue variants, save/load, live resizing, all
versus turn transitions and a fresh Linux build remain unqualified. Unknown
render signatures deliberately fall back rather than relocating guessed HUD.


Before handoff, main advanced to `9a1c000` (high-refresh presentation, #35).
The branch integrates that update, retaining independent HUD and refresh
settings. The combined build and 62-test suite pass. A 1,000-frame 144 Hz
requested-presentation run with edge HUD produced 1,724 presentations; actual
host screenshots at game frames 800..810 retain the anchored quiet badge and
original shot instrument over the reconstructed course. This is a composition
check under the dummy backend, not a monitor-rate or performance guarantee.
Fresh solo/versus captures from the clean framework build also match the
previously inspected edge images.


The follow-up solo border correction gives the right card a complete independent
outer frame, preserving the full player drawing above a separate stock row.
Neutral padding samples a transparent row of the original outer border over
the white window; the apparently blank tile between HOLE and SHOT is yellow
counter fill and must not be reused as whitespace. The card is 120 by 56 pixels,
with a four-pixel backing inset. No empty-name collapse was introduced.
The border regression failed before the fix and passes afterward; the 17-test
course subset passes with two optional skips. A repeated 400-frame shot route
retains identical WRAM/VRAM/CGRAM and rows 31..158; the entire shot instrument
region at frames 800..810 is also pixel-identical. Fresh 342-column and orbit
captures confirm the frame/padding correction in both render paths.

### Normal menu entry correction (2026-11-07)

The original qualification incorrectly required the unused window 2 bounds
to be zero. Entering a course through the normal menus leaves them at 255..0,
so selecting Edges silently retained the centered layout. Developer starts
left 0..0 and did not expose this. The exact qualified selector `$220000`
never enables window 2; its bounds now have no effect on qualification.
Selectors that enable it still retain native presentation.

The real-PPU regression reproduces the normal-menu bounds for solo and versus
at all supported fixture widths. It fails before the correction and passes
afterward, including the check that enabling window 2 disables relocation.
The ROM-free suite passes 65 tests with nine optional checks skipped.
Release compilation passed with the existing guarded runtime and generated
inputs: `cmake --build local/hud-fix-build -j 8`.

After verifying the supported USA ROM hash, a fresh zero-SRAM 4,000-frame
menu-to-course replay used the local input script with SHA-256
`0de6653686b36d14033f9d717fdb6e67dd89e78409e70d014f12e256f9f4f4a0`,
the documented guarded timing switches, dummy SDL drivers and 43 extra
columns per side. At the retained checkpoint, host frame 3999, the old Edges
and Centered images were identical. After correction, 12,689 pixels differ
between layouts, and visual inspection confirms the separated edge panels.
The corrected Centered image matches the old complete image byte for byte;
WRAM, VRAM and CGRAM match across all three cases. Rows 0..158 also match
between corrected layouts. No guest-state divergence occurs at this sampled
checkpoint; earlier frames and other menu routes were not compared. No new
reference-emulator capture was made for this presentation-only guard change;
the previously documented baseline/reference divergence remains unresolved.

### Hole-eight finish and score dance (2026-11-11)

The USA course finale replaces BG3's scenery with a star wallpaper while
retaining maps `$51/$59/$3C` and character bases `$0400`. Reading the clean
WRAM scenery at that point decodes old tile entries using the new graphics,
corrupting the margins. Results then change BG1 to map `$52`, which previously
disabled BG3 widening altogether. Confirming results opens a separate best-score
comparison/dance layout: maps `$32/$23/$58`, character bases `$0500`.

The margin provider now reflects live BG3 VRAM during the finish/results. The finale
is identified by a complete repeated 2x2 star motif in either the top or bottom
pair of map rows (`$1941/$1942`, `$1943/$1944`), or the results layout. The first
pair survives the initial upload; the last pair survives the subsequent results
upload. This is an observed USA-game signature, not SNES hardware behavior.
On the dance page, BG1's stage stays centered, BG2's stars widen, and BG3's
gradient extends from its clean first column, excluding the score lettering.
Original-edge tiles and mosaic fallback retain their existing behavior.

Validation used the verified supported ROM, existing guarded pin/profile,
MinGW Release build (`cmake --build local/fix-build -j 8`), and the local
49,500-frame course-one recording with SHA-256
`f89c264bd91562ad4fc3bf288ba4c5f5bcc382d1635b328a5e7799f41fb294f8`.
A checkpoint before the finish makes the transition repeatable without replaying
the whole course. At results frame 49400, all 19,264 side-margin pixels were
black before the fix and none afterward at width 342. Across frames 48790–49430,
native and wide centers, WRAM, VRAM and CGRAM match. The pre-fix replay also
matches the corrected guest state across 48880–49240. At 49190–49210, HD retains
the pre-fix center and guest state; its shared 342-column image matches at width
800. Confirming results at frame 50100 reaches the dance page: all 501 captures
50200–50700 preserve the center and WRAM/VRAM/CGRAM; HD checks at 50500–50502
retain native menu art and match the shared 342-column region at width 800.
Real-PPU regressions fail with the old source and pass with the correction,
covering five widths, every fine-scroll phase, partial uploads and scene changes.

A pinned Snes9x 1.63 replay from the matching local reference route confirms
the finish/results/dance layouts. Sampled center images still differ during
the moving transition (first examined sample 48900); at 49300, every channel
is within two levels. These observations do not resolve the earlier baseline
host/reference divergence documented in compatibility.md. Other courses,
two-player finales, high-refresh/orbit presentation, ranking/ending variants
and Linux remain unqualified. The final 74-test suite passes with 11 optional
tests skipped; both independent review axes found no blocking issues.

### Two-player finale terrain guard (2026-11-15)

The same finale wallpaper signature applies to two-player play. The missing
condition was in `KdcIsCourse`: the 2P finish retains BG2 in `$212C = $17`
while replacing the course graphics. Although the BG3 provider recognized the
wallpaper, BG1/BG2 still recovered obsolete terrain into the margins, and the
foreground remained unclamped. `KdcIsCourse` now excludes `IsCourseFinale`,
sharing the existing raster-time upload guard with terrain, foreground clamping
and recovered gameplay sprites. The results and dance policies above are reused.

The supported ROM hash was verified before the Windows Release build with the
existing pinned framework/profile. A local diagnostic started `multi:1:8` and,
at `$80:F2B3`, invoked the original `$87:804C` script starter with `$D7F7`,
returning to the original main loop. This exercises the original finale upload
script without completing a match. Temporary hooks and logging were removed
from the final source and executable; derived captures remain under `local/`.

Across all 91 frames 340-430, before/after 342-column centers, WRAM, VRAM and
CGRAM match byte for byte. The first changed margin is frame 349, when the
initial complete star rows identify the finale. Visual inspection at frame
400 confirms the recovered terrain is gone from both margins. Repeating the
corrected run is identical; disabled widescreen and an 800-column run preserve
all shared pixels and the same guest-state dumps. The regression fails before
the fix and passes afterward, covering BG2-enabled finales, partial uploads,
five widths, fine scrolling, mosaic fallback and return to gameplay.
The final Windows Release build passes; the full suite runs 111 tests with 22
optional checks skipped, and both review axes report no findings.

This is a presentation diagnostic, not an end-to-end 2P completion qualification.
No fresh reference-emulator replay was made; the existing baseline/reference
divergence remains unresolved. Full match progression, actual results/dance
entry, every versus course, HD, orbit and Linux remain unqualified by this check.

### Two-player finale foreground clamp correction (2026-11-30)

The preceding guard revoked packed terrain lookup but retained the ordinary
menu clamp mask. That clamped BG1 while leaving BG2 wide, since bounded menus
may use BG2 as decorative fill. In the versus finale BG2 is still a terrain
plane, so its course tiles continued into the side margins over the star
wallpaper.

The finale/results policy now clamps both foreground planes. The solo finale
still extends its live packed course, and the separate score-dance layout
still widens its BG2 stars. The ROM-free real-PPU regression drives both
terrain planes through the star-upload signature at margins 1, 43, 96, 213
and 272. It failed before the correction with BG2 still widescreen-enabled,
and now verifies that terrain remains inside the native field while BG3
wallpaper owns both margins.

The supported ROM hash was rechecked before the Windows Release rebuild
(`cmake --build local/guarded-build -j 8`). A deterministic scripted
`multi:1:8` finale diagnostic reached the starry transition at width 342.
At frame 1250 all 19,264 side-margin pixels were one of the three wallpaper
colors; no terrain color crossed either native edge. Visual inspection
confirmed the moving course remains visible only inside the original 4:3
field. The full Python suite passes 168 tests with 42 optional checks skipped.
This is still a bounded presentation diagnostic, not a full-match or
reference-emulator qualification.

## Versus star counters (2026-11-14)

The edge layout previously left both players' vertical star stacks at their
original viewport positions. This affects 2P and 1P versus CPU, which share the
game's two-player HUD. In the verified USA ROM, `$83:AD71` builds the live star
columns and `$83:AE8C` uploads them to BG3 columns 1/2 and 29/30, rows 1..20.
These are tile overlays, separate from the portrait OAM and expanded panel.
`course_hud.c` now samples those live columns at each portrait's horizontal
offset and restores clean scenery at their old positions. Empty source cells
retain destination scenery. The existing 448-column comfort span still applies.
The orbit/HD overlay mask follows the relocated columns, including quiet status.

Verified ROM SHA-256 `0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`
before inspection and captures. The real-PPU regression failed before the fix at
the first relocated star sample. It now passes at extra widths
0/42/43/96/213/272, checking both players, the bottom stack row, quiet/expanded
status, original-position cleanup, actual drawer pixels and unchanged guest
resources. The orbit fixture checks both relocated columns' native colors and
the removal of the old copies at 4x output scale.

Windows build: native CMake/MinGW/Ninja, pinned patched framework
`147b55e252dcb3e7680a99c7c2f50e7183891844`, existing guarded nine-state profile,
`KDC_RELEASE_DEFAULTS=ON`; `cmake --build local/star-build -j 8`.
Run the focused fixtures with `SNESRECOMP_ROOT` set to that patched framework:
`python -m unittest discover -s tests -p test_course_hud.py -v` and
`python -m unittest discover -s tests -p test_course_orbit_render.py -v`.
The full `python -m unittest discover -s tests -v` suite passes: 95 tests,
20 optional environment/runtime skips. Both independent review axes found
no blocking issues.

Two zero-SRAM, identical-input 6,500-frame Easy CPU matches at 448 columns
replayed the natural-star scenario from `tests/test_cpu_opponent.py` against
the pre-change and fixed builds. The CPU earned one star; visual inspection at
6499 confirms its counter moved to the right edge. All ten retained checkpoints
(6490..6499) have identical WRAM, VRAM and CGRAM: no guest-resource divergence
was observed. Captures and executable builds remain private in ignored `local/`.
The live capture covers the right stack; left/multiple-star stacks and other
widths are covered synthetically. No fresh reference-emulator or Linux run was
performed for this presentation change. Full match/turn-transition coverage
remains unqualified; the existing host/reference timing divergence is unchanged.

### Versus end-of-hole tally (2026-11-30)

While a versus hole is tallied, the game removes the scoring player's complete
portrait quartet from OAM and drains that player's live BG3 star stack. The edge
layout previously required both quartets, so the whole HUD failed closed and the
stacks snapped back to their native viewport columns. `$7E:6B84` changes from
`$FFFF` to the live hole-result value before the tally; during that state the
layout now requires at least one complete portrait rather than both. Complete
portraits still relocate individually, missing portraits are not invented, and
the unscored/B-hidden portrait behavior remains fail-closed. Object shifts are
written only after that activation decision, so a partial unscored quartet
cannot leave edge-shifted portrait pieces behind.

Verified the supported USA ROM SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.
A deterministic Hard CPU match at width 342 with Edges reached the tally. At
frame 5252 the old build drew the right star stack at output columns 275..290
(the native viewport position); the fixed build keeps it at 322..337. Frames
5180..5250 are pixel-identical before/after, the first intended presentation
change is frame 5251, and all 180 compared WRAM/VRAM/CGRAM/OAM dump files from
the identical input match byte for byte. The ROM-free HUD regression failed
before the fix at this missing-portrait tally state and passes afterward.
Live coverage here is the CPU-match right stack at width 342; human 2P tallying,
left/multiple-star live stacks, other widths, HD/orbit presentation and Linux
remain covered only synthetically or unqualified.

### Versus energy-only edge HUD (2026-11-14)

The third versus HUD state was being treated as quiet because the full
score/name border was absent. Its original centered energy tiles survived,
but the orbit compositor retained only their opaque pixels. This exposed the
course through the white backing and left open corners where the original
portraits had covered the frame. Recognizing the independent energy-only
signature above keeps the energy cards, backing and caps together at the edges.

Built the unchanged pinned guarded framework/profile with MinGW Release:
`cmake --build local/hud-build -j 8`. With `SNESRECOMP_ROOT` pointing at that
patched checkout, `python -m unittest discover -s tests -v` ran 95 tests:
75 passed and 20 optional tests skipped. The real-PPU HUD fixture failed on
the old source at the relocated energy sample, then passed with the fix. It
covers all 224 prepared lines, widths 0/42/43/96/213/272, native window bounds,
backing/overlay coverage, both caps, absent score strip and unchanged guest
RAM/VRAM/OAM.

Verified the supported ROM hash before deterministic local captures. The
reproduction starts `--dev-hole multi:4:2` at width 342, Edges, HD and 144 Hz
presentation, with camera vertical input -32768 on frames 500..559. The input
script waits 649 frames, presses A for one frame, waits 118, presses A again,
waits 118, presses A again, then waits 110. Across retained frames 600..999,
all 1,200 WRAM/VRAM/CGRAM checkpoints match the pre-fix binary. The first
changed presentation is frame 912; all 88 changed images have the short-panel
signature, and playfield rows 40..159 match throughout. Visual inspection at
980 confirms solid complete edge cards and no centered ghost. A standard
renderer capture without HD or camera composition also retains complete cards.

A natural Easy CPU match through the title/two-player menus reached its first
CPU turn. Captures 3400..3700 include 123 energy-only checkpoints; inspected
images retain both complete cards. Captures and runnable builds stay under
ignored `local/`. These are presentation comparisons against the pre-fix host,
not a new reference-emulator equivalence claim; the documented first baseline
WRAM mismatch at host 15/reference 16 remains unresolved. Other abilities,
later turns/holes, save/load, live resizing and Linux were not newly qualified.

## Demo Play lesson list and margin survey (issue #225)

DEMOPLAY SELECT uses exactly the registers of a streamed course, so the host
treated it as one: the sides were a flat backdrop colour, and after returning
from a lesson they showed remains of that lesson's scenery and garbage tiles.
`IsLessonSelect` in `course_view.c` recognizes the screen by its live BG3
wallpaper (26 columns of plain checker in rows 6 and 7). The list stays
centered, the scrolling 32-column wallpaper repeats into the sides, and
course terrain, scenery and sprites are refused. `course_shadow_test.c` covers
entry, layer clamps and the change back to a course.

Inspected on the real ROM at 32:9 unless noted:

- Every normal hole (64) at frame 599: no missing sprites or garbage in the
  sides. The 16:9 and 21:9 images are exact crops of the 32:9 image on all 64.
- Title, main menu, members list, name entry, course map, introduction card,
  hole entry, practice, hole editor, handicap, versus course select, a versus
  opening, two attract demos, pause and leaving a hole, from distinct frames
  sampled at most every 20 or 40 frames across the transitions.
- The solo finale from normal 1:8, through the star wallpaper to the start of
  the results artwork, sampled at most every 30 frames.
- 910 frames of guest WRAM through the lesson list, a lesson and back are
  identical with widescreen on and off.

Versus course select extends its gradient but keeps the confetti centered.
Member ranking and erasing need a saved member and were not reached. Frames
between the samples, versus holes other than the first, and the ending after
the last course were not inspected.

### Finish, score dance and ranking margins (2026-12-25)

Playtest feedback: HD art vanished when Kirby dropped into the last cup, the
star burst leading to the score dance stopped at the 4:3 edge, and the ranking
backdrop did too.

- `KdcIsSoloFinale` names the solo finish (course terrain live on BG1/BG2, star
  wallpaper in BG3, no HUD). HD textures, margin sprites and the
  orbit/high-refresh renderer now treat it as course terrain through
  `KdcHasCourseTerrain`; `KdcIsCourse` still excludes it.
- The dance's BG2 is four separate pictures, one per map page, selected by the
  scroll registers: two burst sizes, the stars, and an empty page. Widening it
  as one 64-column map showed the next page on the right and nothing on the
  left. The provider keeps to the selected page: the burst's missing left part
  is mirrored about its centre and the stars repeat. The burst is not exactly
  symmetric, so a small step is visible at its lower left edge for the few
  frames of the largest size.
- The ranking (maps `$53/$5B/$3C`) reflects its live BG3 backdrop and keeps the
  table centred. The file screens share this layout and take the same path.
- `KdcIsScoreScene` lets fixed-position sprites of these screens continue into
  the margins.

Checked in game from a normal 1:8 savestate: finish, results, burst, dance and
ranking at 16:9, native and HD, plus the finish at high refresh.
`course_render_test` covers the scene rules and margins. Not checked: the
versus finish, the ending, and records opened from the file menu.
