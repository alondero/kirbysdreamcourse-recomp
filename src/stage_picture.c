/* See stage_picture.h. */
#include "stage_picture.h"

#include "hd_pack.h"
#include "hd_scaler.h"
#include "snes/ppu.h"

#include <stdlib.h>
#include <string.h>

enum { SCALE = 4, KEPT = 192, MARGIN = 2, WIDEST = 192, COLORS = 256 };

typedef struct { uint32_t key; unsigned used; KdcImage image; } Kept;
static Kept kept[KEPT];
static unsigned frame = 1;

void KdcStagePicturesFrame(void) { ++frame; }

static const uint8_t kSizes[8][2] = {{8, 16}, {8, 32}, {8, 64}, {16, 32}, {16, 64}, {32, 64}, {16, 32}, {16, 32}};

static uint32_t Mixed(uint32_t hash, uint32_t word)
{
    hash = (hash ^ word) * 0x01000193u;
    return hash ^ hash >> 15;
}

static unsigned TileAt(const Ppu *ppu, unsigned attributes, int column, int row)
{
    const unsigned base = attributes & 0x100 ? PPU_objTileAdr2(ppu) : PPU_objTileAdr1(ppu);
    const unsigned tile = ((((attributes & 0xff) >> 4) + (unsigned)row) << 4 | (((attributes & 15) + (unsigned)column) & 15)) & 0xff;
    return (base + tile * 16) & 0x7fff;
}

void KdcStageTiles(const Ppu *ppu, unsigned tile, uint16_t *out, unsigned words)
{
    const uint16_t *vram = PpuRenderVram(ppu);
    const unsigned at = TileAt(ppu, tile, 0, 0);
    for (unsigned i = 0; i < words; ++i) out[i] = vram[(at + i) & 0x7fff];
}

