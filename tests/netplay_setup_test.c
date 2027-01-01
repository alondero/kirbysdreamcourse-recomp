/* The agreement before a network match, over a network and from peers that do their worst. */
#include "editor_course.h"
#include "editor_export.h"
#include "hole_editor.h"
#include "netplay_setup.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

/* Not reached here: only files that are read back need a place. */
bool snesrecomp_user_dir_path(const char *leaf, char *out, size_t size)
{
    snprintf(out, size, "%s", leaf);
    return true;
}

static uint32_t seed = 1;
static unsigned Random(unsigned below)
{
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % below;
}

/* ---- Two players and what lies between them ------------------------------------------- */

enum { FLYING = 512 };
typedef struct { uint8_t data[KDC_SETUP_PACKET_MAX]; size_t size; int from; unsigned due; } Packet;
typedef struct {
    KdcNetplaySetup setup;
    int slot, accepted;
    bool has;                              /* whether it has any offered course */
    KdcRefusal verdict;
    uint8_t *kept;
    size_t kept_size;
} Player;

static Packet flying[FLYING];
static unsigned flying_count, loss, now;   /* loss in percent */
static bool shuffle, drop_chunks;
static Player players[3];
static int host_seat;
static uint32_t sent_chunks;

static void Send(void *ctx, const void *data, size_t size)
{
    const Player *player = ctx;
    CHECK(size <= KDC_SETUP_PACKET_MAX);
    const bool chunk = ((const uint8_t *)data)[4] == 3;
    sent_chunks += chunk;
    if ((chunk && drop_chunks) || Random(100) < loss) return;
    for (int copies = shuffle && !Random(10) ? 2 : 1; copies-- && flying_count < FLYING;) {
        Packet *packet = &flying[flying_count++];
        memcpy(packet->data, data, size);
        packet->size = size;
        packet->from = player->slot;
        packet->due = now + 10 + (shuffle ? Random(80) : 0);
    }
}

static bool Have(void *ctx, const KdcCourseOffer *offer)
{
    (void)offer;
    return ((Player *)ctx)->has;
}

static KdcRefusal Accept(void *ctx, const KdcCourseOffer *offer, const uint8_t *bytes, size_t size)
{
    Player *player = ctx;
    CHECK(size == offer->size && size <= KDC_SETUP_COURSE_MAX);
    ++player->accepted;
    free(player->kept);
    player->kept = malloc(size);
    memcpy(player->kept, bytes, size);
    player->kept_size = size;
    return player->verdict;
}

static KdcSetupIdentity Identity(const char *version)
{
    KdcSetupIdentity identity = {.build = {1}, .mods = {2}, .rules = 1};
    snprintf(identity.version, sizeof(identity.version), "%s", version);
    return identity;
}

static void Begin(int index, int slot, const KdcSetupIdentity *identity, const KdcCourseOffer *offer,
                  const uint8_t *file, unsigned character)
{
    Player *player = &players[index];
    free(player->kept);
    KdcSetupEnd(&player->setup);
    *player = (Player){.slot = slot};
    const KdcSetupCalls calls = {.ctx = player, .send = Send, .have = Have, .accept = Accept};
    KdcSetupBegin(&player->setup, slot, slot == host_seat, identity, offer, file, &calls);
    if (slot >= 0) CHECK(KdcSetupChoose(&player->setup, character));
}

static void Start(const KdcCourseOffer *offer, const uint8_t *file)
{
    const KdcSetupIdentity same = Identity("1.2");
    flying_count = 0;
    drop_chunks = false;
    sent_chunks = 0;
    Begin(host_seat, host_seat, &same, offer, file, 1);
    Begin(!host_seat, !host_seat, &same, NULL, NULL, 3);
}

