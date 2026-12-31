"""What two players settle before a network match, and the course the host may send. No ROM."""
import os
import subprocess
import tempfile
import unittest

from tests.native import NativeTest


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


if __name__ == '__main__':
    unittest.main()
