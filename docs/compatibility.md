# Compatibility and evidence

This project uses the RetroPortingToolKit SNESRecomp revision `147b55e252dcb3e7680a99c7c2f50e7183891844`, the USA ROM identity in `rom_identity.txt`, and Snes9x 1.63 revision `fae2fea08f74180759ef540ee94259213f503480` as its comparison reference. The tested Snes9x libretro DLL SHA-256 is `72e0f16839c0298d8ce52eb2281e83feaede49af73936a39bb782b0f488e92e0`.

Recorded native and interpreter-fallback runs completed the first two single-player courses, with final save images matching the reference for those recordings. A 17,000-frame two-controller recording completed the first two-player hole and reached the next hole in both host modes and the reference. The reference runs reproduced their frame records; the host modes reproduced each other's CPU logs and final save, which matched the reference save. At the final checkpoint, host and reference differed in 422 WRAM bytes. These checks cover recorded inputs and checkpoints, not every shot, save, or mode.

The first full-WRAM boot mismatch occurs at host frame 15 versus reference frame 16. Later selected frames differ too. Audio is not sample-exact; DMA, APU scheduling, reset, save-state compatibility and rendering in all situations are not fully qualified. The reference has timing approximations and is not a hardware oracle. Native blocks are guarded and the interpreter remains available.

## Kirby Bowl and regional scenes

The verified Kirby Bowl ROM boots through the interpreter. The Windows run of
the `menu-to-hole` input reached a playable Course 1, Hole 1 in both the host
and the pinned Snes9x core. The first full-WRAM mismatch was host frame 15
against Snes9x frame 16 at WRAM offset `$00A7`. At host frame 3100 against
Snes9x frame 3101, 45 WRAM bytes differed and the final battery images matched.
The rendered hole, positions and HUD were inspected in both captures.

On Windows, the USA title led into the Japanese story. The
`regional-intro` scenario passed with both USA native dispatch and fallback.
Its screenshot and WRAM matched across those runs. Start skipped the story
back to the USA title, and an uninterrupted story also returned to the USA
title. The opposite pairing reached the USA gameplay demo from the Japanese
title. Start on either alternate title reached the selected gameplay
edition's mode menu. The Japanese ROM was imported through the Android
document picker and reached its title on the Android 15 emulator. A mixed
session with both images installed reached the USA title, and Start handed off
to the Japanese mode menu.

