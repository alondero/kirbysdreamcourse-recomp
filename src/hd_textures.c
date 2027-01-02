#include "hd_textures.h"
#include "hd_pack.h"
#include "hd_scaler.h"
#include "course_checker.h"
#include "course_hud.h"
#include "course_orbit.h"
#include "course_sprites.h"
#include "course_view.h"
#include "launcher_settings.h"
#include "front_scenes.h"
#include "stage_scene.h"
#include "snes/ppu.h"
#include "snes/snes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern Snes *g_snes;
extern uint8_t g_ram[0x20000];
extern int snes_frame_counter;

bool KdcHdEnabled(void)
{
    static int forced = -1;
    if (forced < 0) {
        const char *value = getenv("KDC_HD");
        forced = !value || !*value ? 0 : *value != '0' ? 1 : 2;
    }
    if (forced == 1) return true;
    if (forced == 2) return false;
    return KdcHdTexturesEnabled();
}

static bool course_active;

/* With an interface pack installed its RGBA artwork gets first refusal.
 * Characters without pack coverage use the ordinary indexed HD source. */
static bool HdCourseTile(const PpuHdTileQuery *q, uint8_t *indices, void *context)
{
    return (course_active || KdcHdPackAvailable()) && KdcHdSmoothTile(q, indices, context);
}

/* Most background spans are empty or uniform. Do not fetch neighbours for
 * them, or for artwork that cannot qualify for checker reconstruction. */
static bool NeedsCheckerContext(const PpuHdTileQuery *q, void *context)
{
    (void)context;
    if (q->layer > 1 || q->bpp != 4) return false;
    if (!course_active) return false;
    /* Eligibility depends on words alone, not palette or position. Repeated
     * scanlines should not decode the same character 64 times per span. */
    static struct {
        uint16_t words[16];
        bool valid, eligible;
    } cache[256];
    uint64_t hash = 0;
    for (unsigned i = 0; i < sizeof(q->words); i += 8) {
        uint64_t word;
        memcpy(&word, (const uint8_t *)q->words + i, sizeof(word));
        hash = (hash ^ word) * UINT64_C(0xff51afd7ed558ccd);
        hash ^= hash >> 32;
    }
    unsigned slot = (unsigned)hash & 255;
    if (!cache[slot].valid || memcmp(cache[slot].words, q->words, sizeof(q->words))) {
        memcpy(cache[slot].words, q->words, sizeof(q->words));
        cache[slot].eligible = KdcCheckerNeedsContext(q->words);
        cache[slot].valid = true;
    }
    return cache[slot].eligible;
}

/* Screen-anchored sprite pieces (HUD portrait, shot meter) for the frame
 * being drawn, padded by a pixel; OAM Y displays one line lower. */
typedef struct { int x0, y0, x1, y1; } HudRect;
enum { kMaxHudRects = 512 };
static HudRect hud_rects[kMaxHudRects];
static unsigned hud_count;
static bool hud_overflow;
static int hud_frame = -1;

static void CollectHudSprite(const KdcOrbitSprite *sprite, void *context)
{
    static const uint8_t sizes[8][2] = {
        {8, 16}, {8, 32}, {8, 64}, {16, 32}, {16, 64}, {32, 64}, {16, 32}, {16, 32}
    };
    const Ppu *ppu = context;
    if (sprite->world || sprite->unresolved) return;
    if (hud_count == kMaxHudRects) { hud_overflow = true; return; }
    const int size = sizes[PPU_objSize(ppu)][sprite->large != 0];
    const int x = sprite->offset_x + KdcHudPortraitShift(
        ppu, sprite->offset_x, sprite->offset_y, sprite->attributes);
    hud_rects[hud_count++] = (HudRect){x - 1, sprite->offset_y,
                                       x + size, sprite->offset_y + size + 1};
}

static void Keep(int x0, int x1, int first_x, unsigned count, uint8_t *keep_native)
{
    for (int x = x0; x <= x1; ++x) {
        const int k = x - first_x;
        if (k >= 0 && k < (int)count) keep_native[k] = 1;
    }
}

/* Scope: live course terrain, scenery and sprites. Without an interface pack,
 * menus, course select and scorecards keep their native art, as does the HUD:
 * its BG3 panel spans (the same rule the orbit camera uses) and its
 * screen-anchored sprites. Installing a pack opts interface art into HD. */
