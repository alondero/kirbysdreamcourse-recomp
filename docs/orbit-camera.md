# Playable orbit camera

The orbit camera rebuilds the course as a height mesh and draws the
original characters, enemies, aiming guide, shadows and effects at world
anchors. Shot physics and SNES input remain unchanged. This is a separate
presentation renderer, not a rotation of the finished framebuffer.

## Controls

**Orbit camera** is enabled by default on the launcher's **Mods** page.
The original renderer remains active until camera input is used on a hole.

| Input | Action |
| --- | --- |
| Player one's right stick left/right | Orbit |
| Right stick up/down | Zoom in/out, or tilt while the left trigger is held (`right_stick` swaps them) |
| Right-stick click (R3) | Glide back to the original view |
| Left-stick click (L3) | Plan view of the hole, and back |
| Keypad 4/6, 8/2, 9/3, 5, 7 | Orbit, zoom, tilt, original view, plan view |
| Right-button drag | Orbit and tilt ([modern aiming](modern-aiming.md)); double click for the original view |
| Two fingers on a touch screen | Orbit, tilt and pinch to zoom |

The pitch goes from 18 to 85 degrees above the horizon; the original view is at 30. A tilt
is stored as the difference from the original pitch, so at the original pitch every
projected point is exactly the one of the original projection. The plan view is at 80
degrees. Moves are critically damped springs: they never overshoot, and a hand on the
camera takes over at once.

**Perspective** (`camera_perspective`) draws the course through a lens with a vertical
field of view of 25 to 40 degrees. The middle of the picture keeps its scale. Terrain,
sprites, ground marks, the shot guide and what a mouse points at all use the same
projection. It needs HD textures on OpenGL; the CPU renderer keeps the parallel
projection. **Lean in at the cup** (`camera_follows_shot`) comes up to 1.4 times closer and
lower while a slow ball is within 2.5 cells of the open cup, and returns after the shot. Where a
wall or a hill would then hide the ball, it rises instead until the ball is in sight.

When a warp carries the ball away the view glides after it instead of cutting. A star brings Kirby to
the tee, and at the end of a hole the view follows the star up by a little and stays with the course,
however it was turned. While the game fades, this view fades too.

When the last foe turns into the cup, the original scrolls there and back while the ball waits. This view
makes the same visit: its pivot leaves the ball for the cup and its height, as far as the game's own camera
has got, and however it is turned, leaned or zoomed the cup ends in the middle (`CupVisitStep`).

The shared camera uses player one's configured gamepad seat, including in
two-player games. Guest bindings take precedence over R3 and keypad shortcuts.
Camera input is suspended while paused, unfocused, in the launcher or during
speculative frames. The option is saved beside the executable in
`kdc-settings.ini` (`orbit_camera`). Disabling it restores the original renderer.

