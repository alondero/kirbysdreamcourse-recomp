#include "editor_view.h"
#include "editor_map.h"
#include "hole_editor.h"
#include "course_pack.h"
#include "course_terrain.h"
#include "course_view.h"
#include "hd_image.h"
#include "hd_scaler.h"
#include "host_parallel.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Course 1-1's decompressed BG characters, clean scenery map and palette.
 * The preview owns its inputs to the course renderer so incomplete drafts
 * can be drawn while the guest is still in the title menu. */
static uint16_t chars[0x6000], palette[128], terrain_palette[128];
static uint8_t map[0x20000];

static bool LoadStream(const uint8_t *rom, size_t offset, uint8_t *dst, size_t size)
{
    size_t written;
    return KdcHalDecompress(rom + offset, 0x100000 - offset, dst, size,
                            &written, NULL) && written == size;
}

/* Where it all is in ROM. */
enum {
    COURSE_TILES_STREAM = 0x909e9e, COURSE_TILES_STREAM_2 = 0x8bdab1, FONT_STREAM = 0x90fbbc,
    SCENERY_MAP_STREAM = 0x928000,   /* the first of SCENERY_MAPS */
    WATER_TILES = 0x91ed29,
    COURSE_COLORS = 0x98c000, FIRST_SCENERY_RAMP = 0x98c290,
    STATUS_BAR_ROW = 0x98ce40,       /* STATUS_BAR_COLORS start at color 4 of this row */
    FIRST_COURSE_ROW_7 = 0x98dfac,   /* the course's own colors start at color 2 */
    FIRST_WATER_COLORS = 0x98e030,
};
#define FILE_OFFSET(address) (((address) >> 16 & 0x7f) * 0x8000 + ((address) & 0x7fff))

static bool LoadArt(const uint8_t *rom)
{
    uint8_t bytes[sizeof(chars)] = {0};
    if (!LoadStream(rom, FILE_OFFSET(COURSE_TILES_STREAM), bytes, 0x2000) ||
        !LoadStream(rom, FILE_OFFSET(COURSE_TILES_STREAM_2), bytes + 0x2000, 0x4a00) ||
        !LoadStream(rom, FILE_OFFSET(FONT_STREAM), bytes + 0x8000, 0xd00) ||
        !LoadStream(rom, FILE_OFFSET(SCENERY_MAP_STREAM), map + KDC_SCENERY_TILES, 0x800))
        return false;
    for (unsigned i = 0; i < sizeof(chars)/sizeof(*chars); ++i)
        chars[i] = KdcReadWord(bytes, 2*i);
    for (unsigned i = 0; i < 128; ++i)
        palette[i] = KdcReadWord(rom, FILE_OFFSET(COURSE_COLORS) + 2*i);
    for (unsigned i = 0; i < 16; ++i) {
        palette[i] = KdcReadWord(rom, FILE_OFFSET(FIRST_SCENERY_RAMP) + 2*i);
        palette[16+i] = KdcReadWord(rom, FILE_OFFSET(STATUS_BAR_ROW) + 2*i);
        palette[112+i] = KdcReadWord(rom, FILE_OFFSET(FIRST_COURSE_ROW_7) + 2*i);
    }
    /* Preview water in spare slots so an incomplete draft can display both
     * water and belts. The guest loads water over the belt art during play. */
    for (unsigned i = 0; i < KDC_WATER_CHARS*16; ++i)
        chars[KDC_EDITOR_WATER_CHAR*16+i] = KdcReadWord(rom, FILE_OFFSET(WATER_TILES) + 2*i);
    memcpy(terrain_palette, palette, sizeof(palette));
    uint16_t *water = terrain_palette + KDC_EDITOR_WATER_PALETTE*16;
    memcpy(water, palette+64, 16*sizeof(*water));
    for (unsigned i = 0; i < 7; ++i)
        water[1+i] = KdcReadWord(rom, FILE_OFFSET(FIRST_WATER_COLORS) + 2*i);
    return true;
}

