import unittest

from tests.native import NativeTest


class BeamSlotTest(NativeTest):
    def test_continuing_past_slots_keeps_the_unwinding_timeline(self):
        self.run_fixture('beam_slot_test', 'src/decomp_guest.c', 'runner/beam_frame_driver.c',
                         strict=False, flags=[
                             '-O2', '-Wl,--wrap=snes_beam_frame_driver_continue_past_slot'])

    def test_deadline_unwind_leaves_the_cpu_in_the_bank_it_stopped_in(self):
        self.run_fixture('recovered_unwind_test', 'runner/snes/interp816.c', 'runner/sha256.c',
                         'runner/snes/tier2_capture.c', 'runner/snes/interp_bridge.c',
                         'runner/snes/cx4.c', strict=False, flags=['-O1', '-DSNESRECOMP_TIER2_TEST=1'],
                         includes=['runner/snes', self.framework() / 'tests/interp816'])


if __name__ == '__main__':
    unittest.main()
