/* Game-owned presentation settings for the shared launcher's Mods page.
 * Keep the existing config.ini setting authoritative, including old installs.
 */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "character_archetypes.h"
#include "launcher_settings.h"
#include "course_effects.h"
#include "kdc_config.h"
#include "course_pack.h"
#include "game_audio.h"
#include "game_models.h"
#include "hd_pack.h"
#include "hd_textures.h"
#include "netplay_courses.h"
#include "rom_region.h"
#include "recomp_launcher.h"
#include "common/sha256.h"

#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <wchar.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

typedef struct {
    bool *widescreen;
    bool pending_widescreen;
    /* Edits stay here until the launcher commits them. */
    KdcSettings pending;
    const char *pack_error;
    bool pack_available, pack_selected;
    int pending_course_verified;
    char course_path_error[160];
    bool soundtrack_ok;
    char soundtrack_status[256];
    bool models_ok;
    char models_status[256];
    int pending_replays;
    const char *expected_rom_hash;
    const char *last_error;
} KdcLauncherSettingsState;

int KdcWidescreenAspect(void) { return KdcSettingsCurrent()->aspect; }
bool KdcOrbitEnabled(void) { return KdcSettingsCurrent()->orbit != 0; }
bool KdcHudEdges(void) { return KdcSettingsCurrent()->hud_edges != 0; }
bool KdcHighRefreshEnabled(void) { return KdcSettingsCurrent()->smooth != 0; }
int KdcPresentationFps(void) { return KdcSettingsCurrent()->fps; }
bool KdcHdTexturesEnabled(void) { return KdcSettingsCurrent()->hd_textures != 0; }
bool KdcFasterTransitionsEnabled(void) { return KdcSettingsCurrent()->faster_transitions != 0; }
bool KdcReplaysAutoRecordEnabled(void) { return KdcSettingsCurrent()->auto_record != 0; }
bool KdcReplaysPracticeGhostEnabled(void) { return KdcSettingsCurrent()->practice_ghost != 0; }

bool KdcExtraCoursesEnabled(void)
{
    static int told = -1;
    const int enabled = KdcSettingsCurrent()->extra_courses != 0;
    if (told != enabled) {
        told = enabled;
        KdcCoursePacksSetEnabled(enabled);
    }
    return enabled;
}

void KdcReplaysSetPracticeGhostEnabled(bool enabled)
{
    if (KdcReplaysPracticeGhostEnabled() == enabled) return;
    if (!KdcSettingsSetPracticeGhost(enabled))
        fputs("Replays: could not save practice ghost setting.\n", stderr);
}

static bool ValidateCoursePackPath(KdcLauncherSettingsState *state, const char *path)
{
    state->course_path_error[0] = '\0';
    if (!path || !*path) return false;
    char error[160] = {0};
    if (KdcCoursePackValidateIpsFile(path, error, sizeof(error))) return true;
    snprintf(state->course_path_error, sizeof(state->course_path_error), "%s",
             *error ? error : "Choose a valid Grump's Dream Course IPS file.");
    return false;
}

static bool Is(const char *package, const char *feature, const char *id)
{
    return package && feature && !strcmp(package, "kdc.presentation") && !strcmp(feature, id);
}

KdcRegionSettings KdcReadRegionSettings(void)
{
    const KdcSettings *saved = KdcSettingsCurrent();
    KdcRegionSettings settings = {.enabled = saved->regions != 0,
                                  .title = (KdcRomRegion)saved->region_title,
                                  .intro = (KdcRomRegion)saved->region_intro};
    _Static_assert(sizeof(settings.companion) == sizeof(saved->companion_rom), "Companion ROM path capacity");
    memcpy(settings.companion, saved->companion_rom, sizeof(settings.companion));
    return settings;
}

static int Count(void *ctx)
{
    (void)ctx;
    return 1;
}

/* Mods page order and groups. The page sorts groups alphabetically; netplay
 * and saved state key features by id, so the order here is presentation only. */
static const char kPresetGroup[] = "Choose a preset";
static const char kDisplayGroup[] = "Display and camera";
static const char kDioramaGroup[] = "Course look";
static const char kControlsGroup[] = "Controls and feel";
static const char kSoundGroup[] = "Sound";
static const char kGameplayGroup[] = "Gameplay";
static const char kAssistGroup[] = "Gameplay assists";
static const char kPlayersGroup[] = "Players";
static const char kNetplayGroup[] = "Netplay";
static const char kYourFilesGroup[] = "Requires your files";

#define FIELD(name) offsetof(KdcSettings, name)
/* A feature whose on/off state is not a single setting. */
#define COMPOSITE ((size_t)-1)

