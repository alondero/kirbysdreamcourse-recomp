# Introductions and dances with solid shapes

With `props_3d` and the free camera's course renderer on, the [introduction of a course](course-introduction.md) and
the [award ceremony](award-ceremony.md) are played by solids: Kirby, the stars, the cup, the saucer, the effects and
the shadows. Without them both look as on the console. Nothing is written to the game's memory. The scripts of
the original decide who is where and when; only the drawing is new.

| File | What it does |
| --- | --- |
| `src/course_sprites.c` | Tells for every sprite which task asked for it (`KdcSceneSprites`) |
| `src/stage_pose.c` | Finds the pose by comparing his picture in video memory with those in the ROM |
| `src/stage_capture.c` | Makes a list of actors, with their live colors, from one frame |
| `src/stage_motion.c` | Gives them movement: everything between two poses |
| `src/stage_paint.c` | Draws them, and the title |
| `src/stage_picture.c` | Puts the sprites of what stays a picture together and enlarges them |
| `src/stage_backdrop.c` | Enlarges the floor and the wallpaper as a whole |
| `src/stage_host.c` | When it shows, and with whom |

If the list of sprites cannot be trusted, or a scene is not one of these, the original picture is shown.

## What moves, and how

The original has about 40 pictures of Kirby and changes between them at once. Each is a goal here (`GoalOf`), and springs
take his body, arms and feet there.

- **Landing** presses him flat by the speed of the fall, and he springs back past round. Falling draws him out. His volume stays.
- **Leaning.** He leans into the way he speeds up, and arms and feet lag behind.
- **Turning over** goes on evenly over the pictures of a somersault and ends on his feet.
- **The loser** of a match has come down on his head. He rests there, and kicks when the game shows him kicking.
- **A cup** comes out of the last foe with a whirl and settles. Its ring is blue until somebody is in it, then it has all colors, as the live palette does.
- **Sinking.** He is cut off at the far edge of the hole.
- **The title** drops in letter by letter.

Kirby in a dance laughs with closed eyes where the original has its arms up.
[Characters](players.md#characters) keep what they wear, and the players their colors.

## What stays a picture

Foes, Whispy Woods, Kracko, King Dedede and the logo are the original sprites, enlarged as on a course. Foes whiten or turn golden
before they become a star or the cup; so they do in the original.

The trees of the stage stay in the native picture, because the colored curtain before a dance is a layer that comes down in front
of them. The backdrop enlarges them together with the floor.

In an introduction all but the logo is cut off at the frame of the picture, as in the original.

With an [HD interface pack](hd-textures.md) the dances keep the stage of the pack. An introduction uses the backdrop and the title
described here either way.

## Trying it

`--dev-hole intro:4`, `intro-2p:2`, `intro-extra:3`, `dance:7` and `dance-2p:1:2` start a scene directly: [dev-start.md](dev-start.md).

`tests/test_stage_actors.py` measures a landing, draws into a picture, looks for his pictures in the ROM, and compares work
memory and save of nine scenes with solid shapes on and off, also with a new medal and after loading a state in the middle. They must be equal, and so must the generated code and the interpreter in two of them.

The medal (task `$97`) is a picture. Poses without an entry in `src/stage_pose.c` are shown as pictures too.
