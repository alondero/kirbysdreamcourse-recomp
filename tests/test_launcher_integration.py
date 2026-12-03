import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
FRAMEWORK = Path(os.environ.get('SNESRECOMP_ROOT', ROOT / 'local/guarded-framework'))


class LauncherIntegrationTest(unittest.TestCase):
    def compile_host_test(self, directory):
        compiler = shutil.which('gcc') or shutil.which('cc') or shutil.which('clang')
        source = FRAMEWORK / 'runner/src'
        if compiler is None or not (source / 'host_args.c').is_file():
            self.skipTest('Requires a C compiler and the patched framework; run tools/setup.py --framework-only')
        executable = Path(directory) / ('host_launcher_integration_test.exe' if os.name == 'nt' else 'host_launcher_integration_test')
        result = subprocess.run(
            [compiler, '-std=gnu11', '-O1', '-UNDEBUG', '-Wall', '-Wextra', '-Werror',
             '-I', str(source), str(ROOT / 'tests/host_launcher_integration_test.c'),
             str(source / 'host_args.c'), str(source / 'host_paths.c'),
             str(source / 'snes/tier2_capture.c'), str(source / 'sha256.c'),
             '-o', str(executable)],
            capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return executable

    def test_frontend_command_line_contract(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.compile_host_test(directory)
            result = subprocess.run([str(executable)], cwd=directory, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == '__main__':
    unittest.main()
