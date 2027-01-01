# Replays: record, browse and share hole runs

Replays capture a hole (or a full course) exactly as it happened: the inputs
of both controller seats for every frame, the hole-start machine checkpoint,
and partitioned simulation digests at the scorecard checkpoints. A replay
file is self-contained, tamper-evident and portable between machines running
the same build: playing it back restores the checkpoint and feeds the inputs
back through the ordinary simulation, verifying every digest on the way.

Everything on this page applies to the USA ROM. Replays are completely
disabled during rollback netplay — the two systems share the digest and
snapshot machinery and must never mix.

## Recording

- **Automatic**: enable *Gameplay → Replays → Auto-record holes* in the
  launcher. Every ordinary, 2P, CPU-match, practice, custom-pack and editor
  hole you start is recorded and saved when it finishes.
- **Manual**: press **Ctrl+Shift+R** (or **X** on the practice pause panel)
  to arm recording of the next hole; press again before the hole starts to
  disarm. Pressing it mid-recording stops and saves what exists.
- [Modern aiming](modern-aiming.md) is recorded as the buttons it presses, so its
  replays need nothing special.
- **Command line**: `--replay-record PATH` records the next hole to `PATH`.
  Add `--replay-course` to record a full course across scorecards instead of
  stopping after one hole, and `--replay-overwrite` to replace an existing
  file. Without `--replay-overwrite` an existing target is refused and left
  byte-for-byte intact. `--replay-record-frames N`
  stops and saves the recording after N frames, which keeps automated
  verification independent of hole completion.

Automatic/manual saves land in the replay library (`replays/` beside the
executable, or `--replay-dir PATH`) with unique names like
`1p-norm-c1-h3-20240115-203122.kdcreplay`; `-2`, `-3` suffixes guarantee a
replay is never overwritten.

A recording starts at the hole's first frame (the checkpoint snapshot is
taken at the hole-start hook, frame 0 is the next frame) and ends when the
scorecard commits, when practice/editor returns to its menu, or when the
player exits to the title — the last case keeps whatever was played and
marks the replay incomplete (DNF). A safety cap of 600 scorecard-wait frames
and the 30-minute frame cap (108000 frames) guarantee a recording always
finalizes cleanly.

## Playback

- **Ctrl+Shift+B** anywhere (or **SELECT** on the title screen, the practice
  picker or the practice pause panel) opens the replay browser.
- Command line: `--replay-play PATH` validates and plays a file on startup;
  `--replay-exit-on-end` exits the process when playback finishes — exit 0
  means every digest verified, nonzero means refusal or divergence.
- `--replay-still FRAME:PATH` writes a PNG of the exact 0-based playback
  frame; **Y** / **P** during playback exports `replay-still.png` on demand.

Playback controls: **A** / **Space** pause and resume, **X** / **.** steps
one frame while paused, **L** / **[** and **R** / **]** step through
0.25x/0.5x/1x/2x/3x, **B** / **Esc** exits playback. At its end the picture stays:
**A** watches it again and **B** goes back. Either way the game that the replay interrupted
returns as it was; a replay never turns into play.

Playing a replay never touches the player's battery save. Before the
checkpoint loads, the live SRAM is written out, copied in memory and the
save root switched to `saves/replay`; everything is restored when playback
ends or is aborted.

## Highlights

