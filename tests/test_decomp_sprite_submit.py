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


class DecompSpriteSubmitTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not ROM.exists():
            raise unittest.SkipTest("verified USA ROM not present")
        digest = hashlib.sha256(ROM.read_bytes()).hexdigest()
        if digest != EXPECTED_SHA256:
            raise unittest.SkipTest("USA ROM hash does not match the verified dump")
        cls.framework = framework_root()
        if cls.framework is None:
            raise unittest.SkipTest("guarded framework with interp816 not present")

    def test_viewport_cull_and_producers_match_original_65816_oracle(self):
        compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        self.assertIsNotNone(compiler, "no C compiler found")
        with tempfile.TemporaryDirectory(prefix="kdc-sprite-submit-") as tmp:
            exe = Path(tmp) / (
                "decomp_sprite_submit_test.exe"
                if os.name == "nt"
                else "decomp_sprite_submit_test"
            )
            source = self.framework / "runner/src"
            cmd = [
                compiler,
                "-std=c99",
                "-O2",
                "-Wall",
                "-Wextra",
                "-I",
                str(ROOT / "src"),
                "-I",
                str(source),
                "-I",
                str(source / "snes"),
                str(ROOT / "tests/decomp_sprite_submit_test.c"),
                str(ROOT / "src/decomp_sprite_submit.c"),
                str(ROOT / "src/decomp_sprite_queue.c"),
                str(ROOT / "src/decomp_guest.c"),
                str(source / "snes/interp816.c"),
                "-o",
                str(exe),
            ]
            build = subprocess.run(cmd, cwd=ROOT, text=True, capture_output=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(exe), str(ROM)], cwd=ROOT, text=True, capture_output=True)
            if run.returncode != 0:
                self.fail(run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
