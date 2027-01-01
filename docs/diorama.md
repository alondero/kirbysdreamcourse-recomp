# The course as a lit miniature

The options of the launcher's **Course look** group add light, a sky, particles and ball
trails to the course view. They need HD textures, the orbit camera and OpenGL: the
work is done by the GPU course renderer ([hd-performance.md](hd-performance.md)). With
all of them off, its pictures are byte for byte what they were.

The renderer **Auto**, the default, takes OpenGL when one of them is on and a graphics card offers
OpenGL 3.3; otherwise it stays with SDL, which cannot draw them. A renderer chosen by hand is kept,
so with Direct3D or Software they do not show. Turned on during play, in the launcher or in
the game's menu, they restart the game where it was; the menu says so before it closes. Where that cannot
help, a message says what is missing. The log names the presenter: `renderer initialized: opengl`.

Nothing here writes the game's memory. The course is read from the same copies as the
view itself, and every movement follows the simulated frame, so the same frame always
looks the same. While one of them is on, the course is always composed by the course
renderer, also when the camera has not been moved.

| File | What it holds |
| --- | --- |
| `src/course_effects.h` | The interface of the four modules below |
| `src/course_lighting.c` | Materials, the height grid and the sun |
| `src/course_skybox.c` | The sky's palette |
| `src/course_particles.c` | Particles in course space |
| `src/course_trails.c` | Where each ball has been |
| `src/game_effects.c` | Which event makes which particles |
| `src/course_orbit_fx_shader.h` | The shaders |

## Light

Lighting works on the finished picture of the ground, with three facts for each pixel:
its depth, the direction its surface faces and its material. A pixel's place in the
course follows from the depth, so shadows are found in the course's height grid and do
not depend on what the camera sees.

- **Sun.** It stands where the original artwork is lit from. Flat ground in the sun has
  light 1, so it keeps the artists' colours. Slopes get lighter or darker by about half
  of what a plain surface would, because the artwork already shades them.
- **Shadows.** A march of 32 steps through the height grid, and up to 32 upright capsules
  for the ball, foes and scenery. Actors in the shade are tinted, too, less than the
  ground so that they stay easy to see.
- **Contact shadows.** Eight looks at the ground close by darken inner corners.
- **Materials** come from the cell's [floor kind](special-floors.md): grass, sand (flatter
  light), ice (a wide sheen), water (moving glints), bumpers (a glossy rail), spikes and
  boosters (a slow glow), the cup and the walls.

Light above 1 is squeezed towards white and does not clip. The colour of the shade comes
from the course's scenery, so it is violet in a pink world and blue in a blue one.

`lighting = subtle` is half of `rich`.

## Sky

The original picture behind a course is a flat wallpaper. `sky_360` draws clouds or stars
by direction instead, so they stay in place as the camera turns and there is no seam. The
colours are those of the course's own scenery. A dark scenery makes stars.

## Particles

The events are those of the [haptics](haptics.md), which only live play reports. Shots
that the preview, the computer player or a rollback plays off-screen make none.

| Event | Particles |
| --- | --- |
| The ball leaves after a stroke | Dust, and a ring for a strong one |
| Wall, bumper, landing, ball against ball | Sparks, a ring or dust |
| Foe defeated, star collected | Stars and sparks |
| Spark, Fireball, Stone, Tornado | Sparks, smoke, a dust ring, wind |
| Water | Drops and rings |
| Cup, and more for a hole in one | A golden ring, stars and confetti |
| Rolling through sand or water | Small puffs or drops |

At most 1024 live at a time; new ones replace the oldest. They bounce on the course, the
course hides them, and smooth motion draws them between two frames. `KDC_PARTICLE_LOG=file`
appends a JSON line for each event.

## Trails

The last 24 frames of a moving ball, thinner and fainter towards the end. `ability` takes
the colour from the ability in use. The course hides it as it hides the ball.

## Edges

`smooth_edges` draws the course, its shadows and trails with 2 or 4 samples in each pixel
(multisample antialiasing). It changes the edges of surfaces and nothing inside them. The
earlier renderer for double precision ([hd-performance.md](hd-performance.md)) does not have it.

## Solid shapes

`props_3d` draws the ball, stars, the cup, bumpers and warps as real shapes, and `model_pack` takes
your own models: [models.md](models.md).

## Tests

- `tests/test_orbit_hw_gpu.py` compares the course renderer with the CPU's, scene by scene, on
  OpenGL and on OpenGL ES 3, with and without smooth edges.

- `tests/test_orbit_lighting.py` builds a small course of plain colours and measures the
  picture: slopes, shadow, corners, moving water, an actor's shadow, the seam of the sky,
  particles in front of and behind a block. It needs OpenGL, not a ROM. With
  `KDC_DIORAMA_PICTURE=file.ppm` the fixture saves a picture.
- `tests/test_course_particles.py` covers life, repeatability, interpolation and trails.

## Cost

`tools/benchmark_diorama.py` measures what light, sky and a display shader add to a frame and
compares it with the budgets of issues #247, #248 and #250. It needs a ROM and a real GPU; a
software renderer is far over every budget. Use `--hole normal:2:2` for a course with water.

```
python tools/benchmark_diorama.py --executable local/guarded-build/KirbyDreamCourseRecomp.exe
```

An effect costs the GPU's own time for a course, which `KDC_ORBIT_GL_TIME=file` writes in
nanoseconds, one line a course, from timer queries. The CPU's part of the sky and
particles is about 0.02 ms, and 0.08 ms with 300 particles. The scenario itself draws few particles, so one case repeats those of a hole in
one every second (`KDC_PARTICLE_CELEBRATE=1`). A display shader runs after the course: its CPU
time is in `upload-present`, and its GPU time counts only in the comparison of whole frames.
