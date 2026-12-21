import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

SOURCES = '''editor_ui editor_course editor_parts editor_canvas editor_view editor_orbit editor_map
editor_export hole_editor hole_import course_pack course_camera course_geometry course_terrain
hd_image hd_scaler hd_pack host_parallel'''.split()


class EditorUiTest(unittest.TestCase):
    def test_using_the_editor(self):
        root = Path(__file__).resolve().parents[1]
        compiler = shutil.which('gcc')
        framework = Path(os.environ.get('SNESRECOMP_ROOT', root / 'local/guarded-framework'))
        if not compiler or not (framework / 'runner/src/sha256.h').is_file():
            self.skipTest('Requires GCC and pinned framework (SNESRECOMP_ROOT)')
        with tempfile.TemporaryDirectory() as directory:
            home = Path(directory)
            exe = home / 'editor_ui_test.exe'
            build = subprocess.run([
                compiler, '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Wextra', '-Werror', '-O1', '-g',
                '-I', str(root / 'src'), '-I', str(framework / 'runner/src'),
                str(root / 'tests/editor_ui_test.c'),
                *(str(root / f'src/{name}.c') for name in SOURCES),
                *(str(framework / f'runner/src/{name}.c')
                  for name in ('host_paths', 'sha256', 'snes_overlay_draw')),
                '-lm', '-lpthread', '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)

            shared = (root / 'examples/two-enemies/hole-01.kdchole').read_bytes()
            (home / 'hole-02.kdchole').write_bytes(shared)
            old = bytearray(8 + 40 * 40 * 4)
            old[:8] = b'KDCH\x02\x28\x28\x00'
            for cell, obj in ((0, 12), (1, 0x40), (2, 0x41)):
                old[8 + cell * 4:12 + cell * 4] = bytes((1, 0, obj, 0))
            (home / 'hole-03.kdchole').write_bytes(old)
            courses, caller = home / 'courses', home / 'caller'
            courses.mkdir()
            caller.mkdir()

            result = subprocess.run([str(exe), str(courses)], cwd=caller,
                                    capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            # Earlier files are read, never changed.
            self.assertEqual((home / 'hole-02.kdchole').read_bytes(), shared)
            self.assertEqual((home / 'hole-03.kdchole').read_bytes(), bytes(old))
            # Adding a course to the game switches extra courses on.
            self.assertEqual([p.name for p in caller.iterdir()], ['kdc-courses.cfg'])
            self.assertEqual(len(list(courses.glob('*.ips'))), 1)
            self.assertFalse(list(home.rglob('*.tmp')))


if __name__ == '__main__':
    unittest.main()
