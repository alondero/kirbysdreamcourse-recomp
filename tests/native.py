"""The one way tests compile and run C.

    class MyTest(NativeTest):
        def test_it(self):
            self.run_fixture('my_test', 'src/thing.c', 'runner/sha256.c')

`runner/` names the patched framework's runner/src. Fixtures use the game's own
dialect, so a file that builds for the game builds here on every platform.

A missing compiler or framework skips; with KDC_REQUIRE_NATIVE=1 (CI) it fails.
KDC_USA_ROM names the verified ROM and KDC_HOST_BUILD a game build directory.
Both are optional, but naming one that is missing or wrong fails.
"""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
FRAMEWORK = Path(os.environ.get('SNESRECOMP_ROOT', ROOT / 'local/guarded-framework'))
USA_ROM = "Kirby's Dream Course (USA).sfc"
USA_SHA256 = '0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b'


class NativeTest(unittest.TestCase):
    def unavailable(self, reason):
        if os.environ.get('KDC_REQUIRE_NATIVE') == '1':
            self.fail(f'KDC_REQUIRE_NATIVE=1 but: {reason}')
        self.skipTest(reason)

    def framework(self):
        if not (FRAMEWORK / 'runner/src/snes/ppu.h').is_file():
            self.unavailable('Requires the framework: python tools/setup.py --framework-only')
        return FRAMEWORK

    def host_build(self):
        """The directory of a finished game build, with or without a ROM."""
        named = os.environ.get('KDC_HOST_BUILD')
        for build in [named] if named else ['local/guarded-build', 'local/romfree-build']:
            if (ROOT / build / 'CMakeCache.txt').is_file():
                return ROOT / build
        if named:
            self.fail(f'KDC_HOST_BUILD is not a game build: {named}')
        self.skipTest('Requires a game build: python tools/setup.py --rom-free')

    def launcher_ui(self):
        """The patched launcher source that a game build prepared."""
        build = self.host_build()
        cache = (build / 'CMakeCache.txt').read_text(errors='replace')
        match = re.search(r'^RECOMP_UI_ROOT:PATH=(.+)$', cache, re.M)
        self.assertTrue(match and (Path(match[1]) / 'src/recomp_launcher.h').is_file(),
                        f'{build} has no prepared launcher')
        return Path(match[1])

    def run_gl_fixture(self, target, *arguments, **options):
        """Build one of the game build's OpenGL fixtures and run it. Linux runs it on a hidden
        X server when there is no display; elsewhere KDC_TEST_GL=1 says that OpenGL works."""
        display = []
        if os.name == 'nt' or os.uname().sysname != 'Linux':
            if os.environ.get('KDC_TEST_GL') != '1':
                self.skipTest('Set KDC_TEST_GL=1 where OpenGL 4 is available')
        elif not os.environ.get('DISPLAY'):
            if not shutil.which('xvfb-run'):
                self.skipTest('Requires a display or xvfb-run')
            display = ['xvfb-run', '-a']
        build = self.host_build()
        made = subprocess.run(['cmake', '--build', str(build), '--target', target],
                              capture_output=True, text=True, errors='replace', timeout=600)
        self.assertEqual(made.returncode, 0, made.stdout + made.stderr)
        executable = build / (target + ('.exe' if os.name == 'nt' else ''))
        result = subprocess.run([*display, str(executable), *map(str, arguments)], capture_output=True,
                                text=True, errors='replace', cwd=ROOT, timeout=300, **options)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        output = result.stdout + result.stderr      # xvfb-run makes one of the two
        self.assertNotRegex(output, r'(?i)shader:|program:|while (compiling|linking)|expecting|unknown key|warning')
        return output

    def usa_rom(self):
        """The verified ROM, for tests that execute original code."""
        named = os.environ.get('KDC_USA_ROM')
        rom = ROOT / (named or USA_ROM)
        if not named and not rom.is_file():
            self.skipTest('Set KDC_USA_ROM to the verified USA ROM')
        self.assertTrue(rom.is_file(), f'KDC_USA_ROM does not exist: {rom}')
        self.assertEqual(hashlib.sha256(rom.read_bytes()).hexdigest(), USA_SHA256,
                         f'{rom} is not the supported headerless USA ROM')
        return rom

    def build(self, directory, test, *sources, framework=True, strict=True,
              flags=(), includes=(), libraries=(), jobs=1):
        """Compile tests/<test>.c, or a Path, with the sources. `strict=False` is only for
        framework C and oracles, which are not warning-clean everywhere. With `jobs`, that
        many files compile at once."""
        compiler = shutil.which(os.environ.get('CC') or 'gcc')
        if not compiler:
            self.unavailable('Requires GCC')
        paths = [ROOT / 'src']
        if framework:
            paths.append(self.framework() / 'runner/src')

        def locate(name):
            if str(name).startswith('runner/'):
                return self.framework() / 'runner/src' / str(name)[len('runner/'):]
            return ROOT / name

        executable = Path(directory).resolve() / f'{Path(test).stem}.exe'
        main = test if isinstance(test, Path) else f'tests/{test}.c'
        command = [compiler, '-std=gnu11']
        if os.name == 'nt':
            command.append('-D__USE_MINGW_ANSI_STDIO=1')
        if strict:
            command += ['-Wall', '-Wextra', '-Werror']
        command += flags
        for path in [*map(locate, includes), *paths]:
            command += ['-I', str(path)]
        inputs = [str(locate(name)) for name in (main, *sources)]

        def run(*arguments):
            return subprocess.run([*command, *arguments], capture_output=True, text=True,
                                  errors='replace', timeout=300)

        if jobs > 1:
            objects = [f'{executable}.{number}.o' for number in range(len(inputs))]
            with ThreadPoolExecutor(jobs) as pool:
                compiled = list(pool.map(lambda pair: run('-c', pair[0], '-o', pair[1]),
                                         zip(inputs, objects)))
            for result in compiled:
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            inputs = objects
        result = run(*inputs, *libraries, '-lm', '-lpthread', '-o', str(executable))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return executable

    def execute(self, executable, *arguments, **options):
        options.setdefault('timeout', 300)
        result = subprocess.run([str(executable), *map(str, arguments)],
                                capture_output=True, text=True, errors='replace', **options)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result

    def run_fixture(self, test, *sources, arguments=(), **options):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, test, *sources, **options)
            return self.execute(executable, *arguments)
