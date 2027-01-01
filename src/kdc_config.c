/* The game's own settings file, its presets, and migration from the separate
 * kdc-*.cfg files that earlier versions wrote. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "character_archetypes.h"
#include "kdc_config.h"
#include "course_effects.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

typedef struct { const char *name; int value; } Name;

static const Name kSwitch[] = {{"off", 0}, {"on", 1}, {"0", 0}, {"1", 1}, {NULL, 0}};
static const Name kPresets[] = {{"custom", KDC_PRESET_CUSTOM}, {"classic", KDC_PRESET_CLASSIC},
                                {"modern", KDC_PRESET_MODERN}, {NULL, 0}};
static const Name kAspects[] = {{"auto", 0}, {"16:9", 1}, {"21:9", 2}, {"32:9", 3}, {NULL, 0}};
static const Name kHud[] = {{"centered", 0}, {"edges", 1}, {NULL, 0}};
static const Name kHudStyle[] = {{"classic", KDC_HUD_CLASSIC}, {"modern", KDC_HUD_MODERN}, {NULL, 0}};
static const Name kHudScale[] = {{"75", 75}, {"100", 100}, {"125", 125}, {"150", 150}, {NULL, 0}};
static const Name kSensitivity[] = {{"50", 50}, {"75", 75}, {"100", 100}, {"125", 125}, {"150", 150},
                                    {"200", 200}, {NULL, 0}};
static const Name kFps[] = {{"display", 0}, {"60", 60}, {"90", 90}, {"120", 120}, {"144", 144},
                            {"165", 165}, {"240", 240}, {"360", 360}, {NULL, 0}};
static const Name kShake[] = {{"off", KDC_SHAKE_OFF}, {"subtle", KDC_SHAKE_SUBTLE},
                              {"standard", KDC_SHAKE_STANDARD}, {NULL, 0}};
static const Name kMouse[] = {{"point", KDC_MOUSE_POINT}, {"slingshot", KDC_MOUSE_SLINGSHOT},
                              {"off", KDC_MOUSE_OFF}, {NULL, 0}};
static const Name kWheel[] = {{"loft", KDC_WHEEL_LOFT}, {"zoom", KDC_WHEEL_ZOOM}, {NULL, 0}};
static const Name kLens[] = {{"off", 0}, {"25", 25}, {"30", 30}, {"35", 35}, {"40", 40}, {NULL, 0}};
static const Name kLight[] = {{"off", KDC_LIGHT_OFF}, {"subtle", KDC_LIGHT_SUBTLE}, {"rich", KDC_LIGHT_RICH},
                              {NULL, 0}};
static const Name kSamples[] = {{"off", 0}, {"2x", 2}, {"4x", 4}, {NULL, 0}};
static const Name kTrail[] = {{"off", KDC_TRAIL_OFF}, {"subtle", KDC_TRAIL_SUBTLE},
                              {"vibrant", KDC_TRAIL_VIBRANT}, {"ability", KDC_TRAIL_ABILITY}, {NULL, 0}};
static const Name kColors[] = {{"original", KDC_COLOR_ORIGINAL}, {"pink", KDC_COLOR_PINK},
                               {"yellow", KDC_COLOR_YELLOW}, {"shadow", KDC_COLOR_SHADOW},
                               {"navy", KDC_COLOR_NAVY}, {"royal", KDC_COLOR_ROYAL}, {"mint", KDC_COLOR_MINT},
                               {"ice", KDC_COLOR_ICE}, {"coral", KDC_COLOR_CORAL},
                               {"custom", KDC_COLOR_CUSTOM}, {NULL, 0}};
static const Name kCharacters[] = {{"kirby", KDC_CHARACTER_KIRBY}, {"korby", KDC_CHARACTER_KORBY},
                                   {"kurvy", KDC_CHARACTER_KURVY},
                                   {"kippy", KDC_CHARACTER_KIPPY}, {NULL, 0}};
static const Name kStick[] = {{"zoom", KDC_STICK_ZOOMS}, {"tilt", KDC_STICK_TILTS}, {NULL, 0}};
static const Name kRetryKey[] = {{"backspace", KDC_RETRY_KEY_BACKSPACE}, {"r", KDC_RETRY_KEY_R},
                                 {"f12", KDC_RETRY_KEY_F12}, {"none", KDC_RETRY_KEY_NONE}, {NULL, 0}};
static const Name kRumble[] = {{"0", 0}, {"25", 25}, {"50", 50}, {"75", 75}, {"100", 100}, {NULL, 0}};
static const Name kRegions[] = {{"default", 0}, {"usa", 1}, {"japan", 2}, {NULL, 0}};

/* Not names at all: a whole number from 0 to the value here. */
static const Name kPercent[] = {{NULL, 100}}, kDegrees[] = {{NULL, 359}};

