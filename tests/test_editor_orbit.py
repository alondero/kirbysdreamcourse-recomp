import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


class EditorOrbitTest(unittest.TestCase):
    def test_editor_orbit_picking_rotation_and_zoom(self):
        root = Path(__file__).resolve().parents[1]
        framework = Path(os.environ.get('SNESRECOMP_ROOT', root / 'local/guarded-framework'))
        compiler = shutil.which('gcc')
        if not compiler or not (framework / 'runner/src/cpu_state.h').is_file():
            self.skipTest('Requires GCC and pinned framework (SNESRECOMP_ROOT)')
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / 'editor_orbit_test.exe'
            build = subprocess.run([
                compiler, '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Wextra', '-Werror',
                '-I', str(root / 'src'), '-I', str(framework / 'runner/src'),
                str(root / 'tests/editor_orbit_test.c'), str(root / 'src/editor_orbit.c'),
                str(root / 'src/editor_map.c'), str(root / 'src/editor_view.c'), str(root / 'src/editor_canvas.c'),
                str(root / 'src/hole_editor.c'), str(root / 'src/course_camera.c'),
                str(root / 'src/course_geometry.c'), str(root / 'src/course_terrain.c'),
                str(root / 'src/course_pack.c'),
                str(root / 'src/hd_image.c'), str(root / 'src/hd_scaler.c'),
                str(root / 'src/host_parallel.c'), str(framework / 'runner/src/host_paths.c'),
                str(framework / 'runner/src/sha256.c'),
                '-lm', '-lpthread', '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == '__main__':
    unittest.main()
