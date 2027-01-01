#include "game_audio.h"
#include "launcher_settings.h"
#include "kdc_config.h"
#include "course_pack.h"
#include "hd_pack.h"
#include "hd_textures.h"
#include "rom_region.h"
#include "recomp_launcher.h"
#include "saved_course_stub.h"
#include "common/sha256.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #condition, __FILE__, __LINE__); \
        return 1; \
    } \
} while (0)

static unsigned rom_hashes;
static const char package_id[] = "kdc.presentation";
static const char pack_id[] = "hd-interface-pack";
static const char regions_id[] = "regional-scenes";
static const char courses_id[] = "extra-courses";
static const char course_resource_id[] = "grumps-dream-course";
static const char pack_path[] = "interface \xc3\xa9.pack";

void __real_recompui_sha256_compute(const uint8_t *data, size_t size, uint8_t out[32]);

void __wrap_recompui_sha256_compute(const uint8_t *data, size_t size, uint8_t out[32])
{
    ++rom_hashes;
    __real_recompui_sha256_compute(data, size, out);
}

bool KdcHdEnabled(void) { return KdcHdTexturesEnabled(); }

/* Packs have their own test: tests/test_audio_pack.py. */
bool KdcGameAudioInspect(const char *path, char *status, size_t size)
{
    snprintf(status, size, "%s", *path ? "Pack checked." : "No pack.");
    return *path != 0;
}

bool KdcGameModelsInspect(const char *path, char *status, size_t size)
{
    return KdcGameAudioInspect(path, status, size);
}

static bool FindFeature(const RecompLauncherCModProvider *provider, const char *id,
                        RecompLauncherCModFeature *feature)
{
    for (int i = 0; provider->feature_get(provider->ctx, i, feature); ++i)
        if (!strcmp(feature->id, id)) return true;
    return false;
}

