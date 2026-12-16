Kirby's Dream Course Recomp - pre-release Windows x64 build

1. Extract the ZIP into its own writable directory.
2. Put your headerless Kirby's Dream Course (USA).sfc or Kirby Bowl (Japan).sfc
   next to KirbyDreamCourseRecomp.exe.
3. Double-click KirbyDreamCourseRecomp.exe. Keep assets/ and licenses/ in place.

USA ROM (1,048,576 bytes), CRC32 df8153d9, SHA-256
0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b
Japan ROM (1,310,720 bytes), CRC32 2a24fc9b, SHA-256
6c59767463e3d210dc24b5b341cc13b4972b07cec6ba70863b9a5c0af3b3b40a
Supply your own ROM. This build runs without a compiler or code generation.
With both ROMs, choose the title and idle intro under Mods > Regional scenes.
Japan gameplay uses the interpreter and saves to saves/japan/save.srm.

Player one defaults to keyboard: arrows, X for A, Z for B, Return for Start,
Right Shift for Select. Configure controllers and player two in the launcher.
Ctrl+L opens settings during play. Alt+Return toggles fullscreen.
Settings > Display > Shader offers CRT Soft, LCD Grid, Sharp and Warm
Composite presets on OpenGL; assets/shaders must stay beside the executable.
F11 opens save states. F12 opens/closes rewind; Escape or B also leaves rewind.
Choose PRACTICE on the game's title menu to select a course and hole.
During practice, Start opens resume, restart, hole selection and exit.
Choose a starting ability in the picker. Its music/background keep running.
Finishing the selected hole returns to the picker for replay or another hole.
Practice uses saves/practice; ordinary progress is kept separate.
Save states and rewind are unavailable during practice.
Settings and saves default beside the EXE. Frontends may pass:
  --game <rom> --data <directory> --no-update-check
(--rom, --data-dir and --flag=<path> forms also accepted; --play boots
straight into the game.)
RECOMPLAUNCHER_DATA selects the same data directory; portable.txt beside the
EXE, or --portable, selects recompdata/. config.ini is generated on first run and is not
shipped in the archive. Back up the data directory before upgrading;
save-state compatibility between builds is not qualified.

The EXE uses the guarded timing/native-dispatch defaults without a script.
To diagnose interpreter fallback, start it from PowerShell with:
  $env:SNESRECOMP_LLE_BOUNCE = '0'
  ./KirbyDreamCourseRecomp.exe

This is a pre-release build: single-player, two-player, practice and CPU modes
are playable, though minor reference state/audio differences and some untested
paths remain. See the release notes and tagged compatibility document for
details. Report the version from build-info.json, mode, settings and
course/hole. Do not attach ROMs, saves or game-derived captures to public
reports.

Runtime and project licensing: LICENSE and THIRD_PARTY_ATTRIBUTION.md.
Dependency notices: licenses/. The framework uses PolyForm Noncommercial 1.0.0.
Project: https://github.com/alondero/kirbysdreamcourse-recomp
