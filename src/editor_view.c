#include "editor_view.h"
#include "editor_map.h"
#include "hole_editor.h"
#include "course_pack.h"
#include "course_terrain.h"
#include "course_view.h"
#include "snes/ppu.h"
#include <string.h>

/* Course 1-1's decompressed BG characters, clean scenery map and palette.
 * The preview owns its inputs to the course renderer so incomplete drafts
 * can be drawn while the guest is still in the title menu. */
static uint16_t chars[0x6000], palette[128], terrain_palette[128];
static uint8_t map[0x20000];
static uint32_t frame[224][kPpuBufWidth];

static bool LoadStream(const uint8_t *rom, size_t offset, uint8_t *dst, size_t size)
{
    size_t written;
    return KdcHalDecompress(rom + offset, 0x100000 - offset, dst, size,
                            &written, NULL) && written == size;
}

static bool LoadArt(const uint8_t *rom)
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
    /* Preview water in spare slots so an incomplete draft can display both
     * water and belts. The guest loads water over the belt art during play. */
    for (unsigned i = 0; i < KDC_WATER_CHARS*16; ++i)
        chars[KDC_EDITOR_WATER_CHAR*16+i] = KdcReadWord(rom, 0x8ed29 + 2*i);
    memcpy(terrain_palette, palette, sizeof(palette));
    uint16_t *water = terrain_palette + KDC_EDITOR_WATER_PALETTE*16;
    memcpy(water, palette+64, 16*sizeof(*water));
    for (unsigned i = 0; i < 7; ++i) water[1+i] = KdcReadWord(rom, 0xc6030 + 2*i);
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


static unsigned TerrainInk(const KdcTerrain *land, int u, int v)
{
    if (!land) return 0;
    int x = u - land->left, y = v - land->top;
    if (x < 0 || x >= land->width || y < 0 || y >= land->height) return 0;
    return land->native[y*land->width + x];
}

typedef struct {
    const KdcTerrain *land;
    int width, left, top;
} Viewport;

static void DrawSprite(Viewport view, unsigned id, int x, int y, int depth)
{
    int width, height;
    const uint32_t *pose = KdcEditorObjectPose(id, &width, &height);
    if (!pose) return;
    int left = x - width/2, top = y - height + 4;
    if (id >= 0x50 && id <= 0x52) top -= 16;
    if (id >= 0xac && id <= 0xae) top -= 16;
    if (left >= view.width || left+width <= 0 || top >= 224 || top+height <= 0) return;
    for (int j = 0; j < height; ++j) {
        int py = top + j;
        if (py < 0 || py >= 224) continue;
        for (int i = 0; i < width; ++i) {
            int px = left + i;
            uint32_t color = pose[width*j+i];
            if (!color || px < 0 || px >= view.width) continue;
            int u = px + view.left, v = py + view.top;
            if (KdcEditorPreviewDepth(u, v) > depth && TerrainInk(view.land, u, v)) continue;
            frame[py][px] = color;
        }
    }
}

static void Mark(Viewport view, int x, int y, uint32_t color)
{
    if (x >= 0 && x < view.width && y >= 0 && y < 224) frame[y][x] = color;
}

static void Diamond(Viewport view, int x, int y, bool selected)
{
    if (x < -32 || x >= view.width+32 || y < -16 || y >= 240) return;
    for (int dx = -31; dx <= 31; ++dx) {
        int dy = (32 - (dx < 0 ? -dx : dx))/2;
        if (selected) {
            Mark(view, x+dx, y-dy-1, 0xff342344);
            Mark(view, x+dx, y+dy+1, 0xff342344);
            Mark(view, x+dx, y-dy, 0xffffed82);
            Mark(view, x+dx, y+dy, 0xffffed82);
        } else if (dx % 4 == 0) {
            if (!TerrainInk(view.land, x+dx+view.left, y-dy+view.top))
                Mark(view, x+dx, y-dy, 0xffaaa1bf);
            if (!TerrainInk(view.land, x+dx+view.left, y+dy+view.top))
                Mark(view, x+dx, y+dy, 0xffaaa1bf);
        }
    }
}

static void DrawPath(Viewport view, unsigned object, int x, int y, int depth)
{
    if (object < 0x98 || object > 0xa1 || x < -16 || x >= view.width+16 || y < -8 || y >= 232) return;
    unsigned edges = KdcEditorGordoEdges(object);
    static const int dx[] = {-2, 2, 2, -2}, dy[] = {1, 1, -1, -1};
    for (int dir = 0; dir < 4; ++dir) {
        if (!(edges & (1u << dir))) continue;
        for (int i = 0; i <= 8; ++i) {
            int px = x+i*dx[dir], py = y+i*dy[dir];
            if (KdcEditorPreviewDepth(px+view.left, py+view.top) <= depth) {
                Mark(view, px, py, 0xff47275c);
                Mark(view, px+1, py, 0xffedaebf);
            }
        }
    }
}

