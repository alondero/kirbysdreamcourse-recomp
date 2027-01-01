"""The hole of the day: the choice and the results alone, then played, recorded and watched."""
import json
import tempfile

from tests.native import ROOT
from tests.real_game import RealGame
from tools.input_recording import host_script

DAY = {'KDC_DAILY_DATE': '2026-05-17'}         # the last hole of course 1, which a scenario finishes
TITLE = 'wait 319\npress start 2\n'


class DailyChallengeTest(RealGame):
    def setUp(self):
        pass

    def test_choice_and_results(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'daily_challenge_test', 'src/daily_challenge.c')
            self.execute(executable, cwd=directory)

    def test_the_best_try_is_kept_and_verifies(self):
        RealGame.setUp(self)
        steps = host_script(json.loads((ROOT / 'scenarios/solo-finale.json').read_text()))
        played = self.play(8300, files={'script.txt': (TITLE + 'wait 279\n' + steps).encode()}, env=DAY,
                           arguments=['--script', 'script.txt'], screen=['480 daily', '+35 confirm'])
        self.assertIn('Daily challenge: 5 strokes, medal 3', played.log)
        results = (played.folder / 'daily.txt').read_bytes()
        self.assertRegex(results.decode(), r'^2026-05-17 5 3 [12]\s*$')
        name = 'replays/daily-2026-05-17.kdcreplay'
        self.assertEqual([p.name for p in (played.folder / 'replays').iterdir()], [name.split('/')[1]])
        watched = self.play(7700, env=DAY, screen=['480 daily', '+40 extra'], arguments=['--script', 'script.txt'],
                            files={'script.txt': TITLE.encode(), 'daily.txt': results,
                                   name: (played.folder / name).read_bytes()})
        self.assertIn('Replay verified: mode=prac course=1 hole=8', watched.log)
        title = self.play(700, files={'script.txt': TITLE.encode()}, arguments=['--script', 'script.txt'])
        self.assertEqual(played.save, title.save, 'the ordinary save is not touched')


if __name__ == '__main__':
    import unittest
    unittest.main()