Full stick deflection turns 90 degrees per second. Zoom changes exponentially
at one octave per second, bounded to 0.25x through 4x, with a 20% radial
deadzone. Rotation and zoom pivot on the ground beneath the active player's
ball. The pivot height eases to the terrain under the ball (0.1 s time
constant) rather than following the ball through the air, so bounces do not
shake the course. When the ball's anchor would come within 8 pixels of the
bottom edge, or within 8 pixels plus a 16-pixel sprite (scaled by zoom) of
the top, the view shifts vertically just enough to keep it in frame: mainly a
high ball when zoomed in, and the player at the top of the original framing at
4x. Nearer terrain or scenery can still hide the player (see
[Limits](#limits)). While aiming, the original camera frames
the player off center; that look-ahead is kept at the original angle, is not
magnified when zooming in, shrinks with the course when zooming out, and fades
out by a quarter turn, from where the player is centered. At 1x and the
original angle the framing is exactly the native view. Reset, timeline restoration,
leaving a hole and changing maps clear the camera. Fades and mosaic transitions
temporarily use the native renderer.

The original **Y + D-pad/left stick** course pan remains available at every
orbit angle and zoom level, including with high refresh presentation enabled
and no orbit input. Manual pan is separate from automatic look-ahead and may
move Kirby off screen to inspect the rest of the hole. Releasing Y follows
the game's normal return to the aiming view.

## Implementation and evidence

The supported headerless 1 MiB USA ROM has SHA-256
`0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b`.
All addresses below refer to that image. Evidence comes from its local
disassembly using the pinned framework's decoder and deterministic captures.
REA engines were unavailable; these are not REA evidence IDs. The framework
remains pinned to `147b55e252dcb3e7680a99c7c2f50e7183891844`.

`course_camera.c` owns camera math; `course_camera_host.c` connects live input
and deterministic camera playback. The additive framework patch exposes raw
right-stick state for the configured seat without changing guest buttons.
`course_geometry.c` reads collision data, and `course_orbit.c` rasterizes
terrain and billboards with a depth buffer. `course_sprites.c` observes original
draw producers and retains their world anchors through the OAM frame latch.
These modules do not write guest RAM or replace collision/physics.

The original pan is handled at `$81:A6E7–A768` and `$81:B9A2`. `$6AAE`
marks manual view and its return until recentering finishes. `$6AAA/$6AAC`
retain the follow target; `$81:BA8A` moves `$38AC/$38AE` towards
`(target_x - 128, target_y + 112)`. The vertical coordinate there runs
opposite to PPU scroll. `course_orbit.c` separates the displacement from
that target, preserving live raster scroll when WRAM stages the next frame.
Only automatic look-ahead fades with yaw, and keeping Kirby on screen is
suspended until manual view has returned. Previously, that constraint
limited vertical pan even at the original angle, and fading the whole offset
removed pan after a quarter turn.

The collision loader at `$82:B1CA` fills planes with capacity `$800` cells:

| WRAM | Meaning |
| --- | --- |
| `$8B92/$8B94` | Grid width/height |
| `$6B90` | Shape: zero is void, 1-27 are supported |
| `$7390` | Base elevation index |
| `$7B90` | Directional collision flags in the low nibble. The mesh does not read them. |
| `$8390` | Live dispatch/object data |
| `$8B9C/$8B9E` | Original projected-map origin |

See [USA course collision planes](course-planes.md) for the edge experiment,
loader bounds and read-only inspector.

ROM slope selectors at `$81:9D81`, diagonal tables at `$81:9569/$81:9629`
and elevation tables at `$88:8000/$88:80C8` produce four triangles per cell
meeting at its center. Four corners alone do not represent every shape.
The geometry smooths the original fixed-point quantization. Coordinates use
cell units and upward elevation steps:

```
screen_x = origin_x + 32 * (x + y)
screen_y = origin_y + 16 * (x - y - z)
```

Top surfaces and originally visible cliffs sample the runtime BG1/BG2 map,
VRAM and palette. Newly visible cliff backs repeat the live cliff strip: no
back-face artwork has been identified. Outer and
void-facing walls end at elevation zero, the depth the native artwork shows
on hole 1-1 (the only hole measured).
The clean BG3 scenery map at `$DADC` supplies the background. Outside the
native field it is reflected at whole-tile boundaries with the same
`KdcReflectedColumn` rule as the [widescreen](widescreen.md) renderer, so
zooming or turning never exposes the raw 256-pixel wrap. Changed HUD spans are
copied from the native frame to retain color math and portrait composition.
Below 1x, terrain and sprite texels are averaged over each pixel's footprint
(up to 4x4 samples) instead of point sampled, which removes checkerboard and
sprite shimmer when zoomed out. When one output pixel is smaller than a
source pixel (HD textures, or zoomed in), terrain is drawn from the 4x
enlarged terrain image and blended between neighbouring texels, so rotated
checker edges stay straight instead of showing the texture grid's teeth.
The terrain and scenery images are maintained incrementally by
`src/course_terrain.c`; see [HD textures](hd-textures.md#orbit-terrain-texture-2026-11-11).

Sprite anchors use observed projector output at `$81:A5CC`, verified entity
registry/task identity and dedicated producer hooks. Original OBJ graphics,
animation and palettes are retained. Bodies are billboards
standing on their anchors; rows the original image draws below the anchor
(shadow pieces drawn with an enemy body, feet) lie on a flat
plane at the anchor's height in front of it instead of being buried in the
terrain; terrain rising towards the camera can still cover them. Anchors within a quarter step below the mesh
rest on it, absorbing fixed-point height quantization. A flat billboard would
otherwise be sliced by a wall plane even when its anchor is on the camera side
of that wall. Bodies therefore use a bounded four-depth-unit foreground
tolerance: half the minimum sprite width and half an elevation step. Because
the tolerance is identical for every body, co-located pieces of different
sizes still resolve by OBJ order. Ground sprites (the
tee, separate ball shadows and guide marks) are projected onto the visible terrain as a decal:
each pixel is unprojected to the course and mapped back through the native
projection, so it turns with the course and follows slopes. Inherently 2D
particles retain their original motion relative to the spawning actor's
world anchor.

Kirby's normal ball and the three active parasol stages select camera-relative
directional artwork from the supplied ROM. `course_sprite_view.c` reads the
bounded raw DMA records queued by `$80:8696`, verifies their source bytes
against latched VRAM, and selects the corresponding direction while preserving
the normal ball's animation phase. It supplies immutable ROM tile offsets to
the renderer; it never uploads replacement graphics into guest VRAM. The
normal tables are `$87:AB5E/$C9CB`; parasol tables are
`$85:B3BC/$B3CC`, `$B54D/$B56D`, and `$B6A1/$B6B1` for the two players.
Camera yaw is subtracted from the game's 16-direction index. Mirroring and
the parasol's signed attachment offsets change together with the artwork.

Fireball, wheel, hi-jump and the matching get-up poses use the same method.
`KdcApplySpriteView` recovers the direction on screen from the resident image
and the OBJ mirror bit, choosing the one nearest the captured direction when
several share an image, then subtracts the camera yaw. The UFO's rider has all
its directions resident, so only its tile and flip change. In that pose
`$D75A` holds half the 16-direction heading (`$82:CCF6`), an index into an
eight-entry table; other values keep the original artwork. An image that
matches no known record keeps the original artwork.
`$87:AB24` uploads the normal ball's `$D75E` image and stores its `$D75A`
mirror flag. While aiming, the shot code copies the aim `$D9DE` into both
(`$82:C98C`) and later clears them (`$82:CAAD`, `$82:CB3E`), so the pair
captured with the draw request can be stale. Pairs of directions share one
of five images, and the mirror flags (`$87:AB4E/$C9BB`) separate the eight
resulting views. A cleared 0/0 capture is therefore not authoritative while
aiming: when the aim is 1, direction 0 shares its image and mirror flag, so
VRAM cannot reject it. The renderer considers only the views that VRAM and
the OBJ horizontal-flip bit show. Among them it prefers the active player's
aim `$D9DE` (paired with `$180B`, as the shot code does), then the captured
direction (which keeps its own facing), and otherwise the lower direction.
Without an aim (the other player), a capture whose image is resident and
whose facing's flag matches is kept exactly. The game uploads a new aim's
image a few frames after the aim settles; until then the aim is not among
the resident views and the previous image is kept, as in the native view.

The held-object queue caller at `$81:A0B6` uses `$6A9C/$6AA0/$6AA4` rather
than the ball's projected origin. Its verified parasol draws now retain the
ball anchor and their separate local displacement. View metadata is captured
with the draw request and latched with OAM; selection happens after camera
interpolation. The final parasol stage freezes its native displacement, so
that stage recovers its original facing from the saved offset pair and its
graphics direction from the latched tiles instead of following live direction
RAM. Unsupported or mismatched graphics retain the original artwork.

The settled cup interior and rim are also ground decals. The converted
type-49 enemy's animation zero and the separate type-4A task's animation one
use tables `$89:CBCB/$CBD5/$CBDF`, selected at `$85:91F3` and `$84:D2C3`.
Their shared registry anchor is the cell center. Projecting the whole cup
onto the floor keeps its back rim from standing above Kirby when he first
touches it; the ball still undergoes terrain depth testing as it sinks.
Other actors and animation frames retain their original classification.

The goal star above the open cup has no course position of its own.
`$84:D74E` copies the screen origin of the cup task `$69FE`, and the star
then rises and bobs in screen pixels. `$84:D91B` adds a short-lived twin
while it rises. Both are types `$61/$62`, drawn through `$80:E96C` with
layouts `$89:C885/$C895`. They are anchored to the cell center of registry
entry `$6A0A` (kind 8, owned by `$69FE`), and their pixel motion is kept as
displacement above it. A projection-cache match by screen origin is
coincidental for these tasks: before this anchor, the star followed
unrelated course points as the camera turned.

The original game has no geometric depth test. It combines sprite enqueue
ordering with per-request OBJ priority overrides: `$82:F4FD` classifies each
ball against the collision heights and records its state in `$D96A/$D96C`,
while the sprite expander at `$80:8D90-$80:8DA9` accepts a priority override
and applies it at `$80:8E5F-$80:8E69`. `$A3B2` is a dynamic WRAM table indexed
by the ball's diagonal cell sum. Negative words mean no occlusion record;
otherwise they point to a count byte followed by five-byte records. Record
bytes 0/1 delimit the U-cell range, byte 2 is the candidate visibility state,
and byte 3 selects the collision-height cell to compare with the ball. If the
ball is above that height the state becomes 3; otherwise the table state is
kept. Thus the original mechanism is hardware priority and sprite ordering,
not intersection with a volumetric wall.

The original game also masks sprites with Mode 1 OBJ priority: priority 0/1
pieces lie behind every opaque BG1/BG2 pixel, priority 2 behind
high-priority tiles and priority 3 in front. The cup's interior pieces
(priority 0) only show through the hole cut into the floor tiles. The orbit
renderer applies the same test at each texel's native screen position before
depth testing, so these masks follow the artwork at any angle. Equal depths
are compared at depth-buffer precision so original OBJ order decides ties.

Two kinds of mask exist, and only one belongs to the artwork. The cup's
priority-0 pieces and ground decals are cut by the floor tiles themselves, so
their mask turns with the course. A mask that stands for scenery *in front of
the original camera* is wrong once the view turns: `$82:F4FD` gives the ball
class 1 or 2 in `$D96A` behind a tall wall or tree, and the old renderer kept
that wall's outline cut out of the ball at every angle. `KeepsNativeMask` in
`course_orbit.c` now keeps the mask at the original angle, for decals and
priority 0, for priority 1 on anything but a ball, and for any piece more than
0.125 below its floor (a ball sinking into the cup). Everything else is hidden
by scene depth alone after turning, and the player checker still marks a
hidden ball. The CPU and OpenGL renderers share the decision.

| Object | U low/high | V low/high | Z low/high |
| --- | --- | --- | --- |
| Player ball | `$D8AA/$D8AE` | `$D8B2/$D8B6` | `$D8BA/$D8BE` |
| Flight guide | `$B746/$BB46` | `$BF46/$C346` | `$C746/$CB46` |
| Landing markers | `$6B0C/$6B12` | `$6B18/$6B1E` | `$6B24/$6B2A` |

Ball offsets are 0/2 for the players; sample arrays use even offsets. Guide
ground heights are `$CF46/$D346`. Guide hooks are `$81:AEFC/$AF2D/$AF58`;
marker hooks are `$81:AE70/$AEA1`. The entity registry starts at `$B4B8`
(kind), `$B4F8` (task), `$B538/$B578` (U/V), `$B5B8/$B5F8` (Z) and
`$B638/$B678` (projected position). Generic task fields are reused and are
not universally interpreted as physical coordinates.

Task allocation clears sidecars; clone/spawn hooks preserve attachment
anchors. Type BE radial particles retain the frozen ball anchor, while type
5D rewards retain the verified enemy parent. Recovery after a host metadata
reset uses validated live task fields. HUD/scorecard producers remain fixed
on screen. Observation hooks are in source recompilation configuration and
interpreter registration; generated source is never edited.

## Validation

Run the ROM-free suite with:

```
python -m unittest discover -s tests -p 'test_*.py' -v
```

Set `SNESRECOMP_ROOT` to a prepared patched framework and `RECOMP_UI_ROOT` to
the pinned launcher source when using non-default build directories.
`KDC_TEST_CAMERA=1` enables the ROM-backed camera replay; use
`KDC_CAMERA_EXECUTABLE` to select the executable. On Windows/Ninja,
`KDC_TEST_SDL_CAMERA=1` enables the real SDL virtual-controller test; set
`KDC_CAMERA_BUILD` for a non-default build directory.

Fixtures cover projection, zoom/deadzone/reset, geometry branches, sprite
anchors and task recovery, terrain occlusion, ground/body ordering, HUD,
widescreen/pitch bounds, high-elevation initialization, transition fallback
and read-only RAM/PPU behavior. SDL tests cover seat selection, axis input,
R3 conflicts, guest-input isolation, focus/pause/modal gating and disconnect.

Local Windows validation on 2026-11-05:

- Release configuration and build passed. The full suite ran 60 tests,
  including the enabled ROM replay and SDL integration checks; six unrelated
  optional checks were skipped. All 52 setup patches applied in order to a
  clean checkout of the pinned framework.
- Camera-off output matched the original executable's frame and RAM capture.
- A 900-frame shot replay compared native and interpreter camera rendering,
  RAM and exact return to native pixels after reset.
- A 1,200-frame moving-camera shot replay matched all 610 sampled RAM frames;
  99 post-reset images matched the native renderer.
- A 13,200-frame original-menu replay completed hole one and entered hole
  two (map change at frame 12067). All 1,400 sampled RAM frames matched the
  camera-off run, as did all 200 post-reset images. First RAM divergence: none.
- A 6,600-frame replay exercising radial particles and reward effects matched
  all 1,000 sampled RAM frames, with no unresolved sprite anchors in that
  sampled gameplay interval. First RAM divergence: none.
- Elevated and sloped holes were inspected in normal, extra and multiplayer
  modes, including normal 8:8. Original sprites and guides remain present.
- Focus, sinking and zoomed-out fixes (same date): renderer fixtures cover
  4x focus, zoom-out centering, quarter-turn centering, pivot height tracking,
  feet and the ground plane below anchors, decal orientation and ordering,
  a high ball kept in frame at 4x, wall height, reflected scenery margins,
  OBJ priorities 0-3 over low- and high-priority tiles at two angles, and
  zoomed-out terrain, sprite and decal filtering. The full suite ran 60 tests with the
  ROM replay and SDL checks enabled; seven unrelated optional checks were
  skipped. In 342-column captures, Kirby stayed on screen at 4x on hole 1-1
  (previously off screen). Sampled upright sprite pixels hidden by terrain fell
  from 16.0% to 6.7% across all 64 normal holes at 135 degrees; the inspected
  remainder were covered by nearer terrain or scenery. The cup ring was complete at 90 and -60 degrees in the
  hole-completion recording. These are presentation-only changes: guest
  RAM is unchanged (the shot replay above still matches), and no reference
  emulator can render this view, so there is no reference divergence to
  report. The in-frame clamp moved the resting 4x view of hole 1-1 down by
  about 7 pixels; zoomed-out and turned captures were unchanged. Untested
  paths: a real lofted shot while zoomed in (fixture only), the second
  player's focus, the ball over the void,
  rows below anchors on slopes, decals beside nearer walls at a similar
  height, and HUD rows with panels at both edges.

Cup-contact follow-up on 2026-11-07: a synthetic back-rim overlap regression
fails with the old billboard classification at all four quarter turns and
passes with the cup decal classification. Producer fixtures cover the three
cup tables and reject unrelated animation frames. Hole 1-1 replays at 90 and
180 degrees each matched all 401 sampled native-view RAM frames (11000-11400);
first RAM divergence: none. Contact, partial sinking and disappearance into
the cup were inspected in the captures. Other holes and cup variants have
fixture coverage only; no new reference-emulator comparison was performed.
This follow-up used the private recording with SHA-256
`2417ae3864042c578a03b144373dca4f56cae65691073e016ec0060c5d05c248`.

Directional-artwork follow-up on 2026-11-07: synthetic tests cover animation
phase preservation, both players, all three parasol stages, frozen final-stage
facing, attachment anchoring and ordering, and rejection of mismatched graphics
or an inactive OBJ page. Renderer fixtures exercise the replacement texels and
resident canopy tiles through the actual compositor. Normal-ball captures at
0, 90 and 180 degrees preserve sampled RAM exactly; camera-off pixels match
the original executable, and the turned views select different artwork.
The 900-frame camera/shot test passes native/interpreter RAM and image parity
and exact reset-to-native pixels. The 60/120/144/240 Hz synthetic probe reports
zero guest changes and identical simulation-image hashes at every rate.
Separate parasol replays cover the upright, tilted and final sideways stages:
each matches 70 native-view RAM frames (930-999), with no first divergence,
and all nine post-reset images (991-999) are byte-identical to native output.
Turned captures show the canopy moving with the selected view, including the
tilted canopy crossing to the other side of Kirby. These are controlled
fixtures: possession is granted privately through script `forcepoke` at frame
600, followed by ordinary shot and activation inputs. The sideways stage then
occurs naturally; the upright and tilted stages use a one-time stage override
at frame 965. They do not establish a natural airborne parasol playthrough.

Windows Release builds pass. The full suite ran 66 tests: 57 passed, eight
optional tests were skipped, and the HD-tile `stats.replaced_pixels == 0`
assertion failed. The same assertion fails in the unchanged main checkout
with the same local patched framework; this change does not modify that
fixture or PPU implementation. The changed renderer fixtures were rerun and
pass with warnings treated as errors.

Review integration on 2026-11-07 rebased these changes onto `9ddd8ef`
(native checkerboard rendering). Both source modules are linked in the game,
renderer fixtures and presentation probe; checker-cache generation advances
before background rendering while sprite orientation remains after camera
interpolation. A combined fixture checks directional artwork with checker
reconstruction enabled and with unchanged checker entries reused on the next
draw. The bounded attachment scratch buffer remains full-sized to preserve
within-group OBJ order without imposing a smaller recovered-piece limit.

Validation used an isolated checkout of the same pinned framework with all
56 patches from the updated `tools/setup.py` profile. Windows Release build
passed, and the consolidated suite passed all 60 enabled tests (68 total,
eight optional skips), including the ROM-backed camera replay. First sampled
RAM divergence: none; reset images match native output. The earlier local
HD-tile assertion failure is absent with this matching framework profile.
The strict-warning checker, sprite-view and three orbit-renderer tests pass;
the 60/120/144/240 Hz probe reports zero guest changes and the same simulation
image hash at every rate. Runtime/platform coverage limits below still apply.

Aim-direction follow-up on 2026-11-11: once the aim was turned, Kirby kept
the original artwork at every camera angle. On hole 1-1, holding left or
right from frame 560 moved `$D9DE` through 0-3 and 12-15, and VRAM held the
matching images (directions 2/3 and 14/15). `$D75E/$D75A` read 0 at the draw
request and at presentation, so selection was rejected on every sampled
present after the turn. Synthetic fixtures with the documented shared-image
layout, for both players, fail with the old selection: a stale capture is
rejected, and an aim at 12 keeps the stale 0 because both use the same
image. They pass with the recovery, as does the aim tie-break within a
pair. With the change, every sampled present after the turn selects
camera-relative artwork at 90 and 180 degrees, and aim 14 is recovered
exactly. With the aim to the right in the native view, Kirby faces the
camera at 90 degrees and shows the mirrored side view at 180 degrees. With
the aim towards the camera, he faces left at 90 degrees and away at 180.
During the shot itself, the rolling ball's graphics match no direction; it
keeps the original artwork, as before. Windows Release build passed. The
full suite ran 74 tests with the ROM replay, SDL and HD runtime checks
enabled: all passed, with six unrelated optional checks skipped. The
camera replay's sampled RAM (frames 790-899) matches native: first RAM
divergence: none. The 60/120/144/240 Hz probe reports zero guest changes
and the same simulation image hash at every rate. Untested: the second
player's aim at runtime (fixture only), and parasol stages while aiming.

Review follow-up (same date): the first version kept the cleared 0 when the
aim was 1, because both share image 0 and mirror flag 0. Kirby then turned
from direction 0, one sixteenth off, which is a different view at some
angles. A sweep of all 16 aims with the 0/0 capture, at a sixteenth and a
quarter turn for both players, failed only for aim 1 at a sixteenth turn.
It passes now that the aim is preferred over the capture. In runtime
traces covering both aim turns, a shot, the roll and the next aim, aim 1
is now shown as 1. Every capture that the aim could override was the
cleared 0, never a real non-zero `$D75E`. While a new aim's image is still
being uploaded, the resident view is kept, as before.

Enemy-anchor follow-up on 2026-11-11: extra multiplayer Kracko hole 1
(`--dev-hole multi-extra:3:1`, map 208) contains two Krackos and two Gordos.
At frame 599, the old observer left 42 sprite pieces unresolved, including
Kracko's body, shadow and lightning. Rotating kept those pieces in native
screen space. The specialized `$84:E217` drawer bypasses the generic enemy
animator and uses the registry's projected origin plus `(32,-1)`; its verified
registry task now supplies the cell-center world anchor. The cloud variants
use the same contract. Bodies remain billboards, while their separate
bucket-8 shadows follow the terrain.

Gordo's `$84:DF2F` drawer projects fractional coordinates from
`$581C/$589C`, `$591C/$599C` and `$5A1C/$5A9C`. It updates registry projected
XY but retains the original integer map cell. Both body and shadow now use
those live coordinates after validating task identity and projected origin,
instead of depending on a matching projector-cache entry. Lightning task 54
and spark tasks 55-5B recover their cloud parent through `$579C`, as written
by `$84:E5CF` and the `$84:E6xx` creators. These observers only read guest
state; no new interpreter or generated-code hooks are needed.

Windows Release build and all 64 enabled tests in the 75-test suite pass
(11 optional skips). The two ROM-backed camera tests also pass separately.
The new HD-enabled map-208 shot replay turns through 360 degrees, zooms and
resets: no unresolved sprites occur at frames 500-799; native/interpreter
enemy pieces agree; all 30 sampled RAM frames (790-819) match the camera-off
run, and all 19 post-reset images (801-819) match native output exactly.
First sampled RAM divergence: none. The existing 900-frame hole-1 shot test
also passes its 110-frame RAM/image comparison and reset checks. Synthetic
fixtures cover fractional movement, conflicting projection-cache entries,
metadata reset, invalid/reused task identities, lightning and spark recovery.
The changed observer module compiles with `-Wall -Wextra -Werror`.

Before/after HD captures at 90 degrees and 0.25x zoom show both Krackos
appearing at their course positions; Gordo shadows now lie on the floor.
Captures at 90/270 degrees and 0.5x were also inspected. No new reference
emulator comparison was performed because this is a host presentation view.
Runtime save/load during these effects, every enemy variant/map and Linux
rendering remain untested. Run the new replay with `KDC_TEST_CAMERA=1` and
`KDC_CAMERA_EXECUTABLE` pointing to the built executable:

```
python -m unittest discover -s tests -p test_course_camera_runtime.py -k kracko -v
```

Recordings, captures, private generated source and ROM-derived images stay in
ignored `local/`. The hole-completion recording SHA-256 is
`537d4c7c310d82ca3353d35fe78442698107b56f51d004d94242e962ac6d18fa`;
its initial zero-filled 8192-byte SRAM SHA-256 is
`9f1dcbc35c350d6027f98be0f5c8b43b42ca52b7604459c0c42be3aa88913d47`.

Spin-HUD follow-up on 2026-11-15: holding B hides the conditions portraits,
which disables HUD relocation. The native-layout fallback restored the
complete horizontal span between changed BG3 tiles. In versus mode, the
star counters at opposite edges therefore copied the native course between
them over the orbit view. Above the status panel, that fallback now restores
only opaque pixels in changed BG3 tiles. The lower panel retains its native
backing and portrait composition. This cause requires the versus counters;
the one-player spin replay did not exhibit it.

A synthetic regression through the actual compositor fails before the fix
and passes afterward. It covers both counters, the course between them,
transparent glyph pixels, 256/342-column views, 1x/4x output, HUD relocation
on/off, nonzero scroll and lower-panel backing. The three strict-warning
orbit fixtures, HUD fixture and four course-view tests pass, as does the
Windows Release build. The 900-frame camera/shot replay also passes its
110-frame native/interpreter RAM and image comparison and exact camera-reset
checks; first sampled RAM divergence: none.
One-player and versus held-B captures at frame 650
retain identical guest RAM and pixels against the previous executable;
these runtime captures do not contain earned star counters, so the specific
strip is verified by the synthetic regression. No new reference-emulator
comparison was performed for this host-only view. A CPU-match replay with
earned counters, other maps and Linux remain untested.

Run the focused regression with the patched framework available:
`python -m unittest discover -s tests -p test_course_orbit_render.py -k original -v`.

### Original course pan, 2026-11-16

The renderer regression fails against the unchanged renderer and passes with
the fix. It covers four cardinal pan directions at four quarter turns,
0.5x/1x/2x zoom, pending WRAM ahead of live raster scroll, and vertical pan
far enough to leave Kirby off screen. The high refresh fixture also checks
intermediate pan and return frames, including HD output. Run both with
`python -m unittest discover -s tests -p test_course_orbit_render.py -v`.

Real-ROM Windows replays start normal holes 4-7 and 4-8 directly, wait 700
frames, then hold Y+right for 40 frames, Y+left for 80, Y+up for 80, and
Y+down for 160, with one idle frame between holds. They run through frame
1219 with high refresh composition enabled. Before/after full WRAM matches
on all 521 sampled frames per hole (699–1219); first gameplay-state
divergence: none in that interval. The first changed presentation is frame
825 on 4-7 and 840 on 4-8. After recentering, images match again. A rotated,
zoomed 4-7 replay has identical WRAM; a 4-8 interpreter-fallback replay has
identical WRAM and images to native dispatch. The two existing shot/enemy
camera runtime tests also pass.

The pinned Snes9x 1.63 core identified above was run twice per hole from
zero SRAM/WRAM, using the existing menu recording through course selection.
A local diagnostic sets the course/hole selection words at reference frame
1900 before loading the hole; it does not patch the ROM. The same pan inputs
begin at reference frame 3201. Aligning that first input with host frame 700,
all 520 corresponding samples match for camera scroll `$86/$88`, follow
target `$6AAA/$6AAC`, manual/return flag `$6AAE`, and return-complete flag
`$6AB0`. Both reference runs reproduce full frame hashes and WRAM captures.
First divergence in those selected camera observations: none. Full host vs
reference WRAM/image equality is not claimed; the existing startup and
gameplay differences remain. Captures and diagnostic scripts stay in ignored
`local/`. Physical controllers, two-player panning and Linux/Steam Deck
remain untested for this fix.

### Ability artwork and scenery masks (issue #225)

ROM-free fixtures cover every direction and quarter turn of the new families
for both players, a capture one direction behind the resident image, unknown
images, and the mask rule before and after turning, below the floor and for
non-player pieces.

On normal 1:1 with the ability granted by a script poke, fireball, wheel and
hi-jump captures at 90 and 180 degrees change to the matching direction; the
UFO rider's change is subtle. A ball placed in a hidden cell shows only a
sliver at 180 degrees in the old build and is whole in the new one.

For each of the four abilities, frames 620-999 of guest WRAM and the final
SRAM match the previous build with orbit at 180 degrees, with a 32:9 view, and
with both off; with both off the images match too. Generated-bounce and
interpreter-fallback runs give the same images and WRAM. The opt-in
`test_course_camera_runtime.py` passes.

Follow-up on the real ROM: player two's fireball, wheel and hi-jump tables
match player one's in all 16 directions, differing only in the VRAM page, and
the UFO's eight-entry tables are equal. Player two's four abilities were
captured in a versus game at 0, 90 and 180 degrees; the wheel shows the turn
most clearly. With HD textures on, the OpenGL compositor (confirmed active in
the log, Mesa software rendering) and the CPU compositor presented identical
frames for the ball behind a wall at 90 and 180 degrees, where the old build
differs, and for player two's wheel at 90 degrees. In `solo-finale`, with the
camera turned just before the ball drops into the real cup of normal 1:8,
frames 7046-7074 are identical in both compositors and in the old build. At 90
degrees the ball is seen sinking behind the rim; at 180 degrees terrain hides
the cup and only the hidden-player cue shows.

## Limits

The original game provides only projected
terrain artwork. The orbit mesh is also rasterized once in that original
projection, giving each native terrain texel the depth of its visible owner.
Top faces reject texels owned by a nearer original surface, so rotating no
longer carries foreground cliff or floor art onto newly exposed terrain behind
it. The hidden detail is still unrecoverable: rejected samples use the face's
reconstructed colour. A square the original view never
shows takes the plain colour of the nearest visible square of the same checker
parity. Its centre in the original image belongs to whatever covers it, usually
a cliff.

A visible cliff shows the original pixels the mesh says are its own. Every
other wall sample, including the newly exposed backs, repeats the live wall
strip the original map composer uses. The left- and right-facing strips are
separate images, so a face never mixes the light and the shaded artwork, and
the foot row lies against the lower edge where that edge is level. Checked
against the original art of ten holes (1-1, 1-5, 2-3, 3-3, 4-5, 5-3, 6-3, 7-4,
8-2 and 8-8), the strip matches 99% of foot pixels and 91-98% of all wall
pixels at zero phase offset. A thin sawtooth remains where a lit and a shaded
face meet at some angles. The ownership tolerance follows each surface's depth
slope: one fixed value rejected good texels on slopes and drew a hatch on
their pale squares. Characters
remain original 2D billboards, not newly
modeled characters.
Unknown sprite producers retain a conservative screen-space fallback.
Camera-relative artwork covers the normal ball, active parasol stages,
fireball, wheel, hi-jump, get-up poses and the UFO rider. The wheel's crash
pose is directional but not covered. Stone, needle, tornado, freeze and the
rolling and bouncing poses have no heading-based artwork in the ROM, so they
keep the original images. Detached closing effects also retain their original
artwork.

The [rolling artwork investigation](orbit-rolling-artwork.md) recovered the
two-frame state-14 slow-roll loop for both players, including a genuine P2
shot. This family shares direction-independent source art and retains its
native animation through the existing fallback. No directional remapping is
justified for it; other rolling/spin states remain unqualified.

Player-occlusion follow-up on 2026-12-05: verified ball and held-object pieces
(motion identities `0x100/0x102` and `0x300/0x302`) redraw as a brightened
output-pixel checker only where final terrain/body depth hides them. Ground
shadows and unverified sprites do not use the cue. ROM-free fixtures cover
visible rejection, all four hidden identities and an unverified negative
control, and compare CPU and OpenGL output. A 730-frame
developer-hole run on normal 1:3 rotated the camera 135 degrees; the OpenGL
and SDL/software captures at frame 715 were byte-identical 1024x896 images
showing Kirby's checker silhouette through the tree. The cue does not write
guest WRAM.

Tall scenery or terrain nearer the camera can still hide other objects (for
example the tree on hole 1-3 at 135 degrees). The player silhouette does not
make the occluder transparent or identify non-player objects.

Trees have no ground shadow to reproduce. An earlier version of this page said
the game draws one as background artwork. A survey of the floor under all 84
trees on the 64 normal holes found plain floor art at 76; the other eight
differ only by boundary rails or edge variants. The one dark contact edge is
part of the trunk sprite, which orbit draws at every angle. Ball, enemy and
item shadows are sprites and are drawn as ground decals. No shadow artwork was
invented for trees.

Every power, moving object, two-player turn and map combination has not been
played through. Save/load anchor recovery has fixture coverage, not a full
runtime save/load replay of every effect. Physical controller feel and this
renderer on Linux/Steam Deck remain untested. Except for the selected native
pan observations above, camera-specific checks use the unchanged host as
the baseline. Existing host/reference differences remain documented in
[compatibility](compatibility.md); camera-on parity does not resolve them.
