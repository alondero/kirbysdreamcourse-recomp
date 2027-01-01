"""Progress survives practice, a restart to apply a setting, and the view goes to the far cup.

Uses saves made up here, with the checksum the game wants (docs/save-files.md).
"""
import struct
import unittest

from tests.real_game import RealGame, read_ppm

FILES, COURSES = 5, 16
COURSE_REACHED, FLAGS, CHECKSUM, MEDALS, RECORDS = 0x10, 0x1a, 0x20e, 0x218, 0x358
RECORD_SIZE, RECORD_COUNT = 14, 400
CASUAL = {'casual_mode': 'on'}
FAR_CUP = 941                  # the middle of the 265 frames that the game looks there
TO_THE_MENU = 'wait 320\npress start 2\nwait 180\npress start 2\nwait 200\n'


def tap(button):
    return f'press {button} 2\nwait 18\n'


def word(data, at):
    return data[at] | data[at + 1] << 8


def reached(save):
    return word(save, COURSE_REACHED)


def progress(formatted, course):
    """A save whose first file has reached `course`, counted from 0."""
    save = bytearray(formatted)
    struct.pack_into('<H', save, COURSE_REACHED, course)
    struct.pack_into('<H', save, FLAGS, int(course > 0))
    for done in range(course):
        struct.pack_into('<H', save, MEDALS + 2 * done, 1 << 2 | 1)
    total = 0x1357 + word(save, FLAGS) + course
    total += sum(word(save, MEDALS + 2 * i) for i in range(32))
    for record in range(RECORD_COUNT):
        at = RECORDS + RECORD_SIZE * record
        if save[at] == 0:
            total += sum(word(save, at + i) for i in range(0, RECORD_SIZE, 2))
    struct.pack_into('<H', save, CHECKSUM, total & 0xffff)
    return bytes(save)


class ProgressSafetyTest(RealGame):
    def saves(self):
        formatted = self.play(400).save
        return [progress(formatted, course) for course in (0, 2, 5)]

    def casual(self, played):
        return (played.folder / 'saves/casual/save.srm').read_bytes()

    def test_practice_and_back(self):
        first, _, sixth = self.saves()
        # The career's map, back to the title, practice, back again, and the career once more.
        career = TO_THE_MENU + 'press start 2\nwait 200\npress a 2\nwait 200\npress a 2\nwait 400\n'
        practice = ('wait 500\n' + tap('start') + 'wait 120\n' + tap('down') * 3 + tap('a') + 'wait 30\n' +
                    tap('down') * 4 + tap('a') + 'wait 600\n' +
                    tap('start') + 'wait 30\n' + tap('down') * 3 + tap('a'))
        script = career + 'reset\n' + practice + career
        plain, casual = self.play_all([
            dict(frames=4600, script=script, files={'saves/save.srm': sixth}),
            dict(frames=4600, script=script, settings=CASUAL,
                 files={'saves/save.srm': first, 'saves/casual/save.srm': sixth})])
        for played in (plain, casual):
            self.assertIn('Practice: normal:1:1', played.log)
            self.assertIn('Practice: returned to ordinary title', played.log)
        self.assertEqual(reached(plain.save), 5)
        self.assertEqual((reached(casual.save), reached(self.casual(casual))), (0, 5))

    def test_a_restart_keeps_the_casual_save(self):
        first, third, sixth = self.saves()
        files = {'saves/save.srm': first, 'saves/casual/save.srm': sixth}
        left = self.play(1000, script=TO_THE_MENU + 'savestate 0\n', settings=CASUAL, files=files)
        state = (left.folder / 'saves/casual/save0.sav').read_bytes()
        # An older casual save on disk tells the two apart.
        files = {'saves/save.srm': first, 'saves/casual/save.srm': third, 'left.sav': state}
        resume = dict(settings=CASUAL, files=files, arguments=['--resume-state', 'left.sav'])
        own = {'KDC_RESTART_RULES': '1'}
        quits, resets, replay = self.play_all([
            dict(resume, frames=90, env=own),
            dict(resume, frames=900, env=own, script='wait 100\nreset\n'),
            dict(resume, frames=900, env={'KDC_RESTART_RULES': 'other'})])
        for played, casual in ((quits, 5), (resets, 5), (replay, 2)):
            self.assertEqual((reached(played.save), reached(self.casual(played))), (0, casual))


class FarCupTest(RealGame):
    def test_a_turned_view_goes_to_the_cup(self):
        """Course 8, hole 2: with three of the far foes gone, the shot takes the first one. The
        last, a screen and more away, becomes the cup. Its star is yellow."""
        script = ('wait 600\npoke 539e 0000\npoke 53a0 0000\npoke 53a2 0000\nwait 10\n'
                  'press a 2\nwait 40\npress a 2\nwait 30\npress a 2\nwait 60\npress a 2\n')
        hole = dict(frames=1000, hole='normal:8:2', script=script, wide=True, shots=(FAR_CUP, FAR_CUP))
        turned = dict(hole, settings={'smooth_presentation': 'on'}, env={'KDC_CAMERA_SCRIPT': 'turn'},
                      files={'turn': b'600 32767 0 0\n690 0 0 0\n'})
        for name, played in zip(('native', 'turned'), self.play_all([hole, turned])):
            with self.subTest(name):
                width, height, pixels = read_ppm(played.folder / f'shots/presented_{FAR_CUP:06d}.ppm')
                yellow = 0
                for y in range(height // 2 - 60, height // 2 + 60):
                    for x in range(width // 2 - 60, width // 2 + 60):
                        red, green, blue = pixels[3 * (y * width + x):][:3]
                        yellow += red > 220 and green > 190 and blue < 90
                self.assertGreater(yellow, 300)


if __name__ == '__main__':
    unittest.main()
