#include "hole_editor.h"
#include "editor_map.h"
#ifdef __ANDROID__
#include <SDL3/SDL_system.h>
#else
#include "host_paths.h"
#endif
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

#include "editor_brushes.inc"

enum { N = KDC_EDITOR_SIZE, LEGACY = KDC_EDITOR_START_SIZE };
KdcHoleEditor kdc_editor;
bool kdc_editor_playing;

enum { HISTORY_CAPACITY = 64, HISTORY_HOLES = 8 };
/* Undo restores the hole, not the player's tool or cursor. */
typedef struct {
    KdcEditorCell cells[N][N];
    int origin_x, origin_y, min_width, min_height;
} Snapshot;
typedef struct {
    Snapshot undo[HISTORY_CAPACITY], redo[HISTORY_CAPACITY];
    int undo_count, redo_count;
} History;
static History history[HISTORY_HOLES];
static Snapshot stroke;
static unsigned stroke_revision;
static bool stroke_active;

static History *CurrentHistory(void)
{
    return &history[(unsigned)kdc_editor.slot % HISTORY_HOLES];
}

static void Take(Snapshot *out)
{
    memcpy(out->cells, kdc_editor.cells, sizeof(out->cells));
    out->origin_x = kdc_editor.origin_x;
    out->origin_y = kdc_editor.origin_y;
    out->min_width = kdc_editor.min_width;
    out->min_height = kdc_editor.min_height;
}

static void Restore(const Snapshot *from)
{
    memcpy(kdc_editor.cells, from->cells, sizeof(from->cells));
    kdc_editor.origin_x = from->origin_x;
    kdc_editor.origin_y = from->origin_y;
    kdc_editor.min_width = from->min_width;
    kdc_editor.min_height = from->min_height;
    ++kdc_editor.revision;
}

void KdcEditorHistoryReset(void)
{
    CurrentHistory()->undo_count = CurrentHistory()->redo_count = 0;
    stroke_active = false;
}

static void HistoryPush(Snapshot *stack, int *count, const Snapshot *state)
{
    if (*count == HISTORY_CAPACITY) {
        memmove(stack, stack + 1, (HISTORY_CAPACITY - 1) * sizeof(*stack));
        --*count;
    }
    stack[(*count)++] = *state;
}

void KdcEditorStrokeBegin(void)
{
    KdcEditorStrokeEnd();
    Take(&stroke);
    stroke_revision = kdc_editor.revision;
    stroke_active = true;
}

void KdcEditorStrokeEnd(void)
{
    if (stroke_active && stroke_revision != kdc_editor.revision) {
        History *h = CurrentHistory();
        HistoryPush(h->undo, &h->undo_count, &stroke);
        h->redo_count = 0;
    }
    stroke_active = false;
}

void KdcEditorStrokeCancel(void)
{
    if (stroke_active && stroke_revision != kdc_editor.revision) Restore(&stroke);
    stroke_active = false;
}

static bool HistoryRestore(Snapshot *from, int *from_count, Snapshot *to, int *to_count)
{
    static Snapshot now;
    KdcEditorStrokeEnd();
    if (!*from_count) return false;
    Take(&now);
    HistoryPush(to, to_count, &now);
    Restore(&from[--*from_count]);
    return true;
}

bool KdcEditorUndo(void)
{
    History *h = CurrentHistory();
    return HistoryRestore(h->undo, &h->undo_count, h->redo, &h->redo_count);
}

bool KdcEditorRedo(void)
{
    History *h = CurrentHistory();
    return HistoryRestore(h->redo, &h->redo_count, h->undo, &h->undo_count);
}

bool KdcEditorCanUndo(void) { return CurrentHistory()->undo_count > 0; }
bool KdcEditorCanRedo(void) { return CurrentHistory()->redo_count > 0; }

const KdcEditorBrush *KdcEditorActiveBrush(void)
{
    KdcEditorCategory category = kdc_editor.category;
    const KdcEditorBrushGroup *group = &kdc_editor_palettes[category].groups[kdc_editor.group[category]];
    return &group->brushes[kdc_editor.brush[category]];
}

