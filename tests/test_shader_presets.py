"""ROM-free contract for the shared desktop GLSL shader presets."""

from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
PRESETS = ("crt-soft", "lcd-grid", "sharp", "warm-composite")


class ShaderWiringTests(unittest.TestCase):
    def test_desktop_host_opts_in_and_android_does_not(self):
        source = (ROOT / "src" / "main.c").read_text(encoding="utf-8")
        self.assertRegex(
            source,
            r"#ifndef __ANDROID__\s*\n\s*\.shader_supported\s*=\s*1,\s*\n\s*#endif",
            "the desktop SnesDesktopHostGame descriptor must expose the shader row",
        )

    def test_cmake_stages_the_shared_catalog_for_desktop_only(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertRegex(
            cmake,
            r"if\(NOT ANDROID\)\s*\n\s*snesrecomp_target_shader_presets\(KirbyDreamCourseRecomp\)\s*\nendif\(\)",
            "desktop builds must stage assets/shaders through the pinned framework helper",
        )


class ShaderDocumentationTests(unittest.TestCase):
    def test_display_shader_note_covers_presets_requirements_and_caveats(self):
        note = (ROOT / "docs" / "display-shaders.md").read_text(encoding="utf-8")
        for text in ("CRT Soft", "LCD Grid", "Sharp", "Warm Composite",
                     "assets/shaders", "_passes", ".glsl", ".glslp",
                     "Diorama Crisp", "Toy Tilt Shift", "DepthTexture", "FocusDepth",
                     "OpenGL", "SDL", "software", "Android",
                     "software HD"):
            self.assertIn(text, note)
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIn("docs/display-shaders.md", readme)
        self.assertIn("CRT Soft", readme)

    def test_shader_catalog_license_is_attributed(self):
        attribution = (ROOT / "THIRD_PARTY_ATTRIBUTION.md").read_text(encoding="utf-8")
        self.assertIn("Shared SNES shader presets", attribution)
        self.assertIn("Mega Man X Recomp", attribution)
        self.assertIn("CC0-1.0", attribution)


class ShaderReleaseTests(unittest.TestCase):
    def test_release_packaging_requires_every_bundled_shader_file(self):
        import importlib.util
        helper = ROOT / ".agents" / "skills" / "release" / "scripts" / "release.py"
        spec = importlib.util.spec_from_file_location("release_skill_shader_test", helper)
        release = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(release)
        expected = {"assets/shaders/README.md"}
        for preset in PRESETS:
            expected.add(f"assets/shaders/{preset}.glslp")
            expected.add(f"assets/shaders/_passes/{preset}-pass.glsl")
        own = ROOT / "assets" / "shaders"
        expected |= {f"assets/shaders/{path.relative_to(own).as_posix()}"
                     for path in own.rglob("*") if path.is_file()}
        self.assertEqual(release.SHADER_PRESET_FILES, expected)
        script = helper.read_text(encoding="utf-8")
        self.assertIn("Missing Windows shader presets", script)
        self.assertIn("Missing Linux shader presets", script)

    def test_android_package_contract_still_excludes_shader_presets(self):
        android = (ROOT / "tools" / "build_android.py").read_text(encoding="utf-8")
        self.assertNotIn("assets/shaders", android)


if __name__ == "__main__":
    unittest.main()
