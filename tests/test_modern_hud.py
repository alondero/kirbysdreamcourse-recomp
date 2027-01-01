"""The modern HUD: its parts without a ROM, and that the game never notices it."""
import json
from pathlib import Path

from tests.real_game import RealGame
from tools.input_recording import host_script

ROOT = Path(__file__).resolve().parents[1]
MODERN = {'hud_style': 'modern', 'minimap': 'on'}


class ModernHudTest(RealGame):
    def setUp(self):
        pass

    def test_reading_layout_and_motion(self):
        self.run_fixture('modern_hud_test', 'src/modern_hud_state.c', 'src/modern_hud_draw.c',
                         'src/window_ui.c', 'src/editor_canvas.c', 'src/ball_art.c',
                         'src/portrait_art.c', 'src/hd_scaler.c')

    def scenario(self, name, settings, **more):
        steps = json.loads((ROOT / 'scenarios' / f'{name}.json').read_text())
        run = dict(frames=steps['frames'], hole=steps.get('dev_hole'), settings=settings,
                   memory=steps['frames'] - 1, files={'script.txt': host_script(steps).encode()},
                   arguments=['--script', 'script.txt'], env={'KDC_HUD_LOG': 'hud.txt'})
        run.update(more)
        return run

    @staticmethod
    def yellow(shot):
        pixels = shot[2]
        return sum(pixels[i:i + 3] == b'\xff\xff\0' for i in range(0, len(pixels), 3))

    @staticmethod
    def widgets(played):
        lines = (played.folder / 'hud.txt').read_text().split('\n')
        return {int(frame): int(count) for frame, count in (line.split() for line in lines if line)}

    def test_the_game_does_not_notice(self):
        RealGame.setUp(self)
        match = dict(hole='multi:1:1', frames=1700, memory=(900, 1699), arguments=[],
                     press=[(f, 'a') for f in (600, 660, 740, 1250, 1310, 1390)])
        cases = [('hole-shot', {}, {}), ('hole-shot', {}, dict(wide=True, env={'KDC_HUD_LOG': 'hud.txt', 'KDC_CAMERA_SCRIPT': str(ROOT / 'scenarios/quarter-turn.camera')})),
                 ('cpu-match', {}, {}), ('hole-shot', {'hud_scale': '150'}, match)]
        for _, _, more in cases:
            more.setdefault('shots', 745)   # while the shot panel is up
        runs = [self.scenario(name, {**extra, **style}, **more)
                for name, extra, more in cases for style in ({}, MODERN)]
        played = self.play_all(runs)
        for i, (name, extra, more) in enumerate(cases):
            with self.subTest(name=name, extra=extra, more=more):
                stock, modern = played[2 * i], played[2 * i + 1]
                self.assert_same_game(stock, modern)
                if more is match:
                    self.assertEqual(stock.memory(900), modern.memory(900))
                self.assertFalse(any(self.widgets(stock).values()))
                if name == 'hole-shot':     # the panel's own yellow: one HUD, never two
                    drawn = [self.yellow(run.shot('presented_000745.ppm')) for run in (stock, modern)]
                    self.assertGreater(drawn[0], 1000)
                    self.assertEqual(drawn[1], 0)
                seen = self.widgets(modern)
                versus = more is match or name == 'cpu-match'
                # On the course at the end, and the meter for a shot was there.
                self.assertGreaterEqual(seen[max(seen)], 4 if versus else 3)
                self.assertEqual(max(seen.values()), 5 if versus else 4)
                if name == 'cpu-match':     # from the title through the menus
                    self.assertFalse(any(count for frame, count in seen.items() if frame < 2300))

    def test_other_screens_keep_the_stage(self):
        """A whole hole up to the scorecards."""
        RealGame.setUp(self)
        stock, modern = self.play_all([self.scenario('solo-finale', style, frames=8300, memory=8299, shots=8290) for style in ({}, MODERN)])
        self.assert_same_game(stock, modern)
        seen = self.widgets(modern)
        self.assertTrue(any(count for frame, count in seen.items() if frame < 7000))
        self.assertFalse(any(count for frame, count in seen.items() if 7500 <= frame))
        name = 'presented_008290.ppm'
        # All but the strip at the top, where the medal of the hole may still show.
        (width, height, first), (*size, second) = stock.shot(name), modern.shot(name)
        self.assertEqual([width, height], size)
        strip = height // 10 * width * 3
        self.assertTrue(first[strip:] == second[strip:], 'the scorecard differs')