static uint32_t Color(unsigned rgb)
{
    unsigned r = rgb & 31, g = rgb >> 5 & 31, b = rgb >> 10 & 31;
    return 0xff000000u | (r << 3 | r >> 2) << 16 |
        (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

#include "editor_poses.inc"

static bool art_ready;

bool KdcEditorPrepareCourseArt(const uint8_t *rom, size_t rom_size)
{
    if (art_ready) return true;
    if (!rom || rom_size != 0x100000 || !LoadArt(rom)) return false;
    PreparePoses(rom);
    art_ready = true;
    return true;
}

const uint16_t *KdcEditorCourseChars(void) { return chars; }
const uint16_t *KdcEditorCoursePalette(void) { return palette; }
const uint16_t *KdcEditorCourseTerrainPalette(void) { return terrain_palette; }



/* ---- Enlarged artwork --------------------------------------------------- */

enum {
    kColumns = KDC_EDITOR_CANVAS_COLUMNS, kRows = KDC_EDITOR_CANVAS_ROWS,
    kWorldWidth = 8 * kColumns, kWorldHeight = 8 * kRows,
    kChunk = 64,                     /* source pixels per side */
    kChunksX = kWorldWidth / kChunk,
    kChunksY = (kWorldHeight + kChunk - 1) / kChunk,
    kApron = 1,                      /* extra source pixels for filtering */
    kReach = kKdcHdImageReach,
    kScale = kKdcHdImageScale,
    kChunkCache = 640,               /* textures kept before the oldest go */
};

typedef struct {
    uint32_t *pixels; /* premultiplied, (kChunk + 2*kApron)*lod per side */
    int lod;
    unsigned used;
    bool empty, valid;
} Chunk;

static uint8_t world[kWorldHeight][kWorldWidth]; /* palette indices */
static KdcEditorTile drawn[kRows][kColumns];
static Chunk chunks[kChunksY][kChunksX];
static unsigned chunk_count, chunk_clock;
static uint32_t ink_colors[256];
static float ink_luma[256];
static uint32_t *sky; /* 1024 x 1024 */
static unsigned world_revision;
static bool world_ready;

static struct {
    double u, v; /* world position in the middle of the surface */
    double zoom; /* surface pixels per source pixel */
    int width, height;
    unsigned stamp;
} view = {.zoom = 2, .width = 1024, .height = 896};

static void DecodeTile(KdcEditorTile tile, uint8_t *dst, int stride)
{
    const uint16_t words[] = {tile.ground, tile.overlay};
    uint8_t ink[2][8][8];
    for (int layer = 0; layer < 2; ++layer) {
        unsigned word = words[layer], base = (word & 0x3ff) * 16, colors = (word >> 10 & 7) * 16;
        for (int y = 0; y < 8; ++y) {
            int sy = word & 0x8000 ? 7 - y : y;
            unsigned lo = word ? chars[base + sy] : 0, hi = word ? chars[base + 8 + sy] : 0;
            for (int x = 0; x < 8; ++x) {
                int bit = word & 0x4000 ? x : 7 - x;
                unsigned value = (lo >> bit & 1) | (lo >> (bit + 8) & 1) << 1 |
                    (hi >> bit & 1) << 2 | (hi >> (bit + 8) & 1) << 3;
                ink[layer][y][x] = value ? (uint8_t)(colors + value) : 0;
            }
        }
    }
    bool ground_first = (tile.ground & 0x2000) || !(tile.overlay & 0x2000);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
            uint8_t front = ink[ground_first ? 0 : 1][y][x], back = ink[ground_first ? 1 : 0][y][x];
            dst[y * stride + x] = front ? front : back;
        }
}

static void PrepareInk(void)
{
    ink_luma[0] = -1;
    for (unsigned i = 1; i < 128; ++i) {
        ink_colors[i] = Color(terrain_palette[i]);
        ink_luma[i] = KdcXbrLuma555(terrain_palette[i]);
    }
}

static void PrepareSky(void)
{
    const KdcScenery *scenery = KdcSceneryFromTiles(chars, palette, map, true);
    if (!scenery) return; /* the backdrop stays a plain colour */
    sky = malloc(1024 * 1024 * sizeof(*sky));
    if (!sky) return;
    uint32_t back = Color(palette[0]);
    for (unsigned i = 0; i < 1024 * 1024; ++i) {
        unsigned ink = scenery->hd ? scenery->hd[i] :
            scenery->native[(i / 1024 / 4) * 256 + i % 1024 / 4];
        sky[i] = ink ? scenery->colors[ink] : back;
    }
}

static void UpdateWorld(void)
{
    if (world_ready && world_revision == kdc_editor.revision) return;
    if (!world_ready) {
        PrepareInk();
        PrepareSky();
    }
    KdcEditorPreparePreview();
    for (int row = 0; row < kRows; ++row)
        for (int column = 0; column < kColumns; ++column) {
            KdcEditorTile tile = KdcEditorPreviewTile(column, row);
            if (!memcmp(&tile, &drawn[row][column], sizeof(tile))) continue;
            drawn[row][column] = tile;
            DecodeTile(tile, &world[8 * row][8 * column], kWorldWidth);
            int x0 = (8 * column - kReach - kApron) / kChunk;
            int x1 = (8 * column + 7 + kReach + kApron) / kChunk;
            int y0 = (8 * row - kReach - kApron) / kChunk;
            int y1 = (8 * row + 7 + kReach + kApron) / kChunk;
            for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < kChunksY; ++y)
                for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < kChunksX; ++x)
                    chunks[y][x].valid = false;
        }
    world_revision = kdc_editor.revision;
    world_ready = true;
    ++view.stamp;
}

