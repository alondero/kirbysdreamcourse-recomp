#include "editor_map.h"
#include "course_wall_art.h"
#include "course_view.h"
#include "decomp_scene_memory.h"
#include "hole_editor.h"
#include <stdlib.h>
#include <string.h>

enum {
    N = KDC_EDITOR_SIZE, MAX_COLUMNS = KDC_EDITOR_CANVAS_COLUMNS, MAX_ROWS = KDC_EDITOR_CANVAS_ROWS,
    TILE_CAPACITY = 0x3400
};
/* Guest memory that the shared map does not name. */
enum {
    COURSE_TILE_COUNT = 0x8b96,      /* columns * rows of the picture, from the map's header */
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

/* Height of a surface's back edges, and of the edge a neighbour turns toward
 * this cell, relative to its stored height. Art joins where the two meet, so
 * the foot of a slope runs into the lower land. Fitted to the stock tilemaps,
 * where the composed ground then matches over 97 percent of words. */
static const int8_t own_left[28] = {[2]=-1,[7]=-1,[14]=-1,[15]=-1,[22]=-1,[23]=-1,[24]=1};
static const int8_t own_right[28] = {[2]=-1,[6]=-1,[13]=-1,[14]=-1,[21]=-1,[22]=-1,[24]=1};
static const int8_t left_facing[28] = {[2]=-1,[5]=-1,[12]=-1,[13]=-1,[20]=-1,[21]=-1,[27]=1};
static const int8_t right_facing[28] = {[2]=-1,[4]=-1,[12]=-1,[15]=-1,[20]=-1,[23]=-1,[25]=1};

typedef struct { int width, height, peak; } Projection;
typedef struct { uint16_t ground, overlay; uint8_t depth; bool water; } Tile;
/* The editing canvas and the hole cropped to the map the game loads. */
typedef struct {
    Tile tiles[MAX_ROWS][MAX_COLUMNS];
    KdcEditorCell cells[N][N];
    Projection layout;
    unsigned revision;
} Board;
static Board canvas, cropped;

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

static void DrawCell(const KdcEditorCell cells[N][N], Projection p, int x, int y,
                     Tile *dst, int stride)
{
    KdcEditorCell c = cells[y][x];
    if (!c.terrain) return;
    KdcEditorCell left = x ? cells[y][x-1] : (KdcEditorCell){0};
    KdcEditorCell right = y+1 < p.height ? cells[y+1][x] : (KdcEditorCell){0};
    KdcEditorCell back = x && y+1 < p.height ? cells[y+1][x-1] : (KdcEditorCell){0};
    int left_step = left.terrain ? left.height + left_facing[left.terrain] - c.height - own_left[c.terrain] : -1;
    int right_step = right.terrain ? right.height + right_facing[right.terrain] - c.height - own_right[c.terrain] : -1;
    int left_type = left_step == 0 ? left_edge[left.terrain] : left_step > 0 ? -1 : 0;
    int right_type = right_step == 0 ? right_edge[right.terrain] : right_step > 0 ? -1 : 0;
    int a = center_left[c.terrain], b = center_right[c.terrain];
    bool low = c.terrain >= 20 && c.terrain < 24;
    const Metatile *surface = Find(terrain, c.terrain, 0);
    const Metatile *join[2] = {
        left_type ? Find(terrain, a, left_type) : NULL,
        right_type ? Find(terrain, b, right_type) : NULL
    };
    /* Lower land behind a raised cell shows through where its edge tiles are
     * see-through, and one tile cannot hold both. Continuing the floor there
     * leaves no gap to the backdrop. */
    const Metatile *behind[2] = {
        left_step < 0 && left.terrain ? Find(terrain, a, left_edge[1]) : NULL,
        right_step < 0 && right.terrain ? Find(terrain, b, right_edge[1]) : NULL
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
    for (int dy = 0; dy < 8 + 2*c.height; ++dy) {
        for (int dx = 0; dx < 8; ++dx) {
            unsigned base = 0, hazard = 0;
            if (dy >= 6)
                base = dy >= 6 + 2*c.height ? kKdcCourseFootArt[dy%2][dx] : kKdcCourseWallArt[dy%2][dx];
            if (dy < 8 && surface && surface->words[dy][dx]) base = surface->words[dy][dx];
            int side = dx / 4, off = low ? dy - 2 : dy;
            if (off >= 0 && off < 8) {
                if (behind[side] && behind[side]->words[off][dx] && dst[dy*stride + dx].ground)
                    base = behind[side]->words[off][dx];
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
            Tile *tile = &dst[dy*stride + dx];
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

static void ComposeBoard(Board *board)
{
    Projection p = board->layout;
    memset(board->tiles, 0, sizeof(board->tiles));
    for (int x = 0; x < p.width; ++x)
        for (int y = p.height-1; y >= 0; --y) {
            if (!board->cells[y][x].terrain) continue;   /* a file can give it any height */
            int row = 2*(p.peak + x + p.height - 1 - y - board->cells[y][x].height);
            DrawCell((const KdcEditorCell (*)[N])board->cells, p, x, y, &board->tiles[row][4*(x + y)], MAX_COLUMNS);
        }
}

/* The canvas keeps one projection however high the terrain is raised, so
 * editing never moves the picture. */
static void ComposeCanvas(void)
{
    if (canvas.layout.width && canvas.revision == kdc_editor.revision) return;
    canvas.layout = (Projection){N, N, KDC_EDITOR_MAX_HEIGHT};
    canvas.revision = kdc_editor.revision;
    memcpy(canvas.cells, kdc_editor.cells, sizeof(canvas.cells));
    ComposeBoard(&canvas);
}

static Projection ComposeCropped(void)
{
    if (cropped.layout.width && cropped.revision == kdc_editor.revision) return cropped.layout;
    static KdcHoleEditor hole;
    KdcEditorCrop(&kdc_editor, &hole);
    Projection p = {hole.min_width, hole.min_height, 0};
    memcpy(cropped.cells, hole.cells, sizeof(cropped.cells));
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x)
            if (hole.cells[y][x].terrain && p.peak < hole.cells[y][x].height)
                p.peak = hole.cells[y][x].height;
    cropped.layout = p;
    cropped.revision = kdc_editor.revision;
    ComposeBoard(&cropped);
    return p;
}

static void Word(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static bool Occupied(const Tile *tile) { return tile->ground || tile->overlay; }

static bool Pack(uint8_t *ram, int right, int bottom, unsigned *out_used)
{
    unsigned used = 0;
    if (ram) {
        memset(ram + ROW_OFFSET, 0xff, 0x1800);
        memset(ram + KDC_COURSE_TILES, 0, 2 * KDC_COURSE_LAYER_BYTES);
    }
    for (int row = 0; row < bottom; ++row) {
        int first = 0, last = right - 1;
        while (first <= last && !Occupied(&cropped.tiles[row][first])) ++first;
        if (first > last) continue;
        while (!Occupied(&cropped.tiles[row][last])) --last;
        /* The guest treats equal start and end columns as an empty row. */
        if (first == last) {
            if (last + 1 < right || first == 0) ++last;
            else --first;
        }
        unsigned count = last - first + 1;
        if (used + count > TILE_CAPACITY) return false;
        if (ram) {
            Word(ram + ROW_FIRST + 2*row, first);
            Word(ram + ROW_LAST + 2*row, last);
            Word(ram + ROW_OFFSET + 2*row, used);
            for (int col = first; col <= last; ++col) {
                Tile tile = cropped.tiles[row][col];
                unsigned offset = 2*(used + col - first);
                Word(ram + KDC_COURSE_TILES + offset, tile.ground);
                Word(ram + KDC_COURSE_TILES + KDC_COURSE_LAYER_BYTES + offset, tile.overlay);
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
    Projection p = ComposeCropped();
    return p.width * p.height <= KDC_EDITOR_MAX_CELLS &&
        Pack(NULL, Columns(p), Rows(p), NULL);
}

void KdcEditorLoadMap(uint8_t *ram, bool visual)
{
    Projection p = ComposeCropped();
    if (p.width * p.height > KDC_EDITOR_MAX_CELLS) return;
    int columns = Columns(p), rows = Rows(p);
    if (visual) {
        Pack(ram, columns, rows, NULL);
        return;
    }

    memset(ram + CELL_SHAPES, 0, ROW_OFFSET - CELL_SHAPES);
    Word(ram + CELL_COUNT, p.width*p.height);
    Word(ram + COURSE_WIDTH, p.width);
    Word(ram + COURSE_HEIGHT, p.height);
    Word(ram + COURSE_TILE_COUNT, columns*rows);
    Word(ram + COURSE_PIXEL_WIDTH, columns*8);
    Word(ram + COURSE_PIXEL_HEIGHT, rows*8);
    Word(ram + COURSE_ORIGIN_Y, 16*(p.height + p.peak + 2));
    memset(ram + OCCLUSION_RECORDS, 0xff, 2*(p.width + p.height));
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x) {
            int i = y*p.width + x;
            KdcEditorCell c = cropped.cells[y][x];
            ram[CELL_SHAPES+i] = c.terrain;
            ram[CELL_ELEVATIONS+i] = c.height;
            ram[CELL_FENCES+i] = c.edges;
            ram[CELL_FLOOR_KINDS+i] = c.object;
        }
}


bool KdcEditorMapExportData(KdcEditorMapData *out)
{
    if (!out) return false;
    Projection p = (cropped.layout.width = 0, ComposeCropped());
    if (p.width * p.height > KDC_EDITOR_MAX_CELLS) return false;
    int columns = Columns(p), rows = Rows(p);
    unsigned used = 0;
    if (!Pack(NULL, columns, rows, &used)) return false;
    uint8_t *ram = calloc(1, 0x20000);
    if (!ram) return false;
    if (!Pack(ram, columns, rows, NULL)) {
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
            KdcEditorCell c = cropped.cells[y][x];
            out->shape[i] = c.terrain;
            out->object[i] = c.object;
            out->elevation[i] = c.height;
            out->edges[i] = c.edges;
        }
    size_t row_bytes = (size_t)rows * 2u;
    size_t tile_bytes = (size_t)used * 2u;
    size_t occlusion_bytes = 2u * (size_t)(p.width + p.height);
    memcpy(out->row_first, ram + ROW_FIRST, row_bytes);
    memcpy(out->row_last, ram + ROW_LAST, row_bytes);
    memcpy(out->tile_offset, ram + ROW_OFFSET, row_bytes);
    memcpy(out->ground, ram + KDC_COURSE_TILES, tile_bytes);
    memcpy(out->overlay, ram + KDC_COURSE_TILES + KDC_COURSE_LAYER_BYTES, tile_bytes);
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
    cropped.layout.width = canvas.layout.width = 0;
}

void KdcEditorPreparePreview(void)
{
    ComposeCanvas();
}

/* Preview water uses spare slots so a draft can show both water and belts. */
static KdcEditorTile PreviewTile(Tile tile)
{
    unsigned character = tile.overlay & 0x3ff;
    if (tile.water && character >= KDC_WATER_FIRST_CHAR &&
        character < KDC_WATER_FIRST_CHAR + KDC_WATER_CHARS)
        tile.overlay = (uint16_t)((tile.overlay & 0xe000) | (KDC_EDITOR_WATER_PALETTE << 10) |
            (character - KDC_WATER_FIRST_CHAR + KDC_EDITOR_WATER_CHAR));
    return (KdcEditorTile){tile.ground, tile.overlay};
}

KdcEditorTile KdcEditorPreviewTile(int column, int row)
{
    if (column < 0 || column >= MAX_COLUMNS || row < 0 || row >= MAX_ROWS)
        return (KdcEditorTile){0, 0};
    return PreviewTile(canvas.tiles[row][column]);
}

void KdcEditorCellTiles(KdcEditorCell cell, KdcEditorTile out[KDC_EDITOR_CELL_ROWS][8])
{
    static KdcEditorCell cells[N][N];
    Tile tiles[KDC_EDITOR_CELL_ROWS][8] = {{{0}}};
    /* Middle of an empty board, so no neighbour contributes a join. */
    cells[1][1] = cell;
    DrawCell((const KdcEditorCell (*)[N])cells, (Projection){3, 3, cell.height}, 1, 1, tiles[0], 8);
    for (int y = 0; y < KDC_EDITOR_CELL_ROWS; ++y)
        for (int x = 0; x < 8; ++x) out[y][x] = PreviewTile(tiles[y][x]);
}

void KdcEditorPreviewCenter(int x, int y, int *u, int *v)
{
    *u = 32*(x + y + 1);
    *v = 16*(KDC_EDITOR_MAX_HEIGHT + x + N + 1 - y - kdc_editor.cells[y][x].height);
}

int KdcEditorPreviewDepth(int u, int v)
{
    if (u < 0 || u >= 8*MAX_COLUMNS || v < 0 || v >= 8*MAX_ROWS) return 0;
    return canvas.tiles[v/8][u/8].depth;
}