static const struct Feature {
    const char *id, *group;
    size_t enabled;
    const char *name, *description;
} kFeatures[] = {
    {"widescreen", kDisplayGroup, COMPOSITE, "Widescreen",
     "Show more of the course at the sides, using the widescreen ratio below. "
     "Pixel shape (Settings > Display) still applies. Choose centered or edge "
     "HUD placement. Distant sprites still follow the original game's "
     "visibility rules."},
    {"hud-style", kDisplayGroup, FIELD(hud_style), "Modern HUD",
     "Crisp cards, a shot meter and a map of the hole at your screen's own resolution, in place "
     "of the original status bar and shot panel. Off is the classic one."},
    {"orbit", kDisplayGroup, FIELD(orbit), "Orbit camera",
     "On a hole: right stick left/right orbits, up/down zooms, and with the left "
     "trigger held it raises or lowers the camera. Click it for the original view; "
     "click the left stick for the plan of the hole and back. Keyboard: keypad 4/6, "
     "8/2, 9/3, 5 and 7. The camera starts in the original view."},
    {"high-refresh", kDisplayGroup, FIELD(smooth), "Smooth presentation",
     "Interpolate course camera and object motion between game ticks. "
     "Uses the reconstructed course view and adds one tick of visual delay. "
     "Menus and transitions retain their original presentation."},
    {"hd_textures", kDisplayGroup, FIELD(hd_textures), "HD textures",
     "Redraws course terrain, scenery and sprites at 4x with smoothed "
     "edges. Checkerboard edges are reconstructed geometrically."},
    {"trajectory-ribbon", kDisplayGroup, FIELD(trajectory_ribbon), "3D trajectory ribbon",
     "Draw the shot guide as a smooth ribbon in the course, with height lines and "
     "landing rings, instead of the original dots. It shows what the dots show."},
    {"hole-flyover", kDisplayGroup, FIELD(flyover), "Hole flyover",
     "Sweep from the cup back to the tee before the first shot of a hole. Any button skips it."},
    {"screen-shake", kDisplayGroup, FIELD(screen_shake), "Screen shake",
     "Nudge the camera on hard hits, slams and falls. Turn it off if motion "
     "on screen bothers you."},
    {"lighting", kDioramaGroup, FIELD(lighting), "Diorama lighting",
     "A sun over the course: hills, blocks and actors cast shadows, water glitters and "
     "spikes glow. Needs HD textures, the orbit camera and OpenGL, like the rest of this "
     "group. The renderer Auto uses OpenGL for them if the graphics card can."},
    {"contact-shadows", kDioramaGroup, FIELD(contact_shadows), "Contact shadows",
     "Darken corners and the feet of walls a little, where light does not reach."},
    {"sky", kDioramaGroup, FIELD(sky), "360-degree sky",
     "Clouds or stars all around the course, in the colors of the hole's own backdrop. "
     "Off keeps the original wallpaper."},
    {"particles", kDioramaGroup, FIELD(particles), "Particles",
     "Dust, sparks, splashes and stars where things happen, and confetti at the cup."},
    {"ball-trail", kDioramaGroup, FIELD(trail), "Ball trail",
     "A ribbon behind a moving ball."},
    {"props-3d", kDioramaGroup, FIELD(props_3d), "Solid shapes",
     "Kirby as a round ball that really rolls, squashes and looks around, with solid stars, "
     "cup and bumpers and glowing warps. Needs what the diorama lighting needs."},
    {"smooth-edges", kDioramaGroup, FIELD(smooth_edges), "Smooth edges",
     "Draw the steps along the course's edges as clean lines (multisample antialiasing)."},
    {"player-colors", kPlayersGroup, FIELD(player_colors), "Kirby's colors",
     "Choose the colors of both Kirbys, on the course and in the portraits. "
     "Fire, ice and sparks keep their own. Only you see them in netplay."},
    {"characters", kPlayersGroup, FIELD(characters), "Characters",
     "For fun: play as Korby, Kurvy or Kippy, whose balls fly, curve, bounce and roll in "
     "their own ways. They look like Kirby. Progress is kept apart from your ordinary save, and replays "
     "say so. In netplay each player brings the character of player 1. Applies from the title screen."},
    {"netplay-course", kNetplayGroup, COMPOSITE, "Netplay course", NULL},
    {"modern-aim", kControlsGroup, FIELD(modern_aim), "Modern aiming",
     "Point the left stick where the ball should go, seen from the current camera. "
     "Hold L2 or Shift for fine steps. With the mouse: point to aim, left button to "
     "confirm and to stop the meters, right-drag to turn the camera. "
     "The original buttons keep working."},
    {"rumble", kControlsGroup, FIELD(rumble), "Controller rumble",
     "Feel shots, bounces, slams, splashes and the cup."},
    {"volumes", kSoundGroup, FIELD(volumes), "Music and effect volumes",
     "Set the music and the sound effects apart. Settings > Sound has the volume of both together."},
    {"spatial-effects", kSoundGroup, FIELD(spatial_effects), "Effects from left to right",
     "Hear bounces, hits and splashes from where the ball is in the picture."},
#ifndef __ANDROID__
    {"soundtrack", kSoundGroup, FIELD(soundtrack), "Your own soundtrack",
     "Play your own music files in place of the original songs, with the original sound effects. "
     "A pack is a folder with a pack.json, which says what plays where. "
     "Songs that a pack leaves out keep the original music."},
#endif
    {"faster-transitions", kGameplayGroup, FIELD(faster_transitions), "Faster hole transitions",
     "Run the score card after a hole at up to twice the speed, with the music at its own pitch. "
     "Confirm scorecards yourself. Gameplay retains its original speed."},
    {"quick-retry", kGameplayGroup, FIELD(quick_retry), "Quick retry",
     "One player: start a hole again at once, with RETRY HOLE in the menu that Start "
     "opens or with a key. Replays of a retried hole say so."},
    {"casual-mode", kAssistGroup, FIELD(casual), "Casual mode",
     "One player: no Game Over. Shots and falls count as always, but the last energy "
     "stays. Progress is kept apart from your ordinary save. Applies from the title screen."},
    {"hold-ability", kAssistGroup, FIELD(hold_ability), "Hold to keep ability",
     "Hold L or R while the ball hits an enemy to keep the ability you have. "
     "The enemy still becomes a star."},
    {"true-physics", kAssistGroup, FIELD(true_physics), "True physics preview",
     "Play the shot ahead and draw the whole way, with bounces, hits, falls and the cup. "
     "Uses the ribbon. Not available in netplay. Replays say that it was on."},
    {"extra-courses", kGameplayGroup, FIELD(extra_courses), "Extra 2P courses", NULL},
#ifndef __ANDROID__
    {"hd-interface-pack", kYourFilesGroup, FIELD(hd_pack), "HD interface pack", NULL},
    {"model-pack", kYourFilesGroup, FIELD(models), "Your own 3D models",
     "Use your own models for Kirby, foes and stars. A pack is a folder with a manifest.json "
     "and .glb files. What it leaves out looks as without it. Needs Solid shapes."},
#endif
    {"replays", kGameplayGroup, COMPOSITE, "Replays",
     "Record hole runs and best shots, browse and share them, and "
     "verify them exactly on playback. Use Ctrl+Shift+B in game for "
     "the browser, Ctrl+Shift+R to record manually."},
    {"regional-scenes", kYourFilesGroup, FIELD(regions), "Regional scenes",
     "Use both verified ROMs to choose a title screen and idle intro. "
     "The main ROM controls gameplay and saves. Applies on the next launch."},
    {"preset", kPresetGroup, COMPOSITE, "Preset",
     "Set every option on this page at once. Classic 1994 is the original "
     "presentation. Modern 2026 turns on widescreen, HD textures, smooth "
     "motion, the orbit camera, rumble and today's aiming controls. Changing "
     "any option afterwards makes the preset Custom. Both leave your files and "
     "saves alone and keep assists off."},
};
enum { kFeatureCount = sizeof(kFeatures) / sizeof(kFeatures[0]) };

typedef struct { const char *value, *label; int number; } Choice;
static const Choice kOnOff[] = {{"off", "Off", 0}, {"on", "On", 1}};
static const Choice kAspects[] = {{"auto", "Fit window", 0}, {"16:9", "16:9", 1},
                                  {"21:9", "21:9", 2}, {"32:9", "32:9", 3}};
static const Choice kHud[] = {{"centered", "Centered (original)", 0}, {"edges", "Edges", 1}};
static const Choice kHudScale[] = {{"100", "100%", 100}, {"75", "75%", 75}, {"125", "125%", 125},
                                   {"150", "150%", 150}};
static const Choice kMinimap[] = {{"off", "Off", 0}, {"corner", "Corner", 1}};
static const Choice kSensitivity[] = {{"100", "100%", 100}, {"50", "50%", 50}, {"75", "75%", 75},
                                      {"125", "125%", 125}, {"150", "150%", 150}, {"200", "200%", 200}};
static const Choice kRates[] = {{"display", "Display", 0}, {"60", "60", 60}, {"90", "90", 90},
                                {"120", "120", 120}, {"144", "144", 144}, {"165", "165", 165},
                                {"240", "240", 240}, {"360", "360", 360}};
static const Choice kShake[] = {{"standard", "Standard", KDC_SHAKE_STANDARD},
                                {"subtle", "Subtle", KDC_SHAKE_SUBTLE}};
static const Choice kRumble[] = {{"100", "100%", 100}, {"75", "75%", 75}, {"50", "50%", 50},
                                 {"25", "25%", 25}};
static const Choice kMouse[] = {{"point", "Point", KDC_MOUSE_POINT},
                                {"slingshot", "Slingshot", KDC_MOUSE_SLINGSHOT},
                                {"off", "Off", KDC_MOUSE_OFF}};
static const Choice kWheel[] = {{"loft", "Changes loft", KDC_WHEEL_LOFT},
                                {"zoom", "Zooms", KDC_WHEEL_ZOOM}};
static const Choice kLens[] = {{"off", "Off (original)", 0}, {"25", "Gentle", 25},
                               {"30", "Standard", 30}, {"35", "Strong", 35}, {"40", "Very strong", 40}};
static const Choice kLight[] = {{"rich", "Rich", KDC_LIGHT_RICH}, {"subtle", "Subtle", KDC_LIGHT_SUBTLE}};
static const Choice kSamples[] = {{"4x", "4x", 4}, {"2x", "2x", 2}};
static const Choice kTrail[] = {{"vibrant", "Vibrant", KDC_TRAIL_VIBRANT}, {"subtle", "Subtle", KDC_TRAIL_SUBTLE},
                                {"ability", "By ability", KDC_TRAIL_ABILITY}};
static const Choice kColors[] = {{"navy", "Midnight Navy", KDC_COLOR_NAVY},
                                 {"original", "Original", KDC_COLOR_ORIGINAL},
                                 {"pink", "Classic Pink", KDC_COLOR_PINK}, {"yellow", "Keeby Yellow", KDC_COLOR_YELLOW},
                                 {"shadow", "Shadow Kirby", KDC_COLOR_SHADOW},
                                 {"royal", "Royal Red", KDC_COLOR_ROYAL}, {"mint", "Emerald Mint", KDC_COLOR_MINT},
                                 {"ice", "Ice Blue", KDC_COLOR_ICE}, {"coral", "Sunset Coral", KDC_COLOR_CORAL},
                                 {"custom", "Custom", KDC_COLOR_CUSTOM}};