void KdcEditorNewHole(void)
{
    enum { AT = (N - LEGACY) / 2 };
    memset(kdc_editor.cells, 0, sizeof(kdc_editor.cells));
    for (int y = 1; y < LEGACY - 1; ++y)
        for (int x = 1; x < LEGACY - 1; ++x)
            kdc_editor.cells[AT + y][AT + x].terrain = 1;
    kdc_editor.origin_x = kdc_editor.origin_y = AT;
    kdc_editor.min_width = kdc_editor.min_height = LEGACY;
    kdc_editor.x = AT + 4;
    kdc_editor.y = AT + 5;
    ++kdc_editor.revision;
}

void KdcEditorOpen(void)
{
    if (kdc_editor.revision) return;
    KdcEditorHistoryReset();
    KdcEditorNewHole();
    kdc_editor.category = EDIT_TERRAIN;
}

typedef struct { int x, y, width, height; } Extent;

static Extent HoleExtent(const KdcHoleEditor *hole)
{
    int width = hole->min_width, height = hole->min_height;
    if (width < 1 || width > N) width = LEGACY;
    if (height < 1 || height > N) height = LEGACY;
    int x0 = hole->origin_x, y0 = hole->origin_y, x1 = x0 + width, y1 = y0 + height;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > N) x1 = N;
    if (y1 > N) y1 = N;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
            if (hole->cells[y][x].terrain) {
                if (x < x0) x0 = x;
                if (y < y0) y0 = y;
                if (x >= x1) x1 = x + 1;
                if (y >= y1) y1 = y + 1;
            }
    return (Extent){x0, y0, x1 - x0, y1 - y0};
}

void KdcEditorDimensions(int *width, int *height)
{
    Extent e = HoleExtent(&kdc_editor);
    *width = e.width;
    *height = e.height;
}

void KdcEditorCropOrigin(int *x, int *y)
{
    Extent e = HoleExtent(&kdc_editor);
    *x = e.x;
    *y = e.y;
}

static void Move(const KdcHoleEditor *hole, Extent e, int to_x, int to_y, KdcHoleEditor *out)
{
    static KdcEditorCell cells[N][N];
    memset(cells, 0, sizeof(cells));
    for (int y = 0; y < e.height; ++y)
        memcpy(&cells[to_y + y][to_x], &hole->cells[e.y + y][e.x], (size_t)e.width * sizeof(**cells));
    if (out != hole) *out = *hole;
    memcpy(out->cells, cells, sizeof(cells));
    out->x += to_x - e.x;
    out->y += to_y - e.y;
    out->origin_x = to_x;
    out->origin_y = to_y;
    out->min_width = e.width;
    out->min_height = e.height;
}

void KdcEditorCrop(const KdcHoleEditor *hole, KdcHoleEditor *out)
{
    Move(hole, HoleExtent(hole), 0, 0, out);
}

void KdcEditorCenter(KdcHoleEditor *hole)
{
    Extent e = HoleExtent(hole);
    Move(hole, e, (N - e.width) / 2, (N - e.height) / 2, hole);
}

bool KdcEditorEmpty(const KdcHoleEditor *hole)
{
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
            if (hole->cells[y][x].terrain) return false;
    return true;
}

static bool IsEnemy(unsigned object)
{
    return (object >= 0x40 && object <= 0x52) || object == 0x57;
}

bool KdcEditorWaterObject(unsigned object)
{
    return object == 0x61 || (object >= 0x64 && object <= 0x6f);
}

static int ObjectTerrain(unsigned object)
{
    if (object >= 0x20 && object <= 0x23) return object - 0x20 + 4;
    if (object >= 0x34 && object <= 0x3b) return (object - 0x34) / 2 + 4;
    if (object >= 0x64 && object <= 0x6f) return object - 0x60;
    if (object == 0x24 || object == 0x61 || (object >= 0x30 && object <= 0x33)) return 1;
    return 0;
}

unsigned KdcEditorGordoEdges(unsigned object)
{
    /* Reciprocal path connections, in guest order S, E, N, W ($82:BB8B). */
    static const uint8_t path_edges[] = {5, 10, 3, 6, 12, 9, 4, 8, 1, 2};
    if (object >= 0x80 && object <= 0x8f) return object & 1 ? 10 : 5;
    if (object >= 0x98 && object <= 0xa1) return path_edges[object - 0x98];
    return 0;
}

