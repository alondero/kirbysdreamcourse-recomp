# Sound: volumes, placement and your own soundtrack

Three options of the launcher's Mods page, in the group "Sound". None of them changes the
game: they act on what leaves the sound processor, and saves, replays and netplay stay as
they are. With all three off, the output is the original, sample for sample.

| Option | Setting | Effect |
| --- | --- | --- |
| Music and effect volumes | `separate_volumes`, `music_volume`, `effects_volume` | 0 to 100 percent for each. The launcher's *Settings > Sound > Volume* stays the volume of both |
| Effects from left to right | `spatial_effects` | Effects come from where the ball is in the picture, also with an orbited camera and in widescreen |
| Your own soundtrack | `soundtrack_enabled`, `soundtrack` | Your music files in place of the original songs |

## Make a soundtrack pack

No music comes with this project. A pack is a folder of your own files and one `pack.json`:

```json
{
  "format": 1,
  "name": "My soundtrack",
  "songs": {
    "title": "title.ogg",
    "menu": {"file": "menu.flac", "gain_db": -4},
    "course-89": {"file": "holes/one.ogg", "loop_start_sample": 132300, "loop_end_sample": 5292000}
  }
}
```

Put the folder into `soundtracks/` beside the game, or choose its `pack.json` in the
launcher. Without a choice, the first pack of the folder by name plays. The launcher says how
many songs a pack has and what is wrong with it.

| Field of a song | Meaning |
| --- | --- |
| `file` | Ogg Vorbis (`.ogg`), FLAC (`.flac`) or WAV (`.wav`), mono or stereo, 8 to 192 kHz. It must lie inside the pack's folder; write `/` between folders |
| `loop_start_sample`, `loop_end_sample` | The music plays up to the end sample and goes on at the start sample, without a gap. Samples count at the file's own rate. Without them, `LOOPSTART` with `LOOPEND` or `LOOPLENGTH` from the comments of an Ogg or FLAC file count, and else the whole file. A `LOOPEND` that the file does not have is ignored |
| `loop` | `false` plays once. Fanfares (marked below) play once unless loop points are given |
| `gain_db` | -60 to 12. The original songs are quiet, at about -27 dB on average, so most modern recordings need -8 to -14 |
| `comment` | Anything |

A song that the pack leaves out, or whose file cannot be played, keeps the original music.
A mistake in `pack.json` itself refuses the whole pack, so that a wrong name does not go
unnoticed.

## Songs

The key is the name, or the number as `"0x89"`.

| Key | Number | Heard |
| --- | --- | --- |
| `title` | 0x82 | Title screen |
| `menu` | 0x94 | File and mode screens |
| `course-map` | 0x95 | Choosing a course for one player |
| `match-select` | 0x92 | Choosing a course for two players |
| `course-intro` | 0x93 | The view over a course before its first hole |
| `course-84` to `course-8a`, `course-8c` | 0x84 to 0x8a, 0x8c | Holes 1 to 7, see below |
| `last-hole` | 0x8b | Hole 8 of every course |
| `lesson` | 0x99 | The lessons, and the hole editor |
| `ball-in-cup`, `hole-in-one` | 0x97, 0x98 | Fanfares at the cup |
| `ball-lost`, `ball-fell` | 0x8f, 0x90 | Fanfares |
| `score-card`, `course-end` | 0x96, 0x91 | After a hole, and after the last hole |
| `records` | 0x83 | Records, and news of an open course |
| `new-medal`, `award-dance` | 0x7f, 0x8d | Fanfares of the award ceremony |
| `continue`, `game-over` | 0x8e, 0x9e | Game over |
| `battle-start`, `battle`, `battle-near`, `battle-won` | 0x9c, 0x9a, 0x9b, 0x9d | The final battle; the last is a fanfare |
| `ending`, `short-81` | 0x80, 0x81 | Fanfares: the last picture, and a short tune |

| Course | Holes 1 to 4 | Holes 5 to 7 |
| --- | --- | --- |
| 1 | `course-89` | `course-85` |
| 2 | `course-84` | `course-84` |
| 3 | `course-89` | `course-89` |
| 4 | `course-8c` | `course-8c` |
| 5 | `course-88` | `course-86` |
| 6 | `course-87` | `course-87` |
| 7 | `course-88` (1, 2), `course-89` (3, 4) | `course-84` |
| 8 | `course-8a` | `course-8a` |

For two players: course 1 `course-85` and `course-88`, course 2 `course-86` and `course-84`,
course 3 `course-89` and `course-87`, course 4 `course-8c` and `course-8a`.

## How it works

`$80:B4AC` notes a song's number in `CURRENT_SONG`, sends the song to the sound processor and
starts it ([`decomp_sound.c`](../src/decomp_sound.c)). After each frame,
[`game_audio.c`](../src/game_audio.c) reads three things: that number, the command that the
sound driver obeyed last, and the volume that `$80:B620` sends for fades. So a pack starts,
stops, pauses and fades with the original, whichever way the game got there: a transition, a
reset, a loaded state or a rewind. When the song before and after a loaded state is the same,
the music goes on without a break.

An effect borrows whole voices from the music, and the driver keeps a list of them at `$22` in
its memory. The mixer behind the sound processor uses that list: it gives the music's voices
and the borrowed ones levels of their own, with their echo, and a voice changes sides when a
note starts on it. The routines that this rests on are compared byte by byte first; with any
other driver the sound is left alone. The emulated machine never sees a difference.

A worker thread decodes ahead into a ring of 0.7 seconds, with the loops and the output's rate
already worked out, and the audio thread only copies and fades. When a song gives way, it
fades for 0.45 seconds under the next one.

Packs play with the USA game. The Japanese game has its volumes and placement when its driver
is the same one, but keeps its own music.

## Tests

`tests/test_audio_pack.py` makes its files itself: tones as WAV and FLAC, and as Ogg Vorbis
where `oggenc` or `ffmpeg` is installed. It covers damaged packs, paths out of the folder,
loops compared sample by sample, conversion of rates, gain, fades, pauses and changes of songs,
and the mixer: with the music at 0 the output is exactly the effects.

The sound tests in `tests/test_modern_feel_runtime.py` play `scenarios/menu-to-hole.json` with
the real game (`KDC_TEST_MODERN=1`). Two switches serve them, `"audio_log": true` in a scenario:

- `KDC_AUDIO_LOG=file` writes a line of JSON for each song, stop, loop, change of volume and place of the effects.
- `KDC_AUDIO_DUMP=file` writes the finished mix as 16-bit stereo at 32,040 Hz. The music then
  follows the game's clock, so the same run writes the same bytes; the speakers get none.

`KDC_SOUNDTRACK=folder` plays a pack whatever the settings are.

The decoders are stb_vorbis, dr_flac and dr_wav: see
[THIRD_PARTY_ATTRIBUTION.md](../THIRD_PARTY_ATTRIBUTION.md).