/* Runs both for a while. A player that is through goes on answering. */
static void Run(int result[2], unsigned ms)
{
    result[0] = result[1] = 0;
    for (const unsigned end = now + ms; now < end; now += 5) {
        for (unsigned i = 0; i < flying_count;) {
            if (flying[i].due > now) { ++i; continue; }
            const Packet packet = flying[i];
            flying[i] = flying[--flying_count];
            KdcSetupReceive(&players[!packet.from].setup, packet.from, packet.data, packet.size);
        }
        for (int i = 0; i < 2; ++i)
            if (result[i] >= 0) result[i] = KdcSetupPoll(&players[i].setup, now, result[!i] < 0);
        if (result[0] && result[1] && !flying_count) return;
    }
}

static void Refused(KdcRefusal why, int finder)
{
    int result[2];
    Run(result, 30000);
    for (int i = 0; i < 2; ++i) {
        const KdcNetplaySetup *setup = &players[i].setup;
        CHECK(result[i] == -1 && setup->refusal == why && !setup->settled);
        CHECK(setup->refused_by_peer == (i != finder));
        CHECK(strlen(KdcSetupMessage(setup)) > 20 && !strchr(KdcSetupMessage(setup), '%'));
    }
}

static void Agreed(void)
{
    int result[2];
    uint8_t hash[2][32];
    Run(result, 60000);
    for (int i = 0; i < 2; ++i) {
        CHECK(result[i] == 1);
        CHECK(players[i].setup.character[host_seat] == 1 && players[i].setup.character[!host_seat] == 3);
        KdcSetupAgreement(&players[i].setup, hash[i]);
    }
    CHECK(!memcmp(hash[0], hash[1], 32));
}

/* ---- The agreement ----------------------------------------------------------------------- */

static uint8_t file[KDC_SETUP_COURSE_MAX];

static KdcCourseOffer FileOffer(size_t size)
{
    KdcCourseOffer offer = {.kind = KDC_COURSE_FILE, .size = (uint32_t)size, .name = "Meadow"};
    for (size_t i = 0; i < size; ++i) file[i] = (uint8_t)Random(256);
    sha256_compute(file, size, offer.sha256);
    return offer;
}

static void Agreements(void)
{
    const KdcCourseOffer stock = {.kind = KDC_COURSE_STOCK};
    const size_t sizes[] = {1, KDC_SETUP_CHUNK, KDC_SETUP_CHUNK + 1, 50000, KDC_SETUP_COURSE_MAX};
    for (int network = 0; network < 3; ++network) {
        loss = network == 2 ? 25 : 0;
        shuffle = network > 0;
        Start(&stock, NULL);
        Agreed();
        for (unsigned i = 0; i < sizeof(sizes) / sizeof(*sizes); ++i) {
            const KdcCourseOffer offer = FileOffer(sizes[i]);
            Start(&offer, file);
            Agreed();
            CHECK(players[1].accepted == 1 && players[1].kept_size == sizes[i]);
            CHECK(!memcmp(players[1].kept, file, sizes[i]));
            CHECK(!players[0].accepted);
        }
    }
    /* A course that the guest received before is not sent again. */
    const KdcCourseOffer offer = FileOffer(5000);
    Start(&offer, file);
    players[1].has = true;
    Agreed();
    CHECK(!sent_chunks && !players[1].accepted);
    loss = 0;
    shuffle = false;
}

/* A READY from before the other player chose again arrives late, and over and over. */
static void LateReady(void)
{
    const KdcCourseOffer stock = {.kind = KDC_COURSE_STOCK};
    Start(&stock, NULL);
    KdcNetplaySetup *s = &players[0].setup;
    CHECK(!KdcSetupPoll(s, now, false));
    uint8_t ready[5 + 37] = {'K', 'D', 'S', KDC_SETUP_VERSION, 4};
    ready[6] = 0xaa;
    ready[5 + 33] = 1;
    KdcSetupReceive(s, 1, ready, sizeof(ready));
    CHECK(s->peer[1].ready && s->peer[1].agreement[0] == 0xaa);
    uint8_t newer[sizeof(ready)];
    memcpy(newer, ready, sizeof(ready));
    newer[6] = 0xbb;
    newer[5 + 33] = 2;
    KdcSetupReceive(s, 1, newer, sizeof(newer));
    for (int i = 0; i < 3; ++i) KdcSetupReceive(s, 1, ready, sizeof(ready));
    CHECK(s->peer[1].agreement[0] == 0xbb);
    KdcSetupReceive(s, 1, newer, sizeof(newer) - 4);     /* without its number */
    CHECK(s->peer[1].agreement[0] == 0xbb && !s->refusal);
}

