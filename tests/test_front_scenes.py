"""The title, the course map and the score cards as the window shows them: alone, then in the real game."""
import os
import unittest

from tests.native import NativeTest
from tests.real_game import RealGame
from tests.test_hole_scenes import MODERN, SHOTS
from tests.test_progress_safety import progress

TO_THE_MAP = [(320, 'start'), (500, 'start'), (700, 'start'), (860, 'a'), (1020, 'a'), (1210, 'left', 4)]


class FrontScenesTest(NativeTest):
    def test_reading_and_painting(self):
        self.run_fixture('front_scenes_test', 'src/front_tools.c', 'src/front_card.c', 'src/front_title.c', 'src/front_map.c',
                         'src/ball_figure.c', 'src/ball_forms.c', 'src/course_3d_props.c', 'src/course_geometry.c',
                         'src/host_parallel.c', 'src/window_ui.c', 'src/editor_canvas.c', 'src/player_cosmetics.c',
                         'src/character_archetypes.c', 'src/kdc_config.c', flags=('-O2',))


@unittest.skipUnless(os.environ.get('KDC_TEST_GL') == '1', 'set KDC_TEST_GL=1 for pictures from OpenGL')
class FrontScenesInTheGameTest(RealGame):
    def both(self, **run):
        """The same play without the scenes and with them, which the game must not notice."""
        runs = self.play_all([dict(run, gl=True, settings=dict(MODERN, props_3d=props)) for props in ('off', 'on')], jobs=2)
        self.assert_same_game(*runs)
        return runs

    def share(self, run, frame, box, test):
        """Of the pixels in a box, given in shares of the window, those that pass the test."""
        width, height, pixels = run.shot(f'presented_{frame:06d}.ppm')
        x0, y0, x1, y1 = (int(a * b) for a, b in zip(box, (width, height) * 2))
        at = [pixels[3 * (y * width + x):3 * (y * width + x) + 3] for y in range(y0, y1, 3) for x in range(x0, x1, 3)]
        return sum(map(test, at)) / len(at)

    def test_title_and_map(self):
        for wide in (False, True):
            old, new = self.both(frames=1262, size='1280x720' if wide else '960x720', wide=wide, press=TO_THE_MAP,
                                 files={'saves/save.srm': self.save()}, shots=(440, 1260), memory=(1260, 1260))
            # Above the plaque the title has a blue sky, and the original a flat color or its checker.
            sky = lambda p: p[2] > 200 and p[2] > p[0] + 60
            self.assertGreater(self.share(new, 440, (0.1, 0, 0.9, 0.02), sky), 0.95)
            # The panel of the original is pink from side to side, and the new one leaves the sky free.
            pink = lambda p: p[0] > 240 and 90 < p[1] < 130 and p[2] > 200
            left = (0.14, 0.9, 0.2, 1) if wide else (0.01, 0.9, 0.06, 1)
            self.assertGreater(self.share(old, 1260, left, pink), 0.5)
            self.assertEqual(self.share(new, 1260, left, pink), 0)
            # No pixel keeps the color that stands for the sky.
            self.assertEqual(self.share(new, 1260, (0, 0, 1, 1), lambda p: p[1] < 8 and min(p[0], p[2]) > 240), 0)

    def test_score_card(self):
        old, new = self.both(frames=2102, size='1280x720', wide=True, hole='normal:1:1', script=SHOTS, shots=(2095, 2100), memory=(2100, 2100))
        # The member's row is green in the original, and white with a green rim here.
        green = lambda p: p[1] > 180 and p[0] < 110
        row = (0.545, 0.3, 0.68, 0.4)
        self.assertGreater(self.share(old, 2100, row, green), 0.3)
        self.assertLess(self.share(new, 2100, row, green), 0.05)

    def test_card_of_the_ranking(self):
        keys = [(320, 'start'), (500, 'start'), (700, 'start'), (860, 'down'), (880, 'down'), (900, 'down'), (940, 'a'), (1020, 'a')]
        old, new = self.both(frames=1102, size='1280x720', wide=True, press=keys, files={'saves/save.srm': self.save()},
                             shots=(1095, 1100), memory=(1100, 1100))
        green = lambda p: p[1] > 180 and p[0] < 110
        row = (0.545, 0.3, 0.68, 0.4)
        self.assertGreater(self.share(old, 1100, row, green), 0.3)
        self.assertLess(self.share(new, 1100, row, green), 0.05)

    def save(self):
        return progress(self.play(400).save, 3)


if __name__ == '__main__':
    unittest.main()