KdcEditorCell KdcEditorPaintResult(KdcEditorCell c)
{
    unsigned brush = KdcEditorActiveBrush()->value;
    switch (kdc_editor.category) {
    case EDIT_TERRAIN:
        if (!brush) {
            c = (KdcEditorCell){0};
        } else if (brush == RAISE) {
            if (!c.terrain) c.terrain = 1;
            else if (c.height < KDC_EDITOR_MAX_HEIGHT) ++c.height;
        } else if (brush == LOWER) {
            if (c.height > (c.terrain > 1)) --c.height;
        } else {
            c.terrain = (uint8_t)brush;
            if (brush > 1 && !c.height) c.height = 1;
            int required = ObjectTerrain(c.object);
            if (required && c.terrain != required) c.object = 0;
        }
        break;
    case EDIT_CLEAR:
        c.object = c.edges = 0;
        break;
    case EDIT_TEE:
        c.terrain = 1;
        c.object = TEE;
        break;
    case EDIT_ENEMIES:
    case EDIT_OBSTACLES:
        if (brush >= EDGE) {
            if (!c.terrain) c.terrain = 1;
            c.edges |= (uint8_t)(1u << (brush - EDGE));
        } else {
            int required = ObjectTerrain(brush);
            if (required) {
                c.terrain = (uint8_t)required;
                if (required > 1 && !c.height) c.height = 1;
            } else if (!c.terrain) {
                c.terrain = 1;
            }
            c.object = (uint8_t)brush;
        }
        break;
    default:
        break;
    }
    return c;
}

static bool EnemyTerrain(unsigned terrain)
{
    return terrain == 1 || terrain == 4 || terrain == 5;
}

const char *KdcEditorPaintProblem(KdcEditorCell cell)
{
    unsigned brush = KdcEditorActiveBrush()->value;
    if (kdc_editor.category == EDIT_ENEMIES && IsEnemy(brush) && cell.terrain &&
        !EnemyTerrain(cell.terrain))
        return "Enemies need flat land or a south or east slope";
    return NULL;
}

static void Store(KdcEditorCell next)
{
    KdcEditorCell *c = &kdc_editor.cells[kdc_editor.y][kdc_editor.x];
    if (!memcmp(c, &next, sizeof(next))) return;
    *c = next;
    ++kdc_editor.revision;
}

void KdcEditorPaint(void)
{
    KdcEditorCell cell = kdc_editor.cells[kdc_editor.y][kdc_editor.x];
    if (KdcEditorPaintProblem(cell)) return;
    if (kdc_editor.category == EDIT_TEE && cell.object != TEE)
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x)
                if (kdc_editor.cells[y][x].object == TEE)
                    kdc_editor.cells[y][x].object = 0;
    Store(KdcEditorPaintResult(cell));
}

void KdcEditorErase(bool land)
{
    KdcEditorCell cell = kdc_editor.cells[kdc_editor.y][kdc_editor.x];
    if (land) cell = (KdcEditorCell){0};
    else cell.object = cell.edges = 0;
    Store(cell);
}

bool KdcEditorAdjustHeight(int direction)
{
    unsigned revision = kdc_editor.revision;
    KdcEditorCell cell = kdc_editor.cells[kdc_editor.y][kdc_editor.x];
    if (direction > 0) {
        if (!cell.terrain) cell.terrain = 1;
        else if (cell.height < KDC_EDITOR_MAX_HEIGHT) ++cell.height;
    } else if (direction < 0 && cell.height > (cell.terrain > 1)) {
        --cell.height;
    }
    Store(cell);
    return revision != kdc_editor.revision;
}

const char *KdcEditorCheck(void)
{
    unsigned count[256] = {0};
    unsigned enemies = 0, actors = 0, types = 0;
    bool wet = false, belts_present = false;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            KdcEditorCell c = kdc_editor.cells[y][x];
            unsigned id = c.object;
            ++count[id];
            if (IsEnemy(id)) {
                ++enemies;
                if (!EnemyTerrain(c.terrain))
                    return "An enemy stands on a slope it cannot use";
            }
            actors += IsEnemy(id) || id == 2 ||
                (id >= 0x80 && id <= 0x97) || (id >= 0xac && id <= 0xae);
            wet |= KdcEditorWaterObject(id);
            belts_present |= id >= 0x30 && id <= 0x3b;
        }
    if (count[TEE] != 1) return "Place Kirby to start";
    if (enemies < 2) return "Add at least two enemies";
    for (unsigned id = 0x40; id <= 0x57; ++id) {
        if (!IsEnemy(id) || (id >= 0x50 && id <= 0x52)) continue;
        types += count[id] || (id >= 0x4d && id <= 0x4f && count[id + 3]);
    }
    if (types > 8) return "Use at most eight kinds of enemy";
    if (actors > 16) return "Use at most 16 enemies and Gordos";
    if (wet && belts_present) return "Use water or belts, not both";
    if (count[2] && (count[0xac] || count[0xad] || count[0xae]))
        return "Use Whispy Woods or Kracko, not both";
    for (unsigned id = 0xb0; id <= 0xb9;) {
        unsigned end = id + (id < 0xb8 ? 4 : 1), group_count = 0;
        while (id < end) group_count += count[id++];
        if (group_count == 1 || group_count > 4) return "Each warp needs 1 to 3 partners";
    }
    if (!KdcEditorMapFits()) return "This hole is too big to play";
    return NULL;
}

