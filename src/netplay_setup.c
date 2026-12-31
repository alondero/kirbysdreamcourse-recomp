/* See netplay_setup.h and docs/netplay.md. */
#include "netplay_setup.h"

#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MSG_HELLO = 1, MSG_REQUEST, MSG_CHUNK, MSG_READY, MSG_REFUSE };
enum {
    HEADER = 5,                /* "KDS", version, message */
    HELLO_BYTES = HEADER + 1 + 1 + 1 + 1 + 4 + 24 + 32 + 32 + 3 + 4 + 32 + KDC_SETUP_NAME,
    REQUEST_CHUNKS = 16,       /* asked for at a time */
    READY_HEARD = 1,           /* READY: the sender has the other READY */
    REFUSE_ECHO = 1,           /* REFUSE: an answer to one */

    HELLO_MS = 100, REQUEST_MS = 80, ECHO_MS = 50,
    LINGER_MS = 600,           /* how long a refusal waits for its answer */
    SILENT_MS = 10000, STALL_MS = 15000, DIFFER_MS = 5000, SETUP_MS = 5 * 60 * 1000,
    REPEAT_MS = 2000,          /* READY goes on for spectators and lost packets */
};
_Static_assert(HEADER + 4 + (int)KDC_SETUP_CHUNK <= (int) KDC_SETUP_PACKET_MAX, "chunk fits a packet");
_Static_assert((int)HELLO_BYTES <= (int)KDC_SETUP_PACKET_MAX, "hello fits a packet");

/* What the player reads: where the reason was found, and on the other side. */
static const char *const kMessages[KDC_REFUSE_COUNT][2] = {
    [KDC_REFUSE_VERSION] = {
        "The other player has another version of the game (%s). Both need the same one.",
        "The other player has another version of the game (%s). Both need the same one."},
    [KDC_REFUSE_RULES] = {
        "Both players need the same choice for \"Hold to keep ability\" under Mods.",
        "Both players need the same choice for \"Hold to keep ability\" under Mods."},
    [KDC_REFUSE_MODS] = {
        "Both players need the same gameplay mods.", "Both players need the same gameplay mods."},
    [KDC_REFUSE_HOST_COURSE] = {
        "The course \"%s\" can't be used. Choose another netplay course under Mods.",
        "The host's course can't be used. Ask the host to choose another one."},
    [KDC_REFUSE_PACK] = {
        "You don't have the host's course pack \"%s\". Get the same .ips file, or ask for another course.",
        "The other player doesn't have the same file for \"%s\". Share it or choose another course."},
    [KDC_REFUSE_TOO_BIG] = {
        "The host's course is larger than any course can be, so it was not received.",
        "The other player's game refused the course: it is too large."},
    [KDC_REFUSE_DAMAGED] = {
        "The host's course arrived damaged. Try again.",
        "The course arrived damaged at the other player. Try again."},
    [KDC_REFUSE_COURSE] = {
        "The host's course \"%s\" isn't one the game can play, so it was not kept.",
        "The other player's game can't play the course \"%s\". Open it in the editor to see why."},
    [KDC_REFUSE_STORAGE] = {
        "The host's course couldn't be saved. Check the free space.",
        "The other player's game couldn't save the course."},
    [KDC_REFUSE_PROTOCOL] = {
        "The other player's game sent something this game doesn't understand.",
        "The other player's game didn't understand this one."},
    [KDC_REFUSE_SILENT] = {
        "The other player's game didn't answer. Check that both have the same version.",
        "The other player's game had no answer from this one. Try again."},
    [KDC_REFUSE_LEFT] = {
        "The other player left before the match began.", "The other player left before the match began."},
    [KDC_REFUSE_STALLED] = {
        "The match could not be set up over this connection. Try again.",
        "The match could not be set up over this connection. Try again."},
    [KDC_REFUSE_SPECTATOR] = {
        "You can only watch this course if you have it too.", "The match can't be watched."},
};

static uint8_t *Put(uint8_t *to, uint32_t value, unsigned bytes)
{
    while (bytes--) { *to++ = (uint8_t)value; value >>= 8; }
    return to;
}

static uint32_t Get(const uint8_t *from, unsigned bytes)
{
    uint32_t value = 0;
    while (bytes--) value = value << 8 | from[bytes];
    return value;
}

static uint8_t *PutBytes(uint8_t *to, const void *bytes, size_t size)
{
    memcpy(to, bytes, size);
    return to + size;
}

