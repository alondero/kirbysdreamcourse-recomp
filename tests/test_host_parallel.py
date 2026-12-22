import os
import tempfile
import unittest

from tests.native import NativeTest


class HostParallelTest(NativeTest):
    def test_every_piece_runs_once_across_back_to_back_jobs(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'host_parallel_test', 'src/host_parallel.c',
                                    framework=False, flags=['-O1'])
            # Exercise both the pool and the forced inline path.
            for threads in ('4', '1'):
                self.execute(executable, env=dict(os.environ, KDC_THREADS=threads), timeout=120)


if __name__ == '__main__':
    unittest.main()
