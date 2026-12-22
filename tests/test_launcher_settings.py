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
        return self.build(directory, test, 'src/launcher_settings.c', 'src/course_pack.c',
                          'src/hd_pack.c', ui / 'src/common/sha256.c', 'runner/sha256.c',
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
                    self.assertEqual((Path(directory) / 'kdc-widescreen.cfg').read_text().strip(), '21:9')
                    self.assertEqual((Path(directory) / 'kdc-hd.cfg').read_text().strip(), '0')
                    pack_config = case / 'kdc-hd-ui.cfg'
                    self.assertEqual(pack_config.read_text(encoding='utf-8'), '1\ninterface é.pack')
                    self.assertEqual((Path(directory) / 'kdc-transitions.cfg').read_text().strip(), '1')
                    self.assertEqual((Path(directory) / 'kdc-courses.cfg').read_text().strip(), '1')
                    self.assertEqual((Path(directory) / 'kdc-replays.cfg').read_text().strip(), '1 0')
                    rom.write_bytes(data)
                    reloaded = subprocess.run(args + ['reload', 'check'], capture_output=True,
                                              text=True, cwd=directory, env=env)
                    self.assertEqual(reloaded.returncode, 0, reloaded.stdout + reloaded.stderr)
                    cleared = subprocess.run(args + ['clear', 'check'], capture_output=True,
                                             text=True, cwd=directory, env=env)
                    self.assertEqual(cleared.returncode, 0, cleared.stdout + cleared.stderr)
                    self.assertEqual(pack_config.read_bytes(), b'1\n')
                    # Exercise the override on an install with no pack settings.
                    pack_config.unlink()
                    overridden = subprocess.run(args + ['override', 'check'], capture_output=True,
                                                text=True, cwd=directory,
                                                env={**env, 'KDC_HD_PACK': 'interface é.pack'})
                    self.assertEqual(overridden.returncode, 0, overridden.stdout + overridden.stderr)
                    pack_config.unlink()
                    (Path(directory) / 'kdc-courses.cfg').unlink()
                    (Path(directory) / 'kdc-transitions.cfg').unlink()
                    (Path(directory) / 'kdc-replays.cfg').unlink()
                    (Path(directory) / 'kdc-regions.cfg').unlink()
                    (Path(directory) / 'kdc-widescreen.cfg').unlink()
                    self.assertEqual((Path(directory) / 'kdc-hud.cfg').read_text().strip(), 'edges')
                    (Path(directory) / 'kdc-hud.cfg').unlink()
                    self.assertEqual((Path(directory) / 'kdc-presentation.cfg').read_text().strip(), '1 144')
                    (Path(directory) / 'kdc-presentation.cfg').unlink()
                    (Path(directory) / 'kdc-hd.cfg').unlink()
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
