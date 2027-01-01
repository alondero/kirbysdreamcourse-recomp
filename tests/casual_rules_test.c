/* Casual mode and hold to keep ability, without a ROM: the points in the game's flow are
 * called as the recovered code calls them. */
#include "casual_rules.h"

#include "character_archetypes.h"
#include "common_rtl.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include "kdc_config.h"
#include "netplay.h"
#include "snes_osd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(path, mode) _mkdir(path)
#endif

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { SRAM = 8192 };

static struct { uint32_t pc; KdcFlowHandler handler; } points[32];
static unsigned count;
static uint32_t redirect;
static uint8_t ram[0x20000], before[0x20000], sram[SRAM];
static CpuState cpu;
static KdcSettings settings;
static bool netplay, write_fails;
static char root[96] = "saves";
uint8_t *g_sram = sram;
int g_sram_size = SRAM;

const KdcSettings *KdcSettingsCurrent(void) { return &settings; }
bool KdcNetplayGated(void) { return netplay; }
static unsigned match[2];
unsigned KdcNetplayCharacter(unsigned player) { return match[player]; }
void snes_osd_push(const char *text, int ms) { (void)text; (void)ms; }
const char *RtlSaveRoot(void) { return root; }
void RtlSetSaveRoot(const char *path) { snprintf(root, sizeof(root), "%s", path); }
void RtlEnsureSaveDir(void) { mkdir("saves", 0777); mkdir(root, 0777); }
static void Path(char *path, size_t size) { snprintf(path, size, "%s/save.srm", root); }
void RtlReadSram(void)
{
    char path[128];
    Path(path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return;
    CHECK(fread(sram, 1, SRAM, f) == SRAM);
    fclose(f);
}
int RtlWriteSram(void)
{
    if (write_fails) return 0;
    RtlEnsureSaveDir();
    char path[128];
    Path(path, sizeof(path));
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(sram, 1, SRAM, f) == SRAM && !fclose(f));
    return 1;
}
bool KdcFlowOn(uint32_t pc, KdcFlowHandler handler)
{
    CHECK(count < sizeof(points) / sizeof(points[0]));
    points[count].pc = pc;
    points[count++].handler = handler;
    return true;
}
bool KdcFlowOnInside(uint32_t pc, KdcFlowHandler handler) { (void)pc; return handler != NULL; }
void KdcFlowRedirect(uint32_t pc) { redirect = pc; }

static uint32_t At(uint32_t pc)
{
    memcpy(before, ram, sizeof(ram));
    for (unsigned i = 0; i < count; ++i) {
        if (points[i].pc != pc) continue;
        redirect = 0;
        points[i].handler(&cpu, pc);
        return redirect;
    }
    fprintf(stderr, "no handler at %06x\n", pc);
    exit(1);
}
static bool Untouched(void) { return !memcmp(before, ram, sizeof(ram)); }
static void Put(unsigned a, unsigned v) { ram[a] = (uint8_t)v; ram[a + 1] = (uint8_t)(v >> 8); }
static unsigned Get(unsigned a) { return ram[a] | ram[a + 1] << 8; }
static void Title(bool casual) { settings.casual = casual; At(AT(KdcFlowEnterTitle)); }
static int SavedByte(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    int c = fgetc(f);
    fclose(f);
    return c;
}

static void Energy(void)
{
    enum { LOSS = 0x100, GAIN = 0 };
    static const struct { bool casual; unsigned event, energy; uint32_t next; } cases[] = {
        {false, LOSS, 1, 0}, {false, LOSS, 4, 0}, {true, LOSS, 4, 0}, {true, LOSS, 2, 0},
        {true, LOSS, 1, 0x83ac1c}, {true, GAIN, 1, 0},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        memset(ram, 0, sizeof(ram));
        Title(cases[i].casual);
        Put(PLAYER_ENERGY, cases[i].energy);
        cpu.A = (uint16_t)cases[i].event;
        CHECK(At(AT(EnergyChange)) == cases[i].next && Untouched());
    }
    /* Two players keep the original rules. */
    Put(TWO_PLAYER, 1); Put(PLAYER_ENERGY, 1); cpu.A = LOSS;
    CHECK(!At(AT(EnergyChange)) && Untouched());
    CHECK(!At(AT(LifeSpendAtReturn)) && !At(0x80f83b) && !At(0x80f21a) && !At(AT(BattleLifeLost)));
}