/* Text of the other side: printable, and without what a format or a path could mean. */
static void Clean(char *to, const uint8_t *from, size_t size)
{
    size_t i = 0;
    for (; i + 1 < size && from[i]; ++i)
        to[i] = from[i] >= ' ' && from[i] < 127 && !strchr("%/\\\"", from[i]) ? (char)from[i] : ' ';
    memset(to + i, 0, size - i);
}

static bool Elapsed(const KdcNetplaySetup *s, uint32_t since, uint32_t ms) { return s->now - since >= ms; }

static void Send(KdcNetplaySetup *s, unsigned message, const uint8_t *body, size_t size)
{
    uint8_t packet[KDC_SETUP_PACKET_MAX];
    if (s->slot == KDC_SETUP_SPECTATOR || size > sizeof(packet) - HEADER) return;
    memcpy(packet, "KDS", 3);
    packet[3] = KDC_SETUP_VERSION;
    packet[4] = (uint8_t)message;
    if (size) memcpy(packet + HEADER, body, size);
    s->calls.send(s->calls.ctx, packet, HEADER + size);
}

static uint8_t *PutOffer(uint8_t *at, const KdcCourseOffer *offer)
{
    *at++ = offer->kind;
    *at++ = offer->extra;
    *at++ = offer->course;
    at = Put(at, offer->size, 4);
    at = PutBytes(at, offer->sha256, 32);
    return PutBytes(at, offer->name, KDC_SETUP_NAME);
}

static void SendHello(KdcNetplaySetup *s)
{
    uint8_t body[HELLO_BYTES - HEADER], *at = body;
    if (s->slot == KDC_SETUP_SPECTATOR) return;
    *at++ = (uint8_t)s->slot;
    *at++ = s->host == s->slot;
    *at++ = s->character[s->slot];
    *at++ = s->identity.rules;
    at = Put(at, ++s->sequence, 4);
    at = PutBytes(at, s->identity.version, sizeof(s->identity.version));
    at = PutBytes(at, s->identity.build, 32);
    at = PutBytes(at, s->identity.mods, 32);
    static const KdcCourseOffer none;
    (void)PutOffer(at, s->host == s->slot ? &s->offer : &none);
    Send(s, MSG_HELLO, body, sizeof(body));
}

static void SendRefusal(KdcNetplaySetup *s, bool echo)
{
    const uint8_t body[2] = {(uint8_t)s->refusal, echo ? REFUSE_ECHO : 0};
    Send(s, MSG_REFUSE, body, sizeof(body));
}

static void Refuse(KdcNetplaySetup *s, KdcRefusal why, bool by_peer)
{
    if (s->refusal || s->settled) return;
    s->refusal = why;
    s->refused_by_peer = by_peer;
    s->refused_at = s->now;
    const char *format = kMessages[why][by_peer];
    /* Every %s of a message is a cleaned name or version. */
    const char *what = why == KDC_REFUSE_VERSION ? (*s->peer_version ? s->peer_version : "unknown") : s->offer.name;
    const char *mark = strstr(format, "%s");
    if (mark) snprintf(s->message, sizeof(s->message), "%.*s%s%s", (int)(mark - format), format, what, mark + 2);
    else snprintf(s->message, sizeof(s->message), "%s", format);
    for (int i = 0; i < 3; ++i) SendRefusal(s, by_peer);
}

void KdcSetupRefuse(KdcNetplaySetup *s, KdcRefusal why) { Refuse(s, why, false); }
const char *KdcSetupMessage(const KdcNetplaySetup *s) { return s->message; }

void KdcSetupAgreement(const KdcNetplaySetup *s, uint8_t out[32])
{
    uint8_t text[4 + 2 + 7 + 32 + KDC_SETUP_NAME] = "KDS2", *at = text + 4;
    *at++ = s->character[0];
    *at++ = s->character[1];
    (void)PutOffer(at, &s->offer);
    sha256_compute(text, sizeof(text), out);
}

static void FreeIncoming(KdcNetplaySetup *s)
{
    free(s->incoming);
    free(s->got);
    s->incoming = NULL;
    s->got = NULL;
}

void KdcSetupBegin(KdcNetplaySetup *s, int slot, bool host, const KdcSetupIdentity *identity,
                   const KdcCourseOffer *offer, const uint8_t *file, const KdcSetupCalls *calls)
{
    memset(s, 0, sizeof(*s));
    s->slot = slot;
    s->host = slot < 0 ? -1 : host ? slot : !slot;
    s->identity = *identity;
    /* As the other side will read it, or the two would not compare equal. */
    Clean(s->identity.version, (const uint8_t *)identity->version, sizeof(s->identity.version));
    s->calls = *calls;
    s->character[0] = s->character[1] = KDC_SETUP_CHOOSING;
    if (s->host == slot && slot >= 0) {
        s->offer = *offer;
        Clean(s->offer.name, (const uint8_t *)offer->name, sizeof(s->offer.name));
        s->file = offer->size <= KDC_SETUP_COURSE_MAX ? file : NULL;
        s->offered = s->course_ready = true;
        s->chunks = (offer->size + KDC_SETUP_CHUNK - 1) / KDC_SETUP_CHUNK;
    }
}