/* One line of the file. An option a preset decides has a value for each. */
typedef struct {
    const char *section, *key;
    size_t field;
    const Name *names;          /* NULL for a path */
    int initial;                /* without a file */
    bool decided;               /* by presets */
    int classic, modern;
} Option;

#define FIELD(name) offsetof(KdcSettings, name)
#define DECIDED(classic, modern) true, classic, modern
#define KEPT false, 0, 0

/* The initial values are the game as it was before this file existed, so a
 * run nobody configured (tests and scenarios among them) does not change. */
static const Option kOptions[] = {
    {"", "preset", FIELD(preset), kPresets, KDC_PRESET_CUSTOM, KEPT},
    {"", "look_offered", FIELD(look_offered), kSwitch, 0, KEPT},
    {"picture", "widescreen_ratio", FIELD(aspect), kAspects, 0, DECIDED(0, 0)},
    {"picture", "hud", FIELD(hud_edges), kHud, 0, DECIDED(0, 1)},
    {"picture", "hud_style", FIELD(hud_style), kHudStyle, KDC_HUD_CLASSIC,
     DECIDED(KDC_HUD_CLASSIC, KDC_HUD_MODERN)},
    {"picture", "hud_scale", FIELD(hud_scale), kHudScale, 100, KEPT},
    {"picture", "minimap", FIELD(minimap), kSwitch, 0, DECIDED(0, 1)},
    {"picture", "hud_numbers", FIELD(hud_numbers), kSwitch, 1, KEPT},
    {"picture", "hd_textures", FIELD(hd_textures), kSwitch, 0, DECIDED(0, 1)},
    {"picture", "smooth_presentation", FIELD(smooth), kSwitch, 0, DECIDED(0, 1)},
    {"picture", "presentation_rate", FIELD(fps), kFps, 0, DECIDED(0, 0)},
    {"picture", "trajectory_ribbon", FIELD(trajectory_ribbon), kSwitch, 0, DECIDED(0, 1)},
    {"picture", "screen_shake", FIELD(screen_shake), kShake, KDC_SHAKE_OFF,
     DECIDED(KDC_SHAKE_OFF, KDC_SHAKE_STANDARD)},
    {"diorama", "lighting", FIELD(lighting), kLight, KDC_LIGHT_OFF, DECIDED(KDC_LIGHT_OFF, KDC_LIGHT_RICH)},
    {"diorama", "contact_shadows", FIELD(contact_shadows), kSwitch, 0, DECIDED(0, 1)},
    {"diorama", "sky_360", FIELD(sky), kSwitch, 0, DECIDED(0, 1)},
    {"diorama", "particles", FIELD(particles), kSwitch, 0, DECIDED(0, 1)},
    {"diorama", "ball_trail", FIELD(trail), kTrail, KDC_TRAIL_OFF, DECIDED(KDC_TRAIL_OFF, KDC_TRAIL_VIBRANT)},
    {"diorama", "props_3d", FIELD(props_3d), kSwitch, 0, DECIDED(0, 1)},
    {"diorama", "smooth_edges", FIELD(smooth_edges), kSamples, 0, DECIDED(0, 4)},
    {"players", "player_colors", FIELD(player_colors), kSwitch, 0, KEPT},
    {"players", "player1_color", FIELD(look[0].color), kColors, KDC_COLOR_NAVY, KEPT},
    {"players", "player1_hue", FIELD(look[0].hue), kDegrees, 200, KEPT},
    {"players", "player1_tint", FIELD(look[0].tint), kPercent, 100, KEPT},
    {"players", "player2_color", FIELD(look[1].color), kColors, KDC_COLOR_ORIGINAL, KEPT},
    {"players", "player2_hue", FIELD(look[1].hue), kDegrees, 30, KEPT},
    {"players", "player2_tint", FIELD(look[1].tint), kPercent, 100, KEPT},
    {"controls", "orbit_camera", FIELD(orbit), kSwitch, 1, DECIDED(0, 1)},
    {"controls", "camera_perspective", FIELD(camera_perspective), kLens, 0, DECIDED(0, 25)},
    {"controls", "camera_sensitivity", FIELD(camera_sensitivity), kSensitivity, 100, KEPT},
    {"controls", "camera_follows_shot", FIELD(camera_shot), kSwitch, 0, DECIDED(0, 1)},
    {"controls", "hole_flyover", FIELD(flyover), kSwitch, 0, DECIDED(0, 1)},
    {"controls", "menu_on_escape", FIELD(menu_key), kSwitch, 1, KEPT},
    {"controls", "right_stick", FIELD(right_stick), kStick, KDC_STICK_ZOOMS,
     DECIDED(KDC_STICK_ZOOMS, KDC_STICK_ZOOMS)},
    {"controls", "modern_aim", FIELD(modern_aim), kSwitch, 0, DECIDED(0, 1)},
    {"controls", "mouse_aim", FIELD(mouse_aim), kMouse, KDC_MOUSE_POINT,
     DECIDED(KDC_MOUSE_POINT, KDC_MOUSE_POINT)},
    {"controls", "mouse_wheel", FIELD(mouse_wheel), kWheel, KDC_WHEEL_LOFT,
     DECIDED(KDC_WHEEL_LOFT, KDC_WHEEL_LOFT)},
    {"controls", "rumble", FIELD(rumble), kRumble, 0, DECIDED(0, 100)},
    {"play", "faster_transitions", FIELD(faster_transitions), kSwitch, 0, DECIDED(0, 1)},
    {"play", "quick_retry", FIELD(quick_retry), kSwitch, 0, DECIDED(0, 1)},
    {"play", "retry_key", FIELD(retry_key), kRetryKey, KDC_RETRY_KEY_BACKSPACE, KEPT},
    {"play", "record_replays", FIELD(auto_record), kSwitch, 0, DECIDED(0, 1)},
    {"play", "practice_ghost", FIELD(practice_ghost), kSwitch, 0, DECIDED(0, 0)},
    {"play", "extra_courses", FIELD(extra_courses), kSwitch, 0, KEPT},
    {"play", "netplay_course", FIELD(netplay_course), NULL, 0, KEPT},
    {"sound", "separate_volumes", FIELD(volumes), kSwitch, 0, KEPT},
    {"sound", "music_volume", FIELD(music_volume), kPercent, 100, KEPT},
    {"sound", "effects_volume", FIELD(effects_volume), kPercent, 100, KEPT},
    {"sound", "spatial_effects", FIELD(spatial_effects), kSwitch, 0, DECIDED(0, 1)},
    {"assists", "casual_mode", FIELD(casual), kSwitch, 0, DECIDED(0, 0)},
    {"assists", "hold_to_keep_ability", FIELD(hold_ability), kSwitch, 0, DECIDED(0, 0)},
    {"assists", "true_physics_preview", FIELD(true_physics), kSwitch, 0, DECIDED(0, 0)},
    {"assists", "characters", FIELD(characters), kSwitch, 0, DECIDED(0, 0)},
    {"assists", "player1_character", FIELD(character[0]), kCharacters, KDC_CHARACTER_KORBY,
     DECIDED(KDC_CHARACTER_KORBY, KDC_CHARACTER_KORBY)},
    {"assists", "player2_character", FIELD(character[1]), kCharacters, KDC_CHARACTER_KIRBY,
     DECIDED(KDC_CHARACTER_KIRBY, KDC_CHARACTER_KIRBY)},
    {"files", "course_pack", FIELD(course_pack), NULL, 0, KEPT},
    {"files", "interface_pack_enabled", FIELD(hd_pack), kSwitch, 1, KEPT},
    {"files", "interface_pack", FIELD(hd_pack_path), NULL, 0, KEPT},
    {"files", "soundtrack_enabled", FIELD(soundtrack), kSwitch, 0, KEPT},
    {"files", "soundtrack", FIELD(soundtrack_path), NULL, 0, KEPT},
    {"files", "model_pack_enabled", FIELD(models), kSwitch, 0, KEPT},
    {"files", "model_pack", FIELD(model_pack_path), NULL, 0, KEPT},
    {"files", "regional_scenes", FIELD(regions), kSwitch, 0, KEPT},
    {"files", "title_screen", FIELD(region_title), kRegions, 0, KEPT},
    {"files", "idle_intro", FIELD(region_intro), kRegions, 0, KEPT},
    {"files", "companion_rom", FIELD(companion_rom), NULL, 0, KEPT},
};
enum { kOptionCount = sizeof(kOptions) / sizeof(kOptions[0]) };

