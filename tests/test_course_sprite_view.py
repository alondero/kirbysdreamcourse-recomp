import unittest

from tests.native import NativeTest


class SpriteViewTest(NativeTest):
    def test_direction_animation_phase_and_attachment_layout(self):
        self.run_fixture('course_sprite_view_test', 'src/course_sprite_view.c', framework=False)


if __name__ == '__main__':
    unittest.main()
