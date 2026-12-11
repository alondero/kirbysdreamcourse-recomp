"""Repository-side RecompLauncher integration contract.

Mirrors the Lamborghini PR #467 contract, adapted to Kirby facts: two
supported ROMs, an INI config, OpenGL, and a parser that lives in the
SNESRecomp framework patch stack instead of this repo's src/.
The `mods`/`folders` declaration is deliberately not pinned here; it is
tracked in issue #183 because the schema loader enum (nrm/otr/hmm) does
not describe SNESRecomp `.snesmod` catalogs.
"""

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
USA_SIZE = 1_048_576
USA_CRC32 = "df8153d9"
USA_SHA256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
JAPAN_SIZE = 1_310_720
JAPAN_CRC32 = "2a24fc9b"
JAPAN_SHA256 = "6c59767463e3d210dc24b5b341cc13b4972b07cec6ba70863b9a5c0af3b3b40a"
PATCH = ROOT / "patches" / "snesrecomp-launcher-integration.patch"


def manifest():
    return json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))


def patch_text():
    return PATCH.read_text(encoding="utf-8")


class LauncherManifestTests(unittest.TestCase):
    def test_game_input_identifies_both_supported_copies(self):
        data = manifest()
        self.assertEqual(data["format"], 1)
        self.assertEqual(data["repo"], "alondero/kirbysdreamcourse-recomp")
        self.assertNotIn("game", data)
        inputs = [entry for entry in data["inputs"] if entry.get("role") == "game"]
        self.assertEqual(len(inputs), 1)
        game = inputs[0]
        self.assertEqual(game["id"], "game")
        self.assertEqual(
            {ext for fmt in game["formats"] for ext in fmt["extensions"]},
            {"sfc", "smc"},
        )
        self.assertEqual(game["dumps"], [
            {"name": "Kirby's Dream Course (USA)", "size": USA_SIZE, "crc32": USA_CRC32},
            {"name": "Kirby Bowl (Japan)", "size": JAPAN_SIZE, "crc32": JAPAN_CRC32},
        ])

    def test_start_uses_launcher_flags_and_one_data_root(self):
        data = manifest()
        self.assertEqual(data["start"]["program"],
                         ["KirbyDreamCourseRecomp.exe", "start.sh"])
        self.assertEqual(data["start"]["args"],
                         ["--game", "{input:game}", "--data", "{data}", "--no-update-check"])

    def test_system_config_and_save_contract_is_present(self):
        data = manifest()
        self.assertEqual(data["system"]["windows"]["version"], "10")
        self.assertEqual(data["system"]["windows"]["graphics"], {"opengl": "3.3"})
        self.assertEqual(data["system"]["linux"]["glibc"], "2.39")
        self.assertEqual(data["system"]["linux"]["graphics"], {"opengl": "3.3"})
        self.assertEqual(data["config"][0]["format"], "ini")
        self.assertEqual(data["config"][0]["file"], [{"path": "{data}/config.ini"}])
        self.assertEqual(data["saves"], ["{data}/saves"])
        for setting in data["settings"]:
            self.assertEqual(setting.get("in", "main"), "main")
            self.assertIn("choices", setting)
            self.assertIn("defaults", setting)


class LauncherParserPatchTests(unittest.TestCase):
    """The host parser is framework code; pin the contract in our patch."""

    def test_aliases_and_equals_forms_are_accepted(self):
        patch = patch_text()
        for marker in ('"--data-dir"', '"--game="', '"--rom="',
                       '"--data="', '"--data-dir="', '"--portable"', '"--play"'):
            self.assertIn(marker, patch)

    def test_duplicate_rom_and_data_flags_are_rejected(self):
        patch = patch_text()
        self.assertIn("only one ROM path", patch)
        self.assertIn("only one data directory", patch)
        self.assertIn("--portable and --data/--data-dir cannot be used together", patch)

    def test_no_update_check_and_data_anchor_are_present(self):
        patch = patch_text()
        self.assertIn('"--no-update-check"', patch)
        self.assertIn("snesrecomp_anchor_to_data_dir", patch)
        self.assertIn("RECOMPLAUNCHER_DATA", patch)

    def test_hole_editor_slots_follow_the_user_data_dir(self):
        source = (ROOT / "src" / "hole_editor.c").read_text(encoding="utf-8")
        self.assertIn("snesrecomp_user_dir_path(leaf", source)
        self.assertNotIn("snesrecomp_exe_dir_path(leaf", source)


