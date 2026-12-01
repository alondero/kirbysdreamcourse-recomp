import os
from pathlib import Path
import subprocess
import sys
import unittest


ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(os.environ.get('KDC_TEST_JAPAN_ROM'),
                     'Set KDC_TEST_JAPAN_ROM to the supported Kirby Bowl ROM')
class RegionalMusicTest(unittest.TestCase):
    def test_standalone_japan_start_does_not_select_a_fresh_music_copy(self):
        run = subprocess.run([
            sys.executable, str(ROOT / 'tools/run_game_scenario.py'),
            str(ROOT / 'scenarios/kirby-bowl-title-music.json'),
            '--rom', os.environ['KDC_TEST_JAPAN_ROM']],
            cwd=ROOT, capture_output=True, text=True, timeout=180)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        output = Path(run.stdout.splitlines()[0])

        def music_id(frame):
            data = (output / 'frames' / f'frame_{frame:06}_wram.bin').read_bytes()
            return int.from_bytes(data[0x1004:0x1006], 'little')

        self.assertEqual(music_id(378), 0x81)
        self.assertEqual(
            music_id(379), 0x81,
            f'start selected a fresh music copy: {music_id(378):04x} -> {music_id(379):04x}')

    def test_japan_title_to_usa_menu_keeps_apu_music_timeline(self):
        run = subprocess.run([
            sys.executable, str(ROOT / 'tools/run_game_scenario.py'),
            str(ROOT / 'scenarios/regional-title-to-japan-music.json'),
            '--rom', str(ROOT / "Kirby's Dream Course (USA).sfc"),
            '--companion-rom', os.environ['KDC_TEST_JAPAN_ROM'],
            '--title-region', 'japan'], cwd=ROOT, capture_output=True, text=True, timeout=180)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        output = Path(run.stdout.splitlines()[0])
        states = {}
        for line in (output / 'apu-state.log').read_text(encoding='ascii').splitlines():
            columns = line.split()
            states[int(columns[0])] = int(columns[1])
        self.assertGreaterEqual(
            states[380], states[379],
            f'APU music timeline jumped backwards across the handoff: {states[379]} -> {states[380]}')

    def test_usa_title_to_japan_menu_keeps_apu_music_timeline(self):
        run = subprocess.run([
            sys.executable, str(ROOT / 'tools/run_game_scenario.py'),
            str(ROOT / 'scenarios/regional-title-to-japan-music.json'),
            '--rom', os.environ['KDC_TEST_JAPAN_ROM'],
            '--companion-rom', str(ROOT / "Kirby's Dream Course (USA).sfc"),
            '--title-region', 'usa'], cwd=ROOT, capture_output=True, text=True, timeout=180)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        output = Path(run.stdout.splitlines()[0])
        states = {}
        for line in (output / 'apu-state.log').read_text(encoding='ascii').splitlines():
            columns = line.split()
            states[int(columns[0])] = int(columns[1])
        self.assertIn(379, states)
        self.assertIn(380, states)
        self.assertGreaterEqual(
            states[380], states[379],
            f'APU music timeline jumped backwards across the handoff: {states[379]} -> {states[380]}')


if __name__ == '__main__':
    unittest.main()
