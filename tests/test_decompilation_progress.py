"""Tests for decompilation.toml and tools/build_decompilation_progress.py."""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import build_decompilation_progress as bdp  # noqa: E402


class TestRepositoryRegistry(unittest.TestCase):
    def test_repo_registry_loads_and_matches_report(self) -> None:
        proj = bdp.load_project(ROOT)
        self.assertEqual(proj.metrics.total_declared_entries, 1178)
        self.assertEqual(proj.metrics.absorbed_entries, 181)
        self.assertEqual(proj.metrics.independent_entries, 997)
        self.assertEqual(proj.metrics.replacement_entries, 209)
        self.assertEqual(proj.metrics.behavioral_entries, 209)
        self.assertEqual(proj.metrics.matching_entries, 0)
        self.assertTrue(proj.metrics.bytes_bounded)
        self.assertEqual(proj.metrics.declared_bytes, 60554)
        self.assertEqual(proj.metrics.covered_bytes, 23785)
        self.assertEqual(proj.metrics.section_total_bytes, 1048576)
        self.assertEqual(proj.metrics.unclassified_bytes, 988022)
        # Recovered C reports to the presentation; nothing needs an entry_hook.
        self.assertEqual(proj.metrics.observer_hooks, [])
        source = (ROOT / "src/recovered_entries.c").read_text(encoding="utf-8")
        floors = (ROOT / "src/decomp_special_floors.c").read_text(encoding="utf-8")
        controls = (ROOT / "src/decomp_aim_controls.c").read_text(encoding="utf-8")
        self.assertEqual(proj.metrics.recovered_entries, source.count("    { 0x")
                         + floors.count("    X(0x") + controls.count("    X(0x"))

        out = ROOT / proj.report_output
        self.assertTrue(out.is_file())
        html = bdp.render_html(proj)
        self.assertEqual(html.count("<td>inventory</td>"), 1177)
        self.assertEqual(html.count("<td>interpreted</td>"), 1)
        self.assertEqual(out.read_text(encoding="utf-8"), html)
        self.assertEqual(bdp.main(["--root", str(ROOT), "--check"]), 0)


class TestPortableSectionLayout(unittest.TestCase):
    def _write_fixture(self, root: Path, replacements_toml: str) -> None:
        (root / "guest").mkdir(parents=True, exist_ok=True)
        (root / "docs").mkdir(parents=True, exist_ok=True)
        (root / "guest" / "unit.c").write_text("/* stub */\n", encoding="utf-8")
        (root / "docs" / "unit.md").write_text("# unit\n", encoding="utf-8")
        (root / "docs" / "decompilation.md").write_text("# decomp\n", encoding="utf-8")

        (root / "game.syms.toml").write_text(
            """
[[section]]
name = ".text"
rom = 0x00001000
vram = 0x80000000
size = 1000
functions = [
  { name = "func_a", vram = 0x80000000, size = 100 },
  { name = "func_a_tail", vram = 0x80000040, size = 36 },
  { name = "func_b", vram = 0x80000100, size = 200 },
  { name = "func_c", vram = 0x80000180, size = 100 },
]
""".lstrip(),
            encoding="utf-8",
        )
        (root / "game.toml").write_text(
            """
[patches]
stubs = ["func_c"]
ignored = []
""".lstrip(),
            encoding="utf-8",
        )
        (root / "decompilation.toml").write_text(
            f"""
schema_version = 1

[project]
name = "Fixture Port"
target = "Fixture (USA)"
method = "Behavior-first guest-source reconstruction"
symbols = "game.syms.toml"
recompile_config = "game.toml"
documentation = "docs/decompilation.md"

[report]
output = "docs/decompilation-progress/index.html"
title = "Fixture progress"

{replacements_toml}
""".lstrip(),
            encoding="utf-8",
        )

    def test_absorbs_and_overlap_aware_bytes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self._write_fixture(
                root,
                """
[[replacement]]
symbol = "func_a"
label = "Unit A"
unit = "unit-a"
status = "matching"
source = "guest/unit.c"
documentation = "docs/unit.md"
verification = "exact match"
absorbs = ["func_a_tail"]

[[replacement]]
symbol = "func_b"
label = "Unit B"
unit = "unit-b"
status = "behavioral"
source = "guest/unit.c"
documentation = "docs/unit.md"
verification = "oracle checked"
""",
            )
            proj = bdp.load_project(root)
            m = proj.metrics
            self.assertEqual(m.total_declared_entries, 4)
            self.assertEqual(m.absorbed_entries, 1)
            self.assertEqual(m.independent_entries, 3)
            self.assertEqual(m.replacement_entries, 2)
            self.assertEqual(m.matching_entries, 1)
            self.assertEqual(m.behavioral_entries, 1)
            self.assertEqual(m.stub_entries, 1)
            self.assertTrue(m.bytes_bounded)
            # func_a (0..100) absorbs func_a_tail (64..100) -> 100 unique bytes.
            # func_b (256..456) overlaps func_c (384..484) by 72 bytes.
            # Union of all declared: [0,100) U [256,484) = 100 + 228 = 328 bytes.
            self.assertEqual(m.declared_bytes, 328)
            # Covered by replacements: [0,100) U [256,456) = 300 bytes.
            self.assertEqual(m.covered_bytes, 300)
            self.assertEqual(m.matched_bytes, 100)
            # Overlapping bytes: tail(36) + func_b∩func_c(72) = 108 bytes.
            self.assertEqual(m.overlapping_bytes, 108)
            # Mixed-source bytes: func_b (source) ∩ func_c (non-source) = 72 bytes.
            self.assertEqual(m.mixed_source_bytes, 72)
            self.assertEqual(m.unclassified_bytes, 1000 - 328)

            html_text = bdp.render_html(proj)
            self.assertIn("Unit A", html_text)
            self.assertIn("Unit B", html_text)
            self.assertIn("300 / 328 declared bytes", html_text)

    def test_invalid_status_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self._write_fixture(
                root,
                """
[[replacement]]
symbol = "func_a"
label = "Unit A"
unit = "unit-a"
status = "partial"
source = "guest/unit.c"
documentation = "docs/unit.md"
verification = "nope"
""",
            )
            with self.assertRaisesRegex(ValueError, "invalid status"):
                bdp.load_project(root)

    def test_unknown_symbol_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self._write_fixture(
                root,
                """
[[replacement]]
symbol = "func_missing"
label = "Missing"
unit = "missing"
status = "behavioral"
source = "guest/unit.c"
documentation = "docs/unit.md"
verification = "nope"
""",
            )
            with self.assertRaisesRegex(ValueError, "not found"):
                bdp.load_project(root)

    def test_missing_source_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self._write_fixture(
                root,
                """
[[replacement]]
symbol = "func_a"
label = "Unit A"
unit = "unit-a"
status = "behavioral"
source = "guest/does_not_exist.c"
documentation = "docs/unit.md"
verification = "nope"
""",
            )
            with self.assertRaisesRegex(ValueError, "source file not found"):
                bdp.load_project(root)


