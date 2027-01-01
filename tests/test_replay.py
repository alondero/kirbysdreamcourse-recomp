import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

from tests.native import NativeTest


class ReplayFormatTest(NativeTest):
    """ROM-free container unit tests: round trips, tamper and truncation
    detection, compatibility refusal, atomic saves and the PNG writer."""

    def test_replay_format_unit(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = self.build(directory, 'replay_test', 'src/replay_format.c',
                             'runner/sha256.c', 'runner/crc32.c')
            result = subprocess.run([str(exe)], cwd=directory, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('replay_test: OK', result.stdout)


# Fixed-header field offsets (docs/replays.md).
HEADER_SIZE = 264
OFF_FLAGS = 8
OFF_STROKES_P1 = 25
OFF_STROKES_P2 = 26
OFF_PACK_SHA = 60
OFF_BUILD = 116
OFF_GIT = 148
OFF_MODSET_LEN = 244
OFF_SRAM_LEN = 246
OFF_CP_RAW_LEN = 248
OFF_CP_STORED_LEN = 252
OFF_FRAME_COUNT = 256
OFF_DIGEST_COUNT = 260
OFF_GHOST_COUNT = 262


def parse_sections(blob):
    """Locate the byte ranges of the variable-length sections."""
    modset_len = struct.unpack_from('<H', blob, OFF_MODSET_LEN)[0]
    sram_len = struct.unpack_from('<H', blob, OFF_SRAM_LEN)[0]
    cp_stored = struct.unpack_from('<I', blob, OFF_CP_STORED_LEN)[0]
    frames = struct.unpack_from('<I', blob, OFF_FRAME_COUNT)[0]
    digests = struct.unpack_from('<H', blob, OFF_DIGEST_COUNT)[0]
    ghosts = struct.unpack_from('<H', blob, OFF_GHOST_COUNT)[0]
    at = HEADER_SIZE
    sections = {}
    sections['modset'] = (at, at + modset_len)
    at += modset_len
    sections['sram'] = (at, at + sram_len)
    at += sram_len
    sections['checkpoint'] = (at, at + cp_stored)
    at += cp_stored
    sections['inputs'] = (at, at + frames * 3)
    at += frames * 3
    sections['digests'] = (at, at + digests * 36)
    at += digests * 36
    sections['ghosts'] = (at, at + ghosts * 16)
    at += ghosts * 16
    sections['trailer'] = (at, at + 32)
    assert sections['trailer'][1] == len(blob)
    return sections


def reseal(blob):
    """Recompute the SHA-256 trailer after deliberate tampering, so the
    modified file is well-formed and reaches the deeper validation stages."""
    blob = bytearray(blob)
    digest = hashlib.sha256(bytes(blob[:-32])).digest()
    blob[-32:] = digest
    return bytes(blob)


def patch_digest(blob, kind, frame_part):
    """Rewrite the master digest of the last entry of the given kind."""
    sections = parse_sections(blob)
    start, end = sections['digests']
    blob = bytearray(blob)
    found = None
    for at in range(start, end, 36):
        entry_kind = struct.unpack_from('<I', blob, at + 4)[0]
        if entry_kind == kind:
            found = at
    assert found is not None
    struct.pack_into('<I', blob, found + 16, 0xdeadbeef)  # wram partition
    frame = struct.unpack_from('<I', blob, found)[0]
    frame_part['frame'] = frame
    return reseal(bytes(blob))


@unittest.skipUnless(os.environ.get('KDC_TEST_REPLAY') == '1',
                     'set KDC_TEST_REPLAY=1 for real-ROM replay checks')
class ReplayRuntimeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = Path(__file__).resolve().parents[1]
        cls.rom = Path(os.environ.get('KDC_REPLAY_ROM', cls.root / "Kirby's Dream Course (USA).sfc"))
        if hashlib.sha256(cls.rom.read_bytes()).hexdigest() != (
                '0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b'):
            raise ValueError('Replay checks require the exact supported ROM')
        cls.executable = Path(os.environ.get('KDC_REPLAY_EXECUTABLE',
            cls.root / 'local/guarded-build' /
            ('KirbyDreamCourseRecomp.exe' if os.name == 'nt' else 'KirbyDreamCourseRecomp')))
        if not cls.executable.is_file():
            raise ValueError('Build local/guarded-build first (tools/setup.ps1)')

    def run_process(self, case, script, extra_args=(), frames=5000):
        host = case / self.executable.name
        if not host.exists():
            shutil.copy2(self.executable, host)
        (case / 'saves').mkdir(exist_ok=True)
        if not (case / 'saves/save.srm').exists():
            (case / 'saves/save.srm').write_bytes(bytes(8192))
        (case / 'config.ini').write_text(
            '[General]\nAutosave=0\nDisableFrameDelay=1\n'
            '[Graphics]\nOutputMethod=SDL-Software\nNewRenderer=1\nNoSpriteLimits=0\n'
            '[Sound]\nEnableAudio=1\nAudioFreq=32000\n'
            '[Controller]\nSourceP1=0\nSourceP2=0\n'
            '[GamepadMap]\nEnableGamepad1=false\nEnableGamepad2=false\n')
        if script is not None:
            (case / 'input.script').write_text(script + '\nquit\n')
            args = [str(host), '--no-launcher', '--rom', str(self.rom),
                    '--script', str(case / 'input.script'), *extra_args]
        else:
            args = [str(host), '--no-launcher', '--rom', str(self.rom), *extra_args]
        env = {k: v for k, v in os.environ.items()
               if not k.startswith(('SNESRECOMP_', 'KDC_', 'SDL_', 'LNG_'))}
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   SNESRECOMP_RUN_FRAMES=str(frames), SNESRECOMP_APU_BEAM_ELAPSED='1',
                   SNESRECOMP_APU_HANDOFF='1', SNESRECOMP_APU_ABSOLUTE_PREANCHOR='1',
                   SNESRECOMP_LLE_BOUNCE='1', SNESRECOMP_DUMP_DIR=str(case))
        return subprocess.run(args, env=env, capture_output=True, text=True,
                              errors='replace', timeout=240)

    # A straight shot at the first hole of the first course. Kirby's opening
    # hole is a flat straight green: full power with no aim correction sinks
    # or nearly sinks, and the follow-up tap-in finishes the hole.
    SHOT = 'press a 2\nwait 57\npress a 2\nwait 27\npress a 2\n'

    def record_1p(self, case, replay_path):
        script = ('wait 700\n' + self.SHOT + 'wait 900\n' + self.SHOT +
                  'wait 900\n' + self.SHOT + 'wait 200\n')
        result = self.run_process(case, script, frames=2000, extra_args=[
            '--dev-hole', 'normal:1:1', '--replay-record', str(replay_path),
            '--replay-record-frames', '600'])
        self.assertIn('Replay: recording started', result.stderr)
        return result

    def record_2p(self, case, replay_path):
        # Both seats trade shots; P2 input rides the upper 12 input bits.
        p2 = 'press p2:a 2\nwait 57\npress p2:a 2\nwait 27\npress p2:a 2\n'
        script = ('wait 700\n' + self.SHOT + 'wait 900\n' + p2 +
                  'wait 900\n' + self.SHOT + 'wait 900\n' + p2 + 'wait 200\n')
        result = self.run_process(case, script, frames=2000, extra_args=[
            '--dev-hole', 'multi:1:1', '--replay-record', str(replay_path),
            '--replay-record-frames', '600'])
        self.assertIn('Replay: recording started', result.stderr)
        return result

    def playback(self, case, replay_path, extra=(), frames=1500):
        return self.run_process(case, None, frames=frames, extra_args=[
            '--replay-play', str(replay_path), '--replay-exit-on-end', *extra])

    def test_1p_record_restart_playback(self):
        with tempfile.TemporaryDirectory(prefix='replay-1p-', dir=self.root / 'local') as directory:
            case = Path(directory)
            replay = case / 'hole1.kdcreplay'
            recorded = self.record_1p(case, replay)
            self.assertTrue(replay.is_file(),
                            'recording must finalize: ' + recorded.stderr[-2000:])
            blob = replay.read_bytes()
            self.assertEqual(blob[:4], b'KDCR')

            # A brand new process verifies the replay digest for digest.
            played = self.playback(case, replay)
            self.assertEqual(played.returncode, 0, played.stdout + played.stderr)
            self.assertIn('Replay verified:', played.stderr)
            self.assertIn('mode=1p course=1 hole=1', played.stderr)

            # PNG still export at an early frame produces a valid PNG.
            still = case / 'still.png'
            played = self.playback(case, replay, frames=1500,
                                   extra=('--replay-still', f'30:{still}'))
            self.assertEqual(played.returncode, 0, played.stdout + played.stderr)
            self.assertTrue(still.is_file() and still.stat().st_size > 100)
            self.assertEqual(still.read_bytes()[:8], b'\x89PNG\r\n\x1a\n')

    def test_the_viewer_closes_when_the_game_goes_elsewhere(self):
        with tempfile.TemporaryDirectory(prefix='replay-left-', dir=self.root / 'local') as directory:
            case = Path(directory)
            replay = case / 'hole1.kdcreplay'
            self.record_1p(case, replay)
            save = case / 'saves/save.srm'
            self.run_process(case, 'wait 400', frames=450)
            fresh = save.read_bytes()       # as the game sets it up at its start
            closed, back = 'Replay: closed, the game went elsewhere', 'Replay: back to the game before it'
            # A state saved while watching is of the replayed game: the player gets his own back.
            for script, said, unsaid in (('wait 200\nreset\nwait 200', closed, back),
                                         ('wait 150\nsavestate 5\nwait 50\nloadstate 5\nwait 200', back, closed)):
                with self.subTest(said):
                    left = self.run_process(case, script, frames=450, extra_args=['--replay-play', str(replay)])
                    self.assertEqual(left.returncode, 0, left.stdout + left.stderr)
                    self.assertIn('Replay: playing', left.stderr)
                    self.assertIn(said, left.stderr)
                    self.assertNotIn(unsaid, left.stderr)
                    self.assertNotIn('MISMATCH', left.stderr)
                    self.assertEqual(save.read_bytes(), fresh)

    def test_2p_record_restart_playback(self):
        with tempfile.TemporaryDirectory(prefix='replay-2p-', dir=self.root / 'local') as directory:
            case = Path(directory)
            replay = case / 'hole1-2p.kdcreplay'
            recorded = self.record_2p(case, replay)
            self.assertTrue(replay.is_file(),
                            'recording must finalize: ' + recorded.stderr[-2000:])
            blob = replay.read_bytes()
            flags = struct.unpack_from('<I', blob, OFF_FLAGS)[0]
            self.assertTrue(flags & 0x10, 'two-player flag must be set')
            played = self.playback(case, replay)
            self.assertEqual(played.returncode, 0, played.stdout + played.stderr)
            self.assertIn('Replay verified:', played.stderr)
            self.assertIn('mode=2p', played.stderr)

    def test_tamper_truncate_incompatible_refusal(self):
        with tempfile.TemporaryDirectory(prefix='replay-tamper-', dir=self.root / 'local') as directory:
            case = Path(directory)
            replay = case / 'hole1.kdcreplay'
            recorded = self.record_1p(case, replay)
            self.assertTrue(replay.is_file(),
                            'recording must finalize: ' + recorded.stderr[-2000:])
            original = replay.read_bytes()
            sections = parse_sections(original)

            # 1. A flipped input bit fails integrity BEFORE running.
            tampered = bytearray(original)
            tampered[sections['inputs'][0] + 6] ^= 0x40
            bad = case / 'tampered.kdcreplay'
            bad.write_bytes(bytes(tampered))
            played = self.playback(case, bad)
            self.assertNotEqual(played.returncode, 0)
            self.assertNotIn('Replay verified:', played.stderr)

            # 2. A truncated file is refused before running.
            cut = case / 'truncated.kdcreplay'
            cut.write_bytes(original[:-40])
            played = self.playback(case, cut)
            self.assertNotEqual(played.returncode, 0)
            self.assertNotIn('Replay verified:', played.stderr)

            # 3. A wrong build version, re-sealed so integrity passes, is
            #    refused on compatibility before running.
            wrong = bytearray(original)
            wrong[OFF_BUILD:OFF_BUILD + 4] = b'9.9.'
            wrong = reseal(bytes(wrong))
            bad = case / 'wrong-build.kdcreplay'
            bad.write_bytes(wrong)
            played = self.playback(case, bad)
            self.assertNotEqual(played.returncode, 0)
            self.assertNotIn('Replay verified:', played.stderr)
            self.assertIn('build', played.stderr.lower())

            # 4. A wrong mod set, re-sealed, is refused before running.
            wrong = bytearray(original)
            start, end = sections['modset']
            replacement = b'(fake)\n' + bytes(end - start - 7)
            wrong[start:end] = replacement[:end - start]
            wrong = reseal(bytes(wrong))
            bad = case / 'wrong-modset.kdcreplay'
            bad.write_bytes(wrong)
            played = self.playback(case, bad)
            self.assertNotEqual(played.returncode, 0)
            self.assertNotIn('Replay verified:', played.stderr)
            self.assertIn('mod', played.stderr.lower())

            # 5. A patched END digest runs, stops at the exact frame, names
            #    the frame and subsystem, and exits nonzero.
            info = {}
            patched = patch_digest(original, 3, info)
            bad = case / 'patched-end.kdcreplay'
            bad.write_bytes(patched)
            played = self.playback(case, bad)
            self.assertNotEqual(played.returncode, 0)
            self.assertNotIn('Replay verified:', played.stderr)
            self.assertIn('MISMATCH AT FRAME %u' % info['frame'], played.stderr)
            self.assertIn('end', played.stderr)
            self.assertIn('wram', played.stderr)

    def record_completed_hole8(self, case, replay_path):
        """The pinned Course 1 Hole 8 finale scenario genuinely completes the
        hole and rolls the scorecard, exercising $80:F48C + $83:D50A +
        $83:CF26 with no frame cap."""
        scenario = json.loads((self.root / 'scenarios/solo-finale.json').read_text())
        lines = []
        previous_end = 0
        for event in scenario['events']:
            start = event['frame']
            wait = start - 1 if not previous_end else start - previous_end - 2
            lines.extend((f'wait {wait}', f"press {event['button']} {event['count']}"))
            previous_end = start + event['count'] - 1
        lines.append('wait 1000')
        script = '\n'.join(lines) + '\n'
        (case / 'kdc-settings.ini').write_text('version = 1\nwidescreen_ratio = 16:9\n')
        result = self.run_process(case, script, frames=8100, extra_args=[
            '--dev-hole', 'normal:1:8', '--replay-record', str(replay_path)])
        self.assertIn('Replay: recording started', result.stderr)
        return result

    def digest_entries(self, blob):
        sections = parse_sections(blob)
        start, end = sections['digests']
        entries = []
        for at in range(start, end, 36):
            frame, kind = struct.unpack_from('<II', blob, at)
            entries.append((frame, kind, at))
        return entries

    def test_completed_hole_scorecard_restart_playback(self):
        with tempfile.TemporaryDirectory(prefix='replay-full-', dir=self.root / 'local') as directory:
            case = Path(directory)
            replay = case / 'hole8.kdcreplay'
            recorded = self.record_completed_hole8(case, replay)
            self.assertTrue(replay.is_file(),
                            'recording must finalize: ' + recorded.stderr[-2000:])
            blob = replay.read_bytes()

            flags = struct.unpack_from('<I', blob, OFF_FLAGS)[0]
            self.assertTrue(flags & 0x1, 'completed flag must be set')
            self.assertGreater(blob[OFF_STROKES_P1], 0, 'committed strokes must be recorded')
            entries = self.digest_entries(blob)
            self.assertGreaterEqual(len(entries), 3, 'START + SCORECARD + END digests')
            self.assertEqual(entries[0][1], 1, 'first digest must be START')
            self.assertEqual(entries[0][0], 0, 'START digest must sit at frame 0')
            kinds = [kind for _, kind, _ in entries]
            self.assertIn(2, kinds, 'a SCORECARD digest must be present')
            frames = struct.unpack_from('<I', blob, OFF_FRAME_COUNT)[0]
            self.assertEqual(entries[-1][1], 3, 'last digest must be END')
            self.assertEqual(entries[-1][0], frames, 'END digest must sit at frame_count')
            ghosts = struct.unpack_from('<H', blob, OFF_GHOST_COUNT)[0]
            self.assertGreater(ghosts, 0, 'ghost samples must be recorded')

            played = self.playback(case, replay, frames=9000)
            self.assertEqual(played.returncode, 0, played.stdout + played.stderr)
            self.assertIn('Replay verified:', played.stderr)
            self.assertIn('completed=1', played.stderr)

            # A patched SCORECARD digest stops playback at the exact scorecard
            # frame, naming the frame and the subsystem.
            info = {}
            patched = patch_digest(blob, 2, info)
            bad = case / 'patched-scorecard.kdcreplay'
            bad.write_bytes(patched)
            played = self.playback(case, bad, frames=9000)
            self.assertNotEqual(played.returncode, 0)
            self.assertNotIn('Replay verified:', played.stderr)
            self.assertIn('MISMATCH AT FRAME %u' % info['frame'], played.stderr)
            self.assertIn('scorecard', played.stderr)
            self.assertIn('wram', played.stderr)

    def test_cli_import_and_list(self):
        with tempfile.TemporaryDirectory(prefix='replay-cli-', dir=self.root / 'local') as directory:
            case = Path(directory)
            replay = case / 'hole8.kdcreplay'
            recorded = self.record_completed_hole8(case, replay)
            self.assertTrue(replay.is_file(),
                            'recording must finalize: ' + recorded.stderr[-2000:])
            original = replay.read_bytes()
            library = case / 'library'
            library.mkdir()

            # Import a valid replay into the fresh library.
            imported = self.run_process(case, None, frames=120, extra_args=[
                '--replay-import', str(replay), '--replay-dir', str(library)])
            self.assertIn('imported', imported.stderr)
            copies = list(library.glob('*.kdcreplay'))
            self.assertEqual(len(copies), 1)
            self.assertEqual(copies[0].read_bytes(), original)

            # The library listing names mode, course, hole, strokes, date,
            # filename and the personal-best marker.
            listed = self.run_process(case, None, frames=120, extra_args=[
                '--replay-list', '--replay-dir', str(library)])
            self.assertIn('1p', listed.stdout)
            self.assertIn('hole8.kdcreplay', listed.stdout)
            self.assertIn('[best]', listed.stdout)
            strokes = original[OFF_STROKES_P1]
            self.assertIn(str(strokes), listed.stdout)
            self.assertRegex(listed.stdout, r'\d\d-\d\d-\d\d')

            # A tampered file fails validation and is not copied.
            tampered = bytearray(original)
            sections = parse_sections(original)
            tampered[sections['inputs'][0] + 6] ^= 0x40
            bad = case / 'tampered.kdcreplay'
            bad.write_bytes(bytes(tampered))
            failed = self.run_process(case, None, frames=120, extra_args=[
                '--replay-import', str(bad), '--replay-dir', str(library)])
            self.assertIn('import failed', failed.stderr.lower())
            self.assertEqual(len(list(library.glob('*.kdcreplay'))), 1)

            # A second import of the same file without --replay-overwrite
            # refuses and keeps the library unchanged.
            again = self.run_process(case, None, frames=120, extra_args=[
                '--replay-import', str(replay), '--replay-dir', str(library)])
            self.assertIn('import failed', again.stderr.lower())
            self.assertEqual(len(list(library.glob('*.kdcreplay'))), 1)
            self.assertEqual(list(library.glob('*.kdcreplay'))[0].read_bytes(), original)

    @staticmethod
    def tap(button):
        return f'press {button} 2\nwait 12\n'

    def practice_entry(self):
        tap = self.tap
        return ('wait 500\n' + tap('start') + 'wait 120\n' +
                tap('down') * 3 + tap('a') + 'wait 30\n')

    def practice_select(self):
        # Mode -> course -> hole -> ability -> play, all default positions.
        return self.tap('a') * 5

    def seal_completed(self, blob, strokes, hole=None):
        """Marks a frame-capped recording completed with a stroke count so the
         personal-best ghost scan accepts it, re-sealing the SHA-256 trailer."""
        blob = bytearray(blob)
        flags = struct.unpack_from('<I', blob, 8)[0]
        struct.pack_into('<I', blob, 8, flags | 1)
        blob[OFF_STROKES_P1] = strokes
        if hole is not None:
            blob[22] = hole
        blob[-32:] = hashlib.sha256(bytes(blob[:-32])).digest()
        return bytes(blob)

    def record_practice_hole1(self, case, replay_path):
        tap = self.tap
        shot = 'press a 1\nwait 60\npress a 1\nwait 30\npress a 1\n'
        script = (self.practice_entry() + self.practice_select() +
                  'wait 700\n' + shot + 'wait 500\n')
        result = self.run_process(case, script, frames=2400, extra_args=[
            '--replay-record', str(replay_path), '--replay-record-frames', '500'])
        self.assertIn('Replay: recording started (prac c1 h1)', result.stderr)
        return result

    def test_practice_ghost_lifecycle_and_playback_suppression(self):
        with tempfile.TemporaryDirectory(prefix='replay-ghost-', dir=self.root / 'local') as directory:
            case = Path(directory)
            raw = case / 'raw.kdcreplay'
            recorded = self.record_practice_hole1(case, raw)
            self.assertTrue(raw.is_file(),
                            'practice recording must finalize: ' + recorded.stderr[-1500:])
            blob = raw.read_bytes()
            library = case / 'replays'
            library.mkdir()
            # Two completed practice replays: C1H1 with 2 strokes, C1H2 with 3.
            (library / 'prac-c1h1.kdcreplay').write_bytes(self.seal_completed(blob, 2))
            (library / 'prac-c1h2.kdcreplay').write_bytes(self.seal_completed(blob, 3, hole=2))
            (case / 'kdc-settings.ini').write_text('version = 1\npractice_ghost = on\n')

            # Sub-check A: hole start, hole restart and hole change each (re)load
            # the matching personal best exactly once.
            tap = self.tap
            script = self.practice_entry() + self.practice_select() + 'wait 700\n'
            script += tap('start') + 'wait 40\n' + tap('down') + tap('a') + 'wait 700\n'
            script += tap('start') + 'wait 40\n' + tap('down') * 2 + tap('a') + 'wait 200\n'
            # Picker: mode -> course -> hole (right once for hole 2) -> ability -> play.
            script += tap('a') + tap('a') + tap('right') + tap('a') + tap('a') + tap('a')
            script += 'wait 800\n'
            result = self.run_process(case, script, frames=4200,
                                      extra_args=['--replay-dir', str(library)])
            err = result.stderr
            self.assertEqual(err.count('practice ghost loaded (2 strokes)'), 2,
                             'hole 1 start + restart must each load the ghost once: ' + err[-1500:])
            self.assertIn('practice ghost loaded (3 strokes)', err,
                          'hole 2 must load its own personal best: ' + err[-1500:])

            # Sub-check B: playback never shows the practice ghost.
            played = self.playback(case, library / 'prac-c1h1.kdcreplay', frames=1500)
            self.assertEqual(played.returncode, 0, played.stdout + played.stderr)
            self.assertIn('Replay verified:', played.stderr)
            self.assertNotIn('practice ghost loaded', played.stderr)

            # Sub-check C: entering with the ghost OFF tracks the hole start, so
            # toggling ON mid-hole (pause + Y) loads without a hole restart.
            (case / 'kdc-settings.ini').write_text('version = 1\npractice_ghost = off\n')
            script = self.practice_entry() + self.practice_select() + 'wait 700\n'
            script += tap('start') + 'wait 40\n' + tap('y') + 'wait 40\n' + tap('a')
            script += 'wait 500\n'
            toggled = self.run_process(case, script, frames=2400,
                                       extra_args=['--replay-dir', str(library)])
            self.assertEqual(toggled.stderr.count('practice ghost loaded (2 strokes)'), 1,
                             'mid-hole toggle on must load the ghost once: ' +
                             toggled.stderr[-1500:])

    def test_browser_list_shrink_selection_clamp(self):
        with tempfile.TemporaryDirectory(prefix='replay-clamp-', dir=self.root / 'local') as directory:
            case = Path(directory)
            raw = case / 'raw.kdcreplay'
            result = self.record_1p(case, raw)
            self.assertTrue(raw.is_file(),
                            'recording must finalize: ' + result.stderr[-1500:])
            blob = raw.read_bytes()
            library = case / 'replays'
            library.mkdir()
            (library / 'lib-one.kdcreplay').write_bytes(blob)
            incoming = case / 'replay-import'
            incoming.mkdir()
            for index in range(3):
                (incoming / f'import-{index}.kdcreplay').write_bytes(blob)
            # Title -> select: browser (1 entry). L: import picker (3 entries).
            # Down x2 selects index 2. B returns to the 1-entry library, which
            # used to index entries[2] out of bounds. A plays entry 0.
            tap = self.tap
            script = ('wait 500\n' + tap('start') + 'wait 130\n' + tap('select') +
                      'wait 60\n' + tap('l') + 'wait 60\n' + tap('down') + tap('down') +
                      'wait 40\n' + tap('b') + 'wait 60\n' + tap('a') + 'wait 200\n')
            result = self.run_process(case, script, frames=1400,
                                      extra_args=['--replay-dir', str(library)])
            self.assertEqual(result.returncode, 0, result.stderr[-1500:])
            self.assertIn('Replay: playing', result.stderr)
            self.assertIn('lib-one.kdcreplay', result.stderr)

    def test_no_overwrite_guard(self):
        with tempfile.TemporaryDirectory(prefix='replay-guard-', dir=self.root / 'local') as directory:
            case = Path(directory)
            replay = case / 'hole1.kdcreplay'
            recorded = self.record_1p(case, replay)
            self.assertTrue(replay.is_file(),
                            'recording must finalize: ' + recorded.stderr[-2000:])
            original = replay.read_bytes()
            # Recording to the same path without --replay-overwrite refuses
            # and keeps the original byte-for-byte.
            rerun = self.record_1p(case, replay)
            self.assertIn('--replay-overwrite', rerun.stderr)
            self.assertEqual(replay.read_bytes(), original)


if __name__ == '__main__':
    unittest.main()
