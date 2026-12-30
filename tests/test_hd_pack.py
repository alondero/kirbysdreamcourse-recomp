import os
import tempfile
import unittest

from tests.native import NativeTest


class HdPackTest(NativeTest):
    def test_pack_lookup_and_live_recolouring(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'hd_pack_test', 'src/hd_pack.c', 'src/kdc_config.c', flags=['-O1'])
            env = {key: value for key, value in os.environ.items() if key.upper() != 'KDC_HD_PACK'}
            self.execute(executable, cwd=directory, env=env)


if __name__ == '__main__':
    unittest.main()