static const char kDefaultPack[] = "kdc-hd-ui.pack";

static KdcSettings saved, current;
static bool loaded, configured;
static KdcPreset session_preset = KDC_PRESET_CUSTOM;

static int *Number(KdcSettings *s, const Option *o) { return (int *)((char *)s + o->field); }
static char *Text(KdcSettings *s, const Option *o) { return (char *)s + o->field; }

static bool Lookup(const Name *names, const char *text, int *value)
{
    if (!names->name) {
        char *rest;
        const long number = strtol(text, &rest, 10);
        if (rest == text || *rest || number < 0 || number > names->value) return false;
        *value = (int)number;
        return true;
    }
    for (; names->name; ++names)
        if (!strcmp(names->name, text)) { *value = names->value; return true; }
    return false;
}

static const char *NameOf(const Name *names, int value)
{
    if (!names->name) {
        static char text[4];
        if (value < 0 || value > names->value) return NULL;
        snprintf(text, sizeof(text), "%u", (unsigned)value % 1000);
        return text;
    }
    for (; names->name; ++names)
        if (names->value == value) return names->name;
    return NULL;
}

static void Initial(KdcSettings *s)
{
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < kOptionCount; ++i)
        if (kOptions[i].names) *Number(s, &kOptions[i]) = kOptions[i].initial;
    memcpy(s->hd_pack_path, kDefaultPack, sizeof(kDefaultPack));
}

