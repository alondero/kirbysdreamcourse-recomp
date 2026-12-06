#include "editor_map.h"
#include "course_wall_art.h"
#include "hole_editor.h"
#include <stdlib.h>
#include <string.h>

enum {
    N = KDC_EDITOR_SIZE, MAX_COLUMNS = 8*N, MAX_ROWS = 2*(2*N + KDC_EDITOR_MAX_HEIGHT + 2),
    TILE_CAPACITY = 0x3400
};
typedef struct { int id, adjacent; uint16_t words[8][8]; } Metatile;
#include "editor_metatiles.inc"

/* Back-facing edges on compound slopes use simpler metatiles. */
static const uint8_t left_edge[] = {
    0,1,5,11, 4,5,6,7, 4,6,7,11, 5,5,6,15, 24,25,1,1, 1,1,1,27, 24,25,26,27
};
static const uint8_t right_edge[] = {
    0,1,4,9, 4,5,6,7, 5,9,6,7, 4,13,7,4, 24,1,1,27, 1,25,1,1, 24,25,26,27
};
static const uint8_t center_left[] = {
    0,1,15,5, 4,5,6,7, 5,5,6,4, 4,13,7,15, 1,1,0,27, 24,25,1,1, 24,25,26,27
};
static const uint8_t center_right[] = {
    0,1,13,4, 4,5,6,7, 4,5,7,4, 5,13,6,15, 1,25,0,1, 24,1,1,27, 24,25,26,27
};

typedef struct { int width, height, peak; } Projection;
typedef struct { uint16_t ground, overlay; uint8_t depth; bool water; } Tile;
static Tile tiles[MAX_ROWS][MAX_COLUMNS];
static Projection projected;
static unsigned projected_revision;

static const Metatile *Find(const Metatile *table, int id, int adjacent)
{
    if (id)
        for (; table->id; ++table)
            if (table->id == id && table->adjacent == adjacent) return table;
    return NULL;
}

static const Metatile *Border(const Metatile *table, int id, int adjacent)
{
    const Metatile *edge = Find(table, id, adjacent);
    return edge ? edge : Find(table, id, 0);
}

static int ObstacleArt(int id)
{
    if (id == 0x59 || id == 0x5b || id == 0x5d) return id - 1;
    if (id >= 0x70 && id <= 0x77) return 0x70 + (id & 1);
    if (id >= 0x78 && id <= 0x7b) return 0x78 + (id & 1);
    if (id >= 0xb4 && id <= 0xb7) return id - 4;
    if (id == 0xb9) return 0xb8;
    return id;
}

static Projection Layout(bool preview)
{
    Projection p = {0, 0, 0};
    KdcEditorDimensions(&p.width, &p.height);
    if (preview) p.width = p.height = N;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            KdcEditorCell c = kdc_editor.cells[y][x];
            if (!c.terrain) continue;
            if (p.peak < c.height) p.peak = c.height;
        }
    return p;
}

