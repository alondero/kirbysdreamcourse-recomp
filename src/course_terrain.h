#ifndef KDC_COURSE_TERRAIN_H
#define KDC_COURSE_TERRAIN_H

#include <stdbool.h>
#include <stdint.h>

struct Ppu;

/* The course's terrain planes (BG1 and BG2) composed, with their original
 * priority, into one image of the whole streamed map: the texture the
 * reconstructed course view draws from. It is rebuilt only where the live
 * tile maps, character graphics or palette have changed since the last call,
 * so a camera move never regenerates artwork. Reading it is thread-safe
 * between calls. Nothing here writes guest state. */
enum { kKdcTerrainOpaque = 1, kKdcTerrainPriority = 2, kKdcTerrainWallArt = 4 };
/* Texels per source pixel, per axis, in the enlarged images. */
enum { kKdcTerrainScale = 4 };
/* The left-facing cliff strip fills the first half and the right-facing one
 * the second. Each is 32 pixels wide and repeated once, over two rows of wall
 * and one row of foot, all 16 pixels high, so a sample away from the outer
 * edges always has its true neighbours. */
enum { kKdcTerrainWallWidth = 128, kKdcTerrainWallHeight = 48 };

typedef struct KdcTerrain {
    /* Map position, in source pixels, of pixel (0,0), and the image size.
     * The image includes a border of one character around the map. */
    int left, top, width, height;
    /* width x height palette indices: CGRAM entries 1..127, 0 transparent. */
    const uint8_t *native;
    /* Per source pixel: kKdcTerrainOpaque when either plane is opaque there,
     * kKdcTerrainPriority when an opaque plane has its priority bit set, and
     * kKdcTerrainWallArt when the visible pixel comes from the original cliff
     * wall/foot character set. */
    const uint8_t *mask;
    /* The image enlarged by kKdcTerrainScale (hd_image.h), or NULL when it
     * was not requested. */
    const uint8_t *hd;
    /* Repeating wall and foot strips decoded from their original characters. */
    const uint8_t *wall_native;
    const uint8_t *wall_hd;
    uint64_t texture_revision; /* changes when cached texel storage is updated */
    int dirty_y0, dirty_y1;    /* native pixel rows touched by latest revision */
    /* 0xffRRGGBB for each palette index, from the live palette. */
    uint32_t colors[128];
} KdcTerrain;

/* Returns the up-to-date terrain, or NULL when the course map is absent or
 * implausible. hd also maintains the enlarged image. */
const KdcTerrain *KdcTerrainUpdate(const struct Ppu *ppu, const uint8_t *ram, bool hd);
const KdcTerrain *KdcTerrainFromTiles(const uint16_t *vram, const uint16_t *palette, const uint8_t *ram, bool hd);
/* Compose the source image when the terrain cache is cold. */
bool KdcTerrainPrewarmNative(const struct Ppu *ppu, const uint8_t *ram);
/* An enlarged image was requested and is still being built over successive
 * updates; hd stays NULL until it is complete. */
bool KdcTerrainEnlarging(void);

/* The course's clean scenery plane (BG3 before the HUD is composited into
 * it): the 32x32 character map the game keeps at $DADC, drawn with the live
 * BG3 characters and palette. Opposite edges do not join; widescreen margins
 * mirror whole characters (KdcReflectedColumn). */
typedef struct KdcScenery {
    const uint8_t *native; /* 256 x 256 CGRAM indices 1..31, 0 transparent */
    const uint8_t *hd;     /* 1024 x 1024, or NULL when not requested */
    uint64_t texture_revision; /* changes when cached texel storage is updated */
    uint32_t colors[32];   /* 0xffRRGGBB */
} KdcScenery;

/* Changed scenery reuses one of four exact source/luma matches when possible;
 * otherwise only the affected area is enlarged. Colours remain live. */
const KdcScenery *KdcSceneryUpdate(const struct Ppu *ppu, const uint8_t *ram, bool hd);
/* The same images from the live BG3 map, when that holds no HUD. */
const KdcScenery *KdcWallpaperUpdate(const struct Ppu *ppu, bool hd);
const KdcScenery *KdcSceneryFromTiles(const uint16_t *vram, const uint16_t *palette, const uint8_t *ram, bool hd);
/* Prepare a bounded batch for a future draw without changing live palette
 * settling or publishing an incomplete image. */
void KdcSceneryPrewarm(const struct Ppu *ppu, const uint8_t *ram);
void KdcSceneryClearPrewarm(void);

/* Releases the images; the next update rebuilds everything. */
void KdcTerrainReset(void);

/* Cumulative work counters, for tests and diagnostics. */
typedef struct KdcTerrainStats {
    uint64_t rebuilds;       /* complete rebuilds (new map or first use) */
    uint64_t composed_tiles; /* characters decoded into the source image */
    uint64_t scaled_tiles;   /* characters whose enlargement was regenerated */
    uint64_t scenery_builds; /* scenery images redrawn (native or enlarged) */
    uint64_t scenery_enlargements; /* actual HD regeneration, excluding reuse */
    uint64_t scenery_cache_hits;   /* previously enlarged animation frames */
    uint64_t scenery_prewarm_tiles; /* rectangles reused by the first HD draw */
} KdcTerrainStats;
void KdcTerrainGetStats(KdcTerrainStats *stats);

#endif
