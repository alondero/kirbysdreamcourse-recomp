import unittest

from tests.native import NativeTest

SHADOW = ('src/course_view.c', 'runner/snes/ws_shadow.c')
RENDERER = (*SHADOW, 'runner/snes/ppu_legacy.c')
UNUSED_REMOVED = ['-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections']


class CourseViewTest(NativeTest):
    def test_game_over_extends_wallpaper_without_repeating_lettering(self):
        self.run_fixture('game_over_render_test', *RENDERER, strict=False, flags=UNUSED_REMOVED)

    def test_versus_select_background_without_repeated_cards(self):
        self.run_fixture('versus_select_render_test', *RENDERER, strict=False, flags=UNUSED_REMOVED)

    def test_packed_course_rows_and_bounds(self):
        self.run_fixture('course_view_test', framework=False)

    def test_big_tile_renderer_retains_native_pixel_phase(self):
        self.run_fixture('course_render_test', *RENDERER, strict=False, flags=UNUSED_REMOVED)

    def test_shadow_fine_scroll_and_large_map_coordinates(self):
        self.run_fixture('course_shadow_test', *SHADOW, strict=False)

    def test_course_select_sky_continues_beneath_label(self):
        self.run_fixture('course_select_sky_test', *SHADOW, strict=False)


if __name__ == '__main__':
    unittest.main()
