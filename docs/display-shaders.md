# Display shader presets

Windows and Linux builds expose the shared SNESRecomp GLSL preset catalog in
**Settings -> Display -> Shader**: **CRT Soft**, **LCD Grid**, **Sharp** and
**Warm Composite**. The presets are staged beside the executable in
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

## Performance caveat

A shader currently opts out of Kirby's GPU-composed HD presentation path. HD
textures and the orbit camera then use the already validated software HD /
CPU-depth composition path, and the shader receives that composed image. This
is intentional until a shader-over-GPU-composition path is designed and
qualified. The extra cost depends on the scene, selected HD scale, orbit view
and host GPU/CPU; treat shaders as a visual enhancement with a possible
performance cost, especially in HD or high-refresh modes.

The bundled passes are the shared Mega Man X Recomp catalog and are public
domain / CC0-1.0. See `assets/shaders/README.md` and
`THIRD_PARTY_ATTRIBUTION.md`.