const char *KdcPresetId(KdcPreset preset)
{
    const char *name = NameOf(kPresets, preset);
    return name ? name : kPresets[0].name;
}

bool KdcPresetFromId(const char *id, KdcPreset *preset)
{
    int value;
    if (!id || !preset || !Lookup(kPresets, id, &value)) return false;
    *preset = (KdcPreset)value;
    return true;
}

static int Decided(const Option *option, KdcPreset preset)
{
    return preset == KDC_PRESET_MODERN ? option->modern : option->classic;
}

void KdcSettingsApplyPreset(KdcSettings *settings, KdcPreset preset, bool *widescreen)
{
    settings->preset = preset;
    if (preset == KDC_PRESET_CUSTOM) return;
    settings->look_offered = 1;
    for (int i = 0; i < kOptionCount; ++i)
        if (kOptions[i].decided) *Number(settings, &kOptions[i]) = Decided(&kOptions[i], preset);
    if (widescreen) *widescreen = preset == KDC_PRESET_MODERN;
}

void KdcSettingsModernize(KdcSettings *settings, bool *widescreen)
{
    for (int i = 0; i < kOptionCount; ++i)
        if (kOptions[i].decided && kOptions[i].classic != kOptions[i].modern)
            *Number(settings, &kOptions[i]) = kOptions[i].modern;
    settings->look_offered = 1;
    if (widescreen) *widescreen = true;
    settings->preset = KDC_PRESET_MODERN;
    settings->preset = KdcSettingsPreset(settings, true);
}

