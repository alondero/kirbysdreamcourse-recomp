/* See netplay_match.h and docs/netplay.md. */
#include "netplay_match.h"

#include "character_archetypes.h"
#include "common_rtl.h"
#include "course_pack.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "editor_course.h"
#include "flow_points.h"
#include "kdc_config.h"
#include "netplay.h"
#include "netplay_courses.h"
#include "netplay_script.h"
#include "netplay_setup.h"
#include "sha256.h"
#include "snes/cart.h"
#include "snes/snes.h"
#if defined(SNES_HAS_LOBBY_CLIENT)
#include "snes_netplay.h"
#endif

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

enum {
    COURSE_SELECT_LEAVES = 0x83d6d6,   /* the RTL of MatchCourseSelect */
    CUSTOM_COURSE = 16,                /* the two-player course a custom one stands in for */
    MATCH_TAG = 0x4b44434d,
};
_Static_assert((int)KDC_SETUP_CHARACTERS == (int)KDC_CHARACTER_COUNT, "characters of the protocol");
/* No course file is larger than what the protocol takes. */
_Static_assert((int)KDC_SETUP_COURSE_MAX ==
               8 + KDC_COURSE_NAME + KDC_COURSE_HOLES * (4 + KDC_EDITOR_HOLE_BYTES), "course file size");

extern Snes *g_snes;

static KdcNetplaySetup setup;
static KdcSetupIdentity identity;
static uint8_t *file;                  /* host: the offered course */
static bool agreed, has_course, character_screen;
static unsigned pack, course;
static uint32_t key;                   /* of the agreement */
static uint32_t frame;

static void MakeDirectory(const char *path)
{
#ifdef _WIN32
    (void)_mkdir(path);
#else
    (void)mkdir(path, 0755);
#endif
}

/* ---- Courses --------------------------------------------------------------------------- */

static bool LoadCourse(const uint8_t *bytes, size_t size, char *message, size_t message_size)
{
    uint8_t *ips = NULL;
    size_t ips_size = 0;
    if (!g_snes || !g_snes->cart || !g_snes->cart->rom) return false;
    const bool ok = KdcEditorCourseBuild(bytes, size, g_snes->cart->rom, g_snes->cart->romImageSize, &ips,
                                         &ips_size, message, message_size) &&
                    KdcCoursePackLoadSession(ips, ips_size, message, message_size);
    free(ips);
    return ok;
}

/* Received courses are kept apart from the player's own, under a name made from the hash
 * found here. Nothing the other side sends is part of a path. */
static void ReceivedPath(const uint8_t sha256[32], char path[128])
{
    int at = snprintf(path, 128, "saves/netplay/received/");
    for (int i = 0; i < 32; ++i) at += snprintf(path + at, 128 - (size_t)at, "%02x", sha256[i]);
    snprintf(path + at, 128 - (size_t)at, ".kdccourse");
}

static bool HaveReceived(const KdcCourseOffer *offer)
{
    char path[128], message[160] = "";
    ReceivedPath(offer->sha256, path);
    FILE *in = fopen(path, "rb");
    if (!in) return false;
    uint8_t *bytes = malloc((size_t)offer->size + 1), hash[32];
    const size_t size = bytes ? fread(bytes, 1, (size_t)offer->size + 1, in) : 0;
    fclose(in);
    bool ok = size == offer->size;
    if (ok) {
        sha256_compute(bytes, size, hash);
        ok = !memcmp(hash, offer->sha256, 32) && LoadCourse(bytes, size, message, sizeof(message));
    }
    free(bytes);
    return ok;
}

static bool Have(void *ctx, const KdcCourseOffer *offer)
{
    (void)ctx;
    if (offer->kind == KDC_COURSE_SOLO) return true;
    if (offer->kind == KDC_COURSE_FILE) return HaveReceived(offer);
    KdcCoursePacksEnsureLoaded();
    const int index = KdcCoursePackFindByHash(offer->sha256);
    return index >= 0 && offer->course < KdcCoursePackGet((unsigned)index)->course_count;
}

static KdcRefusal Accept(void *ctx, const KdcCourseOffer *offer, const uint8_t *bytes, size_t size)
{
    char path[128], message[160] = "";
    (void)ctx;
    if (!LoadCourse(bytes, size, message, sizeof(message))) {
        fprintf(stderr, "Netplay: the received course can't be played: %s\n", message);
        return KDC_REFUSE_COURSE;
    }
    MakeDirectory("saves");
    MakeDirectory("saves/netplay");
    MakeDirectory("saves/netplay/received");
    ReceivedPath(offer->sha256, path);
    if (!KdcEditorWriteFile(path, bytes, size)) return KDC_REFUSE_STORAGE;
    fprintf(stderr, "Netplay: received the course \"%s\" (%u bytes)\n", offer->name, (unsigned)size);
    return KDC_REFUSE_NONE;
}

