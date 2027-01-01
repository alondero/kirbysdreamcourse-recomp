#include "course_terrain.h"
#include "course_wall_art.h"
#include "course_view.h"
#include "hd_image.h"
#include "hd_scaler.h"
#include "host_parallel.h"
#include "snes/ppu.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#ifndef KDC_TERRAIN_BLOCK_CACHE_LIMIT
#ifdef __ANDROID__
#define KDC_TERRAIN_BLOCK_CACHE_LIMIT (16u * 1024u * 1024u)
#else
#define KDC_TERRAIN_BLOCK_CACHE_LIMIT (48u * 1024u * 1024u)
#endif
#endif

#ifndef KDC_TERRAIN_PROGRESSIVE_PIXELS
#define KDC_TERRAIN_PROGRESSIVE_PIXELS (128 * 1024)
#endif

enum {
    kRows = 1024,          /* rows of the three row tables at $8BB0/$93B0/$9BB0 */
    kMapBytes = 2 * KDC_COURSE_LAYER_BYTES, /* both planes' packed tile words */
    kCharWords = 0x4000,   /* 1024 4bpp characters from VRAM word 0 */
    kMaxTiles = 1 << 16,   /* refuse implausible maps instead of allocating */
    kStrip = 4,            /* character rows enlarged per parallel piece */
    kProgressiveMaxStrips = 4,
    kBlockCols = 8,        /* character columns per cached animated terrain block */
    kTerrainBlockSlots = 16,
    kMaxTerrainBlockCacheBytes = KDC_TERRAIN_BLOCK_CACHE_LIMIT,
    kReach = (kKdcHdImageReach + 7) / 8,
    kProgressiveSourcePixels = KDC_TERRAIN_PROGRESSIVE_PIXELS,
    /* Updates a palette's luma must hold still before the enlargement's edge
     * decisions follow it. Colours always come from the live palette; only
     * where edges are drawn waits, so cycling animations cost nothing while
     * a fade or a newly loaded palette is caught up once it settles. */
    kSettle = 30,
};

_Static_assert((int)kKdcTerrainScale == (int)kKdcHdImageScale, "one enlargement factor");

typedef struct TerrainBlockEntry {
    uint64_t hash;
    uint64_t last_use;
    float luma[128];
    uint8_t *padded;
    uint8_t *hd;
    size_t padded_bytes, hd_bytes;
    bool valid;
} TerrainBlockEntry;

typedef struct TerrainBlockCache {
    TerrainBlockEntry entries[kTerrainBlockSlots];
    uint64_t clock;
} TerrainBlockCache;

static struct {
    KdcTerrain view;
    uint8_t *native, *mask, *hd, *dirty, *reach;
    uint8_t wall_native[kKdcTerrainWallWidth * kKdcTerrainWallHeight];
    uint8_t wall_hd[kKdcTerrainWallWidth * kKdcTerrainWallHeight *
                    kKdcTerrainScale * kKdcTerrainScale];
    uint16_t *words;       /* both planes' tile word for every grid cell */
    int columns, rows;     /* grid size in characters, including the border */
    int first_column, first_row;
    bool valid, hd_valid, prewarm_active;
    bool wall_native_valid, wall_hd_valid;
    unsigned prewarm_next_strip;
    uint8_t tables[3 * 2 * kRows];
    uint8_t map[kMapBytes];
    uint16_t chars[kCharWords];
    uint16_t cgram[128];
    float luma[256];       /* the luma the enlargement was made with */
    float seen[128];       /* the luma of the previous update */
    uint8_t steady[8];     /* updates each palette's luma has held still */
    TerrainBlockCache *block_cache;
    unsigned block_strips, block_cols;
    _Atomic size_t block_cache_bytes;
    KdcTerrainStats stats;
} state;

static uint64_t HashBytes(uint64_t hash, const void *data, size_t bytes)
{
    const uint8_t *p = data;
    size_t i = 0;
    for (; i + 8 <= bytes; i += 8) {
        uint64_t w;
        memcpy(&w, p + i, sizeof(w));
        hash ^= w;
        hash *= UINT64_C(0x100000001b3);
        hash ^= hash >> 32;
    }
    for (; i < bytes; ++i) {
        hash ^= p[i];
        hash *= UINT64_C(0x100000001b3);
    }
    return hash;
}

static void FreeTerrainBlockCache(void)
{
    if (state.block_cache) {
        const size_t total = (size_t)state.block_strips * state.block_cols;
        for (size_t i = 0; i < total; ++i) {
            for (unsigned s = 0; s < kTerrainBlockSlots; ++s) {
                free(state.block_cache[i].entries[s].padded);
                free(state.block_cache[i].entries[s].hd);
            }
        }
        free(state.block_cache);
        state.block_cache = NULL;
    }
    state.block_strips = state.block_cols = 0;
    atomic_store_explicit(&state.block_cache_bytes, 0, memory_order_relaxed);
}

static uint32_t Color(unsigned rgb15)
{
    unsigned r = rgb15 & 31, g = (rgb15 >> 5) & 31, b = (rgb15 >> 10) & 31;
    return 0xff000000u | ((r << 3 | r >> 2) << 16) |
           ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
}

enum {
#ifdef __ANDROID__
    kSceneryFrames = 16,
    kMaxSceneryCacheBytes = 16u * 1024u * 1024u,
#else
    kSceneryFrames = 48,
    kMaxSceneryCacheBytes = 48u * 1024u * 1024u,
#endif
    kSceneryNativeBytes = 256u * 256u,
    kSceneryHdBytes = 1024u * 1024u,
    kSceneryFrameBytes = kSceneryNativeBytes + kSceneryHdBytes,
};
typedef struct SceneryFrame {
    uint64_t hash;
    uint64_t last_use;
    uint64_t revision;
    float luma[32];
    uint8_t *native;
    uint8_t *hd;
    bool valid;
} SceneryFrame;

static struct {
    KdcScenery view;
    uint8_t native[256 * 256];
    uint8_t *hd;
    bool valid, hd_valid;
    uint8_t map[2 * 1024];
    uint16_t chars[0x2000];
    float luma[256];   /* the luma the enlargement was made with */
    float seen[32];    /* the luma of the previous update */
    uint8_t steady;    /* updates the luma has held still (kSettle) */
    SceneryFrame frames[kSceneryFrames];
    SceneryFrame *shown;   /* whose enlargement is in view */
    SceneryFrame *coming;  /* being enlarged a few tiles at a time, meanwhile not valid */
    int x0, y0, x1, y1;    /* what differs in it */
    unsigned coming_next;
    bool overtaken;        /* what is coming was not wanted for a while: another phase was shown */
    bool behind;           /* the enlargement in view is not of the present picture */
    size_t cache_bytes;
    uint64_t use_clock;
} scenery;

