/* The settings file on its own: defaults, damaged files, migration, presets
 * and the launcher's preset selector. Each mode runs in a fresh directory
 * that tests/test_launcher_settings.py prepared. */
#include "kdc_config.h"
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

static const char package[] = "kdc.presentation";

/* What the game was before it had a settings file. */
static int CheckDefaults(const KdcSettings *s)
{
    CHECK(s->preset == KDC_PRESET_CUSTOM && !s->aspect && !s->hud_edges && !s->hd_textures);
    CHECK(!s->smooth && !s->fps && s->orbit && !s->faster_transitions && !s->auto_record);
    CHECK(!s->practice_ghost && !s->extra_courses && !s->rumble && !s->screen_shake);
    CHECK(!s->modern_aim && !s->trajectory_ribbon && !s->quick_retry);
    CHECK(!s->casual && !s->hold_ability && !s->true_physics);
    CHECK(!s->volumes && s->music_volume == 100 && s->effects_volume == 100);
    CHECK(!s->spatial_effects && !s->soundtrack && !s->soundtrack_path[0]);
    CHECK(!s->props_3d && !s->models && !s->model_pack_path[0]);
    CHECK(!s->player_colors && s->look[0].color == KDC_COLOR_NAVY && s->look[1].color == KDC_COLOR_ORIGINAL);
    CHECK(!s->characters && !s->character[1]);
    CHECK(s->hd_pack && !strcmp(s->hd_pack_path, "kdc-hd-ui.pack"));
    CHECK(!s->regions && !s->course_pack[0] && !s->companion_rom[0]);
    return 0;
}

static int CheckClassic(const KdcSettings *s, bool widescreen)
{
    CHECK(!widescreen && !s->hd_textures && !s->smooth && !s->hud_edges && !s->orbit);
    CHECK(!s->faster_transitions && !s->auto_record && !s->rumble && !s->screen_shake);
    CHECK(!s->modern_aim && !s->trajectory_ribbon && !s->quick_retry && !s->spatial_effects);
    CHECK(!s->casual && !s->hold_ability && !s->true_physics);
    return 0;
}

static int CheckModern(const KdcSettings *s, bool widescreen)
{
    CHECK(widescreen && s->aspect == 0 && s->hud_edges && s->hd_textures);
    CHECK(s->smooth && s->fps == 0 && s->orbit && s->faster_transitions && s->auto_record);
    CHECK(s->rumble == 100 && s->screen_shake == KDC_SHAKE_STANDARD && s->modern_aim);
    CHECK(s->trajectory_ribbon && s->quick_retry && s->spatial_effects);
    CHECK(!s->casual && !s->hold_ability && !s->true_physics);
    return 0;
}

static const char *PresetShown(const RecompLauncherCModProvider *mods)
{
    static RecompLauncherCModOption option;
    return mods->feature_option_get(mods->ctx, package, "preset", 0, &option) ? option.value : "";
}

/* The value after the current one, for any option on the page. */
static int ChangeOption(const RecompLauncherCModProvider *mods, const char *feature,
                        const RecompLauncherCModOption *option)
{
    RecompLauncherCModChoice choice;
    for (int i = 0; i < option->choice_count; ++i) {
        CHECK(mods->feature_choice_get(mods->ctx, package, feature, option->id, i, &choice));
        if (strcmp(choice.value, option->value))
            return !mods->feature_set_option(mods->ctx, package, feature, option->id, choice.value);
    }
    return 1;
}

