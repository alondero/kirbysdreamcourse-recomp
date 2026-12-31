# Display shader presets

Windows and Linux builds offer these GLSL presets in **Settings -> Display -> Shader**:

| Preset | What it does |
| --- | --- |
| **Diorama Crisp** | Clearer colours on a gentle film curve, and a small glow around highlights |
| **Toy Tilt Shift** | The course as a toy on a table: in focus around the ball, soft in front of it and behind it, with a glow and darker corners |
| **CRT Soft**, **LCD Grid**, **Sharp**, **Warm Composite** | The shared SNESRecomp catalog |

The first two are this game's own (`assets/shaders` in this repository). They leave the
interface exactly as it is: status bar, shot panel, menus and messages. The presets are staged beside the executable in
`assets/shaders`; their shared passes stay in `assets/shaders/_passes/`, whose
relative paths the `.glslp` preset files reference. Keep that directory beside
the executable when moving an install.

Choosing a preset writes its stable `assets/shaders/...` path to
`[Graphics] Shader` in `config.ini`, so it survives a restart. Choosing
**None** or **Clear** removes the setting. The effect is presentation-only:
it runs after the game's final composed widescreen, HD, orbit-camera,
practice, replay-overlay and editor image is uploaded to the OpenGL presenter,
not on one internal layer. It does not alter guest CPU, WRAM, SRAM or input.

## OpenGL requirement and unsupported hosts

The presets require the desktop OpenGL presenter. Selecting one in the
launcher selects OpenGL automatically. If `config.ini` is edited by hand to
combine a shader with the SDL or software renderer, the game prints a warning
and presents the unmodified frame instead of failing to a black image. A
missing or invalid custom `.glsl` / `.glslp` file also prints the loader or
compiler error and falls back to the unmodified frame.

Android does not qualify the GLES shader path, so Android hides the shader row
and its package does not include `assets/shaders`.

## Custom presets

Use **Browse** in the shader row to choose a local `.glsl` or `.glslp` file,
or copy one into `assets/shaders` and choose it from the combo. Files and
folders beginning with `_` or `.` are implementation details and are hidden
from the combo. Custom presets are local player files; they are not shipped
game content.

## The GPU picture and its depth

With HD textures the finished picture of the course or the PPU is a texture on the GPU,
and a preset reads that texture itself: nothing is copied back. Only a preset that keeps
earlier frames (`PrevTexture`) gets a copy, on the GPU as well. The CPU composes instead
when there is no OpenGL, or with `KDC_HD_GPU=0` / `KDC_ORBIT_GPU=0`.

Every pass may read the depth of the course, too. All of these uniforms are optional:

| Uniform | Meaning |
| --- | --- |
| `sampler2D DepthTexture` | One number per pixel, in the picture's rows. Larger is nearer. Below -1e30 is the sky; above 1e30 is the interface, which has no distance |
| `int HasDepth` | 0 when the picture has no depth, as in software HD. **Toy Tilt Shift** then keeps everything in focus, because it cannot tell the interface from the course |
| `float FocusDepth` | The depth of the player's ball |
| `float DepthScale` | Times a difference of depths: 1 is half a picture's height of level ground in the original view |

A menu is all interface. While a preset that reads the depth is chosen, the course is
always composed by the course renderer. Without a depth, Toy Tilt Shift keeps a
band across the middle sharp.

`SNESRECOMP_PRESENTED_DIR=folder` saves the window after the shader, for the simulated
frames `SNESRECOMP_SCREENSHOT_FROM` to `SNESRECOMP_SCREENSHOT_TO`. The other screenshot
options save the picture before it.

`tests/test_display_shaders.py` compiles every preset without a message and measures the
two new ones: the glow around a highlight, dark places unchanged, detail lost out of focus
and kept in focus and in the interface. It needs OpenGL, not a ROM.

The other bundled passes are the shared Mega Man X Recomp catalog and are public
domain / CC0-1.0. See `assets/shaders/README.md` and
`THIRD_PARTY_ATTRIBUTION.md`.
