import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


class PortraitLayoutTest(unittest.TestCase):
    def test_portrait_viewport_and_controls_split(self):
        root = Path(__file__).resolve().parents[1]
        framework = Path(os.environ.get('SNESRECOMP_ROOT', root / 'local/guarded-framework'))
        compiler = shutil.which('gcc')
        if not compiler or not (framework / 'runner/src/desktop/display_aspect.h').is_file():
            self.skipTest('Requires GCC and pinned framework (SNESRECOMP_ROOT)')
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / ('portrait_layout_test.exe' if os.name == 'nt' else 'portrait_layout_test')
            build = subprocess.run([
                compiler, '-std=c11', '-Wall', '-Wextra', '-Werror',
                '-I', str(root / 'src'), '-I', str(framework / 'runner/src'),
                '-I', str(framework / 'runner/src/desktop'),
                str(root / 'tests/portrait_layout_test.c'), str(root / 'src/portrait_layout.c'),
                '-lm', '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == '__main__':
    unittest.main()