static const Choice kCharacters[] = {{"kirby", "Kirby", KDC_CHARACTER_KIRBY},
                                     {"korby", "Korby: strong, heavy", KDC_CHARACTER_KORBY},
                                     {"kurvy", "Kurvy: curve, loft", KDC_CHARACTER_KURVY},
                                     {"kippy", "Kippy: bouncy, fast", KDC_CHARACTER_KIPPY}};
static const Choice kStick[] = {{"zoom", "Zooms", KDC_STICK_ZOOMS},
                                {"tilt", "Raises and lowers", KDC_STICK_TILTS}};
static const Choice kRetryKey[] = {{"backspace", "Backspace", KDC_RETRY_KEY_BACKSPACE},
                                   {"r", "R", KDC_RETRY_KEY_R}, {"f12", "F12", KDC_RETRY_KEY_F12},
                                   {"none", "None", KDC_RETRY_KEY_NONE}};
static const Choice kRegions[] = {{"default", "Selected game ROM", KDC_ROM_UNKNOWN},
                                  {"usa", "USA", KDC_ROM_USA}, {"japan", "Japan", KDC_ROM_JAPAN}};
static const Choice kPresets[] = {{"classic", "Classic 1994", KDC_PRESET_CLASSIC},
                                  {"modern", "Modern 2026", KDC_PRESET_MODERN},
                                  {"custom", "Custom", KDC_PRESET_CUSTOM}};
#define CHOICES(list) list, sizeof(list) / sizeof(list[0])

/* The first choice of each list is its default. Without a list it is a number from 0 to
 * `count`, which is also the default. */
static const struct Setting {
    const char *feature, *id;
    size_t field;
    const Choice *choices;
    int count;
    const char *label, *description;
} kSettings[] = {
    {"widescreen", "aspect", FIELD(aspect), CHOICES(kAspects), "Widescreen ratio",
     "Fit window follows the window; a fixed ratio letterboxes when needed. "
     "Pixel shape is set separately in Settings > Display."},
    {"widescreen", "hud", FIELD(hud_edges), CHOICES(kHud), "HUD placement",
     "Edges keeps ability portraits and energy at the sides, with other status separated. "
     "Shot controls stay in their original position. Unsupported scenes stay centered."},
    {"hud-style", "scale", FIELD(hud_scale), CHOICES(kHudScale), "HUD scale", ""},
    {"hud-style", "minimap", FIELD(minimap), CHOICES(kMinimap), "Course minimap",
     "The hole from above, with the balls, the foes and the cup."},
    {"hud-style", "numbers", FIELD(hud_numbers), CHOICES(kOnOff), "Power in percent",
     "A number beside the shot meter."},
    {"high-refresh", "fps", FIELD(fps), CHOICES(kRates), "Presentation rate",
     "Game speed stays unchanged. Display follows your monitor's refresh rate."},
    {"orbit", "perspective", FIELD(camera_perspective), CHOICES(kLens), "Perspective",
     "Draw what is near larger, like a miniature under a lens. Uses HD textures on OpenGL."},
    {"orbit", "follow-shot", FIELD(camera_shot), CHOICES(kOnOff), "Lean in at the cup",
     "Come closer while the ball rolls up to the open cup."},
    {"orbit", "sensitivity", FIELD(camera_sensitivity), CHOICES(kSensitivity), "Camera speed", ""},
    {"modern-aim", "menu-key", FIELD(menu_key), CHOICES(kOnOff), "Escape opens the menu",
     "The menu over the game. Settings > Hotkeys and the launcher gesture open it as well."},
    {"orbit", "right-stick", FIELD(right_stick), CHOICES(kStick), "Right stick up/down",
     "The left trigger switches to the other one while you hold it."},
    {"lighting", "strength", FIELD(lighting), CHOICES(kLight), "Strength", ""},
    {"ball-trail", "style", FIELD(trail), CHOICES(kTrail), "Style",
     "By ability: the colors of fire, ice, sparks and so on while an ability is in use."},
    {"smooth-edges", "samples", FIELD(smooth_edges), CHOICES(kSamples), "Samples", ""},
    {"player-colors", "player-1", FIELD(look[0].color), CHOICES(kColors), "Player 1", ""},
    {"player-colors", "hue-1", FIELD(look[0].hue), NULL, 359, "Player 1, custom hue",
     "In degrees: 0 red, 60 yellow, 120 green, 180 cyan, 240 blue, 300 magenta."},
    {"player-colors", "tint-1", FIELD(look[0].tint), NULL, 100, "Player 1, custom tint",
     "Percent of color. 0 is gray."},
    {"player-colors", "player-2", FIELD(look[1].color), CHOICES(kColors), "Player 2", "Also the computer."},
    {"player-colors", "hue-2", FIELD(look[1].hue), NULL, 359, "Player 2, custom hue", ""},
    {"player-colors", "tint-2", FIELD(look[1].tint), NULL, 100, "Player 2, custom tint", ""},
    {"screen-shake", "strength", FIELD(screen_shake), CHOICES(kShake), "Strength", ""},
    {"rumble", "strength", FIELD(rumble), CHOICES(kRumble), "Strength", ""},
    {"modern-aim", "mouse", FIELD(mouse_aim), CHOICES(kMouse), "Mouse",
     "Slingshot: hold the left button, pull back and let go to choose the direction."},
    {"modern-aim", "wheel", FIELD(mouse_wheel), CHOICES(kWheel), "Mouse wheel", ""},
    {"volumes", "music", FIELD(music_volume), NULL, 100, "Music, percent", ""},
    {"volumes", "effects", FIELD(effects_volume), NULL, 100, "Effects, percent", ""},
    {"characters", "player-1", FIELD(character[0]), CHOICES(kCharacters), "Player 1", ""},
    {"characters", "player-2", FIELD(character[1]), CHOICES(kCharacters), "Player 2", "Also the computer."},
    {"quick-retry", "key", FIELD(retry_key), CHOICES(kRetryKey), "Key",
     "A key that Settings > Hotkeys uses for something else does that instead."},
    {"replays", "auto-record", FIELD(auto_record), CHOICES(kOnOff), "Auto-record holes",
     "Automatically record every hole you start in ordinary, "
     "two-player, CPU, practice and custom pack play."},
    {"replays", "practice-ghost", FIELD(practice_ghost), CHOICES(kOnOff), "Practice ghost",
     "Show a translucent recorded path of your best run in Practice. Clearly marked "
     "as a recording, not live physics."},
    {"regional-scenes", "title", FIELD(region_title), CHOICES(kRegions), "Title screen", ""},
    {"regional-scenes", "intro", FIELD(region_intro), CHOICES(kRegions), "Idle intro",
     "Japan opens with the story cutscene. USA plays the gameplay demo."},
    {"preset", "preset", FIELD(preset), CHOICES(kPresets), "Preset",
     "Custom keeps the options as they are."},
};
enum { kSettingCount = sizeof(kSettings) / sizeof(kSettings[0]) };

static int *Field(KdcSettings *settings, size_t field) { return (int *)((char *)settings + field); }

static const struct Feature *FindFeature(const char *package, const char *feature)
{
    for (int i = 0; i < kFeatureCount; ++i)
        if (Is(package, feature, kFeatures[i].id)) return &kFeatures[i];
    return NULL;
}

/* A feature's option by position, or by id when one is given. */
static const struct Setting *FindSetting(const char *package, const char *feature,
                                         int index, const char *id)
{
    for (int i = 0; i < kSettingCount; ++i) {
        const struct Setting *setting = &kSettings[i];
        if (!Is(package, feature, setting->feature)) continue;
        if (id ? !strcmp(id, setting->id) : index-- == 0) return setting;
    }
    return NULL;
}

static void ApplyPreset(KdcLauncherSettingsState *state, KdcPreset preset)
{
    KdcSettingsApplyPreset(&state->pending, preset, &state->pending_widescreen);
    state->pending_replays = state->pending.auto_record || state->pending.practice_ghost;
}

static KdcPreset PendingPreset(const KdcLauncherSettingsState *state)
{
    return KdcSettingsPreset(&state->pending, state->pending_widescreen);
}

static int FeatureCount(void *ctx)
{
    (void)ctx;
    return kFeatureCount;
}