/* Average factor x factor index texels into premultiplied colour. */
static void Reduce(const uint8_t *src, int stride, int factor, uint32_t *dst, int width, int height,
                   int dst_stride)
{
    unsigned area = (unsigned)(factor * factor);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            unsigned a = 0, r = 0, g = 0, b = 0;
            for (int j = 0; j < factor; ++j)
                for (int i = 0; i < factor; ++i) {
                    uint32_t c = ink_colors[src[(size_t)(y * factor + j) * stride + x * factor + i]];
                    a += c >> 24;
                    r += c >> 16 & 255;
                    g += c >> 8 & 255;
                    b += c & 255;
                }
            dst[(size_t)y * dst_stride + x] = (a / area) << 24 | (r / area) << 16 |
                (g / area) << 8 | b / area;
        }
}

typedef struct { int x, y, lod; } ChunkJob;
static ChunkJob jobs[kChunksX * kChunksY];

static void BuildChunk(void *context, unsigned index)
{
    (void)context;
    ChunkJob job = jobs[index];
    Chunk *chunk = &chunks[job.y][job.x];
    int side = kChunk + 2 * kApron, texels = side * job.lod;
    int x0 = job.x * kChunk - kApron, y0 = job.y * kChunk - kApron;
    int x1 = x0 + side, y1 = y0 + side;
    int cx0 = x0 < 0 ? 0 : x0, cy0 = y0 < 0 ? 0 : y0;
    int cx1 = x1 > kWorldWidth ? kWorldWidth : x1, cy1 = y1 > kWorldHeight ? kWorldHeight : y1;
    bool any = false;
    for (int y = cy0; y < cy1 && !any; ++y)
        for (int x = cx0; x < cx1 && !any; ++x) any = world[y][x] != 0;
    chunk->empty = !any;
    chunk->valid = true;
    if (!any) return;
    if (chunk->lod != job.lod) {
        free(chunk->pixels);
        chunk->pixels = malloc((size_t)texels * texels * sizeof(*chunk->pixels));
        chunk->lod = chunk->pixels ? job.lod : 0;
    }
    if (!chunk->pixels) {
        chunk->empty = true;
        return;
    }
    /* Enlarge a window of the world wide enough for exact edges. */
    int wx0 = x0 - kReach, wy0 = y0 - kReach, wx1 = x1 + kReach, wy1 = y1 + kReach;
    if (wx0 < 0) wx0 = 0;
    if (wy0 < 0) wy0 = 0;
    if (wx1 > kWorldWidth) wx1 = kWorldWidth;
    if (wy1 > kWorldHeight) wy1 = kWorldHeight;
    int width = wx1 - wx0, height = wy1 - wy0, stride = width * kScale;
    uint8_t *large = calloc((size_t)stride * height, kScale);
    uint8_t *block = calloc((size_t)side * kScale, (size_t)side * kScale);
    if (!large || !block) {
        free(large);
        free(block);
        chunk->empty = true;
        return;
    }
    KdcHdImage image = {&world[wy0][wx0], width, height, kWorldWidth, large, stride, ink_luma};
    bool sharp = KdcHdImageUpdate(&image, cx0 - wx0, cy0 - wy0, cx1 - wx0, cy1 - wy0) != 0;
    for (int y = cy0 * kScale; y < cy1 * kScale; ++y) {
        uint8_t *to = block + (size_t)(y - y0 * kScale) * side * kScale + (cx0 - x0) * kScale;
        if (sharp)
            memcpy(to, large + (size_t)(y - wy0 * kScale) * stride + (cx0 - wx0) * kScale,
                   (size_t)(cx1 - cx0) * kScale);
        else
            for (int x = 0; x < (cx1 - cx0) * kScale; ++x)
                to[x] = world[y / kScale][cx0 + x / kScale];
    }
    Reduce(block, side * kScale, kScale / job.lod, chunk->pixels, texels, texels, texels);
    free(large);
    free(block);
}

static int ViewLod(void)
{
    return view.zoom <= 1.001 ? 1 : view.zoom <= 2.001 ? 2 : 4;
}

static void ViewOrigin(double *left, double *top)
{
    /* Whole surface pixels keep the artwork still while panning. */
    *left = floor(view.u * view.zoom - view.width * 0.5) / view.zoom;
    *top = floor(view.v * view.zoom - view.height * 0.5) / view.zoom;
}

