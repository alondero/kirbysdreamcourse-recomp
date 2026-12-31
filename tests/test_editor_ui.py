from pathlib import Path
import subprocess
import tempfile
import unittest

from tests.native import NativeTest

SOURCES = [f'src/{name}.c' for name in '''editor_ui course_share_code editor_course editor_parts editor_canvas editor_view editor_orbit editor_map
editor_export hole_editor hole_import course_pack kdc_config course_camera course_geometry course_terrain
hd_image hd_scaler hd_pack host_parallel'''.split()]
FRAMEWORK_SOURCES = ['runner/host_paths.c', 'runner/sha256.c', 'runner/snes_overlay_draw.c']


class EditorUiTest(NativeTest):
    def test_using_the_editor(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as directory:
            home = Path(directory)
            exe = self.build(home, 'editor_ui_test', *SOURCES, *FRAMEWORK_SOURCES,
                             flags=['-O1', '-g'])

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
            self.assertEqual([p.name for p in caller.iterdir()], ['kdc-settings.ini'])
            self.assertIn('extra_courses = on\n', (caller / 'kdc-settings.ini').read_text())
            self.assertEqual(len(list(courses.iterdir())), 2)
            self.assertFalse(list(home.rglob('*.tmp')))


if __name__ == '__main__':
    unittest.main()
