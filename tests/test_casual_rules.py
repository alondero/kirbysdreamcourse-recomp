import os
import tempfile

from tests.native import NativeTest


class CasualRulesTest(NativeTest):
    def test_rules_saves_and_sharing(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'casual_rules_test', 'src/casual_rules.c',
                                    'src/character_archetypes.c')
            self.execute(executable, cwd=directory)

    def test_a_restart_goes_on_in_the_save_it_left(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'casual_rules_test', 'src/casual_rules.c',
                                    'src/character_archetypes.c')
            for how, note in (('plain', ''), ('casual', '1'), ('replay', 'other')):
                with self.subTest(how):
                    self.execute(executable, how, cwd=directory,
                                 env=dict(os.environ, KDC_RESTART_RULES=note))


class ProgressSaveTest(NativeTest):
    def test_progress_is_written_once_it_rests(self):
        self.run_fixture('progress_save_test', 'src/progress_save.c')


class AudioTempoTest(NativeTest):
    def test_fast_sound_keeps_its_pitch_without_clicks(self):
        self.run_fixture('audio_tempo_test', 'src/audio_tempo.c')