/* Somebody with settings from a version without the 3D look is asked once, wherever they start. */
static int Look(const char *rom, const char *hash)
{
    bool widescreen = false;
    CHECK(KdcSettingsConfigured() && KdcSettingsOfferLook());
    const KdcSettings old = *KdcSettingsSaved();
    KdcSettings s = old;
    s.casual = s.true_physics = s.characters = 1;
    KdcSettingsModernize(&s, &widescreen);
    CHECK(widescreen && s.props_3d && s.hd_textures && s.orbit && s.lighting);
    CHECK(s.casual && s.true_physics && s.characters && s.fps == old.fps && s.aspect == old.aspect);
    CHECK(s.preset == KDC_PRESET_CUSTOM && !strcmp(s.course_pack, old.course_pack));

    /* In the launcher, either answer is the last. Nothing is saved before Play. */
    for (int answer = 1; answer >= 0; --answer) {
        KdcSettings asking = old;
        CHECK(KdcSettingsSave(&asking) && KdcSettingsOfferLook());
        widescreen = false;
        RecompLauncherCGameInfo info = {.in_session = 1};
        const RecompLauncherCModProvider *mods = KdcLauncherSettings(&widescreen, hash);
        KdcConfigureLauncher(&info);
        CHECK(!info.welcome_choice_count);
        info = (RecompLauncherCGameInfo){0};
        KdcConfigureLauncher(&info);
        CHECK(info.welcome_choice_count == 2 && info.welcome_choices[0].recommended);
        info.welcome_choose(info.welcome_ctx, answer);
        CHECK(KdcSettingsOfferLook());
        CHECK(mods->commit(mods->ctx, rom));
        KdcSettingsForget();
        CHECK(!KdcSettingsOfferLook() && widescreen == !answer);
        CHECK(KdcSettingsSaved()->props_3d == !answer && KdcSettingsSaved()->practice_ghost == old.practice_ghost);
        info = (RecompLauncherCGameInfo){0};
        mods = KdcLauncherSettings(&widescreen, hash);
        KdcConfigureLauncher(&info);
        CHECK(!info.welcome_choice_count);
    }

    /* In the game. */
    for (int modern = 0; modern < 2; ++modern) {
        CHECK(KdcSettingsSave(&old) && KdcSettingsOfferLook());
        widescreen = false;
        KdcSettingAnswerLook(modern, &widescreen);
        CHECK(KdcSettingsSave(KdcSettingsSaved()));
        KdcSettingsForget();
        CHECK(!KdcSettingsOfferLook() && widescreen == modern && KdcSettingsSaved()->props_3d == modern);
    }
    /* Who had it, or chose a preset, needs no question even after turning it off. */
    CHECK(KdcSettingsSave(&old));
    s = old;
    s.props_3d = s.hd_textures = s.orbit = 1;
    KdcSettingsUse(&s);
    s = *KdcSettingsSaved();
    s.props_3d = 0;
    KdcSettingsUse(&s);
    CHECK(!KdcSettingsOfferLook());
    s = old;
    KdcSettingsApplyPreset(&s, KDC_PRESET_CLASSIC, NULL);
    KdcSettingsUse(&s);
    CHECK(!KdcSettingsOfferLook());
    return 0;
}

