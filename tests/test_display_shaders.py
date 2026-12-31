import unittest

from tests.native import FRAMEWORK, ROOT, NativeTest

OWN = ('diorama-crisp', 'toy-tilt-shift')
SHARED = ('crt-soft', 'lcd-grid', 'sharp', 'warm-composite')


class DisplayShaderTest(NativeTest):
    """Every preset compiles without a message and does what docs/display-shaders.md says."""

    def test_own_presets(self):
        output = self.run_gl_fixture('kdc_shader_gpu_fixture', ROOT / 'assets/shaders', *OWN)
        for name in OWN:
            self.assertIn(f'{name} ok', output)

    def test_shared_presets(self):
        self.framework()
        output = self.run_gl_fixture('kdc_shader_gpu_fixture', FRAMEWORK / 'runner/assets/shaders', *SHARED)
        for name in SHARED:
            self.assertIn(f'{name} ok', output)

    def test_every_pass_states_its_licence(self):
        passes = sorted((ROOT / 'assets/shaders/_passes').glob('*.glsl'))
        self.assertTrue(passes)
        for path in passes:
            self.assertIn('CC0-1.0', path.read_text().splitlines()[0], path.name)


if __name__ == '__main__':
    unittest.main()
