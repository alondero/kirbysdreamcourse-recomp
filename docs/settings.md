# Presets and settings

Every option of the launcher's **Mods** page is saved in `kdc-settings.ini` in the
active data folder: beside the executable by default, or in the folder chosen with
`--portable` or `--data`. Widescreen on/off and the renderer stay in `config.ini`.
The code is `src/kdc_config.c`; the options and their preset values are its table
`kOptions`.

## Presets

| Preset | What it is |
| --- | --- |
| Classic 1994 | The original picture, controls and pacing |
| Modern | Widescreen with the HUD at the edges, the [modern HUD](modern-hud.md) with a map, HD textures, smooth motion at the display's rate, the orbit camera, the trajectory ribbon, course light with shadows, a sky all around, particles, ball trails, screen shake, rumble, effects from left to right, modern aiming, faster transitions, quick retry and automatic replays |
| Custom | Anything else. Changing one option selects it |

An installation without settings is asked once. So is one whose settings come from a version
without the 3D look (`look_offered`): in the launcher, or in the game shortly after it starts when
the launcher is skipped. The answer "Show me the new look" sets only the options in which the two
presets differ, so assists, characters and the saves that go with them stay. Nobody is asked who has the look on,
has chosen a preset since, plays with `--preset`, or is on Android, which cannot draw it.

Neither preset turns on a gameplay
assist (casual mode, hold to keep ability, true physics preview) or [characters](players.md#characters), and neither
touches the player's own files (course packs, HD interface pack, regional ROM).

`--preset classic` and `--preset modern` play one session with a preset. Nothing is
saved. `KDC_HD`, `KDC_HD_PACK` and `--course-pack` still override their options.

## The file

```ini
version = 1
preset = modern
hd_textures = on
rumble = 100
```

Lines may be in any order. `#` starts a comment and `[sections]` are ignored. A key
that is missing, unknown or has an invalid value keeps its default, and a last line
without a line end counts as cut short. A file without a valid `version` is ignored
as a whole. Saving writes a temporary file and renames it, so an interrupted save
leaves the old file.

| Key | Values (first: without a file) | Effect |
| --- | --- | --- |
| `preset` | `custom`, `classic`, `modern` | The preset in use |
| `look_offered` | `off`, `on` | The player has answered for the 3D look, or has seen it |
| `widescreen_ratio` | `auto`, `16:9`, `21:9`, `32:9` | Shape of the wide picture |
| `hud` | `centered`, `edges` | Where the wide picture has its HUD |
| `hud_style`, `hud_scale`, `minimap`, `hud_numbers` | `classic`, `modern`; `75` to `150`; `off`, `on`; `on`, `off` | [Modern HUD](modern-hud.md) |
| `hd_textures` | `off`, `on` | [HD textures](hd-textures.md) |
| `smooth_presentation`, `presentation_rate` | `off`, `on`; `display` or 60 to 360 | [Smooth motion](high-refresh-presentation.md) |
| `trajectory_ribbon` | `off`, `on` | [The shot guide as a ribbon](trajectory-ribbon.md) |
| `screen_shake` | `off`, `subtle`, `standard` | [Shake on impacts](haptics.md) |
| `orbit_camera` | `on`, `off` | [Turn and zoom the view](orbit-camera.md) |
| `camera_perspective` | `off`, `25`, `30`, `35`, `40` | [Field of view](orbit-camera.md#controls) in degrees |
| `camera_follows_shot` | `off`, `on` | Lean in as the ball rolls up to the cup |
| `hole_flyover` | `off`, `on` | [A flight over the hole](photo-and-flyover.md#flyover) before its first shot |
| `lighting` | `off`, `subtle`, `rich` | [Sun, shadows and materials](diorama.md#light) |
| `contact_shadows` | `off`, `on` | [Darker corners](diorama.md#light) |
| `sky_360` | `off`, `on` | [A sky all around](diorama.md#sky) instead of the wallpaper |
| `particles` | `off`, `on` | [Dust, sparks and confetti](diorama.md#particles) |
| `ball_trail` | `off`, `subtle`, `vibrant`, `ability` | [Trail behind a moving ball](diorama.md#trails) |
| `props_3d` | `off`, `on` | [A solid ball, stars, cup, bumpers and warps](models.md), and the [title, course map and score cards](front-scenes.md) to go with them |
| `smooth_edges` | `off`, `2x`, `4x` | [Clean edges of the course](diorama.md#edges) |
| `player_colors`, `player1_color`, `player2_color` | `off`, `on`; `original`, `pink`, `yellow`, `shadow`, `navy`, `royal`, `mint`, `ice`, `coral`, `custom` | [Colors of the players](players.md#colors) |
| `player1_hue`, `player2_hue`; `player1_tint`, `player2_tint` | `0` to `359`; `0` to `100` | The custom color |
| `right_stick` | `zoom`, `tilt` | What its up and down do |
| `modern_aim` | `off`, `on` | [Aim with the stick and the mouse](modern-aiming.md) |
| `mouse_aim` | `point`, `slingshot`, `off` | What the mouse does while aiming |
| `mouse_wheel` | `loft`, `zoom` | What its wheel does |
| `menu_on_escape` | `on`, `off` | `Esc` opens the [in-game menu](window-ui.md) |
| `rumble` | `0`, `25`, `50`, `75`, `100` | [Rumble](haptics.md), percent |
| `faster_transitions` | `off`, `on` | [The score card after a hole at up to 2x](faster-transitions.md) |
| `quick_retry`, `retry_key` | `off`, `on`; `backspace`, `r`, `f12`, `none` | [Start a hole again](casual-rules.md#quick-retry) |
| `record_replays`, `practice_ghost` | `off`, `on` | [Replays](replays.md) |
| `separate_volumes`, `music_volume`, `effects_volume` | `off`, `on`; `0` to `100` | [Volumes of music and effects](soundtracks.md), percent |
| `spatial_effects` | `off`, `on` | [Effects from left to right](soundtracks.md) |
| `model_pack_enabled`, `model_pack` | `off`, `on`; a path | [Your own 3D models](models.md#your-own-models) |
| `soundtrack_enabled`, `soundtrack` | `off`, `on`; a path | [Your own soundtrack](soundtracks.md) |
| `casual_mode`, `hold_to_keep_ability` | `off`, `on` | [Assists](casual-rules.md) |
| `true_physics_preview` | `off`, `on` | [Assist: the simulated shot](trajectory-ribbon.md#the-simulated-shot) |
| `characters`, `player1_character`, `player2_character` | `off`, `on`; `kirby`, `korby`, `kurvy`, `kippy` | [Balls that play differently](players.md#characters) |

## Older installations

When `kdc-settings.ini` does not exist, the separate files of older versions
(`kdc-hd.cfg`, `kdc-presentation.cfg`, `kdc-widescreen.cfg`, `kdc-hud.cfg`,
`kdc-transitions.cfg`, `kdc-replays.cfg`, `kdc-camera.cfg`, `kdc-courses.cfg`,
`kdc-hd-ui.cfg`, `kdc-regions.cfg`) are read once into it. They are left in place and
never read again.

## Tests

`tests/test_launcher_settings.py` covers defaults, damaged files, migration, atomic
saves, presets and the launcher page. `tools/run_game_scenario.py --preset` runs any
scenario with a preset.
