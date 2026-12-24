from pathlib import Path
import sys
import unittest

from tests.native import NativeTest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import build_offscreen_names  # noqa: E402


class OffscreenTest(NativeTest):
    def test_written_headers_are_current(self):
        for path, text in build_offscreen_names.build().items():
            self.assertEqual((ROOT / path).read_text(encoding='utf-8'), text,
                             'run python tools/build_offscreen_names.py')

    def test_console_runs_programs_apart_from_the_game(self):
        units = [f'src/decomp_{unit}.c' for unit in build_offscreen_names.units()]
        self.run_fixture('offscreen_test', 'src/offscreen.c', 'src/cpu_seat.c', *units, 'runner/snes/interp816.c',
                         flags=['-DKDC_OFFSCREEN', '-Wno-implicit-fallthrough'], includes=['runner/snes'], jobs=4)


if __name__ == '__main__':
    unittest.main()
