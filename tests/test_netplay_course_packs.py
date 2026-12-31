"""What two players settle before a network match, and the course the host may send. No ROM."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from tests.native import ROOT, NativeTest


class NetplaySetupTest(NativeTest):
    def test_agreement_transfer_and_hostile_peers(self):
        sanitize = [] if os.name == 'nt' else ['-fsanitize=address,undefined', '-fno-sanitize-recover=all']
        with tempfile.TemporaryDirectory() as directory:
            fixture = self.build(directory, 'netplay_setup_test', 'src/netplay_setup.c', 'src/editor_course.c',
                                 'src/hole_editor.c', 'src/editor_map.c', 'src/editor_export.c',
                                 'src/course_pack.c', 'src/kdc_config.c', 'runner/sha256.c',
                                 flags=['-O1', '-g', *sanitize], jobs=2)
            result = subprocess.run([str(fixture)], cwd=directory, capture_output=True, text=True, timeout=300)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr[-3000:])
            self.assertIn('netplay setup passed', result.stdout)

    def test_a_flood_of_datagrams_does_not_drown_the_other_seats(self):
        net = ROOT / 'local/guarded-framework/lib/recomp-net'
        library = ROOT / 'local/guarded-build/recomp-net-build/librecomp_net.a'
        if not library.is_file():
            self.skipTest('needs the built framework')
        with tempfile.TemporaryDirectory() as directory:
            fixture = Path(directory) / 'queue'
            built = subprocess.run(['cc', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                                    *(f'-I{net / name}' for name in ('include', 'src', 'src/session', 'src/protocol')),
                                    str(ROOT / 'tests/netplay_game_queue_test.c'),
                                    str(library), '-lstdc++', '-lpthread', '-lm', '-o', str(fixture)],
                                   capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr[-3000:])
            result = subprocess.run([str(fixture)], capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr[-3000:])


if __name__ == '__main__':
    unittest.main()
