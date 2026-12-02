import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


@unittest.skipUnless(os.environ.get('KDC_TEST_REWIND_HOTKEY') == '1',
                     'set KDC_TEST_REWIND_HOTKEY=1 for the local rewind host check')
class RewindHotkeyIntegrationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = Path(__file__).resolve().parents[1]
        cls.executable = cls.root / ('local/guarded-build/KirbyDreamCourseRecomp' +
                                    ('.exe' if os.name == 'nt' else ''))
        cls.rom = cls.root / "Kirby's Dream Course (USA).sfc"
        if not cls.executable.is_file():
            raise unittest.SkipTest('requires local/guarded-build/KirbyDreamCourseRecomp')
        data = cls.rom.read_bytes()
        if hashlib.sha256(data).hexdigest() != '0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b':
            raise ValueError('Rewind host checks require the exact supported local ROM')
        cls.rom_data = data

    def test_escape_and_rewind_hotkey_close_the_filmstrip_without_reopening(self):
        # The SDL key events are process-local, so the patched host supplies the
        # opt-in keyboard self-test hook. Everything else is the real executable,
        # ROM, snapshots, modal event pump and presentation path.
        with tempfile.TemporaryDirectory(prefix='rewind-hotkey-', dir=self.root / 'local') as directory:
            case = Path(directory)
            executable = case / 'game.exe'
            shutil.copy2(self.executable, executable)
            rom = case / 'input.sfc'
            rom.write_bytes(self.rom_data)
            (case / 'config.ini').write_text(
                '[General]\nAutosave = 0\nDisableFrameDelay = 1\n'
                '[Graphics]\nOutputMethod = SDL-Software\nNewRenderer = 1\n'
                '[Sound]\nEnableAudio = 1\nAudioFreq = 32000\nAudioChannels = 2\nAudioSamples = 512\n'
                '[Controller]\nSourceP1 = 0\nSourceP2 = 0\n'
                '[GamepadMap]\nEnableGamepad1 = false\nEnableGamepad2 = false\n',
                encoding='ascii')
            env = {k: v for k, v in os.environ.items()
                   if not k.startswith(('SNESRECOMP_', 'KDC_', 'LNG_', 'SDL_'))}
            env.update(
                SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                SNESRECOMP_RUN_FRAMES='80',
                SNESRECOMP_REWIND_DEPTH='4', SNESRECOMP_REWIND_INTERVAL='1',
                SNESRECOMP_OVERLAY_SELFTEST_KEYS='30',
                SNESRECOMP_APU_BEAM_ELAPSED='1', SNESRECOMP_APU_HANDOFF='1',
                SNESRECOMP_APU_ABSOLUTE_PREANCHOR='1', SNESRECOMP_LLE_BOUNCE='1')
            result = subprocess.run(
                [str(executable), '--no-launcher', '--rom', str(rom)],
                cwd=case, env=env, capture_output=True, text=True, errors='replace', timeout=45)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('[overlay_selftest_keys] ok: rewind closed with Escape and its hotkey, and stayed closed',
                          result.stderr)
            self.assertEqual(result.stderr.count('rewind filmstrip OPEN'), 2, result.stderr)
            self.assertIn('exit: RUN_FRAMES reached after 80 frames', result.stderr)


if __name__ == '__main__':
    unittest.main()
