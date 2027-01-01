"""Choosing characters: the screen alone, then in the real game's menus."""
import json
import tempfile

from tests.native import ROOT
from tests.real_game import RealGame
from tools.input_recording import host_script

CONFIRM = '+5 confirm'


class CharacterSelectTest(RealGame):
    def setUp(self):
        pass

    def test_the_screen(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'character_select_test', 'src/character_select.c', 'src/ball_art.c',
                                    'src/ball_figure.c', 'src/ball_forms.c', 'src/course_3d_props.c', 'src/course_geometry.c', 'src/host_parallel.c',
                                    'src/window_ui.c', 'src/window_screens.c', 'src/input_glyphs.c',
                                    'src/editor_canvas.c', 'src/kdc_config.c', 'src/player_cosmetics.c',
                                    'src/character_archetypes.c', jobs=3, flags=('-O2',))
            self.execute(executable, cwd=directory)

    @staticmethod
    def through_the_menus(name, screen=(), **settings):
        steps = json.loads((ROOT / 'scenarios' / f'{name}.json').read_text())
        return dict(frames=2900, memory=2899, files={'script.txt': host_script(steps).encode()}, screen=screen,
                    arguments=['--script', 'script.txt'], settings=settings)

    def test_in_the_game(self):
        RealGame.setUp(self)
        kirby = dict(player1_character='kirby', player2_character='kirby')
        off, kirbys, kippy, match, match_kirbys = self.play_all([
            self.through_the_menus('menu-to-hole', [CONFIRM], characters='off', player1_character='kippy'),
            self.through_the_menus('menu-to-hole', [CONFIRM], characters='on', **kirby),
            self.through_the_menus('menu-to-hole', ['+5 left', '+9 confirm'], characters='on', **kirby),
            self.through_the_menus('cpu-match', characters='off'),
            self.through_the_menus('cpu-match', [CONFIRM, '+10 down', '+12 confirm'], characters='on', **kirby),
        ])
        save = 'saves/characters/save.srm'
        # Off: no screen, no other save. Kirby: the same game, in the characters' own save.
        self.assertFalse((off.folder / 'saves/characters').exists())
        self.assertIn('player1_character = kippy', (off.folder / 'kdc-settings.ini').read_text())
        self.assert_same_bytes(off.memory(), kirbys.memory(), 'work RAM with Kirby chosen')
        self.assert_same_bytes(off.save, (kirbys.folder / save).read_bytes(), 'save with Kirby chosen')
        self.assertEqual(kirbys.save, bytes(8192))
        self.assert_same_bytes(match.memory(), match_kirbys.memory(), 'work RAM of a match with Kirbys')
        # Another one: the same save as before the choice, and remembered.
        self.assertTrue((kippy.folder / save).is_file())
        self.assertEqual(kippy.save, bytes(8192))
        chosen = (kippy.folder / 'kdc-settings.ini').read_text()
        self.assertIn('player1_character = kippy', chosen)
        self.assertIn('player2_character = kirby', chosen)

    def test_a_developer_start_does_not_ask(self):
        RealGame.setUp(self)
        run = self.play(700, hole='normal:1:1', settings={'characters': 'on'}, screen=['+5 shot'], memory=699)
        self.assertFalse((run.folder / 'shots/screen_0005.ppm').exists())
