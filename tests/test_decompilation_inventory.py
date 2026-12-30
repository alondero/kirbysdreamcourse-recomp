"""Tests for the Stage 0 whole-ROM inventory validator."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import tomllib
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
AUDIT = ROOT / "tools" / "audit_decompilation_inventory.py"


def run_audit(root: Path, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(AUDIT), "--root", str(root), *args],
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )


class TestInventoryValidator(unittest.TestCase):
    def write_fixture(self, root: Path, symbols: str) -> None:
        (root / "recomp").mkdir(parents=True)
        (root / "recomp" / "symbols.toml").write_text(symbols.lstrip(), encoding="utf-8")

    def test_valid_whole_rom_inventory_passes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "I_RESET"
addr = "ff00"
bank = 0x00
emit = false
size = 6
entry_m = 1
entry_x = 1
boundary = "complete"
evidence = ["native-analysis"]
terminal = "JMP"
note = "Emulation RESET vector ($FFFC)"
""",
            )
            result = run_audit(root)
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            self.assertIn("inventory ok", result.stdout)

    def test_missing_whole_rom_inventory_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[[func]]
name = "I_RESET"
addr = "ff00"
bank = 0
emit = false
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("[inventory]", result.stderr)

    def test_lorom_physical_alias_overlap_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_008000"
addr = "8000"
bank = 0x00
emit = false
size = 4