void KdcSetupEnd(KdcNetplaySetup *s)
{
    FreeIncoming(s);
    memset(s, 0, sizeof(*s));
}

bool KdcSetupChoose(KdcNetplaySetup *s, unsigned character)
{
    if (s->slot < 0 || s->locked) return false;
    if (character >= KDC_SETUP_CHARACTERS && character != KDC_SETUP_CHOOSING) return false;
    s->character[s->slot] = (uint8_t)character;
    return true;
}

static bool ValidOffer(const KdcCourseOffer *o)
{
    switch (o->kind) {
    case KDC_COURSE_STOCK: return !o->extra && !o->course && !o->size;
    case KDC_COURSE_SOLO: return o->extra <= 1 && o->course < 8 && !o->size;
    case KDC_COURSE_PACK: return !o->extra && !o->size;
    case KDC_COURSE_FILE: return !o->extra && !o->course && o->size;
    default: return false;
    }
}

/* Field by field: a copy may differ in the bytes between them. */
static bool SameOffer(const KdcCourseOffer *a, const KdcCourseOffer *b)
{
    return a->kind == b->kind && a->extra == b->extra && a->course == b->course && a->size == b->size &&
           !memcmp(a->sha256, b->sha256, sizeof(a->sha256)) && !memcmp(a->name, b->name, sizeof(a->name));
}

static void TakeOffer(KdcNetplaySetup *s, const KdcCourseOffer *offer)
{
    if (s->offered) {
        if (!SameOffer(&s->offer, offer)) Refuse(s, KDC_REFUSE_PROTOCOL, false);
        return;
    }
    if (!ValidOffer(offer)) {
        Refuse(s, KDC_REFUSE_PROTOCOL, false);
        return;
    }
    s->offer = *offer;
    s->offered = true;
    if (offer->kind == KDC_COURSE_FILE && offer->size > KDC_SETUP_COURSE_MAX) {
        Refuse(s, KDC_REFUSE_TOO_BIG, false);
    } else if (offer->kind == KDC_COURSE_STOCK || s->calls.have(s->calls.ctx, offer)) {
        s->course_ready = true;
    } else if (s->slot == KDC_SETUP_SPECTATOR) {
        Refuse(s, KDC_REFUSE_SPECTATOR, false);
    } else if (offer->kind == KDC_COURSE_PACK) {
        Refuse(s, KDC_REFUSE_PACK, false);
    } else if (offer->kind == KDC_COURSE_SOLO) {
        Refuse(s, KDC_REFUSE_PROTOCOL, false);
    } else {
        s->chunks = s->missing = (offer->size + KDC_SETUP_CHUNK - 1) / KDC_SETUP_CHUNK;
        s->incoming = malloc(offer->size);
        s->got = calloc(s->chunks, sizeof(*s->got));
        s->progress_at = s->now;
        if (!s->incoming || !s->got) Refuse(s, KDC_REFUSE_STORAGE, false);
    }
}

static void Hello(KdcNetplaySetup *s, int from, const uint8_t *at)
{
    KdcSetupPeer *peer = &s->peer[from];
    const unsigned slot = *at++, hosts = *at++, character = *at++, rules = *at++;
    const uint32_t sequence = Get(at, 4);
    at += 4;
    /* A spectator learns from the players which one hosts. */
    if (s->host < 0 && hosts == 1) s->host = from;
    if (slot != (unsigned)from || hosts != (from == s->host) ||
        (character >= KDC_SETUP_CHARACTERS && character != KDC_SETUP_CHOOSING)) {
        Refuse(s, KDC_REFUSE_PROTOCOL, false);
        return;
    }
    if (peer->heard && (int32_t)(sequence - peer->sequence) <= 0) return;
    char version[sizeof(s->peer_version)];
    Clean(version, at, sizeof(version));
    at += sizeof(version);
    memcpy(s->peer_version, version, sizeof(version));
    if (strcmp(version, s->identity.version) || memcmp(at, s->identity.build, 32)) {
        Refuse(s, KDC_REFUSE_VERSION, false);
        return;
    }
    at += 32;
    if (rules != s->identity.rules) {
        Refuse(s, KDC_REFUSE_RULES, false);
        return;
    }
    if (memcmp(at, s->identity.mods, 32)) {
        Refuse(s, KDC_REFUSE_MODS, false);
        return;
    }
    at += 32;
    KdcCourseOffer offer;
    memset(&offer, 0, sizeof(offer));
    offer.kind = at[0];
    offer.extra = at[1];
    offer.course = at[2];
    offer.size = Get(at + 3, 4);
    memcpy(offer.sha256, at + 7, 32);
    Clean(offer.name, at + 39, sizeof(offer.name));
    if (from == s->host) TakeOffer(s, &offer);
    if (s->refusal || s->settled) return;
    peer->heard = true;
    peer->sequence = sequence;
    peer->character = (uint8_t)character;
    s->character[from] = (uint8_t)character;
}