static void PrepareChunks(void)
{
    double left, top;
    ViewOrigin(&left, &top);
    int x0 = (int)floor(left / kChunk), y0 = (int)floor(top / kChunk);
    int x1 = (int)floor((left + view.width / view.zoom) / kChunk);
    int y1 = (int)floor((top + view.height / view.zoom) / kChunk);
    int lod = ViewLod();
    unsigned count = 0;
    ++chunk_clock;
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < kChunksY; ++y)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < kChunksX; ++x) {
            Chunk *chunk = &chunks[y][x];
            chunk->used = chunk_clock;
            if (chunk->valid && (chunk->empty || chunk->lod == lod)) continue;
            jobs[count++] = (ChunkJob){x, y, lod};
        }
    KdcParallelFor(count, BuildChunk, NULL);
    chunk_count = 0;
    for (int y = 0; y < kChunksY; ++y)
        for (int x = 0; x < kChunksX; ++x) chunk_count += chunks[y][x].pixels != NULL;
    if (chunk_count <= kChunkCache) return;
    for (int y = 0; y < kChunksY; ++y)
        for (int x = 0; x < kChunksX; ++x) {
            Chunk *chunk = &chunks[y][x];
            if (chunk->used == chunk_clock || !chunk->pixels) continue;
            free(chunk->pixels);
            *chunk = (Chunk){0};
        }
}

static uint32_t Lerp4(const uint32_t *p, int stride, unsigned fx, unsigned fy)
{
    /* The common flat interior needs no arithmetic. */
    uint32_t a = p[0], b = p[1], c = p[stride], d = p[stride + 1];
    if (a == b && a == c && a == d) return a;
    unsigned w3 = fx * fy >> 8, w1 = fx - w3, w2 = fy - w3, w0 = 256 - w1 - w2 - w3;
    uint32_t rb = ((a & 0xff00ff) * w0 + (b & 0xff00ff) * w1 + (c & 0xff00ff) * w2 +
                   (d & 0xff00ff) * w3) >> 8 & 0xff00ff;
    uint32_t ag = ((a >> 8 & 0xff00ff) * w0 + (b >> 8 & 0xff00ff) * w1 + (c >> 8 & 0xff00ff) * w2 +
                   (d >> 8 & 0xff00ff) * w3) & 0xff00ff00u;
    return rb | ag;
}

static uint32_t UnderPremultiplied(uint32_t under, uint32_t over)
{
    unsigned a = over >> 24;
    if (a >= 255) return over;
    if (!a) return under;
    unsigned keep = 256 - a;
    uint32_t rb = (under & 0xff00ff) * keep >> 8 & 0xff00ff;
    uint32_t g = (under & 0x00ff00) * keep >> 8 & 0x00ff00;
    return 0xff000000u | (rb + g + (over & 0xffffff));
}

/* Terrain at a world position, premultiplied. */
static uint32_t TerrainAt(double u, double v)
{
    if (u < 0 || v < 0 || u >= kWorldWidth || v >= kWorldHeight) return 0;
    const Chunk *chunk = &chunks[(int)v / kChunk][(int)u / kChunk];
    if (chunk->empty || !chunk->pixels) return 0;
    int side = (kChunk + 2 * kApron) * chunk->lod;
    double x = (u - (int)u / kChunk * kChunk + kApron) * chunk->lod - 0.5;
    double y = (v - (int)v / kChunk * kChunk + kApron) * chunk->lod - 0.5;
    return Lerp4(chunk->pixels + (size_t)(int)y * side + (int)x, side,
                 (unsigned)((x - (int)x) * 256), (unsigned)((y - (int)y) * 256));
}

/* ---- Object and cell pictures ------------------------------------------- */

static KdcImage pose_images[256];

/* Enlarge a sprite with the same edge-directed scaler as the game's HD mode. */
static uint32_t *EnlargePose(const uint32_t *pose, int width, int height)
{
    uint32_t colors[256] = {0};
    float luma[256] = {-1};
    unsigned count = 1;
    size_t area = (size_t)width * height;
    uint8_t *source = calloc(area, 1), *large = malloc(area * kScale * kScale);
    uint32_t *out = malloc(area * kScale * kScale * sizeof(*out));
    if (source && large && out) {
        for (size_t i = 0; i < area; ++i) {
            unsigned ink = 0;
            if (pose[i]) {
                for (ink = 1; ink < count && colors[ink] != pose[i]; ++ink) {}
                if (ink == count && count < 255) {
                    colors[count] = pose[i];
                    luma[count++] = (0.2126f * (pose[i] >> 16 & 255) + 0.7152f * (pose[i] >> 8 & 255) +
                                     0.0722f * (pose[i] & 255)) / 255;
                }
            }
            source[i] = (uint8_t)ink;
        }
        KdcXbrScale(source, width, height, luma, kScale, large);
        for (size_t i = 0; i < area * kScale * kScale; ++i) out[i] = colors[large[i]];
    } else {
        free(out);
        out = NULL;
    }
    free(source);
    free(large);
    return out;
}

