/* See game_models.h. */
#include "game_models.h"

#include "course_props.h"
#include "kdc_config.h"
#include "model_pack.h"
#include "pack_reader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char default_folder[KDC_PACK_PATH_MAX];
static char loaded_path[KDC_SETTINGS_PATH_MAX];
static bool loaded_on;
static KdcModelPack *pack;

void KdcGameModelsSetFolder(const char *folder) { snprintf(default_folder, sizeof(default_folder), "%s", folder); }

/* KDC_MODEL_PACK, the chosen pack, or the first in the folder. Empty if there is none. */
static void Resolve(const char *chosen, char *path, size_t size)
{
    const char *forced = getenv("KDC_MODEL_PACK");
    if (forced && *forced) snprintf(path, size, "%s", forced);
    else if (*chosen) snprintf(path, size, "%s", chosen);
    else if (!KdcPackFind(default_folder, "manifest.json", path, size)) *path = '\0';
}

void KdcGameModelsFollow(const KdcSettings *settings)
{
    const char *forced = getenv("KDC_MODEL_PACK");
    const bool on = settings->props_3d && (settings->models || (forced && *forced));
    if (on == loaded_on && !strcmp(loaded_path, settings->model_pack_path)) return;
    loaded_on = on;
    snprintf(loaded_path, sizeof(loaded_path), "%s", settings->model_pack_path);
    KdcPropsSetPack(NULL);
    KdcModelPackFree(pack);
    pack = NULL;
    char path[KDC_PACK_PATH_MAX] = "", error[256] = "";
    if (on) Resolve(settings->model_pack_path, path, sizeof(path));
    if (!*path) return;
    pack = KdcModelPackLoad(path, error, sizeof(error));
    if (*error) fprintf(stderr, "Models: %s\n", error);
    if (pack) fprintf(stderr, "Models: %s, %u models\n", KdcModelPackName(pack), KdcModelPackCount(pack, NULL));
    KdcPropsSetPack(pack);
}

bool KdcGameModelsInspect(const char *chosen, char *status, size_t size)
{
    char path[KDC_PACK_PATH_MAX] = "", error[256] = "";
    Resolve(chosen, path, sizeof(path));
    if (!*path) {
        snprintf(status, size, "Choose a manifest.json, or put a pack into the models folder.");
        return false;
    }
    KdcModelPack *found = KdcModelPackLoad(path, error, sizeof(error));
    if (!found) {
        snprintf(status, size, "%s", *error ? error : "No model of this pack can be used.");
        return false;
    }
    unsigned rejected;
    const unsigned count = KdcModelPackCount(found, &rejected);
    if (rejected) snprintf(status, size, "%.60s: %u models, %u left out. %s", KdcModelPackName(found), count, rejected, error);
    else snprintf(status, size, "%.60s: %u models.", KdcModelPackName(found), count);
    KdcModelPackFree(found);
    return true;
}
