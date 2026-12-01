from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class RegionalScenesTest(unittest.TestCase):
    def test_borrowed_title_start_restores_cached_scene_without_hidden_preroll(self):
        root = Path(__file__).resolve().parents[1]
        framework = Path(__import__('os').environ.get('SNESRECOMP_ROOT', root / 'local/guarded-framework'))
        compiler = shutil.which('gcc')
        if not compiler or not (framework / 'runner/src/cpu_state.h').is_file():
            self.skipTest('Requires GCC and pinned framework (SNESRECOMP_ROOT)')
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / 'regional_scenes_test.exe'
            identity = Path(directory) / 'identity'
            identity.mkdir()
            (identity / 'snesrecomp_rom_identity.h').write_text(
                "#define SNESRECOMP_ROM_FILE \"Kirby's Dream Course (USA).sfc\"\n",
                encoding='ascii')
            build = subprocess.run([
                compiler, '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Wextra', '-Werror',
                '-I', str(identity), '-I', str(root / 'src'), '-I', str(framework / 'runner/src'), '-I', str(framework / 'runner/src/desktop'),
                str(root / 'tests/regional_scenes_test.c'),
                '-lm', '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
