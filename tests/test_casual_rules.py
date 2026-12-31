import tempfile

from tests.native import NativeTest


class CasualRulesTest(NativeTest):
    def test_rules_saves_and_sharing(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = self.build(directory, 'casual_rules_test', 'src/casual_rules.c',
                                    'src/character_archetypes.c')
            self.execute(executable, cwd=directory)


class AudioTempoTest(NativeTest):
    def test_fast_sound_keeps_its_pitch_without_clicks(self):
        self.run_fixture('audio_tempo_test', 'src/audio_tempo.c')
