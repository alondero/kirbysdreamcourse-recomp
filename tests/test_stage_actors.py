"""The introductions of the courses and the dances after them, with solids."""
import os
import unittest

from tests.native import NativeTest
from tests.real_game import RealGame, read_ppm
from tests.test_hole_scenes import MODERN

SCENES = ('intro:1', 'intro-extra:3', 'intro-2p-extra:4', 'intro:4', 'intro-2p:2', 'dance:2', 'dance:5', 'dance-2p:1:1', 'dance-2p:2:3')
SOURCES = ('src/stage_pose.c', 'src/stage_motion.c', 'src/stage_paint.c', 'src/ball_figure.c', 'src/ball_forms.c',
           'src/course_3d_props.c', 'src/course_geometry.c', 'src/host_parallel.c', 'src/window_ui.c',
           'src/editor_canvas.c', 'src/player_cosmetics.c', 'src/character_archetypes.c', 'src/kdc_config.c')


class StageActorsTest(NativeTest):
    def test_motion_and_painting(self):
        self.run_fixture('stage_actors_test', *SOURCES, flags=('-O2',))

    def test_pictures_and_backdrop(self):
        self.run_fixture('stage_picture_test', 'src/stage_picture.c', 'src/stage_backdrop.c', 'src/editor_canvas.c',
                         'src/hd_image.c', 'src/hd_scaler.c', 'src/host_parallel.c', strict=False, flags=('-O2',))

    def test_pictures_of_the_rom(self):
        self.run_fixture('stage_actors_test', *SOURCES, flags=('-O2',), arguments=(str(self.usa_rom()),))


class StageSceneTest(RealGame):
    def run_of(self, scene, props, **more):
        return dict(dict(frames=900, hole=scene, settings=dict(MODERN, props_3d=props), memory=899), **more)

    def test_the_game_does_not_notice(self):
        runs = self.play_all([self.run_of(scene, props) for scene in SCENES for props in ('off', 'on')], jobs=4)
        for i, scene in enumerate(SCENES):
            with self.subTest(scene=scene):
                self.assert_same_game(runs[2 * i], runs[2 * i + 1])

    def test_a_state_in_the_middle_and_a_medal(self):
        """The menu's dance has no new medal: it is asked for once the scene has begun."""
        scripts = (('intro:4', 'wait 500\nsavestate 3\nwait 60\nloadstate 3\nwait 200\n'),
                   ('dance:1', 'wait 400\nforcepoke ec4b 01\nwait 200\nsavestate 3\nwait 60\nloadstate 3\nwait 100\n'))
        # The load takes the frame counter back by 60, so the runs end near 840; 800 comes only after it.
        runs = self.play_all([self.run_of(scene, props, script=script, memory=800) for scene, script in scripts for props in ('off', 'on')], jobs=4)
        for i, (scene, _) in enumerate(scripts):
            with self.subTest(scene=scene):
                self.assertIn('savestate load', runs[2 * i + 1].log)
                self.assert_same_game(runs[2 * i], runs[2 * i + 1])

    def test_nor_does_the_interpreter(self):
        scenes = ('intro:1', 'dance:2')
        runs = self.play_all([self.run_of(scene, 'on', env=dict(SNESRECOMP_LLE_BOUNCE=bounce))
                              for scene in scenes for bounce in '10'], jobs=4)
        for i, scene in enumerate(scenes):
            with self.subTest(scene=scene):
                self.assert_same_game(runs[2 * i], runs[2 * i + 1])

    def test_the_logo_leaves_the_original_picture(self):
        """It is painted over the picture, so its sprites must be gone from there, also while the camera scrolls."""
        run = self.play_all([self.run_of('intro:2', 'on', frames=452, memory=None,
                                         env=dict(SNESRECOMP_SCREENSHOT='composed.ppm', SNESRECOMP_SCREENSHOT_FRAME='451'))])[0]
        width, height, pixels = read_ppm(run.folder / 'composed.ppm')
        scale = width // 256
        red = 0
        for y in range(178 * scale, 210 * scale):
            row = pixels[3 * (y * width + 184 * scale):3 * (y * width + 248 * scale)]
            red += sum(r > 180 and g < 60 and b < 60 for r, g, b in zip(row[0::3], row[1::3], row[2::3]))
        self.assertLess(red, 40 * scale * scale, 'the logo is still in the picture behind it')

    @unittest.skipUnless(os.environ.get('KDC_TEST_GL') == '1', 'set KDC_TEST_GL=1 for pictures from OpenGL')
    def test_solids_take_the_place_of_the_sprites(self):
        scenes = ('intro:1', 'dance:2')
        runs = self.play_all([self.run_of(scene, props, gl=True, size='960x720', shots=(580, 580))
                              for scene in scenes for props in ('off', 'on')], jobs=4)
        for i, scene in enumerate(scenes):
            with self.subTest(scene=scene):
                width, height, old = runs[2 * i].shot('presented_000580.ppm')
                _, _, new = runs[2 * i + 1].shot('presented_000580.ppm')
                differs = sum(abs(a - b) > 40 for a, b in zip(old[1::3], new[1::3]))
                self.assertGreater(differs, 3000, 'nothing was drawn')
                self.assertLess(differs, width * height // 4, 'the scene around them changed')

    @unittest.skipUnless(os.environ.get('KDC_TEST_GL') == '1', 'set KDC_TEST_GL=1 for pictures from OpenGL')
    def test_one_title_with_the_hud_at_the_edges(self):
        """The HUD's hook for each line must not bring back the title of the game."""
        # Centered and classic, the HUD has no hook at all: that is the picture to match.
        runs = self.play_all([dict(frames=520, hole='intro:2', gl=True, wide=True, shots=450,
                                   settings=dict(MODERN, hud_style=style, hud=hud))
                              for style, hud in (('classic', 'centered'), ('classic', 'edges'), ('modern', 'edges'))], jobs=3)
        plain, *others = [run.shot('presented_000450.ppm')[2] for run in runs]
        for other in others:
            self.assert_same_bytes(plain, other, 'picture')

    @unittest.skipUnless(os.environ.get('KDC_TEST_GL') == '1', 'set KDC_TEST_GL=1 for pictures from OpenGL')
    def test_the_curtain_comes_down_in_front_of_the_trees(self):
        runs = self.play_all([self.run_of('dance:2', props, gl=True, size='960x720', shots=(420, 420)) for props in ('off', 'on')], jobs=2)
        (width, height, old), (_, _, new) = [run.shot('presented_000420.ppm') for run in runs]
        # The left half of the stage's height has no green of a tree in it.
        for picture in (old, new):
            green = 0
            for y in range(height * 3 // 8, height * 5 // 8, 2):
                for x in range(0, width // 2, 2):
                    r, g, b = picture[3 * (y * width + x):3 * (y * width + x) + 3]
                    green += g > 60 and g > 2 * r and g > 2 * b
            self.assertLess(green, 40)


if __name__ == '__main__':
    unittest.main()