/* Solid shapes, and what they are drawn with. */
static bool Has3dLook(const KdcSettings *s) { return s->props_3d && s->hd_textures && s->orbit; }

bool KdcSettingsOfferLook(void)
{
#ifdef __ANDROID__
    return false; /* its presenter cannot draw the look */
#else
    return !KdcSettingsSaved()->look_offered && session_preset == KDC_PRESET_CUSTOM;
#endif
}

KdcPreset KdcSettingsPreset(const KdcSettings *settings, bool widescreen)
{
    const KdcPreset preset = (KdcPreset)settings->preset;
    if (preset == KDC_PRESET_CUSTOM || widescreen != (preset == KDC_PRESET_MODERN))
        return KDC_PRESET_CUSTOM;
    for (int i = 0; i < kOptionCount; ++i)
        if (kOptions[i].decided &&
            *Number((KdcSettings *)settings, &kOptions[i]) != Decided(&kOptions[i], preset))
            return KDC_PRESET_CUSTOM;
    return preset;
}

static char *Trim(char *text)
{
    while (*text == ' ' || *text == '\t') ++text;
    size_t length = strlen(text);
    while (length && (text[length - 1] == ' ' || text[length - 1] == '\t' || text[length - 1] == '\r'))
        text[--length] = '\0';
    return text;
}

/* Reads a whole settings file. A value that cannot be understood keeps its
 * initial value; a file without a version is not one of ours. */
static bool Parse(char *text, KdcSettings *out)
{
    KdcSettings s;
    Initial(&s);
    bool version = false;
    if (!strncmp(text, "\xef\xbb\xbf", 3)) text += 3; /* Some editors add a byte order mark. */
    for (char *line = text, *end; (end = strchr(line, '\n')) != NULL; line = end + 1) {
        /* A last line without its newline was cut short, so it is not read. */
        *end = '\0';
        char *key = Trim(line), *equals = strchr(key, '=');
        if (*key == '#' || *key == ';' || *key == '[' || !equals) continue;
        *equals = '\0';
        key = Trim(key);
        char *value = Trim(equals + 1);
        if (!strcmp(key, "version")) {
            char *rest;
            long number = strtol(value, &rest, 10);
            version = *value && !*rest && number >= 1;
            continue;
        }
        for (int i = 0; i < kOptionCount; ++i) {
            const Option *option = &kOptions[i];
            if (strcmp(option->key, key)) continue;
            int number;
            if (!option->names) {
                if (strlen(value) < KDC_SETTINGS_PATH_MAX) strcpy(Text(&s, option), value);
            } else if (Lookup(option->names, value, &number)) {
                *Number(&s, option) = number;
            }
            break;
        }
    }
    if (!version) return false;
    *out = s;
    return true;
}

static char *ReadText(const char *path, bool *exists)
{
    FILE *file = fopen(path, "rb");
    *exists = file || errno != ENOENT;
    if (!file) return NULL;
    enum { kLimit = 64 * 1024 };
    char *text = malloc(kLimit + 1);
    size_t length = text ? fread(text, 1, kLimit + 1, file) : 0;
    bool ok = text && length <= kLimit && !ferror(file) && !memchr(text, 0, length);
    fclose(file);
    if (!ok) { free(text); return NULL; }
    text[length] = '\0';
    return text;
}

/* The first line of an older settings file, or the second. */
static bool OldLine(const char *path, int number, char *out, size_t size)
{
    bool exists;
    char *text = ReadText(path, &exists);
    if (!text) return false;
    char *line = text;
    while (number-- && line) {
        line = strchr(line, '\n');
        if (line) ++line;
    }
    bool ok = line != NULL;
    if (ok) {
        line[strcspn(line, "\r\n")] = '\0';
        ok = strlen(line) < size;
        if (ok) strcpy(out, line);
    }
    free(text);
    return ok;
}

static bool OldNumbers(const char *path, int *a, int *b, int *c)
{
    char line[64];
    if (!OldLine(path, 0, line, sizeof(line))) return false;
    int extra, got = sscanf(line, "%d %d %d", a, b, c ? c : &extra);
    return got == (c ? 3 : 2);
}