class HostParserCompileTests(unittest.TestCase):
    """Compile and run the real patched parser (skips without GCC/framework)."""

    def test_host_launcher_integration_harness(self):
        framework = Path(os.environ.get("SNESRECOMP_ROOT", ROOT / "local" / "guarded-framework"))
        source = framework / "runner" / "src"
        compiler = shutil.which("gcc")
        if not compiler or not (source / "host_args.c").exists():
            self.skipTest("Requires GCC and the patched pinned framework")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / ("host_test.exe" if os.name == "nt" else "host_test")
            command = [compiler, "-std=c11", "-O1",
                       f"-I{source}", f"-I{source / 'snes'}",
                       str(ROOT / "tests" / "host_launcher_integration_test.c"),
                       str(source / "host_args.c"), str(source / "host_paths.c"),
                       str(source / "snes" / "tier2_capture.c"), str(source / "sha256.c"),
                       "-lm", "-o", str(exe)]
            compiled = subprocess.run(command, capture_output=True, text=True, timeout=180)
            self.assertEqual(compiled.returncode, 0, compiled.stdout + compiled.stderr)
            env = {k: v for k, v in os.environ.items()
                   if not k.startswith(("SNESRECOMP_", "SDL_")) and k != "RECOMPLAUNCHER_DATA"}
            result = subprocess.run([str(exe)], env=env, cwd=directory,
                                    capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("ok: launcher integration host args", result.stdout)


class ReleasePackagingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.workflow = (ROOT / ".github" / "workflows" / "build-release.yml").read_text(
            encoding="utf-8")

    def test_changelog_input_is_required_when_publishing(self):
        self.assertIn("changelog:", self.workflow)
        # Both platform validate steps must refuse a publish without notes.
        windows = self.workflow.split("  build-windows:", 1)[1].split("  build-linux:", 1)[0]
        linux = self.workflow.split("  build-linux:", 1)[1].split("  release:", 1)[0]
        self.assertIn("RELEASE_CHANGELOG", windows)
        self.assertIn("RELEASE_CHANGELOG", linux)

    def test_release_tags_drive_versioned_asset_names(self):
        version = "kirbysdreamcourse-recomp-${{ steps.inputs.outputs.version }}"
        self.assertIn(f"{version}-windows-x64.zip", self.workflow)
        self.assertIn(f"{version}-linux-x64.tar.gz", self.workflow)
        self.assertIn(f"{version}-android-arm64.apk", self.workflow)

    def test_desktop_archives_are_portable_and_include_the_manifest(self):
        self.assertIn("runs-on: ubuntu-24.04", self.workflow)
        self.assertNotIn(".msi", self.workflow.lower())
        # Packaging (not the workflow text) stages the manifest beside the EXE.
        staging = (ROOT / ".agents" / "skills" / "release" / "scripts" / "release.py").read_text(
            encoding="utf-8")
        self.assertIn('shutil.copy2(root / "recomplauncher.json"', staging)

    def test_release_notes_cover_platforms_and_required_copies(self):
        release = self.workflow.split("\n  release:", 1)[1]
        self.assertIn("--notes-file", release)
        for text in ("Supported platforms", "Windows x64", "Linux x64", "Android arm64",
                     "Required game copy", USA_CRC32, USA_SHA256,
                     JAPAN_CRC32, JAPAN_SHA256, "RELEASE_CHANGELOG", "Changelog"):
            self.assertIn(text, release)


class ReadmeLauncherDocumentationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.readme = (ROOT / "README.md").read_text(encoding="utf-8")

    def test_rom_copy_table_is_near_the_top(self):
        before_play = self.readme.split("## Play the release", 1)[0]
        for text in ("Supported game copy", "1,048,576", USA_CRC32, USA_SHA256,
                     "1,310,720", JAPAN_CRC32, JAPAN_SHA256, ".sfc", ".smc"):
            self.assertIn(text, before_play)

    def test_launcher_cli_integration_is_documented(self):
        for text in ("KirbyDreamCourseRecomp.exe", "./start.sh",
                     "--game", "--rom", "--data", "--data-dir", "--no-update-check",
                     "--portable", "portable.txt", "recompdata",
                     "RECOMPLAUNCHER_DATA", "--play"):
            self.assertIn(text, self.readme)

    def test_feature_and_status_summary_is_explicit(self):
        for text in ("Frame rate:", "Widescreen:", "HD textures:", "Mods:",
                     "Local multiplayer:", "Online play:", "Steam Deck:",
                     "Completeness:", "AI-assisted"):
            self.assertIn(text, self.readme)


class ReleaseReadmeDocumentationTests(unittest.TestCase):
    def test_release_readmes_document_the_launcher_flags(self):
        for name in ("tools/release-readme.txt", "tools/release-readme-linux.txt"):
            text = (ROOT / name).read_text(encoding="utf-8")
            with self.subTest(name=name):
                for flag in ("--game", "--data", "--data-dir", "--no-update-check"):
                    self.assertIn(flag, text)

    def test_release_doc_mentions_the_changelog_input(self):
        text = (ROOT / "docs" / "release.md").read_text(encoding="utf-8")
        self.assertIn("changelog", text)


if __name__ == "__main__":
    unittest.main()
