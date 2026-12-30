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
| Modern 2026 | Widescreen with the HUD at the edges, HD textures, smooth motion at the display's rate, the orbit camera, the trajectory ribbon, screen shake, rumble, modern aiming, faster transitions, quick retry and automatic replays |
| Custom | Anything else. Changing one option selects it |

An installation without settings is asked once. Neither preset turns on a gameplay
assist (casual mode, hold to keep ability, true physics preview), and neither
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
