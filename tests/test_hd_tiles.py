import unittest

from tests.native import NativeTest

PPU = ('runner/snes/ws_shadow.c', 'runner/snes/ppu_legacy.c')
UNUSED_REMOVED = ['-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections']


class HdTilesTest(NativeTest):
    def test_shared_ppu_tile_replacement(self):
        self.run_fixture('hd_tiles_test', *PPU, strict=False, flags=['-O1', *UNUSED_REMOVED])
        self.run_fixture('hd_textures_policy_test', 'tests/hd_environment_cache_probe.c',
                         'src/hd_textures.c', 'src/course_hud.c', 'src/course_view.c', *PPU,
                         strict=False, flags=['-O1', *UNUSED_REMOVED, '-Wl,--wrap=getenv'])


if __name__ == '__main__':
    unittest.main()
