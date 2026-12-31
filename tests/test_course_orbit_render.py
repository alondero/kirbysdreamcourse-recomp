import unittest

from tests.native import NativeTest

SOURCES = [f'src/{name}.c' for name in (
    'course_camera', 'course_geometry', 'course_sprite_view', 'hd_tile_source', 'hd_scaler',
    'course_checker', 'course_terrain', 'hd_image', 'host_parallel', 'course_orbit_correspondence',
    'course_trajectory', 'course_lighting', 'course_skybox', 'course_particles', 'course_trails', 'player_cosmetics',
    'course_props', 'course_3d_props', 'ball_forms', 'model_pack', 'pack_reader')]
RENDERER = ['src/course_orbit.c', 'src/course_hud.c']


class OrbitRendererTest(NativeTest):
    def test_original_sprites_orbit_zoom_occlusion_hud_and_read_only_rendering(self):
        self.run_fixture('course_orbit_render_test', *SOURCES, *RENDERER)

    def test_intermediate_camera_and_object_pixels_and_history_rejection(self):
        self.run_fixture('high_refresh_render_test', *SOURCES, *RENDERER)

    # These two include the renderer's source to reach its static state.
    def test_sprite_art_cache_reuse_updates_and_pressure(self):
        self.run_fixture('course_orbit_art_cache_test', *SOURCES)

    def test_smooth_terrain_ownership_blending_and_source_depth_cache(self):
        self.run_fixture('course_orbit_smooth_test', *SOURCES)

    def test_correspondence_identity_ambiguity_and_capacity(self):
        self.run_fixture('benchmark_orbit_correspondence', 'src/course_orbit_correspondence.c',
                         framework=False, flags=['-O2'], arguments=['--check'])


if __name__ == '__main__':
    unittest.main()
