from pathlib import Path
from struct import pack_into
import subprocess
import sys
import tempfile
import unittest


TOOLS = Path(__file__).resolve().parents[1] / 'tools'
sys.path.insert(0, str(TOOLS))
from inspect_course_planes import inspect


def capture(width, height):
    ram = bytearray(128 * 1024)
    pack_into('<HH', ram, 0x8B92, width, height)
    return ram


class InspectCoursePlanesTest(unittest.TestCase):
    def test_stride_and_plane_offsets(self):
        ram = capture(5, 4)
        # First cell of the third row. Its neighbors carry different values.
        ram[0x6B99:0x6B9C] = bytes([1, 27, 2])
        ram[0x739A] = 99
        ram[0x7B9A] = 0xA6
        ram[0x839A] = 0xF3
        self.assertEqual(inspect(ram, (0, 2)), {
            'schema': 1, 'width': 5, 'height': 4,
            'cell': {'column': 0, 'row': 2, 'index': 10, 'void': False, 'shape': 27,
                     'elevation_index': 99, 'edge_raw': 0xA6,
                     'edge_collision_directions': ['+x', '+y'], 'edge_unknown_bits': 0xA0,
                     'dispatch_raw': 0xF3},
        })

    def test_void_preserves_raw_fields(self):
        ram = capture(1, 1)
        ram[0x7390] = 7
        ram[0x7B90] = 0x89
        ram[0x8390] = 0xFF
        cell = inspect(ram, (0, 0))['cell']
        self.assertTrue(cell['void'])
        self.assertEqual(cell['elevation_index'], 7)
        self.assertEqual(cell['edge_collision_directions'], ['-y', '-x'])
        self.assertEqual(cell['edge_unknown_bits'], 0x80)
        self.assertEqual(cell['dispatch_raw'], 0xFF)

    def test_capacity_and_padding(self):
        ram = capture(64, 32)
        ram[0x738F] = 1
        ram[0x7B8F] = 42
        ram[0x838F] = 0x80
        ram[0x8B8F] = 0xFF
        cell = inspect(ram, (63, 31))['cell']
        self.assertEqual(cell['index'], 2047)
        self.assertEqual((cell['shape'], cell['elevation_index'], cell['edge_raw'],
                          cell['dispatch_raw']), (1, 42, 0x80, 0xFF))
        with self.assertRaisesRegex(ValueError, 'outside the 64x32 grid'):
            inspect(ram, (64, 31))
        ram = capture(1, 1)
        ram[0x6B91] = 255  # Unused plane tail.
        self.assertEqual(inspect(ram), {'schema': 1, 'width': 1, 'height': 1})

    def test_bad_capture_dimensions_and_fields(self):
        for size in (0, 0x8B96, 0x1FFFF, 0x20001):
            with self.subTest(size=size), self.assertRaisesRegex(ValueError, 'complete 128 KiB'):
                inspect(bytes(size))
        for dimensions in ((0, 1), (1, 0), (0x100, 1), (1, 0x100), (3, 0xFFFF), (65, 32)):
            with self.subTest(dimensions=dimensions), self.assertRaisesRegex(ValueError, 'geometry bounds'):
                inspect(capture(*dimensions))
        ram = capture(2, 2)
        ram[0x6B93] = 28
        with self.assertRaisesRegex(ValueError, r'cell \(1, 1\).*shape 28'):
            inspect(ram, (0, 0))
        ram[0x6B93] = 0
        ram[0x7393] = 100
        with self.assertRaisesRegex(ValueError, r'cell \(1, 1\).*elevation index 100'):
            inspect(ram)

    def test_cli_rejects_edits(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'synthetic.bin'
            original = capture(1, 1)
            path.write_bytes(original)
            run = subprocess.run([sys.executable, '-B', str(TOOLS / 'inspect_course_planes.py'),
                                  str(path), '--cell', '0', '0', '--set-edge', '2'],
                                 capture_output=True, text=True)
            self.assertEqual(run.returncode, 2)
            self.assertIn('unrecognized arguments', run.stderr)
            self.assertEqual(path.read_bytes(), original)


if __name__ == '__main__':
    unittest.main()
