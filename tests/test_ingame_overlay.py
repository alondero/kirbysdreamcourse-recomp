import re
import tempfile
import unittest

from tests.native import NativeTest, ROOT
from tests.real_game import RealGame

WINDOW = ('src/window_ui.c', 'src/window_screens.c', 'src/input_glyphs.c', 'src/editor_canvas.c')


class IngameOverlayTest(NativeTest):
    def test_every_control(self):
        ui = self.launcher_ui()
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(
                directory, 'ingame_overlay_test', 'src/ingame_overlay.c', *WINDOW, 'src/launcher_settings.c',
                'src/kdc_config.c', 'src/course_pack.c', 'src/hd_pack.c', ui / 'src/common/sha256.c',
                'runner/sha256.c', includes=[ui / 'src'], flags=['-O1'], jobs=3)
            self.execute(executable, cwd=directory)

    def test_the_window_stays(self):
        """The menu may not hide the window or make a new one: the picture must stay behind it."""
        for name in ('window_host', 'window_screens', 'window_ui', 'ingame_overlay'):
            source = (ROOT / f'src/{name}.c').read_text(encoding='utf-8')
            self.assertIsNone(re.search(r'SDL_(Hide|Destroy|Create)Window|SDL_GL_CreateContext', source), name)


class IngameOverlayGameTest(RealGame):
    def test_the_frozen_game_goes_on_as_if_nothing_happened(self):
        shoot = [(601, 'a'), (661, 'a'), (691, 'a'), (754, 'a')]
        menu = ['500 menu', '+3 next', '+8 down', '+10 right', '+14 shot', '+16 left', '+22 next', '+26 left',
                '+30 left', '+40 previous', '+44 previous', '+52 shot', '+60 back']
        runs = [dict(frames=900, hole='normal:1:1', press=shoot, memory=899),
                dict(frames=900, hole='normal:1:1', press=shoot, memory=899, screen=menu)]
        plain, opened = self.play_all(runs)
        self.assert_same_game(plain, opened)
        settings = (opened.folder / 'kdc-settings.ini').read_text(encoding='utf-8')
        self.assertIn('version = 1', settings)
        self.assertRegex((opened.folder / 'config.ini').read_text(), r'Volume\s*=\s*\d+')
        # The drawer is there, and the course beside it is not black.
        width, height, pixels = opened.shot('screen_0014.ppm')
        self.assertEqual((width, height), (1280, 720))
        middle = pixels[3 * (360 * width + 700):3 * (360 * width + 1000)]
        self.assertGreater(sum(middle) / len(middle), 30)


if __name__ == '__main__':
    unittest.main()
