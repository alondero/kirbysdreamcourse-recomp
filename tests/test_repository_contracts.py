"""Facts that live in two places and have drifted before."""
from pathlib import Path
import re
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / '.agents/skills/release/scripts'))
sys.path.insert(0, str(ROOT / 'tools'))
import build_android  # noqa: E402
import release  # noqa: E402

PATH_REFERENCE = re.compile(r'(?<![\w/.-])(?:docs|tools|tests|src|patches|scenarios|\.agents)/'
                            r'[\w./-]+\.(?:md|py|ps1|c|h|toml|cfg|sh|json|patch)\b(?!/)')
PACKAGE = re.compile(r'kirbysdreamcourse-recomp-[^\s`"\'/]*(?:windows-x64|linux-x64|android-arm64)\.(?:zip|tar\.gz|apk)')


def tracked(*patterns):
    listed = subprocess.check_output(['git', 'ls-files', '--cached', '--others', '--exclude-standard', *patterns],
                                     cwd=ROOT, text=True).splitlines()
    return [name for name in listed if (ROOT / name).is_file()]


class RepositoryContractTest(unittest.TestCase):
    def test_every_replaced_guest_function_has_a_c_definition(self):
        source = '\n'.join((ROOT / name).read_text(encoding='utf-8') for name in tracked('src/*.c'))
        names = [name for config in tracked('recomp/*.cfg')
                 for name in re.findall(r'^hle_func\s+\S+\s+(\w+)', (ROOT / config).read_text(encoding='utf-8'), re.M)]
        self.assertTrue(names)
        missing = [name for name in names if not re.search(rf'^[\w *]*\b{name}\([^;]*?\)\s*\{{', source, re.M)]
        self.assertEqual(missing, [], 'recomp/*.cfg names functions that src/ does not define')

    def test_recovered_code_contains_every_sprite_observation(self):
        sprites = (ROOT / 'src/course_sprites.c').read_text(encoding='utf-8')
        sites = re.search(r'static void HookInterpreter.*?sites\[\] = \{(.*?)\};', sprites, re.S)[1]
        entries = (ROOT / 'src/recovered_entries.c').read_text(encoding='utf-8')
        observed = set(re.findall(r'0x([0-9a-f]{6})', sites))
        self.assertEqual(len(observed), 24)
        missing = observed - set(re.findall(r'^    \{ 0x([0-9a-f]{6}),', entries, re.M))
        self.assertEqual(missing, set(), 'observed only when everything is interpreted')

    def test_framework_patches_leave_submodules_alone(self):
        changed = [name for name in tracked('patches/*.patch')
                   if 'Subproject commit' in (ROOT / name).read_text(encoding='utf-8')]
        self.assertEqual(changed, [], 'exported from a dirty framework checkout')

    def test_instructions_name_files_that_exist(self):
        # THIRD_PARTY_ATTRIBUTION.md quotes upstream paths.
        files = [name for name in tracked('*.md', '.agents', 'tools', 'CMakeLists.txt')
                 if name.endswith(('.md', '.py', '.ps1', '.txt')) and name != 'THIRD_PARTY_ATTRIBUTION.md']
        missing = [f'{name}: {reference}' for name in files
                   for reference in PATH_REFERENCE.findall((ROOT / name).read_text(encoding='utf-8'))
                   if not (ROOT / reference).is_file() or f'/{reference}' in (ROOT / '.gitignore').read_text()]
        self.assertEqual(missing, [])

    def test_package_names_match_the_packager(self):
        # docs/release.md is excluded: its publication records keep old names.
        tag = '<tag>'
        allowed = {release.windows_archive_name(tag), release.linux_archive_name(tag),
                   build_android.APK.format(version=tag)}
        placeholder = re.compile(r'<version>|<tag>|v\d+\.\d+\.\d+(?:-dev)?|\$\{\{[^}]*\}\}|\$\{env:\w+\}|\$BUILD_VERSION')
        wrong = []
        for name in tracked('.agents/*.md', 'README.md', 'docs/linux.md', 'docs/android.md', '.github/workflows'):
            text = placeholder.sub(tag, (ROOT / name).read_text(encoding='utf-8'))
            wrong += [f'{name}: {found}' for found in PACKAGE.findall(text) if found not in allowed]
        self.assertEqual(wrong, [])


if __name__ == '__main__':
    unittest.main()