static void FreeSceneryFrames(void)
{
    for (unsigned i = 0; i < kSceneryFrames; ++i) {
        free(scenery.frames[i].native);
        free(scenery.frames[i].hd);
        scenery.frames[i].native = NULL;
        scenery.frames[i].hd = NULL;
        scenery.frames[i].valid = false;
        scenery.frames[i].last_use = 0;
    }
    scenery.shown = scenery.coming = NULL;
    scenery.behind = false;
    scenery.cache_bytes = 0;
    scenery.use_clock = 0;
    scenery.hd = NULL;
    scenery.view.hd = NULL;
    scenery.hd_valid = false;
}

static void ResetImages(void)
{
    FreeSceneryFrames();
    FreeTerrainBlockCache();
    scenery.valid = scenery.hd_valid = false;
    free(state.native);
    free(state.mask);
    free(state.hd);
    free(state.dirty);
    free(state.reach);
    free(state.words);
    state.native = state.mask = state.hd = state.dirty = state.reach = NULL;
    state.words = NULL;
    state.valid = state.hd_valid = state.prewarm_active = false;
    state.prewarm_next_strip = 0;
}

void KdcTerrainReset(void)
{
    ResetImages();
    KdcSceneryClearPrewarm();
}

void KdcTerrainGetStats(KdcTerrainStats *stats)
{
    if (stats) *stats = state.stats;
}

static void ReadTables(const uint8_t *ram, uint8_t *tables)
{
    memcpy(tables, ram + KDC_ROW_OFFSET, 2 * kRows);
    memcpy(tables + 2 * kRows, ram + KDC_ROW_FIRST, 2 * kRows);
    memcpy(tables + 4 * kRows, ram + KDC_ROW_LAST, 2 * kRows);
}

/* Size the grid to the rows the game's own lookup accepts (KdcCourseTile). */
static bool Layout(const uint8_t *ram)
{
    int left = 1 << 30, right = -1, top = -1, bottom = -1;
    for (int row = 0; row < kRows; ++row) {
        int first = KdcReadWord(ram, KDC_ROW_FIRST + 2 * row);
        int last = KdcReadWord(ram, KDC_ROW_LAST + 2 * row);
        if (first >= last) continue;
        if (top < 0) top = row;
        bottom = row;
        if (first < left) left = first;
        if (last > right) right = last;
    }
    if (top < 0) return false;
    const int columns = right - left + 3, rows = bottom - top + 3;
    if (columns > kMaxTiles || rows > kMaxTiles || (long long)columns * rows > kMaxTiles)
        return false;
    ResetImages();
    const size_t tiles = (size_t)columns * rows;
    state.native = calloc(tiles, 64);
    state.mask = calloc(tiles, 64);
    state.dirty = calloc(tiles, 1);
    state.reach = calloc(tiles, 1);
    state.words = calloc(tiles, 2 * sizeof(*state.words));
    if (!state.native || !state.mask || !state.dirty || !state.reach || !state.words) {
        ResetImages();
        return false;
    }
    state.columns = columns;
    state.rows = rows;
    state.first_column = left - 1;
    state.first_row = top - 1;
    state.view.left = state.first_column * 8;
    state.view.top = state.first_row * 8;
    state.view.width = columns * 8;
    state.view.height = rows * 8;
    state.view.native = state.native;
    state.view.mask = state.mask;
    state.view.hd = NULL;
    state.view.wall_native = state.wall_native;
    state.view.wall_hd = NULL;
    return true;
}

typedef struct Compose {
    const uint8_t *ram;
    const uint16_t *vram;
    const uint8_t *char_dirty; /* NULL when no character changed */
    unsigned luma_dirty;       /* palettes whose luma changed */
    bool all;
} Compose;

/* Original cliff wall/foot characters (the character index is the low ten
 * bits; palette and flip bits are presentation). These are the strip tables
 * the original map composer writes below a raised cell. Their pixels are the
 * only part of the flattened atlas safe to reuse on a vertical wall: terrain
 * drawn over the hidden remainder belongs to the top surface in front. */
static bool WallArtCharacter(unsigned character)
{
    switch (character) {
    case 0x001: case 0x002: case 0x010: case 0x011: case 0x012: case 0x013:
    case 0x05a: case 0x0b4: case 0x0b5: case 0x0ca: case 0x0cb: case 0x0cd:
    case 0x0d6: case 0x0d7:
        return true;
    default:
        return false;
    }
}

static unsigned WallArtPixel(const uint16_t *vram, unsigned word, int x, int y)
{
    const unsigned at = (word & 1023) * 16 + (word & 0x8000 ? 7 - y : y);
    const unsigned low = vram[at], high = vram[at + 8];
    const int bit = word & 0x4000 ? x : 7 - x;
    const unsigned pixel = (uint8_t)((low >> bit & 1) | (low >> (bit + 7) & 2) |
                                     (high >> bit & 1) << 2 | (high >> (bit + 7) & 2) << 2);
    return pixel ? ((word >> 10) & 7) * 16 + pixel : 0;
}

static void ComposeWallArt(const uint16_t *vram)
{
    for (int y = 0; y < kKdcTerrainWallHeight; ++y) {
        for (int x = 0; x < kKdcTerrainWallWidth; ++x) {
            const unsigned column = ((x / 64) * 32 + (x & 31)) / 8;
            const unsigned row = (y / 8) & 1;
            unsigned pixel = 0;
            if (y >= 32 && kKdcCourseFootArt[row][column])
                pixel = WallArtPixel(vram, kKdcCourseFootArt[row][column], x & 7, y & 7);
            /* The foot is transparent below its slanted edge. */
            if (!pixel) pixel = WallArtPixel(vram, kKdcCourseWallArt[row][column], x & 7, y & 7);
            state.wall_native[y * kKdcTerrainWallWidth + x] = (uint8_t)pixel;
        }
    }
    state.wall_native_valid = true;
}

static bool EnlargeWallArt(void)
{
    KdcHdImage image = {
        .src = state.wall_native, .width = kKdcTerrainWallWidth,
        .height = kKdcTerrainWallHeight, .src_stride = kKdcTerrainWallWidth,
        .dst = state.wall_hd, .dst_stride = kKdcTerrainWallWidth * kKdcTerrainScale,
        .luma = state.luma,
    };
    if (!KdcHdImageUpdate(&image, 0, 0, kKdcTerrainWallWidth, kKdcTerrainWallHeight)) {
        state.wall_hd_valid = false;
        return false;
    }
    state.wall_hd_valid = true;
    state.view.wall_hd = state.wall_hd;
    return true;
}

