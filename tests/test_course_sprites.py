import unittest

from tests.native import NativeTest


class CourseSpritesTest(NativeTest):
    def test_orbit_projection_provenance_and_screen_pieces(self):
        self.check('course_orbit_sprites_test')

    def test_recovery_and_raster_composition(self):
        self.check('course_sprites_test')

    def test_queue_only_clear_discards_unconsumed_requests(self):
        self.check('course_sprites_review_test', 'queue')

    def test_identical_independent_enqueue_requests_each_capture(self):
        self.check('course_sprites_review_test', 'duplicate')

    def test_observers_honor_data_bank_without_guest_mutation(self):
        self.check('course_sprites_review_test', 'bank')

    def test_uncovered_native_margin_pixels_survive(self):
        self.check('course_sprites_review_test', 'margins')

    def test_margin_sprites_follow_wrapped_camera_scroll(self):
        self.check('course_sprites_review_test', 'scroll')

    def check(self, fixture, *arguments):
        self.run_fixture(fixture, 'src/course_view.c', 'runner/snes/ws_shadow.c',
                         'runner/snes/ppu_legacy.c', strict=False, arguments=arguments,
                         flags=['-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections'])


if __name__ == '__main__':
    unittest.main()
