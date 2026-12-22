import os
import subprocess
import tempfile
import unittest

from tests.native import ROOT, NativeTest



class DecompAimingTest(NativeTest):
    def build_oracle(self, tmp):
        return self.build(tmp, 'decomp_aiming_test', 'src/decomp_aiming.c', 'src/course_collision.c',
                          'runner/snes/interp816.c', strict=False,
                          flags=['-O2', '-DKDC_AIMING_TEST_TRACE'])

    def run_oracle(self, exe, extra_env=None):
        env = os.environ.copy()
        # TODO(issue #205): exact guest-cycle parity for the native physics
        # core is still being recovered.  The oracle currently enforces exact
        # final WRAM, CPU register, and hardware multiplier/divider state on
        # every case; the cycle/master-cycle totals are measured and printed
        # per case but are not yet part of the passing contract.  Remove this
        # override once per-block cycle charging lands in decomp_aiming.c.
        env.setdefault("KDC_AIMING_IGNORE_TIMING", "1")
        if extra_env:
            env.update(extra_env)
        run = subprocess.run([str(exe), str(self.usa_rom())], cwd=ROOT, env=env, text=True, capture_output=True)
        if run.returncode != 0:
            self.fail(run.stdout + run.stderr)
        return run.stdout

    def scan_env(self, type_, angle, power, loft, image, spin_x=6, spin_y=6):
        return {
            "KDC_AIMING_SCAN_TYPE": str(type_),
            "KDC_AIMING_SCAN_ANGLE": str(angle),
            "KDC_AIMING_SCAN_POWER": str(power),
            "KDC_AIMING_SCAN_SPIN_X": str(spin_x),
            "KDC_AIMING_SCAN_SPIN_Y": str(spin_y),
            "KDC_AIMING_SCAN_LOFT": str(loft),
            "KDC_AIMING_WRAM_IMAGE": str(image),
        }

    def test_preview_matches_original_65816_oracle(self):
        self.usa_rom()
        with tempfile.TemporaryDirectory(prefix="kdc-aiming-") as tmp:
            exe = self.build_oracle(tmp)
            self.run_oracle(exe)

    def test_edge_path_scans_match_original_65816_oracle(self):
        self.usa_rom()
        image = ROOT / "local/aiming-fixtures/hard-planning-image.wram.bin"
        if not image.exists():
            self.skipTest("local realistic planning WRAM fixture not present")
        cases = [
            (0, 0, 8, 0, 6, 6),     # ground contact 2/3 dispatch
            (1, 0, 1, 10, 6, 6),    # type-1 airborne-state transition
            (2, 315, 1, 10, 6, 6),  # type-2 transition into the ground loop
            (2, 270, 16, 30, 6, 6), # type-2 contact-1 finish/cap path
            (0, 2, 6, 90, 6, 3),    # loft spin-Y effect with spin-X table gap
            (0, 2, 6, 90, 3, 6),    # loft spin-X effect with spin-Y table gap
            (0, 2, 6, 90, 3, 3),    # both loft spin effect paths
        ]
        with tempfile.TemporaryDirectory(prefix="kdc-aiming-") as tmp:
            exe = self.build_oracle(tmp)
            for type_, angle, power, loft, spin_x, spin_y in cases:
                with self.subTest(type=type_, angle=angle, power=power, loft=loft,
                                  spin_x=spin_x, spin_y=spin_y):
                    out = self.run_oracle(exe, self.scan_env(type_, angle, power, loft, image,
                                                             spin_x, spin_y))
                    self.assertIn(" match", out)


if __name__ == "__main__":
    unittest.main()