static int IsHdPack(const char *package, const char *feature)
{
#ifdef __ANDROID__
    (void)package;
    (void)feature;
    return 0;
#else
    return Is(package, feature, "hd-interface-pack");
#endif
}

static KdcHdPackSettings PendingPack(const KdcLauncherSettingsState *state)
{
    KdcHdPackSettings pack = {.enabled = state->pending.hd_pack != 0};
    _Static_assert(sizeof(pack.path) == sizeof(state->pending.hd_pack_path), "HD pack path capacity");
    memcpy(pack.path, state->pending.hd_pack_path, sizeof(pack.path));
    return pack;
}

static void InspectHdPack(KdcLauncherSettingsState *state)
{
    const KdcHdPackSettings pack = PendingPack(state);
    state->pack_error = KdcHdPackInspect(&pack, &state->pack_available);
}

static const char *HdPackStatus(const KdcLauncherSettingsState *state)
{
    if (state->pack_error) return state->pack_error;
    if (KdcHdPackOverridden()) return "Pack selected by KDC_HD_PACK.";
    if (!state->pending.hd_pack_path[0]) return "No pack selected.";
    if (!state->pack_available) return "No default pack found in the working directory.";
    if (!state->pending.hd_pack) return "Pack use is off.";
    return "Pack verified.";
}

static void InspectSoundtrack(KdcLauncherSettingsState *state)
{
    state->soundtrack_ok = KdcGameAudioInspect(state->pending.soundtrack_path, state->soundtrack_status,
                                               sizeof(state->soundtrack_status));
}

static void InspectModels(KdcLauncherSettingsState *state)
{
    state->models_ok = KdcGameModelsInspect(state->pending.model_pack_path, state->models_status,
                                            sizeof(state->models_status));
}

static int GetResourceCount(void *ctx, const char *package, const char *feature)
{
    (void)ctx;
    if (Is(package, feature, "extra-courses")) return 1;
#ifndef __ANDROID__
    if (Is(package, feature, "regional-scenes") || Is(package, feature, "soundtrack") ||
        Is(package, feature, "model-pack")) return 1;
#endif
    return IsHdPack(package, feature);
}

static int GetResource(void *ctx, const char *package, const char *feature,
                       int index, RecompLauncherCModResource *out)
{
    const KdcLauncherSettingsState *state = ctx;
    if (Is(package, feature, "extra-courses") && index == 0 && out) {
        *out = (RecompLauncherCModResource){0};
        snprintf(out->id, sizeof(out->id), "grumps-dream-course");
        snprintf(out->label, sizeof(out->label), "Grump’s Dream Course IPS");
        snprintf(out->description, sizeof(out->description),
                 "Select GrumpsDreamCourse[1.01].ips. The file stays where it is; "
                 "new selections load when settings are applied. Clearing or replacing "
                 "a selection removes the previous file on the next launch.");
        snprintf(out->file_patterns, sizeof(out->file_patterns), "*.ips");
        snprintf(out->file_description, sizeof(out->file_description), "IPS course patches");
        snprintf(out->path, sizeof(out->path), "%s", state->pending.course_pack);
        out->verified = state->pending_course_verified;
        snprintf(out->status, sizeof(out->status), "%s",
                 out->verified ? "IPS verified." :
                 (state->course_path_error[0] ? state->course_path_error :
                  (*state->pending.course_pack ? "IPS unavailable or invalid." :
                   "Optional. Choose the IPS to add 19 custom courses.")));
        return 1;
    }
    if (Is(package, feature, "regional-scenes") && index == 0 && out) {
        const char *path = state->pending.companion_rom;
        *out = (RecompLauncherCModResource){0};
        snprintf(out->id, sizeof(out->id), "companion-rom");
        snprintf(out->label, sizeof(out->label), "Companion ROM");
        snprintf(out->file_patterns, sizeof(out->file_patterns), "*.sfc");
        snprintf(out->file_description, sizeof(out->file_description), "Headerless SNES ROMs");
        snprintf(out->path, sizeof(out->path), "%s", path);
        out->verified = *path && !KdcValidateRomPath(path, state->expected_rom_hash);
        snprintf(out->status, sizeof(out->status), "%s", out->verified ? "ROM verified." :
                 (*path ? "ROM unavailable or invalid." : "Choose the ROM from the other region."));
        return 1;
    }
    if (Is(package, feature, "soundtrack") && index == 0 && out) {
        *out = (RecompLauncherCModResource){0};
        snprintf(out->id, sizeof(out->id), "pack");
        snprintf(out->label, sizeof(out->label), "Soundtrack pack");
        snprintf(out->description, sizeof(out->description),
                 "Choose the pack.json of a pack. Without a choice, the first pack in the "
                 "soundtracks folder beside the game plays.");
        snprintf(out->file_patterns, sizeof(out->file_patterns), "pack.json");
        snprintf(out->file_description, sizeof(out->file_description), "Soundtrack packs");
        snprintf(out->path, sizeof(out->path), "%s", state->pending.soundtrack_path);
        out->verified = state->soundtrack_ok;
        snprintf(out->status, sizeof(out->status), "%s", state->soundtrack_status);
        return 1;
    }
    if (Is(package, feature, "model-pack") && index == 0 && out) {
        *out = (RecompLauncherCModResource){0};
        snprintf(out->id, sizeof(out->id), "pack");
        snprintf(out->label, sizeof(out->label), "Model pack");
        snprintf(out->description, sizeof(out->description),
                 "Choose the manifest.json of a pack. Without a choice, the first pack in the "
                 "models folder beside the game is used.");
        snprintf(out->file_patterns, sizeof(out->file_patterns), "manifest.json");
        snprintf(out->file_description, sizeof(out->file_description), "Model packs");
        snprintf(out->path, sizeof(out->path), "%s", state->pending.model_pack_path);
        out->verified = state->models_ok;
        snprintf(out->status, sizeof(out->status), "%s", state->models_status);
        return 1;
    }
    if (!IsHdPack(package, feature) || index != 0 || !out) return 0;
    *out = (RecompLauncherCModResource){0};
    snprintf(out->id, sizeof(out->id), "pack");
    snprintf(out->label, sizeof(out->label), "Interface pack file");
    snprintf(out->file_patterns, sizeof(out->file_patterns), "*.pack");
    snprintf(out->file_description, sizeof(out->file_description), "HD interface packs");
    _Static_assert(sizeof(out->path) == kKdcHdPackPathMax, "Launcher resource path capacity");
    if (!KdcHdPackOverridden() && (state->pack_available || state->pack_error))
        snprintf(out->path, sizeof(out->path), "%s", state->pending.hd_pack_path);
    snprintf(out->status, sizeof(out->status), "%s%s", HdPackStatus(state),
             state->pack_error ? " Original interface art will be used." : "");
    out->verified = state->pack_available;
    return 1;
}

