"""Original bytes versus C, with DRAM refresh and NMI deadlines modeled."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
ROM = ROOT / "Kirby's Dream Course (USA).sfc"
EXPECTED_SHA256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
UNITS = ("guest", "sprite_queue", "sprite_submit", "projection", "player_state", "task_scheduler", "upload_queue", "sprite_finish",
         "camera_scroll")
SHARDS = 4


def framework_root():
    candidates = [
        os.environ.get("SNESRECOMP_ROOT"),
        ROOT / "local/guarded-framework",
        ROOT.parent.parent / "local/guarded-framework",
    ]
    return next(
        (
            Path(path)
            for path in candidates
            if path and (Path(path) / "runner/src/snes/interp816.c").is_file()
        ),
        None,
    )


class DecompGuestUnitsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not ROM.exists():
            raise unittest.SkipTest("verified USA ROM not present")
        if hashlib.sha256(ROM.read_bytes()).hexdigest() != EXPECTED_SHA256:
            raise unittest.SkipTest("USA ROM hash does not match the verified dump")
        cls.framework = framework_root()
        if cls.framework is None:
            raise unittest.SkipTest("guarded framework with interp816 not present")

    def test_recovered_units_match_original_65816_oracle(self):
        compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        self.assertIsNotNone(compiler, "no C compiler found")
        with tempfile.TemporaryDirectory(prefix="kdc-guest-units-") as tmp:
            suffix = ".exe" if os.name == "nt" else ""
            exe = Path(tmp) / f"decomp_guest_units_test{suffix}"
            source = self.framework / "runner/src"
            build = subprocess.run(
                [compiler, "-std=c99", "-O2", "-Wall", "-Wextra",
                 "-I", str(ROOT / "src"), "-I", str(source), "-I", str(source / "snes"),
                 str(ROOT / "tests/decomp_guest_units_test.c"),
                 *(str(ROOT / f"src/decomp_{unit}.c") for unit in UNITS),
                 str(source / "snes/interp816.c"), "-o", str(exe)],
                cwd=ROOT, text=True, capture_output=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)

            def shard(index):
                return subprocess.run([str(exe), str(ROM), str(index), str(SHARDS)],
                                      cwd=ROOT, text=True, capture_output=True)

            with ThreadPoolExecutor(SHARDS) as pool:
                for run in pool.map(shard, range(SHARDS)):
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