An Ubuntu 24.04 WSL build passed both regional scenarios. The mixed intro
matched the Windows capture in rendered pixels and final WRAM.
[Verification commands](gameplay-verification.md#regional-scenes)

The Japanese checks cover startup, the title, the story and the route into
the first hole. Later courses, multiplayer and sample-level audio alignment
still need comparison.

## Audio baseline

Focused instruction, timer, port-ordering and DSP checks, including an opt-in
queue-boundary candidate, are documented in [APU accuracy](apu-accuracy.md).
The candidate has its own snapshot identity and is not enabled by ordinary setup.

With zero SRAM and no input, two paced 400-frame guarded native runs produced identical DSP-ring captures, and two Snes9x captures produced identical audio over the same interval. The first 180 frames were silent, so silence alone is not an audio accuracy test. The first nonzero stereo sample appeared at host sample 156932 and reference sample 157388. Aligning those onsets gives an observational offset of 456 samples; the first difference after that alignment is host sample 156991, `(4722, 4781)`, versus reference sample 157447, `(4723, 4782)`. The host capture skips the first DSP capture interval, while the reference captures libretro output, so this offset is not a measurement of hardware latency. The comparison does not isolate DSP arithmetic from scheduling, resampling or other emulator differences.

For this baseline, run `tools/setup.ps1` to build the guarded configuration; it locates a native Windows CMake automatically and `-CMake` is only needed to override that choice. Set the four timing and native-dispatch environment variables from `tools/play.ps1`, and set `SNESRECOMP_DSPOUT` to a fresh absolute path under `local/`. Run `tools/headless.ps1` for 400 frames without `-Unpaced`, twice with separate output and capture paths. Run `tools/reference_capture.py` twice for 400 frames with `--audio-raw`, the pinned core, and no input. Both tools check the ROM identity; the reference tool also checks the core hash. Captures contain game-derived audio and remain local. This baseline does not test port ordering, individual SPC instruction or timer phases, gameplay input, fallback mode, or physical hardware.

Use `python tools/compare_audio.py HOST_PCM REFERENCE_PCM --offset 456 --allow-partial` to reproduce the diagnostic comparison. The offset is explicit and may differ in other scenarios. The tool reports the overlap and first differing stereo sample; it does not resample, infer alignment, or certify timing. Compare repeated captures at offset zero without `--allow-partial` to require equal lengths. A partial comparison cannot prove either capture is complete.

Generated game source and diagnostic runtime outputs remain private and must not be committed to the public repository or uploaded as artifacts. Release builds may generate source from the verified ROM fetched from a private companion repository and distribute compiled Windows/Linux executables with dependencies and notices, without the ROM or generated source. The player supplies the runtime ROM. Linux build and Steam Deck evidence are described below and in [Linux support](linux.md).

## Linux and Steam Deck, 2026-11-05

Built the guarded native executable in WSL Ubuntu 24.04 using GCC 13.3.0,
CMake 3.28.3, the existing framework/UI pins and static SDL 3.4.10. The shared
Python recipe produced the same patched framework contents as the existing
Windows guarded build (all 29 modified framework files matched). The local
ELF requires GLIBC_2.38 and directly links libm, libOpenGL, libstdc++, libgcc_s
and libc. The supported build baseline remains Ubuntu 24.04, rather than a
claim of compatibility with every older distribution providing those symbols.

The extracted Linux ZIP passed 400-frame native/fallback smoke checks in WSL:
direct release defaults matched explicit timing settings, and a correctly
sized ROM with a wrong hash was rejected before guest execution. The full
52-test suite passed with the real-ROM startup and developer-map checks enabled
(5 unavailable/opt-in checks skipped). These include rejection of headered and
modified ROMs, native/fallback/repeatability checks and developer map loads.

On SteamOS 3.9.5 x86-64, the transferred ZIP's SHA-256 matched the workstation
copy, and `ldd` resolved every dependency. Four deterministic scenarios were
run twice in native mode and once in fallback mode: no-input boot (400 frames),
normal 1:1 start (600), three scripted A-button presses on that start (600),
and multiplayer 1:1 start (600). CPU traces, final WRAM and SRAM matched in
all 12 comparisons with the existing Windows guarded build. No first platform
divergence was observed in those measurements. Frame metadata JSON differs in
line endings; its parsed content matches. This does not supersede the known
Snes9x divergence above or establish cross-platform save-state compatibility.

Visible Xwayland checks rendered the launcher and course on the Deck's
1280x800 Gaming Mode session. The host detected the Steam Deck Controller,
opened a real audio callback and opened/resumed in-game settings through
injected keyboard input. Audible output was confirmed by the owner. A direct
SSH launch initially remained behind Steam's interface, and controller routing
requires a normal Steam launch; window capture alone does not qualify Gaming
Mode input. After authorizing a backed-up non-Steam shortcut installation, the
owner played the native build through Gaming Mode and confirmed it looked good.
This qualifies that hands-on control/rendering path. Sound quality, the physical
settings shortcut, completed courses, long sessions and cross-build save-state
reload remain unqualified by these checks.

## Reset, state and persistence evidence

The pinned reference was run twice for 240 frames with zero initial SRAM and no input. A state captured after frame 80 was restored after frame 240 and frames 81–240 were replayed, including `retro_reset` immediately before frame 120. Each replayed frame matched its original reference video, audio, WRAM and SRAM hashes; the two complete captures also matched. Run this local ROM-dependent check with `$env:KDC_TEST_REFERENCE='1'; python -m unittest discover -s tests -p test_reference_state.py -v`. The test requires the ROM at the repository root and the pinned DLL at `local/reference/snes9x_libretro.dll`; both identities are checked by the capture tool. The reference snapshot stays in memory.

As a separate reference-only probe, the 8192-byte synthetic pattern `bytes((i * 73 + 19) & 255 for i in range(8192))` was loaded at startup. The game changed that image before frame 119; its SRAM at frames 119 and 120 (after reset immediately before frame 120) had the same SHA-256, `03f8e7ce39064f7f49f4bb6d16267fba50b9ce096f8e9373bd58d027bea00056`. This does not establish that arbitrary images survive the game's boot initialization or that other reset times preserve them.

These checks qualify only the reference's observed behavior for this short scenario. They do not establish host reset or host save-state round trips, rewind, cross-build state compatibility, or fresh-process SRAM persistence. Snapshot identities in `src/game_rtl.c` distinguish experimental layouts; an identity match is not evidence of compatibility across builds, versions, or runtime settings. Keep snapshots and SRAM local, and do not rely on them across builds. `compare_wram.py` rejects reference reset scenarios and recorded host runs starting from a state because it cannot establish their matching timeline and initial conditions.
