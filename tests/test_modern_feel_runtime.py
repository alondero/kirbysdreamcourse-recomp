"""Opt-in checks of the modern options in the running game: set KDC_TEST_MODERN=1.

Every run is headless and compares memory, saves, pictures and logs; see docs/gameplay-verification.md."""
from concurrent.futures import ThreadPoolExecutor
import array
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tests.soundtrack import tone, write_flac, write_pack, write_wav  # noqa: E402

ENERGY, LIVES, STROKES, GAME_OVER = 0xd7f0, 0xd7f4, 0x6a64, 0xece3
PLAYER_ABILITY, BALL_U, BALL_V, HOLE = 0xd852, 0xd8ae, 0xd8b2, 0x6a5e
TURN_PLAYER, FACE_HOLE_WON = 0x1803, 0x0c


def word(image, address):
    return int.from_bytes(image[address:address + 2], 'little')


class Run:
    """One finished run of a scenario."""

    def __init__(self, directory, code, output):
        self.directory, self.code, self.output = directory, code, output

    def wram(self, frame):
        name = f'frames/frame_{frame:06}_wram.bin' if isinstance(frame, int) else f'{frame}.wram.bin'
        return (self.directory / name).read_bytes()

    def words(self, address):
        """The word at the end of each captured frame."""
        for path in sorted(self.directory.glob('frames/*_wram.bin')):
            with path.open('rb') as memory:
                memory.seek(address)
                yield int.from_bytes(memory.read(2), 'little')

    def save(self, name='save.srm'):
        return (self.directory / 'saves' / name).read_bytes()

    def lines(self, name):
        path = self.directory / name
        return [json.loads(line) for line in path.read_text().splitlines()] if path.is_file() else []

    @property
    def result(self):
        return json.loads((self.directory / 'result.json').read_text())

    @property
    def state(self):
        return self.result['final_wram_sha256'], self.result['final_sram_sha256']

    @property
    def log(self):
        return (self.directory / 'stderr.log').read_text(errors='replace')

    def pixels(self):
        magic, size, _, data = (self.directory / 'screenshot.ppm').read_bytes().split(b'\n', 3)
        return tuple(map(int, size.split())), data