static void Characters(void)
{
    const KdcCourseOffer stock = {.kind = KDC_COURSE_STOCK};
    int result[2];
    Start(&stock, NULL);
    CHECK(!KdcSetupChoose(&players[1].setup, KDC_SETUP_CHARACTERS));
    CHECK(KdcSetupChoose(&players[1].setup, KDC_SETUP_CHOOSING));
    Run(result, 20000);                    /* longer than any other wait is allowed to be */
    CHECK(!result[0] && !result[1]);
    CHECK(KdcSetupChoose(&players[0].setup, 0) && KdcSetupChoose(&players[0].setup, 1));
    CHECK(KdcSetupChoose(&players[1].setup, 3));
    Agreed();
    CHECK(!KdcSetupChoose(&players[0].setup, 0) && !KdcSetupChoose(&players[1].setup, 0));
}

/* What one side keeps in the bytes after a name does not count, nor does how a version is
 * written that cannot be shown. */
static void Names(void)
{
    KdcCourseOffer offer = {.kind = KDC_COURSE_SOLO};
    memset(offer.name, 'x', sizeof(offer.name));
    memcpy(offer.name, "../%s\\", 7);
    const KdcSetupIdentity same = Identity("1.2/%d \x01");
    Start(&offer, NULL);
    Begin(0, 0, &same, &offer, NULL, 1);
    Begin(1, 1, &same, NULL, NULL, 3);
    players[1].has = true;
    Agreed();
    CHECK(!strpbrk(players[1].setup.offer.name, "/\\%\""));
}

