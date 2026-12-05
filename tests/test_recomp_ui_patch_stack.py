import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GIT = shutil.which('git')


def cmake_executable():
    if os.name != 'nt':
        return shutil.which('cmake')
    shell = shutil.which('pwsh') or shutil.which('powershell')
    if not shell:
        return None
    script = (
        f". '{(ROOT / 'tools/find_native_cmake.ps1').as_posix()}'; "
        "try { Find-NativeCMake } catch { exit 1 }")
    result = subprocess.run([shell, '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command', script],
                            capture_output=True, text=True)
    if result.returncode != 0:
        return None
    lines = [line.strip() for line in result.stdout.splitlines() if line.strip()]
    return lines[-1] if lines else None


CMAKE = cmake_executable()


def run(command, cwd=None):
    return subprocess.run(command, cwd=cwd, capture_output=True, text=True)


def git(repo, *args, check=True):
    result = run([GIT, *args], cwd=repo)
    if check and result.returncode != 0:
        raise AssertionError(f"git {' '.join(args)} failed: {result.stderr}")
    return result


@unittest.skipUnless(GIT and CMAKE, 'git and cmake are required for the patch-stack fixture')
class RecompUiPatchStackTest(unittest.TestCase):
    def test_a_previously_patched_managed_checkout_is_reusable(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            git(root, 'init', '-q')
            repo = root / 'upstream'
            repo.mkdir()
            git(repo, 'init', '-q')
            git(repo, 'config', 'core.autocrlf', 'false')
            (repo / 'a.txt').write_text('alpha\nbeta\ngamma\ndelta\nepsilon\n')
            git(repo, 'add', 'a.txt')
            git(repo, '-c', 'user.name=Test', '-c', 'user.email=test@example.com',
                'commit', '-qm', 'base')
            revision = git(repo, 'rev-parse', 'HEAD').stdout.strip()

            (repo / 'a.txt').write_text('alpha\nbeta\nbeta-one\ngamma\ndelta\nepsilon\n')
            patch1 = root / 'one.patch'
            patch1.write_text(git(repo, 'diff').stdout)
            git(repo, 'add', 'a.txt')
            git(repo, '-c', 'user.name=Test', '-c', 'user.email=test@example.com',
                'commit', '-qm', 'first patch')

            final_text = 'alpha\nalpha-two\nbeta\nbeta-one\ngamma\ndelta\nepsilon\n'
            (repo / 'a.txt').write_text(final_text)
            patch2 = root / 'two.patch'
            patch2.write_text(git(repo, 'diff').stdout)

            git(repo, 'reset', '--hard', '-q', revision)
            git(repo, 'apply', str(patch1))
            git(repo, 'apply', str(patch2))
            self.assertEqual((repo / 'a.txt').read_text(), final_text)
            self.assertEqual(git(repo, 'rev-parse', 'HEAD').stdout.strip(), revision)

            output = root / 'prepared'
            result_path = root / 'prepared-path.txt'
            driver = root / 'run.cmake'
            patches = ';'.join((patch1.as_posix(), patch2.as_posix()))
            driver.write_text(
                f'include("{(ROOT / "tools/recomp_ui_patch.cmake").as_posix()}")\n'
                'kdc_prepare_recomp_ui(PREPARED\n'
                f'    SOURCE_DIR "{repo.as_posix()}"\n'
                f'    REVISION "{revision}"\n'
                f'    OUTPUT_ROOT "{output.as_posix()}"\n'
                f'    PATCHES "{patches}")\n'
                f'file(WRITE "{result_path.as_posix()}" "${{PREPARED}}")\n')
            for attempt in range(2):
                result = run([CMAKE, '-P', str(driver)])
                self.assertEqual(result.returncode, 0,
                                 f'attempt {attempt + 1} failed:\n{result.stderr}')
                prepared = Path(result_path.read_text())
                self.assertNotEqual(prepared.resolve(), repo.resolve())
                self.assertEqual((prepared / 'a.txt').read_text(), final_text)

            supplied_output = root / 'supplied-prepared'
            supplied_result_path = root / 'supplied-prepared-path.txt'
            supplied_driver = root / 'run-supplied.cmake'
            supplied_driver.write_text(
                f'include("{(ROOT / "tools/recomp_ui_patch.cmake").as_posix()}")\n'
                'kdc_prepare_recomp_ui(PREPARED\n'
                '    USE_WORKING_TREE\n'
                f'    SOURCE_DIR "{repo.as_posix()}"\n'
                f'    REVISION "{revision}"\n'
                f'    OUTPUT_ROOT "{supplied_output.as_posix()}"\n'
                f'    PATCHES "{patches}")\n'
                f'file(WRITE "{supplied_result_path.as_posix()}" "${{PREPARED}}")\n')
            result = run([CMAKE, '-P', str(supplied_driver)])
            self.assertEqual(result.returncode, 0, result.stderr)
            supplied = Path(supplied_result_path.read_text())
            self.assertEqual((supplied / 'a.txt').read_text(), final_text)


if __name__ == '__main__':
    unittest.main()
