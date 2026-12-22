import unittest

from tests.native import NativeTest


class CourseHudTest(NativeTest):
    def test_native_sampling_quiet_expanded_guards_and_guest_state(self):
        self.run_fixture('course_hud_test', 'src/course_hud.c', 'src/course_view.c',
                         'runner/snes/ws_shadow.c', 'runner/snes/ppu_legacy.c', strict=False,
                         flags=['-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections'])


if __name__ == '__main__':
    unittest.main()
