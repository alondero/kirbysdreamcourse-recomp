#ifndef KDC_CONFIG_H
#define KDC_CONFIG_H

#include "player_cosmetics.h"

#include <stdbool.h>

/* Every setting the game owns, in one file: kdc-settings.ini in the active
 * data directory (the installation, --portable or --data). The host keeps its
 * own window, renderer, sound and input settings in config.ini, including
 * whether widescreen is on. */
#define KDC_SETTINGS_FILE "kdc-settings.ini"

enum {
    KDC_SETTINGS_VERSION = 1,
    KDC_SETTINGS_PATH_MAX = 1024,
};

typedef enum {
    KDC_PRESET_CUSTOM,
    KDC_PRESET_CLASSIC,
    KDC_PRESET_MODERN,
    KDC_PRESET_COUNT
} KdcPreset;

enum { KDC_SHAKE_OFF, KDC_SHAKE_SUBTLE, KDC_SHAKE_STANDARD };
enum { KDC_MOUSE_POINT, KDC_MOUSE_SLINGSHOT, KDC_MOUSE_OFF };
enum { KDC_WHEEL_LOFT, KDC_WHEEL_ZOOM };
enum { KDC_HUD_CLASSIC, KDC_HUD_MODERN };
enum { KDC_STICK_ZOOMS, KDC_STICK_TILTS };
enum { KDC_RETRY_KEY_BACKSPACE, KDC_RETRY_KEY_R, KDC_RETRY_KEY_F12, KDC_RETRY_KEY_NONE };

typedef struct {
    int preset;                 /* KdcPreset: the label, not a source of values */
    int look_offered;           /* the player has answered for, or has seen, the 3D look */
    /* Picture. */
    int aspect;                 /* 0 fit window, 1 16:9, 2 21:9, 3 32:9 */
    int hud_edges;
    int hud_style;              /* KDC_HUD_*: docs/modern-hud.md */
    int hud_scale;              /* percent */
    int minimap;
    int hud_numbers;            /* the power of a shot in percent */
    int hd_textures;
    int smooth;                 /* interpolated presentation */
    int fps;                    /* 0 display, or frames per second */
    int trajectory_ribbon;
    int screen_shake;           /* KDC_SHAKE_* */
    /* The course as a diorama: docs/diorama.md. */
    int lighting;               /* KDC_LIGHT_* of course_effects.h */
    int contact_shadows;
    int sky;                    /* the 360-degree sky instead of the wallpaper */
    int particles;
    int trail;                  /* KDC_TRAIL_* */
    int props_3d;               /* a solid ball, stars, cup, bumpers and warps: docs/models.md */
    int smooth_edges;           /* samples in each pixel: 0, 2 or 4 */
    /* Sound: docs/soundtracks.md. */
    int volumes;                /* the two below count */
    int music_volume, effects_volume; /* percent */
    int spatial_effects;        /* effects come from where the ball is */
    int soundtrack;             /* a pack in place of the original music */
    /* Colors of the players: docs/player-colors.md. */
    int player_colors;          /* the two below count */
    KdcPlayerLook look[2];
    /* Camera and controls. */
    int orbit;
    int camera_perspective;     /* field of view in degrees; 0 for the original projection */
    int camera_sensitivity;     /* percent */
    int flyover;                /* a look at the hole before it starts */
    int camera_shot;            /* lean in as the ball rolls up to the cup */
    int right_stick;            /* KDC_STICK_*: what up and down do */
    int modern_aim;
    int mouse_aim;              /* KDC_MOUSE_* */
    int mouse_wheel;            /* KDC_WHEEL_* */
    int rumble;                 /* percent: 0, 25, 50, 75 or 100 */
    /* Play. */
    int faster_transitions;
    int quick_retry;
    int menu_key;               /* Escape opens the menu of the game */
    int retry_key;              /* KDC_RETRY_KEY_* */
    int auto_record;
    int practice_ghost;
    int extra_courses;
    char netplay_course[KDC_SETTINGS_PATH_MAX]; /* what a host offers: netplay_courses.h */
    /* Assists: they change what a player can do, so replays carry them. */
    int casual;
    int hold_ability;
    int true_physics;
    int characters;             /* the two below count: docs/characters.md */
    int character[2];           /* KDC_CHARACTER_* */
    /* Files the player supplies. */
    int hd_pack;
    int models;                 /* a pack of models in place of the built-in shapes */
    int regions, region_title, region_intro; /* KdcRomRegion */
    char course_pack[KDC_SETTINGS_PATH_MAX];
    char hd_pack_path[KDC_SETTINGS_PATH_MAX];
    char soundtrack_path[KDC_SETTINGS_PATH_MAX]; /* empty: the first in the soundtracks folder */
    char model_pack_path[KDC_SETTINGS_PATH_MAX]; /* empty: the first in the models folder */
    char companion_rom[KDC_SETTINGS_PATH_MAX];
} KdcSettings;

/* What the game uses now: the saved settings under any --preset. */
const KdcSettings *KdcSettingsCurrent(void);
/* What the file holds, which is what the launcher edits. */
const KdcSettings *KdcSettingsSaved(void);
/* False until a file exists or an older install's files were migrated. */
bool KdcSettingsConfigured(void);
/* Writes a temporary file, then replaces the old one. On failure the old file
 * and the settings in use are unchanged. */
bool KdcSettingsSave(const KdcSettings *settings);

/* Use these at once without writing them: for a control that the player is still moving.
 * KdcSettingsSave(KdcSettingsSaved()) writes them. */
void KdcSettingsUse(const KdcSettings *settings);

/* The one setting a player also changes during play. It takes effect even when
 * it cannot be saved. */
bool KdcSettingsSetPracticeGhost(bool enabled);

/* Sets every option a preset decides and leaves the player's files alone. */
void KdcSettingsApplyPreset(KdcSettings *settings, KdcPreset preset, bool *widescreen);
/* The modern preset for somebody who has played before: only what the presets differ in. What
 * both leave alone stays, above all the assists, some of which have a save of their own. */
void KdcSettingsModernize(KdcSettings *settings, bool *widescreen);
/* Should this player be asked once whether they want the 3D look? Those who came from a version
 * without it are; those who have it on, chose a preset since, or play with --preset are not. */
bool KdcSettingsOfferLook(void);
/* The stored label, or custom once any option differs from that preset. */
KdcPreset KdcSettingsPreset(const KdcSettings *settings, bool widescreen);
const char *KdcPresetId(KdcPreset preset);
bool KdcPresetFromId(const char *id, KdcPreset *preset);

/* --preset classic|modern plays this session with a preset and saves nothing.
 * Returns false after reporting a bad argument. */
bool KdcSettingsParseArgs(int *argc, char **argv);
/* Whether to widen the picture, given what config.ini says. */
bool KdcSettingsWidescreen(bool configured);

/* For fixtures: forget everything read so far. */
void KdcSettingsForget(void);

#endif