static bool KnownObject(unsigned id)
{
    if (!id || id == TEE || IsEnemy(id)) return true;
    const KdcEditorPalette *palette = &kdc_editor_palettes[EDIT_OBSTACLES];
    for (int i = 0; i < palette->count; ++i)
        for (int j = 0; j < palette->groups[i].count; ++j)
            if (id < EDGE && palette->groups[i].brushes[j].value == id) return true;
    return false;
}

static bool IsLegacy(const KdcHoleEditor *hole)
{
    int enemies = 0;
    if (hole->min_width != LEGACY || hole->min_height != LEGACY) return false;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            KdcEditorCell c = hole->cells[y][x];
            if (c.terrain > 1 || c.height > 4 || c.edges ||
                (c.object && c.object != TEE && c.object != 4 && c.object != 0x40 && c.object != 0x41) ||
                ((c.terrain || c.height || c.object) && (x >= LEGACY || y >= LEGACY))) return false;
            enemies += IsEnemy(c.object);
        }
    return enemies <= 8;
}

static bool IsV2Compatible(const KdcHoleEditor *hole)
{
    enum { V2 = 40 };
    if (hole->min_width != LEGACY || hole->min_height != LEGACY) return false;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            KdcEditorCell c = hole->cells[y][x];
            if ((c.terrain || c.height || c.object || c.edges) && (x >= V2 || y >= V2)) return false;
            if (!c.terrain && (c.height || c.object || c.edges)) return false;
            if (c.height > 4 || c.edges > 15 || !KnownObject(c.object)) return false;
            int required = ObjectTerrain(c.object);
            if (required && required != c.terrain) return false;
        }
    return true;
}

bool KdcEditorStoragePath(const char *leaf, char *out, size_t out_size)
{
    if (!leaf || !out || !out_size) return false;
#ifdef __ANDROID__
    const char *storage = SDL_GetAndroidExternalStoragePath();
    if (!storage) return false;
    int written = snprintf(out, out_size, "%s/%s", storage, leaf);
    return written >= 0 && (size_t)written < out_size;
#else
    return snesrecomp_user_dir_path(leaf, out, out_size);
#endif
}

const char *KdcEditorDecodeHole(const uint8_t *bytes, size_t length, KdcHoleEditor *out)
{
    enum { V2_SIZE = 40 };
    static const uint8_t v1[] = {'K','D','C','H',1,LEGACY,LEGACY,0};
    static const uint8_t v2[] = {'K','D','C','H',2,V2_SIZE,V2_SIZE,0};
    static const uint8_t v3[] = {'K','D','C','H',3,N,N,0,0,0,0,0};
    bool legacy = length == sizeof(v1) + LEGACY*LEGACY*3 && !memcmp(bytes, v1, sizeof(v1));
    bool v2_format = length == sizeof(v2) + V2_SIZE*V2_SIZE*4 && !memcmp(bytes, v2, sizeof(v2));
    bool v3_format = length == sizeof(v3) + N*N*4 && !memcmp(bytes, v3, sizeof(v1));
    if ((!legacy && !v2_format && !v3_format) ||
        (v3_format && (bytes[10] || bytes[11])))
        return "That is not a hole file";
    KdcEditorCell cells[N][N] = {0};
    int size = legacy ? LEGACY : v2_format ? V2_SIZE : N;
    int minimum_width = v3_format ? bytes[8] : LEGACY;
    int minimum_height = v3_format ? bytes[9] : LEGACY;
    int tees = 0, enemies = 0;
    if (minimum_width < 1 || minimum_width > N || minimum_height < 1 || minimum_height > N)
        return "That is not a hole file";
    size_t at = v3_format ? sizeof(v3) : sizeof(v1);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            KdcEditorCell c = {bytes[at], bytes[at+1], bytes[at+2], legacy ? 0 : bytes[at+3]};
            at += legacy ? 3 : 4;
            if (c.terrain > (legacy ? 1 : 27) || c.height > KDC_EDITOR_MAX_HEIGHT ||
                (c.terrain > 1 && !c.height) || !KnownObject(c.object) ||
                (legacy && c.object && c.object != TEE && c.object != 4 && c.object != 0x40 && c.object != 0x41))
                return "That is not a hole file";
            int required = ObjectTerrain(c.object);
            if (required && required != c.terrain) return "That is not a hole file";
            tees += c.object == TEE;
            enemies += IsEnemy(c.object);
            cells[y][x] = c;
        }
    int width = minimum_width, height = minimum_height;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
            if (cells[y][x].terrain) {
                if (width <= x) width = x + 1;
                if (height <= y) height = y + 1;
            }
    /* A draft may still be too large to play. The guest file format cannot. */
    if (tees > 1 || (legacy && enemies > 8))
        return "That is not a hole file";
    memcpy(out->cells, cells, sizeof(cells));
    out->origin_x = out->origin_y = 0;
    out->min_width = width;
    out->min_height = height;
    return NULL;
}

