#pragma once

#include <stdbool.h>

struct RecompLauncherCModProvider;
struct RecompLauncherCGameInfo;

void KdcConfigureLauncher(struct RecompLauncherCGameInfo *info);

/* Zero follows the drawable; other values select a fixed display ratio. */
int KdcWidescreenAspect(void);
bool KdcOrbitEnabled(void);
bool KdcHudEdges(void);
bool KdcHighRefreshEnabled(void);
int KdcPresentationFps(void);
/* The saved HD textures choice (hd_textures in kdc-settings.ini); off unless enabled. */
bool KdcHdTexturesEnabled(void);
bool KdcFasterTransitionsEnabled(void);
bool KdcExtraCoursesEnabled(void);
/* Replays (kdc-settings.ini): both default off so an unconfigured boot is
 * byte-identical to a build without the feature. */
bool KdcReplaysAutoRecordEnabled(void);
bool KdcReplaysPracticeGhostEnabled(void);
/* Live in-game toggle: updates the cached setting and persists it. */
void KdcReplaysSetPracticeGhostEnabled(bool enabled);

/* A setting of the launcher's page as the menu in the game shows it: the values it can have, in
 * a row. A feature with a strength is one row, with Off first. */
typedef struct {
    const char *label, *description;
    int index, count;        /* of the values; a number's count is its largest value plus one */
    bool number;             /* percent */
    char value[48];
} KdcSettingRow;
/* `option` is NULL for the feature itself. False when there is no such setting here. */
bool KdcSettingRead(const char *feature, const char *option, bool widescreen, KdcSettingRow *row);
/* Applies at once, and is written with KdcSettingsSave(KdcSettingsSaved()). */
bool KdcSettingWrite(const char *feature, const char *option, int index, bool *widescreen);
/* The answer to look_offer.h's question, applied and to be written the same way. */
void KdcSettingAnswerLook(bool modern, bool *widescreen);

/* NULL accepts the exact raw image; otherwise returns a player-facing reason. */
const char *KdcValidateRomPath(const char *path, const char *rom_sha256);

const struct RecompLauncherCModProvider *KdcLauncherSettings(bool *widescreen,
                                                          const char *rom_sha256);
