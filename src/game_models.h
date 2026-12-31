#ifndef KDC_GAME_MODELS_H
#define KDC_GAME_MODELS_H

/* The player's pack of models: which one, and loading it. docs/models.md. */

#include "kdc_config.h"

#include <stdbool.h>
#include <stddef.h>

/* Where packs are looked for when none is chosen. */
void KdcGameModelsSetFolder(const char *folder);
/* Before a frame: loads or drops the pack after the settings change. */
void KdcGameModelsFollow(const KdcSettings *settings);
/* For the launcher: checks the pack that would be used. `path` may be empty. */
bool KdcGameModelsInspect(const char *path, char *status, size_t size);

#endif