/* One character row of the grid: decode cells whose inputs changed. */
static void ComposeRow(void *context, unsigned index)
{
    const Compose *job = context;
    const int row = (int)index;
    for (int column = 0; column < state.columns; ++column) {
        const size_t cell = (size_t)row * state.columns + column;
        uint16_t words[2];
        bool changed = job->all;
        for (unsigned layer = 0; layer < 2; ++layer) {
            words[layer] = KdcCourseTile(job->ram, layer, state.first_column + column,
                                         state.first_row + row);
            changed |= words[layer] != state.words[cell * 2 + layer] ||
                       (job->char_dirty && job->char_dirty[words[layer] & 1023]);
        }
        if (!changed) {
            if (job->luma_dirty & (1u << ((words[0] >> 10) & 7) | 1u << ((words[1] >> 10) & 7)))
                state.dirty[cell] = 1;
            continue;
        }
        state.words[cell * 2] = words[0];
        state.words[cell * 2 + 1] = words[1];
        state.dirty[cell] = 2;
        /* BG1 is in front unless only BG2's character has priority. */
        const bool second_first = (words[1] & 0x2000) && !(words[0] & 0x2000);
        for (int y = 0; y < 8; ++y) {
            uint8_t pixels[2][8];
            for (unsigned layer = 0; layer < 2; ++layer) {
                const unsigned word = words[layer];
                const unsigned at = (word & 1023) * 16 + (word & 0x8000 ? 7 - y : y);
                const unsigned low = job->vram[at], high = job->vram[at + 8];
                for (int x = 0; x < 8; ++x) {
                    const int bit = word & 0x4000 ? x : 7 - x;
                    pixels[layer][x] = (uint8_t)((low >> bit & 1) | (low >> (bit + 7) & 2) |
                                                 (high >> bit & 1) << 2 | (high >> (bit + 7) & 2) << 2);
                }
            }
            uint8_t *native = state.native + ((size_t)row * 8 + y) * state.view.width + column * 8;
            uint8_t *mask = state.mask + ((size_t)row * 8 + y) * state.view.width + column * 8;
            for (int x = 0; x < 8; ++x) {
                unsigned layer = pixels[0][x] ? 0 : 1;
                if (pixels[1][x] && second_first) layer = 1;
                const unsigned pixel = pixels[layer][x];
                native[x] = pixel ? (uint8_t)(((words[layer] >> 10) & 7) * 16 + pixel) : 0;
                mask[x] = (uint8_t)((pixels[0][x] || pixels[1][x] ? kKdcTerrainOpaque : 0) |
                    ((pixels[0][x] && (words[0] & 0x2000)) || (pixels[1][x] && (words[1] & 0x2000)) ?
                     kKdcTerrainPriority : 0) |
                    (pixel && WallArtCharacter(words[layer] & 1023) ? kKdcTerrainWallArt : 0));
            }
        }
    }
}

typedef struct Enlarge {
    KdcHdImage image;
    const uint8_t *marked; /* per grid cell, or NULL for every cell */
    bool use_block_cache;
    unsigned first_strip;
    _Atomic uint64_t scaled_tiles;
} Enlarge;

/* Copy a padded source neighbourhood for [bx0,bx1) x [by0,by1) into dst. */
static size_t PackPaddedBlock(const KdcHdImage *image, int bx0, int by0, int bx1, int by1,
                              uint8_t *dst)
{
    const int wx0 = bx0 - kKdcHdImageReach > 0 ? bx0 - kKdcHdImageReach : 0;
    const int wy0 = by0 - kKdcHdImageReach > 0 ? by0 - kKdcHdImageReach : 0;
    const int wx1 = bx1 + kKdcHdImageReach < image->width ? bx1 + kKdcHdImageReach : image->width;
    const int wy1 = by1 + kKdcHdImageReach < image->height ? by1 + kKdcHdImageReach : image->height;
    const size_t row_bytes = (size_t)(wx1 - wx0);
    size_t offset = 0;
    for (int y = wy0; y < wy1; ++y) {
        memcpy(dst + offset, image->src + (size_t)y * image->src_stride + wx0, row_bytes);
        offset += row_bytes;
    }
    return offset;
}

/* Reserve a replacement's net bytes before allocating it. Each cache entry is
 * owned by one strip worker, but the shared ceiling is not: without making the
 * check and reservation one atomic step, parallel strips can all pass the check
 * before any of them records its allocation. */
static bool ReserveTerrainBlockBytes(size_t old_bytes, size_t new_bytes)
{
    size_t cur = atomic_load_explicit(&state.block_cache_bytes, memory_order_relaxed);
    for (;;) {
        if (cur < old_bytes || cur - old_bytes + new_bytes > kMaxTerrainBlockCacheBytes)
            return false;
        const size_t next = cur - old_bytes + new_bytes;
        if (atomic_compare_exchange_weak_explicit(&state.block_cache_bytes, &cur, next,
                                                  memory_order_relaxed, memory_order_relaxed))
            return true;
    }
}

static void ReleaseTerrainBlockBytes(size_t old_bytes, size_t new_bytes)
{
    if (new_bytes >= old_bytes)
        atomic_fetch_sub_explicit(&state.block_cache_bytes, new_bytes - old_bytes,
                                  memory_order_relaxed);
    else
        atomic_fetch_add_explicit(&state.block_cache_bytes, old_bytes - new_bytes,
                                  memory_order_relaxed);
}

static bool EnlargeBlockCached(const Enlarge *job, unsigned strip_index, unsigned bcol,
                               int c0, int c1, int r0, int r1)
{
    const KdcHdImage *image = &job->image;
    const int bx0 = c0 * 8, by0 = r0 * 8, bx1 = c1 * 8, by1 = r1 * 8;
    const size_t hd_row_bytes = (size_t)(bx1 - bx0) * kKdcHdImageScale;
    const int hd_rows = (by1 - by0) * kKdcHdImageScale;
    const size_t hd_bytes = hd_row_bytes * (size_t)hd_rows;
    enum { kMaxPadBytes = (kBlockCols * 8 + 2 * kKdcHdImageReach) * (kStrip * 8 + 2 * kKdcHdImageReach) };
    uint8_t padded[kMaxPadBytes];
    const size_t padded_bytes = PackPaddedBlock(image, bx0, by0, bx1, by1, padded);
    uint64_t hash = HashBytes(UINT64_C(0xcbf29ce484222325), state.luma, 128 * sizeof(*state.luma));
    hash = HashBytes(hash, padded, padded_bytes);

    TerrainBlockCache *cache = &state.block_cache[(size_t)strip_index * state.block_cols + bcol];
    ++cache->clock;
    TerrainBlockEntry *victim = NULL;
    for (unsigned i = 0; i < kTerrainBlockSlots; ++i) {
        TerrainBlockEntry *e = &cache->entries[i];
        if (e->valid && e->hash == hash && e->padded_bytes == padded_bytes &&
            e->hd_bytes == hd_bytes &&
            !memcmp(e->luma, state.luma, sizeof(e->luma)) &&
            !memcmp(e->padded, padded, padded_bytes)) {
            e->last_use = cache->clock;
            for (int y = 0; y < hd_rows; ++y) {
                memcpy(image->dst + (size_t)(by0 * kKdcHdImageScale + y) * image->dst_stride +
                           (size_t)bx0 * kKdcHdImageScale,
                       e->hd + (size_t)y * hd_row_bytes, hd_row_bytes);
            }
            return true;
        }
        if (!victim || (!e->valid && victim->valid) ||
            (e->valid && victim->valid && e->last_use < victim->last_use))
            victim = e;
    }

    (void)KdcHdImageUpdate(image, bx0, by0, bx1, by1);
    if (victim) {
        const bool need_alloc = victim->padded_bytes != padded_bytes || victim->hd_bytes != hd_bytes ||
                                !victim->padded || !victim->hd;
        if (need_alloc) {
            const size_t old_bytes = (victim->padded ? victim->padded_bytes : 0) +
                                     (victim->hd ? victim->hd_bytes : 0);
            const size_t new_bytes = padded_bytes + hd_bytes;
            if (!ReserveTerrainBlockBytes(old_bytes, new_bytes)) return false;
            uint8_t *np = malloc(padded_bytes);
            uint8_t *nh = malloc(hd_bytes);
            if (np && nh) {
                free(victim->padded);
                free(victim->hd);
                victim->padded = np;
                victim->hd = nh;
                victim->padded_bytes = padded_bytes;
                victim->hd_bytes = hd_bytes;
            } else {
                free(np);
                free(nh);
                ReleaseTerrainBlockBytes(old_bytes, new_bytes);
                return false;
            }
        }
        memcpy(victim->luma, state.luma, sizeof(victim->luma));
        memcpy(victim->padded, padded, padded_bytes);
        for (int y = 0; y < hd_rows; ++y) {
            memcpy(victim->hd + (size_t)y * hd_row_bytes,
                   image->dst + (size_t)(by0 * kKdcHdImageScale + y) * image->dst_stride +
                       (size_t)bx0 * kKdcHdImageScale,
                   hd_row_bytes);
        }
        victim->hash = hash;
        victim->last_use = cache->clock;
        victim->valid = true;
    }
    return false;
}

