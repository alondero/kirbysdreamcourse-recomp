"""The stars that carry the players past the score card: alone, then in the real game."""
import os
import unittest

from tests.native import NativeTest
from tests.real_game import RealGame
from tests.test_hole_scenes import MODERN, SHOTS


class CardRideTest(NativeTest):
    def test_reading_and_painting(self):
        self.run_fixture('card_ride_test', 'src/card_ride.c', 'src/ball_figure.c', 'src/ball_forms.c', 'src/course_3d_props.c',
                         'src/course_geometry.c', 'src/host_parallel.c', 'src/window_ui.c', 'src/editor_canvas.c',
                         'src/player_cosmetics.c', 'src/character_archetypes.c', 'src/kdc_config.c', flags=('-O2',))


@unittest.skipUnless(os.environ.get('KDC_TEST_GL') == '1', 'set KDC_TEST_GL=1 for pictures from OpenGL')
class CardRideInTheGameTest(RealGame):
    """Two players, the first of whom wins the hole with one shot."""
    def run_of(self, props, wide, number):
        return dict(frames=2010, hole='map:0', arguments=('--dev-two-player',), gl=True, size='1280x720' if wide else '960x720',
                    wide=wide, script=SHOTS, settings=dict(MODERN, props_3d=props), shots=(1948, 2009), memory=2009)

    def test_solids_take_the_place_of_the_sprites(self):
        runs = self.play_all([self.run_of(props, wide, 0) for wide in (False, True) for props in ('off', 'on')], jobs=4)
        self.assert_same_game(runs[0], runs[1])
        self.assert_same_game(runs[2], runs[3])
        for sprites, solids in (runs[:2], runs[2:]):
            for frame in (1960, 2005):
                width, height, old = sprites.shot(f'presented_{frame:06d}.ppm')
                _, _, new = solids.shot(f'presented_{frame:06d}.ppm')
                # The sprites have a line of one dark gray around them, which the solids do not.
                picture = height * 4 // 3
                columns = [x for x in range(0, width, 2) if not width // 2 - picture * 0.33 < x < width // 2 + picture * 0.33]

                def ink(pixels):
                    at = [pixels[3 * (y * width + x):3 * (y * width + x) + 3] for y in range(height // 8, height, 2) for x in columns]
                    return sum(23 <= min(p) and max(p) <= 26 for p in at)

                differs = sum(old[3 * (y * width + x)] != new[3 * (y * width + x)] for y in range(0, height, 2) for x in columns)
                self.assertGreater(differs, 1000, 'nothing was drawn')
                self.assertGreater(ink(old), 60, 'no sprite in the original')
                self.assertLess(ink(new), ink(old) / 10, 'the sprites are still there')


if __name__ == '__main__':
    unittest.main()