const KdcImage *KdcEditorObjectImage(unsigned object)
{
    KdcImage *image = &pose_images[object & 255];
    if (image->levels[0]) return image;
    int width, height;
    const uint32_t *pose = KdcEditorObjectPose(object, &width, &height);
    if (!pose || !KdcImageInit(image, EnlargePose(pose, width, height),
                               width * kScale, height * kScale)) return NULL;
    bool floats = (object >= 0x50 && object <= 0x52) || (object >= 0xac && object <= 0xae);
    image->anchor_x = (float)(width / 2 * kScale);
    image->anchor_y = (float)((height - 4 + (floats ? 16 : 0)) * kScale);
    return image;
}

/* A cell alone, with its walls and whatever stands on it. The anchor is the
 * middle of its top surface; there are four image pixels per source pixel. */
const KdcImage *KdcEditorCellImage(KdcEditorCell cell)
{
    enum { ABOVE = 80, WIDTH = 64, HEIGHT = ABOVE + 8 * KDC_EDITOR_CELL_ROWS, CACHE = 256 };
    static struct { KdcEditorCell cell; KdcImage image; unsigned used; } cache[CACHE];
    static unsigned clock;
    if (!art_ready) return NULL;
    if (!world_ready) UpdateWorld();
    unsigned slot = 0;
    ++clock;
    for (unsigned i = 0; i < CACHE; ++i) {
        if (cache[i].used && !memcmp(&cache[i].cell, &cell, sizeof(cell))) {
            cache[i].used = clock;
            return &cache[i].image;
        }
        if (cache[i].used < cache[slot].used) slot = i;
    }
    int height = ABOVE + 8 * (8 + 2 * cell.height);
    static uint8_t native[HEIGHT][WIDTH];
    static uint8_t large[HEIGHT * kScale][WIDTH * kScale];
    memset(native, 0, sizeof(native));
    memset(large, 0, sizeof(large));
    KdcEditorTile tiles[KDC_EDITOR_CELL_ROWS][8];
    KdcEditorCellTiles(cell, tiles);
    for (int y = 0; y < 8 + 2 * cell.height; ++y)
        for (int x = 0; x < 8; ++x)
            DecodeTile(tiles[y][x], &native[ABOVE + 8 * y][8 * x], WIDTH);
    KdcHdImage image = {native[0], WIDTH, height, WIDTH, large[0], WIDTH * kScale, ink_luma};
    uint32_t *pixels = malloc((size_t)WIDTH * kScale * height * kScale * sizeof(*pixels));
    if (!pixels || !KdcHdImageUpdate(&image, 0, 0, WIDTH, height)) {
        free(pixels);
        return NULL;
    }
    for (int y = 0; y < height * kScale; ++y)
        for (int x = 0; x < WIDTH * kScale; ++x)
            pixels[(size_t)y * WIDTH * kScale + x] = ink_colors[large[y][x]];
    const KdcImage *pose = KdcEditorObjectImage(cell.object);
    if (pose) {
        int left = WIDTH / 2 * kScale - (int)pose->anchor_x;
        int top = (ABOVE + 16) * kScale - (int)pose->anchor_y;
        for (int y = 0; y < pose->height; ++y)
            for (int x = 0; x < pose->width; ++x) {
                uint32_t ink = pose->levels[0][(size_t)y * pose->width + x];
                if (ink && left + x >= 0 && left + x < WIDTH * kScale &&
                    top + y >= 0 && top + y < height * kScale)
                    pixels[(size_t)(top + y) * WIDTH * kScale + left + x] = ink;
            }
    }
    /* Trim to the visible part so a palette can fit it neatly. */
    int x0 = WIDTH * kScale, x1 = 0, y0 = height * kScale, y1 = 0;
    for (int y = 0; y < height * kScale; ++y)
        for (int x = 0; x < WIDTH * kScale; ++x)
            if (pixels[(size_t)y * WIDTH * kScale + x]) {
                if (x < x0) x0 = x;
                if (x >= x1) x1 = x + 1;
                if (y < y0) y0 = y;
                if (y >= y1) y1 = y + 1;
            }
    if (x1 <= x0) x0 = y0 = 0, x1 = y1 = 1;
    for (int y = y0; y < y1; ++y)
        memmove(pixels + (size_t)(y - y0) * (x1 - x0),
                pixels + (size_t)y * WIDTH * kScale + x0, (size_t)(x1 - x0) * sizeof(*pixels));
    KdcImageFree(&cache[slot].image);
    cache[slot].used = 0;
    if (!KdcImageInit(&cache[slot].image, pixels, x1 - x0, y1 - y0)) return NULL;
    cache[slot].image.anchor_x = (float)(WIDTH / 2 * kScale - x0);
    cache[slot].image.anchor_y = (float)((ABOVE + 16) * kScale - y0);
    cache[slot].cell = cell;
    cache[slot].used = clock;
    return &cache[slot].image;
}