@unittest.skipUnless(os.environ.get('KDC_TEST_MODERN') == '1', 'set KDC_TEST_MODERN=1; needs a ROM and a build')
class ModernFeelTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.executable = Path(os.environ.get('KDC_MODERN_EXECUTABLE', ROOT / 'local/work-build' / (
            'KirbyDreamCourseRecomp.exe' if os.name == 'nt' else 'KirbyDreamCourseRecomp'))).resolve(strict=True)
        cls.runs = []
        cls.temporary = tempfile.TemporaryDirectory()

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()
        for run in cls.runs:
            shutil.rmtree(run.directory, ignore_errors=True)

    def play(self, *variants):
        """Run (name, settings or None for the scenario's own, flags, changes) side by side."""
        def one(number, name, settings=None, flags=(), changes=None):
            scenario = json.loads((ROOT / f'scenarios/{name}.json').read_text())
            for key in ('host_script', 'aim_script', 'camera_script'):
                if key in scenario:
                    scenario[key] = str(ROOT / 'scenarios' / scenario[key])
            if settings is not None:
                scenario['preferences'] = {'kdc-settings.ini': 'version = 1\n' + settings}
            scenario.update(changes or {})
            if 'host_script' in scenario:
                scenario.pop('events', None)
            path = Path(self.temporary.name) / f'{self.id()}-{number}.json'
            path.write_text(json.dumps(scenario))
            done = subprocess.run([sys.executable, str(ROOT / 'tools/run_game_scenario.py'), str(path),
                                   '--exe', str(self.executable), *flags],
                                  cwd=ROOT, capture_output=True, text=True, timeout=300)
            return Run(Path(done.stdout.splitlines()[0]), done.returncode, done.stdout + done.stderr)

        with ThreadPoolExecutor(min(3, os.cpu_count() or 1)) as pool:
            runs = list(pool.map(lambda item: one(item[0], *item[1]), enumerate(variants)))
        self.runs.extend(runs)
        return runs

    def passed(self, *runs):
        for run in runs:
            self.assertEqual(run.code, 0, run.output)

    # The aiming ribbon and the simulated shot

    def test_ribbon_only_changes_the_picture_of_the_guide(self):
        """aim-controls, with the ribbon and the preview off and on, native and fallback."""
        on = 'trajectory_ribbon = on\ntrue_physics_preview = on\n'
        at = {'screenshot': 640}
        # The same renderer draws the course in 'same'; without either option it is the PPU.
        off, same, native, fallback = self.play(
            ('aim-controls', '', (), at), ('aim-controls', 'smooth_presentation = on\n', (), at),
            ('aim-controls', 'smooth_presentation = on\n' + on, (), at), ('aim-controls', on, ('--fallback',), at))
        self.passed(off, same, native, fallback)
        for run in (same, native, fallback):
            self.assertEqual(off.state, run.state)
        (size, before), (other, after) = same.pixels(), native.pixels()
        self.assertEqual(size, other)
        width, height = size
        changed = [i for i in range(width * height) if before[3 * i:3 * i + 3] != after[3 * i:3 * i + 3]]
        self.assertGreater(len(changed), 50)
        self.assertLess(len(changed), width * height // 8)
        # The course above and to the right of the guide, and all below the ball, are the same.
        self.assertGreater(min(changed) // width, height // 6)
        self.assertLess(max(changed) // width, height * 7 // 8)
        self.assertLess(max(i % width for i in changed), width * 3 // 4)

    def test_simulated_shot_is_the_played_shot(self):
        for name, end in (('trajectory-cup', 'cup'), ('trajectory-rest', 'rest')):
            with self.subTest(name):
                native, fallback = self.play((name,), (name, None, ('--fallback',)))
                self.passed(native, fallback)
                for run in (native, fallback):
                    shots = {line['kind']: line for line in run.lines('trajectory.jsonl')}
                    predicted, played = shots['hit'], shots['played']
                    self.assertEqual(played['end'], end)
                    for key in ('angle', 'loft', 'spin', 'power', 'end', 'cell', 'at', 'foes', 'ability'):
                        self.assertEqual(predicted[key], played[key], key)

    # Rumble and screen shake

    FEEL = 'rumble = 100\nscreen_shake = standard\n'

    def test_haptics_and_shake_do_not_change_the_game(self):
        """Every event at its frame, and the same memory and save as without them."""
        expected = {
            'hole-shot': [(754, 'PUTT_LAUNCH'), (803, 'ENEMY_HIT'), (840, 'BUMPER_BOUNCE')],
            'solo-finale': [(970, 'PUTT_LAUNCH'), (2495, 'PUTT_LAUNCH'), (2527, 'ENEMY_HIT'), (2590, 'WALL_BOUNCE'),
                            (3990, 'PUTT_LAUNCH'), (4169, 'ENEMY_HIT'), (5540, 'PUTT_LAUNCH'),
                            (6965, 'PUTT_LAUNCH'), (7056, 'CUP_SINK')],
        }
        log = {'haptics_log': True}
        for name, events in expected.items():
            with self.subTest(name):
                off, native, fallback = self.play((name, '', (), log), (name, self.FEEL, (), log),
                                                  (name, self.FEEL, ('--fallback',), log))
                self.passed(off, native, fallback)
                self.assertEqual(off.state, native.state)
                self.assertEqual(off.state, fallback.state)
                self.assertEqual(off.lines('haptics.jsonl'), [])
                lines = native.lines('haptics.jsonl')
                self.assertEqual([(e['frame'], e['event']) for e in lines if e['event'] != 'LANDING'], events)
                self.assertEqual({e['seat'] for e in lines}, {0})
                self.assertTrue(all(e['low'] and e['high'] and e['ms'] for e in lines))

    def test_shake_moves_the_picture_and_then_stops(self):
        """One frame after the bumper the course is elsewhere; a second later it is where it was."""
        flat = 'smooth_presentation = on\n'
        for at, moved in ((841, True), (899, False)):
            still, shaken = self.play(('hole-shot', flat, (), {'screenshot': at}),
                                      ('hole-shot', flat + 'screen_shake = standard\n', (), {'screenshot': at}))
            self.passed(still, shaken)
            self.assertEqual(still.pixels() != shaken.pixels(), moved, at)

    def test_shake_ends_with_the_shot_that_a_loaded_state_leaves(self):
        """The tee is still when a state is loaded right after the bumper; a quick retry goes the same way."""
        flat = 'smooth_presentation = on\n'
        at = {'screenshot': 847, 'capture_from': 0, 'capture_to': 0, 'checks': []}
        script = Path(self.temporary.name) / 'reload.script'
        script.write_text('wait 590\nsavestate 0\nwait 10\npress a 2\nwait 58\npress a 2\nwait 28\n'
                          'press a 2\nwait 61\npress a 2\nwait 86\nloadstate 0\nwait 40\n')
        at['host_script'] = str(script)
        still, shaken = self.play(('hole-shot', flat, (), at), ('hole-shot', flat + 'screen_shake = standard\n', (), at))
        self.passed(still, shaken)
        self.assertIn('savestate load', shaken.log)
        self.assertEqual(still.pixels(), shaken.pixels())

    def test_hole_in_one_and_the_simulated_shot(self):
        """The preview plays the whole shot off-screen before the launch, and nothing is felt."""
        run, = self.play(('trajectory-cup', self.FEEL + 'trajectory_ribbon = on\ntrue_physics_preview = on\n', (),
                          {'haptics_log': True}))
        self.passed(run)
        events = [e['event'] for e in run.lines('haptics.jsonl')]
        self.assertEqual((events[0], events[-1]), ('PUTT_LAUNCH', 'HOLE_IN_ONE'))

    def test_the_planning_of_the_computer_is_not_felt(self):
        run, = self.play(('cpu-match',))
        self.passed(run)
        self.assertIn('CPU match: EASY', run.log)
        turn = next(2300 + i for i, player in enumerate(run.words(TURN_PLAYER)) if player == 2)
        lines = run.lines('haptics.jsonl')
        self.assertEqual((lines[0]['event'], lines[0]['seat']), ('PUTT_LAUNCH', 1))
        self.assertGreater(lines[0]['frame'], turn + 300)

    # The players' colors and characters

    WHO = 'characters = on\nplayer1_character = '

    def test_colors_and_trail_only_change_the_picture(self):
        """Kirby turns from pink to navy with a trail behind; memory and save are the original ones."""
        flat = 'smooth_presentation = on\n'
        navy = flat + 'player_colors = on\nplayer1_color = navy\nball_trail = vibrant\n'
        for at in (640, 775):                       # at the tee, and on the way
            with self.subTest(at):
                stock, dressed = self.play(('hole-shot', flat, (), {'screenshot': at}),
                                           ('hole-shot', navy, (), {'screenshot': at}))
                self.passed(stock, dressed)
                self.assertEqual(stock.state, dressed.state)
                self.assertEqual(stock.save(), dressed.save())
                (size, before), (_, after) = stock.pixels(), dressed.pixels()
                changed = [i for i in range(0, len(before), 3) if before[i:i + 3] != after[i:i + 3]]
                self.assertGreater(len(changed), 100)
                pink = [i for i in changed if before[i] > 200 and before[i] > before[i + 1] + 60]
                self.assertGreater(len(pink), 50)
                blue = sum(after[i + 2] > after[i] for i in pink)
                self.assertGreater(blue, len(pink) * .9)

    def test_characters_play_their_own_way(self):
        """One shot by everyone: Kirby's is the original, the others end elsewhere, always the same,
        and the simulated shot knows it."""
        base = 'trajectory_ribbon = on\ntrue_physics_preview = on\nrumble = 100\n'
        log = {'haptics_log': True, 'checks': []}
        names = ('kirby', 'dedede', 'meta-knight', 'waddle-dee')
        stock, *runs = self.play(('trajectory-rest', base, (), log),
                                 *(('trajectory-rest', base + self.WHO + name + '\n', (), log) for name in names),
                                 *(('trajectory-rest', base + self.WHO + name + '\n', ('--fallback',), log)
                                   for name in names[1:]))
        self.passed(stock, *runs)
        self.assertEqual(runs[0].state[0], stock.state[0])
        ends, landings = {}, {}
        for name, run in zip(names + names[1:], runs):
            shots = {line['kind']: line for line in run.lines('trajectory.jsonl')}
            self.assertEqual(shots['hit']['at'], shots['played']['at'], name)
            end = tuple(shots['played']['at'])
            self.assertEqual(ends.setdefault(name, end), end)      # native and fallback agree
            if name not in landings:               # felt in recovered code only
                landings[name] = sum(e['event'] == 'LANDING' for e in run.lines('haptics.jsonl'))
            self.assertEqual(run.save(), (run.directory / 'initial.srm').read_bytes())
            self.assertTrue((run.directory / 'saves/characters/save.srm').is_file())
        self.assertEqual(len(set(ends.values())), len(names), ends)
        self.assertGreater(landings['waddle-dee'], landings['dedede'], landings)

    # Casual rules

    def test_no_game_over_and_an_untouched_save(self):
        original, casual, fallback = self.play(
            ('casual-last-life', 'casual_mode = off\n', (), {'checks': []}), ('casual-last-life',),
            ('casual-last-life', None, ('--fallback',)))
        self.passed(original, casual, fallback)
        self.assertTrue(any(original.words(GAME_OVER)))
        self.assertIn(0, original.words(ENERGY))
        self.assertEqual(casual.state, fallback.state)
        for run in (casual, fallback):
            self.assertFalse(any(run.words(GAME_OVER)))
            self.assertGreaterEqual(min(run.words(ENERGY)), 1)
            self.assertEqual(run.save(), (run.directory / 'initial.srm').read_bytes())

    def test_casual_hole_is_playable_through_the_cup(self):
        run, = self.play(('casual-cup',))
        self.passed(run)
        self.assertGreaterEqual(min(run.words(ENERGY)), 1)
        self.assertEqual(max(run.words(STROKES)), 1)
        self.assertEqual(run.save(), (run.directory / 'initial.srm').read_bytes())
        self.assertTrue((run.directory / 'saves/casual/save.srm').is_file())

    def test_ability_is_kept_only_while_holding(self):
        released = 'hold_to_keep_ability = on\n'
        script = Path(self.temporary.name) / 'released.script'
        script.write_text((ROOT / 'scenarios/hold-ability.script').read_text().replace('press l 400', 'wait 400'))
        kept, off, free = self.play(
            ('hold-ability',), ('hold-ability', '', (), {'checks': []}),
            ('hold-ability', released, (), {'checks': [], 'host_script': str(script)}))
        self.passed(kept, off, free)
        self.assertEqual(set(kept.words(PLAYER_ABILITY)), {2})
        for run in (off, free):
            self.assertEqual(word(run.wram(1199), PLAYER_ABILITY), 8)
        # The foe became a star all the same: the ball got it, which gives back the stroke's energy.
        for run in (kept, off, free):
            energy = list(run.words(ENERGY))
            self.assertEqual((energy[0], min(energy), energy[-1]), (4, 3, 4))

    def test_quick_retry_returns_to_the_tee(self):
        for run in self.play(('quick-retry',), ('quick-retry', None, ('--fallback',))):
            self.passed(run)
            tee, played, retried, won = map(run.wram, ('tee', 'played', 'retried', 'won'))
            self.assertEqual((word(played, STROKES), word(retried, STROKES)), (2, 0))
            for address in (ENERGY, LIVES, HOLE, BALL_U, BALL_V, PLAYER_ABILITY):
                self.assertEqual(word(retried, address), word(tee, address), hex(address))
            self.assertLess(self.foes(played), self.foes(tee))
            self.assertEqual(self.foes(retried), self.foes(tee))
            self.assertEqual((word(won, STROKES), word(won, PLAYER_ABILITY)), (1, FACE_HOLE_WON))

    @staticmethod
    def foes(image):
        """How many objects have the task of a foe, as in src/shot_preview.c."""
        object_kind, object_task, task_type = 0xb4b8, 0xb4f8, 0x4e1c
        count = 0
        for i in range(0, 64, 2):
            kind, slot = word(image, object_kind + i), word(image, object_task + i)
            if kind == 0xffff:
                break
            count += 0x40 <= kind < 0x58 and slot < 128 and word(image, task_type + slot) == 0x49
        return count

    # Presets

    def test_presets_only_change_the_presentation(self):
        plain, classic, modern = self.play(
            ('hole-shot',), ('hole-shot', None, ('--preset', 'classic')),
            ('hole-shot', None, ('--preset', 'modern')))
        self.passed(plain, classic, modern)
        self.assertEqual(plain.state, classic.state)
        self.assertEqual(plain.state, modern.state)
        self.assertEqual(plain.pixels(), classic.pixels())
        (width, height), _ = modern.pixels()
        self.assertGreater(width, 1024)
        self.assertEqual(height, 896)
        for line in modern.log.splitlines():
            self.assertNotRegex(line.lower(), r'\b(warning|error)\b')

    # The stick and the mouse

    def test_modern_aiming_is_recorded_as_buttons(self):
        """Stick and clicks in a turned view; another process without the option plays them back."""
        stick, mouse = self.play(('aim-stick',), ('aim-mouse',))
        self.passed(stick, mouse)
        self.assertEqual(mouse.pixels()[0], (342, 224))
        for run, native in ((stick, '1'), (stick, '0'), (mouse, '1'), (mouse, '0')):
            with self.subTest(native=native), tempfile.TemporaryDirectory() as fresh:
                shutil.copyfile(run.directory / 'config.initial.ini', Path(fresh) / 'config.ini')
                (Path(fresh) / 'kdc-settings.ini').write_text('version = 1\nmodern_aim = off\n')
                command = run.result['command']
                rom = command[command.index('--rom') + 1]
                program = Path(fresh) / Path(command[0]).name
                shutil.copy2(command[0], program)
                environment = {name: value for name, value in os.environ.items()
                               if not name.startswith(('KDC_', 'SNESRECOMP_'))}
                # A recording needs the sound timing that it was made with; not the scripts.
                environment |= {name: value for name, value in run.result['environment'].items()
                                if name.startswith('SNESRECOMP_APU_')}
                environment |= {'SDL_AUDIODRIVER': 'dummy', 'SDL_VIDEODRIVER': 'dummy',
                                'SNESRECOMP_RUN_FRAMES': '3000', 'SNESRECOMP_LLE_BOUNCE': native}
                done = subprocess.run([str(program), '--no-launcher', '--rom', rom, '--replay-play',
                                       str(run.directory / 'run.kdcreplay'), '--replay-exit-on-end'],
                                      cwd=fresh, env=environment, timeout=120, capture_output=True,
                                      text=True, errors='replace')
                self.assertEqual(done.returncode, 0, done.stderr[-2000:])
                self.assertIn('Replay: playing', done.stderr)
                self.assertNotIn('MISMATCH', done.stderr)

    def test_modern_aiming_without_its_input_changes_nothing(self):
        """Buttons play as ever: with the option off and the script there, and on with idle hands."""
        plain, off, on = self.play(
            ('aim-controls', ''),
            ('aim-controls', '', (), {'aim_script': str(ROOT / 'scenarios/aim-mouse.aim')}),
            ('aim-controls', 'modern_aim = on\n'))
        self.passed(plain, off, on)
        self.assertEqual(plain.state, off.state)
        self.assertEqual(plain.pixels(), off.pixels())
        self.assertEqual(plain.state, on.state)

    # Settings

    def test_settings_live_in_the_active_data_folder(self):
        """--data and --portable read and migrate their own folder, not the one beside the program."""
        rom = os.environ.get('KDC_USA_ROM', ROOT / "Kirby's Dream Course (USA).sfc")
        environment = {name: value for name, value in os.environ.items()
                       if not name.startswith(('KDC_', 'SNESRECOMP_'))}
        environment |= {'SDL_AUDIODRIVER': 'dummy', 'SDL_VIDEODRIVER': 'dummy', 'SNESRECOMP_RUN_FRAMES': '5'}
        beside = 'version = 1\nrumble = 25\n'
        for flags, folder in ((['--data', 'chosen'], 'chosen'), (['--portable'], 'program/recompdata')):
            with self.subTest(folder), tempfile.TemporaryDirectory() as root:
                root = Path(root)
                (root / 'program').mkdir()
                program = root / 'program' / self.executable.name
                shutil.copy2(self.executable, program)
                (root / 'program/kdc-settings.ini').write_text(beside)
                data = root / folder
                data.mkdir()
                (data / 'kdc-hd.cfg').write_text('1\n')        # of an older version
                flags = [str(root / flag) if flag == 'chosen' else flag for flag in flags]
                done = subprocess.run([str(program), '--no-launcher', '--rom', str(rom), *flags], cwd=root,
                                      env=environment, capture_output=True, text=True, errors='replace', timeout=60)
                self.assertEqual(done.returncode, 0, done.stderr[-2000:])
                self.assertEqual((root / 'program/kdc-settings.ini').read_text(), beside)
                settings = (data / 'kdc-settings.ini').read_text()
                self.assertIn('hd_textures = on\n', settings)
                self.assertNotIn('rumble = 25', settings)

    # Sound

    def test_soundtrack_follows_the_game_and_changes_nothing(self):
        rate, folder = 48000, Path(self.temporary.name) / 'pack'
        folder.mkdir()
        write_flac(folder / 'title.flac', tone(441, 3 * rate, rate), rate)
        write_wav(folder / 'menu.wav', tone(660, 3 * rate, rate), rate)
        write_wav(folder / 'silence.wav', [0] * (2 * rate), rate)
        write_pack(folder, {'title': 'title.flac', 'menu': 'menu.wav', 'course-map': 'silence.wav'})
        log = {'audio_log': True}
        plain, pack, quiet = self.play(
            ('menu-to-hole', None, (), log),
            ('menu-to-hole', None, (), {**log, 'soundtrack': str(folder)}),
            ('menu-to-hole', 'separate_volumes = on\nmusic_volume = 0\n', (), log))
        self.passed(plain, pack, quiet)
        self.assertEqual(plain.state, pack.state)
        self.assertEqual(plain.state, quiet.state)
        # Two songs are not in the pack, and one of them is that of the hole.
        lines = pack.lines('audio.jsonl')
        songs = [(line['name'], line['from']) for line in lines if line['event'] == 'song']
        self.assertEqual(songs, [('title', 'pack'), ('menu', 'pack'), ('course-map', 'pack'),
                                 ('course-intro', 'game'), ('course-89', 'game')])
        self.assertEqual([line['name'] for line in plain.lines('audio.jsonl') if line['event'] == 'song'],
                         [name for name, _ in songs])
        self.assertTrue(any(line['event'] == 'loop' and line['count'] == 2 for line in lines))
        self.assertEqual([line['level'] for line in lines if line['event'] == 'volume'][-2:], [0, 255])
        starts = [line['frame'] for line in lines if line['event'] == 'song'] + [3101]

        def sound(run, start, end):
            """The left side between two frames; the game makes 534 samples in one."""
            samples = array.array('h', (run.directory / 'audio.raw').read_bytes())
            return samples[start * 1068:end * 1068:2]

        def strength(samples, hertz):
            turn = 2 * math.pi * hertz / 32040
            return 2 * math.hypot(sum(s * math.cos(turn * i) for i, s in enumerate(samples)),
                                  sum(s * math.sin(turn * i) for i, s in enumerate(samples))) / len(samples)

        for start, hertz in ((starts[0], 441), (starts[1], 660)):
            self.assertGreater(strength(sound(pack, start + 60, start + 120), hertz), 9000)
        self.assertLess(strength(sound(plain, starts[0] + 60, starts[0] + 120), 441), 900)
        # Under a silent track stands exactly what the game gives without music: its effects.
        # The echo of the song before needs a moment to die away.
        start, end = starts[2] + 60, starts[3] - 10
        effects = sound(quiet, start, end)
        self.assertEqual(sound(pack, start, end), effects)
        self.assertGreater(max(map(abs, effects)), 2000)
        # And songs outside the pack are the original.
        self.assertEqual(sound(pack, starts[4] + 60, 3000), sound(plain, starts[4] + 60, 3000))

    def test_soundtrack_goes_on_after_a_loaded_state(self):
        folder = Path(self.temporary.name) / 'reload'
        folder.mkdir()
        write_wav(folder / 'a.wav', tone(441, 48000, 48000), 48000)
        write_pack(folder, {f'0x{song:02x}': 'a.wav' for song in range(0x84, 0x8d)})
        log = {'audio_log': True}
        plain, pack = self.play(('gordo-reload', None, (), log),
                                ('gordo-reload', None, (), {**log, 'soundtrack': str(folder)}))
        self.passed(plain, pack)
        self.assertEqual(plain.state, pack.state)
        songs = [line for line in pack.lines('audio.jsonl') if line['event'] in ('song', 'stop')]
        self.assertEqual([line.get('from') for line in songs], ['pack'], songs)

    def test_effects_come_from_the_side_of_the_ball(self):
        run, = self.play(('hole-shot', 'spatial_effects = on\n', (), {'audio_log': True}))
        self.passed(run)
        places = [line['x'] for line in run.lines('audio.jsonl') if line['event'] == 'place']
        self.assertTrue(places)
        self.assertGreater(max(map(abs, places)), 0.1)

    # The original game

    def test_original_play_is_the_same_with_the_interpreter(self):
        for name in ('hole-shot', 'menu-to-hole'):
            with self.subTest(name):
                native, fallback = self.play((name,), (name, None, ('--fallback',)))
                self.passed(native, fallback)
                self.assertEqual(native.state, fallback.state)
                self.assertEqual(hashlib.sha256(native.pixels()[1]).digest(),
                                 hashlib.sha256(fallback.pixels()[1]).digest())


if __name__ == '__main__':
    unittest.main()
