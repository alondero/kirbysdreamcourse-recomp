# Kirby's Dream Course: Recompiled

Kirby's Dream Course: Recompiled is a native recompilation of the Super Nintendo
Games *Kirby's Dream Course* (USA) and *Kirby Bowl* (Japan), built with
[SNESRecomp](https://github.com/RetroPortingToolKit/snesrecomp). Windows, Linux
and Android builds are available for the full release; you supply your own ROM,
and binary packages contain only the compiled program, runtime dependencies and
notices.

The launcher verifies the SHA-256 of either supported headerless image.

## Supported game copy

| Edition | Bytes | CRC32 | SHA-256 |
| --- | ---: | ---: | --- |
| Kirby's Dream Course (USA) | 1,048,576 | `df8153d9` | `0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b` |
| Kirby Bowl (Japan) | 1,310,720 | `2a24fc9b` | `6c59767463e3d210dc24b5b341cc13b4972b07cec6ba70863b9a5c0af3b3b40a` |

Accepted ROM file extensions are `.sfc` and `.smc`; the image itself must be a
headerless copy matching one row exactly. Copier headers and other regions are
rejected before gameplay starts.

Feature and status summary:

- Frame rate: the original SNES frame rate.
- Widescreen: yes, optional, with an expanded view beyond 4:3.
- HD textures: yes, optional high-definition rendering.
- Mods: yes, through the shared launcher Mods page (regional scenes, extra
  courses, widescreen, orbit camera, HD textures, faster transitions);
  player-supplied packs are not shipped.
- Local multiplayer: yes, two players, plus 1P vs CPU.
- Online play: experimental, through the framework netplay (online lobbies
  or LAN/direct IP).
- Steam Deck: works as a Linux target, but remains verified only for the
  tested setup; see [Linux support](docs/linux.md).
- Completeness: full release. Native and interpreter-fallback modes run the
  games, with documented limits below.
- AI-assisted: yes. Significant implementation and verification work is
  AI-assisted, with human review and automated evidence gates.
- Android: touch controls on arm64 builds.

Source builds generate native code from the USA ROM. Kirby Bowl runs through the
interpreter with its original presentation. USA-specific enhancements apply
when playing the USA edition. Keep ROMs, extracted game assets, generated
source, saves and recordings local.

## Play the release

1. Download the latest package for your platform from the
   [Releases page](https://github.com/alondero/kirbysdreamcourse-recomp/releases/latest).
2. Extract it to a folder you control, keeping `assets/` and `licenses/` beside
   the executable.
3. Add your own legal copy of the USA cartridge dump. The simplest path is to
   name it `Kirby's Dream Course (USA).sfc` and place it beside the game
   executable.
4. Start the game for your platform:
   - **Windows:** `KirbyDreamCourseRecomp.exe`, keeping its DLLs in place.
   - **Linux:** `./start.sh`; keep `assets/` and `licenses/` in place. If your
     extractor loses executable permissions, run
     `chmod +x start.sh KirbyDreamCourseRecomp` first.
   - **Android:** install the versioned `kirbysdreamcourse-recomp-<version>-android-arm64.apk`.

The executable also accepts a ROM path, for example
`KirbyDreamCourseRecomp.exe --rom "../My ROMs/Kirby's Dream Course (USA).sfc"`.
Binary packages do not require a compiler or a code-generation step. The older
`*-source-*.zip` releases require the source-build steps below.

### Launcher / CLI integration

Desktop releases include `recomplauncher.json` beside the executable. The
executable is `KirbyDreamCourseRecomp.exe` on Windows and
`KirbyDreamCourseRecomp` on Linux; use `./start.sh` for the Linux launcher
shortcut (it forwards its arguments). A frontend launcher can start the game
with the player's selected ROM and data folder, for example:

```powershell
.\KirbyDreamCourseRecomp.exe --game "..\ROMs\Kirby's Dream Course (USA).sfc" --data "..\KirbyData" --no-update-check --play
```

On Linux use `./start.sh` and a Linux path. The integration options are:

| Option or variable | Effect |
| --- | --- |
| `--game PATH` / `--rom PATH` | Load the specified ROM copy and skip the ROM picker when the launcher is suppressed. A positional path also works. The `--flag=PATH` equals form is accepted. |
| `--data PATH` / `--data-dir PATH` | Keep settings, saves (including save states and hole-editor courses), mod option files, caches and logs in this folder. The `--flag=PATH` form is accepted. |
| `RECOMPLAUNCHER_DATA` | Select the same data folder when no `--data`/`--data-dir` argument is present; the flag wins when both are present. |
| `--play` / `--no-launcher` | Boot straight into the game instead of showing the built-in launcher. |
| `--no-update-check` | Accepted for launcher compatibility. This build has no self-updater. |
| `--portable` / `portable.txt` | Keep the same files in `recompdata/` beside the executable. An empty `portable.txt` beside the executable selects it without a flag. `--portable` and a data-directory flag cannot be used together. |

Giving the ROM or data flag twice, or two different ROM paths, is an error
instead of silently picking one. Invalid or unsupported ROM copies exit
non-zero with a one-line error before gameplay.

Without an override, desktop settings, saves, caches and logs are beside the
executable in the extracted install folder. With `--data`, `--data-dir`,
`RECOMPLAUNCHER_DATA` or portable mode they are kept only inside the selected
data folder. Two things stay install-side by design: the mod catalog
(`mods/preloaded/`) and player course packs (`courses/`) beside the
executable are part of the install, not the data folder. Android uses
app-private storage and does not expose these desktop paths. macOS is not
currently a supported release platform. Release packages intentionally do not
contain a populated `config.ini`; defaults are generated on first run.

**Linux** builds target x86-64, Ubuntu 24.04 or newer and SteamOS; SDL3 is
included in the executable, and system OpenGL and C++ runtime libraries are
required. See [Linux support](docs/linux.md) for build commands and Steam Deck
verification limits.

**Android** 9 or newer (arm64) opens with the ROM picker: tap **Choose ROM** and
select the supported image, then play in portrait or landscape using the touch
controls or a controller. In portrait the game picture sits above the controls;
in landscape the controls sit at the sides. Tap **Menu**, use Android **Back**,
or press **Select+L3** to open the shared settings during play. See
[Android support](docs/android.md).

The project does not include the game data. If the game cannot find the ROM,
check its name and location first. Keep ROMs, extracted assets and saves out of
this repository.

## Controls

Use a controller if possible. Open the launcher during play with **Ctrl+L**, or
**Select+L3** on a gamepad (Back + left-stick click on most controllers). The
game and audio pause while the settings window is open. Choose **Resume** to
apply changes and continue. Closing the settings window also resumes; **Quit
Game** exits. The game window is hidden while settings are open.

Default player-one keyboard controls are arrows, X for A, Z for B, Return for
Start and Right Shift for Select. Use the **Controller** page for player-one and
player-two input sources and bindings; changes persist in `config.ini` and
`keybinds.ini`. On a hole, player one's **right stick** orbits the camera and
zooms, **R3** restores the original view, and keypad **4/6**, **8/2** and **5**
do the same from the keyboard. F11 opens the save-state browser. F12 opens
and closes rewind; Escape or B also leaves rewind. The hole editor's controls
are listed in [hole practice](docs/practice.md#make-and-share-a-course).

For two players on the keyboard, choose Keyboard for both players on the
Controller page and assign different keys to player two. The same sources can
also be configured directly in `local/guarded-build/config.ini`:

```ini
[Controller]
SourceP1 = 1
SourceP2 = 1
```

Controller source values are `0` for none, `1` for keyboard and `2` for gamepad.
For a gamepad seat, use `2` and connect the controller before starting the game.
Each seat needs its own configured input source.

## Hole practice

Choose **PRACTICE** on the game's title menu. Select a mode, course and hole
using the D-pad, then choose **PLAY THIS HOLE**. A selects and B goes back.
Choose a starting ability using its original portrait and name. The picker keeps
the music and background running; finishing a hole returns there to replay or
choose another. During practice, Start opens restart, hole selection and exit
options.

Choose **Hole Editor** on the title mode menu to build your own eight-hole
course with a mouse, touch or a controller, in 2D or 3D. Pick a part from the
shelf and place it; everything is saved as you go. **Edit This Hole** in
Practice, or the editor's **This hole** page, copies any original hole as a
starting point. The **Share** page adds the course to your game or saves it as
an `.ips` that others can open here or apply to their own USA ROM.
Practice saves are separate from ordinary progress. See
[hole practice](docs/practice.md) for controls and limitations.

## One player versus CPU

Choose **1P VS CPU** on the title menu, then **EASY**, **MEDIUM** or **HARD**.
The game's own two-player screens follow: course select, the order roll and the
handicap grid, where the CPU takes the most handicapped settings on Easy, the
middle ones on Medium and the least on Hard. The CPU plans each shot off-screen
with the original shot preview, then turns its aim cursor and plays the meters
like a person. Player 2's HUD box reads "CPU" and the difficulty. Start opens
the match menu during a hole. CPU saves are isolated from ordinary progress.

See [CPU opponents](docs/cpu-opponent.md) for controls, validation and tactical
limitations, including copy abilities that the CPU does not yet activate.

## Replays

Record hole runs and best shots, browse them in game, share the files and
verify them exactly on playback. A replay captures both controller seats for
every frame together with the hole-start checkpoint and the same simulation
digests netplay uses, so a tampered, truncated or incompatible file is
refused before it runs and any divergence stops at the exact frame, naming
the subsystem.

- **Ctrl+Shift+R** arms recording of the next hole (or stops and saves a
  recording in progress); **Ctrl+Shift+B** opens the replay browser;
  **Ctrl+Shift+G** toggles the practice ghost. The practice pause panel
  exposes the same actions on the pad.
- Enable **Gameplay → Replays → Auto-record holes** in the launcher to record
  every hole automatically, and **Practice ghost** to draw your best run as a
  translucent recorded path while you practice.
- Replays live in `replays/` beside the executable. Export copies land in
  `replay-export/`; drop files into `replay-import/` to import them. Copying
  a replay next to its course pack (same file stem) makes it the pack's
  proof replay.
- Playing a replay never touches your battery save. Replays are disabled
  during netplay.
- Command line: `--replay-play`, `--replay-record`, `--replay-course`,
  `--replay-exit-on-end`, `--replay-still FRAME:PATH`, `--replay-import`,
  `--replay-list`, `--replay-dir`, `--replay-overwrite`.

See [docs/replays.md](docs/replays.md) for the file format, controls,
verification rules and guarantees.

## Online and LAN play

Two players on separate devices can play a two-player match together. Desktop
and Android builds can play each other; a Windows PC against an Android phone
on mobile data is the tested pairing. Both players need:

- the same release version of the game (a mismatch is refused when the match
  starts);
- their own legal copy of the USA ROM;
- the launcher open, rather than **Skip launcher on boot**.

Open **NETPLAY** in the launcher, then choose either **Online Netplay** or **LAN /
Direct IP**. The host picks the match's mods with **Mods** in the waiting room,
and guests play with the host's choices. The host is Player 1 and the guest is
Player 2; the host can drag a player to the other seat in the waiting room. Each
player uses their own controller, keyboard or touch controls. Press **PLAY** once
both players are seated. Both games start together and stay in sync with
rollback: each side predicts the other's input and corrects quietly when it
arrives.

### Over the internet (Online Netplay)

This is the easiest way to play across different networks, for example a PC on
home broadband and a phone on mobile data. You do not need to forward any ports.

1. Choose **Online Netplay** on both devices and select **Sign in with Discord**.
   Approve the request in the browser, then return to the game. The first
   device to sign in with a Discord account remembers it. Another device can
   use the same account, but it asks you to sign in again each time it starts.
2. On the host, select **Host Lobby**. Name the lobby, optionally set a
   **Password**, and select **Create Lobby**.
3. On the guest, find the lobby in the list, select **Join** and enter the
   password.
4. When the guest shows as **Connected**, the host presses **PLAY**.

The two devices connect to each other directly. The lobby server helps them
find a way through home routers and mobile networks (STUN, Session Traversal
Utilities for NAT). If a network blocks a direct path, the game automatically
relays traffic through the lobby's relay server (TURN, Traversal Using Relays
around NAT), which adds some latency.

### Courses and characters

The host can start the match on a course of the solo game, on one made in the
hole editor, or on one of an IPS pack: **Mods → Netplay → Netplay course**, also
in the waiting room. A course from the editor is sent to the guest; for a pack
both players need the same file. Each player brings their own character. See
[netplay courses and characters](docs/netplay.md).

### On the same network (LAN / Direct IP)

LAN play needs no account and no lobby server.

1. Connect both devices to the same network. Phones need Wi-Fi rather than
   mobile data.
2. On the host, choose **LAN / Direct IP**, select **Host Lobby**, check that
   **Advertised IP Address** shows the network adapter both devices share, and
   select **Create Lobby**. Leave the waiting room open.
3. On the guest, choose **LAN / Direct IP** and select **Refresh**. The host's
   lobby appears in the list within a few seconds; select **Join**. If it does
   not appear, select **Join Direct** and enter the **LAN IP Address** and
   **Port** shown under **Settings** in the host's waiting room.

LAN games use UDP (User Datagram Protocol) port **7777** for play and UDP port
**48777** for finding lobbies. When Windows asks whether to let the game use the
network, allow it. Some routers block devices on the same network from seeing
each other, for example on guest Wi-Fi networks. If that happens, use **Join
Direct** or Online Netplay instead.

**Join Direct** also works across the internet if the host forwards UDP port 7777
on their router to the host device, and the guest enters the host's **Public IP
Address**. Online Netplay does the same job without router changes.

### Troubleshooting

- **The lobby is missing from the list:** select **Refresh**. Both players must
  run the same game version and be in the same mode (Online or LAN).
- **The match refuses to start because the builds differ:** update both
  devices to the same release.
- **The match refuses to start for another reason:** the game says which: a
  missing pack, a course that isn't finished, or a different choice under
  **Mods**.
- **Sign-in fails:** select **Retry**. Android keeps waiting while you approve
  in the browser, as long as you return to the game within a few minutes.
- **Connection details on desktop:** start the game with the environment
  variable `SNES_NET_DIAG=1` set. Each match then writes
  `saves/netplay/net_diag.jsonl` beside the executable. Its first line names
  the connection path: `ice_nat` is `stun` for a direct connection through the
  internet and `turn` for a relayed one.

## Settings

The launcher includes:

- fullscreen, window scale, pixel shape, filtering, shader preset, VSync and volume;
- renderer and audio sample rate, chosen at startup;
- player-one and player-two input sources and bindings (Controller);
- a preset for all enhancements at once: **Classic 1994** or **Modern 2026**;
- Kirby's optional enhancements (Mods), grouped as **Display and camera**
  (widescreen, orbit camera, smooth presentation, HD textures, trajectory ribbon,
  screen shake), **Controls** (modern aiming, rumble), **Gameplay** (faster
  transitions, quick retry, extra courses, replays), assists (casual mode, hold to
  keep ability, true physics preview), **Players** ([colors and
  characters](docs/players.md)), **Sound** (volumes of music and effects, effects
  from left to right, [your own soundtrack](docs/soundtracks.md)) and **Requires your files**
  (HD interface pack, [3D models](docs/models.md), regional scenes).

**Pixel shape** sets the shape of each pixel (4:3 TV, 8:7 square pixels or
1:1 square frame). It does not show more of the course; **Mods → Widescreen**
does, and keeps the chosen pixel shape.

On Windows and Linux, **Shader** offers the bundled **Diorama Crisp**, **Toy Tilt
Shift**, **CRT Soft**, **LCD Grid**, **Sharp** and **Warm Composite** presets plus player-supplied
`.glsl` / `.glslp` files. They require the OpenGL presenter and are
presentation-only. See [display shaders](docs/display-shaders.md) for custom
presets and what a preset may read.

Changes persist in `config.ini` and `keybinds.ini` beside the executable (or
inside a `--data` folder when one is selected), and the launcher remembers
**Skip launcher on boot**. Renderer and sample-rate controls
are hidden during play while snapshot restart support remains unqualified; see
[menu integration and validation](docs/menu-research.md) for tested paths and
remaining limits.

## Saves and configuration

On desktop, settings and saves default to beside the local executable. With
`--data`, `--data-dir`, `RECOMPLAUNCHER_DATA` or portable mode (see
[Launcher / CLI integration](#launcher--cli-integration)) the same `saves/`
tree, `config.ini`, `keybinds.ini` and mod option files live inside the
selected data folder instead. USA progress lives in `saves/save.srm` and
Japanese progress lives in `saves/japan/save.srm`. Extra-course and CPU
matches use isolated files (`saves/custom/save.srm` and
`saves/cpu/save.srm`), and developer starts keep their own saves and settings
in `local/dev-play`.

Every option of the Mods page is saved in one text file, `kdc-settings.ini`, in
the active data folder (beside the executable by default). See
[presets and settings](docs/settings.md) for its options. `--preset classic` or
`--preset modern` plays one session with a preset and saves nothing. The separate
`kdc-*.cfg` files of older versions are read once and then ignored. Save-state compatibility across builds is not yet
guaranteed.

## Mods and extra content

All optional content is enabled on the launcher's **Mods** page. Nothing below is
on by default except the orbit camera. Replacement artwork and course packs are
supplied separately; this project ships none.

### Regional scenes

Choose either ROM in the startup launcher. This selects the gameplay edition and
its saves. With both ROMs available, open **Mods → Regional scenes** and enable
it. Choose the other ROM under **Companion ROM** on desktop, or import both ROMs
on Android. Set **Title screen** and **Idle intro** separately. For example,
choose **USA** for the title and **Japan** for the intro. Wait on the title
screen to see the Japanese story cutscene. Press Start on the title to open the
gameplay edition's mode menu over the chosen title artwork. **Selected game
ROM** follows the edition selected in the launcher.

On Windows you can make the same choices for one session from PowerShell.

```powershell
./tools/play.ps1 -CompanionRom 'C:/path/to/Kirby Bowl (Japan).sfc' -TitleRegion usa -IntroRegion japan
```

The executable also accepts `--companion-rom PATH --title-region usa --intro-region japan`.
Scene choices accept `default`, `usa` and `japan`. Each edition runs its own
scenes and music from the verified ROM. Cartridge handoffs preserve the live
title performance, so the mode menu appears without a music restart.

### Extra 2P courses and Grump's Dream Course

Enable **Extra 2P courses** on the launcher's **Mods** page (off
by default) to add a **MORE COURSES** option to **2P GAME** and **1P VS CPU**,
while keeping the regular two-player courses untouched. Out of the box this
unlocks all 16 single-player courses (1P Normal 1–8 and 1P Extra 1–8) for
two-player and CPU matches.

To also add the 19 custom courses (152 holes) from **Grump's Dream Course**,
use the **Grump's Dream Course IPS** file picker in the mod's launcher entry and
select your copy of `GrumpsDreamCourse[1.01].ips`. The file stays where it is.
You can still place it in a `courses/` folder beside the executable instead (or
pass `--course-pack PATH` / `-CoursePack PATH`). No Japanese ROM is required;
loaded IPS packs also appear in **PRACTICE** and `--dev-hole`. See
[extra courses](docs/extra-courses.md) for details, save isolation and limits.

### Widescreen

Enable **Widescreen** on the launcher's **Mods** page, or set `Widescreen = 1` in
the `[Graphics]` section of `local/guarded-build/config.ini`. Its **Widescreen
ratio** option fits the window by default, or can be fixed at 16:9, 21:9 or
32:9. Fixed views are letterboxed as needed; **Pixel shape** remains a separate
Settings → Display choice. Both controls can be changed during play. The ratio
is saved with the other options. Resize the window or
use Alt+Return for fullscreen. A 4:3 window with **Fit window** still shows the
original width with the default 4:3 pixel shape. Widescreen is off by default.

The course's extra terrain is rendered from its full map in memory, beyond the
original streaming viewport. Draw requests captured before the game's viewport
culling supply sprites in the horizontal margins. The HUD and bounded menu
foregrounds remain centered. Complete coverage of every object/effect is still
unqualified. For rotation and zoom, use the orbit camera below. See
[widescreen implementation and validation](docs/widescreen.md) and
[sprite rendering](docs/widescreen-sprites.md) for coverage and limits.

### Orbit camera

On a hole, use player one's **right stick** to orbit left/right and zoom in/out.
**R3** restores the original view. Keyboard equivalents are keypad **4/6**,
**8/2** and **5**. The **Orbit camera** option on the launcher's Mods page is
enabled by default; the original renderer remains active until you move the
camera. Original characters, effects and aiming guides remain in play. Newly
exposed terrain faces are reconstructed from the course geometry and palette.
See [camera implementation, tests and limits](docs/orbit-camera.md).

### HD textures

Enable **HD textures** on the launcher's **Mods** page to redraw course terrain,
scenery and sprites at 4x. Supported checkerboard edges are drawn geometrically,
including under orbit zoom; other art uses smoothed edges. Every HD pixel keeps
one of the original character's palette colours, so palette effects still work.
On Windows and Linux, open **Mods → HD interface pack** and choose a
player-supplied `.pack` file. Select **Play** or **Resume** to apply it. Use the
pack checkbox or **Clear selection** to restore the original menu and HUD art
while keeping course textures in HD. The launcher remembers the selection.
Android's pack picker is deferred. Packs are supplied separately. HD textures are
off by default. See [HD textures](docs/hd-textures.md) for how it works,
validation and limits.

### Modern aiming, ribbon and rumble

With **Modern aiming**, point the left stick where the ball should go, as you see it
from the current camera. Hold L2 or Shift for fine steps. With the mouse, point to aim,
click to confirm and to stop the meters, and drag with the right button to turn the
camera. The original buttons work as before, and replays of either are the same. See
[modern aiming](docs/modern-aiming.md).

**3D trajectory ribbon** draws the shot guide as a ribbon in the course, and **True physics
preview** plays the shot ahead to show where it ends ([details](docs/trajectory-ribbon.md)).
**Controller rumble** and **Screen shake** answer hits, slams, falls and the cup
([details](docs/haptics.md)).

### Casual mode and quick retry

**Casual mode** counts strokes without lives or Game Over and keeps its progress in its own
save. **Hold to keep ability** keeps the ability you carry while you hold L or R. **Quick
retry** starts a hole again at once, from the Start menu or with a key (Backspace at first).
See [casual rules](docs/casual-rules.md).

### Colors and characters

**Player colors** gives Kirby and the second player another color, one of eight or your own.
**Characters** offers three other ways to play, Korby, Kurvy and Kippy, with a save of their own.
They look like Kirby. See [colors and characters](docs/players.md).

### Modern HUD, menu and glyphs

**HUD** draws scores, energy and the shot meter at the resolution of your window, with a small
map of the course. `Esc` or `Ctrl+L` opens a [menu over the running game](docs/window-ui.md)
with the settings, and hints show the buttons of the device in your hands. See
[the modern HUD](docs/modern-hud.md).

### Flyover, photo mode and career

A flight over the hole before the first shot, a [photo mode](docs/photo-and-flyover.md) (F9)
with a free camera, and [career statistics](docs/career-stats.md) with medals and feats.

### Daily challenge and sharing

One [hole a day](docs/daily-challenge.md), the same for everybody and without a server. Holes
travel as a [line of text](docs/sharing.md) or as a file dropped on the window.
[Community courses](docs/community-courses.md) downloads courses from a list you choose; it is
off until you turn it on.

### Faster hole transitions

**Faster hole transitions** on the launcher's **Mods** page runs
between-hole results at up to 3× speed, with the music at its own pitch.
Confirm scorecards as usual. It applies to every hole of games you start from the
menus, alone, with a friend or against the CPU; gameplay and the next hole's loader run
at their original speed. Practice and netplay keep their original pacing. Loading a
save state disables acceleration until another new game. See
[transition pacing and validation](docs/faster-transitions.md).

## Build from source

Source builds need Git, Python 3.11 or newer, Rust/Cargo, CMake 3.20 or newer,
Ninja, and a 64-bit MinGW GCC/G++ toolchain on PATH. CMake downloads the pinned
SDL 3.4.10 source if an SDL3 package is not installed, plus the pinned recomp-ui
launcher. Setup also needs network access to fetch the pinned SNESRecomp
revision. The framework is pinned to
`147b55e252dcb3e7680a99c7c2f50e7183891844`.

Place the USA ROM at the project root as `Kirby's Dream Course (USA).sfc`, or
pass its path to setup with `-Rom`. In PowerShell, from the repository root:

```powershell
./tools/setup.ps1
./tools/play.ps1
```

Setup finds a native Windows CMake on its own and ignores an MSYS build that
shadows it on PATH. To override that choice, or to specify a ROM or an existing
SDL3 source tree:

```powershell
./tools/setup.ps1 -Rom 'C:/path/to/your-game.sfc' -CMake 'C:/path/to/cmake.exe' -SdlSource 'C:/path/to/SDL3'
./tools/play.ps1 -Rom 'C:/path/to/your-game.sfc'
```

Setup creates `local/guarded-framework`, `local/guarded` and
`local/guarded-build`. Run it again to regenerate the game code and replace the
executable in `local/guarded-build`; each run resets and cleans
`local/guarded-framework` to the pinned revision, then reapplies its patches.
Keep custom files and edits out of that generated checkout. Existing saves and
settings beside the executable are retained. Generated files remain in ignored
local directories. The play script sets the timing options and opens the
graphical launcher; use `-Fallback` to select the interpreter, or `-NoLauncher`
to start directly. `-Frames` runs skip the startup launcher.

The same recipe builds on Linux with `tools/setup.py`; see
[Linux support](docs/linux.md) for packages, commands and the full release
command.

The included ROM-free input and comparison tests can be run with
`python -m unittest discover -s tests -p 'test_*.py' -v`. The headless and
reference-capture tools support locally stored input recordings; keep recordings
and captures out of the repository.

To verify a change in the running desktop game, use the
[gameplay scenario runner](docs/gameplay-verification.md) for scripted controller
input, state checks and screenshots. For source-built SPC/DSP differential tests
and the optional APU queue-boundary experiment, see
[APU timing and audio checks](docs/apu-accuracy.md).

### Start directly on a hole

After building, use the developer shortcut to skip the menus:

```powershell
./tools/play.ps1 -DevHole normal:3:7
./tools/play.ps1 -DevHole extra:8:8
./tools/play.ps1 -DevHole multi:2:4
./tools/play.ps1 -DevHole multi-extra:4:8
./tools/play.ps1 -DevHole demo:2
./tools/play.ps1 -DevHole map:160
```

Course and hole numbers start at 1. `demo:1` through `demo:4` select the
attract-mode holes with human controls. `map:0` through `map:255` expose every
ROM map-table slot, including unused and shared data; add `-DevTwoPlayer` to
play a raw slot with two players. Some unused slots contain incomplete or
placeholder layouts. Use `-DevHoleList` for syntax and `-Fallback` for
interpreter testing. **Ctrl+R** restarts on the selected hole. See
[developer starts](docs/dev-start.md) for raw-slot ranges, executable arguments,
headless captures and validation limits.

The [hole ID reference](docs/hole-ids.md) maps all 256 slots to their known
courses and explains how to generate a local screenshot gallery from your ROM.

### Release builds

Maintainers use the `Build & Release` workflow and the repository's release
skill. The workflow fetches build inputs from a private companion repository via
`ROM_ASSETS_REPO` and `ROM_ASSETS_PAT`, verifies the ROM hash, generates and
compiles on each platform's runner, and uploads the desktop archives and Android APK.
See [release setup](docs/release.md) for configuration, dry runs and validation.

## Known limits

- Only the headerless USA and Japanese images listed above run; other regions
  and revisions are not supported.
- Some minor startup/gameplay state and audio differences against the pinned
  Snes9x reference remain.
- Save-state compatibility across builds is not yet guaranteed.
- Native blocks fall back to the interpreter when they cannot safely execute,
  so parts of a scene can run slower than recompiled code.
- Widescreen coverage of every object and effect is unqualified.
- Extra courses need a player-supplied IPS pack, and HD textures need a
  player-supplied pack on Windows and Linux; Android's HD pack picker is
  deferred.
- Windows x64, Linux x64 (Ubuntu 24.04 or newer, SteamOS) and Android arm64 are
  the documented release targets. No macOS release or support claim is
  documented.
- This is a full release build: single-player, two-player, hole practice and
  1P vs CPU are playable in native and interpreter-fallback modes, with the
  remaining limits and unverified paths documented here and in
  [compatibility and evidence](docs/compatibility.md).

A problem may depend on the graphics driver, controller, save format or
platform. See [compatibility and evidence](docs/compatibility.md) and the
repository issues for verified coverage and open items. For performance
measurements, see [guest runtime profiling](docs/guest-performance.md) for
interpreter/AOT numbers, the bridge diagnostic cache and the repeatable
profiling tools.

## Special thanks

Thanks to [SNESRecomp](https://github.com/RetroPortingToolKit/snesrecomp) and
[recomp-ui](https://github.com/RetroPortingToolKit/recomp-ui) by the
RetroPortingToolKit, to [snesrev](https://github.com/snesrev) whose
reverse-engineered ports provide the C hardware core this runner builds on, to
the Snes9x team for the pinned reference used in differential tests, to Devin
Acker for [KDCEditor](https://github.com/devinacker/kdceditor), whose metatile
definitions the hole editor adapts, and to the authors of Grump's Dream Course
and the surrounding ROM-hacking tools that make the extra courses possible.
Individual licenses and file-level provenance are recorded in
[THIRD_PARTY_ATTRIBUTION.md](THIRD_PARTY_ATTRIBUTION.md).

## Legal

This repository does not contain the original game ROM, extracted assets or
generated game source. SNESRecomp and derived runtime work are subject to the
[PolyForm Noncommercial license](LICENSE); third-party notices are in
[THIRD_PARTY_ATTRIBUTION.md](THIRD_PARTY_ATTRIBUTION.md), and SDL's license is in
[LICENSE.SDL3.txt](LICENSE.SDL3.txt). Game content is owned by its respective
rights holders and is not supplied by this project.
