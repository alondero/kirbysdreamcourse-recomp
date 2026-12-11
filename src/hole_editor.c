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

enum { HISTORY_CAPACITY = 64 };
static KdcHoleEditor undo_stack[HISTORY_CAPACITY], redo_stack[HISTORY_CAPACITY];
static int undo_count, redo_count;

void KdcEditorHistoryReset(void)
{
    undo_count = redo_count = 0;
}

static void HistoryPush(KdcHoleEditor *stack, int *count, const KdcHoleEditor *state)
{
    if (*count == HISTORY_CAPACITY) {
        memmove(stack, stack + 1, (HISTORY_CAPACITY - 1) * sizeof(*stack));
        --*count;
    }
    stack[(*count)++] = *state;
}

void KdcEditorHistoryCheckpoint(void)
{
    HistoryPush(undo_stack, &undo_count, &kdc_editor);
    redo_count = 0;
}

static bool HistoryRestore(KdcHoleEditor *from, int *from_count,
                           KdcHoleEditor *to, int *to_count)
{
    if (!*from_count) return false;
    HistoryPush(to, to_count, &kdc_editor);
    unsigned revision = kdc_editor.revision + 1;
    kdc_editor = from[--*from_count];
    kdc_editor.revision = revision;
    return true;
}

bool KdcEditorUndo(void)
{
    return HistoryRestore(undo_stack, &undo_count, redo_stack, &redo_count);
}

bool KdcEditorRedo(void)
{
    return HistoryRestore(redo_stack, &redo_count, undo_stack, &undo_count);
}

const KdcEditorBrush *KdcEditorActiveBrush(void)
{
    KdcEditorCategory category = kdc_editor.category;
    const KdcEditorBrushGroup *group = &kdc_editor_palettes[category].groups[kdc_editor.group[category]];
    return &group->brushes[kdc_editor.brush[category]];
}

void KdcEditorOpen(void)
{
    if (kdc_editor.revision) return;
    KdcEditorHistoryReset();
    for (int y = 1; y < LEGACY - 1; ++y)
        for (int x = 1; x < LEGACY - 1; ++x)
            kdc_editor.cells[y][x].terrain = 1;
    kdc_editor.x = 4;
    kdc_editor.y = 5;
    kdc_editor.min_width = kdc_editor.min_height = LEGACY;
    kdc_editor.category = EDIT_TEE;
    ++kdc_editor.revision;
}

static void DimensionsFor(const KdcEditorCell cells[N][N], int minimum_width, int minimum_height,
                          int *width, int *height)
{
    if (minimum_width < 1 || minimum_width > N) minimum_width = LEGACY;
    if (minimum_height < 1 || minimum_height > N) minimum_height = LEGACY;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
            if (cells[y][x].terrain) {
                if (minimum_width <= x) minimum_width = x + 1;
                if (minimum_height <= y) minimum_height = y + 1;
            }
    *width = minimum_width;
    *height = minimum_height;
}

void KdcEditorDimensions(int *width, int *height)
{
    DimensionsFor(kdc_editor.cells, kdc_editor.min_width, kdc_editor.min_height, width, height);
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

void KdcEditorPaint(void)
{
    KdcEditorCell *c = &kdc_editor.cells[kdc_editor.y][kdc_editor.x];
    KdcEditorCell before = *c;
    unsigned brush = KdcEditorActiveBrush()->value;
    switch (kdc_editor.category) {
    case EDIT_TERRAIN:
        if (!brush) {
            *c = (KdcEditorCell){0};
        } else if (brush == RAISE) {
            if (!c->terrain) c->terrain = 1;
            if (c->height < KDC_EDITOR_MAX_HEIGHT) ++c->height;
        } else if (brush == LOWER) {
            if (c->height > (c->terrain > 1)) --c->height;
        } else {
            c->terrain = brush;
            if (brush > 1 && !c->height) c->height = 1;
            int required = ObjectTerrain(c->object);
            if (required && c->terrain != required) c->object = 0;
        }
        break;
    case EDIT_CLEAR:
        c->object = c->edges = 0;
        break;
    case EDIT_TEE:
        if (c->object != TEE) {
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x)
                    if (kdc_editor.cells[y][x].object == TEE)
                        kdc_editor.cells[y][x].object = 0;
            c->terrain = 1;
            c->object = TEE;
        }
        break;
    case EDIT_ENEMIES:
    case EDIT_OBSTACLES:
        if (brush >= EDGE) {
            if (!c->terrain) c->terrain = 1;
            c->edges |= 1u << (brush - EDGE);
        } else {
            int required = ObjectTerrain(brush);
            if (required) {
                c->terrain = required;
                if (required > 1 && !c->height) c->height = 1;
            } else if (!c->terrain) {
                c->terrain = 1;
            }
            c->object = brush;
        }
        break;
    default:
        return;
    }
    if (memcmp(&before, c, sizeof(before))) ++kdc_editor.revision;
}

