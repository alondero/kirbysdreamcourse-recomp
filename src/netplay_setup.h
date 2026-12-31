#ifndef KDC_NETPLAY_SETUP_H
#define KDC_NETPLAY_SETUP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* What two players settle before the first tick of a network match: that they run the same
 * game, who plays which character, and which course. A course from the hole editor goes to a
 * guest that does not have it. See docs/netplay.md.
 *
 * This file knows no sockets, files or game. Packets may be lost, repeated or arrive in any
 * order, and every byte of them may be hostile. */

enum {
    KDC_SETUP_VERSION = 3,
    KDC_SETUP_PACKET_MAX = 1100,
    KDC_SETUP_CHUNK = 1024,
    /* The largest .kdccourse there is: eight holes on the whole canvas. That is 128 KiB of
     * holes and their headers. Nothing larger is asked for or kept. */
    KDC_SETUP_COURSE_MAX = 8 + 24 + 8 * (4 + 12 + 64 * 64 * 4),
    KDC_SETUP_NAME = 32,
    KDC_SETUP_CHARACTERS = 4,
    KDC_SETUP_CHOOSING = 0xff,
    KDC_SETUP_SPECTATOR = -1,
};

typedef enum {
    KDC_COURSE_STOCK,          /* the game's own two-player menus */
    KDC_COURSE_SOLO,           /* a course of the one-player game */
    KDC_COURSE_PACK,           /* from an IPS pack that both players have */
    KDC_COURSE_FILE,           /* a .kdccourse of the host */
    KDC_COURSE_KINDS
} KdcCourseKind;

typedef struct {
    uint8_t kind;              /* KdcCourseKind */
    uint8_t extra;             /* SOLO: the extra courses */
    uint8_t course;            /* SOLO: 0 to 7. PACK: within the pack */
    uint32_t size;             /* FILE */
    uint8_t sha256[32];        /* PACK, FILE */
    char name[KDC_SETUP_NAME]; /* for messages */
} KdcCourseOffer;

typedef enum {
    KDC_REFUSE_NONE,
    KDC_REFUSE_VERSION, KDC_REFUSE_RULES, KDC_REFUSE_MODS,
    KDC_REFUSE_HOST_COURSE,    /* the host cannot use its own choice */
    KDC_REFUSE_PACK,           /* the guest does not have the pack */
    KDC_REFUSE_TOO_BIG, KDC_REFUSE_DAMAGED, KDC_REFUSE_COURSE, KDC_REFUSE_STORAGE,
    KDC_REFUSE_PROTOCOL,       /* a value that no honest game sends */
    KDC_REFUSE_SILENT, KDC_REFUSE_LEFT, KDC_REFUSE_STALLED, KDC_REFUSE_SPECTATOR,
    KDC_REFUSE_COUNT
} KdcRefusal;

/* What has to be the same on both sides. */
typedef struct {
    char version[24];
    uint8_t build[32];         /* hash of what the version does not say */
    uint8_t mods[32];
    uint8_t rules;
} KdcSetupIdentity;

typedef struct {
    void *ctx;
    void (*send)(void *ctx, const void *data, size_t size);
    /* Whether this game can play an offered course as it is. */
    bool (*have)(void *ctx, const KdcCourseOffer *offer);
    /* A received file with the promised hash. KDC_REFUSE_NONE takes it. */
    KdcRefusal (*accept)(void *ctx, const KdcCourseOffer *offer, const uint8_t *bytes, size_t size);
} KdcSetupCalls;

typedef struct {
    bool heard, ready;
    uint32_t sequence, ready_sequence;
    uint8_t character;
    uint8_t agreement[32];
} KdcSetupPeer;

typedef struct {
    KdcSetupCalls calls;
    KdcSetupIdentity identity;
    int slot;                  /* the seat: 0 or 1, or KDC_SETUP_SPECTATOR */
    int host;                  /* the seat of the one who opened the room; -1 not known yet */
    KdcCourseOffer offer;
    const uint8_t *file;       /* host: the bytes of a FILE */
    bool offered, course_ready;
    uint8_t character[2];
    KdcSetupPeer peer[2];
    uint8_t *incoming;
    bool *got;
    unsigned chunks, missing, asked;
    unsigned send_budget;
    uint32_t sequence, now, began, heard_at, sent_at, asked_at, progress_at, budget_at,
             differ_at, settled_at, refused_at;
    bool started, locked, settled, answer, differs, echoed;
    KdcRefusal refusal;
    bool refused_by_peer;
    char peer_version[24], message[160];
} KdcNetplaySetup;

/* The host offers `offer`, and `file` when it is one; the bytes must stay until the end. */
void KdcSetupBegin(KdcNetplaySetup *setup, int slot, bool host, const KdcSetupIdentity *identity,
                   const KdcCourseOffer *offer, const uint8_t *file, const KdcSetupCalls *calls);
void KdcSetupEnd(KdcNetplaySetup *setup);
/* The character of this side's player, or KDC_SETUP_CHOOSING, which holds the match. False
 * once the players may have agreed. */
bool KdcSetupChoose(KdcNetplaySetup *setup, unsigned character);
/* Ends the match for a reason found here. */
void KdcSetupRefuse(KdcNetplaySetup *setup, KdcRefusal why);
void KdcSetupReceive(KdcNetplaySetup *setup, int from, const uint8_t *data, size_t size);
/* 1 agreed, 0 not yet, -1 refused: KdcSetupMessage says why. Keep calling it afterwards. */
int KdcSetupPoll(KdcNetplaySetup *setup, uint32_t now_ms, bool peer_gone);
const char *KdcSetupMessage(const KdcNetplaySetup *setup);
/* A hash over course and characters, equal on both sides once agreed. */
void KdcSetupAgreement(const KdcNetplaySetup *setup, uint8_t out[32]);

#endif