static void Refusals(void)
{
    const KdcCourseOffer stock = {.kind = KDC_COURSE_STOCK};
    KdcSetupIdentity other = Identity("1.3");
    Start(&stock, NULL);
    Begin(1, 1, &other, NULL, NULL, 3);
    int result[2];
    Run(result, 5000);
    CHECK(result[0] == -1 && result[1] == -1);
    CHECK(players[0].setup.refusal == KDC_REFUSE_VERSION && strstr(KdcSetupMessage(&players[0].setup), "(1.3)"));

    other = Identity("1.2");
    other.rules = 0;
    Start(&stock, NULL);
    Begin(1, 1, &other, NULL, NULL, 3);
    Run(result, 5000);
    CHECK(result[0] == -1 && result[1] == -1 && players[1].setup.refusal == KDC_REFUSE_RULES);

    other = Identity("1.2");
    other.mods[0] = 9;
    Start(&stock, NULL);
    Begin(1, 1, &other, NULL, NULL, 3);
    Run(result, 5000);
    CHECK(result[0] == -1 && result[1] == -1 && players[1].setup.refusal == KDC_REFUSE_MODS);

    KdcCourseOffer offer = {.kind = KDC_COURSE_PACK, .course = 4, .name = "Grump"};
    Start(&offer, NULL);
    Refused(KDC_REFUSE_PACK, 1);
    CHECK(strstr(KdcSetupMessage(&players[1].setup), "don't have the host's course pack \"Grump\""));

    offer = FileOffer(5000);
    file[4999] ^= 1;                       /* not what the hash says */
    Start(&offer, file);
    Refused(KDC_REFUSE_DAMAGED, 1);
    CHECK(!players[1].accepted);

    offer = FileOffer(5000);
    for (int i = 0; i < 2; ++i) {
        static const KdcRefusal verdicts[] = {KDC_REFUSE_COURSE, KDC_REFUSE_STORAGE};
        Start(&offer, file);
        players[1].verdict = verdicts[i];
        Refused(verdicts[i], 1);
    }

    offer.size = KDC_SETUP_COURSE_MAX + 1;
    Start(&offer, NULL);
    Refused(KDC_REFUSE_TOO_BIG, 1);
    CHECK(!players[1].setup.incoming && !sent_chunks);

    offer = FileOffer(5000);
    Start(&offer, file);
    drop_chunks = true;
    Refused(KDC_REFUSE_STALLED, 1);

    offer = (KdcCourseOffer){.name = "Meadow"};
    Start(&offer, NULL);
    KdcSetupRefuse(&players[0].setup, KDC_REFUSE_HOST_COURSE);
    Refused(KDC_REFUSE_HOST_COURSE, 0);
    CHECK(strstr(KdcSetupMessage(&players[0].setup), "\"Meadow\""));

    const KdcCourseOffer wrong[] = {
        {.kind = KDC_COURSE_KINDS}, {.kind = KDC_COURSE_SOLO, .course = 8}, {.kind = KDC_COURSE_SOLO, .extra = 2},
        {.kind = KDC_COURSE_FILE}, {.kind = KDC_COURSE_STOCK, .size = 1}, {.kind = KDC_COURSE_PACK, .size = 1},
    };
    for (unsigned i = 0; i < sizeof(wrong) / sizeof(*wrong); ++i) {
        Start(&wrong[i], NULL);
        players[1].has = true;
        Refused(KDC_REFUSE_PROTOCOL, 1);
    }

    /* A character that is none, from a peer that skips its own check. */
    Start(&stock, NULL);
    players[1].setup.character[1] = 7;
    Refused(KDC_REFUSE_PROTOCOL, 0);

    /* Nobody there, and somebody who left. */
    Start(&stock, NULL);
    int silent = 0;
    for (unsigned end = now + 12000; now < end && !silent; now += 5)
        silent = KdcSetupPoll(&players[0].setup, now, false);
    CHECK(silent == -1 && players[0].setup.refusal == KDC_REFUSE_SILENT);
    Start(&stock, NULL);
    KdcSetupChoose(&players[1].setup, KDC_SETUP_CHOOSING);
    Run(result, 1000);
    CHECK(KdcSetupPoll(&players[0].setup, now, true) == -1 && players[0].setup.refusal == KDC_REFUSE_LEFT);

    /* An agreed match is not undone by a late or false refusal. */
    Start(&stock, NULL);
    Agreed();
    const uint8_t refuse[] = {'K', 'D', 'S', KDC_SETUP_VERSION, 5, KDC_REFUSE_MODS, 0};
    KdcSetupReceive(&players[0].setup, 1, refuse, sizeof(refuse));
    CHECK(KdcSetupPoll(&players[0].setup, now, false) == 1);
}

/* The host can take the second seat. The characters stay with the seats. */
static void HostInTheSecondSeat(void)
{
    static uint8_t file[5000];
    for (size_t i = 0; i < sizeof(file); ++i) file[i] = (uint8_t)Random(256);
    KdcCourseOffer offer = {.kind = KDC_COURSE_FILE, .size = sizeof(file), .name = "Mine"};
    sha256_compute(file, sizeof(file), offer.sha256);
    host_seat = 1;
    Start(&offer, file);
    Agreed();
    CHECK(players[0].accepted == 1 && !players[1].accepted && !memcmp(players[0].kept, file, sizeof(file)));
    CHECK(players[0].setup.character[0] == 3 && players[0].setup.character[1] == 1);

    /* Two hosts cannot play each other. */
    const KdcCourseOffer stock = {.kind = KDC_COURSE_STOCK};
    const KdcSetupIdentity same = Identity("1.2");
    Start(&stock, NULL);
    host_seat = 0;
    Begin(0, 0, &same, &stock, NULL, 1);
    int result[2];
    Run(result, 5000);
    for (int i = 0; i < 2; ++i)
        CHECK(result[i] == -1 && players[i].setup.refusal == KDC_REFUSE_PROTOCOL);
}

