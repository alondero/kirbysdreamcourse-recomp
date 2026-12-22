import subprocess
import tempfile

from tests.native import NativeTest


class FlowPointsTest(NativeTest):
    def test_points_in_recovered_code_need_no_interpreter_hook(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'flow_points_test', 'src/flow_points.c')
            result = subprocess.run([str(executable)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
