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

/* NULL accepts the exact raw image; otherwise returns a player-facing reason. */
const char *KdcValidateRomPath(const char *path, const char *rom_sha256);

const struct RecompLauncherCModProvider *KdcLauncherSettings(bool *widescreen,
                                                          const char *rom_sha256);