static int SetResourcePath(void *ctx, const char *package, const char *feature,
                           const char *resource, const char *path)
{
    KdcLauncherSettingsState *state = ctx;
    if (Is(package, feature, "extra-courses") && resource &&
        !strcmp(resource, "grumps-dream-course") && path) {
        if (strlen(path) >= sizeof(state->pending.course_pack) || strpbrk(path, "\r\n")) {
            state->last_error = "The Grump's Dream Course IPS path cannot be saved.";
            return 0;
        }
        if (!*path) {
            state->pending.course_pack[0] = '\0';
            state->pending_course_verified = 0;
            state->course_path_error[0] = '\0';
            state->last_error = NULL;
            return 1;
        }
        if (!ValidateCoursePackPath(state, path)) {
            state->last_error = state->course_path_error;
            return 0;
        }
        strcpy(state->pending.course_pack, path);
        state->pending_course_verified = 1;
        state->last_error = NULL;
        return 1;
    }
    if (Is(package, feature, "regional-scenes") && resource && !strcmp(resource, "companion-rom") && path) {
        char *destination = state->pending.companion_rom;
        if (strlen(path) >= sizeof(state->pending.companion_rom) || strpbrk(path, "\r\n")) {
            state->last_error = "The companion ROM path cannot be saved.";
            return 0;
        }
        state->last_error = *path ? KdcValidateRomPath(path, state->expected_rom_hash) : NULL;
        if (state->last_error) return 0;
        strcpy(destination, path);
        return 1;
    }
    if (Is(package, feature, "soundtrack") && resource && !strcmp(resource, "pack") && path) {
        if (strlen(path) >= sizeof(state->pending.soundtrack_path) || strpbrk(path, "\r\n")) {
            state->last_error = "The soundtrack path cannot be saved.";
            return 0;
        }
        strcpy(state->pending.soundtrack_path, path);
        InspectSoundtrack(state);
        state->last_error = NULL;
        return 1;
    }
    if (Is(package, feature, "model-pack") && resource && !strcmp(resource, "pack") && path) {
        if (strlen(path) >= sizeof(state->pending.model_pack_path) || strpbrk(path, "\r\n")) {
            state->last_error = "The model pack path cannot be saved.";
            return 0;
        }
        strcpy(state->pending.model_pack_path, path);
        InspectModels(state);
        state->last_error = NULL;
        return 1;
    }
    if (!IsHdPack(package, feature) || !resource || strcmp(resource, "pack") || !path) return 0;
    if (strlen(path) >= sizeof(state->pending.hd_pack_path) || strpbrk(path, "\r\n")) {
        state->last_error = "The HD interface pack path cannot be saved.";
        return 0;
    }
    strcpy(state->pending.hd_pack_path, path);
    state->pack_selected = true;
    InspectHdPack(state);
    state->last_error = NULL;
    return 1;
}

static bool IsNetplayCourse(const char *package, const char *feature)
{
    return Is(package, feature, "netplay-course");
}

/* Position of the chosen netplay course among the choices, or -1 when it is gone. */
static int NetplayCourseIndex(const KdcLauncherSettingsState *state, char *label, size_t size)
{
    char value[KDC_NETPLAY_COURSE_TEXT];
    for (int i = 0; KdcNetplayCourseGet(i, value, label, size); ++i)
        if (!strcmp(value, state->pending.netplay_course)) return i;
    snprintf(label, size, "No longer there: choose another");
    return -1;
}

static int FeatureEnabled(const KdcLauncherSettingsState *state, const struct Feature *feature)
{
    if (!strcmp(feature->id, "netplay-course")) return state->pending.netplay_course[0] != '\0';
    if (feature->enabled != COMPOSITE)
        return *Field((KdcSettings *)&state->pending, feature->enabled) != 0;
    if (!strcmp(feature->id, "widescreen")) return state->pending_widescreen;
    if (!strcmp(feature->id, "preset")) return PendingPreset(state) != KDC_PRESET_CUSTOM;
    return state->pending_replays;
}

static int GetPackage(void *ctx, int index, RecompLauncherCModPackage *out)
{
    const KdcLauncherSettingsState *state = ctx;
    if (index != 0 || !out) return 0;
    *out = (RecompLauncherCModPackage){0};
    snprintf(out->id, sizeof(out->id), "kdc.presentation");
    snprintf(out->version, sizeof(out->version), "1.0.0");
    snprintf(out->name, sizeof(out->name), "Kirby's Dream Course presentation");
    snprintf(out->license, sizeof(out->license), "PolyForm Noncommercial 1.0.0");
    for (int i = 0; i < kFeatureCount; ++i)
        out->enabled |= FeatureEnabled(state, &kFeatures[i]) &&
                        (kFeatures[i].enabled != FIELD(hd_pack) || state->pack_available);
    return 1;
}

static int GetFeature(void *ctx, int index, RecompLauncherCModFeature *out)
{
    const KdcLauncherSettingsState *state = ctx;
    if (index < 0 || index >= kFeatureCount || !out) return 0;
    const struct Feature *feature = &kFeatures[index];
    *out = (RecompLauncherCModFeature){0};
    snprintf(out->id, sizeof(out->id), "%s", feature->id);
    snprintf(out->group, sizeof(out->group), "%s", feature->group);
    snprintf(out->package_id, sizeof(out->package_id), "kdc.presentation");
    snprintf(out->package_version, sizeof(out->package_version), "1.0.0");
    snprintf(out->package_name, sizeof(out->package_name), "Kirby's Dream Course presentation");
    out->channel = RECOMP_MOD_CHANNEL_STABLE;
    snprintf(out->name, sizeof(out->name), "%s", feature->name);
    if (feature->description)
        snprintf(out->description, sizeof(out->description), "%s", feature->description);
    out->enabled = FeatureEnabled(state, feature);
    while (FindSetting(out->package_id, feature->id, out->option_count, NULL)) ++out->option_count;
    if (!strcmp(feature->id, "extra-courses")) {
        KdcCoursePacksDescribeStatus(out->description, sizeof(out->description));
        out->has_error = state->pending.course_pack[0] && !state->pending_course_verified;
        if (out->has_error)
            snprintf(out->status, sizeof(out->status), "%s",
                     state->course_path_error[0] ? state->course_path_error : "IPS unavailable or invalid.");
    } else if (!strcmp(feature->id, "netplay-course")) {
        snprintf(out->description, sizeof(out->description),
                 "As the host of an online match, start at once on a course of the solo game, one you made in "
                 "the hole editor, or one of an IPS pack. Your own course is sent to the other player. "
                 "A pack is not: both need the same file. Off, the match opens the game's own two-player menus.");
        out->option_count = 1;
        if (out->enabled) {
            out->has_error = NetplayCourseIndex(state, out->status, sizeof(out->status)) < 0;
        }
    } else if (!strcmp(feature->id, "hd-interface-pack")) {
        snprintf(out->description, sizeof(out->description),
                 "Use an external .pack file for HUD, menu and font art. "
                 "Requires HD textures. Changes apply on Play or Resume.%s",
                 KdcHdPackOverridden() ? " KDC_HD_PACK overrides the file and pack toggle." : "");
        snprintf(out->status, sizeof(out->status), "%s", HdPackStatus(state));
        out->has_error = state->pack_error != NULL;
    } else if (!strcmp(feature->id, "soundtrack")) {
        snprintf(out->status, sizeof(out->status), "%s", state->soundtrack_status);
        out->has_error = state->pending.soundtrack && !state->soundtrack_ok;
    } else if (!strcmp(feature->id, "model-pack")) {
        snprintf(out->status, sizeof(out->status), "%s", state->models_status);
        out->has_error = state->pending.models && !state->models_ok;
    } else if (!strcmp(feature->id, "preset")) {
        const KdcPreset preset = PendingPreset(state);
        for (unsigned i = 0; i < sizeof(kPresets) / sizeof(kPresets[0]); ++i)
            if (kPresets[i].number == (int)preset)
                snprintf(out->status, sizeof(out->status), "%s", kPresets[i].label);
    }
    return 1;
}

static int EnableFeature(void *ctx, const char *package, const char *feature, int enabled)
{
    KdcLauncherSettingsState *state = ctx;
    const struct Feature *found = FindFeature(package, feature);
    if (!found) return 0;
    if (found->enabled != COMPOSITE) {
        int *value = Field(&state->pending, found->enabled);
        if (!enabled) *value = 0;
        else if (!*value) {
            /* A strength is its own switch: on is its default. */
            const struct Setting *strength = FindSetting(package, feature, 0, NULL);
            *value = strength && strength->field == found->enabled ? strength->choices[0].number : 1;
        }
    } else if (!strcmp(found->id, "netplay-course")) {
        char label[4];
        if (!enabled) state->pending.netplay_course[0] = '\0';
        else if (!state->pending.netplay_course[0])
            (void)KdcNetplayCourseGet(0, state->pending.netplay_course, label, sizeof(label));
    } else if (!strcmp(found->id, "widescreen")) {
        state->pending_widescreen = enabled != 0;
    } else if (!strcmp(found->id, "preset")) {
        /* Off keeps every option and only drops the label. */
        if (!enabled) ApplyPreset(state, KDC_PRESET_CUSTOM);
        else if (PendingPreset(state) == KDC_PRESET_CUSTOM) ApplyPreset(state, KDC_PRESET_MODERN);
    } else {
        /* Enabling replays enables auto-recording; disabling turns both
         * recording and the ghost off. */
        state->pending_replays = enabled != 0;
        state->pending.auto_record = enabled != 0;
        if (!enabled) state->pending.practice_ghost = 0;
    }
    return 1;
}

