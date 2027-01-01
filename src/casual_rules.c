/* See casual_rules.h, docs/casual-rules.md and docs/hole-flow.md. */
#include "casual_rules.h"

#include "character_archetypes.h"
#include "common_rtl.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include "kdc_config.h"
#include "netplay.h"
#include "replay.h"
#include "snes_osd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    /* Points within routines, and where the game goes on without what they do. */
    FALL_TAKES_ENERGY = 0x80f83b,  FALL_ENERGY_TAKEN = 0x80f83e,  /* FallEnergyLost */
    LIFE_SPENT_AT_RETURN = 0x80f8f8,                              /* the RTL of EnergyFill */
    BATTLE_IS_OVER = 0x80f21a,     BATTLE_AGAIN = 0x80f226,       /* CourseChooseAndStart */
    ENERGY_CHANGED = 0x83ac1c,                                    /* the RTL of EnergyChange */
    BATTLE_LIFE_LOST = 0x87e8cd,                                  /* the RTS of BattleLifeLost */
    FOE_BECOMES_STAR = 0x828a8f,                                  /* FoeOfferAbility */

    EVENT_LOSS = 0x100,            /* EnergyChange: A = player word, plus this for a loss */
    BUTTON_R = 0x10, BUTTON_L = 0x20,
    PAD_NOW = 0x4f,                /* held buttons of the two pads */
    PAD_HELD = 0x67,               /* and of whoever is on turn */
    FOE_ABILITY = TASK_WORD_B,     /* of the foe's task */
};
/* By what changes the progress. */
enum { APART_CASUAL = 1, APART_CHARACTERS = 2, APART_COUNT = 4 };
static const char *const kRoots[APART_COUNT] = {
    "saves", "saves/casual", "saves/characters", "saves/casual-characters",
};

static unsigned active;            /* latched rules of the player */
static bool playback;
static unsigned playback_rules;
/* The ordinary battery image while another one is in use. */
static uint8_t *ordinary;
static int ordinary_size;
static unsigned apart;             /* which one: APART_* */

unsigned KdcRules(void) { return playback ? playback_rules : active; }

void KdcRulesPlayback(bool playing, unsigned rules)
{
    playback = playing;
    playback_rules = playing ? rules : 0;
    if (playback_rules & KDC_RULE_CHARACTERS) KdcCharactersUse();
}

const char *KdcRulesNetplayIdentity(void)
{
    /* Casual mode only concerns one player, and never applies to netplay. */
    return KdcSettingsCurrent()->hold_ability ? "rules=hold-ability" : "rules=original";
}

bool KdcRulesKeepAbility(unsigned rules, unsigned held, unsigned current, unsigned offered)
{
    return (rules & KDC_RULE_HOLD_ABILITY) && (held & (BUTTON_L | BUTTON_R)) && current && offered;
}

static unsigned Word(const uint8_t *ram, unsigned address)
{
    return ram[address] | (unsigned)ram[address + 1] << 8;
}

static void Write(uint8_t *ram, unsigned address, unsigned value)
{
    ram[address] = (uint8_t)value;
    ram[address + 1] = (uint8_t)(value >> 8);
}

/* Move to the save of the wanted mode. It fails closed: when the ordinary progress cannot be
 * put aside, the game keeps the original rules. At startup it is still as in its file, which
 * then stays untouched. */
static void ChooseSave(unsigned wanted, bool startup)
{
    if (wanted == apart) return;
    if (!g_sram || g_sram_size <= 0) return;
    if (apart) {
        if (strcmp(RtlSaveRoot(), kRoots[apart]) || g_sram_size != ordinary_size) return;
        if (!RtlWriteSram()) fputs("Optional rules: could not save their progress\n", stderr);
        memcpy(g_sram, ordinary, (size_t)ordinary_size);
        free(ordinary);
        ordinary = NULL;
        apart = 0;
        RtlSetSaveRoot(kRoots[0]);
        fputs("Optional rules: off\n", stderr);
    }
    if (wanted) {
        if (strcmp(RtlSaveRoot(), kRoots[0])) return;
        uint8_t *copy = malloc((size_t)g_sram_size);
        if (!copy) return;
        memcpy(copy, g_sram, (size_t)g_sram_size);
        if (!startup && !RtlWriteSram()) {
            free(copy);
            fputs("Optional rules: could not save progress, playing by the original ones\n", stderr);
            snes_osd_push("Casual mode and characters are off: progress could not be saved.", 4000);
            return;
        }
        ordinary = copy;
        ordinary_size = g_sram_size;
        apart = wanted;
        RtlSetSaveRoot(kRoots[apart]);
        RtlEnsureSaveDir();
        RtlReadSram();             /* keeps the copy when there is no such save yet */
        fprintf(stderr, "Optional rules: on, saving to %s\n", kRoots[apart]);
    }
}

bool KdcRulesSaveRoot(const char *root)
{
    for (unsigned i = 0; i < APART_COUNT; ++i) if (!strcmp(root, kRoots[i])) return true;
    return false;
}

static unsigned Characters(unsigned first, unsigned second)
{
    const unsigned mask = (1u << KDC_RULE_CHARACTER_BITS) - 1;
    return KDC_RULE_CHARACTERS | (first & mask) << KDC_RULE_CHARACTER_SHIFT |
           (second & mask) << (KDC_RULE_CHARACTER_SHIFT + KDC_RULE_CHARACTER_BITS);
}