static bool Exists(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file) fclose(file);
    return file != NULL;
}

/* Each older file held one feature. They are read once, never written. */
static bool Migrate(KdcSettings *s)
{
    static const char *const files[] = {
        "kdc-widescreen.cfg", "kdc-hud.cfg", "kdc-presentation.cfg", "kdc-hd.cfg", "kdc-camera.cfg",
        "kdc-transitions.cfg", "kdc-replays.cfg", "kdc-courses.cfg", "kdc-hd-ui.cfg", "kdc-regions.cfg",
    };
    bool any = false;
    for (unsigned i = 0; i < sizeof(files) / sizeof(files[0]); ++i) any |= Exists(files[i]);
    if (!any) return false;

    char line[64];
    int a, b, c;
    if (OldLine("kdc-widescreen.cfg", 0, line, sizeof(line))) (void)Lookup(kAspects, line, &s->aspect);
    if (OldLine("kdc-hud.cfg", 0, line, sizeof(line))) (void)Lookup(kHud, line, &s->hud_edges);
    if (OldNumbers("kdc-presentation.cfg", &a, &b, NULL) && NameOf(kFps, b)) {
        s->smooth = a == 1;
        s->fps = b;
    }
    if (OldLine("kdc-hd.cfg", 0, line, sizeof(line))) s->hd_textures = line[0] == '1';
    if (OldLine("kdc-camera.cfg", 0, line, sizeof(line))) s->orbit = line[0] != '0';
    if (OldLine("kdc-transitions.cfg", 0, line, sizeof(line))) s->faster_transitions = line[0] == '1';
    if (OldNumbers("kdc-replays.cfg", &a, &b, NULL)) {
        s->auto_record = a == 1;
        s->practice_ghost = b == 1;
    }
    if (OldLine("kdc-courses.cfg", 0, line, sizeof(line))) {
        s->extra_courses = line[0] == '1';
        (void)OldLine("kdc-courses.cfg", 1, s->course_pack, sizeof(s->course_pack));
    }
    if (OldLine("kdc-hd-ui.cfg", 0, line, sizeof(line)) && (!strcmp(line, "0") || !strcmp(line, "1"))) {
        s->hd_pack = line[0] == '1';
        s->hd_pack_path[0] = '\0';
        (void)OldLine("kdc-hd-ui.cfg", 1, s->hd_pack_path, sizeof(s->hd_pack_path));
    } else if (Exists("kdc-hd-ui.cfg")) {
        s->hd_pack_path[0] = '\0';
    }
    if (OldNumbers("kdc-regions.cfg", &a, &b, &c) && (a == 0 || a == 1) &&
        NameOf(kRegions, b) && NameOf(kRegions, c)) {
        s->regions = a;
        s->region_title = b;
        s->region_intro = c;
        (void)OldLine("kdc-regions.cfg", 1, s->companion_rom, sizeof(s->companion_rom));
    }
    return true;
}

static bool Write(const KdcSettings *settings)
{
    for (int i = 0; i < kOptionCount; ++i) {
        const Option *option = &kOptions[i];
        if (option->names ? !NameOf(option->names, *Number((KdcSettings *)settings, option))
                          : strpbrk(Text((KdcSettings *)settings, option), "\r\n") != NULL) return false;
    }
#ifdef _WIN32
    wchar_t temporary[MAX_PATH];
    if (!GetTempFileNameW(L".", L"kst", 0, temporary)) return false;
    FILE *file = _wfopen(temporary, L"wb");
#else
    char temporary[] = KDC_SETTINGS_FILE ".XXXXXX";
    const int fd = mkstemp(temporary);
    if (fd < 0) return false;
    FILE *file = fdopen(fd, "wb");
    if (!file) close(fd);
#endif
    bool ok = file && fprintf(file, "# Kirby's Dream Course settings. The launcher's Mods page edits this file.\n"
                                    "version = %d\n", KDC_SETTINGS_VERSION) > 0;
    const char *section = "";
    for (int i = 0; ok && i < kOptionCount; ++i) {
        const Option *option = &kOptions[i];
        if (strcmp(section, option->section)) {
            section = option->section;
            ok = fprintf(file, "\n[%s]\n", section) > 0;
        }
        const char *value = option->names ? NameOf(option->names, *Number((KdcSettings *)settings, option))
                                          : Text((KdcSettings *)settings, option);
        ok = ok && fprintf(file, "%s = %s\n", option->key, value) > 0;
    }
#ifndef _WIN32
    if (ok) ok = fflush(file) == 0 && fsync(fileno(file)) == 0 && fchmod(fileno(file), 0644) == 0;
#endif
    if (file && fclose(file) != 0) ok = false;
#ifdef _WIN32
    if (ok) ok = MoveFileExW(temporary, L"" KDC_SETTINGS_FILE,
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) DeleteFileW(temporary);
#else
    if (ok) ok = rename(temporary, KDC_SETTINGS_FILE) == 0;
    if (!ok) remove(temporary);
#endif
    return ok;
}

