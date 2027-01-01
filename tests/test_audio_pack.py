import array
import json
import math
from pathlib import Path
import tempfile
import unittest

from tests.native import NativeTest, ROOT
from tests.soundtrack import tone, write_flac, write_ogg, write_pack, write_wav

SOURCES = ['src/audio_pack.c', 'src/pack_reader.c', 'src/audio_music.c', 'src/audio_decoder.c']
BLOCK = 256


def level(samples, frequency, rate):
    """The amplitude of one frequency."""
    turn = 2 * math.pi * frequency / rate
    real = sum(s * math.cos(turn * i) for i, s in enumerate(samples))
    imaginary = sum(s * math.sin(turn * i) for i, s in enumerate(samples))
    return 2 * math.hypot(real, imaginary) / len(samples)


class AudioPackTest(NativeTest):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.directory.cleanup)
        cls.folder = Path(cls.directory.name)
        cls.player = None

    def setUp(self):
        if not AudioPackTest.player:
            AudioPackTest.player = self.build(self.folder, 'audio_pack_test', *SOURCES, framework=False)

    def run_player(self, *arguments):
        return self.execute(self.player, *map(str, arguments)).stdout

    def show(self, pack):
        lines = self.run_player('show', pack).splitlines()
        return lines[0].split('|'), [line.split('|') for line in lines[1:]]

    def render(self, pack, rate, blocks, orders):
        """Orders are (block, song, level, paused). Returns the two sides and what was said."""
        out = self.folder / 'out.raw'
        said = self.run_player('render', pack, rate, blocks, ''.join('%d %x %f %d;' % o for o in orders), out)
        samples = array.array('h', out.read_bytes())
        return samples[0::2], samples[1::2], said

    def make(self, name, songs, **files):
        folder = self.folder / name
        folder.mkdir()
        for file, (samples, rate) in files.items():
            write_wav(folder / f'{file}.wav', samples, rate)
        return write_pack(folder, songs)

    def test_manifest_is_read_with_loops_and_gain(self):
        pack = self.make('manifest', {
            'title': 'a.wav',
            'ball-in-cup': 'a.wav',
            '0x89': {'file': 'a.wav', 'loop_start_sample': 100, 'loop_end_sample': 900, 'gain_db': -6, 'comment': '\u00fc'},
            'menu': {'file': 'a.wav', 'loop': False},
        }, a=(tone(440, 1000, 48000), 48000))
        head, tracks = self.show(pack / 'pack.json')
        self.assertEqual(head[:4], ['ok', 'Test tones', '4', '0'])
        self.assertEqual(tracks, [
            ['0x82', 'a.wav', '1', '0', '1000', '1.0000'],
            ['0x89', 'a.wav', '1', '100', '900', '0.5012'],
            ['0x94', 'a.wav', '0', '0', '1000', '1.0000'],
            ['0x97', 'a.wav', '0', '0', '1000', '1.0000'],     # a fanfare plays once
        ])

    def test_paths_outside_the_pack_are_refused(self):
        pack = self.folder / 'paths'
        write_wav(self.folder / 'outside.wav', tone(440, 1000, 48000), 48000)
        for file in ('../outside.wav', 'music/../../outside.wav', str(self.folder / 'outside.wav'), 'C:/outside.wav',
                     '..\\outside.wav', './a.wav', 'music//a.wav', '', 'a\n.wav', 'x' * 300 + '.wav'):
            write_pack(pack, {'title': file})
            head, _ = self.show(pack)
            self.assertEqual(head[0], 'no', file)
            self.assertIn('inside the pack', head[4], file)

    def test_links_out_of_the_pack_are_refused(self):
        outside = self.folder / 'elsewhere'
        outside.mkdir()
        write_wav(outside / 'a.wav', tone(440, 1000, 48000), 48000)
        pack = self.make('links', {'title': 'link.wav', 'menu': 'music/a.wav', 'records': 'also.wav'},
                         a=(tone(440, 1000, 48000), 48000))
        try:
            (pack / 'link.wav').symlink_to(outside / 'a.wav')
            (pack / 'music').symlink_to(outside, target_is_directory=True)
            (pack / 'also.wav').symlink_to(pack / 'a.wav')
        except OSError as error:
            self.skipTest(f'links need a right on this system: {error}')
        head, tracks = self.show(pack)
        self.assertEqual(head[0], 'ok')
        self.assertIn("inside the pack's folder", head[4])
        self.assertEqual([t[1] for t in tracks], ['also.wav'])      # a link within the pack is fine

    def test_folders_of_any_name(self):
        for name in ('my_pack.json', 'T\u00f6ne \u97f3\u697d', 'long-' + '\u97f3' * 60):
            pack = self.make(name, {'title': 'a.wav'}, a=(tone(440, 1000, 48000), 48000))
            for path in (pack, pack / 'pack.json'):
                self.assertEqual(self.show(path)[0][0], 'ok', path)

    def test_a_broken_manifest_is_refused(self):
        pack = self.folder / 'broken'
        pack.mkdir()
        good = {'format': 1, 'songs': {'title': 'a.wav'}}
        for text, reason in (
                ('', 'not valid JSON'), ('{', 'not valid JSON'), ('[1]', 'not valid JSON'),
                (json.dumps(good) + 'x', 'not valid JSON'), ('[' * 5000, 'not valid JSON'),
                ('{"format": 1, "songs": {"title": "\\ud800"}}', 'not valid JSON'),
                (json.dumps({**good, 'format': 2}), 'format'),
                (json.dumps({**good, 'songs': {}}), 'names no songs'),
                (json.dumps({**good, 'songs': {'tittle': 'a.wav'}}), 'no song "tittle"'),
                (json.dumps({**good, 'songs': {'title': 'a.wav', '0x82': 'a.wav'}}), 'named twice'),
                (json.dumps({**good, 'songs': {'title': {'loop': True}}}), '"file" is missing'),
                (json.dumps({**good, 'songs': {'title': {'file': 'a.wav', 'gain': 1}}}), 'not known'),
                (json.dumps({**good, 'songs': {'title': {'file': 'a.wav', 'gain_db': 40}}}), 'gain_db'),
                (json.dumps({**good, 'songs': {'title': {'file': 'a.wav', 'loop_start_sample': -1}}}), 'loop_start'),
                (json.dumps({**good, 'songs': {'title': {'file': 'a.wav', 'loop_start_sample': 9, 'loop_end_sample': 9}}}),
                 'ends before it starts')):
            (pack / 'pack.json').write_text(text)
            head, _ = self.show(pack)
            self.assertEqual(head[0], 'no', text[:80])
            self.assertIn(reason, head[4], text[:80])
        head, _ = self.show(self.folder / 'nowhere')
        self.assertIn('no pack.json', head[4])

    def test_files_that_cannot_play_fall_back_to_the_original(self):
        pack = self.make('partial', {'title': 'a.wav', 'menu': 'missing.ogg', 'records': 'noise.flac',
                                     'lesson': {'file': 'a.wav', 'loop_end_sample': 5000}},
                         a=(tone(440, 4800, 48000), 48000))
        (pack / 'noise.flac').write_bytes(bytes(range(256)) * 40)
        head, tracks = self.show(pack)
        self.assertEqual((head[0], head[2], head[3]), ('ok', '1', '3'))
        self.assertIn('cannot be played', head[4])
        self.assertEqual([t[0] for t in tracks], ['0x82'])
        # Not covered: the caller keeps the original music, and nothing is mixed.
        left, _, said = self.render(pack, 48000, 8, [(0, 0x94, 1, 0)])
        self.assertIn('covered 0', said)
        self.assertFalse(any(left))

    def test_the_loop_is_exact_to_the_sample(self):
        rate, start, end, frames = 48000, 1234, 21234, 24000      # 480 Hz: 100 samples a turn
        samples = tone(480, frames, rate)
        for kind in ('wav', 'flac'):
            pack = self.folder / f'loop-{kind}'
            pack.mkdir()
            write_wav(pack / 'a.wav', samples, rate)
            write_flac(pack / 'a.flac', samples, rate)
            write_pack(pack, {'title': {'file': f'a.{kind}', 'loop_start_sample': start, 'loop_end_sample': end}})
            left, right, said = self.render(pack, rate, 250, [(0, 0x82, 1, 0)])
            where = [i if i < end else start + (i - start) % (end - start) for i in range(len(left))]
            self.assertEqual(list(left), [samples[i * 2] for i in where], kind)
            self.assertEqual(list(right), [samples[i * 2 + 1] for i in where], kind)
            steepest = max(abs(a - b) for a, b in zip(samples[0::2], samples[2::2]))
            self.assertLessEqual(max(abs(a - b) for a, b in zip(left, left[1:])), steepest)
            self.assertIn('starved 0', said)

    def test_vorbis_loops_without_a_click(self):
        rate = 48000
        pack = self.folder / 'loop-ogg'
        pack.mkdir()
        samples = tone(480, 24000, rate)
        if not write_ogg(pack / 'a.ogg', samples, rate):
            self.skipTest('Requires oggenc or ffmpeg to make the test file')
        self.run_player('seek', pack / 'a.ogg')
        write_pack(pack, {'title': {'file': 'a.ogg', 'loop_start_sample': 5000, 'loop_end_sample': 21000}})
        left, _, said = self.render(pack, rate, 250, [(0, 0x82, 1, 0)])
        steepest = max(abs(a - b) for a, b in zip(samples[0::2], samples[2::2]))
        self.assertLess(max(abs(a - b) for a, b in zip(left, left[1:])), steepest * 1.1)
        self.assertAlmostEqual(level(left[48000:52800], 480, rate) / (0.3 * 32767), 1, delta=0.02)
        self.assertIn('loops 5', said)              # two of them are decoded but not played yet

    def test_seeking_is_exact(self):
        folder = self.folder / 'seek'
        folder.mkdir()
        samples = tone(333, 30000, 44100)
        write_wav(folder / 'a.wav', samples, 44100)
        write_flac(folder / 'a.flac', samples, 44100)
        self.run_player('seek', folder / 'a.wav')
        self.run_player('seek', folder / 'a.flac')

    def test_loop_points_come_from_the_comments_of_a_file(self):
        folder = self.folder / 'comments'
        folder.mkdir()
        write_flac(folder / 'a.flac', tone(440, 9000, 48000), 48000, ['TITLE=x', 'LoopStart=1000', 'LOOPLENGTH=5000'])
        write_pack(folder, {'title': 'a.flac'})
        self.assertEqual(self.show(folder)[1], [['0x82', 'a.flac', '1', '1000', '6000', '1.0000']])

    def test_comments_that_cannot_be_right_and_fanfares(self):
        folder = self.folder / 'odd-comments'
        folder.mkdir()
        for name, comments in (('late', ['LOOPSTART=1000', 'LOOPEND=99999']), ('early', ['LOOPSTART=1000', 'LOOPEND=900']),
                               ('beyond', ['LOOPSTART=99999']), ('good', ['LOOPSTART=1000', 'LOOPEND=6000'])):
            write_flac(folder / f'{name}.flac', tone(440, 9000, 48000), 48000, comments)
        write_pack(folder, {'title': 'late.flac', 'menu': 'early.flac', 'records': 'beyond.flac', 'ball-in-cup': 'good.flac',
                            'ending': {'file': 'good.flac', 'loop': False}, 'new-medal': 'beyond.flac'})
        head, tracks = self.show(folder)
        self.assertEqual((head[2], head[3]), ('6', '0'))
        loops = {t[0]: t[2:5] for t in tracks}
        self.assertEqual(loops['0x82'], ['1', '1000', '9000'])
        self.assertEqual(loops['0x94'], ['1', '1000', '9000'])
        self.assertEqual(loops['0x97'], ['1', '1000', '6000'])      # loop points make a fanfare loop
        self.assertEqual(loops['0x80'], ['0', '0', '9000'])         # but not against pack.json
        self.assertEqual(loops['0x7f'], ['0', '0', '9000'])

    def test_another_rate_keeps_the_pitch_and_adds_nothing(self):
        for source, output in ((44100, 48000), (48000, 32000), (22050, 48000)):
            pack = self.make(f'rate-{source}', {'title': 'a.wav'}, a=(tone(1000, source, source), source))
            left, _, _ = self.render(pack, output, output // BLOCK, [(0, 0x82, 1, 0)])
            middle = left[4800:4800 + output // 4]
            loud = level(middle, 1000, output)
            self.assertAlmostEqual(loud / (0.3 * 32767), 1, delta=0.01)
            total = math.sqrt(sum(s * s for s in middle) / len(middle))
            noise = math.sqrt(max(0, total ** 2 - loud ** 2 / 2))
            self.assertLess(noise, loud / 400, (source, output))
        # What the output cannot carry is taken out, not folded back.
        pack = self.make('fold', {'title': 'a.wav'}, a=(tone(18000, 48000, 48000), 48000))
        left, _, _ = self.render(pack, 32000, 60, [(0, 0x82, 1, 0)])
        self.assertLess(max(map(abs, left[2000:12000])), 30)

    def test_gain_and_the_volume_of_the_game_are_followed(self):
        rate = 48000
        pack = self.make('gain', {'title': {'file': 'a.wav', 'gain_db': -6}}, a=(tone(480, rate, rate), rate))
        fade = [(100 + i, 0x82, 1 - i / 50, 0) for i in range(51)]
        left, _, _ = self.render(pack, rate, 200, [(0, 0x82, 1, 0), *fade])
        full = 0.3 * 32767 * 10 ** (-6 / 20)
        peak = [max(map(abs, left[b * BLOCK:(b + 1) * BLOCK])) for b in range(200)]
        self.assertAlmostEqual(peak[0] / full, 1, delta=0.01)       # the first note is not faded in
        for i in range(0, 50, 5):
            self.assertAlmostEqual(peak[100 + i] / full, 1 - i / 50, delta=0.05)
        self.assertEqual(max(peak[155:]), 0)
        largest = max(abs(a - b) for a, b in zip(left, left[1:]))
        self.assertLess(largest, full * 2 * math.pi * 480 / rate * 1.05)

    def test_songs_cross_over_and_pauses_wait(self):
        rate = 48000
        pack = self.make('songs', {'title': 'a.wav', 'menu': 'b.wav'},
                         a=(tone(480, rate, rate), rate), b=(tone(1200, rate, rate), rate))
        left, _, said = self.render(pack, rate, 400, [(0, 0x82, 1, 0), (100, 0x94, 1, 0), (250, 0x94, 1, 1),
                                                      (300, 0x94, 1, 0), (350, 0, 1, 0)])
        at = lambda block, hertz: level(left[block * BLOCK:(block + 15) * BLOCK], hertz, rate) / (0.3 * 32767)
        self.assertGreater(at(80, 480), 0.98)
        self.assertGreater(at(100, 480), 0.7)       # the old song is still leaving
        self.assertGreater(at(100, 1200), 0.98)     # as the new one starts
        self.assertLess(at(200, 480), 0.01)
        self.assertFalse(any(left[253 * BLOCK:300 * BLOCK]))
        self.assertGreater(at(310, 1200), 0.98)
        self.assertGreater(at(350, 1200), 0.7)
        self.assertFalse(any(left[440 * BLOCK:]))
        self.assertIn('starved 0', said)

    def test_many_changes_never_run_out_of_players(self):
        pack = self.make('many', {'title': 'a.wav', 'menu': 'a.wav'}, a=(tone(480, 48000, 48000), 48000))
        orders = [(i, 0x82 if i % 2 else 0x94, 1, 0) for i in range(60)]
        left, _, said = self.render(pack, 48000, 300, orders)
        self.assertIn('song 0x82', said)
        self.assertGreater(level(left[280 * BLOCK:], 480, 48000), 9000)

    def test_the_first_pack_of_the_folder_is_found(self):
        folder = self.folder / 'soundtracks'
        for name in ('b', 'a', '.hidden'):
            write_pack(folder / name, {'title': 'a.wav'})
        (folder / '0-empty').mkdir()
        self.assertEqual(Path(self.run_player('find', folder).strip()).name, 'a')
        self.assertEqual(self.run_player('find', self.folder / 'none').strip(), 'none')


class VoiceMixTest(NativeTest):
    def test_levels_and_placement_at_the_sound_processor(self):
        # Framework C is not warning-clean everywhere.
        self.run_fixture('voice_mix_test', *SOURCES, 'runner/snes/dsp.c', 'runner/snes/dsp_shadow.c',
                         'runner/snes/audio_shadow.c', 'runner/audio_trace.c', strict=False,
                         flags=('-O2', '-ffunction-sections', '-Wl,--gc-sections'))


class SoundDriverTest(NativeTest):
    def test_the_driver_is_the_one_that_was_read(self):
        """game_audio.c listens only to a driver with these routines; the ROM must hold them."""
        rom = self.usa_rom().read_bytes()
        for code in ('eb08e400c408', '2de4222447d003e402'):
            self.assertEqual(rom.count(bytes.fromhex(code)), 1, code)
        source = (ROOT / 'src/game_audio.c').read_text()
        self.assertIn('{0xeb, 0x08, 0xe4, 0x00, 0xc4, 0x08}', source)
        self.assertIn('{0x2d, 0xe4, 0x22, 0x24, 0x47, 0xd0, 0x03, 0xe4, 0x02}', source)


if __name__ == '__main__':
    unittest.main()