/* ---- Camera -------------------------------------------------------------- */

static double ClampValue(double v, double low, double high)
{
    return v < low ? low : v > high ? high : v;
}

static void SetCamera(double u, double v, double zoom)
{
    zoom = ClampValue(zoom, KDC_EDITOR_ZOOM_MIN, KDC_EDITOR_ZOOM_MAX);
    u = ClampValue(u, 0, kWorldWidth);
    v = ClampValue(v, 0, kWorldHeight);
    if (u == view.u && v == view.v && zoom == view.zoom) return;
    view.u = u;
    view.v = v;
    view.zoom = zoom;
    ++view.stamp;
}

void KdcEditorViewResize(int width, int height)
{
    if (width == view.width && height == view.height) return;
    view.width = width;
    view.height = height;
    ++view.stamp;
}

void KdcEditorViewPan(double dx, double dy)
{
    SetCamera(view.u - dx / view.zoom, view.v - dy / view.zoom, view.zoom);
}

void KdcEditorViewZoom(double factor, double x, double y)
{
    double zoom = ClampValue(view.zoom * factor, KDC_EDITOR_ZOOM_MIN, KDC_EDITOR_ZOOM_MAX);
    double dx = x - view.width * 0.5, dy = y - view.height * 0.5;
    SetCamera(view.u + dx / view.zoom - dx / zoom, view.v + dy / view.zoom - dy / zoom, zoom);
}

double KdcEditorViewScale(void) { return view.zoom; }
unsigned KdcEditorViewStamp(void) { return view.stamp; }

void KdcEditorViewFit(double left, double top, double right, double bottom)
{
    int x0, y0, width, height;
    KdcEditorCropOrigin(&x0, &y0);
    KdcEditorDimensions(&width, &height);
    double u0 = kWorldWidth, u1 = 0, v0 = kWorldHeight, v1 = 0;
    bool any = false;
    for (int y = y0; y < y0 + height; ++y)
        for (int x = x0; x < x0 + width; ++x) {
            if (!kdc_editor.cells[y][x].terrain) continue;
            int u, v;
            KdcEditorPreviewCenter(x, y, &u, &v);
            if (u - 32 < u0) u0 = u - 32;
            if (u + 32 > u1) u1 = u + 32;
            if (v - 16 < v0) v0 = v - 16;
            if (v + 32 > v1) v1 = v + 32;
            any = true;
        }
    if (!any) {
        int u, v;
        KdcEditorPreviewCenter(kdc_editor.x, kdc_editor.y, &u, &v);
        u0 = u - 384, u1 = u + 384, v0 = v - 192, v1 = v + 192;
    }
    double zoom = fmin((right - left) / (u1 - u0), (bottom - top) / (v1 - v0)) * 0.94;
    zoom = ClampValue(zoom, KDC_EDITOR_ZOOM_MIN, 3);
    SetCamera((u0 + u1) * 0.5 + (view.width * 0.5 - (left + right) * 0.5) / zoom,
              (v0 + v1) * 0.5 + (view.height * 0.5 - (top + bottom) * 0.5) / zoom, zoom);
}

void KdcEditorViewCellPoint(int x, int y, double *px, double *py)
{
    int u, v;
    double left, top;
    ViewOrigin(&left, &top);
    KdcEditorPreviewCenter(x, y, &u, &v);
    *px = (u - left) * view.zoom;
    *py = (v - top) * view.zoom;
}

bool KdcEditorViewKeep(int x, int y, double left, double top, double right, double bottom)
{
    double px, py, dx = 0, dy = 0;
    KdcEditorViewCellPoint(x, y, &px, &py);
    if (px < left) dx = left - px;
    if (px > right) dx = right - px;
    if (py < top) dy = top - py;
    if (py > bottom) dy = bottom - py;
    if (!dx && !dy) return false;
    /* Glide rather than jump, finishing exactly. */
    dx = fabs(dx) < 2 ? dx : dx * 0.25;
    dy = fabs(dy) < 2 ? dy : dy * 0.25;
    KdcEditorViewPan(dx, dy);
    return true;
}

