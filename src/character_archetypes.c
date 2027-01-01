/* See character_archetypes.h and docs/players.md. */
#include "character_archetypes.h"

#include "casual_rules.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"

#include <stdio.h>
#include <stdlib.h>

/* The points, by the instruction that follows the number. */
enum {
    SHOT_SPEED_KNOWN = 0x81c30f,        /* ShotSpeed, for the guide and the shot */
    SPIN_KNOWN = 0x81c2c4,              /* SpinFromChoice, before it is stored for the player */
    LAUNCH_KNOWN = 0x81ba62,            /* LaunchVelocityAt */
    AIR_STEP = 0x81805c,                /* the bounce of this step is set */
    GUIDE_AIR_STEP = 0x81b048,
    GROUND_STEP = 0x8180f0,             /* so is the friction */
    GUIDE_GROUND_STEP = 0x81b24f,
    BALL_KNOCKED = 0x82c5e2,            /* WaitingBallRespond */

    /* What the collision gives the waiting ball, in the direct page. */
    KNOCK_X = 0x36, KNOCK_Y = 0x38, KNOCK_Z = 0x3a,
};

static const KdcCharacterTuning kTunings[KDC_CHARACTER_COUNT] = {
    /*                       speed spin lift friction height along knock */
    [KDC_CHARACTER_KIRBY] = {256, 256, 256, 256, 256, 256, 256},
    [KDC_CHARACTER_KORBY] = {287, 256, 256, 256, 180, 256, 333},
    [KDC_CHARACTER_KURVY] = {256, 320, 282, 294, 256, 256, 256},
    [KDC_CHARACTER_KIPPY] = {256, 256, 256, 200, 320, 260, 256},
};
static bool registered;
static const char *const kIds[KDC_CHARACTER_COUNT] = {"kirby", "korby", "kurvy", "kippy"};

const KdcCharacterTuning *KdcCharacterTuningOf(unsigned character)
{
    return &kTunings[character < KDC_CHARACTER_COUNT ? character : KDC_CHARACTER_KIRBY];
}

const char *KdcCharacterId(unsigned character)
{
    return kIds[character < KDC_CHARACTER_COUNT ? character : KDC_CHARACTER_KIRBY];
}

uint16_t KdcCharacterScale(uint16_t value, unsigned factor)
{
    const int32_t scaled = (int32_t)(int16_t)value * (int32_t)factor / KDC_TUNE_ONE;
    return (uint16_t)(scaled > INT16_MAX ? INT16_MAX : scaled < -INT16_MAX ? -INT16_MAX : scaled);
}

unsigned KdcCharacterOf(unsigned player)
{
    const unsigned rules = KdcRules();
    if (!(rules & KDC_RULE_CHARACTERS)) return KDC_CHARACTER_KIRBY;
    return rules >> (KDC_RULE_CHARACTER_SHIFT + (player ? KDC_RULE_CHARACTER_BITS : 0)) &
           ((1u << KDC_RULE_CHARACTER_BITS) - 1);
}

static unsigned Word(const uint8_t *ram, unsigned address)
{
    return ram[address] | (unsigned)ram[address + 1] << 8;
}

/* The attract demos and the lessons are Kirby's: their buttons were recorded with his ball. */
static bool Recorded(const uint8_t *ram) { return Word(ram, DEMO_MODE) != 0; }

unsigned KdcCharacterShown(const uint8_t *ram, unsigned player)
{
    return Recorded(ram) ? KDC_CHARACTER_KIRBY : KdcCharacterOf(player);
}

static void Scale(uint8_t *ram, unsigned address, unsigned factor)
{
    if (factor == KDC_TUNE_ONE) return;
    const uint16_t value = KdcCharacterScale((uint16_t)Word(ram, address), factor);
    ram[address] = (uint8_t)value;
    ram[address + 1] = (uint8_t)(value >> 8);
}

void KdcCharacterTune(CpuState *cpu, uint32_t pc)
{
    if (!(KdcRules() & KDC_RULE_CHARACTERS)) return;
    uint8_t *ram = cpu->ram;
    if (Recorded(ram)) return;
    /* A step moves the live ball. All the rest, and the guide, belongs to who is on turn. */
    const uint32_t at = pc | 0x800000;
    const bool step = at == AIR_STEP || at == GROUND_STEP;
    const KdcCharacterTuning *tuning =
        KdcCharacterTuningOf(KdcCharacterOf(Word(ram, step ? LIVE_PLAYER : TURN_PLAYER)));
    switch (at) {
    case SHOT_SPEED_KNOWN:
        Scale(ram, SHOT_SPEED, tuning->speed);
        break;
    case SPIN_KNOWN:
        /* Of a rolling ball only the side; both parts are the curl of a lofted one. */
        Scale(ram, SPIN_X, tuning->spin);
        if (Word(ram, LOFT)) Scale(ram, SPIN_Y, tuning->spin);
        break;
    case LAUNCH_KNOWN:
        Scale(ram, VELOCITY_Z, tuning->lift);
        break;
    case AIR_STEP:
    case GUIDE_AIR_STEP:
        Scale(ram, BOUNCE_HEIGHT, tuning->bounce_height);
        Scale(ram, BOUNCE_SPEED, tuning->bounce_speed);
        break;
    case GROUND_STEP:
    case GUIDE_GROUND_STEP:
        Scale(ram, FRICTION, tuning->friction);
        break;
    case BALL_KNOCKED:
        for (unsigned part = KNOCK_X; part <= KNOCK_Z; part += KNOCK_Y - KNOCK_X)
            Scale(ram, cpu->D + part, tuning->knock);
        break;
    }
}

void KdcCharactersInitialize(void) { registered = false; }

void KdcCharactersUse(void)
{
    if (registered) return;
    registered = true;
    static const uint32_t points[] = {
        SHOT_SPEED_KNOWN, SPIN_KNOWN, LAUNCH_KNOWN, AIR_STEP, GUIDE_AIR_STEP, GROUND_STEP,
        GUIDE_GROUND_STEP, BALL_KNOCKED,
    };
    for (unsigned i = 0; i < sizeof(points) / sizeof(points[0]); ++i)
        if (!KdcFlowOnInside(points[i], KdcCharacterTune)) {
            fputs("Unable to register the characters\n", stderr);
            abort();
        }
}
