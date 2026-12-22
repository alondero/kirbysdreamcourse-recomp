import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


USA_SHA256 = '0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b'


class DecompSpriteQueueTest(unittest.TestCase):
    def test_original_65816_oracle_matches_replacement_abi(self):
        root = Path(__file__).resolve().parents[1]
        compiler = shutil.which('gcc')
        framework = Path(os.environ.get('SNESRECOMP_ROOT', root / 'local/guarded-framework'))
        rom = Path(os.environ.get('KDC_DECOMP_ROM', root / "Kirby's Dream Course (USA).sfc"))
        if compiler is None or not (framework / 'runner/src/snes/interp816.c').is_file():
            self.skipTest('Requires GCC and the patched pinned framework')
        if not rom.is_file():
            self.skipTest('Requires the verified local USA ROM')
        data = rom.read_bytes()
        if len(data) != 1024 * 1024 or hashlib.sha256(data).hexdigest() != USA_SHA256:
            self.skipTest('Requires the verified 1 MiB headerless USA ROM')

        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / 'decomp_sprite_queue_test.exe'
            compile_result = subprocess.run([
                compiler, '-std=c11', '-O2', '-Wall', '-Wextra',
                '-I', str(root / 'src'),
                '-I', str(framework / 'runner/src'),
                '-I', str(framework / 'runner/src/snes'),
                str(root / 'tests/decomp_sprite_queue_test.c'),
                str(root / 'src/decomp_sprite_queue.c'),
                str(root / 'src/decomp_guest.c'),
                str(framework / 'runner/src/snes/interp816.c'),
                '-o', str(executable),
            ], capture_output=True, text=True)
            self.assertEqual(compile_result.returncode, 0,
                             compile_result.stdout + compile_result.stderr)
            result = subprocess.run([str(executable), str(rom)],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == '__main__':
    unittest.main()