static bool HdLinePolicy(const Ppu *ppu, unsigned line, int first_x, unsigned count,
                         uint8_t *keep_native, void *context)
{
    (void)context;
    if (KdcHdPackAvailable()) return true;
    if (!course_active) return false;
    /* Re-collect on line 1 (first drawn scanline) as well as frame changes so
     * tests or hosts that re-render without incrementing snes_frame_counter
     * still refresh HUD portrait and meter bounds each frame. */
    if (hud_frame != snes_frame_counter || line == 1) {
        hud_frame = snes_frame_counter;
        hud_count = 0;
        hud_overflow = false;
        KdcVisitOrbitSprites(ppu, g_ram, CollectHudSprite, (void *)ppu);
    }
    if (hud_overflow) return false; /* cannot bound the HUD: keep it all */
    for (unsigned i = 0; i < hud_count; ++i)
        if ((int)line >= hud_rects[i].y0 && (int)line <= hud_rects[i].y1)
            Keep(hud_rects[i].x0, hud_rects[i].x1, first_x, count, keep_native);
    if (!KdcIsCourse(ppu)) return true; /* The finale has no HUD. */
    if (KdcHudActive(ppu)) {
        for (unsigned k = 0; k < count; ++k)
            if (KdcHudOverlayPixel(ppu, first_x + (int)k, (int)line)) keep_native[k] = 1;
        return true;
    }
    int left, right;
    if (ppu->bgXsc[2] == 0x3c && PPU_bgTileAdr(ppu, 2) == 0x4000 &&
        KdcHudSpan(PpuRenderVram(ppu) + 0x3c00, g_ram, (line + ppu->vScroll[2]) & 255,
                   (uint16_t)ppu->hScroll[2], &left, &right))
        Keep(left, right, first_x, count, keep_native);
    return true;
}

unsigned KdcHdScale(void)
{
    static Ppu *bound;
    static PpuHdTileFill *bound_fill;
    static bool bound_pack;
    static uint64_t bound_pack_revision;
    const bool want = KdcHdEnabled();
    const bool pack = want && KdcHdPackAvailable();
    const uint64_t pack_revision = pack ? KdcHdPackRevision() : 0;
    Ppu *ppu = g_snes ? g_snes->ppu : NULL;
    static int nearest = -1;
    if (nearest < 0) {
        const char *source = getenv("KDC_HD_SOURCE");
        nearest = source && !strcmp(source, "nearest");
    }
    PpuHdTileFill *fill = nearest ? KdcHdNearestTile : HdCourseTile;
    if (!want) fill = NULL;
    const bool next_course = ppu && KdcHasCourseTerrain(ppu, g_ram);
    if (ppu && pack && (next_course != course_active ||
                       (bound_pack && pack_revision != bound_pack_revision)))
        PpuInvalidateHdTiles(ppu);
    course_active = next_course;
    /* The PPU lives for the whole process; rebinding only follows the setting. */
    if (ppu != bound || fill != bound_fill || pack != bound_pack) {
        if (ppu && (!PpuSetHdTiles(ppu, fill, NULL) ||
                    (fill && !PpuSetHdRgbaSource(ppu, pack && fill == HdCourseTile ? KdcHdPackTile : NULL)) ||
                    (fill && !PpuSetHdTileContextPolicy(ppu,
                        fill == HdCourseTile ? NeedsCheckerContext : NULL)) ||
                    !PpuSetHdTilePolicy(ppu, fill ? HdLinePolicy : NULL, NULL)))
            fill = NULL;
        bound = ppu;
        bound_fill = fill;
        bound_pack = pack;
    }
    bound_pack_revision = pack_revision;
    /* Without an interface pack, lines outside courses stay native; while
     * the orbit view composes the frame the host presents that composition
     * instead of the tiles. Either way the tile work would be discarded, so
     * skip it. */
    const bool native_scene = !course_active && !pack;
    if (fill && ppu)
        PpuPauseHdTiles(ppu, native_scene || KdcOrbitComposing());
    /* Developer diagnostic: KDC_HD_STATS=1 prints cumulative counters. */
    static int reported = -1;
    static int stats = -1;
    if (stats < 0) stats = getenv("KDC_HD_STATS") != NULL;
    if (fill && ppu && snes_frame_counter % 300 == 0 && snes_frame_counter != reported && stats) {
        reported = snes_frame_counter;
        PpuHdTileStats s;
        PpuGetHdTileStats(ppu, &s);
        fprintf(stderr, "[hd] frame=%d hd_lines=%llu native_lines=%llu replaced=%llu "
                "fallback=%llu lookups=%llu misses=%llu cached=%u\n", snes_frame_counter,
                (unsigned long long)s.hd_lines, (unsigned long long)s.native_lines,
                (unsigned long long)s.replaced_pixels, (unsigned long long)s.fallback_pixels,
                (unsigned long long)s.lookups, (unsigned long long)s.misses,
                (unsigned)s.cached_tiles);
    }
    /* A scene of solids gets a backdrop as sharp as a course: stage_backdrop.c makes it of the native picture. */
    return fill && (!native_scene || KdcStageShows() || KdcFrontShows()) ? kKdcHdScale : 1;
}
