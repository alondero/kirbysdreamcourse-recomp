Kirby's Dream Course Recomp - pre-release Linux x86-64 build

1. Extract the ZIP into its own writable directory.
2. Put your headerless Kirby's Dream Course (USA).sfc or Kirby Bowl (Japan).sfc
   beside KirbyDreamCourseRecomp.
3. Run ./start.sh. If your extractor discarded executable permissions, run:
   chmod +x start.sh KirbyDreamCourseRecomp
   ./start.sh
Keep assets/ and licenses/ in place. No compiler or generation is required.

Built on Ubuntu 24.04; requires glibc 2.39 or newer, libstdc++6 and system
OpenGL libraries. SDL3 is linked statically. build-info.json records the
actual required glibc symbol version and linked libraries. Steam Deck uses
its system graphics/audio drivers; no Proton or SteamOS modifications needed.
For a non-Steam shortcut select start.sh and set Start In to this directory.

USA ROM (1,048,576 bytes), CRC32 df8153d9, SHA-256
0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b
Japan ROM (1,310,720 bytes), CRC32 2a24fc9b, SHA-256
6c59767463e3d210dc24b5b341cc13b4972b07cec6ba70863b9a5c0af3b3b40a
Supply your own ROM. Settings and saves default beside the executable.
Frontends may pass --game <rom> --data <directory> --no-update-check
(--rom, --data-dir and --flag=<path> forms also accepted; --play boots
straight into the game).
RECOMPLAUNCHER_DATA selects the same data directory; portable.txt beside the
executable, or --portable, selects recompdata/. config.ini is generated on first run and is
not shipped in the archive. Back up the data directory before upgrading. Save-state compatibility is not qualified.
With both ROMs, choose the title and idle intro under Mods > Regional scenes.
Japan gameplay uses the interpreter and saves to saves/japan/save.srm.

Keyboard: arrows, X for A, Z for B, Return for Start, Right Shift for Select.
Configure controllers/player two in the launcher. Ctrl+L or Select+L3 opens
settings during play. Alt+Return toggles fullscreen.
Settings > Display > Shader offers CRT Soft, LCD Grid, Sharp and Warm
Composite presets on OpenGL; assets/shaders must stay beside the executable.
F11 opens save states. F12 opens/closes rewind; Escape or B also leaves rewind.
Choose PRACTICE on the game's title menu to select a course and hole.
During practice, Start opens resume, restart, hole selection and exit.
Choose a starting ability in the picker. Its music/background keep running.
Finishing the selected hole returns to the picker for replay or another hole.
Practice uses saves/practice; ordinary progress is kept separate.
Save states and rewind are unavailable during practice.

The executable uses the guarded timing/native-dispatch defaults. To select
interpreter fallback: SNESRECOMP_LLE_BOUNCE=0 ./start.sh

Pre-release: minor reference state/audio differences and some untested paths
remain. See the release notes and tagged docs/compatibility.md. Report the
version from build-info.json, mode, settings and course/hole. Do not attach
ROMs, saves or game-derived captures to public reports.

Runtime/project licensing: LICENSE and THIRD_PARTY_ATTRIBUTION.md.
Dependency notices: licenses/. Framework: PolyForm Noncommercial 1.0.0.
Project: https://github.com/alondero/kirbysdreamcourse-recomp