int main(int argc, char **argv)
{
    CHECK(argc == 5 || argc == 6 || argc == 7);
    if (argc == 7) {
        CHECK(KdcFasterTransitionsEnabled());
        CHECK(KdcExtraCoursesEnabled());
        CHECK(KdcWidescreenAspect() == 2);
        CHECK(KdcHudEdges());
        CHECK(KdcHighRefreshEnabled() && KdcPresentationFps() == 144);
        CHECK(!KdcHdTexturesEnabled());
        bool widescreen = false;
        const RecompLauncherCModProvider *provider = KdcLauncherSettings(&widescreen, argv[2]);
        RecompLauncherCModResource resource;
        CHECK(provider->feature_resource_get(provider->ctx, package_id, pack_id, 0, &resource));
        if (!strcmp(argv[5], "reload")) {
            CHECK(resource.verified && !strcmp(resource.path, pack_path));
            CHECK(!KdcHdPackAvailable());
            KdcHdPackPrewarm();
            CHECK(KdcHdPackAvailable());
        } else if (!strcmp(argv[5], "clear")) {
            CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", ""));
            CHECK(provider->commit(provider->ctx, argv[1]));
            CHECK(provider->feature_resource_get(provider->ctx, package_id, pack_id, 0, &resource));
            CHECK(!resource.path[0] && !resource.verified);
        } else {
            CHECK(!strcmp(argv[5], "override"));
            CHECK(resource.verified && !resource.path[0]);
            CHECK(strstr(resource.status, "KDC_HD_PACK"));
            CHECK(provider->feature_enable(provider->ctx, package_id, pack_id, 0));
            CHECK(provider->feature_enable(provider->ctx, package_id, "hd_textures", 1));
            CHECK(provider->commit(provider->ctx, argv[1]));
            CHECK(KdcHdPackAvailable());
        }
        return 0;
    }
    RecompLauncherCGameInfo info = {.has_run_ahead = 1, .has_renderer = 1};
    KdcConfigureLauncher(&info);
    CHECK(!info.has_run_ahead && info.has_renderer && !info.audio_frequency_locked);
    CHECK(!info.disc_selection_locked);
    info.in_session = 1;
    KdcConfigureLauncher(&info);
    CHECK(!info.has_renderer && info.audio_frequency_locked && info.disc_selection_locked);
    const char *rom = argv[1], *hash = argv[2];
    RecompLauncherCModFeature feature;
    RecompLauncherCModPackage package;
    RecompLauncherCModOption option;
    RecompLauncherCModChoice choice;
    RecompLauncherCModResource resource;
    bool widescreen = false;
    const RecompLauncherCModProvider *provider = KdcLauncherSettings(&widescreen, hash);
    if (argc == 6) {
        /* Simulate a verified ROM disappearing after the game has started. */
        CHECK(provider->commit(provider->ctx, rom));
        CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "widescreen", 1));
        CHECK(remove(rom) == 0);
        CHECK(!provider->commit(provider->ctx, rom));
        CHECK(provider->last_error(provider->ctx));
        CHECK(!widescreen);
        return 0;
    }
    /* The real launcher's feature UI requires all of these callbacks. */
    CHECK(provider->feature_get && provider->feature_count &&
           provider->feature_enable && provider->feature_option_get &&
           provider->feature_set_option);
    CHECK(!provider->feature_option_get(provider->ctx, "kdc.presentation", "widescreen", 0, NULL));
    CHECK(!provider->feature_set_option(provider->ctx, "kdc.presentation", "widescreen", "invalid", "1"));
    CHECK(!KdcHudEdges());
    CHECK(provider->feature_option_get(provider->ctx, "kdc.presentation", "widescreen", 1, &option));
    CHECK(option.choice_count == 2 && !strcmp(option.value, "centered"));
    CHECK(!provider->feature_set_option(provider->ctx, "kdc.presentation", "widescreen", "hud", "unknown"));
    CHECK(provider->feature_set_option(provider->ctx, "kdc.presentation", "widescreen", "hud", "edges"));
    CHECK(!KdcHudEdges());
    CHECK(provider->feature_count(provider->ctx) >= 10);
    CHECK(!KdcExtraCoursesEnabled());
    CHECK(FindFeature(provider, courses_id, &feature));
    CHECK(!strcmp(feature.id, courses_id) && !feature.enabled && !feature.option_count);
    CHECK(feature.channel == RECOMP_MOD_CHANNEL_STABLE);
    CHECK(provider->feature_resource_count(provider->ctx, package_id, courses_id) == 1);
    CHECK(provider->feature_resource_get(provider->ctx, package_id, courses_id, 0, &resource));
    CHECK(!strcmp(resource.id, course_resource_id));
    CHECK(!strcmp(resource.label, "Grump’s Dream Course IPS"));
    CHECK(!strchr(resource.label, '\'') && !strchr(resource.label, '\"') && !strchr(resource.label, '`'));
    CHECK(!strcmp(resource.file_patterns, "*.ips"));
    CHECK(!resource.required && !resource.verified && !resource.path[0]);
    CHECK(!provider->feature_resource_set_path(provider->ctx, package_id, courses_id,
                                                course_resource_id, "invalid course.ips"));
    CHECK(provider->last_error(provider->ctx));
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, courses_id,
                                               course_resource_id, "valid course.ips"));
    CHECK(provider->feature_resource_get(provider->ctx, package_id, courses_id, 0, &resource));
    CHECK(resource.verified && !strcmp(resource.path, "valid course.ips"));
    CHECK(KdcCoursePackExternalCount() == 0);
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "extra-courses", 1));
    CHECK(!KdcExtraCoursesEnabled());
    CHECK(!KdcFasterTransitionsEnabled());
    CHECK(FindFeature(provider, "faster-transitions", &feature));
    CHECK(!strcmp(feature.id, "faster-transitions") && !feature.enabled && !feature.option_count);
    CHECK(feature.channel == RECOMP_MOD_CHANNEL_STABLE);
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "faster-transitions", 1));
    CHECK(!KdcFasterTransitionsEnabled());
    CHECK(!KdcHighRefreshEnabled());
    CHECK(FindFeature(provider, "high-refresh", &feature));
    CHECK(!feature.enabled && !strcmp(feature.id, "high-refresh") && feature.option_count == 1);
    CHECK(provider->feature_option_get(provider->ctx, "kdc.presentation", "high-refresh", 0, &option));
    CHECK(option.choice_count == 8 && !strcmp(option.value, "display"));
    CHECK(!provider->feature_set_option(provider->ctx, "kdc.presentation", "high-refresh", "fps", "999"));
    CHECK(provider->feature_set_option(provider->ctx, "kdc.presentation", "high-refresh", "fps", "144"));
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "high-refresh", 1));
    CHECK(!KdcHighRefreshEnabled()); /* staging does not change the clock */
    CHECK(provider->feature_option_get(provider->ctx, "kdc.presentation", "widescreen", 0, &option));
    CHECK(option.choice_count == 4 && !strcmp(option.value, "auto"));
    CHECK(provider->feature_choice_get(provider->ctx, "kdc.presentation", "widescreen", "aspect", 2, &choice));
    CHECK(!strcmp(choice.value, "21:9"));
    CHECK(!provider->feature_choice_get(provider->ctx, "kdc.presentation", "widescreen", "aspect", 4, &choice));
    CHECK(provider->feature_set_option(provider->ctx, "kdc.presentation", "widescreen", "aspect", "21:9"));
    CHECK(KdcWidescreenAspect() == 0);
    CHECK(FindFeature(provider, "widescreen", &feature));
    CHECK(!feature.enabled);
    CHECK(feature.channel == RECOMP_MOD_CHANNEL_STABLE);
    CHECK(provider->package_get(provider->ctx, 0, &package));
    CHECK(!strcmp(feature.package_id, package.id));
    CHECK(FindFeature(provider, "orbit", &feature));
    CHECK(!strcmp(feature.id, "orbit") && feature.enabled && feature.option_count == 4);
    CHECK(feature.channel == RECOMP_MOD_CHANNEL_STABLE);
    CHECK(KdcOrbitEnabled());
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "orbit", 0));
    CHECK(KdcOrbitEnabled()); /* staged, not applied */
    CHECK(FindFeature(provider, "hd_textures", &feature));
    CHECK(!strcmp(feature.id, "hd_textures") && !feature.enabled && !feature.option_count);
    CHECK(!strcmp(feature.package_id, package.id));
    CHECK(feature.channel == RECOMP_MOD_CHANNEL_STABLE);
    CHECK(!KdcHdTexturesEnabled()); /* off by default */
    CHECK(!provider->feature_option_get(provider->ctx, "kdc.presentation", "hd_textures", 0, &option));
    CHECK(!provider->feature_choice_get(provider->ctx, "kdc.presentation", "hd_textures", "ui", 0, &choice));
    CHECK(!provider->feature_set_option(provider->ctx, "kdc.presentation", "hd_textures", "ui", "original"));
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "hd_textures", 1));
    CHECK(!KdcHdTexturesEnabled()); /* staged, not applied */
    CHECK(!KdcHdPackAvailable());
    CHECK(FindFeature(provider, pack_id, &feature));
    CHECK(!strcmp(feature.id, pack_id) && feature.enabled);
    CHECK(provider->feature_resource_count(provider->ctx, package_id, pack_id) == 1);
    CHECK(provider->feature_resource_get(provider->ctx, package_id, pack_id, 0, &resource));
    CHECK(!strcmp(resource.file_patterns, "*.pack") && !resource.required && !resource.verified);
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", pack_path));
    CHECK(provider->feature_resource_get(provider->ctx, package_id, pack_id, 0, &resource));
    CHECK(resource.verified && !strcmp(resource.path, pack_path));
    CHECK(!KdcHdPackAvailable());
    CHECK(FindFeature(provider, "replays", &feature));
    CHECK(!strcmp(feature.id, "replays") && !feature.enabled && feature.option_count == 2);
    CHECK(!strcmp(feature.group, "Gameplay"));
    CHECK(feature.channel == RECOMP_MOD_CHANNEL_STABLE);
    CHECK(provider->feature_option_get(provider->ctx, package_id, "replays", 0, &option));
    CHECK(!strcmp(option.id, "auto-record") && !strcmp(option.value, "off") && option.choice_count == 2);
    CHECK(provider->feature_option_get(provider->ctx, package_id, "replays", 1, &option));
    CHECK(!strcmp(option.id, "practice-ghost") && !strcmp(option.value, "off"));
    CHECK(!provider->feature_set_option(provider->ctx, package_id, "replays", "auto-record", "sometimes"));
    CHECK(provider->feature_set_option(provider->ctx, package_id, "replays", "auto-record", "on"));
    CHECK(!KdcReplaysAutoRecordEnabled()); /* staged, not applied */
    CHECK(provider->feature_enable(provider->ctx, package_id, "replays", 1));
    CHECK(!KdcReplaysAutoRecordEnabled());
    CHECK(FindFeature(provider, regions_id, &feature));
    CHECK(!strcmp(feature.id, regions_id) && !feature.enabled && feature.option_count == 2);
    CHECK(provider->feature_option_get(provider->ctx, package_id, regions_id, 0, &option));
    CHECK(!strcmp(option.id, "title") && !strcmp(option.value, "default"));
    CHECK(provider->feature_choice_get(provider->ctx, package_id, regions_id, "intro", 2, &choice));
    CHECK(!strcmp(choice.value, "japan"));
    CHECK(!provider->feature_get(provider->ctx, provider->feature_count(provider->ctx), &feature));
    CHECK(!provider->feature_get(provider->ctx, 0, NULL));
    CHECK(!provider->feature_enable(provider->ctx, "foreign", "widescreen", 1));
    CHECK(!provider->feature_enable(provider->ctx, NULL, NULL, 1));

    /* Editing and dismissing a startup launcher must not apply a preview. */
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "widescreen", 1));
    CHECK(provider->feature_set_option(provider->ctx, "kdc.presentation", "widescreen", "aspect", "21:9"));
    CHECK(!widescreen);
    CHECK(KdcWidescreenAspect() == 0);
    provider = KdcLauncherSettings(&widescreen, hash);
    CHECK(provider->feature_resource_get(provider->ctx, package_id, pack_id, 0, &resource));
    CHECK(!resource.verified && !resource.path[0] && strstr(resource.status, "No default pack"));
    CHECK(FindFeature(provider, courses_id, &feature));
    CHECK(!feature.enabled); /* dismissed extra-courses edit */
    CHECK(FindFeature(provider, "faster-transitions", &feature));
    CHECK(!feature.enabled); /* dismissed transition edit */
    CHECK(FindFeature(provider, "orbit", &feature));
    CHECK(feature.enabled); /* dismiss discarded the camera change */
    CHECK(FindFeature(provider, "hd_textures", &feature));
    CHECK(!feature.enabled); /* ... and the HD textures change */
    CHECK(FindFeature(provider, "widescreen", &feature));
    CHECK(!feature.enabled);
    CHECK(provider->feature_option_get(provider->ctx, "kdc.presentation", "widescreen", 0, &option));
    CHECK(!strcmp(option.value, "auto"));

    CHECK(provider->feature_option_get(provider->ctx, "kdc.presentation", "widescreen", 1, &option));
    CHECK(!strcmp(option.value, "centered"));
    CHECK(provider->feature_set_option(provider->ctx, "kdc.presentation", "widescreen", "hud", "edges"));
    /* PLAY/RESUME applies the setting that the host will persist. */
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "widescreen", 1));
    CHECK(provider->feature_set_option(provider->ctx, "kdc.presentation", "widescreen", "aspect", "21:9"));
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "orbit", 0));
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "hd_textures", 1));
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", pack_path));
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, courses_id,
                                               course_resource_id, "valid course.ips"));
    CHECK(provider->feature_enable(provider->ctx, package_id, regions_id, 1));
    CHECK(provider->feature_set_option(provider->ctx, package_id, regions_id, "title", "usa"));
    CHECK(provider->feature_set_option(provider->ctx, package_id, regions_id, "intro", "japan"));
    CHECK(!provider->feature_resource_set_path(provider->ctx, package_id, regions_id, "companion-rom", argv[4]));
    CHECK(!KdcReadRegionSettings().enabled);
    CHECK(!provider->commit(provider->ctx, "missing.sfc"));
    CHECK(!KdcFasterTransitionsEnabled());
    CHECK(!KdcHdTexturesEnabled());
    CHECK(provider->last_error(provider->ctx));
    CHECK(!widescreen);
    CHECK(!provider->commit(provider->ctx, argv[3])); /* copier header */
    CHECK(!provider->commit(provider->ctx, argv[4])); /* same-size wrong hash */
    CHECK(!widescreen);
    /* What the host changed in the waiting room counts for the match that starts there. */
    CHECK(provider->feature_enable(provider->ctx, package_id, "netplay-course", 1));
    CHECK(provider->feature_set_option(provider->ctx, package_id, "netplay-course", "course", "file:7"));
    CHECK(!KdcSettingsCurrent()->netplay_course[0]);
    CHECK(provider->commit_netplay && provider->commit_netplay(provider->ctx, rom));
    CHECK(!strcmp(KdcSettingsCurrent()->netplay_course, "file:7"));
    CHECK(provider->feature_enable(provider->ctx, package_id, "netplay-course", 0));
    CHECK(provider->commit(provider->ctx, rom));
    KdcRegionSettings saved_regions = KdcReadRegionSettings();
    CHECK(saved_regions.enabled && saved_regions.title == KDC_ROM_USA &&
          saved_regions.intro == KDC_ROM_JAPAN && !saved_regions.companion[0]);
    CHECK(KdcHdPackAvailable());
    CHECK(KdcCoursePackExternalCount() == 1);
    KdcCoursePacksResetCatalog();
    KdcCoursePacksEnsureLoaded();
    CHECK(KdcCoursePackExternalCount() == 1);
    provider = KdcLauncherSettings(&widescreen, hash);
    CHECK(provider->feature_resource_get(provider->ctx, package_id, courses_id, 0, &resource));
    CHECK(resource.verified && !strcmp(resource.path, "valid course.ips"));
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, courses_id,
                                               course_resource_id, ""));
    CHECK(provider->commit(provider->ctx, rom));
    provider = KdcLauncherSettings(&widescreen, hash);
    CHECK(provider->feature_resource_get(provider->ctx, package_id, courses_id, 0, &resource));
    CHECK(!resource.verified && !resource.path[0]);
    const unsigned hashes_after_commit = rom_hashes;
    CHECK(!KdcValidateRomPath("./synthetic.sfc", hash));
    CHECK(KdcValidateRomPath("synthetic.sfc", "different expected hash"));
    CHECK(rom_hashes == hashes_after_commit);
    CHECK(widescreen);
    CHECK(KdcHudEdges());
    CHECK(!KdcOrbitEnabled());
    CHECK(KdcHdTexturesEnabled());
    CHECK(KdcWidescreenAspect() == 2);
    CHECK(!provider->last_error(provider->ctx));
    provider = KdcLauncherSettings(&widescreen, hash);
    const uint64_t first_revision = KdcHdPackRevision();
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", pack_path));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcHdPackAvailable() && KdcHdPackRevision() != first_revision);
    CHECK(provider->feature_enable(provider->ctx, package_id, pack_id, 0));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(!KdcHdPackAvailable() && KdcHdTexturesEnabled());
    CHECK(provider->feature_enable(provider->ctx, package_id, pack_id, 1));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcHdPackAvailable());
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", "vanishing.pack"));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcHdPackAvailable());
    CHECK(remove("vanishing.pack") == 0);
    provider = KdcLauncherSettings(&widescreen, hash);
    CHECK(FindFeature(provider, pack_id, &feature) && feature.has_error);
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(!KdcHdPackAvailable());
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", pack_path));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", "missing.pack"));
    CHECK(provider->feature_resource_get(provider->ctx, package_id, pack_id, 0, &resource));
    CHECK(!resource.verified && strstr(resource.status, "not found"));
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", "unsupported.pack"));
    CHECK(provider->feature_resource_get(provider->ctx, package_id, pack_id, 0, &resource));
    CHECK(!resource.verified && strstr(resource.status, "Unsupported"));
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", "malformed.pack"));
    CHECK(FindFeature(provider, pack_id, &feature) && feature.has_error);
    CHECK(KdcHdPackAvailable()); /* Staging a bad file leaves active tiles alone. */
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(!KdcHdPackAvailable() && KdcHdTexturesEnabled());
    CHECK(provider->feature_resource_set_path(provider->ctx, package_id, pack_id, "pack", pack_path));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcHdPackAvailable());
    CHECK(FindFeature(provider, "widescreen", &feature));
    CHECK(feature.enabled);
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "widescreen", 0));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(!widescreen);
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "orbit", 1));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcOrbitEnabled());
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "high-refresh", 1));
    CHECK(provider->feature_set_option(provider->ctx, "kdc.presentation", "high-refresh", "fps", "144"));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcHighRefreshEnabled() && KdcPresentationFps() == 144);
    CHECK(FindFeature(provider, "hd_textures", &feature));
    CHECK(feature.enabled);
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "hd_textures", 0));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(!KdcHdTexturesEnabled());
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "faster-transitions", 1));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcFasterTransitionsEnabled());
    CHECK(provider->feature_enable(provider->ctx, "kdc.presentation", "extra-courses", 1));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcExtraCoursesEnabled());
    CHECK(provider->feature_enable(provider->ctx, package_id, "replays", 1));
    CHECK(provider->feature_set_option(provider->ctx, package_id, "replays", "auto-record", "on"));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcReplaysAutoRecordEnabled());
    CHECK(!KdcReplaysPracticeGhostEnabled());
    CHECK(provider->feature_set_option(provider->ctx, package_id, "replays", "practice-ghost", "on"));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(KdcReplaysPracticeGhostEnabled());
    CHECK(provider->feature_set_option(provider->ctx, package_id, "replays", "practice-ghost", "off"));
    CHECK(provider->commit(provider->ctx, rom));
    CHECK(!KdcReplaysPracticeGhostEnabled());

    char max_course_path[KDC_PACK_PATH_MAX];
    memset(max_course_path, 'a', sizeof(max_course_path) - 1u);
    max_course_path[sizeof(max_course_path) - 1u] = 0;
    CHECK(strlen(max_course_path) == KDC_PACK_PATH_MAX - 1u);
    CHECK(KdcCoursePackWriteConfig(true, max_course_path));
    bool max_course_enabled = false;
    char max_course_read[KDC_PACK_PATH_MAX];
    KdcCoursePackReadConfig(&max_course_enabled, max_course_read, sizeof(max_course_read));
    CHECK(max_course_enabled && !strcmp(max_course_read, max_course_path));
    CHECK(KdcCoursePackWriteConfig(true, ""));

    /* Replace the ROM with a different image of the same size and mtime. */
    CHECK(remove(rom) == 0);
    CHECK(rename(argv[4], rom) == 0);
    CHECK(KdcValidateRomPath(rom, hash));
    CHECK(rom_hashes == hashes_after_commit + 1);
    /* An in-place edit restores the expected bytes and updates the mtime. */
    FILE *file = fopen(rom, "r+b");
    CHECK(file && fseek(file, -1, SEEK_END) == 0 && fputc(0, file) == 0);
    CHECK(fclose(file) == 0);
    CHECK(!KdcValidateRomPath(rom, hash));
    CHECK(rom_hashes == hashes_after_commit + 2);
    file = fopen(rom, "ab");
    CHECK(file && fputc(0, file) == 0 && fclose(file) == 0);
    CHECK(KdcValidateRomPath(rom, hash));
    CHECK(rom_hashes == hashes_after_commit + 2);
    return 0;
}
