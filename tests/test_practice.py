import os
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class PracticeTest(unittest.TestCase):
    def test_menu_and_save_lifecycle(self):
        root = Path(__file__).resolve().parents[1]
        framework = Path(os.environ.get('SNESRECOMP_ROOT', root / 'local/guarded-framework'))
        compiler = shutil.which('gcc')
        if not compiler or not (framework / 'runner/src/cpu_state.h').is_file():
            self.skipTest('Requires GCC and pinned framework (SNESRECOMP_ROOT)')
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / 'practice_test.exe'
            build = subprocess.run([
                compiler, '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Wextra', '-Werror',
                '-I', str(root / 'src'), '-I', str(framework / 'runner/src'),
                str(root / 'tests/practice_test.c'), str(root / 'src/practice.c'),
                str(root / 'src/netplay.c'),
                str(root / 'src/editor_view.c'), str(root / 'src/editor_orbit.c'),
                str(root / 'src/course_camera.c'), str(root / 'src/course_geometry.c'),
                str(root / 'src/course_terrain.c'),
                str(root / 'src/hd_image.c'), str(root / 'src/hd_scaler.c'), str(root / 'src/host_parallel.c'),
                str(root / 'src/practice_draw.c'), str(root / 'src/hd_pack.c'),
                str(root / 'src/course_hud.c'), str(root / 'src/course_pack.c'), str(root / 'src/hole_editor.c'),
                str(root / 'src/hole_import.c'), str(root / 'src/editor_map.c'),
                str(root / 'src/editor_export.c'),
                str(framework / 'runner/src/host_paths.c'),
                str(framework / 'runner/src/sha256.c'),
                str(root / 'src/dev_start.c'),
                str(framework / 'runner/src/snes_overlay_draw.c'),
                '-lm', '-lpthread', '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            caller = Path(directory) / 'caller'
            caller.mkdir()
            shared = (root / 'examples/two-enemies/hole-01.kdchole').read_bytes()
            (exe.parent / 'hole-02.kdchole').write_bytes(shared)
            v2 = bytearray(8 + 40 * 40 * 4)
            v2[:8] = b'KDCH\x02\x28\x28\x00'
            for cell, obj in ((0, 12), (1, 0x40), (2, 0x41)):
                v2[8 + cell * 4:12 + cell * 4] = bytes((1, 0, obj, 0))
            (exe.parent / 'hole-03.kdchole').write_bytes(v2)
            result = subprocess.run([str(exe)], cwd=caller, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual((exe.parent / 'hole-01.kdchole').read_bytes(), shared)
            self.assertEqual(list(caller.iterdir()), [])


@unittest.skipUnless(os.environ.get('KDC_TEST_PRACTICE') == '1',
                     'set KDC_TEST_PRACTICE=1 for real-ROM menu checks')
class PracticeRuntimeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = Path(__file__).resolve().parents[1]
        cls.rom = Path(os.environ.get('KDC_PRACTICE_ROM', cls.root / "Kirby's Dream Course (USA).sfc"))
        if hashlib.sha256(cls.rom.read_bytes()).hexdigest() != (
                '0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b'):
            raise ValueError('Practice checks require the exact supported ROM')
        cls.executable = Path(os.environ.get('KDC_PRACTICE_EXECUTABLE',
            cls.root / 'local/guarded-build' /
            ('KirbyDreamCourseRecomp.exe' if os.name == 'nt' else 'KirbyDreamCourseRecomp')))

    @staticmethod
    def tap(button):
        return f'press {button} 2\nwait 12\n'

    def entry(self):
        return ('wait 500\n' + self.tap('start') + 'wait 120\ndump ordinary\n' +
                self.tap('down') * 3 + self.tap('a') + 'wait 30\n')

    def editor_entry(self):
        # The title menu lists 1PLAY GAME, 1P VS CPU, 2PLAY GAME, PRACTICE,
        # HOLE EDITOR and DEMO PLAY, so HOLE EDITOR is the fifth row.
        return ('wait 500\n' + self.tap('start') + 'wait 120\n' +
                self.tap('down') * 4 + self.tap('a') + 'wait 30\n')

    def select(self, mode=0, last=False, ability=0):
        # Mode -> course -> hole -> ability -> play, using mapped P1 inputs.
        return (self.tap('right') * mode + self.tap('a') +
                (self.tap('left') if last else '') + self.tap('a') +
                (self.tap('left') if last else '') + self.tap('a') +
                self.tap('right') * ability + self.tap('a') + self.tap('a'))

    def test_title_editor_create_and_play(self):
        tap = self.tap
        title = 'wait 500\n' + tap('start') + 'wait 120\n'
        enter = title + tap('down') * 4 + tap('a') + 'wait 30\n'
        paint = tap('a') + tap('right') + tap('r') + tap('a') + tap('right') + tap('a')
        shot = 'press a 1\nwait 94\npress a 1\nwait 23\npress a 1\n'
        files, log = self.run_case(enter + paint + 'wait 60\n' + tap('start') + 'wait 600\ndump ready\n' +
                                   shot + 'wait 80\ndump hit\nwait 135\ndump sink\nwait 220\ndump returned\n' +
                                   tap('b') + 'wait 600\ndump exit\n',
                                   extra_env={'SNESRECOMP_SCREENSHOT': 'editor.ppm',
                                              'SNESRECOMP_SCREENSHOT_FRAME': '860'})
        # Composed editor frame before Start. The course's checkerboard fills
        # the viewport and the selected cell has a gold diamond outline.
        magic, size, maximum, pixels = files['editor.ppm'].split(b'\n', 3)
        self.assertEqual((magic, size, maximum), (b'P6', b'256 224', b'255'))
        field = pixels[40*256*3:190*256*3]
        for rgb in ((82, 90, 140), (222, 222, 198)):
            self.assertGreater(field.count(bytes(rgb)), 5000)
        self.assertGreater(field.count(bytes((255, 237, 130))), 50)
        self.assertEqual(files['ready.wram.bin'][0x8390+64:0x8390+67], bytes((12, 64, 64)))
        self.assertEqual(files['ready.wram.bin'][0x1004], 0x89)
        self.assertEqual(files['returned.wram.bin'][0x1004], 0x99)
        self.assertEqual(files['exit.wram.bin'][0x1004], 0x82)
        self.assertEqual(files['hit.wram.bin'][0x8390+66], 8)
        self.assertNotEqual(files['sink.wram.bin'][0xda4a], 0)
        self.assertIn('hole finished, returned to editor', log)
        self.assertIn('returned to ordinary title', log)

    def test_editor_music_is_learn_the_rules(self):
        tap = self.tap
        title = 'wait 500\n' + tap('start') + 'wait 120\n'
        enter = title + tap('down') * 4 + tap('a') + 'wait 150\n'
        script = enter + 'dump editor\n' + tap('b') + 'wait 150\ndump title\n'
        script += tap('down') * 3 + tap('a') + 'wait 60\n'
        script += tap('down') * 5 + tap('a') + 'wait 150\ndump practice_editor\n'
        script += tap('b') + 'wait 150\ndump picker\n'
        files, _ = self.run_case(script)
        self.assertEqual(files['editor.wram.bin'][0x1004], 0x99)
        self.assertEqual(files['title.wram.bin'][0x1004], 0x82)
        self.assertEqual(files['practice_editor.wram.bin'][0x1004], 0x99)
        self.assertEqual(files['picker.wram.bin'][0x1004], 0x82)

    def test_editor_shared_two_enemy_hole(self):
        tap = self.tap
        enter = self.editor_entry()
        # Place a tee and two Waddle Dees in consecutive cells.
        layout = (tap('a') + tap('right') + tap('r') + tap('a') +
                  tap('right') + tap('a'))
        save = tap('select') + tap('a')
        files, _ = self.run_case(enter + layout + save)
        shared = files['hole-01.kdchole']
        self.assertEqual(len(shared), 440)
        self.assertEqual(shared[:8], b'KDCH\x01\x0c\x0c\x00')
        self.assertEqual(shared[8+64*3:8+67*3], bytes((1,0,12, 1,0,64, 1,0,64)))

        # A fresh process receives only the file. Launch through the editor
        # and use the guest shot meter. No state pokes or completion shortcuts.
        load = tap('select') + tap('down') + tap('a')
        shot = ('press a 1\nwait 94\npress a 1\nwait 23\npress a 1\n')
        play = (enter + load + tap('start') + 'wait 600\ndump ready\n' + shot +
                'wait 80\ndump hit\nwait 135\ndump sink\nwait 220\n')
        # After the cup, move the tee on the returned board and save to slot 2.
        replay = play + tap('up') + tap('a') + tap('select') + tap('right') + tap('a')
        previous = None
        for bounce in ('1', '0'):
            files, log = self.run_case(replay, bounce=bounce, shared_hole=shared)
            ready = files['ready.wram.bin']
            hit = files['hit.wram.bin']
            sink = files['sink.wram.bin']
            self.assertEqual(ready[0x8390+64:0x8390+67], bytes((12,64,64)))
            self.assertEqual(hit[0xd8ae], 5)
            self.assertEqual(hit[0x8390+66], 8)  # Cup at the second enemy.
            self.assertEqual(hit[0xb4b8:0xb4ba], bytes((8,0)))
            self.assertEqual(sink[0xd8ae], 6)
            self.assertNotEqual(sink[0xda4a], 0)
            self.assertIn('hole finished, returned to editor', log)
            changed = files['hole-02.kdchole']
            self.assertEqual(changed[8+64*3+2], 0)
            self.assertEqual(changed[8+76*3+2], 12)
            self.assertEqual(files['hole-01.kdchole'], shared)
            if previous:
                self.assertEqual((ready, hit, sink), previous)
            previous = (ready, hit, sink)

    def test_editor_exports_slots_as_course_ips(self):
        tap = self.tap
        script = (self.editor_entry() + tap('select') +
                  tap('down') * 2 + tap('a') + 'wait 90\n')
        files, _ = self.run_case(script, shared_course=True, frames=1500)
        patch = files['custom-course.ips']
        self.assertTrue(patch.startswith(b'PATCH'))
        self.assertTrue(patch.endswith(b'EOF'))
        self.assertGreater(len(patch), 100)

    def test_editor_terrain_and_obstacles(self):
        tap = self.tap
        shared = (self.root / 'examples/two-enemies/hole-01.kdchole').read_bytes()
        # Move away from the shot line. Paint sand, raise twice, lower once,
        # then cut a gap alongside it. Inspect the map the guest actually uses.
        setup = self.editor_entry() + tap('select') + tap('down') + tap('a')
        paint = (tap('down') + tap('r') * 2 + tap('a') + tap('l') * 3 +
                 tap('y') + tap('down') * 2 + tap('a') + tap('a') * 2 +
                 tap('y') + tap('down') + tap('a') + tap('a') +
                 tap('left') + tap('y') + tap('up') * 2 + tap('a') + tap('a'))
        files, _ = self.run_case(setup + paint + tap('start') + 'wait 600\ndump terrain\n',
                                 shared_hole=shared)
        ram = files['terrain.wram.bin']
        sand = 4 * 12 + 4
        self.assertEqual(ram[0x8390+sand], 4)
        self.assertEqual(ram[0x7390+sand], 1)
        self.assertEqual(ram[0x6b90+sand-1:0x6b90+sand+1], bytes((0,1)))
        self.assertTrue(any(ram[0x19800:0x20000]))  # Sand overlay on BG2.

    def test_editor_large_canvas_and_brushes(self):
        tap = self.tap
        enter = self.editor_entry()
        # Hold paint while crossing the canvas, then place the tee at the
        # opposite corner and select Waddle Doo from the enemy submenu.
        paint = (tap('l') + 'press a+right+up 230\nwait 12\n' +
                 tap('r') + tap('a') + tap('l') + tap('left') + tap('a') +
                 tap('r') * 2 + tap('y') + tap('down') * 2 + tap('a') + tap('a') +
                 tap('left') + tap('a'))
        # Place a sloped water hazard and a diagonal terrain tile.
        paint += (tap('down') + tap('r') + tap('y') + tap('r') * 4 +
                  tap('down') * 5 + tap('a') + tap('a') +
                  tap('left') + tap('r') * 2 + tap('y') + tap('l') +
                  tap('down') + tap('a') + tap('a'))
        files, _ = self.run_case(enter + paint + tap('select') + tap('a'))
        shared = files['hole-01.kdchole']
        self.assertEqual(shared[:8], b'KDCH\x03\x40\x40\x00')
        self.assertEqual(shared[8:12], bytes((12, 12, 0, 0)))
        self.assertEqual(len(shared), 12 + 64 * 64 * 4)
        cell = lambda x, y: shared[12 + 4*(64*y+x):16 + 4*(64*y+x)]
        self.assertEqual(cell(40, 41), bytes((1, 0, 12, 0)))
        self.assertEqual(cell(39, 41), bytes((1, 0, 0x42, 0)))
        self.assertEqual(cell(38, 41), bytes((1, 0, 0x42, 0)))
        self.assertEqual(cell(38, 40), bytes((4, 1, 0x64, 0)))
        self.assertEqual(cell(37, 40), bytes((17, 1, 0, 0)))

        load = tap('select') + tap('down') + tap('a')
        files, _ = self.run_case(enter + load + tap('start') + 'wait 600\ndump large\n',
                                 shared_hole=shared)
        ram = files['large.wram.bin']
        word = lambda address: int.from_bytes(ram[address:address+2], 'little')
        self.assertEqual((word(0x8b90), word(0x8b92), word(0x8b94)), (1722, 41, 42))
        self.assertEqual(ram[0x8390+1719:0x8390+1722], bytes((0x42, 0x42, 12)))
        self.assertEqual(ram[0x6b90+1677:0x6b90+1679], bytes((17, 4)))
        self.assertEqual(word(0xb6fa), 2)  # The original water graphics task.

    def test_picker_keeps_running(self):
        files, _ = self.run_case(self.entry() +
            'dump picker\nwait 90\ndump animated\n' + self.tap('b') + 'dump back\n', observe=True)
        for suffix in ('wram.bin', 'fb.bmp'):
            self.assertNotEqual(hashlib.sha256(files[f'picker.{suffix}']).hexdigest(),
                                hashlib.sha256(files[f'animated.{suffix}']).hexdigest())
        self.assertEqual(files['ordinary.sram.bin'], files['back.sram.bin'])
        clocks = [int(line.split()[1]) for line in files['apu.log'].decode().splitlines()]
        # The picker starts near tick 730. Its APU must continue advancing.
        self.assertGreater(clocks[800], clocks[740])

    def test_starting_abilities(self):
        for ability in range(11):
            with self.subTest(ability=ability):
                files, _ = self.run_case(self.entry() + self.select(ability=ability) +
                                        'wait 600\ndump loaded\n')
                ram = files['loaded.wram.bin']
                self.assertEqual(ram[0xd852:0xd856], bytes((ability, 0, ability, 0)))
                self.assertEqual(ram[0xd9c4:0xd9c6], bytes((ability, 0)))

    def test_completed_hole_returns_to_picker(self):
        for mode in (0, 3):
            for last in (False, True):
                with self.subTest(mode=mode, last=last):
                    # Discover this hole's allocated shot task, then replay
                    # identical input and mark that shot/hole finished. This
                    # exercises the original main-loop completion branch.
                    shot = (self.entry() + self.select(mode, last=last, ability=10) +
                            'wait 600\n' + self.tap('a') + 'dump shot\n')
                    before, _ = self.run_case(shot)
                    slot = int.from_bytes(before['shot.wram.bin'][0x6b48:0x6b4a], 'little')
                    self.assertLess(slot, 128)
                    self.assertEqual(slot % 2, 0)
                    script = shot + ('poke da4a 0100\npoke d956 01000100\n'
                                     f'poke {0x531c + slot:x} 0100\n'
                                     'wait 300\ndump completed\nwait 90\ndump picker\n')
                    script += self.tap('a') + 'wait 600\ndump replayed\n'
                    files, log = self.run_case(script)
                    self.assertEqual(before['shot.wram.bin'], files['shot.wram.bin'])
                    self.assertIn('Practice: hole finished, returned to picker', log)
                    self.assertNotEqual(files['completed.wram.bin'], files['picker.wram.bin'])
                    map_id = (223 if last else 192) if mode else (63 if last else 0)
                    self.check_map(files, 'replayed', map_id, mode >= 2)
                    self.assertEqual(files['replayed.wram.bin'][0xd852], 10)
                    self.assertEqual(files['ordinary.sram.bin'], files['saves/save.srm'])

    def run_case(self, script, bounce='1', executable=None, observe=False, frames=5000, extra_env=None,
                 extra_args=(), shared_hole=None, shared_course=False):
        with tempfile.TemporaryDirectory(prefix='practice-', dir=self.root / 'local') as directory:
            case = Path(directory)
            host = case / self.executable.name
            shutil.copy2(executable or self.executable, host)
            (case / 'saves').mkdir()
            (case / 'saves/save.srm').write_bytes(bytes(8192))
            (case / 'config.ini').write_text(
                '[General]\nAutosave=0\nDisableFrameDelay=1\n'
                '[Graphics]\nOutputMethod=SDL-Software\nNewRenderer=1\nNoSpriteLimits=0\n'
                '[Sound]\nEnableAudio=1\nAudioFreq=32000\n'
                '[Controller]\nSourceP1=0\nSourceP2=0\n'
                '[GamepadMap]\nEnableGamepad1=false\nEnableGamepad2=false\n')
            if shared_hole is not None:
                (case / 'hole-01.kdchole').write_bytes(shared_hole)
            if shared_course:
                shared = (self.root / 'examples/two-enemies/hole-01.kdchole').read_bytes()
                for index in range(1, 9):
                    (case / f'hole-{index:02d}.kdchole').write_bytes(shared)
            (case / 'input.script').write_text(script + '\nquit\n')
            env = {k: v for k, v in os.environ.items()
                   if not k.startswith(('SNESRECOMP_', 'KDC_', 'SDL_', 'LNG_'))}
            env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                       SNESRECOMP_RUN_FRAMES=str(frames), SNESRECOMP_APU_BEAM_ELAPSED='1',
                       SNESRECOMP_APU_HANDOFF='1', SNESRECOMP_APU_ABSOLUTE_PREANCHOR='1',
                       SNESRECOMP_LLE_BOUNCE=bounce, SNESRECOMP_DUMP_DIR=str(case))
            if observe:
                env['KDC_APU_STATE_LOG'] = str(case / 'apu.log')
            if extra_env:
                env.update(extra_env)
            result = subprocess.run([str(host), '--no-launcher', '--rom', str(self.rom),
                                     '--script', str(case / 'input.script'), *extra_args],
                                    env=env, capture_output=True, text=True, errors='replace', timeout=150)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('script quit', result.stderr)
            files = {str(p.relative_to(case)).replace('\\', '/'): p.read_bytes()
                     for p in case.rglob('*') if p.is_file() and p.suffix in ('.bin', '.srm', '.bmp', '.log', '.kdchole', '.ppm', '.ips')}
            return files, result.stderr

    def check_map(self, files, tag, map_id, players):
        ram = files[f'{tag}.wram.bin']
        word = lambda a: int.from_bytes(ram[a:a + 2], 'little')
        self.assertEqual(word(0xabb2), map_id)
        self.assertEqual(word(0x17ff), players)
        self.assertGreater(word(0x8b92), 0)
        self.assertGreater(word(0x8b94), 0)
        self.assertEqual(word(0xed07), 0)

    def test_starts_and_dispatch(self):
        for mode, map_id in enumerate((63, 127, 159, 223)):
            with self.subTest(mode=mode):
                script = self.entry() + self.select(mode, last=True) + 'wait 600\ndump loaded\n'
                native, _ = self.run_case(script)
                self.check_map(native, 'loaded', map_id, mode >= 2)
                self.assertEqual(native['ordinary.sram.bin'], native['saves/save.srm'])
                self.assertIn('saves/practice/save.srm', native)
                if mode in (0, 3):
                    fallback, _ = self.run_case(script, bounce='0')
                    self.assertEqual(native['loaded.wram.bin'], fallback['loaded.wram.bin'])
                if mode == 0:
                    repeated, _ = self.run_case(script)
                    self.assertEqual(native['loaded.wram.bin'], repeated['loaded.wram.bin'])

    def test_restart_change_exit(self):
        script = self.entry() + self.select() + 'wait 600\ndump first\n'
        script += self.tap('start') + 'dump paused\nwait 30\ndump still_paused\n'
        script += self.tap('b') + 'wait 30\n'
        script += self.tap('start') + self.tap('down') + self.tap('a')
        script += 'wait 600\ndump restarted\n'
        script += self.tap('start') + self.tap('down') * 2 + self.tap('a')
        script += self.select(3, last=True) + 'wait 600\ndump changed\n'
        script += self.tap('start') + self.tap('down') * 3 + self.tap('a')
        script += 'wait 600\ndump exited\n'
        files, log = self.run_case(script)
        self.check_map(files, 'first', 0, 0)
        self.check_map(files, 'restarted', 0, 0)
        self.check_map(files, 'changed', 223, 1)
        self.assertEqual(files['paused.wram.bin'], files['still_paused.wram.bin'])
        self.assertIn('Practice: returned to ordinary title', log)
        self.assertEqual(files['ordinary.sram.bin'], files['exited.sram.bin'])
        self.assertEqual(files['ordinary.sram.bin'], files['saves/save.srm'])

    def test_choose_a_hole_with_japanese_title(self):
        japan_rom = os.environ.get('KDC_TEST_JAPAN_ROM')
        if not japan_rom:
            self.skipTest('Set KDC_TEST_JAPAN_ROM to the supported Kirby Bowl ROM')
        script = self.entry() + self.select() + 'wait 600\ndump first\n'
        script += self.tap('start') + self.tap('down') * 2 + self.tap('a') + 'wait 360\n'
        script += self.select(last=True) + 'wait 600\ndump changed\n'
        script += self.tap('start') + self.tap('down') * 3 + self.tap('a')
        script += 'wait 600\ndump exited\n' + self.tap('start') + 'wait 120\ndump reopened\n'
        files, log = self.run_case(script, extra_args=[
            '--companion-rom', str(Path(japan_rom).resolve(strict=True)), '--title-region', 'japan'])
        self.check_map(files, 'first', 0, 0)
        self.check_map(files, 'changed', 63, 0)
        self.assertIn('Practice: returned to ordinary title', log)
        japan_title_timer = int.from_bytes(files['exited.wram.bin'][0xea84:0xea86], 'little')
        self.assertIn(japan_title_timer, range(800, 1200))
        self.assertEqual(files['ordinary.sram.bin'], files['reopened.sram.bin'])
        self.assertEqual(files['ordinary.sram.bin'], files['saves/save.srm'])
        self.assertIn('saves/practice/save.srm', files)

    def test_ordinary_boot_unchanged(self):
        baseline = os.environ.get('KDC_PRACTICE_BASELINE')
        if not baseline:
            self.skipTest('set KDC_PRACTICE_BASELINE to a pre-change executable')
        script = 'wait 240\ndump boot\n'
        before, _ = self.run_case(script, executable=baseline)
        after, _ = self.run_case(script)
        self.assertEqual(before['boot.wram.bin'], after['boot.wram.bin'])
        self.assertEqual(before['boot.sram.bin'], after['boot.sram.bin'])
