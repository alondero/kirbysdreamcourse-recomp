import re
import unittest

from tests.native import ROOT, NativeTest


class PlayerCosmeticsTest(NativeTest):
    def test_colors_and_characters(self):
        self.run_fixture('player_cosmetics_test', 'src/player_cosmetics.c', 'src/character_archetypes.c')

    def test_points_stand_before_the_instructions_they_name(self):
        """Each point of a character is announced once, right before the instruction at its PC."""
        source = (ROOT / 'src/character_archetypes.c').read_text()
        block = source[source.index('enum {'):source.index('/* What the collision')]
        points = {int(pc, 16) & 0xffff for pc in re.findall(r'= (0x8\w{5})', block)}
        announced = set()
        for unit in ('aim_preview', 'ball_physics', 'shot'):
            text = (ROOT / f'src/decomp_{unit}.c').read_text()
            for pc, following in re.findall(r'KDC_TUNE_POINT\(cpu, (0x\w+)\);\n([^\n]*)', text):
                self.assertIn(pc, following)
                self.assertNotIn(pc, announced)
                announced.add(int(pc, 16))
        self.assertEqual(len(points), 8)
        self.assertEqual(points, announced)


if __name__ == '__main__':
    unittest.main()
