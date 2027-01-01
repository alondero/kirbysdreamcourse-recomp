from ctypes.util import find_library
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
                directory, 'ingame_overlay_test', 'src/ingame_overlay.c', 'src/look_offer.c', *WINDOW, 'src/launcher_settings.c',
                'src/kdc_config.c', 'src/course_pack.c', 'src/hd_pack.c', ui / 'src/common/sha256.c',
                'runner/sha256.c', includes=[ui / 'src'], flags=['-O1'], jobs=3)
            self.execute(executable, cwd=directory)

    def test_the_window_stays(self):
        """The menu may not hide the window or make a new one: the picture must stay behind it."""
        for name in ('window_host', 'window_screens', 'window_ui', 'ingame_overlay', 'look_offer'):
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

    def test_widescreen_waits_for_the_next_frame(self):
        """The frozen picture has the width it was drawn in, whatever the row says."""
        to_the_row = ['+3 next', *(f'+{6 + 2 * i} down' for i in range(5))]
        for gl in (False, True):
            with self.subTest(gl=gl):
                played = self.play(420, hole='normal:1:1', gl=gl, shots=419, screen=[
                    '400 menu', *to_the_row, '+20 shot', '+22 right', '+40 shot', '+50 back'])
                before, after = (played.shot(f'screen_{at:04d}.ppm') for at in (20, 40))
                # The right edge of the 4:3 picture, clear of the drawer: bars beside it stay.
                width, height = before[:2]
                for y in range(0, height, 40):
                    row = slice(3 * (y * width + 500), 3 * (y * width + width))
                    self.assertEqual(before[2][row], after[2][row])
                self.assertRegex((played.folder / 'config.ini').read_text(), r'Widescreen\s*=\s*1')

    def started_again(self, lines, **settings):
        """The log of a game on SDL and of the one that it starts in its place, which a display
        that closes with the first one would take along."""
        menu = self.play(700, hole='normal:1:1', screen=lines, settings={'orbit_camera': 'on', **settings},
                         renderer='auto', gl=True, follow='resume state loaded')
        self.assertRegex(menu.log, r'(?s)renderer initialized: sdl.*restarting from this moment.*'
                                   r'renderer initialized: opengl.*resume state loaded')
        return (menu.folder / 'kdc-settings.ini').read_text(encoding='utf-8')

    def test_the_menu_restarts_for_what_sdl_cannot_draw(self):
        # Picture, then Preset (the first row) from Custom round to Modern.
        settings = self.started_again(['300 menu', '+3 next', '+8 left', '+20 back'])
        self.assertIn('preset = modern\n', settings)

    def test_the_offer_restarts_into_the_new_look(self):
        settings = self.started_again(['300 offer', '+300 confirm'], casual_mode='on')
        for line in ('look_offered = on', 'props_3d = on', 'casual_mode = on'):
            self.assertIn(line + '\n', settings)

    def test_one_option_is_enough(self):
        # Lighting on the Picture page, alone: what it needs is on already.
        down = [f'+{6 + 2 * i} down' for i in range(8)]
        settings = self.started_again(['300 menu', '+3 next', *down, '+30 right', '+40 back'], hd_textures='on')
        self.assertIn('props_3d = off\n', settings)
        self.assertNotIn('lighting = off\n', settings)

    @unittest.skipUnless(find_library('Xtst'), 'needs libXtst to press a key')
    def test_what_was_chosen_in_the_menu_comes_before_the_restart(self):
        for row, sure, happens in ((7, 1, r'save-state browser OPEN.*save-state browser CLOSED'),
                                   (8, 1, r'rewind filmstrip OPEN.*rewind filmstrip CLOSED'),
                                   (10, 2, r'console reset')):
            with self.subTest(happens):
                down = [f'+{16 + 2 * i} down' for i in range(row)]
                played = self.play(
                    700, hole='normal:1:1', renderer='auto', gl=True, follow='resume state loaded', escape=sure == 1,
                    settings={'orbit_camera': 'on'},
                    screen=['300 menu', '+3 next', '+8 left', '+12 previous', *down, '+50 confirm',
                            *(['+60 confirm'] if sure == 2 else [])])
                self.assertRegex(played.log, '(?s)' + happens + r'.*restarting from this moment.*'
                                 r'renderer initialized: opengl.*resume state loaded')

    def test_settings_that_cannot_be_saved(self):
        """No restart into the old ones, and no blame for the graphics card."""
        played = self.play(400, hole='normal:1:1', renderer='auto', gl=True, files={'kdc-settings.ini/in-the-way': b''},
                           screen=['300 menu', '+3 next', '+8 left', '+20 back'])
        self.assertIn('Settings: could not be saved', played.log)
        self.assertNotIn('cannot draw all', played.log)
        self.assertNotIn('restarting', played.log)
        # A renderer chosen by hand is kept, and that is said.
        played = self.play(400, hole='normal:1:1', renderer='software', gl=True,
                           screen=['300 menu', '+3 next', '+8 left', '+20 back'])
        self.assertIn('cannot draw all', played.log)
        self.assertNotIn('restarting', played.log)

    def test_no_restart_without_need(self):
        plain = dict(hole='normal:1:1', renderer='auto', gl=True)
        kept, sound = self.play_all([
            dict(plain, frames=400, screen=['300 offer', '+300 shot', '+310 down', '+320 confirm']),
            dict(plain, frames=400, screen=['300 menu', '+3 previous', '+6 previous', '+9 right', '+20 back'])])
        for played in (kept, sound):
            self.assertNotIn('restarting', played.log)
            self.assertEqual(played.log.count('renderer initialized: '), 1)
        settings = (kept.folder / 'kdc-settings.ini').read_text(encoding='utf-8')
        self.assertIn('look_offered = on\n', settings)
        self.assertIn('props_3d = off\n', settings)

    def test_android_back_closes_what_is_open(self):
        """Back and the touch Menu button arrive as SDL's Menu key. If a screen ignores it, the
        frozen game never reaches its last frame."""
        screens = ('menu', 'photo')
        runs = [dict(frames=760, hole='normal:1:1', memory=759, screen=[f'700 {screen}', '+12 shot', '+20 key Menu'])
                for screen in screens]
        for screen, played in zip(screens, self.play_all(runs)):
            with self.subTest(screen=screen):
                self.assertTrue((played.folder / 'shots/screen_0012.ppm').is_file(), 'the screen did not open')
                self.assertNotIn('no key', played.log)
                self.assertTrue(played.memory(759))


if __name__ == '__main__':
    unittest.main()
