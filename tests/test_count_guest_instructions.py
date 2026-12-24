from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from count_guest_instructions import parse_profile


class CountGuestInstructionsTest(unittest.TestCase):
    def test_names_are_resolved_and_recursion_levels_are_joined(self):
        profile = '''events: Ir
fn=(1) run_frame
10 5
cfn=(2) apu_run
calls=3 20
11 300
cfn=(3) apu_run'2
calls=1 20
12 40
fn=(4) other
cfn=(2)
calls=2 20
13 60
totals: 405
'''
        total, calls, costs = parse_profile(profile.splitlines(keepends=True))
        self.assertEqual((total, calls, costs), (405, {'apu_run': 6}, {'apu_run': 400}))


if __name__ == '__main__':
    unittest.main()