static void Falls(void)
{
    memset(ram, 0, sizeof(ram));
    Title(false);
    Put(PLAYER_ENERGY, 3);
    CHECK(!At(0x80f83b) && Untouched());
    CHECK(!At(AT(LifeSpendAtReturn)) && !At(AT(BattleLifeLost)) && !At(0x80f21a));
    CHECK(!At(AT(KdcFlowTurnBegin)) && Untouched());
    Title(true);
    CHECK(At(0x80f83b) == 0x80f83e && Get(PLAYER_ENERGY) == 1);
    CHECK(At(AT(LifeSpendAtReturn)) == 0x80f8f8 && Untouched());
    CHECK(At(AT(BattleLifeLost)) == 0x87e8cd && Untouched());
    CHECK(At(0x80f21a) == 0x80f226 && Untouched());
    Put(LIVES, 0); Put(PLAYER_ENERGY, 0); Put(SHOT_COUNT, 77);
    CHECK(!At(AT(KdcFlowTurnBegin)) && Get(LIVES) == 1 && Get(PLAYER_ENERGY) == 1);
    CHECK(Get(SHOT_COUNT) == 77);            /* shots are counted as always */
    Put(LIVES, 5); Put(PLAYER_ENERGY, 4);
    CHECK(!At(AT(KdcFlowTurnBegin)) && Untouched());
}

static void Saves(void)
{
    CHECK(!KdcRulesProgressOpen());          /* none chosen yet */
    Title(false);
    CHECK(KdcRulesProgressOpen());
    memset(sram, 0x11, SRAM);
    Title(true);                             /* starts from a copy of the ordinary progress */
    CHECK(!strcmp(root, "saves/casual") && sram[0] == 0x11 && SavedByte("saves/save.srm") == 0x11);
    memset(sram, 0x22, SRAM);
    CHECK(RtlWriteSram());
    CHECK(SavedByte("saves/save.srm") == 0x11 && SavedByte("saves/casual/save.srm") == 0x22);
    Title(true);                             /* the title again: nothing moves */
    CHECK(sram[0] == 0x22 && !strcmp(root, "saves/casual"));
    memset(sram, 0x33, SRAM);
    Title(false);
    CHECK(!strcmp(root, "saves") && sram[0] == 0x11 && SavedByte("saves/casual/save.srm") == 0x33);
    CHECK(!(KdcRules() & KDC_RULE_CASUAL));
    Title(true);                             /* and goes on where it was */
    CHECK(sram[0] == 0x33);
    /* The setting only takes effect at the title. */
    settings.casual = false;
    CHECK(KdcRules() & KDC_RULE_CASUAL);
    Title(false);
    /* When the ordinary save cannot be written, or its place is taken, nothing changes. */
    write_fails = true;
    Title(true);
    CHECK(!strcmp(root, "saves") && !(KdcRules() & KDC_RULE_CASUAL));
    write_fails = false;
    RtlSetSaveRoot("saves/practice");
    Title(true);
    CHECK(!KdcRulesProgressOpen());
    CHECK(!strcmp(root, "saves/practice") && !(KdcRules() & KDC_RULE_CASUAL));
    RtlSetSaveRoot("saves");
    netplay = true;
    Title(true);
    CHECK(!strcmp(root, "saves") && !(KdcRules() & KDC_RULE_CASUAL));
    netplay = false;
}

