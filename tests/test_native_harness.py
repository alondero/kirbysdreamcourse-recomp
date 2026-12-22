"""Keeps compiler calls and skip decisions in tests/native.py."""
import os
from pathlib import Path
import re
import tempfile
import unittest
from unittest import mock

from tests import native
from tests.native import ROOT, NativeTest


class HarnessIsTheOnlyCompilerTest(unittest.TestCase):
    # The SDL fixture relinks objects from a finished game build with its flags.
    RELINKS_A_GAME_BUILD = {'test_course_camera_sdl.py'}

    def test_no_test_calls_a_compiler_itself(self):
        call = re.compile(r'''which\(\s*['"](?:cc|gcc|g\+\+|clang)['"]|['"]-std=''')
        found = [path.name for path in sorted((ROOT / 'tests').glob('test_*.py'))
                 if path.name not in {Path(__file__).name, *self.RELINKS_A_GAME_BUILD}
                 and call.search(path.read_text(encoding='utf-8'))]
        self.assertEqual(found, [], 'use NativeTest.build or run_fixture from tests/native.py')

    def test_fixtures_use_the_dialect_of_the_game_build(self):
        # CMake adds the GNU extensions unless CMAKE_C_EXTENSIONS is turned off.
        cmake = (ROOT / 'CMakeLists.txt').read_text(encoding='utf-8')
        self.assertIn('set(CMAKE_C_STANDARD 11)', cmake)
        self.assertNotIn('CMAKE_C_EXTENSIONS', cmake)
        self.assertIn("'-std=gnu11'", (ROOT / 'tests/native.py').read_text(encoding='utf-8'))


class RequirementsTest(NativeTest):
    def outcome(self, action, **environment):
        with mock.patch.dict(os.environ, environment):
            try:
                action()
            except unittest.SkipTest:
                return 'skipped'
            except self.failureException:
                return 'failed'
        return 'ran'

    def test_missing_framework_fails_where_it_is_required(self):
        with tempfile.TemporaryDirectory() as empty, mock.patch.object(native, 'FRAMEWORK', Path(empty)):
            self.assertEqual(self.outcome(self.framework, KDC_REQUIRE_NATIVE=''), 'skipped')
            self.assertEqual(self.outcome(self.framework, KDC_REQUIRE_NATIVE='1'), 'failed')

    def test_naming_a_missing_or_wrong_input_fails(self):
        self.assertEqual(self.outcome(self.usa_rom, KDC_USA_ROM='missing.sfc'), 'failed')
        self.assertEqual(self.outcome(self.usa_rom, KDC_USA_ROM='README.md'), 'failed')
        self.assertEqual(self.outcome(self.launcher_ui, KDC_HOST_BUILD='missing'), 'failed')


if __name__ == '__main__':
    unittest.main()
