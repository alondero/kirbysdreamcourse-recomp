#include "editor_view.h"
#include "hole_editor.h"
#include "course_pack.h"
#include "course_terrain.h"
#include "course_view.h"
#include "snes/ppu.h"
#include <string.h>

/* Course 1-1's decompressed BG characters, clean scenery map and palette.
 * The preview owns its inputs to the course renderer so incomplete drafts
 * can be drawn while the guest is still in the title menu. */
static uint16_t chars[0x6000], palette[128];
static uint8_t map[0x20000], tile_depth[0x3400];
static uint32_t poses[3][24 * 24];
static uint32_t frame[224][kPpuBufWidth];

static bool LoadStream(const uint8_t *rom, size_t offset, uint8_t *dst, size_t size)
{
    size_t written;
    return KdcHalDecompress(rom + offset, 0x100000 - offset, dst, size,
                            &written, NULL) && written == size;
}

static bool PrepareArt(const uint8_t *rom)
{
    uint8_t bytes[sizeof(chars)] = {0};
    if (!LoadStream(rom, 0x81e9e, bytes, 0x2000) ||
        !LoadStream(rom, 0x5dab1, bytes + 0x2000, 0x4a00) ||
        !LoadStream(rom, 0x87bbc, bytes + 0x8000, 0xd00) ||
        !LoadStream(rom, 0x90000, map + 0xdadc, 0x800)) return false;
    for (unsigned i = 0; i < sizeof(chars)/sizeof(*chars); ++i)
        chars[i] = KdcReadWord(bytes, 2*i);
    for (unsigned i = 0; i < 128; ++i)
        palette[i] = KdcReadWord(rom, 0xc4000 + 2*i);
    for (unsigned i = 0; i < 16; ++i) {
        palette[i] = KdcReadWord(rom, 0xc4290 + 2*i);
        palette[16+i] = KdcReadWord(rom, 0xc4e40 + 2*i);
        palette[112+i] = KdcReadWord(rom, 0xc5fac + 2*i);
    }
    return true;
}