static uint32_t Opaque(uint16_t c)
{
    const unsigned r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
    return 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

static uint32_t Premultiplied(uint32_t c)
{
    const unsigned a = c >> 24;
    uint32_t out = a << 24;
    for (unsigned shift = 0; shift < 24; shift += 8) out |= ((c >> shift & 255) * a + 127) / 255 << shift;
    return out;
}

/* One character of the interface pack, if it has it: over what lies there already. */
static bool FromPack(const Ppu *ppu, unsigned address, const uint16_t *colors, uint32_t *to, int stride, bool flip_x, bool flip_y)
{
    static uint32_t pixels[64 * SCALE * SCALE];
    PpuHdTileQuery q;
    memset(&q, 0, sizeof(q));
    for (unsigned i = 0; i < 16; ++i) q.words[i] = PpuRenderVram(ppu)[(address + i) & 0x7fff];
    for (unsigned i = 1; i < 16; ++i) q.colors[i] = colors[i];
    q.address = (uint16_t)address;
    q.bpp = 4;
    q.layer = 4;
    q.scale = SCALE;
    if (!KdcHdPackTile(&q, pixels)) return false;
    enum { SIDE = 8 * SCALE };
    for (int y = 0; y < SIDE; ++y)
        for (int x = 0; x < SIDE; ++x) {
            const uint32_t c = Premultiplied(pixels[(flip_y ? SIDE - 1 - y : y) * SIDE + (flip_x ? SIDE - 1 - x : x)]);
            uint32_t *under = &to[y * stride + x];
            const unsigned rest = 255 - (c >> 24);
            uint32_t out = 0;
            for (unsigned shift = 0; shift < 32; shift += 8) out |= ((c >> shift & 255) + ((*under >> shift & 255) * rest + 127) / 255) << shift;
            *under = out;
        }
    return true;
}

uint32_t KdcStagePictureOf(const Ppu *ppu, const uint16_t palette[256], const KdcStagePieces *pieces, int ax, int ay)
{
    const uint8_t *sizes = kSizes[PPU_objSize(ppu)];
    const uint16_t *vram = PpuRenderVram(ppu);
    int x0 = 1 << 20, y0 = x0, x1 = -x0, y1 = -x0;
    const uint64_t revision = KdcHdPackAvailable() ? KdcHdPackRevision() + 1 : 0;
    uint32_t key = Mixed(0x811c9dc5u, (uint32_t)revision);
    for (unsigned i = 0; i < pieces->count; ++i) {
        const KdcScenePiece *p = &pieces->piece[i];
        const int size = sizes[p->large];
        if (p->x < x0) x0 = p->x;
        if (p->y < y0) y0 = p->y;
        if (p->x + size > x1) x1 = p->x + size;
        if (p->y + size > y1) y1 = p->y + size;
        key = Mixed(key, (uint32_t)(uint16_t)(p->x - ax) << 16 | (uint16_t)(p->y - ay));
        key = Mixed(key, (uint32_t)p->attributes << 1 | p->large);
        for (int row = 0; row < size / 8; ++row)
            for (int column = 0; column < size / 8; ++column) {
                const unsigned at = TileAt(ppu, p->attributes, column, row);
                for (unsigned k = 0; k < 16; k += 2) key = Mixed(key, vram[(at + k) & 0x7fff] | (uint32_t)vram[(at + k + 1) & 0x7fff] << 16);
            }
        for (unsigned k = 0; k < 16; k += 2) {
            const unsigned row = 0x80 + 16 * (p->attributes >> 9 & 7);
            key = Mixed(key, palette[row + k] | (uint32_t)palette[row + k + 1] << 16);
        }
    }
    const int width = x1 - x0 + 2 * MARGIN, height = y1 - y0 + 2 * MARGIN;
    if (!pieces->count || width > WIDEST || height > WIDEST) return 0;
    if (!key) key = 1;
    Kept *slot = &kept[0];
    for (unsigned i = 0; i < KEPT; ++i) {
        if (kept[i].key == key) { kept[i].used = frame; return key; }
        if (kept[i].used < slot->used) slot = &kept[i];
    }
    /* The last two frames may still show it. An empty one can be taken at any time. */
    if (slot->key && slot->used + 2 >= frame) return 0;
    static uint8_t indices[WIDEST * WIDEST], large[WIDEST * WIDEST * SCALE * SCALE];
    float luma[COLORS] = {-1};
    memset(indices, 0, (size_t)width * (size_t)height);
    /* Sprite palettes only: sixteen colors of each, the first transparent. */
    for (unsigned i = 1; i < 128; ++i) luma[i] = KdcXbrLuma555(palette[0x80 + i]);
    for (unsigned i = pieces->count; i--;) {
        const KdcScenePiece *p = &pieces->piece[i];
        const int size = sizes[p->large];
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                const int sx = p->attributes & 0x4000 ? size - 1 - x : x, sy = p->attributes & 0x8000 ? size - 1 - y : y;
                const unsigned at = TileAt(ppu, p->attributes, sx >> 3, sy >> 3) + (unsigned)(sy & 7), bit = 7 - (unsigned)(sx & 7);
                const unsigned low = vram[at & 0x7fff], high = vram[(at + 8) & 0x7fff];
                const unsigned c = (low >> bit & 1) | (low >> (bit + 8) & 1) << 1 | (high >> bit & 1) << 2 | (high >> (bit + 8) & 1) << 3;
                if (c) indices[(p->y - y0 + MARGIN + y) * width + p->x - x0 + MARGIN + x] = (uint8_t)((p->attributes >> 9 & 7) << 4 | c);
            }
    }
    KdcXbrScale(indices, width, height, luma, SCALE, large);
    const int wide = width * SCALE, high = height * SCALE;
    uint32_t *pixels = malloc((size_t)wide * (size_t)high * sizeof(*pixels));
    if (!pixels) return 0;
    for (int i = 0; i < wide * high; ++i) pixels[i] = large[i] ? Opaque(palette[0x80 + large[i]]) : 0;
    if (revision) {
        /* All of it from the pack, or none: characters of both kinds do not join. */
        uint32_t *drawn = calloc((size_t)wide * (size_t)high, sizeof(*drawn));
        bool all = drawn != NULL;
        for (unsigned i = pieces->count; i-- && all;) {
            const KdcScenePiece *p = &pieces->piece[i];
            const int cells = sizes[p->large] / 8;
            const bool flip_x = p->attributes & 0x4000, flip_y = p->attributes & 0x8000;
            for (int row = 0; row < cells && all; ++row)
                for (int column = 0; column < cells && all; ++column) {
                    const int to_x = (p->x - x0 + MARGIN + 8 * (flip_x ? cells - 1 - column : column)) * SCALE;
                    const int to_y = (p->y - y0 + MARGIN + 8 * (flip_y ? cells - 1 - row : row)) * SCALE;
                    const unsigned at = TileAt(ppu, p->attributes, column, row);
                    bool empty = true;
                    for (unsigned k = 0; k < 16 && empty; ++k) empty = !vram[(at + k) & 0x7fff];
                    all = empty || FromPack(ppu, at, &palette[0x80 + 16 * (p->attributes >> 9 & 7)], drawn + to_y * wide + to_x, wide, flip_x, flip_y);
                }
        }
        if (all) { free(pixels); pixels = drawn; } else free(drawn);
    }
    if (slot->key) KdcImageFree(&slot->image);
    slot->key = 0;
    slot->used = 0;
    if (!KdcImageInit(&slot->image, pixels, wide, high)) return 0;
    slot->image.anchor_x = (float)((ax - x0 + MARGIN) * SCALE);
    slot->image.anchor_y = (float)((ay - y0 + MARGIN) * SCALE);
    slot->key = key;
    slot->used = frame;
    return key;
}

const KdcImage *KdcStagePictureImage(uint32_t picture)
{
    for (unsigned i = 0; picture && i < KEPT; ++i) if (kept[i].key == picture) return &kept[i].image;
    return NULL;
}