static int Pan(int distance, int margin)
{
    if (distance > margin) return distance - margin;
    if (distance < -margin) return distance + margin;
    return 0;
}

static void CameraOrigin(int width, int *left, int *top)
{
    int u, v;
    KdcEditorPreviewCenter(kdc_editor.x, kdc_editor.y, &u, &v);
    int mid_x = 32*KDC_EDITOR_START_SIZE;
    int mid_y = v - 16*(kdc_editor.x - kdc_editor.y - kdc_editor.cells[kdc_editor.y][kdc_editor.x].height);
    *left = mid_x + Pan(u - mid_x, width/4) - width/2;
    *top = mid_y + Pan(v - mid_y, 44) - 112;
}

bool KdcEditorViewCellAt(float x, float y, int width, int *cell_x, int *cell_y)
{
    if (!cell_x || !cell_y || width < 256) return false;
    KdcEditorPreparePreview();
    int left, top;
    CameraOrigin(width, &left, &top);
    int u = (int)x + left, v = (int)y + top;
    /* Terrain and objects are drawn from back to front in ascending depth.
     * Scanning in reverse finds the visible cell under the pointer first. The
     * board is small enough that this simple exact-order scan is inexpensive. */
    for (int depth = 2*KDC_EDITOR_SIZE-1; depth > 0; --depth) {
        for (int xcell = 0; xcell < KDC_EDITOR_SIZE; ++xcell) {
            int ycell = xcell + KDC_EDITOR_SIZE - depth;
            if (ycell < 0 || ycell >= KDC_EDITOR_SIZE) continue;
            int cx, cy;
            KdcEditorPreviewCenter(xcell, ycell, &cx, &cy);
            int dx = u - cx, dy = v - cy;
            int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
            if (adx + 2*ady <= 32) {
                *cell_x = xcell;
                *cell_y = ycell;
                return true;
            }
            unsigned object = kdc_editor.cells[ycell][xcell].object;
            if (object) {
                int sprite_width, sprite_height;
                if (KdcEditorObjectPose(object, &sprite_width, &sprite_height)) {
                    int sprite_top = cy - sprite_height + 4;
                    if (object >= 0x50 && object <= 0x52) sprite_top -= 16;
                    if (object >= 0xac && object <= 0xae) sprite_top -= 16;
                    if (u >= cx - sprite_width/2 && u < cx - sprite_width/2 + sprite_width &&
                        v >= sprite_top && v < sprite_top + sprite_height) {
                        *cell_x = xcell;
                        *cell_y = ycell;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

static void Compose(int width)
{
    KdcEditorPreparePreview();
    int u, v;
    KdcEditorPreviewCenter(kdc_editor.x, kdc_editor.y, &u, &v);
    int left, top;
    CameraOrigin(width, &left, &top);
    KdcEditorPreviewMap(map, left, top, width, 224);
    const KdcTerrain *land = KdcTerrainFromTiles(chars, terrain_palette, map, false);
    const KdcScenery *sky = KdcSceneryFromTiles(chars, palette, map, false);
    Viewport view = {land, width, left, top};
    for (int y = 0; y < 224; ++y)
        for (int x = 0; x < width; ++x) {
            unsigned ink = TerrainInk(land, left+x, top+y);
            unsigned bg = sky->native[((y + top/2) & 255)*256 + ((x + left/2) & 255)];
            frame[y][x] = ink ? land->colors[ink] : bg ? sky->colors[bg] : Color(palette[0]);
        }
    for (int x = 0; x < KDC_EDITOR_SIZE; ++x)
        for (int y = KDC_EDITOR_SIZE-1; y >= 0; --y) {
            KdcEditorCell cell = kdc_editor.cells[y][x];
            int ox, oy, depth = KDC_EDITOR_SIZE+x-y;
            if (cell.terrain && !cell.object) continue;
            KdcEditorPreviewCenter(x, y, &ox, &oy);
            if (!cell.terrain) Diamond(view, ox-left, oy-top, false);
            else {
                DrawPath(view, cell.object, ox-left, oy-top, depth);
                DrawSprite(view, cell.object, ox-left, oy-top, depth);
            }
        }
    Diamond(view, u-left, v-top, true);
}

void KdcEditorDrawCourse(uint32_t *dst, int stride, int width, int height,
                         int scale, const uint8_t *rom, size_t rom_size)
{
    static unsigned last_revision;
    static int last_width, last_x, last_y;
    if (!rom || rom_size != 0x100000 || width < 256 || width > kPpuBufWidth || height < 224) return;
    if (!KdcEditorPrepareCourseArt(rom, rom_size)) return;
    if (last_width != width || last_x != kdc_editor.x || last_y != kdc_editor.y ||
        last_revision != kdc_editor.revision) {
        Compose(width);
        last_x = kdc_editor.x;
        last_y = kdc_editor.y;
        last_revision = kdc_editor.revision;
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