class TestSnesFuncLayout(unittest.TestCase):
    def test_entry_hooks_do_not_count_as_replacements(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "recomp").mkdir()
            (root / "docs").mkdir()
            (root / "docs" / "decompilation.md").write_text("# decomp\n", encoding="utf-8")
            (root / "recomp" / "symbols.toml").write_text(
                """
[[func]]
name = "I_RESET"
addr = "ff00"
bank = 0
emit = false
note = "RESET"
""".lstrip(),
                encoding="utf-8",
            )
            (root / "recomp" / "bank00.cfg").write_text(
                """
bank = 0
entry_hook 8823 KdcObserveSprites
""".lstrip(),
                encoding="utf-8",
            )
            (root / "decompilation.toml").write_text(
                """
schema_version = 1

[project]
name = "SNES Fixture"
target = "SNES (USA)"
method = "Behavior-first guest-source reconstruction"
symbols = "recomp/symbols.toml"
recompile_config = "recomp/bank00.cfg"
documentation = "docs/decompilation.md"

[report]
output = "docs/decompilation-progress/index.html"
title = "SNES Fixture progress"
""".lstrip(),
                encoding="utf-8",
            )
            proj = bdp.load_project(root)
            self.assertEqual(proj.metrics.replacement_entries, 0)
            self.assertFalse(proj.metrics.bytes_bounded)
            self.assertEqual(len(proj.metrics.observer_hooks), 1)
            self.assertEqual(proj.metrics.observer_hooks[0].handler, "KdcObserveSprites")


    def test_inventory_ranges_use_physical_bank_sections(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "recomp").mkdir()
            (root / "docs").mkdir()
            (root / "docs" / "decompilation.md").write_text("# decomp\n", encoding="utf-8")
            (root / "recomp" / "bank00.cfg").write_text("bank = 0\n", encoding="utf-8")
            (root / "recomp" / "symbols.toml").write_text(
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x100
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x100
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 8
ranges = ["8000..8008:code"]

[[func]]
name = "KdcFn_808004"
addr = "8004"
bank = 0x80
emit = false
inventory = true
size = 4
ranges = ["8004..8008:code"]

[[func]]
name = "KdcFn_008000"
addr = "8000"
bank = 0x00
emit = false
inventory = true
size = 2
ranges = ["8000..8002:code"]

[[func]]
name = "KdcFn_809000"
addr = "9000"
bank = 0x80
emit = false
inventory = true
size = 4
ranges = ["9000..9004:code"]
""".lstrip(),
                encoding="utf-8",
            )
            (root / "decompilation.toml").write_text(
                """
schema_version = 1

[project]
name = "SNES Fixture"
target = "SNES (USA)"
method = "Behavior-first guest-source reconstruction"
symbols = "recomp/symbols.toml"
recompile_config = "recomp/bank00.cfg"
documentation = "docs/decompilation.md"

[report]
output = "docs/decompilation-progress/index.html"
title = "SNES Fixture progress"
""".lstrip(),
                encoding="utf-8",
            )
            proj = bdp.load_project(root)
            metrics = proj.metrics
            self.assertTrue(metrics.bytes_bounded)
            self.assertEqual(metrics.section_total_bytes, 0x100)
            self.assertEqual(metrics.declared_bytes, 12)
            self.assertEqual(metrics.overlapping_bytes, 6)
            self.assertEqual(metrics.unclassified_bytes, 0x100 - 12)
            self.assertEqual([section.name for section in proj.sections], ["bank00"])
            self.assertEqual({symbol.section for symbol in proj.symbols}, {"bank00"})

if __name__ == "__main__":
    unittest.main()