static int Launcher(const char *rom, const char *hash)
{
    bool widescreen = false;
    RecompLauncherCGameInfo info = {0};
    const RecompLauncherCModProvider *mods = KdcLauncherSettings(&widescreen, hash);
    KdcConfigureLauncher(&info);
    /* A new installation is asked once, and no file appears before Play. */
    CHECK(info.welcome_choice_count == 3 && info.welcome_choose && info.welcome_title);
    CHECK(info.welcome_choices[0].recommended && !strcmp(info.welcome_choices[0].title, "Modern 2026"));
    CHECK(!strcmp(info.welcome_choices[1].title, "Classic 1994"));
    CHECK(!strcmp(PresetShown(mods), "custom"));
    info.welcome_choose(info.welcome_ctx, 1);
    CHECK(!strcmp(PresetShown(mods), "classic"));
    info.welcome_choose(info.welcome_ctx, 0);
    CHECK(!strcmp(PresetShown(mods), "modern"));
    CHECK(!widescreen && !KdcSettingsConfigured() && !KdcHdTexturesEnabled());

    /* The page describes three presets and applies the chosen one. */
    RecompLauncherCModOption option;
    CHECK(mods->feature_option_get(mods->ctx, package, "preset", 0, &option) && option.choice_count == 3);
    static const char *const labels[] = {"Classic 1994", "Modern 2026", "Custom"};
    for (int i = 0; i < 3; ++i) {
        RecompLauncherCModChoice choice;
        CHECK(mods->feature_choice_get(mods->ctx, package, "preset", "preset", i, &choice));
        CHECK(!strcmp(choice.label, labels[i]));
    }

    /* Changing any option a preset decides turns the label to Custom, and
     * changing it back restores it. Files are the player's own. */
    static const char *const presets[] = {"classic", "modern"};
    for (int p = 0; p < 2; ++p) {
        for (int i = 0; i < mods->feature_count(mods->ctx); ++i) {
            RecompLauncherCModFeature feature;
            CHECK(mods->feature_set_option(mods->ctx, package, "preset", "preset", presets[p]));
            CHECK(!strcmp(PresetShown(mods), presets[p]));
            CHECK(mods->feature_get(mods->ctx, i, &feature));
            if (!strcmp(feature.id, "preset")) continue;
            const bool own = !strcmp(feature.id, "extra-courses") || !strcmp(feature.id, "regional-scenes") ||
                             !strcmp(feature.id, "hd-interface-pack") || !strcmp(feature.id, "soundtrack") ||
                             !strcmp(feature.id, "model-pack") || !strcmp(feature.id, "volumes") || !strcmp(feature.id, "netplay-course") ||
                             !strcmp(feature.id, "player-colors");
            CHECK(mods->feature_enable(mods->ctx, package, feature.id, !feature.enabled));
            if (strcmp(PresetShown(mods), own ? presets[p] : "custom")) {
                fprintf(stderr, "toggling %s left the preset %s\n", feature.id, PresetShown(mods));
                return 1;
            }
            CHECK(mods->feature_enable(mods->ctx, package, feature.id, feature.enabled));
            CHECK(!strcmp(PresetShown(mods), presets[p]));
            for (int o = 0; !own && mods->feature_option_get(mods->ctx, package, feature.id, o, &option); ++o) {
                /* These are the player's own. */
                if (!strcmp(option.id, "key") || !strcmp(option.id, "menu-key") ||
                    !strcmp(option.id, "scale") || !strcmp(option.id, "numbers") || !strcmp(option.id, "sensitivity")) continue;
                CHECK(mods->feature_set_option(mods->ctx, package, "preset", "preset", presets[p]));
                CHECK(!ChangeOption(mods, feature.id, &option));
                if (strcmp(PresetShown(mods), "custom")) {
                    fprintf(stderr, "changing %s left the preset %s\n", option.id, PresetShown(mods));
                    return 1;
                }
            }
        }
    }
    /* A volume is a number, and one outside its range is refused. */
    CHECK(mods->feature_option_get(mods->ctx, package, "volumes", 0, &option) && !strcmp(option.id, "music"));
    CHECK(option.type == RECOMP_MOD_OPTION_INTEGER && option.max_value == 100 && !strcmp(option.value, "100"));
    CHECK(!mods->feature_set_option(mods->ctx, package, "volumes", "music", "101"));
    CHECK(!mods->feature_set_option(mods->ctx, package, "volumes", "music", "5x"));
    CHECK(mods->feature_set_option(mods->ctx, package, "volumes", "music", "37"));
    CHECK(mods->feature_set_option(mods->ctx, package, "player-colors", "player-1", "custom"));
    CHECK(mods->feature_set_option(mods->ctx, package, "player-colors", "hue-1", "359"));
    CHECK(!mods->feature_set_option(mods->ctx, package, "player-colors", "hue-1", "360"));
    /* Custom only drops the label. */
    CHECK(mods->feature_set_option(mods->ctx, package, "preset", "preset", "modern"));
    CHECK(mods->feature_set_option(mods->ctx, package, "preset", "preset", "custom"));
    RecompLauncherCModFeature feature;
    CHECK(mods->feature_get(mods->ctx, 4, &feature) && !strcmp(feature.id, "hd_textures") && feature.enabled);

    /* Play saves the choice. */
    CHECK(mods->feature_set_option(mods->ctx, package, "preset", "preset", "modern"));
    CHECK(mods->commit(mods->ctx, rom));
    CHECK(widescreen && !CheckModern(KdcSettingsCurrent(), widescreen));
    KdcSettingsForget();
    CHECK(KdcSettingsConfigured() && !CheckModern(KdcSettingsCurrent(), true));
    CHECK(KdcSettingsCurrent()->music_volume == 37 && KdcSettingsCurrent()->effects_volume == 100);
    CHECK(KdcSettingsCurrent()->look[0].color == KDC_COLOR_CUSTOM && KdcSettingsCurrent()->look[0].hue == 359);
    mods = KdcLauncherSettings(&widescreen, hash);
    CHECK(!strcmp(PresetShown(mods), "modern"));
    info = (RecompLauncherCGameInfo){0};
    KdcConfigureLauncher(&info);
    CHECK(!info.welcome_choice_count);
    /* Widescreen lives in config.ini, so an edit there counts too. */
    widescreen = false;
    mods = KdcLauncherSettings(&widescreen, hash);
    CHECK(!strcmp(PresetShown(mods), "custom"));
    return 0;
}

