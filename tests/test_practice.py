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
                str(root / 'src/editor_export.c'), str(root / 'src/editor_canvas.c'),
                str(root / 'src/editor_parts.c'), str(root / 'src/editor_course.c'),
                str(root / 'src/editor_ui.c'),
                str(framework / 'runner/src/host_paths.c'),
                str(framework / 'runner/src/sha256.c'),
                str(root / 'src/dev_start.c'),
                str(framework / 'runner/src/snes_overlay_draw.c'),
                '-lm', '-lpthread', '-o', str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            caller = Path(directory) / 'caller'
            caller.mkdir()
            result = subprocess.run([str(exe)], cwd=caller, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            # Courses are kept beside the program, not where it was started.
            self.assertTrue((exe.parent / 'course-01.kdccourse').is_file())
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

    # The editor by controller. Y opens the parts shelf with the current part
    # chosen, L and R change its group, right moves along it and A goes back
    # to the board holding that part. Land, Foes, Hazards, Water, Gadgets.
    def pick(self, group, part=0):
        tap = self.tap
        return tap('y') + tap('r') * group + tap('right') * part + tap('a')

    def build_hole(self):
        """Kirby and two Waddle Dees in consecutive cells, along +X."""
        tap = self.tap
        return (self.pick(0, 3) + tap('a') + tap('right') +
                self.pick(1) + tap('a') + tap('right') + tap('a'))

    # The course drawer opens on its tabs; Save and exit is always at the foot.
    def leave_editor(self):
        return self.tap('select') + self.tap('up') + self.tap('a')

    SHOT = 'press a 1\nwait 94\npress a 1\nwait 23\npress a 1\n'

    @staticmethod
    def course_holes(course):
        """The .kdchole images inside a saved course, None where empty."""
        assert course[:8] == b'KDCC\x01\x00\x00\x00'
        at, holes = 32, []
        for _ in range(8):
            size = int.from_bytes(course[at:at + 4], 'little')
            holes.append(course[at + 4:at + 4 + size] or None)
            at += 4 + size
        assert at == len(course)
        return holes

    @staticmethod
    def hole_cells(hole):
        """{(x, y): (terrain, height, object, edges)} for every used cell."""
        start, cells = 12 if hole[4] == 3 else 8, 3 if hole[4] == 1 else 4
        out = {}
        for i in range(hole[5] * hole[6]):
            cell = tuple(hole[start + i * cells:start + (i + 1) * cells])
            if any(cell):
                out[i % hole[5], i // hole[5]] = (cell + (0,))[:4]
        return out

    def hole_objects(self, hole):
        return {at: cell for at, cell in self.hole_cells(hole).items() if cell[2] or cell[3]}

    def guest_course(self, ram):
        """The loaded course's size and object plane, as the guest holds them."""
        word = lambda at: int.from_bytes(ram[at:at + 2], 'little')
        width, height = word(0x8b92), word(0x8b94)
        self.assertEqual(word(0x8b90), width * height)
        return width, height, ram[0x8390:0x8390 + width * height]

    def check_shot(self, files):
        """Kirby hits the first enemy, the second becomes the cup, and he sinks."""
        ready, hit, sink = (files[f'{tag}.wram.bin'] for tag in ('ready', 'hit', 'sink'))
        _, _, objects = self.guest_course(ready)
        tee = objects.index(12)
        self.assertEqual(objects[tee:tee + 3], bytes((12, 64, 64)))
        self.assertEqual(hit[0x8390 + tee + 2], 8)
        self.assertNotEqual(sink[0xda4a], 0)
        return ready, hit, sink

    def test_title_editor_create_and_play(self):
        enter = self.editor_entry()
        files, log = self.run_case(enter + self.build_hole() + 'wait 60\n' + self.tap('start') +
                                   'wait 600\ndump ready\n' + self.SHOT +
                                   'wait 80\ndump hit\nwait 135\ndump sink\nwait 220\ndump returned\n' +
                                   self.leave_editor() + 'wait 600\ndump exit\n',
                                   extra_env={'SNESRECOMP_SCREENSHOT': 'editor.ppm',
                                              'SNESRECOMP_SCREENSHOT_FRAME': '900'})
        # The composed editor picture before Start: the course's own green and
        # cream checkerboard under the editor's light panels.
        magic, size, maximum, pixels = files['editor.ppm'].split(b'\n', 3)
        self.assertEqual((magic, maximum), (b'P6', b'255'))
        width, height = map(int, size.split())
        # Drawn at four times the console's resolution.
        self.assertGreaterEqual(width, 4 * 256)
        self.assertEqual(height, 4 * 224)
        self.assertGreater(len({pixels[i:i + 3] for i in range(0, len(pixels), 21)}), 200)
        self.check_shot(files)
        self.assertEqual(files['ready.wram.bin'][0x1004], 0x89)
        self.assertEqual(files['returned.wram.bin'][0x1004], 0x99)
        self.assertEqual(files['exit.wram.bin'][0x1004], 0x82)
        self.assertIn('hole finished, returned to editor', log)
        self.assertIn('returned to ordinary title', log)

    def test_editor_music_is_learn_the_rules(self):
        tap = self.tap
        script = self.editor_entry() + 'wait 120\ndump editor\n'
        script += self.leave_editor() + 'wait 150\ndump title\n'
        script += tap('down') * 3 + tap('a') + 'wait 60\n'
        script += tap('down') * 5 + tap('a') + 'wait 150\ndump practice_editor\n'
        script += self.leave_editor() + 'wait 150\ndump picker\n'
        files, _ = self.run_case(script)
        self.assertEqual(files['editor.wram.bin'][0x1004], 0x99)
        self.assertEqual(files['title.wram.bin'][0x1004], 0x82)
        self.assertEqual(files['practice_editor.wram.bin'][0x1004], 0x99)
        self.assertEqual(files['picker.wram.bin'][0x1004], 0x82)

    def test_editor_shared_two_enemy_hole(self):
        tap = self.tap
        # Saved without being asked, a moment after the last change.
        files, _ = self.run_case(self.editor_entry() + self.build_hole() + 'wait 60\n')
        built = self.course_holes(files['course-01.kdccourse'])
        self.assertEqual(built[1:], [None] * 7)
        objects = self.hole_objects(built[0])
        (x, y) = next(at for at, cell in objects.items() if cell[2] == 12)
        self.assertEqual(objects, {(x, y): (1, 0, 12, 0), (x + 1, y): (1, 0, 64, 0),
                                   (x + 2, y): (1, 0, 64, 0)})

        # A hole file from an earlier version opens as a course. Launch it
        # through the editor and use the guest's shot meter: no state pokes or
        # completion shortcuts. Then move the tee on the returned board.
        shared = (self.root / 'examples/two-enemies/hole-01.kdchole').read_bytes()
        script = (self.editor_entry() + tap('start') + 'wait 600\ndump ready\n' + self.SHOT +
                  'wait 80\ndump hit\nwait 135\ndump sink\nwait 220\n' +
                  self.pick(0, 3) + tap('up') + tap('a') + 'wait 60\n')
        previous = None
        for bounce in ('1', '0'):
            files, log = self.run_case(script, bounce=bounce, shared_hole=shared)
            result = self.check_shot(files)
            self.assertEqual((result[1][0xd8ae], result[2][0xd8ae]), (5, 6))
            self.assertIn('hole finished, returned to editor', log)
            before = self.hole_objects(shared)
            after = self.hole_objects(self.course_holes(files['course-01.kdccourse'])[0])
            tee = next(at for at, cell in before.items() if cell[2] == 12)
            moved = next(at for at, cell in after.items() if cell[2] == 12)
            self.assertEqual(moved, (tee[0], tee[1] + 1))
            self.assertEqual(sum(cell[2] == 12 for cell in after.values()), 1)
            self.assertEqual(files['hole-01.kdchole'], shared)
            if previous:
                self.assertEqual(result, previous)
            previous = result

    def test_editor_course_as_ips_and_in_the_game(self):
        tap = self.tap
        # Share page: Add to my game, then Save as a file below it.
        script = (self.editor_entry() + tap('select') + tap('r') * 2 +
                  tap('down') + tap('a') + 'wait 90\n' + tap('down') + tap('a') + 'wait 90\n')
        files, _ = self.run_case(script, shared_course=True)
        patches = {name: data for name, data in files.items() if name.endswith('.ips')}
        self.assertEqual(len(patches), 2, sorted(files))
        self.assertEqual(len(set(patches.values())), 1)
        patch = next(iter(patches.values()))
        self.assertTrue(patch.startswith(b'PATCH') and patch.endswith(b'EOF'))
        self.assertIn('courses', {name.split('/')[0] for name in patches})
        self.assertEqual(sum(hole is not None for hole in
                             self.course_holes(files['course-01.kdccourse'])), 8)

    def test_editor_terrain_and_obstacles(self):
        tap = self.tap
        shared = (self.root / 'examples/two-enemies/hole-01.kdchole').read_bytes()
        # Move away from the shot line. Paint sand, raise twice, lower once,
        # then cut a gap alongside it. Inspect the map the guest actually uses.
        paint = (tap('down') + self.pick(2) + tap('a') +
                 self.pick(3, 1) + tap('a') * 2 + self.pick(0, 1) + tap('a') +
                 tap('left') + tap('b'))
        files, _ = self.run_case(self.editor_entry() + paint + tap('start') + 'wait 600\ndump terrain\n',
                                 shared_hole=shared)
        ram = files['terrain.wram.bin']
        width, _, objects = self.guest_course(ram)
        sand = objects.index(4)
        self.assertEqual(sand, objects.index(12) - width)
        self.assertEqual(ram[0x7390 + sand], 1)
        self.assertEqual(ram[0x6b90 + sand - 1:0x6b90 + sand + 1], bytes((0, 1)))
        self.assertTrue(any(ram[0x19800:0x20000]))  # Sand overlay on BG2.

    def test_editor_large_canvas_and_brushes(self):
        tap = self.tap
        # Hold paint while crossing the canvas, then put the tee at the far
        # corner with two Waddle Doos beside it.
        paint = ('press a+right+up 230\nwait 12\n' + self.pick(0, 3) + tap('a') + tap('left') +
                 self.pick(1, 2) + tap('a') + tap('left') + tap('a'))
        # A waterfall slope facing up-left (X turns it) and a steep corner,
        # four along from the tee, which its group still has chosen.
        paint += (tap('down') + self.pick(2, 2) + tap('x') * 3 + tap('a') +
                  tap('left') + self.pick(2, 4) + tap('a') + 'wait 60\n')
        files, _ = self.run_case(self.editor_entry() + paint)
        hole = self.course_holes(files['course-01.kdccourse'])[0]
        cells, objects = self.hole_cells(hole), self.hole_objects(hole)
        self.assertGreater(max(x for x, _ in cells), 24)
        self.assertGreater(max(y for _, y in cells), 24)
        x, y = next(at for at, cell in objects.items() if cell[2] == 12)
        self.assertEqual({at: cell[2] for at, cell in objects.items()},
                         {(x, y): 12, (x - 1, y): 0x42, (x - 2, y): 0x42, (x - 2, y - 1): 0x67})
        self.assertEqual(cells[x - 3, y - 1], (16, 1, 0, 0))

        # A fresh process receives only that hole and plays it.
        files, _ = self.run_case(self.editor_entry() + tap('start') + 'wait 600\ndump large\n',
                                 shared_hole=hole)
        ram = files['large.wram.bin']
        width, _, plane = self.guest_course(ram)
        self.assertLessEqual(len(plane), 2048)
        for (cx, cy), cell in objects.items():
            self.assertEqual(plane[cy * width + cx], cell[2])
        self.assertEqual(ram[0x6b90 + (y - 1) * width + x - 3], 16)
        self.assertEqual(int.from_bytes(ram[0xb6fa:0xb6fc], 'little'), 2)  # Original water graphics task.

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
                     for p in case.rglob('*') if p.is_file() and p.suffix in ('.bin', '.srm', '.bmp', '.log', '.kdchole', '.kdccourse', '.ppm', '.ips')}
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