static bool ApplyHeightAdjustment(KdcEditorCell *c, int direction)
{
    KdcEditorCell before = *c;
    if (direction > 0) {
        if (!c->terrain) c->terrain = 1;
        if (c->height < KDC_EDITOR_MAX_HEIGHT) ++c->height;
    } else if (direction < 0 && c->height > (c->terrain > 1)) {
        --c->height;
    }
    return memcmp(&before, c, sizeof(before)) != 0;
}

bool KdcEditorAdjustHeight(int direction)
{
    if (!ApplyHeightAdjustment(&kdc_editor.cells[kdc_editor.y][kdc_editor.x], direction))
        return false;
    ++kdc_editor.revision;
    return true;
}

bool KdcEditorAdjustHeightWithHistory(int direction)
{
    KdcEditorCell probe = kdc_editor.cells[kdc_editor.y][kdc_editor.x];
    if (!ApplyHeightAdjustment(&probe, direction)) return false;
    KdcEditorHistoryCheckpoint();
    return KdcEditorAdjustHeight(direction);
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
                if (c.terrain != 1 && c.terrain != 4 && c.terrain != 5)
                    return "ENEMY NEEDS GRASS OR S/E SLOPE";
            }
            actors += IsEnemy(id) || id == 2 ||
                (id >= 0x80 && id <= 0x97) || (id >= 0xac && id <= 0xae);
            wet |= KdcEditorWaterObject(id);
            belts_present |= id >= 0x30 && id <= 0x3b;
        }
    if (count[TEE] != 1) return "PLACE A TEE";
    if (enemies < 2) return "PLACE AT LEAST TWO ENEMIES";
    for (unsigned id = 0x40; id <= 0x57; ++id) {
        if (!IsEnemy(id) || (id >= 0x50 && id <= 0x52)) continue;
        types += count[id] || (id >= 0x4d && id <= 0x4f && count[id + 3]);
    }
    if (types > 8) return "USE AT MOST EIGHT ENEMY TYPES";
    if (actors > 16) return "16 ENEMIES AND HAZARDS MAX";
    if (wet && belts_present) return "WATER AND BELTS SHARE GRAPHICS";
    if (count[2] && (count[0xac] || count[0xad] || count[0xae]))
        return "CHOOSE WHISPY WOODS OR KRACKO";
    for (unsigned id = 0xb0; id <= 0xb9;) {
        unsigned end = id + (id < 0xb8 ? 4 : 1), group_count = 0;
        while (id < end) group_count += count[id++];
        if (group_count == 1 || group_count > 4) return "MATCH 2-4 WARPS BY COLOR/NUMBER";
    }
    if (!KdcEditorMapFits()) return "HOLE USES TOO MANY MAP TILES";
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

static bool IsLegacy(void)
{
    int enemies = 0;
    if (kdc_editor.min_width != LEGACY || kdc_editor.min_height != LEGACY) return false;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            KdcEditorCell c = kdc_editor.cells[y][x];
            if (c.terrain > 1 || c.height > 4 || c.edges ||
                (c.object && c.object != TEE && c.object != 4 && c.object != 0x40 && c.object != 0x41) ||
                ((c.terrain || c.height || c.object) && (x >= LEGACY || y >= LEGACY))) return false;
            enemies += IsEnemy(c.object);
        }
    return enemies <= 8;
}

static bool IsV2Compatible(void)
{
    enum { V2 = 40 };
    if (kdc_editor.min_width != LEGACY || kdc_editor.min_height != LEGACY) return false;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            KdcEditorCell c = kdc_editor.cells[y][x];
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

static const char *DecodeHoleFile(const uint8_t *bytes, size_t length, KdcHoleEditor *out)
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
        return "INVALID HOLE FILE";
    KdcEditorCell cells[N][N] = {0};
    int size = legacy ? LEGACY : v2_format ? V2_SIZE : N;
    int minimum_width = v3_format ? bytes[8] : LEGACY;
    int minimum_height = v3_format ? bytes[9] : LEGACY;
    int tees = 0, enemies = 0;
    if (minimum_width < 1 || minimum_width > N || minimum_height < 1 || minimum_height > N)
        return "INVALID HOLE FILE";
    size_t at = v3_format ? sizeof(v3) : sizeof(v1);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            KdcEditorCell c = {bytes[at], bytes[at+1], bytes[at+2], legacy ? 0 : bytes[at+3]};
            at += legacy ? 3 : 4;
            if (c.terrain > (legacy ? 1 : 27) || c.height > KDC_EDITOR_MAX_HEIGHT ||
                (c.terrain > 1 && !c.height) || !KnownObject(c.object) ||
                (legacy && c.object && c.object != TEE && c.object != 4 && c.object != 0x40 && c.object != 0x41))
                return "INVALID HOLE FILE";
            int required = ObjectTerrain(c.object);
            if (required && required != c.terrain) return "INVALID HOLE FILE";
            tees += c.object == TEE;
            enemies += IsEnemy(c.object);
            cells[y][x] = c;
        }
    int width, height;
    DimensionsFor(cells, minimum_width, minimum_height, &width, &height);
    if (tees > 1 || (legacy && enemies > 8) || width * height > KDC_EDITOR_MAX_CELLS)
        return "INVALID HOLE FILE";
    memcpy(out->cells, cells, sizeof(cells));
    out->min_width = minimum_width;
    out->min_height = minimum_height;
    return NULL;
}