int main(int argc, char **argv)
{
    CHECK(argc >= 2);
    const char *mode = argv[1];
    if (!strcmp(mode, "defaults")) {
        CHECK(!CheckDefaults(KdcSettingsCurrent()));
        CHECK(!KdcSettingsConfigured());
        CHECK(KdcSettingsWidescreen(true) && !KdcSettingsWidescreen(false));
        return 0;
    }
    if (!strcmp(mode, "damaged")) { /* A file that says nothing usable. */
        CHECK(!CheckDefaults(KdcSettingsCurrent()));
        CHECK(KdcSettingsConfigured());
        return 0;
    }
    if (!strcmp(mode, "partial")) { /* Good lines survive bad neighbours. */
        const KdcSettings *s = KdcSettingsCurrent();
        CHECK(s->hd_textures && s->fps == 120 && !s->smooth && s->rumble == 0 && !s->casual);
        CHECK(!strcmp(s->course_pack, "a = b.ips"));
        return 0;
    }
    if (!strcmp(mode, "migrated")) { /* Twice: from the old files, then from the new one. */
        for (int pass = 0; pass < 2; ++pass) {
            const KdcSettings *s = KdcSettingsCurrent();
            CHECK(KdcSettingsConfigured() && s->preset == KDC_PRESET_CUSTOM);
            CHECK(s->hd_textures && s->smooth && s->fps == 144 && s->aspect == 2 && s->hud_edges);
            CHECK(s->faster_transitions && s->auto_record && s->practice_ghost && !s->orbit);
            CHECK(s->extra_courses && !strcmp(s->course_pack, "my course.ips"));
            CHECK(!s->hd_pack && !strcmp(s->hd_pack_path, "interface \xc3\xa9.pack"));
            CHECK(s->regions && s->region_title == 1 && s->region_intro == 2);
            CHECK(!strcmp(s->companion_rom, "bowl.sfc"));
            KdcSettingsForget();
            if (argc > 2 && !pass) for (int i = 2; i < argc; ++i) CHECK(remove(argv[i]) == 0);
        }
        return 0;
    }
    if (!strcmp(mode, "look")) { CHECK(argc == 4); return Look(argv[2], argv[3]); }
    if (!strcmp(mode, "presets")) {
        KdcSettings s = *KdcSettingsSaved();
        bool widescreen = false;
        strcpy(s.course_pack, "mine.ips");
        s.extra_courses = 1;
        KdcSettingsApplyPreset(&s, KDC_PRESET_MODERN, &widescreen);
        CHECK(!CheckModern(&s, widescreen) && KdcSettingsPreset(&s, widescreen) == KDC_PRESET_MODERN);
        CHECK(KdcSettingsPreset(&s, false) == KDC_PRESET_CUSTOM);
        KdcSettingsApplyPreset(&s, KDC_PRESET_CLASSIC, &widescreen);
        CHECK(!CheckClassic(&s, widescreen) && KdcSettingsPreset(&s, widescreen) == KDC_PRESET_CLASSIC);
        s.orbit = 1;
        CHECK(KdcSettingsPreset(&s, widescreen) == KDC_PRESET_CUSTOM);
        CHECK(!strcmp(s.course_pack, "mine.ips") && s.extra_courses);
        return 0;
    }
    if (!strcmp(mode, "override")) { /* --preset decides this session only. */
        char program[] = "game", flag[] = "--preset", value[] = "modern", other[] = "--other";
        char *args[] = {program, flag, value, other, NULL};
        int count = 4;
        CHECK(!KdcSettingsCurrent()->hd_textures);
        CHECK(KdcSettingsParseArgs(&count, args) && count == 2 && !strcmp(args[1], "--other") && !args[2]);
        CHECK(!CheckModern(KdcSettingsCurrent(), KdcSettingsWidescreen(false)));
        CHECK(!KdcSettingsSaved()->hd_textures);
        KdcReplaysSetPracticeGhostEnabled(true);
        CHECK(KdcReplaysPracticeGhostEnabled() && KdcSettingsCurrent()->hd_textures);
        KdcSettingsForget();
        CHECK(!KdcSettingsCurrent()->hd_textures && KdcReplaysPracticeGhostEnabled());
        char equals[] = "--preset=classic";
        char *joined[] = {program, equals, NULL};
        count = 2;
        CHECK(KdcSettingsParseArgs(&count, joined) && count == 1);
        CHECK(!CheckClassic(KdcSettingsCurrent(), KdcSettingsWidescreen(true)));
        char bad[] = "custom";
        char *wrong[] = {program, flag, bad, NULL}, *missing[] = {program, flag, NULL};
        count = 3;
        CHECK(!KdcSettingsParseArgs(&count, wrong));
        count = 2;
        CHECK(!KdcSettingsParseArgs(&count, missing));
        return 0;
    }
    if (!strcmp(mode, "save")) { /* argv[2]: whether the save should succeed. */
        KdcSettings s = *KdcSettingsSaved();
        const bool expected = argv[2][0] == '1';
        s.rumble = 50;
        strcpy(s.companion_rom, "two words \xc3\xa9.sfc");
        CHECK(KdcSettingsSave(&s) == expected);
        CHECK((KdcSettingsCurrent()->rumble == 50) == expected);
        KdcSettingsForget();
        CHECK((KdcSettingsCurrent()->rumble == 50) == expected);
        s.rumble = 33; /* Not a value the file can hold. */
        CHECK(!KdcSettingsSave(&s));
        s.rumble = 50;
        strcpy(s.companion_rom, "two\nlines");
        CHECK(!KdcSettingsSave(&s));
        CHECK(!expected || !strcmp(KdcSettingsCurrent()->companion_rom, "two words \xc3\xa9.sfc"));
        return 0;
    }
    if (!strcmp(mode, "launcher")) return Launcher(argv[2], argv[3]);
    fprintf(stderr, "unknown mode %s\n", mode);
    return 2;
}
