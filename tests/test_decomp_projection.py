import hashlib
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
ROM = ROOT / "Kirby's Dream Course (USA).sfc"
EXPECTED_SHA256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"


class DecompProjectionReplacementTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not ROM.exists():
            raise unittest.SkipTest("verified USA ROM not present")
        digest = hashlib.sha256(ROM.read_bytes()).hexdigest()
        if digest != EXPECTED_SHA256:
            raise unittest.SkipTest("USA ROM hash does not match the verified dump")

    def test_projection_and_occlusion_match_original_65816_oracle(self):
        compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        self.assertIsNotNone(compiler, "no C compiler found")
        with tempfile.TemporaryDirectory(prefix="kdc-projection-") as tmp:
            exe = Path(tmp) / ("decomp_projection_test.exe" if os.name == "nt" else "decomp_projection_test")
            cmd = [
                compiler,
                "-std=c99",
                "-O2",
                "-Wall",
                "-Wextra",
                "-I", str(ROOT / "src"),
                "-I", str(ROOT / "local/guarded-framework/runner/src"),
                str(ROOT / "tests/decomp_projection_test.c"),
                str(ROOT / "src/decomp_projection.c"),
                str(ROOT / "src/decomp_guest.c"),
                str(ROOT / "local/guarded-framework/runner/src/snes/interp816.c"),
                "-o", str(exe),
            ]
            build = subprocess.run(cmd, cwd=ROOT, text=True, capture_output=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(exe), str(ROM)], cwd=ROOT, text=True, capture_output=True)
            if run.returncode != 0:
                self.fail(run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