static uint32_t Color(unsigned rgb)
{
    unsigned r = rgb & 31, g = rgb >> 5 & 31, b = rgb >> 10 & 31;
    return 0xff000000u | (r << 3 | r >> 2) << 16 |
        (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

static void DecodePose(const uint8_t *rom, int pose, unsigned art, unsigned pal)
{
    /* Enemy DMA strips arrange the bottom-left pair before the middle row. */
    static const int enemy_tiles[] = {0,1,2,5,6,7,3,4,8};
    for (int j = 0; j < 24; ++j) {
        for (int i = 0; i < 24; ++i) {
            int tile = j/8 * 3 + i/8;
            const uint8_t *p = rom + art + 32*(pose == 0 ? tile : enemy_tiles[tile]) + 2*(j%8);
            int bit = 7 - i%8;
            unsigned ink = ((p[0] >> bit) & 1) | (((p[1] >> bit) & 1) << 1) |
                (((p[16] >> bit) & 1) << 2) | (((p[17] >> bit) & 1) << 3);
            if (ink) poses[pose][24*j+i] = Color(KdcReadWord(rom, pal + 2*ink));
        }
    }
}

const uint32_t *KdcEditorToolPose(int tool)
{
    return tool >= EDIT_TEE && tool <= EDIT_ROCKY ? poses[tool - EDIT_TEE] : NULL;
}

static void DrawObject(int id, int x, int y, int width, int left, int top, int depth,
                       const KdcTerrain *land)
{
    int pose;
    switch (id) {
    case 12: pose = 0; break;
    case 64: pose = 1; break;
    case 65: pose = 2; break;
    default: return;
    }
    for (int j = 0; j < 24; ++j) {
        int py = y - 20 + j;
        if (py < 0 || py >= 224) continue;
        for (int i = 0; i < 24; ++i) {
            int px = x - 12 + i;
            uint32_t color = poses[pose][24*j+i];
            if (!color || px < 0 || px >= width) continue;
            int u = px + left, v = py + top;
            int tx = u - land->left, ty = v - land->top;
            if (u >= 0 && u < 64*KDC_EDITOR_SIZE && v >= 0 &&
                tx >= 0 && tx < land->width && ty >= 0 && ty < land->height &&
                land->native[ty*land->width + tx] &&
                tile_depth[(v/8)*(8*KDC_EDITOR_SIZE) + u/8] > depth) continue;
            frame[py][px] = color;
        }
    }
}

static int Pan(int distance, int margin)
{
    if (distance > margin) return distance - margin;
    if (distance < -margin) return distance + margin;
    return 0;
}

static bool Compose(int width)
{
    int peak = KdcEditorPeak(), u, v;
    KdcEditorCenter(kdc_editor.x, kdc_editor.y, peak, &u, &v);
    int mid_x = 32*KDC_EDITOR_SIZE, mid_y = 16*(peak + KDC_EDITOR_SIZE + 1);
    int left = mid_x + Pan(u - mid_x, width/4) - width/2;
    int top = mid_y + Pan(v - mid_y, 44) - 112;
    KdcEditorLoadMap(map, true, tile_depth);
    const KdcTerrain *land = KdcTerrainFromTiles(chars, palette, map, false);
    if (!land) return false;
    const KdcScenery *sky = KdcSceneryFromTiles(chars, palette, map, false);
    for (int y = 0; y < 224; ++y) {
        int ty = top + y - land->top;
        for (int x = 0; x < width; ++x) {
            int tx = left + x - land->left;
            unsigned ink = 0;
            if (tx >= 0 && tx < land->width && ty >= 0 && ty < land->height)
                ink = land->native[ty * land->width + tx];
            unsigned bg = sky->native[((y + top/2) & 255)*256 + ((x + left/2) & 255)];
            frame[y][x] = ink ? land->colors[ink] : bg ? sky->colors[bg] : Color(palette[0]);
        }
    }
    for (int x = 0; x < KDC_EDITOR_SIZE; ++x)
        for (int y = KDC_EDITOR_SIZE-1; y >= 0; --y) {
            int ox, oy;
            KdcEditorCenter(x, y, peak, &ox, &oy);
            DrawObject(kdc_editor.cells[y][x].object, ox-left, oy-top, width,
                       left, top, KDC_EDITOR_SIZE+x-y, land);
        }
    /* A two-tone outline remains visible over both the sky and raised land. */
    for (int dx = -31; dx <= 31; ++dx) {
        int dy = (32 - (dx < 0 ? -dx : dx))/2;
        int px = u-left+dx, py = v-top;
        frame[py-dy-1][px] = frame[py+dy+1][px] = 0xff342344;
        frame[py-dy][px] = frame[py+dy][px] = 0xffffed82;
    }
    return true;
}

void KdcEditorDrawCourse(uint32_t *dst, int stride, int width, int height,
                         int scale, const uint8_t *rom, size_t rom_size)
{
    static bool ready;
    static KdcHoleEditor previous;
    static int last_width;
    if (!rom || rom_size != 0x100000 || width < 256 || width > kPpuBufWidth || height < 224) return;
    if (!ready) {
        if (!PrepareArt(rom)) return;
        DecodePose(rom, 0, 0x6e26c, 0xc4100);
        DecodePose(rom, 1, 0xa1200, 0xc41a0);
        DecodePose(rom, 2, 0xa0b40, 0xc4942);
        ready = true;
    }
    if (last_width != width || previous.x != kdc_editor.x || previous.y != kdc_editor.y ||
        memcmp(previous.cells, kdc_editor.cells, sizeof(previous.cells))) {
        if (!Compose(width)) return;
        previous = kdc_editor;
        last_width = width;
    }
    for (int y = 0; y < height; ++y) {
        uint32_t *row = dst + (size_t)y * scale * stride;
        const uint32_t *source = frame[y < 224 ? y : 223];
        if (scale == 1) memcpy(row, source, width*sizeof(*row));
        else {
            for (int x = 0; x < width*scale; ++x) row[x] = source[x/scale];
            for (int i = 1; i < scale; ++i) memcpy(row + i*stride, row, width*scale*sizeof(*row));
        }
    }
}