static int GetOption(void *ctx, const char *package, const char *feature,
                     int index, RecompLauncherCModOption *out)
{
    const KdcLauncherSettingsState *state = ctx;
    if (IsNetplayCourse(package, feature) && index == 0 && out) {
        *out = (RecompLauncherCModOption){0};
        snprintf(out->id, sizeof(out->id), "course");
        snprintf(out->label, sizeof(out->label), "Course");
        snprintf(out->description, sizeof(out->description), "%s", "Counts when you are the host.");
        snprintf(out->value, sizeof(out->value), "%.*s", KDC_NETPLAY_COURSE_TEXT - 1,
                 state->pending.netplay_course);
        out->type = RECOMP_MOD_OPTION_CHOICE;
        out->choice_count = KdcNetplayCourseCount();
        /* A course that is gone stays in the list, or its raw name would be shown. */
        char label[128];
        if (!out->value[0]) (void)KdcNetplayCourseGet(0, out->value, label, sizeof(label));
        else if (NetplayCourseIndex(state, label, sizeof(label)) < 0) ++out->choice_count;
        return 1;
    }
    const struct Setting *setting = index < 0 ? NULL : FindSetting(package, feature, index, NULL);
    if (!setting || !out) return 0;
    *out = (RecompLauncherCModOption){0};
    snprintf(out->id, sizeof(out->id), "%s", setting->id);
    snprintf(out->label, sizeof(out->label), "%s", setting->label);
    snprintf(out->description, sizeof(out->description), "%s", setting->description);
    const int value = setting->field == FIELD(preset) ? (int)PendingPreset(state) :
        *Field((KdcSettings *)&state->pending, setting->field);
    if (!setting->choices) {
        out->type = RECOMP_MOD_OPTION_INTEGER;
        out->max_value = setting->count;
        out->step = 5;
        snprintf(out->value, sizeof(out->value), "%d", value);
        snprintf(out->default_value, sizeof(out->default_value), "%d", setting->count);
        return 1;
    }
    for (int i = 0; i < setting->count; ++i)
        if (setting->choices[i].number == value)
            snprintf(out->value, sizeof(out->value), "%s", setting->choices[i].value);
    if (!out->value[0])         /* switched off: what turning it on gives */
        snprintf(out->value, sizeof(out->value), "%s", setting->choices[0].value);
    snprintf(out->default_value, sizeof(out->default_value), "%s", setting->choices[0].value);
    out->type = RECOMP_MOD_OPTION_CHOICE;
    out->choice_count = setting->count;
    return 1;
}

static int GetChoice(void *ctx, const char *package, const char *feature,
                     const char *option, int index, RecompLauncherCModChoice *out)
{
    const KdcLauncherSettingsState *state = ctx;
    if (IsNetplayCourse(package, feature) && option && !strcmp(option, "course") && out) {
        *out = (RecompLauncherCModChoice){0};
        _Static_assert(sizeof(out->value) >= KDC_NETPLAY_COURSE_TEXT, "Netplay course value capacity");
        if (KdcNetplayCourseGet(index, out->value, out->label, sizeof(out->label))) return 1;
        if (index != KdcNetplayCourseCount()) return 0;
        snprintf(out->value, sizeof(out->value), "%.*s", KDC_NETPLAY_COURSE_TEXT - 1,
                 state->pending.netplay_course);
        return NetplayCourseIndex(state, out->label, sizeof(out->label)) < 0;
    }
    const struct Setting *setting = option ? FindSetting(package, feature, 0, option) : NULL;
    if (!setting || !setting->choices || index < 0 || index >= setting->count || !out) return 0;
    *out = (RecompLauncherCModChoice){0};
    snprintf(out->value, sizeof(out->value), "%s", setting->choices[index].value);
    snprintf(out->label, sizeof(out->label), "%s", setting->choices[index].label);
    return 1;
}

static int SetOption(void *ctx, const char *package, const char *feature,
                     const char *option, const char *value)
{
    KdcLauncherSettingsState *state = ctx;
    if (IsNetplayCourse(package, feature) && option && !strcmp(option, "course") && value) {
        static char problem[160];
        KdcCourseOffer offer;
        uint8_t *file;
        const bool ok = *value && KdcNetplayCourseOffer(value, &offer, &file, problem, sizeof(problem));
        state->last_error = ok ? NULL : problem;
        if (!ok) return 0;
        free(file);
        snprintf(state->pending.netplay_course, sizeof(state->pending.netplay_course), "%s", value);
        return 1;
    }
    const struct Setting *setting = option ? FindSetting(package, feature, 0, option) : NULL;
    if (!setting || !value) return 0;
    if (!setting->choices) {
        char *rest;
        const long number = strtol(value, &rest, 10);
        if (rest == value || *rest || number < 0 || number > setting->count) return 0;
        *Field(&state->pending, setting->field) = (int)number;
        return 1;
    }
    for (int i = 0; i < setting->count; ++i) {
        if (strcmp(value, setting->choices[i].value)) continue;
        if (setting->field == FIELD(preset)) ApplyPreset(state, (KdcPreset)setting->choices[i].number);
        else *Field(&state->pending, setting->field) = setting->choices[i].number;
        return 1;
    }
    return 0;
}

typedef struct {
    uint64_t size, volume, file_id;
    int64_t modified, changed;
#ifndef _WIN32
    long modified_ns, changed_ns;
#endif
} RomFileStamp;

static bool ReadRomFileStamp(FILE *file, RomFileStamp *stamp)
{
#ifdef _WIN32
    HANDLE handle = (HANDLE)_get_osfhandle(_fileno(file));
    BY_HANDLE_FILE_INFORMATION info;
    FILE_BASIC_INFO times;
    if (GetFileType(handle) != FILE_TYPE_DISK || !GetFileInformationByHandle(handle, &info) ||
        !GetFileInformationByHandleEx(handle, FileBasicInfo, &times, sizeof(times))) return false;
    *stamp = (RomFileStamp){
        .size = (uint64_t)info.nFileSizeHigh << 32 | info.nFileSizeLow,
        .volume = info.dwVolumeSerialNumber,
        .file_id = (uint64_t)info.nFileIndexHigh << 32 | info.nFileIndexLow,
        .modified = times.LastWriteTime.QuadPart,
        .changed = times.ChangeTime.QuadPart,
    };
#else
    struct stat info;
    if (fstat(fileno(file), &info) != 0 || !S_ISREG(info.st_mode)) return false;
    *stamp = (RomFileStamp){
        .size = info.st_size,
        .volume = info.st_dev,
        .file_id = info.st_ino,
        .modified = info.st_mtim.tv_sec,
        .changed = info.st_ctim.tv_sec,
        .modified_ns = info.st_mtim.tv_nsec,
        .changed_ns = info.st_ctim.tv_nsec,
    };
#endif
    return true;
}

static bool SameRomFileStamp(const RomFileStamp *a, const RomFileStamp *b)
{
#ifndef _WIN32
    if (a->modified_ns != b->modified_ns || a->changed_ns != b->changed_ns) return false;
#endif
    return a->size == b->size && a->volume == b->volume && a->file_id == b->file_id &&
           a->modified == b->modified && a->changed == b->changed;
}

#ifdef _WIN32
typedef wchar_t RomPathChar;

static RomPathChar *CanonicalRomPath(FILE *file)
{
    HANDLE handle = (HANDLE)_get_osfhandle(_fileno(file));
    DWORD capacity = GetFinalPathNameByHandleW(handle, NULL, 0, FILE_NAME_NORMALIZED);
    RomPathChar *path = capacity ? malloc((size_t)capacity * sizeof(*path)) : NULL;
    if (!path) return NULL;
    DWORD length = GetFinalPathNameByHandleW(handle, path, capacity, FILE_NAME_NORMALIZED);
    if (length && length < capacity) return path;
    free(path);
    return NULL;
}
#else
typedef char RomPathChar;
#endif

