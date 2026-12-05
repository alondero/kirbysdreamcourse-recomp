import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


class OrbitRendererTest(unittest.TestCase):
    def test_original_sprites_orbit_zoom_occlusion_hud_and_read_only_rendering(self):
        self.run_fixture('course_orbit_render_test.c')

    def test_intermediate_camera_and_object_pixels_and_history_rejection(self):
        self.run_fixture('high_refresh_render_test.c')

    def test_sprite_art_cache_reuse_updates_and_pressure(self):
        self.run_fixture("course_orbit_art_cache_test.c", embedded=True)

    def test_smooth_terrain_ownership_blending_and_source_depth_cache(self):
        self.run_fixture("course_orbit_smooth_test.c", embedded=True)

    def test_correspondence_identity_ambiguity_and_capacity(self):
        compiler = shutil.which('gcc')
        if compiler is None:
            self.skipTest('Requires GCC')
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / 'orbit_correspondence.exe'
            result = subprocess.run([compiler, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                                     '-Isrc', 'tests/benchmark_orbit_correspondence.c',
                                     'src/course_orbit_correspondence.c', '-lm', '-o', str(executable)],
                                    cwd=root, capture_output=True)
            self.assertEqual(result.returncode, 0, result.stderr.decode(errors='replace'))
            result = subprocess.run([str(executable), '--check'], capture_output=True)
            self.assertEqual(result.returncode, 0, result.stderr.decode(errors='replace'))

    def run_fixture(self, fixture, embedded=False):
        compiler = shutil.which('gcc')
        root = Path(__file__).resolve().parents[1]
        framework = Path(os.environ.get('SNESRECOMP_ROOT', root / 'local/guarded-framework'))
        source = framework / 'runner/src'
        if compiler is None or not (source / 'snes/ppu.h').is_file():
            self.skipTest('Requires GCC and the pinned framework headers')
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / 'course_orbit_render_test.exe'
            sources = [root / "src/course_camera.c", root / "src/course_geometry.c",
                       root / "src/course_sprite_view.c", root / "src/hd_tile_source.c",
                       root / "src/hd_scaler.c", root / "src/course_checker.c",
                       root / "src/course_terrain.c", root / "src/hd_image.c",
                       root / "src/host_parallel.c", root / "src/course_orbit_correspondence.c"]
            if not embedded:
                sources += [root / "src/course_orbit.c", root / "src/course_hud.c"]
            result = subprocess.run([compiler, '-std=c11', '-Wall', '-Wextra', '-Werror',
                                     '-I', str(root / 'src'), '-I', str(source),
                                     str(root / 'tests' / fixture),
                                     *map(str, sources),
                                     '-lm', '-lpthread', '-o', str(executable)], capture_output=True)
            self.assertEqual(result.returncode, 0, result.stderr.decode(errors='replace'))
            result = subprocess.run([str(executable)], capture_output=True)
            self.assertEqual(result.returncode, 0, result.stderr.decode(errors='replace'))


if __name__ == '__main__':
    unittest.main()
