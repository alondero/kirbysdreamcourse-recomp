"""Share codes: every hole comes back byte for byte, from the program's command line and in the game."""
import subprocess
import tempfile
from pathlib import Path

from tests.native import NativeTest, ROOT
from tests.real_game import RealGame

HOLE = ROOT / 'examples/two-enemies/hole-01.kdchole'


class CourseShareCodeTest(NativeTest):
    def test_round_trip_and_damage(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'course_share_code_test', 'src/course_share_code.c',
                                    'src/hole_editor.c', 'src/editor_map.c')
            self.execute(executable, str(HOLE), cwd=directory)

    def command(self, *arguments):
        program = next(self.host_build().glob('KirbyDreamCourseRecomp*'), None)
        if program is None:
            self.skipTest('Requires the built game')
        return subprocess.run([str(program), *map(str, arguments)], capture_output=True, text=True, timeout=60)

    def test_command_line(self):
        with tempfile.TemporaryDirectory() as directory:
            back = Path(directory) / 'back.kdchole'
            code = self.command('--share-encode', HOLE)
            self.assertEqual(code.returncode, 0, code.stderr)
            self.assertRegex(code.stdout, r'^KDC1-[0-9A-Z]+-[0-9A-F]{8}\n$')
            message = f'try this one: {code.stdout.strip().lower()} :)'
            self.assertEqual(self.command('--share-decode', message, back).returncode, 0)
            self.assertEqual(back.read_bytes(), HOLE.read_bytes())
            again = self.command('--share-decode', code.stdout, back)
            self.assertEqual(again.returncode, 2)
            self.assertIn('exists', again.stderr)
            for wrong in ('', 'KDC1-', code.stdout[:30], code.stdout.replace('KDC1', 'KDC9')):
                self.assertEqual(self.command('--share-decode', wrong, Path(directory) / 'no').returncode, 2, wrong)
            self.assertFalse((Path(directory) / 'no').exists())
            self.assertEqual(self.command('--share-encode', __file__).returncode, 2)


class CourseShareGameTest(RealGame):
    def test_a_shared_hole_plays_the_same(self):
        """As a file of the first player, then as a code dropped into a folder without any course."""
        tap = 'press {} 2\nwait 12\n'.format
        play = ('wait 500\n' + tap('start') + 'wait 120\n' + tap('down') * 4 + tap('a') + 'wait 30\n' + tap('start') +
                'wait 600\npress a 1\nwait 94\npress a 1\nwait 23\npress a 1\nwait 400\n').encode()
        # Starting the hole resets the console, and its frames count from there.
        decoded = self.home / 'decoded.kdchole'
        program = next(self.build_dir.glob('KirbyDreamCourseRecomp*'))
        code = subprocess.run([str(program), '--share-encode', str(HOLE)], capture_output=True, text=True, check=True)
        subprocess.run([str(program), '--share-decode', code.stdout, str(decoded)], check=True)
        common = dict(frames=1720, memory=(600, 1720), arguments=['--script', 'script.txt'])
        first, second = self.play_all([
            dict(common, files={'script.txt': play, 'hole-01.kdchole': HOLE.read_bytes()}),
            dict(common, files={'script.txt': play}, screen=[f'450 drop {decoded}'])])
        self.assertIn('Dropped file: It is hole 1 of', second.log)
        frames = [[p.read_bytes() for p in sorted((run.folder / 'frames').glob('*wram.bin'))] for run in (first, second)]
        self.assertGreater(len(frames[0]), 300)
        self.assertTrue(any(ram[0xda4a] for ram in frames[0]), 'Kirby reached the cup')
        self.assertEqual([a == b for a, b in zip(*frames, strict=True)], [True] * len(frames[0]))
        self.assertEqual(first.save, second.save)

    def test_what_a_drop_accepts(self):
        junk = {'a.kdchole': b'KDCH' + bytes(40), 'b.kdccourse': b'KDCC' + bytes(10), 'c.ips': b'PATCHxx',
                'd.kdcreplay': b'KDCR' + bytes(60), 'e.txt': b'hello', 'f.ips': b''}
        run = self.play(560, files=junk, screen=[f'{450 + 10 * i} drop {name}' for i, name in enumerate(junk)])
        self.assertEqual(run.log.count('Dropped file: '), 6, run.log)
        self.assertNotIn('Added', run.log)
        self.assertFalse(list(run.folder.glob('courses/*')) + list(run.folder.glob('replays/*')))
        for course in run.folder.glob('course-*'):
            self.assertEqual(len(course.read_bytes()), 32 + 8 * 4, 'no hole came in')


if __name__ == '__main__':
    import unittest
    unittest.main()