/* A spectator only listens. */
static void Spectator(void)
{
    const KdcCourseOffer offer = {.kind = KDC_COURSE_SOLO, .course = 2};
    const KdcSetupIdentity same = Identity("1.2");
    for (int has = 0; has < 2; ++has) {
        Start(&offer, NULL);
        players[1].has = true;
        Begin(2, KDC_SETUP_SPECTATOR, &same, NULL, NULL, 0);
        players[2].has = has;
        int state[3] = {0};
        for (unsigned end = now + 3000; now < end; now += 5) {
            for (unsigned i = 0; i < flying_count;) {
                if (flying[i].due > now) { ++i; continue; }
                const Packet packet = flying[i];
                flying[i] = flying[--flying_count];
                CHECK(packet.from >= 0);
                KdcSetupReceive(&players[!packet.from].setup, packet.from, packet.data, packet.size);
                KdcSetupReceive(&players[2].setup, packet.from, packet.data, packet.size);
            }
            for (int i = 0; i < 3; ++i) state[i] = KdcSetupPoll(&players[i].setup, now, false);
        }
        CHECK(state[0] == 1 && state[1] == 1 && state[2] == (has ? 1 : -1));
        CHECK(has || players[2].setup.refusal == KDC_REFUSE_SPECTATOR);
    }
}

/* ---- Hostile packets ---------------------------------------------------------------------- */

/* One honest player and noise: random bytes, honest packets with changed bytes, cut packets.
 * It must not read or write anywhere else (the sanitizers watch), nor agree to anything that
 * the other side did not say. */
static void Fuzz(void)
{
    static Packet honest[FLYING];
    unsigned agreed = 0;
    for (int round = 0; round < 3000; ++round) {
        const KdcCourseOffer offer = FileOffer(1 + Random(6000));
        const int victim = round % 2;
        Start(&offer, file);
        for (unsigned step = 0; step < 60; ++step, now += 20) {
            const unsigned count = flying_count;
            memcpy(honest, flying, count * sizeof(*flying));
            flying_count = 0;
            for (unsigned i = 0; i < count; ++i) {
                Packet *packet = &honest[i];
                if (packet->from != victim) {
                    if (!Random(4)) {
                        Packet noise = *packet;
                        for (unsigned n = 1 + Random(4); n--;) noise.data[Random((unsigned)noise.size)] = (uint8_t)Random(256);
                        if (!Random(3)) noise.size = Random((unsigned)noise.size + 1);
                        if (!Random(8)) noise.size += Random((unsigned)(KDC_SETUP_PACKET_MAX - noise.size) + 1);
                        /* Exactly as long as it says, so that a read beyond the end shows. */
                        uint8_t *exact = malloc(noise.size ? noise.size : 1);
                        memcpy(exact, noise.data, noise.size);
                        KdcSetupReceive(&players[victim].setup, packet->from, exact, noise.size);
                        free(exact);
                        if (Random(2)) continue;
                    }
                }
                KdcSetupReceive(&players[!packet->from].setup, packet->from, packet->data, packet->size);
            }
            for (int i = 0; i < 2; ++i) KdcSetupPoll(&players[i].setup, now, false);
        }
        const KdcNetplaySetup *setup = &players[victim].setup;
        CHECK(setup->offer.size <= KDC_SETUP_COURSE_MAX || setup->refusal);
        if (!setup->settled) continue;
        uint8_t hash[32];
        KdcSetupAgreement(setup, hash);
        CHECK(!memcmp(hash, setup->peer[!victim].agreement, 32));
        CHECK(setup->character[0] < KDC_SETUP_CHARACTERS && setup->character[1] < KDC_SETUP_CHARACTERS);
        ++agreed;
    }
    CHECK(agreed);

    /* Wrong senders and requests for what is not there. */
    const KdcCourseOffer offer = FileOffer(3000);
    Start(&offer, file);
    KdcSetupPoll(&players[0].setup, now, false);
    const uint8_t request[] = {'K', 'D', 'S', KDC_SETUP_VERSION, 2, 3, 0, 0xff, 0xff, 1, 0};
    for (int from = -2; from < 9; ++from) if (from != 1) KdcSetupReceive(&players[0].setup, from, request, sizeof(request));
    KdcSetupReceive(&players[0].setup, 1, request, sizeof(request));
    CHECK(!sent_chunks);
    /* No flood of requests makes the host send more than its share. */
    const uint8_t first[] = {'K', 'D', 'S', KDC_SETUP_VERSION, 2, 0, 0};
    for (int i = 0; i < 5000; ++i) KdcSetupReceive(&players[0].setup, 1, first, sizeof(first));
    CHECK(sent_chunks && sent_chunks <= 32);
}

