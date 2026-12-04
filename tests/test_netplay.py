import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class NetplayBuildIntegrationTest(unittest.TestCase):
    def test_cmake_enables_netplay_with_ice_after_the_launcher(self):
        text = (ROOT / 'CMakeLists.txt').read_text(encoding='utf-8')
        launcher = text.index('recomp_target_launcher_ui(KirbyDreamCourseRecomp CONSOLE snes)')
        ice = text.index('SNESRECOMP_NET_ICE')
        enable = text.index('snesrecomp_enable_recomp_net(KirbyDreamCourseRecomp)')
        self.assertLess(launcher, ice)
        self.assertLess(ice, enable)

    def test_setup_initializes_the_exact_netplay_submodules(self):
        text = (ROOT / 'tools/setup.py').read_text(encoding='utf-8')
        self.assertIn('lib/recomp-net', text)
        self.assertIn('lib/retcomm-rbengine', text)
        self.assertIn('8c76fb643339144a3a84d5ba8f5defe6250dcd26', text)
        self.assertIn('2a03e73693acee0fb78076ea058642c931bef12e', text)
        self.assertIn('submodule', text)
        for tool in ('CMAKE_MAKE_PROGRAM', 'CMAKE_C_COMPILER', 'CMAKE_CXX_COMPILER', 'CMAKE_AR', 'CMAKE_RANLIB'):
            self.assertIn(tool, text)

    def test_framework_patch_lets_the_game_publish_the_final_modset(self):
        setup = (ROOT / 'tools/setup.py').read_text(encoding='utf-8')
        self.assertIn('netplay-ready-modset', setup)
        patch = ROOT / 'patches/snesrecomp-netplay-ready-modset.patch'
        self.assertTrue(patch.is_file())
        text = patch.read_text(encoding='utf-8')
        self.assertIn('snes_netplay_rb_set_modset', text)
        self.assertIn('netplay_ready', text)
        self.assertIn('game_save_root', text)
        self.assertIn('RtlSaveRoot', text)


class NetplayGameIntegrationTest(unittest.TestCase):
    def test_stateful_custom_modes_are_gated_from_the_guest_menus(self):
        practice = (ROOT / 'src/practice.c').read_text(encoding='utf-8')
        self.assertIn('KdcNetplayGated', practice)
        root_menu = re.search(r'static void RootMenu\(.*?\n}\n', practice, re.DOTALL)
        submenu = re.search(r'static void TwoPlayerSubmenu\(.*?\n}\n', practice, re.DOTALL)
        self.assertIsNotNone(root_menu)
        self.assertIsNotNone(submenu)
        self.assertIn('KdcNetplayGated', root_menu.group(0))
        self.assertIn('KdcNetplayGated', submenu.group(0))

    def test_netplay_publishes_identity_modset_and_the_extra_state_digest(self):
        source = (ROOT / 'src/netplay.c').read_text(encoding='utf-8')
        for required in (
            'snes_netplay_rb_set_identity',
            'snes_netplay_rb_set_modset',
            'snes_state_digest_set_extra',
            'KdcGameDigestExtra',
            'saves/netplay/kirby',
            'KdcNetplayShutdown',
            'snes_state_digest_set_extra(NULL)',
        ):
            self.assertIn(required, source)

    def test_shutdown_hook_restores_offline_menu_state(self):
        source = (ROOT / 'src/main.c').read_text(encoding='utf-8')
        self.assertIn('.on_shutdown', source)
        self.assertIn('KdcNetplayShutdown', source)

    def test_game_extra_digest_uses_the_snapshot_serializer(self):
        source = (ROOT / 'src/game_rtl.c').read_text(encoding='utf-8')
        self.assertIn('GameWriteExtra', source)
        self.assertIn('GameWriteDigestExtra', source)
        self.assertIn('KdcGameDigestExtra', source)
        self.assertIn('crc32_update', source)
        digest = re.search(r'static void GameWriteDigestExtra\(.*?\n\}\n', source, re.DOTALL)
        self.assertIsNotNone(digest)
        self.assertNotIn('RtlSaveExecutionState', digest.group(0))


if __name__ == '__main__':
    unittest.main()