/* A strip of character rows: enlarge each run of marked columns. */
static void EnlargeStrip(void *context, unsigned index)
{
    Enlarge *job = context;
    const int r0 = (int)(job->first_strip + index) * kStrip;
    const int r1 = r0 + kStrip < state.rows ? r0 + kStrip : state.rows;
    if (job->use_block_cache && state.block_cache) {
        uint64_t missed_tiles = 0;
        for (unsigned bcol = 0; bcol < state.block_cols; ++bcol) {
            const int c0 = (int)bcol * kBlockCols;
            const int c1 = c0 + kBlockCols < state.columns ? c0 + kBlockCols : state.columns;
            uint64_t marked_count = 0;
            for (int row = r0; row < r1; ++row)
                for (int col = c0; col < c1; ++col)
                    marked_count += job->marked[(size_t)row * state.columns + col] != 0;
            if (!marked_count) continue;
            if (!EnlargeBlockCached(job, job->first_strip + index, bcol, c0, c1, r0, r1))
                missed_tiles += marked_count;
        }
        if (missed_tiles)
            atomic_fetch_add_explicit(&job->scaled_tiles, missed_tiles, memory_order_relaxed);
        return;
    }
    for (int column = 0; column < state.columns;) {
        bool marked = !job->marked;
        for (int row = r0; row < r1 && !marked; ++row)
            marked = job->marked[(size_t)row * state.columns + column];
        if (!marked) { ++column; continue; }
        int end = column + 1;
        for (; end < state.columns; ++end) {
            marked = !job->marked;
            for (int row = r0; row < r1 && !marked; ++row)
                marked = job->marked[(size_t)row * state.columns + end];
            if (!marked) break;
        }
        (void)KdcHdImageUpdate(&job->image, column * 8, r0 * 8, end * 8, r1 * 8);
        column = end;
    }
}

static uint64_t EnlargeMarkedRange(const uint8_t *marked, unsigned first_strip, unsigned strip_count)
{
    const unsigned strips = (unsigned)((state.rows + kStrip - 1) / kStrip);
    const bool use_cache = marked != NULL;
    if (use_cache && !state.block_cache) {
        const unsigned bcols = (unsigned)((state.columns + kBlockCols - 1) / kBlockCols);
        state.block_cache = calloc((size_t)strips * bcols, sizeof(*state.block_cache));
        if (state.block_cache) {
            state.block_strips = strips;
            state.block_cols = bcols;
        }
    }
    Enlarge job = {
        .image = {.src = state.native, .width = state.view.width, .height = state.view.height,
                  .src_stride = state.view.width, .dst = state.hd,
                  .dst_stride = state.view.width * kKdcHdImageScale, .luma = state.luma},
        .marked = marked,
        .use_block_cache = use_cache && state.block_cache != NULL,
        .first_strip = first_strip,
    };
    atomic_init(&job.scaled_tiles, 0);
    KdcParallelFor(strip_count, EnlargeStrip, &job);
    return atomic_load_explicit(&job.scaled_tiles, memory_order_relaxed);
}

static uint64_t EnlargeMarked(const uint8_t *marked)
{
    const unsigned strips = (unsigned)((state.rows + kStrip - 1) / kStrip);
    return EnlargeMarkedRange(marked, 0, strips);
}

static bool ProgressiveEnlargeStep(void)
{
    const unsigned strips = (unsigned)((state.rows + kStrip - 1) / kStrip);
    const unsigned remaining = strips - state.prewarm_next_strip;
    /* Build one strip alongside the cold native image. Later updates can
     * spread a bounded batch of full-width strips across the worker pool. */
    unsigned count = state.prewarm_next_strip ? KdcParallelThreads() : 1;
    if (count > kProgressiveMaxStrips) count = kProgressiveMaxStrips;
    if (count > remaining) count = remaining;
    (void)EnlargeMarkedRange(NULL, state.prewarm_next_strip, count);
    state.prewarm_next_strip += count;
    return state.prewarm_next_strip == strips;
}


const KdcTerrain *KdcTerrainUpdate(const struct Ppu *ppu, const uint8_t *ram, bool hd)
{
    if (!ppu || !ram) return NULL;
    return KdcTerrainFromTiles(PpuRenderVram(ppu), ppu->cgram, ram, hd);
}

bool KdcTerrainPrewarmNative(const struct Ppu *ppu, const uint8_t *ram)
{
    /* Leave any already published texture and its animation history intact. */
    return state.valid || KdcTerrainUpdate(ppu, ram, false) != NULL;
}

bool KdcTerrainEnlarging(void)
{
    return state.prewarm_active;
}

