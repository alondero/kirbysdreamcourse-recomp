"""The editor driver reports what a player could and could not do."""
from pathlib import Path
import struct
import tempfile
import unittest

from tests.native import ROOT, NativeTest
from tools.editor_shot import drive


class EditorShotTest(NativeTest):
    def test_actions_reach_the_editor_and_pictures_show_the_window(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            code, transcript = drive(
                ['press Tee', 'place 2 5', 'press tab 1', 'press Waddle Dee', 'place 6 5',
                 'place 8 5', 'erase 8 5', 'place 9 6', 'state', 'shot board'], output, width=256)
            self.assertEqual(code, 0, transcript)
            self.assertIn('playable', transcript)
            for cell in ('cell 2 5: object 0x0c', 'cell 6 5: object 0x40', 'cell 9 6: object 0x40'):
                self.assertIn(cell, transcript)
            self.assertNotIn('cell 8 5', transcript)
            png = (output / 'board.png').read_bytes()
            self.assertEqual(png[:8], b'\x89PNG\r\n\x1a\n')
            self.assertEqual(struct.unpack('>II', png[16:24]), (1024, 896))

    def test_a_shared_hole_opens(self):
        with tempfile.TemporaryDirectory() as directory:
            code, transcript = drive(['state'], Path(directory),
                                     hole=ROOT / 'examples/two-enemies/hole-01.kdchole')
            self.assertEqual(code, 0, transcript)
            self.assertIn('object 0x0c', transcript)

    def test_an_impossible_action_stops_with_a_picture(self):
        with tempfile.TemporaryDirectory() as directory:
            code, transcript = drive(['press nonsense', 'state'], Path(directory))
            self.assertEqual(code, 1)
            self.assertIn('FAIL: no visible control', transcript)
            self.assertNotIn('hole ', transcript)
            self.assertTrue((Path(directory) / 'failure.png').is_file())


if __name__ == '__main__':
    unittest.main()
