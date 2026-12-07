import os
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

SPECIAL_NAMES = {
    'LEFTBRACKET': '[', 'RIGHTBRACKET': ']', 'COMMA': ',', 'PERIOD': '.',
    'PAGEUP': 'pageup', 'PAGEDOWN': 'pagedown', 'RETURN': 'return',
    'RSHIFT': 'right shift', 'SPACE': 'space', 'TAB': 'tab',
}


def key_name(scan):
    if len(scan) == 1 or (len(scan) == 2 and scan.startswith('KP_')):
        return scan[-1].lower()
    return SPECIAL_NAMES.get(scan, scan.replace('_', ' ').lower())


def unmodified_host_keys():
    source = (ROOT / 'src/main.c').read_text(encoding='utf-8-sig')
    text = source.replace('\\' + 'n', '\n')
    keymap = text.split('[KeyMap]\n', 1)[1].split('[Controller]', 1)[0]
    keys = set()
    for _command, values in re.findall(r'([A-Za-z]+) = ([^\n]+)', keymap):
        for value in values.split(','):
            value = value.strip()
            if '+' not in value:
                keys.add(value.lower())
    return keys


def default_player_keys():
    framework = Path(os.environ.get('SNESRECOMP_ROOT', ROOT / 'local/guarded-framework'))
    source = (framework / 'runner/src/keybinds.c').read_text(encoding='utf-8')
    defaults = source.split('#define KEYBINDS_DEFAULTS', 1)[1].split('static KeyBinds', 1)[0]
    return {key_name(name) for name in re.findall(r'SDL_SCANCODE_([A-Z0-9_]+)', defaults)}


class EditorShortcutTest(unittest.TestCase):
    def test_plain_editor_shortcuts_do_not_conflict_with_default_keys(self):
        source = (ROOT / 'src/editor_pointer_host.c').read_text(encoding='utf-8')
        scans = re.findall(r'EditorKey\(keys, SDL_SCANCODE_([A-Z0-9_]+)', source)
        self.assertTrue(scans)
        editor_keys = {key_name(scan) for scan in scans}
        host_conflicts = sorted(editor_keys & unmodified_host_keys())
        player_conflicts = sorted(editor_keys & default_player_keys())
        self.assertEqual([], host_conflicts)
        self.assertEqual([], player_conflicts)


if __name__ == '__main__':
    unittest.main()
