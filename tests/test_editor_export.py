import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class EditorExportTest(unittest.TestCase):
    def test_hal_compress_and_course_ips_bytes(self):
        root = Path(__file__).resolve().parents[1]
        compiler = shutil.which('gcc')
        if not compiler:
            self.skipTest('Requires GCC')
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / 'editor_export_test.exe'
            build = subprocess.run([
                compiler, '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Wextra', '-Werror',
                '-I', str(root / 'src'), '-I', str(root / 'tests/include'),
                str(root / 'tests/editor_export_test.c'),
                str(root / 'src/editor_export.c'), str(root / 'src/course_pack.c'),
                str(root / 'src/hole_editor.c'), str(root / 'src/editor_map.c'),
                '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=15)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == '__main__':
    unittest.main()