A finished hole with something remarkable keeps it in its header. The browser shows a star
in the row and the name below the list: HOLE IN ONE!, QUICK CLEAR!,
4 ENEMIES IN ONE SHOT! or COMEBACK!
What each one means is in [Career statistics](career-stats.md#feats). Flag bits 16 to 20
hold the feats and bits 21 to 24 the most enemies in one shot. They do not affect playback.

## Verification and compatibility

A `.kdcreplay` is checked in two stages:

1. **Before it runs** — magic, version, flags, field bounds, the exact byte
   count, the decompressed checkpoint size, the digest table shape (START at
   frame 0, non-decreasing frames within the input stream) and the SHA-256
   trailer over the whole file. Then compatibility: the USA ROM SHA-256, the
   build version, the git revision, the snapshot guard profile, the enabled
   mod set, and the course-pack content hash when the replay used one. Any
   mismatch refuses playback with a human-readable reason — tampered,
   truncated, wrong-build and wrong-modset files never execute a single
   frame.
2. **While it runs** — the START digest is verified immediately after the
   checkpoint loads, then every recorded digest at its exact frame. A
   divergence stops playback at that frame and names the frame, the digest
   kind and the first differing subsystem (`cpu`, `wram`, `apu`, `ppu`,
   `dma`, `cart`), for example
   `MISMATCH AT FRAME 412 (END, wram: GOT 1A2B3C4D WANT 5E6F7788)`.

The digest partitions are the same ones rollback netplay uses, and the
snapshot profile is the same guarded save-state identity — a replay shares
the save-state/netplay compatibility rules exactly.

## The browser

The browser lists the library plus *proof replays*: a `.kdcreplay` sitting
beside a course pack with the pack's file stem (see sharing below). Each row
shows the mode, course/hole, strokes (`4 ST`, `3-5` for 2P, `DNF` for
incomplete), the date, a `*` on the personal best for that
mode/course/hole/pack combination, `PROOF` on pack proofs and `!` on files
incompatible with the running build (the reason is shown on the details
line).

Actions: **A** play, **X** export a copy to `replay-export/`, **Y** attach
the replay to its course pack as the pack's proof replay, **L** open the
import picker for `replay-import/`, **B** close. Export, import and attach
never overwrite: an existing target opens an explicit overwrite confirmation
first. `--replay-import PATH` and `--replay-list` perform the same import
and listing non-interactively.

Sharing a run is copying the file: export it, send it, and the recipient
drops it into `replay-import/` (or uses `--replay-import`) — integrity is
re-validated before the file earns a place in the library.

## Practice ghost

Enable *Gameplay → Replays → Practice ghost* in the launcher or press **Y**
in the practice picker/pause. When a practice hole starts, the personal-best
completed replay for that exact hole is loaded and drawn as a translucent
blue trail: the full recorded shot lines stay visible and a ghost orb walks
the recorded timeline as practice time passes. The `GHOST(RECORDED)` badge
is drawn whenever the ghost is visible — it is a replay, never live physics,
and it never touches WRAM, SRAM or inputs. Recording a new personal best
replaces the ghost on the next hole.

## File format

Binary, little-endian, deterministic. All integers are explicitly
little-endian; there are no raw struct dumps.

Fixed header (264 bytes):

| Offset | Size | Field |
|--------|------|-------|
| 0   | 4  | magic `"KDCR"` |
| 4   | 4  | format version (1) |
| 8   | 4  | flags |
| 12  | 8  | created UTC (seconds) |
| 20  | 1  | mode |
| 21  | 1  | course (1-based) |
| 22  | 1  | hole (1-based) |
| 23  | 1  | starting ability |
| 24  | 1  | CPU difficulty (0 unless VS CPU) |
| 25  | 1  | strokes, player 1 |
| 26  | 1  | strokes, player 2 |
| 27  | 1  | reserved (zero) |
| 28  | 32 | USA ROM SHA-256 |
| 60  | 32 | course-pack content SHA-256 |
| 92  | 24 | pack id (NUL-padded) |
| 116 | 32 | build version (NUL-padded) |
| 148 | 64 | git revision (NUL-padded) |
| 212 | 32 | snapshot guard profile (NUL-padded) |
| 244 | 2  | modset length |
| 246 | 2  | SRAM length (0 or 8192) |
| 248 | 4  | checkpoint raw length |
| 252 | 4  | checkpoint stored length |
| 256 | 4  | frame count |
| 260 | 2  | digest count |
| 262 | 2  | ghost sample count |

Then, in order: the modset string, the initial SRAM image, the checkpoint
(RLE-compressed when smaller, flagged in flags), the input stream
(`frame_count` × 3 bytes, 24-bit little-endian `P1 | P2 << 12` per frame),
the digest table (`digest_count` × 36 bytes: frame, kind, master, cpu, wram,
apu, ppu, dma, cart as u32 each), the ghost samples (`ghost_sample_count` ×
16 bytes: frame u32, player/shot/in_flight/pad u8, u/v/z as q8 fixed-point
i16, hole index u16) and finally the 32-byte SHA-256 of everything before
it.

Flags: bit 0 completed, bit 1 has pack, bit 2 compressed checkpoint, bit 3
course run, bit 4 two player, bit 5 casual mode, bit 6 hold to keep ability, bit 7
the hole was retried, bit 8 true physics preview, bit 9 the hole's menu offers a
retry, bit 10 characters, bits 11–14 who they were (two bits for each player).
Bits 5–8 and 10 are the assists; playback uses the rules of the recording, not the
player's. A replay with any of bits 5–14 is refused by builds that do not know them.
Unknown flag bits, version mismatches,
out-of-range counts and size mismatches are format errors; a SHA-256
mismatch is an integrity error. Maximums: 1024 bytes of modset, 8192 bytes
of SRAM, 2 MiB checkpoint, 108000 frames, 256 digests, 16384 ghost samples.

The checkpoint compression is a deterministic PackBits-style byte RLE:
commands `0x00..0x7F` copy `N+1` literal bytes, commands `0x80..0xFF` repeat
the next byte `257 - N` times. The compressed form is only used when it is
smaller than the raw checkpoint.

Modes: 0 `1p-norm`, 1 `1p-extra`, 2 `2p-norm`, 3 `2p-extra`, 4 `1p-vs-cpu`,
5 `practice-1p`, 6 `practice-2p`, 7 `pack-1p`, 8 `pack-2p`, 9 `editor`.
Digest kinds: 1 start, 2 scorecard, 3 end.

## Command-line reference

```
--replay-play PATH        Validate and play back a .kdcreplay
--replay-exit-on-end      Exit when --replay-play finishes (0 = verified)
--replay-record PATH      Record the next hole/course to PATH
--replay-course           Record a full course instead of one hole
--replay-record-frames N  Stop and save the recording after N frames
--replay-overwrite        Allow overwriting existing files
--replay-dir PATH         Replay library directory (default: replays)
--replay-still FRAME:PATH Export a PNG still at a playback frame
--replay-import PATH      Import a .kdcreplay into the library
--replay-list             List the replay library and exit
```

## Verification commands

```
python -m unittest discover -s tests -p test_replay.py -v
set KDC_TEST_REPLAY=1 && python -m unittest discover -s tests -p test_replay.py -v
```

The ROM-free unit test covers round trips, tamper and truncation detection
(including trailing garbage inside a compressed checkpoint), compatibility
refusal, atomic saves and the PNG writer. The end-to-end test records real
1P and 2P holes, restarts a fresh process and verifies the replay
digest-for-digest, refuses tampered/truncated/incompatible files before they
run, stops patched END and SCORECARD digests at the exact frame naming the
subsystem, exports PNG stills and honors the no-overwrite guard. A pinned
Course 1 Hole 8 scenario (`scenarios/solo-finale.json`) records a genuinely
completed hole through the scorecard hooks (`$80:F48C` + `$83:D50A` +
`$83:CF26`) and verifies `completed=1` on fresh-process playback, the
committed stroke count, START/SCORECARD/END digest placement and non-empty
ghost samples. `--replay-import` and `--replay-list` are covered end-to-end
as well, including tamper refusal and the no-overwrite guard. Rendered
browser, playback-bar and practice-ghost screenshots are kept in
`local/replay-verify/` (not committed) for visual inspection.

## Guarantees and untested paths

- Default boot and gameplay are bit-for-bit unchanged: both launcher options
  default off and no hook alters inputs or state unless recording, playback
  or the browser is active.
- Recording adds no guest-visible side effects; frames are only observed.
- Playback never clobbers `saves/save.srm` (SRAM isolation above).
- Ghost projection at native scale uses the original isometric projection
  minus the live PPU scroll (camera registers $0086/$0088, matching the
  orbit camera); in the orbit camera it uses the orbit's own interpolated
  projection. Minute rounding differences between the two paths are possible
  at steep zooms.
- Android playback control uses the pad chords only; the desktop keyboard
  shortcuts are desktop-only.
- Recording while the window is occluded or the host throttles frames is
  untested; recordings are frame-exact regardless of presentation rate.
