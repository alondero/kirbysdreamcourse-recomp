from pathlib import Path
import tempfile
import unittest

from tests.native import USA_ROM, NativeTest


class RegionalScenesTest(NativeTest):
    def test_borrowed_title_start_restores_cached_scene_without_hidden_preroll(self):
        with tempfile.TemporaryDirectory() as directory:
            identity = Path(directory) / 'identity'
            identity.mkdir()
            (identity / 'snesrecomp_rom_identity.h').write_text(
                f'#define SNESRECOMP_ROM_FILE "{USA_ROM}"\n', encoding='ascii')
            executable = self.build(directory, 'regional_scenes_test',
                                    includes=[identity, 'runner/desktop'])
            self.execute(executable)


if __name__ == '__main__':
    unittest.main()
