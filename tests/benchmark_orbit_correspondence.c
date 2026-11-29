/* ROM-free benchmark and regression checks. Build from the repository root:
 * gcc -O2 -std=c11 -Isrc tests/benchmark_orbit_correspondence.c src/course_orbit_correspondence.c -lm -o orbit-correspondence
 * Run orbit-correspondence, or pass --check to skip the timing loop. */
#include "course_orbit_correspondence.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static KdcOrbitSprite previous[kKdcOrbitSpriteCapacity], current[kKdcOrbitSpriteCapacity];
static int anchors[kKdcOrbitSpriteCapacity], pieces[kKdcOrbitSpriteCapacity];

static const KdcOrbitSprite sprite = {
    .world = true, .motion_id = UINT64_C(0x1234567800000100), .piece_id = 12,
    .attributes = 0x4321, .bucket = 2, .large = 1,
};

static void CheckMatch(unsigned count, KdcOrbitSprite next, int anchor, int piece)
{
    KdcOrbitMatchSprites(previous, count, &next, 1, anchors, pieces);
    assert(anchors[0] == anchor && pieces[0] == piece);
}

static void CheckRules(void)
{
    previous[0] = previous[1] = sprite;
    CheckMatch(0, sprite, -1, -1);
    CheckMatch(1, sprite, 0, 0);
    CheckMatch(2, sprite, 1, -1); /* Duplicate pieces invalidate offsets only. */
    previous[1].offset_x = 100;
    CheckMatch(2, sprite, 1, -1); /* A distant duplicate still counts. */
    previous[1].piece_id++;
    CheckMatch(2, sprite, 1, 0);
    previous[1].motion_y = 0.25;
    CheckMatch(2, sprite, -1, 0); /* Piece identity survives an ambiguous anchor. */
    previous[1].x = 20;
    CheckMatch(2, sprite, -1, 0); /* A distant anchor still counts. */
    previous[1].ground = true;
    CheckMatch(2, sprite, 0, 0);
    previous[1].ground = false;
    previous[1].unresolved = true;
    CheckMatch(2, sprite, 0, 0);
    previous[1].unresolved = false;
    previous[1].world = false;
    CheckMatch(2, sprite, 0, 0);
    previous[1].world = true;
    previous[1].motion_id ^= UINT64_C(1) << 48;
    CheckMatch(2, sprite, 0, 0);

    KdcOrbitSprite next = sprite;
    next.motion_id = 0;
    CheckMatch(1, next, -1, -1);
    next = sprite;
    next.world = false;
    CheckMatch(1, next, -1, -1);
    next = sprite;
    next.unresolved = true;
    CheckMatch(1, next, -1, -1);
    next = sprite;
    next.ground = true;
    CheckMatch(1, next, -1, -1);
    next = sprite;
    next.attributes++;
    CheckMatch(1, next, 0, -1);
    next = sprite;
    next.bucket++;
    CheckMatch(1, next, 0, -1);
    next = sprite;
    next.large = 0;
    CheckMatch(1, next, 0, -1);

    next = sprite;
    next.x = 4;
    next.y = -4;
    next.z = 32;
    next.motion_x = 64;
    next.motion_y = -64;
    next.offset_x = -64;
    next.offset_y = 64;
    CheckMatch(1, next, 0, 0);
    next.z += 0.25;
    CheckMatch(1, next, -1, 0);
    next.z = 32;
    next.motion_y -= 0.25;
    CheckMatch(1, next, -1, 0);
    next.motion_y = -64;
    next.offset_y += 0.25;
    CheckMatch(1, next, 0, -1);
    next.x = NAN;
    CheckMatch(1, next, -1, -1);
}

static void RunScene(unsigned count, bool same_actor, bool measure)
{
    const unsigned pieces_per_anchor = same_actor ? count : 4;
    for (unsigned i = 0; i < count; ++i) {
        previous[i] = sprite;
        previous[i].motion_id += (uint64_t)(i / (2 * pieces_per_anchor)) << 32;
        previous[i].ground = (i / pieces_per_anchor) % 2 != 0;
        previous[i].piece_id = i * UINT32_C(0x9e3779b9);
        current[count - 1 - i] = previous[i];
        current[count - 1 - i].x += 0.5;
    }
    KdcOrbitMatchSprites(previous, count, current, count, anchors, pieces);
    for (unsigned i = 0; i < count; ++i) {
        unsigned j = count - 1 - i;
        assert(anchors[i] == (int)(j | (pieces_per_anchor - 1)) && pieces[i] == (int)j);
    }
    if (!measure) return;

    unsigned iterations = 0;
    const clock_t start = clock();
    double seconds;
    do {
        for (unsigned batch = 0; batch < 8; ++batch)
            KdcOrbitMatchSprites(previous, count, current, count, anchors, pieces);
        iterations += 8;
        seconds = (double)(clock() - start) / CLOCKS_PER_SEC;
    } while (seconds < 0.25);
    printf("%u pieces, %s: %.3f ms per boundary (%u iterations)\n", count,
           same_actor ? "one anchor" : "four pieces per anchor", seconds * 1000 / iterations, iterations);
}

int main(int argc, char **argv)
{
    bool measure = argc < 2 || strcmp(argv[1], "--check") != 0;
    CheckRules();
    RunScene(256, false, measure);
    RunScene(1024, false, measure);
    RunScene(kKdcOrbitSpriteCapacity, false, measure);
    RunScene(kKdcOrbitSpriteCapacity, true, measure);
    return 0;
}
