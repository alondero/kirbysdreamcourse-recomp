#include "course_orbit_correspondence.h"

#include <math.h>
#include <string.h>

enum { kMatchTableCapacity = 2 * kKdcOrbitSpriteCapacity };

typedef struct MatchSlot {
    unsigned index_plus_one; /* Zero marks an empty slot. */
    bool ambiguous;
} MatchSlot;

static MatchSlot anchor_slots[kMatchTableCapacity], piece_slots[kMatchTableCapacity];

static bool CanMatch(const KdcOrbitSprite *sprite)
{
    return sprite->motion_id && sprite->world && !sprite->unresolved;
}

static uint64_t Mix(uint64_t key)
{
    key = (key ^ (key >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    key = (key ^ (key >> 27)) * UINT64_C(0x94d049bb133111eb);
    return key ^ (key >> 31);
}

static uint64_t PieceKey(const KdcOrbitSprite *sprite)
{
    return (uint64_t)sprite->large << 56 | (uint64_t)sprite->bucket << 48 |
           (uint64_t)sprite->attributes << 32 | sprite->piece_id;
}

static MatchSlot *FindSlot(MatchSlot *slots, unsigned mask, uint64_t hash,
                           const KdcOrbitSprite *previous, const KdcOrbitSprite *sprite,
                           bool match_piece)
{
    for (unsigned i = (unsigned)hash & mask; ; i = (i + 1) & mask) {
        MatchSlot *slot = &slots[i];
        if (!slot->index_plus_one) return slot;
        const KdcOrbitSprite *candidate = &previous[slot->index_plus_one - 1];
        if (candidate->motion_id == sprite->motion_id && candidate->ground == sprite->ground &&
            (!match_piece || PieceKey(candidate) == PieceKey(sprite))) return slot;
    }
}

static bool SameAnchor(const KdcOrbitSprite *a, const KdcOrbitSprite *b)
{
    return a->x == b->x && a->y == b->y && a->z == b->z &&
        a->motion_x == b->motion_x && a->motion_y == b->motion_y;
}

static bool Nearby(const KdcOrbitSprite *a, const KdcOrbitSprite *b)
{
    return fabs(a->x - b->x) <= 4 && fabs(a->y - b->y) <= 4 && fabs(a->z - b->z) <= 32;
}

static int MatchIndex(const MatchSlot *slot)
{
    return slot->index_plus_one && !slot->ambiguous ? (int)slot->index_plus_one - 1 : -1;
}

void KdcOrbitMatchSprites(const KdcOrbitSprite *previous, unsigned previous_count,
                          const KdcOrbitSprite *current, unsigned current_count,
                          int *previous_anchor, int *previous_piece)
{
    if (!current_count) return;
    unsigned size = 2;
    while (size < 2 * previous_count) size *= 2;
    unsigned mask = size - 1;
    memset(anchor_slots, 0, size * sizeof(*anchor_slots));
    memset(piece_slots, 0, size * sizeof(*piece_slots));

    /* Summarize each key once, including duplicates too far away to blend.
     * Keeping the last index preserves the original match for shared anchors. */
    for (unsigned j = 0; j < previous_count; ++j) {
        const KdcOrbitSprite *p = &previous[j];
        if (!CanMatch(p)) continue;
        uint64_t motion_hash = Mix(p->motion_id) ^ p->ground;
        MatchSlot *anchor = FindSlot(anchor_slots, mask, motion_hash, previous, p, false);
        if (anchor->index_plus_one && !SameAnchor(&previous[anchor->index_plus_one - 1], p))
            anchor->ambiguous = true;
        anchor->index_plus_one = j + 1;

        MatchSlot *piece = FindSlot(piece_slots, mask, Mix(motion_hash ^ PieceKey(p)), previous, p, true);
        piece->ambiguous = piece->index_plus_one != 0;
        piece->index_plus_one = j + 1;
    }

    for (unsigned i = 0; i < current_count; ++i) {
        const KdcOrbitSprite *s = &current[i];
        int anchor = -1, piece = -1;
        if (CanMatch(s)) {
            uint64_t motion_hash = Mix(s->motion_id) ^ s->ground;
            anchor = MatchIndex(FindSlot(anchor_slots, mask, motion_hash, previous, s, false));
            piece = MatchIndex(FindSlot(piece_slots, mask, Mix(motion_hash ^ PieceKey(s)), previous, s, true));
        }
        previous_anchor[i] = anchor >= 0 && Nearby(s, &previous[anchor]) &&
            fabs(s->motion_x - previous[anchor].motion_x) <= 64 &&
            fabs(s->motion_y - previous[anchor].motion_y) <= 64 ? anchor : -1;
        previous_piece[i] = piece >= 0 &&
            fabs(s->offset_x - previous[piece].offset_x) <= 64 &&
            fabs(s->offset_y - previous[piece].offset_y) <= 64 ? piece : -1;
    }
}