const KdcTerrain *KdcTerrainFromTiles(const uint16_t *vram, const uint16_t *palette, const uint8_t *ram, bool hd)
{
    static uint64_t texture_revision;
    uint8_t tables[sizeof(state.tables)];
    ReadTables(ram, tables);
    bool all = !state.valid || memcmp(tables, state.tables, sizeof(tables));
    if (all) {
        state.valid = false;
        if (!Layout(ram)) return NULL;
        memcpy(state.tables, tables, sizeof(tables));
        ++state.stats.rebuilds;
    }
    /* Colours are applied when drawing; only edge decisions use their luma. */
    float luma[128] = {0};
    luma[0] = -1;
    unsigned moved = 0;
    for (unsigned i = 1; i < 128; ++i) {
        state.view.colors[i] = Color(palette[i]);
        luma[i] = i & 15 ? KdcXbrLuma555(palette[i]) : -1;
        if (luma[i] != state.seen[i]) moved |= 1u << (i >> 4);
    }
    state.view.colors[0] = 0;
    memcpy(state.seen, luma, sizeof(luma));
    const bool enlarge_all = hd && !state.hd_valid;
    const bool progressive_initial = enlarge_all &&
        (size_t)state.view.width * state.view.height >= kProgressiveSourcePixels;
    unsigned luma_dirty = 0;
    for (unsigned p = 0; p < 8; ++p) {
        if (moved & (1u << p)) state.steady[p] = 0;
        else if (state.steady[p] < kSettle) ++state.steady[p];
        if (enlarge_all || all) continue;
        if (state.steady[p] >= kSettle &&
            memcmp(state.luma + p * 16, luma + p * 16, 16 * sizeof(*luma))) luma_dirty |= 1u << p;
    }
    /* A complete enlargement uses the current luma; otherwise only settled
     * palettes move on. */
    for (unsigned p = 0; p < 8; ++p)
        if ((enlarge_all && !state.prewarm_active) || all || (luma_dirty & (1u << p)))
            memcpy(state.luma + p * 16, luma + p * 16, 16 * sizeof(*luma));
    const bool chars_changed = all || memcmp(vram, state.chars, sizeof(state.chars));
    const bool map_changed = all || memcmp(ram + KDC_COURSE_TILES, state.map, kMapBytes);
    if (!hd && state.hd_valid) {
        FreeTerrainBlockCache();
        free(state.hd);
        state.hd = NULL;
        state.view.hd = NULL;
        state.view.wall_hd = NULL;
        state.wall_hd_valid = false;
        state.hd_valid = false;
        state.prewarm_active = false;
        state.prewarm_next_strip = 0;
        state.view.texture_revision = ++texture_revision;
        state.view.dirty_y0 = 0;
        state.view.dirty_y1 = state.view.height;
    }
    if (!hd) luma_dirty = 0;
    if (chars_changed || !state.wall_native_valid) ComposeWallArt(vram);
    if (hd && (chars_changed || luma_dirty || enlarge_all || !state.wall_hd_valid)) {
        if (!EnlargeWallArt()) state.view.wall_hd = NULL;
    } else if (hd && state.wall_hd_valid) {
        state.view.wall_hd = state.wall_hd;
    }
    if (!chars_changed && !map_changed && !luma_dirty && !enlarge_all)
        return &state.view;
    const bool texels_may_change = chars_changed || map_changed || luma_dirty || !progressive_initial;
    if (texels_may_change) {
        state.view.texture_revision = ++texture_revision;
        state.view.dirty_y0 = 0;
        state.view.dirty_y1 = state.view.height;
    }

    uint8_t char_dirty[1024];
    if (chars_changed && !all)
        for (unsigned i = 0; i < 1024; ++i)
            char_dirty[i] = memcmp(vram + i * 16, state.chars + i * 16, 16 * sizeof(*vram)) != 0;
    Compose compose = {.ram = ram, .vram = vram, .luma_dirty = luma_dirty, .all = all,
                       .char_dirty = chars_changed && !all ? char_dirty : NULL};
    if (chars_changed || map_changed || luma_dirty)
        KdcParallelFor((unsigned)state.rows, ComposeRow, &compose);
    memcpy(state.chars, vram, sizeof(state.chars));
    memcpy(state.map, ram + KDC_COURSE_TILES, kMapBytes);
    state.valid = true;

    /* Enlarge what changed together with everything a change can reach. */
    const size_t cells = (size_t)state.columns * state.rows;
    bool any = false, repair = false;
    int dirty_r0 = state.rows, dirty_r1 = 0;
    memset(state.reach, 0, cells);
    for (int row = 0; row < state.rows; ++row)
        for (int column = 0; column < state.columns; ++column) {
            uint8_t *dirty = &state.dirty[(size_t)row * state.columns + column];
            if (!*dirty) continue;
            state.stats.composed_tiles += *dirty == 2;
            *dirty = 0;
            any = true;
            if (!hd || (enlarge_all && !progressive_initial)) {
                if (row < dirty_r0) dirty_r0 = row;
                if (row + 1 > dirty_r1) dirty_r1 = row + 1;
                continue;
            }
            const int c0 = column > kReach ? column - kReach : 0;
            const int c1 = column + kReach < state.columns - 1 ? column + kReach : state.columns - 1;
            const int r0 = row > kReach ? row - kReach : 0;
            int r1 = row + kReach < state.rows - 1 ? row + kReach : state.rows - 1;
            if (r0 < dirty_r0) dirty_r0 = r0;
            if (r1 + 1 > dirty_r1) dirty_r1 = r1 + 1;
            if (progressive_initial) {
                /* Strips not built yet are enlarged fresh with current data,
                 * so only the part of the change's reach that overlaps an
                 * already-completed strip needs repairing. */
                const int built = (int)state.prewarm_next_strip * kStrip - 1;
                if (r1 > built) r1 = built;
                if (r0 > r1) continue;
            }
            repair = true;
            for (int r = r0; r <= r1; ++r)
                memset(state.reach + (size_t)r * state.columns + c0, 1, (size_t)(c1 - c0 + 1));
        }
    if (!all && !enlarge_all) {
        state.view.dirty_y0 = dirty_r0 < dirty_r1 ? dirty_r0 * 8 : 0;
        state.view.dirty_y1 = dirty_r0 < dirty_r1 ? dirty_r1 * 8 : 0;
    }
    if (!hd) return &state.view;
    if (enlarge_all) {
        if (!state.hd)
            state.hd = malloc((size_t)state.view.width * state.view.height *
                              kKdcHdImageScale * kKdcHdImageScale);
        if (!state.hd) return &state.view; /* drawn from the source image */
        if (progressive_initial) {
            state.prewarm_active = true;
            const bool complete = ProgressiveEnlargeStep();
            if (repair) {
                const uint64_t scaled = EnlargeMarked(state.reach);
                if (state.block_cache)
                    state.stats.scaled_tiles += scaled;
                else
                    for (size_t i = 0; i < cells; ++i) state.stats.scaled_tiles += state.reach[i];
            }
            if (complete) {
                state.prewarm_active = false;
                state.prewarm_next_strip = 0;
                state.hd_valid = true;
                state.view.hd = state.hd;
                state.view.texture_revision = ++texture_revision;
                state.view.dirty_y0 = 0;
                state.view.dirty_y1 = state.view.height;
                state.stats.scaled_tiles += cells;
            }
        } else {
            state.hd_valid = true;
            state.view.hd = state.hd;
            EnlargeMarked(NULL);
            state.stats.scaled_tiles += cells;
        }
    } else if (any) {
        const uint64_t scaled = EnlargeMarked(state.reach);
        if (state.block_cache)
            state.stats.scaled_tiles += scaled;
        else
            for (size_t i = 0; i < cells; ++i) state.stats.scaled_tiles += state.reach[i];
    }
    return &state.view;
}