static void Request(KdcNetplaySetup *s, const uint8_t *at, size_t size)
{
    if (s->slot != s->host || !s->file || size % 2 || size > REQUEST_CHUNKS * 2) return;
    for (; size; size -= 2, at += 2) {
        const unsigned index = Get(at, 2);
        if (index >= s->chunks || !s->send_budget) return;
        --s->send_budget;
        const size_t offset = (size_t)index * KDC_SETUP_CHUNK;
        const size_t length = s->offer.size - offset < KDC_SETUP_CHUNK ? s->offer.size - offset : KDC_SETUP_CHUNK;
        uint8_t body[4 + KDC_SETUP_CHUNK];
        (void)Put(Put(body, index, 2), (uint32_t)length, 2);
        memcpy(body + 4, s->file + offset, length);
        Send(s, MSG_CHUNK, body, 4 + length);
    }
}

static void Chunk(KdcNetplaySetup *s, const uint8_t *at, size_t size)
{
    if (s->slot < 0 || s->slot == s->host || !s->incoming || size < 4) return;
    const unsigned index = Get(at, 2), length = Get(at + 2, 2);
    if (index >= s->chunks || s->got[index]) return;
    const size_t offset = (size_t)index * KDC_SETUP_CHUNK;
    const size_t wanted = s->offer.size - offset < KDC_SETUP_CHUNK ? s->offer.size - offset : KDC_SETUP_CHUNK;
    if (length != wanted || size != 4 + wanted) {
        Refuse(s, KDC_REFUSE_PROTOCOL, false);
        return;
    }
    memcpy(s->incoming + offset, at + 4, wanted);
    s->got[index] = true;
    s->progress_at = s->now;
    if (s->asked) --s->asked;
    if (--s->missing) return;
    uint8_t hash[32];
    sha256_compute(s->incoming, s->offer.size, hash);
    KdcRefusal why = KDC_REFUSE_DAMAGED;
    if (!memcmp(hash, s->offer.sha256, 32))
        why = s->calls.accept(s->calls.ctx, &s->offer, s->incoming, s->offer.size);
    FreeIncoming(s);
    if (why) Refuse(s, why, false);
    else s->course_ready = true;
}

void KdcSetupReceive(KdcNetplaySetup *s, int from, const uint8_t *data, size_t size)
{
    if (from < 0 || from > 1 || from == s->slot || size < HEADER || memcmp(data, "KDS", 3)) return;
    const unsigned version = data[3], message = data[4];
    data += HEADER;
    size -= HEADER;
    s->heard_at = s->now;
    if (version != KDC_SETUP_VERSION) {
        Refuse(s, KDC_REFUSE_VERSION, false);
        return;
    }
    if (message == MSG_REFUSE) {
        if (size != 2 || !data[0] || data[0] >= KDC_REFUSE_COUNT || s->settled) return;
        if (!s->refusal) Refuse(s, (KdcRefusal)data[0], true);
        s->echoed = true;
        if (!(data[1] & REFUSE_ECHO)) SendRefusal(s, true);
        return;
    }
    if (s->refusal) return;
    switch (message) {
    case MSG_HELLO:
        if (size == HELLO_BYTES - HEADER) Hello(s, from, data);
        else Refuse(s, KDC_REFUSE_PROTOCOL, false);
        break;
    case MSG_REQUEST: Request(s, data, size); break;
    case MSG_CHUNK: Chunk(s, data, size); break;
    case MSG_READY: {
        if (size != 37) return;
        /* A late copy must not bring back an agreement that a new choice replaced. */
        const uint32_t sequence = Get(data + 33, 4);
        if (s->peer[from].ready && (int32_t)(sequence - s->peer[from].ready_sequence) <= 0) return;
        s->peer[from].ready_sequence = sequence;
        if (!s->settled) {
            s->peer[from].ready = true;
            memcpy(s->peer[from].agreement, data + 1, 32);
        }
        if (!(data[0] & READY_HEARD)) s->answer = true;
        break;
    }
    default: break;            /* perhaps of a later version */
    }
}

