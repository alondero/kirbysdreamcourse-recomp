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
# Four shots at the last hole of a course.
LAST_HOLE = '''turbo on
wait 629
press l 1
wait 8
press l 1
wait 108
press a 1
wait 148
press a 1
wait 68
press a 1
wait 1178
press right 30
wait 119
press a 1
wait 148
press a 1
wait 43
press a 1
wait 1303
press a 1
wait 148
press a 1
wait 38
press a 1
wait 1358
press a 1
wait 148
press a 1
wait 38
press a 1
wait 1108
press right 30
wait 119
press a 1
wait 148
press a 1
wait 13
press a 1
wait 120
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

    def test_the_course_stays_solid_after_the_last_hole(self):
        # The game reads the score records into the memory that held the shapes of the cells.
        run = self.play(7112, hole='normal:1:8', gl=True, size='640x360', script=LAST_HOLE, settings=MODERN, shots=(7102, 7111))

        def cells(frame):
            width, height, pixels = run.shot(f'presented_{frame:06d}.ppm')
            return [pixels[3 * (y * width + x):3 * (y * width + x) + 3] for y in range(height // 3, height * 3 // 4, 6) for x in range(4, width, 6)]

        before, after = cells(7104), cells(7110)
        same = sum(max(abs(a - b) for a, b in zip(p, q)) < 24 for p, q in zip(before, after)) / len(before)
        self.assertGreater(same, 0.9, 'another view of the course')