static void DrawCell(Projection p, int x, int y)
{
    KdcEditorCell c = kdc_editor.cells[y][x];
    if (!c.terrain) return;
    KdcEditorCell left = x ? kdc_editor.cells[y][x-1] : (KdcEditorCell){0};
    KdcEditorCell right = y+1 < p.height ? kdc_editor.cells[y+1][x] : (KdcEditorCell){0};
    KdcEditorCell back = x && y+1 < p.height ? kdc_editor.cells[y+1][x-1] : (KdcEditorCell){0};
    int left_type = left.height == c.height ? left_edge[left.terrain] : left.height > c.height ? -1 : 0;
    int right_type = right.height == c.height ? right_edge[right.terrain] : right.height > c.height ? -1 : 0;
    int a = center_left[c.terrain], b = center_right[c.terrain];
    bool low = c.terrain >= 20 && c.terrain < 24;
    const Metatile *surface = Find(terrain, c.terrain, 0);
    const Metatile *join[2] = {
        left_type ? Find(terrain, a, left_type) : NULL,
        right_type ? Find(terrain, b, right_type) : NULL
    };
    const Metatile *edges[] = {
        c.edges & 1 ? Border(south_edge, right_edge[c.terrain], left_type) : NULL,
        c.edges & 2 ? Border(east_edge, left_edge[c.terrain], right_type) : NULL,
        c.edges & 4 ? Border(north_edge, b, left_type) : left.edges & 4 ? Border(north_join, b, left_type) : NULL,
        c.edges & 8 ? Border(west_edge, a, right_type) : right.edges & 8 ? Border(west_join, a, right_type) : NULL
    };
    if (c.terrain == 6 && (c.edges & 9) == 9) edges[0] = edges[3] = Border(both_edges, a, right_type);
    if (c.terrain == 7 && (c.edges & 6) == 6) edges[1] = edges[2] = Border(both_edges, b, left_type);
    int object = ObstacleArt(c.object);
    int left_object = left_type > 0 ? ObstacleArt(left.object) : 0;
    int right_object = right_type > 0 ? ObstacleArt(right.object) : 0;
    if ((object == 5 && left_object == 5 && right_object == 5 && back.object == 5) ||
        (object == 0x22 && left_object == object && back.object == object) ||
        (object == 0x23 && right_object == object && back.object == object))
        object |= 0x100;
    const Metatile *overlay = Find(obstacles, object, 0);
    const Metatile *overlay_join[2] = {
        left_object ? Find(obstacles, object, left_object) : NULL,
        right_object ? Find(obstacles, object, right_object) : NULL
    };
    bool water = KdcEditorWaterObject(c.object);
    int column = 4*(x + y), row = 2*(p.peak + x + p.height - 1 - y - c.height);
    for (int dy = 0; dy < 8 + 2*c.height; ++dy) {
        for (int dx = 0; dx < 8; ++dx) {
            unsigned base = 0, hazard = 0;
            if (dy >= 6)
                base = dy >= 6 + 2*c.height ? kKdcCourseFootArt[dy%2][dx] : kKdcCourseWallArt[dy%2][dx];
            if (dy < 8 && surface && surface->words[dy][dx]) base = surface->words[dy][dx];
            int side = dx / 4, off = low ? dy - 2 : dy;
            if (off >= 0 && off < 8) {
                if (join[side] && join[side]->words[off][dx]) base = join[side]->words[off][dx];
                for (unsigned i = 0; i < sizeof(edges)/sizeof(*edges); ++i)
                    if (edges[i] && edges[i]->words[off][dx]) {
                        base = edges[i]->words[off][dx];
                        break;
                    }
                if (overlay) hazard = overlay->words[off][dx];
                if (overlay_join[side] && overlay_join[side]->words[off][dx])
                    hazard = overlay_join[side]->words[off][dx];
            }
            Tile *tile = &tiles[row + dy][column + dx];
            if (base) {
                tile->ground = base;
                tile->overlay = 0;
                tile->depth = N + x - y;
            }
            if (hazard) {
                tile->overlay = hazard | 0x2000;
                tile->depth = N + x - y;
                tile->water = water;
            }
        }
    }
}

static Projection Compose(bool preview, bool force)
{
    Projection p = Layout(preview);
    if (!force && projected_revision == kdc_editor.revision &&
        p.width == projected.width && p.height == projected.height) return projected;
    projected_revision = kdc_editor.revision;
    projected = p;
    memset(tiles, 0, sizeof(tiles));
    for (int x = 0; x < p.width; ++x)
        for (int y = p.height-1; y >= 0; --y)
            DrawCell(p, x, y);
    return p;
}

static void Word(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static bool Occupied(const Tile *tile) { return tile->ground || tile->overlay; }

static bool Pack(uint8_t *ram, int left, int top, int right, int bottom, bool preview,
                 unsigned *out_used)
{
    unsigned used = 0;
    if (ram) {
        memset(ram + 0x8bb0, 0xff, 0x1800);
        memset(ram + 0x13000, 0, 0xd000);
    }
    for (int row = top; row < bottom; ++row) {
        int first = left, last = right - 1;
        while (first <= last && !Occupied(&tiles[row][first])) ++first;
        if (first > last) continue;
        while (!Occupied(&tiles[row][last])) --last;
        /* The guest treats equal start and end columns as an empty row. */
        if (first == last) {
            if (last + 1 < right || first == 0) ++last;
            else --first;
        }
        unsigned count = last - first + 1;
        if (used + count > TILE_CAPACITY) return false;
        if (ram) {
            Word(ram + 0x93b0 + 2*row, first);
            Word(ram + 0x9bb0 + 2*row, last);
            Word(ram + 0x8bb0 + 2*row, used);
            for (int col = first; col <= last; ++col) {
                Tile tile = tiles[row][col];
                unsigned offset = 2*(used + col - first);
                unsigned character = tile.overlay & 0x3ff;
                if (preview && tile.water && character >= KDC_WATER_FIRST_CHAR &&
                    character < KDC_WATER_FIRST_CHAR + KDC_WATER_CHARS)
                    tile.overlay = (tile.overlay & 0xe000) | (KDC_EDITOR_WATER_PALETTE << 10) |
                        (character - KDC_WATER_FIRST_CHAR + KDC_EDITOR_WATER_CHAR);
                Word(ram + 0x13000 + offset, tile.ground);
                Word(ram + 0x19800 + offset, tile.overlay);
            }
        }
        used += count;
    }
    if (out_used) *out_used = used;
    return true;
}

static int Columns(Projection p) { return 4*(p.width + p.height); }
static int Rows(Projection p) { return 2*(p.peak + p.width + p.height + 2); }

bool KdcEditorMapFits(void)
{
    Projection p = Compose(false, false);
    return p.width * p.height <= KDC_EDITOR_MAX_CELLS &&
        Pack(NULL, 0, 0, Columns(p), Rows(p), false, NULL);
}

void KdcEditorLoadMap(uint8_t *ram, bool visual)
{
    Projection p = Compose(false, false);
    if (p.width * p.height > KDC_EDITOR_MAX_CELLS) return;
    int columns = Columns(p), rows = Rows(p);
    if (visual) {
        Pack(ram, 0, 0, columns, rows, false, NULL);
        return;
    }

    memset(ram + 0x6b90, 0, 0x2020);
    Word(ram + 0x8b90, p.width*p.height);
    Word(ram + 0x8b92, p.width);
    Word(ram + 0x8b94, p.height);
    Word(ram + 0x8b96, columns*rows);
    Word(ram + 0x8b98, columns*8);
    Word(ram + 0x8b9a, rows*8);
    Word(ram + 0x8b9e, 16*(p.height + p.peak + 2));
    memset(ram + 0xa3b2, 0xff, 2*(p.width + p.height));
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x) {
            int i = y*p.width + x;
            KdcEditorCell c = kdc_editor.cells[y][x];
            ram[0x6b90+i] = c.terrain;
            ram[0x7390+i] = c.height;
            ram[0x7b90+i] = c.edges;
            ram[0x8390+i] = c.object;
        }
}