static void Ask(KdcNetplaySetup *s)
{
    if (!s->incoming || (s->asked && !Elapsed(s, s->asked_at, REQUEST_MS))) return;
    uint8_t body[REQUEST_CHUNKS * 2], *at = body;
    s->asked = 0;
    for (unsigned i = 0; i < s->chunks && s->asked < REQUEST_CHUNKS; ++i)
        if (!s->got[i]) { at = Put(at, i, 2); ++s->asked; }
    s->asked_at = s->now;
    Send(s, MSG_REQUEST, body, (size_t)(at - body));
}

static void SendReady(KdcNetplaySetup *s, const uint8_t agreement[32], bool heard)
{
    uint8_t body[37] = {heard ? READY_HEARD : 0};
    memcpy(body + 1, agreement, 32);
    (void)Put(body + 33, ++s->sequence, 4);
    Send(s, MSG_READY, body, sizeof(body));
    s->answer = false;
}

int KdcSetupPoll(KdcNetplaySetup *s, uint32_t now_ms, bool peer_gone)
{
    s->now = now_ms;
    if (!s->started) {
        s->started = true;
        s->began = s->heard_at = s->budget_at = now_ms;
        s->sent_at = now_ms - HELLO_MS;
        s->send_budget = REQUEST_CHUNKS * 2;
        s->refused_at = s->progress_at = now_ms;    /* packets may have come before */
    }
    if (s->refusal) {
        if (s->refused_by_peer || s->slot == KDC_SETUP_SPECTATOR || s->echoed || peer_gone ||
            Elapsed(s, s->refused_at, LINGER_MS)) return -1;
        if (Elapsed(s, s->sent_at, ECHO_MS)) { SendRefusal(s, false); s->sent_at = now_ms; }
        return 0;
    }
    if (Elapsed(s, s->budget_at, 10)) {
        const uint32_t more = (s->now - s->budget_at) / 2;     /* 500 KiB each second */
        s->send_budget = more > REQUEST_CHUNKS * 2 - s->send_budget ? REQUEST_CHUNKS * 2 : s->send_budget + more;
        s->budget_at = now_ms;
    }

    const int other = s->slot == 0 ? 1 : 0;
    const bool heard = s->peer[other].heard && (s->slot >= 0 || s->peer[1].heard);
    uint8_t agreement[32];
    const bool ready = heard && s->offered && s->course_ready &&
                       s->character[0] != KDC_SETUP_CHOOSING && s->character[1] != KDC_SETUP_CHOOSING;
    if (ready) KdcSetupAgreement(s, agreement);
    const bool tick = Elapsed(s, s->sent_at, HELLO_MS);
    if (s->settled) {
        if (s->answer || (tick && !Elapsed(s, s->settled_at, REPEAT_MS))) {
            SendReady(s, agreement, true);
            s->sent_at = now_ms;
        }
        return 1;
    }

    bool same = ready;
    for (int i = 0; i < 2 && same; ++i)
        if (i != s->slot) same = s->peer[i].ready && !memcmp(s->peer[i].agreement, agreement, 32);
    if (ready) s->locked = true;
    if (same) {
        s->settled = true;
        s->settled_at = s->sent_at = now_ms;
        SendReady(s, agreement, true);
        return 1;
    }
    const bool matches = ready && s->peer[other].ready && !memcmp(s->peer[other].agreement, agreement, 32);
    const bool differs = ready && s->peer[other].ready && !matches;
    if (differs && !s->differs) s->differ_at = now_ms;
    s->differs = differs;

    if (peer_gone) Refuse(s, heard ? KDC_REFUSE_LEFT : KDC_REFUSE_SILENT, false);
    else if (Elapsed(s, s->heard_at, SILENT_MS)) Refuse(s, KDC_REFUSE_SILENT, false);
    else if (s->incoming && Elapsed(s, s->progress_at, STALL_MS)) Refuse(s, KDC_REFUSE_STALLED, false);
    else if (differs && Elapsed(s, s->differ_at, DIFFER_MS)) Refuse(s, KDC_REFUSE_STALLED, false);
    else if (Elapsed(s, s->began, SETUP_MS)) Refuse(s, KDC_REFUSE_STALLED, false);
    if (s->refusal) return peer_gone ? -1 : 0;

    if (tick) {
        SendHello(s);
        s->sent_at = now_ms;
    }
    if (ready && (tick || s->answer)) SendReady(s, agreement, matches);
    Ask(s);
    return 0;
}
