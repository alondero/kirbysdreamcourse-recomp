import os
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile

from tests.native import NativeTest


def ips_record(offset, payload):
    return struct.pack('>I', offset)[1:] + struct.pack('>H', len(payload)) + payload


def synthetic_gdc_ips():
    hdr32 = bytearray(32)
    hdr32[0] = 0xff
    hdr32[1] = 0xff
    hdr32[2] = 4
    hdr32[4] = 4
    hdr32[8] = 0x10
    hdr32[10] = 0x20
    hdr32[14] = 0x40
    hdr32[16:28] = b'MAP80       '
    s2 = bytearray(18)
    s2[0] = 15
    s2[1] = 0x0c
    s2[2] = 0x40
    s2[3] = 0x41
    s2[17] = 0xff
    streams = (
        bytes(hdr32), bytes((0x2f, 5, 0xff)), bytes(s2),
        bytes((0x2f, 2, 0xff)), bytes((0x2f, 1, 0xff)),
        bytes((1, 0, 0, 0xff)), bytes((1, 4, 0, 0xff)),
        bytes((1, 0, 0, 0xff)), bytes((0x41, 0x34, 1, 0xff)),
        bytes((0x41, 0x56, 2, 0xff)), bytes((0x27, 0xff, 0xff)),
    )
    ptrs = []
    cur = 0x140000
    for stream in streams:
        ptrs.append(0xA88000 + cur - 0x140000)
        cur += len(stream)

    out = bytearray(b'PATCH')
    cur = 0x140000
    for stream in streams:
        out.extend(ips_record(cur, stream))
        cur += len(stream)
    for stream_index, ptr in enumerate(ptrs):
        table = bytearray()
        for _ in range(152):
            table.extend((ptr & 0xff, (ptr >> 8) & 0xff, (ptr >> 16) & 0xff))
        out.extend(ips_record(0x52670 + stream_index * 0x300, bytes(table)))

    names = bytearray(b' ' * (19 * 16))
    names[0:16] = b"Danny[s Woods   "
    names[16:32] = b"Barry < Kevin   "
    names[11 * 16:12 * 16] = b"Buckley B=List  "
    names[18 * 16:19 * 16] = b"Too Much Water  "
    out.extend(ips_record(0x4652a, bytes(names)))

    pal1 = bytearray()
    apal = bytearray()
    for course in range(19):
        index = 9 if course == 0 else course % 9
        pal1.extend(struct.pack('<H', 0xd4a9 + index * 0x20))
        apal.extend(struct.pack('<H', 0xa444 + index * 0x120))
    out.extend(ips_record(0x5425, bytes(pal1)))
    out.extend(ips_record(0x204af, bytes(apal)))

    music = bytearray((0x85,)) * 152
    music[0] = 0x9a
    music[1] = 0x8d
    music[2] = 0x7e
    music[3] = 0x82
    music[4] = 0x9f
    out.extend(ips_record(0x7440, bytes(music)))
    out.extend(b'EOF')
    return bytes(out)


