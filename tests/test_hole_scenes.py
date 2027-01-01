"""The scenes around a hole in the modern view: the star flies off, and the picture fades."""
import os
import unittest

from tests.real_game import RealGame

# A hole of four shots, without drawing until the last ball is in.
SHOTS = '''turbo on
wait 559
press r 2
wait 17
press r 2
wait 57
press a 2
wait 47
press a 2
wait 27
press a 2
wait 63
press a 2
wait 920
turbo off
wait 400
'''
MODERN = dict(orbit_camera='on', hd_textures='on', smooth_presentation='on', hud_style='modern', props_3d='on',
              camera_perspective='25', lighting='off', smooth_edges='off', hole_flyover='off')


@unittest.skipUnless(os.environ.get('KDC_TEST_GL') == '1', 'set KDC_TEST_GL=1 for pictures from OpenGL')
class HoleScenesTest(RealGame):
    def test_the_course_stays_while_the_picture_fades(self):
        run = self.play(2014, hole='normal:1:1', gl=True, size='640x360', script=SHOTS, settings=MODERN, shots=(1999, 2012))

        def light(frame):
            width, height, pixels = run.shot(f'presented_{frame:06d}.ppm')
            return [sum(pixels[3 * (y * width + x):3 * (y * width + x) + 3]) for y in range(4, height, 12) for x in range(4, width, 12)]

        before, dark = light(2000), light(2012)
        self.assertGreater(max(before), 300)
        share = sum(dark) / sum(before)
        self.assertLess(share, 0.75, 'the picture does not fade')
        self.assertGreater(share, 0.05)
        # The same view, only darker: not the map that the game goes on to.
        apart = sum(abs(a * share - b) for a, b in zip(before, dark)) / sum(dark)
        self.assertLess(apart, 0.25)