static bool SameRomPath(const RomPathChar *a, const RomPathChar *b)
{
#ifdef _WIN32
    return wcscmp(a, b) == 0;
#else
    return strcmp(a, b) == 0;
#endif
}

const char *KdcValidateRomPath(const char *rom, const char *expected_rom_hash)
{
    /* Require the exact raw image at both launcher commit and host startup,
     * including paths that bypass the shared picker's normalized checks. */
    const char *refusal = "Choose a supported headerless Kirby's Dream Course (USA) or Kirby Bowl (Japan) ROM.";
    FILE *file = rom && *rom ? fopen(rom, "rb") : NULL;
    if (!file) return refusal;

    /* The modal launcher and startup validate on the host thread. Keep the
     * last digest in memory and stat the open file to detect edits and replacements. */
    static struct {
        RomPathChar *path;
        RomFileStamp stamp;
        char hash[65];
    } cache;
    RomFileStamp stamp;
    RomPathChar *canonical = NULL;
    if (!ReadRomFileStamp(file, &stamp) ||
        (stamp.size != KDC_USA_ROM_SIZE && stamp.size != KDC_JAPAN_ROM_SIZE)) {
        fclose(file);
        return refusal;
    }
    const size_t rom_size = (size_t)stamp.size;
#ifdef _WIN32
    canonical = CanonicalRomPath(file);
#else
    canonical = realpath(rom, NULL);
#endif
    char hash_hex[65] = {0};
    if (canonical && cache.path && SameRomPath(cache.path, canonical) &&
        SameRomFileStamp(&cache.stamp, &stamp)) {
        memcpy(hash_hex, cache.hash, sizeof(hash_hex));
    } else {
        unsigned char *bytes = malloc(rom_size);
        if (bytes && fread(bytes, 1, rom_size, file) == rom_size &&
            fgetc(file) == EOF && !ferror(file)) {
            uint8_t hash[32];
            recompui_sha256_compute(bytes, rom_size, hash);
            for (int i = 0; i < 32; ++i)
                snprintf(hash_hex + i * 2, 3, "%02x", hash[i]);
            RomFileStamp after;
            if (canonical && ReadRomFileStamp(file, &after) && SameRomFileStamp(&stamp, &after)) {
                free(cache.path);
                cache.path = canonical;
                canonical = NULL;
                cache.stamp = stamp;
                memcpy(cache.hash, hash_hex, sizeof(cache.hash));
            }
        }
        free(bytes);
    }
    free(canonical);
    fclose(file);
    const char *expected = rom_size == KDC_JAPAN_ROM_SIZE ? KDC_JAPAN_ROM_SHA256 : expected_rom_hash;
    return *hash_hex && expected && !strcmp(hash_hex, expected) ? NULL : refusal;
}

static int Commit(void *ctx, const char *rom)
{
    KdcLauncherSettingsState *state = ctx;
    state->last_error = KdcValidateRomPath(rom, state->expected_rom_hash);
    if (state->last_error) {
        /* The launcher's close path resumes even when this commit refuses;
         * its transient UI status is no longer visible after the close. */
        fprintf(stderr, "Launcher feature settings were not applied: %s\n", state->last_error);
        return 0;
    }
    const KdcSettings before = *KdcSettingsSaved();
    const bool course_path_changed = strcmp(before.course_pack, state->pending.course_pack) != 0;
    const bool courses_changed = course_path_changed || before.extra_courses != state->pending.extra_courses;
    if (courses_changed && state->pending.course_pack[0] &&
        !ValidateCoursePackPath(state, state->pending.course_pack)) {
        state->pending_course_verified = 0;
        state->last_error = state->course_path_error;
        return 0;
    }
    const bool was_hd = KdcHdEnabled();
    const bool pack_changed = before.hd_pack != state->pending.hd_pack ||
                              strcmp(before.hd_pack_path, state->pending.hd_pack_path) != 0;
    /* One file holds everything, so either every edit is saved or none is.
     * The first visit saves even without edits, which records the choice. */
    state->pending.preset = PendingPreset(state);
    if ((!KdcSettingsConfigured() || memcmp(&before, &state->pending, sizeof(before))) &&
        !KdcSettingsSave(&state->pending)) {
        state->last_error = "Could not save settings.";
        fprintf(stderr, "Launcher feature settings were not applied: %s\n", state->last_error);
        return 0;
    }
    (void)KdcExtraCoursesEnabled(); /* Tells the course packs. */
    if (courses_changed && state->pending.course_pack[0]) {
        state->pending_course_verified = 1;
        char error[160] = {0};
        if (!KdcCoursePackLoadIpsFile(state->pending.course_pack, error, sizeof(error)))
            fprintf(stderr, "Course pack selected but not loaded in this session: %s\n", error);
    }
    if (KdcHdEnabled()) {
        const bool pack_allowed = state->pending.hd_pack || KdcHdPackOverridden();
        bool reload_pack = pack_changed || state->pack_selected;
#ifndef __ANDROID__
        /* A file may have disappeared or become available between visits. */
        reload_pack |= KdcHdPackAvailable() != (pack_allowed && state->pack_available);
#endif
        if (reload_pack) {
            const KdcHdPackSettings pack = PendingPack(state);
            const char *error = KdcHdPackReload(&pack);
            if (pack_allowed) {
                state->pack_error = error;
                state->pack_available = KdcHdPackAvailable();
            }
        } else if (!was_hd) {
            KdcHdPackPrewarm();
        }
    } else if (was_hd) {
        KdcHdPackUnload();
    }
    state->pack_selected = false;
    /* The desktop host persists g_config after the launcher's commit and
     * PrepareWideFrame reads this on the next frame. No guest restart. */
    *state->widescreen = state->pending_widescreen;
    return 1;
}

static const char *LastError(void *ctx)
{
    const KdcLauncherSettingsState *state = ctx;
    return state->last_error;
}

static KdcLauncherSettingsState state;

const struct RecompLauncherCModProvider *KdcLauncherSettings(bool *widescreen,
                                                          const char *rom_sha256)
{
    static const RecompLauncherCModProvider provider = {
        .ctx = &state,
        .package_count = Count,
        .package_get = GetPackage,
        .commit = Commit,
        .commit_netplay = Commit,     /* edits made in the waiting room count */
        .last_error = LastError,
        .feature_count = FeatureCount,
        .feature_get = GetFeature,
        .feature_enable = EnableFeature,
        .feature_option_get = GetOption,
        .feature_choice_get = GetChoice,
        .feature_set_option = SetOption,
        .feature_resource_count = GetResourceCount,
        .feature_resource_get = GetResource,
        .feature_resource_set_path = SetResourcePath,
    };
    /* One modal launcher at a time: reset this singleton's staged state on
     * every open, discarding uncommitted edits from the previous visit. */
    state = (KdcLauncherSettingsState){
        .widescreen = widescreen,
        .pending_widescreen = *widescreen,
        .pending = *KdcSettingsSaved(),
        .expected_rom_hash = rom_sha256,
    };
    state.pending_replays = state.pending.auto_record || state.pending.practice_ghost;
    KdcNetplayCoursesRefresh();
    state.pending_course_verified = ValidateCoursePackPath(&state, state.pending.course_pack);
#ifndef __ANDROID__
    InspectHdPack(&state);
    InspectSoundtrack(&state);
    InspectModels(&state);
#endif
    return &provider;
}

static void ChooseWelcome(void *ctx, int index)
{
    static const KdcPreset presets[] = {KDC_PRESET_MODERN, KDC_PRESET_CLASSIC, KDC_PRESET_CUSTOM};
    if (index < 0 || index > 2) return;
    ApplyPreset(ctx, presets[index]);
    ((KdcLauncherSettingsState *)ctx)->pending.look_offered = 1;
}

static void ChooseLook(void *ctx, int index)
{
    KdcLauncherSettingsState *chosen = ctx;
    if (index == 0) KdcSettingsModernize(&chosen->pending, &chosen->pending_widescreen);
    chosen->pending_replays = chosen->pending.auto_record || chosen->pending.practice_ghost;
    chosen->pending.look_offered = 1;
}

