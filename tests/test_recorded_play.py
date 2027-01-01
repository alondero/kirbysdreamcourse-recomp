"""Recorded buttons in the real game: the attract demos and the replay viewer."""
from tests.real_game import RealGame

DEMO_NEXT = 'ece5'


class RecordedPlayTest(RealGame):
    def test_demos_play_with_kirbys_ball_whoever_was_chosen(self):
        """Their shots were recorded with his. With another ball they miss and never end."""
        def demo(number, frames, **settings):
            script = f'wait 700\npoke {DEMO_NEXT} {number:02x}00\n'
            return dict(frames=frames, memory=frames - 1, settings=settings, script=script)
        others = [dict(characters='on', player1_character='kippy'),
                  dict(characters='on', player1_character='korby', casual_mode='on', hold_to_keep_ability='on')]
        for number, other in ((1, others[0]), (2, others[1])):
            with self.subTest(demo=number):
                stock, mine = self.play_all([demo(number, 3600), demo(number, 3600, **other)])
                self.assert_same_bytes(stock.memory(), mine.memory(), 'work RAM')

    def test_leaving_a_replay_goes_back_to_the_interrupted_game(self):
        shot = [(700, 'a'), (760, 'a'), (790, 'a')]
        recorded = self.play(1500, hole='normal:1:1', press=shot,
                             arguments=('--replay-record', 'one.kdcreplay', '--replay-record-frames', '400'))
        replay = {'replays/one.kdcreplay': (recorded.folder / 'one.kdcreplay').read_bytes()}
        # The game waits at the tee of another hole; without input only its animation goes on.
        # B stops the replay, which leads back to the list; B again closes that.
        watch = [(900, 'a'), (1100, 'b'), (1130, 'b')]
        here = dict(hole='normal:3:2', files=replay, settings={'orbit_camera': 'off'})
        live, watched = self.play_all([
            dict(here, frames=1100, memory=(890, 1099)),
            dict(here, frames=1300, memory=(860, 1299), press=watch, screen=['850 replays'])])
        self.assertIn('Replay: playing', watched.log)
        self.assertIn('Replay: back to the game before it', watched.log)
        after = watched.memory()
        self.assertTrue(any(after == p.read_bytes() for p in (live.folder / 'frames').glob('*wram.bin')),
                        'the game after the replay is not the one before it')
        self.assertEqual(live.save, watched.save)
