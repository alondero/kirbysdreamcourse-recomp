# Solid shapes and your own 3D models

`props_3d` (**Solid shapes** in the launcher's group **Course look**) draws some things on the
course as real shapes instead of flat pictures. It needs what the
[diorama options](diorama.md) need, and the renderer `hw` ([hd-performance.md](hd-performance.md));
the CPU renderer and the one for double precision keep the pictures. The classic preset has it
off, the modern one on. It reads copies of the game's memory and writes nothing to it, so saves,
replays and netplay stay as they are.

| Thing | Shape |
| --- | --- |
| Ball | A smooth sphere with feet, arms and a face |
| Star of a defeated foe | A star that turns as fast as the game's and floats a little |
| Cup | A ring around a real hole, into which the ball goes down |
| Bumpers | Rounded rails along the painted ones |
| Warps | Rings of light that rise |

Everything is made by arithmetic in `src/course_3d_props.c`. Colours come from the live palettes,
so [the players' colours](players.md) and the game's colour cycles show on the shapes.

## The ball

- **Pose.** The picture in video memory is compared with those in the ROM: standing, rolling, in
  water, near the cup. While a stroke is prepared the game draws smaller and smaller balls itself;
  a round picture without ink counts as a ball of its size.
- **Forms.** Every other picture is a form with a shape of its own in `src/ball_forms.c`: the ten
  abilities, tired with little energy left, knocked flat, dizzy, tumbling after a lost life, in a
  block of ice, and the rider of the star. The game's wind, parasol or saucer is then part of the
  shape and its own picture is left out. Head, arms and feet move over from one form to the next in
  11 frames, and what is new grows out of him.
- **Movements.** The game tells the start of a stroke with a few drawings; here it is one movement in
  the same frames (`KdcBallGestureOf`). He ducks, leaps with his arms up, turns over backwards, lands
  flat and springs round: a ball. Taking the stroke back is the reverse, and after a shot he hops up
  from the ball to his feet. The height is only in the picture, as in the original.
- **Heading.** On his feet he looks where he goes, also in the air and with an ability. At rest he
  turns to the viewer. While an ability starts he keeps the way he was going.
- **Abilities start with a flash.** The original turns him black behind a star that changes between
  gold and white every four frames (task `$15`). A solid ball would hide that star, so here a large one
  turns behind him, small ones fly in to him, and he lights up in the same two colours.
- **High jump.** In the 48 frames that the game stands still he hops out of the ball and crouches,
  lower and lower, until he trembles. Then he springs up laughing, arms high, and turns round once;
  two rings spread over the floor and the game's trail of stars (task `$23`) is solid. At the top he
  goes head over heels, and comes down waving and kicking.
- **Back after a fall.** The game draws this over the screen ([fall-return.md](fall-return.md)).
  The solid Kirby hangs from the carrier, tumbles, bounces on his head, lands flat and shakes
  himself. In the first part he is in front of the whole course, later hills can cover him.
- **Characters.** Each wears something of its own: [players.md](players.md#characters).
- **Rolling.** The ball turns by the distance it went, divided by its radius, about the axis
  across its way. It goes on turning in flight.
- **Squash.** A sudden change of speed presses it flat along the blow, and a stroke from rest
  draws it out. A damped spring brings it back. Its volume stays the same, and at rest it is
  exactly round.
- **Face.** The eyes and the mouth are found in the game's own front picture and redrawn as smooth
  shapes on the sphere. Before a shot the ball looks where the shot will go; it blinks and breathes.
- **Hidden.** Behind a wall the ball shows as a clear outline.

## The ride on the star

The game moves the star and its rider ([star-ride.md](star-ride.md)); the picture is made here, in
the frames that the game takes. Kirby lies over the star's left shoulder, one hand on its point and
his lower half behind it. Leaving, he comes out of the cup head over heels and lands on the star,
which gives way, and ducks his head as it shoots off. Arriving, he ducks, leaps off, turns over
twice, lands flat and gets up towards his first shot, while the star whirls and bursts. After the
last hole of a course the star swells into a little ship: he dives through its window and waves.

The score card is a flat scene with no course in it. Its stars, their riders and their sparks are solids too, drawn over the window by `src/card_ride.c` (`docs/star-ride.md`).
The card itself, the title and the course map are painted anew with them: [front-scenes.md](front-scenes.md).

## Introductions and dances

The scene before the first hole of a course and the ceremony after the last one are played by the same solids:
[stage-actors.md](stage-actors.md).

## Your own models

No model comes with this project. A pack is a folder of your own files and one `manifest.json`:

```json
{
  "format": 1,
  "name": "My models",
  "models": {
    "ball:0": {"file": "round.glb", "scale": 0.4},
    "foe:12": "foes/twelve.glb",
    "star": {"file": "star.glb", "scale": 0.5, "turn": 90}
  }
}
```

Put the folder into `models/` beside the game, or choose its `manifest.json` in the launcher
(**Your own 3D models**; `model_pack_enabled`, `model_pack`). Without a choice, the first pack of
the folder by name is used. `KDC_MODEL_PACK=folder` uses a pack whatever these two settings are.

| Key | Thing |
| --- | --- |
| `ball:0`, `ball:1` | The ball of player one, of player two. The forms of the abilities stay as they are |
| `foe:0` to `foe:23` | A foe by its [kind](course-foes.md). Which enemy has which number is not listed yet |
| `task:0` to `task:127` | Any other [actor](course-actors.md) by its task type |
| `star` | The star of a defeated foe |

`scale` is the size of one unit of the file in cells (1 without it) and `turn` an angle in degrees.
A file has y up. A ball looks along z. The origin of a ball is its middle, that of a foe or actor its foot.

A model is a binary glTF 2 file (`.glb`) with triangles, vertex colours and base colours, and
perhaps one animation of places, turns and scales, which repeats. Textures, skins and morphs are
not drawn. What a pack leaves out, or a file that is refused, looks as without the pack.

Packs are untrusted files. `src/model_pack.c` checks every number before it uses it, and refuses

- names that are absolute, go up, or lead out of the folder through a link;
- files over 16 MiB, packs over 96 MiB or 64 models;
- more than 196608 corners, 128 nodes or 65536 animation numbers in a file;
- data outside the file itself, required extensions, sparse data and node matrices.

## Files

| File | What it holds |
| --- | --- |
| `src/course_3d_props.c` | Motion of a ball, the shapes, the face |
| `src/ball_forms.c` | What a ball looks like in every form, and what a character wears |
| `src/ball_figure.c` | The same on a canvas, for the [character screen](players.md#choosing-on-the-screen) |
| `src/stage_*.c` | [Introductions and dances](stage-actors.md) |
| `src/course_props.c` | Which sprites and floors become shapes |
| `src/model_pack.c` | Manifest and `.glb` files |
| `src/game_models.c` | Which pack is in use |
| `src/course_orbit_hw.c` | Drawing them |

`tests/test_course_3d_props.py` measures the motion, reads made-up, broken and hostile packs, and
draws a ball, a cup and a glow. It needs no ROM; the pictures need OpenGL.
