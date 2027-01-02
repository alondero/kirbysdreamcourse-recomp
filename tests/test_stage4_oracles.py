"""Stage 4 versus the instruction-level C and the original bytes.

Every recovered unit runs from random machine states, with interrupts and frame
deadlines at random clocks. The registers, WRAM and clocks at each of them must match
the original, and the bus what the C leaves on it without Stage 4.
"""
import re
import unittest

from tests.test_decomp_guest_units import UnitOracle

CASES = 10_000
INSIDE_ENTRIES = 19              # stage4_entries in src/recovered_entries.c


class Stage4OracleTest(UnitOracle):
    def test_stage4_matches_the_original_and_takes_its_shortcuts(self):
        cases = 0
        totals = [0, 0, 0, 0]
        inside = [0] * INSIDE_ENTRIES
        for output in self.run_oracle('--stage4'):
            cases += int(re.search(r'^(\d+) cases, .* 0 failures$', output, re.M)[1])
            row = re.search(r'^stage4: boundaries (\d+) (\d+) bus-calls (\d+) (\d+) inside((?: \d+)+)$',
                            output, re.M)
            totals = [total + int(value) for total, value in zip(totals, row.groups())]
            inside = [a + int(b) for a, b in zip(inside, row[5].split(), strict=True)]
        self.assertGreaterEqual(cases, CASES)
        # Equal results prove nothing if the instruction-level path ran after all.
        boundaries_off, boundaries_on, bus_off, bus_on = totals
        self.assertLess(boundaries_on * 4, boundaries_off, 'quiet windows hardly skip a boundary')
        self.assertLess(bus_on * 4, bus_off, 'C hardly accesses memory directly')
        self.assertTrue(all(inside), f'an entry in the middle of a routine was never taken: {inside}')


if __name__ == '__main__':
    unittest.main()
