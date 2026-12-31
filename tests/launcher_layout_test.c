/* Where each enhancement appears in the shared launcher, and what it is called.
 * Built once for desktop and once with __ANDROID__ defined. */
#include "game_audio.h"
#include "launcher_settings.h"
#include "recomp_launcher.h"
#include "saved_course_stub.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #condition, __FILE__, __LINE__); \
        return 1; \
    } \
} while (0)

bool KdcHdEnabled(void) { return false; }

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

static const char package_id[] = "kdc.presentation";
static const char display[] = "Display and camera";
static const char gameplay[] = "Gameplay";
static const char your_files[] = "Requires your files";

static const struct { const char *id, *group; } expected[] = {
    {"widescreen", display},
    {"hud-style", display},
    {"orbit", display},
    {"high-refresh", display},
    {"hd_textures", display},
    {"trajectory-ribbon", display},
    {"hole-flyover", display},
    {"screen-shake", display},
    {"lighting", "Course look"},
    {"contact-shadows", "Course look"},
    {"sky", "Course look"},
    {"particles", "Course look"},
    {"ball-trail", "Course look"},
    {"props-3d", "Course look"},
    {"smooth-edges", "Course look"},
    {"player-colors", "Players"},
    {"characters", "Players"},
    {"netplay-course", "Netplay"},
    {"modern-aim", "Controls and feel"},
    {"rumble", "Controls and feel"},
    {"volumes", "Sound"},
    {"spatial-effects", "Sound"},
#ifndef __ANDROID__
    {"soundtrack", "Sound"},
#endif
    {"faster-transitions", gameplay},
    {"quick-retry", gameplay},
    {"casual-mode", "Gameplay assists"},
    {"hold-ability", "Gameplay assists"},
    {"true-physics", "Gameplay assists"},
    {"extra-courses", gameplay},
#ifndef __ANDROID__
    {"hd-interface-pack", your_files},
    {"model-pack", your_files},
#endif
    {"replays", gameplay},
    {"regional-scenes", your_files},
    {"preset", "Choose a preset"},
};

int main(void)
{
    RecompLauncherCGameInfo info = {0};
    KdcConfigureLauncher(&info);
    CHECK(info.aspect_setting_label && !strcmp(info.aspect_setting_label, "Pixel shape"));
    CHECK(info.aspect_setting_help && strstr(info.aspect_setting_help, "Mods > Widescreen"));

    bool widescreen = false;
    const RecompLauncherCModProvider *provider = KdcLauncherSettings(&widescreen, "");
    const int count = provider->feature_count(provider->ctx);
    CHECK(count == (int)(sizeof(expected) / sizeof(expected[0])));
    int mismatches = 0;
    for (int i = 0; i < count; ++i) {
        RecompLauncherCModFeature feature;
        CHECK(provider->feature_get(provider->ctx, i, &feature));
        if (strcmp(feature.id, expected[i].id) || strcmp(feature.group, expected[i].group)) {
            fprintf(stderr, "feature %d: got %s in \"%s\", expected %s in \"%s\"\n",
                    i, feature.id, feature.group, expected[i].id, expected[i].group);
            ++mismatches;
        }
        CHECK(!strcmp(feature.package_id, package_id));
    }
    CHECK(!mismatches);
    CHECK(!provider->feature_get(provider->ctx, count, &(RecompLauncherCModFeature){0}));

    RecompLauncherCModFeature feature;
    CHECK(provider->feature_get(provider->ctx, 0, &feature));
    CHECK(strstr(feature.description, "Pixel shape"));
    RecompLauncherCModOption option;
    CHECK(provider->feature_option_get(provider->ctx, package_id, "widescreen", 0, &option));
    CHECK(!strcmp(option.id, "aspect") && !strcmp(option.label, "Widescreen ratio"));
    CHECK(strstr(option.description, "Pixel shape"));
    RecompLauncherCModChoice choice;
    CHECK(provider->feature_choice_get(provider->ctx, package_id, "widescreen", "aspect", 0, &choice));
    CHECK(!strcmp(choice.value, "auto") && !strcmp(choice.label, "Fit window"));
    CHECK(provider->feature_choice_get(provider->ctx, package_id, "widescreen", "aspect", 3, &choice));
    CHECK(!strcmp(choice.value, "32:9") && !strcmp(choice.label, "32:9"));

    /* The course a host offers, which the waiting room changes through the same provider. */
    static const char id[] = "netplay-course";
    CHECK(provider->feature_enable(provider->ctx, package_id, id, 1));
    CHECK(provider->feature_option_get(provider->ctx, package_id, id, 0, &option));
    CHECK(option.type == RECOMP_MOD_OPTION_CHOICE && option.choice_count == 17 && !strcmp(option.value, "solo:1"));
    CHECK(provider->feature_choice_get(provider->ctx, package_id, id, "course", 8, &choice));
    CHECK(!strcmp(choice.value, "extra:1") && !strcmp(choice.label, "Extra solo game, course 1"));
    CHECK(provider->feature_choice_get(provider->ctx, package_id, id, "course", 16, &choice));
    CHECK(!strcmp(choice.value, "file:7") && !strcmp(choice.label, "Yours: Meadow"));
    CHECK(!provider->feature_choice_get(provider->ctx, package_id, id, "course", 17, &choice));
    CHECK(provider->feature_set_option(provider->ctx, package_id, id, "course", "file:7"));
    /* What can't be offered is refused where it is chosen, with the reason. */
    saved_course_broken = true;
    CHECK(!provider->feature_set_option(provider->ctx, package_id, id, "course", "file:7"));
    CHECK(strstr(provider->last_error(provider->ctx), "needs a tee"));
    static const char *const wrong[] = {"file:8", "file:0", "file:700", "solo:9", "solo:", "solo:1x", "pack:12:1",
                                        "pack:../../x", "", "file:../7"};
    for (unsigned i = 0; i < sizeof(wrong) / sizeof(wrong[0]); ++i)
        CHECK(!provider->feature_set_option(provider->ctx, package_id, id, "course", wrong[i]));
    return 0;
}
