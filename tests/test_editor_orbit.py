import unittest

from tests.native import NativeTest

SOURCES = [f'src/{name}.c' for name in (
    'editor_orbit', 'editor_map', 'editor_view', 'editor_canvas', 'hole_editor', 'course_camera',
    'course_geometry', 'course_terrain', 'course_pack', 'kdc_config', 'hd_image', 'hd_scaler', 'host_parallel')]


class EditorOrbitTest(NativeTest):
    def test_editor_orbit_picking_rotation_and_zoom(self):
        self.run_fixture('editor_orbit_test', *SOURCES, 'runner/host_paths.c', 'runner/sha256.c')


if __name__ == '__main__':
    unittest.main()