bool KdcEditorViewCellAt(double px, double py, int *cell_x, int *cell_y)
{
    double left, top;
    ViewOrigin(&left, &top);
    double u = left + px / view.zoom, v = top + py / view.zoom;
    /* Nearest cell first: its top surface, then the walls below it. */
    for (int depth = 2 * KDC_EDITOR_SIZE - 1; depth > 0; --depth) {
        int diagonal = depth - KDC_EDITOR_SIZE; /* x - y */
        int guess = (int)floor((u / 32 - 1 + diagonal) * 0.5);
        for (int x = guess; x <= guess + 1; ++x) {
            int y = x - diagonal;
            if (x < 0 || x >= KDC_EDITOR_SIZE || y < 0 || y >= KDC_EDITOR_SIZE) continue;
            KdcEditorCell cell = kdc_editor.cells[y][x];
            if (!cell.terrain) continue;
            int cu, cv;
            KdcEditorPreviewCenter(x, y, &cu, &cv);
            double half = 16 - fabs(u - cu) * 0.5;
            if (half < 0 || v < cv - half || v > cv + half + 16 * cell.height) continue;
            *cell_x = x;
            *cell_y = y;
            return true;
        }
    }
    double sum = u / 32, difference = v / 16 - KDC_EDITOR_MAX_HEIGHT - KDC_EDITOR_SIZE - 1;
    int x = (int)floor((sum + difference) * 0.5), y = (int)floor((sum - difference) * 0.5);
    if (x < 0 || x >= KDC_EDITOR_SIZE || y < 0 || y >= KDC_EDITOR_SIZE ||
        kdc_editor.cells[y][x].terrain) return false;
    *cell_x = x;
    *cell_y = y;
    return true;
}

/* ---- Composition --------------------------------------------------------- */

enum { kBandRows = 32 };
typedef struct {
    const KdcCanvas *canvas;
    double left, top;
} Scene;

static void DrawBackdropRow(const Scene *scene, int py)
{
    uint32_t *row = scene->canvas->pixels + (size_t)py * scene->canvas->stride;
    double step = 1 / view.zoom, v = scene->top + (py + 0.5) * step;
    int sky_x = (int)floor(view.u * 1.5), sky_y = (int)floor(view.v * 1.5);
    const uint32_t *source = sky ? sky + (size_t)((py + sky_y) & 1023) * 1024 : NULL;
    /* Board coordinates are linear across a row. */
    double plane = v / 16 - KDC_EDITOR_MAX_HEIGHT - KDC_EDITOR_SIZE - 1;
    double bx = (scene->left / 32 + 0.5 * step / 32 + plane) * 0.5;
    double by = (scene->left / 32 + 0.5 * step / 32 - plane) * 0.5;
    double advance = step / 64;
    float per_pixel = (float)(view.zoom / 0.034938562); /* cell units to surface pixels */
    int chunk_y = v >= 0 && v < kWorldHeight ? (int)v / kChunk : -1;
    int x = 0;
    while (x < view.width) {
        double u = scene->left + (x + 0.5) * step;
        int chunk_x = u >= 0 && u < kWorldWidth ? (int)u / kChunk : -1;
        int end = view.width;
        if (u < 0) end = (int)ceil(-scene->left / step - 0.5);
        else if (chunk_x >= 0) end = (int)ceil(((chunk_x + 1) * kChunk - scene->left) / step - 0.5);
        if (end <= x) end = x + 1;
        if (end > view.width) end = view.width;
        const Chunk *chunk = chunk_x >= 0 && chunk_y >= 0 ? &chunks[chunk_y][chunk_x] : NULL;
        bool art = chunk && !chunk->empty && chunk->pixels;
        const uint32_t *texels = NULL;
        int side = 0;
        unsigned fy = 0;
        uint32_t tx = 0, tstep = 0;
        if (art) {
            side = (kChunk + 2 * kApron) * chunk->lod;
            double ty = (v - chunk_y * kChunk + kApron) * chunk->lod - 0.5;
            texels = chunk->pixels + (size_t)(int)ty * side;
            fy = (unsigned)((ty - (int)ty) * 256 + 0.5);
            tx = (uint32_t)(((u - chunk_x * kChunk + kApron) * chunk->lod - 0.5) * 65536 + 128);
            tstep = (uint32_t)(step * chunk->lod * 65536 + 0.5);
        }
        for (; x < end; ++x, tx += tstep) {
            uint32_t over = art ? Lerp4(texels + (tx >> 16), side, tx >> 8 & 255, fy) : 0;
            if (over >> 24 == 255) {
                row[x] = over;
                continue;
            }
            uint32_t color = source ? source[(x + sky_x) & 1023] : 0xff8090c8;
            float cx = (float)(bx + advance * x), cy = (float)(by + advance * x);
            if (cx >= 0 && cy >= 0 && cx < KDC_EDITOR_SIZE && cy < KDC_EDITOR_SIZE) {
                float fx = cx - (float)(int)cx, fz = cy - (float)(int)cy;
                if (fx > 0.5f) fx = 1 - fx;
                if (fz > 0.5f) fz = 1 - fz;
                float d = (fx < fz ? fx : fz) * per_pixel;
                unsigned light = d < 0.75f ? 118 : d < 1.75f ? 46 + (unsigned)((1.75f - d) * 72) : 46;
                if (((int)cx + (int)cy) & 1 && light == 46) light = 30;
                uint32_t rb = color & 0xff00ff, g = color & 0xff00;
                rb += (0xff00ff - rb) * light >> 8 & 0xff00ff;
                g += (0xff00 - g) * light >> 8 & 0xff00;
                color = 0xff000000u | rb | g;
            }
            row[x] = UnderPremultiplied(color, over);
        }
    }
}

