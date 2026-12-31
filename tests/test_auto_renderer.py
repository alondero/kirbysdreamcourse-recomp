"""Which presenter the renderer choice Auto takes. Needs a ROM, a display and OpenGL 3.3."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(os.environ.get('KDC_TEST_RENDERER') == '1',
                     'set KDC_TEST_RENDERER=1 and KDC_RENDERER_EXECUTABLE for the renderer check')
class AutoRendererTest(unittest.TestCase):
    def presenter(self, config, preset, **environment):
        executable = Path(os.environ['KDC_RENDERER_EXECUTABLE']).resolve()
        with tempfile.TemporaryDirectory(prefix='renderer-', dir=ROOT / 'local') as directory:
            case = Path(directory)
            game = case / executable.name
            shutil.copy2(executable, game)
            for library in executable.parent.glob('*.dll'):
                shutil.copy2(library, case)
            (case / 'config.ini').write_text(
                f'[General]\nAutosave=0\n[Graphics]\n{config}\n[Sound]\nEnableAudio=0\n')
            env = {key: value for key, value in os.environ.items()
                   if not key.startswith(('SNESRECOMP_', 'KDC_'))}
            env.update(SDL_AUDIODRIVER='dummy', SNESRECOMP_RUN_FRAMES='3', **environment)
            rom = Path(os.environ.get('KDC_RENDERER_ROM', ROOT / "Kirby's Dream Course (USA).sfc")).resolve()
            result = subprocess.run([game, '--no-launcher', '--rom', rom, '--preset', preset], cwd=case, env=env,
                                    capture_output=True, text=True, errors='replace', timeout=100)
            self.assertEqual(result.returncode, 0, result.stderr)
            return result.stderr.split('renderer initialized: ')[1].split()[0]

    def test_auto_takes_opengl_for_what_only_it_draws(self):
        # The host of this test may have no graphics card.
        card = {'SNESRECOMP_OPENGL_SOFTWARE': '1'}
        for config, preset, expected in (
                ('Renderer=auto', 'modern', 'opengl'), ('OutputMethod=SDL', 'modern', 'opengl'),
                ('Renderer=auto', 'classic', 'sdl'), ('Renderer=software', 'modern', 'sdl-software')):
            with self.subTest(config=config, preset=preset):
                self.assertEqual(self.presenter(config, preset, **card), expected)

    def test_auto_does_without_opengl(self):
        self.assertEqual(self.presenter('Renderer=auto', 'modern', SDL_VIDEODRIVER='dummy'), 'sdl')


if __name__ == '__main__':
    unittest.main()