/* One tile of the rectangle. Textured backdrops spend most of their time in
 * a few shapes, so half-width tiles balance the workers far better than
 * whole rows; smaller tiles analyse too many shapes twice. */
enum {
    kSceneryTileWidth = 128, kSceneryTileHeight = 32,
    kSceneryTiles = (256 / kSceneryTileWidth) * (256 / kSceneryTileHeight),
    kSceneryWarmBatch = 4,
    kSceneryWarmStableFrames = 4,
};

typedef struct SceneryPreview {
    uint8_t native[kSceneryNativeBytes], hd[kSceneryHdBytes];
    float luma[256];
    unsigned next;
    bool ready[kSceneryTiles];
    uint64_t source, observed_source;
    unsigned steady;
    bool refreshed;
} SceneryPreview;

static SceneryPreview *scenery_preview;

typedef struct SceneryJob {
    KdcHdImage image;
    int x0, y0, x1, y1; /* source rectangle, exclusive ends */
    unsigned first;
    bool *ready;
    const SceneryPreview *preview;
    bool reused[kSceneryTiles];
} SceneryJob;

static void DecodeSceneryCell(uint8_t *out, const uint16_t *character, unsigned word)
{
    for (int y = 0; y < 8; ++y) {
        const unsigned planes = character[word & 0x8000 ? 7 - y : y];
        for (int x = 0; x < 8; ++x) {
            const int bit = word & 0x4000 ? x : 7 - x;
            const unsigned pixel = (planes >> bit & 1) | (planes >> (bit + 7) & 2);
            out[y * 256 + x] = pixel ? (uint8_t)(((word >> 10) & 7) * 4 + pixel) : 0;
        }
    }
}

static void SceneryLuma(float *luma, const uint16_t *palette)
{
    for (unsigned i = 0; i < 32; ++i)
        luma[i] = i & 3 ? KdcXbrLuma555(palette[i]) : -1;
}

static unsigned SceneryColumns(const SceneryJob *job)
{
    return (unsigned)((job->x1 - job->x0 + kSceneryTileWidth - 1) / kSceneryTileWidth);
}

/* The scaler only sees the output rectangle and its source halo. Compare
 * that complete input, so an animated character can invalidate just the
 * rectangles it reaches. */
static bool CopyPreview(const SceneryJob *job, int x0, int y0, int x1, int y1)
{
    const int reach = kKdcHdImageReach;
    const int left = x0 > reach ? x0 - reach : 0;
    const int right = x1 + reach < 256 ? x1 + reach : 256;
    const int top = y0 > reach ? y0 - reach : 0;
    const int bottom = y1 + reach < 256 ? y1 + reach : 256;
    for (int y = top; y < bottom; ++y) {
        const int at = y * 256 + left;
        if (memcmp(job->image.src + at, job->preview->native + at, (size_t)(right - left)))
            return false;
    }
    for (int y = y0 * kKdcTerrainScale; y < y1 * kKdcTerrainScale; ++y) {
        const int at = y * 1024 + x0 * kKdcTerrainScale;
        memcpy(job->image.dst + at, job->preview->hd + at, (size_t)(x1 - x0) * kKdcTerrainScale);
    }
    return true;
}

static void EnlargeScenery(void *context, unsigned index)
{
    SceneryJob *job = context;
    index += job->first;
    const unsigned columns = SceneryColumns(job);
    const int x0 = job->x0 + (int)(index % columns) * kSceneryTileWidth;
    const int y0 = job->y0 + (int)(index / columns) * kSceneryTileHeight;
    const int x1 = x0 + kSceneryTileWidth < job->x1 ? x0 + kSceneryTileWidth : job->x1;
    const int y1 = y0 + kSceneryTileHeight < job->y1 ? y0 + kSceneryTileHeight : job->y1;
    if (job->preview && job->preview->ready[index] && CopyPreview(job, x0, y0, x1, y1)) {
        job->reused[index] = true;
        return;
    }
    const bool ready = KdcHdImageUpdate(&job->image, x0, y0, x1, y1) != 0;
    if (job->ready) job->ready[index] = ready;
}

static uint64_t ScenerySource(const Ppu *ppu, const uint16_t *vram, const uint8_t *ram)
{
    uint64_t hash = HashBytes(UINT64_C(0xcbf29ce484222325), ram + KDC_SCENERY_TILES, 2048);
    for (unsigned i = 0; i < 32; i += 4)
        hash = HashBytes(hash, ppu->cgram + i + 1, 3 * sizeof(uint16_t));
    for (unsigned cell = 0; cell < 1024; ++cell) {
        const unsigned word = KdcReadWord(ram, KDC_SCENERY_TILES + 2 * cell);
        hash = HashBytes(hash, vram + 0x4000 + (word & 1023) * 8, 8 * sizeof(uint16_t));
    }
    return hash;
}

static void CaptureSceneryPreview(SceneryPreview *preview, const Ppu *ppu, const uint16_t *vram,
                                  const uint8_t *ram, uint64_t source)
{
    preview->source = source;
    preview->next = 0;
    memset(preview->ready, 0, sizeof(preview->ready));
    SceneryLuma(preview->luma, ppu->cgram);
    for (unsigned cell = 0; cell < 1024; ++cell) {
        const unsigned word = KdcReadWord(ram, KDC_SCENERY_TILES + 2 * cell);
        DecodeSceneryCell(preview->native + (cell / 32 * 256 + cell % 32) * 8,
                          vram + 0x4000 + (word & 1023) * 8, word);
    }
}

void KdcSceneryPrewarm(const Ppu *ppu, const uint8_t *ram)
{
    if (scenery.hd_valid) return;
    const uint16_t *vram = PpuRenderVram(ppu);
    if (!scenery_preview) {
        scenery_preview = malloc(sizeof(*scenery_preview));
        if (!scenery_preview) return;
        scenery_preview->refreshed = false;
        scenery_preview->steady = 0;
        scenery_preview->observed_source = 0;
        CaptureSceneryPreview(scenery_preview, ppu, vram, ram, ScenerySource(ppu, vram, ram));
    }
    SceneryPreview *preview = scenery_preview;
    if (preview->next == kSceneryTiles) {
        /* A later stable view can replace the loading snapshot once. Short
         * animation phases are left to the normal scenery cache. This hash
         * only schedules work. The draw still checks the complete inputs. */
        if (preview->refreshed) return;
        const uint64_t source = ScenerySource(ppu, vram, ram);
        if (source != preview->observed_source) preview->steady = 0;
        preview->observed_source = source;
        if (source == preview->source || ++preview->steady < kSceneryWarmStableFrames) return;
        preview->refreshed = true;
        CaptureSceneryPreview(preview, ppu, vram, ram, source);
    }
    unsigned count = kSceneryTiles - preview->next;
    if (count > kSceneryWarmBatch) count = kSceneryWarmBatch;
    SceneryJob job = {
        .image = {.src = preview->native, .width = 256, .height = 256, .src_stride = 256,
                  .dst = preview->hd, .dst_stride = 1024, .luma = preview->luma},
        .x1 = 256, .y1 = 256, .first = preview->next, .ready = preview->ready,
    };
    KdcParallelFor(count, EnlargeScenery, &job);
    preview->next += count;
}

