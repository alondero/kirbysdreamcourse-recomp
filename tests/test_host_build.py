import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from tests.native import ROOT, NativeTest

sys.path.insert(0, str(ROOT / '.agents/skills/release/scripts'))
import release  # noqa: E402


class HostBuildTest(NativeTest):
    def test_wrong_rom_is_refused_with_the_text_the_release_gate_expects(self):
        name = 'KirbyDreamCourseRecomp' + ('.exe' if os.name == 'nt' else '')
        with tempfile.TemporaryDirectory() as directory:
            shutil.copy2(self.host_build() / name, directory)
            wrong = Path(directory) / 'wrong.sfc'
            wrong.write_bytes(bytes(1 << 20))
            result = subprocess.run(
                [str(Path(directory) / name), '--no-launcher', '--rom', str(wrong)], cwd=directory,
                env={**os.environ, 'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy'},
                capture_output=True, text=True, errors='replace', timeout=60)
        self.assertNotEqual(result.returncode, 0, result.stderr)
        self.assertIn(release.WRONG_ROM_REFUSAL, result.stderr)
