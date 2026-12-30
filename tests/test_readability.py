"""Recovered code names what it touches: tools/check_readability.py and the generated names."""
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import build_routine_addresses, check_readability, name_inventory          # noqa: E402


class ReadabilityTest(unittest.TestCase):
    def test_no_unexplained_addresses(self):
        found, _, stale = check_readability.check()
        self.assertFalse(found, f'{len(found)} to name, or to explain in recomp/readability_exceptions.toml: '
                                'run python tools/check_readability.py')
        self.assertFalse(stale, 'these exceptions match nothing any more')

    def test_generated_names_are_current(self):
        self.assertTrue(build_routine_addresses.HEADER.read_text(encoding='utf-8') ==
                        build_routine_addresses.header(), 'run python tools/build_routine_addresses.py')
        for path, text in name_inventory.build().items():
            self.assertTrue(path.read_text(encoding='utf-8') == text,
                            f'{path.name} has old names: run python tools/name_inventory.py')

    def test_two_names_for_one_address_are_an_error(self):
        table = 'const KdcRoutine kdc_%s_routines[] = {\n    { 0x80e44a, 3, 0, %s, NULL },\n};\n'
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'src').mkdir()
            (root / 'src/recovered_entries.c').write_text('', encoding='utf-8')
            (root / 'src/decomp_a.c').write_text(table % ('a', 'TaskSleep'), encoding='utf-8')
            (root / 'src/decomp_b.c').write_text(table % ('b', 'TaskSleep'), encoding='utf-8')
            self.assertEqual({'decomp_a.c': {'TaskSleep': 0x80e44a}}, build_routine_addresses.routines(root))
            (root / 'src/decomp_b.c').write_text(table % ('b', 'TaskWait'), encoding='utf-8')
            with self.assertRaisesRegex(ValueError, r'\$80E44A is TaskWait here and TaskSleep elsewhere'):
                build_routine_addresses.routines(root)

    def findings(self, body):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'decomp_x.c'
            path.write_text(f'static RecompReturn Body(CpuState *cpu) {{\n{body}\n}}\n', encoding='utf-8')
            return [(kind, text) for kind, _, text, _ in check_readability.scan_file(path)]

    def test_each_kind_is_found(self):
        for body, expected in {
            'goto at_c8ad;': ('function', 'at_c8ad'),
            'LdaDp(cpu, 0x8000, 0x02);': ('offset', 'LdaDp(0x02)'),
            'LdaAbsX(cpu, 0x8000, 0xd9f2 + 2);': ('offset', 'LdaAbsX(0xd9f2+2)'),
            'GUEST_CALL(QueueUpload(cpu, 0x8000, 0xbf37));': ('address', 'QueueUpload(0xbf37)'),
            'GUEST_CALL(CopyPalette(cpu, 0x8000, 14, 0xcc26, 0x82));': ('address', 'CopyPalette(0xcc26)'),
            'LdxImm(cpu, 0x8000, 0xc1f2);': ('address', 'LdxImm(0xc1f2)'),
            'LdyImm(cpu, 0x8000, 0xa000);': ('address', 'LdyImm(0xa000)'),
            'return JumpAway(cpu, 0x82e4c8);': ('address', 'JumpAway(0x82e4c8)'),
            'uint32_t at = 0x81a4c6u;': ('address', '0x81a4c6u'),
        }.items():
            with self.subTest(body):
                self.assertEqual([expected], self.findings(body))

    def test_names_tags_and_values_pass(self):
        for body in ('LdaDp(cpu, 0x8000, NEW_X);', 'LdaAbsX(cpu, 0x8000, PLAYER_X_CELL + PLAYER_2);',
                     'LdaAbsY(cpu, 0x8000, 0);', 'LdaImm(cpu, 0x8000, 0xffff);', 'LdaImm(cpu, 0x8000, 0x8000);',
                     'enum { NEW_X = 0x02, TABLE = 0x81a4c6 };', '/* $81:A4C6, 0x81a4c6 */',
                     'case 0xc8ad: LdaImm(cpu, 0xc8ad, 60);'):
            with self.subTest(body):
                self.assertEqual([], self.findings(body))


if __name__ == '__main__':
    unittest.main()