const char *KdcEditorReadSlot(int slot, KdcHoleEditor *out)
{
    if (!out || slot < 0) return "INVALID HOLE FILE";
    char leaf[32], path[1024];
    snprintf(leaf, sizeof(leaf), "hole-%02d.kdchole", slot + 1);
    if (!KdcEditorStoragePath(leaf, path, sizeof(path))) return "CANNOT OPEN SLOT";
    FILE *f = fopen(path, "rb");
    if (!f) return "CANNOT OPEN SLOT";
    uint8_t bytes[12 + N*N*4];
    size_t length = fread(bytes, 1, sizeof(bytes), f);
    bool ok = fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok) return "INVALID HOLE FILE";
    return DecodeHoleFile(bytes, length, out);
}

/* Keep v1 and v2 for compatible drafts. V3 adds fixed source dimensions,
 * original elevation indices, edge bytes and space for long holes. A failed
 * read never replaces the current draft. */
const char *KdcEditorFile(bool save)
{
    char leaf[32], path[1024], temp[sizeof(path) + 32];
    snprintf(leaf, sizeof(leaf), "hole-%02d.kdchole", kdc_editor.slot + 1);
    if (!KdcEditorStoragePath(leaf, path, sizeof(path)))
        return save ? "CANNOT WRITE FILE" : "CANNOT OPEN SLOT";
#ifdef _WIN32
    unsigned long pid = GetCurrentProcessId();
#else
    unsigned long pid = (unsigned long)getpid();
#endif
    snprintf(temp, sizeof(temp), "%s.%lu.tmp", path, pid);
    if (save) {
        int width, height;
        KdcEditorDimensions(&width, &height);
        if (width * height > KDC_EDITOR_MAX_CELLS) return "HOLE USES TOO MANY CELLS";
    }
    if (!save) {
        const char *read_error = KdcEditorReadSlot(kdc_editor.slot, &kdc_editor);
        if (read_error) return read_error;
        ++kdc_editor.revision;
        KdcEditorHistoryReset();
        return "HOLE LOADED";
    }
    FILE *f = fopen(temp, "wb");
    if (!f) return "CANNOT WRITE FILE";
    enum { V2_SIZE = 40, V3_HEADER = 12 };
    static const uint8_t v1[] = {'K','D','C','H',1,LEGACY,LEGACY,0};
    static const uint8_t v2[] = {'K','D','C','H',2,V2_SIZE,V2_SIZE,0};
    static const uint8_t v3[] = {'K','D','C','H',3,N,N,0,0,0,0,0};
    uint8_t bytes[V3_HEADER + N*N*4];
    bool legacy = IsLegacy();
    bool v2_format = !legacy && IsV2Compatible();
    int size = legacy ? LEGACY : v2_format ? V2_SIZE : N;
    int fields = legacy ? 3 : 4;
    size_t header = legacy || v2_format ? sizeof(v1) : sizeof(v3);
    memcpy(bytes, legacy ? v1 : v2_format ? v2 : v3, header);
    if (!legacy && !v2_format) {
        bytes[8] = (uint8_t)kdc_editor.min_width;
        bytes[9] = (uint8_t)kdc_editor.min_height;
    }
    size_t at = header;
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            KdcEditorCell c = kdc_editor.cells[y][x];
            bytes[at++] = c.terrain;
            bytes[at++] = c.height;
            bytes[at++] = c.object;
            if (fields == 4) bytes[at++] = c.edges;
        }
    bool ok = fwrite(bytes, 1, at, f) == at;
    if (fclose(f)) ok = false;
#ifdef _WIN32
    if (ok) ok = MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    if (ok) ok = rename(temp, path) == 0;
#endif
    if (!ok) remove(temp);
    return ok ? "HOLE SAVED" : "SAVE FAILED";
}