/* ---- Agreement -------------------------------------------------------------------------- */

static void Agree(void)
{
    const KdcCourseOffer *offer = &setup.offer;
    uint8_t hash[32];
    KdcSetupAgreement(&setup, hash);
    key = hash[0] | (uint32_t)hash[1] << 8 | (uint32_t)hash[2] << 16 | (uint32_t)hash[3] << 24;
    has_course = offer->kind != KDC_COURSE_STOCK;
    course = offer->course;
    if (offer->kind == KDC_COURSE_SOLO)
        pack = (unsigned)KdcCoursePackFindById(offer->extra ? "1p-extra" : "1p-normal");
    else if (offer->kind == KDC_COURSE_PACK) pack = (unsigned)KdcCoursePackFindByHash(offer->sha256);
    else pack = KDC_PACK_SESSION;
    agreed = true;
    fprintf(stderr, "Netplay: match agreed (%08x): %s; %s against %s\n", (unsigned)key, offer->name,
            KdcCharacterId(setup.character[0]), KdcCharacterId(setup.character[1]));
}

#if defined(SNES_HAS_LOBBY_CLIENT)
static void Send(void *ctx, const void *data, size_t size)
{
    (void)ctx;
    (void)snes_netplay_send_match_data(data, size);
}

static void Start(void *ctx, int local_slot, int room_host, int spectator)
{
    static const KdcSetupCalls calls = {.send = Send, .have = Have, .accept = Accept};
    const KdcSettings *s = KdcSettingsCurrent();
    KdcCourseOffer offer = {0};
    char message[160] = "";
    (void)ctx;
    KdcSetupEnd(&setup);
    free(file);
    file = NULL;
    agreed = has_course = false;
    key = frame = 0;
    KdcCoursePackClearActive();
    KdcCoursePackUnloadSession();
    bool usable = true;
    if (room_host && !spectator) {
        usable = KdcNetplayCourseOffer(s->netplay_course, &offer, &file, message, sizeof(message));
        if (usable && file) usable = LoadCourse(file, offer.size, message, sizeof(message));
        if (!usable) fprintf(stderr, "Netplay: the chosen course can't be used: %s\n", message);
    }
    KdcSetupBegin(&setup, spectator ? KDC_SETUP_SPECTATOR : local_slot, room_host != 0, &identity, &offer,
                  file, &calls);
    KdcSetupChoose(&setup, character_screen ? KDC_SETUP_CHOOSING :
                           s->characters ? (unsigned)s->character[0] : KDC_CHARACTER_KIRBY);
    if (!usable) KdcSetupRefuse(&setup, KDC_REFUSE_HOST_COURSE);
}

static int Poll(void *ctx, uint32_t now_ms, int peer_gone)
{
    uint8_t data[SNES_NETPLAY_MATCH_DATA_MAX];
    int size, from = -1;
    (void)ctx;
    while ((size = snes_netplay_take_match_data(data, sizeof(data), &from)) > 0)
        KdcSetupReceive(&setup, from, data, (size_t)size);
    const int result = KdcSetupPoll(&setup, now_ms, peer_gone != 0);
    if (result > 0 && !agreed) Agree();
    return result;
}

static const char *Refusal(void *ctx)
{
    (void)ctx;
    return KdcSetupMessage(&setup);
}
#endif

const char *KdcNetplayMatchRefusal(void) { return KdcSetupMessage(&setup); }

static void HashText(const char *text, uint8_t hash[32])
{
    sha256_compute((const uint8_t *)text, strlen(text), hash);
}

void KdcNetplayMatchPrepare(const char *version, const char *build, const char *mods)
{
    memset(&identity, 0, sizeof(identity));
    snprintf(identity.version, sizeof(identity.version), "%s", version);
    HashText(build, identity.build);
    HashText(mods, identity.mods);
    identity.rules = KdcSettingsCurrent()->hold_ability != 0;
#if defined(SNES_HAS_LOBBY_CLIENT)
    const SnesNetplayMatchSetup hooks = {.start = Start, .poll = Poll, .refusal = Refusal};
    snes_netplay_set_match_setup(&hooks);
#endif
}