static void UpdateCurrent(void)
{
    /* Who turns the look off again has seen it. */
    if (Has3dLook(&saved)) saved.look_offered = 1;
    current = saved;
    if (session_preset != KDC_PRESET_CUSTOM) KdcSettingsApplyPreset(&current, session_preset, NULL);
}

static void Load(void)
{
    if (loaded) return;
    loaded = true;
    configured = false;
    Initial(&saved);
    bool exists;
    char *text = ReadText(KDC_SETTINGS_FILE, &exists);
    if (exists) {
        configured = true;
        if (!text || !Parse(text, &saved))
            fputs("Settings: " KDC_SETTINGS_FILE " could not be read; using the defaults.\n", stderr);
        free(text);
    } else if (Migrate(&saved)) {
        configured = true;
        if (!Write(&saved))
            fputs("Settings: could not write " KDC_SETTINGS_FILE "; the older files will be read again.\n", stderr);
    }
    UpdateCurrent();
}

const KdcSettings *KdcSettingsCurrent(void) { Load(); return &current; }
const KdcSettings *KdcSettingsSaved(void) { Load(); return &saved; }
bool KdcSettingsConfigured(void) { Load(); return configured; }

bool KdcSettingsSave(const KdcSettings *settings)
{
    Load();
    if (!Write(settings)) return false;
    /* The argument may be the saved settings themselves. */
    memmove(&saved, settings, sizeof(saved));
    configured = true;
    UpdateCurrent();
    return true;
}

void KdcSettingsUse(const KdcSettings *settings)
{
    Load();
    memmove(&saved, settings, sizeof(saved));
    UpdateCurrent();
}

bool KdcSettingsSetPracticeGhost(bool enabled)
{
    KdcSettings settings = *KdcSettingsSaved();
    settings.practice_ghost = enabled;
    const bool ok = KdcSettingsSave(&settings);
    current.practice_ghost = enabled;
    return ok;
}

bool KdcSettingsParseArgs(int *argc, char **argv)
{
    int out = 1;
    for (int i = 1; i < *argc; ++i) {
        const char *value = NULL;
        if (!strcmp(argv[i], "--preset")) value = i + 1 < *argc ? argv[++i] : "";
        else if (!strncmp(argv[i], "--preset=", 9)) value = argv[i] + 9;
        if (!value) { argv[out++] = argv[i]; continue; }
        KdcPreset preset;
        if (!KdcPresetFromId(value, &preset) || preset == KDC_PRESET_CUSTOM) {
            fputs("--preset requires classic or modern\n", stderr);
            return false;
        }
        session_preset = preset;
        if (loaded) UpdateCurrent();
    }
    argv[out] = NULL;
    *argc = out;
    return true;
}

bool KdcSettingsWidescreen(bool from_config)
{
    return session_preset == KDC_PRESET_CUSTOM ? from_config : session_preset == KDC_PRESET_MODERN;
}

void KdcSettingsForget(void)
{
    loaded = configured = false;
    session_preset = KDC_PRESET_CUSTOM;
}
