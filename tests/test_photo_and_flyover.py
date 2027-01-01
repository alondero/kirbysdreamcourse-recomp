"""The flyover and photo mode: alone, then over the real game."""
import tempfile
from pathlib import Path

from tests.real_game import RealGame

UI = ('src/window_ui.c', 'src/window_screens.c', 'src/input_glyphs.c', 'src/editor_canvas.c')
FLY = {'hole_flyover': 'on', 'hud_style': 'modern', 'orbit_camera': 'on'}


class PhotoAndFlyoverTest(RealGame):
    def setUp(self):
        pass

    def native(self, name, *sources):
        with tempfile.TemporaryDirectory() as directory:
            self.execute(self.build(directory, name, *sources, jobs=2), cwd=directory)

    def test_the_way(self):
        self.native('course_flyover_test', 'src/course_flyover.c', 'src/course_camera.c')

    def test_the_screen(self):
        self.native('photo_mode_test', 'src/photo_mode.c', 'src/course_camera.c', *UI)

    def test_flyover_leaves_the_game_alone(self):
        RealGame.setUp(self)
        shot = [(700, 'a', 2), (760, 'a', 2), (800, 'a', 2)]
        plain, flown, skipped = self.play_all([
            dict(frames=1000, hole='normal:1:1', press=shot, memory=999, settings=dict(FLY, hole_flyover='off')),
            dict(frames=1000, hole='normal:1:1', press=shot, memory=999, settings=FLY, shots=384),
            # B while it flies ends it, and the game never sees the button.
            dict(frames=1000, hole='normal:1:1', press=[(360, 'b', 4), *shot], memory=999, settings=FLY, shots=384),
        ])
        self.assert_same_game(plain, flown)
        self.assert_same_game(plain, skipped)
        self.assertNotEqual(flown.shot('presented_000384.ppm'), skipped.shot('presented_000384.ppm'))

    def test_photos(self):
        RealGame.setUp(self)
        stock = dict(frames=700, hole='normal:1:1', memory=699)
        plain, photo = self.play_all([
            stock, dict(stock, env={'KDC_PHOTO_SHOT_FRAME': '450'}, settings={'hud_style': 'modern'})])
        self.assert_same_game(plain, photo)
        files = list((photo.folder / 'screenshots').glob('*.png'))
        self.assertEqual(len(files), 1)
        data = files[0].read_bytes()
        self.assertEqual(data[:8], b'\x89PNG\r\n\x1a\n')
        width, height = int.from_bytes(data[16:20], 'big'), int.from_bytes(data[20:24], 'big')
        self.assertEqual(height, 896)
        self.assertAlmostEqual(width / height, 4 / 3, delta=0.03)