bool KdcRulesCharactersOpen(void)
{
    return !playback && (active & KDC_RULE_CHARACTERS) && !KdcNetplayGated();
}

void KdcRulesTakeCharacters(void)
{
    if (KdcRulesCharactersOpen())
        active = (active & ~KDC_RULE_CHARACTER_MASK) | Characters((unsigned)KdcSettingsCurrent()->character[0],
                                                                   (unsigned)KdcSettingsCurrent()->character[1]);
}

/* One player on a hole, or in the last battle, and not a recorded demo: that one ends as it was recorded. */
static bool Casual(const uint8_t *ram)
{
    return (KdcRules() & KDC_RULE_CASUAL) && !Word(ram, TWO_PLAYER) && !Word(ram, DEMO_MODE);
}

static void Observe(CpuState *cpu, uint32_t pc)
{
    uint8_t *ram = cpu->ram;
    switch (pc & 0x7fffff) {
    case KDC_SITE(KdcFlowBootReady):
    case KDC_SITE(KdcFlowEnterTitle): {
        if (playback) return;
        /* Netplay has a save of its own already. */
        const KdcSettings *s = KdcSettingsCurrent();
        const bool netplay = KdcNetplayGated();
        const unsigned wanted = netplay ? 0 : (s->casual ? APART_CASUAL : 0) |
                                              (s->characters ? APART_CHARACTERS : 0);
        static bool started;
        ChooseSave(wanted, !started);
        started = true;
        active &= ~(KDC_RULE_CASUAL | KDC_RULE_CHARACTERS | KDC_RULE_CHARACTER_MASK);
        if (apart & APART_CASUAL) active |= KDC_RULE_CASUAL;
        if (!netplay && apart & APART_CHARACTERS)
            active |= Characters((unsigned)s->character[0], (unsigned)s->character[1]);
        /* Each player brought a character of their own: netplay_setup.h. */
        if (netplay && (KdcNetplayCharacter(0) || KdcNetplayCharacter(1)))
            active |= Characters(KdcNetplayCharacter(0), KdcNetplayCharacter(1));
        if (active & KDC_RULE_CHARACTERS) KdcCharactersUse();
        break;
    }
    case KDC_SITE(KdcFlowHoleLoaded):
        active = (active & ~KDC_RULE_HOLD_ABILITY) |
                 (KdcSettingsCurrent()->hold_ability ? KDC_RULE_HOLD_ABILITY : 0);
        break;
    case KDC_SITE(KdcFlowTurnBegin):
        /* The last battle can leave a player without a life in reserve. */
        if (!Casual(ram)) return;
        if (!Word(ram, LIVES)) Write(ram, LIVES, 1);
        if (!Word(ram, PLAYER_ENERGY)) Write(ram, PLAYER_ENERGY, 1);
        break;
    case KDC_SITE(EnergyChange):
        if (Casual(ram) && cpu->A == EVENT_LOSS && Word(ram, PLAYER_ENERGY) <= 1)
            KdcFlowRedirect(ENERGY_CHANGED);
        break;
    case FALL_TAKES_ENERGY & 0x7fffff:
        if (!Casual(ram)) return;
        Write(ram, PLAYER_ENERGY, 1);
        KdcFlowRedirect(FALL_ENERGY_TAKEN);
        break;
    case KDC_SITE(LifeSpendAtReturn):
        if (Casual(ram)) KdcFlowRedirect(LIFE_SPENT_AT_RETURN);
        break;
    case KDC_SITE(BattleLifeLost):
        if (Casual(ram)) KdcFlowRedirect(BATTLE_LIFE_LOST);
        break;
    case BATTLE_IS_OVER & 0x7fffff:
        /* As after CONTINUE on the Game Over screen: choose a course again. */
        if (Casual(ram)) KdcFlowRedirect(BATTLE_AGAIN);
        break;
    case KDC_SITE(FoeOfferAbility): {
        if (Word(ram, DEMO_MODE)) return;
        const unsigned player = Word(ram, LIVE_PLAYER) & 2;
        const unsigned foe = cpu->X;
        const unsigned held = Word(ram, player == Word(ram, TURN_PLAYER) ? PAD_HELD : PAD_NOW + player);
        if (!KdcRulesKeepAbility(KdcRules(), held,
                                 Word(ram, PLAYER_ABILITY + player), Word(ram, FOE_ABILITY + foe)))
            return;
        KdcFlowRedirect(FOE_BECOMES_STAR);
        break;
    }
    }
}

void KdcRulesInitialize(void)
{
    static const uint32_t sites[] = {
        AT(KdcFlowBootReady), AT(KdcFlowEnterTitle), AT(KdcFlowHoleLoaded), AT(KdcFlowTurnBegin), AT(EnergyChange),
        FALL_TAKES_ENERGY, AT(LifeSpendAtReturn), AT(BattleLifeLost), BATTLE_IS_OVER,
        AT(FoeOfferAbility),
    };
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!KdcFlowOn(sites[i], Observe)) {
            fputs("Unable to register the optional rules\n", stderr);
            abort();
        }
    KdcCharactersInitialize();
}