void KdcConfigureLauncher(struct RecompLauncherCGameInfo *info)
{
    /* Kirby has not qualified the snapshot round trips needed by run-ahead
     * and mid-session renderer/audio-rate changes. Offer those controls only
     * before boot, and resume the same ROM after every settings visit. */
    info->has_run_ahead = 0;
    info->has_renderer = !info->in_session;
    info->audio_frequency_locked = info->in_session;
    info->disc_selection_locked = info->in_session;
    /* The host's SNES pixel-aspect row. Widescreen lives on the Mods page. */
    info->aspect_setting_label = "Pixel shape";
    info->aspect_setting_help =
        "The shape of each pixel. 4:3 recreates a traditional TV, 8:7 uses square "
        "pixels and 1:1 presents the native picture in a square. This does not "
        "show more of the course: for a wider view, enable Mods > Widescreen, "
        "which keeps this pixel shape.";
    /* A new player picks once how the game should start out. The answer is
     * staged like any other edit and saved on Play. */
    static const RecompLauncherCWelcomeChoice choices[] = {
        {"Modern 2026",
#ifdef __ANDROID__
         "Widescreen with the HUD at the edges, HD textures, smooth motion at "
         "your display's rate, a camera you can turn, rumble, and aiming with "
         "the stick or mouse. The rules are the original's.",
#else
         "Courses in 3D with solid shapes, sunlight and shadows, widescreen, HD "
         "textures, smooth motion at your display's rate, a camera you can turn, "
         "rumble, and aiming with the stick or mouse. The rules are the original's.",
#endif
         "Choose Modern 2026", 1},
        {"Classic 1994",
         "The original picture, controls and pacing, exactly as the cartridge "
         "played them.",
         "Choose Classic 1994", 0},
        {"Choose my own options under Mods", NULL, NULL, 0},
    };
    if (!info->in_session && !KdcSettingsConfigured()) {
        info->welcome_title = "How would you like to play?";
        info->welcome_text = "You can change every option later under Mods.";
        info->welcome_choices = choices;
        info->welcome_choice_count = sizeof(choices) / sizeof(choices[0]);
        info->welcome_choose = ChooseWelcome;
        info->welcome_ctx = &state;
    }
    /* Somebody who played a version without the 3D look would never hear of it otherwise. */
    static const RecompLauncherCWelcomeChoice look[] = {
        {"Modern 2026",
         "Courses in 3D with solid shapes, sunlight, shadows and a sky all "
         "around, in widescreen with smooth motion and a camera you can turn. "
         "The rules, your saves, your assists and your own files stay as they are.",
         "Show me the new look", 1},
        {"As it is now",
         "Nothing changes. You can choose Modern 2026 later under Mods, or in "
         "the game's own menu on the Picture page.",
         "Keep my settings", 0},
    };
    if (!info->in_session && KdcSettingsConfigured() && KdcSettingsOfferLook()) {
        info->welcome_title = "Dream Course has a new look";
        info->welcome_text = "You can change every option later under Mods.";
        info->welcome_choices = look;
        info->welcome_choice_count = sizeof(look) / sizeof(look[0]);
        info->welcome_choose = ChooseLook;
        info->welcome_ctx = &state;
    }
#ifdef __ANDROID__
    /* ROM selection belongs to the Android system document picker. */
    info->disc_selection_locked = 1;
#endif
}

/* ---- The menu in the game ---------------------------------------------------------------- */

/* The strength that shares its field with the switch of its feature. */
static const struct Setting *Strength(const struct Feature *feature)
{
    const struct Setting *first = FindSetting("kdc.presentation", feature->id, 0, NULL);
    return first && feature->enabled != COMPOSITE && first->field == feature->enabled ? first : NULL;
}

/* The choices of a strength from weak to strong, whatever order the launcher lists them in. */
static const Choice *Ranked(const struct Setting *setting, int rank)
{
    for (int i = 0; i < setting->count; ++i) {
        int below = 0;
        for (int j = 0; j < setting->count; ++j)
            below += setting->choices[j].number < setting->choices[i].number;
        if (below == rank) return &setting->choices[i];
    }
    return NULL;
}

static bool InOrder(const struct Setting *setting, const char *option)
{
    return !option || setting->field == FIELD(hud_scale) || setting->field == FIELD(camera_sensitivity);
}

bool KdcSettingRead(const char *id, const char *option, bool widescreen, KdcSettingRow *row)
{
    const char *package = "kdc.presentation";
    const struct Feature *feature = FindFeature(package, id);
    *row = (KdcSettingRow){0};
    if (!feature) return false;
    KdcLauncherSettingsState state = {.pending = *KdcSettingsSaved(), .pending_widescreen = widescreen};
    state.pending_replays = state.pending.auto_record || state.pending.practice_ghost;
    const struct Setting *setting = option ? FindSetting(package, id, 0, option) : Strength(feature);
    row->label = option ? setting ? setting->label : NULL : feature->name;
    row->description = option && setting && *setting->description ? setting->description : feature->description;
    if (!option && !setting) {
        row->index = FeatureEnabled(&state, feature);
        row->count = 2;
        snprintf(row->value, sizeof(row->value), "%s", row->index ? "On" : "Off");
        return true;
    }
    if (!setting) return false;
    const int value = setting->field == FIELD(preset) ? (int)PendingPreset(&state) :
                                                        *Field(&state.pending, setting->field);
    if (!setting->choices) {
        row->number = true;
        row->index = value;
        row->count = setting->count + 1;
        snprintf(row->value, sizeof(row->value), setting->count == 100 ? "%d%%" : "%d", value);
        return true;
    }
    const int offset = option ? 0 : 1;
    row->count = setting->count + offset;
    snprintf(row->value, sizeof(row->value), "Off");
    for (int i = 0; i < setting->count; ++i) {
        const Choice *choice = InOrder(setting, option) ? Ranked(setting, i) : &setting->choices[i];
        if (!choice || choice->number != value) continue;
        row->index = i + offset;
        snprintf(row->value, sizeof(row->value), "%s", choice->label);
    }
    return true;
}

/* Plays with these from now on. Saving is the caller's. */
static void Take(const KdcLauncherSettingsState *state, bool *widescreen)
{
    const bool was_hd = KdcHdEnabled();
    KdcSettingsUse(&state->pending);
    *widescreen = state->pending_widescreen;
    if (KdcHdEnabled() && !was_hd) KdcHdPackPrewarm();
    else if (!KdcHdEnabled() && was_hd) KdcHdPackUnload();
    (void)KdcExtraCoursesEnabled();
}

void KdcSettingAnswerLook(bool modern, bool *widescreen)
{
    KdcLauncherSettingsState state = {.pending = *KdcSettingsSaved(), .pending_widescreen = *widescreen};
    ChooseLook(&state, modern ? 0 : 1);
    Take(&state, widescreen);
}

bool KdcSettingWrite(const char *id, const char *option, int index, bool *widescreen)
{
    const char *package = "kdc.presentation";
    const struct Feature *feature = FindFeature(package, id);
    KdcSettingRow row;
    if (!KdcSettingRead(id, option, *widescreen, &row) || index < 0 || index >= row.count) return false;
    KdcLauncherSettingsState state = {.pending = *KdcSettingsSaved(), .pending_widescreen = *widescreen};
    state.pending_replays = state.pending.auto_record || state.pending.practice_ghost;
    const struct Setting *setting = option ? FindSetting(package, id, 0, option) : Strength(feature);
    if (!setting) (void)EnableFeature(&state, package, id, index);
    else if (!setting->choices) *Field(&state.pending, setting->field) = index;
    else if (setting->field == FIELD(preset)) ApplyPreset(&state, (KdcPreset)setting->choices[index].number);
    else if (option)
        *Field(&state.pending, setting->field) =
            (InOrder(setting, option) ? Ranked(setting, index) : &setting->choices[index])->number;
    else *Field(&state.pending, setting->field) = index ? Ranked(setting, index - 1)->number : 0;
    if (setting == NULL || setting->field != FIELD(preset)) state.pending.preset = PendingPreset(&state);
    Take(&state, widescreen);
    return true;
}
