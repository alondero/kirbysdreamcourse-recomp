"""The introductions of the courses and the dances after them, with solids."""
import os
import unittest

from tests.native import NativeTest
from tests.real_game import RealGame
from tests.test_hole_scenes import MODERN

SCENES = ('intro:1', 'intro:4', 'intro-2p:2', 'dance:2', 'dance:5', 'dance-2p:1:1', 'dance-2p:2:3')
SOURCES = ('src/stage_pose.c', 'src/stage_motion.c', 'src/stage_paint.c', 'src/ball_figure.c', 'src/ball_forms.c',
           'src/course_3d_props.c', 'src/course_geometry.c', 'src/host_parallel.c', 'src/window_ui.c',
           'src/editor_canvas.c', 'src/player_cosmetics.c', 'src/character_archetypes.c', 'src/kdc_config.c')


class StageActorsTest(NativeTest):
    def test_motion_and_painting(self):
        self.run_fixture('stage_actors_test', *SOURCES, flags=('-O2',))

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

    def test_nor_does_the_interpreter(self):
        scenes = ('intro:1', 'dance:2')
        runs = self.play_all([self.run_of(scene, 'on', env=dict(SNESRECOMP_LLE_BOUNCE=bounce))
                              for scene in scenes for bounce in '10'], jobs=4)
        for i, scene in enumerate(scenes):
            with self.subTest(scene=scene):
                self.assert_same_game(runs[2 * i], runs[2 * i + 1])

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


if __name__ == '__main__':
    unittest.main()