/* Characters keep their progress apart from both, and netplay has a save of its own. */
static void Characters(void)
{
    const unsigned dee = KDC_CHARACTER_KIPPY;
    Title(false);
    memset(sram, 0x11, SRAM);
    settings.characters = 1;
    settings.character[0] = KDC_CHARACTER_KIRBY;
    settings.character[1] = (int)dee;
    CHECK(!(KdcRules() & KDC_RULE_CHARACTERS));      /* only at the title */
    Title(false);
    CHECK(!strcmp(root, "saves/characters") && sram[0] == 0x11 && SavedByte("saves/save.srm") == 0x11);
    CHECK(KdcCharacterOf(0) == KDC_CHARACTER_KIRBY && KdcCharacterOf(2) == dee);
    memset(sram, 0x44, SRAM);
    Title(true);                             /* casual as well: from the ordinary save again */
    CHECK(!strcmp(root, "saves/casual-characters") && sram[0] == 0x11);
    CHECK(KdcRules() & KDC_RULE_CASUAL && KdcRulesSaveRoot(root) && !KdcRulesSaveRoot("saves/practice"));
    CHECK(SavedByte("saves/characters/save.srm") == 0x44 && SavedByte("saves/save.srm") == 0x11);
    /* A replay's characters are its own. */
    KdcRulesPlayback(true, 0);
    CHECK(KdcCharacterOf(2) == KDC_CHARACTER_KIRBY);
    KdcRulesPlayback(false, 0);
    /* A number that is no character never reaches the other flags. */
    settings.character[0] = 0x7f;
    settings.character[1] = -1;
    Title(false);
    CHECK(!(KdcRules() & ~(unsigned)(KDC_RULE_CASUAL | KDC_RULE_HOLD_ABILITY | KDC_RULE_CHARACTERS | KDC_RULE_CHARACTER_MASK)));
    CHECK(!(KdcRules() & (KDC_RULE_CASUAL | KDC_RULE_HOLD_ABILITY)));
    settings.character[0] = KDC_CHARACTER_KIRBY;
    settings.character[1] = (int)dee;
    Title(false);
    /* The players of a match need not choose alike. */
    char identity[96];
    snprintf(identity, sizeof(identity), "%s", KdcRulesNetplayIdentity());
    settings.characters = 0;
    CHECK(!strcmp(identity, KdcRulesNetplayIdentity()));
    Title(false);
    CHECK(!strcmp(root, "saves") && sram[0] == 0x11 && !(KdcRules() & KDC_RULE_CHARACTERS));
    settings.characters = 1;
    netplay = true;
    Title(false);
    CHECK(!strcmp(root, "saves") && !(KdcRules() & KDC_RULE_CHARACTERS));
    /* What the match agreed on counts, with the rule on or off here. */
    match[0] = KDC_CHARACTER_KURVY;
    match[1] = KDC_CHARACTER_KORBY;
    for (int on = 1; on >= 0; --on) {
        settings.characters = on;
        Title(false);
        CHECK(!strcmp(root, "saves") && KdcCharacterOf(0) == KDC_CHARACTER_KURVY &&
              KdcCharacterOf(2) == KDC_CHARACTER_KORBY);
    }
    match[0] = match[1] = KDC_CHARACTER_KIRBY;
    netplay = false;
    settings.characters = 0;
    Title(false);
}

static void Abilities(void)
{
    enum { ABILITIES = 11, L = 0x20, R = 0x10, A = 0x80 };
    for (unsigned ability = 1; ability <= ABILITIES; ++ability) {
        CHECK(KdcRulesKeepAbility(KDC_RULE_HOLD_ABILITY, L, ability, 3));
        CHECK(KdcRulesKeepAbility(KDC_RULE_HOLD_ABILITY, R | A, ability, 3));
        CHECK(!KdcRulesKeepAbility(KDC_RULE_HOLD_ABILITY, A, ability, 3));
        CHECK(!KdcRulesKeepAbility(KDC_RULE_HOLD_ABILITY, 0, ability, 3));
        CHECK(!KdcRulesKeepAbility(0, L | R, ability, 3));
        CHECK(!KdcRulesKeepAbility(KDC_RULE_CASUAL, L | R, ability, 3));
        CHECK(!KdcRulesKeepAbility(KDC_RULE_HOLD_ABILITY, L, 0, ability)); /* nothing to keep */
    }
    /* In the game: the buttons held by whoever is on turn, or the other player's own pad when
     * it is the waiting ball that was knocked into a foe. A new press is no hold. */
    enum { FOE = 0x40, NOW = 0x4f, HELD = 0x67 };
    for (unsigned player = 0; player < 2; ++player)
        for (unsigned turn = 0; turn < 2; ++turn)
            for (unsigned word = 0; word < 4; ++word) {
                static const unsigned words[] = {NOW, NOW + 2, HELD, PAD_BUTTONS};
                memset(ram, 0, sizeof(ram));
                settings.hold_ability = true;
                At(AT(KdcFlowHoleLoaded));
                Put(LIVE_PLAYER, player * 2);
                Put(TURN_PLAYER, turn * 2);
                Put(words[word], L);
                Put(PLAYER_ABILITY + player * 2, 5);
                Put(TASK_WORD_B + FOE, 3);
                cpu.X = FOE;
                /* On to where the foe becomes a star, which counts it as beaten. */
                const bool kept = player == turn ? word == 2 : word == player;
                CHECK(At(AT(FoeOfferAbility)) == (kept ? 0x828a8f : 0) && Untouched());
                Put(PLAYER_ABILITY + player * 2, 0);
                CHECK(!At(AT(FoeOfferAbility)) && Untouched());
            }
    /* Changed during a hole, it waits for the next. */
    settings.hold_ability = false;
    CHECK(KdcRules() & KDC_RULE_HOLD_ABILITY);
    At(AT(KdcFlowHoleLoaded));
    CHECK(!(KdcRules() & KDC_RULE_HOLD_ABILITY));
}