/* ---- The course itself --------------------------------------------------------------------- */

static uint8_t course[KDC_SETUP_COURSE_MAX + 1];

/* Eight holes of 64 by 64 in their fixed format. */
static size_t BuildCourse(int tees)
{
    size_t at = 0;
    memset(course, 0, sizeof(course));
    memcpy(course, "KDCC\1\0\0\0Meadow", 14);
    at = 8 + KDC_COURSE_NAME;
    for (int hole = 0; hole < KDC_COURSE_HOLES; ++hole) {
        uint8_t *to = course + at + 4;
        KdcHoleEditor made;
        memset(&made, 0, sizeof(made));
        for (int y = 1; y < 9; ++y)
            for (int x = 1; x < 9; ++x) made.cells[y][x].terrain = 1;
        made.min_width = made.min_height = KDC_EDITOR_START_SIZE;
        if (tees) made.cells[4][3].object = 12;
        made.cells[4][4].object = made.cells[4][5].object = 0x40;
        const size_t size = KdcEditorEncodeHole(&made, to);
        CHECK(size && size <= KDC_EDITOR_HOLE_BYTES);
        for (int i = 0; i < 4; ++i) course[at + (size_t)i] = (uint8_t)(size >> (8 * i));
        at += 4 + size;
    }
    return at;
}

static bool Playable(const uint8_t *bytes, size_t size)
{
    char message[160] = "";
    uint8_t *exact = malloc(size ? size : 1);
    memcpy(exact, bytes, size);
    const bool ok = KdcEditorCourseBuild(exact, size, NULL, 0, NULL, NULL, message, sizeof(message));
    free(exact);
    CHECK(ok || *message);
    return ok;
}

static void Courses(void)
{
    static uint8_t changed[sizeof(course)];
    size_t size = BuildCourse(1);
    CHECK(size <= KDC_SETUP_COURSE_MAX);
    CHECK(Playable(course, size));
    CHECK(!Playable(course, size - 1) && !Playable(course, size + 1) && !Playable(course, 0) && !Playable(course, 32));
    /* Sizes that no hole has. */
    const size_t header = 8 + KDC_COURSE_NAME + 4;
    memcpy(changed, course, size);
    changed[header + 5] = changed[header + 6] = 255;
    CHECK(!Playable(changed, size));
    memcpy(changed, course, size);
    changed[header - 4] = changed[header - 3] = changed[header - 2] = changed[header - 1] = 255;
    CHECK(!Playable(changed, size));
    /* A height without land below it. */
    memcpy(changed, course, size);
    uint8_t *cell = changed + header + 8 + 3 * (8 * changed[header + 5] + 1);
    CHECK(cell[0] == 1);
    cell[0] = 0;
    cell[1] = 9;
    (void)Playable(changed, size);
    for (int round = 0; round < 3000; ++round) {
        memcpy(changed, course, size);
        for (unsigned n = 1 + Random(6); n--;) changed[Random((unsigned)(round % 2 ? size : header + 12))] = (uint8_t)Random(256);
        (void)Playable(changed, round % 3 ? size : Random((unsigned)size + 1));
    }
    size = BuildCourse(0);
    CHECK(!Playable(course, size));
}

/* Another seed as the argument fuzzes with other bytes. */
int main(int argc, char **argv)
{
    if (argc > 1) seed = (uint32_t)strtoul(argv[1], NULL, 10);
    Agreements();
    LateReady();
    Characters();
    HostInTheSecondSeat();
    Names();
    Refusals();
    Spectator();
    Fuzz();
    Courses();
    for (int i = 0; i < 3; ++i) {
        KdcSetupEnd(&players[i].setup);
        free(players[i].kept);
    }
    puts("netplay setup passed");
    return 0;
}
