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
        # Patches edit submodule files, so each rebuild must restore their pinned contents.
        # LF patches must match LF submodule files even where git's global core.autocrlf is true.
        self.assertIn('"-c", "core.autocrlf=false", "-C", framework, "submodule", "update", "--init", "--recursive", "--force"', text)
        for tool in ('CMAKE_MAKE_PROGRAM', 'CMAKE_C_COMPILER', 'CMAKE_CXX_COMPILER', 'CMAKE_AR', 'CMAKE_RANLIB'):
            self.assertIn(tool, text)

    def test_online_match_diagnostics_name_the_lobby_ice_path(self):
        # Online lobbies hand the waiting room's ICE agents to the match with
        # use_ice off, so diagnostics must treat ice_hub as ICE too.
        setup = (ROOT / 'tools/setup.py').read_text(encoding='utf-8')
        patches = re.search(r'^PATCHES = \((.*?)^\)', setup, re.DOTALL | re.MULTILINE)
        self.assertIsNotNone(patches)
        self.assertIn('"netplay-ice-hub-diag"', patches.group(1))
        patch = (ROOT / 'patches/snesrecomp-netplay-ice-hub-diag.patch').read_text(encoding='utf-8')
        runner, session = patch.split('+++ b/lib/recomp-net/src/session/rnet_session.c')
        self.assertIn('+++ b/runner/src/netplay/snes_netplay.c', runner)
        self.assertEqual(runner.count('+    if (!g_np.use_ice && !g_np.ice_hub)'), 3)
        self.assertIn('+    if ((use_ice || cfg->transport_ice_hub) && snes_lobby_connected() && snes_lobby_in_lobby()) {', runner)
        self.assertIn('+            snes_netplay_transport_name(), bind_esc, peer_esc,', runner)
        self.assertIn('+                rnet_ice_agent_selected_info(s->ice_hub[i], out->ice_path, sizeof(out->ice_path),', session)

    def test_every_build_retries_sign_in_polls_through_network_loss(self):
        setup = (ROOT / 'tools/setup.py').read_text(encoding='utf-8')
        patches = re.search(r'^PATCHES = \((.*?)^\)', setup, re.DOTALL | re.MULTILINE)
        self.assertIsNotNone(patches)
        self.assertIn('"netplay-signin-retry"', patches.group(1))
        self.assertTrue((ROOT / 'patches/snesrecomp-netplay-signin-retry.patch').is_file())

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


class NetplayAndroidTest(unittest.TestCase):
    def test_android_native_log_reaches_logcat(self):
        # Netplay, lobby and sign-in report through stdout/stderr, which Android discards.
        source = (ROOT / 'src/main.c').read_text(encoding='utf-8')
        forward = re.search(r'static void ForwardStdioToLogcat\(void\)\s*\{(.*?)\n\}', source, re.DOTALL)
        self.assertIsNotNone(forward)
        self.assertIn('dup2(log_pipe[1], STDOUT_FILENO)', forward.group(1))
        self.assertIn('dup2(log_pipe[1], STDERR_FILENO)', forward.group(1))
        self.assertIn('__android_log_write(', source)
        main = source[source.index('int main(int argc, char **argv)'):]
        self.assertIn('ForwardStdioToLogcat();', main[:main.index('#endif')])

    def test_android_keeps_mods_in_the_writable_app_folder(self):
        # The app process starts from read-only /system/bin, so mods there are unavailable
        # and a host's mod packages cannot reach an Android guest.
        setup = (ROOT / 'tools/setup.py').read_text(encoding='utf-8')
        android = re.search(r'if android:\s*patches\.extend\(\((.*?)\)\)', setup, re.DOTALL)
        self.assertIsNotNone(android)
        self.assertIn('"android-mods"', android.group(1))
        patch = (ROOT / 'patches/snesrecomp-android-mods.patch').read_text(encoding='utf-8')
        self.assertIn('+++ b/runner/src/desktop/host_main.c', patch)
        self.assertIn('+#ifdef __ANDROID__', patch)
        self.assertIn('+    mods_in_cwd = 1;', patch)
        self.assertIn('+    if (mods_in_cwd || snesrecomp_exe_dir_path(SNES_MOD_CATALOG_ROOT, mods_dir, sizeof(mods_dir))) {', patch)

    def test_android_app_may_open_network_sockets(self):
        manifest = (ROOT / 'android/app/src/main/AndroidManifest.xml').read_text(encoding='utf-8')
        self.assertIn('<uses-permission android:name="android.permission.INTERNET"/>', manifest)

    def test_android_build_skips_the_glibc_only_statics_probe(self):
        setup = (ROOT / 'tools/setup.py').read_text(encoding='utf-8')
        android_patches = re.search(r'if android:\s*\n\s*patches\.extend\(\((.*?)\)\)', setup)
        self.assertIsNotNone(android_patches)
        self.assertIn('"android-netplay"', android_patches.group(1))
        patch = (ROOT / 'patches/snesrecomp-android-netplay.patch').read_text(encoding='utf-8')
        self.assertIn('+++ b/runner/src/netplay/snes_rb_probe.c', patch)
        self.assertIn('-#if defined(__linux__) && defined(__GNUC__)', patch)
        self.assertIn('+#if defined(__linux__) && defined(__GNUC__) && !defined(__ANDROID__)', patch)

    def test_android_discord_sign_in_opens_the_browser_through_sdl(self):
        patch = (ROOT / 'patches/snesrecomp-android-netplay.patch').read_text(encoding='utf-8')
        opener = re.search(r'\+\+\+ b/lib/recomp-net/src/auth/rnet_open_url\.c\n(.*?)(?=\n--- a/|\Z)',
                           patch, re.DOTALL)
        self.assertIsNotNone(opener)
        self.assertIn('+#elif !defined(__ANDROID__)', opener.group(1))
        self.assertIn('rnet_platform_open_url(const char *url) __attribute__((weak))', opener.group(1))
        self.assertIn('+#if defined(__ANDROID__)', opener.group(1))
        host = re.search(r'\+\+\+ b/runner/src/netplay/snes_host_lobby\.c\n(.*?)(?=\n--- a/|\Z)',
                         patch, re.DOTALL)
        self.assertIsNotNone(host)
        self.assertIn('+int rnet_platform_open_url(const char *url)', host.group(1))
        self.assertIn('SDL_OpenURL(url)', host.group(1))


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