const char *KdcEditorReadSlot(int slot, KdcHoleEditor *out)
{
    if (!out || slot < 0) return "That is not a hole file";
    char leaf[32], path[1024];
    snprintf(leaf, sizeof(leaf), "hole-%02d.kdchole", slot + 1);
    if (!KdcEditorStoragePath(leaf, path, sizeof(path))) return "That hole could not be opened";
    FILE *f = fopen(path, "rb");
    if (!f) return "That hole could not be opened";
    uint8_t bytes[12 + N*N*4];
    size_t length = fread(bytes, 1, sizeof(bytes), f);
    bool ok = fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok) return "That is not a hole file";
    return KdcEditorDecodeHole(bytes, length, out);
}

/* Keep v1 and v2 for compatible drafts. V3 adds fixed source dimensions,
 * original elevation indices, edge bytes and space for long holes. */
size_t KdcEditorEncodeHole(const KdcHoleEditor *source, uint8_t bytes[KDC_EDITOR_HOLE_BYTES])
{
    enum { V2_SIZE = 40 };
    static const uint8_t v1[] = {'K','D','C','H',1,LEGACY,LEGACY,0};
    static const uint8_t v2[] = {'K','D','C','H',2,V2_SIZE,V2_SIZE,0};
    static const uint8_t v3[] = {'K','D','C','H',3,N,N,0,0,0,0,0};
    static KdcHoleEditor hole;
    KdcEditorCrop(source, &hole);
    bool legacy = IsLegacy(&hole);
    bool v2_format = !legacy && IsV2Compatible(&hole);
    int size = legacy ? LEGACY : v2_format ? V2_SIZE : N;
    size_t at = legacy || v2_format ? sizeof(v1) : sizeof(v3);
    memcpy(bytes, legacy ? v1 : v2_format ? v2 : v3, at);
    if (!legacy && !v2_format) {
        bytes[8] = (uint8_t)hole.min_width;
        bytes[9] = (uint8_t)hole.min_height;
    }
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            KdcEditorCell c = hole.cells[y][x];
            bytes[at++] = c.terrain;
            bytes[at++] = c.height;
            bytes[at++] = c.object;
            if (!legacy) bytes[at++] = c.edges;
        }
    return at;
}

bool KdcEditorWriteFile(const char *path, const void *bytes, size_t size)
{
    char temp[1100];
#ifdef _WIN32
    unsigned long pid = GetCurrentProcessId();
#else
    unsigned long pid = (unsigned long)getpid();
#endif
    int length = snprintf(temp, sizeof(temp), "%s.%lu.tmp", path, pid);
    if (length < 0 || (size_t)length >= sizeof(temp)) return false;
    FILE *f = fopen(temp, "wb");
    if (!f) return false;
    bool ok = fwrite(bytes, 1, size, f) == size;
    if (fclose(f)) ok = false;
#ifdef _WIN32
    if (ok) ok = MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    if (ok) ok = rename(temp, path) == 0;
#endif
    if (!ok) remove(temp);
    return ok;
}