/* What the enlargement in view and `frame`, which is to follow it, do not share. */
static bool ComingArea(const SceneryFrame *shown, const SceneryFrame *frame)
{
    int x0 = 256, y0 = 256, x1 = 0, y1 = 0;
    if (memcmp(shown->luma, frame->luma, sizeof(frame->luma))) {
        x0 = y0 = 0;
        x1 = y1 = 256;
    }
    else for (int y = 0; y < 256; ++y) {
        const uint8_t *a = shown->native + y * 256, *b = frame->native + y * 256;
        if (!memcmp(a, b, 256)) continue;
        int left = 0, right = 256;
        while (a[left] == b[left]) ++left;
        while (a[right - 1] == b[right - 1]) --right;
        if (left < x0) x0 = left;
        if (right > x1) x1 = right;
        if (y < y0) y0 = y;
        y1 = y + 1;
    }
    if (x0 >= x1) return false;
    /* Everything a change can reach (hd_image.h). */
    scenery.x0 = x0 > kKdcHdImageReach ? x0 - kKdcHdImageReach : 0;
    scenery.y0 = y0 > kKdcHdImageReach ? y0 - kKdcHdImageReach : 0;
    scenery.x1 = x1 + kKdcHdImageReach < 256 ? x1 + kKdcHdImageReach : 256;
    scenery.y1 = y1 + kKdcHdImageReach < 256 ? y1 + kKdcHdImageReach : 256;
    return true;
}

/* Some tiles of the picture that is coming. True when it is complete. */
static bool SceneryStep(void)
{
    SceneryFrame *frame = scenery.coming;
    SceneryJob job = {
        .image = {.src = frame->native, .width = 256, .height = 256, .src_stride = 256,
                  .dst = frame->hd, .dst_stride = 1024, .luma = frame->luma},
        .x0 = scenery.x0, .y0 = scenery.y0, .x1 = scenery.x1, .y1 = scenery.y1, .first = scenery.coming_next,
    };
    const unsigned jobs = (unsigned)((job.y1 - job.y0 + kSceneryTileHeight - 1) / kSceneryTileHeight) *
        SceneryColumns(&job);
    unsigned count = jobs - scenery.coming_next;
    if (count > kSceneryWarmBatch) count = kSceneryWarmBatch;
    KdcParallelFor(count, EnlargeScenery, &job);
    scenery.coming_next += count;
    return scenery.coming_next == jobs;
}

void KdcSceneryClearPrewarm(void)
{
    free(scenery_preview);
    scenery_preview = NULL;
}

static const KdcScenery *ShowScenery(SceneryFrame *frame)
{
    scenery.shown = frame;
    scenery.view.hd = scenery.hd = frame->hd;
    scenery.view.texture_revision = frame->revision;
    scenery.hd_valid = true;
    return &scenery.view;
}

/* map holds 32x32 little-endian words. With `gentle`, a phase of an animation that was never
 * seen keeps the one before in view until it has been enlarged over a few updates. */