static void Sharing(void)
{
    /* A replay brings its own rules, and the player's come back after it. */
    Title(true);
    CHECK(KdcRules() == KDC_RULE_CASUAL);
    KdcRulesPlayback(true, KDC_RULE_HOLD_ABILITY);
    CHECK(KdcRules() == KDC_RULE_HOLD_ABILITY);
    Title(false);                            /* does not touch saves during playback */
    CHECK(!strcmp(root, "saves/casual"));
    KdcRulesPlayback(false, 0);
    CHECK(KdcRules() == KDC_RULE_CASUAL);
    /* What a restart passes on: the rules, or that the save in use is not the player's. */
    KdcRulesLeaveForRestart();
    CHECK(!strcmp(getenv("KDC_RESTART_RULES"), "1"));
    RtlSetSaveRoot("saves/replay");
    KdcRulesLeaveForRestart();
    CHECK(!strcmp(getenv("KDC_RESTART_RULES"), "other"));
    RtlSetSaveRoot("saves/casual");
    /* Netplay compares the identity: different rules, different text. */
    char original[64];
    settings.hold_ability = false;
    snprintf(original, sizeof(original), "%s", KdcRulesNetplayIdentity());
    settings.hold_ability = true;
    CHECK(strcmp(original, KdcRulesNetplayIdentity()));
}

static void Fill(const char *path, int value)
{
    static uint8_t image[SRAM];
    memset(image, value, SRAM);
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(image, 1, SRAM, f) == SRAM && !fclose(f));
}

/* What the run before left is in the environment: see test_casual_rules.py. */
static void Resumed(const char *how)
{
    RtlSetSaveRoot("saves/casual");
    RtlEnsureSaveDir();
    RtlSetSaveRoot("saves");
    Fill("saves/save.srm", 0x11);
    Fill("saves/casual/save.srm", 0x22);
    settings.casual = true;
    RtlReadSram();
    memset(sram, 0x55, SRAM);                /* the state's battery memory */
    KdcRulesStateLoaded();
    const bool own = !strcmp(how, "casual"), other = !strcmp(how, "replay");
    CHECK(sram[0] == (other ? 0x11 : 0x55));
    CHECK(!strcmp(root, own ? "saves/casual" : "saves"));
    CHECK(!!(KdcRules() & KDC_RULE_CASUAL) == own);
    CHECK(KdcRulesResumeRefused() == other && !KdcRulesResumeRefused());
    if (own) {
        CHECK(RtlWriteSram() && SavedByte("saves/save.srm") == 0x11);
        Title(true);                         /* what the title used to replace */
        CHECK(sram[0] == 0x55 && !strcmp(root, "saves/casual"));
        memset(sram, 0x66, SRAM);
        KdcRulesStateLoaded();               /* a later state is an ordinary one */
        CHECK(sram[0] == 0x66 && !strcmp(root, "saves/casual"));
        Title(false);
        CHECK(sram[0] == 0x11 && SavedByte("saves/casual/save.srm") == 0x66);
    } else if (other) {
        Title(true);
        CHECK(sram[0] == 0x22 && SavedByte("saves/save.srm") == 0x11);
    }
}

int main(int argc, char **argv)
{
    cpu.ram = ram;
    KdcRulesInitialize();
    if (argc == 2) {
        Resumed(argv[1]);
        return 0;
    }
    Saves();                                 /* first: the others leave a casual save */
    Characters();
    Energy();
    Falls();
    Abilities();
    Sharing();
    return 0;
}