/* Put terrain nearer than `depth` back over an object just drawn. */
static void Cover(const Scene *scene, const KdcCanvas *band, double x0, double y0,
                  double x1, double y1, int depth)
{
    int left = (int)ClampValue(floor(x0), 0, view.width), right = (int)ClampValue(ceil(x1), 0, view.width);
    int top = (int)ClampValue(floor(y0), band->clip_y0, band->clip_y1);
    int bottom = (int)ClampValue(ceil(y1), band->clip_y0, band->clip_y1);
    for (int y = top; y < bottom; ++y) {
        double v = scene->top + (y + 0.5) / view.zoom;
        uint32_t *row = band->pixels + (size_t)y * band->stride;
        for (int x = left; x < right; ++x) {
            double u = scene->left + (x + 0.5) / view.zoom;
            if (KdcEditorPreviewDepth((int)u, (int)v) > depth)
                row[x] = UnderPremultiplied(row[x], TerrainAt(u, v));
        }
    }
}

static void DrawObjects(const Scene *scene, KdcCanvas *band)
{
    static const int dx[] = {-2, 2, 2, -2}, dy[] = {1, 1, -1, -1};
    double zoom = view.zoom;
    KdcCanvas flat = *band;
    flat.aspect = 1; /* the artwork keeps the console's pixel shape */
    for (int depth = 1; depth < 2 * KDC_EDITOR_SIZE; ++depth)
        for (int x = 0; x < KDC_EDITOR_SIZE; ++x) {
            int y = x + KDC_EDITOR_SIZE - depth;
            if (y < 0 || y >= KDC_EDITOR_SIZE) continue;
            KdcEditorCell cell = kdc_editor.cells[y][x];
            if (!cell.terrain || !cell.object) continue;
            int u, v;
            KdcEditorPreviewCenter(x, y, &u, &v);
            double px = (u - scene->left) * zoom, py = (v - scene->top) * zoom;
            if (px < -40 * zoom || px > view.width + 40 * zoom ||
                py < band->clip_y0 - 20 * zoom || py > band->clip_y1 + 90 * zoom) continue;
            unsigned edges = KdcEditorGordoEdges(cell.object);
            if (cell.object >= 0x98 && edges) {
                for (int pass = 0; pass < 2; ++pass)
                    for (int dir = 0; dir < 4; ++dir)
                        if (edges & 1u << dir)
                            KdcCanvasLine(&flat, (float)px, (float)py, (float)(px + 8 * dx[dir] * zoom),
                                          (float)(py + 8 * dy[dir] * zoom),
                                          (float)((pass ? 2 : 4) * zoom), pass ? 0xffffc2d2 : 0xff47275c);
                Cover(scene, band, px - 18 * zoom, py - 10 * zoom, px + 18 * zoom, py + 10 * zoom, depth);
            }
            const KdcImage *image = &pose_images[cell.object];
            if (!image->levels[0]) continue;
            KdcCanvasImage(&flat, image, (float)px, (float)py, (float)(zoom / kScale),
                           (float)(zoom / kScale), 1);
            double left = px - image->anchor_x * zoom / kScale, top = py - image->anchor_y * zoom / kScale;
            Cover(scene, band, left, top, left + image->width * zoom / kScale,
                  top + image->height * zoom / kScale, depth);
        }
}

static void DrawBand(void *context, unsigned index)
{
    const Scene *scene = context;
    KdcCanvas band = *scene->canvas;
    band.clip_y0 = (int)index * kBandRows;
    band.clip_y1 = band.clip_y0 + kBandRows;
    if (band.clip_y1 > band.height) band.clip_y1 = band.height;
    for (int y = band.clip_y0; y < band.clip_y1; ++y) DrawBackdropRow(scene, y);
    DrawObjects(scene, &band);
}

bool KdcEditorDrawCourse(KdcCanvas *canvas, const uint8_t *rom, size_t rom_size)
{
    if (!KdcEditorPrepareCourseArt(rom, rom_size)) return false;
    UpdateWorld();
    PrepareChunks();
    for (int y = 0; y < KDC_EDITOR_SIZE; ++y)
        for (int x = 0; x < KDC_EDITOR_SIZE; ++x)
            if (kdc_editor.cells[y][x].object) (void)KdcEditorObjectImage(kdc_editor.cells[y][x].object);
    Scene scene = {.canvas = canvas};
    ViewOrigin(&scene.left, &scene.top);
    KdcParallelFor((unsigned)((canvas->height + kBandRows - 1) / kBandRows), DrawBand, &scene);
    return true;
}