class LauncherSettingsTest(NativeTest):
    def build_settings(self, directory, test, flags):
        ui = self.launcher_ui()
        return self.build(directory, test, 'src/launcher_settings.c', 'src/netplay_courses.c', 'src/kdc_config.c',
                          'src/course_pack.c', 'src/hd_pack.c', ui / 'src/common/sha256.c', 'runner/sha256.c',
                          includes=[ui / 'src'], flags=flags)

    def test_enhancement_layout(self):
        for platform, flags in (('desktop', []), ('android', ['-D__ANDROID__'])):
            with self.subTest(platform=platform), tempfile.TemporaryDirectory() as directory:
                executable = self.build_settings(directory, 'launcher_layout_test', flags)
                self.execute(executable, cwd=directory)

    def test_widescreen_staging_and_commit(self):
        with tempfile.TemporaryDirectory() as directory:
            case = Path(directory)
            rom = Path(directory) / 'synthetic.sfc'
            data = bytes(1048576)
            rom.write_bytes(data)
            headered = Path(directory) / 'headered.sfc'
            headered.write_bytes(bytes(512) + data)
            modified = Path(directory) / 'modified.sfc'
            pack = (b'KDCHDUI1' + struct.pack('<IIII', 1, 1, 4, 0) +
                    struct.pack('<QHBBI', 0, 65535, 4, 4, 40) + bytes(32 * 32 * 5))
            (case / 'interface é.pack').write_bytes(pack)
            (case / 'unsupported.pack').write_bytes(pack[:8] + b'\x02' + pack[9:])
            (case / 'malformed.pack').write_bytes(pack[:-1])
            (case / 'valid course.ips').write_bytes(synthetic_gdc_ips())
            (case / 'invalid course.ips').write_bytes(b'PATCHEOF')
            env = {k: v for k, v in os.environ.items() if k.upper() != 'KDC_HD_PACK'}
            for name, flags in (('debug', []), ('release', ['-DNDEBUG'])):
                with self.subTest(configuration=name):
                    rom.write_bytes(data)
                    (case / 'vanishing.pack').write_bytes(pack)
                    modified.write_bytes(data[:-1] + b'\x01')
                    for image in (rom, modified):
                        os.utime(image, (1_600_000_000, 1_600_000_000))
                    executable = self.build_settings(
                        directory, 'launcher_settings_test',
                        [*flags, '-Wl,--wrap=recompui_sha256_compute'])
                    args = [str(executable), str(rom), hashlib.sha256(data).hexdigest(),
                            str(headered), str(modified)]
                    result = subprocess.run(args, capture_output=True, text=True, cwd=directory, env=env)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn('Invalid HD interface pack.', result.stderr)
                    settings = case / 'kdc-settings.ini'

                    def saved(*lines):
                        text = settings.read_text(encoding='utf-8').splitlines()
                        for line in lines:
                            self.assertIn(line, text)

                    saved('version = 1', 'widescreen_ratio = 21:9', 'hud = edges', 'hd_textures = off',
                          'smooth_presentation = on', 'presentation_rate = 144', 'orbit_camera = on',
                          'faster_transitions = on', 'extra_courses = on', 'record_replays = on',
                          'practice_ghost = off', 'interface_pack_enabled = on',
                          'interface_pack = interface é.pack', 'regional_scenes = on',
                          'title_screen = usa', 'idle_intro = japan')
                    self.assertEqual([p.name for p in case.glob('kdc-*')], ['kdc-settings.ini'])
                    rom.write_bytes(data)
                    reloaded = subprocess.run(args + ['reload', 'check'], capture_output=True,
                                              text=True, cwd=directory, env=env)
                    self.assertEqual(reloaded.returncode, 0, reloaded.stdout + reloaded.stderr)
                    cleared = subprocess.run(args + ['clear', 'check'], capture_output=True,
                                             text=True, cwd=directory, env=env)
                    self.assertEqual(cleared.returncode, 0, cleared.stdout + cleared.stderr)
                    saved('interface_pack = ')
                    # Exercise the override on an install that names no pack.
                    settings.write_text(settings.read_text(encoding='utf-8').replace(
                        'interface_pack = \n', ''), encoding='utf-8')
                    overridden = subprocess.run(args + ['override', 'check'], capture_output=True,
                                                text=True, cwd=directory,
                                                env={**env, 'KDC_HD_PACK': 'interface é.pack'})
                    self.assertEqual(overridden.returncode, 0, overridden.stdout + overridden.stderr)
                    settings.unlink()
                    # A wrong expected hash must fail even in a release build.
                    args[2] = '0' * 64
                    result = subprocess.run(args, capture_output=True, text=True, cwd=directory)
                    self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn('CHECK failed', result.stderr)
                    # Closing an in-session launcher ignores a refused commit;
                    # the provider must still report that its edit was rejected.
                    args[2] = hashlib.sha256(data).hexdigest()
                    args.append('remove-before-commit')
                    rom.write_bytes(data)
                    result = subprocess.run(args, capture_output=True, text=True, cwd=directory)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn('Launcher feature settings were not applied:', result.stderr)
                    self.assertIn('supported headerless', result.stderr)
                    rom.write_bytes(data)
                    settings.unlink(missing_ok=True)

    LEGACY = {
        'kdc-hd.cfg': '1\n', 'kdc-presentation.cfg': '1 144\n', 'kdc-widescreen.cfg': '21:9\n',
        'kdc-hud.cfg': 'edges\r\n', 'kdc-transitions.cfg': '1\n', 'kdc-replays.cfg': '1 1\n',
        'kdc-camera.cfg': '0\n', 'kdc-courses.cfg': '1\nmy course.ips\n',
        'kdc-hd-ui.cfg': '0\ninterface é.pack', 'kdc-regions.cfg': '1 1 2\nbowl.sfc',
    }

    def test_settings_file(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            executable = self.build_settings(directory, 'kdc_config_test', [])
            clean = {k: v for k, v in os.environ.items() if not k.upper().startswith('KDC_HD')}

            def run(mode, *args, files=(), name=None):
                case = root / (name or mode)
                case.mkdir()
                for file, text in dict(files).items():
                    (case / file).write_bytes(text if isinstance(text, bytes) else text.encode())
                result = subprocess.run([str(executable), mode, *args], capture_output=True,
                                        text=True, cwd=case, env=clean)
                self.assertEqual(result.returncode, 0, f'{mode} {name}: {result.stdout}{result.stderr}')
                self.assertFalse(list(case.glob('kdc-settings.ini.*')), 'temporary file left behind')
                return case, result.stderr

            # Reading settings nobody made writes nothing.
            case, _ = run('defaults')
            self.assertEqual(list(case.iterdir()), [])
            run('presets')
            run('override')

            ini = 'kdc-settings.ini'
            for name, text in {
                    'empty': b'', 'binary': bytes(range(256)) * 8, 'huge': b'version = 1\n' * 9000,
                    'no-version': b'hd_textures = on\nrumble = 100\n',
                    'bad-version': b'version = one\nhd_textures = on\n'}.items():
                _, log = run('damaged', files={ini: text}, name=name)
                self.assertIn('using the defaults', log)
            _, log = run('damaged', files={ini: 'version = 1\nhd_textures = maybe\nrumble = 33\n'
                                                'not a setting\n= on\nfuture_option = 7\nhd_textures = o'},
                         name='unknown-and-cut-short')
            self.assertEqual(log, '')
            _, log = run('partial', files={ini: '\ufeffversion = 1\r\n# note\r\n[picture]\r\n'
                                                '  hd_textures=on  \r\nsmooth_presentation = 2\r\n'
                                                'presentation_rate = 120\r\nfuture = 1\r\nrumble = -1\r\n'
                                                'course_pack = a = b.ips\r\ncasual_mode = o'})
            self.assertEqual(log, '')

            # Older files are read once. Without them the new file still holds everything.
            case, _ = run('migrated', *self.LEGACY, files=self.LEGACY)
            self.assertEqual([p.name for p in case.iterdir()], [ini])
            # They also stop counting once the new file exists.
            case, _ = run('migrated', files=self.LEGACY, name='migrated-kept')
            for name, text in self.LEGACY.items():
                self.assertEqual((case / name).read_bytes(), text.encode(), 'an older file was changed')
            run('defaults', files={'notes.txt': 'kdc'}, name='unrelated-files')
            run('damaged', files={**self.LEGACY, ini: 'version = 1\n'}, name='new-file-wins')

            case, _ = run('save', '1')
            text = (case / ini).read_text(encoding='utf-8')
            self.assertIn('version = 1\n', text)
            self.assertIn('rumble = 50\n', text)
            if os.name != 'nt' and os.geteuid():
                locked = root / 'locked'
                locked.mkdir()
                (locked / ini).write_text('version = 1\nrumble = 25\n')
                locked.chmod(0o555)
                try:
                    result = subprocess.run([str(executable), 'save', '0'], cwd=locked,
                                            capture_output=True, text=True)
                finally:
                    locked.chmod(0o755)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual((locked / ini).read_text(), 'version = 1\nrumble = 25\n')
            # A directory in the file's place cannot be replaced by a rename.
            blocked = root / 'blocked'
            (blocked / ini / 'inside').mkdir(parents=True)
            result = subprocess.run([str(executable), 'save', '0'], cwd=blocked,
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual([p.name for p in blocked.iterdir()], [ini])

            rom = root / 'synthetic.sfc'
            data = bytes(1048576)
            rom.write_bytes(data)
            old = {name: text for name, text in self.LEGACY.items() if 'courses' not in name}
            for name, files in {'look-older-files': old, 'look-settings': {ini: 'version = 1\npreset = modern\n'}}.items():
                run('look', str(rom), hashlib.sha256(data).hexdigest(), files=files, name=name)
            case, _ = run('launcher', str(rom), hashlib.sha256(data).hexdigest())
            self.assertIn('preset = modern\n', (case / ini).read_text())