static const KdcScenery *SceneryImage(const uint16_t *vram, const uint16_t *palette,
                                      const uint8_t *map, bool hd, bool gentle)
{
    static uint64_t scenery_revision;
    float luma[32] = {0};
    SceneryLuma(luma, palette);
    for (unsigned i = 1; i < 32; ++i)
        scenery.view.colors[i] = Color(palette[i]);
    const bool moved = memcmp(scenery.seen, luma, sizeof(luma)) != 0;
    scenery.view.colors[0] = 0;
    memcpy(scenery.seen, luma, sizeof(luma));
    if (moved) scenery.steady = 0;
    else if (scenery.steady < kSettle) ++scenery.steady;
    const bool luma_changed = scenery.steady >= kSettle &&
        memcmp(scenery.luma, luma, sizeof(luma)) != 0;
    scenery.view.native = scenery.native;
    if (!hd && scenery.hd_valid) {
        FreeSceneryFrames();
        scenery.view.texture_revision = ++scenery_revision;
    }
    scenery.view.hd = scenery.hd;
    /* Only cells whose map word or character changed are redrawn: the HUD
     * streams its own BG3 characters during play, which the clean scenery
     * map does not use. */
    const bool full = !scenery.valid;
    int c0 = 32, r0 = 32, c1 = -1, r1 = -1; /* changed cells, inclusive */
    unsigned moved_cells = 0;
    for (unsigned cell = 0; cell < 1024; ++cell) {
        const unsigned word = KdcReadWord(map, 2 * cell);
        const unsigned at = (word & 1023) * 8;
        if (!full && word == KdcReadWord(scenery.map, 2 * cell) &&
            !memcmp(vram + 0x4000 + at, scenery.chars + at, 8 * sizeof(*vram))) continue;
        moved_cells += word != KdcReadWord(scenery.map, 2 * cell);
        const int column = (int)(cell % 32), row = (int)(cell / 32);
        if (column < c0) c0 = column;
        if (column > c1) c1 = column;
        if (row < r0) r0 = row;
        if (row > r1) r1 = row;
        DecodeSceneryCell(scenery.native + (row * 256 + column) * 8, vram + 0x4000 + at, word);
    }
    const bool changed = c1 >= 0;
    /* A quarter of the cells is no animation but another sky. */
    gentle = gentle && !full && scenery.hd_valid && scenery.shown && moved_cells < 256;
    if (changed || full) {
        memcpy(scenery.map, map, sizeof(scenery.map));
        memcpy(scenery.chars, vram + 0x4000, sizeof(scenery.chars));
    }
    scenery.valid = true;
    const bool enlarge_all = hd && (!scenery.hd_valid || luma_changed || (scenery.behind && !gentle));
    if (!changed && !enlarge_all && !scenery.behind) return &scenery.view;
    if (changed || enlarge_all) ++state.stats.scenery_builds;
    if (luma_changed || !scenery.hd_valid) memcpy(scenery.luma, luma, sizeof(luma));
    if (!hd) {
        scenery.view.texture_revision = ++scenery_revision;
        return &scenery.view;
    }
    /* Backdrops often loop through animated frames. Compare a 64-bit hash
     * first, then verify the complete decoded image and settled luma, never
     * trusting a hash alone. Retaining lazily allocated frames up to
     * kSceneryFrames / kMaxSceneryCacheBytes (48 MiB desktop, 16 MiB Android;
     * ~1.06 MiB per distinct frame) eliminates cache thrashing on multi-frame
     * animated skies while strictly bounding memory usage. */
    uint64_t hash = HashBytes(UINT64_C(0xcbf29ce484222325), scenery.luma, 32 * sizeof(*scenery.luma));
    hash = HashBytes(hash, scenery.native, sizeof(scenery.native));
    ++scenery.use_clock;
    const bool can_grow = scenery.cache_bytes + kSceneryFrameBytes <= kMaxSceneryCacheBytes;
    SceneryFrame *victim = NULL;
    for (unsigned i = 0; i < kSceneryFrames; ++i) {
        SceneryFrame *frame = &scenery.frames[i];
        if (frame->valid && frame->native && frame->hd && frame->hash == hash &&
            !memcmp(frame->luma, scenery.luma, sizeof(frame->luma)) &&
            !memcmp(frame->native, scenery.native, kSceneryNativeBytes)) {
            frame->last_use = scenery.use_clock;
            scenery.behind = false;
            scenery.overtaken = scenery.coming != NULL;
            ++state.stats.scenery_cache_hits;
            return ShowScenery(frame);
        }
        if (gentle && frame == scenery.shown) continue;
        const bool allocated = frame->native != NULL && frame->hd != NULL;
        if (!allocated && !can_grow) continue;
        if (!victim || (!frame->valid && victim->valid) ||
            (frame->valid && victim->valid && frame->last_use < victim->last_use))
            victim = frame;
    }
    if (!gentle) scenery.coming = NULL;
    else if (scenery.coming) {
        SceneryFrame *frame = scenery.coming;
        scenery.behind = true;
        if (!SceneryStep()) return &scenery.view;
        ++state.stats.scenery_enlargements;
        frame->hash = HashBytes(UINT64_C(0xcbf29ce484222325), frame->luma, sizeof(frame->luma));
        frame->hash = HashBytes(frame->hash, frame->native, kSceneryNativeBytes);
        frame->last_use = scenery.use_clock;
        frame->revision = ++scenery_revision;
        frame->valid = true;
        scenery.coming = NULL;
        /* Its turn in the animation went by while a later phase was shown: it is ready for the next
         * time. Otherwise it shows, even if the present picture is another one by now: the next
         * update sees to that. */
        if (scenery.overtaken) return &scenery.view;
        return ShowScenery(frame);
    }
    SceneryFrame *frame = victim;
    if (!frame) {
        FreeSceneryFrames();
        return &scenery.view;
    }
    if (!frame->native || !frame->hd) {
        uint8_t *native_buf = frame->native ? frame->native : malloc(kSceneryNativeBytes);
        uint8_t *hd_buf = frame->hd ? frame->hd : malloc(kSceneryHdBytes);
        if (!native_buf || !hd_buf) {
            if (!frame->native) free(native_buf);
            if (!frame->hd) free(hd_buf);
            /* Allocation failure must never expose the previous frame's art. */
            FreeSceneryFrames();
            return &scenery.view;
        }
        if (!frame->native) scenery.cache_bytes += kSceneryNativeBytes;
        if (!frame->hd) scenery.cache_bytes += kSceneryHdBytes;
        frame->native = native_buf;
        frame->hd = hd_buf;
    }
    if (gentle) {
        frame->valid = false;
        memcpy(frame->native, scenery.native, kSceneryNativeBytes);
        memcpy(frame->luma, scenery.luma, sizeof(frame->luma));
        scenery.behind = ComingArea(scenery.shown, frame);
        if (!scenery.behind) return &scenery.view;
        memcpy(frame->hd, scenery.shown->hd, kSceneryHdBytes);
        scenery.coming = frame;
        scenery.overtaken = false;
        scenery.coming_next = 0;
        return &scenery.view;
    }
    /* Partial updates are relative to the image shown last, which may be a
     * different cache entry. Seed the replacement before changing its area. */
    if (!enlarge_all && frame->hd != scenery.hd)
        memcpy(frame->hd, scenery.hd, kSceneryHdBytes);
    frame->valid = false;
    scenery.hd = frame->hd;
    SceneryJob job = {
        .image = {.src = scenery.native, .width = 256, .height = 256, .src_stride = 256,
                  .dst = scenery.hd, .dst_stride = 1024, .luma = scenery.luma},
        .x0 = 0, .y0 = 0, .x1 = 256, .y1 = 256,
    };
    if (enlarge_all && scenery_preview && !memcmp(scenery_preview->luma, scenery.luma, 32 * sizeof(float)))
        job.preview = scenery_preview;
    if (!enlarge_all) {
        /* Everything a change can reach (hd_image.h). */
        job.x0 = c0 * 8 - kKdcHdImageReach;
        job.y0 = r0 * 8 - kKdcHdImageReach;
        job.x1 = c1 * 8 + 8 + kKdcHdImageReach;
        job.y1 = r1 * 8 + 8 + kKdcHdImageReach;
        if (job.x0 < 0) job.x0 = 0;
        if (job.y0 < 0) job.y0 = 0;
        if (job.x1 > 256) job.x1 = 256;
        if (job.y1 > 256) job.y1 = 256;
    }
    const unsigned rows = (unsigned)((job.y1 - job.y0 + kSceneryTileHeight - 1) / kSceneryTileHeight);
    const unsigned jobs = rows * SceneryColumns(&job);
    KdcParallelFor(jobs, EnlargeScenery, &job);
    unsigned reused = 0;
    if (scenery_preview) {
        for (unsigned i = 0; i < jobs; ++i) reused += job.reused[i];
        KdcSceneryClearPrewarm();
    }
    state.stats.scenery_prewarm_tiles += reused;
    state.stats.scenery_enlargements += reused < jobs;
    memcpy(frame->native, scenery.native, kSceneryNativeBytes);
    memcpy(frame->luma, scenery.luma, sizeof(frame->luma));
    frame->hash = hash;
    frame->last_use = scenery.use_clock;
    frame->revision = ++scenery_revision;
    frame->valid = true;
    scenery.behind = false;
    return ShowScenery(frame);
}

const KdcScenery *KdcSceneryFromTiles(const uint16_t *vram, const uint16_t *palette, const uint8_t *ram, bool hd)
{
    return SceneryImage(vram, palette, ram + KDC_SCENERY_TILES, hd, false);
}

const KdcScenery *KdcSceneryUpdate(const struct Ppu *ppu, const uint8_t *ram, bool hd)
{
    if (!ppu || !ram) return NULL;
    return SceneryImage(PpuRenderVram(ppu), ppu->cgram, ram + KDC_SCENERY_TILES, hd, true);
}

const KdcScenery *KdcWallpaperUpdate(const struct Ppu *ppu, bool hd)
{
    if (!ppu) return NULL;
    const uint16_t *vram = PpuRenderVram(ppu);
    return SceneryImage(vram, ppu->cgram, (const uint8_t *)(vram + 0x3c00), hd, false);
}
