"""Run the framework's real bridge suite with a diagnostic lookup counter."""
import os
import tempfile
import unittest

from tests.native import NativeTest


class BridgeDiagnosticCacheTest(NativeTest):
    def test_repeated_entries_read_diagnostic_once_absent_empty_or_enabled(self):
        suite = self.framework() / 'tests/interp816/bridge_test.c'
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(
                directory, 'bridge_diagnostic_cache_probe', suite, 'runner/snes/interp816.c',
                'runner/sha256.c', 'runner/snes/tier2_capture.c', 'runner/snes/interp_bridge.c',
                'runner/snes/cx4.c', strict=False, includes=['runner/snes'],
                flags=['-O1', '-DSNESRECOMP_TIER2_TEST=1',
                       '-DSNESRECOMP_APU_HANDOFF_CACHE_PROBE=1', '-Wl,--wrap=getenv'])
            env = {key: value for key, value in os.environ.items()
                   if not key.startswith(('SNESRECOMP_', 'KDC_', 'SDL_', 'LNG_'))}
            for value in (None, '', '1'):
                with self.subTest(value=value):
                    run_env = dict(env)
                    if value is not None:
                        run_env['SNESRECOMP_WLOG_STATE'] = value
                    self.execute(executable, env=run_env, cwd=directory, timeout=30)


if __name__ == '__main__':
    unittest.main()