bool KdcEditorMapExportData(KdcEditorMapData *out)
{
    if (!out) return false;
    Projection p = Compose(false, true);
    if (p.width * p.height > KDC_EDITOR_MAX_CELLS) return false;
    int columns = Columns(p), rows = Rows(p);
    unsigned used = 0;
    if (!Pack(NULL, 0, 0, columns, rows, false, &used)) return false;
    uint8_t *ram = calloc(1, 0x20000);
    if (!ram) return false;
    if (!Pack(ram, 0, 0, columns, rows, false, NULL)) {
        free(ram);
        return false;
    }

    memset(out, 0, sizeof(*out));
    Word(out->header + 0, p.width*p.height);
    Word(out->header + 2, p.width);
    Word(out->header + 4, p.height);
    Word(out->header + 6, columns*rows);
    Word(out->header + 8, columns);
    Word(out->header + 10, rows);
    Word(out->header + 14, 16*(p.height + p.peak + 2));
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x) {
            int i = y*p.width + x;
            KdcEditorCell c = kdc_editor.cells[y][x];
            out->shape[i] = c.terrain;
            out->object[i] = c.object;
            out->elevation[i] = c.height;
            out->edges[i] = c.edges;
        }
    size_t row_bytes = (size_t)rows * 2u;
    size_t tile_bytes = (size_t)used * 2u;
    size_t occlusion_bytes = 2u * (size_t)(p.width + p.height);
    memcpy(out->row_first, ram + 0x93b0, row_bytes);
    memcpy(out->row_last, ram + 0x9bb0, row_bytes);
    memcpy(out->tile_offset, ram + 0x8bb0, row_bytes);
    memcpy(out->ground, ram + 0x13000, tile_bytes);
    memcpy(out->overlay, ram + 0x19800, tile_bytes);
    memset(out->occlusion, 0xff, occlusion_bytes);
    free(ram);

    out->stream_size[0] = sizeof(out->header);
    out->stream_size[1] = out->stream_size[2] = out->stream_size[3] = out->stream_size[4] =
        (size_t)(p.width * p.height);
    out->stream_size[5] = out->stream_size[6] = out->stream_size[7] = row_bytes;
    out->stream_size[8] = out->stream_size[9] = tile_bytes;
    out->stream_size[10] = occlusion_bytes;
    return true;
}

void KdcEditorMapInvalidate(void)
{
    projected.width = projected.height = -1;
}

void KdcEditorPreparePreview(void)
{
    Compose(true, false);
}

void KdcEditorPreviewMap(uint8_t *ram, int left, int top, int width, int height)
{
    int first = left > 0 ? left/8 : 0;
    int row = top > 0 ? top/8 : 0;
    int last = (left + width + 7)/8, bottom = (top + height + 7)/8;
    if (last > Columns(projected)) last = Columns(projected);
    if (bottom > Rows(projected)) bottom = Rows(projected);
    Pack(ram, first, row, last, bottom, true, NULL);
}

void KdcEditorPreviewCenter(int x, int y, int *u, int *v)
{
    *u = 32*(x + y + 1);
    *v = 16*(projected.peak + x + N + 1 - y - kdc_editor.cells[y][x].height);
}

int KdcEditorPreviewDepth(int u, int v)
{
    if (u < 0 || u >= 8*MAX_COLUMNS || v < 0 || v >= 8*MAX_ROWS) return 0;
    return tiles[v/8][u/8].depth;
}