void KdcNetplayMatchEnd(void)
{
#if defined(SNES_HAS_LOBBY_CLIENT)
    snes_netplay_set_match_setup(NULL);
#endif
    KdcSetupEnd(&setup);
    free(file);
    file = NULL;
    agreed = has_course = character_screen = false;
    KdcCoursePackClearActive();
    KdcCoursePackUnloadSession();
}

/* ---- Characters ------------------------------------------------------------------------- */

unsigned KdcNetplayCharacter(unsigned player)
{
    return agreed ? setup.character[player & 1] : KDC_CHARACTER_KIRBY;
}

void KdcNetplayUseCharacterScreen(bool use)
{
    if (!setup.started) character_screen = use;
}

bool KdcNetplayAwaitsCharacter(void)
{
    return KdcNetplayGated() && setup.started && !setup.refusal && setup.slot >= 0 &&
           setup.character[setup.slot] == KDC_SETUP_CHOOSING;
}

bool KdcNetplayChooseCharacter(unsigned character) { return KdcSetupChoose(&setup, character); }

bool KdcNetplayPeerCharacter(unsigned *character)
{
    if (setup.slot < 0 || !setup.peer[!setup.slot].heard) return false;
    *character = setup.character[!setup.slot];
    return *character != KDC_SETUP_CHOOSING;
}

/* ---- In the game ------------------------------------------------------------------------- */

static void WriteWord(uint8_t *ram, unsigned address, unsigned value)
{
    ram[address] = (uint8_t)value;
    ram[address + 1] = (uint8_t)(value >> 8);
}

/* What happens here depends on the agreement and the game's memory alone, so that it comes
 * out the same on both sides and after a rollback. */
static void Observe(CpuState *cpu, uint32_t pc)
{
    uint8_t *ram = cpu->ram;
    if (!KdcNetplayGated() || !has_course) return;
    switch (pc & 0x7fffff) {
    case KDC_SITE(KdcFlowBootReady):
        /* Past the title and the menus, which have no such course. */
        WriteWord(ram, TWO_PLAYER, 1);
        WriteWord(ram, EXTRA_COURSES, 0);
        KdcFlowRedirect(AT(GameStart));
        break;
    case KDC_SITE(KdcFlowEnterTitle):
        KdcCoursePackClearActive();
        break;
    case KDC_SITE(KdcFlowCourseSelect):
        /* Also after the last hole: the course begins again. */
        (void)KdcCoursePackSelect(pack, course);
        WriteWord(ram, IN_COURSE_SELECT, 2);
        WriteWord(ram, PLAYER_ABILITY, 0);
        WriteWord(ram, PLAYER_2_ABILITY, 0);
        WriteWord(ram, COURSE, CUSTOM_COURSE);
        WriteWord(ram, COURSE_WORD, CUSTOM_COURSE * 2);
        WriteWord(ram, COURSE_NOT_CHOSEN, 0);
        KdcFlowRedirect(COURSE_SELECT_LEAVES);
        break;
    }
}

void KdcNetplayMatchInitialize(void)
{
    static const uint32_t sites[] = {
        AT(KdcFlowBootReady), AT(KdcFlowEnterTitle), AT(KdcFlowCourseSelect),
    };
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i)
        if (!KdcFlowOn(sites[i], Observe)) {
            fputs("Unable to register the netplay course\n", stderr);
            abort();
        }
}

uint32_t KdcNetplayMatchFrames(void) { return frame; }
int KdcNetplaySeat(void) { return setup.slot; }
void KdcNetplayMatchFrame(void) { KdcNetplayScriptFrame(++frame); }

void KdcNetplayMatchWrite(uint32_t out[KDC_NETPLAY_MATCH_WORDS])
{
    out[0] = MATCH_TAG;
    out[1] = has_course && KdcCoursePackHasActive();
    out[2] = key;
    out[3] = frame;
}

bool KdcNetplayMatchValid(const uint32_t in[KDC_NETPLAY_MATCH_WORDS])
{
    return in[0] == MATCH_TAG && in[1] <= has_course && in[2] == key;
}

void KdcNetplayMatchRestore(const uint32_t in[KDC_NETPLAY_MATCH_WORDS])
{
    frame = in[3];
    if ((in[1] != 0) == KdcCoursePackHasActive()) return;
    if (in[1]) (void)KdcCoursePackSelect(pack, course);
    else KdcCoursePackClearActive();
}