[[func]]
name = "KdcFn_A08002"
addr = "8002"
bank = 0xA0
emit = false
size = 4
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("overlap", result.stderr)

    def test_inventory_banks_must_cover_rom_without_overlap(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 2

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x4000
mirror_banks = [0x00, 0x80]

[[inventory_bank]]
bank = 0x01
offset = 0x000000
size = 0x4000
mirror_banks = [0x01, 0x81]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 1
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("overlap", result.stderr)

    def test_lorom_mirror_banks_must_alias_the_physical_bank(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x10000
mapper = "fast_lorom"
physical_banks = 2

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80, 0x99]

[[inventory_bank]]
bank = 0x01
offset = 0x008000
size = 0x8000
mirror_banks = [0x01, 0x81]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 1
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("does not alias physical bank", result.stderr)

    def test_inventory_rom_hash_must_be_sha256_hex(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "not-a-sha256"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 1
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("rom_sha256", result.stderr)

    def test_inventory_only_symbol_cannot_emit(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = true
inventory = true
size = 10
entry_m = 1
entry_x = 1
boundary = "complete"
evidence = ["native-analysis"]
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("inventory-only", result.stderr)

    def test_complete_function_requires_widths_and_terminal(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 10
entry_m = 1
entry_x = 1
boundary = "complete"
evidence = ["native-analysis"]
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("terminal", result.stderr)

    def test_noncontiguous_ranges_define_size_and_pass(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 12
ranges = ["8000..8008:code", "8010..8014:code+dispatch-table"]
entry_m = 0
entry_x = 1
boundary = "complete"
terminals = ["RTL"]
evidence = ["native-analysis"]
variants = [{ m = 0, x = 1, exit_m = 0, exit_x = 1, boundary = "complete" }]
""",
            )
            result = run_audit(root)
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)

    def test_entry_may_be_inside_a_backward_branch_range(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808010"
addr = "8010"
bank = 0x80
emit = false
inventory = true
size = 20
ranges = ["8000..8014:code"]
entry_m = 0
entry_x = 0
boundary = "complete"
terminals = ["RTS"]
evidence = ["native-analysis"]
""",
            )
            result = run_audit(root)
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)

    def test_range_size_mismatch_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 9
ranges = ["8000..8008:code"]
entry_m = 0
entry_x = 1
boundary = "partial"
evidence = ["native-analysis"]
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("size", result.stderr)

    def test_declared_overlap_group_allows_shared_tail(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[inventory_overlap]]
kind = "shared-control-flow"
members = ["KdcFn_808000", "KdcFn_808004"]
note = "The second entry joins the first function's tail."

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
""",
            )
            result = run_audit(root)
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)

    def test_overlap_group_must_cover_every_overlapping_pair(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[inventory_overlap]]
kind = "shared-control-flow"
members = ["KdcFn_808000", "KdcFn_808004"]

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
name = "KdcFn_808006"
addr = "8006"
bank = 0x80
emit = false
inventory = true
size = 2
ranges = ["8006..8008:code"]
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("overlap", result.stderr)

    def test_function_exit_widths_must_appear_together(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 1
entry_m = 1
entry_x = 1
exit_m = 1
boundary = "complete"
evidence = ["native-analysis"]
terminals = ["RTL"]
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("exit_m and exit_x", result.stderr)

    def test_complete_function_cannot_have_unresolved_transfers(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 3
ranges = ["8000..8003:code"]
entry_m = 0
entry_x = 0
boundary = "complete"
terminals = ["JMP"]
evidence = ["native-analysis"]
unresolved = ["808000:unresolved_indirect"]
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("unresolved", result.stderr)

    def test_unsupported_classification_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 1
ranges = ["8000..8001:code"]
classification = "magic"
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("classification", result.stderr)

    def test_variants_must_match_primary_widths(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.write_fixture(
                root,
                """
[inventory]
schema_version = 1
rom_sha256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
rom_size = 0x8000
mapper = "fast_lorom"
physical_banks = 1

[[inventory_bank]]
bank = 0x00
offset = 0x000000
size = 0x8000
mirror_banks = [0x00, 0x80]

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 4
ranges = ["8000..8004:code"]
entry_m = 0
entry_x = 1
boundary = "complete"
terminals = ["RTL"]
evidence = ["native-analysis"]
variants = [{ m = 1, x = 1, boundary = "complete" }]
""",
            )
            result = run_audit(root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("primary", result.stderr)


class TestInventoryGenerator(unittest.TestCase):
    def write_fixture(self, root: Path, symbols: str) -> None:
        (root / "recomp").mkdir(parents=True)
        (root / "recomp" / "symbols.toml").write_text(symbols.lstrip(), encoding="utf-8")

    def test_static_edge_source_is_the_decoded_entry_not_the_call_site(self) -> None:
        framework = ROOT / "local" / "guarded-framework"
        if not (framework / "recompiler" / "v2" / "decoder.py").is_file():
            self.skipTest("pinned patched framework is not prepared")
        import importlib
        import sys as test_sys

        test_sys.path.insert(0, str(framework / "recompiler"))
        import snes65816  # type: ignore[import-not-found]
        import v2.decoder as decoder  # type: ignore[import-not-found]

        generator = importlib.import_module("tools.generate_decompilation_inventory")
        rom = bytearray(0x8000)
        rom[0:5] = bytes([0xEA, 0xEA, 0x20, 0x10, 0x80])  # NOP; NOP; JSR $8010
        rom[5] = 0x6B  # RTL
        rom[0x10] = 0x60  # RTS
        graph = decoder.decode_function(rom, 0x80, 0x8000, 1, 1)
        edges, _unresolved = generator._extract_edges(graph, snes65816, 1)
        call = next(edge for edge in edges if edge.kind == "direct_call")
        self.assertEqual(call.source.pc24, 0x808000)
        self.assertEqual(call.site, 0x808002)
        self.assertEqual(call.target.pc24, 0x808010)
        callers = generator.invert_static_callers(
            [call],
            {0x808000: "KdcFn_808000", 0x808010: "KdcFn_808010"},
        )
        self.assertEqual(callers, {0x808010: ["KdcFn_808000@808002:direct_call"]})

    def test_shared_exact_exit_is_rendered_for_all_width_variants(self) -> None:
        import importlib

        generator = importlib.import_module("tools.generate_decompilation_inventory")
        row = generator.Row(
            pc24=0x808000,
            variants=[
                {"m": 0, "x": 0, "exit_m": 1, "exit_x": 0, "boundary": "complete"},
                {"m": 0, "x": 1, "exit_m": 1, "exit_x": 0, "boundary": "complete"},
            ],
            ranges=[(0x808000, 0x808001, frozenset({"code"}))],
            terminals={"RTS"},
            unresolved=set(),
            caveats=set(),
            entry_class="direct-call",
            evidence={"native-analysis"},
        )
        text = generator.render_inventory(
            "0" * 64,
            0x8000,
            1,
            {0x808000: row},
            {0x808000: "KdcFn_808000"},
            {},
            [],
            {},
        )
        self.assertIn("exit_m = 1\nexit_x = 0\n", text)

    def test_stride_runway_detection_uses_high_execution_bank(self) -> None:
        import importlib

        generator = importlib.import_module("tools.generate_decompilation_inventory")
        rom = bytearray(0x8000)
        # ADC #$9000 / PHA / SEP #$30 / RTS dispatches to $9001 + 3*n.
        rom[0x0000:0x0008] = bytes([0x69, 0x00, 0x90, 0x48, 0xE2, 0x30, 0x60, 0xEA])
        base = 0x9001
        for index in range(4):
            pos = base - 0x8000 + index * 3
            store = 0x0601 + index * 4
            rom[pos:pos + 3] = bytes([0x8D, store & 0xFF, store >> 8])
        runways = generator.detect_stride_runways(bytes(rom), 1)
        self.assertEqual(len(runways), 1)
        self.assertEqual(runways[0].bank, 0x80)
        self.assertEqual(runways[0].base, 0x809001)
        self.assertEqual(runways[0].count, 4)

    def test_generated_stride_runway_uses_transfer_widths(self) -> None:
        framework = ROOT / "local" / "guarded-framework"
        if not (framework / "recompiler" / "v2" / "decoder.py").is_file():
            self.skipTest("pinned patched framework is not prepared")
        import hashlib
        import shutil
        if shutil.which("cargo") is None:
            self.skipTest("cargo is required to build the native analyzer")

        rom = bytearray(0x8000)
        # $80:8000 reaches a computed PHA/RTS runway with M=1,X=0 at transfer.
        rom[0x0000:0x000C] = bytes([
            0xC2, 0x20,              # REP #$20
            0x69, 0x00, 0x90,        # ADC #$9000; RTS targets $9001 + 3*n
            0x48,                    # PHA
            0xE2, 0x20,              # SEP #$20
            0xC2, 0x10,              # REP #$10
            0x60,                    # computed RTS
            0xEA,
        ])
        base = 0x9001
        for index in range(4):
            pos = base - 0x8000 + index * 3
            store = 0x0601 + index * 4
            rom[pos:pos + 3] = bytes([0x8D, store & 0xFF, store >> 8])
        tail = base + 12
        rom[tail - 0x8000:tail - 0x8000 + 4] = bytes([0xA0, 0x34, 0x12, 0x6B])  # LDY #$1234; RTL in X=0
        rom[0x7F00:0x7F04] = bytes([0x5C, 0x00, 0x80, 0x80])
        rom[0x7F06] = 0x40
        rom[0x7FFC] = 0x00
        rom[0x7FFD] = 0xFF
        rom[0x7FEA] = 0x06
        rom[0x7FEB] = 0xFF
        rom[0x7FEE] = 0xFF
        rom[0x7FEF] = 0xFF
        digest = hashlib.sha256(rom).hexdigest()

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            rom_path = root / "runway.sfc"
            rom_path.write_bytes(rom)
            out = root / "recomp" / "symbols.toml"
            result = subprocess.run(
                [
                    sys.executable,
                    str(ROOT / "tools" / "generate_decompilation_inventory.py"),
                    "--root", str(ROOT),
                    "--rom", str(rom_path),
                    "--out", str(out),
                    "--expected-sha256", digest,
                    "--physical-banks", "1",
                ],
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            text = out.read_text(encoding="utf-8")
            row_start = text.index('name = "KdcFn_808000"')
            row_end = text.find('[[func]]', row_start)
            row = text[row_start:row_end if row_end >= 0 else len(text)]
            self.assertIn('structural-pattern', row)
            self.assertIn('ranges = ["8000..800b:code", "9001..900d:runway", "900d..9011:runway-tail"]', row)
            self.assertIn('terminals = ["RTL"]', row)

    def test_generates_inventory_from_synthetic_lorom(self) -> None:
        framework = ROOT / "local" / "guarded-framework"
        if not (framework / "recompiler" / "v2" / "decoder.py").is_file():
            self.skipTest("pinned patched framework is not prepared")
        import shutil
        if shutil.which("cargo") is None:
            self.skipTest("cargo is required to build the native analyzer")
        import hashlib

        rom = bytearray(0x8000)
        # $80:8000 JSR $8010; JSL $808060; JML $808020. $80:8010 RTS;
        # $80:8020 loops forever; $80:8060 has one RTL path and one unresolved indirect jump.
        rom[0x0000:0x000B] = bytes([0x20, 0x10, 0x80, 0x22, 0x60, 0x80, 0x80, 0x5C, 0x20, 0x80, 0x80])
        rom[0x0010] = 0x60
        rom[0x0060:0x0066] = bytes([0xF0, 0x03, 0x6C, 0x34, 0x12, 0x6B])
        rom[0x0020:0x0022] = bytes([0x80, 0xFE])
        # RESET jumps to the high canonical bank; NMI is a bare RTI. IRQ reaches
        # a branch into non-ROM low memory, which must not be called an infinite loop.
        rom[0x7F00:0x7F04] = bytes([0x5C, 0x00, 0x80, 0x80])
        rom[0x7F06] = 0x40
        rom[0x7F08:0x7F0C] = bytes([0x5C, 0x30, 0x80, 0x80])
        rom[0x0030:0x0032] = bytes([0x80, 0xCD])
        rom[0x7FFC] = 0x00
        rom[0x7FFD] = 0xFF
        rom[0x7FEA] = 0x06
        rom[0x7FEB] = 0xFF
        rom[0x7FEE] = 0x08
        rom[0x7FEF] = 0xFF
        digest = hashlib.sha256(rom).hexdigest()

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            rom_path = root / "synthetic.sfc"
            rom_path.write_bytes(rom)
            out = root / "recomp" / "symbols.toml"
            generator = ROOT / "tools" / "generate_decompilation_inventory.py"
            result = subprocess.run(
                [
                    sys.executable,
                    str(generator),
                    "--root",
                    str(ROOT),
                    "--rom",
                    str(rom_path),
                    "--out",
                    str(out),
                    "--expected-sha256",
                    digest,
                    "--physical-banks",
                    "1",
                ],
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            audit = run_audit(root)
            self.assertEqual(audit.returncode, 0, audit.stderr + audit.stdout)
            text = out.read_text(encoding="utf-8")
            self.assertIn('name = "I_RESET"', text)
            self.assertIn('name = "KdcFn_808000"', text)
            self.assertIn('name = "KdcFn_808010"', text)
            self.assertIn('name = "I_IRQ"', text)
            nmi_row = text[text.index('name = "I_NMI"'):]
            self.assertIn('inventory = false', nmi_row[:400])
            self.assertIn('ranges = ["8000..800b:code"]', text)
            self.assertIn('callers = ["KdcFn_808000@808000:direct_call"]', text)
            self.assertIn('classification = "stub"', text)
            loop_row = text[text.index('name = "KdcFn_808020"'):]
            self.assertIn('terminals = ["INFINITE-LOOP"]', loop_row)
            self.assertIn('boundary = "complete"', loop_row)
            low_branch_row = text[text.index('name = "KdcFn_808030"'):]
            self.assertIn('terminals = []', low_branch_row)
            self.assertIn('boundary = "unknown"', low_branch_row)
            self.assertNotIn('INFINITE-LOOP', low_branch_row)
            indirect_row = text[text.index('name = "KdcFn_808060"'):]
            self.assertIn('boundary = "partial"', indirect_row)
            self.assertIn('unresolved_indirect', indirect_row)
            first = text
            second = subprocess.run(
                [
                    sys.executable,
                    str(generator),
                    "--root",

                    str(ROOT),
                    "--rom",
                    str(rom_path),
                    "--out",
                    str(out),
                    "--expected-sha256",
                    digest,
                    "--physical-banks",
                    "1",
                    "--check",
                ],
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )
            self.assertEqual(second.returncode, 0, second.stderr + second.stdout)
            self.assertEqual(first, out.read_text(encoding="utf-8"))



class TestInventorySymbolsDoNotForceLle(unittest.TestCase):
    def test_patched_sync_symbols_preserves_inventory_only_tier(self) -> None:
        framework = ROOT / "local" / "guarded-framework"
        if not (framework / "tools" / "sync_symbols.py").is_file():
            self.skipTest("pinned patched framework is not prepared")
        sys.path.insert(0, str(framework / "recompiler"))
        sys.path.insert(0, str(framework / "tools"))
        import sync_symbols  # type: ignore[import-not-found]
        with tempfile.TemporaryDirectory() as tmp:
            cfg_dir = Path(tmp)
            (cfg_dir / "bank00.cfg").write_text("bank = 00\n", encoding="utf-8")
            (cfg_dir / "symbols.toml").write_text(
                """
[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
entry_m = 1
entry_x = 1
""".lstrip(),
                encoding="utf-8",
            )
            sync_symbols.sync_symbols(cfg_dir)
            self.assertFalse((cfg_dir / "bank80.cfg").exists())
            text = (cfg_dir / "bank00.cfg").read_text(encoding="utf-8")
            self.assertIn("symbol 808000 KdcFn_808000", text)
            self.assertNotIn("force_lle 808000", text)


    def test_full_inventory_sync_uses_canonical_lorom_cfg_banks(self) -> None:
        framework = ROOT / "local" / "guarded-framework"
        if not (framework / "tools" / "sync_symbols.py").is_file():
            self.skipTest("pinned patched framework is not prepared")
        sys.path.insert(0, str(framework / "recompiler"))
        sys.path.insert(0, str(framework / "tools"))
        sys.path.insert(0, str(ROOT / "tools"))
        import setup  # type: ignore[import-not-found]
        import sync_symbols  # type: ignore[import-not-found]
        with tempfile.TemporaryDirectory() as tmp:
            cfg_dir = Path(tmp)
            for source_cfg in (ROOT / "recomp").glob("bank*.cfg"):
                (cfg_dir / source_cfg.name).write_text(
                    source_cfg.read_text(encoding="utf-8"), encoding="utf-8"
                )
            symbols = (ROOT / "recomp" / "symbols.toml").read_text(encoding="utf-8")
            (cfg_dir / "symbols.toml").write_text(
                setup.promote_reset_symbols(symbols), encoding="utf-8"
            )
            sync_symbols.sync_symbols(cfg_dir)
            self.assertFalse((cfg_dir / "bank80.cfg").exists())
            bank00 = (cfg_dir / "bank00.cfg").read_text(encoding="utf-8")
            self.assertIn("func I_RESET ff00", bank00)
            self.assertIn("symbol 00ff06 I_NMI", bank00)
            self.assertIn("force_lle 00ff06", bank00)
            self.assertIn("symbol 808860 SpritesClear", bank00)
            self.assertNotIn("force_lle 808860", bank00)
            self.assertNotIn("\nentry_hook ", bank00)
            for pc, helper in (
                ("8823", "KdcSpriteQueueReset"),
                ("8841", "KdcSpriteQueueClearRtl"),
                ("8ae1", "KdcSpriteQueueClearNear"),
                ("8b02", "KdcSpriteQueueEnqueueStaged"),
                ("8b09", "KdcSpriteQueueEnqueue"),
                ("8c08", "KdcSpriteQueueConsume"),
                ("8d89", "KdcSpriteLayoutExpandQueued"),
                ("8a1a", "KdcSpriteLayoutExpandDirectOuter"),
                ("8a1e", "KdcSpriteLayoutExpandDirect"),
                ("e55a", "KdcHleSpriteDrawWorld"),
                ("e55e", "KdcHleSpriteDrawWorldCull"),
                ("e5a2", "KdcHleSpriteDrawScreen"),
                ("e5a6", "KdcHleSpriteDrawScreenCull"),
                ("e5e2", "KdcHleSpritePositionUpdate"),
                ("e60b", "KdcHleSpriteSubmitWorld"),
                ("e635", "KdcHleSpriteSubmitScreen"),
                ("9e8e", "KdcHleActorSpriteSubmit"),
                ("9ebd", "KdcHleCourseActorSubmit"),
            ):
                self.assertEqual(bank00.count(f"hle_func {pc} {helper}"), 1)


class TestSetupResetPromotion(unittest.TestCase):
    def test_reset_promotion_clears_inventory_only_marker(self) -> None:
        sys.path.insert(0, str(ROOT / "tools"))
        import setup  # type: ignore[import-not-found]

        source = """
[[func]]
name = "I_RESET"
addr = "ff00"
bank = 0x00
emit = false
inventory = true
size = 6

[[func]]
name = "KdcFn_808000"
addr = "8000"
bank = 0x80
emit = false
inventory = true
size = 4
""".lstrip()
        promoted = setup.promote_reset_symbols(source)
        reset_block = promoted.split('[[func]]', 2)[1]
        self.assertIn("emit = true", reset_block)
        self.assertIn("inventory = false", reset_block)
        self.assertIn('name = "KdcFn_808000"', promoted)
        self.assertIn("inventory = true", promoted.split('name = "KdcFn_808000"', 1)[1])

    def address_symbols(self, source: str) -> str:
        sys.path.insert(0, str(ROOT / "tools"))
        import setup  # type: ignore[import-not-found]
        return setup.address_symbols(source)

    def test_address_symbols_renames_every_function(self) -> None:
        source = (ROOT / "recomp" / "symbols.toml").read_text(encoding="utf-8")
        before = tomllib.loads(source)["func"]
        after = tomllib.loads(self.address_symbols(source))["func"]
        self.assertEqual(len(before), len(after))
        for old, new in zip(before, after):
            name = old["name"] if old["name"].startswith("I_") \
                else f"KdcFn_{old['bank']:02X}{old['addr'].upper()}"
            self.assertEqual({**old, "name": name}, new)

    def test_address_symbols_reads_any_layout(self) -> None:
        source = """
[[func]]
name = "I_NMI"
addr = "ff06"
bank = 0x00

[[func]]
# The order of the fields does not matter.
bank = 0x80
size = 4
addr = "E44A"

name="TaskSleep"  # a comment
callers = ["TaskSleep@80e44a:jsl"]
""".lstrip()
        renamed = self.address_symbols(source)
        self.assertEqual(["I_NMI", "KdcFn_80E44A"], [row["name"] for row in tomllib.loads(renamed)["func"]])
        self.assertIn("# a comment", renamed)

    def test_address_symbols_rejects_what_it_cannot_rename(self) -> None:
        for source in ('[[func]]\n"name" = "TaskSleep"\naddr = "e44a"\nbank = 0x80\n',
                       '  [[func]]\nname = "TaskSleep"\naddr = "e44a"\nbank = 0x80\n'):
            with self.subTest(source), self.assertRaises(ValueError):
                self.address_symbols(source)


if __name__ == "__main__":
    unittest.main()
