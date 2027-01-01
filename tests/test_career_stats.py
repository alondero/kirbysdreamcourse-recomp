"""The career statistics: alone, then beside a real hole."""
import json
import tempfile

from tests.native import ROOT
from tests.real_game import RealGame
from tools.input_recording import host_script


class CareerStatsTest(RealGame):
    def setUp(self):
        pass

    def test_what_counts(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'career_stats_test', 'src/career_stats.c', 'src/pack_reader.c')
            self.execute(executable, cwd=directory)

    def test_a_hole_of_the_game(self):
        RealGame.setUp(self)
        steps = json.loads((ROOT / 'scenarios/solo-finale.json').read_text())
        run = self.play(8200, hole='normal:1:8', memory=8199, files={'script.txt': host_script(steps).encode()},
                        arguments=['--script', 'script.txt'])
        strokes = int.from_bytes(run.memory()[0xd80a + 14:0xd80a + 16], 'little')
        self.assertGreater(strokes, 0)
        stats = json.loads((run.folder / 'stats.json').read_text())
        self.assertEqual(stats['holes'], 1)
        self.assertEqual(stats['shots'], strokes)
        self.assertEqual(stats['records']['original/1/8'], {'best': strokes, 'times': 1})
        self.assertGreater(stats['longest_shot'], 1)
