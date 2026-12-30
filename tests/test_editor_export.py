import unittest

from tests.native import NativeTest


class EditorExportTest(NativeTest):
    def test_hal_compress_and_course_ips_bytes(self):
        self.run_fixture('editor_export_test', 'src/editor_export.c', 'src/course_pack.c', 'src/kdc_config.c',
                         'src/hole_editor.c', 'src/editor_map.c', 'runner/sha256.c',
                         includes=['tests/include'])


if __name__ == '__main__':
    unittest.main()
