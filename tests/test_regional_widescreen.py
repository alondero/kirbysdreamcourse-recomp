import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(os.environ.get('KDC_TEST_JAPAN_ROM'),
                     'Set KDC_TEST_JAPAN_ROM to the supported Kirby Bowl ROM')
class RegionalWidescreenTest(unittest.TestCase):
    def check_scene(self, scenario_name, options, **overrides):
        scenario = json.loads((ROOT / 'scenarios' / scenario_name).read_text(encoding='utf-8'))
        scenario.update(overrides)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'scene.json'

            def capture(wide):
                scenario.update(widescreen=wide, preferences={
                    'kdc-settings.ini': 'version = 1\nwidescreen_ratio = 16:9\n'})
                path.write_text(json.dumps(scenario), encoding='utf-8')
                run = subprocess.run([sys.executable, str(ROOT / 'tools/run_game_scenario.py'),
                                      str(path), *options], cwd=ROOT, capture_output=True,
                                     text=True, timeout=180)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                output = Path(run.stdout.splitlines()[0])
                result = json.loads((output / 'result.json').read_text(encoding='utf-8'))
                pixels = (output / 'screenshot.ppm').read_bytes().split(b'\n', 3)[3]
                return result, pixels

            wide, pixels = capture(True)
            self.assertEqual(wide['screenshot']['dimensions'], [342, 224])
            native, center = capture(False)
            self.assertEqual(native['screenshot']['dimensions'], [256, 224])
            self.assertEqual(wide['final_wram_sha256'], native['final_wram_sha256'])
            rows = [pixels[i:i + 342 * 3] for i in range(0, len(pixels), 342 * 3)]
            self.assertTrue(b''.join(row[43 * 3:299 * 3] for row in rows) == center,
                            'widescreen changed pixels inside the native field')
            for side in (slice(0, 43 * 3), slice(299 * 3, None)):
                margin = b''.join(row[side] for row in rows)
                colors = {margin[i:i + 3] for i in range(0, len(margin), 3)}
                self.assertGreater(len(colors), 1, 'widescreen margin lacks scenery')
                self.assertNotIn(bytes(3), colors, 'widescreen margin has a black backdrop')

    def test_japanese_story_borrowed_by_usa(self):
        self.check_scene('regional-intro.json', [
            '--companion-rom', os.environ['KDC_TEST_JAPAN_ROM'],
            '--title-region', 'usa', '--intro-region', 'japan'])

    def test_mode_menu_after_usa_title_hands_off_to_japan(self):
        self.check_scene('regional-title-to-japan.json', [
            '--rom', os.environ['KDC_TEST_JAPAN_ROM'],
            '--companion-rom', str(ROOT / "Kirby's Dream Course (USA).sfc"),
            '--title-region', 'usa'])

    def test_japanese_mode_menu_extends_the_stars_and_backdrop(self):
        self.check_scene('regional-title-to-japan.json',
                         ['--rom', os.environ['KDC_TEST_JAPAN_ROM']],
                         checks=[dict(label='Title timer stopped for the mode menu',
                                      frame=719, offset='0xea84', min=1100, max=1120)])
